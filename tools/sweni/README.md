# Sweni

Les portraits et la vidéo de contrôle utilisent les sommets et les poses C++ du jeu. La caméra, la lumière et le fond neutre appartiennent à l’outil de révision. Les fichiers bruts et les rendus restent en dehors des assets du jeu. La vidéo montre sept exercices de pose, dont une remontée à travers un plan de coupe et le mouvement de la trompe. Seul le jeu utilise le terrain de la Sweni et ses matériaux.

Pour reproduire les vues de contrôle sous Linux depuis la racine du dépôt, utiliser un compilateur C++20, Blender 4.3 avec Cycles et FFmpeg.

```sh
source_dir="$PWD/tools/sweni"
review_dir="$(mktemp -d)"
g++ -std=c++20 -O3 "$source_dir/specimens.cpp" -o "$review_dir/specimens"
g++ -std=c++20 -O3 -fopenmp "$source_dir/motion.cpp" -o "$review_dir/motion"
cd "$review_dir"
./specimens
blender -b -P "$source_dir/portrait.py" -- all
./motion | ffmpeg -f rawvideo -s 1920x1080 -r 30 -pix_fmt rgb24 -i - -vf scale=1280:720:flags=lanczos -c:v libx264 -crf 15 -pix_fmt yuv420p -movflags +faststart Sweni.mp4
```

Dans OASIS, `run.bat` et `run.bat sweni` ouvrent la clairière en vol libre. **B** rejoint la colline de Lamar en six secondes. **X** suspend ou relance la faune locale. Pour commencer directement à Lamar, utiliser `run.bat faune`. Les tests autonomes sont `tools/test_sweni_life.cpp`, `tools/test_sweni_site.cpp` et `tools/test_fauna_flight.cpp`. Les deux derniers reçoivent le chemin de l’atlas terrestre. Vérifier les ombres, les empreintes à l’échelle des coussinets et les changements de détail dans les deux yeux sur la cible DirectX 12 avant publication.

## Repères visuels pour les retouches

Conserver la caméra, le côté observé, la phase du pas et la taille au garrot entre deux versions. Comparer la silhouette aux photos sous un angle voisin, en tenant compte des écarts de perspective et de posture.

| Vue de contrôle | Références photographiques | Points à contrôler |
|---|---|---|
| `profil`, `Lionne` | [Lionne de profil](https://commons.wikimedia.org/wiki/File%3ALioness_%28Panthera_leo%29_walking_on_the_road_..._%2846232064854%29.jpg) et [en marche](https://commons.wikimedia.org/wiki/File%3ALioness_Walking_Across_%2817386580630%29.jpg) | Vide sous le ventre, remontée du flanc, inclinaison du chanfrein |
| `Lion` | [Lion de face](https://commons.wikimedia.org/wiki/File%3AMale_lion_resting_Maasai_Mara_Kenya.jpg) et [de profil](https://commons.wikimedia.org/wiki/File%3ALion_%28Panthera_leo%29_young_male_portrait_..._%2852503157722%29.jpg) | Volume de la crinière, largeur du museau, menton |
| `raccord`, `trompe`, `boire` | [Éléphant de profil](https://commons.wikimedia.org/wiki/File%3ALoxodonta-africana-Amboseli.JPG) et [trompe repliée](https://commons.wikimedia.org/wiki/File%3AElefante_africano_de_sabana_%28Loxodonta_africana%29%2C_parque_nacional_de_Amboseli%2C_Kenia%2C_2024-05-22%2C_DD_06.jpg) | Continuité entre front, trompe et joues, insertion des défenses et plis en mouvement |
| `Rhinoceros`, `rhino` | [Rhinocéros de trois quarts](https://commons.wikimedia.org/wiki/File%3AWhite_Rhinoceros1.jpg) et [tête basse](https://commons.wikimedia.org/wiki/File%3ASouthern_White_Rhino.jpg) | Bosse de l’épaule, pli de l’encolure et hauteur de la lèvre |
| `narines`, `eau` | [Hippopotame en surface](https://commons.wikimedia.org/wiki/File%3AHippopotamus_%28_Hippopotamus_amphibius%29.jpg) et [en immersion](https://commons.wikimedia.org/wiki/File%3AHippo_%28Hippopotamus_amphibius%29.jpg) | Ouverture des narines, hauteur des yeux et des oreilles par rapport à la surface |

Le jeu ne charge aucune de ces photos. Le test `test_sweni_life` vérifie la continuité de la peau de l’éléphant aux trois niveaux de détail et la position des yeux et des narines pendant l’immersion.
