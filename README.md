# OASIS · Quest 3S autonome

Branche `team/quest3s` issue de `team/vulkan` au commit `65b1392f`. Le casque exécute le jeu ARM64, OpenXR et Vulkan multivue. MG2 démarre à 1,1 px. Le jeu demande 72 Hz quand le runtime expose le réglage. La cadence reste à mesurer sur le casque. Le mixeur Android AAudio applique aux sources un décalage entre les oreilles (jusqu’à 0,625 ms à 48 kHz), une différence de niveau et un filtre d’ombre de la tête. L’orientation suit le casque. C’est une approximation binaurale sans HRTF individuelle.

## OASIS Arcade · 0.11.0

Dans le lanceur, choisir **Lanceur · Pull | Compile | Restart** puis **VR Solo → Quest 3S → Déployer par USB**. Une seule application réunit les neuf boutons. Le déploiement Rubin séparé reste réservé au banc d’essai.

- **Rubin** lance la course de 12 km. A bascule le régulateur.
- **Clockwork** ouvre la salle mécanique du musée. Le grip droit y mène aussi pendant la visite.
- **Mood** utilise RT pour capturer et A pour sauter.
- Dans ces trois activités, X change la palette et B ou Y revient au portail. Le casque reçoit une demande de 120 Hz.

La version 0.11 lance `com.oasis.arcade.quest3s`. L'ancien portail conserve ses données séparées. Pour les mises à jour, utiliser la même clé de test privée via `OASIS_DEBUG_KEY` ou `~/.android/oasis-arcade-test.p12`. Empreinte SHA-256 du certificat attendu, `a21709f83688c47bbf8831296c9c79422ac004f122075753cba6be6de36a2578`.

Choisir avec un stick puis **A**, ou pointer et presser **RT**. **Stratégie** mène à Marée (Y → Accueil), **Planète** au Big Red de Terra (Y puis B), **Musée** à la visite (B ou Y). **Quitter** enregistre et ferme le programme. Le clic gauche du stick lance le recentrage.

### Strates · jeu libre

L’ammonite en relief devant le joueur est taillée au millimètre. Ses côtes mesurent jusqu’à 31 mm d’épaisseur. Une coupe révèle la matière sous les deux premiers millimètres. Creuser dans la paroi donne accès à la seconde grotte et à une galerie sinueuse. Le volume délimité fait 131,072 m de côté.

Les racines de 1 024 mm indexent la roche. Sa composition dépend des coordonnées entières en millimètres dans les trois axes. Chaque morceau de roche naturelle de 32 mm réutilise six motifs de clivage parmi seize, avec de vraies cavités d’un millimètre de profondeur. La visée, les collisions, la subdivision lors d’une coupe et les maillages des parois utilisent les mêmes masques. La matière intérieure reste définie avant qu’on l’expose. Les blocs ajoutés à la main restent pleins et de la pierre choisie. Le rendu partage les maillages entre les yeux et remplace les reliefs sous le seuil MG2 par des surfaces planes. Les gros volumes homogènes et les espaces vides restent compressés. Le niveau de détail affiché dépend de la vue, de la résolution et du réglage MG2 de Marée.

| Commande | Action |
| --- | --- |
| Stick gauche, stick droit | Avancer et glisser, monter et descendre ou pivoter par 30° |
| Pointer à droite, RT ou LT | Creuser ou déposer. Maintenir pour répéter |
| A, B | Diviser ou doubler le côté de l’outil entre 1 et 1 024 mm. Départ à 1 mm. Maintenir A pour passer à 1 mm ou B pour passer à 1 024 mm |
| X | Faire défiler les six pierres |
| Poignée droite maintenue sur une face | Fixer la visée perpendiculairement. Une impulsion du stick gauche décale la cible de la largeur de l’outil |
| Poignée gauche | Annuler la dernière modification |
| Y | Revenir au portail |

La première ouverture reprend les modifications enregistrées par la 0.9 sur la nouvelle géologie. Le fichier `files/strates-1.mine` reste en place. Les nouvelles sauvegardes utilisent `files/strates-2.mine`. Écriture en arrière-plan toutes les deux secondes en cas de changement, au retour au portail et à la suspension. Le jeu repart à l’entrée après fermeture de l’application.

### Bench voxel

Le banc utilise sa propre grotte. La vue stéréo est fixe et sans HUD. **B** ou **Y** interrompt le parcours. Le fichier `OASIS_STRATES_02` distingue les épreuves suivantes.

| Test | Charge par mise à jour |
| --- | --- |
| relief | Seuil de détail de 3 à 0,2 px devant le fossile. La colonne load est en dixièmes de pixel |
| grain | De 1 à 8 192 adresses distinctes de 1 mm³ par mise à jour, progression continue dans la roche |
| tunnel | De 1 à 8 192 découpes de 32 mm de côté par mise à jour. Le tunnel de 1 024 × 1 024 mm progresse en roche vierge |

La colonne `edits` compte les modifications effectives. La colonne `removed_mm3` compte les grains solides retirés pendant la fenêtre de mesure. Pour obtenir le débit en m³/s, diviser cette colonne par `seconds`, puis par un milliard. Les périodes de stabilisation sont exclues.

