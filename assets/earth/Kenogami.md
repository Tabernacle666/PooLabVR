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

## Occupation du sol, campagne 2026

La zone de mesure est le triangle de 100,6794 km² en projection transverse de Mercator locale centrée sur 48,375° N et 71,79° O, ellipsoïde GRS80. Joindre les trois repères dans cette projection avant de découper les parcelles. À la limite nord, la parcelle 6298854 entre sur 0,16 ha. Une intersection directe en degrés la manque. Le rectangle de calcul englobe aussi le départ et les abords du lac, hors des totaux.

La BDPPAD recoupe 220 parcelles sur 1 834,73 ha, dont 17 avec le blé en première production, 9 avec le canola, 6 avec le pâturage et 33 avec le foin. 48 ne renseignent pas le premier code. La parcelle 6279097 annonce 50 % de foin. Ces 49 parcelles prennent une teinte par parcelle selon l'indice de végétation moyen, sans attribution de culture. Pour les autres, l'apparence entière représente la culture majoritaire de 2026. Les couleurs estivales évoquent la floraison ou la maturité sans simuler un calendrier unique.

| ID local | Usage | État |
|---|---|---|
| 1 à 12 | Pâturage, blé, canola, foin, avoine, orge, maïs, soya, pommes de terre, maraîchage, autres cultures et jachères | Herbe technique et teintes par groupe |
| 13, 21, 22 | Champ sans majorité identifiable, sec ou vert | Herbe, estimation spectrale |
| 14, 15 | Boisé, lisière | Mousse et herbe, arbres admissibles à terme |
| 16, 20 | Milieu ouvert, indéterminé | Herbe, sans arbres |
| 17, 18, 19 | Sol exposé, surface aménagée probable, emprise routière | Terre sèche provisoire, sans chaussée ni bâtiment |

La palette partagée est dans `src/core/EarthCover.inc`. Les entrées sont indépendantes des 17 biomes. Le rendu reçoit 26 + ID local. La terre mise à nu et les dépôts restent prioritaires lors de la déformation. Le journal d'atterrissage expose `land`. La photo reste hors du jeu. Le moteur lit une grille de 4 440 × 1 334 octets, alignée en degrés, depuis 72,08° O et 48,32° N vers le nord-est, à 7 400 colonnes et 11 120 lignes par degré. Les cinq bits bas stockent l'ID et les trois autres la distance conservatrice au prochain contour en cellules.

L'eau, la grève, les milieux humides potentiels, la piste et les couloirs techniques conservent la priorité. L'export de contrôle les numérote de 23 à 27 dans cet ordre. AQréseau réserve 10 m de chaque côté des nationales et 6 m ailleurs. Ces largeurs de travail sur 64,81 km d'axes dans le triangle seront à remplacer par les emprises réelles d'urbanisme. Les cultures passent ensuite, avant la classification des autres surfaces.

Les seuls candidats aux arbres dans le secteur combinent couvert arboré WorldCover, NDVI supérieur à 0,48, moyenne RVB inférieure à 86 et au moins trois cellules candidates sur neuf, cellule centrale comprise. La lisière correspond au premier rang de cellules après exclusion des routes et champs. Le masque est une hypothèse à contrôler, particulièrement près des coupes, des courtes haies et des chalets. Aucun peuplement activé. En comptant les centres des cellules après arbitrage moteur et en normalisant à la surface du triangle, on trouve 61,30 km² de boisés et 2,96 km² de lisières. Ensemble, en connexité par côtés, 91 fragments atteignent 0,5 ha. Le plus grand couvre 11,30 km². La résolution de la grille peut scinder ou relier des îlots réels.

### Repères confirmés sur le terrain

Les usages ci-dessous viennent du témoignage local. Les polygones, axes et implantations de jeu restent approximatifs. Les deux compilateurs lisent `assets/earth/kenogami-sites.json` en longitude et latitude WGS84. Seules les données compilées sont nécessaires à l'exécution.

| Repère | Latitude N | Longitude O | Affectation |
|---|---:|---:|---|
| A | 48,369685 | 71,701959 | Carrière de roche dynamitée au sud du 3e Rang. ID 28 pour le roc exposé, 29 pour le sable du déboisement et 30 pour la tourbe en haut des flancs. La forêt candidate reprend au-delà. |
| B | 48,378768 | 71,884932 | Cour à bois, ID 31. Terre sèche de travail. Billots de 16 pieds (4,8768 m), piles longues de centaines de pieds, jusqu'à 10 m de haut. |
| C | 48,375171 | 71,788176 | Soya et canola habituels sur la parcelle 6279672. La BDPPAD indique deux productions sans les identifier. La version standard garde l'ID 21. |
| D | 48,362038 | 71,556584 | Circuit de motocross hors triangle, relié directement au chemin des lignes. Terre technique et exclusion forestière sur les axes. |

