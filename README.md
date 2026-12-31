# 90's simulator · Centre de développement

![Aperçu des quatre écrans du lanceur avec données de démonstration](docs/launcher.jpg)

Ouvrir `run.bat` avec Git et Python 3.10+ (Tk et pip) sous Windows 10 ou 11.
Au premier démarrage, les dépendances manquantes Pillow et tkinterdnd2
s’installent dans `.oasis-local` avec pip. Prévoir une connexion pour cette installation.
Les jeux se compilent dans les copies des équipes.

**L1 / R1** ou Page précédente / suivante changent d’onglet. Les flèches, le D-pad
et le stick choisissent un bouton. A ou Entrée valide, B ou Échap revient. Start
ouvre Système. Le contour lumineux indique le focus et le bouton inverse son contraste
à l’appui. Système → Interface permet de couper les sons et de modifier les titres.

- **VR Solo** présente en premier les trois équipes actives les plus jouées, les équipes utilisées
  cette semaine, les mandats activés manuellement et les opérations en cours.
  Les autres équipes actives suivent sur le même ruban. Descendre sur les vignettes
  et maintenir Droite ou Gauche pour défiler en boucle. Les deux flèches à côté
  du compteur acceptent aussi un clic maintenu. Haut revient aux actions.
  Désactiver « Favoris en premier » pour un ordre uniquement par popularité.
- **Quest 3S** regroupe le Musée Vulkan, Rubin, les rapports et le journal USB.
- **Atelier** rassemble Audio, Visage, Flat Solo, Flat Split et Jaquettes DVD.

Dans **Système → Équipes**, L1 / R1 changent de filtre. A active ou retire un mandat.
MAIN et les équipes sans copie commencent sans mandat. Activer une équipe la rend
accessible dans VR Solo. Les préférences restent dans `.oasis-local/dashboard.json`.

Déposer un PNG sur le décor ou sur une vignette pour remplacer cette image uniquement.
Le fichier est recadré au centre au format 16:9 et réencodé dans `.oasis-local/images`.
L’original peut ensuite être déplacé ou supprimé. Système → Images permet de revenir
aux images d’origine de la sélection courante.

F5 affiche les références locales avant la synchronisation réseau. Les actions locales
restent disponibles. Système → Interface indique la durée de lecture et la durée totale.
Pull et Compiler vérifient la branche, l’origine et les modifications. Jouer vérifie le SHA-256 de l’exécutable.

## Mettre à jour le lanceur

Choisir **Système → Mettre à jour le lanceur**. Le compteur indique les commits
manquants sur `integration`. L’opération vérifie les imports Python, avance la branche
et redémarre le lanceur. Les copies Flat et VR restent inchangées.
`pull_compile_run.bat` permet aussi une mise à jour en avance rapide.

## 90's simulator · Jaquettes DVD

Le bouton **Jaquettes DVD** ouvre le dossier **90s-simulator-assets/edition-photographique**
à côté de la copie OASIS-INTEGRATION. Au premier clic, il y copie les SVG
modifiables (jaquette extérieure/intérieure, disque, feuillet quatre pages), les photographies
liées dans `photos/` et le guide d'impression. L'ancien dossier de travail est conservé. Les clics suivants ajoutent uniquement les fichiers
manquants ; jamais de remplacement des retouches. Les sources de référence
sont dans `packaging/90s-simulator` sur integration. Aucun moteur n'est lancé.

## MAIN · OASIS

Activer le mandat de MAIN dans Système → Équipes pour l’afficher dans VR Solo.

Le lanceur retrouve le dossier de la branche `main`, généralement `OASIS-CREATEUR`. Si aucune copie n’existe, **Installer** crée `OASIS-MAIN` à côté du lanceur. Les autres ateliers restent sur leurs branches. Les journaux sont dans `.oasis-local/main-build.bat.log` et `.oasis-local/main-run.bat.log`.

## Quest 3S · Déploiement autonome

Dans **Quest 3S**, sélectionner **Musée Vulkan** puis **Déployer par USB**. La version affichée vient de la dernière actualisation. Le clic vérifie de nouveau `team/quest3s`, récupère l’APK ARM64 signé de cette révision et contrôle son contenu. Aucune copie de travail de l’équipe n’est requise. Les modifications locales et les autres branches restent en place.

