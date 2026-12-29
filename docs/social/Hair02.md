# Lara17 • Hair02 XPBD

## Essai sur Quest 3S

Au démarrage, Lara a les cheveux libres, longueur de référence, 73 384 fibres, sans vent imposé et à sec. Sur la manette XInput, la croix démarre en mode cheveux.

| Commande | Effet |
|---|---|
| Gauche ou droite | Parcourir les trois densités. Les racines déjà présentes restent aux mêmes endroits. La simulation continue. |
| Bas ou haut | Parcourir trois longueurs. Ce changement réinitialise la chevelure. |
| Back, appui bref | Alterner entre cheveux et expressions du visage. |
| Maintenir Back puis gauche ou droite | Gauche commute le vent d'essai, droite commute le mouillage. Les effets se combinent. |
| Maintenir Back puis bas | Retour à la pose de départ et réinitialisation de la chevelure. Les réglages de densité, longueur, vent et mouillage restent actifs. |
| LB depuis le départ | Entrer en marche. Le stick gauche déplace Lara dans chacune des quatre postures. |
| Stick droit légèrement à gauche ou à droite | Regarder sans pivoter. Un bref coup en butée fait aussi tourner le regard seul. |
| Stick droit en butée horizontale maintenue | Pivoter après le regard. |
| Stick droit maintenu vers le haut en position debout | Se hisser sur la pointe des pieds. Une petite déviation latérale déplace le regard. Maintenir la diagonale haute pour pivoter sur les pointes. |
| Stick droit maintenu en bas | S'accroupir, passer à quatre pattes, puis se coucher pour ramper. Relâcher au niveau voulu. Maintenir vers le haut pour remonter. |
| RB avec la croix | Conserver les poses échantillonnées de Lara17. Ces poses sont indépendantes des postures de marche. |
| Gants VR | Passer la main ouverte dans les cheveux. Les triangles des deux gants visibles servent au contact dès que leur pose est disponible. |

Comparer d'abord la raie, les tempes, les contours des oreilles et la nuque à distance identique. Écarter les cheveux avec une main, glisser une mèche derrière l'oreille puis retirer la main. Observer si le contact résiste au repos et si une secousse de tête le défait. Répéter après mouillage. Le test échoue visuellement si la mèche se remet automatiquement en place, traverse la peau ou demeure soudée à l'oreille. Il n'y a ni attache temporisée ni seuil de secousse.

## Marche et contacts au sol

