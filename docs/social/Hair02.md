# Lara17 • Hair02 XPBD

## Essai sur Quest 3S

Au départ, Lara est en pose fixe, les cheveux libres à sec, à la longueur de référence et à la densité centrale de 73 384 fibres. Le vent d'essai est coupé. **A seul déclenche le saut**. Si Lara est au sol, elle se relève avant de sauter. Une pression maintenue ne relance pas le saut. Start enchaîne marche, ragdoll, pause du corps, puis marche. La pause de Lara garde le casque et les commandes actifs.

**Back seul** change de page au relâchement. La croix du haut montre l'axe horizontal et celle du bas l'axe vertical. Chaque pression éclaire l'axe utilisé et affiche la nouvelle valeur. La page initiale est Cheveux.

| Page | Gauche et droite | Bas et haut |
|---|---|---|
| Cheveux | 66 598, 73 384 ou 80 170 fibres, mêmes guides | Court, référence ou long. Le changement de longueur réinitialise les mèches |
| Tenue et souffle | Cotton Legacy, Cotton 01 XPBD, Cotton 02 BW | Silence et dix profils audio. **Profil 2 au départ** |
| Visage | Automatique ou l'une des 13 formes de bouche | Automatique ou l'une des quatre expressions des sourcils |
| Météo | Vent coupé ou actif | Pluie coupée ou active |
| Posture | Neuf poses de référence. La sélection quitte la marche ou le ragdoll | Limites articulaires désactivées ou activées |

Les axes cycliques reviennent au début après la dernière valeur. Sur un réglage binaire, gauche ou bas coupe, droite ou haut active. Les anciens raccourcis Back maintenu avec gauche, droite ou bas restent disponibles pour commuter le vent, commuter la pluie ou réinitialiser la pose et les cheveux. Ils conservent la page sélectionnée. Les réglages de coiffure et de météo survivent au retour initial.

| Commande | Action |
|---|---|
| Stick gauche | Déplacer Lara dans chacune des quatre postures |
| Stick droit latéral | Regarder sans pivoter. Maintenir la butée pour tourner après le regard |
| Stick droit vers le haut | Debout, monter sur les pointes. Dévier légèrement pour regarder, maintenir la diagonale haute pour pivoter sur les pointes |
| Stick droit vers le bas | S'accroupir, passer à quatre pattes et ramper. Relâcher au niveau voulu. Haut inverse la progression |
| L3 seul, R3 seul | L3 lâche le corps en ragdoll, R3 commute le vol du joueur |
| Manettes Quest | X change la posture du joueur, Y capture. Les gâchettes pincent et les poignées saisissent. Les triangles des gants visibles participent au contact |
| Gamepad de Lara | B, X, Y, L1, R1, L2 et R2 restent libres. Les gâchettes sont disponibles pour des actions analogiques |

La durée de l'avis vient du paramètre Windows d'accessibilité des notifications. Si la lecture échoue, le repli utilise la durée système du double-clic. Le vrai menu de pause reste prioritaire. Le panneau réutilise son plan stéréo à 1,4 m, sa grille de 720 × 480, ses marges, sa palette et ses lignes de 42 unités. Les deux colonnes prévoient neuf caractères pour le mot le plus long et un espace. Les croix occupent trois cases sur trois avec une marge. Le choix de page et les valeurs passent ensemble au rendu.

