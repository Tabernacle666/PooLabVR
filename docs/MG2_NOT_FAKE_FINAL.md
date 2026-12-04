# MG2 NOT FAKE — Mandat final de clôture technique

**PooLabVR / main — R03, R04, R05 — Réception du commit 1**  
**Commit audité :** `1d8eefed39ad1209670b9250475efed5b03446d9`  
**Mandat d'origine :** [PLAN_MG2_NOT_FAKE.md à la révision auditée][plan]  
**Statut : réception technique suspendue jusqu'à correction des sept défauts identifiés.**

Ce document fusionne le mandat d'origine applicable au commit 1, le contre-audit complet, la contre-expertise et l'arbitrage technique qui l'a suivie. Il constitue le mandat correctif autonome : les rapports précédents servent de références historiques, et non d'instructions concurrentes. Il s'applique au code réel du commit audité et à ses évolutions sur main. Les numéros de lignes cités désignent la révision auditée, pas nécessairement le HEAD lors de l'intervention.

**Invariant OASIS : l'expérience audiovisuelle immersive et interactive du joueur.** Cible matérielle : RTX 5060 Ti 16 Go, Quest 3S, 72 Hz natifs, soit un budget de 13,89 ms par frame. DX12, RTX Mega Geometry, MG2 et LEAN sont des moyens au service de cet invariant.

**Règle de responsabilité :** tout défaut concret et évitable déjà découvert dans le périmètre doit être corrigé avant réception, indépendamment de son importance relative. Une phase LEAN ultérieure n'autorise ni un détour informatique inutile déjà démontré ni une intégration incomplète. Les essais servent à découvrir ce que l'analyse technique ne peut déterminer, non à vérifier à la place du codeur ce que le code révèle déjà.

## 1. Objet, verdict et périmètre

L'architecture de base du commit est à conserver. Le nouveau chemin de sélection territoriale GPU n'est pas un faux MG2 : aucun sélecteur CPU clandestin, readback territorial intermédiaire, seuil de distance arbitraire ou sabotage intentionnel n'a été identifié dans les portions auditées. Cela n'établit pas pour autant une conformité intégrale du moteur. Le problème démontré est principalement le travail CPU redondant introduit autour de la chaîne GPU, ainsi que deux défauts de fidélité des diagnostics.

Les sept points sont obligatoires. La priorité exprime l'ordre logique d'intervention et le risque architectural, non une permission de laisser un défaut ouvert. L'impact en millisecondes n'a pas été mesuré.

| ID | Défaut constaté | Contrat concerné | Priorité |
|---|---|---|---|
| C1 | Parcours et tri répétés des leases à chaque nouvelle allocation DXR territoriale | R04/R05 | Critique, chemin VR |
| C2 | Reconstruction globale de l'index des instances lors d'un changement local | R04 | Majeure |
| C3 | Reconstruction des plages et tables DXR territoriales même sans changement | R04/R05 | Majeure, coût récurrent |
| C4 | Amplification des écritures DXR par les changements d'ordinals | R04/R05 | Majeure, contrat ABI à préserver |
| C5 | Recréation des espaces de travail CPU exclusivement temporaires | R04, bonne gestion des ressources | Secondaire en gravité, obligatoire |
| C6 | Masque diagnostique non raccordé à la sélection territoriale | R05 | Majeure, régression fonctionnelle |
| C7 | Comptage du N1 natif comme coupe MG2 publiée | R05 | Majeure, diagnostic inexact |

Ce chantier clôture R03/R04/R05. Ne pas commencer R02/R01, ni ouvrir un chantier LEAN, ni réécrire les sous-systèmes existants pour résoudre ces points. Les corrections ciblent la structure à réceptionner et les dépendances directement concernées.

## 2. Contrats intangibles de la structure MG2

### 2.1. Familles, sources et territoire

Conserver `Mg2Territory` et son catalogue : nodes, families, trees, treeLevels, spans de descendants, identités, poses, échelles, matériaux, flags et meshes. Une famille représente le même territoire à différents niveaux. Les sources et les DAG locaux sont partagés par mesh. Le format accepte N0–N7 dès maintenant, sans matérialiser une population complète par niveau.

- Territoire de 100 km² ; parents de 250 × 250 m ; enfants de 50 × 50 m. Les 1 600 parents et 40 000 enfants correspondent aux nombres géométriques théoriques pour une couverture régulière complète, non à une obligation d'activation simultanée.
- N1 : collectif OMM existant ; N6 : forêt native. Ce sont les deux seuls niveaux admissibles au commit 1. N6 est la référence provisoire, d'erreur familiale zéro ; les erreurs locales des DAG restent actives. N1 conserve son estimation provisoire existante. Les six autres sources TERRITORY-03B restent conservées, mais non admissibles jusqu'au commit 2.
- Les deux niveaux n'ont pas à apparaître simultanément. MG2 choisit en fonction de l'erreur admissible, non d'une répartition imposée.
- Distinguer identité logique persistante, source/mesh, niveau, route active, ordinal de variante, ordinal de rendu et slot GPU. Les changements de représentation ne doivent pas dénaturer les identités. Pas de collision entre monde canonique et instances dérivées.

### 2.2. R03 — Une chaîne GPU continue

Préserver la chaîne sur la file de production existante : sélection parent/descendants → émission et compaction des routes → préparation des instances et du budget résiduel → sélection des DAG locaux → déduplication exacte et compaction finale → readback final. Plusieurs dispatches, barrières UAV et transitions sont permis ; aucune attente/readback/réexpansion CPU entre les étapes GPU.

Un parent sélectionné exclut ses descendants ; un parent raffiné couvre tous ses enfants non vides. Un niveau terminal admissible est toujours disponible. Les bounds englobent les sources et leurs références, y compris les éléments omis. Conserver projection stéréo, anticipation, politique hors champ et budget familial : appliquer la politique de demande au budget total avant de soustraire l'erreur familiale projetée, sans appliquer deux fois `demandScale`. La visibilité ne supprime pas la couverture nécessaire aux rayons secondaires. L'exclusion diagnostique explicite C6 est distincte de cette politique normale.

