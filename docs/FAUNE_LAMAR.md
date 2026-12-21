# Faune terrestre · Lamar

Par défaut, le départ se fait à Sweni en vol libre, face au lion. Depuis la clairière, une pression sur **B** (manette droite) lance le voyage de six secondes. La caméra s’élève et pivote vers le sol pendant 1,1 s. Elle suit le relief à 100 m pendant 3,4 s. Les 1,5 s finales la descendent sur la colline et relèvent progressivement le regard vers le troupeau. Le suivi de tête et le vol libre reprennent en arrivant. La perte du suivi ou du focus suspend le trajet. La commande de réapparition du menu ramène au départ de la session.

La colline se situe dans le secteur de Lamar, Yellowstone (44,910° N, 110,220° O). Les versants viennent de l’atlas OASIS. La butte d’observation, la prairie, les plaques sèches et les lisières sont aménagées pour ce test. La population et le gabarit sont volontairement exagérés. La scène n’est pas une reconstitution historique.

| Commande | Essai |
| --- | --- |
| `run.bat` ou `run.bat sweni` | Sweni en vol libre, puis **B** pour rejoindre les 218 000 bisons |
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

## Ce que mesure le prototype

Les identités déterministes persistent lorsque la caméra tourne. La trajectoire est analytique et les 512 couloirs avancent ensemble. Les membres sont regroupés par blocs de 8 × 8. Il n’y a ni évitement individuel, ni collision entre bisons. À distance, les blocs entiers partagent géométrie et poses. MT2 décale les mises à jour distantes par bandes sur une horloge commune et extrapole la translation entre deux calculs. Le calcul hors champ des empreintes repose sur la trajectoire.

La sélection utilise la focale stéréo, le test `Mg2Refine` et la cible 1,1 pixel. Les erreurs des sources sont des estimations. La peau ne passe pas par le découpage automatique en clusters de la forêt. Le seuil doit encore être contrôlé dans les deux yeux, particulièrement sur les cornes, les sabots, les mèches et la transition vers les groupes distants.

Le sol technique reçoit les deux onglons d’un appui proche et redistribue la terre sur les côtés. Les contacts matérialisés sont dédoublonnés par animal, pied et cycle. À l’arrivée tardive, les dernières rangées reconstruisent une partie des traces. Le calcul ne rejoue pas tous les appuis antérieurs. La prairie se couche par parcelles de 10 m. Les feuilles sont des particules de lisière. La poussière dépend du champ de sécheresse.

Le moteur audio synthétise quatre secteurs et quatre retours retardés selon le relief de l’atlas. Le casque reçoit le mixage HRTF de Windows lorsqu’il est disponible et un panoramique stéréo sinon. L’énergie croît de façon logarithmique puis sature. À moins de 20 m, chaque secteur conserve jusqu’à six attaques de sabot datées par la même foulée que le sol. Les vibrations proches utilisent le profil de choc routier existant.

Les lignes `lamar` du journal donnent la population logique, les animaux soumis au rendu, les instances, la distribution des niveaux, la focale, les impacts et le temps CPU de préparation des poses. Comparer les mêmes points de vue en mouvement puis en pause. Ce compteur exclut le calcul du sol et le GPU. Vérifier séparément les temps d’image et les images manquées à 72 Hz.

## Test autonome

Compiler `tools/test_lamar.cpp` en C++20 et lui passer le chemin du répertoire Earth extrait par le build. Il vérifie le comptage, la requête locale contre le parcours exhaustif, la pause, les appuis, les maillages, le relief, douze lignes de vue à 1,42 m du sol, la saturation sonore, les délais de retour et la conservation du volume déplacé.
