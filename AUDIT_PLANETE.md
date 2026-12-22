# OASIS · État de la planète au 22 décembre 2026

**Intégration du 22 décembre.** Sept équipes, neuf étapes guidées et un départ à pied sur la plage ouest du lac Kénogami. Les contrôles automatisés portent sur les données et le code. Restent la compilation native Windows, la mesure à 72 Hz et les visites en casque avant diffusion aux équipes.

## Décider d’un raccord

1. Préserver ce que le joueur vient vivre au lieu, notamment les gestes, la lumière, la météo et les interactions. Garder les coordonnées et les sources quand elles existent.
2. Si deux systèmes décrivent le même phénomène, corriger la source commune et confronter les résultats en visite libre et guidée. Distinguer le lit, le niveau de l’eau et un ouvrage porteur.
3. Pour un conflit local, choisir le plus petit déplacement crédible sous 500 m. Vérifier la pente, le drainage, les espèces admissibles, le dégagement et l’accès à pied. Mesurer le déplacement depuis le lieu d’origine, sans cumuler les corrections.
4. Si un chantier de fond reste nécessaire, conserver le lieu sur la planète et l’omettre de la liste de visite. Contrôler chaque nouvel arc avant de le proposer. Un cas non renseigné garde son statut d’estimation.

## Visite guidée et retour libre

La boucle va de la plage ouest de Kénogami à Sweni, Lamar, la baie des Fidji, le quai de Vancouver, le stationnement de Montréal, le chantier hydraulique du Kénogami, le boulevard de Montréal et la sablière des Forges à Trois-Rivières. Elle revient ensuite sur la plage. Mac-Mac et son Defender 90 restent accessibles en libre avec le départ `OASIS_KENO=aventure`. La cadence du 90 reste à régler. Le raccourci `OASIS_FORGES=1` place le joueur à pied dans la sablière.

| Situation | Commandes |
|---|---|
| À pied à moins de 5 km d’une étape | Maintenir la gâchette gauche et appuyer sur B pour la suivante ou A pour la précédente. Le départ utilise l’étape active la plus proche. |
| En vol | A vers le précédent, B vers le suivant. Appuyer dans le sens opposé fait demi-tour sur le même arc, y compris en montée et en descente. Répéter le sens courant laisse l’horloge inchangée. Aucun trajet en attente. |
| Dans la pépine ou un autre véhicule, en nage, en escalade et dans les menus | Le trajet ne démarre pas. Les commandes de caméra et des outils restent locales. Aux Forges, B seul à pied reste disponible pour la pelle. |
| Caméra | R3 alterne les vues intérieure et extérieure une fois assis dans un véhicule, pépine et motomarine comprises. À pied, le clic droit conserve le vol libre. V reste disponible au clavier et F8 conserve le diagnostic de reprojection. |
| Capture | Y à gauche reste réservé à la capture, y compris en vol et en pause. Dans les réglages en pause, la gâchette gauche remplace Y pour diminuer une valeur. |

La vitesse est relative aux six secondes de référence. Au démarrage, `OASIS_TOUR_SPEED=0.75` donne huit secondes et `1` rétablit six secondes. Sur Sweni–Lamar, cela donne environ 1 992 km/s en moyenne sur la séquence de huit secondes pour 15 934 km. La vitesse horizontale varie selon la distance et la phase. Le survol central dure environ 4,53 s à 100 m. Les réglages de cadence et la table `FaunaFlight::order` sont indépendants. L’aller et le retour partagent les mêmes coupes. Une perte de suivi ou une pause suspend l’horloge.

## Ce qui a avancé

Les sept équipes ont fourni les expériences ci-dessous. La vie marine se répartit selon le milieu. La baie des Fidji offre un accès depuis la rive, sans terrain de démonstration ni panneaux.

