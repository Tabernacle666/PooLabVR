# Planète Lean · Spatial

Lancer **Planète Lean** dans Intégration avec le parcours habituel de compilation et de jeu VR solo. La Terre démarre en main, sur le globe historique. Le comparateur de surface occupe le premier écran du poignet.

| Commande | Action |
| --- | --- |
| Manette PC, LB ou RB | Surface précédente ou suivante |
| Manette PC, X | Masquer ou réafficher la page de comparaison |
| Quest, A lorsque la Terre est en main | Surface suivante |
| ORBIT, main droite vide | Maintenir SELECT et incliner le stick horizontalement pour changer de surface. AUX quitte la page ou la rappelle depuis la racine. |
| Croix directionnelle | Visites et catégories habituelles |

La ligne encadrée indique la surface active. Une flèche indique une demande en attente. Un tiret indique un fichier indisponible. Les compteurs de blocs sont cumulés depuis le démarrage et comptent les décodages hors cache. Le gain correspond au poids complet des fichiers, sols compris. Pendant la conversion le poids Spatial est provisoire. En cas d'erreur de fabrication, consulter `.oasis-local/world50/spatial-error.log` dans le dossier Lean.

## Suivi sur le PC

La fenêtre de Planète Visites est réutilisée sous le titre **Planète Lean • Spatial**. Elle démarre à la compilation si une préparation est nécessaire. Chaque étape affiche sa propre progression et son estimation du temps restant. La fabrication tient compte des octets de la référence déjà traités. La durée de relecture des tuiles conservées et les pauses sont exclues de la vitesse de compression.

La croix et Échap réduisent la fenêtre. Le bouton de pause permet de reprendre dans la même fenêtre. Le processus est indépendant d’Intégration. Si le processus lui-même a disparu, Intégration mis à jour relance la préparation grâce au fichier spatial.pending. Une pause volontaire est conservée. La reprise utilise le convertisseur de la compilation initiale. Le jeu et le poignet restent utilisables pendant le travail.

## Archives

La compilation de la cible de déploiement démarre un processus local de priorité basse. La fenêtre de jeu peut s'ouvrir pendant son travail. Le processus lit `../OASIS-PLANETE-VISITES/.oasis-local/world50/world50.gpu` avec GENERIC_READ et partage lecture, écriture et suppression. Le chemin peut être redirigé par OASIS_LEAN_SOURCE. Il ne prend aucun verrou du producteur de Visites. Seul le processus Spatial prend son propre verrou dans le dossier Lean.

1. Copier la référence Z3 dans `.oasis-local/world50/world50.gpu`. Le répertoire est propre à Lean. Une référence existante d'une autre origine doit être identique pour être adoptée.
2. Lire les blocs 128 × 128 et leurs bords partiels, vérifier les empreintes des tuiles et les CRC des blocs, inverser DEFLATE et la pyramide Z3 en entiers.
3. Prédire la hauteur du quatrième coin avec les trois voisins connus. Coder l'écart signé et la classe de couverture par fréquences locales adaptatives. Les voisinages de signe opposé partagent les mêmes compteurs. Les bords initiaux sont codés avec des voisins absents à zéro. Chaque bloc est indépendant.
4. Décoder le candidat et comparer les hauteurs et la couverture entières. Si le candidat ne réduit pas le poids, conserver le bloc Z3 original. Le marqueur de tuile OASW50S1 et une seconde longueur nulle indiquent un bloc Spatial. Une seconde longueur positive conserve les deux flux Z3 et leur étiquette.
5. Publier `.oasis-local/world50/world50-spatial.gpu` seulement après contrôle du catalogue et des tuiles. À la prochaine compilation, la copie et la conversion reprennent sur les fichiers partiels. Une autre génération de la source ne remplace jamais une référence publiée.

Le dossier Lean doit pouvoir contenir la copie et le candidat. Les deux fichiers de données occupent au plus deux fois la taille de la source, hors outils et journaux. L'original de Visites reste en place. Aucun téléchargement de géographie n'est exécuté. La construction standard d'OASIS garde ses dépendances NVIDIA.

## Portée

Legacy conserve la grille world.geo avant remplacement par la croûte. World50 et Spatial partagent les règles de raccord, la simulation et la végétation OASIS. La bascule maintient la direction et la position géographique. À pied, la hauteur est ajustée au changement de sol. Le décodage des blocs spécifiques à Spatial est sur CPU. Les blocs Z3 restent sur le chemin CUDA nvCOMP du moteur. Le nombre de blocs effectivement réencodés dépend du lieu. Les archives sont des ressources locales et ne sont pas enregistrées dans Git.

Les tests hôtes test_world50_spatial.cpp et test_world50_spatial.py vérifient les primitives, les modes, la copie et la reprise. test_spatial_switch.cpp emploie la sortie CUDA connue du jeu de test polaire. Ces essais ne mesurent pas le temps de trame OpenXR.
