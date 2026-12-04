# MG2 NOT FAKE — Mandat final d'intégration

PooLabVR / main — base technique auditée : `653b4d9a1e4eb705bc97ff36c2b5856a46773c13`.

Ce document annule et remplace intégralement les versions précédentes du mandat MG2 NOT FAKE. Les anciens plans MG2 restent des références historiques, non des mandats d'exécution concurrents. Le présent document est autonome.

**Invariant OASIS : l'expérience audiovisuelle immersive et interactive du joueur.** Cible RTX 5060 Ti 16 Go, Quest 3S, 72 Hz natifs (13,89 ms). DX12, RTX Mega Geometry, MG2 et LEAN sont des moyens au service de cet invariant.

## Résultat et périmètre

Une même famille de géométries, collectives ou instanciées, représente le même territoire. La sélection de famille et celle des clusters locaux constituent une chaîne GPU continue. Le catalogue décrit les sources, leurs liens, leurs transformations, leurs erreurs et leurs identités ; la génération MG2 possède la coupe et les instances effectivement rendues.

Deux commits de code sur main : **R03/R04/R05**, puis **R02/R01** après réception du premier. Les sources TERRITORY-03B sont conservées. Le premier commit établit la structure avec deux représentations ; le second l'alimente avec les huit sources et leurs erreurs. Aucun chantier LEAN supplémentaire avant les premiers essais.

Conserver le pipeline DX12/NVAPI, les versions épinglées, clodDefaultConfigRT, clodBuild, les DAG locaux et clusters 128/128, OMM, la résidence des sources, les mécanismes de partage/réutilisation CLAS/BLAS et TLAS/PTLAS. La famille territoriale est une extension du catalogue OASIS au-dessus des DAG locaux ; elle ne suppose pas des CLAS récursifs contenant des instances transformées et n'est pas présentée comme une API NVIDIA.

Le CPU prépare les données initiales, décode la coupe compacte finale, construit/publie les ressources et gère leur résidence comme aujourd'hui. Il ne choisit ni n'étend une famille entre deux étapes GPU. Aucun nouveau renderer, monde canonique secondaire ou sélecteur par distance.

## COMMIT 1 — R03/R04/R05 : structure fonctionnelle

### Contrat unique à arrêter avant l'implémentation

Réutiliser Mg2Territory : nodes, families, trees, treeLevels, spans de descendants, identités, poses, échelles, matériaux, flags et meshes existent déjà. Les DAG et sources restent partagés par mesh. Fournir au GPU les données équivalentes compactes et immuables ; ne pas matérialiser une population par niveau.

Conserver le découpage actuel : parents collectifs de 250 m, enfants de 50 m, territoire de 100 km². Dès ce commit, le format accepte N0–N7 sans modification ultérieure du sélecteur. N1 (collectif OMM existant) et N6 (forêt native) sont les seuls niveaux admissibles pour la revue du commit 1. Conserver les six autres sources, sans les sélectionner ni les reconstruire spécialement. Le niveau terminal N6 est la référence provisoire de ce commit : erreur familiale zéro, erreurs locales du DAG conservées. N1 utilise l'estimation provisoire existante, non présentée comme une borne définitive. Au commit 2, N7 devient la référence et les huit niveaux deviennent admissibles.

Distinguer identité logique persistante, mesh/source, niveau, route active, ordinal de variante et slot GPU. Le changement de représentation n'altère pas l'identité d'un arbre ou d'un bloc. Les clés de route associent l'identité au mesh source ; les flags, transformations et matériaux réellement rendus sont également conservés. Pas de collision entre objets canoniques et instances dérivées.

### R03 — Sélection et compaction continues sur GPU

Dans GraphicsMg2Forest.cpp (1681–1706), supprimer le chemin DispatchForestTerritory → attente/readback → CollectForestTerritory → réupload → Select. Il ne doit pas survivre sous un autre nom ou dans un autre worker.

Sur la file de production MG2 existante, enchaîner :

1. Sélection des familles (parent ou descendants), puis émission et compaction des routes actives, avec les références au catalogue.
2. Préparation des instances et des budgets, sélection des clusters dans les DAG existants.
3. Déduplication exacte des coupes, compaction finale et readback final existant.

Plusieurs dispatches, barrières UAV et transitions explicites sont permis. Le parent et ses enfants doivent utiliser la même décision de raffinement, non deux prédicats divergents. Un parent sélectionné exclut tous ses descendants ; un parent raffiné impose une couverture de tous ses enfants non vides. Le niveau terminal de référence est toujours disponible ; ne jamais omettre une famille faute de niveau intermédiaire admissible.

