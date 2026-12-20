# GT94 • Montréal – Vancouver

Étude A, biplace fastback avec pavillon en T. Prototype indépendant du jeu. Aucun chargement au départ de Montréal. Deux autres pistes restent ouvertes, B à contreforts et lunette verticale, C à coffre marqué et persiennes.

Depuis la racine, dans un processus Blender séparé (le script crée une scène vide), choisir un chemin de sortie neuf.

```sh
blender -b -P tools/gt94/maquette.py -- GT94.blend render
blender -b -P tools/gt94/maquette.py -- GT94-R.blend rally up render
g++ -std=c++20 tools/gt94/test.cpp -o test94
./test94
```

Blender 4.3. Les deux commutateurs rally et up sont indépendants. Maquette de volumes, roues, vitrages, phares et encombrement des sièges. Les rectangles du CRT réservent la place des six pictogrammes. À finir avant export MG2, notamment raccords de surface, passages, coutures, trappes articulées, instrumentation et matériaux. Empattement 2,48 m. Avant vers −X, conducteur côté −Y.

| Ensemble | Avant | Arrière | Finition |
|---|---|---|---|
| GT | 245/45 R17 sur 8,5J | 315/35 R17 sur 11J | bronze, boulons noirs |
| Rallye | 225/55 R16 sur 7,5J | 275/45 R16 sur 9,5J | blanc, cercle et boulons mauves |

## Interface et raccordement prévu

Trip.h est un prototype C++20 sans dépendance graphique. Le test utilise un tracé synthétique dans le repère de EarthGeo. Aucun branchement dans AppSession à ce stade.

- Lire Console::Input avec le stick gauche et le bouton Options par niveau. Une impulsion par sortie de zone neutre. Première rangée météo, autopilote, horloge. Seconde rangée secours, éclairage, roues. Un retour vrai demande un secours ponctuel. Garder le rappel existant au clic du stick distinct. Réserver le stick droit au regard en vues intérieure et extérieure, V pour la bascule existante. Une main pilote par variation angulaire autour du moyeu, deux par la ligne des poignées. Recaler sans saut à chaque changement de prise.
- Pour le secours, calculer NearestStation sur Canada::Spine() et la position relative au centre de la planète. RightLane donne le point de surface et la direction croissante. Ajouter la hauteur du véhicule, valider le dégagement, remettre les vitesses à zéro et réinitialiser Trip. La recherche complète est réservée au secours.
- Pour la navigation, utiliser Canada::At en conduite sur route. Distance restante en mètres égale à Spine().back().station moins la station courante. Sample reçoit la progression signée sans téléportation et le temps de conduite réel en secondes, indépendant de l’horloge météo. Hours non fini signifie afficher des tirets. Pour la carte, projeter les prochains points dans le repère horizontal de la voiture, indépendamment du regard.
- TargetKmh fournit une consigne avec freinage terminal. Il reste à réaliser le suivi de trajectoire, la limitation par courbure, la détection des obstacles et la reprise manuelle dans le jeu. 400 et 800 sont des modes de traversée fictifs. À 800, avancer de 3,09 m par image à 72 Hz exige un balayage continu. Préparer la route en amont.
- Le CRT reste utilisable en mode instruments éteints. Blackout vise les sources du monde, les phares ont leur commande indépendante. Le changement de roues attend l'arrêt. Prévoir essuie-glaces automatiques, désembuage et réglage d'intensité de nuit.

## Cibles sonores et mécaniques à essayer dans le jeu

V8 atmosphérique 3,5 l à vilebrequin plat en position centrale avant, propulsion, boîte six rapports et pont arrière. Ralenti demandé 550 tr/min à chaud, inertie faible, couple disponible tôt puis seconde poussée en haut. Cible 365 N·m à 6000, 350 à 8250, zone rouge 8500, coupure progressive puis limite à 8800. Distinguer vitesse de montée à vide et régime en charge. Deux lignes séparées, ratés occasionnels au lever de pied. Reprendre le calibrage audio du parc après mesure.

Dehors, pneus selon surface, gomme et vitesse, souffle aérodynamique, pluie et échappements. Dedans, amortir les aigus et les résonances soutenues, garder les transitoires utiles de perte d'adhérence. Impacts localisés sur le T-top et les vitres selon vent relatif, ruissellement selon gravité et écoulement d'air. Tester sur un trajet prolongé.
