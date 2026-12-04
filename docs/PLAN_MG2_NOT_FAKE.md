# MG2 NOT FAKE — Mandat d'intégration

PooLabVR / main. Base technique auditée : `08c96158e017ff0fe5ce52e233f26edaa5b45ade`. Ce document remplace intégralement le mandat précédent.

**Invariant OASIS : l'expérience audiovisuelle immersive et interactive du joueur.** Cible : RTX 5060 Ti 16 Go, Quest 3S, 72 Hz natifs (13,89 ms). DX12, NVIDIA RTX Mega Geometry, MG2 et LEAN sont au service de cet invariant.

**Résultat recherché :** une hiérarchie MG2 capable de sélectionner de véritables représentations apparentées d'un même territoire, collectives ou instanciées, selon leur erreur admissible. La géométrie, les transformations, les matériaux et les identités appartiennent à un catalogue partagé ; la coupe sélectionnée appartient au rendu.

Deux commits de code : R03/R04/R05, puis R02/R01. Le premier est réceptionné avant le second. Aucun chantier LEAN supplémentaire n'est planifié avant les essais.

## Contrat technique commun

Conserver le pipeline DX12/NVAPI déjà intégré, les versions épinglées dans CMake, `clodDefaultConfigRT`, `clodBuild`, les DAG locaux, les clusters 128/128, les mécanismes de résidence des sources, OMM, le partage et la réutilisation CLAS/BLAS ainsi que TLAS/PTLAS. Ne pas remplacer ni réévaluer ces fondations.

NVIDIA fournit le contrat de Cluster LOD et des structures d'accélération ; la relation entre une représentation collective et ses descendants instanciés est une extension du catalogue OASIS. Elle ne suppose pas de CLAS récursifs contenant des instances transformées. Les DAG locaux restent attachés à leurs meshes.

Une décision de famille et le raffinement des clusters locaux forment une seule chaîne de sélection GPU. Le CPU conserve ses responsabilités existantes de préparation initiale, de décodage final des coupes compactées, de construction/publication et de résidence. Aucun nouveau aller-retour CPU intermédiaire.

## COMMIT 1 — R03 + R04 + R05 : structure fonctionnelle

Utiliser deux sources déjà disponibles, OMM et forêt native ou équivalent, sur le territoire de revue existant. Leur qualité relative n'est pas le sujet de ce commit. Préserver les huit sources de TERRITORY-03B pour le commit 2.

### R03 — Familles et sélection GPU

1. Transformer `Mg2Territory` en catalogue adressable sur GPU : nœuds, relations parent/enfants, spans de descendants, références aux meshes et matériaux, transformations et identités persistantes. Une famille peut sélectionner un mesh collectif ou des instances de plusieurs meshes partagés. Ne pas dupliquer les DAG par arbre.
2. Enchaîner sur la file MG2 existante : sélection des familles, émission/compaction des routes actives, préparation des instances, sélection des clusters, déduplication exacte et compaction finale. Plusieurs dispatches sont permis ; les dépendances GPU sont explicites.
3. Étendre le contrat de `Mg2Pages::Select` : le nombre et l'identité des routes territoriales ne sont plus connus du CPU avant la sélection des clusters. Le résultat compacté fournit le nombre réel de routes et les références permettant de retrouver leurs sources, transformations, matériaux et clés ; le décodeur final exploite le catalogue immutable sans refaire la sélection ou l'expansion. Conserver les ordinals stables des variantes et la déduplication existante.
4. Dimensionner les buffers à partir de capacités vérifiées du catalogue et des routes actives, avec compteurs GPU et dispatch indirect ou dispatch borné par le compteur actif. Respecter les limites d'adressage, de scratch et de hash ; aucun dépassement ni coupe tronquée. Une génération invalide ne remplace pas la précédente.
5. Réutiliser la projection, la stéréo et l'anticipation de MG2. Employer les erreurs provisoires des deux sources pour la sélection réelle. Préserver la politique hors champ : appliquer `demandScale` au budget total avant de soustraire l'erreur familiale, puis transmettre le budget résiduel au DAG local sans appliquer deux fois le facteur. La mesure définitive relève de R02.

Supprimer le détour de TERRITORY-03B : `DispatchForestTerritory` → attente/readback → `CollectForestTerritory` → réupload → sélection des clusters. Ne pas déplacer ce détour dans un autre worker. Le readback compact final existant est légitime.

### R04 — Registre, résidence et réutilisation

