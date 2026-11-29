# TERR-06.A — Agrégation architecturale substitutive MG2

Statut : contrat de réalisation, audit source et baseline établis. **Implémentation moteur non réalisée ni qualifiée dans ce commit.** Révision auditée : 9633ae16ec5c2c7a45332595184bae60e752aaaa. Une seule livraison fonctionnelle ultérieure sur main ; pas de succession de modifications spéculatives du benchmark.

## 1. Décisions du créateur (conversation pivot du 29 novembre)

- Le seul invariant directeur est l'expérience du créateur. La fidélité physique et la microgéométrie à toutes les distances ne sont pas des invariants indépendants.
- Phase 1 : obtenir 72 Hz sur l'immeuble intact dans COOLPRIT. Ne pas intégrer la destruction, des classes de dommages, des seuils de distance artistiques, ni un système universel de niveaux. Conserver la précision MG2 de 1,1 px, le patrimoine détaillé, le sol, les feuillus, les fruitiers, les shaders d'éclairage, le parcours et l'observateur.
- La zone difficile mesurée sert à calculer la tolérance de conception du fabricant. **Elle ne prescrit pas un intervalle d'activation.** MG2 choisit la représentation d'après son erreur projetée. Une alternative peut être utile bien au-delà de la zone d'étude.
- Le level design est un partenaire du moteur. Les bureaux tiennent déjà 72 Hz en jeu normal avec marge selon le créateur ; ne pas créer de transitions entre deux pièces pour satisfaire une hiérarchie arbitraire. Regarder vers les étages supérieurs expose encore le coût extérieur. Ne pas prétendre que loin/proche bénéficient d'une marge MG2 démontrée.
- Phase 2 seulement : refabriquer les représentations altérées depuis le patrimoine courant. Une explosion produit un événement temporaire, puis un nouvel état stable ; la poussière masque la refabrication de la silhouette (rebuild-time), l'approche du joueur laisse le temps de refabriquer la réalité locale (walking-time). La persistance est à sens unique : retirer les anciennes versions après les fences, réutiliser les régions intactes. Pas de catalogue de variantes de dommages ni de fallback classique global.
- Exemples artistiques déjà tranchés : impact de balle peut disparaître entièrement dans une représentation éloignée ; graffiti devient quelques pixels de couleur ; porte soufflée par une empreinte circulaire : ouverture de porte préexistante, deux extrusions de la cavité dans le mur, deux fragments de porte figés au sol ; pavillon S coupé au laser : masse absente et silhouette de masse tombée, conséquences lumineuses/occlusion utiles. Ne pas transformer les effets localement imperceptibles en exceptions imposant une simulation exhaustive à distance. Aucune taxonomie de dommages à coder en phase 1. Ne pas rouvrir le débat sur ces décisions.

## 2. Baseline reproductible et tolérance

BENCH historique : [journal brut](diagnostics/sessions/20261129-060730-110-bench-36952/OASIS.log), binaire 0f619368b9bcbd4ba19ce3e9458a64fe6216c563, capture 5efb4ff3. Marche 5 km/h, 10 s warmup puis 180 s. Façade pilote Z=152,621 m (confirmée par coolprit_route). Plateau 45–75 s de marche : Z=-39,519 à +2,069 m, soit 192,140 à 150,552 m longitudinalement ; six fenêtres de 5 s à 18 FPS. 75–80 s = 21 FPS. Médians du plateau : 148547 instances caméra, 1136 tuiles, 282 meshes/pages MG2, 283 clusters, 20321 triangles MG2. Vers 50 m (145–150 s) : 72 FPS, 70449 instances caméra, 282 pages, 321 clusters, 22901 triangles MG2. Les triangles MG2 rapportés sont ceux du patrimoine sélectionné mutualisé, pas la somme des triangles rendus pour toutes les instances. Le plateau n'est pas causé exclusivement par un nombre de triangles établi par ces compteurs.

COOLPRIT baseline : [journal brut](diagnostics/sessions/20261129-115548-358-coolprit-17168/OASIS.log), sur main 9633ae16. Départ X=16, Y=2,103, Z=-37,379 ; marche 0,8 km/h ; phases de 20 s. Comptage des bench_image dans les 18 dernières secondes de chaque phase (exclusion conventionnelle des 2 premières secondes, pas un changement du diagnostic) :

