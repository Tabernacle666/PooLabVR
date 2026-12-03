# MG2 TERRITORY — mandat d'intégration

## Invariant
Expérience audiovisuelle immersive et interactive du joueur. Le territoire existe indépendamment du regard. Streamer le changement de définition, non l'apparition/disparition du décor. Pas de sprite d'horizon ni de forêt parallèle. MG2, les parcelles et les seuils sont des moyens, pas des invariants. Pas de DLSS dans la revue.

Base: audit [backlog 48h](OASIS-backlog-cleanup-48h.md), commit da7f0df. Observation créateur: 25 km² remplis en vol, au-delà la résidence historique ne rattrape pas la demande. Captures au toit, à la cime (~30 m) et en vol montrent des bâtiments à plusieurs kilomètres et une bande de canopée mince mais indispensable.

## Références techniques
- NVIDIA RTX Mega Geometry : https://developer.nvidia.com/rtx/mega-geometry
- NVIDIA RTXMG Cluster LOD : https://github.com/NVIDIA-RTX/RTXMG
- meshoptimizer : https://github.com/zeux/meshoptimizer (simplification et hiérarchies de clusters)
- Epic Nanite Foliage : https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-foliage (assemblages et représentation volumétrique, comparaison seulement).
Le code local Mg2Pages construit par mesh, Mg2Canopy A08/A10 agglomère des cartes dans un asset, TerrFernCover fournit déjà des sources collectives. Aucun mécanisme NVIDIA ne construit automatiquement un parent géométrique multi-instance à partir d'un TLAS. La métrique A10 est une approximation de couverture, non une borne de visibilité exacte. Vérifier les références contre les versions du SDK effectivement vendues avec le dépôt avant toute modification d'ABI.

## Architecture cible
Catalogue permanent 10×10 km, cellules 10 m, identité déterministe. Seize parcelles organisationnelles de 2,5×2,5 km (6,25 km²; ~62 500 arbres nominaux par parcelle, avant exclusions). Ne jamais cuire un million de copies détaillées des meshes. Construire les parents à partir des couronnes et transformations canoniques, en espace local de sous-blocs; agréger hiérarchiquement les représentations sources, préserver la couverture, les silhouettes, la palette et les exclusions des bâtiments. Choisir les tailles internes et le format selon le contrat MG2, non selon un seuil arbitraire imposé par le vocabulaire du créateur. Les parcelles ne sont ni des LOD fixes ni des unités atomiques de rendu.

Chaque parent dispose d'une représentation 3D grossière, disponible avant la première image jouable. L'arbre détaillé demeure la source canonique. Les enfants sont raffinés par erreur projetée et demandés selon la trajectoire physiquement possible. Les parents restent disponibles jusqu'à publication complète des enfants et réciproquement. Une seule coupe de hiérarchie publiée, sans trou, double couverture ou incohérence raster/ombres/rayons. Un changement local de géométrie ne reconstruit pas le continent. Le passage parent/enfants doit être atomique au niveau approprié, non forcément à l'échelle de la parcelle. Les routes inchangées gardent leur identité. Ne pas introduire un ordonnanceur indépendant par végétal.

## Ontologie
SOL: bois et feuillage proches, sous-bois et contacts. CIME: proximité accessible et horizon lointain simultanés. VAISSEAU: couverture, anticipation de la trajectoire, approche/atterrissage. BUREAU: vues à travers ouvertures et transitions prévisibles par portes/ascenseur. Ne pas confondre priorité de préparation et suppression définitive hors frustum. Le joueur ne se téléporte normalement pas; MENU de revue est une exception explicite. Laisser le temps physique de transition préparer les changements. Les fruitiers et fougères sont exclus de cette première revue, pas supprimés du produit.

## Mode de réception
run.bat beta sun mg2 / pull_compile_run.bat beta sun mg2. Libre, toit du O principal (spawn TargetCalibration), vaisseau sur le toit, MENU retour toit, double MENU quitte. Soleil maximum fixe, forêt continentale intégrale **à la livraison du parent**, architecture et sol conservés, ombres/réflexions, MG2 et backend matériel disponible; densité nominale 100%, RANDOM GREEN 45%. Pas de DLSS, fruits, fougères, rosée, brume forestière, météo visuelle/audio, microfaune, CRT actif, tasses, BASALT, pages de runtime réservées par les outils, spectateur par défaut, ni profilage externe. Neutraliser anciennes courbes bois/feuillage/altitude. Aucun écrasement du profil ORBIT normal. Les effets temporairement exclus ne constituent pas une décision pour BETA normale.

Tool PERFORMANCE/MG2/PIXEL ERROR, 1.1 / 2.0 pixels internes, défaut 1.1, demande et état publié à distinguer. Frametime/rendu CPU/GPU sur la même feuille. AUX: A rendu, B Direct/Compute (Copy et chevauchement seulement si disponibles sans attente), C géométrie, D accélération, E TLAS/PTLAS, F publication et territoire. Compteurs clairement étiquetés: CLAS/BLAS construits et réutilisés cumulés vs uniques vivants; slots rayons vs capacité PTLAS vs écritures; générations et âge. Aucune requête bloquante pour l'affichage.

## Livraisons
1. TERRITORY-01 — socle de revue isolé, parseur, toit, Tool réel, pas de faux parent. Référence transitoire de 112 m, **pas un test d'acceptation 100 km²**. Dépendance weather.hlsli ajoutée au build. Le profil de revue est éphémère. Pas de nouveaux compteurs non mesurés.
2. TERRITORY-02 — représentation collective déterministe de tout le continent, construction en amont/cache versionné, hiérarchie parent/enfants, publication MG2; aucune promesse de gain avant le test visuel. Remplacer la référence transitoire, ne pas juxtaposer deux forêts. Conserver les sources proches et la possibilité de raffinement sans reconstruire tous les arbres.
3. TERRITORY-03 — substitution cohérente et différentielle dans les chemins raster, ombres, rayons; exposition de l'état réellement publié; compléter l'affichage CLAS/BLAS uniques, slots/capacité/écritures, Copy/overlap si mesurables et couverture des parcelles. Le backlog P1-4 appartient à ce chantier; ne pas refaire séparément les anciens ordonnanceurs.
4. Réintégration dans BETA après acceptation: profils de perception, fougères collectives, fruitiers au sol, interactions/coupes avec invalidation locale. P1-3 doit isoler les pages mutables sans modifier les clés statiques ni imposer des attentes générales; l'isolement du mode de revue ne résout pas ce ticket global.

## Réception créateur
Sur le toit: vert continu sur 360°, immeubles lisibles, 1.1/2.0 modifie le cut sans changer la scène. En vol: horizon continu, pas de vide au-delà du rayon ni de front de streaming qui ne rattrape jamais le vaisseau. En descente: raffinement cohérent jusqu'à l'arbre. Revenir à beta sun retrouve le profil ordinaire. PASS / FAIL / RETRY, pas de campagne de benchmarks préalable. Le Tool est un instrument de revue visuelle immédiate, pas un substitut à l'expérience.

État 01: code intégré, compilation Windows et réception Quest non réalisées dans cette session. Aucun parent collectif livré par 01; pas de revendication de couverture intégrale. Mesures GPU existantes uniquement; certains compteurs et détails des files restent à exposer en 02/03.
