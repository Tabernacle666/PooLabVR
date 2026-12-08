# OASIS — TODO ENGINE / CAPACITÉS

Backlog vivant des capacités générales qui rendent interactif le patrimoine de [todo_design.md](todo_design.md). Les 100 arcs de gameplay servent uniquement à découvrir les besoins ; aucun arc n'est à coder.

## Dispatch

- Priorité initiale : capacités qui débloquent le plus d'assets, puis phénomènes et systèmes spécialisés. Les dépendances priment sur l'ordre si nécessaire.
- [ ] = à intégrer ou à auditer ; [x] = intégré (indiquer commit et validation disponible). Une case ouverte n'implique pas l'absence de code existant.
- Ajouter librement des tâches E-xxx inédites. Un agent peut traiter une tâche ou une famille en un commit cohérent ; pas de découpage artificiel.
- Auditer l'amont/aval avant modification, exploiter les systèmes existants et préserver le contenu. Le chantier d'investigation RTX est indépendant : [PLAN_RTX.md](PLAN_RTX.md). Les travaux compatibles peuvent progresser sans modifier la référence de ce chantier.
- DX12 / OpenXR, RTX 5060 Ti 16 Gio, DDR4 64 Gio, Quest 3S 72 Hz (13,89 ms/image). Simulation locale/événementielle, sommeil des corps, agrégation et résidences adaptées ; ne pas supprimer les effets ou objets pour atteindre un chiffre. Approximer ce qui n'a pas de conséquence perceptible. Validation ciblée par diagnostic ou observation en VR ; distinguer intégré et testé.
- Simulation de jeu : propriétés et interactions génériques, pas de modèle détaillé de dispositifs réels dangereux. Les phénomènes peuvent exister logiquement avant leur rendu avancé.

## P01 — Socle universel (maximum d'assets débloqués)

- [ ] E-001 Identité persistante d'un objet et de ses composants ; état, position, appartenance, provenance. Références stables entre simulation, rendu MG2 et sauvegarde.
- [ ] E-002 Registre de matières physiques indépendant du matériau visuel : densité, friction, rigidité, fragilité, absorption, conductivité, inflammabilité.
- [ ] E-003 Corps rigides : masse, inertie, collision, impulsion, empilement, sommeil/réveil, représentation collision distincte du rendu.
- [ ] E-004 Manipulation VR générique : saisir, poser, lancer, porter à une/deux mains, utiliser les points de préhension ; contraintes et retours.
- [ ] E-005 Composants et assemblages : relation parent/enfant physique et sémantique, attaches amovibles, charnières, glissières, pivots et contraintes.
- [ ] E-006 Interfaces d'action génériques : bouton, poignée, levier, interrupteur, outil et cible compatible ; éviter les scripts par objet.
- [ ] E-007 Conteneurs physiques/logiques : ouverture, fermeture, contenu, capacité, masse cumulée, transfert.
- [ ] E-008 États matière/objet : sale, propre, humide, sec, chaud, froid, usé, endommagé, réparé ; événements de changement.
- [ ] E-009 Outillage universel : appliquer une action compatible avec une matière, une attache ou un composant ; usure et consommation abstraites si pertinentes.
- [ ] E-010 Démontage, assemblage et crafting générique : pièces, compatibilité, ressources consommées, résultat persistant ; pas de recettes spécifiques obligatoires par objet.

## P02 — Destruction, transformation et structure

- [ ] E-011 Dommages localisés : énergie/impulsion de jeu et résistance matière ; distinguer composant abîmé et composite détruit.
- [ ] E-012 Fracture de verre, bois et autres matériaux ; fragments visibles et réutilisables quand pertinents, agrégation des débris secondaires.
- [ ] E-013 Découpe/perforation générique de géométrie compatible ; réutiliser la destruction OASIS existante, actualiser collision et représentation MG2/RTX.
- [ ] E-014 Déformation locale des matériaux souples et tôles, sans exiger immédiatement une simulation continue de tous les objets.
- [ ] E-015 Structure et supports : perte de support, chute, stabilité, contraintes et effondrement local ; cohérence visuelle et physique.
- [ ] E-016 Réparation, remplacement, nettoyage et restauration ; conserver l'identité et l'historique des pièces pertinentes.

## P03 — Électricité et eau fonctionnelles (priorité de gameplay)