| phase | FPS | instances caméra médianes | pages MG2 | clusters MG2 | triangles MG2 |
|---|---:|---:|---:|---:|---:|
| ground | 72,00 | 1 | 0 | 0 | 0 |
| building | 18,72 | 148547 | 282 | 283 | 20321 |
| broadleaf | 69,11 | 3613 | 2 | 3041 | 144553 |
| fruit | 71,94 | 1646 | 32 | 250 | 15286 |
| all | 18,11 | 153763 | 316 | 3344 | 164624 |
| fruit_return | 71,94 | 4678 | 32 | 290 | 17686 |
| broadleaf_return | 70,33 | 4974 | 2 | 2919 | 133809 |
| building_return | 19,67 | 148547 | 282 | 283 | 20321 |
| ground_return | 71,94 | 1 | 282 | 283 | 20321 |

Note : dernière génération MG2 peut rester résidente alors que la population active a été retirée ; pages non nulles ne prouvent pas un rendu. Pas de mesure de la part native par catégorie dans ces logs. Le journal confirme backend=2 et des publications MG2, donc « entièrement natif » n'est pas établi.

Projection : 1520x1728 par oeil (bench_sample), FOV V03 borné H +/-38°, V -48°/+33° (XR.cpp:12–25). GraphicsMg2Forest.cpp:1437–1443 calcule max(width/(tan R-tan L),height/(tan U-tan D)) = 981,807 px avec ces limites. Select(...,1.1f,...) à 1635. mg2_select.hlsl:54–97 : erreur projetée = error*focal/depth, depth = distance à la trajectoire oculaire moins rayon de la page, bornée par near ; transformation locale et hi/lo à 172–174 ; relâchement hors champ existant, non modifié. Les valeurs ci-dessous sont des ordres de grandeur ponctuels de face, limites FOV et distances à la façade ; la vraie erreur de chaque page dépend de sa sphère et du FOV fourni. Ne pas assigner aveuglément 21 cm à toute une lettre ; certifier l'erreur de chaque groupe et utiliser la vraie borne projetée.

| distance | erreur 1,1 px | erreur 2 px |
|---|---:|---:|
| 192,140 m | 21,53 cm | 39,14 cm |
| 150,552 m | 16,87 cm | 30,67 cm |

Assets catalogue assets/packs/oasis_mg2_v1/meta (dimensions, triangles déclarés, pas recomptés après import) :

| asset | dimensions largeur × hauteur × profondeur (m) | triangles déclarés | projection à 192,14 m (px) | à 150,55 m (px) |
|---|---|---:|---|---|
| desk_office01 | 1,530 × 0,769 × 0,780 | 3740 | 7,82 × 3,93 | 9,98 × 5,01 |
| chair_ergonomic01 | 0,756 × 1,135 × 0,719 | 1676 | 3,86 × 5,80 | 4,93 × 7,40 |
| monitor_24in01 | 0,572 × 0,556 × 0,190 | 120 | 2,92 × 2,84 | 3,73 × 3,62 |

Conserver plateau/supports, dossier/assise/piètement utile, surface d'écran et support. Ce sont exemples perceptifs et non recettes imposées ni résultat de simplification exécutée. Préserver matériaux et comportement écran actuel. La réduction par objet ne suffit pas ; il faut réduire aussi les routes. Une surface homogène plane n'exige pas une triangulation dense, mais les cubes de structure ont déjà 12 triangles (vitres 2).

## 3. Audit source et dépendances

