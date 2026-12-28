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

Le bouton Arrêter et garder conserve les tuiles terminées pour la compilation suivante. Annuler, Échap ou la fermeture de la fenêtre suppriment le nouveau fichier partiel. Une ancienne archive reste disponible pendant la conversion. En cas d’erreur, la fenêtre propose de garder le travail terminé.

### Transfert et disque

Le PC demande le relief au dépôt public copernicus-dem-30m.s3.amazonaws.com et la couverture à esa-worldcover.s3.eu-central-1.amazonaws.com. Chaque empreinte WorldCover de 3° regroupe au plus neuf fichiers de relief de 1°. Les requêtes se chevauchent dans un même processus avec une connexion par fichier de l’empreinte. Une empreinte peut être préchargée pendant le traitement de la précédente. Le débit affiché en Mo/s et en Mbit/s cumule les données reçues. Il dépend aussi des serveurs et du réseau.

Le rééchantillonnage des GeoTIFF se fait sur CPU avec les mêmes conventions qu’avant. Les sources restent en mémoire. Un seul flux écrit les tuiles compressées. Les téléchargements ne peuvent pas prendre plus d’une empreinte d’avance sur le traitement en cours. Aucune limite de débit configurée. La progression se calcule sur les cellules validées.

### Stockage et lecture

Le dossier `.oasis-local/world50` de la branche contient l’archive et l’environnement Python. Le jeu lit le chemin enregistré dans `earth/world50.path`. Une archive Z3 terminée est réutilisée. Une Z2 complète se convertit localement sans récupérer les rasters ni installer les modules cartographiques. Une ancienne Z2 partielle encore présente fournit ses tuiles complètes avant le téléchargement des tuiles manquantes. La copie source et le nouveau fichier compressé coexistent jusqu’à la publication par remplacement atomique. Il faut donc de l’espace disponible pour la nouvelle archive. Aucune copie brute mondiale n’est écrite.

Chaque bloc de 128 × 128 ou de dimensions plus petites en bordure utilise une grille initiale de huit pas, complétée par la dernière ligne et la dernière colonne. Le GPU prédit les niveaux de quatre, deux et un pas avec interpolation entière et conserve tous les écarts. Le premier octet du flux d’altitudes décrit le mode sur deux bits, la couverture uniforme sur un bit et la largeur des plans de bits sur cinq bits. Le compilateur choisit le plus court des quatre flux sans perte par bloc. Les modes 0 à 3 correspondent respectivement aux plans de bits compressés ou littéraux, aux écarts signés compressés et aux deux octets ZigZag séparés puis compressés. Une classe WorldCover uniforme prend un octet. L’index des blocs conserve position, longueurs et CRC32.

CMake récupère les paquets NVIDIA épinglés. NVRTC compile les noyaux au moment de construire OASIS. Avant le premier transfert mondial, World50Check vérifie sur le GPU les quatre modes, la conversion Z2, les bords et un lot de blocs mixtes. CUDA et nvCOMP compressent par lots de la taille d’une tuile. En jeu le GPU décompresse les blocs à la demande. Le cache en mémoire vive reste partagé par le terrain et les contacts et répond à la pression mémoire Windows. Le lecteur accepte aussi les archives Z2 et le format brut historique.
