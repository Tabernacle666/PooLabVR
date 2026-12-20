# Souffleuse Berco 48 po · FourTrax de Montréal

[Modèle Blender et repères](CAPACITES_BERCOMAC_BLENDER.md) · [Banc avec sol planétaire](../tools/test_berco48.cpp) · [Berco48-GX390.mp3](Berco48-GX390.mp3)

## Première passe

Au départ de Montréal, assis sur le FourTrax, relâcher **B** après un appui bref. La Berco est la plus proche. Le GX390 démarre au ralenti avec la tête levée. Descendre la tête avec le bouton gauche qui commande la gratte. Avancer en première sur le bord d’un tas pour entendre la reprise, puis engager toute la largeur. Pour tester le mélange, déposer de la boue sur la neige avec le projecteur et passer à cheval sur les deux matières.

| Commande | Effet |
|---|---|
| Gâchette droite | Accélérer en marche avant. En reculant, freiner puis passer par le neutre pendant 125 ms avant la première |
| Gâchette gauche | Freiner. Maintenir à l’arrêt pour passer par le neutre pendant 325 ms puis doser le recul |
| Frein arrière | Freiner sans demander le recul |
| Stick droit | Orienter la caméra en vue à la troisième personne, même avec la Berco |
| B bref | Accrocher l’outil le plus proche ou déposer l’outil actif sur place |
| Stick gauche incliné pendant le relâchement de B, sans outil | Choisir la gratte à gauche, la Berco à droite |
| Bouton de relevage gauche | Monter ou descendre l’outil |
| Stick gauche avec la Berco | Orienter la chute de 105° à gauche à 105° à droite et régler l’élévation entre 12° et 75°. Départ à 45° vers la droite et 45° vers le haut |
| B maintenu | Sortir du véhicule |
| B bref à pied | Prendre ou ranger la pelle |
| Gâchette droite avec la pelle | Viser le tas ou l’eau et presser pour charger jusqu’à 12 L. Relâcher puis presser à nouveau pour lancer. Viser presque à la verticale vers le bas pour déposer |
| Sélecteur de l’outil droit à pied, pelle rangée | Après le projecteur de boue viennent la neige, l’eau et la mousse verte. Chaque tir apporte quatre paquets de 8 L |

La boîte automatique conserve la clutch centrifuge et ses temps de reprise. Elle part en première et utilise la gamme courte lorsque la tête force à basse vitesse. Relâcher la gâchette pendant le passage au neutre annule la demande. Le stick gauche retrouve aussi la commande de caméra au dételage. Le retour à l’origine remet les deux outils à leur place. Les déformations restent dans la session.

## Du bord d’attaque à la retombée

[Berco48.h](../src/app/Berco48.h) échantillonne la bande de coupe de 1,2192 m au pas physique de 120 Hz. La matière disponible, sa densité, sa cohésion et le régime des arbres limitent la prise. La rangée arrière est vidée en priorité. La distance encore disponible sous la tarière et le temps pour finir la coupe limitent l’avance sans verrouiller les roues ni bloquer le recul. Sur le tarmac, les patins suivent jusqu’à 15 mm de dévers. Les flancs du tas peuvent toujours s’affaisser. La masse estimée de 103 kg, le poids à l’attache, la résistance de coupe et la réaction du jet chargent le FourTrax. Le moteur auxiliaire entraîne les outils indépendamment des roues.

Chaque prélèvement conserve les fractions de matière pondérées par volume. Le premier paquet part immédiatement. En continu, cinq pas alimentent un paquet à 24 Hz. Le dernier paquet part dès la fin de la prise. Une interruption rend le reliquat à sa région source. Les paquets en vol suivent la balistique du sol technique et déposent leur volume, y compris aux frontières de régions. Hors sol récepteur, le volume revient à la dernière cellule valide.

La tarière arrache la tourbe et la mousse. La densité et le travail de coupe diffèrent entre les deux. L’eau charge le rotor sans opposer de butée solide à la lame. À la retombée, la fraction liquide s’étale de cellule en cellule sur le lit solide. Seul le voisinage perturbé travaille à 24 Hz. Les échanges s’arrêtent sous 5 mm de différence de niveau ou si les deux cellules portent moins de 1 mm d’eau. Ce modèle local de surface libre ne simule ni les vagues ni les écoulements entre régions.

Le rendu répartit 64 grains par paquet entre la neige, les gouttes et les autres matières de teinte pondérée. À l’impact, une couronne de particules repart dans toutes les directions selon la vitesse et le volume du paquet. Les nuages de 24 grains à la tarière, à la turbine et au bec gardent le même mélange. Les rides partent de l’impact et des contacts des pneus dans l’eau, même sans outil. Ces effets ne créent aucun volume.

## Essai de brèche

