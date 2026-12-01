# OASIS — FREEPLAY | transfert des acquis LEAN au produit
30 novembre 2026 — plan à exécuter en **deux commits moteur sur main**.

## Mandat

LEAN I–III est définitivement clos sur III-D.1. La restauration [bb99e6c7](https://github.com/Tabernacle666/PooLabVR/commit/bb99e6c70f911841c1fcf07e9564340e8f1a2893) a reproduit les compteurs architecturaux et les performances (13,825 s contre 14,187 s sur 200–150 m). Ne pas rouvrir LEAN, réintroduire ses expériences annulées, ni lancer une nouvelle campagne d'optimisation.

Le but est que les acquis existants fonctionnent réellement en jeu libre, devant comme derrière OASIS, et que les espaces conservés à l'intérieur retrouvent leur qualité et leur fluidité historiques (72 Hz observés par le créateur avant LEAN). Ne pas demander au créateur de tester une capacité dont l'absence est déjà établie par le code.

Référentiels : [doctrine de level design](OASIS_DOCTRINE_LEVEL_DESIGN.md), [manuel de l'assistant](le%20parfait%20assistant%20au%20createur.md), [archive LEAN](PLAN_OASIS_LEAN.md).

## État établi par audit du code

- `benchmark_lean.bat` active `OASIS_ARCHITECTURAL_BENCH=1`. `src/app/AppSession.cpp:2926–2934` appelle `PrepareArchitecturalBenchmark` uniquement sous ce drapeau et rejette les modes hors TERR/COOLPRIT/CHOKEPOINT. **Les agrégats exacts de ce benchmark ne sont donc pas actifs en jeu libre normal.**
- `src/core/building/BuildingPlan.cpp:80–117` contient toujours les recettes canoniques des pièces des deux côtés. Toutefois, `BuildingGeometry.cpp:547–566` exclut explicitement les étages négatifs et les pièces dont `bounds.front>.65f`, puis exige un vitrage avant. **Les bureaux arrière ne sont pas dormants : ils ne sont pas générés.**
- Le rattachement final des fenêtres aux pièces (`BuildingGeometry.cpp:736–771`) et `BuildingSession::PrepareRooms` connaissent déjà les quatre orientations. `BuildingCampus::Tick` appelle la préparation des pièces et `StreamWorktops` pour toutes les lettres en jeu libre. Proximité 16/20 m, verticale 4/5,5 m, préactivation de 5 m, destinations d'ascenseur et brèches : conserver les règles existantes.
- Les améliorations rigides, les diffuseurs plats et la politique des réflexions III-D.1 appartiennent au moteur commun. Le mobilier conservé est réactivable. Le maintien de 72 Hz en intérieur reste à mesurer, pas à supposer.

## Commit 1 — FREEPLAY-01 : activer la représentation collective exacte en jeu normal

**Fichiers principaux :** `src/app/AppSession.cpp`, `src/app/ArchitecturalAggregate.cpp/.h` uniquement si nécessaire.

1. Déclencher la préparation de la représentation collective exacte existante au même stade de l'installation du campus en jeu libre, avant finalisation du catalogue MG2/GPU. Réutiliser le même producteur, sans second pipeline. Conserver les modes de diagnostic, leurs drapeaux et leur comportement historique; ne pas transformer l'export hors ligne en jeu normal.
2. Vérifier les dépendances de `PrepareArchitecturalBenchmark` : `CollectArchitecturalOwnership`, identités WorldRegistry, publication initiale des pièces et accessoires, ressources MG2 et cache. L'installation doit rester unique pour chaque campus; les transitions de résidence ne doivent pas refabriquer continuellement les meshes.
3. Préserver les gardes exacts : aucun transparent, mobile, déformable ou propriétaire incompatible agrégé; aucune modification des budgets, du classement des recettes, du seuil MG2, de la géométrie ni des matériaux. Vérifier le contrat de restitution des descendants canoniques quand un objet dort, revient ou est détruit/altéré. Ne pas désactiver collision, interaction ou destruction pour obtenir un compteur favorable.
4. Confirmer par lecture et instrumentation existante que le jeu libre installe effectivement des routes collectives, et qu'elles sont utilisées dans la coupe effective (pas seulement fabriquées). Conserver le compteur `terr_architecture_shared`; distinguer catalogue installé, agrégats réellement actifs et descendants natifs. Si une incompatibilité concrète empêche l'activation, la résoudre dans ce lot, sans multiplier les architectures ni déclarer livré un simple changement de drapeau.

**Acceptation technique :** chemin libre actif et traçable, équivalence géométrique, identités et transitions préservées. Aucun changement de contenu. Le créateur n'a pas de visite intermédiaire à effectuer. Si un test Windows automatisé est accessible, l'exécuter; sinon déclarer exactement la limite, sans prétendre avoir compilé.

## Commit 2 — FREEPLAY-02 : bureaux des deux façades, résidence directionnelle

**Fichier principal :** `src/core/building/BuildingGeometry.cpp`. Adapter uniquement les dépendances nécessaires de publication et d'inventaire.

1. Utiliser les pièces canoniques déjà présentes dans BuildingPlan pour générer les bureaux et pièces de travail de la façade arrière correspondant aux baies réellement existantes, avec leurs aménagements, portes, éclairage, finitions et accessoires selon les recettes LEAN conservées. Ne pas déplacer, dupliquer ou miroiter à la volée les bureaux avant; chaque pièce possède sa propre identité stable.
2. Modifier conjointement l'exclusion `room.bounds.front>.65f` et le test `glazed` exclusivement orienté avant. Pour une pièce arrière, tester le vitrage arrière réel et le recouvrement de frontage; conserver le clipping des lettres A/S et les règles de géométrie existantes. Vérifier les baies latérales et le rattachement `paneRoom` après clipping. Une pièce sans baie arrière réelle ne doit pas être déclarée visible par une fenêtre fictive.
3. Réutiliser la dormance II-D et `PrepareRooms` / `StreamRoomDecor` / `StreamWorktops` existants. Le patrimoine des deux façades existe au niveau logique; le côté regardé peut être résident, l'autre peut dormir selon les critères actuels. À proximité ou depuis un angle, les deux côtés peuvent légitimement être nécessaires. Ne pas imposer un switch binaire avant/arrière, ni modifier le cône, les marges, la cadence ou les distances de résidence pour masquer une régression.
4. Les bureaux avant, hall, circulation, escaliers, ascenseurs, penthouses et fonctions conservées ne doivent pas régresser. **Ne pas réintroduire les sanitaires supprimés, réseaux techniques internes, pièces aménagées du sous-sol, anciens luminaires, stores III-F ni autres équipements délibérément retirés.** Le périmètre de restauration est celui des espaces de travail arrière et de leur contenu fonctionnel existant; pas une restauration générale pré-LEAN. Conserver la politique des sols III-D.1 et les optimisations déjà retenues.
5. Vérifier les identités des pièces et des parties, les sauvegardes/dégâts existants, les clés de cuisson et les collisions. Préserver les identités avant; ne pas réinitialiser les sauvegardes pour contourner un défaut. La préparation collective du commit 1 doit naturellement couvrir le nouveau patrimoine à l'installation, sans budget élargi arbitrairement.
6. Produire un audit exhaustif par lettre, étage et façade : pièces prévues/générées (par usage), baies liées/non liées, hôtes de mobilier, lumières, identités dupliquées, et causes des exclusions. Vérifier la cohérence des changements de résidence et la publication/restauration des descendants par les compteurs existants ou une instrumentation ciblée. L'agent est responsable de la couverture systématique; le créateur n'a pas à visiter chaque bureau.

**Acceptation technique :** les bureaux arrière existent réellement et sont admissibles à la résidence via leurs fenêtres; le mécanisme est identique à celui de l'avant; les éléments volontairement supprimés restent absents. Le catalogue d'agrégats et la publication effective sont vérifiés sur le patrimoine complet prévu.

## Validation finale — seulement après les deux commits

Pas de test de présence demandé au créateur avant l'intégration effective des deux capacités. Pas de parcours de centaines de bureaux.

- Comparer `benchmark_lean.bat` au socle historique pour surveiller la façade avant, sans modifier son trajet. Le nouveau patrimoine arrière peut changer la composition du catalogue et son budget d'admission : publier les différences et ne pas présenter les compteurs comme devant rester identiques par construction. Ne pas inventer de gain.
- Jeu libre normal : `pull_compile_run.bat cosmos` pour récupérer/compiler le nouveau main (puis `run.bat cosmos` pour les exécutions suivantes). Pas de drapeau de benchmark pour le jeu libre.
- Une seule session représentative : approche avant, contournement arrière, retour vers l'avant/demi-tour, entrée dans le hall et un bureau, ascenseur si utile. Le créateur juge fluidité, qualité et continuité; l'agent exploite les journaux pour valider les agrégats effectivement utilisés, les transitions et la cadence réelle, notamment 72 Hz intérieur. Pas de visite exhaustive.
- Les contrôles de destruction/réactivation et d'identité sont à assurer sur des cas représentatifs et par audit systématique; ne pas exiger de destruction des 544 portes. Ne pas prétendre que le seul CHOKEPOINT les valide.
- Une baisse de performance ou de qualité significative exige une analyse ciblée de FREEPLAY, pas une réouverture de LEAN. Si compilation/VR non accessible à l'agent, le préciser. Ne pas déclarer les 72 Hz confirmés avant une observation ou mesure.

## Livraison et transmission

Deux commits moteur, chacun orthogonal, sur main; pas de branche, reset ou force-push. Le présent dépôt du plan n'est pas un des deux commits moteur et ne les exécute pas. Mettre à jour ce plan avec les deux SHA et les résultats, dans les commits correspondants si possible, sans multiplier les commits triviaux.

**Message au prochain agent :** Lis `PLAN_OASIS_FREEPLAY.md` sur main et exécute FREEPLAY-01 puis FREEPLAY-02. LEAN est définitivement clos sur III-D.1. Active la représentation collective exacte en jeu libre, puis génère les bureaux de l'autre façade et réutilise la résidence multidirectionnelle existante. Préserve les suppressions intentionnelles, les identités et les fonctions. Ne demande pas au créateur de vérifier une capacité avant son intégration; termine avec les SHA, le test final à rouler et les limites réelles de validation.

### FREEPLAY-01 — intégration moteur

- AppSession active le producteur exact avant Configure en Default/Cosmos/Forest/Hall avec catalogue MG2; export et diagnostics gardent leur contrat. Le cache campus est écrit avant l'agrégation; aucun mesh collectif n'est sauvegardé deux fois. Le registre dérivé est recréé à chaque installation.
- La coupe effective journalise une fois `freeplay_architecture_cut` (routes réellement substituées, descendants remplacés, routes installées). Les comparaisons de l'identité, des transformations, des matériaux et des états restent inchangées; les changements de résidence et dégâts restituent les sources natives. Le projectile résout maintenant l'identité collective vers ses seuls descendants canoniques, par surface de la pièce touchée, sans toucher à la collision/laser existants.
- Validation par lecture statique; compilation Windows et VR non effectuées ici. Aucun test intermédiaire demandé au créateur.
