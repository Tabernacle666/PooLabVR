# Lara17 • Hair02 XPBD

## Essai sur Quest 3S

Hair02 ne charge aucun vêtement. Les patrons, le solveur textile et la capture des changements de tenue sont retirés du parcours de lancement.

Au premier lancement, Lara est en pose fixe, les cheveux secs en classique, à la longueur de référence et à la densité centrale. Densité démarre au cran 4 sur 7, soit 140 761 cheveux, et Chaos sur Lisse. Les 80 170 fibres physiques de l’ancien maximum déterminent toujours les masses. Le vent d'essai est coupé. **A seul déclenche le saut**. Si Lara est au sol, elle se relève avant de sauter. Une pression maintenue ne relance pas le saut. Start enchaîne ragdoll, marche, gel du corps (Freeze), puis ragdoll. La pause de Lara garde le casque et les commandes actifs.

**Back** ouvre Cheveux, puis Personnage, puis Visages. Le quatrième relâchement ferme le panneau. Chaque panneau mémorise sa ligne. Haut et bas parcourent les lignes. Gauche et droite modifient le réglage central d’un cran. Maintenir une direction répète puis accélère le déplacement ou le réglage. Charger, Exporter, Générer, Enregistrer et Effacer demandent des pressions distinctes. Le trait orange indique la valeur initiale de Lara17. Pour un interrupteur, gauche désactive et droite active. La sélection boucle aux extrémités de la liste. Une croix seule avec le menu fermé laisse les réglages intacts.

| Groupe | Lignes dans l’ordre du panneau |
|---|---|
| Coiffure | Attache, bouffant, relief, chaos, corr crâne |
| Fibres | Densité, guides, longueur par 5 cm, segment, diamètre |
| Aspect | Couleur, nuance, variation, motif, reflet, contraste |
| Personnage · buste | Bonnet, projection, écartement, tombé |
| Détails | Affiche les réglages fins du buste. Les masquer conserve les valeurs. |
| Visage et voix | Bouche, sourcils, souffle |
| Corps | Pose, limites articulaires |
| Atelier | Vent, pluie, bougies, intensité |
| Fichiers | Charger, personnage, exporter |
| Visages | Générer, visages, enregistrer, yeux, lèvres, peau, oreilles elfe, effacer |

**Visages**

Sur **Générer**, droite crée une identité, gauche alterne avec l’essai précédent. La génération garde les couleurs et les oreilles. **Visages** parcourt Lara17 et les emplacements utilisés. ESSAI désigne une variante non enregistrée. **Enregistrer** à droite prend le premier numéro libre de Visage1 à Visage99. Pour supprimer un visage, le sélectionner puis appuyer deux fois à droite sur **Effacer**. Gauche ou changer de ligne annule la confirmation. Lara17 reste disponible.

Les fichiers `%LOCALAPPDATA%\OASIS\Hair02\Faces\VisageN.ini` ne contiennent que l’identité reproductible, les teintes, le pourcentage d’oreilles elfiques et les anciennes retouches faciales éventuelles. Le même visage peut être repris sur un autre buste. Le panneau conserve le corps en mémoire entre deux visages. La peau colore également le corps et les paupières. Les couleurs se changent sans recalculer le maillage. Le personnage affiché reste unique dans cet atelier.

