# OASIS • Montréal 1994

Dans OASIS-INTEGRATION, ouvrir `run.bat` avec Git et Python 3.10+ (Tk)
sous Windows 10 ou 11. `pull_compile_run.bat` actualise aussi le lanceur
en avance rapide. Aucun moteur ne se compile dans ce dossier.

## Mettre à jour le lanceur

Depuis Solo ou Split, appuyer sur Haut puis A, ou cliquer sur
**Lanceur · Pull | Compile | Restart**. Le nombre précédé de + indique
les commits manquants sur `integration`. Un seul appui récupère le code,
vérifie les imports Python, avance la branche, compile le lanceur et le
redémarre. Les copies Flat et VR restent inchangées.

Le bouton est grisé pendant une tâche ou une partie. En cas d’erreur,
le lanceur reste ouvert et affiche la cause.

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

Les équipes team/* sauf multiplayer sont classées par nombre de commits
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
