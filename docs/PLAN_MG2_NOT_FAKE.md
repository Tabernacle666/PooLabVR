# MG2 NOT FAKE — Plan complet d’intégration

**Mandat approuvé le 3 décembre 2026 — PooLabVR / main**  
Commit audité : `194cb973910858d719656d8a8814a1677af2a81a` (TERRITORY-03B).  
Mode de réception : `run.bat beta sun mg2`.  
Deux commits de code, avec réception du premier avant intégration du second. Le présent document n'est pas un commit de code.

## 0. Invariant et décision

L'invariant d'OASIS est l'expérience audiovisuelle immersive et interactive du joueur. MG2, DX12, RTX Mega Geometry et LEAN sont des moyens au service de cet invariant. Cible matérielle : RTX 5060 Ti 16 Go, Quest 3S, 72 Hz natifs (13,89 ms par image), sans verrouillage à 36 fps comme solution de performance.

Le mandat est d'étendre le véritable moteur MG2 aux familles de représentations géométriques, sans sacrifier ses acquis. On valide d'abord la structure, indépendamment de la qualité des représentations; ensuite seulement la mesure d'erreur et les huit niveaux.

La réception visuelle n'a pas encore été faite sur TERRITORY-03B. Ne pas considérer ce commit comme une référence visuelle validée. Conserver son travail géométrique réutilisable, sans sanctuariser son implémentation. Ne pas annuler les autres chantiers de main. Utiliser le parent du commit audité comme référence comparative pour les chemins MG2 préexistants, et le HEAD courant comme base de travail après inspection des modifications concurrentes.

### Les cinq corrections approuvées

| ID | Chantier |
|---|---|
| R03 | Unifier la sélection et la génération des routes sur GPU dans le parcours MG2 existant, sans aller-retour CPU intermédiaire. |
| R04 | Rétablir le fonctionnement incrémental du registre MG2 et de la résidence des instances. |
| R05 | Publier les représentations dans les parcours existants raster, ombres, réflexions et DXR, sans mutation du registre canonique du monde. |
| R02 | Construire une mesure conservatrice de l'erreur géométrique et assurer sa propagation hiérarchique. |
| R01 | Intégrer les huit représentations et leurs relations parent-enfants à la hiérarchie MG2 native. |

Aucun billet distinct pour un changement de ligne, un nettoyage, une assertion, un test ou la suppression d'un ancien chemin : ces obligations appartiennent aux corrections qu'elles accompagnent.

## 1. COMMIT 1 — R03 + R04 + R05 : structure MG2 conforme

**Objet exclusif :** rendre la hiérarchie MG2 capable de sélectionner des représentations collectives et leurs enfants constitués de meshes instanciés et de matériaux partagés. Valider cette capacité sur seulement deux représentations réelles (OMM existant et forêt native, ou équivalent déjà disponible). La fidélité relative, la beauté et le nombre final de niveaux ne sont pas le sujet de ce commit.

### 1.1 R03 — Chaîne native GPU

- Partir du registre et de la hiérarchie MG2 existants; étendre leur contrat pour qu'un parent puisse référencer des enfants transformés, des meshes distincts et des matériaux distincts. Garder les DAG locaux aux meshes, les identités stables, les sources immuables et les mécanismes de partage de géométrie.
- Le catalogue des familles, des transformations et des sources est préparé et résident; les relations ne doivent pas être reconstruites sur CPU à chaque demande caméra.
- La sélection de la famille, la génération/compaction de ses routes actives et la sélection des clusters s'enchaînent sur GPU. Plusieurs dispatches GPU sont permis si le contrat et les dépendances l'exigent; ne pas confondre unification de la chaîne et obligation de fusionner les shaders.
- Supprimer le nouveau détour de TERRITORY-03B : `DispatchForestTerritory` → fence/readback → `CollectForestTerritory` (expansion CPU) → réupload du registre → sélection des clusters. Ne pas le déplacer dans un autre worker ni le dissimuler sous un autre nom.
- Respecter les contrats et limites d'adressage du pipeline de sélection existant, notamment les capacités des buffers, la déduplication des variantes, la politique des géométries hors champ et l'anticipation des deux yeux. Corriger localement la neutralisation de `demandScale` et vérifier la composition des budgets : ne pas créer de billet indépendant.
- Les traitements CPU déjà nécessaires aux contrats existants de construction/publication MG2 et NVAPI ne sont pas interdits par principe. Le critère est l'absence du nouveau readback/expansion/réupload intermédiaire et l'absence de régression du parcours de référence. Tout nouveau passage CPU doit être expliqué par une nécessité réelle de l'API ou du moteur, non par une facilité d'implémentation.
- Pour exercer la structure, utiliser une erreur de test documentée permettant d'obtenir les deux représentations et des zones mixtes avec le sélecteur GPU. Ne pas prétendre que cette erreur provisoire certifie la qualité finale. Aucun rayon de bascule fixé en mètres. Un seuil diagnostique ne doit pas devenir une seconde politique de LOD.

