# Rives du Saint-Laurent

## Essai local

Base de travail `team/capacites`, révision `bbd960c`. Extraire le ZIP à la racine d’une copie de cette révision, puis recompiler OASIS. Le script de préparation décompresse `estuary.bin` seulement si la version change ou si le fichier manque. Le jeu lit l’index local. Aucune connexion réseau et aucune génération du paquet au lancement.

Les données couvrent les rives du Saint-Laurent de Montréal à Sept-Îles, les deux rives de l’estuaire et une partie de la côte nord de la Gaspésie. Le masque suit les rives et les anciennes cellules marines adjacentes. Les zones mesurées de Montréal gardent la priorité. Le profil routier est décrit dans `tools/road94/README.md`.

## Résolution et limites

- Les polygones d’eau du Réseau hydro national (RHN) sont réunis hors ligne. Leurs anneaux intérieurs conservent les îles. Simplification topologique à 0,000006 degré puis coordonnées en dix-millionièmes de degré. Cette granularité d’encodage ne garantit aucune précision géographique.
- Le modèle numérique d’élévation canadien fournit le relief général sur une grille de travail de 1/1440 de degré. Les données du terrain LiDAR québécois à 1 m sont rééchantillonnées à environ 4 à 5 m au voisinage des rives disponibles. Les lacunes reviennent au relief général. Les limites d’acquisition, les marées et les dates des relevés peuvent créer des écarts.
- L’altitude de l’eau douce est estimée à partir des altitudes locales. Sur le fleuve à l’est de 71,18° O le modèle utilise le niveau marin. La pente du lit près du bord et la profondeur des eaux intérieures sont modélisées. Il ne s’agit pas de sondages nautiques.
- La triangulation du sol se fait à la sélection des pages. Elle utilise les mêmes intersections pour les contacts et la vue rapprochée. Au loin la subdivision dépend de la projection. Des détails plus petits que le maillage ou l’erreur de projection peuvent disparaître.
- Le rendu comparatif est une projection CPU des triangles de la planète avec couleurs de diagnostic. Point de vue 49,013° N, 67,070° O, altitude 4 300 m, cap 70°, plongée 29°, 2 048 × 1 024, focale 1 152 px, sans route, végétation ni effets du casque. L’écart de classification avec WorldCover porte uniquement sur les pixels renseignés. Un pixel n’équivaut pas à une distance fixe au sol.
- Le contrôle de l’axe utilise des points tous les 4 m sur environ 900,6 km hors travaux, traversier exclu du décompte de l’eau. Les 235,296 km désignent les anciens points mouillés hors des polygones du RHN avec couverture disponible et sans eau permanente selon WorldCover sur l’axe ni à 32 m de chaque côté. Le RHN est aussi une entrée du nouvel atlas. Ce contrôle de cohérence ne certifie ni la position exacte des rives ni les ponts.

## Mesures du paquet livré

10 267 tuiles, 626 797 segments, 124 feuillets LiDAR partiellement utilisés, 41 769 373 échantillons de terrain fin. L’index décompressé occupe environ 182 Mio.

Aux Méchins, sur 2 090 041 pixels renseignés par WorldCover, 97 447 désaccords terre/eau avant et 8 185 après. Aucun pixel sans triangle dans les deux projections. Ce contrôle ne mesure pas la performance VR.

Sur le même axe hors traversier, les points où la profondeur au-dessus du contact est positive représentent 3,964 km contre 4,104 km dans les polygones du RHN. Il reste 140 m de différence, dont 32 m classés en eau dans l’atlas mais sans hauteur d’eau positive sur le triangle de contact. Les 235,296 km d’anciens désaccords terrestres décrits plus haut ne présentent plus de profondeur positive.

## Reproduction facultative

Copier `tools/estuary` dans un dossier de travail vide avec plusieurs Go libres sur un système prenant en charge les fichiers épars. Les scripts Python utilisent NumPy, SciPy, Shapely 2, Rasterio, Pyogrio avec OpenFileGDB, PyProj, tifffile et affine. `curl` doit être accessible. Les sources peuvent changer sur les serveurs publics. Le manifeste contient les URL, les plages inclusives en octets et leurs empreintes SHA-256.

Depuis cette copie, avec Python 3.12 sous Linux, exécuter dans l’ordre

```sh
export GDAL_CACHEMAX=32
python fetch.py
python shore_sources.py
python prep.py
python bake.py
python pack.py --lidar
tar --mtime='@0' --owner=0 --group=0 --numeric-owner -cf - estuary.bin | xz -T3 -3 | split -b 6200000 -a 3 -d - estuary.tar.xz.
```

Remplacer les morceaux `estuary.tar.xz.???` sous `assets/earth/pack/`. Le fichier `old.raw` fige uniquement la zone à réexaminer. Il contient les classes de l’ancienne planète au centre de 600 × 360 cellules d’une minute, depuis 75° O et 45° N, longitude croissante puis latitude croissante. La valeur 1 identifie l’ancien fond marin. La nouvelle rive provient des polygones. Le test C++ `tools/test_estuary.cpp` prend en argument le répertoire de l’atlas décompressé.

## Sources et attribution

- Ressources naturelles Canada, [Réseau hydro national](https://ftp.maps.canada.ca/pub/nrcan_rncan/vector/geobase_nhn_rhn/gdb_en/02/) et [Modèle numérique d’élévation du Canada](https://ftp.maps.canada.ca/pub/nrcan_rncan/elevation/cdem_mnec/). Contient de l’information autorisée en vertu de la [Licence du gouvernement ouvert – Canada](https://ouvert.canada.ca/fr/licence-du-gouvernement-ouvert-canada).
- © Gouvernement du Québec, ministère des Ressources naturelles et des Forêts, [Lidar – Modèles numériques](https://www.donneesquebec.ca/recherche/dataset/produits-derives-de-base-du-lidar), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/deed.fr). Extraits du modèle numérique de terrain, reprojetés, rééchantillonnés et quantifiés au décimètre.
- Référence du contrôle visuel uniquement, [ESA WorldCover 2021](https://esa-worldcover.org/), © ESA WorldCover project, données Copernicus Sentinel modifiées (2021) traitées par le consortium ESA WorldCover, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/deed.fr).
