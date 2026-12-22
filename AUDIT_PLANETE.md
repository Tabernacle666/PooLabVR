# OASIS · État de la planète au 22 décembre 2026

**Candidat commun du 22 décembre.** La plage ouest de Kénogami reste le départ à pied. Les vérifications ci-dessous portent sur le code et les données terrestres. La boucle des sept visites est en essai. Trois points de survol sortent de la tolérance. La cadence en casque reste à mesurer.

## Ce qui a avancé

Les sept lieux retenus sont Lamar, Sweni, Mac-Mac, la baie des Fidji, le lac Kénogami, Montréal et la traversée du Canada. La sablière des Forges est le chantier distinct de Capacités à Trois-Rivières. La vie marine doit être accessible dans tous les milieux compatibles. Le terrain de démonstration des Fidji et ses panneaux restent exclus.

| Équipe et tête vérifiée | Évolution depuis le premier inventaire du 21 décembre au soir | État dans le candidat |
|---|---|---|
| Moteur `09a0056` | Poussée godet plein, attelage sur place, FourTrax de chantier, retrait des conifères | Repris avec l'hydraulique du candidat. Tests plage, rivière et poussée réussis. Seule équipe ayant avancé depuis `408821f`. |
| Faune `73b53f3`, `fd76474` | Espacement des bisons, usure cumulée du sol, rive de Sweni, dispersion des lionnes | Deux lieux et survol raccordés. Tests de sol, de comportement, de trajectoire et de mise au repos réussis. Rendu à vérifier en casque. |
| Marine `cd8b6af`, `9cea0d6` | Océan géographique, sommeil des squelettes, dégagement de la baleine | Déjà dans `408821f`. Géométrie et répartition vérifiées. Arrivée sèche aux Fidji dans la boucle en essai. |
| Aventure `2310aa6` | Articulations du 90, ressorts, ponts, boue et optiques | Mac-Mac et radio intégrés dans `9365fb3`. Conduite, articulations et CB testées. Temps en casque à mesurer. |
| Capacités `62542ac` | Propagation entre branches d'un feuillu, braises, extinction, cendres | Le [chantier déplacé avec combustion](https://github.com/Tabernacle666/PooLabVR/commit/66c509e7692c33df8dabd6c8fbbc25b8e266c484) reprend les six fichiers de déplacement de `c0a7c65` sur `62542ac`. Les tests de combustion, de fumée et de chantier passent sur ce même arbre Git. Ce montage séparé conserve le vieux catalogue. Seuls les comportements compatibles pourront rejoindre la planète. |
| Urbanisme `5a1f2b4` | Piscine, bras et caméra indépendants | Bloc de Montréal relié à la route. Terrassement, piscine et mobilier vérifiés par calcul. Inspection des bâtiments, du réseau électrique et des commandes en casque à faire. |
| Véhicules `721cb8f` | Tracé canadien | Profil et chaussée raccordés. Essais de rive et de traversée maritime sur le fond commun. GT94, F190, Big Red, FourTrax et XL500R au stationnement de Montréal. Desserte des dépôts et arrêts de neige à raccorder. FL Studio exclu. |

## Raccords vérifiés sur le candidat commun

1. **Survol de l'océan.** Dans `6db58c9`, 103 positions sur 408 étaient immergées, jusqu'à 5 348,740 m sous l'eau. Le vol suit maintenant la même surface que le vol libre. Sur les 15 934 km en six secondes, 126 positions sont marines et aucune n'est immergée. Le test lance des rayons sur les triangles du terrain et vérifie la houle depuis le centre et deux origines espacées de 64 mm. Aucun rayon manqué. Écart maximal au centre de 0,485 m pour un seuil inchangé de 1 m. Cible de 100 m et arrivée à pied à Lamar conservées. Il s'agit d'un calcul géométrique, sans images du casque.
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
2. **Chantier des Forges.** Le montage séparé garde douze piles sur 10 000 m² et le test de gravier et de sable conserve le volume. La combustion reste liée aux deux arbres. Vérifier les coordonnées des foyers et leurs effets dans le même environnement graphique que le reste de la planète.
3. **Boucle en essai.** Départ à pied sur la plage ouest de Kénogami. B à proximité d’une étape reprend la commande de Faune. Le circuit passe par Sweni, Lamar, les Fidji, le boulevard de Montréal, Mac-Mac et le stationnement de la traversée canadienne, puis rejoint la plage. Le volant, la nage et l’embarquement restent hors de la commande de visite. Le parcours reprend les six secondes de Faune et laisse le joueur explorer entre les vols. Vérifier les commandes, la lumière, la météo et les retours en casque.
4. **Écart de survol.** Sur 2 856 positions, les sept arrivées sont sèches et le point de vue suit la référence physique à 100 m. Trois rayons centraux dépassent le mètre de tolérance entre la surface de contact et la coupe de rendu. Le test de Sweni vers Lamar passe toujours avec 0,485 m d’écart maximal. Le test étendu échoue sur ces trois points.

| Trajet | Échantillon | Latitude | Longitude | Distance à la coupe de rendu |
|---|---:|---:|---:|---:|
| Boulevard vers Mac-Mac | 403 | −24,524767 | 30,200107 | 102,215 m |
| Mac-Mac vers le stationnement | 6 | −24,524848 | 30,200526 | 102,396 m |
| Mac-Mac vers le stationnement | 77 | −14,618638 | 18,724525 | 101,497 m |

**Mémoire du trajet.** Le test CPU des sept arcs dénombre 3 216 235 triangles avant ajout des tabliers et découpe des emprises. Au format actuel du catalogue, cela représente environ 368 Mio de sommets et 589 Mio de données de squelette pour des surfaces rigides, hors indices. Ce calcul ne mesure pas la résidence GPU. Examiner la copie intégrale des poids dans GraphicsSetup et le partage des coupes avant la réception.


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
| Résidence et MT2 | Les animaux quittent le travail actif hors zone. Les géométries de référence, les poses précalculées et les coupes du trajet sont encore construites au démarrage. Les poids d'animation restent copiés en bloc. | Mesurer le coût de base et les pics CPU, GPU, VRAM, transferts, temps de simulation, ombres et cadence lors des visites et retours. Vérifier que l'état persiste quand le rendu dort. |

## Reproduire les contrôles

Avec l'atlas du dépôt décompressé, lancer depuis la racine en définissant `ATLAS`. Le contrôle des squelettes utilise des plages synthétiques. Les contrôles du survol, de l'eau et de la traversée emploient l'atlas décompressé.

```sh
python tools/g27/test.py
# Reproduction du blocage, code de sortie 1 pour trois écarts
g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/test_planet_tour.cpp -o /tmp/test_planet_tour && /tmp/test_planet_tour "$ATLAS"
for t in montreal_parking bridge_ends urban_pool urban_pavement urban_services lake_depth planet_sites aventure earth_flora earth_crust earth_material_cut kenogami_trip kenogami_works kenogami_river marine_planet marine_geometry earth_arrival sweni_site sweni_life lamar fauna_flight resident_rigs spx_berth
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
