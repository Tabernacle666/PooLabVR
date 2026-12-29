# Lara17 • Hair02 XPBD

## Essai sur Quest 3S

Au démarrage, Lara a les cheveux libres, longueur de référence, 73 384 fibres, sans vent imposé et à sec. Sur la manette XInput, la croix démarre en mode cheveux.

| Commande | Effet |
|---|---|
| Gauche ou droite | Parcourir les trois densités. Les racines déjà présentes restent aux mêmes endroits. La simulation continue. |
| Bas ou haut | Parcourir trois longueurs. Ce changement réinitialise la chevelure. |
| Back, appui bref | Alterner entre cheveux et expressions du visage. |
| Maintenir Back puis gauche ou droite | Gauche commute le vent d'essai, droite commute le mouillage. Les effets se combinent. |
| Maintenir Back puis bas | Retour à la pose de départ. RB conserve les commandes de pose. |
| LB depuis le départ, puis stick droit | Entrer en marche et orienter la tête. |
| Gants VR | Passer la main ouverte dans les cheveux. Les triangles des deux gants visibles servent au contact dès que leur pose est disponible. |

Comparer d'abord la raie, les tempes, les contours des oreilles et la nuque à distance identique. Écarter les cheveux avec une main, glisser une mèche derrière l'oreille puis retirer la main. Observer si le contact résiste au repos et si une secousse de tête le défait. Répéter après mouillage. Le test échoue visuellement si la mèche se remet automatiquement en place, traverse la peau ou demeure soudée à l'oreille. Il n'y a ni attache temporisée ni seuil de secousse.

## Surface et densité

La version de départ de team/hair02 est 1f2b9117. Le lanceur utilise Lara17.bin, Lara17.face et Lara17.rig. La surface capillaire est une estimation sur le vrai maillage. Lara17 ne comporte pas de masque biologique des follicules.

HairScalp.h utilise les 112 sommets du dernier anneau extérieur de la coiffe sculptée, indices 3472 à 3583 du bloc 28226. Ce contour définit des hauteurs selon l'azimut. Le centre transversal est celui du modèle et l'origine en profondeur est à mi-chemin entre les deux tempes du contour. Le calcul découpe chaque triangle de peau selon les hauteurs interpolées à ses sommets. Il conserve la composante connectée au sommet de la tête. Il exclut ainsi 17 sommets internes et 1,44 cm² de faux cuir chevelu. La coiffe et les accessoires de tresse sont retirés du rendu.

Les positions suivent exactement LaraReview.h et LaraPhysics.h. Coordonnées quantifiées divisées par 16 000, échelle linéaire de 1,6002 / (1,806 − 0,0159375). Aire de chaque triangle découpé égale à la moitié de la norme du produit vectoriel, convertie en cm². Les quatre régions sont une convention de projection par composante dominante de la normale extérieure. Les deux côtés sont réunis. Une frontière anatomique différente changerait le total.