Les postures, cadences, angles et seuils de manette proviennent de [team/social, dff0cdce](https://github.com/Tabernacle666/PooLabVR/blob/dff0cdce29ed7dd0be9f2ac30fcbf57ba38ac9e1/src/app/LaraWalk.h). Le squelette, les six tenues et les commandes de la chevelure restent ceux de Lara17. La commande X agit sur la posture du joueur.

La zone morte est de 17 %. Après remappage, le seuil de butée de 0,965 et le relâchement à 0,84 évitent de basculer près de la limite. Le regard culmine à 45°. La temporisation de 0,34 s sert aussi à séparer regard et pivot en diagonale, au lieu de tester l'égalité avec un angle atteint progressivement. Pour la diagonale, le seuil vertical de 0,50 sert aussi à distinguer une intention latérale franche. Le rayon minimal de 0,81 permet d'utiliser une manette à course circulaire. Le délai entre changements de posture vient de Social et vaut 0,56 s avant la prochaine temporisation.

La rotation du pied de 0,55 rad reste celle de Social. La montée de cheville vient du point le plus bas de la plante tournée. La paume utilise le même calcul sur la main. Les appuis sont mesurés sur les sommets de peau en coordonnées articulaires, puis réfléchis pour le côté opposé. Le genou prend en compte les poids cuisse et tibia. Le déplacement vers les appuis bas est continu. Chaque segment de membre conserve sa portée pendant la transition. Les appuis de marche visent la dalle du laboratoire. Le solveur capillaire lit aussi la chaussée en dehors de cette dalle.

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
| [XPBD](https://mmacklin.com/xpbd.pdf) | Pas entre images limité à 50 ms comme dans le contrôleur de Lara. 19 balayages de deux couleurs en longueur et trois en courbure | Une paire de couleurs peut propager la tension sur deux segments. Arrondi supérieur de 37 / 2 comme point de départ numérique. Les couleurs séparent les contraintes qui partagent des points. Aucun résultat de convergence présumé. La compliance d'étirement est déduite de EA, celle de flexion de EI avec I = πd⁴/64. |
| Longueur après contacts | Projection unidirectionnelle de la racine à la pointe | Chaque enfant reste à une longueur de segment de son parent. Si le point proposé entre dans une surface, la direction est projetée sur le cercle autorisé par le plan de contact et la sphère de portée. Si le contact est hors de portée, la longueur prime. |
| Inertie | Transport de la seule part du déplacement de racine qui dépasse un segment | Cette part est soustraite du déplacement transmis à l'image suivante. La vitesse après projection est bornée par les vitesses incidentes du point, de la racine et de la surface. La correction géométrique seule ne fournit aucune énergie. |
| Frottement | 0,14 et 0,23 selon le sens du glissement | [Bhushan, figure 5.1a](https://ndl.ethernet.edu.et/bitstream/123456789/54670/1/2.pdf#page=102), cheveux vierges contre film de polyuréthane. Substitut expérimental pour peau et gants. La correction tangentielle est bornée par la réaction normale et le déplacement entrant. Une correction géométrique répétée ne suffit plus à coller une mèche. À tester sur l'oreille. |
| Vent | Air standard 1,225 kg/m³. Traînée quadratique par largeur projetée avec coefficient unitaire | Modèle simplifié de transfert de quantité de mouvement. Le banc impose un flux vers +Z équivalent à la vitesse de chute sur la hauteur front-pointe, environ 3,15 m/s. Le déplacement réel contribue via la vitesse relative. Ce mode ne pilote aucune moto. |
| Mouillage | Masse supplémentaire de 30 %, rapprochement progressif des fibres vers leur guide de la racine à la pointe | [Mesures de sorption rapportées à Manchester](https://pure.manchester.ac.uk/ws/portalfiles/portal/75066660/FULL_TEXT.PDF#page=30). La valeur représente une hypothèse de fibre mouillée. Le regroupement linéaire est une approximation visuelle. Le banc commute deux états sans simulation de gouttes ni séchage. |
| Rendu mat | Quatre bruns de style17.py, exposant 2,2 de LaraReview.h, lampe de SocialLab.h | Rubans stéréo avec couverture fractionnaire sous le pixel et profondeur de la scène. Lumière diffuse simplifiée. Ni passe d'ombre capillaire ni reflet spéculaire dédié. La couleur de la lampe reste celle du décor initial. |

## Vérifications et limites

Les racines lisent les trois sommets animés de leur triangle sur GPU. La hiérarchie de boîtes est réajustée sur les triangles de peau et de gants à chaque image. Les boîtes servent à éliminer des candidats. Les tests de collision utilisent les triangles, sans capsule Bullet, ellipsoïde ou volume de crâne ajouté.

Le contact teste le déplacement du point et le segment de la mèche guide. Le mouvement d'un triangle pendant le pas est approché par celui de son centre. La première entrée sur la trajectoire est prioritaire, avec le segment comme second test. Le gant accepte ses deux faces. Le balayage des boîtes soustrait le déplacement du premier guide à la fois aux surfaces et à la requête. Le contact reste calculé en coordonnées monde. Une seule réaction est conservée par point. Le sol empêche la descente quand les cheveux atteignent la dalle ou la chaussée. Les fibres secondaires héritent du déplacement du guide, avec correction de leur décalage suivant la normale de contact. Une fibre secondaire peut encore couper une courbe très serrée. Il reste à tester les pénétrations, le maintien, les mouvements rapides et la stabilité en stéréo. Il n'y a pas de friction entre guides ou d'articulation indépendante des doigts du gant.

Recalcul hors jeu depuis la racine du dépôt avec un compilateur C++20.

```sh
g++ -std=c++20 -O2 tools/social/measure_hair02.cpp -o measure_hair02
./measure_hair02 art/social roots.csv
```

La dernière colonne de poids est implicite dans le CSV. Le poids du premier sommet vaut 1 − u − w. Chaque masque de fibre identifie les versions où elle est visible. Les tests vérifient les coordonnées, les comptes et l'inclusion des trois populations. Le CSV est facultatif et le jeu n'en dépend pas.

Le test `tools/social/test_hair02_walk.cpp` rejoue 1 183 images à 72 Hz. Il utilise les en-têtes XInput et Bullet du projet. Le lancer depuis la racine, avec `art/social` comme premier argument facultatif. Il vérifie les chaînes articulaires, le regard, les appuis des pointes et des paumes, les pivots et les déplacements jusqu'au retour debout.

### Comparaison hors casque

Sur cette trajectoire, deux reproductions CPU du calcul des guides ont utilisé les 3 196 guides, les triangles de peau de Lara17 et le réglage central à sec. Elles approchent les canaux secondaires du visage et des articulations par leurs os parents. Les mains du joueur sont absentes. Le test de marche seul ne reproduit pas le calcul GPU.

| Mesure sur les 1 183 images | Calcul de 980ff511 | Après correction |
|---|---:|---:|
| Plus grande longueur cumulée d'un guide | 133,40 cm | 55,76 cm |
| Plus grand écart absolu sur un segment | 158,64 mm | < 0,001 mm |
| Nombre maximal de boîtes visitées en une image | 82 151 856 | 29 316 234 |
| Nombre moyen de boîtes visitées par image | 12 899 985 | 12 810 751 |

Ces nombres comptent des opérations et des distances. Le coût GPU, le passage de la main derrière l'oreille et le rendu stéréo demandent un essai dans le casque. Les valeurs de `max_err_before_mm` et `max_err_after_mm` du journal comparent les deux étapes de la nouvelle version dans une même image.

Les marqueurs GPU différés du journal .oasis-local/social-gpu-*.log séparent mise à jour de la surface, solveur et dessin. Ils excluent le chargement et la compilation. Les compteurs skin, glove, floor, stick et slip portent sur les points guides. Ils ne prouvent pas la tenue d'une mèche particulière. Le lanceur résume les temps après fermeture, par réglage. Les captures de pose consignent aussi posture, élévation sur les pointes, regard et rotation. Cible de 72 Hz, budget indicatif de 1 ms pour la chevelure complète. Aucune mesure casque dans cet environnement.
