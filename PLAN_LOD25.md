# OASIS — LOD-25 : hiérarchie géométrique architecturale

**Chantier actif — plan validable, intégration à faire.** Remplace PLAN_RTX.md (instrumentation RTX/NSIGHT terminée comme chantier actif ; outils et traces conservés, cause du DEVICE_HUNG avec extents non déclarée résolue). Ancien plan dans [l'historique](https://github.com/Tabernacle666/PooLabVR/blob/40004c40d61edad508663968da8f850b969a7011/PLAN_RTX.md).

## 1. Mandat et référence

Supprimer le creux de l'immeuble à mi-distance par réduction du travail géométrique réellement soumis : sélectionner et occulter des ensembles architecturaux, et non parcourir chaque objet lorsqu'une représentation collective valable existe. Conserver le patrimoine intégral, les matériaux, la transparence, les lumières, les collisions, la destruction et les objets interactifs. Ne pas réformer le streaming, les extents, le démarrage XR, la politique de résidence, la forêt, la végétation basse ni les collecteurs RTX. Pas de plafond arbitraire de VRAM, de triangles ou de population, de distance forcée, de verrou FPS ou de modification globale de l'erreur MG2.

Base moteur testée : bd52675192c7fb8c0c20c9f9f2db51f6560f3b0e. HEAD audité : 40004c40d61edad508663968da8f850b969a7011 (diff avec la base : diagnostics et PATCH-012, aucun changement src/shaders). [Journal de référence](diagnostics/sessions/20261128-225204-803-lod-36992/OASIS.log) : lod_version=1, extents=0, 5 blocs de 16 s, 4 segments de 4 s, 5 km/h, 6 s warmup, lod_result=complete.

Médianes, jointure par identifiant d'image, dernière tranche de 3 s de chaque segment (exclusion de la première seconde après saut). gpu_frame_span_ms représente une durée GPU, pas l'inverse exact de la cadence XR. Les compteurs Depth sont échantillonnés.

| Bloc / mesure | S1 | S2 (creux) | S3 | S4 |
|---|---:|---:|---:|---:|
| all GPU ms | 26,63 | 102,37 | 17,63 | 15,86 |
| onlylogo GPU ms | 10,57 | 58,47 | 5,84 | 4,63 |
| onlylogo Depth ms | 2,80 | 10,92 | 0,83 | 0,79 |
| onlylogo Resident ms | 5,12 | 17,98 | 1,68 | 1,71 |
| onlylogo Depth building meshlets | 43 705 | 137 718 | 2 256 | 2 014 |
| onlylogo resident_instances | 43 696 | 137 463 | 18 787 | 17 092 |
| onlylogo transparent_draws | 3 273 | 5 285 | 228 | 183 |
| registre MG2 global (tous domaines) | 61 968 | 155 735 | 70 762 | 69 340 |
| onlylogo mg2_select_ms | 36,31 | 192,32 | 96,84 | 24,99 |
| onlyland GPU ms | 3,22 | 5,50 | 3,46 | 3,16 |
| onlytree GPU ms | 10,57 | 23,38 | 13,13 | 12,94 |
| onlyvegetation GPU ms | 6,56 | 25,81 | 29,79 | 28,31 |

S2 onlylogo : 137 463 candidats/soumis, 0 occluders/occluded/rejected sur les échantillons observés ; vérifier le chemin exact du masque et les seeds avant d'attribuer ce zéro à un défaut de production. Au même segment, une publication sans new_clas/new_blas/uploaded_bytes accompagne encore ~59 ms GPU (prism_gpu=1548). La VRAM est autour de 5 000 MiB / 15 284 MiB de budget : aucune preuve de pression de résidence. Le registre reste global malgré les masques ; onlytree/onlyvegetation sont affectés par le travail partagé. Ne pas additionner les durées GPU des blocs ni attribuer tout l'écart au bâtiment ou à BLAS/TLAS. Les 10 ms onlylogo S2 sont une cible exploratoire ; 13,89 ms est le budget 72 Hz du monde entier, pas une garantie obtenue avec ce seul chantier.

## 2. Architecture actuelle et point d'insertion

- `src/core/building/BuildingPlan.h` : Definition.id, Level.number, Room.id/bounds, Part.id/room/paneRoom/facade/source, Mount.host/room, Sector, Plan.revision et dommages fournissent la topologie sémantique et les identités sources. `BuildingGeometry.cpp` produit les composants. Ne pas recréer ces données à partir des positions des instances.
- `src/app/BuildingSession.cpp` : Visual (196), Install (250), PrepareRooms (380), BuildHeroRecipe (533), StreamRoomDecor (784), StreamWorktops (1192), Publish (1302), Tick (1440), PublishMoving (1499). PrepareRooms admet les pièces proches, les pièces accessibles par fenêtres orientées (portée jusqu'à 260 m, marge de cône), les destinations ascenseur et les brèches. Publish/ApplyBatch puis mobilier et worktops alimentent la population effectivement résidente. Cela explique une forte variation plausible, à quantifier par type, pas un défaut démontré du seuil. TileLayer distingue bâtiment/étage mais n'est pas une hiérarchie de pièces.
- `WorldRegistry.{h,cpp}` : identities, RenderId, owners_, ApplyBatch, RefreshPatrimony, Contributions. `RenderContributions.h` expose territorialPatrimony(void*, bool forest). Le registre ne possède que vegetationPatrimony_ et forestPatrimony_. `TerritorialPatrimony.h` est une grille X/Z (3 niveaux, Kind végétal, erreur de couverture alpha) : pas un arbre architectural. Ne pas injecter l'immeuble dans une cellule végétale.
- `GraphicsInternal.h` : TerritorialCatalogKey = pair<bool, TerritorialPatrimony::Key>, seuils collectifs raster 1,1 px / ray 0,55 px. `GraphicsMg2Forest.cpp` : PrepareTerritorialCatalog (1125), PrepareTerritorialFrame (1315), préparation du registre et dispatch territorial vers 2483–2600. Le catalogue parcourt deux domaines ; le chemin CPU valide explicitement catégories 1/8, NoCollision et exclut AlphaBlend/Dynamic/Deformed. La parenté est calculée par alignement de grille. Le GPU `shaders/mg2_territorial.hlsl` traverse déjà des sous-arbres preorder avec escape, erreurs et distance conservative ; principe réutilisable avec parenté explicite.
- `GraphicsResidentTiles.cpp` : Prepare resident, cache d'ordre et suppression de descendants par identité, vérification topologyGeneration/revision. `GraphicsRender.cpp` : passPlan/splitDepth/rasterActive, CpuScene.DepthOccluders, EarlyVisibility, RasterOcclusion, Depth puis Opaque.Resident. `GraphicsRayTracing.cpp`, `GpuRayScene.*`, `GraphicsMg2Forest.cpp` : propriétaires des routes, génération DXR et retrait. Reprendre leurs transactions existantes, ne pas ajouter une seconde représentation active des mêmes objets.
- `AppSession.cpp` (bloc LOD vers 1613–1809) : masques raster/MG2/ray, images, compteurs, résultat. Conserver ce protocole ; ajouter seulement les compteurs discriminants manquants. Les lignes sont des repères à HEAD audité, pas des numéros imposés au prochain commit.

## 3. Intégration ordonnée (un seul commit moteur final)

| Billet | Statut | Dépend de | Résultat attendu |
|---|---|---|---|
| LOD-25.1 | À faire | — | Décomposition et propriété exactes des routes architecturales, diagnostic de S2. |
| LOD-25.2 | À faire | 25.1 | Patrimoine hiérarchique architectural réellement simplifié, caché et révisable. |
| LOD-25.3 | À faire | 25.1, 25.2 | Sélection de coupes et occlusion précoce des branches, sans faux négatifs. |
| LOD-25.4 | À faire | 25.2, 25.3 | Consommation effective raster/DXR et publication cohérente ; aucun double travail. |
| LOD-25.5 | À faire | 25.1–25.4 | Qualification statique, compilation si disponible et livraison d'un commit testable. |

### LOD-25.1 — Inventaire et propriété

Tracer de Part/Room/Mount jusqu'au WorldRegistry, aux routes MG2, aux tuiles, au Depth, à Resident et aux slots ray. Distinguer coque opaque, vitrage, intérieur structurel, décoration/mobilier, worktops, circulations/services, dynamique et objets de destruction. Compter par bâtiment/étage/pièce et catégorie (récupérer les identifiants au moment de Publish/StreamRoomDecor/StreamWorktops, plutôt qu'une reconstruction spatiale approximative). Déterminer la part de l'admission S2 provenant de PrepareRooms et celle due aux routes déjà résidentes mais non rejetées. Vérifier les branches exactes qui alimentent DepthOccluders avec onlylogo et all et la signification des compteurs. Rechercher d'abord les coupes déjà disponibles (mesh, groupes, étages), et réutiliser ce qui existe.

Établir une clé stable composée de Definition.id, niveau, room.id ou section structurelle, type de groupe et identifiant source ; les identités GPU, les ordinaux et handles de résidence restent distincts. Attribuer chaque route source à exactement une feuille, expliciter les partages (murs mitoyens, circulation, façade) au niveau commun ; laisser les routes spéciales hors agrégat si elles ne peuvent être représentées. Relier les révisions du plan, du secteur, des dommages et des recettes de mobilier aux branches affectées. Ne pas rendre le cache des assets dépendant de la pose. Sortie : contrat de propriété documenté dans le code et instrumentation par domaine, pas un rapport séparé.

### LOD-25.2 — Production du patrimoine

Construire une hiérarchie explicite par bâtiment -> sections/groupes d'étages et façade -> étage -> pièce ou compartiment structurel -> objet. Une façade peut posséder sa branche propre pour ne pas forcer l'admission de tous les intérieurs derrière elle. Prévoir des feuilles pour cages, atriums et circulations qui franchissent les étages ; pas de duplication des routes. Les nœuds internes couvrent exactement leurs enfants admissibles et possèdent bounds conservateurs, erreur géométrique et optique en unités scène, références matériaux, révision, coût et données de représentation. Séparer volumes de visibilité (conservateurs) et maillages réellement rendus.

Produire des simplifications collectives à partir des composants statiques réellement assemblés, pas une simple concaténation de tous les triangles. Exploiter le pipeline de simplification/clusterisation de Mg2Pages et les sources du catalogue ; mutualiser une recette répétée uniquement si géométrie, matériaux, variantes et état concordent. Fusionner faces coplanaires compatibles, réduire le mobilier et les petits accessoires selon une erreur justifiable, préserver silhouette, ouvertures, interfaces de matériaux, UV, normales et connexions. Propager une borne d'erreur cumulative depuis la géométrie source. Ne pas employer la métrique de couverture végétale comme preuve de fidélité d'une façade. Le vitrage et les routes à rendu spécial restent exacts tant qu'une représentation compatible (alpha, réflexion, ordre, lumière) n'est pas démontrée. Une AABB pleine ne constitue jamais un proxy d'une lettre concave, d'une fenêtre ou d'une pièce.

Construire au moment de la préparation des secteurs/recettes via snapshot immutable, avec cache versionné par sources réelles, transforms locaux, matériaux, recette, algorithme et état endommagé. Invalider uniquement les nœuds/ancêtres concernés ; conserver les sources de collision et de gameplay. Intégrer les nouveaux nœuds comme domaine architectural explicite dans le catalogue existant : remplacer la discrimination bool par un type de domaine et une parenté explicite (ou adaptateur équivalent), préserver les clés/branches forêt-végétation et leur format de cache autant que possible. Étendre les structures nécessaires de bout en bout, pas uniquement le shader. Ne pas effectuer un bake complet ou une reconstruction de tous les secteurs à chaque frame.

### LOD-25.3 — Sélection et rejet avant descendants

Parcourir racines/branches et choisir une coupe parent OU enfants, selon erreur projetée pour les deux yeux, bounds et proche plan, avec seuils MG2 en vigueur ; aucun seuil artificiel de distance pour forcer l'affichage d'agrégats. Garder un parent déjà valide jusqu'à une coupe de remplacement prête si son erreur reste admissible ; sinon raffiner via les descendants disponibles selon le contrat existant. Ne pas générer une coupe nouvelle à chaque déplacement subpixel ni imposer une synchronisation GPU pour obtenir un résultat frais.

Distinguer deux mécanismes :
1. Rejet de branches raster par frustum et occlusion conservative ; employer d'abord les surfaces opaques exactes (murs/dalles) et la preuve HZB des deux yeux du chemin existant. Rejeter uniquement si entièrement masqué ; fenêtres, atriums, passages, portes ouvertes et brèches ne sont pas des occluders opaques. Respecter l'approche du joueur et le cas intérieur. Pour le Depth, les seeds exacts restent disponibles avant le rejet de leurs descendants ; ne jamais utiliser le proxy simplifié comme preuve d'un mur inexistant. Si un test manque ou est ambigu, conserver la branche.
2. Sélection de représentation pour raster et ray indépendamment ; une branche hors champ raster peut toujours projeter ombre/reflet ou contribuer à une sonde DXR. Ne pas réutiliser le culling caméra pour les rayons. La parenté et la couverture sont communes ; les coupes peuvent différer comme aujourd'hui. Éviter les parcours par objet pour les branches remplacées, avant dispatch/compaction et pas seulement dans le pixel shader.

PrepareRooms continue d'assurer proximité, gameplay, fenêtres, ascenseurs, brèches et contacts. Découpler cette admission logique de la sélection de représentation distante ; ne pas supprimer la population ni tricher sur les conditions de visibilité. Si le coût vient d'une admission répétée plutôt que du manque d'agrégats, corriger uniquement l'interface entre les routes architecturales déjà présentes et leur coupe, sans chantier global de streaming.

### LOD-25.4 — Publication et consommation

Réutiliser PrepareTerritorialCatalog/Frame, les générations MG2 et la suppression par identité ; adapter leurs contrats catégoriels et la validation des matériaux aux routes BuildingObject admissibles. Le filtre NoCollision actuel est une protection : distinguer explicitement représentation graphique et données physiques, ne jamais le retirer globalement. Les objets destructibles ou mobiles dont l'état n'est pas couvert restent exacts ; un agrégat ne devient jamais collider ni source de damage ID. Pour les meshes synthétiques, garantir provenance et appartenance stables, flags BuildingObject/NoShadow/NoRayTracing et matériaux corrects ; conserver les routes transparentes séparées. Un mélange de flags incompatibles impose des sous-représentations.

Publier de façon transactionnelle les remplacements et leurs ensembles de descendants : pas de suppression avant génération/addresses disponibles et validation de couverture ; pas de doublon dans un même domaine. Vérifier toutes les lectures : registre MG2 et collecte des candidats, routes de Depth et Opaque.Resident, GPU indirect, buffers de suppression, ray et PTLAS/TLAS, masques PRISM, matériaux, seeds et lumières. Ne parquer des descendants que si les deux domaines peuvent s'en passer (intersection), sans les effacer du registre logique ni de la physique. Déclencher une invalidation ciblée et réadmettre les descendants requis lors d'une modification (porte, impact, renouvellement de pièce), de façon à ne jamais afficher un proxy périmé ni utiliser une adresse d'accélération retirée. Reprendre les fences/leases et snapshots existants ; aucune nouvelle attente globale, aucun transfert bloquant sur la boucle XR, aucune reconstruction générale de BLAS/TLAS. Préserver la dernière génération cohérente jusqu'à remplacement compatible. Pas de nouveau chemin natif de secours : le raffinement utilise les feuilles MG2 existantes ; les routes spéciales historiquement natives ne sont pas converties par ce chantier.

### LOD-25.5 — Validation et livraison

Compléter les diagnostics LOD sans nouvelle session lourde : nombres de racines/nœuds/coupes architecturaux, routes couvertes, rejetées par frustum/occlusion, feuilles actives et meshlets soumis par pass, motifs d'inéligibilité, erreur projetée, couverture raster/ray, cache hits/misses, invalidations et temps de sélection du domaine. Distinguer registre total, routes parcourues et instances réellement soumises. Réutiliser prism_gpu/prism_depth/prism_work/lod_mg2, PTLAS writes et new_clas/new_blas. Instrumentation compacte, journal RAM, pas de screenshot automatique.

Vérifier amont/aval de toutes les structures CPU/HLSL et tailles des buffers, compilation des shaders/C++ si environnement disponible, transitions et durée de vie des ressources, couverture unique et identités stables. Vérifier mutation locale et cas vitrage/porte/brèche/ascenseur ; aucune politique de rendu nouvelle. Mettre les statuts du présent document à jour dans le commit moteur : Intégré / partiel avec obstacle concret / à faire, et validation Windows distincte. Un seul commit cohérent sur main ; aucun commit par sous-billet, aucune branche, aucun changement d'asset ou de scripts RTX.

Testeur : `pull_compile_run.bat lod verbose` (mêmes 5 blocs, extents=0). Comparer à la référence ci-dessus à partir de t+1 s par segment, médiane et p95 (pas les maxima de téléportation) et images soumises. Exiger le run complet, la baisse effective du travail architectural S2 dans Depth/Resident et du temps GPU, aucune régression significative inexpliquée S1/S3/S4 et aucun déplacement de coût vers sélection/compaction/ray. Vérifier all et les autres masques sans leur imposer une correction de végétation. Un objectif indicatif est de rapprocher onlylogo S2 de S1 (~10 ms, et ~25 000 meshlets comme ordre de grandeur exploratoire), jamais une limite du moteur. Contrôler visuellement façade/vitrage, mobilier visible, intérieur, ombres et continuité en mouvement ; 72 Hz monde complet reste le but global. Un run réussi sans extents ne démontre pas la résolution du hang avec extents.

## 4. Reprise inter-agent

À chaque intervention, terminer la réponse par une seule phrase à copier-coller au prochain agent contenant le chemin de ce document, le premier billet non terminé, les modifications non commitées si présentes, le blocage éventuel et l'ordre de poursuivre sur main. Le statut réel réside dans ce document et le code ; ne pas réinventer le plan ni s'arrêter volontairement après un sous-billet. Le budget de temps estimé par le testeur n'est pas une raison de différer la livraison. Si le contexte le permet, intégrer les cinq billets dans la même intervention.

**Phrase initiale :** « Lis PLAN_LOD25.md sur main de Tabernacle666/PooLabVR, reprends LOD-25.1 et enchaîne jusqu'à LOD-25.5 en un seul commit moteur cohérent, conserve tous les acquis RTX et le benchmark sans extents, puis indique la commande de validation et termine par la phrase de reprise. »
