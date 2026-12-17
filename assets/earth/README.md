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
