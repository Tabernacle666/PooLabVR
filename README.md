# OASIS • Montréal 1994

Dans OASIS-INTEGRATION, ouvrir `run.bat` avec Git et Python 3.10+ (Tk)
sous Windows 10 ou 11. `pull_compile_run.bat` actualise aussi le lanceur
en avance rapide. Les jeux se compilent dans les copies des équipes.

## Mettre à jour le lanceur

Depuis Solo ou Split, appuyer sur Haut puis A, ou cliquer sur
**Lanceur · Pull | Compile | Restart**. Le nombre précédé de + indique
les commits manquants sur `integration`. Un seul appui récupère le code,
vérifie les imports Python, avance la branche, compile le lanceur et le
redémarre. Les copies Flat et VR restent inchangées.

Le bouton est grisé pendant une tâche ou une partie. En cas d’erreur,
le lanceur reste ouvert et affiche la cause.

## Quest 3S · Déploiement autonome

Dans **VR Solo**, le premier bouton **Quest 3S** reste visible sur chaque page. Depuis Solo, appuyer sur Bas puis A ou cliquer sur **Déployer par USB**. La version affichée vient de la dernière actualisation. Le clic vérifie de nouveau `team/quest3s`, récupère l’APK ARM64 signé de cette révision et contrôle son contenu. Aucune copie de travail de l’équipe n’est requise. Les modifications locales et les autres branches restent en place.

1. Sur le casque, quitter Quest Link. Si une partie est ouverte, faire **Y → Quitter** pour sauvegarder.
2. Si le casque manque, brancher le câble USB, autoriser le débogage sur le Quest puis choisir **OK** sur le PC. Une interruption après installation reprend le démarrage ou la vérification. **Annuler** rend la main au lanceur et conserve toute installation terminée.
3. Le bouton indique la version, l’installation, le démarrage puis la première soumission stéréo OpenXR. Débrancher quand la colonie apparaît. Le jeu continue dans le casque.

Le lanceur réutilise ADB du déployeur précédent ou du SDK Android. Au besoin, il récupère les outils Android depuis Google. Le mode développeur du Quest et le pilote Oculus ADB sur Windows restent nécessaires. En cas de panne réseau, le lanceur propose la révision locale disponible et affiche sa version avant tout envoi. Une signature incompatible interrompt la mise à jour. Le lanceur ne désinstalle jamais le jeu.

**Rapport musée** récupère la dernière visite effectuée avec **Y → Musée Vulkan / Bench** depuis la version 0.3.0. Le lanceur accepte les cinq salles de la 0.3, les dix salles des versions 0.4 et 0.5 et les huit salles de la 0.6 avec les quatre mesures MG2. La visite fonctionne casque débranché. Depuis la 0.4, après un arrêt forcé, relancer le jeu et le musée permet de reprendre au point enregistré, après la salle interrompue. Le lanceur décompte séparément les erreurs, dépassements de délai et reprises. Une fois la conclusion entendue, rebrancher le Quest éveillé et cliquer sur le bouton. Le lanceur affiche la date et le verdict, copie le CSV dans `.oasis-local/quest3s-musee.csv`, puis ouvre le dossier. Le détail est aussi ajouté au journal USB. Cette lecture laisse la partie en cours et l’APK en place. Une visite interrompue produit un rapport incomplet. En cas de déconnexion, rebrancher et choisir **OK**.

**Journal USB** ouvre `.oasis-local/quest3s.log` dans le dossier du lanceur. Il conserve les étapes horodatées, la révision, l’empreinte SHA-256 de l’APK, le modèle du casque, le résultat ADB et les messages de démarrage du jeu. Le fichier précédent est conservé lors de la rotation à 1 Mio.

## Fairlady · Atelier audio

Le bouton **Fairlady** à droite de Split ouvre la banque de moteurs. La première ouverture compile l’atelier Windows x64 avec CMake 3.21 ou plus récent, Visual Studio avec les outils C++ et le SDK Windows. Les ouvertures suivantes réutilisent le programme jusqu’à une modification des sources ou des ressources. Le journal se trouve dans `.oasis-local/fairlady/fairlady.log`. Fairlady fait partie d’`integration` et suit la mise à jour du lanceur. Aucune installation d’équipe ni connexion de casque ou de manette n’est nécessaire.