Le résultat compacté contient l'effectif réel, les références au catalogue, les représentants de coupes et leur payload, les niveaux retenus ou leur équivalent. Le CPU décode et résout les références immuables, contrôle la couverture, construit et publie les ressources ; il ne décide ni ne réétend la coupe. Conserver la déduplication GPU, les séquences exactes de clusters et les ordinals de variantes compatibles. Préserver les routes ordinaires.

Conserver le dimensionnement par maxima des coupes légales (parent OU descendants, et sources admissibles), sans somme des huit populations. Calculer en 64 bits avant validation des ABI 32 bits et limites DX12. Protéger les compteurs, les écritures et le hash. L'effectif réel reste distinct de la capacité. Le readback final de capacité préallouée est autorisé ; ne pas ajouter de synchronisation intermédiaire pour réduire son volume. Une coupe invalide ne remplace jamais une coupe valide.

### 2.3. R04 — Résidence et véritable incrémentalité

Catalogue indépendant de la caméra, résident et réutilisé ; conserver `registrySlots`, `registryDirty`, transferts partiels, propriétaires et révisions des producteurs ordinaires. Seules les modifications réelles des sources, l'initialisation et la croissance de capacité justifient leurs transferts.

Une coupe inchangée ne republie rien. Une modification de routes ou de métadonnées avec géométrie compatible réutilise cette géométrie ; les changements de clusters alimentent le mécanisme de construction incrémentale. Une nouvelle évaluation du seuil donnant la même coupe peut actualiser l'indicateur sans construction. Le décodage et la validation linéaires de la sortie GPU sont légitimes ; reconstruire systématiquement des index, tables, allocations ou descripteurs déjà valides ne l'est pas.

Préserver `forestGeneration`, `geometryOwner`, CLAS/BLAS, OMM, caches de géométrie, résidence, fences et retraits existants. Aucune attente bloquante ajoutée à la boucle VR.

### 2.4. R05 — Une génération, tous les consommateurs

Les instances territoriales dérivées appartiennent au domaine de rendu, non au monde canonique. Conserver le retrait des proxies et de leurs mutations `ApplyBatch`, le retrait de `RenderContributions::territoryWorld` et du chemin de sélection territorial CPU abandonné.

Les générations possèdent instances, résolution, plages, routes, transformations, matériaux, flags, géométries, OMM et associations source/variante. Réutiliser `GpuResidentTileGpuInstance`, `ResidentTileInstance`, `InstanceSourceRange` et les résolveurs `LoadInstanceStable`/`LoadInstanceImpl`. Les instances dérivées sont incluses dans les effectifs, la visibilité, les batches, les buffers et le mapping rayon/rendu. Dimensionner et publier avant consommation. Préserver BETA normal, les objets interactifs, les autres producteurs et leurs catégories.

Raster, ombres, réflexions et TLAS/PTLAS doivent exploiter la même génération logique pour une frame. Chaque frame en vol conserve ses propriétaires et ressources jusqu'aux fences. Les ajouts, modifications et suppressions tiennent compte des anciennes et nouvelles générations, y compris lorsqu'une frame saute une publication. Invalider seulement les lumières concernées par les anciennes et nouvelles emprises ; ne pas introduire d'invalidation globale des ombres.

La représentation N1 native initiale doit demeurer disponible avant la première coupe MG2 valide ; elle n'est pas une coupe MG2 publiée. La dernière génération valide reste disponible jusqu'à la suivante, sans attente bloquante sur le rendu.

### 2.5. Acquis et limites technologiques

Conserver DX12/NVAPI, les versions épinglées, `clodDefaultConfigRT`, `clodBuild`, DAG locaux et clusters 128/128, OMM, résidence des sources, partage/réutilisation CLAS/BLAS et TLAS/PTLAS. La famille territoriale est une extension du catalogue OASIS, non une API NVIDIA de CLAS récursifs contenant des instances transformées.

Aucun nouveau renderer, sélecteur par distance, monde canonique secondaire, GPU simulé ou backend alternatif. Le CPU conserve ses responsabilités légitimes : préparation, décodage final, construction, publication et résidence. Ne pas confondre « CPU inutile » et « CPU interdit ».

## 3. C1 — Allocation DXR : supprimer l'amplification des nouvelles allocations

**Code :** [GraphicsRayTracing.cpp, `ReserveRaySlots`, L70–147][rayalloc], et [raccordement territorial L181–311][rayterritory].

### Constat démontré

`ReserveRaySlots` possède un chemin rapide correct lorsque la capacité d'un lease existant est suffisante : `if(count<=lease.capacity)return lease.first;`. Mais chaque nouvelle allocation ou croissance construit un vecteur `live`, parcourt les autres leases, trie les plages et recherche un espace compatible. Le raccordement territorial appelle cet allocateur pour ses tuiles depuis `PrepareRayScene`, sur le chemin de préparation du rendu VR.

```cpp
std::vector<RaySlotLease> live;
for(const auto& [key,span]:raySlotLeases){
    // Détermination des plages occupées, arrondies selon la cohorte.
    // ...
    live.push_back(span);
}
std::sort(live.begin(),live.end(), /* ... */);
```

Pour n nouvelles allocations successives dans un registre initialement vide, le nombre de leases antérieurs parcourus vaut n(n−1)/2, hors tris. À 10 000 allocations : 49 995 000 parcours ; à 40 000 : 799 980 000. Ces valeurs illustrent le comportement algorithmique, non le nombre de tuiles effectivement activées ni un benchmark OASIS. Ce mécanisme préexistait ; le nouveau raccordement l'expose à une échelle territoriale considérablement plus grande.

### Correction exigée

Traiter les nouvelles demandes de leases territoriaux et les croissances par lots. Exploiter une structure de plages occupées/libres tenue à jour ou une allocation groupée à partir d'un inventaire unique, sans recréer et retrier tout le registre à chaque demande. Réutiliser le mécanisme et le chemin rapide existants ; ne pas imposer une refonte universelle lorsque l'adaptation suffit. Préférer la croissance en place lorsqu'elle demeure valide.

