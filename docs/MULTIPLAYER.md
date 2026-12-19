# OASIS Montréal • Solo et Split

Depuis `team/multiplayer`, lancer `pull_compile_run.bat` sans argument.
Pour relancer le même exécutable, utiliser `run.bat`. Une fenêtre sans bordure
de 1920 × 1080 s'ouvre sur l'écran principal. Elle se réduit à la taille
disponible en 16:9 sur un écran plus petit. Aucune session OpenXR n'est créée.
Le SDK et le chargeur restent liés au projet.

**Solo** est présélectionné. Stick gauche ou croix pour choisir, A pour jouer,
B pour quitter. Le clavier accepte aussi les flèches, Entrée et Échap.
Le choix précède le chargement de la planète.

- Solo utilise toute la fenêtre et la manette qui confirme pour le FourTrax.
- Split attribue les deux premiers ports XInput au FourTrax à gauche et au
  Big Red à droite. F échange les vues. Une déconnexion freine le véhicule
  et réserve sa place au même port. Échap quitte le jeu.

## Au départ

Devant les guidons, prendre à gauche pour le huit de boue fatale et son
croisement à niveau, à droite pour la boucle étroite de sable et ses cinq
sauts. Les douze tas de Capacités et le bassin se trouvent à gauche du départ.
Derrière, suivre le chemin vers la rue. Le cabanon sépare l'atelier du parc
en herbes hautes. La chaussée de 9 m suit la Terre sur les terres émergées.
Les bandes de feuillus s'étendent sur 100 m de chaque côté hors dégagements.

Le banc et la corbeille sont côté parc. L'abribus, la borne et le lampadaire
sont côté club. Entrer au milieu de la façade. La batterie, la guitare, la
bibliothèque, la causeuse et la petite table occupent le rez-de-chaussée.
Monter par le côté est. À proximité d'un des quatre bureaux, A prend la main
sur le PC. Utiliser le stick droit pour la souris, RT et LT pour les deux
boutons, A ou B pour quitter le poste. Les deux joueurs peuvent utiliser des
postes distincts. Chaque machine démarre à la demande avec ses propres données.

## Commandes

| Commande | Au guidon | À pied |
|---|---|---|
| Stick gauche | Direction | Marche |
| Stick droit | Regard | Visée |
| Clic du stick droit | Vue au guidon ou poursuite | |
| A | Descendre | Remonter près de son véhicule |
| RT | Accélérer | Creuser puis lancer, ou projeter |
| LT | Frein avant, recul automatique sur FourTrax | |
| B | Frein arrière | |
| Y | Couper ou démarrer le moteur | |
| X | Détacher ou attacher un équipement du FourTrax | Outil suivant |
| RB | Lever ou abaisser l'équipement | Outil suivant |
| LB | Phare du Big Red | Outil précédent |
| Croix | Orienter la chute, ou changer de rapport sur Big Red avec haut et bas | |
| Bouton Affichage | Replacer son véhicule et remonter | Idem |

Sur le FourTrax, maintenir la flèche gauche ou droite en attachant
avec X pour choisir la lame ou la Berco. Sur le Big Red, RT engage la
première au point mort. Pour reculer, relâcher RT, immobiliser le véhicule,
descendre jusqu'à la marche arrière et accélérer.

À pied, le cycle comprend mains libres, pelle, neige, boue, eau et mousse.
Viser le sol avec la pelle. Relâcher la gâchette entre deux actions.
Chaque pelle garde sa charge lors d'un changement d'outil.

## Validation

Le test portable `tools/test_local_coop.cpp` vérifie les places, les changements
de côté, le départ des deux châssis au Y et deux charges de pelle.
`tools/test_coop_landscape.cpp` vérifie le même atlas, les matériaux, les
dévers, la boucle de sable, les tas, la rue, la pente du cabanon et l'escalier.
Ces tests ne couvrent ni les appareils physiques ni la présentation DX12.

Sur Windows, vérifier le démarrage sans casque, les deux vues, le changement
de côté en mouvement, le choix Solo et la reprise après déconnexion.
Comparer les dépôts au même endroit puis séparer les joueurs. Le journal
`.oasis-local/basalt-latest.log` contient les lignes `coop fps=` sur fenêtres
de cinq secondes après 32 images de démarrage. Ces moyennes ne suffisent
pas à valider la stabilité à 72 Hz.

## Limites de ce jalon

Le sol proche couvre les deux vues. Le monde distant, le ciel et certaines
décisions de visibilité suivent encore J1. Chaque joueur garde son véhicule.
Les outils sont indiqués dans le titre de la fenêtre, les avatars à pied
et les collisions entre joueurs restent à intégrer. La validation du rendu, de la garde au sol
du modèle final, du comportement des PC et des 72 Hz nécessite Windows et DX12.
Le log `coop shed_max_gap_mm` mesure la variation de hauteur des appuis du
modèle importé. Le réseau et les configurations de trois à huit joueurs
restent des étapes ultérieures.