### 1.2 R04 — Incrémentalité et résidence

- Garder les identités logiques des familles et des arbres indépendantes des slots GPU et des représentations courantes. Les relations entre géométries doivent être immuables à travers les changements de caméra.
- Maintenir un registre GPU persistant; lors d'un changement de sélection, produire les deltas de routes et de résidence nécessaires. Aucun changement de caméra ne doit provoquer par principe une reconstruction ou une réexpédition CPU intégrale du registre des instances.
- Conserver le chemin incrémental des tuiles et registres existants. Un nouvel objet, une suppression, un changement de source ou de transformation ne doit pas forcer la réinsertion des objets inchangés. Une sélection complète sur un catalogue GPU résident peut être légitime; cela ne justifie pas un transfert CPU intégral.
- Conserver la réutilisation des CLAS/BLAS et des générations géométriques, les routes TLAS/PTLAS déjà présentes, les limites de résidence et les fences de durée de vie. Ne pas dupliquer les meshes détaillés par arbre ni maintenir deux populations actives superposées.
- Une coupe inchangée ne doit pas entraîner de reconstruction de géométrie/AS ni de republication inutile des routes. Un changement de routes seul ne doit pas imposer une reconstruction des géométries partagées inchangées.
- Les allocations initiales, un reset réel ou une croissance de capacité justifiée sont distincts d'un transfert complet récurrent. Les tracer explicitement.

### 1.3 R05 — Publication cohérente, sans modifier le monde

- Le `WorldRegistry` reste propriétaire de l'identité et de l'état canonique du monde. Une décision de représentation est une décision de rendu; elle n'ajoute, ne supprime et ne transforme pas des objets canoniques.
- Supprimer l'appel territorial de `WorldRegistry::ApplyBatch` depuis la publication de `PrepareForestPages` ainsi que le pointeur `RenderContributions::territoryWorld` s'il n'a plus de raison d'être. Utiliser les routes de rendu dérivées du mécanisme de génération MG2 existant; ne pas créer un second registre canonique.
- La coupe publiée doit identifier sans ambiguïté les parents/enfants actifs, les instances, les transformations, les matériaux et les variantes associées. Raster, ombres, réflexions et rayons consomment la même génération logique. Conserver les règles propres aux rayons hors champ et l'invalidation cohérente du cache d'ombres.
- À tout moment, une région est représentée par son parent ou par tous ses enfants requis, jamais par les deux ni par aucun. Le passage d'une génération à l'autre est cohérent avec la complétion GPU et la durée de vie des ressources des frames en vol.
- Garder la dernière génération valide jusqu'à ce que la suivante soit prête, sans attente bloquante ajoutée sur le thread VR; ce comportement normal du pipeline existant ne dispense pas de produire une génération correcte.
- Supprimer les buffers, copies, métadonnées de publication et chemins spéciaux devenus inutiles. Ne pas laisser un ancien sélecteur territorial actif en parallèle. Le mode BETA normal conserve son comportement.

### 1.4 Réception du commit 1 — obligatoire avant commit 2

