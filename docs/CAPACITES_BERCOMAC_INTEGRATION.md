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

La boîte automatique conserve la clutch centrifuge et ses temps de reprise. Elle part en première et utilise la gamme courte lorsque la tête force à basse vitesse. Relâcher la gâchette pendant le passage au neutre annule la demande. Le stick gauche retrouve aussi la commande de caméra au dételage. Le retour à l’origine remet les deux outils à leur place. Les déformations restent dans la session.

## Du bord d’attaque à la retombée

[Berco48.h](../src/app/Berco48.h) échantillonne la bande de coupe de 1,2192 m au pas physique de 120 Hz. La matière disponible, sa densité, sa cohésion et le régime des arbres limitent la prise. La rangée arrière est vidée en priorité. La distance encore disponible sous la tarière et le temps pour finir la coupe limitent l’avance sans verrouiller les roues ni bloquer le recul. Sur le tarmac, les patins suivent jusqu’à 15 mm de dévers. Les flancs du tas peuvent toujours s’affaisser. La masse estimée de 103 kg, le poids à l’attache, la résistance de coupe et la réaction du jet chargent le FourTrax. Le moteur auxiliaire entraîne les outils indépendamment des roues.

Chaque prélèvement conserve les fractions de matière pondérées par volume. Le premier paquet part immédiatement. En continu, cinq pas alimentent un paquet à 24 Hz. Le dernier paquet part dès la fin de la prise. Une interruption rend le reliquat à sa région source. Les paquets en vol suivent la balistique du sol technique et déposent leur volume, y compris aux frontières de régions. Hors sol récepteur, le volume revient à la dernière cellule valide.

Le rendu répartit 64 grains par paquet entre la neige et les autres matières, dont les teintes sont pondérées. Les nuages de 24 grains à la tarière, à la turbine, au bec et au contact du sol utilisent les mêmes fractions. Ils ne créent aucun volume supplémentaire. Le sol conserve la composition même lorsque son matériau de surface est affiché selon la composante dominante.

## GX390

Le régulateur vise 1 400 tr/min à vide et 2 200 tr/min au travail. Le papillon, la charge du cylindre, le vilebrequin, la turbine et la tarière réagissent avec des retards distincts. Les supports oscillent avec la décélération et les hausses de charge. La reprise comporte une brève surconsigne variable. Quand la matière s’accumule, le brassage supplémentaire absorbe du couple. À pleine ouverture, le régime s’équilibre autour de 1 900 tr/min. Le débit et la portée diminuent. La tarière continue de vider la face même si le VTT est arrêté. Un raté coupe le couple sur un cycle et commande une coupure d’allumage au synthétiseur.

La turbine tourne à 40 % du régime moteur en régime établi. Le rapport de tarière de 1 pour 5 est une hypothèse de simulation. Les inerties, le débit, la masse et le réglage acoustique sont des estimations de jeu. Le [manuel Honda de 1990](https://www.pressurewashersdirect.com/manuals/hondagx240_gx270_gx340_gx390manual_secured.pdf) sert de référence au moteur. Le montage précis du GX390 sur cette 48 po reste un choix OASIS.

Le synthétiseur ajoute le monocylindre, la pulsation des quatre pales, les courroies et le souffle au flux audio du VTT. L’extrait mono de 16 secondes isole le moteur auxiliaire. On entend successivement le ralenti, une prise légère, la neige en pleine largeur, un allègement, une charge dense puis le retour au ralenti. Le niveau et le timbre dépendent de l’ouverture du papillon et du couple même à régime constant.

## Réglages

- Dans [FourTraxAutomatic](../src/app/VehicleFourTraxDynamics.h), régler les délais au neutre avec `reverseDelay` et `forwardDelay` en secondes.
- Dans [BercoMotor](../src/app/Berco48.h), `packStartS` et `packFullS` règlent les seuils de saturation en secondes de matière accumulée au débit nominal. `packRiseS` et `packReleaseS` règlent les temps de réponse. `packedRpm` règle le point de référence du couple résistant et `packedFeedLoss` la réduction supplémentaire du débit.
- Dans [VehicleEngineDsp.cpp](../src/app/VehicleEngineDsp.cpp), `GX390Volume` emploie la courbe à trois points du Big Red pour le moteur seul. Le gain du souffle reste indépendant.

## Vérifications

Depuis la racine du dépôt, avec un atlas local déjà extrait dans le répertoire indiqué par ATLAS, lancer le banc avec les assertions actives.

```sh
g++ -std=c++20 -O2 tools/test_berco48.cpp src/app/VehicleEngineDsp.cpp -o berco48
./berco48 "$ATLAS"
```

Le banc vérifie la réponse du régulateur, les ratés, les secousses, le retard des arbres, le niveau audio à régime égal, la résistance de quatre tas, les frontières, le mélange et la conservation jusqu’au repos. En casque, vérifier en particulier le relevage sous tension, la concordance du bec et du jet dans les deux yeux, le mélange sonore avec le VTT et le temps GPU pendant une passe complète.