Chaque palier vise 1,15 s de mesure après stabilisation, sans quota d’images. Après 0,48 s, moins de 62 images/s ou plus de 20 % d’intervalles dépassant 18,75 ms déclenchent le passage à la suite. Le banc passe aussi à la suite si un intervalle dépasse 200 ms ou si la géométrie prévue dépasse 3,6 millions de triangles par œil. Ces limites de protection ne constituent pas des mesures de saturation.

Le jeu remplace `files/strates.csv` en arrière-plan à chaque palier. Rebrancher le casque et choisir **Rapport voxel** dans le lanceur. Joindre `.oasis-local/quest3s-strates.csv` à la conversation. Les temps CPU couvrent la préparation et l’enregistrement des commandes, le temps GPU couvre le dessin stéréo si les horodatages sont disponibles. Les triangles par œil sont les triangles soumis. Les verdicts sont `step`, `saturated`, `ceiling`, `guard`, `stall` ou `cancel`. Les débits sont ceux de la boucle OpenXR observée par l’application.

## Planète · Terra

| Commande Touch | Effet |
| --- | --- |
| RT, LT, stick gauche | Accélérer, freiner puis reculer, tourner |
| A, stick droit, B, X | Changer de caméra, pivoter, réaligner, regarder derrière |
| Clic du stick gauche | Recentrage après trois secondes |
| Poignée droite ou gauche | Monter vers l’orbite ou redescendre. Relâcher pour garder l’altitude |
| En vol, stick gauche et stick droit | Déplacer le point de survol sur le globe et orienter la vue |
| En vol, B | Revenir au lac de départ avec les traces intactes |
| Y | Suspendre la conduite pour modifier le rendu. Haut et bas choisissent le réglage, gauche et droite changent la valeur. Y reprend |
| Dans le menu, X ou B | Revenir aux réglages visuels initiaux ou retourner au portail |

Les 17 réglages comprennent la finition nacrée du Big Red, la taille de l’herbe et du feuillu, la brise et les 13 réglages de Nacre. Mettre le revêtement à zéro pour retrouver la peinture d’origine. À zéro, herbe et feuillus quittent le rendu. Les poignées déplacent le véhicule et la vue ensemble. Au sol, relâcher les gâchettes pour réarmer l’accélérateur.

### Globe de validation

Le rayon de 1 024 m donne 13,18 km² et un tour de 6,43 km. La simulation emploie des doubles et transporte le cap sur la sphère. Six faces servent à adresser le sol indépendamment du point de vue. Le relief suit une fonction tridimensionnelle commune à la physique et à Vulkan. Six couronnes concentriques autour du joueur ont chacune leurs coupes MG2. Leurs frontières partagées sont verrouillées. L’erreur en pixels et la focale stéréo pilotent aussi les coupes des plantes et des quatre groupes du véhicule. Le ciel conserve le panorama de Nacre près du sol.

Les pneus marquent les berges, soulèvent des bourrelets et couchent l’herbe. Les cellules de 4 cm en coordonnées de face enregistrent la hauteur en millimètres. Les tuiles modifiées, les réglages et la position sont sauvegardés dans `files/terra-v1` environ toutes les deux secondes et lors d’une suspension normale. La reprise se fait à la surface, à l’arrêt. Les tuiles sont relues au lancement et résident en mémoire, avec un coût qui croît selon la surface modifiée.

Le lac utilise un niveau d’eau et des ondes, avec résistance et flottaison simplifiées. Les pneus ne creusent plus sous plus de 26 cm d’eau. Les arbres sont décoratifs. La simulation hydraulique de Kénogami et les collisions avec les troncs restent hors de cette version. La cadence et la durée de préparation doivent être vérifiées sur le Quest.

Contrôle hors casque dans le dossier du projet après création du dossier build

```sh
g++ -std=c++20 -O2 -pthread tests/nacre.cpp -o build/nacre && build/nacre
```

## Historique de Nacre · 0.7.0

Le tableau suivant concerne la lagune initiale.

| Commande Touch | Sur la membrane |
| --- | --- |
| RT | Accélérer. La transmission passe les rapports automatiquement. |
| LT | Freiner, puis maintenir à l’arrêt pour reculer. |
| Stick gauche | Tourner. Cliquer pour recentrer après trois secondes. |
| A | Basculer entre poursuite et guidon. |
| Stick droit, B, X | Pivoter autour du Big Red, remettre la caméra dans l’axe, regarder derrière en maintenant X. |
| Y | Immobiliser la conduite et ouvrir les réglages. Y referme. Relâcher les gâchettes avant de repartir. |
| Un stick dans le menu | Haut et bas choisissent le réglage. Gauche et droite modifient le rendu immédiatement. |
| X dans le menu | Restaurer les valeurs visuelles initiales. Les sillons sont conservés. |
| B dans le menu | Passer au menu de Marée et au musée. Relancer l’application pour retourner sur Nacre. |

Treize réglages sont conservés. Les palettes Opale, Ambre et Violet se combinent avec les matières Aplat, Argile, Miroir et Membrane. Les vagues, leur vitesse, le reflet du ciel, la réfraction du fond minéral, les veines, la lueur et le relief des sillons, la résolution, l’erreur MG2, la hauteur et le recul de la caméra se règlent séparément. Le recul agit en poursuite. Les veines et la réfraction se voient en mode Membrane. Le menu indique le temps GPU du rendu stéréo quand les horodatages sont disponibles.

La lagune est une surface locale. Le ciel et les montagnes sont un panorama procédural fixe réfléchi dans le sol. Les trois pneus creusent des empreintes en chevrons et repoussent des bourrelets. La pente sous les trois appuis détermine la pose du châssis. La transmission reprend le modèle roulant du Big Red, sans la simulation de boue et d’enlisement de la planète.

