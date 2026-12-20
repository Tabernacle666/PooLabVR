# Départ libre au lac Kénogami

Le repère de jeu est à 48,36047° N et 71,55620° O. Il se trouve sur la rive nord du secteur ouest, hors du triangle de 100,68 km² Chambord – lac Gamelin – cap à l’Aigle. Le triangle délimite le relevé des zones humides et des petits cours d’eau. L’emprise du relief et des surfaces hydrographiques est plus grande pour laisser naviguer sur le réservoir. Le repère et les profondeurs sont des choix de jeu. Cette carte ne convient pas à la navigation réelle.

Le joueur regarde entre les deux machines au ralenti. La SPX pointe au sud-sud-est et le FourTrax vers le nord-ouest. Le retour au départ par le menu replace les deux. Les atterrissages ordinaires déplacent le FourTrax et laissent la SPX à son dernier emplacement.

Sur la SPX, approcher du siège, relâcher les grips puis serrer un grip à fond. La gâchette droite dose les gaz. Le manche gauche oriente la tuyère et déplace le poids du pilote. La gâchette gauche coupe la poussée. B court alterne entre plein débit et manœuvre à 32 %. B maintenu quitte la selle. La direction dépend du jet. La SPX n’a pas de marche arrière. La réinitialisation du véhicule la ramène à la mise à l’eau.

## Terrain et eau

- Le terrain mondial conserve son référentiel et ses clés. La compilation ajoute des contours vectoriels et un relief régional à la même requête EarthAtlas. Les cases de 64 m indexent les segments. Le rivage suit leurs distances signées, îles comprises. MG2 reçoit des triangles du terrain découpés dans leur plan. Les distances aux rives servent aussi aux reflets. Dans les zones techniques actives, seules les recettes de 2 m susceptibles de toucher une rive reçoivent une table locale de contact au pas de 10 cm. Cette résolution physique ne mesure pas la précision géographique du relevé.
- La grille de surface rééchantillonnée à environ 21,3 m provient du modèle Copernicus GLO-30. La canopée et les constructions peuvent y contribuer. Le support planétaire utilise toujours son pas natif de 50 m. Les rives ne prétendent pas mesurer le roc vertical. Le relief rejoint progressivement le relief mondial sur 900 m en bordure.
- Le niveau choisi du Kénogami est de 161 m. La mise à l’eau est nivelée sur 100 m, puis raccordée sur 90 m. Le sable compact comporte 12 cm de matière mobile, 78 % de sable et 22 % de terre sèche. Le sentier de raccord et celui sous la ligne sont interprétés. Les emprises sont des bandes de terrain, sans pylônes, arbres ou revêtement routier.
- La SPX lit le support à six endroits à 120 Hz. Le fond suit une pente estimée de 28 cm par mètre de distance à la berge, jusqu’à 11,2 m. Les petits chenaux ont une profondeur estimée plafonnée à 1,5 m. La pompe dépend de l’immersion et de la garde au fond. Le sillage utilise les anneaux et les projections du moteur. Les roues conservent le film franchissable de 14 cm. Aucun débit de bassin, aucune glace saisonnière ni simulation de vagues propagées entre plans d’eau dans cette passe.

## Raccord à urbanisme

Interroger `EarthAtlas::At` au point géographique pour le matériau, puis `PlanetSurface::RadialContact` pour la position réellement rendue. Dans `Kenogami::Inside`, `atlas.Hydrography().Query(lat,lon)` fournit les distances signées en mètres. Les valeurs positives de `Wet()`, `wetland`, `clearing` et `trail` indiquent respectivement eau libre, sol humide potentiel, emprise et piste. La bande de calcul autour des rives vaut 40 m. Les coordonnées des axes OSM généralisés sont dans l’archive des entrées.

Le raccord de jeu rejoint la ligne de 735 kV près de 48,36089° N et 71,55920° O. Laisser les croisements hydriques identifiables lors du calcul des futures routes. Un pont doit pouvoir avoir son propre support au-dessus de l’eau. Le sentier actuel n’ajoute aucun tablier.

## Reproduction hors ligne

Le lanceur déploie automatiquement `pack/kenogami.tar.xz`. Pour le reconstruire, installer NumPy, SciPy, Shapely 2.1, GeoPandas, Pyogrio, Rasterio et Pyproj. Extraire les entrées fournies et les géodatabases GRHQ dans les dossiers indiqués. Placer les deux TIFF non renommés dans le dossier sources.

```sh
python -m zipfile -e assets/earth/kenogami-inputs.zip survey
python tools/build_kenogami.py sources survey assets/earth/pack/kenogami.tar.xz
cmake -DSOURCE_ROOT=assets/earth -DTARGET_ROOT=earth-test -P tools/stage_earth.cmake
c++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/test_kenogami.cpp src/app/VehicleEngineDsp.cpp -o test_kenogami
./test_kenogami earth-test
```

## Sources et attribution

- Gouvernement du Québec, MRNF, [GRHQ](https://www.donneesquebec.ca/recherche/fr/dataset/grhq), [région 06](https://diffusion.mern.gouv.qc.ca/diffusion/RGQ/Vectoriel/Carte_Topo/Local/GRHQ/FGDB/06/06.zip). Gouvernement du Québec, MELCCFP, [Cartographie des milieux humides potentiels](https://www.donneesquebec.ca/recherche/dataset/milieux-humides-potentiels). [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Extraits, reprojection, simplification et calcul des largeurs pour le jeu.
- Axes indépendants © [les contributeurs d’OpenStreetMap](https://www.openstreetmap.org/copyright), via [OpenInfraMap](https://openinframap.org/about), [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). Couche source axes_osm.geojson incluse. Emprises estimées et piste de jeu dérivée fournies avec le compilateur. Le périmètre contient aussi des indices visuels issus de données Copernicus Sentinel modifiées (2026).
- [GLO-30 W072](https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_N48_00_W072_00_DEM/Copernicus_DSM_COG_10_N48_00_W072_00_DEM.tif) et [W073](https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_N48_00_W073_00_DEM/Copernicus_DSM_COG_10_N48_00_W073_00_DEM.tif). Contains modified Copernicus DEM data (2021), © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA. All rights reserved.
