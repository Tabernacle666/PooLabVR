# OASIS — MANIFOLD v1.0

**Statut : contrat architectural permanent adopté pour la reprise R0 ; conformité moteur à établir par mesure.** Référence moteur : `dcc5e79440b0428a335252b6c782a24531a3b228`, testée par le feedback `2f62b442ad9fa21e57cd445dd0f28f6b65a64e5c` (« nice run »). HEAD observé : `d30bbd315ff64d8da7bee0c13efd78583af82963`. Ce document définit la direction et les critères de décision, pas une affirmation de conformité du code actuel.

## 0. Mandat

L'expérience ingame est l'invariant produit. Toute implémentation est révisable. L'alpha vise 72 images applicatives réellement livrées par seconde sur Quest 3S / RTX 5060 Ti 16 Go, en promenade, en rotation libre et en intérieur, sans sablier, verrou à 36 Hz ni disparition arbitraire du patrimoine. La cible ultérieure dépend de la cadence effective du casque et de la capacité matérielle : 72 Hz = 13,89 ms ; 90 Hz = 11,11 ms ; 120 Hz = 8,33 ms ; 144 Hz = 6,94 ms. Ces périodes ne sont pas des budgets GPU entièrement disponibles pour l'application : mesurer la marge runtime/compositeur. Aucun chiffre de performance ne constitue une promesse avant validation réelle.

## 1. Carte conceptuelle immuable

```mermaid
flowchart TD
  A[Assets source et recettes versionnées] --> B[Bake hors frame : attributs, clusters, groupes, erreur et hiérarchie]
  B --> C[Catalogue permanent et cache disque/RAM]
  W[Monde, instances, transformations, mutations] --> S[Sélection GPU : coupe désirée par vue et usage]
  C --> S
  S --> R[Demandes dédupliquées et priorisées]
  R --> Q[Admission selon délai, mémoire et coût]
  C --> Q
  Q --> U[Upload et résidence des pages]
  U --> CL[CLAS persistants par géométrie compatible]
  CL --> BL[BLAS : partage, cache ou reconstruction ciblée]
  BL --> TL[TLAS : instances et références valides]
  U --> P[Publication cohérente des représentations]
  TL --> P
  P --> G[Raster et ray tracing : dernière couverture valide]
  H[Pose HMD et échéance OpenXR] --> G
  G --> X[Soumission stéréo OpenXR]
  P --> F[Retrait après toutes les fences consommatrices]
  S -. demande non satisfaite : conserver une coupe résidente valide .-> G
  G -. visibilité et coûts mesurés .-> S
```

Le dessin exprime des dépendances, pas un ordre sériel imposé à toutes les commandes GPU. Les générations peuvent se chevaucher, les routes raster et DXR peuvent différer si leur couverture et leurs dépendances sont valides. La publication signifie un snapshot cohérent pour le consommateur, pas une attente globale de tous les objets de la scène.

### Les quatre patrimoines ne sont pas interchangeables

| Couche | Identité | Durée de vie | Travail légitime |
|---|---|---|---|
| Source et bake | hash de contenu, configuration de bake, version du format | tant que la source ne change pas | fabrication des hiérarchies et représentations |
| Monde et instances | ID stable, transform, état, matériau et routes | durée de l'entité | placement et mutation locale |
| Résidence physique | page, allocation et génération | selon admission/éviction, fences | upload, construction des CLAS si nécessaire |
| Couverture publiée | coupe valide, handles BLAS, tables raster/DXR et TLAS | jusqu'à remplacement et fin des lecteurs | sélection, publication, rendu |

Une pièce sortant de la résidence ne détruit pas son asset source. Une instance qui bouge ne change pas nécessairement ses clusters. Une coupe qui change peut nécessiter un BLAS différent, sans rebâtir les CLAS inchangés. Une modification d'adresse BLAS, de transformation ou de population peut demander une mise à jour TLAS conforme à l'API, sans reconstruire tout le patrimoine.

## 2. Contrats et cycle de vie