1. Sur le casque, quitter Quest Link. Fermer le jeu en cours. Terra et Nacre sauvegardent automatiquement à la suspension.
2. Si le casque manque, brancher le câble USB, autoriser le débogage sur le Quest puis choisir **OK** sur le PC. Une interruption après installation reprend le démarrage ou la vérification. **Annuler** rend la main au lanceur et conserve toute installation terminée.
3. Le bouton indique la version, l’installation, le démarrage puis la première soumission stéréo OpenXR. Débrancher quand le portail OASIS apparaît. Le jeu continue dans le casque.

Le lanceur réutilise ADB du déployeur précédent ou du SDK Android. Au besoin, il récupère les outils Android depuis Google. Le mode développeur du Quest et le pilote Oculus ADB sur Windows restent nécessaires. En cas de panne réseau, le lanceur propose la révision locale disponible et affiche sa version avant tout envoi. Une signature incompatible interrompt la mise à jour. Le lanceur ne désinstalle jamais le jeu.

OASIS 0.10, Terra 0.8, Nacre 0.7 et Marée 0.6 peuvent cohabiter sur le casque. Le lanceur sélectionne le paquet déclaré par la version téléchargée. **Y** ouvre les réglages dans Terra et Nacre. **B** depuis ce menu rejoint Marée et donne accès au musée.

Le portail OASIS réunit Stratégie, Planète, Musée, Strates et Bench voxel. Les anciennes éditions conservent leurs sauvegardes séparées. **Y puis B** dans Planète ramène au portail.

**Rubin · Quest 3S → Déployer par USB** installe le jeu de course dans son propre paquet Android. Débrancher au menu Rubin. Choisir Piloter ou Benchmark avec un stick et A. B ou Y interrompt le test à vue verrouillée. Le jeu demande 120 Hz et indique la fréquence lue sur le casque.

**Rapport Rubin** récupère les mesures de Rubin 1.1 dans `.oasis-local/quest3s-rubin.csv`. Un seul tour continu de 12 km alterne les combinaisons par secteurs de 500 m. La charge monte séparément pour chaque profil. Compter environ 40 secondes si la cadence tient, davantage en cas de saturation. Le lanceur indique le premier secteur saturé, les rapports partiels et les fréquences hors cible. Mettre à jour le lanceur et Rubin avant de lancer le test.

**Rapport voxel** récupère le dernier essai de **Bench voxel** par ADB dans `.oasis-local/quest3s-strates.csv`, puis ouvre le dossier. Le lecteur accepte les rapports de la 0.9 et de la 0.10. La 0.10 mesure le relief, la découpe au grain et le forage en volume, avec la quantité de matière effectivement retirée en mm³. Le rapport peut être partiel si le banc a été interrompu. Le bouton fonctionne sans réinstallation ni accès MTP. Joindre ce CSV à la conversation pour analyse.

**Rapport musée** consulte les quatre applications et récupère la dernière visite effectuée avec **Y → Musée Vulkan / Bench** depuis la version 0.3.0. Le lanceur accepte les cinq salles de la 0.3, les dix salles des versions 0.4 et 0.5 et les huit salles de la 0.6 avec les quatre mesures MG2. La visite fonctionne casque débranché. Depuis la 0.4, après un arrêt forcé, relancer le jeu et le musée permet de reprendre au point enregistré, après la salle interrompue. Le lanceur décompte séparément les erreurs, dépassements de délai et reprises. Une fois la conclusion entendue, rebrancher le Quest éveillé et cliquer sur le bouton. Le lanceur affiche la date et le verdict, copie le CSV dans `.oasis-local/quest3s-musee.csv`, puis ouvre le dossier. Le détail est aussi ajouté au journal USB. Cette lecture laisse la partie en cours et l’APK en place. Une visite interrompue produit un rapport incomplet. En cas de déconnexion, rebrancher et choisir **OK**.