| Équipe et tête vérifiée | Évolution depuis le premier inventaire du 21 décembre au soir | État dans le candidat |
|---|---|---|
| Moteur `09a0056` | Poussée godet plein, attelage sur place, FourTrax de chantier, retrait des conifères | Repris avec l'hydraulique du candidat. Tests plage, rivière et poussée réussis. Seule équipe ayant avancé depuis `408821f`. |
| Faune `73b53f3`, `fd76474` | Espacement des bisons, usure cumulée du sol, rive de Sweni, dispersion des lionnes | Deux lieux et survol raccordés. Tests de sol, de comportement, de trajectoire et de mise au repos réussis. Rendu à vérifier en casque. |
| Marine `cd8b6af`, `9cea0d6` | Océan géographique, sommeil des squelettes, dégagement de la baleine | Déjà dans `408821f`. Géométrie et répartition vérifiées. Arrivée sèche aux Fidji dans la boucle en essai. |
| Aventure `2310aa6` | Articulations du 90, ressorts, ponts, boue et optiques | Mac-Mac et radio intégrés dans `9365fb3`. Conduite, articulations et CB testées. Temps en casque à mesurer. |
| Capacités `62542ac` | Propagation dans les branches, braises, extinction, cendres | Les Forges et le feu ont rejoint le sol commun dans `7b8276c`. La pépine réemploie la géométrie municipale. Aucun ancien catalogue de conifères ni panneau d’essai importé. |
| Urbanisme `5a1f2b4` | Piscine, bras et caméra indépendants | Bloc de Montréal relié à la route. Terrassement, piscine et mobilier vérifiés par calcul. Inspection des bâtiments, du réseau électrique et des commandes en casque à faire. |
| Véhicules `721cb8f` | Tracé canadien | Profil et chaussée raccordés. Essais de rive et de traversée maritime sur le fond commun. GT94, F190, Big Red, FourTrax et XL500R au stationnement de Montréal. Desserte des dépôts et arrêts de neige à raccorder. FL Studio exclu. |

## Raccords vérifiés sur le candidat commun

1. **Survol de l'océan.** Dans `6db58c9`, 103 positions sur 408 étaient immergées, jusqu'à 5 348,740 m sous l'eau. Le vol suit maintenant la même surface que le vol libre. Sur les 15 934 km en huit secondes, 126 positions sont marines et aucune n'est immergée. Le test lance des rayons sur les triangles du terrain et vérifie la houle depuis le centre et deux origines espacées de 64 mm. Aucun rayon manqué. Écart maximal au centre de 0,147 m pour un seuil inchangé de 1 m. Cible de 100 m et arrivée à pied à Lamar conservées. Il s'agit d'un calcul géométrique, sans images du casque.
2. **Animation commune.** Les véhicules, Sweni et les animaux marins publient dans le même tableau de poses. Les trois maillages d'un individu de Sweni partagent son squelette. L'évaluation et le transfert omettent les plages sans soumission, en gardant les ombres soumises. Le test de sélection utilise 75 squelettes directs, deux sur tuiles et un intervalle réservé à un véhicule. Il couvre les changements de coupe, le repos complet et le réveil. Vérifier encore les articulations visibles et la continuité temporelle sur GPU.
3. **Eau à Sweni.** Au centre, la surface, l'atlas et la SPX donnent tous 25 cm contre 0 auparavant pour les deux dernières lectures. Profondeur maximale du maillage de 1,48 m. Sur trois points, la coque lit la hauteur de la surface au-dessus des triangles à 1 mm près. Les trois sols restent déformables. La rive ouest a perdu le code de carrière et la mare est exclue des mises à l'eau.
4. **Motomarine.** Le sélecteur utilise la colonne physique du jeu. Depuis une rive sèche, il teste les dégagements de la coque de Véhicules, puis cherche un axe de départ dégagé sur 100 m. Ce dernier contrôle échantillonne l'atlas tous les 4 m. Il reste à vérifier les obstacles plus fins. Un rayon par mise à jour, 24 directions au maximum par recherche, reprise après 4 m et maintien de l'engin dans les 115 m. Sur la plage de Kénogami le test indépendant retrouve deux fois un point à 5,04 m avec 1,02 m d'eau. En jeu le point d'amarrage d'origine reste prioritaire. La session réutilise le modèle chargé et conserve les états des engins conduits jusqu'à la réinitialisation explicite. Tester en casque le retour à plusieurs embarcations.
5. **Détroit de Géorgie.** Avec le départ latéral du quai et le fond commun, la coque trouve 76,484 m d'eau au départ. À 120 pas de physique par seconde, le même trajet rectiligne vers l'ouest mène à l'échouage après 54 306,158 m, contre environ 54 327 m sur la branche. Dix secondes plus tard, vitesse et poussée nulles. Ce contrôle isole la propulsion et l'échouage. L'accès à la selle est contrôlé séparément au point 10.
6. **Lacs non sondés.** Le profil de rive et le relief fournissent une estimation commune au terrain, à la motomarine et aux dépôts. Sur 51 rives sèches, les profondeurs calculées à 100 m vont de 11,05 à 22,03 m. Quatre mises à l’eau sur quatre et un dépôt de 20 cm ont été vérifiés. Les profils locaux conservent la priorité.
7. **Montréal.** La bretelle de 370,34 m rejoint le boulevard sur le sol existant. Aucune interruption sur 441 points, contrôle des colonnes tous les dix points et pente maximale de 1,37 %. Les 140 lampadaires, poteaux et bornes examinés laissent la chaussée libre. La pépine utilise le même modèle que le chantier du lac. Le mobilier est ancré au relevé municipal indépendamment du lieu de départ.
8. **Canada.** Les 4 827,25 km suivent la ligne de Véhicules. Les approches sèches regroupent les 80 franchissements initiaux en 73 ensembles de tabliers couvrant 471,79 km. Les 145 extrémités côté terre ont un écart maximal de 4 mm sur l’axe du maillage fin. Le dernier ouvrage arrive à l’eau. Pente de calcul maximale de 6 %. Les 3 853 points mouillés à 40 m de part et d’autre conservent le fond. Sur l’axe hors descente du quai, la hauteur libre échantillonnée tous les 5 m va de 3,29 à 361,29 m. Le cas haut correspond à la rive à 373 m près de 47,211° N et 70,652° O. Inspection des supports et des raccords latéraux encore requise.
9. **Interaction entre sols.** Le dépôt sur une dalle reste meuble. La berge garde sa règle de mélange. Les deux poussées du FourTrax à Kénogami rendent les mêmes gains de 0,3346 et 0,1911 m³ dans le chenal qu’avant Urbanisme. Le premier essai donne un débit aval de 72,16 % du débit initial.

