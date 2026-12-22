# OASIS · État de la planète au 22 décembre 2026

**Intégration suspendue.** Ce commit de travail descend de `408821f`. Il n'est pas une version de jeu validée. La branche `main` est restée sur `e331e8a`. Les tests des branches donnent des références pour la suite. Ils ne prouvent ni la cohabitation des sept visites ni le maintien de 72 Hz.

## Ce qui a avancé

Les sept lieux retenus sont Lamar, Sweni, Mac-Mac, la baie des Fidji, le lac Kénogami, Montréal et la traversée du Canada. La sablière des Forges est le chantier distinct de Capacités à Trois-Rivières. La vie marine doit être accessible dans tous les milieux compatibles. Le terrain de démonstration des Fidji et ses panneaux restent exclus.

| Équipe et tête vérifiée | Évolution depuis le premier inventaire du 21 décembre au soir | État dans le candidat |
|---|---|---|
| Moteur `09a0056` | Poussée godet plein, attelage sur place, FourTrax de chantier, retrait des conifères | Repris avec l'hydraulique du candidat. Tests plage, rivière et poussée réussis. Seule équipe ayant avancé depuis `408821f`. |
| Faune `73b53f3`, `fd76474` | Espacement des bisons, usure cumulée du sol, rive de Sweni, dispersion des lionnes | Raccord partiel. Tests locaux des deux lieux réussis. Vol et poses à reprendre. |
| Marine `cd8b6af`, `9cea0d6` | Océan géographique, sommeil des squelettes, dégagement de la baleine | Déjà dans `408821f`. Géométrie et répartition vérifiées. Visite guidée des Fidji à raccorder. |
| Aventure `2310aa6`, `58b71fb` | Articulations du 90, ressorts, ponts, boue et optiques | Branche seule. Fermeture des articulations, conduite et radio testées séparément. Coût VR à mesurer. |
| Capacités `62542ac` | Propagation entre branches d'un feuillu, braises, extinction, cendres | Branche seule. La délocalisation `c0a7c65` part de `182a03b`, avant la combustion. Les deux versions passent leurs propres tests. |
| Urbanisme `5a1f2b4` | Aucun changement dans cet intervalle | Services et piscine validés séparément. Les rues, les bâtiments et le bassin complet restent à raccorder. |
| Véhicules `721cb8f` | Aucun changement dans cet intervalle | Essai de traversée réussi sur la branche. La route et ses véhicules restent à raccorder. FL Studio exclu. |

## Raccords qui bloquent les visites

1. **Survol de l'océan.** Sur la branche Faune, le trajet Sweni → Lamar couvre 15 934 km en six secondes, avec 0,485 m d'erreur maximale au centre. La trajectoire suit les triangles du terrain. Depuis l'intégration marine, ces triangles représentent le fond. Sur 408 positions intermédiaires, 126 sont marines, 103 immergées et la plus profonde descend à 5 348,740 m sous la surface. Le test d'origine échoue à 2,050 m pour une limite de 1 m. Conserver les 100 m de survol au-dessus de la surface visible, vérifier la caméra **et** le rendu des deux yeux, puis l'arrivée à pied. Conserver le seuil du test.
2. **Animation commune.** `SweniScene.h` publie ses poses dans son propre vecteur. `BetaVehicleManager.h` puis `MarineLife.h` installent un autre vecteur dans `scene.liveNodePoses`. La simulation peut donc avancer sans transmettre le mouvement des animaux au rendu. Publier dans un stockage commun avec des plages stables. Vérifier simultanément une articulation d'éléphant, un véhicule et un squelette marin, puis les transitions de sommeil.
3. **Eau à Sweni.** Au point central contrôlé, le plan d'eau recouvre le fond de 25 cm. L'atlas et la SPX lisent tous les deux 0 cm. `SweniPool.h` découpe l'eau sur le vrai terrain, mais le sol de la berge est aussi étiqueté sable de carrière. Partager le niveau et la profondeur sans perdre le fond terrestre ni provoquer une apparition de pépine sur la rive.
4. **Boucle de voyage.** Il existe une liaison Sweni → Lamar. Elle préconstruit 408 coupes de terrain. Ne pas multiplier ces coupes par toutes les paires de lieux. Séparer le choix de destination, le déplacement, la préparation de l'arrivée et la reprise des commandes. Préserver l'heure, le temps, les interactions et le point d'approche de chaque visite. Garder la plage ouest à pied au lancement et tester le retour libre dans chaque sens.