Les hauteurs sont échantillonnées tous les 4 cm et enregistrées au millimètre signé par tuiles de 2,56 m. Une représentation à 16 cm prolonge les traces à distance. Les tuiles restent en mémoire pendant la session. Le stockage et le chargement initial croissent avec la surface parcourue. Le dossier privé `files/nacre-v1` reçoit les tuiles modifiées, la position, le cap et les réglages environ toutes les deux secondes, puis à la suspension et à la fermeture normale. Le redémarrage remet la vitesse à zéro. Une fermeture forcée peut perdre les derniers instants.

Les quatre ensembles articulés du modèle entrent dans MG2 avec les 1 078 480 triangles d’origine. Pour reconstruire `nacre/red.bin`, lancer `python nacre/bake.py chemin/atc250es-1985.glb` avec NumPy et SciPy. La source est dans `patches/PATCH-014-atc250es-1985.zip` du commit moteur `24c93b9`. Le codage différentiel conserve les bits des sommets et des indices. Pour régénérer les shaders, placer les outils du NDK dans le PATH et lancer `python nacre/build_shaders.py`. Le contrôle de conduite et de persistance s’exécute avec `g++ -std=c++20 -O2 -pthread tests/nacre.cpp -o build/nacre && build/nacre`.

## Musée Vulkan et arcade · 0.6.0

Depuis Nacre, ouvrir **Y** puis choisir **B** pour rejoindre Marée.

**Y → Musée Vulkan / Bench** ouvre la visite. **X** coupe ou rétablit la voix française embarquée. **B** ou **Y** ramène au menu. La colonie reste en mémoire et sa simulation est suspendue. Du premier mot au verdict, la visite se fait sans HUD, texte ni viseur. Couper le son ne fait apparaître aucun sous-titre. Les cinq jeux de l’arcade conservent leurs consignes et leur viseur. La résolution choisie reste active. Le banc fige les deux caméras et leurs projections dans l’espace VIEW d’OpenXR dès l’entrée. La salle reste devant les yeux même si la tête tourne. L’écart stéréo fourni par le runtime est conservé. En jeu et en arcade, la caméra suit toujours les mouvements réels. Pour comparer deux visites, conserver la même résolution et le même réglage MG2.

Le parcours actif contient huit salles. Les quatre reprises sont classées par coût du dernier palier mesuré sur Quest 3S à 1 680 × 1 760 par œil, en prenant le plus grand des deux temps moyens CPU et GPU. Les quatre expériences MG2 suivent en ordre de calibration. Leur coût sur casque reste à mesurer. Les plafonds bornent le travail même si la cadence tient encore.

| Rang | Œuvre | Charge maximale prévue | Repère du premier passage |
| --- | --- | --- | --- |
| 1 | Le palais des miroirs | 320 vues de 256 × 256, jusqu’à 5 angles combinés par miroir | 64 vues, GPU 10,31 ms |
| 2 | La fourmilière impériale | 96 000 agents, paliers intermédiaires dès 52 000, 8 192 représentants visibles au plus | 48 000 agents, CPU 12,05 ms. Protection à 96 000 |
| 3 | Le dernier soleil | 704 itérations par fragment du disque | 192 itérations, GPU 12,06 ms |
| 4 | La cathédrale des murmures | 32 768 sources regroupées en 2 048 voix | 16 384 sources, CPU 15,25 ms |
| 5 | Le vitrail de givre | 1 280 × 1 280 cellules, 3 276 800 triangles par œil | Géométrie, surface fixe de 36 % |
| 6 | La marée de jade | 1 à 90 % de la surface de rendu | Couverture, 2 triangles, 96 itérations fixes |
| 7 | La perle | 1 à 320 itérations par fragment | Coût du matériau, 2 triangles sur 36 % |
| 8 | Les voiles de la mariée | 1 à 60 couches translucides | Superposition sur 20,25 %, 2 triangles par couche, 4 itérations fixes |

La porcelaine, les papillons, les méduses, les orgues, la bibliothèque et la forêt MG2 ont déjà saturé. Le catalogue et leurs voix restent disponibles. Seule la liste `tourOrder` détermine la visite. La reprise d’une visite antérieure à la 0.6 est ignorée pour éviter de mélanger les deux parcours.

Les miroirs utilisent le même atlas de 2 048 × 2 048. La colonne `amount` indique les vues calculées et `active` les surfaces visibles. Le chœur prépare un bloc de 1/72 s à 48 kHz par image sur le fil mesuré. AAudio lit les échantillons disponibles sans attendre. La continuité sonore reste à vérifier à l’oreille.

Les quatre salles MG2 utilisent chacune un seul appel de dessin pour l’œuvre. La grille est procédurale. Les cinq colonnes de calibration du CSV `OASIS_MUSEUM_06` donnent les triangles de base, les pixels couverts en moyenne par œil, les itérations du matériau, les couches et les fragments estimés par œil. La surface provient du rectangle projeté et découpé dans chaque vue. Les fragments sont estimés par la surface multipliée par les couches. Ces colonnes restent vides hors calibration. Les compteurs ne déduisent aucune invocation réelle du GPU. Les temps incluent aussi le décor. Le banc laisse inchangée la sélection MG2 de la colonie.

