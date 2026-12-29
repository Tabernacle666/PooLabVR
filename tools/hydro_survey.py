"""Extract an independent, replayable reach from GRHQ-HR and lidar.
Offline GIS dependencies: numpy scipy shapely>=2.1 pyogrio pyproj rasterio.
Usage: python tools/hydro_survey.py <cache> <output.xz>
"""
import hashlib
import lzma
from pathlib import Path
import struct
import sys
import urllib.request
import zipfile
import numpy as np
import pyogrio
import pyproj
import rasterio
from rasterio.merge import merge
from scipy.spatial import Delaunay, cKDTree
from scipy.ndimage import map_coordinates
import shapely as sh
from shapely.ops import split, substring

BASE = 'https://diffusion.mern.gouv.qc.ca/diffusion/RGQ/'
MNT = 'Imagerie/MNT/2025_Saguenaylacsaintjean_Mnt_1m/Ccl/Geotiff/'
SOURCES = {
    'Vectoriel/Carte_Topo/Local/GRHQ-HR/06AH/GRHQ_HR_06AH_GPKG_NC1.ZIP':
        'bf902441720fb96728d4f5ebb8ac109c257b31cc18a6dcfb5a7127d7b829bdf6',
    MNT+'MNT2025_7216_4839_CCL_1M.tif':
        'c8bde3b1efa1776c45936c3fa5f3978f2a64bc06e227087d884bbc55a7967bbc',
    MNT+'MNT2025_7237_4838_CCL_1M.tif':
        '31d4678af59c05ff9c8c42ab1a84e10c8f755044e9b6962b6bb16f0f6a896eb2',
}
# Only site-specific input beyond the source inventory. The seed identifies
# the waterfall, not a prescribed crest, drop, direction or rendered width.
SITE = (-72.16824, 48.43261, 1000.)


def download(cache):
    cache.mkdir(parents=True, exist_ok=True)
    files = []
    for url, digest in SOURCES.items():
        path = cache/Path(url).name
        if not path.exists():
            partial = path.with_suffix('.part')
            urllib.request.urlretrieve(BASE+url, partial)
            partial.replace(path)
        with path.open('rb') as f:
            if hashlib.file_digest(f, 'sha256').hexdigest() != digest:
                raise ValueError(f'Survey changed: {path}')
        files.append(path)
    with zipfile.ZipFile(files[0]) as z:
        gpkg = z.extract(next(k for k in z.namelist() if k.endswith('.gpkg')), cache)
    return gpkg, files[1:]


def reach(db, lon, lat, half):
    crs = pyogrio.read_info(db, layer='RH_L')['crs']
    seed = sh.Point(pyproj.Transformer.from_crs(4326, crs, always_xy=True).transform(lon, lat))

    def features(layer, fields, bounds):
        _, _, geom, columns = pyogrio.raw.read(db, layer=layer, columns=fields, bbox=bounds)
        return sh.force_2d(sh.from_wkb(geom)), columns[0]

    lines, routes = features('RH_L', ['RTE_HORTON'], seed.buffer(2*half).bounds)
    nearest = sh.distance(lines, seed).argmin()
    if not routes[nearest]:
        raise ValueError('No connected Horton route')
    merged = sh.line_merge(sh.MultiLineString(list(lines[routes == routes[nearest]])), directed=True)
    axis = min(sh.get_parts(merged), key=seed.distance)
    centre = axis.project(seed)
    if min(centre, axis.length-centre) < half:
        raise ValueError('Incomplete reach')
    path = substring(axis, centre-half, centre+half)
    surfaces, names = features('RH_S', ['TOPONYME'], path.bounds)
    wet = sh.union_all(surfaces[sh.intersects(surfaces, path)])
    print(names[sh.intersects(surfaces, path)], routes[nearest], path.length, 'm')
    if not wet.covers(path):
        raise ValueError('Incomplete mapped water polygon')
    return crs, axis, centre, wet


