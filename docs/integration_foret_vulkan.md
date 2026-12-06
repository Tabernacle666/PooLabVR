# Intégration forêt Vulkan → OASIS Legacy

Mandat en trois commits fonctionnels successifs sur main. Remplace les mandats forestiers antérieurs contradictoires, pas les mandats artistiques indépendants.

## Références et statut
Legacy [1f9bb996](https://github.com/Tabernacle666/PooLabVR/commit/1f9bb9967c9a2c12248a923cd681427b8ed90f0d), Vulkan [7e27b9e3](https://github.com/Tabernacle666/PooLabVR/commit/7e27b9e300274116b3b1177e3d771f1d61212a89). Inventaires Git récursifs non tronqués : 1424/99 fichiers, 223/72 sources et shaders. Lecture effective des fichiers et repérage des symboles cités, lignes relatives à ces références. Audit statique, non exhaustif transitivement ; DNS du conteneur empêche le checkout local, pas de build MSVC/DXC ni mesure GPU. Lecture distante de solar_samples.hlsli échouée, à vérifier localement. Le chemin SceneBake.h correct est src/core/SceneBake.h. Préserver les commits concurrents.

Invariant : expérience audiovisuelle immersive et interactive du joueur. Legacy est référence artistique, Vulkan donneur technique. Cible finale 100 km² véritables et 72 Hz VR (13,89 ms, RTX 5060 Ti 16 Go/Quest 3S), sans garantie anticipée. Aucun rendu/sélecteur CPU de repli, aucun imposteur ou agrégat artificiel, aucun anneau de distance forcé. Le bake hors ligne et l'administration CPU de résidence existant dans Vulkan ne constituent pas une sélection CPU par arbre. Préserver DX12/OpenXR, bâtiments, véhicules, bureaux, BASALT, météo, eau, ciel, son, ombres, effets. Aucun refactoring cosmétique ni nouveau moteur jetable.

## Commit 1 — Épuration de Legacy
Aucun nombre d'arbres cible. Conserver le chemin natif existant et les données artistiques. Retirer le moteur forestier ancien, pas le patrimoine.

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
| src/core/Assets.h:71–137 | Préserver CanopyPart, CanopyPartPlacement, CanopyAssembly, CanopySpecies, graines, parents, rigidité. Retirer CanopyLodNode/lods/mg2Territory ; mg2ForestParts après conversion des consommateurs. |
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
| src/core/Assets.cpp:549,876 | Retirer enregistrement GLB/sol dans mg2ForestParts, vérifier ranges/BLAS/matériaux natifs ; garder objets/UV/indices. |
| src/app/Mg2Catalog.cpp:766 | Idem mobilier/PC, conserver Mg2Worktop::Fit, modèles, atlas et équipements. |
| src/app/BuildingSession.cpp:296,322,431 | Retour natif béton ; retirer branches revue mortes ; garder murs, portes, collision, bureaux, états PC. |
| src/app/ArchitecturalAggregate.cpp:508,547,566 | Catalogue partagé utilisé pour sources architecturales. Reconnecter à sources natives existantes ou enlever seulement optimisation non dissociable. Garder FabricateArchitecturalAggregate et exports utiles. Pas de double rendu originaux/agrégats. |
| src/app/BuildingCampus.h | Retirer InstallMg2Survey et placements exclusivement de revue ; préserver vrais sites et bâtiments. |
| src/core/SceneBake.h:14 | Retirer champs supprimés du format, versionner clé. |
| src/app/CampusBake.h:13–14,96 | Garder Mg2Worktop et Mg2ArchitecturalPalette ; invalider uniquement payloads incompatibles. |
| src/core/SceneBakeChunks.h | Conserver sérialisation générique. |

Le retour natif des objets non forestiers est une décision du mandat, impact de performance inconnu. Si dépendance sans voie native équivalente, isoler la fonctionnalité indépendante plutôt que la supprimer.

### C1.03 Moteur, rendu et ABI
| Fichier | Intervention |
|---|---|
| src/core/Mg2Territory.h, Mg2Canopy.h, Mg2Pages.cpp/.h | Retirer anciens parents collectifs, générateurs, pages, bake, hiérarchie, sélection et routage ; conserver meshoptimizer. |
| src/core/GraphicsMg2Forest.cpp (2770 lignes) | Isoler NvapiSession, NvapiClusterPipelines, NvapiClusterBatch, queries/exécution multi-indirecte et caps dans unité générique DX12/NVAPI. Retirer ConfigureForest, ResetForest après drainage, PrepareForestPages, PackForestCut, ValidateForestGeneration, CollectForestRetirements, MatchForestShadowVariants, InvalidateForestShadows spécifique, UploadForestSelectionCamera, DispatchForestSelection, UploadForestPages, ForestLodMask, ForestTerritoryExcluded ; workers, caches, générations, publication, replis et preuves anciens. |
| src/core/GraphicsFoliageOmm.cpp:60–81,181 | Retirer FindFoliageOmm/PrepareFoliageOmm et cache couplé à l'ancienne hiérarchie ; conserver alpha test, UV, matériaux. |
| src/core/GraphicsInternal.h:55,530–637 | Retirer Mg2Pages/Mg2Territory includes, ForestAccelerationCache, ForestSourceBlock/Pool, ForestTerritoryInstances, ForestGeneration, ForestSelectionWork/BuildWork/RetireWork/RetiredGeneration, forestHierarchy/forestBake/forestNativeTerritory, pending/resident et ressources frame associées. Modifier Mg2Binding conjointement HLSL ; garder allocateurs et fences génériques. |
| src/core/Graphics.h:166,197,222–257,295–296; Graphics.cpp:133–135,178–180 | Retirer Mg2ClusterStatus, diagnosticFreezeMg2, méthodes/compteurs historiques ; conserver paramètres artistiques et atmosphériques. Garder valeur seuil pour C2 si utile, sans commande inactive présentée fonctionnelle. |
| src/core/GraphicsRender.cpp (3769 lignes) | Retirer prepareForest, forestRaster/Tlas/DrawFrame, preuves, métriques, descripteurs et invalidation d'ombres spécifique aux générations. Conserver scène native, stéréo, passes, météo, éclairage et invalidation d'ombres générale. |
| src/core/GraphicsSetup.cpp:81,258,320–374,473–647,665,1091,1152 | Retirer ConfigureForest/PrepareFoliageOmm/ResetForest et raccords anciens. Préserver BuildBLAS natif, cache/compactage, sceneCache/rayScene. Suffixe _nvapi et ForestPipelineFlags dépendront des caps, pas d'ancienne génération. |
| src/core/GraphicsResources.cpp:129–160 | Retirer forestBuildQueue, OASIS_MG2_QUEUE_PRIORITY et traces anciennes ; conserver queues/allocations/résidence générales, PTLAS. |
| src/core/GraphicsRayTracing.cpp:9–122,132–305,372,519–552 | Préserver PtlasInputs, PreparePtlasDispatch, BuildPtlas, BLAS ordinaires/dynamiques et baux utiles. Retirer différences ForestGeneration et clés Mg2TerritoryKeyBit/Mg2MeshKeyMask/Mg2ResidentKeyBit obsolètes. |
| src/core/GraphicsResidentTiles.cpp:33,393,438 | Retirer couches Mg2TerritoryBlockLayer/TreeLayer, routeKeyBits dérivés ; garder ExpansionCanopyTileLayer, dispatch générique. |
| src/core/GraphicsCut.cpp:27 | Adapter ForestPipelineFlags pour Projectile, préserver BASALT. |
| src/core/GraphicsPrepare.cpp:131–133 | Garder forestFogTexture et résidence. |
| GraphicsDiagnostics.cpp, GraphicsFrameGraph.cpp, GraphicsLighting.cpp, GraphicsDomains.cpp, GpuRayScene.cpp/.h, GpuMeshTypes.h, Core.h | Pas de suppression systématique ; aucun contrat forestier direct à retirer identifié par repérage. Vérifier interfaces transitives. |
| shaders/mg2_select.hlsl | Supprimer six entrées Mg2PrepareMain, Mg2SelectTerritory, Mg2SelectDispatch, Mg2SelectMain, Mg2SelectClear, Mg2SelectCompact. |
| shaders/common.hlsli:21–24,287–341,737–766 | Retirer Mg2MeshBit, Mg2Routes/Ranges/Meshlets/Vertices/Triangles/Indices/Addresses/Remap/Bounds/CameraBoxes, IsForestPage, ForestPageMesh et sélection MeshResource. Reconnecter LoadRayTriangle et autres lectures au natif, garder MeshCameraBoxes. |
| shaders/scene.hlsl:96–170 | Retirer branches/bounds paginés ; garder mesh shaders natifs, ForestGreenFactor, ApplyForestTint, BarkSpecularScale, alpha, insectes, rosée, brouillard, pluie/neige. |
| shaders/compute.hlsl:35–51, PtlasPackMain | Enlever IsForestPage/nextForestPage/Mg2Addresses/compteurs historiques, conserver culling et packer PTLAS natifs. |
| reflection_hit.hlsli, solar_visibility.hlsli, solar_samples.hlsli, cut_ray.hlsli, projectiles.hlsl, room_probes.hlsl, autres consommateurs common.hlsli | Vérifier compilation et mapping instance/primitive/geometry ; préserver ray queries, ombres/reflets/impacts. solar_samples.hlsli à ouvrir localement. |

Arrêter/join workers et attendre leurs fences avant destruction ; enlever descripteurs, propriétaires et types ensemble. Pas d'attente globale nouvelle par frame.

### C1.04 Session, tool, build
- AppSession.cpp (3895 lignes) : retirer mg2StartupProgress/deadlines spécifiques, revue, InstallMg2Territory, balises/tours, attente publication, GetMg2ClusterStatus, logs/compteurs. Conserver parcours beta normal, spawn, input, outils, véhicules, bureaux, physique, audio et météo.
- OrbitTool.cpp/.h : retirer revue et compteurs anciens, réglages de substitutions ; préserver densité, variations, taille canonique, courbes d'altitude, paramètres artistiques et performance. Suspendre contrôles sans consommateur.
- main.cpp, tools/LaunchSession.ps1, tools/RunSession.ps1 : retirer beta sun mg2 et OASIS_BETA_MG2_REVIEW ; distinguer --mg2 des usages architecturaux encore vivants. Préserver staging oasis_mg2_v1, preflight bureau et beta/sun/night.
- run.bat, SessionLaunch.h : garder wrappers génériques si contrat inchangé.
- CMakeLists.txt:18–29,62–70,206–231,311,423–425 : supprimer unités et six shaders retirés, ajouter unité NVAPI extraite, versionner caches/ABI. Garder DXC, Agility, OpenXR, meshoptimizer, NVAPI ; découpler OASIS_MG2_PREVIEW du moteur retiré ; enlever omm-lib seulement si sans consommateur.
- tools/Build.ps1, stage_oasis_mg2.cmake, scripts benchmark/logs : vérifier références mortes localement ; conserver assets architecturaux et scripts indépendants. Contrats secondaires non audités exhaustivement à distance.

Clôture : recherche locale exacte de tous symboles/includes supprimés, compilation normale ; pas de benchmark comparatif. Legacy exécutable, aucune vieille sélection/worker/agrégation active, pas de nouvelle architecture ni population cible. Un seul commit. Préparer ensemble producteurs, registre, architecture, moteur, ABI, consommateurs, build.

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
| ForestCanopy.h/.cpp | TreeAt, Cell, Locate, VisitTrees comme modèle déterministe de population ; adapter recettes et exclusions Legacy, hauteur réelle, identités. Pas de copie brute des 4 espèces. |
| BotanicalVariation.h | Comparer avec src/app/BotanicalVariation.h ; référence artistique Legacy. |
| ForestResidency.h | Arena, Load/Unload, Init, CompleteDemand, Advance ; transfert indépendant, racines persistantes, fermeture multi-parent, administration CPU issue des demandes GPU. |
| ForestClas.cpp | InitClas/PublishClas/DestroyClas ; query tailles/scratch, build depuis groupes résidents, publication, fences. Remplacer Vulkan par wrappers NVAPI C1. |
| ForestClasAllocator.cpp | InitClasAllocator, PrepareClasWork, BuildClasGaps, DispatchClasAllocator, Read/Check/Destroy : allocation GPU, gaps, alignements/adresses 64 bits, erreurs. |
| ForestClasSparse.cpp | InitSparseClas/EnsureClasBacking/DestroySparseClas : vérifier équivalence reserved resources/tiles D3D12 autorisée pour AS ; sinon allocation GPU committed/placed bornée déclarée non sparse, mêmes contrats. |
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

### C2.04 Correspondances et blocages non certifiés
- CLAS : GraphicsMg2Forest.cpp:126,142 appelle NvAPI_D3D12_GetRaytracingMultiIndirectClusterOperationRequirementsInfo et NvAPI_D3D12_RaytracingExecuteMultiIndirectClusterOperation. Réutiliser wrappers ; vérifier opérations build CLAS/cluster BLAS et ABI dans headers épinglés.
- Pipeline : :67–73,875–894 caps et SetCreatePipelineStateOptions, initialiser device Legacy. Échec explicite si matériel/driver incompatible.
- PTLAS : GraphicsRayTracing.cpp:9–122 fournit prebuild/indirect build. PtlasInputs historique 256 slots/partition ; ne pas recopier ce découpage sans confrontation. Dimensionner d'après population/limites NVAPI, conserver autres objets et baux.
- Cluster ID : common.hlsli:761 LoadRayTriangle résout instance/primitive/geometry ordinaire. Équivalence à rayQueryGetIntersectionClusterIdNV non prouvée ; démontrer cluster ID ou mapping exact DX12/NVAPI. Sans cela, bloquant C2, pas d'index arbitraire.
- Sparse CLAS : équivalence non certifiée ; vérifier ressources/adresses/alignements autorisés. Allocation GPU bornée alternative acceptable si déclarée et fonctionnelle ; ne pas prétendre sparse.
- Pipeline visible/ray : Vulkan rendu ray-query, Legacy mesh shaders + DXR. Fermer ensemble ABI, cluster ID et contribution surface/depth : émission GPU du même cut dans passes Legacy si possible ou contribution ray-query intégrée au pipeline Legacy. Aucun overlay qui masque bâtiments, aucune forêt raster différente du DXR. Choix exact non certifié avant confrontation headers et pipeline.

### C2.05 Fichiers récepteurs Legacy
- OrganicForest.cpp/.h, BotanicalBake.h, Assets.h : exposer géométrie canonique, recettes, matériaux et atlas au bake ; pas de retouche artistique.
- TerrBench.h, TerritorialCatalog.h, TerrainExpansion.h : vraie population 100 km², hauteurs/exclusions, mapping stable identité/instance ; couper population native redondante, garder sol/objets.
- GraphicsInternal.h, GraphicsSetup.cpp, GraphicsResources.cpp : propriétaire module, caps, buffers, PSO/descripteurs, allocateur, publication et destruction après fences.
- GraphicsRender.cpp, GraphicsFrameGraph.h/.cpp, GraphicsPrepare.cpp : dépendances copies -> CLAS -> BLAS -> sélection -> PTLAS -> passes -> feedback. Readback différé sans attente systématique ; cut résident complet pendant streaming.
- GraphicsRayTracing.cpp, GpuRayScene.*, GraphicsResidentTiles.cpp : coexistence objets ordinaires/forêt, masks, baux et IDs stables, mises à jour incrémentales. Aucun plafond de slots silencieux.
- common.hlsli, scene.hlsl, compute.hlsl et consommateurs ray : ABI forestière nouvelle séparée du natif ; attributs exacts, alpha, depth, occlusion et matériaux. Pas de résurrection de Mg2MeshBit historique.
- AppSession.cpp, Graphics.h/.cpp, OrbitTool.cpp/.h : raccorder beta/sun/night, seuil erreur 1,1/2 pixels internes réellement utilisé et télémétrie ; pas de mode expérimental.
- CMakeLists.txt : ajouter modules/shaders, versionner/stager cache et ABI. Pas de Vulkan SDK.

Livraison C2 : beta sun affiche territoire réel et forêt via CLOD/CLAS/BLAS/PTLAS réellement utilisés, sans forêt alternative, cut valide sans trous de résidence. Tool : population, partitions/instances actives, groupes demandés/résidents, CLAS, BLAS partagés/discrets/merged, PTLAS écritures/slots, mémoire, erreurs/overflow, CPU/GPU. Distinguer géométrie unique des références d'instances. Pas de campagne de benches. Si impossibilité API/mémoire démontrée, documenter contrat et erreur précise ; ne pas annoncer succès. Aucun raccord interactions propres à la nouvelle forêt dans C2.

## Commit 3 — Restaurer tous les raccords sensoriels et interactifs
| Fichiers Legacy | Intervention |
|---|---|
| OrganicForest.cpp/.h, Assets.h, BotanicalBake.h | Recettes, CanopyAssembly, parents, enveloppes, BuildClimbWoodSections et contacts dérivés de la géométrie canonique. Réviser cache quand recette change. |
| WorldRegistry.*, TerritorialCatalog.h, TerrainExpansion.h, TerrBench.h | Identité persistante indépendante du slot PTLAS, modèle/transform/hauteur, état de mutation ; données interaction du voisinage, pas de double population. |
| TreeClimbing.h, AppSession.cpp, input/haptique | FindCanopyPlant sur vraies recettes et contacts ; préserver cinématique Legacy, grip alterné, suspension une main, relâchement, reprise en chute, free-look. Branche visible = branche saisissable, finesse via cut légal. |
| TerrBench.h, Fireflies.h, ForestFogField.h, WeatherField.h, WeatherParticles.h, WeatherAudio.h | Proximité/couvert/contacts nouvelle population. Lucioles nocturnes, insectes, frustum, audio, rosée, brouillard, pluie/neige et comportement Legacy. ForestFireflies.h Vulkan référence spatiale seulement. |
| TerrFernCover.h, Understory.h, UnderstoryGeometry.inl, ExpansionFlora.h, ForestFloor.h | Fougères, fruitiers, sous-bois, sol à partir de recettes préservées ; pas de pages collectives artificielles. Si CLOD nécessaire, vrai DAG de géométrie. |
| GraphicsCut.cpp, shaders cut/impact, WorldRegistry, module Forest, AppSession.cpp | Raccorder BASALT à vrai arbre/triangles, invalider et publier état GPU muté ; pièces détachées vraies géométries dynamiques natives admissibles. Pas de découpage CPU ni duplication original. Les sections Vulkan ne prouvent pas équivalence à coupe libre Legacy. |
| OrbitTool.*, Graphics.*, ForestAltitudeCurve.h, TerrBench.h | Réactiver réglages artistiques conservés, densité, taille feuilles, variations, altitude, teintes ; pas de restauration des substitutions retirées. |
| GraphicsRender.cpp, GraphicsRayTracing.cpp, GraphicsPrepare.cpp, common.hlsli, scene.hlsl, passes lumière/reflets/ombre | Raccorder alpha, teintes, BarkSpecularScale, éclairage soleil/lune, rosée, brouillard, neige, ombres et reflets. Aucun changement gamma/lumière pour masquer différence. |
| CMakeLists.txt, caches/session | Raccords définitifs, versionner uniquement caches concernés ; beta/sun/night même moteur. |

WeatherField/Particles/Audio, UnderstoryGeometry et ForestAltitudeCurve confirmés dans inventaire, contrats complets à vérifier avant intervention. C3 ne réécrit pas le gameplay.

## Exécution et limites
Un commit par chantier. Préparer conjointement les gros fichiers (AppSession, GraphicsRender, GraphicsInternal, OrganicForest et shaders communs). Recherche locale des symboles/includes restants y compris scripts/tests avant suppression ; compilation normale, cohérence ABI et ressources. Aucun benchmark historique, aucun test artificiel intrusif. Aucun force push. Le dépôt du plan n'autorise pas à exécuter les trois commits sans mandat correspondant.
Décisions : retrait routage MG2 partagé avec retour natif des objets non forestiers, botanique Legacy canonique, administration résidence du donneur conservée sans sélection CPU, séparation technique et interactions. Les points sparse CLAS, identité cluster DX12 et pipeline visible/ray restent non certifiés. L'audit des fichiers cités est réel mais la fermeture exhaustive des dépendances et la compilation ne sont pas attestées. Ne pas confondre ce plan statiquement prévalidé avec validation GPU ou preuve de performance.
