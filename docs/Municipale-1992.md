# La pépine municipale de 1992

![Chargeuse-pelleteuse](Municipale-1992.png)

## Où la trouver

Sur `team/capacites`, lancer `pull_compile_run.bat` pour la première compilation VR, puis `run.bat`. À Montréal, partir du point d’arrivée vers le bassin. La machine est à 17 m devant et 6 m à droite du départ, entre la fosse de terre et le gros tas de gravelle. Les outils de rechange restent 4 m à droite du véhicule à son emplacement initial.

Les modes sur écran sont dans [team/multiplayer](https://github.com/Tabernacle666/PooLabVR/blob/team/multiplayer/docs/MULTIPLAYER.md), avec le menu habituel Solo et Split.

En VR, serrer une poignée près de la porte pour monter, puis les deux pour démarrer. Maintenir B pour descendre.

## Commandes

| Geste | Face au capot | Face à la rétro |
|---|---|---|
| B bref à l’arrêt | Pivoter le siège et sortir les pattes | Replier la rétro, remonter les pattes et revenir au volant |
| Gâchettes droite et gauche | Avancer et freiner ou reculer | Traction verrouillée |
| Stick gauche horizontal | Direction | Balayage de la tourelle |
| Stick gauche vertical | Baisser ou lever la niveleuse si installée | Allonger ou ramener le balancier |
| Stick droit vertical | Tirer pour monter, pousser pour descendre | Tirer pour lever la flèche, pousser pour creuser |
| Stick droit horizontal | À gauche pour caver, à droite pour vider ou orienter la lame | À gauche pour refermer le godet, à droite pour vider |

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

## Tranchée d’essai de Montréal

Depuis le départ à pied, viser 20 m à gauche et 28 m devant. Le panneau **EAU 2 M** se trouve à droite de la première rampe. Le bassin de lavage de 10 m de côté reste au centre de la cour. Un tas supplémentaire d’environ 72 m³ de sable se trouve à gauche du tronçon profond.

La tranchée mesure 30 m sur 5 m. Chaque rampe parcourt 10 m, avec des raccords arrondis et une pente moyenne de 20 %. Les 10 m centraux sont à 2 m sous le niveau initial. Le lit se compose de 18 cm de gravelle meuble sur 1,02 m de terre excavable. Chaque colonne de 10 cm de côté sert au contact, à l’excavation et au calcul de la capacité.

### Essais en casque

1. Descendre à pied, suivre le fond et regarder vers la surface. La hauteur de marche de 1,72 m place les yeux à 28 cm sous l’eau sur le plat. Observer la ligne d’eau en inclinant la tête à mi-immersion.
2. À pied, appuyer brièvement sur B pour prendre la pelle. Brasser avec la pointe, sans gâchette. Une pression de gâchette prélève jusqu’à 12 L. Viser le fond à portée pour extraire le lit, puis viser vers le bas pour déposer ou devant pour lancer.
3. Faire défiler les projecteurs dans l’ordre boue, neige, eau, mousse, sable. Le sable a une couleur ocre. Le projeter en travers de la tranchée, ou pousser le tas latéral avec la gratte du FourTrax ou la lame de la pépine. Construire un remblai assez large pour supporter le passage des roues.
4. Avec la pépine, avancer godet ouvert sous la surface en gardant les dents au-dessus du lit. Caver, lever, transporter, puis basculer pour vider. Le godet avant contient 890 L et la rétro 200 L. Sous l’eau, les dents peuvent aussi prélever les solides. Une charge d’eau compte pour 1 kg par litre.
5. Traverser dans l’axe avec le bras relevé. L’admission de la pépine est réglée à 2,58 m au-dessus du plan d’appui. Le VTT perd sa combustion si l’admission reste noyée plus de 0,42 s. L’effet est réversible une fois à l’air libre. Les volumes étanches et le temps de fuite de l’air sont des paramètres expérimentaux.

### Portée de la simulation

Les 200 m³ initiaux ont un niveau commun. Les prélèvements, apports, déblais et remblais modifient le bilan. Le surplus rejoint la couche d’eau superficielle sur les bords. Le remblai reste un ouvrage plein, sans vide sous le tablier. Il ne sépare pas encore le bassin en deux plans d’eau indépendants. Les véhicules sollicitent la portance, la traînée et les sillages, sans déplacement statique de leur volume dans le bilan du bassin.

Le rendu utilise la profondeur de scène de chaque œil. Les vaguelettes, les huit perturbations locales au maximum, l’absorption et les reflets sont analytiques. La caméra traverse la surface sans changement de scène. Les valeurs optiques et la tenue à 72 Hz restent à évaluer sur le casque.

Le test autonome `tools/test_yard_trench.cpp` prend en argument le répertoire des atlas décompressés. Il vérifie le profil, la marche, les deux godets, la pelle, les projecteurs, les lames, le débit volumique, la flottaison et la traversée de la pépine. Le test du passage émergé dépose un profil de sable connu puis vérifie sa hauteur après tassement.