Respecter le contrat de partitionnement : slots de 24 bits, ABI `slot >> 8`, partitions de 256 slots, séparation spatiale des cohortes et namespaces des propriétaires, réservations contre les autres cohortes, absence de chevauchement. Préserver le fonctionnement non partitionné existant. Une plage encore utilisée par une frame ne peut être recyclée en écrasant une ressource en vol : respecter les snapshots, propriétaires et fences existants. Ne pas réserver une population de slots pour chacun des huit niveaux inactifs.

Le retrait d'un propriétaire doit rester cohérent avec les anciennes plages détenues par les frames. Le recyclage d'un numéro de slot pour un autre objet doit provoquer la mise à jour effective du contenu correspondant ; conserver une preuve de changement même si l'ordinal numérique coïncide.

**Réception C1 :** pour un lot de nouveaux propriétaires, aucun inventaire ni tri global répété pour chaque nouvelle allocation ; chemin rapide conservé pour les leases inchangés ; pas de changement arbitraire du partitionnement, des identités, de la résidence ou des limites DXR. Le coût de recherche doit être borné par la structure choisie, sans déplacer le même traitement quadratique dans un autre worker.

## 4. C2 — Index territorial : conserver les données déjà résolues

**Code :** [GraphicsMg2Forest.cpp, `ForestTerritoryInstances::Build` et `Find`, L362–437][territorybuild].

### Constat démontré

Le code retourne la génération précédente si les niveaux sont identiques ; il conserve également les objets des tuiles dont le niveau n'a pas changé. Ces acquis sont corrects.

Lorsqu'une famille change, il recrée néanmoins la map active, parcourt les routes, reconstruit l'index global `locations` et les contributions de matériaux en parcourant toutes les tuiles actives, puis retrie les identités :

```cpp
for(const auto& [key,tile]:result->tiles){
    // ... toutes les localisations et contributions de matériaux ...
}
std::ranges::sort(result->locations,{},&Location::identity);
```

Le catalogue immuable connaît déjà les identités, les familles, les sources et les transformations. Une modification locale ne doit pas obliger à reconstruire et retrier toute cette résolution stable.

### Correction exigée

Séparer la résolution statique (catalogue) de la résolution dépendante de la coupe (génération). Exploiter les correspondances immuables identité → famille/arbre/partie, ou un index construit une fois à partir de ces données ; ne pas créer un nouvel index complet par niveau. Réutiliser les structures des familles inchangées ; mettre à jour seulement les associations de rendu et localisations nécessaires pour les familles modifiées. Les compteurs de matériaux évoluent selon la différence entre les contributions anciennes et nouvelles ; ne pas recompter toutes les instances pour un changement local.

L'ordre local des objets et la résolution `Find` doivent rester cohérents avec les slots et ordinals. La couverture et les doublons doivent continuer à être contrôlés ; un index immuable partagé ou segmenté et une structure de deltas sont des solutions possibles, pas l'obligation d'une bibliothèque ou d'un conteneur particulier. Un parcours linéaire de décodage/validation de la coupe GPU ou de ses niveaux reste autorisé. Ne pas transformer cette validation en nouvelle sélection CPU.

**Précision de la contre-expertise :** les générations détenues par les frames en vol sont immuables. Ne pas mettre à jour en place une map, un index, un compteur ou une tuile encore consommée par une ancienne génération. Réutiliser les parties immuables avec une propriété explicite ; limiter les copies aux données effectivement modifiées ou aux métadonnées de publication nécessaires. Préserver la durée de vie des pointeurs utilisés par `Find` et les consommateurs.

**Réception C2 :** une famille change, ses associations et contributions sont ajustées ; les familles inchangées gardent leurs objets et leur résolution réutilisable. Aucun retri global systématique des identités, aucune reconstitution de la population canonique, aucun nouvel index concurrent. Une coupe identique n'entraîne pas de nouvelle publication.

## 5. C3 — Tables DXR : ne pas retraiter la même génération à chaque frame

**Code :** [GraphicsRayTracing.cpp, `PrepareRayScene`, L181–311][rayterritory] et [L422–467][raymap].

### Constat démontré

Le raccordement territorial réinsère les propriétaires dans un `std::set`, résout leurs leases, reconstruit les plages, puis participe à la reconstruction et au tri des segments de mapping à chaque appel à `PrepareRayScene`, même si la génération territoriale et ses dépendances n'ont pas changé. La comparaison des anciens et nouveaux segments évite certaines écritures GPU, mais elle n'évite pas cette préparation CPU répétée.

À 72 Hz, une génération inchangée peut être consommée 72 fois en une seconde. Elle ne justifie pas 72 reconstructions de ses mêmes structures. Aucun frametime n'est déduit de ce seul constat.

### Correction exigée

Associer aux générations ou aux propriétaires appropriés les plages territoriales et les données de résolution stables. Réutiliser les structures déjà préparées tant que leurs dépendances restent valides. Regrouper C1, C3 et C4 autour des contrats existants de leases et d'adressage, sans caches concurrents ni double source de vérité.

Les dépendances qui peuvent légitimement invalider une plage sont notamment : changement de coupe ou de métadonnées, ajout/suppression/croissance/relocation de lease, changement du nombre ou de la base d'instances canoniques, changements des autres producteurs, filtre de scène, réinitialisation ou changement de capacité et état effectivement détenu par la frame. Un cache indexé uniquement par le pointeur de génération serait insuffisant. Distinguer les données territoriales stables de la base d'adressage variable afin de ne recalculer que ce qui change.

Conserver la comparaison contre la génération réellement détenue par chaque frame, `DiffRayRoutes`, `rayChangeBase`, les plages précédentes, les acquittements et les retraits. Une frame peut sauter une publication. Les données stables peuvent être partagées, mais le mapping réellement soumis et ses acquittements restent propres à leurs consommateurs.

**Réception C3 :** sans changement de coupe, de population pertinente, de lease, de masque ni de dépendance de mapping, aucune reconstruction ni tri des mêmes tables territoriales. Si un changement de base est réel, mettre à jour l'adressage concerné sans inventer un changement de géométrie. Les traitements ordinaires nécessaires au reste du monde restent légitimes.