Les dix jeux de filtres audio sont repris de [LaraBreath.h dans Social](https://github.com/Tabernacle666/PooLabVR/blob/dff0cdce29ed7dd0be9f2ac30fcbf57ba38ac9e1/src/app/LaraBreath.h). Le cycle respiratoire visuel est conservé. Le délai de 95 ms entre les poses intermédiaires et les plages du visage viennent du contrôleur précédent.

Comparer d'abord la raie, les tempes, les contours des oreilles et la nuque à distance identique. Écarter les cheveux avec une main, glisser une mèche derrière l'oreille puis retirer la main. Observer si le contact résiste au repos et si une secousse de tête le défait. Répéter après mouillage. Le test échoue visuellement si la mèche se remet automatiquement en place, traverse la peau ou demeure soudée à l'oreille. Il n'y a ni attache temporisée ni seuil de secousse.

## Comparer les trois Cotton

Depuis la page initiale Cheveux, relâcher **Back** une fois. Sur la page Tenue et souffle, la croix gauche ou droite change la tenue. Haut et bas règlent toujours le souffle. La pose, le mouvement, le vent et les guides des cheveux sont conservés. Le changement de solveur initialise le tissu dans la pose courante, avec une vitesse relative nulle.

| Affichage | Comportement |
|---|---|
| COTTON LEGACY | Haut et bas d'origine liés aux os. Les 6 431 sommets et les poids proviennent directement du modèle initial. La chevelure garde ses contacts d'origine. |
| COTTON 01 XPBD | Contraintes de longueur des arêtes avec compliance, flexion isométrique et sous-pas calculés à partir du temps de propagation sur une arête moyenne. |
| COTTON 02 BW | Extension et cisaillement par triangle, flexion dièdre, Euler implicite linéarisé et gradient conjugué préconditionné. La tangente utilise une approximation de Gauss-Newton. |

Pour comparer en mouvement, observer le décolleté, les bretelles et la taille pendant une marche suivie d'un saut. Dégager une mèche de l'épaule, puis la laisser retomber. Une capture **Y** indique la version dans le champ `outfit`. À la fermeture, le lanceur sépare les temps CPU du tissu et GPU des cheveux par méthode. Dans le journal, `cotton` vaut 0, 1 ou 2. `cloth` compte les contacts des guides avec le tissu.

### Coupe et matière

Les deux solveurs utilisent la même surface de 2 079 sommets et 3 716 triangles. Le script `tools/social/cotton17.py` conserve la couche extérieure de Legacy, enlève les retours vers la peau, puis simplifie les arêtes courtes en préservant les contours. Il identifie les boucles horizontales de la taille et du bas du haut. Ces deux bandes suivent l'animation. Les autres sommets ont une masse et une vitesse propres. Les neuf échantillons de posture sont conservés. Le changement discret d'échantillon réinitialise le tissu pour éviter une impulsion fictive.

Le matériau commun reprend la masse surfacique de 276 g/m² et les coefficients de faible déformation du tricot côtelé ivoire de [Wang, O’Brien et Ramamoorthi, 2011](https://graphics.berkeley.edu/papers/Wang-DDE-2011-08/material_parameters.pdf). Le modèle utilise la tangente à l'origine et les rigidités de flexion initiales. Il ne reproduit pas toutes les courbes non linéaires mesurées. L'amortissement critique des modes est un choix numérique. La friction utilise comme approximation la borne basse publiée pour le [coton sur peau sèche de l'avant-bras](https://doi.org/10.1007/s11249-020-01341-6). Les espacements au repos viennent de la coupe Coton dans `export.py`.

Les solveurs s’appuient sur [XPBD](https://mmacklin.com/xpbd.pdf), [Small Steps in Physics Simulation](https://mmacklin.com/smallsteps.pdf) et [Large Steps in Cloth Simulation](https://publications.ri.cmu.edu/large-steps-in-cloth-simulation).

### Contacts et limites

La recherche initiale sur les triangles de peau fournit les points de départ du suivi local. Chaque image réévalue les triangles animés du voisinage. Le tissu teste ses sommets et le centre de ses faces. Une recherche locale peut manquer un contact éloigné dans la topologie, notamment un bras qui passe devant le torse. Des intersections restent possibles entre les échantillons.

Le calcul GPU des cheveux lit les triangles rendus du vêtement actif. Les deux faces participent au même test de franchissement et de frottement que les autres surfaces mobiles à deux faces. Aucun ordre dessus ou dessous n'est imposé. Le couplage est à sens unique. Le tissu agit sur les guides, sans réaction des guides sur le tissu. Cette version n'intègre ni le solveur C-IPC complet ni une garantie d'absence d'intersection.

Les trois fichiers Lara17 livrés sont prêts à charger. Pour les reconstruire à partir de Lara16, `style17.py` appelle le traitement Cotton après l'export. Le test autonome `tools/social/test_cotton.cpp` lit les fichiers livrés et rejoue le repos, la marche, le saut et le changement d'échantillon. Il nécessite les mêmes en-têtes et bibliothèques Bullet que la marche. Le rendu DX12 et la fréquence en VR se vérifient sur le poste de jeu.

## Marche et contacts au sol

Les postures, cadences, angles et seuils de manette proviennent de [team/social, dff0cdce](https://github.com/Tabernacle666/PooLabVR/blob/dff0cdce29ed7dd0be9f2ac30fcbf57ba38ac9e1/src/app/LaraWalk.h). Le squelette et les commandes de la chevelure restent ceux de Lara17. La commande X de la manette Quest agit sur la posture du joueur.

La zone morte est de 17 %. Après remappage, le seuil de butée de 0,965 et le relâchement à 0,84 évitent de basculer près de la limite. Le regard culmine à 45°. La temporisation de 0,34 s sert aussi à séparer regard et pivot en diagonale, au lieu de tester l'égalité avec un angle atteint progressivement. Pour la diagonale, le seuil vertical de 0,50 sert aussi à distinguer une intention latérale franche. Le rayon minimal de 0,81 permet d'utiliser une manette à course circulaire. Le délai entre changements de posture vient de Social et vaut 0,56 s avant la prochaine temporisation.

La rotation du pied de 0,55 rad reste celle de Social. La montée de cheville vient du point le plus bas de la plante tournée. La paume utilise le même calcul sur la main. Les appuis sont mesurés sur les sommets de peau en coordonnées articulaires, puis réfléchis pour le côté opposé. Le genou prend en compte les poids cuisse et tibia. Le déplacement vers les appuis bas est continu. Chaque segment de membre conserve sa portée pendant la transition. Les appuis de marche visent la dalle du laboratoire. Le solveur capillaire lit aussi la chaussée en dehors de cette dalle.

## Saut vertical à deux pieds

[Étude sur onze volleyeuses universitaires, méthode et tableau 2](https://www.mdpi.com/2411-5142/8/3/137). La colonne retenue est celle du saut avec balancement des bras avant entraînement. Les chiffres sont des moyennes de plateforme de force. Le bassin de Lara sert d'approximation du centre de masse. Les articulations sont reconstruites par cinématique inverse. Ce modèle ne reproduit pas une capture de mouvement individuelle.

| Grandeur | Origine et emploi |
|---|---|
| Descente de 39,51 cm et saut de 33,84 cm | Profondeur et hauteur mesurées. La hauteur fixe la vitesse de départ par √(2gh) avec la même gravité de 9,81 m/s² que la chevelure. Le vol dure environ 0,525 s |
| Décollage en 992,13 ms | Freinage de 201,41 ms et propulsion de 336,59 ms. La première descente dure donc 454,13 ms |
| Vitesse au début du freinage | Impulsion nette moyenne de 96,46 N·s divisée par la masse moyenne de 72,42 kg, soit environ 1,33 m/s. Le freinage est supposé uniforme, puis des cubiques relient les positions et vitesses aux frontières |
| Appuis et tronc | Même rotation des pointes et mêmes flexions que dans la marche. La plante fournit la montée de cheville et sa dérivée. La puissance de la courbe de déroulé égalise les vitesses au décollage |
| Bras et réception | Le protocole démarre bras au-dessus de la tête. Le passage depuis les bras bas reprend la durée de propulsion, soit 336,59 ms supplémentaires avant la descente. Les épaules parcourent un demi-tour. La réception inverse la trajectoire verticale de préparation pour reprendre la vitesse de chute sans rupture. Ces transitions sont des choix d'animation |

[Étude distincte sur le mouvement de la poitrine, tableau 1](https://pmc.ncbi.nlm.nih.gov/articles/PMC4519221/). Les sauts à terre avec soutien sportif donnent une excursion verticale moyenne de 41 ± 16 mm et une vitesse de pointe de 0,32 ± 0,11 m/s. La population, le geste et le vêtement diffèrent de ceux du premier protocole. Ces repères calibrent le canal 23 du squelette, commun à la peau et aux points de référence de Cotton. Les poids de chaque sommet modulent le déplacement final.

Le changement de vitesse verticale du saut excite une réponse inertielle à amortissement critique, ce qui évite d'ajouter un nombre de rebonds. La solution analytique entre deux pas utilise une seule pulsation ajustée. Le test `fitChest` la recalcule par dichotomie sur la trajectoire de Lara à 72 Hz en visant 41 mm. Il donne **20,8714 rad/s**. La vitesse reste une vérification indépendante. Le test accepte pour le calibrage une erreur maximale d'un pas de quantification du maillage et contrôle aussi les écarts-types publiés. Aucun écrêtage d'amplitude n'est appliqué. Cette réponse s'ajoute à la respiration pour le saut et ne pilote pas le ragdoll.

| Fréquence du rejeu | Hauteur mesurée sous les pieds | Excursion du canal 23 | Vitesse de pointe |
|---|---:|---:|---:|
| 72 Hz | 33,823 cm | 41,00 mm | 0,292 m/s |
| 90 Hz | 33,837 cm | 41,12 mm | 0,294 m/s |
| 120 Hz | 33,840 cm | 41,20 mm | 0,295 m/s |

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
| Longueur après contacts | Retour depuis le dernier point en adhérence, puis contrôle de la longueur depuis la racine | La compression des segments en appui remonte vers les articulations libres. Si deux segments peuvent se plier, l’articulation libre se place sur le cercle commun de leurs sphères de portée, du côté du pli en cours. Chaque segment retrouve sa longueur. Un contact hors de portée peut encore céder. |
| Inertie | Seule la racine est entraînée directement par le crâne | Chaque autre point part de sa position et de sa vitesse en coordonnées monde. La borne de vitesse tient compte du mouvement incident et des surfaces en contact dans la direction admise. Le déplacement de la racine y contribue uniquement sur un segment en tension. |
| Frottement | 0,14 et 0,23 selon le sens du glissement | [Bhushan, figure 5.1a](https://ndl.ethernet.edu.et/bitstream/123456789/54670/1/2.pdf#page=102), cheveux vierges contre film de polyuréthane. Substitut expérimental pour les surfaces du banc. À chaque balayage, la correction tangentielle cumulée est bornée par le coefficient multiplié par la réaction normale cumulée. Le déplacement se mesure par rapport à la surface mobile. Les deux multiplicateurs repartent de zéro à chaque image. Voir le [traitement des contacts XPBD](https://matthias-research.github.io/pages/publications/PBDBodies.pdf#page=7). |
| Vent | Air standard 1,225 kg/m³. Traînée quadratique par largeur projetée avec coefficient unitaire | Modèle simplifié de transfert de quantité de mouvement. Le banc impose un flux vers +Z équivalent à la vitesse de chute sur la hauteur front-pointe, environ 3,15 m/s. Le déplacement réel contribue via la vitesse relative. Ce mode ne pilote aucune moto. |
| Mouillage | Masse supplémentaire de 30 %, rapprochement progressif des fibres vers leur guide de la racine à la pointe | [Mesures de sorption rapportées à Manchester](https://pure.manchester.ac.uk/ws/portalfiles/portal/75066660/FULL_TEXT.PDF#page=30). La valeur représente une hypothèse de fibre mouillée. Le regroupement linéaire est une approximation visuelle. Le banc commute deux états sans simulation de gouttes ni séchage. |
| Rendu mat | Quatre bruns de style17.py, exposant 2,2 de LaraReview.h, lampe de SocialLab.h | Rubans stéréo avec couverture sous le pixel et écriture de la profondeur des échantillons couverts. Lumière diffuse simplifiée. Ni passe d'ombre capillaire ni reflet spéculaire dédié. La couleur de la lampe reste celle du décor initial. |

## Vérifications et limites

Les racines lisent les trois sommets animés de leur triangle sur GPU. La hiérarchie de boîtes est réajustée sur les triangles de peau, de gants et de tissu physique actif à chaque image. Les boîtes servent à éliminer des candidats. Les tests de collision utilisent les triangles, sans capsule Bullet, ellipsoïde ou volume de crâne ajouté.

Le contact teste le déplacement du point et le segment de la mèche guide. Le mouvement d'un triangle pendant le pas est approché par celui de son centre. La première entrée sur la trajectoire est prioritaire, avec le segment comme second test. Le gant accepte ses deux faces. Le balayage des boîtes soustrait le déplacement du premier guide à la fois aux surfaces et à la requête. Le contact reste calculé en coordonnées monde. Un point peut prendre appui simultanément sur le sol et un triangle mobile. Le solveur conserve deux réactions distinctes, chacune avec son propre frottement. La limite d’un triangle mobile par point demeure. Le rendu des fibres secondaires ne conserve qu’une normale par point. Les fibres secondaires héritent du déplacement du guide, avec correction de leur décalage suivant la normale de contact. Une fibre secondaire peut encore couper une courbe très serrée. Il reste à tester les pénétrations, le maintien, les mouvements rapides et la stabilité en stéréo. Il n'y a pas de friction entre guides ou d'articulation indépendante des doigts du gant.

Recalcul hors jeu depuis la racine du dépôt avec un compilateur C++20.

```sh
g++ -std=c++20 -O2 tools/social/measure_hair02.cpp -o measure_hair02
./measure_hair02 art/social roots.csv
```

La dernière colonne de poids est implicite dans le CSV. Le poids du premier sommet vaut 1 − u − w. Chaque masque de fibre identifie les versions où elle est visible. Les tests vérifient les coordonnées, les comptes et l'inclusion des trois populations. Le CSV est facultatif et le jeu n'en dépend pas.

Le test `tools/social/test_hair02_walk.cpp` rejoue 1 183 images à 72 Hz. Il utilise les en-têtes XInput et Bullet du projet. Le lancer depuis la racine, avec `art/social` comme premier argument facultatif. Il vérifie les chaînes articulaires, le regard, les appuis des pointes et des paumes, les pivots et les déplacements jusqu'au retour debout. Il contrôle aussi les pressions de la manette, le déclenchement depuis la position couchée, le calibrage et les trois fréquences du saut.

### Essai au sol et retrait de la main

Reproduction CPU isolée du calcul de `HairSolve` à 72 Hz, avec une dalle plane et un seul guide sec de 51,8 cm, diamètre 81,2 µm. Les 18 premiers segments descendent vers le sol et les 19 suivants reposent à plat. Après trois secondes de stabilisation, la racine descend et remonte de 10 cm suivant une sinusoïde, une fois par seconde pendant quatre secondes. La mesure couvre aussi les deux secondes suivantes. Le témoin sans frottement met les deux coefficients à zéro dans la reproduction uniquement.

| Débattement horizontal de la pointe | 695fcb1c | Avec correction |
|---|---:|---:|
| Coefficients habituels | 112,91 mm | 37,53 mm |
| Frottement nul | 112,96 mm | 88,65 mm |

Dans un essai indépendant, un triangle vertical déplace la mèche latéralement puis disparaît après une demi-seconde. Au bout de 5,5 secondes supplémentaires, le plus grand décalage latéral parmi les points du guide atteint 56,35 mm sur la dalle et 0,16 mm quand la mèche pend librement. L’ancienne version perdait le contact du triangle sur la dalle. Le test réduit ne reproduit ni les triangles du gant complet, ni le crâne, ni le rendu. Les mesures de marche et de stabilité ci-dessous précèdent cette correction.

En VR, abaisser la tête plusieurs fois au-dessus de la dalle, puis déplacer une mèche avec le gant et le retirer. Comparer la forme du pli, le déplacement des pointes par rapport au sol et la reprise de la tension quand la tête remonte. Refaire le geste sur une mèche suspendue. Les compteurs de contact mesurent les réactions du solveur avant le contrôle final des longueurs. Un même point peut produire deux contacts.

### Stabilité et visibilité

À l'arrêt, conserver la norme du mouvement incident permettait à la gravité de relancer une oscillation latérale à chaque correction. La vitesse transmise dépend maintenant de la projection du mouvement incident sur le déplacement permis. Une racine ou un contact en mouvement peut toujours entraîner le guide. Aucun seuil de sommeil, amortissement supplémentaire ou rappel à une coiffure imposée.

Dans une reproduction CPU à tête fixe, sur 936 images à 72 Hz et les 3 196 guides, le déplacement absolu des pointes a été moyenné sur la dernière seconde. Le tableau sépare la moyenne et le plus grand déplacement individuel observé dans la même fenêtre. Les poses secondaires du visage, la respiration et les gants du joueur sont absents.

| Essai | Moyenne par image | Maximum individuel |
|---|---:|---:|
| À sec, version 93a465cb | 6,641 mm | 12,89 mm |
| À sec, projection de la vitesse | 0,166 mm | 7,38 mm |
| Dernière seconde après la rafale | 0,339 mm | 23,58 mm |

Le vent actif des images 432 à 503 produit une moyenne de 12,57 mm par image. Après la rafale, quelques guides restent plus mobiles que la moyenne. Sur un saut séparé à 72 Hz, un guide sur seize, soit 200 guides, donne une chute verticale moyenne racine-pointe de 46,62 cm avant le saut, un minimum de 41,50 cm pendant le mouvement et une moyenne de 45,59 cm sur la dernière seconde du rejeu.

La passe de présentation peut substituer le ciel à une couleur dont la profondeur vaut zéro. Auparavant le dessin des cheveux laissait la profondeur de l'arrière-plan. Les fibres passent désormais après les opaques et avant les vitres. Un échantillon couvert écrit sa propre profondeur, un échantillon écarté conserve la scène. L'élargissement des rubans sous le pixel agit uniquement sur les coordonnées de l'image. Le masque des surfaces animées permet d'omettre une partie secondaire absente sans couper les cheveux. La peau portant les racines reste indispensable.

La couverture utilise un rang fixe par fibre partagé entre les yeux. Le multiplicateur 0x9e3779b9 est la partie entière de (φ − 1) × 2³². La permutation par le nombre d'or disperse les identifiants voisins. Le rang utilise le milieu des intervalles des 24 bits de poids fort, précision du flottant simple. Le seuil est la largeur projetée en pixels, sans opacité choisie à la main. Pour toute largeur uniforme, `measure_hair02` mesure l'écart maximal à la fraction théorique sur l'ensemble des identifiants. Il vaut 0,1044 point de pourcentage au plus en basse densité, 0,0898 au centre et 0,0035 en haute densité. Cette vérification ne mesure ni les superpositions, ni le grain, ni la stabilité visuelle locale quand le joueur bouge.

Pour contrôler la profondeur dans les deux yeux, placer une même mèche devant la peau, le ciel, le bord du toit et la vitre en déplaçant la tête. Vérifier que le bord opaque masque la mèche, que le ciel la laisse visible et que les vitres se superposent dans le bon ordre. Cette correction porte sur l'occultation. Les murs et le toit ne sont pas des surfaces physiques du solveur capillaire.

### Comparaison de la marche hors casque

Sur les 1 183 images de marche, deux reproductions CPU du calcul des guides ont utilisé les 3 196 guides, les triangles de peau de Lara17 et le réglage central à sec. Elles approchent les canaux secondaires du visage et des articulations par leurs os parents. Les mains du joueur sont absentes. Le test de marche seul ne reproduit pas le calcul GPU.

| Mesure sur les 1 183 images | Calcul de 980ff511 | Après correction |
|---|---:|---:|
| Plus grande longueur cumulée d'un guide | 133,40 cm | 55,76 cm |
| Plus grand écart absolu sur un segment | 158,64 mm | < 0,001 mm |
| Nombre maximal de boîtes visitées en une image | 82 151 856 | 29 781 204 |
| Nombre moyen de boîtes visitées par image | 12 899 985 | 12 740 208 |

Ces nombres comptent des opérations et des distances. Le coût GPU, le passage de la main derrière l'oreille et le rendu stéréo demandent un essai dans le casque. Les valeurs de `max_err_before_mm` et `max_err_after_mm` du journal comparent les deux étapes de la nouvelle version dans une même image.

Le nouveau champ `max_tip_step_mm` donne le maximum de déplacement des pointes en coordonnées monde entre deux images, y compris le déplacement de Lara. Comparer les séquences avec la tête immobile. Les captures incluent la page, le profil de souffle, le temps du saut et le déplacement secondaire.

Les marqueurs GPU différés du journal .oasis-local/social-gpu-*.log séparent mise à jour de la surface, solveur et dessin. Ils excluent le chargement et la compilation. Les compteurs skin, glove, cloth, floor, stick et slip portent sur les points guides. Ils ne prouvent pas la tenue d'une mèche particulière. Le lanceur résume les temps après fermeture, par réglage. Les captures de pose consignent aussi posture, élévation sur les pointes, regard et rotation. Cible de 72 Hz, budget indicatif de 1 ms pour la chevelure complète. Aucune mesure casque dans cet environnement.