- Bake : conserver attributs, frontières matérielles, normales, UV, silhouettes, ouvertures et état destructible/animé. Clusters spatialement compacts, groupes avec erreur cumulative, hiérarchie parcourable sans exhaustivité. Le nombre de clusters, la profondeur, les niveaux de simplification et la taille des pages découlent de mesures et des limites du backend ; aucun seuil NVIDIA de démonstration n'est automatiquement une consigne OASIS.
- Identité : séparer clé source, clé instance, clé coupe/variant et clé allocation. Pour la réutilisation CLAS/BLAS inclure les propriétés qui affectent la construction : géométrie, flags, compatibilité OMM et matériaux si pertinents, version/backend et références valides. Les adresses GPU ne sont pas des identités permanentes.
- Sélection : erreur projetée compatible avec les deux yeux ; la visibilité raster ne prouve pas l'inutilité d'un objet pour les rayons secondaires. Séparer sélection souhaitée et couverture disponible. Ne pas sélectionner un groupe partiellement résident si la coupe devient trouée. Tester la contribution globale avant d'ouvrir tous les descendants d'un agrégat.
- Admission : un travail par clé ; fusion des demandes, suppression des requêtes périmées, coût estimé, ancienneté, imminence et utilité visuelle ; limite de travail en vol dérivée des délais et de la capacité réelle, jamais du désir de cacher une régression. La pression mémoire doit être observable et la RAM exploitée comme cache ; ne pas supposer que la pagination WDDM est gratuite ou qu'elle garantit le délai VR.
- Construction : construire le CLAS pour une géométrie nouvellement nécessaire ou modifiée. Réutiliser les BLAS compatibles ; distinguer partage entre instances, cache entre frames et fusion de géométries quand adaptée. TLAS référence seulement des BLAS disponibles et correctement synchronisés. Refit/update seulement si les contraintes de l'API et la qualité BVH le permettent ; mesurer le rebuild lorsqu'il est préférable.
- Publication : l'ancien snapshot valide reste utilisable tant que le nouveau ne l'est pas. Les groupes racines ou coupes parentes résidentes garantissent la couverture pendant le raffinement. Pas de double couverture involontaire. Les snapshots ne sont pas mutés en cours de lecture ; les tables et buffers restent en vie jusqu'aux fences des files consommatrices.
- Retrait : éligible != libérable. Vérifier toutes les références en vol, les fences et les dépendances CLAS/BLAS/TLAS. Un retour dans la zone peut annuler une éviction non exécutée. La suppression physique invalide les caches d'adresses concernés.
- XR : respecter xrWaitFrame → xrBeginFrame → xrEndFrame, l'état de session et la pose prédite. Ne pas mettre la fabrication, le readback de sélection, l'admission de toutes les pièces ou une attente globale de fence sur le chemin critique. Le chargement initial doit lui-même maintenir une boucle XR valide quand la session est en cours ; un écran de chargement ne répare pas une queue GPU saturée.

Machine d'état indicative : source connue → bake disponible → demandée → upload/CLAS en cours → prête → référencée par une couverture publiée → inactive mais cachée → retrait éligible → libérée après fences. Une demande annulée ne libère pas des ressources encore en vol. Une génération obsolète ne remplace jamais une plus récente sans contrôle d'identité/version. Un changement de pose ne rebake pas le monde.

## 3. Ordonnancement : deux horizons et trois files

**Horizon de livraison (frame N)** : pose, simulation nécessaire, snapshot utilisable, construction/actualisation AS requise pour cette frame, raster/DXR et soumission. Les dépendances indispensables ne doivent pas être cachées dans des attentes host ou des barrières globales. **Horizon d'amélioration (N+k)** : préparation CPU, décompression, requêtes, uploads, CLAS, nouvelles coupes, publication future. La séparation est logique, non une présomption de parallélisme matériel illimité.

COPY : transferts et staging ; COMPUTE : sélection, compaction, construction si backend/file le permettent ; DIRECT : dépendances graphiques, AS si nécessaires selon API, dessin et livraison. Les queues partagent des ressources matérielles : compute asynchrone n'est pas gratuit. Mesurer durée et âge des travaux en vol, attentes entre files, contention et marge de livraison. Ne pas adopter de priorité realtime pour contourner un défaut de planification. Ne pas attendre une génération simplement parce qu'elle a été demandée. Le flux de requêtes peut être coalescé ou différé, non le rythme de livraison XR.

## 4. Contrat de fabrication des assets

| Domaine | Patrimoine | Unité collective candidate | Pièges à mesurer |
|---|---|---|---|
| Immeuble | composants et recettes de pièces réutilisables | pièce, façade, étage, aile, lettre suivant structure | agrégat sans réelle réduction, vitrage, ouvertures, double couverture, état des portes et destruction |
| Arbres | espèces/variantes, tronc et houppier, attributs alpha | groupe forestier / cellule | coût de traversal par instance, alpha, couverture et ombres |
| Végétation basse | prototypes et distribution persistante | colonie, couverture / cellule | grand nombre d'instances, absence de représentation utile aux distances intermédiaires |
| Sol | tuiles, bords et matériaux | patches multirésolution | couture, collision, silhouette, charge des tuiles hors champ |
| Gameplay | identité et état propres | représentation graphique distincte de la physique | collision, interaction, destruction, lumières, reflets |

