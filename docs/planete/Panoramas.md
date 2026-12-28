# Panoramas de Planète

## Relire les vues

[Les 224 relevés](panoramas.csv) comparent les deux atlas avec les mêmes nouveaux cadrages par défaut. Les sept caméras qui auraient été sous le sol de l’ancien atlas sont relevées pour la première passe (raised_m). Les azimuts sont en degrés depuis le nord vrai, positifs vers l’est. Les vues personnelles sont ignorées par cet outil et conservées en jeu.

Depuis la racine, utiliser deux répertoires d’atlas déployés identiques dont seul APRES contient visits.bin.

```sh
g++ -std=c++20 -O3 -Isrc/core tools/test_earth_panorama.cpp -o test-panorama
./test-panorama APRES
g++ -std=c++20 -O3 -fopenmp -Isrc/core tools/render_visit_cpu.cpp -o render
./render APRES AVANT SORTIE
./render APRES AVANT EXTRAIT GRAND_CANYON HORSESHOE_BEND
```

Le rendu CPU 864 × 576 à 90° reprend la sélection, la déformation et la découpe des matériaux du moteur. L’éclairage et la palette de diagnostic sont propres à cet outil. Les images n’évaluent ni le rendu DXR ni les bâtiments, la végétation, les animaux, les cascades animées ou la météo.

## Refaire les cartes

```sh
python -m pip install requests numpy scipy tifffile imagecodecs
VISIT_CACHE=/tmp/oasis-visit-cache python tools/bake_visit_sources.py
```

Le jeu déploie l’archive hors ligne. [L’index](../../assets/earth/visits/index.csv) fournit emprise, extrêmes, couverture des sources et empreinte de chaque grille. [Les crédits](../../assets/earth/README.md) accompagnent l’atlas. Montréal suit la même règle que les autres destinations. Érebus et Taylor gardent la couverture initiale faute de classes observées. Le modèle de surface peut inclure arbres et toits. La couverture guide les recettes existantes sans mesurer le sous-sol.

L’espacement de 50 m est celui du relief de PlanetSurface. Il est indépendant du pas de 10 cm du sol technique. Chaque grille est centrée géographiquement et corrigée en longitude selon sa latitude. Le relief rejoint celui du parent sur une minute d’arc en distance méridienne. Les classes du parent restent en place dans cette couronne. Les transitions de classe à l’intérieur peuvent rester visibles.

## Historique des contrôles avant l’extension mondiale

Le test initial vérifiait les bords des 111 grilles et les arrivées à deux champs de vision sur les 112 sites. Les 48 configurations de test_earth_cut_load tiennent dans la réserve. À focale divisée par erreur égale à 3072, le Mont-Blanc passe de 889 865 à 1 063 601 triangles. Le maximum de la série reste à 1 993 413. Ces essais ne mesurent pas le temps GPU.

Comparer les captures en jeu seulement après validation du point de vue. Premiers repères photographiques à Yavapai Point vers le nord-ouest et sur la rive est de Horseshoe Bend vers l’ouest. Le second angle photographique plonge davantage que la vue horizontale. Vérifier le coude du fleuve, les strates, les limites d’eau et le ciel avant toute correction de palette. Au Niagara, la géométrie de la chute et l’eau restent à reprendre.

## Relief mondial à 50 m

Dans le lanceur, compiler Planète Visites. La première compilation prépare automatiquement le catalogue Copernicus GLO-30 et ESA WorldCover. Chaque carte couvre un degré avec un nombre de colonnes adapté à la latitude. L’interpolation se poursuit au changement de date. Montréal suit les mêmes règles de relief et de sol.

Une fenêtre séparée indique les tuiles terminées, le téléchargement, l’espace libre, la taille écrite et une estimation du temps restant. Le pourcentage est pondéré par le nombre de cellules. Les estimations varient avec le relief, la latitude et le débit réseau. Les sources téléchargées peuvent représenter beaucoup plus que la taille finale. Le premier passage requiert Python 3 avec Tk et le lanceur py sur Windows.

Le bouton Annuler, Échap et la fermeture de la fenêtre arrêtent la préparation et suppriment le fichier partiel. La compilation peut se terminer avec l’atlas de base et ses 112 visites. Une compilation ultérieure relance la préparation si nécessaire. En cas d’erreur réseau, la fenêtre propose de garder les tuiles terminées pour reprendre à la prochaine compilation.

### Stockage et lecture

Le dossier `.oasis-local/world50` de la branche contient l’archive et l’environnement Python. Le jeu lit le chemin enregistré dans `earth/world50.path`. Les compilations suivantes réutilisent une archive terminée. Le fichier brut mondial n’est jamais produit. Une ancienne archive brute éventuelle reste intacte.

Chaque bloc de 128 × 128 cellules (ou le reste aux bords) stocke deux flux DEFLATE sans enveloppe zlib. Les altitudes en mètres signés sont codées par différences le long de chaque ligne. Les classes WorldCover conservent leur octet. L’index contient position, longueurs et CRC32. Seule la fin valide de l’archive autorise la publication.

La compilation récupère les dépendances NVIDIA épinglées et vérifie un aller-retour sur le GPU avant le téléchargement mondial. En jeu, nvCOMP décompresse les deux flux sur CUDA et un noyau GPU reconstruit les hauteurs. Le moteur récupère les blocs à la demande en mémoire vive pour le terrain et les contacts. Les lectures voisines réutilisent le bloc et le cache répond au signal de pression mémoire de Windows. Les outils de diagnostic portables sans CUDA peuvent toujours utiliser les données historiques.