| Commande | Fonction |
|---|---|
| Clic sur une carte ou croix puis A | Charger la recette et démarrer au ralenti |
| RT / LT ou W / S | Accélérer et freiner dans tous les écrans |
| Curseur Gaz en bas | Maintenir une ouverture pendant l’édition. Espace ou Relâcher ramène à zéro. Les commandes physiques reprennent la main dès qu’on les actionne. |
| Curseur Pente, bouton Plat | Régler la route de −10 à +10 % ou revenir sur le plat |
| F1 / F2 | Conduite ou montage de la chaîne mécanique |
| F3 / F5 | Éditeur de son ou mixage |
| F4 | Banc, charge de 0 à 6 000 N, pente, forces et convertisseur |
| F6 ou B | Revenir à la banque. X alterne entre origine et réglages personnels avant de choisir un moteur. |
| F7 / F8 | Réglages mécaniques ou visuels |
| M / F11 | Couper le son ou basculer en plein écran |
| F9 sur une carte Devil | [Atelier de construction et plages de réglage](fairlady/ATELIER.md) |
| F10 ou bouton Studio | [Ford 6,6 TD et WRX 2,0 T · fiches mécaniques, banc et console](fairlady/STUDIO.md) |

**23 cartes**. Les références sont Viper pour le V10, Cobra pour le V8 sport et K10 350 pour le V8 de berline ou de camion. La Gallardo garde sa cadence régulière. Les Z31 Devil V6 et V8 gardent la mécanique de juillet. Le V4 Devil de 1,48 L est un point de départ pour construire une variante. La Cobra correspond au bloc isolé du quatrième passage, sans prétention de reproduire la mécanique d’un 427.

Sur les six cartes Devil, **F9** permet de modifier les bancs, les tubes et la cadence sous charge, de rappeler la reprise ou de revenir à la conduite libre. Chaque carte a trois copies A/B/C sous `%LOCALAPPDATA%\FairladyLab\Library\References`. **Mes réglages enregistrés** privilégie la copie A, puis les composants individuels sauvegardés avec **Seal**. Les cartes chargent les valeurs d’usine par défaut. Un changement de moteur abandonne les modifications non enregistrées. Les composants et copies gardent une sauvegarde précédente en `.bak`.

La Z31 du 17 juillet conserve la 0.6.0-r2 et sa clé indépendante `Z31_060_R2`. Z31 Legacy quitte la grille. Son ancienne clé demeure lisible pour les packs importés. La Z31 V8 d’origine, le K10 350, le 6,2 IDI et le 6BT conservent leurs paramètres de Fairlady 0.10.1.

Les douze cartes OASIS comprennent les dix profils classiques, la GT94 d’origine et la GT94 verte Devil. Le banc fournit le régime et la charge avec une transmission approximative. F3 et F5 ouvrent le mélangeur spécifique à ces profils. Pour travailler sur le moteur de la GT, choisir **Z31 Devil V8** puis **F9**. Le laboratoire reste indépendant des réglages de jeu. En conduite réelle, le DSP de la GT utilise la télémétrie et l’orientation de la tête du joueur.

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
Si 18 commits manquent, choisir Pull sur l’un des boutons. Les deux passent
à Compiler après la mise à jour, puis à Jouer après une compilation réussie.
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

Les équipes team/* sauf multiplayer et quest3s sont classées par nombre de commits
distants manquants, du plus grand au plus petit. F5 actualise le classement.
Une branche sans copie propose Installer. Le lanceur retrouve les chemins par
git worktree list puis cherche les clones frères OASIS-*. À défaut, il
crée OASIS-NOM à côté du lanceur. Installer peut télécharger les assets.

Pull avance seulement la branche sélectionnée jusqu'à la révision affichée.
Compiler appelle son build.bat puis vérifie OASIS.exe et inscrit son identité.
Jouer appelle son run.bat. Les tâches d'équipes différentes peuvent se
chevaucher. Une partie à la fois dans le lanceur. Les journaux des scripts
sont dans .oasis-local. Un clic sur Bloqué indique la raison.

Croix ou stick pour se déplacer, A pour choisir, B pour quitter le lanceur.
Souris, flèches et Entrée fonctionnent aussi.