**Contrôle technique avant livraison :**
- Comparer le diff avec le chemin MG2 préexistant. Vérifier les ABI C++/HLSL, root signatures, états de ressources, UAV/barrières, fences, files GPU, durées de vie, limites de capacités et contrats NVAPI/DX12/NVIDIA applicables. Ne pas présenter une réussite Vulkan logiciel comme une certification DX12/NVIDIA.
- Vérifier statiquement l'absence du readback intermédiaire et de l'expansion CPU; absence de réupload intégral récurrent; absence de mutation canonique par le rendu. Vérifier que la publication raster/ombres/DXR référence la même coupe.
- Compiler le moteur et les shaders et exécuter les tests automatisables disponibles. Identifier précisément ce qui n'a pas pu être exécuté. Aucun visa architectural fondé uniquement sur des commentaires ou des noms de fonctions.
- Tester sur une petite famille contrôlée : parent seul, enfants seuls, familles mixtes, aller-retour répété, sélection inchangée, changements de caméra et de seuil. Vérifier exclusivité, identités, compteurs, absence de routes orphelines et cohérence des générations.
- Conserver ou réutiliser les diagnostics existants, sans nouveau système de télémétrie parallèle : backend réellement actif, erreurs de publication, nombre de routes/variantes, transferts du registre, CLAS/BLAS construits/réutilisés, slots TLAS/PTLAS, âge de génération, CPU/GPU/frame ms. Les compteurs ne doivent pas confondre références et allocations uniques.

**Réception sur le poste du créateur :**
- Lancer `run.bat beta sun mg2`. Les deux représentations doivent être réellement exercées, notamment leurs transitions. Partir du sol, se déplacer, tourner la tête, prendre de l'altitude ou utiliser le point de vue sur le toit; faire un aller-retour de sélection et une observation immobile.
- Vérifier visuellement : aucune disparition anormale, double forêt, incohérence d'ombre/reflet/rayon, décalage entre yeux, corruption ou crash. Une différence normale de forme entre les deux sources n'est pas un défaut de structure.
- Relever les frametimes et les compteurs existants sur un trajet reproductible, avant/après lorsque possible. Le budget de 13,89 ms reste la cible; aucune promesse de performance non mesurée. La qualité géométrique des deux sources n'est pas un critère de réception du commit 1.
- Le créateur confirme explicitement la stabilité et la cohérence visuelle de la structure avant le commit 2. Ne pas fusionner les deux étapes ni demander de tester les huit niveaux pour valider l'architecture.

Message suggéré : `MG2 NOT FAKE 01 — GPU family routing, incremental residency and coherent publication`.

## 2. COMMIT 2 — R02 puis R01 : mesure d'erreur et huit représentations

**Prérequis :** commit 1 accepté. Utiliser exactement la structure validée; ne pas réintroduire un chemin CPU ou une mutation du monde pour faciliter l'ajout des niveaux.

### 2.1 R02 — Erreur géométrique mesurée et conservatrice

- Définir une référence géométrique explicite pour la famille, incluant le bois et le feuillage. Définir ce que mesure l'erreur et dans quelle unité; documenter le traitement des géométries omises, des cartes alpha et des variations de transformation.
- Remplacer la RMS symétrique pondérée et l'échelle RMS des arbres comme critère de borne par une mesure conservatrice. Une moyenne ou un maximum de quelques échantillons non bornés ne constitue pas une preuve d'erreur maximale. Si une approximation est utilisée, démontrer sa borne et ses hypothèses, notamment pour les surfaces et les éléments supprimés. Ne pas assimiler la fidélité alpha/occlusion à une garantie de distance géométrique.
- Pour une famille, propager une erreur qui couvre ses descendants transformés; conserver le maximum pertinent plutôt que de diluer l'erreur d'un arbre dans le groupe. Les changements d'échelle sont pris en compte; les erreurs cumulées le long d'un chemin ne doivent pas dépasser le budget annoncé.
- Projeter l'erreur en pixels internes selon le contrat MG2 existant, en tenant compte des deux yeux, de la géométrie de la famille et de l'anticipation. Conserver une politique cohérente pour les géométries indirectement visibles; aucun seuil arbitraire en mètres.
- Vérifier les cas limites : erreur nulle, seuil exact, échelle non uniforme si supportée, géométrie omise, parent/enfants, proximité et stéréo. Vérifier la monotonie de la hiérarchie et l'absence de trou. Ne pas inventer des erreurs strictement distinctes si la mesure ne les produit pas.

### 2.2 R01 — Réintégration des huit représentations

Réutiliser les sources déjà préparées dans TERRITORY-03B lorsque leurs données satisfont le nouveau contrat. Le partage des meshes/matériaux, l'identité des arbres et la distribution territoriale sont conservés.