- Conserver un catalogue résident compact des familles et arbres, indépendant de la caméra. Distinguer identité logique, identifiant de source, route active et slot GPU.
- Réutiliser `registrySlots`, `registryDirty`, les mises à jour de tuiles et les transferts partiels existants. Supprimer la branche `forestTerritory || !registryUploadValid` qui force actuellement le transfert complet. Les changements de caméra ne modifient pas le catalogue ; ils produisent une coupe et les deltas de routes/résidence correspondants.
- Ne pas matérialiser une population complète par représentation. Les descendants partagent leurs sources ; seules les routes actives nécessaires sont émises. Une sélection sur le catalogue GPU résident est légitime.
- Réutiliser les sources, CLAS, BLAS, allocations et générations compatibles. Une coupe inchangée ne déclenche ni reconstruction ni republication ; un changement de routes seul ne reconstruit pas la géométrie inchangée. Les mises à jour d'instances TLAS/PTLAS nécessaires restent légitimes.
- Conserver les limites de résidence, les fences, les mécanismes de retrait et les propriétaires des ressources en vol. Initialisation, changement réel des sources et croissance de capacité ne sont pas des retransferts intégraux récurrents.

### R05 — Une génération, tous les consommateurs

- Étendre `ForestGeneration` et sa préparation pour porter les instances de rendu dérivées et leur résolution stable, en plus des routes et géométries. Les consommateurs utilisent la même génération logique. Une représentation initiale valide reste disponible jusqu'à la première publication.
- Raccorder les instances dérivées aux parcours raster, ombres, réflexions et DXR existants. Le résolveur `residentSlot` dans `GraphicsRayTracing.cpp` dépend actuellement de `FindResidentOwner` dans le catalogue des tuiles : fournir la résolution équivalente des instances dérivées et les leases/slots correspondants, y compris la désactivation des anciennes routes et la comparaison avec la génération effectivement détenue par chaque frame. Ne pas traiter une route dérivée comme un objet canonique absent.
- Préserver les transformations, matériaux, flags, OMM et associations entre mesh source et variante. Les changements de famille doivent alimenter l'invalidation existante des ombres (y compris ancienne et nouvelle emprise) et les deltas TLAS/PTLAS.
- Publier le parent ou tous les descendants requis, jamais les deux. Conserver la dernière génération valide jusqu'à disponibilité de la suivante ; pas d'attente bloquante ajoutée à la boucle VR. Les différentes files et frames en vol retiennent leurs ressources jusqu'aux fences correspondantes.
- Supprimer l'appel territorial à `WorldRegistry::ApplyBatch` dans `PrepareForestPages`, le couplage `RenderContributions::territoryWorld` et l'injection initiale des proxies dans le monde canonique. Ne pas créer un second monde : les instances dérivées sont des données de rendu, possédées par la génération MG2. Préserver les objets canoniques et les fonctions interactives.
- Supprimer les structures, buffers, copies et raccordements devenus inutiles. Préserver BETA normal et les diagnostics MG2 existants.

### Carte d'intervention du commit 1

| Fichier | Points d'intervention |
|---|---|
| `src/core/Mg2Territory.h` | Catalogue GPU ; remplacer `Routes()` et les mutations de monde dans `Mg2TerritoryPublication` par les données de coupe. |
| `src/core/Mg2Pages.h/.cpp` | ABI et contrat `Select()` ; décodage des routes compactées ; conserver `Bake()`, `RegistryMesh()`, DAG et sources. |
| `shaders/mg2_select.hlsl` | `Mg2SelectTerritory`, émission de routes, `Mg2PrepareMain`, `Mg2SelectMain`, `Mg2SelectCompact` ; compteurs, budgets, capacités. |
| `src/core/GraphicsMg2Forest.cpp` | `ConfigureForest`, `ResetForest`, `PrepareForestPages`, `DispatchForestTerritory`, `CollectForestTerritory`, `DispatchForestSelection`, `PackForestCut`, publication/réutilisation, `InvalidateForestShadows`. |
| `src/core/GraphicsInternal.h` | ABI, ressources et signatures ; `ForestSelectionWork`, `ForestPreparedGeneration`, `ForestGeneration`. |
| `src/core/GraphicsRender.cpp` | Ordre de publication et consommation des instances ; raccordement aux passes et aux AS existantes. |
| `src/core/GraphicsResidentTiles.cpp` | Raccorder les instances dérivées aux batches existants sans dupliquer le renderer. |
| `src/core/GraphicsRayTracing.cpp` | `residentSlot`, leases, deltas d'instances, associations route/BLAS, TLAS/PTLAS. |
| `src/core/GpuSceneCache.h/.cpp` | Interfaces de résolution si nécessaires ; conserver le streaming canonique. |
| `src/core/RenderContributions.h` et ses appelants | Retirer `territoryWorld`. |
| `src/app/TerrBench.h` | `InstallMg2Territory` : préparer les données des deux sources et retirer `world.CreateBatch` des proxies. |
| `CMakeLists.txt` | Points d'entrée HLSL ajoutés/modifiés, si nécessaire. |