- [ ] E-017 Graphe électrique logique : sources, consommateurs, circuits, interrupteurs, panneaux et état alimenté ; connecter les équipements déjà présents.
- [ ] E-018 Pannes, protection et réarmement des circuits : états abstraits de défaut/surcharge ; dépendances entre appareils et panneaux.
- [ ] E-019 Réseau d'eau existant : auditer la topologie et exposer état ouvert/fermé, disponibilité, fuite et connexions des appareils ; ne pas reconstruire le réseau sans motif.
- [ ] E-020 Humidité et dégâts des eaux : état par surface/objet, zone de flaque abstraite, propagation locale simplifiée, effets visuels et séchage.
- [ ] E-021 Interactions eau-électricité : réactions de gameplay configurables (défaut, disjonction, zone dangereuse fictive), cohérence de l'état du réseau et du rendu ; aucune simulation électrique réaliste nécessaire.
- [ ] E-022 Consommation et autonomie : batteries, carburant, eau et autres consommables ; stockage et transfert abstraits.

## P04 — Éléments : feu, vent, eau, terre

- [ ] E-023 Feu : ignition de jeu, état en combustion, propagation locale par matière, extinction et résidus.
- [ ] E-024 Chaleur : température par objet/zone, chauffage, refroidissement, cuisson et détérioration ; transfert simplifié.
- [ ] E-025 Fumée : densité, opacité, visibilité, détection, dissipation ; représentation locale avant simulation volumétrique avancée.
- [ ] E-026 Vent : direction, intensité, volumes locaux, force sur objets légers, végétation et particules ; réutiliser les effets existants.
- [ ] E-027 Ventilation : connexions entre volumes, ventilateurs, portes/clapets ; transport abstrait de chaleur, fumée et humidité.
- [ ] E-028 Eau visible : flaques, gouttes, ruissellement, fuites, réactions aux surfaces ; découplée de la simulation intégrale.
- [ ] E-029 Eau en réseau : volume, débit, pression abstraite, pompes, réservoirs, vannes et conservation utile des ressources.
- [ ] E-030 Flottabilité, courant et immersion ; interaction locale avec objets et véhicules.
- [ ] E-031 Eau avancée : écoulement local volumétrique uniquement lorsque le gain de gameplay justifie le coût ; ne bloque pas E-019 à E-030.
- [ ] E-032 Terre : retrait/ajout de volume, excavation et remblai, mise à jour collision et géométrie ; distinguer sol et structures.
- [ ] E-033 Matière granulaire, érosion et déplacement de terre avancés ; extensions de E-032.
- [ ] E-034 Interaction croisée des éléments : extinction, humidité, chaleur, vent, fumée, poussière et terrain, avec conséquences cohérentes plutôt que scénarios prédéfinis.

## P05 — Habillement et interaction sociale

- [ ] E-035 Habillement modulaire : retirer, porter, échanger des vêtements ; compatibilité avatar, état visuel et équipement.
- [ ] E-036 Apparence, identité et reconnaissance : rôle apparent distinct de l'identité/faction réelle ; règles de perception et d'accès du monde fictif.
- [ ] E-037 Propriété, permissions et contrôle territorial : locaux, objets, véhicules, ressources et changements de contrôle.
- [ ] E-038 Échanges, contrats simples, valeur, inventaire partagé et information entre joueurs ; métiers émergents et facultatifs.
- [ ] E-039 Communication de proximité et radio, informations non omniscientes ; propagation et disponibilité selon les systèmes du jeu.

## P06 — Mécanique et véhicules

- [ ] E-040 Motorisation générique : couple, régime, consommation, activation et panne.
- [ ] E-041 Transmission, engrenage, direction, freinage, suspension et adhérence.
- [ ] E-042 Attelage, levage, traction, treuil, charge suspendue et arrimage.
- [ ] E-043 Hydraulique/pneumatique abstraite : pompe, vérin, articulation, force et charge.
- [ ] E-044 Véhicules : conduite, composants remplaçables, dégâts localisés, déformation de carrosserie, perte progressive de fonctions.
- [ ] E-045 Machinerie : actionneurs et outils compatibles avec les capacités universelles de levage, déplacement, excavation et destruction.
- [ ] E-046 Navigation aquatique et aérienne : comportement dynamique, commandes, énergie et dommages, en réutilisant la base véhicule.

## P07 — Monde vivant et infrastructures

- [ ] E-047 Avatar : mobilité, posture, blessures, fatigue, assistance, portage et soins simulés.
- [ ] E-048 Consommation, alimentation, confort thermique et repos ; granularité de jeu configurable.
- [ ] E-049 Informatique et données de jeu : appareils, supports, contenus persistants, réseau logique, perte/restauration de services.
- [ ] E-050 Caméras, capteurs, drones : observation et transmission d'information dans le monde.
- [ ] E-051 Acoustique : émission, distance, atténuation par matières/obstacles, localisation et événements.
- [ ] E-052 Navigation et accessibilité dynamiques : portes, ascenseurs, escaliers, obstacles, modifications du terrain et du bâtiment.
- [ ] E-053 Comportement animal et animation : déplacement, réactions aux joueurs, objets et environnement.
- [ ] E-054 Combat de jeu et dommages aux objets/avatars : réutiliser les capacités existantes, interactions avec matériaux et structures ; règles fictives configurables.

