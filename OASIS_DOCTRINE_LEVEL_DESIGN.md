# OASIS — Doctrine maîtresse de level design
## Intentional Level Design (ILD) — Concevoir le monde avant sa représentation

**Document directeur permanent — 30 novembre 2026**

Le créateur est souverain sur l'expérience. L'agent conçoit les moyens de la concrétiser. La richesse d'OASIS doit provenir de la sophistication intentionnelle de son univers, et non de la sophistication systématique de sa représentation informatique.

Ce document complète [Le parfait assistant au créateur](le%20parfait%20assistant%20au%20createur.md), qui régit la conduite de l'agent. Celui-ci régit les décisions de création du monde, de ses espaces, objets, matériaux, véhicules et systèmes. Il s'applique aux nouveaux assets et aux nouveaux niveaux, pas comme mandat rétroactif de modification du moteur.

## 1. Finalité et invariants

OASIS vise un produit immersif et interactif de qualité AAA, non une démonstration de technologie graphique. L'expérience audiovisuelle et interactive du joueur constitue l'invariant; aucune représentation, architecture informatique, métrique intermédiaire ou technique particulière ne doit se substituer à cet invariant.

- Cohérence de l'univers : début des années 1990 (1990–1994), technologies, matériaux, architecture et objets crédibles pour leur usage et leur époque.
- Ambition matérielle de référence : RTX 5060 Ti 16 Go, Quest 3S, OpenXR, 72 Hz. Le comportement ASW et les mesures internes sont à distinguer; les 36 Hz synthétisés ne constituent pas l'objectif produit.
- La richesse visuelle, la destruction, la circulation et les fonctions explicitement demandées par le créateur sont des acquis à préserver. Aucun retrait arbitraire de catégories visibles, aucune limite universelle de triangles, lumières ou objets.
- Le coût est une propriété de l'asset **dans son contexte d'emploi**, et non seulement de son fichier source.
- Les moyens informatiques doivent servir le monde, pas dicter arbitrairement sa pauvreté.