Adapter les raccordements C++/HLSL effectivement concernés, notamment l'adressage des instances dans les passes, sans imposer de refonte de `WorldRegistry` ou des shaders non concernés.

**Livrable :** `run.bat beta sun mg2` avec deux représentations apparentées réellement sélectionnées par MG2, une structure incrémentale stable, visuellement cohérente et intégrée aux parcours existants. Aucun critère de beauté ou de raffinement des huit sources à ce stade.

## COMMIT 2 — R02 puis R01 : huit représentations dans la structure validée

### R02 — Préparation des erreurs des sources

Le baker NVIDIA/meshoptimizer et ses erreurs locales sont déjà intégrés dans `Mg2Pages::Bake` ; ne pas les remplacer. Les représentations territoriales sont des sources explicitement construites, pas des sorties successives d'un même appel de simplification. Le calcul de leur erreur de raccordement relève donc des méthodes botaniques déjà présentes dans OASIS, et non d'une API NVIDIA prétendument capable de comparer deux meshes arbitraires.

Référence commune : N7, bois le plus détaillé et feuillage original. Erreur familiale de N7 = 0 ; les DAG locaux de N7 conservent leurs erreurs habituelles.

**Feuillage :** généraliser localement `Mg2Canopy::SurfaceError` et `PointCardDistanceSquared` à la comparaison des ensembles de cartes. Réutiliser le principe existant de bornes par patches convexes : pour chaque patch source, choisir le meilleur majorant vers une carte cible (maximum aux coins de ce patch), puis prendre le maximum sur les patches ; effectuer les deux directions et prendre le maximum. Conserver la marge numérique existante. Utiliser la partition spatiale et les correspondances botaniques déjà disponibles pour éviter les comparaisons exhaustives inutiles. Remplacer la RMS de `TerritoryFoliageError`. Préserver les traitements optiques A10 existants, sans les redéfinir.

**Bois :** réutiliser `CookStructuralBark`, les correspondances de placements et `RingSagitta`. Mesurer les sections par leur écart géométrique à N7. Pour une branche supprimée, borner l'écart vers un support effectivement conservé, comme le fait déjà le traitement des brindilles : distance des extrémités au support, augmentée des rayons nécessaires. Lorsque le bois est entièrement omis, mesurer l'écart des surfaces omises vers la géométrie restante (les cartes de couronne), avec le même principe de majorant par patches convexes, en prenant des triangles de bois comme patches. Inclure les surfaces nouvelles dans le sens inverse. Ne pas traiter le seul diamètre de la branche comme borne de déplacement. Employer les correspondances de surfaces disponibles et une marge numérique conservatrice ; ne pas introduire de nouvelle bibliothèque de mesure.

**Assemblage :** prendre le maximum des bornes des composants, incluant les éléments omis. Calculer une fois par source partagée, lors de sa préparation, en mètres. Pour un bloc qui reproduit exactement les proxies par transformations, propager `max_i(s_i * E_i)` (échelles uniformes) ; pour une transformation non uniforme supportée, utiliser sa norme d'amplification maximale. Si la construction collective change la géométrie du proxy, inclure cet écart. Remplacer la RMS des échelles dans `InstallMg2Territory`. Les bornes englobent les sources et descendants concernés.

Conserver la propagation monotone des erreurs et la projection MG2 déjà intégrée. Les erreurs familiales mesurées par rapport à N7 ne sont pas additionnées une seconde fois sur les niveaux traversés. Pour la représentation retenue, réserver son erreur projetée dans le budget MG2 et transmettre le reste aux DAG locaux, avec la politique stéréo/hors champ du commit 1. Pas de seuil en mètres, de métrique runtime supplémentaire ni de politique de sélection parallèle.

### R01 — Catalogue des huit représentations

