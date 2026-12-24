# RoadTrip94 • Sept-Îles à Montréal

Extraire le ZIP à la racine d’une copie propre de `team/capacites` à la révision `bbd960c`, puis recompiler normalement. Les rives sont incluses. La compilation prépare dans `earth` le tracé `road94.nrn`, son profil `road94.bin` et les rives `estuary.bin`. Seul le mode RoadTrip charge ce couple tracé et profil.

## Portée

Le tracé contemporain de `tools/CookCanada.py` est figé avec son profil pour garder les mêmes coordonnées et jonctions. Le décor 1994 ne garantit pas un tracé de 1994. Le nouveau profil finit au km 900,644. La suite conserve les altitudes et les ouvrages de la version du réseau incluse. La route conserve les matériaux du sol technique et le système de contact existant.

Le réseau routier national donne 132 groupes de ponts. Deux morceaux du pont Charles-De Gaulle sont réunis. Les deux traversées ajoutées sont celles de Longue-Rive (MTMD 15705) et du pont du Repos à Québec. Total de 133 groupes, viaducs compris. Le seul tunnel est celui de Franquelin. Le traversier de Tadoussac conserve sa liaison. Les limites des ouvrages suivent les sommets de l’axe routier et les rives échantillonnées. Les dimensions exactes des ouvrages réels restent inconnues.

Le relevé lit la planète sans index routier. Il échantillonne l’axe et les bords tous les 4 m et ajoute deux mesures à 32 m de chaque côté aux sommets du tracé. Sur les ouvrages, le profil du lit ou du toit conserve aussi les mesures intermédiaires. Les altitudes entre les mesures sont interpolées. La formation utilise les talus du moteur et rejoint le relief à 48 m de l’axe en section courante. Des coupes importantes subsistent, notamment vers le km 190.

Le calcul hors jeu minimise les écarts quadratiques pondérés par la longueur. Les hypothèses de conception sont une pente maximale de 6 %, des courbes verticales K 36 et 32, une chaussée au moins 1,80 m au-dessus du lit et de l’eau aux points contrôlés, et une couverture jusqu’à 8,65 m au minimum au-dessus de la chaussée du tunnel. Les 46 croisements avec des axes routiers ou ferroviaires dans `crossings.csv` utilisent un écart de 5 m entre la chaussée et le sol. Ces écarts incluent l’épaisseur de la structure. Le contrôle CPU ne mesure ni la fréquence VR ni les coutures visibles.

## Reproduction facultative

Depuis la racine avec un répertoire `earth` déjà préparé, C++20, NumPy, SciPy et Clarabel 0.11.1. Le jeu ne lance aucun de ces outils.

```sh
g++ -std=c++20 -O3 -fopenmp -Isrc/core -Isrc/app tools/road94/survey.cpp -o survey
./survey earth earth/road94.nrn survey.bin
python tools/road94/profile.py earth/road94.nrn survey.bin profil.bin
g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/road94/check.cpp -o check
./check earth earth/road94.nrn profil.bin
```

Sources du tracé et du relief dans `tools/CookCanada.py` et `tools/CanadaElevation.py`. Rives et limites de résolution dans `assets/earth/StLawrence.md`. Contient de l’information visée par la Licence du gouvernement ouvert – Canada, dont le Réseau routier national de GéoBase (3d282116-e556-400c-9306-ca1a3cada77f).
