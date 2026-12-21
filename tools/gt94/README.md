# GT94 • Montréal – Vancouver

Dans le jeu libre de team/vehicules, run.bat charge la GT94 depuis patches/GT94.zip. Elle occupe la place entre le FourTrax et le Big Red au départ de Montréal. Les modes historique et mesure planétaire restent inchangés.

1. Approcher la tête à moins de 1,80 m du siège gauche. Serrer une poignée à fond, puis les deux pour démarrer. RT donne les gaz et LT freine puis recule. Tenir une ou deux poignées pour tourner le volant. Relâcher les deux recentre la direction.
2. R3 change de caméra. Le stick droit déplace le regard. Le stick gauche sélectionne une tuile et A l’active. B maintenu fait descendre.
3. Depuis la tuile météo, aller à droite puis appuyer sur A pour rejoindre la voie vers Vancouver. Le premier enclenchement replace la voiture dans la voie à proximité de la route, y compris depuis le stationnement. Les pressions suivantes passent à ×4, ×8 puis OFF. Freiner ou reprendre le volant annule l’assistance. SOS replace la voiture à l’arrêt et remet la moyenne à zéro.
4. À l’arrêt, essayer les roues. La quatrième tuile du haut commande les vitres et le toit. Le tableau affiche la vitesse effective, les kilomètres et le temps restant en heures et minutes. Les tirets indiquent une moyenne indisponible.

Pour régénérer le paquet depuis la racine, exécuter `blender -b --python-exit-code 1 -P tools/gt94/export.py`, puis `python tools/gt94/check_package.py`. Blender sert uniquement à la fabrication du modèle.

La coque est un volume unique, y compris jupes, épaules et pare-chocs. Dans Blender, « Volume de controle » conserve la cage éditable avant subdivision et découpe des passages. Vérifier les courbes en lumière rasante. Les trappes, les panneaux du toit et les vitres mobiles sont extraits de la surface. Le boîtier des phares suit la rotation de la trappe autour de son axe Y local entre 0 et 0,61 radian. Le reste du cockpit est une maquette, avec sept pictogrammes statiques. Le huitième est dessiné en jeu sur le CRT.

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

## Carte

Choisir le pictogramme MAP en bas à droite et valider avec le bouton noir du haut du G27. La carte remplit le CRT central. Le petit tracé du combiné continue à montrer la voie devant la voiture. Les deux écrans lisent la même voie et la même vitesse effective, y compris en pilotage accéléré.

| Commande | Résultat |
|---|---|
| Haut ou bas | Passer entre suivi, villes, véhicules, dépôts et haltes à neige. La première sélection de chaque catégorie vise le point le plus proche. |
| Gauche ou droite | Cadrer le point précédent ou suivant. Depuis le suivi, rejoindre une ville dans le sens choisi sur le trajet. |
| OK | Afficher ou masquer la fiche avec les coordonnées et le sens du trajet ou le cap direct. |
| Noir du bas | Revenir aux options, même depuis une fiche. Relâcher avant de demander une action moteur. |

Sur Quest, utiliser le stick gauche, A et un appui bref sur B. Sur manette, utiliser la croix, A et Start pour revenir. La sélection ne change ni la destination du pilote automatique ni la direction de la voiture.

Le nord est en haut. Le triangle indique la GT94, les rectangles les véhicules visibles en jeu, les cercles les villes ou le quai et les losanges les aires de service. Les dépôts et haltes indiquent des sites, sans faire apparaître leurs équipements à distance. Le suivi affiche la prochaine étape vers Vancouver. Les distances des étapes sur le trajet suivent la route. Les véhicules et les mesures hors route utilisent la distance directe à la surface de la planète.

![Aperçu des quatre états du CRT](carte-gt94.png)

Aperçu de contrôle calculé hors jeu avec des positions de véhicules de test. Pour vérifier la sélection et les données du trajet, compiler `tools/gt94/test_map.cpp` en C++20 et lancer le binaire avec le dossier de l’atlas Terre extrait.

## Interface

Trip.h est un prototype C++20 sans dépendance graphique. Le test utilise un tracé synthétique dans le repère de EarthGeo.

