# Aventure • Mac-Mac

Dans le lanceur integration, choisir team/aventure, compiler et jouer. En ligne de commande, build.bat puis run.bat. Le départ chantier de Kénogami reste disponible avec `run.bat chantier`.

Le point de repère est la chute Mac-Mac, Mpumalanga, Afrique du Sud, 25,00052° S, 30,81610° E. La dénivellation de référence est de 65 m. Sources géographiques [Mapcarta](https://mapcarta.com/24926144) et [South African History Online](https://sahistory.org.za/place/mac-mac-falls). Le relief local de la gorge, la division des deux nappes, les peuplements et les pistes sont une interprétation OASIS. L'eau utilise la couverture planétaire. Le débit de la cascade n'est pas simulé.

Le 90 pointe vers le sud. La piste de boue fatale commence environ 5 m devant lui et monte vers la chute. La parallèle de sable est à gauche, à une trentaine de mètres par la bande de terre. Les deux communiquent en haut. Les profondeurs initiales sont de 1 m et 76 cm. La recette géographique est indépendante du départ et reste dans l'atlas. Les ornières suivent la durée de vie habituelle de la session.

### Sortir de la boue

Pour repartir en pente dans la boue fraîche, essayer la première courte avec le différentiel central bloqué. Monter progressivement vers 40 % de gâchette. Les crampons qui patinent remanient la boue, la pression de l’eau réduit la prise et le pneu enfoncé doit pousser le bourrelet devant lui. Le sol garde donc la trace des tentatives.

Le test portable compare deux départs arrêtés sur une même pente à 117 m dans le repère local, avec un sol neuf à chaque essai. En deux secondes, le 90 se déplace de 42,6 cm à 43 % de gaz et de 4,6 cm à fond. Ces valeurs décrivent ce réglage du jeu.

## Commandes Quest

À proximité du siège gauche, serrer progressivement une poignée pour embarquer. B maintenu pour descendre. Chaque embarquement commence en première personne. Le moteur tourne déjà. Première longue engagée. Gâchette droite pour les gaz, gauche pour le frein. L'embrayage accompagne le changement de vitesse et le démarrage.

| Entrée | Près du siège | En conduite |
|---|---|---|
| A | Déployer ou replier la toile | Essuie-glaces |
| B court | Basculer le pare-brise | Basculer le pare-brise |
| X | Poser ou retirer la roue de secours | Frein de stationnement |
| Gâchette gauche + A | Ouvrir ou fermer le capot | Frein et essuie-glaces |
| Clic du stick droit (R3) | Vol libre habituel | Alterner cockpit et vue extérieure |
| Stick droit en vue extérieure | — | Tourner autour du 90 et régler la hauteur |
| Clic du stick gauche | Recentrage habituel | Replacer le 90 |

Tenir le volant avec un ou deux grips. Relâcher à gauche pour retrouver le gant suivi et son outil de poignet. Relâcher à droite pour approcher un levier. La prise surlignée guide le gant. Les changements de prise préservent l'angle du volant. Le stick gauche offre une direction de secours.

- Le grand levier suit un H. Vers l'avant, R tout à gauche puis 1, 3 et 5. Vers l'arrière, 2 et 4. Traverser le point mort pour changer de couloir. Lâcher le grip pour valider la fin du geste.
- Sur le petit levier, pousser pour les courtes, tirer pour les longues, relâcher au centre pour le neutre. Changer de gamme à moins de 5 km/h. Un geste latéral à gauche verrouille le différentiel central, à droite le libère.
- Lever le frein à main ou le repousser, ou utiliser X. On peut le saisir à tâtons. Sa zone de prise se prolonge de 24 cm vers le passager. Les deux sélecteurs gardent leur priorité si on les approche directement.
- Le clavier V reste disponible. En vue extérieure, la caméra suit le cap et les contrôleurs restent repérés par rapport au siège.
- Les témoins P, L, D et R indiquent respectivement le frein à main, les courtes, le blocage central et la marche arrière. La charge provient du moteur. La tension est une estimation visuelle.

### Canal 19

Garder la main gauche au volant. Approcher la droite par le haut du poste jusqu’au surlignage du combiné. Les deux leviers et le frein à main restent prioritaires à leur hauteur.

| Geste à droite | Effet |
|---|---|
| Serrer le grip sur le combiné surligné | Le combiné rejoint la paume en émission. Le bouton latéral s’enfonce et le cordon suit la main. |
| Relâcher le grip près de l’oreille | Le combiné reste en main et passe en écoute. Une voix anglaise énonce des groupes de chiffres aléatoires séparés par de la friture. |
| Resserrer le grip | Émission immédiate. La voix s’interrompt. |
| Relâcher le grip près du tableau de bord ou y ramener la main déjà ouverte | Le son s’éteint et le combiné revient sur son clip suivant une courbe de 0,21 à 0,50 s. |

La gâchette droite commande toujours les gaz et la gauche le frein, même en émission et pendant le raccrochage. Le grip droit suffit pour alterner entre émission et écoute. La zone d’écoute s’étend jusqu’à l’approche du tableau de bord pour permettre de baisser le bras.

La position de la grille par rapport au casque règle le délai, le niveau et le filtrage de chaque oreille. La vitesse du bout du fouet, mesurée après l’animation de ses neuf segments dans le repère du châssis, module le ronflement à 50 Hz, ses harmoniques et les crépitements. Le CB simule une émission locale sans capturer le micro ni transmettre sur le réseau. Les trois molettes de façade restent fixes.

Les dix chiffres proviennent de la synthèse Flite SLT. Ils sont intégrés à la compilation. Seule leur régénération par `tools/build_cb_digits.py` demande FFmpeg avec libflite et NumPy. Le test autonome `tools/test_cb.cpp` accepte en argument un fichier de sortie PCM stéréo signé 16 bits à 48 kHz.

### Référence de conduite manuelle sans G27

[VehicleManualControls.h](../src/app/VehicleManualControls.h) regroupe la direction à une ou deux mains, la prise, le passage au neutre et les crans de la boîte à cinq vitesses avec marche arrière en haut à gauche. Les seuils et la trajectoire du geste sont communs. [AdventureControls.h](../src/app/AdventureControls.h) fournit la géométrie du poste de conduite. La sélection mécanique et l’embrayage restent sous la responsabilité du véhicule. Le 90 est le premier utilisateur de ce composant.

## Comparaison avec le 90 de 1992

Les vues ci-dessous sont des rendus de contrôle du GLB livré, sous éclairage de studio dans Blender. Les photos de référence viennent du [200Tdi de Pangaea Classics](https://www.pangaeaclassics.com/1992-land-rover-defender-90). Les roues de la référence ont été remplacées et la carrosserie est fermée. Le 90 de Mac-Mac garde ses Bogger, ses demi-portes et son pare-brise rabattable.

| Angle de comparaison | Détail retenu pour le 90 de Mac-Mac |
|---|---|
| [Face](https://images.squarespace-cdn.com/content/v1/63ea226842278239f56bec0f/1612d840-e431-4ba0-bac8-bc9c446f73eb/IMG_0343.jpg) et [bloc optique](https://images.squarespace-cdn.com/content/v1/63ea226842278239f56bec0f/cc5e2be8-e3b2-40e4-b6fc-903b5371760e/IMG_1239.jpg) | Les lames s’arrêtent dans un cadre à retours. Les veilleuses blanches passent au-dessus des clignotants. Le réflecteur est suggéré par le verre bombé strié. |
| [Sous le pare-chocs](https://images.squarespace-cdn.com/content/v1/63ea226842278239f56bec0f/11b63d12-c894-4e3f-b0d4-66a57f25c8a0/IMG_1028.jpg) et [pont en oblique](https://images.squarespace-cdn.com/content/v1/63ea226842278239f56bec0f/75cfe571-166c-43e3-959e-d0eb227da12d/IMG_1032.jpg) | Carter embouti décalé à droite, bouchon de niveau sur la face, vidange sous le carter et bride boulonnée côté arbre. Les joints homocinétiques restent dans les pivots comme dans le [manuel du pont avant](https://workshop-manuals.com/landrover/defender-90-nas/front_axle_and_final_drive/description_and_operation/description/). |
| [Flanc droit](https://images.squarespace-cdn.com/content/v1/63ea226842278239f56bec0f/a3458e81-d051-4ee8-91af-1cde2b7a3eeb/IMG_0294.jpg) et [trois quarts arrière](https://images.squarespace-cdn.com/content/v1/63ea226842278239f56bec0f/df617c25-10d0-4c54-a475-903f66c99606/IMG_0364.jpg) | Goulotte à droite, répétiteurs latéraux, renforts, attaches de bâche et fermoirs du hayon. |
| [Instruments](https://images.squarespace-cdn.com/content/v1/63ea226842278239f56bec0f/e419479c-3914-4c52-a468-f84666f4650c/IMG_1170.jpg) | Grand compteur à droite et petits cadrans à gauche sous visière. Le choix des jauges, des témoins et du CB est propre à OASIS. |

![Face avant](aventure/90avant.jpg)
Les quatre vues mécaniques utilisent les poses du jeu et des couleurs de contrôle. Les ressorts et la barre Panhard sont orange, les amortisseurs turquoise et les tirants bleus. Ces couleurs servent uniquement à la documentation.

![Coupelles et amortisseur en croisement de ponts](aventure/90ressort.jpg)
![Triangle et rotule au-dessus du pont arrière](aventure/90triangle.jpg)
![Pont avant et direction](aventure/90pont.jpg)
![Croisement de ponts aux butées opposées](aventure/90flex.jpg)
![Trois quarts arrière](aventure/90arriere.jpg)
![Cadrans depuis le siège](aventure/90instruments.jpg)
![Détail du poste CB](aventure/90radio.jpg)

![Combiné à hauteur de l’oreille droite du conducteur](aventure/90ecoute.jpg)

Les tubes de pont passent de 98 à 72 mm de diamètre. Le disque avant modélisé mesure 298 × 14 mm. Ce sont des cotes de construction de l’asset. Les arbres suivent la suspension et tournent selon la moyenne des demi-arbres et le rapport de pont. Les supports du diesel transmettent un léger mouvement au capot, sans secouer la caméra.

### Cinématique des ponts

Le 90 modifié utilise trois tirants avant et une barre Panhard. Ce montage hors route est un choix pour le jeu. Les déplacements des roues imposent la hauteur et le roulis de chaque pont. Quatre contraintes de longueur déterminent son déport, son mouvement longitudinal, son lacet et l’inclinaison du pignon. Le triangle arrière est une pièce rigide articulée sur deux bagues coaxiales et une rotule de pont.

La fusée intérieure donne le braquage. La barre d’accouplement fixe celui de l’autre roue. Le bras du boîtier de direction pivote pour maintenir la longueur de la bielle. Le sol et les roues visibles utilisent les mêmes angles. Seuls les ressorts changent d’échelle dans la suspension. Les amortisseurs et les arbres coulissent en deux parties. La simulation ne calcule pas encore les efforts individuels dans les pivots.

Le contrôle de géométrie a porté sur 15 poses, en combinant les deux butées de direction et le centre avec le repos, la compression, la détente et les deux croisements. Les spires s’appuient sur les isolateurs de coupelle. Les passages intérieurs des ailes et le plancher de benne dégagent les ressorts. Les butées verticales sont à +97 et −155 mm.

Le GLB complet compte 362 166 triangles. Dans la configuration de départ, 325 140 triangles sont soumis avant la sélection du rendu. Les groupes de la bâche, de la roue de secours et des témoins éteints sont absents de cette soumission. Ces comptes ne prédisent pas le temps GPU.

Le MatterGun projette directement sur le sol technique. La position du canon utilise la précision de la main en coordonnées planétaires. La visée du projectile et la rémanence du laser sont retirées pendant son utilisation.

### Ombres

Pour le 90, le shader interpole la position du triangle par rapport à l’œil. Les rayons solaires partent de cette surface pendant la passe couleur. Le véhicule continue à projeter des ombres dans la scène. Chaque œil évalue ses propres échantillons. Le décor utilise le pré-calcul de team/moteur. Le supplément d’éclairage sous la caisse a été retiré. Le résultat en mouvement et le temps GPU restent à vérifier en VR.

Les cabochons teintés laissent voir le réflecteur et l’ampoule. Le relief de la peinture et sa rugosité varient sur les panneaux. Les reflets du ciel et du sol sont approximés. Les rétroviseurs ont été retirés pour éviter les rayons de réflexion de la scène. Le coût réel reste à mesurer dans le casque.

## Fabrication

Le volant est à gauche pour permettre le changement de rapport de la main droite. Le modèle sans marques utilise un empattement de 2 360 mm et les rapports LT77 et LT230 du [catalogue 1991](https://autocatalogarchive.com/wp-content/uploads/2017/05/Land-Rover-Defender-1991-UK.pdf). Les pneus reprennent la géométrie nominale du [Bogger B-150](https://www.intercotire.com/tire/bogger) de 35,3 po, avec une sculpture directionnelle originale à trois longueurs, jantes noires 15 × 8,5 et rehausse de 50,8 mm. La sculpture, les réglages des ressorts et la synthèse sonore sont des choix de modélisation. Les butées limitent la compression, sans découpe de la carrosserie.

Le paquet livré suffit au jeu. Pour régénérer les volumes, lancer `python tools/build_aventure.py` avec NumPy. Le contrôle portable `tools/test_aventure.cpp` prend en argument le dossier earth préparé. Il vérifie les longueurs des liaisons sur 361 combinaisons de débattement par pont, les deux sols, la direction à une main, les deux leviers, la prise déportée du frein et la mise en mouvement. La compilation Windows et la sensation au casque restent à vérifier sur la machine cible.
