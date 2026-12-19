# Terre 1: offline geographic baseline

The binary atlas is a derived, local snapshot; no network access, GIS library,
satellite imagery, or outside service is needed at runtime.

| Input | Source / attribution |
|---|---|
| Continental and lake outlines | Natural Earth, 1:10m physical land and lakes: https://www.naturalearthdata.com/ (public domain) |
| Biomes | Dinerstein et al. (2017), *An Ecoregion-Based Approach to Protecting Half the Terrestrial Realm*, BioScience, DOI: https://doi.org/10.1093/biosci/bix014; RESOLVE Ecoregions 2017, https://ecoregions.appspot.com/ ; CC BY 4.0, https://creativecommons.org/licenses/by/4.0/ |
| Elevation | NOAA National Centers for Environmental Information, ETOPO 2022 60 arc-second ice-surface global relief model, https://www.ncei.noaa.gov/products/etopo-global-relief-model, DOI: https://doi.org/10.25921/fd45-gt74 |

Changes: rasterization, biome remapping for polar/high-altitude ice, inland
water and continental masks, and elevation resampling. This is not a survey
or navigation product. Ecoregions are a coarse ecological baseline, not a
historical reconstruction of 1994 vegetation.

## Rebuilding

Download and extract the Natural Earth files
https://naturalearth.s3.amazonaws.com/10m_physical/ne_10m_land.zip
and https://naturalearth.s3.amazonaws.com/10m_physical/ne_10m_lakes.zip;
the RESOLVE archive https://storage.googleapis.com/teow2016/Ecoregions2017.zip;
and NOAA's 60 arc-second surface raster
https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/60s/60s_surface_elev_gtif/ETOPO_2022_v1_60s_N90W180_surface.tif .

With Python, GDAL and NumPy installed, run:

```
python tools/build_earth_atlas.py --land PATH/land.shp --lakes PATH/lakes.shp --ecoregions PATH/Ecoregions2017.shp --etopo PATH/ETOPO_2022_v1_60s_N90W180_surface.tif --output earth-expanded
```

Pack the expanded files in a tar.xz archive, then split it into the checked-in
768 KiB binary parts in `assets/earth/pack` (lexicographic numeric order).
The CMake staging script joins and extracts them once per atlas revision.
The expanded runtime format is unchanged.

The OASGEO1 format entails a fixed header (little-endian magic, dimensions,
west/south/east/north), then a byte per biome/water pixel, then signed 16-bit
elevation in meters. Global extent: 7200 × 3600 (0.05 degrees). Regional
overrides: Montreal (0.001667 degrees for masks; elevation resampled from
60 arc-seconds); Grand Canyon, Alps, Himalaya (60 arc-seconds). Larger-detail
overrides have precedence. Sampling does not allocate the planet's mesh.

## Scope

Ocean is a surface. Lake outlines are limited by the source and resolution;
not all 5 × 5 km lakes are guaranteed at the global resolution. Mountains
are recognizable regional relief, not exact peaks or local cliffs. The
existing planetary fine and horizon meshes sample the atlas; the real
CAPACITES physical soil column recipes supply virgin technical materials via
sparse cube-face addresses. A future local metric active patch publisher
must connect worldwide deformation to the rendered mesh and persistence.

## Montreal road mask and technical reception

