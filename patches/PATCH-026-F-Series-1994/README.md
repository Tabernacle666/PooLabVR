# Ford à capot basculant · OASIS 1994

[Vidéo du basculement et des maillons](vues/Capot.mp4) · [Poste de conduite](vues/F190-Poste.jpg) · [Compteurs allumés](vues/F190-Compteurs@80.jpg) · [Éclaté de jumelées](vues/F190-Eclate.jpg) · [Billet 176](https://github.com/Tabernacle666/PooLabVR/issues/176)

![Châssis court](vues/F190-Avant.jpg)

## Essai dans la branche team/vehicules

Depuis la racine Windows, `beta_camion.bat F190 sun` sélectionne le châssis court pour la session et utilise le lanceur de compilation habituel. Autres choix possibles avec `beta_camion.bat F256 night` et `beta_camion.bat FT154 sun`. Le script limite la sélection au processus lancé. La session ordinaire garde le F-150. Une seule version lourde occupe son emplacement dans la session d'essai. La recherche de stationnement vérifie le dégagement sur la longueur du grand châssis.

La prise en main utilise les actions VR du véhicule. Serrer une poignée près du poste pour prendre place, puis les deux pour démarrer. Un appui prolongé sur B permet de sortir. Aucun HUD ajouté.

| Commande d’essai | Fonction |
|---|---|
| Stick gauche horizontal | Braquage avec différentiel d’angle entre les fusées |
| Stick gauche vertical, à l’arrêt | Choix R, N ou D avec retour au centre entre les crans |
| Stick droit vers l’avant ou l’arrière | Accélération ou freinage |
| Stick droit horizontal maintenu | Clignotant et témoin du côté choisi |
| X puis A | X commute phares, position, pavillon et cadrans. A commute les feux de route |
| B court à l’arrêt au neutre | Ouverture ou fermeture de l’avant complet |
| Gâchette gauche maintenue à l’arrêt au neutre | Commandes d’entretien ci-dessous |

En entretien, pousser le stick droit vers le côté de la porte voulue. Le stick gauche horizontal ouvre et referme la porte, le vertical descend ou remonte la vitre en entraînant la manivelle. Porte grande ouverte, pousser le stick droit vers l’avant pour dévisser les quatre fixations successives puis dégager l’ensemble. Le ramener vers l’arrière pour reposer et revisser. La progression est réversible. La porte déposée reste sur une trajectoire guidée. Le déplacement libre de pièces avec une main VR et les collisions de pièces déposées restent à intégrer.

## Gabarits

| Variante | Destination possible | Empattement | Dos cabine à l’essieu ou au bogie | Arrière du repère au bout du cadre | Longueur catalogue | Triangles avec répétitions | Triangles distincts |
|---|---|---:|---:|---:|---:|---:|---:|
| [F190](vues/F190-Profil.jpg) | 4×2 municipal | 190 po | 120 po | 75 po | 298 po | 15 927 812 | 1 048 764 |
| [F256](vues/F256-Profil.jpg) | 4×2 long pour autobus | 256 po | 186 po | 130 po | 419 po | 16 063 764 | 1 061 904 |
| [FT154](vues/FT154-Profil.jpg) | 6×4 court, boule 2 5/16 po | 154 po | 84 po | 55 po | 242 po | 25 076 872 | 1 058 188 |

Les longueurs sont les cotes nominales de la table Ford. La plaque, la boulonnerie et les feux peuvent dépasser les plans de référence. Les trois profils utilisent la même caméra orthographique. L’origine est au sol au centre de l’essieu avant. Le dos de cabine est à 1,778 m vers l’arrière. Le tandem est coté au repère de bogie avec un pont 650,24 mm devant et l’autre 680,72 mm derrière, selon le plan de 1996. Les 52,4 po entre ponts diffèrent du nominal de suspension de 52 po. Fixations du col de cygne et oreilles de sécurité sur traverse renforcée. Dégagement avec remorque à vérifier avec le futur col de cygne.

Les écussons démontables indiquent F-700 sur les deux simples et FT-900 sur le tandem. Le choix F-700 correspond à l’association FD-1060 et AT-545 du dossier de conception. Pour le tandem, la référence mécanique est FD-1460 et MT-643, documentée en 1996. L’enveloppe visible du six cylindres, les accessoires et le carter sont une reconstruction commune. La géométrie interne de ces deux groupes et leurs pièces spécifiques restent à détailler. La configuration exacte de sortie d’usine en 1994 pour les trois véhicules reste à confirmer.

| Contrôle | F190 | F256 | FT154 |
|---|---|---|---|
| Trois quarts arrière | [Court](vues/F190-Arriere.jpg) | [Long](vues/F256-Arriere.jpg) | [Tandem](vues/FT154-Arriere.jpg) |
| Train avant | [Court](vues/F190-TrainAvant.jpg) | [Long](vues/F256-TrainAvant.jpg) | [Tandem](vues/FT154-TrainAvant.jpg) |
| Ponts | [Court](vues/F190-Ponts.jpg) | [Long](vues/F256-Ponts.jpg) | [Tandem](vues/FT154-Ponts.jpg) |
| Dessous | [Court](vues/F190-Dessous.jpg) | [Long](vues/F256-Dessous.jpg) | [Tandem](vues/FT154-Dessous.jpg) |

[Châssis nu](vues/F190-Dessus.jpg) · [Boule et traverse](vues/FT154-Dessus.jpg) · [Balanciers en articulation](vues/FT154-Ponts@163.jpg) · [Portière ouverte](vues/F190-Porte@35.jpg) · [Dépose](vues/F190-Cabine@67.jpg) · [Éteint](vues/F190-Cabine.jpg) · [Allumé](vues/F190-Cabine@80.jpg)

## Train roulant

Les 4×2 utilisent six enveloppes de 257 × 1 019 mm, marquage G159 10R22.5 F, et des jantes 22,5 × 7,50 po. Le 6×4 utilise dix enveloppes de 274 × 1 054 mm, marquage G159A 11R22.5 H, et des jantes 22,5 × 8,25 po. La bande de roulement est répartie en 88 secteurs liés avec épaules, quatre rainures et lamelles. Les flancs et les lettres sont en relief. Le dessin suit la famille G159. La découpe fine et le pas des lamelles sont interprétés. L’enveloppe lourde est un choix OASIS.

Le montage à disque embouti centré sur goujons est le choix de reconstruction demandé. Les disques reprennent les dix perçages sur 285,75 mm, deux ouvertures, l’alésage de 221,49 mm et les déports de 163,58 ou 168,15 mm. Les valves des roues jumelées sont opposées. Le vide axial statique mesuré entre les sommets des deux ensembles en caoutchouc est de 67,36 mm sur les 4×2 et de 59,50 mm sur le tandem. La déformation de carcasse en charge reste à traiter.

[Face](vues/F190-Flanc.jpg) · [Profil](vues/F190-ProfilRoue.jpg) · [Dos](vues/F190-ArriereRoue.jpg) · [Sculpture](vues/F190-Pneu.jpg) · [Montage avant](vues/F190-AvantRoue.jpg) · [Jumelées assemblées](vues/F190-Jumelees.jpg) · [Coupe par caméra](vues/F190-Coupe.jpg)

## Cinématique et équipement

![Chaîne sous tension](vues/F190-Chaine@123.jpg)

Le nez, les ailes, la calandre et les optiques sont solidaires de `TILT_FRONT`. Les deux charnières sont au même axe transversal, 628 mm devant l’essieu et 783 mm au-dessus du sol. Le pare-chocs et le radiateur restent au cadre. L’angle choisi de 62° et la paire de chaînes sont des choix de conception. Chaque chaîne mesure 971,57 mm entre ancrages à pleine ouverture, sur 32 pas. À chaque angle, une chaînette discrète à longueur constante relie les deux ancrages. Ce calcul quasi statique exclut le ballant et l’impulsion au moment de la mise en tension.

Le balayage des sommets de l’avant mobile, par pas de 1° avec pneus droits au repos, donne au moins 28,748 mm au-dessus du volume du pare-chocs. La garde radiale calculée autour du pneu est de 67,157 mm sur les simples et 43,892 mm sur le tandem. Ce test local ne couvre ni le débattement maximal avec braquage ni toutes les interactions avec les organes du moteur.

Les fichiers `*-rig.json` répertorient les pivots, noms, indices de nœuds, axes des vis, pas et courses, prises, couleurs et gains d’émission. Les coordonnées de fabrication utilisent le millimètre, X droite, Y avant et Z haut. Le GLB utilise le mètre, X droite, Y haut et −Z avant. Chaque GLB est autonome.

- `DOOR_BASE_L/R` porte les charnières, les fixations et la porte. `DOOR_L/R` pivote de 67°. Les trois tours de manivelle correspondent à 558 mm de descente. Le déflecteur reste fixe.
- `BODY_L_*` et `BODY_R_*` donnent les stations de carrosserie au pas de 250 mm. `POWER_*`, `PTO`, `SIDE_*`, `ROOF_AUX_*`, `BUS_CORNER_*`, `BUS_CONSOLE` et `DOOR_IO_*` réservent les interfaces de service. `GOOSENECK_BALL_CENTER` n’existe que sur FT154.
- Les huit cabochons `AUX_LENS_00` à `07` sont déjà sous leurs caches. Dans `FSeriesSession::SetPanel`, les bits de `Panel.installed` retirent les caches correspondants et les bits de `Panel.lit` commandent les témoins. Les paramètres de pression, température, carburant et alertes sont disponibles au même endroit. Les quatre petits cadrans gardent des valeurs de référence en attendant les mesures moteur. Vitesse et régime suivent la commande d’essai.
- Le support échantillonne le terrain à chaque pneu, retient le point le plus haut de chaque jumelée, calcule l’assiette, le roulis relatif des essieux et l’angle des balanciers. Le banc cinématique permet de rouler en D et R. Les positions 3, 2 et 1 restent au cadran. Le calcul de charge des lames, la course exacte des articulations et flexibles, le groupe motopropulseur hydraulique, les collisions routières et le son diesel ne sont pas simulés.

## Reproduction et vérifications

Le paquet est réparti en dix volumes. [archive.json](archive.json) contient les empreintes SHA-256, dimensions et mesures. Les trois fichiers Blender ont été créés sous Blender 4.3.2 avec son API Python, sans scan ni import de maillage externe. Ils contiennent les collections, objets, maillages liés, pivots, matériaux et caméras. Dans la chronologie, les images 1, 35, 67, 80, 123, 163 et 170 montrent respectivement le repos, les vitres et portes ouvertes, la dépose, l’éclairage, l’accès moteur, le croisement de ponts et la course des aiguilles.

Depuis le répertoire du paquet, avec Python 3.12 ou plus récent et un compilateur C++17, les contrôles reproductibles sont les suivants.

```sh
python Reconstituer.py --destination livraison
python Verifier.py livraison
g++ -std=c++17 -O2 TestRig.cpp -o TestRig
./TestRig
```

Pour reconstruire depuis les sources ou refaire une vue, utiliser par exemple ces commandes avec Blender 4.3.2. Remplacer l’identifiant pour chaque variante.

```sh
blender -b --python-exit-code 1 -P atelier/build.py -- production F190
blender -b production/F190.blend --python-exit-code 1 -P atelier/view.py -- rendus 1300 22 Avant Ouvert@123 Chaine@123
```

Les neuf fichiers ont été reconstitués et les trois GLB réimportés dans Blender. Vérifications effectuées sur indices, normales, hiérarchies, liaisons matière, ordre des clés, nombre de triangles et continuité de chaque maillon aux clés exportées. Le test portable parcourt 1 001 ouvertures, les terrains plat, incliné et accidenté, la marche avant, le freinage, la marche arrière et la condition de dépose. Une exécution C++ avec interfaces de rendu simulées a aussi exercé les gestes et les noms des trois GLB.

### Limites de réception

Les surfaces extérieures sont construites à partir de sections et de profils. Les rayons, galbes, ajustements, détails du tableau et accessoires qui ne figurent pas sur les plans sont interprétés. Un contrôle dimensionnel sur cabine réelle reste nécessaire. La visserie est détaillée visuellement. Les huit vis de porte ont un mouvement hélicoïdal indépendant. Les autres écrous et boulons n’ont pas tous un comportement de démontage.

Chaque variante emploie 63 matériaux associés au catalogue OASIS. Les GLB portent les facteurs de couleur, métal, rugosité et transparence. Le grain généré dans Blender reste dans les fichiers source. Aucune carte photo, normale ou texture 4K externe n’est incorporée. La patine et la référence de sellerie photographique restent à réaliser. Les images du dossier vues proviennent des scènes Blender, avec du bruit de rendu visible.

La suite Windows, le démarrage DX12 et le test OpenXR au casque n’ont pas été exécutés. Le chargement actuel du moteur développe les primitives par occurrence. Les chiffres de maillages partagés dans le GLB ne préjugent donc ni du coût VRAM ni des 72 Hz. L’identification historique complète, la fidélité de chaque surface et la réception VR restent ouvertes.

## Sources des cotes et références du dossier

- [Ford Rapid-Spec 1994, p. 10](https://xr793.com/wp-content/uploads/2022/12/1994-Ford-Rapid-Spec-Trucks.pdf#page=10)
- [Ford F800 Data Book millésime 1994, mars 1993, p. 1](https://www.dtnaecomponents.com/Ford/DataBooks/1994Ford600Thru9000Series1991AeroMax8000MediumHeavyDutyDataBookPriceList/1994Ford600Thru9000Series1991AeroMax8000MediumHeavyDutyDataBookPriceListF800.pdf#page=1)
- [FT900 Data Book 1996, p. 1](https://www.dtnaecomponents.com/Ford/DataBooks/1996Ford700Thru9000SeriesMediumHeavyDutyTruckDataBookPriceList04_1995/1996Ford700Thru9000SeriesMediumHeavyDutyTruckDataBookPriceListFT900Tandem.pdf#page=1)
- [F700 1994 Data Book, p. 10–12](https://www.dtnaecomponents.com/Ford/DataBooks/1994Ford600Thru9000Series1991AeroMax8000MediumHeavyDutyDataBookPriceList/1994Ford600Thru9000Series1991AeroMax8000MediumHeavyDutyDataBookPriceListF700.pdf#page=11)
- [catalogue FT900 1996, p. 9](https://www.dtnaecomponents.com/Ford/DataBooks/1996Ford700Thru9000SeriesMediumHeavyDutyTruckDataBookPriceList04_1995/1996Ford700Thru9000SeriesMediumHeavyDutyTruckDataBookPriceListFT900Tandem.pdf#page=9)
- [Ford F800 1994 Data Book p. 3](https://www.dtnaecomponents.com/Ford/DataBooks/1994Ford600Thru9000Series1991AeroMax8000MediumHeavyDutyDataBookPriceList/1994Ford600Thru9000Series1991AeroMax8000MediumHeavyDutyDataBookPriceListF800.pdf#page=3)
- [Goodyear Engineering Data, tableau D-2, G159 et G159A](https://doczz.net/doc/1903351/goodyear-tire-demensions)
- [Goodyear Precure G159, page officielle avec image de sculpture](https://www.goodyeartrucktires.com/en_US/retreads/precure-g159/167304-25488302700000.html)
- [Accuride 27403, photo et dessin de section coté](https://www.accuridecorp.com/products/27403)
- [Accuride 28549, photo et dessin de section coté](https://www.accuridecorp.com/products/28549)
- [Accuride Safety Service Manual, section montage stud-piloted, PDF p. 41–42](https://www.accuridecorp.com/sites/default/files/resources/2024-10/W3.000%20Rev.%204%20Accuride%20Wheels%20Safety%20Service%20Manual.pdf#page=41)
- [Stengel Bros — Ford F600/700/800 et FT800/900 1983–98, section 10–12k, lames 4 po](https://www.stengelbros.com/suspension-and-steering-parts/suspension-parts/ford/)
- [Hendrickson RT/RTE 17730-070H p. 2, figure 2-1](https://www.hendrickson-intl.com/getattachment/87339477-21b8-44db-acd7-94997a2ebc25/17730-070h.pdf#page=2)
- [Meritor Maintenance Manual 5L, ponts tandem incluant RT-34-145](https://device.report/m/2175c899fb3bde3660bd4c539ba676308a886ac9bc7dbaf5eae857fc3b201b0e)
