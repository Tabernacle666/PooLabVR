# Réception du quartier 1994

- Un seul îlot construit, pas de boîtes d'immeubles dispersées en exploration libre.
- 402,336 m entre axes dans le repère cartésien de la planète, chaussée 8 m, marquages aux intersections.
- Un immeuble de quatre étages, bureaux meublés par le catalogue architectural natif, pièces éclairées, fantômes, studio dédié avec Rockstar 1994 et guitare modélisée.
- Trottoir droit et coin PATCH-008, abribus PATCH-010, bornes PATCH-002, cabanon PATCH-016 au centre et éclairage au sodium sur quatre axes.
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

## Réseaux de rue du Québec en 1994

En exploration libre, `run.bat` charge le quartier et ses réseaux. Depuis le point de départ à pied, le premier transformateur se trouve à 6,45 m vers X négatif, à la hauteur du joueur le long de la rue. En face, la première tête cobra éclaire la chaussée le soir. Avancer de 44 m vers Z positif pour voir la première borne. Les anciennes compositions de mesure conservent PATCH-003.

[Scène Blender modifiable](../patches/Reseaux-Quebec-1994.blend) · [Détail du bois](../patches/Reseaux-Quebec-1994-bois.png)

![Étude Blender des espacements sur route simplifiée](../patches/Reseaux-Quebec-1994.png)

Ce rendu Blender montre les modèles et les espacements sur une chaussée de présentation. Le jeu garde le terrain, les bâtiments et le mobilier de l’îlot. Les valeurs suivantes sont des choix de simulation pour une rue québécoise de faible densité.

| Réseau | Implantation dans le carré de 1 000 × 1 000 m |
| --- | --- |
| Distribution | Deux alignements de 24 poteaux en bois, pas de 40,2336 m. Fût hors sol de 9,96 m, traverse, isolateurs en porcelaine, ferrures, mise à la terre et plaque 78. Un transformateur toutes les quatre stations. |
| Fils | 46 portées, chacune avec six lignes. Trois conducteurs de 16 mm à 9,96 et 10,28 m, faisceau de 46 mm à 7,73 m, télécommunications de 38 et 24 mm à 6,18 et 5,72 m. Flèches paraboliques de 38 à 57 cm. |
| Éclairage | 108 mâts sur quatre axes. Pas de 36,576 m, retrait de 60 cm derrière la largeur de trottoir. Vasque à 8,247 m. L’horloge du ciel commande ensemble l’émission et les faisceaux ambre. |
| Aqueduc | 28 bornes espacées de 134,112 m, côté opposé aux mâts, prise principale vers la voie. La partie enterrée reste sous le sol. |
| Drainage | 24 grilles près des bordures de l’îlot construit. Les trois regards et leurs cadres restent en place. |

Le carré est centré sur l’îlot, de −298,832 à 701,168 m sur les deux axes locaux. Les nouvelles constructions et les couronnes d’arbres réservent les emprises. Les anciennes sauvegardes de bâtiments sont relues telles quelles. La végétation utilise une clé de cache distincte en exploration urbaine. Aucune implantation hors du carré. Le trajet transcanadien demandera d’appliquer ces stations au chaînage des routes, avec des ancrages adaptés aux virages et aux changements de pente.

### Production et vérification

- Les GLB autonomes de `assets/urban1994` sont partagés par les instances du registre. CMake les copie à côté du programme. Blender sert à la création uniquement. Pour reconstruire les modèles et la scène depuis le générateur, lancer `blender -b -t 4 --python-exit-code 1 -P tools/urban1994.py` depuis la racine. Cette commande remplace les modèles et le fichier Blender.
- La carte linéaire du bois stocke la hauteur dans le rouge et la rugosité dans le vert. Le shader des objets rigides parcourt le relief sur 8 mm, avec un fondu commun aux deux yeux de 2 à 6 m. Le réglage SPOM d’ORBIT coupe ce parcours et conserve les normales. Le relief optique ne modifie pas la collision.
- `tools/test_urban_services.cpp` vérifie les effectifs, les appuis, les raccords, les dégagements et la parcelle de construction. Le journal `urban_services` donne le nombre de sources et de pièces installées. Rechercher aussi `asset_unavailable` en cas de modèle absent.
- À contrôler sur Quest en roulant et à pied, de jour puis de nuit, notamment le scintillement des câbles, le relief stéréo, les ombres et le temps de trame. Le rendu Blender ne mesure pas les performances du jeu.

### Références de conception

