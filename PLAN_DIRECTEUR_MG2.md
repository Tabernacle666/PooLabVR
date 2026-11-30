# OASIS — PLAN DIRECTEUR MG2
Document de travail actif. Révision initiale : 29 novembre 2026.
Source de vérité des décisions MG2, à tenir à jour à chaque intervention. Les plans TERR et LOD antérieurs sont historiques là où ils contredisent ce document. Respecter `le parfait assistant au createur.md`. Main uniquement, un commit cohérent par intervention, aucun reset destructif.

## 1. Objectif produit et invariants
- OASIS commercialisable, VR Quest 3S à 72 Hz (13,889 ms par image), RTX 5060 Ti 16 Go ; qualité visuelle, interaction et destruction persistante. Pas de suppression d'éléments du monde pour atteindre un chiffre.
- Une seule vérité canonique : objets, composants, matériaux, identité, transformations locales, état, propriétaire, révision. Hiérarchie sémantique (vis > ordinateur > bureau > étage > immeuble > quartier > ville) distincte de la hiérarchie GPU. Pas de BLAS imbriqués.
- Une représentation collective remplace réellement ses descendants lorsqu'elle est admissible. Les objets restent canoniques pour le gameplay. Pas de double soumission. Le raster, les ombres et le DXR partagent la population substituée ; leurs passes matérielles et les données d'accélération sont spécifiques.
- Les recettes mutualisées produisent une géométrie unique et des placements ; ne pas confondre agrégation (moins de routes) et simplification MG2 (moins de géométrie). Ne pas recréer cinq ou huit versions arbitraires de chaque objet.
- Conserver le seuil MG2 de 1,1 px pendant D01–D05. Distinguer erreur géométrique et taille projetée ; ne pas imposer des distances fixes. Les simplifications sont contrôlées par l'erreur mesurée, les attributs et la silhouette ; le seuil VR doit tenir compte des deux yeux. Une union exacte ajoute zéro erreur de simplification avant la coupe MG2, pas une promesse de précision absolue en virgule flottante.
- Le périmètre territorial, les tuiles de propriété, la résidence, la visibilité et les partitions d'accélération sont distincts. Les tuiles 10 m ne constituent pas un format universel d'agrégat. Ne jamais soumettre la ville entière. Pas de nouveau diagnostic lourd ; le jeu libre est la référence de fonctionnement.