## P08 — Transversal (à intégrer progressivement, pas à reporter à la fin)

- [ ] E-055 Persistance des états et des modifications : sauvegarde, chargement, versionnement et références stables.
- [ ] E-056 Multijoueur : autorité, réplication des états pertinents, ownership, interactions concurrentes et conflits d'assemblage.
- [ ] E-057 Budget de simulation : spatialisation, sommeil, événements, niveaux de détail physiques et réseau ; découpler fréquence de simulation et fréquence de rendu.
- [ ] E-058 MG2 dynamique : composants actifs, fragments, assemblages et changements d'état ; réutiliser le catalogue et les mécanismes de publication existants, sans pipeline parallèle.
- [ ] E-059 Diagnostic ciblé : coût CPU/GPU, corps actifs/endormis, événements, résidences, changements géométriques et trafic réseau ; activer seulement ce qui est utile au chantier.
- [ ] E-060 Validation de composition : vérifier plusieurs objets d'une même famille et une interaction entre systèmes, sans implémenter de mission ou d'arc dédié.

## Ajouts libres

Ajouter sous une famille existante ou ici : `- [ ] E-061 Capacité générique : résultat observable et dépendances éventuelles.`

## P09 — Nuit noire, optique locale et manipulation ORBIT

Références : [PLAN_ORBIT_MKII.md](PLAN_ORBIT_MKII.md), MICRO-01 à 04, MICRO-TUNE-05 `11466735`, BETA-NIGHT-01 `5916d6c4`. Retour visuel créateur : éclairage bleu de l'écorce par une luciole et rouge du feu arrière effectivement visibles ; halo de luciole accepté. Les captures précèdent les derniers réglages. Les deux derniers commits sont publiés mais leur validation VR n'est pas acquise.

- [ ] E-061 Nuit noire : intervalle naturel bref entre soleil et lune, forêt perceptuellement sans horizon ni limite visible depuis son centre, sans agrandir la carte ni imposer un événement ou une mission. Conserver les lumières locales et la continuité du monde ; ne pas rendre toute la forêt lumineuse. Distinguer cette expérience du preset de test figé.
- [ ] E-062 SKY : rendre intuitifs et persistants la durée du cycle et les proportions jour / lune / noir absolu, avec indication de phase réelle et seek direct. Auditer cohérence de l'horloge soleil/lune, faune et lumière locale. Ne pas écraser les profils avec le preset.
- [ ] E-063 BETA NIGHT : valider `pull_compile_run.bat beta night` et `run.bat beta night`, noir immédiat maintenu, Big Red à son emplacement ordinaire avec phare et feu AR allumés, navette en forêt derrière OASIS avec rally lights actifs. Vérifier collision/sol/position, fallback toit journalisé non conforme au cas nominal ; corriger si nécessaire. Retour à BETA normale sans modification du profil ni de la simulation.
- [ ] E-064 Micro-optique : valider les plages réellement actives de MICRO-TUNE-05 (PBR 0–2000 %, portée luciole .25–2 m, feu AR .25–3 m, proximité 100–600 %, écorce 0–400 %, cabochon avant 0–1200 %). Le beam avant accepté ne change pas ; cabochon visible. Le feu AR ne doit pas perdre brutalement son effet après quelques cm : auditer portée, cône, occlusion et position avant d'ajuster la puissance. Sliders généreux, persistants, effets dissociés ; aucun agrandissement du halo des lucioles. Point chaud avant indépendant si le cabochon seul ne suffit pas, à valider.
- [ ] E-065 FAUNE GUIDE (implémenté, validation VR en attente) : 12 lucioles MAX dans la tuile 10×10 m, exclusivement au contact de végétation résidente devant le joueur. Aucune végétation = aucune luciole visible. Priorité absolue à la lisibilité du décor, pas au corps lumineux ; corps/halo indépendants du PBR (0–15 %, usine 4 %). Répartition et pulsations coordonnées, trajectoires continues, pas de téléportation visible ni essaim supplémentaire hors tuile ; gérer bord de tuile, regard vertical et occlusion sans promesse impossible. Stéréo : un seul état mondial pour les deux yeux.
- [ ] E-066 (implémenté, validation VR en attente) Rémanence optionnelle des lueurs de luciole sur les surfaces effectivement éclairées (pas une traînée écran ni de nouveaux insectes) : ancrage monde/surface, décroissance temporelle, slider persistant 0–5000 ms proposé, zéro sans coût résiduel significatif, maximum permettant environ trois repères simultanés. Budget local et extinction ; ne pas réémettre au travers d'un obstacle ni grossir le halo.
- [ ] E-067 SHADOW-STEREO (implémentation initiale, validation GPU/VR en attente ; voir E067_SHADOW_STEREO.md) : diagnostiquer l'oeil droit grossier et l'oeil gauche fin ; éliminer la politique de partage asymétrique, comparer VRS ON/OFF. GRAPHICS / LIGHTING : LOW/MEDIUM/HIGH commun aux yeux, persistant, ombres conservées. Réduire le travail avant les rayons DXR : LOW blocs 4×4 avec approximation assumée et séparation des surfaces, MEDIUM 2×2 adaptatif, HIGH exact ; ces dimensions sont une piste à valider, pas un gain garanti. Mesurer rayons, Solar.Visibility, Opaque et frametime global ; LOW moins cher réellement ou refusé. Auditer séparément atlas et ombres des lumières locales (dont microsources), pas de pixellisation après calcul HIGH. SER et familles RT indépendants.
- [ ] E-068 ORBIT UDLR (implémenté, validation VR en attente) : SELECT tenu : haut/bas parcourent la liste, gauche remonte, droite entre ; ADJUST tenu : gauche/droite modifie la valeur. Supprimer rotation circulaire, stick.click dans ORBIT et RETOUR en fin de liste ; gérer pages Building/Plaster et groupes vides. Conserver SET, AUX A–Z, auto-snap, profil, zone neutre/hystérésis et répétition contrôlée ; éviter déplacement involontaire. Ne pas modifier commandes hors ORBIT. Seuils : neutre .16, entrée .52, maintien .28 ; axe dominant ×1.10, répétition après 420 ms puis 120 ms pour haut/bas SELECT et gauche/droite ADJUST seulement. Gauche/droite SELECT à impulsion unique, liste bornée, groupe vide quittable à gauche.
- [ ] E-069 Diagnostic optique : vérifier les 3 modes EMISSIF/PBR/PBR+DXR et coût par famille ; SER-02 visuellement accepté sans gain constaté. SER micro non implémenté : ne déplacer vers RayGen que si les mesures le justifient. Conserver BETA/LEAN/FREEPLAY, objectif 72 Hz, validation visuelle du créateur au même niveau que télémétrie.