Sur le tarmac au sud du bassin, former un anneau d’environ 2 m de diamètre avec le Mudgun. Verser six tirs de Watergun au centre (192 L), laisser reposer et ouvrir le côté bas à la pelle. Enlever toute l’épaisseur du bourrelet. Une pelle de boue sèche suffit à réveiller l’eau adjacente si elle ouvre un passage. Recommencer en creusant une rigole dans un dépôt de terre en aval.

La pente géographique est interpolée entre les quatre coins de chaque tuile de 2 m. Les ornières, trous et levées gardent la résolution de 10 cm. MT2 ne traite que les cellules réveillées. Les arrivées, retraits et mouvements de niveau d’au moins 6 mm alimentent les mêmes triangles MG2 que le sol. Un octet combine recette du fond et profondeur optique. La transparence est simulée par la teinte du fond sous les reflets existants.

Dès 5 mm d’eau, la fraction de sable ou de terre sèche de la couche exposée devient de la boue amusante. Le tapis de racines, s’il existe, garde son épaisseur et sa couverture. Sa rigidité tombe à 48 % et son travail de rupture à 65 %. Ce réglage de jeu persiste dans la session sans minuterie de séchage. La gravelle et le tarmac restent intacts.

Le [banc hors rendu](../tools/test_water_soil.cpp) ouvre une brèche de 80 cm dans un réservoir de 4 × 5 m rempli sur 60 cm. Il vérifie la mise en veille, la reprise par la rive sèche, la portance sous la pelouse, le volume et la portée dans une ornière. La piscine appartient au banc uniquement.

## GX390

Le régulateur vise 1 400 tr/min à vide et 2 200 tr/min au travail. Le papillon, la charge du cylindre, le vilebrequin, la turbine et la tarière réagissent avec des retards distincts. Les supports oscillent avec la décélération et les hausses de charge. La reprise comporte une brève surconsigne variable. Quand la matière s’accumule, le brassage supplémentaire absorbe du couple. À pleine ouverture, le régime s’équilibre autour de 1 900 tr/min. Le débit et la portée diminuent. La tarière continue de vider la face même si le VTT est arrêté. Un raté coupe le couple sur un cycle et commande une coupure d’allumage au synthétiseur.

La turbine tourne à 40 % du régime moteur en régime établi. Le rapport de tarière de 1 pour 5 est une hypothèse de simulation. Les inerties, le débit, la masse et le réglage acoustique sont des estimations de jeu. Le [manuel Honda de 1990](https://www.pressurewashersdirect.com/manuals/hondagx240_gx270_gx340_gx390manual_secured.pdf) sert de référence au moteur. Le montage précis du GX390 sur cette 48 po reste un choix OASIS.

Le gain de combustion du GX390 augmente de 3 dB sur toute la plage avant limitation. Le gain du souffle reste indépendant. La rotation du bec, le déflecteur et le relevage ont des sons électriques distincts pilotés par leur vitesse réelle. La fréquence change selon le sens et le son s’éteint en butée. Les impacts de roche dépendent du volume de gravelle ou de terre sèche avalé. Le FourTrax donne un toc et une brève impulsion dans les manettes lors d’un changement de rapport. La Berco produit un grondement et une vibration de faible priorité.

Dans l’extrait mono de 20 s, écouter la rotation dans les deux sens de 1 à 3 s, le déflecteur de 3 à 5 s, puis la descente. La neige entre à 6 s, la gravelle à 10 s. La charge baisse à 15 s avant le retour au ralenti à 17 s. Le FourTrax est coupé dans cet extrait.

## Réglages

- Dans [FourTraxAutomatic](../src/app/VehicleFourTraxDynamics.h), régler les délais au neutre avec `reverseDelay` et `forwardDelay` en secondes.
- Dans [BercoMotor](../src/app/Berco48.h), `packStartS` et `packFullS` règlent les seuils de saturation en secondes de matière accumulée au débit nominal. `packRiseS` et `packReleaseS` règlent les temps de réponse. `packedRpm` règle le point de référence du couple résistant et `packedFeedLoss` la réduction supplémentaire du débit.
- Dans [VehicleEngineDsp.cpp](../src/app/VehicleEngineDsp.cpp), `GX390Volume` emploie la courbe à trois points du Big Red pour le moteur seul. Le gain du souffle reste indépendant.

## Vérifications

Depuis la racine du dépôt, avec un atlas local déjà extrait dans le répertoire indiqué par ATLAS, lancer le banc avec les assertions actives.

```sh
g++ -std=c++20 -O2 tools/test_water_soil.cpp -o water && ./water
g++ -std=c++20 -O2 tools/test_berco48.cpp src/app/VehicleEngineDsp.cpp -o berco48
./berco48 "$ATLAS"
```

Le banc vérifie la réponse du régulateur, les ratés, les secousses, le retard des arbres, le niveau audio à régime égal, la résistance de quatre tas, les frontières, le mélange et la conservation jusqu’au repos. En casque, vérifier en particulier le relevage sous tension, la concordance du bec et du jet dans les deux yeux, le mélange sonore avec le VTT et le temps GPU pendant une passe complète.