Réutiliser les sources de TERRITORY-03B ; N0/N1 collectifs, N2–N7 instanciés. Préserver les relations parent/enfants et les partitions spatiales de 250 m / 50 m. Le niveau collectif remplace la population qu'il représente ; les descendants partagent leurs meshes et matériaux.

| Niveau | Couleur diagnostique (sRGB hex) | Source |
|---|---|---|
| N0 | Bleu `#2055FF` | Une carte horizontale par couronne |
| N1 | Jaune `#FFE000` | OMM existant, deux cartes par couronne |
| N2 | Magenta `#ED00B5` | Huit cartes par arbre |
| N3 | Vert `#00C640` | 32 cartes, tronc et racines |
| N4 | Orange `#FF8000` | 128 cartes, bois à sections réduites |
| N5 | Cyan `#00DCE8` | Feuillage original, bois à sections réduites |
| N6 | Rouge `#EE2020` | Forêt originale |
| N7 | Violet `#831FE8` | Feuillage original, bois raffiné |

Une palette commune aux géométries et au Tool, avec contraste franc entre niveaux voisins, dans l'espace colorimétrique attendu par les shaders.

Conserver la distribution sur 100 km², les balises et repères, AUX A (métriques MG2 et seuil demandé/publié), AUX G (compteurs des huit niveaux réellement publiés), les deux seuils 1,1 et 2,0 pixels et `run.bat beta sun mg2`. Les compteurs et couleurs décrivent la coupe publiée, pas les candidats. Le mode de revue ne constitue pas un second renderer.

### Carte d'intervention du commit 2

| Fichier | Points d'intervention |
|---|---|
| `src/core/Mg2Canopy.h` | Généralisation de `SurfaceError` à plusieurs cartes ; réutilisation des bornes et primitives existantes. |
| `src/app/OrganicForest.cpp/.h` | `TerritoryFoliageError`, `BuildTerritoryTreeLevels`, `BuildTerritoryCrownBlock`, `CookStructuralBark`, `RingSagitta` ; sources et erreurs communes. |
| `src/app/TerrBench.h` | `InstallMg2Territory` ; propagation des erreurs transformées, familles et partitions. |
| `src/core/Mg2Territory.h` | Catalogue des huit sources, erreurs et bounds. |
| `src/core/Mg2Pages.h/.cpp`, `shaders/mg2_select.hlsl` | Consommer les données dans le contrat du commit 1 ; conserver le baker et le sélecteur local. |
| `src/core/GpuInstanceVisual.h` | `OASIS_TERRITORY_PALETTE`, palette partagée. |
| `src/app/OrbitTool.cpp`, `shaders/phosphor_orbit.hlsl` | Compteurs publiés et palette AUX A/G existants. |

**Livrable :** les huit représentations préparées et raccordées à MG2, sélectionnées selon l'erreur admissible, sur la structure réceptionnée du commit 1.

## Livraison

Travailler sur `main` en fast-forward, préserver les commits concurrents. Un commit complet par phase, avec autorisation de publication du code. Pas de ticket intermédiaire pour les corrections locales, raccordements ou nettoyages du mandat.

Contrôle technique proportionné : revue du code modifié, conformité aux contrats DX12/NVAPI et compilation normale du moteur et des shaders si disponible. Corriger les défauts constatés dans le périmètre. Aucun portage Vulkan, variation de backend, émulation GPU, banc artificiel, scène synthétique, fouille d'anciens logs, campagne spéculative ou nouvel outil de télémétrie. Indiquer les vérifications réellement réalisées et les limites matérielles ; ne pas simuler une certification NVIDIA ni promettre un frametime non mesuré.

Ne pas ouvrir d'étude de faisabilité supplémentaire ni planifier une dette LEAN. Toute incompatibilité effective avec l'invariant ou les contrats du moteur doit être nommée précisément, avec son fichier et la conséquence, plutôt que contournée par une implémentation factice.

Références techniques : [NVIDIA RTXMG — Cluster LOD](https://github.com/NVIDIA-RTX/RTXMG/blob/main/docs/ClusterLOD.md), [meshoptimizer clusterlod.h épinglé par OASIS](https://github.com/zeux/meshoptimizer/blob/9e1f07b159d3cb777f1c67ed31fc11fd117986f4/demo/clusterlod.h), [NVAPI épinglé par OASIS](https://github.com/NVIDIA/nvapi/tree/51e5aae4bc40c3ccd3fb7d4dfd94256e7bfc496e).

**Fin du mandat : deux commits d'intégration. Fine tuning et LEAN seront décidés selon les premiers résultats.**