10. **Quai de Vancouver.** La rampe descend à 2,589 % vers les 12 derniers mètres à 1,05 m au-dessus de l’eau. Recherche depuis le tablier, SPX à 72 cm du bord et nez vers le large. À 20 cm du bord, la prise du siège réussit à 1,761 m avec la limite habituelle de 1,80 m. Le test de propulsion couvre les 100 premiers mètres et vérifie le dégagement de la coque. Le fond reste à 76,484 m sous l’eau. La validation du geste en casque reste à faire.

11. **Parc automobile.** Le contrôle vérifie les 323 triangles découpés pour le test, cinq places sèches sur asphalte et 248 cellules marquées par le pneu. Le G27 simulé donne 258,24 km/h en quatrième après 45 s dans la GT. La carte retrouve 21 destinations, 256 dépôts et 31 arrêts de neige. Les fichiers de la GT et du F190 sont lisibles et le F190 correspond au manifeste. Les essais avec le volant physique et le casque restent à faire.

## Raccords encore ouverts

1. **Ponts et terre ferme.** Inspecter la chaussée depuis la voiture et la coque. La longueur et la hauteur des ouvrages résultent du tracé de jeu et du relief de l’atlas. Le contrôle de hauteur ne prouve ni la navigabilité de chaque passe ni la qualité visuelle des structures.
2. **Chantier des Forges.** Douze piles sur 10 000 m², deux foyers et deux feuillus. Le test dénombre 431 portions de sol et 344 800 triangles de détail. Le bilan des 200 m³ de la tranchée tient après prélèvement, transport et remblayage. Les essais des deux godets, des deux lames, de la pelle et de la suspension de la combustion du VTT réussissent. Vérifier en casque les foyers, les projections, la fumée, les outils et la reprise au retour.
3. **Commandes du circuit.** Le test de l’horloge couvre les deux sens à 60, 72, 80, 90 et 120 Hz, les pressions répétées, les demi-tours à 0,5 s, 4 s et 7,5 s et la reprise après perte du suivi. Les entrées physiques, la lumière et la météo restent à vérifier en casque.
4. **Survol.** Huit arrivées sur terre et une sur le tablier sec du quai, 3 672 positions échantillonnées à 100 m du sol ou de l’eau. Le calcul de distance MG2 utilise le relief local. L’écart des rayons centraux sur terre est inférieur au millimètre. Le test stéréo Sweni–Lamar donne 0,147 m au maximum en incluant les vagues.

