# Intégration forêt Vulkan → OASIS Legacy

Mandat en trois commits fonctionnels successifs sur main. Remplace les mandats forestiers antérieurs contradictoires, pas les mandats artistiques indépendants.

## Références et statut
Legacy [1f9bb996](https://github.com/Tabernacle666/PooLabVR/commit/1f9bb9967c9a2c12248a923cd681427b8ed90f0d), Vulkan [7e27b9e3](https://github.com/Tabernacle666/PooLabVR/commit/7e27b9e300274116b3b1177e3d771f1d61212a89). Inventaires Git récursifs non tronqués : 1424/99 fichiers, 223/72 sources et shaders. Lecture effective des fichiers et repérage des symboles cités, lignes relatives à ces références. Audit statique, non exhaustif transitivement ; Aucun checkout local, build MSVC/DXC ou mesure GPU n'a été effectué pendant cet audit. Lecture distante de solar_samples.hlsli échouée, à vérifier localement. Le chemin SceneBake.h correct est src/core/SceneBake.h. Préserver les commits concurrents.

**Invariant unique : expérience audiovisuelle immersive et interactive du joueur.** Legacy est la référence artistique et fonctionnelle, Vulkan le donneur technique. Exigences : territoire forestier véritable de 100 km² en C2/C3, couverture conforme au catalogue et aux paramètres de population, sélection géométrique GPU, fidélité botanique et sensorielle Legacy. Objectif de performance : 72 Hz VR (13,89 ms, RTX 5060 Ti 16 Go/Quest 3S), non attesté avant mesure. CLOD, CLAS, BLAS, PTLAS, résidence sparse, nombre de coupes et organisation des fichiers sont des moyens, non des invariants. Aucun moyen ne justifie la dégradation de l'expérience ou une fausse conformité au portage. Aucun rendu/sélecteur CPU de repli, aucun imposteur ou agrégat artificiel, aucun anneau de distance forcé. Le bake hors ligne et l'administration CPU de résidence existant dans Vulkan ne constituent pas une sélection CPU par arbre. Préserver DX12/OpenXR, bâtiments, véhicules, bureaux, BASALT, météo, eau, ciel, son, ombres, effets. Aucun refactoring cosmétique ni nouveau moteur jetable.

## Commit 1 — Épuration de Legacy
Aucun nombre d'arbres cible (C1 exclusivement). Conserver le chemin natif existant, le patrimoine et les infrastructures indépendantes. Retirer le moteur forestier ancien, pas tout ce qui s'appelle MG2. Une optimisation non forestière fonctionnelle doit rester fonctionnelle. Ne supprimer un contrat partagé qu'après avoir démontré que tous ses consommateurs sont forestiers, ou avoir isolé ses consommateurs non forestiers à comportement équivalent. Ne pas dégrader l'architecture pour simplifier le portage.

### Corrections établies par le code
- Mg2Pages.cpp:126,183–196 utilise déjà Mg2Canopy::Build ET clodBuild. Conserver meshoptimizer, retirer l'ancien pipeline complet.
- mg2ForestParts n'est pas exclusivement forestier : Assets.cpp:549,876 (GLB et sol), Mg2Catalog.cpp:766 (bureau), BuildingSession.cpp:431 (béton), ArchitecturalAggregate.cpp:508,566 (agrégats). Traiter tous ces producteurs avant de retirer le registre.
- GraphicsMg2Forest.cpp:63–142,765–773,875–894 fournit les primitives NVAPI ; GraphicsRayTracing.cpp:9–122 les primitives PTLAS. Les extraire/conserver.
- compute.hlsl:35–51 et PtlasPackMain participent à l'ancien routage ; omission du mandat initial.
- GraphicsSetup.cpp:473–647 BuildBLAS et :1091 sceneCache/rayScene prouvent le chemin natif, pas la compatibilité automatique de chaque objet anciennement paginé.

### C1.01 Producteurs, population et interactions
| Fichier | Intervention |
|---|---|
| src/app/OrganicForest.cpp (1952 lignes) | Conserver MakeConifer, MakeBroadleaf, MakeVariant, CookAssembly, atlas, géométrie canonique, BuildOrganicTreeEnvelopes, BuildClimbWoodSections, InstallForestGroundMaterial. Épurer CookGeometry/BuildOrganicTreeSources. Retirer CookStructuralBark/Foliage, BuildFarCanopySources, BuildTerritoryCrownBlock, BuildTerritoryTreeLevels, enregistrements MG2 AppendGeometry, validations spécifiques. BuildFernCoverSources : retirer agrégats expérimentaux, préserver recettes. |
| src/app/OrganicForest.h | Retirer déclarations/types associés ; conserver interfaces botaniques et contacts. |
| src/app/BotanicalBake.h:18–33 | Retirer lods sérialisés ; versionner cache, conserver recettes et géométries canoniques. |
| src/core/Assets.h:71–137 | Préserver CanopyPart, CanopyPartPlacement, CanopyAssembly, CanopySpecies, graines, parents, rigidité. Retirer les CanopyLodNode/lods/mg2Territory exclusivement forestiers ; isoler les entrées non forestières de mg2ForestParts et leur ABI. Ne supprimer le registre partagé qu'après préservation effective de tous les consommateurs indépendants. |
| src/app/TerrBench.h:49–69,200–231,293–359,608,791–796,1025–1059 | Retirer farCanopy_, substitutions bois/feuillage, files et transactions, SetWoodPolicy/SetFoliagePolicy, InstallMg2Territory aux deux niveaux, attente publication dans UpdateFreeplay. Conserver Prepare/Update natifs, placements, exclusions, identités, contacts, fruits, insectes, lucioles, météo. |
| src/app/TerrFernCover.h:8,64,112 | Page collective MG2 explicite : retirer ancien contrat de pages/routes et compteurs ; conserver recette/densité pour C3. Pas de moteur provisoire. |
| src/core/CanopyWoodPolicy.h, CanopyFoliagePolicy.h | Supprimer après élimination consommateurs. |
| src/core/WorldRegistry.h/.cpp:87–88 /105–119 | Retirer SetCanopyWoodHidden, SetCanopyFoliageSource et transactions spécifiques ; préserver FindCanopyPlant, identités/transforms, opérations génériques. |
| src/app/Mg2Runtime.cpp:13,228–263, Mg2Catalog.h:122,135 | PrepareForest/InstallForest : conserver placements, modèles, enveloppes et chemin natif ; enlever enregistrements/diagnostics MG2. |
| src/app/TerrainExpansion.h, TerritorialCatalog.h; src/core/GpuSceneCache.h/.cpp | Préserver cellules 10 m, ExpansionCanopyTileLayer, paires d'instances individuelles et pages spatiales natives. Supprimer raccords hiérarchie ancienne, pas le terrain ni la résidence générique. |
| src/app/TerrainTerritory.h, ForestFloor.h, ForestFogField.h, Understory.h, ExpansionFlora.h; src/core/Fireflies.h | Conserver ; fog field proximité statique du couvert, non LOD. |
| src/app/TreeClimbing.h:27,63 | Conserver cinématique et données CanopyAssembly/FindCanopyPlant ; déconnecter uniquement contacts devenus sans fournisseur. |

### C1.02 Architecture et caches
| Fichier | Intervention |
|---|---|
| src/core/Assets.cpp:549,876 | Dissocier les GLB/sol du catalogue de la forêt sans perdre leur voie accélérée existante. Garder ranges/BLAS/matériaux/UV/indices, exclusions et états. Aucun retour natif systématique. |
| src/app/Mg2Catalog.cpp:766 | Isoler le mobilier/PC du catalogue forestier ; conserver leur routage fonctionnel, Mg2Worktop::Fit, modèles, atlas et équipements. |
| src/app/BuildingSession.cpp:296,322,431 | Isoler la source béton de la forêt ; maintenir son chemin de rendu existant, retirer seulement branches revue forestière mortes ; garder murs, portes, collision, bureaux, états PC. |
| src/app/ArchitecturalAggregate.cpp:508,547,566 | Catalogue partagé utilisé pour sources architecturales. Isoler les sources architecturales et leur routage sans modifier FabricateArchitecturalAggregate, géométries, exports, règles d'agrégation ni performance par décision de nettoyage. Pas de double rendu originaux/agrégats. Si dissociation impossible sans reconstruire, conserver le sous-système indépendant et interdire toute référence depuis le nouveau module forestier. |
| src/app/BuildingCampus.h | Retirer InstallMg2Survey et placements exclusivement de revue ; préserver vrais sites et bâtiments. |
| src/core/SceneBake.h:14 | Retirer champs supprimés du format, versionner clé. |
| src/app/CampusBake.h:13–14,96 | Garder Mg2Worktop et Mg2ArchitecturalPalette ; invalider uniquement payloads incompatibles. |
| src/core/SceneBakeChunks.h | Conserver sérialisation générique. |

**Règle de priorité C1.** La conservation de l'optimisation non forestière prime sur la disparition d'un nom, d'un fichier ou d'une structure partagée. Les instructions de retrait dans les tableaux portent exclusivement sur les usages forestiers historiques. Si une unité a des consommateurs non forestiers, conserver sa partie indépendante et son ABI ; aucun basculement général au natif ni suppression d'optimisation pour contourner une dépendance. Un chemin natif déjà identique et sans perte peut être conservé lorsqu'il est déjà le chemin fonctionnel de l'objet.

### C1.03 Moteur, rendu et ABI
| Fichier | Intervention |
|---|---|
| src/core/Mg2Territory.h, Mg2Canopy.h, Mg2Pages.cpp/.h | Retirer les anciens parents collectifs, générateurs, pages, bake, hiérarchie, sélection et routage forestiers. Si Mg2Pages contient un usage architectural indépendant, conserver ce sous-ensemble isolé et sans consommateur forestier. Conserver meshoptimizer. |
| src/core/GraphicsMg2Forest.cpp (2770 lignes) | Isoler NvapiSession, NvapiClusterPipelines, NvapiClusterBatch, queries/exécution multi-indirecte et caps dans unité générique DX12/NVAPI. Retirer ConfigureForest, ResetForest après drainage, PrepareForestPages, PackForestCut, ValidateForestGeneration, CollectForestRetirements, MatchForestShadowVariants, InvalidateForestShadows spécifique, UploadForestSelectionCamera, DispatchForestSelection, UploadForestPages, ForestLodMask, ForestTerritoryExcluded ; workers, caches, générations, publication, replis et preuves anciens. |
| src/core/GraphicsFoliageOmm.cpp:60–81,181 | Retirer FindFoliageOmm/PrepareFoliageOmm et cache couplé à l'ancienne hiérarchie ; conserver alpha test, UV, matériaux. |
| src/core/GraphicsInternal.h:55,530–637 | Retirer Mg2Pages/Mg2Territory includes, ForestAccelerationCache, ForestSourceBlock/Pool, ForestTerritoryInstances, ForestGeneration, ForestSelectionWork/BuildWork/RetireWork/RetiredGeneration, forestHierarchy/forestBake/forestNativeTerritory, pending/resident et ressources frame associées. Modifier Mg2Binding conjointement HLSL ; garder allocateurs et fences génériques. |
| src/core/Graphics.h:166,197,222–257,295–296; Graphics.cpp:133–135,178–180 | Retirer Mg2ClusterStatus, diagnosticFreezeMg2, méthodes/compteurs historiques ; conserver paramètres artistiques et atmosphériques. Garder valeur seuil pour C2 si utile, sans commande inactive présentée fonctionnelle. |
| src/core/GraphicsRender.cpp (3769 lignes) | Retirer prepareForest, forestRaster/Tlas/DrawFrame, preuves, métriques, descripteurs et invalidation d'ombres spécifique aux générations. Conserver scène native, stéréo, passes, météo, éclairage et invalidation d'ombres générale. |
| src/core/GraphicsSetup.cpp:81,258,320–374,473–647,665,1091,1152 | Retirer ConfigureForest/PrepareFoliageOmm/ResetForest et raccords anciens. Préserver BuildBLAS natif, cache/compactage, sceneCache/rayScene. Suffixe _nvapi et ForestPipelineFlags dépendront des caps, pas d'ancienne génération. |
| src/core/GraphicsResources.cpp:129–160 | Retirer politique OASIS_MG2_QUEUE_PRIORITY et traces spécifiques anciennes. Conserver la capacité d'une queue GPU de production asynchrone (forestBuildQueue si générique ou isolée de la politique supprimée), ses fences et allocateurs ; aucune nouvelle queue ni suppression d'infrastructure sans nécessité démontrée par C2. |
| src/core/GraphicsRayTracing.cpp:9–122,132–305,372,519–552 | Préserver PtlasInputs, PreparePtlasDispatch, BuildPtlas, BLAS ordinaires/dynamiques et baux utiles. Retirer différences ForestGeneration et clés Mg2TerritoryKeyBit/Mg2MeshKeyMask/Mg2ResidentKeyBit obsolètes. |
| src/core/GraphicsResidentTiles.cpp:33,393,438 | Retirer couches Mg2TerritoryBlockLayer/TreeLayer, routeKeyBits dérivés ; garder ExpansionCanopyTileLayer, dispatch générique. |
| src/core/GraphicsCut.cpp:27 | Adapter ForestPipelineFlags pour Projectile, préserver BASALT. |
| src/core/GraphicsPrepare.cpp:131–133 | Garder forestFogTexture et résidence. |
| GraphicsDiagnostics.cpp, GraphicsFrameGraph.cpp, GraphicsLighting.cpp, GraphicsDomains.cpp, GpuRayScene.cpp/.h, GpuMeshTypes.h, Core.h | Pas de suppression systématique ; aucun contrat forestier direct à retirer identifié par repérage. Vérifier interfaces transitives. |
| shaders/mg2_select.hlsl | Supprimer six entrées Mg2PrepareMain, Mg2SelectTerritory, Mg2SelectDispatch, Mg2SelectMain, Mg2SelectClear, Mg2SelectCompact. |
| shaders/common.hlsli:21–24,287–341,737–766 | Retirer les usages forestiers historiques de Mg2MeshBit, Mg2Routes/Ranges/Meshlets/Vertices/Triangles/Indices/Addresses/Remap/Bounds/CameraBoxes, IsForestPage, ForestPageMesh et MeshResource. Conserver l'ABI pour les consommateurs architecturaux encore fonctionnels, isolée du nouveau moteur. LoadRayTriangle et RayTexturedOpacity doivent toujours résoudre les vraies surfaces natives/architecturales. Garder MeshCameraBoxes. |
| shaders/scene.hlsl:96–170 | Retirer branches/bounds paginés exclusivement forestiers ; conserver les routes architecturales indépendantes et mesh shaders natifs, ForestGreenFactor, ApplyForestTint, BarkSpecularScale, alpha, insectes, rosée, brouillard, pluie/neige. |
| shaders/compute.hlsl:35–51, PtlasPackMain | Enlever usages forestiers de IsForestPage/nextForestPage/Mg2Addresses et compteurs historiques ; conserver culling, packer PTLAS, et usages architecturaux indépendants. |
| reflection_hit.hlsli, solar_visibility.hlsli, solar_samples.hlsli, cut_ray.hlsli, projectiles.hlsl, room_probes.hlsl, autres consommateurs common.hlsli | Vérifier compilation et mapping instance/primitive/geometry ; préserver ray queries, ombres/reflets/impacts. solar_samples.hlsli à ouvrir localement. |

Arrêter/join workers et attendre leurs fences avant destruction ; enlever descripteurs, propriétaires et types ensemble. Pas d'attente globale nouvelle par frame.

### C1.04 Session, tool, build
- AppSession.cpp (3895 lignes) : retirer mg2StartupProgress/deadlines spécifiques, revue, InstallMg2Territory, balises/tours, attente publication, GetMg2ClusterStatus, logs/compteurs. Conserver parcours beta normal, spawn, input, outils, véhicules, bureaux, physique, audio et météo.
- OrbitTool.cpp/.h : retirer revue et compteurs anciens, réglages de substitutions ; préserver densité, variations, taille canonique, courbes d'altitude, paramètres artistiques et performance. Conserver valeurs, unités, défauts, bornes, persistance et comportement des contrôles artistiques. Si un consommateur forestier est temporairement retiré, marquer explicitement le contrôle différé et son raccord C3 ; aucune disparition définitive ni changement de valeurs.
- main.cpp, tools/LaunchSession.ps1, tools/RunSession.ps1 : retirer beta sun mg2 et OASIS_BETA_MG2_REVIEW ; distinguer --mg2 des usages architecturaux encore vivants. Préserver staging oasis_mg2_v1, preflight bureau et beta/sun/night.
- run.bat, SessionLaunch.h : garder wrappers génériques si contrat inchangé.
- CMakeLists.txt:18–29,62–70,206–231,311,423–425 : supprimer unités et six shaders retirés, ajouter unité NVAPI extraite, versionner caches/ABI. Garder DXC, Agility, OpenXR, meshoptimizer, NVAPI ; découpler OASIS_MG2_PREVIEW du moteur retiré ; enlever omm-lib seulement si sans consommateur.
- tools/Build.ps1, stage_oasis_mg2.cmake, scripts benchmark/logs : vérifier références mortes localement ; conserver assets architecturaux et scripts indépendants. Contrats secondaires non audités exhaustivement à distance.

Clôture : recherche locale exacte de tous symboles/includes supprimés, compilation normale et contrôle minimal du chemin beta (pas de campagne de benchmarks). Vérifier que les objets et fonctions indépendants ne sont ni supprimés ni dupliqués. Avant toute suppression irréversible, fixer les contrats C2.04 et conserver les primitives, même si elles ne sont plus utilisées par C1. Legacy exécutable, aucune vieille sélection/worker/agrégation active, pas de nouvelle architecture ni population cible. Un seul commit. Préparer ensemble producteurs, registre, architecture, moteur, ABI, consommateurs, build.

## Commit 2 — Portage technique Vulkan Forest sur DX12

### C2.01 Contrats observés
ForestBake.cpp:141–201 produit DAG, erreurs et bounds via clodBuild/clodBuildHierarchy, groupes indépendamment adressables. ForestData.h:9–36 format v9, Header 64, Geometry 80, Group 32, Cluster 48, Node/Vertex/Instance 32 octets. Instance x/z/scale/yaw/species/id : ajouter hauteur/identité Legacy si nécessaire et réviser ABI. ForestCanopy.h:7–9 : 4 espèces, 1000² cellules de 10 m. Ne pas remplacer les recettes Legacy ni imposer terrain plat.
ForestBlas.cpp:12–90,164–228 : coupes discrètes complètes du DAG, BLAS partagés par espèce/coupe, coupe fusionnée continue, fermeture des groupes. forest_select.comp:18–24,41–74 sélection GPU par erreur projetée deux yeux, demande maximale par espèce, ray-visibilité hors écran. ForestRenderer.cpp:193–216,329–377,385–426 : publication CLAS/BLAS/résidence, sélection/PTLAS, feedback ; CheckStatus lit demandes GPU puis CompleteDemand/Advance côté CPU. ForestTlas.cpp:103–165 partitions spatiales, mises à jour incrémentales. forest_ray.frag:69–87 ray query, cluster ID NV, primitive/instance, barycentriques et alpha. Le donneur n'est pas un mesh shader Legacy.
Créer module isolé (noms proposés src/forest et GraphicsForest*.cpp). Une seule vérité : maillage canonique -> DAG -> groupes résidents -> CLAS -> BLAS partagés -> PTLAS -> surface visible/ray queries. Cut terminal complet persistant, aucun bloc de couronnes ni forêt de remplacement.

### C2.02 Fichiers donneurs src/forest
| Fichier | Intervention |
|---|---|
| meshopt_clusterlod.h | Reprendre version/licence précise, config RT et algorithme, confronter API meshoptimizer épinglée Legacy ; pas deux implémentations. |
| ForestData.h | Reprendre structures/alignements, offsets et version ; adapter hauteur, identité et catalogue. |
| ForestBake.cpp | Reprendre Build, Bounds, clodBuild/LocalIndices/BuildHierarchy et sérialisation. Entrées = triangles/atlas/matériaux Legacy bois/feuilles. Ne pas reprendre lampes/hydrants, argc==7 (:248), cuisson des cibles BASALT. Bake hors ligne ou cache persistant, pas par frame. |
| ForestCanopy.h/.cpp | Porter le mécanisme déterministe TreeAt/Cell/Locate/VisitTrees et le maillage territorial du donneur, en adaptant uniquement recettes, distributions, exclusions, hauteur et identités Legacy. Aucun autre générateur, réduction de population ou portée d'affichage arbitraire. Ne pas imposer les quatre espèces Vulkan à Legacy. |
| BotanicalVariation.h | Comparer avec src/app/BotanicalVariation.h ; référence artistique Legacy. |
| ForestResidency.h | Arena, Load/Unload, Init, CompleteDemand, Advance ; transfert indépendant, racines persistantes, fermeture multi-parent, administration CPU issue des demandes GPU. |
| ForestClas.cpp | InitClas/PublishClas/DestroyClas ; query tailles/scratch, build depuis groupes résidents, publication, fences. Remplacer Vulkan par wrappers NVAPI C1. |
| ForestClasAllocator.cpp | InitClasAllocator, PrepareClasWork, BuildClasGaps, DispatchClasAllocator, Read/Check/Destroy : allocation GPU, gaps, alignements/adresses 64 bits, erreurs. |
| ForestClasSparse.cpp | InitSparseClas/EnsureClasBacking/DestroySparseClas : porter la réservation virtuelle et le backing progressif en pages via reserved resources D3D12 + UpdateTileMappings si supporté pour les AS et les opérations NVAPI. Préserver adresse virtuelle stable, high-water, alignement et durée de vie. Si le contrat exact est incompatible avec la pile épinglée, ne pas substituer un gros buffer committed ou plafonner la forêt : documenter le blocage avant toute divergence et conserver le code générique nécessaire. Aucun changement de stratégie sans mandat explicite. |
| ForestBlas.cpp | InitBlas, RetireBlas, RefreshMergedCuts, PublishBlas, MarkBlasRequests, DestroyBlas ; coupes DAG complètes, partage/cache, adresses fraîches si cut change, dimensionner selon catalogue. |
| ForestTlas.cpp | InitTlas, InitPartitions, BuildTlas, ReleaseRetired, DestroyTlas ; spatialité, mappings stables, ABI NVAPI, omettre sections BASALT C2. |
| ForestHitStreaming.cpp | InitHitStreaming, ResolveHits, DestroyHitStreaming ; liens DAG, historique/éligibilité et feedback async, barriers. |
| ForestRenderer.h/.cpp | Orchestration Upload -> PublishResidency/Clas/Blas -> Update -> Select -> Draw -> ResolveHits/ReadStatus -> CheckStatus ; adapter ressources/queues/fences/frame graph Legacy, pas VkDevice/render pass. Retirer SetTreeSection/engraving C2. |
| ForestFireflies.h | Réserver C3. |
| src/core/VulkanRenderer.cpp/.h | Select avant Draw oeil (:480,517), feedback (:542,552). Reprendre ordre, pas renderer. |
| src/core/XR.cpp:85–107 | Référence caps Vulkan, ne pas importer. |
| src/core/ForestTelemetry.cpp/.h | Référence télémétrie à intégrer au tool ; contenu complet à vérifier. |
| CMakeLists.txt Vulkan:22–29,43–48,83 | Reprendre génération/invalidation/staging du cache, pas Vulkan SDK. |

### C2.03 Shaders donneurs, à transposer HLSL
Chaque shader a été lu ; refaire ABI std430/std140 -> C++/HLSL, root constants, descriptors, alignements, UAV barriers, adresses et opérations indirectes DX12.
| Vulkan | Responsabilité |
|---|---|
| forest_io.glsl | Geometries/Clusters/Vertices/Indices/Instances/Frame stéréo, textures, résidence, mapping groupe/géométrie. |
| forest_partitions.glsl | Partitions/Blocks/Dispatch/Status. |
| forest_partition_setup.comp | Culling conservateur partitions, blocs actifs, dispatch indirect. |
| forest_select.comp | Erreur projetée deux yeux, parcours DAG, demandes et choix BLAS résident. |
| forest_partition_aggregate.comp | Agrégation par espèce et compteurs, overflow. |
| forest_assign_blas.comp | Écritures PTLAS modifiées ; ABI NVAPI, masks et IDs exacts. |
| forest_ptlas_finalize.comp | Commandes indirectes ; omettre section C2. |
| forest_clas_allocate.comp | Allocateur GPU ranges/gaps/atomics/échecs. |
| forest_hits.glsl | Échantillons et mapping cluster/groupe. |
| forest_hit_propagate.comp | Historique hits. |
| forest_hit_resolve.comp | Demandes éligibles, fermeture. |
| forest_ray.vert | Reconstruction rayons par oeil, matrices Legacy. |
| forest_ray.frag | Résolution surface/alpha exacte, profondeur et matériaux Legacy. |
| forest_section.glsl, firefly.frag, basalt_* | Hors C2, aucun descripteur orphelin. |

### C2.04 Correspondances API — décisions verrouillées avant démantèlement

Prévalidation complémentaire sur le code réel : Legacy CMakeLists.txt:19–27,61–69 épingle Agility 1.620.2 (shipping NVAPI), 1.722.1-preview (option), DXC 1.9.2607.13, NVAPI 51e5aae4bc40c3ccd3fb7d4dfd94256e7bfc496e et meshoptimizer 9e1f07b159d3cb777f1c67ed31fc11fd117986f4. Vulkan utilise une autre révision de meshoptimizer (a225a5772c29aef9fc8c182791dcaba048817cf9). Ne pas actualiser les SDK ou changer de backend pour convenance. Utiliser la voie NVAPI shipping existante, non la preview DXR native comme solution improvisée.
Le [header NVAPI épinglé](https://github.com/NVIDIA/nvapi/blob/51e5aae4bc40c3ccd3fb7d4dfd94256e7bfc496e/nvapi.h#L21020) confirme BUILD_BLAS_FROM_CLAS, BUILD_CLAS_FROM_TRIANGLES, GET_SIZES et EXPLICIT_DESTINATIONS. [nvHLSLExtns.h épinglé](https://github.com/NVIDIA/nvapi/blob/51e5aae4bc40c3ccd3fb7d4dfd94256e7bfc496e/nvHLSLExtns.h#L1743) confirme NvRtGetCandidateClusterID et NvRtGetCommittedClusterID pour ray queries. Cette preuve de disponibilité source n'est pas une preuve de compilation ou d'exécution sur le driver cible.
La [spécification DXR](https://microsoft.github.io/DirectX-Specs/d3d/Raytracing.html) permet le remapping des ressources réservées sous restrictions ; cela ne certifie pas à soi seul les CLAS multi-indirect NVAPI. La [documentation DXR Part 2](https://microsoft.github.io/DirectX-Specs/d3d/Raytracing2.html) décrit également les intrinsics natives de cluster, mais ne change pas le choix shipping ci-dessus.

- CLAS : GraphicsMg2Forest.cpp:76–142 fournit NvapiClusterBatch et les appels requirements/execute. Réutiliser les wrappers, mais dissocier Mg2LodCluster et l'ancienne politique IMPLICIT_DESTINATIONS. Porter la séquence GET_SIZES -> allocation GPU -> EXPLICIT_DESTINATIONS du donneur avec les arguments et états NVAPI épinglés. Garder clusterId stable et BLAS construit depuis adresses CLAS, sans duplication par coupe.
- Pipeline : :67–73,875–894 caps et SetCreatePipelineStateOptions, initialiser device Legacy. Échec explicite si matériel/driver incompatible.
- PTLAS : GraphicsRayTracing.cpp:9–122 fournit prebuild/indirect build. PtlasInputs historique 256 slots/partition ; ne pas recopier ce découpage sans confrontation. Dimensionner d'après population/limites NVAPI, conserver autres objets et baux.
- Cluster ID : utiliser NvRtGetCandidateClusterID / NvRtGetCommittedClusterID de NVAPI épinglé, avec slot UAV extension, PSO/root signature et support driver vérifiés. GraphicsMg2Forest.cpp:83,87,664 et common.hlsli:740,767 révèlent l'ancien encodage GeometryIndex = offset local au cut ; ne pas le réutiliser pour le partage CLAS, car il change selon la coupe. Le nouveau clusterId désigne un cluster source stable ; primitive index local et barycentriques adressent ses indices/vertices résidents. Adapter LoadRayTriangle/RayTexturedOpacity et tous consommateurs selon type d'instance, candidate avant alpha et committed après hit. Aucun index arbitraire ; si l'intrinsic ne fonctionne pas sur la pile cible, bloquant C2, pas de retour à l'ancien offset.
- Sparse CLAS : équivalence NVAPI/D3D12 réservée non certifiée ; déterminer support des AS en reserved buffer, alignements, flags/états, limites de VA, UpdateTileMappings, ordonnancement queue/fences et retrait de pages uniquement après dernier lecteur. Préserver stratégie sparse du donneur. Pas d'alternative committed, plafond ou réduction de population autorisés sans décision explicite du créateur.
- Pipeline visible/ray : porter le mécanisme de visibilité primaire ray-query de forest_ray.frag (pas de nouvelle architecture raster forestière), intégré aux passes stéréoscopiques Legacy. La visibilité forestière est bornée par la profondeur de la scène native et publie profondeur, normales, matériaux/UV et identité utilisables par les consommateurs Legacy avant éclairage/composition ; utiliser même PTLAS/cut pour ombres/reflets. Préserver la profondeur inverse/convention et MSAA existantes selon les structures réelles. Pas d'overlay autonome, de double forêt, ni de géométrie raster indépendante. Les points précis de la frame graph, les contraintes de depth/attachments et la compatibilité réelle restent à fermer dans le code avant modification destructive C1 ; aucun remplacement par un nouveau renderer si cette voie échoue.

### C2.05 Fichiers récepteurs Legacy
- OrganicForest.cpp/.h, BotanicalBake.h, Assets.h : exposer géométrie canonique, recettes, matériaux et atlas au bake ; pas de retouche artistique.
- TerrBench.h, TerritorialCatalog.h, TerrainExpansion.h : vraie population 100 km², hauteurs/exclusions, mapping stable identité/instance ; couper population native redondante, garder sol/objets.
- GraphicsInternal.h, GraphicsSetup.cpp, GraphicsResources.cpp : propriétaire module, caps, buffers, PSO/descripteurs, allocateur, publication et destruction après fences.
- GraphicsRender.cpp, GraphicsFrameGraph.h/.cpp, GraphicsPrepare.cpp : dépendances copies -> CLAS -> BLAS -> sélection -> PTLAS -> passes -> feedback. Readback différé sans attente systématique ; cut résident complet pendant streaming.
- GraphicsRayTracing.cpp, GpuRayScene.*, GraphicsResidentTiles.cpp : coexistence objets ordinaires/forêt, masks, baux et IDs stables, mises à jour incrémentales. Aucun plafond de slots silencieux.
- common.hlsli, scene.hlsl, compute.hlsl et consommateurs ray : ABI forestière nouvelle séparée du natif ; attributs exacts, alpha, depth, occlusion et matériaux. Pas de résurrection de Mg2MeshBit historique.
- AppSession.cpp, Graphics.h/.cpp, OrbitTool.cpp/.h : raccorder beta/sun/night, seuil erreur 1,1/2 pixels internes réellement utilisé et télémétrie ; pas de mode expérimental.
- CMakeLists.txt : ajouter modules/shaders, versionner/stager cache et ABI. Pas de Vulkan SDK.

Livraison C2 : beta sun affiche territoire réel et forêt via CLOD/CLAS/BLAS/PTLAS réellement utilisés, sans forêt alternative, cut valide sans trous de résidence. Tool : population, partitions/instances actives, groupes demandés/résidents, CLAS, BLAS partagés/discrets/merged, PTLAS écritures/slots, mémoire, erreurs/overflow, CPU/GPU. Distinguer géométrie unique des références d'instances. Pas de campagne de benches. Si incompatibilité API/mémoire objectivée, indiquer contrat précis, reproduction minimale et conséquence ; le chantier reste incomplet, aucun commit annoncé comme livraison C2 fonctionnelle. Aucune baisse de densité/territoire, suppression d'effet, basculement CPU ou nouvel algorithme autorisés pour faire passer la livraison. Aucun raccord interactions propres à la nouvelle forêt dans C2.

## Commit 3 — Restaurer tous les raccords sensoriels et interactifs
| Fichiers Legacy | Intervention |
|---|---|
| OrganicForest.cpp/.h, Assets.h, BotanicalBake.h | Recettes, CanopyAssembly, parents, enveloppes, BuildClimbWoodSections et contacts dérivés de la géométrie canonique. Réviser cache quand recette change. |
| WorldRegistry.*, TerritorialCatalog.h, TerrainExpansion.h, TerrBench.h | Identité persistante indépendante du slot PTLAS, modèle/transform/hauteur, état de mutation ; données interaction du voisinage, pas de double population. |
| TreeClimbing.h, AppSession.cpp, input/haptique | FindCanopyPlant sur vraies recettes et contacts ; préserver cinématique Legacy, grip alterné, suspension une main, relâchement, reprise en chute, free-look. Branche visible = branche saisissable, finesse via cut légal. |
| TerrBench.h, Fireflies.h, ForestFogField.h, WeatherField.h, WeatherParticles.h, WeatherAudio.h | Proximité/couvert/contacts nouvelle population. Lucioles nocturnes, insectes, frustum, audio, rosée, brouillard, pluie/neige et comportement Legacy. ForestFireflies.h Vulkan référence spatiale seulement. |
| TerrFernCover.h, Understory.h, UnderstoryGeometry.inl, ExpansionFlora.h, ForestFloor.h | Fougères, fruitiers, sous-bois, sol à partir de recettes préservées ; pas de pages collectives artificielles. Préserver la technique de rendu existante indépendante si elle fonctionne ; si le raccord impose CLOD, utiliser le même module et un DAG de la géométrie réelle, jamais une architecture parallèle. |
| GraphicsCut.cpp, shaders cut/impact, WorldRegistry, module Forest, AppSession.cpp | Restaurer exclusivement les capacités BASALT effectivement présentes et applicables aux arbres dans Legacy au départ : identifier vrai arbre/triangles, invalider et publier état GPU muté lorsque cette capacité existe ; pièces détachées réelles via chemin dynamique existant. Pas de découpage CPU ni duplication original. Ne pas inventer une nouvelle coupe libre CLOD au titre de C3 ; les sections Vulkan ne prouvent pas son équivalence. Les capacités non forestières BASALT sont hors périmètre de modification. |
| OrbitTool.*, Graphics.*, ForestAltitudeCurve.h, TerrBench.h | Réactiver réglages artistiques conservés, densité, taille feuilles, variations, altitude, teintes ; pas de restauration des substitutions retirées. |
| GraphicsRender.cpp, GraphicsRayTracing.cpp, GraphicsPrepare.cpp, common.hlsli, scene.hlsl, passes lumière/reflets/ombre | Raccorder alpha, teintes, BarkSpecularScale, éclairage soleil/lune, rosée, brouillard, neige, ombres et reflets. Aucun changement gamma/lumière pour masquer différence. |
| CMakeLists.txt, caches/session | Raccords définitifs, versionner uniquement caches concernés ; beta/sun/night même moteur. |

WeatherField/Particles/Audio, UnderstoryGeometry et ForestAltitudeCurve confirmés dans inventaire, contrats complets à vérifier avant intervention. C3 ne réécrit pas le gameplay.

## Contrats transversaux obligatoires

### Population et unités
- OasisMetric.h:4–10 fixe 1 unité = 1 mètre, sans échelle de portail/caméra. TerrBench.h:281–284,754–767 définit les paramètres de distribution ; les valeurs actuelles/defaults et profils persistés restent la référence Legacy. Vulkan ForestCanopy.h fixe un domaine 1000 x 1000 cellules de 10 m. Conserver couverture sur l'intégralité du domaine, règles d'exclusion légitimes, graines/ordinals, proportions et hauteur terrain. La densité ne dépend pas du budget GPU, de l'altitude de la caméra ou du nombre de slots. Une cellule absente doit être explicable par la recette/exclusion, pas par une limite technique. Pas de valeur de population inventée : calculer le catalogue attendu avec les paramètres réels et comparer population soumise/attendue (non au nombre de cellules).
- Le scale uniforme d'instance multiplie l'erreur géométrique en mètres avant projection ; utiliser les matrices/projections des deux yeux et la résolution interne courante. Conserver l'erreur maximale conservatrice du donneur ; aucun seuil en mètres, erreur minorée ou anneau artificiel. Coordonnées locales/monde, terrain, barycentriques et UV doivent rester compatibles Legacy.

### Identité, résidence et publication
- Identité plante stable = territoire/cellule/ordinal et recette (identité monde existante si disponible), distincte de l'ID cluster source, du slot PTLAS, de l'adresse GPU et de l'index de résidence. Les paires bois/feuilles d'une plante gardent le lien de parenté, matériaux et contacts. Aucun recyclage de slot avant fence du dernier utilisateur.
- Les CLAS appartiennent aux clusters source indépendamment des coupes, les BLAS partagés n'assemblent que des CLAS résidents valides. Un cut couvre exactement le domaine géométrique du DAG sans trou, ancêtre et descendant simultanés sur la même région ni frontières ouvertes. Les racines terminales sont persistantes. Les demandes des deux yeux et des rayons pertinents ne sont pas confondues avec un simple frustum primaire.
- Publier en génération cohérente table de résidence, buffers d'attributs, adresses CLAS/BLAS et mises à jour PTLAS ; les lecteurs ne voient jamais un mélange de versions. Un groupe n'est publié qu'après copies/build et barrières nécessaires, puis reste résident tant qu'un BLAS, PTLAS ou frame le référence. Retrait différé après fences direct/compute/copy ; pas de wait global par frame, ni fuite en cas d'erreur. Les demandes GPU alimentent l'administration CPU du donneur, y compris RefreshMergedCuts et CompleteDemand ; pas de CPU qui choisit le LOD par instance.
- Budget basé sur mémoire GPU réelle disponible, réserve des autres sous-systèmes, suivi du payload, CLAS, scratch, BLAS, PTLAS, staging et versions encore vivantes. La pression mémoire réduit uniquement la résidence fine selon le mécanisme légitime de streaming du donneur ; jamais population, seuil demandé ou territoire en secret. Si cut minimal ou contrat de qualité ne tient pas, signaler explicitement l'échec, sans masquer par compteur nominal.

### Portage, non-régression et limites de délégation
- Chaque composant donneur C2 a un correspondant effectif sur DX12 : même entrée sémantique, même sortie et mêmes invariants de données/ordonnancement. Toute adaptation découle d'une différence API documentée ou d'un contrat artistique Legacy. Pas de liberté de remplacer un mécanisme complet par un algorithme « équivalent » non démontré. La preuve statique complémentaire des API ci-dessus fixe la voie, pas sa performance.
- Avant de supprimer C1, l'exécutant lit les headers épinglés et localise l'ABI/points de raccord C2. Si une contrainte non résolue met en danger des primitives partagées, les préserver ; ne pas ouvrir un chantier de recherche séparé ou produire un prototype jetable. Une divergence de stratégie ou une perte fonctionnelle exige une décision explicite, pas une initiative.
- Les trois commits ont chacun un résultat utilisable. C1 : scène native et optimisations indépendantes préservées, anciennes expérimentations forestières non actives ; aucune cible de population. C2 : couverture complète selon catalogue, mécanismes réellement visibles et métriques non fictives, patrimoine non forestier préservé. C3 : restituer la totalité des fonctions forestières préexistantes, leurs réglages, valeurs et comportements. Pas de nouvelles fonctionnalités. Contrôle minimal de compilation et cohérence de la scène normale, aucune campagne de validation intrusive ni répétition imposée au créateur.
- Les données artistiques conservées ne signifient pas seulement conserver les fichiers : préserver les recettes, valeurs, plages, profils, persistance, sources de contact, transformations, dépendances et mapping futur. Pour chaque raccord temporairement inactif en C1/C2, nommer son fournisseur conservé et le consommateur à reconnecter en C3. Ne pas changer gamma, météo, lumières, distance de vue ou paramètres pour rendre une livraison plus convaincante.
- La documentation ne doit pas être utilisée comme preuve d'exécution. Une impossibilité démontrée est un constat technique, non une livraison complète. Ne pas poursuivre sur des fondations invalides ni remplacer une solution sans autorisation.

## Exécution et limites
Un commit par chantier. Préparer conjointement les gros fichiers (AppSession, GraphicsRender, GraphicsInternal, OrganicForest et shaders communs). Recherche locale des symboles/includes restants y compris scripts/tests avant suppression ; compilation normale, cohérence ABI et ressources. Aucun benchmark historique, aucun test artificiel intrusif. Aucun force push. Le dépôt du plan n'autorise pas à exécuter les trois commits sans mandat correspondant.
Décisions : isoler et conserver le routage non forestier fonctionnel, botanique Legacy canonique, population déterministe du donneur adaptée aux paramètres Legacy, administration de résidence et des coupes partagées du donneur conservée sans sélection CPU par instance, voie NVAPI shipping et ray-query primaire intégrée, séparation technique et interactions. Les intrinsics cluster et opérations explicites sont présentes dans les headers réellement épinglés ; leur fonctionnement sur la pile cible, le backing sparse CLAS et les points d'intégration frame graph restent non certifiés à l'exécution. L'audit des fichiers cités est réel mais la fermeture exhaustive des dépendances et la compilation ne sont pas attestées. Ne pas confondre ce plan statiquement prévalidé avec validation GPU ou preuve de performance.
