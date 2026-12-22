# Rubin 1.1 · Prisme

Dans le lanceur sur `integration`, utiliser **Lanceur → Pull | Compile | Restart** puis **Rubin · Quest 3S → Déployer par USB**. Fermer Quest Link et accepter le débogage USB. Débrancher dès que le menu Rubin apparaît. Pour rejouer sans PC, sélectionner Rubin dans les sources inconnues. Le paquet autonome `com.oasis.rubin.quest3s` garde ses propres réglages et son record.

![Galerie de Prisme, vue gauche du rendu Vulkan hors casque](Prisme.webp)

Vue gauche du test de rendu Vulkan sur ordinateur, palette Grenadine et fond Aurore.

## Contre-la-montre

Prisme mesure 12 km sur l’axe de la piste, dénivelé compris. Le vaisseau suit le cap du ruban. En courbe, l’inertie le déporte vers le rail extérieur. Une touchette fait perdre de la vitesse et coupe la poussée. Viser les chevrons jaunes sur les trois voies. Les vingt bandes visent de 1 000 à 1 200 km/h selon l’emplacement. La vitesse de croisière à plein gaz atteint 835 km/h. En relâchant tout, le vaisseau revient à 100 km/h.

| Commande Touch | Action |
| --- | --- |
| Un stick vers le haut ou le bas, puis A | Choisir dans le menu et valider |
| Stick horizontal | Régler une option ou diriger en course |
| RT / LT | Accélérer / freiner |
| Poignées gauche et droite | Aérofreins indépendants. Serrer les deux pour ralentir |
| A en course | Maintenir les gaz ou les relâcher. Freiner annule le maintien |
| B ou Y | Pause, reprise ou interruption du banc |
| X | Couper ou rétablir la musique en course |
| Clic du stick gauche | Recentrer après trois secondes |

Quatre palettes, trois fonds et une ou trois couches de verre. Le filtre agit sur l’ensemble du mix stéréo à 48 kHz. Choix libre ou deux étages passe-bas réglés à 8, 4 ou 2 kHz. La séquence musicale originale tourne à 144 BPM.

Le menu **PostFX** règle le halo et la traînée de vitesse périphérique. Choisir OFF pour rendre directement dans les images OpenXR, ou 4, 8, 16 ou 32 échantillons par pixel. Les deux yeux utilisent des couches d’image séparées. Le tableau de bord est dessiné après les effets.

## Benchmark 12 km

Lancer **Benchmark 12 km → A**. La caméra suit le vaisseau dans l’espace VIEW d’OpenXR avec l’écart stéréo du casque. Sa position et son orientation dans la course restent indépendantes des mouvements de tête. Le pilote utilise les mêmes commandes, la même physique et les mêmes bandes jaunes qu’en jeu. La progression est fixée à un pas de 1/120 s par image soumise. À 120 images/s, le tour dure environ 40,3 s. Un décrochage allonge le temps réel du test. Le tour du joueur et son record restent intacts.

La course se poursuit pendant les changements de réglages. Les **24 secteurs de 500 m** alternent entre trois profils. Chacun revient tous les 1 500 m, au même endroit du motif des galeries. Les pentes et les virages varient. Comparer les mesures d’un même secteur entre deux versions en vérifiant aussi la combinaison utilisée.

| Profil | Fond | Verre | Départ |
| --- | --- | --- | --- |
| 0 | Aurore | 1 couche | 100 % |
| 1 | Kaléidoscope | 1 couche | 85 % |
| 2 | Kaléidoscope | 3 couches | 85 % |

Chaque profil cherche séparément sa limite. Une fois à 100 %, la passe de post-traitement s’active et augmente de 4 à 256 échantillons par pixel tant que les mesures le permettent. En cas de saturation, le prochain essai de ce profil conserve d’abord les effets en réduisant la résolution à 85 %, puis à 70 % si nécessaire. Le banc réessaie ensuite une charge supérieure si la cadence revient. Le niveau effectivement atteint dépend du casque. La fin du tour ne vaut pas preuve de saturation.

