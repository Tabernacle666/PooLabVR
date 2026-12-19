# OASIS à deux sur un écran

Premier jalon de `team/multiplayer`. Le lancement sans argument de
`pull_compile_run.bat` compile puis démarre les deux vues. Pour relancer
le même exécutable, utiliser `run.bat`. Le jeu reprend le chargement de
la Terre de BETA, puis initialise directement la fenêtre DX12 avant toute
création de session OpenXR. Le SDK et le chargeur restent liés au projet.

Deux manettes XInput pilotent le FourTrax (J1 à gauche) et le Big Red
(J2 à droite) sur l'aire de manutention de Montréal. La barre de titre indique
l'outil actif. F inverse les côtés et Échap quitte. En cas de déconnexion,
le véhicule freine et la place reste réservée au même index XInput.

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
de côté, deux châssis sur une parcelle de l'atlas et deux charges de pelle.
Il ne couvre ni les appareils physiques ni la présentation DX12.

Sur Windows, vérifier le démarrage sans casque, les deux vues, le changement
de côté en mouvement, le redimensionnement et la reprise après déconnexion.
Comparer les dépôts au même endroit puis séparer les joueurs. Le journal
`.oasis-local/basalt-latest.log` contient les lignes `coop fps=` sur fenêtres
de cinq secondes après 32 images de démarrage. Ces moyennes ne suffisent
pas à valider la stabilité à 72 Hz.

## Limites de ce jalon

Le sol proche couvre les deux vues. Le monde distant, le ciel et certaines
décisions de visibilité suivent encore J1. Chaque joueur garde son véhicule.
Les outils sont indiqués dans le titre de la fenêtre, les avatars à pied
et les collisions entre joueurs restent à intégrer. La scène reprend les tas
et le bassin de Capacités. Les deux circuits, la route boisée, le parc,
le cabanon, la rue et l'immeuble social restent à construire. Le réseau
et les configurations de trois à huit joueurs sont des étapes ultérieures.