Le chronomètre suit le temps actif, avec pause si le suivi ou le focus est perdu. Une visite ordinaire dure environ 115 à 158 s. Chaque salle a son propre délai de 19,5 s, vérifié dès que le programme reprend la main. Aucune attente d’un nombre d’images pour changer de palier. Après une introduction par salle, la charge augmente toutes les 1,04 s. À partir de 0,45 s et cinq échantillons, un quart des intervalles au-delà de 18,75 ms ou une cadence inférieure à 60 images/s après exclusion du pire intervalle confirme une saturation. Un intervalle isolé de plus de 80 ms ou un temps GPU supérieur à 65 ms pendant la montée provoque un repli de précaution. Les boucles de simulation et de spatialisation vérifient également un seuil de 23 ms de travail CPU. Après un repli, la visite continue. Un délai dépassé ou une erreur récupérable ne doit pas interrompre les salles suivantes.

Le rapport rassemble les paliers en mémoire dans un tableau fixe. Un travailleur écrit `files/museum.csv` par remplacement atomique au changement de salle, après la dernière ou en cas de sortie. Le fichier privé `museum.resume` conserve les résultats des salles terminées et le numéro de la salle en cours. Après une fermeture forcée, relancer le jeu puis la visite. Le dernier point enregistré permet de sauter la salle interrompue. Une annulation par B ou Y efface la reprise. Une perte du périphérique Vulkan ou du processus Android peut exiger cette relance. **Rapport musée** dans le lanceur récupère le dernier rapport par USB et ouvre le dossier contenant `.oasis-local/quest3s-musee.csv`. Le débogage USB suffit, même si le casque est absent de l’Explorateur Windows. Récupérer le rapport avant la visite suivante. Les intervalles décrivent la boucle de l’application avec une cible de 72 Hz. La colonne CPU couvre préparation, enregistrement et soumission hors attentes explicites. La durée GPU concerne les deux yeux ensemble et reste vide si les horodatages sont indisponibles. Aucun chiffre ne mesure directement les images présentées par le compositeur.

- `triangles_per_view` compte les triangles soumis pour les œuvres par vue, hors décor, lettrage et vues auxiliaires. `active` donne la moyenne des instances de calibration, agents simulés, miroirs ou groupes audio selon la salle. Les autres salles reprennent la charge nominale.
- `error`, `timeout` et `restart` indiquent une erreur locale, un dépassement de temps ou une reprise après arrêt. Ils ne valident aucune saturation.
- `saturated` signale une saturation soutenue, `guard` un repli de précaution, `ceiling` le plafond atteint.
- `FAILED_NO_SATURATION` signale une visite terminée sans saturation confirmée. Une sortie anticipée donne `INCOMPLETE`.
- **Y → Arcade** donne accès à cinq défis. Pointer avec la manette droite et utiliser **A** ou la gâchette. Toucher les tasses, attraper les papillons, maintenir la méduse dans le viseur, synchroniser les anneaux de l’orgue ou intercepter le soleil. Huit réussites allument les huit losanges. **A** passe au défi suivant, **B** retourne au choix des défis.

## Installation USB sous Windows avec le déployeur séparé

Suivre le [guide de configuration](android/LISEZ-MOI.txt). Quitter Quest Link en gardant le câble branché et lancer **deploy.bat** depuis le dossier de la branche. Le lanceur Windows embarque [l’APK signé de test](android/test/OASIS-Quest3S.apk), installe par USB et vérifie la première soumission stéréo OpenXR. Débrancher quand le portail apparaît. La sauvegarde reste dans les fichiers privés de l’application `com.oasis.hub.quest3s`.

Avec un lanceur OASIS configuré sur cette branche, **Compiler** appelle `build.bat` pour fabriquer le déployeur Windows `build/bin/Release/OASIS.exe` avec l’APK fourni. **Jouer** appelle `run.bat` pour installer et démarrer sur le casque. Les erreurs sont consignées dans `%LOCALAPPDATA%\OASIS\Quest3S\quest3s.log`.

## Réglages du Quest en jeu · 0.2.0

Cette version reprend les changements d’interface de `team/torque` au commit `364a543` directement dans `team/quest3s`. Le moteur graphique du casque reste Vulkan. Installer avec le nouveau **deploy.bat** après avoir quitté la partie. Les anciennes versions Marée utilisaient un certificat commun. Les réglages sont enregistrés séparément de la partie dans `quest-interface.cfg` en fermant le menu, en suspendant ou en quittant.

- **Y → Confort → Vers siège** permet de régler le panneau et le point de vue séparément sur trois axes. L’opacité concerne le fond du HUD. Maintenir **A** affiche l’aperçu. Clic du stick gauche pour le décompte de recentrage.
- **Y → Options** ouvre **Visuel**. Le bouton du haut passe à **Performance**, puis à **MT2** puis revient à **Visuel**. Glisser à la gâchette droite ou pointer la ligne et donner une impulsion horizontale au stick droit. **Défauts** réinitialise la page courante. **B** revient au menu et **Y** le referme.
- Dans ces trois pages, maintenir **A** pour voir les réglages choisis, **X** pour une référence sans les nouveaux effets, à 100 %, MG2 1,1 px et cadences maximales. Relâcher rend les réglages courants. La comparaison garde le nouveau HUD et les optimisations communes. La simulation RTS reste suspendue dans les menus. Fermer avec Y pour mesurer une vraie bataille.
- Sur la carte, **Pied** mène à la marche. **B** près de la navette permet d’embarquer. **Table** revient à la stratégie depuis la marche.