**Recherche documentaire préalable.** Toute création ou amélioration doit suivre la règle du [guide de l'assistant](le%20parfait%20assistant%20au%20createur.md#2-concevoir-le-chantier) : ancrer l'apparence, le fonctionnement et la présence de l'objet dans des sources réelles, notamment contemporaines de 1990–1994. Justifier les écarts artistiques plutôt que substituer des inventions génériques aux détails attestés. La fidélité recherchée est perceptuelle, historique et fonctionnelle, compatible avec LEAN.

## 2. Les six axes du level design

Ces axes sont des dimensions complémentaires de toute décision de création, non six chantiers de développement. Les exemples LEAN constituent des preuves ou des contre-exemples contextualisés; ils ne garantissent pas les mêmes gains dans une autre scène.

### I — Ontologique : ce qui existe et pourquoi

Définir l'objet, sa fonction, ses propriétés et son rôle dans le monde avant de définir ses moyens de représentation. Distinguer l'objet réellement nécessaire de la complexité héritée d'un modèle ou d'un générateur.

| DO — Concevoir | DON'T — Éviter | Cas LEAN |
|---|---|---|
| Inventorier les fonctions et les contributions réelles au patrimoine | Générer du contenu sans fonction prévue ni contribution perceptuelle | I |
| Représenter une fonction par un objet historiquement crédible et adapté à son usage | Confondre complexité mécanique et qualité de l'expérience | III-C |
| Distinguer identité physique, rôle architectural et comportement optique | Assimiler automatiquement toutes les occurrences d'un matériau à un seul usage | III-D.1 |
| Préserver les fonctions et les identités demandées | Supprimer un objet uniquement parce qu'il est momentanément invisible | II-D |

**Cas fondateur : le luminaire.** Pour un bureau de 1994, un diffuseur blanc mat de 24 × 48 pouces intégré au plafond suspendu constitue un luminaire crédible. La simulation visuelle de chaque ballast, tube et cabochon n'est pas une nécessité ontologique dans cet emploi. III-C remplace 1 067 instances héros par des panneaux utilisant une géométrie structurelle existante, sans supprimer la fonction lumineuse. Le bilan historique comporte toutefois un panneau et une source supplémentaire liés au clipping; ne pas prétendre à l'identité absolue de l'inventaire lumineux.

**Règle :** la fonction précède la représentation. Une nouvelle fonction peut justifier une représentation plus riche; un détail sans fonction ni contribution perceptuelle n'est pas une obligation de fidélité.

### II — Technique : ce que l'objet coûte

Considérer la géométrie, les partitions de rendu, les matériaux, la résidence, les dépendances, les transitions, les coûts optiques et la concurrence pour les ressources. Le nombre de triangles seul ne décrit pas le coût.

| DO — Concevoir | DON'T — Éviter | Cas LEAN |
|---|---|---|
| Regrouper les primitives rigides, opaques et compatibles partageant exactement le même matériau | Multiplier les partitions sans nécessité | II-A, III-A |
| Réutiliser les sommets dont tous les attributs sont identiques | Supprimer des faces sur simple coïncidence, sans preuve d'inutilité après dommage | II-B |
| Concevoir les compositions répétées pour une mutualisation exacte | Multiplier les petites recettes au détriment de compositions plus rentables | II-C, III-B |
| Éviter le travail redondant lorsque l'équivalence est démontrée | Modifier un contrat mémoire ou un système GPU complexe sur un bénéfice hypothétique | II-E, II-E.1, II-E.2 |
| Mesurer le bilan net du système | Additionner des économies locales qui se concurrencent | III-B |

**Cas fondateur : la mutualisation.** III-A réduit 282 routes à 219 (-22,34 %), et 64 237 sommets à 63 139, tout en conservant 68 066 triangles. L'amélioration de résidence est démontrée; celle du temps moyen de rendu ne l'est pas. III-B ajoute des agrégats mais réduit l'économie nette de routes de 21 476 à 17 260 et augmente le ralentissement de 46,844 à 53,237 s. Les petites compositions concurrencent les grandes dans un budget saturé.

**Règle :** une optimisation locale n'est une optimisation que si son bilan global est favorable, ou si un autre bénéfice produit explicitement recherché justifie son coût.

### III — Perceptuel : ce que le joueur peut percevoir

La fidélité perceptuelle s'évalue depuis des positions, angles, distances et mouvements représentatifs de l'expérience. En VR, inclure la stabilité temporelle et la cohérence stéréoscopique, pas seulement une image fixe.

| DO — Concevoir | DON'T — Éviter | Cas LEAN |
|---|---|---|
| Investir dans la silhouette, les grandes surfaces, les détails lisibles et les points d'interaction | Assimiler le détail invisible à la qualité | III-C |
| Justifier les propriétés optiques par leur contribution à l'expérience | Appliquer indistinctement une réflexion structurée à tout usage d'un matériau | III-D, III-D.1 |
| Préserver l'aspect intérieur lorsque l'observateur y accède | Appauvrir une expérience proche pour améliorer une vue lointaine | III-D |
| Tester les motifs fins en mouvement et dans le casque | Supposer qu'un objet opaque, mat et répétitif est nécessairement économique ou stable | III-F |
| Mesurer toute extension de simplification optique | Généraliser une recette locale à des catégories hétérogènes en présumant un gain | III-G |

**Cas fondateur : le hall.** Le sol luxueux conserve ses réflexions structurées depuis l'intérieur. Depuis l'extérieur certain, leur image réfléchie n'est pas requise par l'expérience définie. La contribution spéculaire directe et le comportement intérieur sont conservés. III-D.1 étend cette politique aux 47 revêtements céramiques identifiés selon leur rôle de finition, sans modifier indistinctement la bibliothèque de matériaux. L'amélioration de cadence de III-D est mesurée, mais la causalité GPU et l'économie de rayons ne sont pas isolées.

**Contre-exemple : les stores.** III-F ajoute des stores verticaux blancs PVC, mutualisés, avec trois états. Le ralentissement sur 200–150 m passe de 14,187 à 32,83 s (+131 % environ), et le créateur observe un balayage/scintillement des lames fines; l'état fermé n'est pas confirmé visuellement. Le lot ne retirait pas le mobilier supposément occulté. L'implémentation est rejetée; cela ne condamne pas le concept de store. La cause précise du balayage n'est pas établie.

**Règle :** un détail doit enrichir l'image ou l'interaction, pas simplement augmenter l'information que le moteur tente de restituer.

### IV — Architectural : comment le monde s'organise

L'organisation spatiale est une décision de design et un déterminant du coût. La variété esthétique n'exige pas l'unicité informatique de chaque composant.

| DO — Concevoir | DON'T — Éviter | Cas LEAN |
|---|---|---|
| Employer des dimensions, supports et modules cohérents | Rendre chaque composant unique sans nécessité artistique | II-C |
| Répéter les compositions exactes et varier intentionnellement leurs assemblages | Randomiser systématiquement les composants et leurs transformations | II-C, III-B |
| Définir la fonction des espaces, les circulations et les lignes de visibilité | Meubler systématiquement des volumes sans fonction ou expérience prévue | I |
| Distinguer support, finition, ouverture et équipement | Appliquer la même sémantique à un sol, une cloison et un appareil sanitaire | III-D.1 |
| Vérifier l'occultation sur la géométrie effectivement publiée | Supposer qu'une porte solid ou un masque conceptuel est une occlusion réelle | III-E, III-F |

**Cas fondateur : la structure répétable.** II-C atteint 29 822 routes économisées par agrégation et réduit le P95 de render_ms de 7,69 % par rapport à II-B. Une même recette géométrique peut être partagée par de nombreuses occurrences conservant leurs identités. L'activation de cette représentation en jeu libre et la destruction interactive n'étaient pas démontrées par le seul benchmark architectural.

**Règle :** rechercher la variété dans la composition et la répétabilité dans les composants. Ne pas imposer un damier, un quota ou une répétition visuelle artificielle pour atteindre un compteur.

### V — Interactionnel : ce qui vit, ce qui dort, ce qui se transforme

Distinguer quatre dimensions : existence logique (identité, état, historique), résidence (ressources présentes), visibilité (contribution à la scène) et activité (simulation et interaction). Elles ne sont pas une hiérarchie stricte : un objet invisible peut être actif, un objet visible peut être statique.

| DO — Concevoir | DON'T — Éviter | Cas LEAN |
|---|---|---|
| Conserver les identités canoniques et les états des objets dormants | Imposer une présence GPU permanente à chaque objet existant | II-D |
| Anticiper la réactivation avec des transitions cohérentes | Attendre que le joueur voie un objet manquant pour le charger | II-D |
| Séparer les composants mobiles, destructibles ou individuellement manipulables | Fusionner indistinctement des entités ayant des comportements indépendants | II-A, II-C |
| Vérifier l'état visuel, la collision et l'interaction ensemble | Prendre un état logique ou un compteur de collision pour la preuve du rendu réel | III-E |
| Choisir une granularité de résidence compatible avec les compositions | Fragmenter les propriétaires sans mesurer l'effet sur la mutualisation et la cadence | III-H |

**Cas fondateur : la dormance.** II-D réduit le maximum des candidats caméra de 84 758 à 62 066 (-26,77 %), et le ralentissement cumulé de 77,354 à 48,425 s (-37,40 %), sans diminution significative de render_ms moyen. Les identités sont conservées et la préactivation est anticipée. Les essais de demi-tour, d'intérieur et de destruction restent distincts du parcours CHOKEPOINT. III-H, extension granulaire ultérieure, n'a pas été retenu : ne pas déduire qu'une fragmentation plus fine est toujours préférable.

**Règle :** l'existence d'un objet dans l'univers ne nécessite pas l'occupation permanente de toutes les ressources nécessaires à sa représentation.

### VI — Expérimental : ce qui est prouvé

Une idée artistique, une preuve géométrique et une mesure de performance répondent à des questions différentes. Les trois sont nécessaires lorsque le mandat l'exige.

| DO — Concevoir | DON'T — Éviter | Cas LEAN |
|---|---|---|
| Définir la fin du chantier, les invariants et un comparable avant intervention | Changer simultanément le parcours et le système évalué | I–III |
| Confronter télémétrie et retour du créateur | Disqualifier une observation visuelle parce qu'un compteur est favorable | III-E, III-F |
| Conserver les preuves positives et négatives | Masquer une régression par un changement de métrique, de budget ou de référence | III-B |
| Distinguer mesure, observation, déduction et hypothèse | Attribuer une variation de cadence à un mécanisme GPU non instrumenté | III-D |
| Accepter une règle de design cohérente même sans gain immédiat si elle sert le produit | Exiger artificiellement un gain de chaque décision architecturale | III-D.1 |
| Clore un chantier et vérifier le retour à la base retenue | Poursuivre indéfiniment l'optimisation ou réintroduire une expérience annulée | II-E.1, clôture III |

**Règle :** une expérience négative correctement documentée constitue une acquisition de connaissances, même lorsque son code est annulé.

## 3. Patrimoine expérimental LEAN — étude de cas close

Sources primaires : [plan historique I/II](https://github.com/Tabernacle666/PooLabVR/blob/392e121221a781eb39eff998ab21d4547f6cd7f2/PLAN_OASIS_LEAN.md), [plan final III](PLAN_OASIS_LEAN.md). Captures référencées ci-dessous. Les durées sont celles des intervalles entre images >=25 ms sur le parcours entier, sauf indication contraire. Elles ne sont ni des temps de rendu GPU ni des durées de trajets distincts.

| Étape | Durée (s) | Acquis ou échec | Capture |
|---|---:|---|---|
| Pré-LEAN mutualisé | 121,626 | Référence historique | [ad9543cf](https://github.com/Tabernacle666/PooLabVR/commit/ad9543cf) |
| I | 79,62 | Pertinence du contenu; élimination du patrimoine inutile selon mandat | [916254d7](https://github.com/Tabernacle666/PooLabVR/commit/916254d7dcd20e53695b8936e99f5d4b07c78329) |
| II-A | 77,85 | Regroupement rigide exact, gain modeste | [cbf93008](https://github.com/Tabernacle666/PooLabVR/commit/cbf93008d1fdcf7283c71cab0cb4ad7454a7a04d) |
| II-B | 76,90 | Compaction exacte; visuel amélioré, gain de performance non démontré | [d94aa542](https://github.com/Tabernacle666/PooLabVR/commit/d94aa5429e7d46dd51fce3ff170c0933d458a823) |
| II-C | 77,354 | Consolidation structurelle, P95 interne amélioré | [3d57865d](https://github.com/Tabernacle666/PooLabVR/commit/3d57865d4972d54f3db02714e965273462c67150) |
| II-D | 48,425 | Dormance, slots et candidats réduits | [2cf4d21d](https://github.com/Tabernacle666/PooLabVR/commit/2cf4d21d24302eb60fdc5666d788d2bd09e7d8a1) |
| II-E / E.1 | — | DEVICE_HUNG; filtrage additionnel des clusters abandonné, cause racine non établie | Plan I/II |
| II-E.2 | 48,319 | Réutilisation exacte du BVH; pas de gain majeur démontré | [392e1212](https://github.com/Tabernacle666/PooLabVR/commit/392e121221a781eb39eff998ab21d4547f6cd7f2) |
| III-A | 46,844 | Regroupement des accessoires résiduels | [7d4cbb02](https://github.com/Tabernacle666/PooLabVR/commit/7d4cbb0207e2e649bc9fee2cb1a47fd980c22048) |
| III-B | 53,237 | Concurrence entre agrégats, régression; annulé | [893acbad](https://github.com/Tabernacle666/PooLabVR/commit/893acbad21d334a4698d95d4b581742836e3ae25) |
| III-C | 21,840 | Diffuseurs plats, gain majeur et visuel amélioré | [285ebdf9](https://github.com/Tabernacle666/PooLabVR/commit/285ebdf98302a94815e80706a61e63fb225c927b) |
| III-D | 17,808 | Optique contextuelle du hall, creux médian résorbé | [9637bddb](https://github.com/Tabernacle666/PooLabVR/commit/9637bddba3159c624ff84f3c241f0902556ddaac) |
| III-D.1 | 17,613 | Politique des sols généralisée, stabilité de performance | [58b3b732](https://github.com/Tabernacle666/PooLabVR/commit/58b3b732a10306c531ee5459bb4a2e363abf4541) |
| III-E | 17,377 | États des portes non démontrés visuellement; annulé | [7a977673](https://github.com/Tabernacle666/PooLabVR/commit/7a977673e3c05f7668748fe432f7d7aa87a8bceb) |
| III-F | — | 32,83 s sur 200–150 m, régression visuelle et de cadence; annulé | [40e3d3b9](https://github.com/Tabernacle666/PooLabVR/commit/40e3d3b9cf77d49777f537d880b23bde075c3276) |
| III-G | — | Politique optique des accessoires non retenue, III-D.1 supérieur | [4568dd84](https://github.com/Tabernacle666/PooLabVR/commit/4568dd841ef8021b1db64c4d3aa2eca26a834f40) |
| III-H | — | Résidence granulaire non retenue | [accf956e](https://github.com/Tabernacle666/PooLabVR/commit/accf956e299334c747427a965c1a5b1918b7306b) |

Les liens relatifs de capture pointent vers les commits du dépôt. Les valeurs absentes ne sont pas des zéros : les bilans détaillés de G et H n'ont pas été recalculés pour cette doctrine.

**Bilan :** 121,626 → 17,613 s, soit -85,52 % de durée cumulée de ralentissement. La fraction résiduelle a également changé de nature : cinq tranches successives de 10 m présentaient une médiane >=25 ms après III-A; une seule après III-C; toutes sont sous 16 ms après III-D. Ces chiffres décrivent le parcours mesuré, non une garantie de 72 Hz permanente dans le monde entier.

**Clôture définitive :** [restauration III-D.1](https://github.com/Tabernacle666/PooLabVR/commit/bb99e6c70f911841c1fcf07e9564340e8f1a2893), validée par le créateur : identité moteur exacte, compteurs architecturaux identiques, performances reproduites, 13,825 s sur 200–150 m contre 14,187 s historiquement. Aucun nouveau chantier LEAN n'est autorisé. III-B et III-E/F/G/H restent archivés, pas des travaux à terminer.

### Limites des preuves

- CHOKEPOINT : 300 → 5 m, 5 km/h, 10 s de warmup, forêt désactivée, caméra verrouillée. Les résultats ne représentent pas toutes les situations de jeu libre. Les anciens segments pré-mutualisation COOLPRIT sont d'un protocole différent et ne doivent pas être interpolés en une courbe CHOKEPOINT.
- Les captures III-C et III-D ont chacune une ligne manquante dans leur journal; les valeurs historiques excluent ces lignes sans interpolation. III-C présente également une réserve d'inventaire lumineux.
- Aucun timestamp GPU dans ces comparaisons; ne pas confondre interval_ms, render_ms et temps GPU. ASW modifie la cadence.
- Les compteurs de cuisson ne démontrent pas la visibilité réelle, les rayons évités ou la disponibilité effective d'une interaction.
- Un crash historique à cache froid est documenté en III-D.1; le retour à la normale à cache chaud ne démontre pas une cause ni une résolution définitive.
- Le glitch de balayage vertical signalé par le créateur précède LEAN et n'a pas été résolu par celui-ci. Le présent document ne commande ni sa correction ni la réouverture de LEAN.

## 4. Guide de conception des futurs assets

La qualité n'est pas un plafond de triangles. Le niveau d'investissement dépend du rôle, de la proximité, des interactions et de la multiplication des occurrences. Les catégories ci-dessous sont des applications de la doctrine, non des ordres de modification des assets existants.

| Famille | Investir dans | Éviter |
|---|---|---|
| Véhicules, motocross, VTT | Silhouette d'époque, cockpit, composants mobiles, mécanique manipulable, collisions, matériaux crédibles, audio et comportement | Fusion des pièces indépendantes, complexité invisible systématique, arbitrage du seul nombre de triangles |
| Mobilier et électronique | Ergonomie, silhouette, interfaces, affichages, modules rigides et matériaux communs | Primitives redondantes, détails internes non requis, optique uniforme appliquée à tout |
| Architecture et immeubles | Modules dimensionnels exacts, finitions sémantiques, ouvertures, accès, répétabilité, destruction et transitions | Compositions uniques sans raison, volumes meublés sans fonction prévue, occultation seulement supposée |
| Mobilier urbain et accessoires répétés | Lisibilité, robustesse, matériaux partagés, coût multiplié à l'échelle d'une ville | Traitements spéculaires ou détails fins systématiques sans contribution démontrée |
| Outils et objets manipulables | Prise en main, fonction, état, articulations et conséquences physiques | Simplification de la fonction au nom de la simplicité visuelle |
| Végétation, terrain et éléments atmosphériques | Silhouette, densité crédible, stabilité temporelle, continuité du monde, interaction demandée | Retrait arbitraire des catégories visibles; extrapolation des gains CHOKEPOINT sans benchmark propre |

Un objet mécanique hero de plusieurs millions de triangles peut être justifié sans que chaque vis doive constituer une route de rendu indépendante. Un plafonnier répété mille fois peut être représenté plus simplement sans perdre sa fonction. Ce contraste est l'essence du design intentionnel.

### Concevoir à trois échelles

1. **Objet :** raison d'exister, géométrie, matériaux, partitions, interactions, identité et états.
2. **Composition :** placement, dimensions, répétitions, transformations, relations avec les autres objets, visibilité et cohérence spatiale.
3. **Monde :** multiplicité des occurrences, coûts cumulés, streaming, transitions, concurrence pour les ressources et expérience dans les scènes réellement peuplées.

Les variations doivent répondre à une intention artistique ou fonctionnelle. Partager la géométrie lorsque possible ne signifie pas imposer des clones visuels ni retirer les variations demandées.

## 5. Fiche obligatoire de conception d'un nouvel asset

À renseigner avant la modélisation sous une forme proportionnée à l'asset. Ce n'est pas un formulaire bureaucratique : une chaise peut être définie en quelques lignes, un véhicule ou un immeuble mérite un contrat plus développé. L'agent tranche les choix ordinaires et ne remonte au créateur que les décisions déterminantes sur l'expérience.

| Axe | Questions de conception |
|---|---|
| Ontologie | Fonction et raison d'exister ? Cohérence historique ? Composants réellement nécessaires ? |
| Technique | Partitions rigides/mobiles ? Matériaux partagés ? Coût de la multiplication et du traitement ? |
| Perception | Silhouette et détails dominants ? Usage optique ? Distances, angles et motifs fins à valider ? |
| Architecture | Dimensions réutilisables ? Compositions exactes ? Relations avec les ouvertures et la visibilité ? |
| Interaction | Identités, articulations, collision, destruction et états ? Conditions de résidence et de réactivation ? |
| Validation | Inventaire attendu ? Contrôle visuel et fonctionnel ? Comparable et conditions d'acceptation ? |

### Gabarit directement réutilisable

- **Asset / version / époque :**
- **Fonction et expérience attendue :**
- **Emplois et multiplicité prévisible :**
- **Dimensions et composants :**
- **Géométrie partagée / partitions indépendantes :**
- **Matériaux, rôle optique et émissions :**
- **Identités, états, mobilité, collision, destruction :**
- **Détails perceptuels, contextes proches/lointains, risques temporels :**
- **Compatibilité composition/résidence et transitions :**
- **Inventaire mesurable, test représentatif et critères d'acceptation :**
- **Décisions du créateur, hypothèses et limites non vérifiées :**

Les champs sans objet sont explicitement non applicables. Aucun seuil universel de géométrie, aucune procédure moteur nouvelle n'est instituée par cette fiche.

### Critères de livraison

- Le modèle satisfait le mandat de création et conserve les fonctions et l'apparence approuvées.
- Les données sources et les identités utiles sont propres, cohérentes et réutilisables; les partitions correspondent à de vraies contraintes de matériau ou de comportement.
- L'inventaire est distingué des métriques de rendu et de simulation effectives.
- Le test couvre les conditions qui rendent l'asset pertinent : proximité, multiplicité, mouvement, interaction ou insertion architecturale selon le cas.
- Les régressions constatées, les validations manquantes et les décisions prises sont déclarées; aucun gain ni résultat de compilation n'est inventé.

## 6. Les dix lois de création

1. Tout objet doit avoir une raison d'exister.
2. La fonction précède la représentation.
3. La fidélité se juge dans l'expérience du joueur.
4. Le coût d'un objet se juge également par sa multiplication.
5. La complexité géométrique n'est qu'une dimension de la complexité informatique.
6. L'identité logique doit être indépendante de la résidence.
7. Les propriétés optiques doivent être intentionnelles.
8. La modularité doit être prévue avant la modélisation.
9. Une optimisation locale peut constituer une régression globale.
10. Toute expérience négative doit enrichir le patrimoine de connaissances.

## 7. Gouvernance et transmission

Ce document est une doctrine de création permanente, pas une liste de tickets. Les plans de chantier décrivent les moyens et les travaux actifs; ils n'annulent pas les acquis du présent document. Le créateur peut faire évoluer l'expérience souhaitée; l'agent doit expliciter les implications techniques et intégrer les décisions sans se substituer à lui.

Toute acquisition future de connaissance pertinente pour le level design pourra être ajoutée ici à l'occasion d'un chantier autorisé et validé, en conservant ses sources et ses limites. Une expérience négative ne devient pas une interdiction absolue d'un concept : elle borne ce que nous savons de l'implémentation testée. La doctrine n'autorise ni un nettoyage général des anciens assets, ni un nouveau chantier LEAN, ni une modification du moteur sans mandat.

**Consigne aux agents :** lire ce document et [Le parfait assistant au créateur](le%20parfait%20assistant%20au%20createur.md) avant de concevoir un nouvel asset ou niveau. Appliquer les six axes à l'expérience demandée, exploiter les preuves LEAN sans réintroduire les lots annulés, puis livrer un résultat, ses tests et ses limites. Préserver le patrimoine, la qualité et les fonctions du produit.

**Concevoir intelligemment le monde avant de demander à la machine de le représenter.**