Dans mg2_select.hlsl, conserver les fonctions de projection stéréo et d'anticipation. Appliquer la politique hors champ existante au budget familial total avant de soustraire l'erreur familiale projetée. Transmettre le budget résiduel aux DAG locaux sans multiplier une seconde fois par demandScale. La visibilité ne supprime pas la couverture pour les rayons secondaires. Les bounds doivent englober les sources et leur référence, y compris les éléments omis.

Dans Mg2Pages::Select, ne plus présupposer que le CPU connaît requests.size(), requests[i].key ou le mesh des routes territoriales. Le résultat GPU compacté contient le nombre réel de routes, une référence de catalogue par route, les représentants de coupes et leur payload, ainsi que les niveaux familiaux effectivement retenus ou une information équivalente suffisante pour reconstruire leurs compteurs. Le CPU résout ces références immuables ; il ne refait ni la sélection ni l'expansion. Conserver le décodage de clusters, les vérifications de couverture et les ordinals stables obtenus à partir des séquences exactes de clusters. Préserver également les routes canoniques ordinaires.

Le nombre de routes conditionne actuellement le scratch, le hash, le header de sortie, les dimensions de dispatch et le readback (GraphicsMg2Forest.cpp 1962–2083 ; Mg2Pages.cpp 508–608). Modifier ces dépendances ensemble. Dimensionner les capacités à partir des maxima des coupes légales du catalogue et des routes ordinaires : parent OU descendants, et maximum des besoins de scratch des sources admissibles, pas la somme des huit populations. Calculer en 64 bits avant validation des ABI 32 bits et limites DX12 ; protéger les écritures, les compteurs et les sondages de hash. Dispatch indirect ou dispatch borné avec contrôle du compteur GPU. Le format compacté distingue capacité et effectif réel. Une coupe invalide ou incomplète ne remplace jamais la précédente. Un readback final de capacité préallouée est acceptable ; ne pas ajouter de synchronisation intermédiaire pour connaître sa taille.

### R04 — Résidence, deltas et réutilisation

Le catalogue territorial est résident et indépendant de la caméra. Une pose de caméra change la coupe, pas le catalogue. Réutiliser registrySlots, registryDirty, les transferts partiels, les mises à jour de tuiles ordinaires et les propriétaires de ressources existants. Supprimer l'exception forestTerritory || !registryUploadValid (GraphicsMg2Forest.cpp 2011) une fois le registre territorial séparé des routes transitoires GPU. Initialisation, modification réelle d'une source et croissance de capacité restent des transferts légitimes.

Conserver forestGeneration/geometryOwner, le cache des CLAS/BLAS, les allocations, les limites de résidence, les fences et les retraits existants. Comparer les coupes et les métadonnées de rendu effectivement associées : une coupe inchangée ne republie rien ; des routes ou métadonnées seules réutilisent la géométrie compatible ; des clusters différents alimentent la construction incrémentale existante. Un seuil évalué donnant la même coupe peut actualiser son indicateur sans nouvelle construction. Les deltas d'instances TLAS/PTLAS nécessaires restent légitimes. Ne pas transformer la copie du catalogue en upload intégral par sélection ni le traitement des deltas en reconstruction systématique.

### R05 — Une génération, tous les consommateurs

Étendre ForestPreparedGeneration et ForestGeneration pour posséder les instances dérivées, leur résolution stable, leurs plages et les données nécessaires à leur retrait. Réutiliser le format résident GpuResidentTileGpuInstance / ResidentTileInstance et le mécanisme InstanceSourceRange déjà compris par LoadInstanceStable/LoadInstanceImpl dans common.hlsli (569–646). Les instances dérivées sont des données de rendu, pas des WorldObject inscrits dans le monde canonique.

Les régressions suivantes découlent directement du retrait des proxies canoniques ; les corriger dans ce commit, pas dans des tickets ultérieurs :