## 6. C4 — Distinguer mapping de rendu et descripteurs DXR

**Code :** [GraphicsRayTracing.cpp, L422–483][raymap] ; [compute.hlsl, `RayMapFillMain`, `RayBuildMain`, `PtlasPackMain`, L483–558][raycompute] ; [GraphicsRender.cpp, L1285–1308][rayprepare], [L1606–1669][raygraph] et [L3574–3590][raycommit] ; [reflection_hit.hlsli, L165][reflection].

### Constat démontré

Les ordinals de rendu utilisent des plages contiguës. Le remplacement d'un parent N1 par des descendants N6 peut décaler les ordinals des plages suivantes, sans modifier leurs arbres, transformations ou BLAS. Le code convertit actuellement tout segment de mapping modifié en plage de descripteurs à réécrire :

```cpp
for(const auto& segment:f.dirtyRayMapSegments)
    result.cpuDirty.push_back({segment.compactFirst,segment.count});
```

Cette amplification est déterministe lorsqu'un changement de population déplace ces plages ; son ampleur effective dépend de la coupe. Elle affecte aussi le chemin PTLAS, qui transforme les plages `cpuDirty` en opérations WRITE_INSTANCE.

### Vérification de la réserve du contre-expert

`RayBuildMain` utilise `RenderInstanceForRay(index)` pour retrouver l'instance, mais écrit `index` (slot stable) comme InstanceID dans le descripteur, avec le masque, la transformation, les flags et l'adresse BLAS. `PtlasPackMain` utilise aussi le slot stable comme identifiant/index et `slot >> 8` comme partition. Les réflexions consultent le mapping pour retrouver l'instance associée au rayon. L'ordinal de rendu n'est donc pas en soi un champ à recopier dans le descripteur.

**Attention BASALT :** `RayBuildMain` calcule aussi une condition qui dépend directement de l'ordinal :

```hlsl
const bool cutSource=renderIndex>=cutSourceRange.x&&renderIndex<cutGeometry.w&&
    i.id==0x80000000u+renderIndex&&(i.flags&19u)==0u;
```

Cette condition modifie le masque DXR. La suppression inconditionnelle de la boucle des `dirtyRayMapSegments` pourrait donc casser BASALT ou d'autres consommateurs lorsque la signification d'un slot change. Le contre-expert a raison de demander une distinction de contenu, et non une suppression mécanique des écritures.

### Correction exigée

Séparer les deltas du mapping rayon/rendu des deltas du contenu de descripteur/AS. Exploiter l'identité stable, les métadonnées et révisions existantes ; ne pas introduire un readback ou une comparaison GPU→CPU des descripteurs pour savoir s'ils ont changé. Ne pas inventer un second système d'identités. Un déplacement d'ordinal peut être traité comme mapping seul seulement lorsque le contenu pertinent du descripteur est effectivement inchangé.

| Changement | Travail justifié |
|---|---|
| Ordinal raster seul, identité et contenu DXR inchangés | Mise à jour du mapping uniquement |
| Transformation, flags, masque ou sémantique BASALT modifiés | Écriture du descripteur et mise à jour AS requise |
| Adresse BLAS seule, opération compatible | UPDATE_INSTANCE ou chemin existant approprié |
| Apparition, suppression, changement de propriétaire ou de slot | Écriture/activation/désactivation des slots concernés |
| Identité, contenu, mapping inchangés | Aucun travail supplémentaire |

Préserver les règles OMM et les flags opaques/non opaques, le masque de catégorie, BASALT et les objets canoniques, les différences de mesh/variante, les transformations et les adresses. Maintenir la priorité WRITE_INSTANCE sur UPDATE_INSTANCE pour un même slot ; ne jamais appliquer ces opérations comme si elles étaient interchangeables. Le backend DXR standard conserve les exigences de build/update qui lui sont propres.

**Point de raccordement impératif :** actuellement `RayMapFillMain` est lancé dans un bloc gardé par `passPlan.rayWork`, qui contrôle aussi `DXR.Acceleration`, et l'acquittement du mapping intervient avec ce travail. Distinguer le besoin de mise à jour du mapping du besoin de mise à jour AS dans la planification et la validation des passes existantes. Même sans écriture de descripteur, les mises à jour de mapping doivent être soumises et visibles avant tout consommateur de rayons qui les utilise ; les barrières, dépendances de frame graph et fences restent correctes. Ne pas déclencher un build PTLAS vide pour obtenir indirectement une mise à jour du mapping. Ne pas acquitter un mapping non soumis. Lorsque les rayons ne sont pas utilisés, conserver l'état nécessaire pour la prochaine consommation.

Les anciens slots supprimés restent traités, y compris dans le cas d'une frame qui a sauté une génération ou lorsqu'un numéro de slot est réattribué. Une plage ayant le même numéro ne constitue pas la preuve que son contenu est identique. Conserver `forestTlas`, `territoryTlas`, les plages committées et les propriétaires synchronisés avec la génération effectivement consommée, y compris dans un chemin mapping seul ou géométrie compatible.

**Réception C4 :** une modification locale ne provoque plus d'écritures AS sur les descripteurs strictement identiques simplement parce que leur ordinal a bougé. Le mapping reste exact et soumis au bon moment. Les modifications réelles, les suppressions et les changements BASALT déclenchent toujours le travail nécessaire. Aucun sacrifice des réflexions, des ombres ou des interactions.

## 7. C5 — Réutiliser le scratch CPU exclusivement temporaire

**Code :** [Mg2Pages.cpp, `Select`, L612–773][selectcpu] ; propriétaire `ForestSelectionWork` dans `GraphicsInternal.h` et raccordement du worker dans `GraphicsMg2Forest.cpp`.

### Constat démontré

Chaque appel à `Select` recrée notamment :

```cpp
const auto storage=std::make_unique_for_overwrite<uint32_t[]>(capacity.outputWords);
```

Il recrée également les espaces temporaires de couverture, de résolution et d'affectation des routes. Le worker de sélection a un propriétaire persistant ; les capacités sont calculables à partir du catalogue et des routes ordinaires.

