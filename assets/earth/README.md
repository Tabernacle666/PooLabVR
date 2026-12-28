# TERRE — Croûte terrestre, première passe mondiale 3 à 7

Cette section décrit les données actives sur `team/moteur`. Les sections historiques
plus bas décrivent la construction de la base et des essais antérieurs.

| Passe | Données et résolution | Limites |
|---|---|---|
| 3 | Côtes, îles secondaires et écorégions sur 21 600 × 10 800 cellules de 1 minute d'arc, environ 1,85 km nord-sud | Natural Earth au 1:10 000 000 reste généralisé. Des îlots manquent. Aucune identification automatique des fjords. |
| 4 | Lacs vectoriels, axes de rivières permanentes. Masque 8 × 8 dans 478 268 cellules traversées sur terre hors glace, soit environ 232 m nord-sud par sous-cellule | Toute sous-cellule touchée devient eau. Largeur approximative, sans débit, canaux, cours intermittents ni simulation du bassin. Montréal conserve sa grille dédiée. |
| 5 | ETOPO 2022 à 60 secondes d'arc sur 2 513 811 points de rive ou de fort relief, arrondi inférieur par 4 m. Relief régional existant dans les montagnes | Le reste interpole la grille de 3 minutes. L'altitude des lacs suit le modèle de relief et peut varier sur une étendue d'eau. |
| 6 | Moyenne des profondeurs océaniques ETOPO négatives par bloc de 0,2°, au décamètre. Interpolation bilinéaire sans les valeurs absentes | Teinte de l'océan et des reflets. Le FourTrax garde son film de 14 cm sur fond rigide invisible. Les fonds ne sont pas navigables. |
| 7 | Profondeur prédite SoilGrids à 5 km, quantification logarithmique, interpolation en mètres. Lithologie dominante GLiM à 0,5° | Le type régional et la profondeur restent distincts de la couche mobile. Seuls les indices de relief, de rive, de biome et de profondeur guident les nouveaux sols. |

Le compilateur propage les classes écologiques voisines dans les lacunes terrestres
pendant au plus 12 passes, avec bouclage en longitude. Les terres isolées sans
voisin connu reçoivent le sol minéral de la classe 10 avant les corrections de
glace. Les codes de classe ne sont jamais moyennés. Les détails de Montréal
ont priorité sur le masque mondial.

Les nouvelles recettes sont des hypothèses de jeu. L'indice de relief est
l'écart maximal en mètres entre hauteurs d'un voisinage de 3 × 3 cellules.
Un terrain côtier peu accidenté peut recevoir 12 cm de sable compact
(78 % sable, 22 % terre sèche). Un talus peut recevoir 9 cm d'éboulis
(85 % gravelle, 15 % sable). Sur un affleurement présumé, aucune masse meuble
initiale ne peut être excavée. Les seuils sont dans `tools/build_earth_crust.py`.
Aucun seuil d'altitude ne remplace la planète. MG2 coupe ses triangles aux
frontières de matière et teste la diagonale projetée des sous-cellules fluviales.

`EarthAtlas::EnvironmentAt` donne les codes de climat et de lithologie, les
profondeurs disponibles et deux groupes d'habitat potentiels définis dans
`EarthEnvironment.h`. Le journal `planet_landing` contient ces champs, avec
-1 pour une profondeur inconnue et 0 pour une classe inconnue. Les habitats
sont des compatibilités indicatives. Aucune espèce n'est confirmée ni créée.
Les passes 8–10 et 14 restent hors de cette livraison.

## Sources supplémentaires et reproduction

Les attributions Natural Earth, RESOLVE et NOAA de la base ci-dessous valent
aussi pour cette dérivation. Conserver les archives originales dans un même
répertoire sous les noms suivants.

| Nom local | Source |
|---|---|
| `land.zip`, `minor_islands.zip`, `lakes.zip`, `rivers_lake_centerlines.zip` | Natural Earth, domaine public, https://naturalearth.s3.amazonaws.com/10m_physical/ne_10m_land.zip et même modèle de nom pour les trois autres couches |
| `eco.zip`, `relief.tif` | RESOLVE 2017 et NOAA ETOPO 2022, liens de la base ci-dessous |
| `bed.tif` | ISRIC – World Soil Information, SoilGrids 2017, BDTICM en cm, Shangguan et al., https://doi.org/10.1002/2016MS000686 et https://files.isric.org/soilgrids/former/2017-03-10/aggregated/5km/BDTICM_M_5km_ll.tif |
| `lith.zip` | Hartmann, Jens et Moosdorf, Nils (2012). Global Lithological Map Database v1.0 (gridded to 0.5° spatial resolution) [dataset]. PANGAEA, https://doi.org/10.1594/PANGAEA.788537 – https://creativecommons.org/licenses/by/3.0/ – grille convertie en octets, absence codée 0 |
| `climate.zip` | Beck et al. (2018), Present and future Köppen-Geiger climate classification maps at 1-km resolution, https://doi.org/10.1038/sdata.2018.214 – https://ndownloader.figshare.com/files/12407516 – https://creativecommons.org/licenses/by/4.0/ – extraction de la classe 1980–2016 à 5 minutes d'arc |

Exécuter depuis la racine avec Python, NumPy, SciPy, GDAL, GNU tar et xz.
Vérifier les entrées avec `crust-inputs.sha256` et utiliser un répertoire de sortie vide. Remplacer uniquement les parties
`crust.tar.xz.*` du dépôt par celles du nouveau paquet.

```sh
python3 tools/build_earth_crust.py inputs built
tar -C built --mtime=@0 --owner=0 --group=0 -cf - crust.bin | xz -T3 -3 > built/crust.tar.xz
split -b 768K -d -a 3 built/crust.tar.xz built/crust.tar.xz.
cmake -DSOURCE_ROOT="$PWD/assets/earth" -DTARGET_ROOT="$PWD/staged" -P tools/stage_earth.cmake
g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/test_earth_crust.cpp -o built/test_crust
built/test_crust staged
```

Le fichier `crust.bin` occupe 742 416 564 octets décompressés. Au chargement,
la grille mondiale fine remplace la grille de base en RAM. Le paquet n'est pas
une texture GPU. La mesure de `test_earth_cut_load` concerne la sélection CPU
d'une coupe complète, indépendante du temps de rendu par œil.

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

## Panoramas de visite

Les données de visits.bin sont découpées, rééchantillonnées sur une grille locale de 50 m, arrondies au mètre pour les hauteurs, et reclassées pour la couverture. Les bordures rejoignent le relief de l’atlas. Voir tools/bake_visit_sources.py et assets/earth/visits/index.csv.

[Copernicus DEM GLO-30](https://registry.opendata.aws/copernicus-dem/)

Produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved.

[Zanaga et al. (2022). ESA WorldCover 10 m 2021 v200](https://doi.org/10.5281/zenodo.7254221), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

© ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data (2021) processed by ESA WorldCover consortium.

## Extension mondiale

world50.gpu utilise les mêmes sources, transformations et crédits que visits.bin. La compilation prépare directement les cartes compressées. Voir docs/planete/Panoramas.md pour la progression, l’annulation et la reprise. Montréal utilise les mêmes règles de relief et de sol que les autres destinations.
