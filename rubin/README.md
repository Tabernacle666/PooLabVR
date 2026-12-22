# Rubin · Prisme

Dans le lanceur sur `integration`, utiliser **Lanceur → Pull | Compile | Restart** puis **Rubin · Quest 3S → Déployer par USB**. Fermer Quest Link et accepter le débogage USB. Débrancher dès que le menu Rubin apparaît. Pour rejouer sans PC, sélectionner Rubin dans les sources inconnues. Le paquet autonome `com.oasis.rubin.quest3s` garde ses propres réglages et son record.

![Galerie de Prisme, vue gauche du rendu Vulkan hors casque](Prisme.webp)

Vue gauche du test de rendu Vulkan sur ordinateur, palette Lagon et fond Kaléidoscope.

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

## Mesure sur le Quest 3S

Le menu indique la fréquence courante lue auprès d’OpenXR. Rubin demande 120 Hz à chaque démarrage de session si le casque le propose. Le budget est de 8,33 ms par paire stéréo. La fréquence du panneau seule ne garantit pas la cadence du jeu.

Choisir **Benchmark** puis A. Le test reprend l’espace VIEW du musée et conserve l’écart des yeux. La tête ne change ni l’angle ni la position de la caméra dans le jeu pendant le test. Le mouvement, les animations et la palette sont identiques à chaque reprise. Le chrono de course reste arrêté. En cas de perte de focus, la mesure du palier en cours repart à zéro.

- 70, 85 et 100 % de la résolution recommandée par axe, chacun avec Nuit, Aurore et Kaléidoscope, puis une ou trois couches pour chaque fond.
- Le palier 19 reprend le premier pour révéler une dérive éventuelle.
- 90 images de stabilisation puis 300 intervalles mesurés par palier, environ 62 secondes au total à 120 images/s. Une charge plus lourde allonge la durée.

Rebrancher et choisir **Rapport Rubin**. Le lanceur copie le dernier rapport dans `.oasis-local/quest3s-rubin.csv`. Chaque palier terminé remplace atomiquement le fichier dans le casque. B ou Y conserve une ligne partielle.

| Colonne | Lecture |
| --- | --- |
| min_hz, max_hz | Fréquence du casque lue pendant la mesure. Zéro indique une lecture indisponible |
| fps, late | Soumissions applicatives par seconde et intervalles supérieurs à 12,5 ms |
| p95_ms, p99_ms, worst_ms | Intervalles entre retours de xrEndFrame, y compris les attentes |
| cpu95_ms | Préparation, géométrie, copie et soumission, hors attente de la chaîne d’images et de la clôture GPU |
| gpu95_ms | Horodatages Vulkan, cellule vide si indisponibles |
| triangles_eye | Médiane des triangles envoyés par œil |
| verdict | ok pour 119,5 à 120,5 Hz, au moins 119 soumissions/s et trois retards au maximum. slow pour une cadence insuffisante, rate pour une fréquence hors cible ou inconnue, cancel pour une interruption |

## Construction

Avec les dépendances Android du projet, lancer `python android/package.py --rubin`. Le résultat est `build/Rubin.apk`. Conserver la clé de test locale `~/.android/rubin-test.p12` ou définir `RUBIN_DEBUG_KEY` pour signer les mises à jour. La clé privée reste hors du dépôt. Les shaders sont fournis en SPIR-V et se régénèrent avec `python nacre/build_shaders.py` et les shader-tools du NDK dans PATH.

Le test `tests/rubin.cpp` se compile seul en C++20. Le test hors casque `tests/rubin_render.cpp` utilise les en-têtes Vulkan, volk et meshoptimizer du projet et se lie avec volk. Arguments facultatifs dans l’ordre distance en mètres, fond de 0 à 2 et palette de 0 à 3. Sans argument, il affiche le menu.