| Commande | Plage et effet |
| --- | --- |
| Ombres | Sans, contact, soleil, flore, flore HD. Masque local partagé entre les yeux, de 256 à 512 texels de côté. Silhouettes approximées sur le terrain, sans auto-ombrage. |
| Reflets | Sans, ciel, soleil, horizon, nuages. Environnement analytique sur métal, opale et verre. Les objets voisins ne sont pas réfléchis. |
| Eau et verre | Vagues, rides, écume et caustiques simulées sur le terrain immergé. Le verre ajuste l’opacité de 20 à 100 % du réglage nominal maximal, sans lancer de rayons. |
| Résolution | 60 à 100 % par axe sur les deux yeux. 80 % donne 64 % des pixels. Le HUD est aussi mis à l’échelle. |
| Erreur MG2 | 0,6 à 3,0 px. Augmenter pour alléger la géométrie. Le calcul suit la résolution active. |
| MT2 sol | 24 à 72 Hz. Réutilise les indices du terrain entre deux coupes. Une marge de visibilité protège les deux yeux. Mouvement important, zoom ou changement de qualité peuvent imposer une coupe anticipée. |
| MT2 unités et faune | 24 à 72 Hz. Les poses mobiles gardent une cadence adaptative selon distance, direction, vitesse et priorité. Les changements d’ordre et de sélection sont prioritaires. Les poissons et particules de la rivière partagent un cache. |
| MT2 HUD et ombres | 12 à 72 Hz. Le pointeur, le suivi de tête et les contrôles restent traités par image. La simulation conserve son pas de 50 ms. |

**Performance → Mesures → Détail** affiche les soumissions par seconde, le P95 des intervalles entre soumissions en ms, la préparation CPU moyenne en ms, le temps GPU moyen des commandes Vulkan pour les deux yeux et les milliers de triangles soumis en multivue. Fenêtre d’environ 0,5 seconde. Le CPU exclut l’attente des images et la soumission. Le GPU exclut le compositeur et affiche `--` si les horodatages sont indisponibles. Ces temps se recouvrent. La cible à 72 Hz est 13,89 ms entre images. Le compteur mesure l’application, pas les images synthétisées par le casque.

## Recompiler le jeu Android

Installer Python 3, Git, CMake 3.24+, Ninja, un JDK 17 et le SDK Android avec plateforme 35, Build Tools 35.0.0 et NDK 27.3.13750724. Définir `ANDROID_HOME`. Lancer `build.bat source` puis `run.bat` ou directement `deploy.bat source`. Sous Linux, `python3 android/package.py` génère `build/OASIS-Quest3S.apk`. Les shaders sont inclus. Pour publier une révision, remplacer explicitement le fichier de test après compilation.

La clé de développement locale est conservée dans `~/.android/oasis-terra-test.p12` ou à l’emplacement `OASIS_DEBUG_KEY`. Elle est distincte de celle du paquet fourni. Pour mettre à jour une installation en préservant la sauvegarde, conserver la même clé. Aucune désinstallation automatique.

## Référence PC sur la branche team/vulkan

Sur `team/vulkan`, **Compiler** construit `build/bin/Release/OASIS.exe`. **Jouer** démarre Marée inverse en stratégie dans le casque. Activer le runtime OpenXR PC avec prise en charge Vulkan et connecter le casque avant le lancement. Prérequis de compilation Windows x64, Visual Studio C++, Git et CMake 3.24 ou plus récent. Le premier lancement télécharge les dépendances. Le SDK Vulkan est facultatif.

- Regarder droit devant pendant le décompte. Le clic gauche du stick relance le recentrage.
- **X** lance la simulation. **Y** ouvre le menu. Pointer avec la main droite et relâcher la gâchette. Pour piloter, choisir **Navette à pied** puis **B** près de la navette.
- **Y → Quitter** enregistre dans `build/bin/maree-vulkan-1993.sav` pour la graine par défaut. Les sessions DX12 utilisent des fichiers distincts.
- Lancement direct avec `build.bat` puis `run.bat`. Modes Vulkan disponibles avec `run.bat strategie`, `run.bat marche`, `run.bat vol` et `run.bat tactique`, suivis d’une graine facultative.
- Le lanceur conserve les erreurs dans `.oasis-local/vulkan-run.bat.log` du dossier d’intégration. `build/bin/vulkan-xr.csv` conserve les durées CPU en jeu. Le [banc hors écran](vulkan/README.md) reste disponible avec `run.bat banc`.

Le rendu Vulkan utilise les poses et les champs de vision des deux yeux, un seuil MG2 de 1,1 px et une passe multivue avec panneau stéréo. Les matériaux, le ciel, les transparences et l’eau sont simplifiés. Les ombres et reflets par rayons de la version DX12 restent à remplacer. Le port Android se trouve sur `team/quest3s`.

## Référence Torque sous DirectX 12

Les instructions suivantes décrivent la référence DX12, accessible avec `run-dx12.bat`. Les commandes cube et torque restent des raccourcis vers cette référence.

**Invariant de Torque — augmenter la richesse visuelle que les deux yeux peuvent recevoir à cadence constante.** À 72 Hz, le budget par image stéréo est de 13,89 ms. On compare à résolution, point de vue et erreur projetée identiques.

