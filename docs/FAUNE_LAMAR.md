# Faune terrestre · Sweni et Lamar

Sur la branche `team/faune`, lancer `run.bat`. Le départ se fait à Sweni en vol libre, face au lion. Depuis la clairière, une pression sur **B** (manette droite) lance le voyage de six secondes. La caméra s’élève et pivote vers le sol pendant 1,1 s. Elle suit le relief à 100 m pendant 3,4 s. Les 1,5 s finales la descendent sur la colline et relèvent progressivement le regard vers le troupeau. Le suivi de tête et le vol libre reprennent en arrivant. La perte du suivi ou du focus suspend le trajet. La commande de réapparition du menu ramène au départ de la session.

La colline se situe dans le secteur de Lamar, Yellowstone (44,910° N, 110,220° O). Les versants viennent de l’atlas OASIS. La butte d’observation, la prairie, les plaques sèches et les lisières sont aménagées pour ce test. La population et le gabarit sont volontairement exagérés. La scène n’est pas une reconstitution historique.

| Commande | Essai |
| --- | --- |
| `run.bat` | Sweni en vol libre, puis **B** pour rejoindre les 218 000 bisons |
| `run.bat faune` | Départ direct sur la colline de Lamar en vol libre avec 218 000 bisons |
| `run.bat faune 2000000` | Deux millions d’identités, même caméra et mêmes premières rangées |
| `run.bat faune 1` | Un seul bison pour l’inspection en vol |
| `run.bat chantier` | Retour à la réception Kénogami du moteur |
| `run.bat benchmark radius 10 tree med` | Banc de végétation du moteur, sans troupeau |

En mode piéton, **X** sur le contrôleur gauche fige et relance la course, les particules du troupeau, le vent de la prairie, les contacts et le son du troupeau. La tête et le déplacement restent libres. Le clic du stick droit bascule la gravité. La navigation et les grips reprennent les commandes du moteur. Le chantier, les véhicules et leurs commandes restent disponibles dans les modes d’origine.

Le départ est à 60 m de la première file, environ 12 m au-dessus du terrain de cette file. La hauteur d’herbe varie de 1,05 à 1,53 m dans la prairie et diminue sur la butte. Le premier rang passe au niveau de la butte après une dizaine de secondes. Le cortège continue environ quatre minutes à 218 000 têtes et environ 35 minutes à deux millions. Observer la lisière dans le sens de la course et traverser en diagonale. Pour voir les empreintes fendues, descendre à quelques mètres du sol et suspendre le galop. Après le passage, le terrain peut encore charger les empreintes correspondant à la nouvelle position de la caméra.

## Références et choix