Les 100 composantes d’identité du [modèle ICT de l’USC](https://github.com/USC-ICT/ICT-FaceKit/tree/da5f95a607f5e6b37755b38d3385d7f2853732e5) décrivent des variations corrélées de visages numérisés. Elles sont centrées sur Lara17 et adaptées aux orbites, à la fermeture des lèvres et aux proportions de la mâchoire. Le champ de déplacement est commun aux 21 expressions et s’atténue aux raccords du cou, des tempes et du front. Les anciens travaux VISAGE de reconstruction multivue servent de référence pour la zone à raccorder. Aucun portrait individuel ne fait partie du générateur.

Le jeu lit directement `art/social/Lara17.identity`. Pour le régénérer depuis la racine du dépôt avec NumPy et SciPy, utiliser `python tools/social/bake_identities.py chemin/vers/ICT-FaceKit/FaceXModel` à la révision liée ci-dessus. Licence dans `art/social/ICT-FaceKit-LICENSE.txt`.

**Morphologie** — Le deuxième panneau propose quatre réglages principaux et six réglages fins sous Détails. Le bonnet va de AA à KK. JJ et les autres réglages au neutre redonnent Lara17. Les lettres servent de repères visuels à tour de buste fixe. Les autres réglages vont de −20 à +20. Leurs valeurs restent actives en changeant de bonnet.

Les formes A, D et G proviennent de la [base hm08 de MakeHuman](https://github.com/makehumancommunity/makehuman/tree/a8bc2d54ff0ac92e78ff71431b1023eda42bf482/makehuman/data) et de ses cibles CC0. A utilise le minimum, D le modèle féminin adulte et G la moitié de la variation vers le maximum. Entre G et JJ, les points rejoignent ceux de Lara17. AA, K et KK prolongent les courbes au-delà des références. Les formes faciales manuelles restent lisibles pour les anciennes recettes. Générer une nouvelle identité les remplace.

Le fichier `Lara17.morph` contient les déplacements précalculés par `tools/social/bake_character.py` sur les sommets de Lara. Le jeu ne dépend ni de Blender ni d’une installation de MakeHuman. Les recettes v1 et v2 restent lisibles. Les nouveaux exports v3 incluent le visage.

**Créer Lara18**

Depuis Bonnet, remonter d’une ligne puis appuyer à droite sur **Exporter**. Attendre **LARA18 OK**. Le dossier `%LOCALAPPDATA%\OASIS\Hair02\Characters\Lara18` contient `recipe.ini`, le maillage binaire, ses expressions et les fichiers de squelette et de coiffure. Chaque nouvel export utilise un autre numéro. La recette couvre la morphologie. Les préférences de coiffure, les gestes et l’ambiance restent indépendants.

Pour reprendre une création, choisir son numéro sur **Personnage**, puis appuyer à droite sur **Charger**, juste au-dessus. Choisir Lara17 pour retrouver le corps et le visage d’origine. Exporter d’abord pour garder une copie des retouches en cours. Le chargement réapplique la recette aux coordonnées de Lara17. Les retouches utilisent les mêmes indices de sommets et les mêmes triangles pour l’aperçu et l’export.

**Attache** garde Libre, Classique, Romance, Écolière, Asymétrie, Demi-queue, Couronne, Queue et Queue haute. Toutes acceptent les mêmes réglages de forme et de couverture. Sur les bougies, Ballet fait circuler la lumière, Portrait et Contour privilégient chacun un côté, Fixe immobilise les flammes. Gauche et droite parcourent les choix de style et de couleur en boucle. Les curseurs numériques s’arrêtent à leurs bornes.

Les préférences de Hair02 se trouvent dans `%LOCALAPPDATA%\OASIS\Hair02\preferences.ini`. Elles sont enregistrées à chaque réglage explicite, sur un fil d’écriture séparé, avec remplacement du fichier et vidage de la dernière demande à la fermeture. Elles survivent aux compilations et aux changements de dossier du dépôt. Les valeurs absentes ou hors plage reprennent leur valeur initiale.

Le profil conserve les réglages des trois panneaux et leurs lignes sélectionnées. Les clés `density7`, `guides`, `chaos` et `curlCorrection` enregistrent les nouveaux choix à partir de zéro. Les anciens réglages de renfort et d’ondulation sont retirés. L’attache et le bouffant sont conservés. Relief utilise la nouvelle plage décrite plus bas. Les gestes et le brossage restent transitoires.

Back maintenu avec gauche, droite ou bas conserve les raccourcis vent, pluie et réinitialisation de la pose et des cheveux. Un raccourci conserve la ligne et la visibilité du menu.

| Commande | Action |
|---|---|
| Stick gauche | Déplacer Lara dans chacune des quatre postures |
| Stick droit latéral | Regarder sans pivoter. Maintenir la butée pour tourner après le regard |
| Stick droit vers le haut | Debout, monter sur les pointes. Dévier légèrement pour regarder, maintenir la diagonale haute pour pivoter sur les pointes |
| Stick droit vers le bas | S'accroupir, passer à quatre pattes et ramper. Relâcher au niveau voulu. Haut inverse la progression |
| L3 seul, R3 seul | L3 lâche le corps en ragdoll, R3 commute le vol du joueur |
| Manettes Quest | X change la posture du joueur, Y capture. Chaque gâchette règle le contact de son gant et la traction de la pince. La poignée saisit et relâche Lara indépendamment |
| Gamepad de Lara | Y démarre la télémétrie. Un deuxième appui la termine et ouvre le TXT. B, X, L1, R1, L2 et R2 restent libres. Les gâchettes sont disponibles pour des actions analogiques |

Le panneau affiche cinq lignes sur le plan stéréo à 1,4 m. La ligne centrale montre sa valeur, les flèches de réglage et le curseur. Les lignes de couleur à motif affichent le nuancier. Le panneau reste ouvert, sauf en cas de déconnexion ou de perte du focus. Le vrai menu de pause reste prioritaire. La durée Windows des notifications concerne seulement l’avis de changement de mode quand le panneau est fermé.

Les dix jeux de filtres audio sont repris de [LaraBreath.h dans Social](https://github.com/Tabernacle666/PooLabVR/blob/dff0cdce29ed7dd0be9f2ac30fcbf57ba38ac9e1/src/app/LaraBreath.h). Le cycle respiratoire visuel est conservé. Le délai de 95 ms entre les poses intermédiaires et les plages du visage viennent du contrôleur précédent.

Comparer d'abord la raie, les tempes, les contours des oreilles et la nuque à distance identique. Écarter les cheveux en pressant la gâchette, glisser une mèche derrière l'oreille puis retirer la main. Observer si le contact résiste au repos et si une secousse de tête le défait. Répéter après mouillage. Le test échoue visuellement si la mèche se remet automatiquement en place, traverse la peau ou demeure soudée à l'oreille. Il n'y a ni attache temporisée ni seuil de secousse.

## Construction de l’atelier

Les murs découpent des cellules de Voronoï étirées de la largeur d’une pierre de champ, puis creusent les joints entre les pierres, avec des flancs et une face biseautée. Chaque matériau regroupe sa géométrie statique au chargement. Les lames ont des chants chanfreinés et un fil orienté dans leur longueur. Le haut du plancher reste à 0,16 m. Les obstacles fixes du ragdoll suivent le plan nominal des quatre murs et les trois entraits. Les éclats des pierres et les bougeoirs sont décoratifs.

Le diamètre de cire de 21 mm et la hauteur de flamme de 42 mm prennent pour repère l’[étude du NIST sur les flammes de bougies](https://tsapps.nist.gov/publication/get_pdf.cfm?pub_id=861302). Le mouvement est une animation artistique sur le temps du moteur. L’[interpolation quintique de Ken Perlin](https://developer.nvidia.com/gpugems/gpugems/part-i-natural-effects/chapter-5-implementing-improved-perlin-noise) relie des valeurs indépendantes pour l’inclinaison et l’étirement de chaque flamme. Les échelles de temps viennent de la chute sur une hauteur de flamme et de la période d’un pendule de la longueur séparant les bougies.

Au neutre, les deux sources se partagent les 32 unités de puissance du décor précédent, avec sa portée de 9 m. Le rapport varie entre 4 pour 1 et 1 pour 4 avant le vacillement individuel. La direction lumineuse reçue par la coiffure évolue avec cette répartition. Les origines des ombres restent fixes aux mèches. Le rendu en casque et le coût GPU de cette salle restent à mesurer.

## Télémétrie sur Y du gamepad

La télémétrie est désactivée au démarrage. Y la lance en mémoire. Y la ferme après réception des images déjà en cours et ouvre le TXT. Le coût de lecture et la mémoire occupée par les résumés s’appliquent tant que la capture est active.

La capture en mémoire suit le casque, les deux gants et l'origine de Lara en mètres. À chaque image, le TXT donne un repère fixe par groupe et les positions avant et après du point qui s’est le plus déplacé. Le nombre de points mobiles, la moyenne quadratique des déplacements (RMS) et le maximum en millimètres couvrent tous les sommets de la peau, tous les nœuds des guides de la coiffure. Les fibres de rendu interpolées ne sont pas des points simulés indépendants.

Les chronos GPU reprennent les passes existantes. `intervalle` mesure l’écart en millisecondes entre deux prédictions d’affichage XR. `casque_Hz` donne la cadence de session et `pas_ms` la durée réellement envoyée aux shaders de physique. Les coûts de la copie GPU et de la lecture CPU de la télémétrie sont rapportés séparément. La lecture utilise les images déjà terminées. À la fermeture de la capture, le fichier `lara-telemetrie-*.txt` est écrit en arrière-plan dans `.oasis-local` à côté du journal GPU (répertoire temporaire Windows en lancement direct sans journal). La commande Y du Quest reste une capture d'écran.

## Temps de Lara et contacts en mouvement

Le corps et les cheveux reprennent le pas fixe de `35f966c`. Chaque image active reçoit une seule période de la session, soit 13,89 ms à 72 Hz. La première pose, un doublon, la pause, la perte de focus et une image sans rendu donnent un pas nul. L’intervalle entre deux prédictions XR reste disponible dans la télémétrie Y. Une image manquée ne rallonge plus le pas suivant.

Dans `653a6bb`, le retard d’affichage pouvait multiplier le pas de la marche, de la peau et des guides. Le déplacement prédit sous la gravité dépend du carré de ce pas. Des déplacements plus grands élargissaient aussi la recherche de contacts et pouvaient ralentir encore l’image suivante. Le retour au pas fixe retire cette boucle. Si le rendu manque des images, Lara peut encore avancer au ralenti pendant ces images.

HairFaces et HairParents construisent deux bornes sur les mêmes nœuds. FibreContacts garde le volume balayé entre les deux poses, gants compris. HairProject cherche le point le plus proche et les intersections des segments près des oreilles uniquement sur la peau à la pose finale. Une ancienne position de bras ne suffit donc plus à faire visiter ses triangles dans cette passe. Les deux boîtes XYZ occupent 48 octets par nœud au lieu de 32. Le nombre de passes reste identique. La télémétrie Y permet de comparer `intervalle`, `pas_ms`, `simulation_ms` et le coût GPU. Le coût en mouvement et la stabilité des mèches restent à vérifier au casque.

### Travail GPU retiré depuis `44e0838`

* `HairSolve` garde les multiplicateurs de flexion et de longueur dans le fil qui les utilise. Chaque étape de réduction publie seulement les lignes dont les voisins ont besoin. Le fil qui calcule la dernière ligne en déduit directement la correction. La remise à zéro du témoin de convergence suit la lecture de tous les fils au début du balayage suivant. Cela retire deux points de synchronisation entre balayages complets sans changer leur nombre ni le critère d’arrêt. Les échanges entre fils restent protégés par les [barrières de groupe HLSL](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/groupmemorybarrierwithgroupsync).
* Au-dessus des deux sols, un point libre ne peut pas créer de nouvel appui. La résolution au sol reste nécessaire si une pression du balayage précédent doit être relâchée.
* Dans `HairProject`, une descente immédiate conserve la décision prise pour la boîte fille et le segment d’oreille. Au retour d’une branche, le frère en attente est réévalué avec la nouvelle distance minimale. La prédiction continue d’examiner le trajet entier.
* En dehors d’une capture Y chronométrée, les compteurs GPU de diagnostic ne reçoivent aucune écriture. La réduction de l’erreur finale appartient à la variante d’enregistrement. Les réactions physiques et le nombre de fibres à dessiner restent actifs.
* `HairCull` combine les maxima du rayon et de la couverture avec [WaveActiveMax](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/waveallmax). Le premier lot réutilise les décalages de racine déjà calculés. Chaque fibre retenue fournit au dessin son indice de départ, son diamètre et sa teinte linéaire après la même quantification sur huit bits. Cela remplace une lecture indirecte des racines et une conversion de couleur par sommet. L’éclairage, le reflet et la largeur projetée dépendent toujours du sommet et de la vue.

Au commit d1d703c, le tampon de dessin réservait 48 octets par racine au lieu de 32. À 37 segments, chaque ruban a 76 sommets par vue. Ces nombres décrivent le format et la quantité de travail dans le code. Le gain réel sur GPU et la stabilité à 72 Hz restent à mesurer. Pendant une capture Y, le journal GPU distingue `contacts_ms`, `solve_ms`, `projection_ms` (projection et finition des guides) et `draw_ms`.

## Marche et contacts au sol

Le corps, le visage, le rig et la marche proviennent de [team/clothe01, 8aef535](https://github.com/Tabernacle666/PooLabVR/commit/8aef535242bf96f640baec4156fcc8549e27c176). Les contacts emploient un seul indice par position commune aux raccords de la peau. Les seize articulations du corps restent actives. Les cinq anciens ancrages de tresse gardent leur place dans le fichier R17A pour préserver les indices des yeux et du visage. Ils ont été retirés de la physique et de la liste des articulations de la télémétrie.

Les changements de posture utilisent une transition quintique. La marche, le regard et la montée sur la pointe des pieds suivent la commande avec amortissement critique. Les transitions de pose et l’entrée en marche repartent de la dernière posture affichée. Hair02 conserve ses modes ragdoll et Freeze, la pièce aux bougies et les commandes de coiffure. La commande X de la manette Quest agit sur la posture du joueur.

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

[Étude distincte sur le mouvement de la poitrine, tableau 1](https://pmc.ncbi.nlm.nih.gov/articles/PMC4519221/). Les sauts à terre avec soutien sportif donnent une excursion verticale moyenne de 41 ± 16 mm et une vitesse de pointe de 0,32 ± 0,11 m/s. La population, le geste et le vêtement diffèrent de ceux du premier protocole. Le réglage historique de la réponse verticale du saut, à 20,8714 rad/s, reste une approximation. Le tableau ci-dessous concerne ce calibrage sur un axe.

### Mouvement de la poitrine

Le squelette fournit la pose du torse et la respiration. La passe GPU `ChestMotion` utilise deux masses mobiles en trois dimensions. Elles sont estimées à partir de la masse du modèle répartie sur la surface et pondérée par le canal 23. La distance latérale moyenne des points concernés définit la transition entre les côtés. Cette répartition ne mesure pas le volume anatomique.

Le corps de Lara17 inclut déjà la déformation statique sous son poids. Les deux centres suivent les déplacements du thorax avec inertie et amortissement critique autour de cette pose. La pulsation du saut est réutilisée pour les trois axes, y compris en marche et en ragdoll. La part commune des impulsions de la chevelure est appliquée au pas suivant et la part locale déforme la peau.

La réponse verticale isolée du saut reste dans le calcul hors jeu. Le champ de capture `chestOffset` a été retiré car il décrivait uniquement cette réponse. Le tableau ne mesure pas le nouveau mouvement en jeu.

| Fréquence du rejeu | Hauteur mesurée sous les pieds | Excursion du canal 23 | Vitesse de pointe |
|---|---:|---:|---:|
| 72 Hz | 33,823 cm | 41,00 mm | 0,292 m/s |
| 90 Hz | 33,837 cm | 41,12 mm | 0,294 m/s |
| 120 Hz | 33,840 cm | 41,20 mm | 0,295 m/s |

## Couleur et lumière

Les nuanciers sRGB sont des choix graphiques. Le brun naturel de départ conserve les quatre valeurs du rendu précédent. La nuance va du mélange à parts égales avec le noir à celui avec le blanc, par dixièmes. Le ruban coloré du panneau illustre la plage de variation. En brun, les extrêmes vont du chocolat au miel. En violet, ils vont de l’écarlate au bleu nacré.

L’amplitude et la cohérence sont graduées de 0 à 100 %. Le grain individuel vient de la quatrième dimension de Halton (base 7). Le motif continu ondule sur la largeur de la tête avec une phase qui dépend de la position avant-arrière. Le mélange se fait sur les coordonnées de repos, une fois par fibre visible dans HairCull. La teinte suit donc la racine pendant le brossage et reste identique dans les deux yeux.

La chevelure lit les mêmes sources que la scène dans la tranche de transfert de l’image. HairCull enregistre le flux RVB et sa direction moyenne pondérée par point de guide après la pose. Les sources opposées alimentent la lumière diffuse. Les deux yeux partagent cette information, puis évaluent séparément la réflexion de surface R, la transmission TT et la réflexion interne teintée TRT. La rugosité conserve les bornes mat et poli de Lara17. L'exposition de −2 à +2 EV s'applique en dernier. Le matériau des poils courts reste inchangé.

Le modèle par sommet s'inspire de [MachineGames, SIGGRAPH 2025](https://advances.realtimerendering.com/s2025/content/Strand%20Hair%20in%20IJGC%20-%20Final%20Slides%20%28Post-Conference%29.pdf#page=47) et de [PBRT, §9.9](https://pbr-book.org/4ed/Reflection_Models/Scattering_from_Hair). L'indice 1,55 et l'inclinaison de 2° viennent de PBRT. Les lobes gaussiens en sinus, la réduction directionnelle et l'interprétation du nuancier comme teinte de deux traversées sont des approximations locales. Aucun lancer de rayon ni accès aux cartes d'ombre du décor. Les coûts et le résultat stéréo restent à vérifier en jeu.

## Pilosité liée à la peau

Les sourcils, les cils supérieurs et inférieurs ainsi que la pilosité corporelle conservent la longueur correspondant au cran de coupe le plus proche de 25 cm, soit environ 25,56 cm sur Lara17. Le facteur de longueur est calculé une fois au chargement. La couleur, la nuance, le grain, le motif, la brillance, l’exposition et le diamètre nominal viennent toujours des préférences de la chevelure. Les racines suivent la peau et les paupières animées.

Lara17 fournit les triangles et les articulations. Les implantations restent des estimations. Le principe de [liaison de courbes à une surface](https://docs.blender.org/manual/en/5.1/modeling/geometry_nodes/hair/utility/attach_hair_curves_to_surface.html) est adapté ici aux indices de la peau finale. Les coordonnées barycentriques fixent la racine et deux coefficients dans les arêtes transportent le sens du poil. Les modèles [Houdini de Natallia Sudas](https://80.lv/articles/realistic-wip-eyelashes-eyebrows-groom-setup-made-in-houdini) et [MetaHuman Creator 02](https://www.fab.com/ja/listings/82a4322b-1022-41b8-ae7d-e27e3c982d14) ont servi de références visuelles pour le croisement des rangées et l’éventail des cils. Aucune géométrie de ces modèles n’est importée.

| Région | Implantation dans Lara17 |
|---|---|
| Sourcils | Le contour projeté des 344 sommets des canaux 25 et 26 délimite le front. Le volume d’origine est retiré au chargement. À chaque hauteur d’expression, la première surface du front sous la racine fournit le triangle et les coordonnées du poil. Les deux rangées convergent en suivant [l’orientation décrite dans What’s New in Facial Hair Transplantation?](https://www.facialplasticsurgerymiami.com/wp-content/uploads/2020/03/dr-bareda-rticle-on-facial-hair-transplantation.pdf#page=5). |
| Cils | Retrait des deux rubans de 130 sommets. Le relief des orbites délimite le bord utilisable des quatre paupières de `tools/social/export.py`. Les racines suivent les rotations 27 et 28. Sur la version 19a72a8, certaines racines du haut restaient enfouies sous le pli. Pour chaque cil supérieur, une coupe verticale détermine le bord visible et sa profondeur sur la peau. Le décalage depuis la première bande du maillage mobile s’annule progressivement à la fermeture de l’œil. Les cils partent vers l’avant avant de se recourber. La rangée inférieure reste sur la première bande. La densité centrale reprend la borne haute des [effectifs publiés par paupière](https://www.sciencedirect.com/science/article/pii/S1888429618300487), soit environ 160 en haut sur 6 rangs et 80 en bas sur 4. Les [longueurs centrales de référence](https://www.oatext.com/A-study-of-normal-eyelashes-in-Japanese-individuals.php/pdf/GOD-2-123.pdf) de 7,47 et 5,56 mm diminuent aux coins avec l’ouverture de l’œil. |
| Aisselles | Le bas de la jonction thorax–bras (1 avec 7 ou 13) localise chaque creux. La moitié inférieure de cette jonction fournit l’ellipse de référence. Pour réduire la zone et la longueur, on conserve la moitié centrale de son aire en divisant les axes par √2 et on divise la longueur par deux (5–25 mm à la coupe initiale). L’aire réelle sur les deux parois dépend de leur relief. Les poils descendent sur les deux parois avec une courbure allant jusqu’au quart de tour. |
| Pubis | La [forme triangulaire](https://vulvovaginaldisorders.org/annotation/annotation-f/) suit la face avant du bassin. Le tracé défini par le point bas de l’entrejambe, le bassin et les axes des hanches descend de 20 mm en pose de référence. Les racines sont réimplantées sur la peau jusque sous le pli, du côté où le bassin domine la cuisse sur le triangle. Le sens du poil suit la courbure du bassin. La racine retrouve les mêmes sommets sur chacun des neuf échantillons de pose. Les courbes peuvent atteindre un demi-tour. |

Les plages du [manuel de San Diego, annexe sur les fibres humaines](https://www.sandiego.gov/sites/default/files/2025-07/trace-evidence-manual.pdf#page=26) donnent les longueurs de départ en millimètres, jusqu’à 10 pour les sourcils, 10–50 aux aisselles avant réduction et 10–60 au pubis. Les profils de densité, de longueur et de courbure sont des adaptations graphiques. Le facteur de longueur fixe vaut la racine carrée du rapport entre cette coupe de calibration et la coupe de référence. Le pas de la grille de référence détermine la subdivision des courbes courtes, indépendamment du curseur Segment.

La population des cils, des sourcils et des autres poils reste celle de l’ancien maximum de Lara17 (rapport 140 761 / 93 731). Les curseurs Densité et Chaos agissent uniquement sur les cheveux.

### Individualité des fibres

Les sept implantations indépendantes sont livrées dans `art/social/Lara17.roots`. Au chargement, le jeu vérifie les effectifs et les indices des triangles, décode deux coordonnées par racine et conserve le rattachement au guide actif le plus proche. Changer de densité sélectionne une implantation déjà chargée. Revenir au même cran retrouve les mêmes racines. Les guides du brossage et des attaches restent communs. Aucune recherche de voisins entre racines ni relaxation par image.

La commande `python tools/social/bake_hair02.py` régénère le fichier hors jeu à partir de Lara17 avec NumPy et SciPy. Pour chaque cran, on initialise par subdivision à aire égale dans chaque triangle découpé. La relaxation s’applique ensuite au cuir chevelu entier. Le générateur cherche les [paires voisines](https://docs.scipy.org/doc/scipy/reference/generated/scipy.spatial.cKDTree.query_pairs.html) dans l’espace 3D. Il reprend la correction de distance par déplacement de deux points de même poids de [Müller et al.](https://matthias-research.github.io/pages/publications/posBasedDyn.pdf), uniquement pour les paires trop proches. Il moyenne les corrections par racine, extrapole tant que le mouvement accompagne la correction et reprojette sur la peau. Les points peuvent changer de triangle sans sortir de la ligne des cheveux.

Pour une aire totale A et un effectif N, le pas cible vaut √(A/N), celui d’une grille carrée de même densité. La tolérance au cran 1 vaut un demi-pas de quantification des sommets de Lara17. Aux autres crans elle diminue proportionnellement au pas cible. Le générateur exige que la distance minimale atteigne le pas cible moins cette tolérance après encodage sur deux entiers de 16 bits et reconstruction des coordonnées de peau en flottants. Les minima du tableau portent sur la distance droite entre racines au repos, avant animation. Les distances entre voisines restent variables.

La suite de Halton donne deux phases, deux fréquences, un rayon, une ellipticité, un grain et un angle propres au cheveu. Ces paramètres restent stables dans les deux yeux et d’une image à l’autre.

`HairCull` transporte deux axes perpendiculaires le long de chaque guide. La réflexion suivant la bissectrice des tangentes successives évite de reconstruire ces axes depuis la caméra. Les deux vecteurs sont partagés par toutes les fibres et les deux yeux dans un bloc supplémentaire de 16 octets par nœud. `HairVS` évalue les courbes dans ce repère après le premier segment. La racine reste sur la peau et le départ garde l’orientation brossée. La pluie conserve la convergence vers le guide.

### Attaches

Le nœud retenu par la barrette est celui de la simulation. La section dessinée se resserre vers le diamètre équivalent des fibres présentes, puis se rouvre par interpolation cubique. La distance de transition est la moyenne géométrique de la largeur et de la longueur du guide, limitée par la distance à la racine et résolue sur au moins une arête. Ces décalages précèdent les protections de peau, de tête et de sol. Aucune nouvelle attache physique.

### Guides et chute libre

**Guides** règle le nombre de mèches simulées indépendamment. Les cinq crans suivent un rapport de √2, arrondi à l’entier le plus proche autour des 878 guides de référence. Ils donnent 439, 621, 878, 1 242 et 1 756 guides. Le changement garde les racines visibles de la densité choisie. Les guides conservés reprennent leur brossage. Un nouveau guide hérite de la direction du guide précédent le plus proche, transposée dans son repère de peau. Une réduction du nombre de guides peut perdre des détails locaux du brossage.

Après une modification des implantations ou des attaches, `measure_hair02 art/social --bake-guides` régénère les cinq fichiers `Lara17.guides1` à `Lara17.guides5` et `Lara17.clips`. Ils contiennent les guides, les charges, les voisins, les correspondances pour les sept densités, les transferts entre crans et les trajets des attaches. Le chargement regroupe les indices des fibres par guide. Seul le cran actif est simulé. Plus de guides demandent plus de travail par image. Le coût GPU reste à mesurer en VR.

Au départ, les segments libres suivent la pesanteur projetée sur la surface en cas de contact. La direction brossée et les points retenus par les accessoires restent des contraintes. Le dessin conserve le signe des décalages individuels autour du guide. Le profil commun qui soulevait les mèches et les rapprochait d’un guide voisin a été retiré.

### Forme et couverture indépendantes

**Bouffant** écarte les fibres autour du guide entre le départ brossé et la pince. Cet effet s’annule aux deux extrémités et en mode Libre.

**Relief** règle l’écartement transversal des fibres autour de leur guide sur onze positions. Le facteur à pleine ouverture vaut 2 × 2^(cran/10), de ×2,00 à ×4,00 en passant par ×2,83. La progression commence après le départ brossé et s’efface au point de serrage. Les anciennes valeurs commencent au nouveau minimum, égal à l’ancien maximum. Les nouveaux choix sont conservés sous `relief2x`. Les deux commandes laissent l’axe du guide à la position simulée.

**Densité** sélectionne des cheveux entiers, de la peau jusqu’à la pointe de la coupe. Le nombre affiché précède la sélection des rubans selon leur largeur à l’écran.

| Cran | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---:|---:|---:|---:|---:|---:|---:|
| Cheveux | 35 190 | 55 861 | 88 674 | 140 761 | 223 444 | 354 695 | 563 044 |
| Minimum mesuré au repos (mm) | 1,15867 | 0,91996 | 0,72995 | 0,57924 | 0,45990 | 0,36523 | 0,28980 |

**Chaos** remplace Racines et Ondulation. La forme individuelle se développe après le départ brossé. Le diamètre, le nombre d’implantations et les points de capture restent indépendants du mode.

| Mode | Forme individuelle à sec |
|---|---|
| Lisse | Deux variations lentes de faible amplitude autour d’un décalage propre au cheveu |
| Ondulé | Deux oscillations lentes et légères dans des directions perpendiculaires, avec des phases et fréquences propres à chaque cheveu |
| Frisé | Courbes dont la phase, le pas, le rayon et le centre varient entre deux tours successifs |
| Frisé 2 | Section plus grande et rotation de l’ellipse pendant la boucle |
| Tempête | Les boucles s’ouvrent et se resserrent autour d’un axe qui ondule sur une plus grande longueur |
| Tempête 2 | Oscillations plus amples et déplacements excentrés avec rotation supplémentaire sur les cheveux rebelles |

Les variations restent stables dans le temps et communes aux deux yeux. HairCull décorrèle la phase et la fréquence des fibres voisines. Une interpolation cubique fait varier la courbe entre deux tours, avec la même valeur et la même pente à chaque raccord. Le déphasage local conserve le sens d’enroulement.

Les deux échelles de la courbe reprennent les fréquences de Frisé et Ondulé. Le rayon de référence de chacune vaut sa longueur d’onde divisée par 2π, ce qui donne la même vitesse dans le plan transversal et le long de l’axe à la fréquence maximale. Le rayon local reste au moins égal à celui du guide. Frisé 2 multiplie le rayon local par √2 pour doubler l’aire disponible. Tempête ajoute un déplacement de l’axe puis Tempête 2 multiplie par √2 le rayon de ce déplacement. Il s’agit de l’espace disponible pour le dessin. Le volume apparent dépend aussi des attaches, de la coupe, du brossage et de la pluie.

Le déplacement de l’axe s’annule à la pince. Les plans de protection physique restent prioritaires.

**CORR CRANE**, sous Chaos, règle uniquement le déplacement supplémentaire des boucles sèches susceptibles de traverser le crâne au-delà du rayon physique du guide. OFF est la valeur initiale. Elle saute la recherche et la lecture du plan supplémentaire. De 10 à 100 % par pas de 10 %, le curseur applique la fraction choisie de la différence entre le dessin d’origine et le dessin corrigé. Le contact peut aplatir une boucle. Le curseur laisse les amplitudes, les guides, le brossage et les attaches inchangés. Le tampon réserve 16 octets par point pour ce plan, partagé par les deux yeux.

Pour éviter les angles, HairCull utilise le rayon projeté le plus grand des deux yeux pour choisir une subdivision commune du dessin. Le critère vient de l’écart entre l’arc circulaire de référence et sa corde, estimé par Rθ²/8, avec une cible d’un demi-pixel ou d’un demi-diamètre visible si la fibre est résolue. Ce critère ne borne pas toutes les variations de Tempête. HairVS suit une [cubique d’Hermite](https://docs.scipy.org/doc/scipy/reference/generated/scipy.interpolate.CubicHermiteSpline.html) entre les points physiques et évalue la courbe individuelle à chaque échantillon. Le premier segment brossé reste entier. La passe de dessin traite davantage de sommets en gros plan, sans ajout de pas physique. Le coût GPU reste à vérifier.

Queue et Queue Hte utilisent chacune un seul élastique noir mat, sans reflet blanc. Son centre se trouve à l’arrière, à hauteur du haut des oreilles ou à mi-chemin entre ce repère et le sommet. Le diamètre intérieur correspond aux sections cumulées de 140 761 fibres de 80 µm, soit environ 30 mm. Le diamètre du cordon équivaut à une mèche compacte du cran central, soit environ 1,01 mm. Les points de serrage gardent l’ordre latéral et vertical des racines. La queue après l’élastique reste libre.

### Profondeur optique locale

HairCull utilise la population dessinable avant toute sélection selon les yeux, le diamètre, la section mouillée ou comprimée et les positions finales des guides. La profondeur optique d'une section est le rapport entre la largeur cumulée des autres fibres et celle de la mèche. On moyenne la [transmission exponentielle](https://pbr-book.org/4ed/Volume_Scattering/Transmittance) sur cette section. Pour les guides voisins au repos, le recouvrement courant des sections de même rang et leur position vers la lumière pondèrent l'atténuation. Une séparation par la main réduit le recouvrement. Un rapprochement de deux guides éloignés sur le crâne échappe à cette estimation locale.

La lumière directe et la lumière rediffusée partagent la même énergie. La somme géométrique des retours teintés est une approximation locale inspirée de la distinction entre transmission et diffusion de [Zinke et al.](https://www.cemyuksel.com/research/dualscattering/dualscattering.pdf). Elle ne reproduit ni le traçage de leurs rayons ni leur modèle angulaire complet. La visibilité et le profil de la pince partagent les deux blocs de 16 octets par nœud. Les quatre blocs de 16 octets par racine contiennent le dessin et les attributs individuels. Ces tailles décrivent les tampons GPU et ne préjugent pas des performances.

### Couverture stéréo des cheveux

La sélection tient compte du plus grand étirement de la projection dans chaque vue et du même rang par fibre dans les deux yeux. Le filtre remplace le saut au seuil par une transition symétrique bornée par la diagonale du pixel. La largeur moyenne attendue reste celle du ruban. Le rang ne dépend ni du temps ni du numéro du pixel.

En 1×, le principe des [lignes préfiltrées de Chan et Durand](https://developer.nvidia.com/gpugems/gpugems2/part-iii-high-quality-rendering/chapter-22-fast-prefiltered-lines) est adapté avec un filtre boîte transversal calculé analytiquement. La couverture non nulle mélange la couleur avec la scène et écrit la profondeur du ruban. L'ordre variable des vagues GPU rendrait le mélange instable. HairCull conserve donc deux masques par groupe de 64 racines. HairOrder calcule les sommes préfixes par guide et écrit les indices visibles dans l'ordre permanent des racines. Ce coût est inclus entre les horodatages 7 et 8. Les fibres translucides ne sont pas triées par distance. Un bord qui écrit sa profondeur peut encore masquer une fibre plus lointaine.

En MSAA 4×, [SV_Coverage](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx-graphics-hlsl-semantics) limite le masque tourné par fibre aux échantillons réellement touchés. La couleur et la profondeur des autres échantillons restent intactes. HairOrder est inutile dans ce mode. Changer de mode recrée uniquement les états graphiques associés aux cheveux sans réinitialiser les guides. La pilosité fixe conserve son shader et sa couverture d'origine. La stabilité en mouvement, le coût GPU et les 72 Hz restent à vérifier en VR avec les réglages du créateur.

## Réglages de la fibre en direct

La longueur affichée correspond à la référence front–pointe. Les 17 positions gardent les deux extrémités historiques et la coupe initiale de 50,56 cm. Le pas est de 5 cm depuis cette coupe. Les deux derniers pas sont raccourcis à 3,70 cm pour atteindre exactement 11,87 et 89,26 cm. Les différences de longueur entre les racines restent proportionnelles.

Au choix, 37, 50 ou 63 segments pour la même longueur. La première résolution est celle du projet, la dernière occupe les 64 fils du groupe de sélection avec la racine, la deuxième est le milieu des deux. La page Fibre indique le pas de référence en mm. Les variantes sont compilées à l’avance. FibreContacts lit l’ancien espacement et écrit les nouvelles positions ainsi que le départ brossé avant tout réemploi du tampon. Le suivi Y reste sur le même guide et choisit le nœud le plus proche de sa fraction de longueur. Le coût des résolutions fines reste à établir en jeu.

Le calibre nominal de 80 µm conserve les diamètres régionaux d’origine. Les positions de 60 à 85 µm utilisent la graduation de 5 µm encadrant les profils mesurés de 59,8 à 81,2 µm, avec une position au-dessus du calibre d’origine. Le rapport au calibre initial agit sur la masse, la flexion, le contact, la traînée et le dessin. Le diamètre de dessin dépend du calibre et du grain individuel. Changer la densité conserve ce diamètre.

## Attaches de coiffure

Les deux [barrettes obliques](https://i.pinimg.com/736x/da/fe/a0/dafea0ee8d6a3a2f294cfa2cdcc1080c.jpg) reprennent la position de la barrette visible et son reflet de l’autre côté, qui est une hypothèse. Le tracé est recalé sur le sommet et le centre de l’oreille. La profondeur suit les triangles visibles de la tête. La monture et les couleurs sont une interprétation de la photo.

Chaque section de monture est ajustée lors du précalcul des attaches. On cherche le premier contact avec la peau en déplaçant une sphère du rayon du tube augmenté de 0,5 mm, au milieu de la plage demandée de 0 à 1 mm. Le calcul inclut les faces, les arêtes et les sommets. Le bord, la tige centrale et le pourtour de l’élastique suivent chacun la peau. Le diamètre de la queue n’intervient plus dans le recul de l’élastique.

Mesures historiques en millimètres au repos, antérieures au changement de corps et au nouvel élastique fin. Pour chaque section et à mi-chemin entre sections, on retient la plus petite distance des points du pourtour aux triangles de peau visibles. La limite de 1 mm concerne la face intérieure. La monture suit le repère animé de la tête. Les mesures ne couvrent pas les déformations en mouvement.

| Coiffure | Maximum avant | Minimum après | Maximum après |
|---|---:|---:|---:|
| Classique | 14,018 | 0,483 | 0,535 |
| Romance | 14,189 | 0,490 | 0,527 |
| Écolière | 14,339 | 0,493 | 0,509 |
| Asymétrie | 14,870 | 0,488 | 0,505 |
| Demi-queue | 14,150 | 0,472 | 0,520 |
| Couronne | 14,160 | 0,483 | 0,523 |
| Queue | 45,151 | 0,480 | 0,532 |
| Queue haute | 52,467 | 0,481 | 0,526 |

Au changement d’attache, la longueur libre est translatée avec le nouveau point de serrage en gardant sa courbure. Lors de l’initialisation, elle descend dans le sens de la gravité. Le quart de cercle de sortie, la poussée initiale vers l’arrière et les décalages de groupe après la pince ont été retirés. Les guides trop courts ou à moins d’un segment de leur attache restent libres. Sur la coupe de référence, la demi-queue retient 563 guides, chacune des deux queues en retient 867 sur 878.

Le choix enregistré prime toujours. Sans choix, la classique est active. Les valeurs historiques `clip=0` et `clip=1` restent libre et classique. La valeur 2 de l’ancienne coupe cyberpunk continue d’ouvrir la classique. Les cinq choix supplémentaires utilisent 3 à 7. Les queues de cheval utilisent 12 et 13.

| Choix et référence | Placement sur Lara | Section retenue |
|---|---|---|
| [Romantique](https://media.boldhairstyles.com/2026/04/barrette-stack-half-up-hair-69ea4b1d3b846.webp) | Deux barrettes reculées, du bord supérieur de l’oreille vers l’arrière | Laisse devant les oreilles les mèches basses qui encadrent le visage |
| [Écolière](https://m.media-amazon.com/images/I/81ukkLO6keS.jpg) | Une barrette basse par côté, à la hauteur de la pince inférieure de la photo | Remonte les mèches devant chaque oreille, y compris les tempes basses |
| [Asymétrique](https://media.hairtical.com/2026/03/sleek-side-sweep-clip-69b4ead05c9de.webp) | Une épingle oblique au-dessus d’une oreille | Un seul côté, l’autre entièrement libre |
| [Demi-queue](https://cdn.shopify.com/s/files/1/0065/2682/8632/products/barrette-france-luxe-14361546555480_1365x2100.jpg?v=1657220057) | Barrette centrale derrière la tête, juste au-dessus du haut de l’oreille, [largeur de référence](https://store.sanyo-shokai.co.jp/cdn/shop/files/2511-G6V0366209__A_1000x.jpg?v=1760921836) | Ramène la partie supérieure en passant au-dessus du crâne, nuque libre |
| [Couronne](https://i.pinimg.com/originals/29/c8/b4/29c8b4a3e02d8c7f8b538f9c411e6bf5.jpg) | Petite pince centrale plus haute, [largeur de référence](https://stat.ameba.jp/user_images/20170812/07/mizunotoshirou/6f/55/j/o0480048014003077425.jpg?caw=800) | Réunit deux bandes temporales, sans immobiliser le dessus ni imposer de torsade |

Les repères des cinq vues sont relevés dans un carré de 300 pixels, image centrée sans déformation. La distance sommet–haut du pavillon donne l’échelle sur Lara17. Pour la romantique, la séparation visible vers la ligne 35 délimite les mèches libres. Les deux vues de dos donnent les rapports largeur de pince / largeur de tête, soit environ 51/112 et 35/124. Ce sont des estimations en perspective. Les parcours, la symétrie et le choix des follicules cachés sont des adaptations. Aucune photographie n’est chargée en jeu.

Avant le premier rendu, HairClips affecte un emplacement sur l’attache à chaque guide retenu sans déplacer sa racine, écarte les parcours hors de portée et relâche chaque tronçon avec deux extrémités fixes, par [projection de distance à masses inverses](https://matthias-research.github.io/pages/publications/posBasedDyn.pdf). Le jeu sélectionne le bloc de courbes et la géométrie de la seule coiffure active. Il réutilise la courbe CPU lors de la pose. Un seul nœud intermédiaire reste contraint par guide. La réduction tridiagonale coupe le couplage de ses deux côtés. Les autres nœuds restent libres, avec la direction brossée limitée à ce que la mèche peut atteindre. Retirer une attache libère le nœud sur place.

Sur la coupe de référence à 37 segments, le calcul CPU de Lara17 retient 191 guides sur 878 en classique. La longueur excédentaire entre la racine et le premier nœud pouvant atteindre la barrette se répartit en arc de cercle avant projection. L’erreur maximale de longueur d’arête des sections attachées mesurée précédemment sur CPU en classique est de 0,0161 mm après encodage des positions en flottants. La coupe de référence utilise directement ces nœuds. Pour un changement de longueur ou de résolution, le tronçon attaché se rééchantillonne séparément de la pointe libre en prenant la barrette comme origine. Reproduction avec `measure_hair02 art/social --clips`. Ces valeurs ne mesurent ni la ressemblance photographique, ni les vibrations en jeu, ni la performance du GPU. Les boucles, la couleur et les mèches cachées ne peuvent pas se déduire d’une seule vue.

## Surface et densité

La version de départ de team/hair02 est 1f2b9117. Le lanceur utilise Lara17.bin, Lara17.face, Lara17.rig, Lara17.roots, les cinq fichiers de guides et Lara17.clips. La surface capillaire est une estimation sur le vrai maillage. Lara17 ne comporte pas de masque biologique des follicules.

HairScalp.h utilise les 112 sommets du dernier anneau extérieur de la coiffe sculptée, indices 3472 à 3583 du bloc 28226. Ce contour définit des hauteurs selon l'azimut. Le centre transversal est celui du modèle et l'origine en profondeur est à mi-chemin entre les deux tempes du contour. Le calcul découpe chaque triangle de peau selon les hauteurs interpolées à ses sommets. Il conserve la composante connectée au sommet de la tête. Il exclut ainsi 17 sommets internes et 1,44 cm² de faux cuir chevelu. La coiffe et les accessoires de tresse sont retirés du rendu.

Les positions suivent exactement LaraReview.h et LaraPhysics.h. Coordonnées quantifiées divisées par 16 000, échelle linéaire de 1,6002 / (1,806 − 0,0159375). Aire de chaque triangle découpé égale à la moitié de la norme du produit vectoriel, convertie en cm². Les quatre régions sont une convention de projection par composante dominante de la normale extérieure. Les deux côtés sont réunis. Une frontière anatomique différente changerait le total.

[Étude thaïlandaise, tableau 2](https://pmc.ncbi.nlm.nih.gov/articles/PMC7035527/), colonne femmes, 160 participantes. Chaque densité est une moyenne locale de tiges visibles par cm². On extrapole ces points de mesure à la région correspondante. Le tableau décrit les populations physiques. Les variantes de comparaison ajoutent ou retirent un écart-type régional en gardant le diamètre physique fixe. Ce sont des essais visuels, sans interprétation de percentile individuel.

| Région | Aire en cm² | Tiges/cm² ± écart-type | Diamètre en µm | Basse | Cible | Haute |
|---|---:|---:|---:|---:|---:|---:|
| Avant | 23,681099 | 153,9 ± 13,5 | 81,2 | 3 325 | 3 645 | 3 964 |
| Sommet | 119,090852 | 162,6 ± 12,9 | 80,7 | 17 828 | 19 364 | 20 900 |
| Côtés | 225,581171 | 133,2 ± 14,2 | 80,3 | 26 844 | 30 047 | 33 251 |
| Arrière | 126,969384 | 160,1 ± 13,6 | 80,1 | 18 601 | 20 328 | 22 055 |
| Total | 495,322505 | Moyenne cible de 148,154 | Moyenne pondérée de 80,395 | 66 598 | 73 384 | 80 170 |

Deux contrôles de plausibilité donnent une idée des différences humaines. Chez [90 femmes en Égypte, tableau 1](https://pmc.ncbi.nlm.nih.gov/articles/PMC9672870/), les densités moyennes avant, temporale et arrière atteignent 189,5, 154 et 180 avec des diamètres de 62,7, 59,8 et 60,9 µm. Des cheveux plus fins peuvent donc être plus nombreux. Dans [une étude américaine, tableau 2](https://pmc.ncbi.nlm.nih.gov/articles/PMC6219221/), les trois moyennes au sommet sont 149, 178 et 226 tiges/cm² selon le groupe. La cible résulte du choix d'un profil complet mesuré sur quatre sites. Elle n'est pas un plafond ni une propriété connue de Lara.

## Densité de dessin et volume

La séparation entre guides simulés et cheveux dessinés reprend le principe général de [Nalu, GPU Gems 2, chapitre 23](https://developer.nvidia.com/gpugems/gpugems2/part-iii-high-quality-rendering/chapter-23-hair-animation-and-rendering-nalu-demo). Ici, chaque implantation est liée au guide actif le plus proche, avec sa propre courbe dans le repère mobile de celui-ci. Les quatre régions historiques servent uniquement à reproduire les guides physiques et leurs charges. Le dessin utilise une répartition uniforme sur toute la surface. Le cran central conserve les identifiants de référence. Aucune séparation médiane ne commande le sens du peigne. Le rendu et le coût des sept crans restent à vérifier en VR.

## Paramètres et provenance

| Calcul | Valeur ou règle | Justification et limite |
|---|---|---|
| Racines | Sept implantations relaxées indépendamment sur le cuir chevelu entier | Les minima sont vérifiés sur les coordonnées quantifiées. Chaque implantation est stable pour le cran choisi. |
| Guides | 439 à 1 756, centre à 878 | Les sept densités partagent le même choix de guides. |
| Discrétisation | Par défaut 38 points, 37 segments par guide, 33 364 points simulés à 878 guides | Même résolution longitudinale que tools/social/hair17.py et style17.py pour la coiffure de référence. Un groupe par guide. Les passes de boîtes GPU reprennent les 64 fils de DeformMain, sans limite sur la population. |
| Longueur libre | 38,73 à 55,78 cm en mode central | Distance verticale de chaque ancrage à la pointe de la tresse fournie. Cette approximation de longueur ne tient pas compte de son enroulement. Les variantes ajoutent ou retranchent la proportion de longueur comprise entre nuque et pointe, rapportée à la hauteur front-pointe. |
| Pose initiale | Chute sous la pesanteur, en suivant la peau aux contacts | Seuls les tronçons retenus utilisent les trajets calculés pour les attaches. |
| Gravité, masse volumique et module | 9,81 m/s², 1 300 kg/m³ et 4 GPa | Même gravité que LaraPhysics.h. Ordres de grandeur du [modèle de Goldstein et coll.](https://arxiv.org/abs/1204.0371) pour des fibres humaines. La section circulaire est une approximation. |
| [XPBD](https://mmacklin.com/xpbd.pdf) | Un pas fixe par image active à la fréquence de la session. Le nombre de balayages possibles suit la moitié du nombre de points, arrondie au supérieur, soit 19 par défaut. Chaque guide arrête les balayages lorsque tous ses points se déplacent d’au plus un rayon de fibre au cours du balayage. | Bloc tridiagonal de longueur par réduction cyclique parallèle et trois couleurs de flexion. Compliance déduite de EA et EI. |
| Inertie | Le follicule suit le crâne. Le premier segment retient aussi la direction donnée par la brosse. | Intégration dans le monde, contacts inclus dans les balayages. La réparation d’un chevauchement ne crée pas de vitesse de rebond. |
| Frottement | 0,14 et 0,23 selon le sens du glissement | [Bhushan, figure 5.1a](https://ndl.ethernet.edu.et/bitstream/123456789/54670/1/2.pdf#page=102), cheveux vierges contre film de polyuréthane. Substitut expérimental pour les surfaces du banc. À chaque balayage, la correction tangentielle cumulée est bornée par le coefficient multiplié par la réaction normale cumulée. Le déplacement se mesure par rapport à la surface mobile. Les deux multiplicateurs repartent de zéro à chaque image. Le point matériel d’adhérence persiste sous charge. Voir le [traitement des contacts XPBD](https://matthias-research.github.io/pages/publications/PBDBodies.pdf#page=7). |
| Vent | Air standard 1,225 kg/m³. Traînée quadratique par largeur projetée avec coefficient unitaire | Le calcul utilise la vitesse relative perpendiculaire au segment. Pour N fibres, le diamètre du cylindre de même section vaut d √N et la masse est multipliée par N. Cette approximation du faisceau compact ignore sa porosité et la traînée axiale. Le banc impose un flux vers +Z équivalent à la vitesse de chute sur la hauteur front-pointe, environ 3,15 m/s. Le déplacement réel contribue via la vitesse relative. Ce mode ne pilote aucune moto. |
| Mouillage | Masse supplémentaire de 30 %, rapprochement progressif des fibres vers leur guide de la racine à la pointe | [Mesures de sorption rapportées à Manchester](https://pure.manchester.ac.uk/ws/portalfiles/portal/75066660/FULL_TEXT.PDF#page=30). La valeur représente une hypothèse de fibre mouillée. Le regroupement linéaire est une approximation visuelle. Le banc commute deux états sans simulation de gouttes ni séchage. |
| Rendu mat | Quatre bruns de style17.py, exposant 2,2 de LaraReview.h, éclairage de CandleRoom.h | Rubans stéréo avec couverture sous le pixel et écriture de la profondeur des échantillons couverts. Lumière diffuse simplifiée. Le reflet directionnel est désactivé à la position mate. La teinte de la lumière dépend des deux bougies. |

## Vérifications et limites

Le crâne et le visage conservent la carte convexe de 6 × 29 × 29 plans. Les deux maillages oculaires complets sont inclus après retrait de la zone des pavillons. Les triangles liés aux canaux 38, 39, 43 et 44 de Lara17 délimitent cette zone dans le repère de la tête. La recherche tient compte du débattement des pincements et de la largeur du faisceau. Le contact utilise la peau animée, y compris dans le sillon derrière l’oreille.

À la coupe initiale, 15,08 mm divisés par trois donnent 5,03 mm, sous les 6,1 mm observés dans la section de référence. Dans cette zone, HairProject examine le tiers et les deux tiers du segment et les traversées de triangles finis dans la même visite de l’arbre. HairFinish répartit la correction sur les extrémités libres avant de réappliquer les plans crâniens. Cette adaptation des [particules virtuelles de PhysX](https://docs.nvidia.com/gameworks/content/gameworkslibrary/physx/guide/Manual/Cloth.html#virtual-particles) emploie les poids d’un segment. Elle ne crée aucun nœud dynamique, sous-pas ou passage GPU. Une seule contrainte intérieure est retenue par segment. La section de référence ne garantit pas le dégagement sur tout le pavillon ni à toutes les longueurs.

Pour un segment proche de la tête, les deux extrémités libres partagent le même plan de protection. Les fibres décalées utilisent les plans de leur guide jusque dans le dessin. L’implantation reste sur le véritable triangle de peau. Le premier segment quitte le plan local du follicule. Le reste du corps garde les triangles animés et le sol. Une dernière vérification de la hauteur de la dalle protège aussi les pointes après les corrections de longueur et de contact.

La gâchette active la brosse. Le mouvement du gant par rapport à la racine oriente le départ dans le repère local de la peau. Au-delà du rayon de la fibre, le mouvement tangentiel est pris en compte. Le premier segment brossé conserve cette direction jusqu’au geste suivant ou à la remise à zéro volontaire. La main immobile et le souffle de Lara ne réécrivent pas ce choix. Le contact garde le même côté du gant à la tangence. Si ce côté devient inaccessible même à pleine extension du guide, le contact cède. La longueur change par rééchantillonnage de la courbe et prolongement éventuel de la dernière tangente. La forme initiale se recharge au démarrage et sur commande de réinitialisation.

Pour la rotation, le déplacement du point de contact se calcule à partir des quatre repères du crâne entre les deux poses. La prédiction reste inertielle dans le monde. Chaque segment conserve son plan de protection pendant la résolution des longueurs et la finition. Une projection hors de la zone couverte peut demander un nouveau plan.

`HairFinish` clôt le pas après `HairProject`, avant que la membrane ne consomme les impulsions. Il établit les vitesses, les réactions et la mémoire des contacts. Un guide ne peut réutiliser son état que si les déplacements et vitesses des points libres sont nuls, sans échange actif avec le corps ou la main. La recherche de contacts reste active. `HairCull` lit les positions finales et produit la liste de dessin sans modifier la simulation. Le journal GPU calcule l’erreur finale de longueur et le mouvement des pointes après la finition.

Les relevés antérieurs à cette modification décrivent la régression. Le retour au repos, la rotation, les contacts autour des yeux et des oreilles, le brossage et le coût GPU de cette version restent à vérifier en VR.

Les triangles d’une main entrent dans la hiérarchie seulement lorsque la gâchette correspondante est pressée et le suivi valide. Pour une pression p strictement positive, la masse inverse effective ajoutée au dénominateur vaut w (1 − p) / p, avec w la masse inverse du point. La réaction normale d’un contact isolé vaut donc p fois la réaction à pleine pression. Cette compliance évite de réappliquer un gain à chaque balayage. L’ouverture de la mâchoire et le déplacement de la pince faciale suivent la même commande.

Le GPU regroupe les mises à jour des boîtes par sous-arbres de 128 enfants et met les collisions des guides dans une passe indépendante. La sélection de dessin borne la largeur maximale de chaque ruban à partir des positions simulées, des décalages des racines et des matrices de toutes les vues. Le dessin indirect conserve l’identifiant, le rang de couverture et la teinte d’origine. La densité simulée reste inchangée. Le compteur `drawn` mesure les instances retenues, y compris celles qui seront occultées.

Le calcul ne garantit pas une longueur exacte en fin de pas. Le journal donne son erreur maximale.

Recalcul hors jeu depuis la racine du dépôt avec un compilateur C++20.

```sh
g++ -std=c++20 -O2 tools/social/measure_hair02.cpp -o measure_hair02
./measure_hair02 art/social roots.csv
```

La dernière colonne de poids est implicite dans le CSV. Le poids du premier sommet vaut 1 − u − w. Chaque masque de fibre identifie les versions où elle est visible. Les tests vérifient les coordonnées, les comptes et l'inclusion des trois populations. Le CSV est facultatif et le jeu n'en dépend pas.

Le test `tools/social/test_hair02_walk.cpp` rejoue 1 183 images à 72 Hz. Il utilise les en-têtes XInput et Bullet du projet. Le lancer depuis la racine, avec `art/social` comme premier argument facultatif. Il vérifie les chaînes articulaires, le regard, les appuis des pointes et des paumes, les pivots et les déplacements jusqu'au retour debout. Il contrôle aussi les pressions de la manette, le déclenchement depuis la position couchée, le calibrage et les trois fréquences du saut.

## Archives des essais antérieurs à la refonte GPU

Les mesures qui suivent précèdent le raffinement des oreilles et la nouvelle densité de dessin.

### Essai au sol et retrait de la main

Reproduction CPU isolée du calcul de `HairSolve` à 72 Hz, avec une dalle plane et un seul guide sec de 51,8 cm, diamètre 81,2 µm. Les 18 premiers segments descendent vers le sol et les 19 suivants reposent à plat. Après trois secondes de stabilisation, la racine descend et remonte de 10 cm suivant une sinusoïde, une fois par seconde pendant quatre secondes. La mesure couvre aussi les deux secondes suivantes. Le témoin sans frottement met les deux coefficients à zéro dans la reproduction uniquement.

| Débattement horizontal de la pointe | 695fcb1c | Avec correction |
|---|---:|---:|
| Coefficients habituels | 112,91 mm | 37,53 mm |
| Frottement nul | 112,96 mm | 88,65 mm |

Dans un essai indépendant, un triangle vertical déplace la mèche latéralement puis disparaît après une demi-seconde. Au bout de 5,5 secondes supplémentaires, le plus grand décalage latéral parmi les points du guide atteint 56,35 mm sur la dalle et 0,16 mm quand la mèche pend librement. L’ancienne version perdait le contact du triangle sur la dalle. Le test réduit ne reproduit ni les triangles du gant complet, ni le crâne, ni le rendu. Les mesures de marche et de stabilité ci-dessous précèdent cette correction.

En VR, abaisser la tête plusieurs fois au-dessus de la dalle, puis déplacer une mèche avec le gant et le retirer. Comparer la forme du pli, le déplacement des pointes par rapport au sol et la reprise de la tension quand la tête remonte. Refaire le geste sur une mèche suspendue. Les compteurs de contact mesurent les réactions du solveur avant le contrôle final des longueurs. Un même point peut produire deux contacts.

### Stabilité et visibilité des versions précédentes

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

## Vérifications hors casque du repos et du brossage

Rejeu des noyaux HLSL avec DXC vers SPIR-V et Vulkan logiciel. Le mannequin de référence est fixe, sans respiration ni animation faciale. Les essais ont un pas de 1/72 s. Les chronométrages logiciels ne prédisent pas le coût sur la carte graphique du joueur.

* Sans mains ni vent, sur 75 images, le contrôle des segments des 73 384 fibres reconstituées avec le décalage de dessin trouve 696 fibres entrant au moins une fois dans l’enveloppe convexe d’un œil avec e2873b84 et aucune après correction. Ce contrôle géométrique exclut les effets de largeur à l’écran. Sur les 14 derniers intervalles, le déplacement moyen des pointes des guides passe de 1,139 à 0,491 mm par image et le maximum de 20,726 à 2,570 mm. Seuls 4 guides sur 878 avaient atteint le repos complet à la fin de ce court essai.
* Un triangle de contact défilant vers l’arrière a orienté 269 guides. Pendant les 15 images suivant son retrait, aucun de ces guides n’a perdu sa direction mémorisée. Le déplacement maximal mesuré du premier point libre de la courbe initiale, désormais orienté par le brossage, est inférieur à 0,001 mm. La main Quest réelle reste à vérifier.
* Avec une dalle surélevée à 1,27 m et un triangle de gant maintenu immobile à partir de l’image 9, le déplacement moyen par pas entre les images 34 et 48 passe de 1,319 à 0,036 mm près du gant et de 0,746 à 0,566 mm au sol. On mesure les points présents aux deux instants dans l’emprise du triangle à portée de leur faisceau ou posés sur la dalle. Le mouvement au sol comprend le glissement pendant la chute des longueurs.

## Mesures avec la refonte

Le journal `.oasis-local/social-gpu-*.log` sépare surfaces, textile, contacts des guides, résolution, projection, finition et dessin. `repaired` compte les points classés à l’intérieur et reprojetés.

## Piste de tricot pour Clothe01

Le haut Intello de [Clothe01](https://github.com/Tabernacle666/PooLabVR/blob/8aef535242bf96f640baec4156fcc8549e27c176/src/app/StreetWeave.h) dessine déjà ses torsades dans un atlas. La géométrie du fil pourrait reprendre les courbes de Hair02. Le drapé et les contacts resteraient sur la grille du vêtement. Cette piste n’est pas implémentée.

1. Préparer les rangs, les boucles continues et l’ordre dessus-dessous dans les coordonnées du patron. Les coordonnées `yarnUV` repèrent le motif. Les coutures et les changements de panneau demandent des liens explicites pour maintenir la continuité du fil.
2. Attacher les points de contrôle aux triangles et les déformer dans le repère de surface déjà employé par `TextileFinish`. Aux croisements, préserver la séparation des deux passages dans l’épaisseur du tricot. Le fil suit le vêtement jusque dans les plis.
3. Reprendre la courbe d’Hermite, le transport des axes, la subdivision projetée commune aux deux yeux et le rendu des fibres. Un gros fil visible en relief demande une section arrondie avec profondeur, car le ruban orienté vers la caméra peut aplatir un croisement. La première comparaison utile serait un revers de manche vu de près et de profil, en flexion.

[Stitch Meshes](https://www.cemyuksel.com/research/stitchmeshes/) décrit la construction des trajets de fil à partir des mailles. [Real-Time Knit Deformation and Rendering](https://kuiwuchn.github.io/rtstitch) part d’un maillage animé et optimise les points de contrôle des fils. Une version limitée au dessin dans OASIS ne simulerait ni le glissement entre mailles ni leurs efforts mutuels. Son coût VR reste inconnu.
