# GT94 • Montréal – Vancouver

Étude A, biplace fastback avec pavillon en T. Prototype indépendant du jeu. Aucun chargement au départ de Montréal.

La coque est un volume unique, y compris jupes, épaules et pare-chocs. Dans Blender, « Volume de controle » conserve la cage éditable avant subdivision et découpe des passages. Vérifier les courbes en lumière rasante. Les trappes, les panneaux du toit et les vitres mobiles sont extraits de la surface. Le boîtier des phares suit la rotation de la trappe autour de son axe Y local entre 0 et 0,61 radian. Le reste du cockpit est une maquette, avec sept pictogrammes statiques.

Depuis la racine, dans un processus Blender séparé (le script crée une scène vide), choisir un chemin de sortie neuf.

```sh
blender -b -P tools/gt94/maquette.py -- GT94.blend render rear
blender -b -P tools/gt94/maquette.py -- GT94-R.blend rally up all render
g++ -std=c++20 tools/gt94/test.cpp -o test94
./test94
```

Blender 4.3. Les options rally et up sélectionnent les roues et la position initiale des phares. Sans option de vitrage tout est fermé. side ouvre les vitres, t-top retire les deux panneaux du toit, all combine les deux. render et rear calculent respectivement les vues avant et arrière. Empattement 2,48 m. Avant vers −X, conducteur côté −Y.

| Ensemble | Avant | Arrière | Finition |
|---|---|---|---|
| GT | 245/45 R17 sur 8,5J | 315/35 R17 sur 11J | bronze, boulons noirs |
| Rallye | 225/55 R16 sur 7,5J | 275/45 R16 sur 9,5J | blanc, cercle et boulons mauves |

## Interface et raccordement prévu

Trip.h est un prototype C++20 sans dépendance graphique. Le test utilise un tracé synthétique dans le repère de EarthGeo. Aucun branchement dans AppSession à ce stade.

- Passer à Console::Input les axes du stick gauche et l’état physique du bouton **A**. A valide sur le front montant. Une impulsion par sortie de zone neutre. Rangée haute météo, autopilote, horloge, vitres. Rangée basse secours, éclairage, roues. Un retour vrai demande un secours ponctuel. Aucun clic de stick dans cette interface. Les clics restent disponibles pour les commandes de session, la vue ou le recentrage. Réserver le stick droit au regard en vues intérieure et extérieure. Une main pilote par variation angulaire autour du moyeu, deux par la ligne des poignées. Recaler sans saut à chaque changement de prise.
- La tuile vitres suit NONE → SIDE → T-TOP → ALL → NONE. SidesOpen et RoofOpen décodent le choix. Passer Glass() au V8 pour conserver la transition sonore.
- Pour le secours, calculer NearestStation sur Canada::Spine() et la position relative au centre de la planète. RightLane donne le point de surface et la direction croissante. Ajouter la hauteur du véhicule, valider le dégagement, remettre les vitesses à zéro et réinitialiser Trip. La recherche complète est réservée au secours.
- Pour la navigation, utiliser Canada::At en conduite sur route. Distance restante en mètres égale à Spine().back().station moins la station courante. Sample reçoit la progression signée sans téléportation et le temps de conduite réel en secondes, indépendant de l’horloge météo. Hours non fini signifie afficher des tirets. Pour la carte, projeter les prochains points dans le repère horizontal de la voiture, indépendamment du regard.
- Utiliser Command pour obtenir la consigne mécanique et le facteur de déplacement. OFF, 100, 400 et 800 correspondent à arrêt de l’assistance, vitesse normale, ×4 et ×8. La consigne mécanique reste à 100 km/h en croisière. TargetKmh exprime uniquement la progression effective sur la carte. Ne jamais multiplier le régime, la fréquence audio ou la cadence de simulation. Le frein et la reprise du volant annulent la commande. Le suivi de voie reste à raccorder.
- Le CRT reste utilisable en mode instruments éteints. Blackout vise les sources du monde, les phares ont leur commande indépendante. Le changement de roues attend l'arrêt. Prévoir essuie-glaces automatiques, désembuage et réglage d'intensité de nuit.

## Cibles sonores et mécaniques à essayer dans le jeu

V8 atmosphérique 3,5 l à vilebrequin plat en position centrale avant, propulsion, boîte six rapports et pont arrière. Ralenti demandé 550 tr/min à chaud, inertie faible, couple disponible tôt puis seconde poussée en haut. Cible 365 N·m à 6000, 350 à 8250, zone rouge 8500, coupure progressive puis limite à 8800. Distinguer vitesse de montée à vide et régime en charge. Deux lignes séparées, ratés occasionnels au lever de pied. Reprendre le calibrage audio du parc après mesure.

Dehors, pneus selon surface, gomme et vitesse, souffle aérodynamique, pluie et échappements. Dedans, amortir les aigus et les résonances soutenues, garder les transitoires utiles de perte d'adhérence. Impacts localisés sur le T-top et les vitres selon vent relatif, ruissellement selon gravité et écoulement d'air. Tester sur un trajet prolongé.

## Écouter le V8

V8.h calcule les deux bancs à partir d’une phase commune. L’admission réagit immédiatement à la détente, la pression décroît avec une constante voisine de 95 ms. Le frein moteur maintient des impulsions plus irrégulières. La charge résiduelle et les retours dans chaque ligne alimentent les ratés transitoires. L’état des filtres est conservé dans les reprises.

```sh
g++ -std=c++20 -O2 listen.cpp -o listen
./listen demo.pcm
ffmpeg -f s16le -ar 48000 -ac 2 -i demo.pcm GT94-V8.wav
```

Exécuter ces trois commandes dans tools/gt94. Essai synthétique de 17 s avec régime imposé. Extérieur jusqu’à 9,7 s, intérieur fermé jusqu’à 12 s, puis ouvert. Les pneus, la pluie et l’aérodynamique sont exclus de cet essai.
