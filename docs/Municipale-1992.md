# La pépine municipale de 1992

![Chargeuse-pelleteuse](Municipale-1992.png)

## Où la trouver

Sur `team/capacites`, lancer `pull_compile_run.bat` pour la première compilation VR, puis `run.bat`. À Montréal, partir du point d’arrivée vers le bassin. La machine est à 17 m devant et 6 m à droite du départ, entre la fosse de terre et le gros tas de gravelle. Les outils de rechange restent 4 m à droite du véhicule à son emplacement initial.

Pour l’essai à la manette sur écran, utiliser `municipal-flat.bat build` la première fois, puis `municipal-flat.bat`. Ce mode solo commence directement au volant. Appuyer deux fois sur Retour pour quitter. En VR, serrer une poignée près de la porte pour monter, puis les deux pour démarrer. Maintenir B pour descendre.

## Commandes

| Geste | Face au capot | Face à la rétro |
|---|---|---|
| B bref à l’arrêt | Pivoter le siège et sortir les pattes | Replier la rétro, remonter les pattes et revenir au volant |
| Gâchettes droite et gauche | Avancer et freiner ou reculer | Traction verrouillée |
| Stick gauche horizontal | Direction | Balayage de la tourelle |
| Stick gauche vertical | Baisser ou lever la niveleuse si installée | Allonger ou ramener le balancier |
| Stick droit vertical | Tirer pour monter, pousser pour descendre | Tirer pour lever la flèche, pousser pour creuser |
| Stick droit horizontal | À gauche pour caver, à droite pour vider ou orienter la lame | À gauche pour refermer le godet, à droite pour vider |
| RB et stick droit sur écran | Regarder autour de soi | Regarder dans la fouille |

Le changement de poste exige l’arrêt. La conduite reste verrouillée pendant le pivotement et le repli. La rétro attend l’appui des deux patins. Si un patin est dans le vide, revenir au volant et se repositionner.

- Appuyer sur X avec le stick gauche à gauche, au centre ou à droite pour basculer respectivement les blocages avant, central et arrière. Ils sont ouverts au départ.
- X avec le stick gauche vers le haut échange le godet avant et la lame orientable. Le bras doit être bas et le godet vide.
- X avec le stick gauche vers le bas échange tout le module arrière, pattes incluses, contre la niveleuse à dents. Revenir au poste avant, godet vide et bras replié.
- Les deux échanges demandent de s’arrêter à moins de 1,75 m du stationnement initial, aligné vers le tas. Le poste arrière est indisponible avec la niveleuse.
- A commande l’essuie-glace. A avec le stick gauche à gauche ou à droite ouvre ou ferme la porte correspondante. A avec le stick vers le bas commande la vitre arrière.

![Cabine](Cabine-1992.png)

## Référence et écarts

Les [photos et tableaux Case 580 Super K Turbo](https://static.bidadoo.com/PDF/Case/Case%20580%20Super%20K%20Backhoe%20Loader.pdf) ont servi de référence. La Municipale est une interprétation originale. Les trois blocages indépendants, les attaches interchangeables et les commandes combinées sont propres à OASIS. Aucun cendrier n’a pu être identifié sur la documentation consultée.

Le chargeur emporte 0,89 m³ et sa limite nominale est de 2 495 kg. La masse calculée dépend des fractions de matière réellement extraites. Le moment stabilisant limite aussi la charge quand la rétro est remplacée par la niveleuse. Le godet arrière de 61 cm emporte 0,20 m³ dans cette configuration. La portée verticale théorique sous le sol est de 4,35 m. La fosse est amorcée à 1,65 m dans 4,60 m de matériau et le tas de gravelle a un rayon de 5,30 m pour une hauteur nominale de 3,65 m.

La simulation emploie les quatre réactions des pneus, la portance du sol natif, la charge des godets et deux appuis indépendants. Elle modélise la déformation des flancs par une raideur équivalente. Le roulis et le tangage suivent ces appuis sans ressort de suspension. Il reste des approximations, notamment la stabilité au renversement, les collisions des bras avec les objets, le mouvement des flexibles et la déformation locale du caoutchouc. L’excavation agit sur les colonnes de 10 cm et le déversement redistribue la charge au sol sous les dents. Le déplacement de cet engin est limité à la zone technique de Montréal.

![Rétro et stabilisateurs](Retro-1992.png)

## Sources et vérification

Le [fichier Blender](../patches/Municipale-1992.blend) contient les pivots rigides du modèle, les deux outils de réserve et les volumes de remplissage. Les mouvements sont pilotés par le jeu. Pour régénérer le modèle avec Blender 4.3, lancer `blender -b -t 6 -P tools/municipal_blender.py -- sortie`. Le lanceur lit [Municipal-1992.zip](../patches/Municipal-1992.zip).

L’[extrait sonore](Municipale-1992.mp3) est une synthèse de VehicleEngineDsp avec un profil quatre cylindres turbo de 3,9 L. Il enchaîne ralenti, accélération, décélération, pompe en charge puis soupape en butée. La forme des conduits, le temps de réponse des distributeurs et les gains sont des réglages de simulation. L’extrait est produit hors jeu.

Tests CPU depuis la racine du dépôt, avec l’atlas Terre extrait dans le dossier indiqué par ATLAS.

```sh
g++ -std=c++20 -O2 tools/test_municipal.cpp src/app/VehicleEngineDsp.cpp -o municipal
./municipal "$ATLAS"
g++ -std=c++20 -O2 tools/test_handling_yard.cpp -o yard
./yard "$ATLAS"
```