**Journal USB** ouvre `.oasis-local/quest3s.log` dans le dossier du lanceur. Il conserve les étapes horodatées, la révision, l’empreinte SHA-256 de l’APK, le modèle du casque, le résultat ADB et les messages de démarrage du jeu. Le fichier précédent est conservé lors de la rotation à 1 Mio.

## Studio audio

Le bouton **Audio** ouvre directement les 25 instruments. La compilation Windows x64 demande CMake 3.21 ou plus récent, les outils C++ de Visual Studio et le SDK Windows. La banque ne charge aucun habillage de véhicule. Le lanceur reconstruit le programme lorsque ses sources changent.

| Commande | Fonction |
|---|---|
| Clic, flèches puis Entrée ou croix puis A | Ouvrir une recette avec son éditeur |
| W / S, RT / LT | Gaz et frein |
| Curseurs du bas | Tenir les gaz, freiner, régler la pente de −10 à +10 %, le frein du banc et le master |
| Espace | Relâcher les pédales virtuelles et quitter une reprise |
| Maj + glisser | Réglage fin, course divisée par dix |
| F2 / F4 / F5 | Bloc, banc ou courbe, console |
| F6 ou B | Retour à la banque, arrêt du son |
| F8 | Câblage libre depuis la banque ou démontage de la fiche active en pièces |
| F9 | Accès aux deux lignes quand elles sont présentes et audibles |
| F10 | [Ford 6,6 TD et WRX 2,0 T](fairlady/STUDIO.md) |
| M / F11 | Muet ou plein écran |