## 2. Référentiel technique NVIDIA (public, non certification NVIDIA d'OASIS)
- [RTX Mega Geometry SDK DX12/Vulkan](https://github.com/NVIDIA-RTX/RTXMG) : scene graph, table matériaux et TLAS communs ; parcours clusters, baking, streaming et réutilisation BLAS. Étudier la version et le backend compatibles avant intégration ; le SDK natif DXR récent peut exiger un pilote plus récent que celui d'OASIS. Ne pas changer de pilote ou de backend sans chantier explicite.
- [ClusterLOD](https://github.com/NVIDIA-RTX/RTXMG/blob/main/docs/ClusterLOD.md) : structure des données et paramètres de bake, streaming de groupes, partage et cache BLAS. Le DAG de clusters agit sur la géométrie soumise, pas sur la sémantique du monde.
- [vk_lod_clusters](https://github.com/nvpro-samples/vk_lod_clusters) : exemple de coupe continue pour raster ou RT. Transposer les contrats, pas l'API Vulkan dans DX12.
- [Streaming](https://github.com/nvpro-samples/vk_lod_clusters/blob/main/docs/streaming.md) : adresses de groupes, pools, chargement et éviction ; conserver une coupe valide pendant un transfert.
- [Creating Optimal Meshes for Ray Tracing](https://developer.nvidia.com/blog/creating-optimal-meshes-for-ray-tracing/) : fusion et découpage selon proximité, recouvrement des AABB et mobilité ; pas de BLAS par vis ni de BLAS couvrant un quartier entier.
- [RTXMG QuickStart](https://github.com/NVIDIA-RTX/RTXMG/blob/main/docs/QuickStart.md) : compteurs de groupes, clusters, BLAS, pools et VRAM.
- [DX12 clusters / PTLAS](https://github.com/NVIDIA-RTX/Whitepapers/tree/main/dx_clusters_and_ptlas) : étudier support réel du backend et contrats de partition avant D04/D05.
- Les valeurs de référence (128 triangles et 128 sommets par cluster, groupe cible 32) existent dans le log MG2 d'OASIS ; ne pas les confondre avec les meshlets raster natifs de FinishRange. Vérifier les autres réglages sur la version NVIDIA choisie avant de les modifier.

## 3. Pipeline directeur
Patrimoine canonique -> recettes locales et placements -> agrégats exacts ou substituts certifiés -> bake MG2 (groupes, DAG, erreur, attributs) -> sélection et résidence -> coupe commune -> raster / CLAS, BLAS, TLAS ou PTLAS -> retrait différé par fences.
La fabrication est séparée de la sélection et de la publication. Mutualiser avant allocation. Pas de refabrication permanente d'un patrimoine immobile. Les ressources GPU sont détenues par leur génération jusqu'à la fin de leurs consommateurs, toutes queues concernées.
Contrat asset : identité, parent/enfants, repère local, bornes, matériaux, mobilité, géométrie, révision, recette, représentation et erreur de substitution ; pas d'obligation de dupliquer chaque détail dans plusieurs meshes. Une roue ou une chaise identique est une recette instanciée. Une porte mobile reste un composant indépendant.
Territoire : catalogue disque/procédural -> préparation RAM/cache -> pages et structures résidentes VRAM -> coupe visible/soumise. Préchargement anticipé, budget par pool, granularité d'invalidation locale. 100 km² est une cible de population, pas une charge par image.
Matériaux : opaque MG2 ; alpha mask (feuillage/grillage) conserve UV et couverture, OMM si backend le permet ; vitrage/transmission conserve sa passe optique et son tri nécessaires ; OMM n'est pas une simulation de réfraction ; volumétriques indépendants. Ne pas agréger les transparences comme de l'opaque. Le support de transmission du renderer NVIDIA n'est pas une garantie d'intégration directe dans le raster OASIS.

## 4. Baselines et leçons à ne pas perdre
- `ba927153df5a2a0e8434a7e59b22568634a82853` : première représentation collective exacte réellement efficace. 385 meshes uniques, 24 082 agrégats, 94 586 descendants, 70 504 routes éliminées sur 198 695 éligibles. 136 928/136 941 sommets et 98 634/143 730 triangles additionnels ; plafond meshes 725. Comparatif historique : environ +60 % FPS sur immeuble seul (COOLPRIT), pas une mesure CHOKEPOINT.
- Logs COOLPRIT `7faca8d41338cce059c553d1bc94303aa63d4640` et `d013093bf1340bd0541e3f5d15df765dd498e8f3` : mêmes octets exécutables, orientation à contrôler pour chaque comparaison.
- Les huit packs puis H04 n'ont pas apporté le gain attendu. Restaurés à l'original dans `315bcd6fef7ad05c0462ec4117e44f4a32e491e9`. Ne pas les réintroduire.
- `0483af83c7ac1f4f584ce1555934f100f74af99b` : option chronométrage GPU distincte du parcours. CHOKEPOINT CPU réussi `ad9543cf2a80d2c88de6ff490f465ab5cd70cc42`, puis nouveau crash à adresse 0x081ff000 après restauration ; cause non démontrée. Ne pas présenter le diagnostic comme réparé définitivement. Ne pas bloquer le chantier produit sur ce benchmark si COOLPRIT fonctionne.
- `14a8d9ed2c99857c55b514a87329d1d672c43bcd` : COOLPRIT avec la représentation restaurée, 10073/10073 soumissions, 9 phases, exit 0, 70 504 routes éliminées. Créateur signale casque mal orienté : NON valide pour comparaison FPS. Garder une run correctement orientée comme référence de performance, sans modifier le parcours ni les réglages.
- Exécuter `benchmark_aggregate.bat` (COOLPRIT) ; comparer building, building_return, all, en excluant transitoires de phase de manière identique. Comparer orientation, cadence, préparation, soumissions, compteurs caméra, routes substituées, clusters, VRAM, démarrage, et validation visuelle. Les routes canoniques ne sont pas les instances effectivement soumises. Ne pas comparer FPS de parcours différents ; une mesure CPU ne constitue pas un timestamp GPU.

## 5. Ordre des travaux et portes de validation
| ID | Capacité | Condition avant passage |
|---|---|---|
| D01 | Étendre couverture de la représentation exacte | Plus de routes supprimées, gain FPS à conditions identiques, pas de régression visuelle ni démarrage prohibitif |
| D02 | Agrégats multimatériaux | Réduire soumissions, conserver matériaux et mobilité ; étudier ABI du renderer, pas de fusion forcée |
| D03 | Hiérarchie collective substitutive | Coupe parent/enfants réellement exclusive, erreur projetée, moins de candidats avec distance |
| D04 | Persistance et partage BLAS | Générations et fences vérifiées ; pas de reconstruction des structures intactes |
| D05 | Streaming des groupes | Pools bornés, préchargement et éviction, pas de sablier dans le parcours |
| D06 | Vitrage et masques | Transmission et couverture validées ; optique intacte |
| D07 | Quartier | Plusieurs bâtiments et assets réutilisés, coût local mesuré |
| D08 | Ville 100 km² | Résidence et soumission locales, traversée et déplacement libre |
| D09 | Destruction persistante | Invalidation locale, publication atomique, retrait après fences, interaction intacte |

Les étapes ne sont pas une obligation de réécrire ce qui existe : auditer le mécanisme existant et intégrer uniquement les manques. En cas de régression, revenir au dernier acquis, pas passer au chantier suivant pour masquer l'échec. Pas de gain proclamé avant benchmark/visuel.

## 6. Journal actif
### D01.1 — compaction exacte du patrimoine collectif (en attente de validation)
Le plafond saturé est celui des sommets. Le fabricant historique copie tous les sommets de chaque composant, même si certains sont identiques ou non référencés. Utiliser le remap binaire de meshoptimizer sur les agrégats exacts (position, normale, UV0, UV1, zéro tolérance), puis vérifier chaque coin de triangle. Aucune suppression de triangle, aucune nouvelle famille, aucune approximation. Les routes canoniques et les recettes d'origine restent inchangées.
Deux passages d'admission : (0) conserver exactement la sélection historique via le coût de sommets non compactés ; (1) admettre des recettes répétées encore non couvertes dans le budget effectivement libéré, sans changer les trois plafonds. Les indices/topologie de l'agrégat peuvent changer, donc MG2 doit reconstruire son DAG et la qualité visuelle doit être vérifiée.
Code : src/app/ArchitecturalAggregate.cpp, aucun changement du chemin GPU ni du benchmark. Les deux lignes CPU de fabrication `mg2_d01_legacy` et `mg2_d01_extension` isolent le résultat sans ajouter de travail GPU. `terr_architecture_shared` reste comparable.
Attendu en pass 0 : 24 082 routes collectives, 94 586 enfants, 385 meshes, 98 634 triangles, coût source 136 928 sommets. Si ces chiffres divergent à patrimoine identique, STOP et vérifier avant d'aller plus loin. Pass 1 : routes_saved additionnelles positives ; total <= plafonds. Si aucune capacité récupérée, ne pas relever arbitrairement les budgets ; étudier la recette locale avant placement mondial (BuildHeroRecipe/StreamRoomDecor/FitWorktop), les répétitions et les groupes résiduels. Aucun résultat mesuré à ce stade ; compilation Windows et visuel par le créateur.
Prochaine commande : `benchmark_aggregate.bat`.

## 7. Transmission obligatoire au prochain agent
« Lis PLAN_DIRECTEUR_MG2.md et le manifeste du parfait assistant au créateur. Nous sommes à D01.1 sur main : la représentation exacte de ba927153 est la référence ; le remap exact conserve son admission avant d'étendre la couverture dans les budgets existants. Analyse le dernier COOLPRIT benchmark_aggregate (orientation, mg2_d01_legacy, mg2_d01_extension, terr_architecture_shared, FPS building/building_return/all, VRAM, démarrage et visuel). Aucun autre chantier avant le résultat ; ne touche ni au diagnostic, ni au parcours, ni au seuil 1,1 px. Mets à jour ce document et termine chaque intervention par le message de reprise destiné au prochain agent. »