## Raccords visuels et géographiques

- Le mode de départ de Kénogami rejetait les candidats d'herbe et d'arbres hors de son triangle de relevé. Les contrôles locaux sont maintenant limités à la couverture régionale. Les couleurs des cultures relevées gardent leurs identifiants. Les prairies naturelles emploient une plage distincte dans le même attribut de plante. La densité et la hauteur dépendent du biome, du climat et d'un champ spatial stable. Aucune parcelle agricole n'est déduite de la seule couleur.
- Le catalogue continental ne contient plus que quatre recettes de feuillus. Les anciens modes chargent également des feuillus. Les indices de Sweni et des shaders ont été réaccordés. La taïga peut encore paraître trop vide. Conserver l'absence des conifères et mesurer la couverture du sous-bois.
- L'atlas compilé attribue la neige à tout terrain au-dessus de 4 500 m. L'estimation de roche et d'éboulis réutilise le relief sur neuf cellules, le climat et la profondeur au roc. Elle exclut les régions polaires et le climat de calotte. Le relief, les couleurs et les densités restent des estimations à l'échelle de l'atlas. Elles ne constituent pas une reconstitution photographique de 1994.
- À Lamar et Sweni, comparer les contours des prairies aménagées à ceux du biome environnant en passant du sol à l'orbite. À Montréal, rapprocher le masque des chaussées, la route canadienne, les réseaux urbains et les sols déformables. À Mac-Mac, vérifier la transition de la gorge et des pistes avec l'altitude régionale. À Trois-Rivières, le test du chantier relève encore 5 548 triangles de pancartes. Vérifier leur pertinence pour le monde commercial.

### Mesures de couverture

| Échantillon | Résultat sur le candidat | Ce que la mesure indique |
|---|---|---|
| Grille mondiale de 64 440 points | 11 783 candidats d'herbe naturelle, dont 1 778 en savane et 104 en prairie inondable | Éligibilité au semis, sans compter les brins effectivement rendus. |
| Mongolie orientale, 45–48° N et 108–116° E | 68 291 des 68 367 cellules de steppe dépassent 65 % de probabilité de présence pour une valeur médiane du champ spatial. 17 982 cellules désertiques restent sans herbe. | Échantillon de cellules, pas une surface mesurée par satellite. |
| Andes, 7–23° S et 78–65° O | Dans 32 026 cellules de neige initiales, 31 168 conservent la glace, 435 exposent de la roche et 423 des éboulis. | Estimation de substrat. La vérification visuelle en casque reste à faire. |
| Eaux intérieures hors axes fluviaux et couverture locale | 0 des 158 points échantillonnés atteignent les 65 cm demandés par Véhicules. | Le film de contact de 14 cm ne décrit pas la profondeur réelle des lacs. La grille ne recense pas les petits plans d'eau. |

