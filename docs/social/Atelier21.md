# Atelier 21 — chevelure RTX

La source reste Lara20. Le chargeur extrait les trajectoires du modèle au lieu de dessiner les anciennes mèches triangulées. Les autres tenues et les commandes sont inchangées.

| Groupe | Guides dynamiques | Fibres | Segments par fibre | Segments LSS |
| --- | ---: | ---: | ---: | ---: |
| Chevelure courte | 2 400 | 120 000 | 16 | 1 920 000 |
| Chevelure prolongée dans les deux tresses | 600 | 30 000 | 40 | 1 200 000 |
| Sourcils | 0 | 300 | 4 | 1 200 |
| Aisselles | 0 | 236 | 4 | 944 |
| Total | 3 000 | 150 536 | | 3 122 144 |

Les 3 000 guides sont dérivés de 1 033 trajectoires sources. Ils ont 65 400 points de simulation CPU, racines incluses. Les poils courts suivent le rig. Chaque guide porte 50 fibres générées en compute, avec variation de trajectoire et de diamètre. Le solveur utilise inertie, gravité, rappel vers la coiffure, contrainte de longueur et contacts approximatifs à la tête, aux épaules et aux mains. Il ne résout pas les contacts mutuels de toutes les fibres.

Le moteur demande les LSS via NVAPI et construit une BLAS et une TLAS réservées à la chevelure. Le shader par œil utilise une requête primaire et une requête d’auto-ombrage sur les fibres. Pas de remplacement silencieux si le pilote ne prend pas en charge les LSS. Les fibres écrivent la profondeur du rendu opaque. Leur structure de rayons séparée ne les ajoute pas aux réflexions ou aux ombres de la scène entière.

La ligne « Lara RTX LSS prebuild » donne les capacités demandées en octets selon les tailles retournées par le pilote. La ligne « dispatch + stereo draw recorded » signifie que les commandes ont été enregistrées. Ces lignes et le JSON ne sont pas une mesure du nombre de pixels visibles ni une confirmation de fin GPU.

Validation locale hors Windows : compilation DXIL des trois entrées, indexation des segments, chargement du rig, 1 134 combinaisons, 1,81° de flexion du genou au repos Walk et freeze depuis debout. Deux polylignes sans intersection depuis la langue vers le conduit pour les 21 échantillons au repos. Les liquides ne sont pas simulés par ce test. Exécution Windows, pilote NVAPI et chronométrage VR à valider.