- Passer à Console::Input les axes du stick gauche et l’état physique du bouton **A**. A valide sur le front montant. Une impulsion par sortie de zone neutre. Rangée haute météo, autopilote, horloge, vitres. Rangée basse secours, éclairage, roues, carte. Un retour vrai demande un secours ponctuel. Aucun clic de stick dans cette interface. Les clics restent disponibles pour les commandes de session, la vue ou le recentrage. Réserver le stick droit au regard en vues intérieure et extérieure. Une main pilote par variation angulaire autour du moyeu, deux par la ligne des poignées. Recaler sans saut à chaque changement de prise.
- La tuile vitres suit NONE → SIDE → T-TOP → ALL → NONE. SidesOpen et RoofOpen décodent le choix. La transition sonore suit Glass().
- Pour le secours, calculer NearestStation sur Canada::Spine() et la position relative au centre de la planète. RightLane donne le point de surface et la direction croissante. Ajouter la hauteur du véhicule, valider le dégagement, remettre les vitesses à zéro et réinitialiser Trip. La recherche complète est réservée au secours.
- Pour la navigation, utiliser Canada::At en conduite sur route. Distance restante en mètres égale à Spine().back().station moins la station courante. Sample reçoit la progression signée sans téléportation et le temps de conduite réel en secondes, indépendant de l’horloge météo. Hours non fini signifie afficher des tirets. Pour la carte, projeter les prochains points dans le repère horizontal de la voiture, indépendamment du regard.
- Utiliser Command pour obtenir la consigne mécanique et le facteur de déplacement. OFF, 100, 400 et 800 correspondent à arrêt de l’assistance, vitesse normale, ×4 et ×8. La consigne mécanique reste à 100 km/h en croisière. TargetKmh exprime uniquement la progression effective sur la carte. Ne jamais multiplier le régime, la fréquence audio ou la cadence de simulation. Le frein et la reprise du volant annulent la commande. En conduite assistée le véhicule suit directement le tracé sans détection des obstacles.
- Le CRT reste utilisable en mode instruments éteints. Blackout vise les sources du monde, les phares ont leur commande indépendante. Le changement de roues attend l'arrêt. Prévoir essuie-glaces automatiques, désembuage et réglage d'intensité de nuit.

## Transmission et écoute

La GT94 conserve la physique du 3,5 L de la voiture verte, la propulsion, le ralenti chaud de 550 tr/min et le turbo régulé à 0,72 bar. La voix provient de la Z31 Devil V8 du laboratoire, avec ses paramètres acoustiques de 2,96 L, son alésage de 87 mm, le mode de bloc de 148 Hz et un amortissement de 0,23. Huit primaires distincts conduisent les impulsions vers les lignes gauche et droite de 1,81 m et 1,88 m. Le calcul des réflexions et de la détente est partagé avec Fairlady dans Devil.h. La cabine du jeu traite la distance interaurale et l’isolation à la place du siège fixe du laboratoire. Le bruit du compresseur dépend du débit, du régime du turbo et de la pression dans l’admission. La fréquence de rotation de l’arbre ne génère plus de note indépendante. La coupure de carburant en décélération agit directement sur la combustion.

Le convertisseur verrouillé donne un rapport pompe/turbine de 1. La quatrième est directe, la cinquième vaut 0,73 et la sixième 0,521. Le pont vaut 2,95. À 180 km/h stabilisés, les pneus route donnent 2 250 tr/min et les rallye 2 245. Le régulateur du CRT reste à 100 km/h avec progression du trajet ×1, ×4 ou ×8. La pente affecte le couple demandé dans les trois modes.

Le produit de traînée CdA est calibré à 1,09 m² pour la cible de pointe sur le plat. Cette valeur de jeu est une hypothèse. La résistance varie avec le carré de la vitesse et la gravité agit dans le sens de la pente. La vitesse de pointe se mesure à pleine charge en quatrième.

Le moteur sonore suit l’ordre 1-8-4-3-6-5-7-2. Les cylindres impairs sont à gauche, les pairs à droite. Les intervalles sont irréguliers par banc. Les retards interauraux et les filtres suivent la tête. Le compresseur est à l’avant et les sorties d’échappement à l’arrière. ORBIT → Véhicules → Audio route règle les huit gains et l’isolation. Le mode automatique choisit luxe pour la GT, voiture pour une compacte et machine pour le camion ou la pépine. Les véhicules à selle restent à l’air libre.

Depuis la racine du dépôt, lancer le banc sans argument pour les assertions seules, ou fournir un nom de fichier PCM pour une écoute stéréo de 36 secondes.

```sh
python tools/gt94/audition.py demo.pcm
ffmpeg -f s16le -ar 48000 -ac 2 -i demo.pcm GT94-V8.wav
```

L’essai commence à 100 km/h. À 4 s, la voiture grimpe à 6 % et le conducteur tourne la tête à gauche puis à droite. À 11 s vient la descente, suivie d’une reprise à 15 s. La caméra passe dehors entre 20 et 25 s. Le banc demande ensuite 180 km/h en sixième et ouvre les vitres et le toit à 32 s. Les pentes du banc sont synthétiques. Le moteur, la boîte et le mixage emploient le code du jeu.