**Câblage libre** accepte les pièces des 25 fiches. F4 choisit la provenance, F2 règle la pièce et F5 relie les pistes à la console. Les montages **.flwire** peuvent être déposés dans la fenêtre. [Monter un moteur et croiser les pièces](fairlady/STUDIO.md#câblage-libre--f8).

Les 23 cartes historiques ouvrent leurs propres modules et conservent leurs algorithmes de synthèse. Une recette **.flpatch** reprend le modèle de base, l’ordre d’allumage et les réglages exposés par cette architecture. Le Ford Grognon et la WRX utilisent les fiches **.flrig** et la console stéréo huit pistes. Les deux types de fiches peuvent être déposés dans la fenêtre. Avant de quitter une carte, enregistrer les variantes à conserver. Les sauvegardes restent locales.

[Guide des familles et du mixage](fairlady/STUDIO.md) · [Réglages Devil et construction d’un V4](fairlady/ATELIER.md)

### Vérification des recettes

Le test `z31_july` rejoue les commandes de `Z31-17-juillet-0.6.0-r2.flac` avec la simulation à 240 Hz et des blocs de 1 024 trames à 48 kHz. Il vérifie les niveaux, le verrouillage en quatrième et la reprise en deuxième. Pour exiger en plus une correspondance exacte sur la plateforme de référence, décoder le FLAC en PCM stéréo signé 16 bits little-endian sans filtre et fournir le fichier obtenu comme unique argument à `z31_july`.

Le test `original_signals` rejoue les 28 secondes de pédale des deux Z31 et des deux V8 K10. Il compare les niveaux de chaque seconde aux rendus originaux avant les fondus et l’encodage. La tolérance couvre les différences de calcul entre plateformes. Pour une comparaison échantillon par échantillon sur le même compilateur, passer un répertoire existant à `bank_check`. Les fichiers de 0 à 3 sont respectivement la Z31 Legacy, la Z31 V8, le 350 et le 6,2 en mono flottant 32 bits à 48 kHz.

```sh
python -m unittest
cmake -S fairlady -B .oasis-local/tests -DCMAKE_BUILD_TYPE=Release
cmake --build .oasis-local/tests --config Release
ctest --test-dir .oasis-local/tests -C Release --output-on-failure
```

## Flat — gamepad requis

Solo et Split affichent le retard de `team/multiplayer` et partagent la
même copie et le même exécutable. Chaque clic effectue une seule étape.
Les deux boutons Pull avancent la même copie d’un commit par clic.
Solo et Split permettent de compiler ou de jouer à la révision locale même en retard.
La manette est requise uniquement pour jouer. Choisir alors Solo ou Split
pour lancer ce mode sans deuxième menu. F5 actualise le retard.

Le bouton passe de Préparation à Chargement à l’ouverture de la fenêtre,
puis à En jeu après la première image. En cas de sortie prématurée, le
lanceur affiche une erreur. Le fichier `.oasis-local/multiplayer-run.bat.log`
du lanceur regroupe le code de sortie et les dernières lignes du journal
moteur de la session.

X choisit la matière, Y le profil. Utiliser Start en jeu
puis A pour changer le nombre de joueurs sur la même île. B reprend.
Confirmer un changement de matière ou de profil démarre une partie vierge.
Échap en jeu quitte la partie. Le terrain disparaît à la fermeture.

## VR solo

Les équipes VR sont classées par nombre de parties terminées avec succès sur ce PC,
avec priorité à Planète, Faune et Moteur en cas d’égalité puis ordre alphabétique. Le compteur démarre à zéro et reste dans dashboard.json.
Le filtre Sans mandat dans Système suit le même classement.

Trois commandes peuvent coexister, en VR comme en Flat.

- **Jouer** affiche la révision du dernier exécutable identifié et vérifie son SHA-256.
- **Compiler** affiche la révision des sources locales si elle diffère ou si le jeu
  n’est pas encore compilé. Une compilation réussie remplace la version jouable.
- **Pull** affiche le prochain commit à intégrer aux sources, sans recompiler.

**Jouer** reprend le dernier jeu compilé, même après plusieurs Pull. Compiler
enregistre dans `OASIS.session-revision.json` la branche, la révision, le SHA-256
de l’exécutable, le dossier de départ, les arguments, les paramètres et les chemins
des ressources. Le jeu utilise son dossier `build`, sans copie temporaire des sources.
Conserver ensemble Release, session, vehicle-lab et les autres ressources du build.

Les équipes gardent leurs paramètres de démarrage. Faune ouvre Sweni, Végétation
active son mode planète et les laboratoires Social et Hair utilisent leur propre
version de Lara. Leurs services démarrent au moment de jouer. Torque et Vulkan
conservent le dossier utilisé par leurs sauvegardes. Les choix de manette et de
partie Flat restent modifiables au lancement.

Pour un ancien jeu, le premier clic sur Jouer complète automatiquement l’inventaire.
Le lanceur lit les éléments nécessaires dans Git à la révision de l’exécutable,
réutilise les modèles déjà identifiés et prépare les ressources manquantes.
Cette opération nécessite que les objets de cette révision restent accessibles.
Elle ne change ni la branche ni les sources locales. Les lancements suivants
utilisent directement l’inventaire enregistré, sans Git ni nouvelle préparation.

Le retard indique le nombre de clics restants jusqu’à la dernière
révision connue. Une fusion compte pour un pas, en privilégiant le premier parent.
F5 et la vérification périodique actualisent la cible. Chaque Pull recalcule le retard.
On peut compiler et jouer entre deux Pull ou continuer à avancer sans compiler.

Une branche sans copie propose Installer. Le lanceur retrouve les chemins par
git worktree list puis cherche les clones frères OASIS-*. À défaut, il
crée OASIS-NOM à côté du lanceur. Installer peut télécharger les assets.

Pull avance seulement la branche sélectionnée jusqu'à la révision affichée.
Quand la cible GitHub est un ancêtre de la copie locale, **Reculer** permet de
revenir directement à la révision affichée. Le lanceur vérifie les modifications
locales et conserve le commit de départ sous `refs/oasis/avant-recul/<branche>/<commit>`.
L’actualisation seule ne déplace aucune branche locale. Deux historiques qui ont
chacun leurs propres commits restent bloqués. Après le retour, utiliser **Compiler**
si **Jouer** affiche encore la révision précédente.
Compiler appelle son build.bat puis vérifie OASIS.exe et inscrit son identité.
Les tâches d'équipes différentes peuvent se
chevaucher. Une partie à la fois dans le lanceur. Les journaux des scripts
sont dans .oasis-local. Un clic sur Bloqué indique la raison.

Croix ou stick pour se déplacer, A pour choisir, B pour revenir. Choisir Quitter dans Système.
Souris, flèches et Entrée fonctionnent aussi.