**Mémoire du trajet.** Le premier ordre testé rapprochait les deux étapes du Kénogami puis les deux de Montréal. Il demandait 18 124 926 triangles dans le test géométrique. Le nouvel ordre en demande 5 642 482, soit 68,9 % de moins sur les mêmes neuf lieux, avant ajout des tabliers et découpe des emprises. Les pages rigides du terrain ne réservent plus de poids de squelette. Ces mesures CPU ne donnent ni la mémoire résidente ni la cadence GPU.

## Raccords visuels et géographiques

- Le mode de départ de Kénogami rejetait les candidats d'herbe et d'arbres hors de son triangle de relevé. Les contrôles locaux sont maintenant limités à la couverture régionale. Les couleurs des cultures relevées gardent leurs identifiants. Les prairies naturelles emploient une plage distincte dans le même attribut de plante. La densité et la hauteur dépendent du biome, du climat et d'un champ spatial stable. Aucune parcelle agricole n'est déduite de la seule couleur.
- Le catalogue continental ne contient plus que quatre recettes de feuillus. Les anciens modes chargent également des feuillus. Les indices de Sweni et des shaders ont été réaccordés. La taïga peut encore paraître trop vide. Conserver l'absence des conifères et mesurer la couverture du sous-bois.
- L'atlas compilé attribue la neige à tout terrain au-dessus de 4 500 m. L'estimation de roche et d'éboulis réutilise le relief sur neuf cellules, le climat et la profondeur au roc. Elle exclut les régions polaires et le climat de calotte. Le relief, les couleurs et les densités restent des estimations à l'échelle de l'atlas. Elles ne constituent pas une reconstitution photographique de 1994.
- À Lamar et Sweni, comparer les contours des prairies aménagées à ceux du biome environnant en passant du sol à l'orbite. À Montréal, vérifier de nuit les luminaires et les raccords du réseau en approchant par la bretelle. À Mac-Mac, vérifier la transition de la gorge et des pistes avec l'altitude régionale. À Trois-Rivières, le test du chantier relève encore 5 548 triangles de pancartes. Vérifier leur pertinence pour le monde commercial.

### Mesures de couverture

| Échantillon | Résultat sur le candidat | Ce que la mesure indique |
|---|---|---|
| Grille mondiale de 64 440 points | 11 783 candidats d'herbe naturelle, dont 1 778 en savane et 104 en prairie inondable | Éligibilité au semis, sans compter les brins effectivement rendus. |
| Mongolie orientale, 45–48° N et 108–116° E | 68 291 des 68 367 cellules de steppe dépassent 65 % de probabilité de présence pour une valeur médiane du champ spatial. 17 982 cellules désertiques restent sans herbe. | Échantillon de cellules, pas une surface mesurée par satellite. |
| Andes, 7–23° S et 78–65° O | Dans 32 026 cellules de neige initiales, 31 168 conservent la glace, 435 exposent de la roche et 423 des éboulis. | Estimation de substrat. La vérification visuelle en casque reste à faire. |
| Eaux intérieures hors axes fluviaux et couverture locale | 158 points sur 158 atteignent 65 cm après estimation, contre zéro avant. | L’espace de manœuvre de la coque doit encore être testé à chaque amarrage. |