| Niveau | Couleur diagnostique | Source prévue |
|---|---|---|
| 0 | Bleu | Une carte horizontale au sommet de chaque couronne |
| 1 | Cyan | OMM existant, deux cartes par couronne |
| 2 | Vert | Huit cartes par arbre |
| 3 | Vert lime | 32 cartes, tronc et racines |
| 4 | Jaune | 128 cartes et bois à sections réduites |
| 5 | Orange | Feuillage original et bois à sections réduites |
| 6 | Magenta | Bois et feuillage de la forêt originale |
| 7 | Violet | Feuillage original et bois plus raffiné |

Les blocs territoriaux de 250 m et sous-blocs de 50 m du catalogue existant sont des partitions spatiales, non des seuils de LOD. Les adapter seulement si le contrat de hiérarchie l'exige, et documenter toute modification. MG2 décide quelle représentation est admissible; ne pas forcer l'apparition artificielle des huit couleurs ou imposer une distance à un niveau pour la démonstration.

Conserver le mode de revue, la distribution sur 100 km², les balises et repères existants et les huit couleurs dans les shaders existants. AUX A conserve les métriques MG2 et les seuils demandé/publié; AUX G expose les huit compteurs de familles effectivement publiées. Ne pas compter une représentation candidate comme publiée. Le diagnostic ne devient pas un nouveau chemin de rendu.

### 2.3 Réception du commit 2

- Refaire les contrôles de structure du commit 1, puis valider les erreurs géométriques calculées, les transitions parent/enfants et les huit sources.
- Comparer les seuils de 1,1 et 2,0 pixels sur le même trajet et sur un panorama depuis le toit; observer les couleurs, les compteurs, les balises, les ombres et la continuité de la forêt. Les différences doivent résulter de MG2 et de la géométrie mesurée, non d'une table de distances ou d'un artifice du Tool.
- Vérifier la représentation plus fine que la forêt native et celle plus grossière que l'OMM existant. Chaque source doit être utilisable; ne pas exiger que chaque niveau apparaisse dans une vue arbitraire.
- Fournir les résultats de compilation/test disponibles et les limites de la validation. La réception visuelle et la mesure sur NVIDIA/Quest appartiennent au créateur.

Message suggéré : `MG2 NOT FAKE 02 — conservative error and eight native family representations`.

## 3. Repères de code et règles de livraison

Points d'entrée à inspecter, sans imposer une organisation de fichiers artificielle :
- `shaders/mg2_select.hlsl` : `Mg2SelectTerritory`, `Mg2PrepareMain`, `Mg2SelectMain`, compaction et budgets.
- `src/core/GraphicsMg2Forest.cpp` : `DispatchForestTerritory`, `CollectForestTerritory`, `DispatchForestSelection`, `PrepareForestPages`, publication/retirement et invalidation d'ombres.
- `src/core/Mg2Pages.h/.cpp`, `src/core/Mg2Territory.h`, `src/core/GraphicsInternal.h` : contrats de hiérarchie, registre et générations.
- `src/core/GraphicsRender.cpp`, `src/core/RenderContributions.h`, `src/core/WorldRegistry.h/.cpp` : routes de rendu dérivées versus monde canonique.
- `src/app/OrganicForest.cpp`, `src/app/TerrBench.h` : géométries, familles et mesure d'erreur; à préserver en tant que données jusqu'au commit 2.
- `src/app/OrbitTool.cpp`, `shaders/phosphor_orbit.hlsl`, `src/core/GpuInstanceVisual.h` : diagnostics existants.

Travailler sur main, en fast-forward, sans PR ni branche de livraison parallèle. Un commit complet par phase, après autorisation du créateur pour le code. Avant chaque publication, inspecter les changements concurrents; ne pas écraser le travail d'un autre agent. Présenter le SHA, les modifications effectives, les validations réalisées, les résultats non vérifiés et les instructions de réception. L'autorisation de déposer ce plan ne vaut pas autorisation de commiter les deux phases de code.

Référence NVIDIA à confronter au SDK et aux extensions réellement utilisés dans le dépôt : [nv_cluster_lod](https://github.com/nvpro-samples/nv_cluster_lod). Ne pas inventer de conformité ou d'API; vérifier les signatures/contrats du SDK et de NVAPI en vigueur dans le projet.

**Fin du mandat : deux commits d'intégration, puis réception.** LEAN sera décidé à partir des premiers essais; aucun chantier LEAN, contournement anticipé ni dette d'ingénierie reportée n'est planifié ici.
