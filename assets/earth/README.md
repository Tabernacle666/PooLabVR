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
span roughly 12 x 10 m. Montreal island classification is a connected
component of the local Natural Earth land mask. The island has sparse LOW
trees and a deliberately graded simplified Mont Royal relief. Two exact
metric 1 km² technical fields are admitted at the north river-side sector
and Mont Royal. Their small planar reception datums blend with the surrounding
native planetary mesh. The native CAPACITES field solver, wheel physics,
projectors, async runtime producer, settled-block consolidation and route
eviction are used for these fields. The 82°N sea-ice cap is an artistic
baseline, not a measured era-specific ice map. Desert and polar virgin
columns are still provided by the geographic material policy; dynamic
global tangent-zone admission and persistence remain separate work.