[Le cœur seul, cube inclus](https://github.com/Tabernacle666/PooLabVR/tree/e6013337336383c654c7db611d773ebe2376f53a) est le premier commit de cette branche indépendante. Il contient 226 372 octets de fichiers. Il ne consulte aucune autre branche. Garder une copie locale du ZIP pour pouvoir repartir sans GitHub OASIS. Le premier lancement utilise encore les serveurs publics des fournisseurs.

## Démarrage

Utiliser un dossier dédié, Windows x64, Visual Studio avec C++ et SDK Windows, CMake 3.24 ou plus récent, un pilote NVIDIA avec CLAS et PTLAS, et un casque connecté au runtime OpenXR actif. Le premier lancement télécharge et vérifie les versions fixées de meshoptimizer, OpenXR, NVAPI, Agility SDK et DXC. Le répertoire build conserve les dépendances.

| Commande | Résultat |
| --- | --- |
| `run-dx12.bat cube` | Un cube de 36 cm, un tour en 24 s. Aucun HUD. |
| `run-dx12.bat torque` | Un astrolabe animé et des orbites de sphères et d’anneaux, avec un HUD fixe. |
| Stick horizontal Touch ou flèches gauche et droite | Diminue ou augmente la charge. Revenir au centre conserve le réglage. |
| Échap | Quitte la session. |

## Marée inverse

La stratégie est le point d’entrée de la campagne. Les quatre commandes ouvrent la même sauvegarde pour une graine donnée. Une partie commence en pause. On peut donner ses ordres avant de lancer la première offensive.

| Commande | Objectif |
|---|---|
| `run-dx12.bat strategie` | Gérer la concession et détruire le QG rouge |
| `run-dx12.bat marche` | Parcourir la colonie à pied, réveiller les temples et les relais |
| `run-dx12.bat vol` | Rejoindre la navette à pied, puis embarquer avec B |
| `run-dx12.bat tactique` | Ouvrir le plateau intérieur de la mission |

La graine par défaut est 1993. Avec `run-dx12.bat strategie 42` puis `run-dx12.bat vol 42`, on joue sur la même autre campagne. À la fermeture normale, la sauvegarde est écrite dans `build/bin/maree-42.sav`. Conserver ce fichier avant de supprimer le dossier build. Les modèles, les matériaux, les signaux sonores et les caractères du panneau sont générés par le programme.

**Recentrage.** Au lancement, au clic du stick gauche ou via **Y → Recentrer**, prendre la position habituelle de jeu et regarder droit devant soi. Le décompte « 3, 2, 1, SNAP » reste dans le champ de vision. La voix Windows le lit sur la sortie par défaut. Si la synthèse vocale est indisponible, une tonalité accompagne chaque étape. Au SNAP, le milieu des deux yeux et l’orientation du casque deviennent la référence commune aux yeux et à la visée. Le roulis et l’inclinaison de la tête au repos sont compensés. Le suivi normal reprend depuis cette pose. Une perte de suivi pendant le décompte le fait recommencer. Le recentrage système du repère local OpenXR relance aussi cette séquence.

**Y** ouvre le menu au centre du regard de référence. Viser de la main droite et relâcher la gâchette droite sur le choix. **Quitter** enregistre puis ferme la session. Les sauvegardes de la première version sont converties à la prochaine écriture, y compris la progression dans le puits.

### Concession

La table fait face au joueur avec une plongée de 55°. Le suivi des yeux reste celui d’OpenXR. Turquoise désigne la colonie, rouge désigne l’adversaire, or désigne le minerai. Le premier convoi travaille automatiquement.

- **X** lance ou suspend la stratégie. La commande Lancer du panneau fait la même chose.
- **Stick gauche** déplace la table. La prise droite permet de l’agripper et de la tirer. Le radar déplace directement le centre. Le stick droit tourne et zoome. Maintenir la gâchette gauche et pousser le stick droit verticalement règle la plongée de 25° à 90° sur les deux tables. Le recentrage rétablit 55° et conserve le secteur observé en stratégie. Les sticks ont une zone morte de 24 %.
- **Gâchette droite** sélectionne une unité. Pointer ensuite une destination ou une cible ennemie. Glisser depuis une unité donne un ordre en un geste. Glisser depuis le sol trace une sélection rectangulaire. Donner un ordre de déplacement à un bâtiment de production règle son point de rassemblement.
- **A** sélectionne toute l’armée. **B** annule le placement ou la sélection. Après victoire ou défaite, A recommence la concession active.
- **Mémo** enregistre la sélection. **Groupe** la rappelle. Maintenir la prise droite en choisissant Groupe passe au groupe suivant parmi quatre.
- Déposer un bâtiment depuis le panneau ou cliquer son bouton puis le terrain. Un emplacement valide se trouve sur terrain sec à moins de 27 mètres d’un bâtiment alimenté. La construction prend six secondes. Une rupture de liaison coupe les bâtiments isolés. Les accumulateurs déchargent jusqu’à 30 unités de puissance chacun.
- Une caserne forme des gardes. Une usine produit blindés et mortiers. Un hangar produit des drones. La raffinerie construit des bennes. Les unités sortent automatiquement de la file. Les bennes ramènent le minerai ou récupèrent les épaves. Pour réparer, choisir Réparer puis viser l’allié endommagé.
- L’adversaire produit des renforts et lance sa première offensive après 75 secondes de simulation. Les dômes absorbent les impacts dans un rayon de 16 mètres. Les mortiers peuvent tirer au-delà de la portée des tours.

### Planète et persistance

**Y puis Planète** affiche les quatre directions et les coordonnées de la concession. Les touches +100 et -100 règlent le chargement de minerai à emporter. Choisir une direction pour partir, ou Origine pour retourner à la première colonie. La destination est créée à la première visite. Les concessions déjà visitées sont marquées Colonie. Chaque concession offre une grille de 441 par 441 centres espacés de 6 mètres, soit 2 640 mètres d’un bord de la grille à l’autre. La campagne réutilise le relief de base de sa graine. L’amplitude, la distribution des gisements, la végétation, les machines et les salles varient selon les coordonnées.

La navigation entre concessions se fait par la carte. Si la stratégie est lancée, le temps continue à pied et en vol de surface. Le menu, la tactique, la mine et les concessions absentes suspendent la bataille. Pour explorer à son rythme, mettre la stratégie en pause avant de descendre. Les visites, l’état des machines, les unités, les ordres, les chantiers, les stocks et la mission tactique active de chaque concession restent en mémoire jusqu’à la sauvegarde. Partir avec du minerai le déduit de la concession d’origine.

### La concession à pied et en navette

**Y → Marche** reprend la position à pied. Depuis la table, sélectionner un allié puis choisir Marche dépose le joueur près de lui. **Y → Navette à pied** rejoint directement le lieu de stationnement. La navette reste visible à sa position sur la table. **B** permet d’embarquer à moins de six mètres. Revenir à la table depuis le terrain centre la vue sur le joueur. Quitter le pilotage par le menu gare automatiquement la navette sur une zone dégagée à proximité ou, en pleine mer, à la base.

- À pied, le stick gauche déplace, le droit fait pivoter. **A** permet de courir. La gâchette gauche aide à monter sur une construction et la prise droite permet de plonger. Viser les cristaux et presser la gâchette droite dans un rayon de huit mètres.
- Les trois temples du centre provoquent ensemble une éclipse de trois minutes. L’eau se retire et les bancs lumineux s’élèvent au-dessus des ruines. Les 24 relais extérieurs se reconnaissent à leurs trois couronnes et aux bancs volants. Chaque relais réactivé donne 180 unités de minerai et 25 MW. Il permet d’établir un réseau à 27 m du pylône, même loin du QG.
- En vol, stick gauche pour les translations, stick droit pour le lacet et le tangage. Maintenir la prise gauche pour le roulis. Gâchette gauche pour monter, prise droite pour descendre. **A** accélère en consommant de l’énergie. **X** alterne freinage automatique et inertie. La gâchette droite attaque les rouges ou extrait du minerai des filons et des épaves. Les défenses rouges ripostent. **B** lance la pose assistée sur terrain sec puis rend la main au marcheur. Une seconde pression pendant l’approche l’annule.
- Près de l’anneau violet au nord de l’aire de départ, **B** plonge dans le puits. **B** ramène à la surface et conserve la progression souterraine. Les 2 048 sections couvrent 110 592 m. Détruire un rotor ou un drone rapporte 20 unités de minerai et restaure une partie de la coque. Une destruction renvoie au dernier palier de 1 080 m.

### Les Faucheurs

Les Faucheurs remontent par le puits pour détourner le flux des temples. Les équipements de la salle indiquent ce que la colonie risque de perdre. Sélectionner un bâtiment allié terminé puis **Y → Tactique**. La concession disparaît pendant l’intervention. Une mission en cours est conservée par concession. En l’absence de choix, la raffinerie la plus proche est prioritaire. Après extraction ou défaite, sélectionner un autre bâtiment sur la table pour changer de mission.

| Site | Opération | Effet de l’extraction |
|---|---|---|
| Raffinerie | Récupérer le noyau | 450 unités de minerai et 80 s d’éclipse |
| Centrale | Stabiliser le flux | 180 s d’éclipse |
| Caserne | Sauver la garde | Un garde en renfort |
| Usine | Reprendre la forge | Un blindé en renfort |
| Hangar | Libérer le drone | Un drone en renfort |
| QG | Sauver les codes | Prochaine offensive retardée de 75 s |

Chaque succès répare le bâtiment et rapporte 150 unités de minerai, portées à 450 dans la raffinerie. Les renforts rejoignent la file de production du site. Sur le plateau, utiliser le stick gauche pour se déplacer, le droit pour pivoter et zoomer. Choisir un membre puis une action. Un déplacement coûte un point par case. Le tireur pénètre mieux les obstacles et le médecin soigne davantage. Les caisses et les vitres se brisent. Les vannes libèrent vapeur et eau. Couper le courant réduit la portée ennemie. Veille permet une réaction pendant le tour adverse. **X** termine le tour.

Utiliser **Usage** à côté de la balise dorée, rejoindre les chevrons du bord sud puis appliquer **Usage** sur chaque membre à évacuer. Au moins un membre doit sortir avec l’objectif acquis.

Les Faucheurs évaluent les tirs et les déplacements de trois cases au plus en tenant compte des blessés, de la visibilité, des abris, du feu, de l’eau et du terminal. Sur 100 créneaux de décision, 62 privilégient le meilleur score. Les autres choisissent parmi les options moins bien classées quand il y en a. Une même mission reproduit les mêmes choix à situation identique. Cette règle porte sur les décisions tactiques. Elle laisse les dégâts et les conditions de victoire inchangés.

### Mesure reproductible

Après configuration, les deux cibles suivantes sont indépendantes du casque. Elles ne sont pas construites au lancement du jeu.

```bat
cmake --build build --config Release --target MareeLogic MareeMeasure --parallel
build\Release\MareeLogic.exe
build\Release\MareeMeasure.exe
```

MareeLogic exerce 50 graines, les entrées synthétiques, l’économie, les conséquences inter-échelles, les transferts, la restauration et les conditions de fin. MareeMeasure chronomètre la préparation initiale du catalogue puis la simulation, le panneau CPU et la préparation des instances MG2. Les séries couvrent la stratégie, la marche, le vol de surface, le puits, la tactique, les retours entre plateaux et une bataille avec 1 000 combattants supplémentaires. Les 61 premières images de chaque série sont écartées. La simulation est alimentée par des dates synthétiques espacées de 1/72 s. Le programme tourne aussi vite que le processeur le permet. Le chronomètre exclut OpenXR, les commandes DX12, l’audio et le GPU.

Sur le poste VR, chaque lancement de Marée remplace `build/bin/maree-cpu.csv`. Les colonnes donnent médiane, 95e percentile et maximum en millisecondes sur des groupes de 72 images ou moins. Le mode vaut 0 pour la stratégie, 1 pour la marche, 2 pour le vol et 3 pour le tactique. Le bloc play mesure entrées, jeu, HUD et caméras. Acquire mesure les attentes du swapchain. Draw va jusqu’à la soumission DX12 et inclut les attentes de réutilisation des buffers. Interval sépare deux soumissions successives, attente de la prochaine image OpenXR comprise. Ces mesures côté application ne donnent pas le temps GPU isolé.

Le coût visuel est piloté par la sélection stéréo MG2 à 1,1 pixel. La stratégie calcule les événements par pas de 50 ms et interpole les trajets horodatés. MT2 module la publication des poses selon la distance, l’angle de vue, la vitesse et l’importance de l’unité. Ce réglage ne change ni les dégâts ni les stocks. Les gestes, la caméra et le pilotage suivent chaque image. Le shader évalue les matériaux sur la géométrie, trace les ombres et les reflets et traverse jusqu’à six intersections successives. Le son est synthétisé en stéréo sur la sortie Windows par défaut.

## Lire les mesures

| Indicateur | Ce que Torque mesure |
| --- | --- |
| TRI. SOURCE | Somme des triangles des modèles d’origine pour toutes les instances présentes. |
| TRI. MG2 | Somme des triangles des coupes retenues dans les structures de ray tracing, même masquées. |
| TRI. VISIBLES VR | Triangles distincts atteints par les rayons primaires des deux yeux réunis, hors HUD. La clé réunit instance, cluster et primitive. Un triangle commun aux deux yeux compte une fois. Le signe >= indique une borne inférieure si la table de comptage sature. |
| GPU | Moyenne lissée du temps GPU entre le début du travail MG2 et la fin du retour de visibilité, hors images de recensement. |
| IPS | Cadence lissée des images produites par l’application. Le compositeur peut en présenter une quantité différente. |

Chacun des douze intervalles du curseur double le nombre cible d’orbites. Une orbite ajoute 256 instances. La montée et la descente admettent ou retirent jusqu’à 32 orbites par image. Les emplacements libérés deviennent réutilisables après la fin des commandes GPU. La capacité maximale allouée reste en mémoire pendant la session.

Le recensement a lieu deux fois par seconde. Le lancement suivant de Torque remplace `build/bin/torque.csv`. Sauvegarder ce relevé avant de changer de version. La colonne gpu_sample_ms inclut le travail du recensement. Les valeurs lissées décrivent le fonctionnement récent. Le compteur de triangles visibles dépend de la résolution et du cadrage.

## Comparer deux versions

Garder le même casque, pilote, champ de vision, éclairage, taille de rendu et seuil de 1,1 pixel. Une fois le chargement stabilisé, relever 30 secondes à chaque position de 0, 25, 50, 75 et 100 %, puis redescendre. Refaire le trajet en tournant la tête puis en revenant au centre. Examiner aussi les transitions, l’occlusion et les écarts entre les yeux. Un gain exploitable conserve la qualité de l’image et se reproduit sur une scène de jeu. Publier les mesures et le changement réutilisable séparément du décor de Torque.

## Repartir du cœur

Dans le premier commit, remplacer le contenu de `CreateScene` dans `Cube.h`. `Scene::models` reçoit des maillages opaques indexés, avec normales et couleurs linéaires. `Place` crée une instance permanente. `Distribute` reçoit un espacement, une échelle maximale et une fonction de peuplement en coordonnées planétaires. Cette fonction peut s’exécuter sur un autre fil et doit donner le même résultat au retour sur une page. Elle renvoie une pose ou une absence.

`Scene::surface` accepte une couleur et un relief radial optionnel. La surface adaptative et les objets MG2 partagent la profondeur stéréo. La surface est triangulée côté CPU. La branche ne contient aucune carte terrestre. Le catalogue accepte 32 modèles partagés et la structure DXR adresse 16 777 216 emplacements à la fois, remplissage compris.

MT2 conserve la cadence de publication de 24 Hz utilisée pour les traces. Le rendu et le suivi du casque restent pilotés par OpenXR. MS2 reste une étude sur les indices sonores suffisants pour reconnaître un environnement.