La contre-expertise ne conteste ni le constat ni la pertinence d'une réutilisation. Elle souligne, à juste titre, que NVIDIA n'interdit pas ces allocations, que le décodage CPU est contractuellement autorisé et que leur impact réel n'a pas été mesuré. Ce n'est pas une raison pour conserver ce travail évitable. La correction C5 reste obligatoire, sans prétendre qu'elle a le même impact que C1.

### Correction exigée

Réutiliser les espaces de travail temporaires dont la propriété exclusive par le worker est établie. Adapter l'interface `Select` et les appels existants ensemble ; le scratch n'est pas une donnée de génération publiée. Conserver une capacité bornée par les maxima légaux et les besoins réels ; réallouer lors d'une croissance nécessaire, libérer lors du reset/retrait approprié. Ne pas augmenter disproportionnellement la mémoire résidente ni remplacer `make_unique_for_overwrite` par une initialisation intégrale répétée inutile. Initialiser seulement ce qui doit être initialisé pour la correction des algorithmes (par exemple la couverture utilisée pour une sélection).

Ne pas réutiliser prématurément les buffers dont une autre tâche, un transfert ou une génération garde la propriété. Les allocations nécessaires à une nouvelle génération immuable, à une nouvelle géométrie ou à une publication restent légitimes. Ne pas mettre une allocation de capacité maximale distincte dans chacun des slots de frame par facilité.

**Réception C5 :** capacité stable et même propriétaire de travail → réutilisation du scratch CPU au lieu de recréation de ses grandes allocations temporaires ; résultats identiques, aucune perte des vérifications de couverture, aucune corruption ni rétention mémoire disproportionnée. Le readback final et son contrat restent inchangés.

## 8. C6 — Masque diagnostique, couverture et publication

**Code :** [GraphicsMg2Forest.cpp, L1582–1740][filtercpu] ; [mg2_select.hlsl, `Mg2SelectTerritory`, L133–165][filtergpu], [clear/dispatch L213–233][filterdispatch] ; [Mg2Pages.cpp, validation L615–678][coverage] ; [GraphicsMg2Forest.cpp, L1390–1415][emptycut].

### Constat démontré

Le registre ordinaire applique `OASIS_PRISM_VISIBLE(lodMask,OASIS_PRISM_CATEGORY(flags))`. Le catalogue territorial est séparé et `Mg2SelectTerritory` ne reçoit pas le raccordement équivalent. La sélection et l'émission territoriales continuent donc même si le diagnostic exclut cette catégorie. Les filtres raster/DXR ultérieurs peuvent masquer la végétation, mais ils ne suppriment pas le coût de la sélection correspondant à la catégorie exclue.

### Vérification de la réserve du contre-expert