- BuildingPlan.h / BuildingGeometry.cpp : Definition, Sector, Part, Room, Mount ; source canonique, ouvertures déjà modélisées, dommage persistent. Ne pas remplacer ce modèle.
- BuildingSession.cpp:203–248, 279–280, 361 : Visual, boîtes et vitres instanciées ; mesh opaque inscrit MG2. Assets.cpp:842–865 : cube 12 triangles, pane 2. BuildingSession.cpp:410–466 : fenêtres liées aux pièces, résidences actuelles ; 550–705 : BuildHeroRecipe ; 785–1191 : StreamRoomDecor, placement déterministe ; 1193–1269 : FitWorktop/StreamWorktops ; 1303–1341 : Publish, mapping part/renderId ; 1441–1499 : changement de plan/révisions, sauvegarde. Il faut extraire/réutiliser la même recette de production, pas réinventer la décoration.
- Mg2Catalog.cpp:371–405 et Assets.cpp:536–550 : les parties GLB rigides opaques sont inscrites par mesh ; le verre alphaBlend est exclu. Les pièces de plusieurs matériaux sont séparées. Mg2Pages.cpp:180–220 : clodBuild sur un seul range source, attributs protégés ; 222–255 : cuts structurels rattachés à un mesh, principalement canopée. La présence de ces cuts ne fournit pas un agrégat architectural.
- GraphicsMg2Forest.cpp:1485–1511 : registre par identité et mesh, exclut déformés/translucides. Mg2Pages::Select (505–610) décode les cuts et exige result.routes.size()==result.eligible. common.hlsli:282–303 : ForestPageMesh retourne un mesh alternatif pour la même identité ou le natif. **Il n'existe pas de substitution N→M d'instances architecturales.** Une réduction de triangles isolée laisse le nombre d'instances et les routes inchangés.
- WorldRegistry / GpuSceneCache : propriétaire d'identités et publication résidentielle différentielle ; GraphicsResidentTiles.cpp:75+ : plages candidates caméra à partir des tiles actives ; GraphicsRayTracing.cpp:270–312 : résolution PTLAS à partir de la même identité/tile/lease ; GraphicsMg2Forest.cpp:1090–1191 : publication par fences et retrait différé, invalidation des ombres. Garder ces mécanismes, ne pas créer un deuxième TLAS, pipeline raster ou registre de monde indépendant.
- AppSession.cpp:2840–2875 : CampusBake de catalogue avant BuildingCampus::Install ; installation avant Graphics::Configure. CampusBake chaud n'inclut pas les agrégats d'architecture générés après Install ; intégrer cache distinct versionné si nécessaire, ne pas recompresser tous les GLB. BuildingCampus.h:77–135 installe les 5 lettres, 136–156 tick/stream existant.
- Le PTLAS, les BLAS et les CLAS actuels restent les seuls chemins d'accélération. CLAS/BLAS de l'agrégat doivent être prêts avant substitution. Les tests TERR/COOLPRIT retirent réellement le campus ; respecter ce comportement.

## 4. Livrable moteur : choix d'architecture

Proposition à implémenter en un lot cohérent, non résultat déjà codé.