[Étude thaïlandaise, tableau 2](https://pmc.ncbi.nlm.nih.gov/articles/PMC7035527/), colonne femmes, 160 participantes. Chaque densité est une moyenne locale de tiges visibles par cm². On extrapole ces points de mesure à la région correspondante. Les variantes de comparaison ajoutent ou retirent un écart-type régional en gardant le diamètre fixe. Ce sont des essais visuels, sans interprétation de percentile individuel.

| Région | Aire en cm² | Tiges/cm² ± écart-type | Diamètre en µm | Basse | Cible | Haute |
|---|---:|---:|---:|---:|---:|---:|
| Avant | 23,681099 | 153,9 ± 13,5 | 81,2 | 3 325 | 3 645 | 3 964 |
| Sommet | 119,090852 | 162,6 ± 12,9 | 80,7 | 17 828 | 19 364 | 20 900 |
| Côtés | 225,581171 | 133,2 ± 14,2 | 80,3 | 26 844 | 30 047 | 33 251 |
| Arrière | 126,969384 | 160,1 ± 13,6 | 80,1 | 18 601 | 20 328 | 22 055 |
| Total | 495,322505 | Moyenne cible de 148,154 | Moyenne pondérée de 80,395 | 66 598 | 73 384 | 80 170 |

Deux contrôles de plausibilité donnent une idée des différences humaines. Chez [90 femmes en Égypte, tableau 1](https://pmc.ncbi.nlm.nih.gov/articles/PMC9672870/), les densités moyennes avant, temporale et arrière atteignent 189,5, 154 et 180 avec des diamètres de 62,7, 59,8 et 60,9 µm. Des cheveux plus fins peuvent donc être plus nombreux. Dans [une étude américaine, tableau 2](https://pmc.ncbi.nlm.nih.gov/articles/PMC6219221/), les trois moyennes au sommet sont 149, 178 et 226 tiges/cm² selon le groupe. La cible résulte du choix d'un profil complet mesuré sur quatre sites. Elle n'est pas un plafond ni une propriété connue de Lara.

## Paramètres et provenance

| Calcul | Valeur ou règle | Justification et limite |
|---|---|---|
| Racines | Arrondi cumulatif des surfaces par région. Séquence de Halton en bases 2 et 3 convertie en coordonnées barycentriques par racine carrée | Densité par aire réelle, échantillons stables entre essais. Les deux premières bases premières donnent les deux coordonnées de surface. Répartition de fibres individuelles sans modéliser les bouquets folliculaires. |
| Guides | 3 196 | Un centroïde par fragment triangulaire portant au moins une fibre au réglage haut. Les trois densités partagent ces guides. Convergence visuelle et coût à mesurer. |
| Discrétisation | 38 points, 37 segments par guide, 121 448 points simulés | Même résolution longitudinale que tools/social/hair17.py et style17.py pour la coiffure de référence. Un groupe par guide. Les passes de boîtes GPU reprennent les 64 fils de DeformMain, sans limite sur la population. |
| Longueur libre | 38,73 à 55,78 cm en mode central | Distance verticale de chaque ancrage à la pointe de la tresse fournie. Cette approximation de longueur ne tient pas compte de son enroulement. Les variantes ajoutent ou retranchent la proportion de longueur comprise entre nuque et pointe, rapportée à la hauteur front-pointe. |
| Pose initiale | Raie centrale, peigne vers le côté et l'arrière, puis chute derrière les épaules | Proposition artistique. Le rayon de courbure initial vient de la demi-largeur du cuir chevelu. Les repères sont issus de la peau animée. La courbe initiale ne sert jamais de collision ou de rappel élastique. |
| Gravité, masse volumique et module | 9,81 m/s², 1 300 kg/m³ et 4 GPa | Même gravité que LaraPhysics.h. Ordres de grandeur du [modèle de Goldstein et coll.](https://arxiv.org/abs/1204.0371) pour des fibres humaines. La section circulaire est une approximation. |
| [XPBD](https://mmacklin.com/xpbd.pdf) | Pas mesuré entre images. 19 balayages de deux couleurs en longueur et trois en courbure | Une paire de couleurs peut propager la tension sur deux segments. Arrondi supérieur de 37 / 2 comme point de départ numérique. Les couleurs séparent les contraintes qui partagent des points. Aucun résultat de convergence présumé. La compliance d'étirement est déduite de EA, celle de flexion de EI avec I = πd⁴/64. |
| Frottement | 0,14 et 0,23 selon le sens du glissement | [Bhushan, figure 5.1a](https://ndl.ethernet.edu.et/bitstream/123456789/54670/1/2.pdf#page=102), cheveux vierges contre film de polyuréthane. Substitut expérimental pour peau et gants. Le solveur limite la correction tangentielle selon la réaction normale. À tester sur l'oreille. |
| Vent | Air standard 1,225 kg/m³. Traînée quadratique par largeur projetée avec coefficient unitaire | Modèle simplifié de transfert de quantité de mouvement. Le banc impose un flux vers +Z équivalent à la vitesse de chute sur la hauteur front-pointe, environ 3,15 m/s. Le déplacement réel contribue via la vitesse relative. Ce mode ne pilote aucune moto. |
| Mouillage | Masse supplémentaire de 30 %, rapprochement progressif des fibres vers leur guide de la racine à la pointe | [Mesures de sorption rapportées à Manchester](https://pure.manchester.ac.uk/ws/portalfiles/portal/75066660/FULL_TEXT.PDF#page=30). La valeur représente une hypothèse de fibre mouillée. Le regroupement linéaire est une approximation visuelle. Le banc commute deux états sans simulation de gouttes ni séchage. |
| Rendu mat | Quatre bruns de style17.py, exposant 2,2 de LaraReview.h, lampe de SocialLab.h | Rubans stéréo avec couverture fractionnaire sous le pixel et profondeur de la scène. Lumière diffuse simplifiée. Ni passe d'ombre capillaire ni reflet spéculaire dédié. La couleur de la lampe reste celle du décor initial. |

## Vérifications et limites

Les racines lisent les trois sommets animés de leur triangle sur GPU. La hiérarchie de boîtes est réajustée sur les triangles de peau et de gants à chaque image. Les boîtes servent à éliminer des candidats. Les tests de collision utilisent les triangles, sans capsule Bullet, ellipsoïde ou volume de crâne ajouté.

Le contact teste le déplacement du point et le segment de la mèche guide. Le mouvement d'un triangle pendant le pas est approché par celui de son centre. Une seule réaction dominante est conservée. Les fibres secondaires héritent du déplacement du guide, avec correction de leur décalage suivant la normale de contact. Une fibre secondaire peut encore couper une courbe très serrée. Il reste à tester les pénétrations, le maintien, les mouvements rapides et la stabilité en stéréo. Il n'y a pas de friction entre guides ou d'articulation indépendante des doigts du gant.

Recalcul hors jeu depuis la racine du dépôt avec un compilateur C++20.

```sh
g++ -std=c++20 -O2 tools/social/measure_hair02.cpp -o measure_hair02
./measure_hair02 art/social roots.csv
```

La dernière colonne de poids est implicite dans le CSV. Le poids du premier sommet vaut 1 − u − w. Chaque masque de fibre identifie les versions où elle est visible. Les tests vérifient les coordonnées, les comptes et l'inclusion des trois populations. Le CSV est facultatif et le jeu n'en dépend pas.

Les marqueurs GPU différés du journal .oasis-local/social-gpu-*.log séparent mise à jour de la surface, solveur et dessin. Ils excluent le chargement et la compilation. Les compteurs skin, glove, stick et slip portent sur les points guides. Ils ne prouvent pas la tenue d'une mèche particulière. Le lanceur résume les temps après fermeture, par réglage. Les captures de pose consignent densité, longueur, vent et mouillage. Cible de 72 Hz, budget indicatif de 1 ms pour la chevelure complète. Aucune mesure casque dans cet environnement.
