# VÉGÉTATION — visibilité naturelle et réception comparative

**Invariant local :** une forêt crédible, physiquement présente, sans coupure arbitraire, à la précision MG2 demandée par le créateur. La disposition et la morphologie doivent produire l'occlusion, non un masque qui simule une forêt absente.

Base moteur épinglée : 7cf8c7cb04ea3277049246b030c412b4f3e88148. Même parcours et outils de benchmark. Le profil low et les isolations empty/ground/grass/lightpole/offices restent des références. Les profils med/high/max de la composition forestière comprennent dorénavant arbres, arbustes et fougères. La composition trees conserve l'absence d'herbe ; ce n'est plus un test des troncs seuls lorsqu'un profil dense est sélectionné. Les recettes modifiées reçoivent une clé de bake distincte.

## Constat dans le code
- ForestPopulation.cpp désactivait tous les arbustes et fougères dans FirstPlanetReception ; la pelouse était limitée à 15 cm.
- Première expérience : réintroduire les sources botaniques 3D existantes, les distribuer selon les champs de densité et de patch, réserver les routes, augmenter la hauteur des arbustes à partir des modèles existants, et rétablir une herbe de 0,90–1,68 m selon le couvert dans la réception dense complète. Aucun ajout de fausse opacité.
- Ne pas modifier MG2, les seuils de pixels, les chemins de rayons, la topologie de benchmark ou la durée de résidence dans cette expérience. Mesurer d'abord le changement de scène, qui pourrait augmenter le coût de construction même si la visibilité primaire diminue.

## Lectures
- Lang et al., Horizontal Visibility in Forests, Remote Sensing 2021, https://www.mdpi.com/2072-4292/13/21/4455 : probabilité de ligne libre de 0,2 à 20 m dans un peuplement de bouleaux avec sous-bois, 40 m après dégagement, 100 m ou plus en simulation troncs seuls. Ne pas transposer ces chiffres en distance de culling.
- NVIDIA, Clustered Geometry and Partitioned TLAS Launch in DirectX 12, 2026-10-28, https://github.com/NVIDIA-RTX/Whitepapers/blob/main/dx_clusters_and_ptlas/README.md : forêt 25 km², 60 millions de plantes, clusters et partitions actualisés selon le besoin.
- Visible Zone Maintenance, https://www.cs.princeton.edu/~smr/papers/viszone/ : utiliser une décomposition spatiale pour exploiter les zones occultées (référence à étudier avant toute implémentation).
- NVIDIA, Creating Optimal Meshes for Ray Tracing, https://developer.nvidia.com/blog/creating-optimal-meshes-for-ray-tracing/ : coût de l'alpha test et intérêt d'une géométrie adaptée à la traversal.

- NVIDIA, Path Tracing Performance Whitepaper, juin 2026, https://github.com/NVIDIA-RTX/Whitepapers/blob/main/pt_performance_whitepaper/README.md : coût des candidats alpha-test et séparation de la visibilité et du shading.
- AMD GPUOpen, Ray tracing massive amounts of animated geometry using tetrahedral cages, https://gpuopen.com/learn/ray-tracing-massive-amounts-animated-geometry/ : la représentation spatiale de l'animation est une optimisation indépendante de la visibilité.

## Validation créateur
Comparer moteur puis végétation avec run.bat benchmark radius 10 tree med, puis high/max si viable, mêmes options XR et même parcours. Comparer aussi isolation.bat ; ne pas présenter une composition modifiée comme identique. Après le premier résultat, mesurer une distribution de profondeur de première intersection par secteur angulaire et direction XYZ, sous-bois/clairière/altitude séparés : fractions libres à 10, 20, 50, 100, 200, 500, 1000 m, largeur des trouées, profondeur maximale, coût de sélection/construction/traversal. Une fraction faible mais non nulle n'autorise pas à supprimer arbitrairement une branche. Les mesures de visibilité et la hiérarchie d'occlusion en amont restent des étapes à implémenter, après validation de la recette.