def cut(wet, axis, centre, half, step):
    origin = axis.interpolate(centre)
    sections = []
    for d in (centre-half, centre+half):
        tangent = np.diff(sh.get_coordinates(sh.line_interpolate_point(axis, [d-step, d+step])), axis=0)[0]
        normal = np.array([-tangent[1], tangent[0]]) / np.linalg.norm(tangent)
        xy = sh.get_coordinates(axis.interpolate(d))
        section = sh.LineString(xy+np.array([-normal, normal])*wet.length)
        sections.append(section)
        wet = next(p for p in split(wet, section).geoms if p.covers(origin))
    # Span the diameter of the largest inscribed water disc on each shore.
    extent = 2*sh.maximum_inscribed_circle(wet, tolerance=step).length
    outer = wet.buffer(extent)
    for section in sections:
        outer = next(p for p in split(outer, section).geoms if p.covers(origin))
    # The two clipped channel chords must also be single edges of the
    # outer polygon before densification; avoid near-coincident constraints.
    outer = sh.snap(outer, wet, step*1.e-5)
    return wet, outer, extent


def triangulate(wet, outer, step):
    # Recover every survey edge, including islands. No triangle may cross
    # a bank or bridge a bend. Densify missing constraints by bisection.
    rings = [sh.get_coordinates(r) for p in (wet, outer) for r in sh.get_rings(sh.segmentize(p, step))]
    edges = np.concatenate([np.stack([r[:-1], r[1:]], axis=1) for r in rings])
    # Node overlapping end caps once; use the same vertices on both sides.
    edges = np.unique(edges,axis=0)
    bank = wet.boundary
    # Regular samples in the channel; thin progressively away from the bank.
    x0,y0,x1,y1 = outer.bounds
    grid = np.mgrid[x0:x1:step, y0:y1:step].reshape(2,-1).T
    sh.prepare(outer)
    grid = grid[sh.contains_xy(outer, *grid.T)]
    dist = sh.distance(sh.points(grid), bank)
    gap = np.where(sh.contains_xy(wet, *grid.T), step, np.maximum(step, np.sqrt(dist*step)))
    gap = step*2**np.floor(np.log2(gap/step))
    keep = (np.rint((grid-[x0,y0])/step).astype(int) % np.rint(gap[:,None]/step).astype(int)==0).all(axis=1)
    points = grid[keep & (dist > step/2)]
    # Round only below the survey's coordinate precision.
    edges = np.round(edges, 5)
    edges = edges[np.any(edges[:,0]!=edges[:,1], axis=1)]
    while True:
        xy, inv = np.unique(np.vstack([edges.reshape(-1,2), points]), axis=0, return_inverse=True)
        ids = inv[:edges.size//2].reshape(-1,2)
        tri = Delaunay(xy-xy.mean(axis=0))
        ranges, adj = tri.vertex_neighbor_vertices
        missing = np.array([j not in adj[ranges[i]:ranges[i+1]] for i,j in ids])
        if not missing.any():
            break
        bad = edges[missing]
        mid = bad.mean(axis=1)
        if np.any(np.linalg.norm(bad[:,0]-mid,axis=1)<1.e-6):
            raise ValueError('Unresolved boundary')
        edges = np.concatenate([edges[~missing], np.stack([bad[:,0],mid],1), np.stack([mid,bad[:,1]],1)])
    faces = tri.simplices
    centres = xy[faces].mean(axis=1)
    faces = faces[sh.contains_xy(outer, *centres.T)]
    blue = sh.contains_xy(wet, *xy[faces].mean(axis=1).T)
    return xy, np.concatenate([faces[blue], faces[~blue]]), int(blue.sum())


def survey(db, rasters, lon, lat, half, output):
    crs, axis, centre, polygon = reach(db, lon, lat, half)
    with rasterio.open(rasters[0]) as ds:
        step = ds.res[0]
        # GeoTIFF omits the EPSG authority and reverses the two standard parallels.
        test = np.array(polygon.bounds).reshape(-1,2)
        transformed = pyproj.Transformer.from_crs(crs,ds.crs,always_xy=True).transform(*test.T)
        if not np.allclose(test,np.array(transformed).T,rtol=0,atol=.001) or step != ds.res[1]:
            raise ValueError('Reproject surveys into one metric frame first')
    origin = axis.interpolate(centre)
    wet, outer, extent = cut(polygon, axis, centre, half, step)
    xy, faces, water_count = triangulate(wet, outer, step)
    z, transform = merge(rasters, bounds=outer.buffer(step).bounds, nodata=np.nan)
    def lidar(points):
        x,y = ~transform * tuple(points.T)
        h = map_coordinates(z[0], [y-.5,x-.5], order=1)
        if not np.isfinite(h).all():
            raise ValueError('Lidar coverage gap')
        return h

    # Use the original banks, never the artificial end cuts, to pick the
    # normal and distance. Inputs are restricted to water + one cell inland.
    shore = polygon.boundary
    p = sh.points(xy)
    near = sh.get_coordinates(sh.get_point(sh.shortest_line(p, shore), 1))
    delta = xy-near
    dist = np.linalg.norm(delta, axis=1)
    inside = sh.contains_xy(polygon, *xy.T)
    measured = inside | (dist<=step)
    base = lidar(np.where(measured[:,None], xy, near))
    slope = np.zeros(len(xy))
    ids = np.where(~measured)[0]
    first = near[ids]+delta[ids]*(step/dist[ids,None])
    slope[ids] = (lidar(first)-base[ids])/step
    # Average the shoreline trend over the distance being extrapolated.
    # Spatial bins come from the native survey pitch; no hand-tuned stations.
    # One representative per metre of shoreline to avoid bias from
    # unequal density of dry mesh vertices inside and outside bends.
    _, inverse = np.unique(np.rint(near[ids]/step), axis=0, return_inverse=True)
    count = np.bincount(inverse)
    gradients = np.bincount(inverse, slope[ids])/count
    heights = np.bincount(inverse, base[ids])/count
    normals = delta[ids]/dist[ids,None]
    directions = np.array([np.bincount(inverse, x)/count for x in normals.T]).T
    anchors = np.array([np.bincount(inverse, x)/count for x in near[ids].T]).T
    tree = cKDTree(anchors)
    smooth = np.zeros_like(slope)
    level = np.floor(np.log2(dist[ids]/step)).astype(int)
    for k in np.unique(level):
        group = ids[level==k]
        # Centre the footprint on the query, not on its closest station.
        # Two arms of a bend then share the same limiting prediction on
        # their bisector. Radial weights vanish at the footprint boundary.
        neighbours = tree.query_ball_point(xy[group], np.hypot(dist[group],dist[group]+step))
        for i, ns in zip(group,neighbours):
            rays = xy[i]-anchors[ns]
            radii = np.linalg.norm(rays,axis=1)
            along = (directions[ns]*rays).sum(axis=1)/radii
            offset = np.maximum(0,radii**2-dist[i]**2)/(dist[i]+step)**2
            weight = (1-offset)**2 * np.maximum(0,along)
            total = weight.sum()
            if total > 0:
                # Move continuously off the observed strip. All distant
                # samples use the joint estimate, including meander interiors.
                blend = min(1., (dist[i]-step)/step)
                smooth[i] = slope[i]*(1-blend)+blend*(weight@gradients[ns])/total
                base[i] = base[i]*(1-blend)+blend*(weight@heights[ns])/total
            else:
                smooth[i] = slope[i]
    dist[inside] *= -1
    # Only now sample the held-out elevations for the independent control.
    truth = lidar(xy)
    convert = pyproj.Transformer.from_crs(crs,4326,always_xy=True)
    lon0,lat0 = convert.transform(origin.x,origin.y)
    lon,lat = convert.transform(*xy.T)
    east = np.radians(lon-lon0)*6371000*np.cos(np.radians(lat0))
    north = np.radians(lat-lat0)*6371000
    # Delaunay on rounded straight cut lines can leave collinear slivers.
    # Drop triangles below local float position precision at the cut.
    coords = np.stack([east,north],axis=1)
    u,v = (coords[faces[:,1:]]-coords[faces[:,:1]]).transpose(1,0,2)
    area2 = u[:,0]*v[:,1]-u[:,1]*v[:,0]
    eps = np.spacing(np.float32(np.abs(coords).max()))
    keep = area2 > eps*(np.linalg.norm(u,axis=1)+np.linalg.norm(v,axis=1))
    water_count = int(keep[:water_count].sum())
    faces = faces[keep]
    data = np.array([east,north,dist,base,smooth,truth], dtype='<f4')
    print('origin',lat0,lon0,'span',extent,'area',wet.area,outer.area,'vertices',len(xy),'water',water_count,'total',len(faces))
    with lzma.open(output, 'wb') as stream:
        stream.write(struct.pack('<8sddffIII', b'REACH01\0',lat0,lon0,step,extent,len(xy),len(faces),water_count))
        stream.write(data.tobytes())
        stream.write(faces.astype('<u4').T.copy().tobytes())


if __name__ == '__main__':
    survey(*download(Path(sys.argv[1])), *SITE, Path(sys.argv[2]))