Pour situer les hypothèses, voir le [zonage écologique de la FAO](https://www.fao.org/4/ad652e/ad652e20.htm), le [plan de gestion de l'eau de Mongolie](https://faolex.fao.org/docs/pdf/mon169789.pdf#page=27) et les [classes de couverture de MapBiomas Pérou](https://peru.mapbiomas.org/wp-content/uploads/sites/14/2026/02/1-ATBD-General-MapBiomas-Peru-Coleccion-3.0-EN.pdf#page=32). Les seuils du jeu sont des paramètres de simulation. Les sources du relief et du climat sont répertoriées dans [la notice de l'atlas](assets/earth/README.md).

## Raccords de comportement et de performance

| Phénomène | Limite observée | Vérification à exiger |
|---|---|---|
| Feu et fumée | Les foyers et les arbres partagent déjà `Smoke::advance`. Le chantier impose deux arbres, deux foyers et six évents de branches. Une ignition peut se propager dans un arbre. La propagation entre arbres à l'échelle d'une forêt reste à établir. | Allumer un feuillu hors chantier, franchir une limite de page, revenir après extinction et comparer chaleur, bois consommé, cendres et fumée. Regrouper les émissions lointaines en conservant l'énergie et l'opacité. |
| Bisons | 218 000 animaux répartis en 3 456 groupes. Le découpage, le cadencement et l'usure historique sont réutilisables. Couloirs, vitesse, foulée, contacts et silhouette appartiennent encore à Lamar. | Tester une autre morphologie en conservant l'identité des individus et les traces après un aller-retour. Examiner les six niveaux de détail choisis avant MG2. |
| Poissons | 25 pages de 28 candidats. Poses partagées, dérive, trajectoires périodiques et évitement du joueur. Aucun alignement, espacement ou regroupement par voisins. | Comparer les transitions de page et le coût de voisinages locaux. Une trajectoire corrélée ne démontre pas un banc émergent. |
| Baleine | La géométrie source compte 1 980 544 triangles. Le test d'opacité est conservateur par objet et l'enveloppe verticale tient compte des os. Un bout de queue visible peut maintenir le squelette actif. | Mesurer les sommets déformés, les mises à jour des structures de rayons, les ombres et les triangles réellement soumis pour la queue seule puis le corps entier. Le compte source n'est pas le coût de rendu. |
| Apparitions | La route de 4 827 km place 256 dépôts et 31 arrêts de neige sur son tracé. Le candidat sonde la rive avec la coque commune. Il manque une couverture globale des carrières. La grille mondiale grossière ne rencontre aucun code de carrière. | Indexer des sites géographiques stables. Pour la pépine, demander un dépôt exploitable et un accès sec. Pour la SPX, vérifier profondeur, étendue navigable et berge. Éviter les doublons à l'aller-retour et préserver tout engin utilisé. |
| Résidence et MT2 | Les animaux quittent le travail actif hors zone. Les géométries de référence, les poses précalculées et les coupes du trajet sont encore construites au démarrage. La préparation initiale des coupes reste à chronométrer. | Mesurer le coût de base et les pics CPU, GPU, VRAM, transferts, temps de simulation, ombres et cadence lors des visites et retours. Vérifier que l'état persiste quand le rendu dort. |

## Reproduire les contrôles

Avec l'atlas du dépôt décompressé, lancer depuis la racine en définissant `ATLAS`. Le contrôle des squelettes utilise des plages synthétiques. Les contrôles du survol, de l'eau et de la traversée emploient l'atlas décompressé.

```sh
python tools/g27/test.py
# Survol, arrivée et concordance entre le relief et les contacts
g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/test_planet_tour.cpp -o /tmp/test_planet_tour && /tmp/test_planet_tour "$ATLAS"
for t in handling_yard yard_trench tree_combustion smoke montreal_parking bridge_ends urban_pool urban_pavement urban_services lake_depth planet_sites aventure earth_flora earth_crust earth_material_cut kenogami_trip kenogami_works kenogami_river marine_planet marine_geometry earth_arrival sweni_site sweni_life lamar fauna_flight resident_rigs spx_berth
do
  g++ -std=c++20 -O2 -Isrc/app -Isrc/core "tools/test_$t.cpp" -o "/tmp/test_$t" && "/tmp/test_$t" "$ATLAS"
done
for t in montreal canada_water dock
do
  g++ -std=c++20 -O2 -Isrc/app -Isrc/core "tools/audit_$t.cpp" -o "/tmp/audit_$t" && "/tmp/audit_$t" "$ATLAS"
done
g++ -std=c++20 -O3 -Isrc/app -Isrc/core tools/audit_spx_strait.cpp -o /tmp/audit_strait && /tmp/audit_strait "$ATLAS"
g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/audit_planet.cpp -o /tmp/audit_planet && /tmp/audit_planet "$ATLAS"
```

Des contrôles de syntaxe C++ ciblés ont été effectués avec LLVM-MinGW et les en-têtes Windows. DXC a compilé les shaders de forêt, de déformation et de plongée sélectionnés. La compilation Windows complète, la visite libre et guidée en casque, le coût réel du Defender et la tenue de 72 Hz sur la RTX 5060 Ti restent à valider. Aucune redistribution aux équipes avant réception du créateur.