Aucun arc narratif, portail, nouveau POC ou effet de téléportation n'est autorisé par cette liste. Le caractère troublant de la nuit noire repose d'abord sur l'expérience audiovisuelle de la forêt existante.

## P10 — Canopée continue et voyage aérien

- [ ] E-070 CANOPY — [PLAN_CANOPY_INTEGRATION.md](PLAN_CANOPY_INTEGRATION.md) : coupler étendue selon altitude, détail décroissant des feuilles et retrait distant du bois sans casser les identités MG2 ; réinvestir les gains dans la couverture, puis représentation collective et extension vers 20 × 20 km (400 km²). CANOPY-01 en premier ; plan publié, moteur non modifié.

- [ ] E-072 FORÊT — supprimer la grille perceptible de distribution des arbres, fougères et fruitiers. Remplacer les alignements intra/inter-cellules et motifs répétés par des placements stables, irréguliers, corrélés en groupes et clairières à l'échelle du monde ; mélanger espèces, tailles et orientations continues, sans coutures ni diagonales révélant les cellules. La partition spatiale reste un détail technique invisible. Conserver la population à densité équivalente, les exclusions de bâtiments, les identités et l'architecture GPU CLOD/CLAS/BLAS/PTLAS ; aucun nouveau gestionnaire MG2, aucune compensation par brouillard. Critère créateur : au sol et en déplacement VR, la distribution ne doit plus évoquer une plantation quadrillée. Planifier précisément avant toute intervention moteur ; chantier différé, distinct de l'échelle perceptuelle et de la télémétrie.

## P11 — Personnalisation morphologique du joueur

- [ ] E-071 MORPHOLOGIE : transformer l'acquis du réglage UNREAL d'IMMERSION en personnalisation corporelle indépendante de l'échelle perceptuelle du décor. Retour créateur : la main virtuelle correspond visuellement à sa main réelle autour du réglage 136 ; cette calibration haute devient la référence maximale, la référence basse restant 100. Dans un menu de personnalisation morphologique, utiliser la stature et la pointure (largeur comprise si pertinente) pour moduler la calibration interne entre ces deux bornes, sans exposer le coefficient en pourcentage. Raccorder ensemble la dimension des mains, la portée corporelle et les prises d'escalade, la posture et les transitions travel-to-seat (véhicules et bureaux) ; vérifier les pivots, contacts et contraintes de préhension. Ne pas confondre la taille de la main avec l'amplitude du tracking, ni déduire automatiquement toutes les proportions d'une seule mesure. Conserver les préférences utilisateur et le bouton S, les dimensions du monde, les réglages de confort existants et la liberté de calibration. Chantier différé : aucune modification du moteur maintenant. Référence de l'expérience IMMERSION : `7ee2098`.