- [Hydro-Québec, lignes de distribution](https://www.hydroquebec.com/sefco2015/fr/demande-travaux-amenagement-servitude-ligne-distribution.html) et [identification des étages](https://pannes.hydroquebec.com/securite/lignes-electriques/savoir-reconnaitre-fil-moyenne-tension.html).
- [Régie de l’énergie, scénarios de portée de 40 et 50 m](https://www.regie-energie.qc.ca/fr/participants/dossiers/R-3964-2016/doc/R-3964-2016-B-0053-SeanceTrav-Doc-2016_06_29.pdf).
- [Ville de Montréal, guide d’éclairage, historique du sodium et fiches de luminaires](https://ville.montreal.qc.ca/executiontravaux/file/1119/download?token=8JEf133N).
- [Ville de Trois-Rivières, normes municipales de 2024, sections 5.1.3 et 5.6](https://conseil-v3r.maruche.ca/api/public/topics/download-file/58b1ee41-b25e-4aa0-cfe1-08dcfffa9c3e/N%26M%20V3R%20version%20F%C3%89VRIER%202024%20compress%C3%A9.pdf?isPublic=true). Ces références contemporaines servent de repères géométriques pour la reconstitution.

### Branchement d’abonné

Les 28 bornes supposent que l’aqueduc parcourt les quatre rues sur toute leur longueur. Sur le seul pourtour de l’îlot de 402,336 m de côté, le même pas donne 12 bornes. La densité dépend des rues desservies et de leur vocation. Voir les [normes de Lévis, édition 2011, page 44](https://www.ville.levis.qc.ca/fileadmin/Documents_PDF/normes-procedures-2011.pdf#page=44).

Le bureau, les constructions restaurées et celles du lanceur passent par `Drops::Survey` et `Drops::Connect`. Le compteur reste à 1,54 m. Les styles 1978 et 1991 sont des interprétations et restent stables pour un même identifiant. Le coffret téléphonique contient une embase à huit contacts sous le volet. La paire extérieure est distincte de la prise d’abonné. Repères visuels et techniques disponibles chez [Bell](https://soutien.bell.ca/Telephonie/Ligne_telephonique/Comment_installer_le_cablage_telephonique_moi_meme), dans le [manuel Bell System de 1979](https://www.telephonecollectors.info/index.php/browse/document-repository/catalogs-manuals/bell-system-we/manuals-by-date/3457-bstr-pub-47101-9-79/file#page=30) et sur les photos de [Québec](https://www.tomsideelectrique.com/post/coffret-electrique) et de [Grenville-sur-la-Rouge](https://propriodirect.com/laurentides/grenville-sur-la-rouge/maison-a-etages-a-vendre/481-rue-principale-24361589).

Le calcul privilégie la portée libre la plus courte parmi les pans opaques admissibles et les supports à moins de 45 m. Les enveloppes horizontales des arbres, bâtiments, lampadaires et autres poteaux sont exclues sur toute la portée. Les trois paraboles partent des niveaux réels du modèle de poteau. La hauteur monte par pas de 10 cm si la flèche réduit trop la garde au-dessus du terrain tangent. Les coefficients de flèche, les diamètres et les limites de hauteur sont des choix de décor. Un essai synthétique de 100 étages valide la hauteur d’accroche du solveur. Le catalogue et les limites de chargement des bâtiments restent inchangés.

Dans le journal, chercher `urban_drop id=2001` après le chargement. Le champ `status=aerial` indique les trois liaisons. `pending` attend la végétation, `capped` indique des coffrets sans portée libre et `no_wall` signale l’absence de mur admissible. Les valeurs sont en mètres. Une construction qui masque une portée déclenche une nouvelle recherche. Les réseaux intérieurs, la simulation électrique et le raccord souterrain restent hors du test.

Pour reproduire les images depuis la racine avec Blender 4.3 et les en-têtes nlohmann/json installés, les commandes suivantes remplacent les fichiers générés du lot.

```sh
c++ -std=c++20 -O2 tools/test_service_drops.cpp src/core/building/BuildingGeometry.cpp src/core/building/BuildingPlan.cpp -o /tmp/drops
/tmp/drops /tmp/pilot.txt
blender -b -t 4 --python-exit-code 1 -P tools/branchements1994.py
blender -b -t 4 --python-exit-code 1 -P tools/inspect_service_drop.py -- /tmp/pilot.txt
```

La vue du bureau utilise les façades et les coordonnées exportées par le test sans arbres. La rue est simplifiée pour isoler le branchement. Le test vérifie aussi un arbre sur le tracé, un changement de poteau, un immeuble interposé, le blocage complet et les quatre orientations du catalogue.