- **Initialisation :** ConfigureForest lance le bake asynchrone (635–653). Fournir une représentation initiale N1 dans le domaine de rendu, indépendante du monde canonique, utilisable avec les meshes natifs jusqu'à la première génération MG2 prête. Elle possède des instances, matériaux et identités valides. Ne pas laisser le territoire vide en attendant le bake et ne pas la présenter comme une coupe MG2 publiée.
- **Capacités et adressage :** GraphicsRender.cpp (219–240) dimensionne des buffers avant PrepareForestPages ; GraphicsResidentTiles.cpp (170–257) dépend de f.cpuCount, des ordinals globaux, des plages et des candidats opaques. Fixer l'ordre de publication et de dimensionnement, ou fournir les capacités nécessaires avant leur consommation. Inclure les instances dérivées dans les effectifs et plages de visibilité, batches opaques/alpha, indices, buffers hot data, mapping rayon/rendu et compteurs. Réutiliser les parcours existants sans dupliquer les shaders de raster ou de réflexion. Respecter les filtres de scène et le comportement BETA normal. Les ordinals globaux et les slots persistants ne sont pas interchangeables.
- **DXR :** GraphicsRayTracing.cpp (268–309) résout actuellement les routes résidentes via FindResidentOwner et les leases de tuiles. Fournir une résolution équivalente à partir des instances dérivées, avec leases/slots non conflictuels et mapping vers le domaine de rendu. Traiter les ajouts, changements de mesh/variante et suppressions en utilisant aussi l'ancienne génération ; une ancienne route absente de la nouvelle coupe doit désactiver son ancien slot. Conserver la comparaison contre la génération effectivement détenue par chaque frame (DiffRayRoutes et rayChangeBase), y compris quand une frame saute une publication. Les ressources et leases restent valides jusqu'aux fences de leurs consommateurs.
- **Ombres :** InvalidateForestShadows (979–1047) suppose que les suppressions sont couvertes par les révisions de tuiles canoniques. Après découplage, invalider les lumières concernées par les anciennes et nouvelles emprises des instances dérivées, y compris l'initialisation native vers MG2. Réutiliser les masques et le cache existants, sans invalidation globale.
- **Publication cohérente :** une génération réunit les routes, instances, géométries, transformations, matériaux, flags, OMM et associations source/variante. Raster, ombres, réflexions et TLAS/PTLAS utilisent la même génération logique pour une frame ; conserver les propriétaires des ressources des frames en vol. Le parent et ses descendants ne coexistent pas pour une même famille. La dernière génération valide reste disponible jusqu'à la suivante ; aucune attente bloquante ajoutée à la boucle VR.

Retirer le ApplyBatch territorial de PrepareForestPages, les mutations de monde de Mg2TerritoryPublication, RenderContributions::territoryWorld et son initialisation dans AppSession.cpp (2352), ainsi que world.CreateBatch des proxies dans InstallMg2Territory. Retirer également les buffers/readbacks/root signature/raccordements devenus inutiles de l'ancien sélecteur territorial. Préserver le monde canonique, les objets interactifs, les diagnostics et les autres producteurs.

### Carte d'intervention condensée — commit 1

Les points R03, R04 et R05 concernant un fichier sont traités ensemble. Définir d'abord les contrats, puis la chaîne productrice, puis les consommateurs, puis retirer les anciens raccordements. Préparer un seul diff complet ; aucune série de micro-commits ou de tickets intermédiaires.

| Bloc | Fichier | Intervention groupée |
|---|---|---|
| Contrats | src/core/Mg2Territory.h | Catalogue GPU, références, admissibilité des niveaux, données de coupe et d'instances, retrait de Routes()/mutations CPU de sélection. |
| Contrats | src/core/Mg2Pages.h | ABI registre/coupe et Select, capacités et résolution. |
| Contrats | src/core/GraphicsInternal.h | ForestSelectionWork, ForestPreparedGeneration, ForestGeneration, ressources, signatures, résolution/leases dérivées. |
| Producteur | shaders/mg2_select.hlsl | Sélection familiale, émission, compteurs, budget, préparation, sélection et compaction dans une seule chaîne GPU. |
| Producteur | src/core/Mg2Pages.cpp | Adapter Select au résultat compact réel ; conserver Bake, RegistryMesh, DAG, source geometry et ordinals. |
| Producteur | src/core/GraphicsMg2Forest.cpp | ConfigureForest, ResetForest, PrepareForestPages, DispatchForestSelection, suppression DispatchForestTerritory/CollectForestTerritory, PackForestCut, résidence, publication, réutilisation, InvalidateForestShadows. |
| Producteur | CMakeLists.txt | Déclarer les nouveaux points d'entrée HLSL seulement si nécessaires. |
| Consommateurs | src/core/GraphicsRender.cpp | Publication avant consommation, effectifs/capacités, ressources et raccordements aux passes. |
| Consommateurs | src/core/GraphicsResidentTiles.cpp | Plages, instances dérivées, batches, candidats, visibilité, résolution compatible avec le domaine existant. |
| Consommateurs | src/core/GraphicsRayTracing.cpp | Leases, mappings, anciens/nouveaux slots, deltas et propriétaires TLAS/PTLAS. |
| Raccordements | src/app/TerrBench.h | Conserver les huit sources, déclarer N1/N6 admissibles et retirer l'injection des proxies. |
| Raccordements | src/app/AppSession.cpp | Retirer contributions.territoryWorld ; adapter les appels concernés. |
| Raccordements | src/core/RenderContributions.h | Retirer territoryWorld. |

