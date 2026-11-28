# OASIS — Reprise MG2 après nice run

**Chantier actif : RESTORE — retour moteur à `2f62b442ad9fa21e57cd445dd0f28f6b65a64e5c`, qualification Windows à faire.** LOD22 et LOD24 sont retirés du moteur, non qualifiés ; ne pas les réintégrer en bloc. Historique intact. [Ancien plan LOD24 et résultats](PLAN_LOD24_ARCHIVE_20261128.md). [Baseline LOD23](diagnostics/sessions/20261128-030110-138-lod-15220/OASIS.log).

## Diagnostic

LOD22 a couplé fabrication des agrégats, caméra, admission, registre, simulation, sélection raster/RTX et révisions. LOD24 a empilé préchargement exhaustif, résidence, changement de fences et présentation XR sur cette base instable. Les coupes canoniques ont créé des accélérations sans garantir la coupe opérationnelle. Le run 14h34 a signalé prêt puis DEVICE_HUNG avec environ 10,13 Gio locaux / budget 14,93 Gio : la saturation VRAM n'est pas une explication suffisante. Une rétroaction publication → invalidation → sélection est à vérifier, pas une cause de hang prouvée. [Journal](diagnostics/sessions/20261128-143428-184-lod-30600/OASIS.log).

## Ordre de reprise

| Ordre | Statut | Mandat |
|---|---|---|
| RESTORE | Restauré, à qualifier | Blobs src et shaders identiques à nice run. Préserver patches, backlogs, diagnostics. Exécuter pull_compile_run.bat lod avec les paramètres baseline. |
| PATRIMOINE | À faire | Séparer fabrication statique, composition, simplification et cache du producteur de rendu. Hiérarchies plante/colonie/couverture, arbre/groupe/massif, mobilier/pièce/étage/façade/lettre. Aucun choix de fabrication statique dicté par la caméra. Inventorier les recettes LOD22 sans reprendre son admission. |
| RESIDENCE | À faire | Étudier directement les implémentations NVIDIA ci-dessous avant de toucher aux CLAS/BLAS/PTLAS. Identités stables par source/révision, pages et CLAS persistants, BLAS partageables/cache par coupe compatible ; propriétaires et fences explicites. Une coupe sélectionnée n'est pas une mutation source. Conserver les ressources valides hors pression réelle ; ne jamais évincer une ressource encore référencée. |
| STREAM | À faire | Demandes dédupliquées, lecture anticipée, lots GPU courts mesurés, publication de générations cohérentes sans attendre sur le thread rendu. Simulation physique indépendante de la disponibilité du rendu ; conserver la représentation valide jusqu'à l'admission atomique de la suivante. |
| LOADING | À faire | Couche de composition OpenXR indépendante du monde ; boucle événements et xrWaitFrame/BeginFrame/EndFrame conforme, sans attente lourde sur le thread XR. Basculer vers la première génération réellement admise sans réinitialisation ni nouveau préchauffage massif. |
| SCALE | À faire | Exploiter progressivement colonies, massifs, pièces, étages et silhouettes dans le sélecteur. Réduire les entités parcourues, pas uniquement les triangles. Bâtiment et sol conservés ; erreur MG2 2 px autorisée, à appliquer séparément après qualification baseline. |

## Référentiel obligatoire avant RESIDENCE

- [NVIDIA RTXMG](https://github.com/NVIDIA-RTX/RTXMG) : lire le code de sélection des clusters, sharing/caching/merging des BLAS et gestion des accélérations ; transposer les invariants, pas les API aveuglément.
- [NVIDIA vk_lod_clusters](https://github.com/nvpro-samples/vk_lod_clusters) : étudier préparation des groupes, streaming, demandes, pools de CLAS, traversal et maintien de représentations résidentes.
- [DX clusters et PTLAS](https://github.com/NVIDIA-RTX/Whitepapers/tree/main/dx_clusters_and_ptlas) : durée de vie et mise à jour partielle.
- [DX12 Residency](https://learn.microsoft.com/en-us/windows/win32/direct3d12/residency), [Nsight Aftermath](https://developer.nvidia.com/nsight-aftermath), [OpenXR](https://registry.khronos.org/OpenXR/specs/1.1/html/xrspec.html).

## Instrumentation préalable

[NSIGHT.md](NSIGHT.md) : capturer nice run avec le lanceur `nsight.bat` (one-click) et conserver le benchmark normal. Vérifier les pistes DX12/OpenXR/WDDM et préparer Aftermath avant de reprendre MG2. Intégration du lanceur effectuée, qualification Windows et étude des traces à faire.

## Invariants et qualification

Production du patrimoine ≠ sélection ≠ résidence ≠ publication. La simulation ne dépend pas de l'admission d'un BLAS. Ne pas fabriquer toutes les coupes possibles ; précharger des sources et accélérations réutilisables. Pas de quota arbitraire de patrimoine, ni réserve fixe pour d'autres applications ; exploiter 16 Gio VRAM et 64 Gio DDR4, mesurer la pression réelle et les transferts. La taille temporelle des lots n'est pas un plafond de patrimoine. Ne pas supprimer les effets ni dégrader la densité pour masquer une régression structurelle.

Comparer au même trajet et aux mêmes paramètres baseline : FPS/frame times et pics, GPU/CPU, demandes et changements de coupe, construction/réutilisation CLAS/BLAS, updates PTLAS, résidence, queues/fences ; aller-retour et arrêt. Identifier DRED/Aftermath en cas de device removed ; ne pas inventer la commande fautive. Aucun nouveau chantier tant que RESTORE n'a pas retrouvé le comportement de référence. Un seul commit sur main par intervention, sans réécriture de l'historique.
