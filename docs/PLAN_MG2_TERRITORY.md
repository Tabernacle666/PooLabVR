# MG2 TERRITORY — mandat d'intégration

## Invariant
Expérience audiovisuelle immersive et interactive du joueur. Le territoire existe indépendamment du regard. Streamer le changement de définition, non l'apparition/disparition du décor. Pas de sprite d'horizon ni de forêt parallèle. MG2, les parcelles et les seuils sont des moyens, pas des invariants. Pas de DLSS dans la revue.

Base: audit [backlog 48h historique](https://github.com/Tabernacle666/PooLabVR/blob/6a21f803195d85c8a01c0ac93594b03da7d6f1db/docs/OASIS-backlog-cleanup-48h.md) (mandats migrés vers GitHub Issues ; continent [#207](https://github.com/Tabernacle666/PooLabVR/issues/207)), commit da7f0df. Observation créateur: 25 km² remplis en vol, au-delà la résidence historique ne rattrape pas la demande. Captures au toit, à la cime (~30 m) et en vol montrent des bâtiments à plusieurs kilomètres et une bande de canopée mince mais indispensable.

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

## TERRITORY-02 — première source collective (intégrée)
- Construction déterministe sur les 100 km², 16 parcelles logiques, 250 m de sous-blocs sources (1600 maximum). Chaque TreeAt admissible contribue deux cartes fixes de feuillage, dérivées de la boîte réelle de sa couronne canonique et transformées par sa taille et son orientation. Aucun rayon de résidence, aucun ordonnanceur botanique actif dans ce mode. Les cartes utilisent le matériau CANOPY-02 existant; A08/A10 peut regrouper plusieurs arbres d'un même bloc. Les UV1 transportent une pigmentation individuelle, moyennée par aire lors de l'agglomération; pas de motif chromatique imposé par les blocs.
- Soleil de revue explicitement au-dessus du centre du territoire, distance 40 km, puissance et rayon remis à l'échelle pour conserver éclairement central et taille angulaire de référence. Le cycle solaire BETA ordinaire est inchangé. Correction du fond imprimé FPS sous les mesures dynamiques du Tool.
- Limites explicites: cette livraison est une représentation collective **grossière**, pas encore une substitution parent/enfants jusqu'au tronc et aux feuilles détaillées. Deux cartes par couronne sont un choix de source initial à valider visuellement, non un seuil de LOD. Pas de cache persistant spécifique des massifs ni d'agglomération inter-blocs, pas de garantie de délai de bake, de couverture optique ou de coût. Les routes sont installées avant la configuration; la publication du premier cut MG2 reste asynchrone. Le chemin ordinaire BETA reste inchangé. La revue au toit et en vol est le prochain PASS/FAIL; Windows/Quest non validés ici.

## TERRITORY-03A — instrumented survey, independent of refinement
- O roof observation point 150m inside west edge. Remaining building centres at 500, 1000, 3000, 7000m horizontal distance from that point; small azimuth offsets for readability. Sixteen fixed masts at parcel centres, and static 100/250/500m reference rings clipped to the continental extent. The red markers are unlit/emissive diagnostic geometry with no rays, shadows, collisions or point lights. They are not LOD controls.
- Remove shuttle instantiation, contact climbing, feedback/audio, imported office worktop payload and mounted desk/table proxies from this review. Normal BETA retains its behavior. Existing architecture/terrain/forest remain.
- AUX A dedicated view: world XYZ and datum altitude in metres, CPU render/GPU queue-max/frame ms, actual published MG2 BLAS entries, selected generation cluster references, TLAS or PTLAS slots, selected MG2 triangles. Current, session maximum and signed net change per elapsed second. Cluster references are not unique CLAS allocations; ray slots are not a count of TLAS objects. AUX B-F remain available.
- **Unfinished**: collective parent to original tree mesh/wood hierarchy. Current source remains TERRITORY-02 OMM. No forced 500m boundary, no dual overlapping forest, no invented error. Existing immutable mesh-local DAG requires extension to shared transformed child meshes and mixed material routing; do not expand all original tree vertices per specimen. Windows/VR verification pending.

## TERRITORY-03B — familles et revue de huit niveaux

Les deux parents collectifs couvrent chacun un bloc de 250 m. Le raffinement ouvre les sous-blocs de 50 m et enregistre auprès de MG2 les instances du niveau retenu. Le bois et le feuillage réutilisent leurs meshes et matériaux partagés. Les tailles des blocs définissent la granularité du remplacement. Le seuil de sélection s’exprime en pixels internes.

| Niveau | Couleur | Source |
| --- | --- | --- |
| 0 | Bleu | Une carte horizontale au sommet de chaque couronne |
| 1 | Cyan | OMM TERRITORY-02, deux cartes par couronne |
| 2 | Vert | Huit cartes par arbre |
| 3 | Vert lime | 32 cartes, tronc et racines |
| 4 | Jaune | 128 cartes et bois à sections réduites |
| 5 | Orange | Feuillage original et bois à sections réduites |
| 6 | Magenta | Bois et feuillage de la forêt originale |
| 7 | Violet | Même feuillage et deux fois plus d’échantillons angulaires sur le bois |

La mesure des couronnes utilise une distance géométrique RMS symétrique, échantillonnée sur les cartes et pondérée par leur aire. Le bois omis contribue par sa largeur et le bois simplifié par l’écart de ses sections. Ces valeurs donnent une estimation géométrique. La couverture alpha et les occultations se jugent dans la scène. MG2 projette l’erreur sur les vues stéréo et réserve au raffinement des meshes le budget de pixels restant.

Dans `run.bat beta sun mg2`, AUX A conserve les mesures et affiche le seuil demandé et le seuil publié. AUX G donne le nombre exact de blocs publiés pour chaque couleur, y compris les blocs conservés pour les rayons. Au démarrage, la source native est le niveau 1. Dès qu’une génération MG2 est prête, les remplacements résidentiels et les routes MG2 sont appliqués dans la même publication pour le rendu, les ombres et les rayons.

Les huit erreurs sont distinctes sur le modèle de feuillu de la revue. Le shader de sélection a été exécuté sur Vulkan logiciel aux deux seuils avec vérification de la stéréo et de l’exclusivité parent-enfants. Le test du registre a validé l’aller-retour entre un parent et des enfants à niveaux mixtes. La compilation complète avec MSVC, la réception visuelle sur Quest et la mesure de frametime restent à faire.
