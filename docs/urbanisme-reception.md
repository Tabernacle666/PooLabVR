# Réception du quartier 1994

- Un seul îlot construit, pas de boîtes d'immeubles dispersées en exploration libre.
- 402,336 m entre axes dans le repère cartésien de la planète, chaussée 8 m, marquages aux intersections.
- Un immeuble de quatre étages, bureaux meublés par le catalogue architectural natif, pièces éclairées, fantômes, studio dédié avec Rockstar 1994 et guitare modélisée.
- Trottoir droit et coin PATCH-008, abribus PATCH-010, borne PATCH-002, cabanon PATCH-016 au centre, quatre lampadaires aux coins.
- Les anciennes compositions de benchmark ne chargent pas l'îlot auteur. Le moteur de résidence, SurfaceSupply et MG2 restent la base Integration.

La réception créateur reste conditionnée à la compilation et à la vérification de l'expérience VR complète.

## Lanceur de bâtiments — catalogue 1994

- Le lanceur orange est équipé à droite au démarrage de la réception urbaine normale. Même gâchette que SCORIA, mais elle publie un bâtiment fixe au lieu de produire un projectile. Le changement d'outil conserve la commande habituelle (A / clic du stick droit).
- Stick droit seul : gauche/droite, une recette; haut/bas, une famille (16 recettes). Répétition après maintien et zone neutre à l'équipement. Le stick appartient au lanceur tant qu'il est équipé; reprendre un autre outil pour tourner avec le stick.
- ORBIT affiche une perspective raster générée à partir des pièces réelles de la recette et ses dimensions en mètres (L × P, H et surface au sol). Le contour vert/rouge au sol est le seul aperçu dans le monde, indépendant du registre et de la résidence MG2.
- 96 recettes stables : 16 résidentielles, 16 commerces, 16 santé/éducation, 16 services publics, 16 services privés, 16 industrielles. Les volumes fixes et leurs ouvertures, vitrages, dalles, escaliers, luminaires et pièces sont produits par les recettes natives. Première passe architecturale, toits plats; l'agencement métier, enseignes, ameublement et équipements détaillés restent des chantiers par recette.
- Le terrain de la partie est conservé. Une parcelle de développement à l'est de l'îlot d'accueil (coordonnées relatives aux axes : X 225–385 m, Z 20–385 m) est libérée des arbres dès la génération, avec pelouse native intacte. Ailleurs, le contour refuse les arbres déjà présents et les autres bâtiments; routes, trottoirs et principaux mobiliers gardent leurs emprises. Les grandes recettes demandent un terrain de support suffisamment horizontal. Aucune destruction automatique d'arbre.
- Les placements sont restaurés depuis `urban-placements-v1.bin` dans le répertoire de sauvegarde des bâtiments; les dégâts utilisent le journal de chaque bâtiment (`urban-<id>.v2.json`). Pas de duplication des maillages ni de chargement des 96 bâtiments à l'avance. Le cache des plantes ne dépend pas des placements.
- Vérification portable : `tools/test_urban_recipes.cpp` : dimensions, identité des composants, contact indexé, miniature réelle distincte et aller-retour du journal des dégâts pour les 96 recettes, 38 147 composants au total. La compilation Windows/DX12/HLSL et l'essai VR restent à confirmer.
