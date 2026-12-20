# Torque sur Quest 3S autonome

Le lanceur démarre désormais la partie en VR. Utiliser `run.bat banc` pour exécuter séparément ce banc hors écran sur la graine 1993. Les mesures ci-dessous concernent son rendu simplifié. Les shaders du jeu et du panneau sont régénérables avec `cmake -P vulkan/compile-shaders.cmake` et glslang 15.1.0.

## Lecture du rapport

- `Elapsed` conserve le chronomètre initial de simulation, panneau et pages. `MG2 selection 1.1px` mesure la préparation CPU des lots à chaque image simulée. `CPU including MG2` mesure les deux phases ensemble sur la même image, après les 61 premières images. Les durées incluent les allocations temporaires.
- `GPU draw x2` mesure une seule passe Vulkan 1.1 multivue avec profondeur inversée, deux couches de 1680 × 1760, matériaux opaques et éclairage simplifié. Chaque seuil utilise la pose finale figée, trois passages de chauffe et vingt mesures par horodatages Vulkan. La médiane et le p95 couvrent les deux yeux ensemble. La soumission est synchrone et isolée. Les copies CPU vers GPU, le retour des pixels, le panneau, le son et OpenXR sont exclus. Les données ne prédisent pas la cadence du casque.
- `Stereo pixels` donne le nombre de pixels écrits dans chaque couche à 1,1 px et le nombre de pixels différents entre elles. Un avertissement signale une couche vide ou deux vues identiques. La première paire est enregistrée dans `build/vulkan-stereo.bmp`. Un contrôle visuel reste nécessaire pour la géométrie et la parallaxe.
- Sans périphérique Vulkan adapté, les séries CPU restent disponibles. Sans horodatage, le dessin est vérifié sans durée GPU. Sur un périphérique Vulkan de type CPU, seule la coupe 1,1 px est dessinée en 420 × 440 par œil pour validation logicielle. La sélection continue à utiliser la focale de référence.

## Reproduire

CMake 3.24+, C++20, Git. Le SDK Vulkan est facultatif. CMake télécharge le chargeur volk. CMake utilise les en-têtes installés ou télécharge Vulkan-Headers v1.4.372. VK_HEADERS peut pointer vers le dossier contenant vulkan/vulkan_core.h. Utiliser un dossier de compilation séparé.

```sh
cmake -S . -B build/vk -DTORQUE_VK_PROBE=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/vk --config Release --parallel
./build/vk/TorqueVkProbe
```

Avec Visual Studio, lancer build/vk/Release/TorqueVkProbe.exe. Le test utilise la révision meshoptimizer du jeu. Chaque relevé VK est la dernière pose de la série MareeMeasure. Les entrées simulent 72 Hz. Les shaders SPIR-V sont inclus. Pour régénérer les tableaux avec glslang 15.1.0 depuis la racine du dépôt, utiliser les commandes suivantes.

```sh
glslang -V --target-env vulkan1.1 -g0 --vn vertCode vulkan/stereo.vert -o vulkan/vert.inc
glslang -V --target-env vulkan1.1 -g0 --vn fragCode vulkan/stereo.frag -o vulkan/frag.inc
```

## Triangles à soumettre pour les deux vues en multiview

| Pose | Lots à 1,1 | 1,1 px | 1,5 px | 2 px |
|---|---:|---:|---:|---:|
| Stratégie | 25 | 574 930 | 392 049 | 338 605 |
| Marche | 37 | 2 801 740 | 2 317 455 | 2 028 803 |
| Vol | 21 | 959 935 | 763 430 | 713 688 |
| Puits | 14 | 134 528 | 124 187 | 122 205 |
| Tactique | 17 | 146 321 | 133 400 | 126 714 |
| Bataille renforcée | 35 | 1 555 064 | 1 125 664 | 844 363 |

Hypothèses de projection dans Probe.h. Champs symétriques de 90° par axe, 64 mm entre yeux, focale de 880 pixels. Le seuil approxime l'erreur à partir de la distance à la sphère. Les poses OpenXR réelles et les projections asymétriques restent à intégrer. Aucune occlusion, atténuation par le brouillard ou remontée de visibilité. Les objets partagent une coupe discrète par modèle et niveau. Le terrain utilise les groupes du DAG, puis élimine les clusters hors champ. Une coupe plus grossière peut avoir des sphères plus grandes et retenir localement plus de triangles. Le comptage exclut panneau et passes secondaires. Éviter toute comparaison directe avec le compteur DXR des triangles touchés.

La coupe globale du terrain soumettait 1 155 200 triangles. À 1,1 px, la sélection locale en conserve 72 019 en stratégie et 75 441 en marche. Contrôler coutures, horizon et rotation rapide en stéréo avant validation. Les données statiques sommets, identifiants de matériau et indices occupent 92,9 Mio hors catalogue CPU, tampons temporaires et cibles de rendu. En marche, recopier 75 441 triangles de terrain en uint32 à 72 Hz coûterait environ 65 Mo/s. Réutiliser les indices entre changements de coupe et mesurer la génération sur ARM.

## Critères de portage

1. Ajouter une cible Android arm64-v8a avec chargeur OpenXR, XR_KHR_vulkan_enable2, swapchain deux couches et passe multiview. Vérifier cube, Touch, SNAP, pause et reprise. Déplacer les sauvegardes vers le stockage privé et remplacer WinMM et SAPI par audio Android et décompte préenregistré.
2. Porter les poses et normales non uniformes, couleurs du catalogue, attributs par instance et panneau vers SPIR-V. Séparer opaques, verre et effets avant dessin. Commencer par tactique et puits. Remplacer les requêtes de rayons par profondeur, ombres locales et sondes de réflexion.
3. Comparer marche et bataille à 1,1 px avant toute dégradation. Employer des coupes par groupe sur les modèles dominants, de l'occlusion conservatrice commune aux yeux et des mises à jour de pages incrémentales. Garder les résultats de simulation indépendants de MT2.
4. Mesurer sur casque pendant 20 minutes avec mouvements de tête, changement de secteur et bataille. Journaliser p95/p99 CPU et GPU séparés, images manquées, mémoire maximale et fréquence thermique. Cible 72 images natives/s, 13,89 ms par image, objectif interne 9,89 ms sur le chemin critique pour conserver 4 ms de marge. Vérifier les poses des deux yeux et les sauvegardes par rapport au PC.

## Priorité mesurée

En marche, Fan représente 2 090 901 triangles et Arch 327 151. Ensemble ils représentent 86,3 % de la pose. Fan seul représente 332 600 triangles en stratégie, 620 284 en vol et 1 106 453 en bataille. Une réduction hypothétique de 80 % sur ces deux modèles en marche ramènerait le total à environ 867 300 triangles. Vérifier en premier le nombre de coupes disponibles, les silhouettes et les pièces minces à distance. Conserver la géométrie source pour les plans proches.
