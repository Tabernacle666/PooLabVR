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

Le jeu déploie l’archive hors ligne. [L’index](../../assets/earth/visits/index.csv) fournit emprise, extrêmes, couverture des sources et empreinte de chaque grille. [Les crédits](../../assets/earth/README.md) accompagnent l’atlas. Montréal garde sa carte native. Érebus et Taylor gardent la couverture initiale faute de classes observées. Le modèle de surface peut inclure arbres et toits. La couverture guide les recettes existantes sans mesurer le sous-sol.

L’espacement de 50 m est celui du relief de PlanetSurface. Il est indépendant du pas de 10 cm du sol technique. Chaque grille est centrée géographiquement et corrigée en longitude selon sa latitude. Le relief rejoint celui du parent sur une minute d’arc en distance méridienne. Les classes du parent restent en place dans cette couronne. Les transitions de classe à l’intérieur peuvent rester visibles.

## Contrôles de cette passe

Le test vérifie les bords des 111 grilles et les arrivées à deux champs de vision sur les 112 sites. Les 48 configurations de test_earth_cut_load tiennent dans la réserve. À focale divisée par erreur égale à 3072, le Mont-Blanc passe de 889 865 à 1 063 601 triangles. Le maximum de la série reste à 1 993 413. Ces essais ne mesurent pas le temps GPU.

Comparer les captures en jeu seulement après validation du point de vue. Premiers repères photographiques à Yavapai Point vers le nord-ouest et sur la rive est de Horseshoe Bend vers l’ouest. Le second angle photographique plonge davantage que la vue horizontale. Vérifier le coude du fleuve, les strates, les limites d’eau et le ciel avant toute correction de palette. Au Niagara, la géométrie de la chute et l’eau restent à reprendre.