Ces 13 fichiers sont la surface directement identifiée, CMake inclus. Adapter les interfaces de dimensionnement du domaine d'instances si leur propriétaire se trouve ailleurs : ce n'est pas un plafond de fichiers. Réutiliser le format et les résolveurs existants plutôt que modifier individuellement les passes. Ne pas refondre WorldRegistry, GpuSceneCache, GraphicsFoliageOmm, common.hlsli, scene.hlsl ou reflection_hit.hlsli sans nécessité effective constatée. Aucun changement des dépendances NVIDIA.

**Livrable 1 :** run.bat beta sun mg2, N1/N6 réellement sélectionnés par la chaîne GPU MG2, structure incrémentale, visuellement cohérente, couverture sans trou ni superposition de familles, intégrée aux parcours existants. BETA normal préservé. Les deux représentations n'ont pas à être simultanément présentes à tout instant ; leur usage découle de la sélection. La qualité relative et l'erreur définitive des huit sources ne sont pas l'objet de ce commit.

## COMMIT 2 — R02 puis R01 : alimenter la structure réceptionnée

Aucune deuxième intégration MG2. Le contrat générique du commit 1 accepte déjà les huit niveaux. Modifier la préparation des sources et la palette ; ne rouvrir le moteur, le sélecteur ou le Tool que pour un raccordement effectif omis, non pour créer une autre politique de sélection.

### R02 — Erreurs géométriques des sources

Le baker NVIDIA/meshoptimizer et ses erreurs locales restent ceux de Mg2Pages::Bake. Les représentations territoriales sont des meshes préparés explicitement, pas les sorties successives d'une même simplification. Leur relation géométrique relève de la préparation botanique OASIS ; ne pas attribuer à NVIDIA une API de comparaison de meshes arbitraires.

Référence commune N7 : bois raffiné et feuillage original. Erreur familiale N7 = 0 ; ses DAG locaux conservent leurs erreurs. Les erreurs sont exprimées en mètres, calculées une fois par source partagée lors de sa préparation, non durant la sélection.

- **Feuillage :** remplacer la RMS de TerritoryFoliageError. Généraliser Mg2Canopy::SurfaceError et PointCardDistanceSquared à deux ensembles de cartes. Pour chaque patch convexe source, choisir une carte cible et majorer la distance sur ses coins ; prendre le meilleur majorant disponible, puis le maximum sur les patches. Faire les deux directions et prendre le maximum. Conserver la marge numérique existante. Exploiter la partition spatiale et les correspondances botaniques pour trouver des cartes cibles valides sans comparaison exhaustive inutile. Une recherche locale de candidats reste conservative tant qu'elle trouve un support réellement présent ; ne pas ignorer un patch sans correspondance. Préserver A10 et ses traitements optiques.
- **Bois :** réutiliser CookStructuralBark, les placements et RingSagitta pour les sections correspondantes de N7. Pour les branches supprimées, borner la distance vers un support réellement conservé avec les extrémités et les rayons nécessaires, comme dans le traitement existant des brindilles. Si le bois est totalement absent, borner les triangles de bois vers les cartes de couronne par patches convexes, avec le même principe de majorant. Inclure les surfaces nouvelles dans le sens inverse vers la référence, en utilisant les correspondances valides. Le diamètre d'une branche omise n'est pas une borne de déplacement. Ne pas introduire de nouvelle bibliothèque de mesure.
- **Assemblage :** prendre le maximum des bornes des composants, éléments omis compris. Dans InstallMg2Territory, remplacer la RMS des échelles par max_i(s_i × E_i) pour les transformations uniformes, ou la norme d'amplification maximale si une transformation non uniforme est supportée. TerritoryCrownGeometry et les poses de TerrBench permettent une correspondance par spécimen. Vérifier l'équivalence des recettes collectives à leur proxy transformé ; si une différence existe (orientation, dimensions ou construction), inclure sa borne. Ne pas comparer chaque arbre du bloc avec tous ses voisins. Les bounds incluent les représentations et leurs descendants de référence.
- Propager les erreurs monotones des niveaux fins vers les niveaux grossiers. Les erreurs familiales sont des erreurs par rapport à N7, pas des incréments à additionner le long de l'arbre. Réserver l'erreur familiale projetée dans le budget MG2, transmettre le reste au DAG local selon la projection stéréo et la politique hors champ du commit 1. Aucun seuil en mètres, nouveau calcul d'erreur runtime ou sélection parallèle.