`Mg2Pages::Select` vérifie les niveaux parent/enfants et les comptes de couverture. Supprimer naïvement les routes dans le shader peut produire une coupe rejetée par le décodeur. De plus, `PrepareForestPages` traite actuellement `cut.routes.empty()` comme absence de nouvelle publication (avec traitement spécifique d'une coupe inchangée). Une coupe diagnostique volontairement vide pourrait être rejetée ou laisser l'ancienne génération présentée comme la coupe courante. Lorsque la population ordinaire est également vide, les chemins de capacité et de sortie à zéro doivent rester définis.

### Correction exigée

Raccorder la sémantique existante du masque diagnostique au chemin territorial GPU ; réutiliser les catégories `OASIS_PRISM_CATEGORY` et le filtre `OASIS_PRISM_VISIBLE` ou leur équivalent exact. Ne pas coder un masque contradictoire, forcer une distance, construire une liste CPU des familles visibles ou dupliquer le catalogue. Le filtre volontaire peut être propagé comme une information commune à la requête et au résultat ; le choix de famille et des clusters reste GPU.

Le contrat de la sélection/du décodage/de la publication doit distinguer :

| État | Sémantique |
|---|---|
| Coupe valide inchangée | Conserver la publication compatible ; pas de reconstruction |
| Coupe valide modifiée | Publier les routes, niveaux et données compatibles |
| Exclusion diagnostique volontaire, éventuellement coupe vide | Exclusion explicite, non assimilée à une couverture défaillante ou à une coupe inchangée |
| Coupe invalide/incomplète | Refuser la nouvelle coupe ; conserver la dernière publication valide compatible avec le diagnostic effectif |

Adapter ensemble l'ABI de résultat, le calcul des effectifs, la validation et la publication, y compris si aucune route ordinaire ne subsiste. La représentation initiale native ne doit pas réapparaître involontairement dans une catégorie explicitement exclue. Les ressources d'une coupe antérieure peuvent rester retenues pour réutilisation/réactivation, mais ne doivent pas être présentées ni consommées comme la coupe active exclue. La transition vers et hors du diagnostic doit invalider les dépendances réellement concernées (mapping, slots, ombres, indicateurs), sans provoquer d'invalidation globale inutile. Lorsque le masque est rétabli, conserver ou republier une couverture valide compatible, puis reprendre la sélection normale ; aucune lacune durable introduite par le filtre.

En fonctionnement normal, parent OU descendants, couverture complète et conservation des sources hors champ pour les rayons secondaires restent obligatoires. Une exclusion de diagnostic n'est pas un nouvel algorithme de culling. Préserver BETA normal, le comportement des catégories ordinaires et les diagnostics existants.

**Réception C6 :** une catégorie territoriale exclue n'effectue pas le travail de sélection/émission correspondant et ne se présente pas comme active. La couverture volontairement exclue est reconnue comme telle ; une omission accidentelle demeure détectée. Les coupes vides, le retour au masque normal et les routes ordinaires restent correctement traités.

## 9. C7 — Compteurs N1 : ne pas faire passer la représentation initiale pour MG2

**Code :** [GraphicsMg2Forest.cpp, `ConfigureForest`, L717–730][nativecount] et publication des compteurs [L1258–1290][publishedcount] ; `OrbitTool.cpp` lit les champs `territoryBlocks` et `territoryErrorPixels`.

### Constat démontré

Avant toute publication MG2, `ConfigureForest` crée la représentation native N1 et renseigne :

```cpp
forestStatus.territoryBlocks[Mg2TerritoryInitialLevel]=uint32_t(native.routes.size());
```

Or ces compteurs doivent décrire les niveaux effectivement sélectionnés et publiés. R05 exige explicitement de ne pas présenter la représentation initiale comme une coupe MG2 publiée. Le Tool ne peut pas servir à interpréter MG2 si cette distinction est brouillée.

### Correction exigée

Conserver intégralement la représentation N1 native initiale, ses instances, ses matériaux, ses identités et son raccordement aux consommateurs. Ne pas supprimer la forêt en attendant le bake sous prétexte de corriger un compteur.

Initialiser correctement l'état de publication et les compteurs associés ; tant qu'aucune coupe MG2 valide n'est publiée, ne pas créditer les compteurs de coupe publiée avec les routes natives. Réutiliser les indicateurs existants de disponibilité/publication et le seuil demandé/publié pour rendre l'état intelligible. Les compteurs, le seuil publié et les couleurs diagnostiques doivent se rapporter à la même coupe logique, en tenant compte de C6. Une coupe réellement inchangée peut mettre à jour le seuil évalué sans reconstruction, conformément au mandat. Ne pas inventer des chiffres lorsque la publication a échoué.

Les couleurs de diagnostic ne doivent pas forcer la sélection ni faire croire qu'une source native a été choisie par MG2. Aucun nouveau Tool, menu, écran ou campagne de télémétrie. Préserver AUX A, AUX G et les seuils 1,1/2,0 pixels.

**Réception C7 :** rendu N1 initial présent, zéro coupe MG2 publiée tant que MG2 n'a rien publié ; première coupe valide et suivantes comptées d'après les niveaux réellement publiés. L'état natif, l'exclusion diagnostique, les candidats et la coupe publiée ne sont pas confondus.

## 10. Ordre de travail et carte d'intervention groupée

Les corrections C1–C7 forment une seule livraison cohérente. Définir d'abord les contrats de propriété, identité, deltas et états de coupe ; préparer ensuite les modifications productrices et consommatrices ensemble. Ne pas ouvrir sept tickets ni livrer sept commits. Ne pas rouvrir un fichier à chaque sous-point : les interventions d'un même propriétaire sont regroupées.

| Fichier ou propriétaire | Corrections et raccordements groupés |
|---|---|
| `src/core/GraphicsInternal.h` | C1–C6 : propriété des structures de leases et plages, résolution de génération, états de coupe, scratch worker, deltas de mapping/descripteurs et acquittements ; cohérence des durées de vie. |
| `src/core/Mg2Pages.h`, `src/core/Mg2Pages.cpp` | C5/C6 : interface de scratch et ABI de résultat ; décodage final, états distincts, validation de couverture et effectif nul. Préserver les DAG, le bake et les séquences exactes de clusters. |
| `shaders/mg2_select.hlsl` | C6 : masque territorial et sortie cohérente ; couverture normale et chaîne GPU inchangées. |
| `src/core/GraphicsMg2Forest.cpp` | C2/C5/C6/C7 : résolution et matériaux incrémentaux, réutilisation du scratch, demande/dispatch, PackForestCut, états de coupe et publication, compteurs, transitions natives/filtrées et invalidations d'ombres concernées. |
| `src/core/GraphicsRayTracing.cpp` | C1/C3/C4 : allocation groupée, conservation des plages, traitement des véritables changements de slots, séparation mapping/descripteurs, respect des cohortes et détection des suppressions. |
| `src/core/GraphicsRender.cpp` | C3/C4/C6 : ordre de consommation, planification indépendante du mapping si nécessaire, dépendances de frame graph, barrières, acquittements et génération effectivement consommée. |
| `src/core/Mg2Territory.h`, `src/core/GraphicsResidentTiles.cpp` | Adapter uniquement les contrats de catalogue, résolution, effectifs, plages et visibilité que les corrections rendent nécessaires. |
| `shaders/compute.hlsl`, `shaders/common.hlsli` | Préserver les ABI et consommateurs existants. Modification seulement si la distinction mapping/descripteur ou le filtrage cohérent l'exige ; aucun nouveau shader parallèle de rendu. |
| `src/app/OrbitTool.cpp`, interfaces de statut existantes | C7 : uniquement si les champs et indicateurs actuels ne suffisent pas à distinguer les états ; pas de nouvelle interface graphique. |

La carte désigne des propriétaires, pas une obligation de modifier tous ces fichiers. Si un autre fichier possède réellement une interface concernée, effectuer le raccordement minimal nécessaire et en indiquer la raison. Ne pas déplacer artificiellement une responsabilité pour éviter d'ouvrir son véritable propriétaire. Pas de modification des dépendances NVIDIA, de refonte de WorldRegistry ou de changement des recettes botaniques au titre de ce correctif.

### Séquence logique unique

1. Arrêter les contrats communs : ce qui est immuable, ce qui dépend de la coupe, ce qui dépend des leases ou de l'ordinal, les quatre états de résultat et leur propriété.
2. Traiter les producteurs C2/C5/C6 : résultat GPU et validation, résolution territoriale incrémentale, scratch et réutilisation. Raccorder la publication C7 et les transitions cohérentes.
3. Traiter ensemble C1/C3/C4 dans le chemin DXR : allocateur, plages, deltas, mapping, descripteurs, ordonnancement et acquittements. Adapter les interfaces de rendu nécessaires.
4. Vérifier les raccordements entre producteurs et consommateurs, retirer le code devenu inutile, relire le diff intégré et corriger les défauts concrets constatés dans le périmètre avant livraison.

Cet ordre décrit les dépendances, pas des micro-commits. Préparer un seul diff de clôture complet sur la base actuelle de main, en préservant les commits concurrents.

## 11. Réception technique — propriétés à constater dans le code

La réception n'est pas une déclaration d'intention. Les propriétés ci-dessous doivent résulter de l'implémentation réelle. Leur vérification ne requiert pas la création de scènes artificielles, de nouveaux outils ou de campagnes expérimentales disproportionnées.

| Situation | Comportement exigé |
|---|---|
| Démarrage avant le bake/la publication | N1 natif rendu ; aucun compteur présenté comme une coupe MG2 publiée |
| Caméra modifiée, coupe identique | Catalogue inchangé, pas de republication territoriale, scratch réutilisé |
| Frame suivante, même génération et mêmes dépendances | Pas de reconstruction/tri des mêmes tables territoriales |
| Une famille change de niveau | Traitement de son delta ; autres familles et géométries compatibles préservées |
| Lot de nouveaux leases | Allocation groupée sans inventaire/tri global pour chaque demande |
| Ordinal déplacé, même contenu DXR | Mapping mis à jour et consommable ; aucune écriture AS inutile |
| Slot réattribué, objet supprimé ou contenu réellement modifié | Descripteur/AS correctement actualisé ; ancien slot désactivé ou réaffecté sans ambiguïté |
| Adresse BLAS seule modifiée | Opération compatible avec le backend, sans WRITE_INSTANCE superflu |
| Frame sautant une publication | Deltas établis par rapport à la génération réellement détenue ; propriétaires préservés |
| Filtre excluant la catégorie territoriale | Pas de sélection/émission territoriale correspondante ; diagnostic fidèle |
| Coupe diagnostique vide | État reconnu comme valide volontairement vide ; aucune confusion avec une erreur ou une coupe inchangée |
| Retour au masque normal | Couverture valide compatible ; sélection normale et consommateurs cohérents |
| Résultat GPU invalide | Aucune publication partielle ; maintien de la dernière coupe valide compatible |
| Modification locale affectant les ombres | Invalidation des emprises anciennes et nouvelles concernées, pas d'invalidation globale |
| Autres producteurs, BASALT, BETA normal | Comportements préservés ; aucune régression introduite par le nouveau raccordement |

### Contrôle et livraison

Confronter le code final à ce document, pas seulement au diff du dernier auteur. Examiner les contrats entre C++ et HLSL, les ABI, les tailles/compteurs, les chemins à zéro, les durées de vie, les acquittements et les consommateurs directement concernés. La compilation normale C++ et HLSL doit être effectuée si l'environnement disponible le permet. Ne jamais déclarer une compilation ou un essai non effectué comme réussi.

Toute réserve concrète doit être accompagnée du fichier, de la cause et de la correction, ou d'un obstacle réel identifié. Ne pas différer un défaut évitable sous prétexte de LEAN, ni transformer la réception en étude de faisabilité perpétuelle. Une hypothèse invérifiable statiquement n'est pas un défaut démontré ; la signaler distinctement et ne pas fabriquer de mesure.

Aucun portage Vulkan, changement de backend pour essais, émulation GPU, scène synthétique, variation artificielle du projet, banc bidon, fouille d'anciens logs, nouvelle télémétrie ou campagne spéculative. Aucun objectif de réduction arbitraire de la qualité, de la densité ou du territoire pour masquer un coût architectural.

Livrer le correctif complet sur main seulement après autorisation de publication, en fast-forward et en préservant les commits concurrents. Limiter les connexions GitHub : obtenir les fichiers nécessaires, les réutiliser, préparer les modifications groupées avant publication. Aucun écrasement de l'historique, aucune série de micro-commits ou de micro-tickets.

Le livrable de réception reste `run.bat beta sun mg2` : N1/N6 réellement sélectionnés par la chaîne GPU, couverture et raccordements cohérents, diagnostics fidèles, structure incrémentale et BETA normal préservé. Les conditions structurelles sont à corriger avant essai. Les performances réelles, la stabilité matérielle et la qualité visuelle finale seront établies par les essais, sans garantie artificielle de 72 Hz avant mesure.

**Le commit 2 R02/R01 ne débute qu'après réception du commit 1 corrigé.**

---

## Annexe A — Contrat réservé au commit 2 (non exécutable dans le présent correctif)

Cette annexe conserve la suite du mandat d'origine afin que les choix du correctif ne créent pas une seconde intégration MG2. Elle ne constitue pas une autorisation de l'exécuter maintenant.

### R02 — Erreurs géométriques des sources

La structure générique du commit 1 accepte déjà les huit niveaux. Le baker NVIDIA/meshoptimizer et ses erreurs locales restent ceux de `Mg2Pages::Bake`. Les représentations territoriales sont des meshes préparés explicitement ; leur relation géométrique relève de la préparation botanique OASIS, non d'une API NVIDIA de comparaison de meshes arbitraires.

La référence commune devient N7 (bois raffiné et feuillage original), erreur familiale zéro ; les DAG locaux conservent leurs erreurs. Les erreurs familiales sont exprimées en mètres, calculées une fois par source partagée lors de la préparation, non durant la sélection.

- **Feuillage :** remplacer la RMS de `TerritoryFoliageError`. Généraliser `Mg2Canopy::SurfaceError` et `PointCardDistanceSquared` à deux ensembles de cartes. Pour chaque patch convexe source, choisir une carte cible réellement présente et majorer la distance sur les coins ; prendre le meilleur majorant disponible, puis le maximum sur les patches. Faire les deux directions et prendre le maximum. Conserver la marge numérique existante. Exploiter la partition spatiale et les correspondances botaniques sans comparaison exhaustive inutile. Une recherche locale reste conservative si elle trouve un support réel ; ne pas ignorer un patch sans correspondance. Préserver A10 et ses traitements optiques.
- **Bois :** réutiliser `CookStructuralBark`, les placements et `RingSagitta` pour les sections correspondantes de N7. Pour les branches supprimées, borner la distance vers un support effectivement conservé avec extrémités et rayons nécessaires, comme dans le traitement existant des brindilles. Si le bois est entièrement absent, borner les triangles de bois vers les cartes de couronne par patches convexes selon le même principe. Inclure les surfaces nouvelles dans le sens inverse, vers la référence. Le diamètre d'une branche omise n'est pas une borne de déplacement. Pas de nouvelle bibliothèque de mesure.
- **Assemblage :** maximum des bornes de composants, éléments omis compris. Dans `InstallMg2Territory`, remplacer la RMS des échelles par `max_i(s_i × E_i)` pour les transformations uniformes, ou la norme d'amplification maximale si une transformation non uniforme est supportée. `TerritoryCrownGeometry` et les poses de TerrBench permettent une correspondance par spécimen. Vérifier l'équivalence des recettes collectives à leur proxy transformé et inclure une borne de toute différence d'orientation, dimensions ou construction. Ne pas comparer chaque arbre du bloc à tous ses voisins. Les bounds incluent les représentations et leurs descendants de référence.
- Propager les erreurs monotones des niveaux fins vers les niveaux grossiers. Les erreurs familiales sont relatives à N7, pas des incréments à additionner. Réserver l'erreur familiale projetée dans le budget et transmettre le résiduel au DAG local selon le contrat stéréo/hors champ du commit 1. Aucun seuil en mètres, recalcul runtime ou sélecteur parallèle.

### R01 — Huit représentations, une seule famille

Rendre admissibles les huit recettes TERRITORY-03B de `BuildTerritoryTreeLevels` / `BuildTerritoryCrownBlock`. N0/N1 collectifs, N2–N7 instanciés. Conserver le territoire de 100 km², le découpage 250 m / 50 m, la distribution, les sources partagées et les identités.

| Niveau | Couleur diagnostique sRGB | Source |
|---|---|---|
| N0 | Bleu `#2055FF` | Une carte horizontale par couronne |
| N1 | Jaune `#FFE000` | OMM existant, deux cartes par couronne |
| N2 | Magenta `#ED00B5` | Huit cartes par arbre |
| N3 | Vert `#00C640` | 32 cartes, tronc et racines |
| N4 | Orange `#FF8000` | 128 cartes, bois à sections réduites |
| N5 | Cyan `#00DCE8` | Feuillage original, bois à sections réduites |
| N6 | Rouge `#EE2020` | Forêt originale |
| N7 | Violet `#831FE8` | Feuillage original, bois raffiné |

Remplacer `OASIS_TERRITORY_PALETTE` dans `GpuInstanceVisual.h`, dans l'espace colorimétrique attendu par les shaders. La macro est partagée par `common.hlsli` et `phosphor_orbit.hlsl` ; aucun redessin du Tool ni palette dupliquée. Les couleurs décrivent la coupe publiée et ne forcent pas le choix de niveaux. Les huit représentations ne doivent pas nécessairement apparaître simultanément.

Conserver les balises et repères, AUX A (métriques MG2 et seuil demandé/publié), AUX G (compteurs des huit niveaux publiés), seuils 1,1 et 2,0 pixels et `run.bat beta sun mg2`.

Surface minimale du commit 2 : `src/core/Mg2Canopy.h`, `src/app/OrganicForest.cpp`, `src/app/TerrBench.h`, `src/core/GpuInstanceVisual.h`. Adapter des déclarations additionnelles uniquement si nécessaire. Le sélecteur, `Mg2Pages`, les générations et le Tool ne doivent pas nécessiter une deuxième intervention structurelle.

**Fin de la suite contractuelle :** fine tuning et LEAN restent des décisions ultérieures, suivant les premiers résultats.

## Références et portée de l'audit

Les constats et prescriptions ci-dessus reposent sur l'examen statique du commit audité, du mandat initial, du contre-audit, de la contre-expertise et de l'arbitrage. Aucun frametime ni résultat de compilation n'a été mesuré dans la rédaction du présent mandat. Les principes NVIDIA justifient notamment le partage des BLAS, la résidence et les mises à jour partielles ; ils ne constituent pas une interdiction universelle de toute allocation CPU. Les sept corrections relèvent du contrat OASIS et des dépendances observées dans son code.

- [Commit audité][commit] et [mandat original][plan].
- [Guide du parfait assistant au créateur — ajout de la règle de responsabilité technique][guide].
- [NVIDIA RTXMG — Cluster LOD](https://github.com/NVIDIA-RTX/RTXMG/blob/main/docs/ClusterLOD.md).
- [meshoptimizer épinglé](https://github.com/zeux/meshoptimizer/blob/9e1f07b159d3cb777f1c67ed31fc11fd117986f4/demo/clusterlod.h).
- [NVAPI épinglé](https://github.com/NVIDIA/nvapi/tree/51e5aae4bc40c3ccd3fb7d4dfd94256e7bfc496e).

**La conformité technique ne se reporte pas à LEAN. Terminer le raccordement sans dégrader les acquis, puis réceptionner le commit 1.**

[commit]: https://github.com/Tabernacle666/PooLabVR/commit/1d8eefed39ad1209670b9250475efed5b03446d9
[plan]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/docs/PLAN_MG2_NOT_FAKE.md
[guide]: https://github.com/Tabernacle666/PooLabVR/commit/f16b0f8a1a9a003b67417faea1528e02cef5c74e
[rayalloc]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsRayTracing.cpp#L70-L147
[rayterritory]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsRayTracing.cpp#L181-L311
[territorybuild]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsMg2Forest.cpp#L362-L437
[raymap]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsRayTracing.cpp#L422-L483
[raycompute]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/shaders/compute.hlsl#L483-L558
[rayprepare]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsRender.cpp#L1285-L1308
[raygraph]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsRender.cpp#L1606-L1669
[raycommit]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsRender.cpp#L3574-L3590
[reflection]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/shaders/reflection_hit.hlsli#L165
[selectcpu]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/Mg2Pages.cpp#L612-L773
[filtercpu]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsMg2Forest.cpp#L1582-L1740
[filtergpu]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/shaders/mg2_select.hlsl#L133-L165
[filterdispatch]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/shaders/mg2_select.hlsl#L213-L233
[coverage]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/Mg2Pages.cpp#L615-L678
[emptycut]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsMg2Forest.cpp#L1390-L1415
[nativecount]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsMg2Forest.cpp#L717-L730
[publishedcount]: https://github.com/Tabernacle666/PooLabVR/blob/1d8eefed39ad1209670b9250475efed5b03446d9/src/core/GraphicsMg2Forest.cpp#L1258-L1290