Chaque asset doit fournir une source identifiable, son échelle et ses attributs, une politique d'instanciation, son état de mutation et une voie de simplification validable. Une représentation collective doit réduire réellement le coût mesuré tout en restant fidèle ; concaténer les mêmes triangles ou remplacer un volume creux par une boîte opaque n'est pas une simplification valide. Le détail physique et logique ne disparaît pas parce que le rendu sélectionne une coupe plus simple.

## 5. Reprise R0 — statut : à intégrer après autorisation

1. Vérifier HEAD de main, sans force-push, sans branche. Référence `dcc5e794` : manifeste du run `2f62b442` indique revision et checkout_revision identiques, dirty=0 et exit_code=0. `ce273533` est la précédente restauration testée par `2895dab6` ; vérifier l'équivalence des sources utiles par blobs, pas par message.
2. Construire un diff sélectif du moteur à partir de la référence. Ne pas restaurer aveuglément tout `src/app` ou tout `shaders` sans analyser les modifications indépendantes. Isoler les hunks LOD-25 et les dépendances de structs CPU/HLSL, UAV, graph et registre ; restaurer les fichiers moteur exclusivement expérimentaux à la référence, retirer les ajouts exclusivement expérimentaux. Les rapports restent en historique.
3. Conserver patches, assets et ateliers indépendants (dont PATCH-012), todo_engine/design, diagnostics, outils et scripts verbose/NVML/Aftermath. Vérifier les dépendances de ces derniers aux champs moteurs et aux marqueurs LOD ; réadapter uniquement les marqueurs/collecteurs nécessaires. Préserver V03 (`247aad0e`) et les contrôles compatibles, sans transporter les modifications architecturales du commit mixte `4c159b92`. Vérifier compilation et appels croisés. Les commits de feedback ne doivent pas être traités comme du code.
4. Reporter le protocole LOD sans extent (`a0bd9696`), puis la marche continue de `4c159b92` par hunks ou réimplémentation minimale. Une scène de campus initial, départ au sol choisi une fois, vitesse 5 km/h, 30 s maximum, trois fenêtres de 10 s, pas de saut, pas de masque de scène dans la référence, pas d'extension, pas de chantier architecture activé. Conserver trajectoire, projection et paramètres enregistrés, ne pas changer la qualité pour obtenir une meilleure mesure. Mesurer les catégories sans faire cinq scènes différentes passer pour des coûts additifs.
5. Vérifier diff final par famille, tests statiques et build disponibles ; ne pas prétendre avoir compilé Windows/HMD si non réalisé. Publier un seul commit cohérent sur main, parent = HEAD inspecté, fast-forward, si explicitement autorisé. Ne pas commencer R1 avant le résultat du nouveau LOD.

Repères : `4dce3109` introduit l'architecture LOD-25, `74904b56` corrige une durée de vie UAV/PassGraph sans prouver la cause racine du GPU fault, `4c159b92` mêle patrimoine architectural et benchmark. `7db13689` ne touche que les fichiers PATCH-012. `247aad0e` touche BuildingCampus/Session, SolarPassage, VrInputMapping, InputMapping et XR : ne pas perdre V03 par restauration de dossier.

## 6. Mesures qui décident de R1

Mesure normale : `pull_compile_run.bat lod` puis si utile `run.bat lod verbose` sur le même exécutable identifié. Vérifier les paramètres et l'identité de l'exécutable. La télémétrie doit être opt-in, buffers bornés/agrégés et vidange hors chemin critique ; mesurer l'effet de verbose. Capturer à froid puis répéter à chaud et parcourir la forêt à la main en tournant la tête. Ne pas confondre un benchmark achevé avec une cadence stable. Pas de diagnostic extent durant R0.