### R01 — Huit représentations existantes, une seule famille

Rendre admissibles les huit recettes TERRITORY-03B de BuildTerritoryTreeLevels / BuildTerritoryCrownBlock. N0/N1 collectifs, N2–N7 instanciés. Préserver le découpage 250 m / 50 m, les sources partagées, les identités et la distribution existante.

| Niveau | Couleur diagnostique sRGB | Source |
|---|---|---|
| N0 | Bleu #2055FF | Une carte horizontale par couronne |
| N1 | Jaune #FFE000 | OMM existant, deux cartes par couronne |
| N2 | Magenta #ED00B5 | Huit cartes par arbre |
| N3 | Vert #00C640 | 32 cartes, tronc et racines |
| N4 | Orange #FF8000 | 128 cartes, bois à sections réduites |
| N5 | Cyan #00DCE8 | Feuillage original, bois à sections réduites |
| N6 | Rouge #EE2020 | Forêt originale |
| N7 | Violet #831FE8 | Feuillage original, bois raffiné |

Remplacer OASIS_TERRITORY_PALETTE dans GpuInstanceVisual.h, dans l'espace colorimétrique attendu par les shaders. La macro est déjà partagée par common.hlsli et phosphor_orbit.hlsl ; pas de redessin du Tool ni de palette dupliquée. Les couleurs décrivent le niveau réellement sélectionné, sans le forcer. Les niveaux voisins doivent être distincts. Ne pas imposer que les huit apparaissent simultanément.

Conserver les 100 km², balises et repères, AUX A (métriques MG2 et seuil demandé/publié), AUX G (compteurs des huit niveaux publiés), les deux seuils 1,1 et 2,0 pixels et run.bat beta sun mg2. Les compteurs de familles et la palette décrivent la coupe publiée et non les candidats.

### Carte d'intervention condensée — commit 2

| Fichier | Intervention groupée |
|---|---|
| src/core/Mg2Canopy.h | Généraliser les bornes SurfaceError / PointCardDistanceSquared aux ensembles et patches. |
| src/app/OrganicForest.cpp | TerritoryFoliageError, BuildTerritoryTreeLevels, BuildTerritoryCrownBlock, CookStructuralBark, RingSagitta : préparer les erreurs communes N7 et les huit sources existantes. |
| src/app/TerrBench.h | InstallMg2Territory : maximum des erreurs transformées, bounds, catalogue et activation des huit niveaux. |
| src/core/GpuInstanceVisual.h | Palette partagée des huit niveaux. |

Quatre fichiers constituent la cible minimale. Les déclarations supplémentaires dans OrganicForest.h ou Mg2Territory.h ne sont nécessaires que si les interfaces existantes l'exigent. Le sélecteur, Mg2Pages, les générations, OrbitTool.cpp et phosphor_orbit.hlsl ne doivent pas nécessiter une deuxième intervention structurelle.

**Livrable 2 :** huit représentations apparentées préparées et sélectionnées selon leur erreur admissible, sur la structure du premier commit. La sélection réelle détermine la coupe et ses couleurs, non une répartition prescrite des huit niveaux.

## Livraison

Travailler sur main en fast-forward, préserver les commits concurrents. Un commit complet par phase de code, avec autorisation de publication. Réutiliser les fichiers lus et préparer les modifications groupées avant publication ; limiter les connexions GitHub et ne pas fractionner les raccordements en micro-tickets.

Contrôle technique proportionné : revue du diff, compilation normale C++ et HLSL si disponible, conformité aux contrats DX12/NVAPI. Corriger les défauts constatés dans le périmètre ; indiquer les vérifications réalisées et leurs limites. Aucun portage Vulkan, variation de backend, émulation GPU, scène synthétique, banc artificiel, fouille d'anciens logs, campagne spéculative, télémétrie nouvelle ou étude de faisabilité supplémentaire. Aucun frametime non mesuré ni certification NVIDIA simulée.

Références : [RTXMG Cluster LOD](https://github.com/NVIDIA-RTX/RTXMG/blob/main/docs/ClusterLOD.md), [meshoptimizer épinglé](https://github.com/zeux/meshoptimizer/blob/9e1f07b159d3cb777f1c67ed31fc11fd117986f4/demo/clusterlod.h), [NVAPI épinglé](https://github.com/NVIDIA/nvapi/tree/51e5aae4bc40c3ccd3fb7d4dfd94256e7bfc496e). Les références de lignes de code correspondent à la base auditée ci-dessus.

**Fin du mandat : deux commits de code. Fine tuning et LEAN seront décidés après les premiers résultats.**