Pour situer les hypothèses, voir le [zonage écologique de la FAO](https://www.fao.org/4/ad652e/ad652e20.htm), le [plan de gestion de l'eau de Mongolie](https://faolex.fao.org/docs/pdf/mon169789.pdf#page=27) et les [classes de couverture de MapBiomas Pérou](https://peru.mapbiomas.org/wp-content/uploads/sites/14/2026/02/1-ATBD-General-MapBiomas-Peru-Coleccion-3.0-EN.pdf#page=32). Les seuils du jeu sont des paramètres de simulation. Les sources du relief et du climat sont répertoriées dans [la notice de l'atlas](assets/earth/README.md).

## Raccords de comportement et de performance

| Phénomène | Limite observée | Vérification à exiger |
|---|---|---|
| Feu et fumée | Les foyers et les arbres partagent déjà `Smoke::advance`. Le chantier impose deux arbres, deux foyers et six évents de branches. Une ignition peut se propager dans un arbre. La propagation entre arbres à l'échelle d'une forêt reste à établir. | Allumer un feuillu hors chantier, franchir une limite de page, revenir après extinction et comparer chaleur, bois consommé, cendres et fumée. Regrouper les émissions lointaines en conservant l'énergie et l'opacité. |
| Bisons | 218 000 animaux répartis en 3 456 groupes. Le découpage, le cadencement et l'usure historique sont réutilisables. Couloirs, vitesse, foulée, contacts et silhouette appartiennent encore à Lamar. | Tester une autre morphologie en conservant l'identité des individus et les traces après un aller-retour. Examiner les six niveaux de détail choisis avant MG2. |
| Poissons | 25 pages de 28 candidats. Poses partagées, dérive, trajectoires périodiques et évitement du joueur. Aucun alignement, espacement ou regroupement par voisins. | Comparer les transitions de page et le coût de voisinages locaux. Une trajectoire corrélée ne démontre pas un banc émergent. |
| Baleine | La géométrie source compte 1 980 544 triangles. Le test d'opacité est conservateur par objet et l'enveloppe verticale tient compte des os. Un bout de queue visible peut maintenir le squelette actif. | Mesurer les sommets déformés, les mises à jour des structures de rayons, les ombres et les triangles réellement soumis pour la queue seule puis le corps entier. Le compte source n'est pas le coût de rendu. |
| Apparitions | La route de 4 827 km place 261 dépôts et 32 arrêts de neige sur son tracé. Le sélecteur de SPX vérifie la coque, mais `CanadaDrive.h` attribue habituellement 12 m à toute eau. | Indexer des sites géographiques stables. Pour la pépine, demander un dépôt exploitable et un accès sec. Pour la SPX, vérifier profondeur, étendue navigable et berge. Éviter les doublons à l'aller-retour et préserver tout engin utilisé. |
| Résidence et MT2 | Les animaux quittent le travail actif hors zone. Les géométries de référence, les poses précalculées et les coupes du trajet sont encore construites au démarrage. Les poids d'animation restent copiés en bloc. | Mesurer le coût de base et les pics CPU, GPU, VRAM, transferts, temps de simulation, ombres et cadence lors des visites et retours. Vérifier que l'état persiste quand le rendu dort. |

## Reproduire les contrôles

Avec l'atlas du dépôt décompressé, lancer depuis la racine en définissant `ATLAS`. Les deux commandes finales reproduisent les échecs de survol dans ce candidat.

```sh
for t in earth_flora earth_crust earth_material_cut kenogami_trip kenogami_works kenogami_river marine_planet marine_geometry earth_arrival sweni_site sweni_life lamar fauna_flight
do
  g++ -std=c++20 -O2 -Isrc/app -Isrc/core "tools/test_$t.cpp" -o "/tmp/test_$t" && "/tmp/test_$t" "$ATLAS"
done
g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/audit_planet.cpp -o /tmp/audit_planet && /tmp/audit_planet "$ATLAS"
```

Des contrôles de syntaxe C++ ciblés ont été effectués avec LLVM-MinGW et les en-têtes Windows. DXC a compilé les shaders de forêt, de déformation et de plongée sélectionnés. La compilation Windows complète, la visite libre et guidée en casque, le coût réel du Defender et la tenue de 72 Hz sur la RTX 5060 Ti restent à valider. Aucune redistribution aux équipes avant réception du créateur.