Les 24 premières images de chaque secteur stabilisent la mesure. Si le casque perd le suivi ou le focus, le pilote s’immobilise. La reprise exclut à nouveau 24 images, sans rejouer la distance parcourue. B ou Y interrompt le tour et conserve le rapport partiel.

### Lire le rapport

À l’arrivée, rebrancher le casque et cliquer sur **Rapport Rubin** dans le lanceur à jour. Le fichier local est `.oasis-local/quest3s-rubin.csv`. Le format `RUBIN_02` remplace le rapport du test précédent. Le casque actualise le rapport à la fin de chaque secteur. La première et la dernière distance mesurées aux limites des secteurs sont arrondies au millimètre. Le franchissement peut dépasser la limite d’un pas de simulation, sauf à l’arrivée fixée à 12 000 m.

| Colonne | Lecture |
| --- | --- |
| profile, level, scale, sky, layers, fx_taps | Profil, niveau, résolution par axe en %, fond, couches et échantillons de post-traitement par pixel |
| min_hz, max_hz | Fréquence de l’écran lue auprès d’OpenXR. Zéro indique une lecture indisponible |
| frames, seconds, fps, late | Intervalles mesurés entre retours de xrEndFrame, durée, soumissions par seconde et intervalles supérieurs à 12,5 ms |
| p95_ms, p99_ms, worst_ms | Intervalles de soumission, attentes comprises |
| cpu95_ms | Préparation, géométrie, copie et soumission, hors attentes de la chaîne d’images et de la clôture GPU |
| gpu95_ms, post95_ms | Temps GPU total et portion de fin après la scène, post-traitement inclus. La portion est comprise dans le total. Cellule vide si indisponible ou effet désactivé |
| triangles_eye, pauses | Médiane des triangles envoyés par œil et interruptions cumulées |

Rubin demande 120 Hz. La cible correspond à 8,33 ms par paire stéréo. Le rapport mesure la cadence de soumission de l’application, sans compteur de présentation du compositeur.

- **ok** exige entre 119,5 et 120,5 Hz pour tout l’échantillon, au moins 119 soumissions/s et au plus 1 % de retards.
- **saturated** exige cette même fréquence du casque et moins de 117 soumissions/s dans chacune des deux moitiés du secteur. Chaque moitié doit aussi contenir au moins 3 % de retards ou une majorité d’intervalles supérieurs à 1/117 s.
- **marginal** désigne un résultat entre ces deux verdicts. Examiner le CPU, le GPU et les intervalles pour localiser la limite.
- **rate** signale une fréquence hors cible ou inconnue, **short** moins de 80 intervalles exploitables et **cancel** un arrêt manuel.

## Construction

Avec les dépendances Android du projet, lancer `python android/package.py --rubin`. Le résultat est `build/Rubin.apk`. Conserver la clé de test locale `~/.android/rubin-test.p12` ou définir `RUBIN_DEBUG_KEY` pour signer les mises à jour. La clé privée reste hors du dépôt. Les shaders sont fournis en SPIR-V et se régénèrent avec `python nacre/build_shaders.py` et les shader-tools du NDK dans PATH.

Le test `tests/rubin.cpp` se compile seul en C++20. Le test hors casque `tests/rubin_render.cpp` utilise les en-têtes Vulkan, volk et meshoptimizer du projet et se lie avec volk. Arguments facultatifs dans l’ordre distance en mètres, fond de 0 à 2, palette de 0 à 3, échantillons PostFX et couches de verre. Sans argument, il affiche le menu. Avec `--lap`, il soumet les deux yeux sur tout le circuit à 128 × 128 par œil. L’horloge synthétique permet de tester tous les niveaux sur un rendu logiciel. Seul le rapport du casque mesure les performances du Quest.