The additional bit-packed 4096 x 4096 local tangent mask is a derived
rendering of OpenStreetMap contributors' road centerlines, from the BBBike
Montreal extract: https://download.bbbike.org/osm/bbbike/Montreal/ .
Data © OpenStreetMap contributors (ODbL 1.0, https://www.openstreetmap.org/copyright).
The rendered binary mask is a produced work; no route geometry or road names
are shipped. Rebuild with GDAL/NumPy:

```
/usr/bin/python3 tools/build_montreal_roads.py Montreal.osm.pbf assets/earth/montreal_roads.mask
```

The mask marks real centerlines; width and pavement colors are artistic,
not exact surveyed lane widths or a 1994 reconstruction. Its square pixels
span roughly 12 x 10 m. Montreal island and Parc du Mont-Royal polygons are from the same OpenStreetMap
extract. The 5 m local grid encodes inward distance bands 0–50, 50–100,
100–150 m, with the existing road mask taking precedence. Row compression
keeps the coastline lookup small. The measured bare-earth elevation is from
Natural Resources Canada HRDEM DTM (20 m WCS extraction, resampled to a
geographic grid using 1 m vertical quantization):
https://datacube.services.geo.ca/ows/elevation
(Open Government Licence – Canada: https://open.canada.ca/en/open-government-licence-canada).
Run tools/build_montreal_detail.py to regenerate the two detail layers.
Earth free roam disables botanical population. Soil cover remains physical. The 82°N sea-ice cap remains an artistic baseline.
Planetary rendering still uses its native macro tessellation; fine physical
admission is distinct from this geographic/material baseline.

### Earth coverage in free roam

The terrain itself supplies colour and depth through the visible limb.
There is no second globe in the sky composite. Initial publication includes
the native horizon and the starting page. Later exchanges replace geometry
only when the successor is ready. Editable cells and their continuation
use the same relief, triangle material and vertex encoding.

The continuation samples the reference sphere using the pixel error setting
and the larger focal scale from the last tracked stereo views. This controls
curvature sampling. It does not bound all geographic or material detail.
The renderer needs these triangles as input. Run test_earth_orbit.cpp with
the unpacked atlas to compare local coverage and combined coverage.

### Technical-soil admission in Earth free roam

EarthSoilAdmission prepares 10 cm soil cells on demand at any altitude.
Each 64 m tangent chart has 2 m recipe tiles.
The radial contact below the player stays available during head turns.
One speculative probe runs per update, cycling through the head axis,
motion, lower field, left and right. The early update uses the current
world-space head basis and the last tracked stereo FOV. An analytic bound from
the atlas maximum
and the dune amplitudes skips empty space while preserving the sample
sequence near terrain. Level flight also looks ahead along the ground.
Water under the player does not suppress coastal land targets.

These sparse probes approximate the footprint and can miss narrow ridges.
A prepared chart is reused by the normal contact path. It has no independent
simulation or GPU mesh. Unused virgin charts are released and edited soil
survives in session memory. The projector retains its 15 m launch range.
The planet_soil log reports unique target keys (ahead), speculative chart
creations (preloads_total) and activations of targeted idle charts
(reused_total). Run tools/test_earth_approach.cpp and
tools/test_earth_soil_admission.cpp with the unpacked atlas directory.

### TERRE 5 — Montreal physical publication
Montreal's road vectors use the same OSM extract, quantized at 25 cm and
simplified at 65 cm. Build using tools/build_montreal_road_vectors.py.
245580 segments (including the surrounding extract) are indexed by 100 m
buckets; projected road ribbons are clipped to the native triangles, with
metric widths and yellow or white markings. Road eligibility uses the same
vector widths. The raster remains only a compatibility fallback.

Grass roots use the native triangle's height and, for grass only, its normal;
trees remain radial. FourTrax uses the original CAPACITES drive with the
regional tangent chart and actual relief; pedestrian contact and the
snow/mud projectors query the same SoilPatch. Admission remains global,
while interactive vehicle/projector deployment is scoped to Montreal.
Changed 2 m leaves use the actual 10 cm column surface and cover. A native
page is cut against the leaf/ownership planes and its replacement is published
in a registry batch only when the runtime meshes are ready. Near-field
detail residency is 16 m and snapshots are coalesced at 250 ms; edited
columns persist in session memory outside this view. No terrain rectangle
is flattened. Adjacent chart material transfer, airborne clod rendering,
individual grass-root deformation and efficient settled block consolidation
are not yet connected to this producer. Windows/OpenXR performance is not
established by the portable smoke checks.