| Observation | Mesures discriminantes | Direction si confirmée |
|---|---|---|
| Frame lente sans nouveaux CLAS/BLAS | Depth, Opaque, graph, culling, candidats/soumis, dispatch, ray time | traversal et couverture/rendu, pas chantier de cache au hasard |
| Beaucoup de requêtes identiques | uniques, dédupliquées, périmées, âge de queue, cache hits | identité, coalescence, réutilisation |
| CLAS stable mais BLAS churn | nouveaux, réutilisés, coupes uniques, temps build, instances par BLAS | partage/cache/coupe |
| TLAS ou ray dominant | build/update ms, changements de refs et transforms, instances, ray cost | population DXR et stratégie BVH |
| Résidence saturée et latence | VRAM budget/usage, RAM, bytes/s, evictions, page faults, fences | admission, temporalité, allocation |
| GPU peu occupé mais XR manque les délais | XR wait/begin/end, CPU spans, queues idle et waits, compositor | chemin critique CPU/XR |
| Différence forte raster/ray | couverture et coût par domaine et route | politique spécifique à la route |

Rapport : p50/p95/p99 et pire incident avec contexte ; proportion d'images applicatives à temps, frames manquées, cadence runtime, reprojection si observable ; CPU, GPU span et overlap, attentes, latence et âge de publication. Pour chaque fenêtre, nombre de candidats, noeuds visités, groupes/coupes uniques, instances, meshlets soumis, CLAS/BLAS construits/réutilisés, TLAS build/update, uploads, résidence, budgets et profondeur/âge des files. Les masques diagnostiques peuvent aider ensuite, mais les coûts partagés ne sont pas additifs. Attribuer les coûts à sol/immeuble/arbres/végétation lorsque les compteurs le permettent ; signaler les mesures manquantes au lieu d'inventer des pourcentages.

## 7. Discipline des agents

Un chantier = une cause mesurée, une hypothèse réfutable, des étapes de chaîne identifiées, un delta contrôlé, un critère de réussite. Les modifications de protocole, qualité, gameplay et moteur sont isolées. Aucun objectif arbitraire de nombre de triangles ou d'occupation mémoire. Les contraintes de capacité et de durée nécessaires à la stabilité sont justifiées, non interdites par principe. Aucune conservation d'un défaut au nom de l'invariant. Aucun contournement supprimant un élément visuel pour afficher 72 Hz. Documenter le propriétaire d'une ressource, son dernier lecteur et ses fences avant de changer sa durée de vie. Lire les sources de référence spécifiques avant d'implémenter un mécanisme complexe. Les rapports distinguent fait mesuré, hypothèse, choix architectural et validation non effectuée. Ne pas diviser artificiellement un correctif cohérent en microcommits.

Le document permanent est séparé du plan de chantier actif. Modifier MANIFOLD seulement si une preuve ou une exigence produit impose de changer le contrat ; les notes de chantier identifient le contrat concerné, l'écart constaté, le correctif et le résultat. Un nouvel agent reprend le dernier état du dépôt plutôt que de réinventer l'architecture à partir des fragments d'une conversation.

## 8. Références primaires

- NVIDIA RTXMG (DX12/NVAPI et Vulkan) : https://github.com/NVIDIA-RTX/RTXMG ; documentation ClusterLOD : https://github.com/NVIDIA-RTX/RTXMG/blob/main/docs/ClusterLOD.md — bake, coupe GPU, streaming, BLAS sharing/caching/merging, budgets, profilage. Le sample RTXMG est RT-only pour ce chemin ; ne pas lui attribuer une implémentation raster.
- NVIDIA vk_lod_clusters : https://github.com/nvpro-samples/vk_lod_clusters — traversal, streaming RAM→VRAM, raster et ray tracing ; BLAS caching : https://github.com/nvpro-samples/vk_lod_clusters/blob/main/docs/blas_caching.md. Les extensions Vulkan ne prouvent pas la disponibilité d'une opération DX12/NVAPI.
- NVIDIA nv_cluster_lod_builder : https://github.com/nvpro-samples/nv_cluster_lod_builder — simplification de groupes et hiérarchie.
- Microsoft D3D12 Residency : https://learn.microsoft.com/en-us/windows/win32/direct3d12/residency ; synchronisation multi-engine : https://learn.microsoft.com/en-us/windows/win32/direct3d12/user-mode-heap-synchronization.
- Khronos OpenXR frame submission : https://github.com/KhronosGroup/OpenXR-Guide/blob/main/chapters/frame_submission.md.
- Dépôt OASIS : https://github.com/Tabernacle666/PooLabVR ; sources de référence `src/core/GraphicsMg2Forest.cpp`, `src/app/AppSession.cpp` à `dcc5e794` ; `PLAN_LOD25.md` à `d30bbd31` pour les résultats antérieurs, non comme preuve de conformité.

## Reprise

Lire PLAN_R0.md pour le statut de restauration et de qualification. Ne modifier aucune politique MG2 avant la mesure de référence.
