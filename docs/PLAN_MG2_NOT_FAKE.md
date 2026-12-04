# MG2 NOT FAKE — Plan d'intégration

PooLabVR / main — Commit audité : `194cb973910858d719656d8a8814a1677af2a81a` (TERRITORY-03B).

**Invariant : l'expérience audiovisuelle immersive et interactive du joueur.** MG2, DX12, RTX Mega Geometry et LEAN sont des moyens. Cible : Quest 3S, RTX 5060 Ti 16 Go, 72 Hz natifs (13,89 ms).

Deux commits de code. Le premier établit la structure; le second introduit la mesure d'erreur définitive et les huit représentations. Ne pas commencer le second avant acceptation du premier.

## COMMIT 1 — R03, R04, R05 : architecture MG2 native

Deux représentations existantes suffisent : OMM et forêt native, ou équivalent. Leur fidélité relative n'est pas le sujet. Conserver le travail géométrique des huit niveaux pour le commit 2.

### R03 — Chaîne GPU native

- Étendre la hiérarchie MG2 pour qu'un parent collectif référence des enfants constitués de meshes partagés, de transformations et de matériaux distincts, en conservant les DAG locaux et les sources immuables.
- Maintenir le catalogue des familles résident. Enchaîner sur GPU la sélection des familles, la génération/compaction des routes et la sélection des clusters, dans le parcours MG2 existant.
- Éliminer le détour introduit par TERRITORY-03B : `DispatchForestTerritory` → attente/readback → `CollectForestTerritory` (expansion CPU) → réupload → sélection des clusters. Plusieurs dispatches GPU sont légitimes; aucun aller-retour CPU intermédiaire.
- Préserver les contrats de sélection MG2 : stéréo, anticipation, déduplication et politique hors champ (dont `demandScale`). Utiliser les erreurs des sources existantes pour exercer les transitions, sans seuil de distance imposé. Leur mesure définitive relève de R02.
- Conserver les traitements CPU nécessaires aux contrats MG2/NVAPI existants; ne pas introduire de nouveaux détours pour éviter l'extension architecturale.

### R04 — Incrémentalité et résidence

- Conserver des identités logiques stables, indépendantes des représentations et slots GPU.
- Maintenir un registre GPU persistant et produire les deltas de routes et de résidence. Supprimer les reconstructions et retransferts intégraux récurrents du registre CPU. Une sélection GPU sur le catalogue résident reste légitime.
- Préserver les mises à jour incrémentales des tuiles, le partage des meshes, la réutilisation CLAS/BLAS, les routes TLAS/PTLAS et les mécanismes de résidence et de durée de vie existants.
- Ne pas reconstruire une géométrie inchangée ni republier une coupe inchangée. Un changement de routes seul ne doit pas imposer de reconstruction géométrique.

### R05 — Publication cohérente

- Une décision de représentation ne modifie pas le monde canonique. Supprimer l'appel territorial à `WorldRegistry::ApplyBatch` depuis `PrepareForestPages` et le couplage `RenderContributions::territoryWorld` devenu inutile.
- Intégrer les routes dérivées à la génération MG2 existante. Raster, ombres, réflexions et DXR consomment une même coupe logique, avec les transformations, matériaux et variantes correspondants.
- Garantir l'exclusivité parent-enfants et la couverture complète, sans superposition ni trou. Respecter les fences, les ressources en vol et l'invalidation des ombres. Conserver la dernière génération valide jusqu'à publication de la suivante, sans blocage ajouté à la boucle VR.
- Retirer les chemins, structures, allocations et copies obsolètes. Préserver BETA normal, les diagnostics existants et le fonctionnement du mode `run.bat beta sun mg2`.

**Livrable :** structure MG2 conforme, incrémentale, stable et visuellement cohérente avec deux représentations réellement interchangeables. La qualité des huit niveaux n'entre pas dans l'acceptation de ce commit.

## COMMIT 2 — R02 puis R01 : erreur géométrique et huit représentations

### R02 — Mesure conservatrice

- Définir la référence géométrique et l'erreur mesurée, en mètres, pour le bois et le feuillage, y compris les éléments omis.
- Remplacer les RMS géométriques et territoriales par une borne conservatrice couvrant les descendants transformés et leurs échelles. Ne pas substituer une moyenne ou un maximum d'échantillons non borné à une borne réelle.
- Propager hiérarchiquement l'erreur et composer les budgets de raffinement de façon cohérente. Projeter en pixels selon le contrat MG2 validé, en tenant compte des deux yeux et de l'anticipation. Distinguer l'erreur géométrique de la fidélité alpha et des occultations.
- Ne pas inventer d'erreurs distinctes, de distances de bascule ou de politique LOD parallèle.

### R01 — Huit représentations

Réintégrer les sources de TERRITORY-03B dans la structure du commit 1, sans réintroduire ses régressions.

| Niveau | Couleur | Source |
|---|---|---|
| 0 | Bleu | Une carte horizontale par couronne |
| 1 | Cyan | OMM existant, deux cartes par couronne |
| 2 | Vert | Huit cartes par arbre |
| 3 | Vert lime | 32 cartes, tronc et racines |
| 4 | Jaune | 128 cartes, bois à sections réduites |
| 5 | Orange | Feuillage original, bois à sections réduites |
| 6 | Magenta | Forêt originale |
| 7 | Violet | Feuillage original, bois plus raffiné |

Conserver les sources et matériaux partagés, la distribution sur 100 km², les balises et les diagnostics existants : AUX A (métriques MG2, seuil demandé/publié) et AUX G (compteurs des huit niveaux effectivement publiés). Les blocs de 250 m et 50 m sont des partitions spatiales, jamais des distances de bascule. MG2 choisit selon l'erreur admissible (1,1 ou 2,0 pixels); aucune couleur n'est forcée.

**Livrable :** huit représentations apparentées, sélectionnées par la structure MG2 validée selon leur erreur géométrique mesurée.

## Cadre de livraison

- Travailler sur `main`, préserver les commits concurrents. Un commit complet par phase, avec autorisation de publication du code.
- Contrôle technique strictement proportionné : revue du code modifié, conformité aux contrats NVIDIA/DX12/NVAPI et compilation normale du moteur et de ses shaders lorsqu'elle est disponible. Corriger les défauts constatés dans le périmètre du mandat.
- **Aucun chantier de validation parallèle ou invasif.** Pas de portage Vulkan, de variation de backend, d'émulation GPU, de banc artificiel, de scène synthétique, de campagnes de tests spéculatifs, de fouille ou de comparaison d'anciens logs. Ne pas créer de nouveaux outils de validation ou de télémétrie. Ne pas bloquer la livraison pour compenser l'absence de matériel par des tests de substitution. Indiquer simplement ce qui a réellement été vérifié et les limites de l'environnement.
- L'acceptation du commit 1 est le seul jalon précédant le commit 2. Aucun protocole de réception imposé au créateur.
- Les corrections locales et le nettoyage du code obsolète appartiennent aux cinq chantiers ci-dessus. Aucun billet artificiel, aucun feature supplémentaire, aucun chantier LEAN planifié.

**LEAN sera décidé après les premiers essais, sur une architecture saine.**