- **A** utilise le support rigide Outcrop, le sable mobile PlanetSand sans relief de dunes et la recette enracinée Moss comme approximation de la tourbe. La bande de tourbe suit la crête estimée au sud de l'exploitation. Le relief topographique reste inchangé. Les gradins, les tirs de mine et la retenue mécanique du sol par les racines restent à modéliser.
- **B** réserve la cour au sol. Pour urbanisme, chaque paire de points de `illustrative_rows` définit l'axe longitudinal d'une pile proposée d'environ 72 m. Les billots sont perpendiculaires à cet axe. La longueur du billot donne la largeur de la pile. Les six rangées sont un exemple d'implantation, sans mesure d'inventaire. La carte les montre à l'échelle. Ni objets 3D ni collisions de bois dans cette passe.
- **C** accepte `--crop-c soy` (ID 8) ou `--crop-c canola` (ID 3) en fin de commande de compilation du couvert. Ces scénarios portent sur une seule parcelle entière et préservent les emprises. Aucune rotation annuelle imposée.
- **D** relie le départ à la boucle par une entrée de 110 m et la boucle au chemin des lignes par un raccord de 180 m. La boucle de jeu mesure environ 750 m. Sur les 180 m, 57 m sont communs avec la boucle. Après dédoublonnage, le réseau local, chemin initial inclus, mesure 1 299 m. Largeur de jeu 5,6 m. Les sauts et les virages relevés restent à relever. Le test parcourt les axes par pas de 1 m au plus. Seule l'origine de la mise à l'eau est dans le lac. Le contact du FourTrax est vérifié séparément sur la grève.

### Coût et essais

La subdivision supplémentaire teste les variations entre centre et sommets des faces sèches de rayon supérieur à 10 m. Pour la sélection distante, elle intervient quand 10 m dépassent 16 unités de projection MG2, soit moins de 0,625 m par unité. Les IDs restent lus au centre des faces plus grossières. Les limites peuvent donc être anguleuses et les rubans étroits se perdre. Ce réglage concerne uniquement le raffinement des nouveaux contours. Au départ, projection 1 472, la première coupe à 8 m de rayon et quatre unités de projection donnait 2 370 493 triangles distants. La coupe retenue en donne 553 909 comme avant. En projection 3 072, elle passe de 1 665 362 à 1 667 261.

Avec la même requête de pages natives de 1 km que le test de charge, le comptage de Regional en mode natif donne au départ 211 185 puis 239 376 triangles. Dans le champ de canola à 48,384164° N et 71,796959° O, il passe de 195 147 à 228 732. Ces nombres décrivent la géométrie source demandée, avant visibilité et sans mesure du temps GPU.

Après intégration des quatre repères, la même sélection native au départ donne 246 204 triangles (+2,85 % par rapport à 239 376). Les deux sélections distantes au départ restent à 553 909 et 1 667 261 triangles. La grille conserve sa taille initiale. Les 42 nouveaux segments coûtent 1 008 octets avant compression et indexation. Le contrôle du couvert parcourt les 5 922 960 cellules du rectangle et vérifie les 31 catégories ainsi que huit contacts techniques.

### Sources du couvert et reconstruction

- Gouvernement du Québec, La Financière agricole du Québec, [BDPPAD 2026](https://www.fadq.qc.ca/fileadmin/geo4tb/BDPPAD/BDPPAD_V03_2026.zip) du 2 décembre et MRNF, [AQréseau](https://www.donneesquebec.ca/recherche/dataset/adresses-quebec), novembre 2026. Extraits régionaux de géométries et d'attributs, reprojection et classification. [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
- © ESA WorldCover consortium, [WorldCover 2021 v200](https://doi.org/10.5281/zenodo.7254221), CC BY 4.0, extraction et reclassement. Contient des données Copernicus Sentinel modifiées (2026), scène S2C_18UYU_20260926_0_L2A. Les seuils sont locaux et empiriques.

Pour reproduire le paquet depuis la racine du dépôt avec les dépendances précédentes, utiliser les TIFF complets de cette acquisition. Les entrées vectorielles datées sont jointes pour conserver les limites de parcelles et de voirie.

```sh
python -m zipfile -e assets/earth/kenogami-cover-inputs.zip cover-input
base=https://sentinel-cogs.s3.us-west-2.amazonaws.com/sentinel-s2-l2a-cogs/18/U/YU/2026/9/S2C_18UYU_20260926_0_L2A
curl -fL "$base/B04.tif" -o cover-input/red.tif
curl -fL "$base/B08.tif" -o cover-input/nir.tif
curl -fL "$base/TCI.tif" -o cover-input/tci2.tif
for id in 072 075; do
    curl -fL "https://esa-worldcover.s3.eu-central-1.amazonaws.com/v200/2021/map/ESA_WorldCover_10m_2021_v200_N48W${id}_Map.tif" -o "cover-input/wc$id.tif"
done
python tools/build_kenogami_cover.py cover-input assets/earth/pack/kenogami-cover.tar.xz
cmake -DSOURCE_ROOT=assets/earth -DTARGET_ROOT=earth-test -P tools/stage_earth.cmake
c++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/test_kenogami_cover.cpp -o cover-test
./cover-test earth-test ids.bin
```