1. Source : fabriquer une recette canonique indépendante du regard à partir des Parts et placements existants. Même décoration, mêmes transformations, matériaux, émissions, positions et ouvertures. Séparer la vérité logique (identités, collisions, état, sauvegarde) du choix des routes de rendu. Ne pas perdre les descendants au moment où ils ne sont plus affichés.
2. Fabricant : groupes spatiaux contigus cohérents construits depuis secteurs/pièces/placements ; les limites des groupes sont des frontières de fabrication/invalidation, pas des seuils de LOD. Commencer par une représentation intermédiaire par groupe, pas bureau+étage+groupe+silhouette imposés. Choisir une granularité réduisant réellement les routes sans sacrifier les grandes ouvertures ; utiliser les matériaux existants, séparer les sous-meshes selon matériaux/flags compatibles. Pas d'atlas global obligatoire ni de fusion de verre avec opaque. Réutiliser les données source et FinishRange ; transformer positions, normales et UV correctement, gérer non-uniformité d'échelle ; simplifier avec clod/meshoptimizer existant et exploit de la géométrie architecturale (fusion de coplanaires réellement compatibles, détails de mobilier négligeables), conserver erreur conservatrice en unités monde/scène et bornes. Ne pas appeler erreur certifiée une simple estimation visuelle ou la taille d'un objet. Si le matériau ou l'ouverture impose une coupure, garder la coupure. Mesurer le rapport routes/triangles ; ne pas fixer un objectif arbitraire de triangles avant fabrication.
3. Catalogue : association groupe stable -> enfants exacts -> routes agrégées (potentiellement plusieurs matériaux), bornes et erreur certifiée, révision source. Distinguer l'identité canonique, l'identité de représentation et la variante MG2. Un groupe doit couvrir une population définie et ne peut pas remplacer silencieusement des objets absents/différents. Les groupes peuvent être extensibles en phase 2, aucun arbre architectural multi-niveaux arbitraire imposé.
4. Sélection : étendre le sélecteur MG2 pour une coupe couvrante d'ensembles, avec 1,1 px, deux yeux, métrique de profondeur existante et cohérence de groupe. Aucun seuil métrique de bascule. Candidat agrégat si erreur admissible et baisse effective de routes ; sinon descendants actuels. La décision appartient à MG2, pas à un timer/distance de BuildingSession. Ne pas imposer un aller-retour de toutes les instances chaque frame : changements de décision seulement. Conserver l'ABI de la forêt si possible ; pas de transformation des espèces.
5. Publication : un snapshot actif cohérent du groupe. Construire/valider le cut, CLAS/BLAS, puis basculer ensemble les routes agrégées et les descendants dans le chemin résident commun et le même snapshot raster/DXR. Les enfants non choisis doivent réellement sortir des plages de candidats (un masque en pixel shader ne suffit pas) et des instances ray actives ; ne pas laisser des centaines de milliers de slots actifs déguisés. Les handles de jeu et références de collision restent canoniques. Préparer une représentation de repli locale valide si le cut n'est pas prêt, sans fallback global ; jamais dessiner les deux. Utiliser les fences existantes, et la génération exacte de chaque frame slot. Les ombres et le verre doivent rester cohérents ; pas de boîte fictive obturant une ouverture.
6. Phase 1 ne teste pas la destruction. Le fabricant doit cependant accepter le patrimoine courant, pas uniquement le plan original ; associer une révision source aux agrégats. Un changement canonique doit invalider sa représentation et empêcher de réutiliser une version fausse (continuité locale existante jusqu'à phase 2), sans implémenter la refabrication destructive ni réécrire la physique. Pas de blocage artificiel du jeu ni changement des règles existantes de dommages.
7. Préparation/cache : produire avant Configure les sources stables nécessaires au premier benchmark ; aucun rebuild à cache chaud pour source inchangée, ni génération complète au changement de vue. Cache versionné par géométrie, recette/placement, matériau et version du fabricant ; conserver source détaillée et charge des seules représentations nécessaires. Réutiliser DiskBake/SceneBakeChunks et file producer existante ; pas de réintroduction LOD22/24/25, extent, quota arbitraire ou second loader.

## 5. Fichiers prévus (contrat d'implémentation, pas diff déjà livré)

| Fichier | Action / responsabilité |
|---|---|
| src/app/ArchitecturalAggregate.h | nouveau : recette, identité stable des groupes, entrées canoniques, sorties et erreur |
| src/app/ArchitecturalAggregate.cpp | nouveau : fabricant, transformations, grouping matériel/spatial, simplification, validation de couverture, cache |
| src/app/BuildingSession.h/.cpp | extraire la fabrication pure des placements déjà utilisés par Publish/StreamRoomDecor/StreamWorktops ; fournir une seule vérité de placement et les révisions ; conserver jeu/collision |
| src/app/BuildingCampus.h | installer les sources agrégées des cinq lettres, respecter retrait campus |
| src/core/Assets.h | catalogue source des ensembles et liens de substitution, distinct de CanopyLibrary |
| src/core/Mg2Pages.h/.cpp | coupe N→M, certificat de couverture par groupe au lieu de cardinalité seule ; conserver le contrat 1→1 hors architecture |
| shaders/mg2_select.hlsl | sélection collective dans la métrique MG2 existante ; ABI architecture explicitement isolée |
| src/core/GraphicsInternal.h / GraphicsMg2Forest.cpp | données de travail, publication atomique des décisions et géométrie, fences et générations |
| src/core/WorldRegistry.h/.cpp / GpuSceneCache.h/.cpp | séparation canonique/résidence active, remplacement différentiel des routes, maintien des IDs et retrait campus |
| src/core/GraphicsResidentTiles.cpp / GraphicsRayTracing.cpp | consommer la coupe active commune (adapter seulement si l'API de résidence ne suffit pas) ; pas de masque final |
| shaders/common.hlsli | adapter le contrat de résolution si nécessaire ; pas de duplication des chemins |
| src/core/GraphicsSetup.cpp / src/app/AppSession.cpp | intégration préparation/cache avant Configure si nécessaire ; ne pas modifier BENCH/COOLPRIT |
| CMakeLists.txt | ajouter le nouveau .cpp et, si retenu, son entrée shader |
| PLAN_TERR.md | inscrire la qualification réelle avec le commit livré, pas d'affirmation de réussite sans mesure |

Noms de nouveaux fichiers proposés ; l'implémentation peut réduire le diff si les interfaces existantes suffisent. Dépendances : DirectXMath, meshoptimizer/clod, SceneData/FinishRange, WorldRegistry/GpuSceneCache, MG2 producer existant, DiskBake. Pas de nouvelle bibliothèque ni de shader/pipeline de rendu classique parallèle.

## 6. Acceptation et ordre de travail

Une seule intervention fonctionnelle doit inclure fabricant + sélection + vraie substitution + publication. Ne pas livrer une collection d'agrégats non consommés. Ne pas réécrire l'observateur ; le benchmark actuel suffit pour mesurer l'effet.

- Avant commit : revue de couverture N→M, unités/bornes, identité et révisions ; build Windows si disponible, sinon déclarer non exécuté. En mode intact, aucun changement de gameplay/collisions et aucun changement artistique intentionnel hors simplification 1,1 px.
- Après commit : pull_compile_run.bat coolprit ; même parcours et neuf phases, comparer chaque phase en régime et ses transitions, sans capture obligatoire. Objectif de validation : 72 Hz (13,89 ms/image) dans building, all et building_return, absence de gel, autres phases préservées. Diminution effective des instances candidates et slots actifs ; analyser render_ms, publications, MG2 failures et mémoire existants. Si 72 non obtenu, dire exactement ce qui reste. Retour visuel du créateur à égalité avec télémétrie. Ne pas compenser un échec par 2 px, retrait de mobilier ou réduction de portée.
- Jeu libre : proche/intérieur, regard vers les étages, silhouettes et vitrages inchangés à la tolérance autorisée, pas d'apparition/disparition d'ensembles. Pas de nouveau diagnostic lourd.
- Phase 2 seulement après phase 1 : refabrication rapide des agrégats affectés par la modification canonique, publication dans rebuild-time (poussière) puis réalité locale dans walking-time, suppression différée des générations obsolètes. Le procédé de phase 1 est réutilisé et non remplacé.

## 7. Reprise par le prochain agent

« Implémente TERR-06.A intégralement sur main depuis 9633ae16 en suivant PLAN_TERR06A_MG2.md : fabriquer une représentation collective à 1,1 px depuis les recettes architecturales existantes, faire choisir la coupe à MG2, remplacer réellement les routes N→M dans la publication raster/DXR commune ; aucun changement de territoire, du benchmark COOLPRIT, de la forêt, de la précision ou du patrimoine détaillé, aucune implémentation de destruction maintenant. Une livraison fonctionnelle, puis comparaison à la baseline COOLPRIT 9633ae16. Ne pas rouvrir les décisions perceptives. »

## 8. Premier acquis tangible : prototypes de mobilier

Les trois GLB sont dans assets/packs/oasis_mg2_v1/aggregates/, avec manifest.json et tools/generate_architectural_aggregates.mjs. Génération déterministe de géométrie réelle, groupée par matériau, repères et sockets d'origine. Le fabricant offline peut également assembler une liste explicite de placements (mètres, axes glTF, yaw) en un seul GLB multimatériau. Aucun placement fictif n'est injecté dans l'immeuble. Les budgets mesurés sont desk_office01 84 triangles / 3 routes matériau; chair_ergonomic01 144 triangles / 4 routes matériau; monitor_24in01 38 triangles / 3 routes matériau. Les formes sont des propositions non certifiées à 1,1 px : le bureau conserve notamment le caisson identifié dans le GLB hero. La chaise conserve les accoudoirs et une base à cinq branches. Le moniteur conserve son écran nommé screen_black, qui devra reprendre le matériau runtime existant et son screensaver. Les facteurs PBR sont ceux des sources, textures non copiées ; le raccordement devra réutiliser les matériaux runtime. Ne pas inscrire ces prototypes dans le catalogue de production avant la substitution collective. Pas de modification du moteur, pas de validation Windows/Quest. Le fabricant C++ et la sélection/publication N→M restent à livrer ; ce commit n'est pas la phase 1 complète.

## 9. Fabricant généraliste d'une pièce réelle — premier raccordement C++

Commande distincte `export_room.bat` : compilation puis exécution du mode cosmos avec OASIS_EXPORT_ARCHITECTURE. Le programme exporte avant Configure/OpenXR, puis quitte. Aucun changement de COOLPRIT. Sorties dans build/architectural_room/ : room_exact.glb, room_candidate.glb, room_manifest.json. Sélection déterministe du premier bureau avec fenêtre de la lettre pilote, à partir du plan courant. Les vrais producteurs StreamRoomDecor/StreamWorktops sont exécutés après Install ; leurs handles et ceux de la structure résolue sont lus dans WorldRegistry. Pas de placement fictif, ni liste de trois meubles. Les cloisons sans room ID (générées avant a.room), façade/vitrages, sol, plafond, porte et cadre, matériaux, mobilier et décoration participent. Les volumes partagés proches sont exportés entiers et marqués sharedContext ; ce contexte d'inspection n'est pas une attribution exclusive de propriété. Les pièces voisines et le couloir complet ne sont pas agrégés ici.

ArchitecturalAggregate.h/.cpp : transformées réelles vers un repère local en mètres, normales inverse-transposées, UV0/UV1, regroupement par matériau et flags compatibles ; transparence séparée par instance. Candidat opaque générique meshoptimizer avec attributs, erreur exploratoire 0,10 m et bords verrouillés ; structure, contexte, transparence et alpha mask conservés exactement. Pas de seuil de bascule ; pas de certificat conservateur d'erreur à 1,1 px. Le fichier exact conserve tous les triangles des routes d'entrée actives. Le GLB est un aperçu PBR par facteurs ; les identités de matériaux/textures runtime sont préservées dans les extras, mais les textures, lumières de scène et shaders spécifiques ne sont pas intégrés au fichier d'inspection. Le manifeste donne les identités enfants, groupes, mesures réelles à l'exécution, contexte et révision. Le fabricant ne modifie pas SceneData et ne publie aucune route agrégée en VR.

Statut : source et commande déposées ; build Windows et exécution non effectués par l'agent. Les GLB de pièce complète seront générés par l'exécutable sur le PC du créateur, ils ne sont pas encore présents sur main. La phase 1 n'est pas terminée : après fabrication, raccorder les groupes exclusifs à la coupe MG2 N→M, certifier l'erreur, traiter la propriété du contexte partagé, cache et publication raster/DXR, puis COOLPRIT.

## 10. Comparaison collective exacte (expérimentation TERR-06.A)

`benchmark_aggregate.bat` exécute COOLPRIT avec OASIS_ARCHITECTURAL_BENCH=1 (TERR également accepté via argument terr). Le benchmark d'origine sans variable est inchangé. Après BuildingCampus::Install, toutes les lettres exécutent les recettes normales de mobilier ; le fabricant couvre tous les secteurs et halls, à partir de leurs routes réelles. Regroupement par tuile 10 m, propriétaire de résidence (pièce/couloir/contexte), matériau et flags. Géométrie exacte, UV/normales et matériaux d'origine ; pas de simplification préalable non certifiée. Vitrages, alpha mask et ascenseurs restent dans leurs routes existantes. Chaque union de plusieurs routes est inscrite dans mg2ForestParts, qui construit le DAG existant et sélectionne les clusters à 1,1 px. L'union exacte a une erreur géométrique de substitution nulle : aucune distance imposée, elle est admissible tant que tous ses enfants sont présents avec les mêmes états. La vue de rendu différentielle (WorldRegistry::ArchitecturalRenderCut) retire réellement les descendants de ses plages résidentes ; raster, ombres, DXR et MG2 consomment le même cache. Les identités de gameplay restent dans le registre canonique. Les groupes incompatibles retrouvent leurs routes locales, sans refabrication dans cette expérimentation. Aucun déplacement/destruction pris en charge par le cut ; ne pas activer en jeu libre. L'union exacte peut consommer davantage de mémoire géométrique que l'instanciation ; aucune affirmation de rendement ni de 72 Hz avant benchmark. Les chemins de continuité natifs actuels de MG2 peuvent dessiner une union exacte avant publication des clusters ; ne pas confondre cette mesure avec un basculement exclusivement CLAS prêt ni avec un nouveau certificat d'erreur de simplification. Pas de cache disque des nouvelles unions à ce stade.

Comparer même parcours, même neuf phases, même terrain et précision : log terr_architecture_exact (groupes, enfants, triangles), puis compteurs caméra, PTLAS, GPU, FPS et visuel. Le compte WorldRegistry::Count reste le compte canonique du benchmark, les compteurs GPU sont ceux du cut. La validation Windows/DX12/OpenXR reste à réaliser. Si la fabrication est trop coûteuse, mesurer avant de modifier les recettes. Pas de nouveau diagnostic lourd.