- [Yellowstone, écologie du bison](https://www.nps.gov/yell/learn/nature/bison.htm) donne environ 55 km/h en pointe et 900 kg pour un grand mâle. Le long pelage est concentré sur l’avant du corps.
- [San Diego Zoo Wildlife Alliance, locomotion](https://ielc.libguides.com/sdzg/factsheets/americanbison/behavior) recense plusieurs allures, dont le galop, et donne 60 km/h comme pointe.
- [National Park Service, Lamar Valley](https://www.nps.gov/places/000/lamar-valley-wildlife-watching.htm) décrit les prairies et les grands troupeaux de la vallée.

Les 12 m/s (43,2 km/h), 5,72 m par cycle et 20,5 % de temps d’appui par pied sont des réglages d’animation. La charge est calculée à partir de 1 200 kg multipliés par le cube de l’échelle individuelle. Une telle durée à vitesse constante représente une épreuve de charge. Aucune mesure biologique d’endurance n’est revendiquée.

## Sweni

Le lion conserve son arbre. Les 19 lionnes démarrent dans des secteurs différents puis patrouillent librement dans un carré de 500 × 500 m centré sur la clairière. Le bassin et les arbres dévient leur marche. Les éléphants, les rhinocéros et les hippopotames gardent leurs trajets et leurs rythmes.

Les requêtes de hauteur des animaux et du sol technique partagent un index des triangles de la planète. À la rive, les matériaux des cellules de 10 cm sont résolus à la demande. Chaque animal conserve ses os et ses sommets animés. Les individus d’une même espèce partagent le maillage source, les poids de peau et les indices de chaque coupe. La sélection dépend de l’erreur projetée de chaque animal. Un animal hors champ peut encore projeter une ombre ou laisser une trace.

Le journal `sweni` indique la population, les animaux soumis, les poses recalculées, les triangles soumis et la cible en pixels. Pour contrôler les performances, relever aussi le temps CPU et GPU dans le casque en approchant de la rive boueuse, en tournant la tête et en mettant les animaux en pause.

## Lamar

Les identités déterministes persistent lorsque la caméra tourne. Le front ondule et la densité varie le long du parcours. Les formations partagées de 8 × 8 sont préparées une fois avec des écarts irréguliers, en vérifiant l’espace entre voisins jusque sur leurs bords. Les trajectoires courbes et les écarts de chaque animal servent aussi aux contacts et aux attaques sonores. Il n’y a ni évitement individuel, ni collision entre bisons. À distance, les blocs entiers partagent géométrie et poses. MT2 décale les mises à jour distantes par bandes sur une horloge commune et extrapole la translation entre deux calculs. Le calcul hors champ des empreintes repose sur la trajectoire.

Le bison source compte 53 713 triangles. Le corps et le pelage (47 425) suivent le rebond. Les pattes et la queue (6 288) utilisent 72 poses partagées. Chaque partie passe par le constructeur de clusters MG2 de la forêt et par `Forest::BuildCuts`. Les erreurs proviennent du simplificateur. La focale stéréo, le rayon de la source et l’échelle de l’animal alimentent `Mg2Refine` avec la cible de 1,1 pixel. Cette cible reste à vérifier en casque.

Lamar possède son propre catalogue MG2 de 73 sources, sa résidence, son arène CLAS et son PTLAS. La végétation et le troupeau utilisent le même code MG2. Chacun peut être initialisé seul. Aucun maillage de bison n’est publié dans la liste de BLAS natifs. Les particules suivent leur chemin habituel.

`ForestMobilePoses` déploie les poses dans les partitions réservées au troupeau. Les contacts proches et les formations incomplètes reçoivent des poses individuelles. Les autres formations utilisent la tangente locale et une recette de 64 membres. `ForestSelect` détermine les coupes puis `ForestAssignBlas` écrit les transformations mobiles. Le tableau de demande globale contient toutes les poses. Les masques de 32 modèles par partition restent réservés aux plantes fixes.

Les groupes terminaux sont disponibles au départ. Les demandes de détail passent par le retour des intersections et `ApplyFeedback`. La politique commune de `Residency::Advance` conserve les groupes déjà admis pour la durée du catalogue. Le remplacement d’un BLAS fusionné suit les clôtures de la file Direct. Quand les deux PTLAS sont actifs, le shader compare les distances des intersections et transmet la demande de détail au catalogue du premier objet visible. Il consulte les deux PTLAS pour les ombres directes. Cette seconde requête a un coût GPU à mesurer. Vérifier en casque les interactions d’ombre avec les objets du TLAS natif et la transition des formations à l’approche.

Le sol technique reçoit les deux onglons d’un appui proche et redistribue la terre sur les côtés. Les contacts matérialisés sont dédoublonnés par animal, pied et cycle. La prairie calcule le trafic cumulé à chaque emplacement à partir du temps de migration. Les brins se couchent rapidement. Le travail transmis aux racines croît avec les passages et varie selon la sécheresse et la densité locale. Lorsque les racines cèdent, le sol expose sa couche de boue. À l’arrivée tardive, la dernière foulée de chaque file reconstitue les empreintes proches. La pause et les relectures du même emplacement ne rajoutent aucun passage. Les feuilles sont des particules de lisière. La poussière dépend du champ de sécheresse.

Le moteur audio synthétise quatre secteurs et quatre retours retardés selon le relief de l’atlas. Le casque reçoit le mixage HRTF de Windows lorsqu’il est disponible et un panoramique stéréo sinon. L’énergie croît de façon logarithmique puis sature. À moins de 20 m, chaque secteur conserve jusqu’à six attaques de sabot datées par la même foulée que le sol. Les vibrations proches utilisent le profil de choc routier existant.

Les lignes `lamar` du journal donnent la population logique, les animaux soumis au rendu, les animaux groupés, le nombre de paquets CPU et les instances GPU prévues, la focale, les impacts et le temps CPU de préparation des poses. Comparer les mêmes points de vue en mouvement puis en pause. Ce compteur exclut le calcul du sol et le GPU. Vérifier séparément les temps d’image et les images manquées à 72 Hz.

Le journal `lamar_mg2_gpu` donne les emplacements mobiles soumis, les groupes mobiles résidents sur le total du catalogue mobile, les BLAS mobiles prêts et la taille du masque de demande par partition mobile. Comparer Sweni, le départ avec **B**, l’approche du premier rang, la pause et le départ du troupeau. Le nombre de BLAS prêts peut changer même si les groupes déjà admis restent en mémoire.

## Test autonome

Compiler `tools/test_bison_mg2.cpp` en C++20 avec Core et les assertions activées pour vérifier les coupes, les indices, les 72 poses, la sélection et les plages et les identités de 1 à 2 000 000 de bisons, dont 218 000.

Compiler `tools/test_lamar.cpp` en C++20 et lui passer le chemin du répertoire Earth extrait par le build. Il vérifie le comptage, la requête locale contre le parcours exhaustif, la pause, les appuis, les maillages, le relief, douze lignes de vue à 1,42 m du sol, la saturation sonore, les délais de retour, la conservation du volume déplacé, les intervalles entre bisons et l’usure après 1, 100, 425 et 1 000 passages. Les tests `tools/test_sweni_site.cpp`, `tools/test_sweni_life.cpp` et `tools/test_fauna_flight.cpp` couvrent le relief, les comportements et le trajet entre les deux sites.
