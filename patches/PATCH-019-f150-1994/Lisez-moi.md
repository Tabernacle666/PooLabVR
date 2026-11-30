# PATCH-019 · Ford F-150 XL 1994

## Ouvrir le châssis

Depuis la racine du dépôt sous Windows, exécuter `py patches/PATCH-019-f150-1994/Reconstituer.py` avec Python 3.12 ou ultérieur. `F150-1994/` reçoit le Blender éditable, le GLB, le rig et les sources. Les deux modèles ont les pneus déjà montés.

[Aperçu](Apercu.jpg) · [Vues cotées et roue braquée](Cotes.jpg) · [Mécanique et attelage](Details.jpg)

Châssis nu de F-150 4×2 à cabine simple et caisse Styleside courte, avec le 4,9 L EFI, la manuelle Mazda M5OD-R2 et le pont arrière ouvert Ford 8,8 po. La potence boulonnée tient le volant et le pédalier à leur emplacement pour la démonstration. Les repères `F150_BODY_MOUNT_*` jalonnent les futurs points d’appui de la caisse.

Le châssis et les organes sont construits avec des profils cotés, des révolutions, des perçages et des congés. Les quatre Michelin 255/65R16 viennent du `PATCH-004`. Ils partagent leurs maillages. La jante acier 16 × 8 est construite à partir de sa section et du profil du talon du pneu existant. La mécanique des roues garde ses pièces distinctes par côté.

## Dimensions et références

| Organe | Cote retenue | Origine |
|---|---:|---|
| Empattement | 116,8 po · 2 966,72 mm | Ford B35, L101 |
| Porte-à-faux avant et arrière | 33,5 et 46,8 po | Ford B35, L104 et L105 |
| Axe arrière à l’extrémité des longerons | 40,5 po | Ford B35, L705 |
| Largeur hors longerons à l’arrière | 37,5 po · 952,50 mm | Ford B35, W704 |
| Canal arrière, aile et hauteur nominales | 2,8 et 5,7 po | Ford B35, W703 et H507 |
| Alésage et course moteur | 4,00 × 3,98 po | Documentation Ford 4,9 L |
| Disque avant ventilé | Ø 297,5 mm | Ensemble disque-moyeu pour F-150 RWD |
| Réservoir latéral gauche | 42,375 × 14,375 × 11 po | Enveloppe d’un réservoir latéral 16 gal du catalogue |
| Entraxe et alésage de roue | 5 × 139,7 mm et Ø 87,1 mm | Montage F-150 et jante acier adaptée au Michelin |
| Boule sur pare-chocs | Ø 2 po · 50,8 mm | Tête d’attelage de la remorque du PATCH-015 |

[Plan coté Ford B34–B35](https://www.supermotors.net/registry/media/1163830) · [Brochure Ford 1994](https://xr793.com/wp-content/uploads/2022/12/1994-Ford-Pickups-Chassis.pdf) · [Manuel du 4,9 L](https://charm.li/Ford/1994/F%20150%202WD%20Pickup%20L6-300%204.9L/Repair%20and%20Diagnosis/Engine%2C%20Cooling%20and%20Exhaust/Engine/Specifications/General%20Engine%20Specifications/) · [Vue éclatée M5OD](https://binkley.supermotors.net/registry/media/836499)

[Disques et moyeux RWD](https://www.partsgeek.com/catalog/1994/ford/f150/brake/brake_rotor_and_hub_assembly.html) · [Réservoir F14C](https://www.partsgeek.com/xhx84h7-ford-f150-fuel-tank.html) · [Roulements](https://www.thewrenchmonkey.ca/auto-parts/ford/f-150/1994/wheel-bearing) · [Pare-chocs F2TZ-17906-A](https://www.fordpartsdeal.com/parts-list/1994-ford-f-150/body-hardware/bumper-components-rear)

Les profils intérieurs de fonderie, les dentures de la boîte et certains supports sont des reconstructions d’après les vues éclatées et les enveloppes disponibles. La voie, les réglages de débattement, la jante 16 po et les dégagements autour de ce pneu sont des choix pour OASIS. Les stations de caisse suivent l’implantation du F-150 court.

## Montage de la remorque

La boule traverse la marche du pare-chocs chromé. La rondelle, l’écrou, les points de chaîne et la prise quatre broches ont leur géométrie. Aligner `TRAILER_COUPLER_BALL_SOCKET` du `PATCH-015` sur `HITCH_BALL_CENTER`. Sur un sol horizontal, le modèle de remorque est à **3,13°** autour de son essieu pour conserver la hauteur de ses roues et fermer la tête sur la boule. Le centre de boule au repos est à `(0, 0.52509, 4.03344)` dans le GLB. La remorque est un asset séparé.

## Rig et état de conduite

Dans Blender, lancer la timeline **1–241 à 60 Hz**. Les repères autour des images 51 et 151 montrent les changements de braquage. Les collections, les noms et les pivots permettent d’isoler les pièces sous leurs carters. Le GLB contient le même clip de démonstration et la table `f150-1994-rig.json` indexe ses nœuds.

| Commande reçue par le rig | Effet sur la géométrie |
|---|---|
| Volant, angle signé | Volant, Pitman, barre de direction, biellettes et les deux fusées, avec angles intérieur et extérieur distincts |
| Accélérateur 0…1 | Pédale et deux papillons EFI |
| Embrayage 0…1 | Pédale et butée de débrayage de la M5OD |
| Frein 0…1 | Pédale, tige de servofrein, pistons et étriers flottants avant, mâchoires arrière |
| Rapport `R`, `N`, `1`…`5` | Levier dans sa grille |
| Débattement des quatre roues, en mètres | Twin I-Beam et bras tirés à l’avant, essieu rigide à l’arrière, hélicoïdes, lames et amortisseurs |
| Régimes signés | Vilebrequin, bielles et pistons, arbres de boîte, cardan, pignon et porte-satellites, quatre roues et roulements |

Les bagues fixes des moyeux sont sur les fusées, les cuvettes sont solidaires des disques et les cages ainsi que les 60 rouleaux coniques avant ont leurs pivots. Au freinage complet, le déplacement visuel inboard est de 1,15 mm, celui de l’étrier flottant est de 0,45 mm. Le réservoir, sa goulotte, son bouchon et sa sangle sont des pièces distinctes.

### Appel depuis OASIS

Inclure `F15094Rig.hpp` en C++17 ou ultérieur et compiler les sources en UTF-8. Instancier `OASIS::F15094::Rig` par véhicule. Ton code reste propriétaire du couple, du contact au sol, des démultiplications, du différentiel et du régime de chaque organe. Le rig lit leurs RPM signés à chaque tick et intègre leur rotation. La cage d’un roulement et le porte-satellites suivent visuellement les vitesses reçues. Les termes de suspension et de braquage sont cinématiques.

```cpp
OASIS::F15094::Speeds rpm{};
rpm.crankRpm = engine.crankRpm;
rpm.gearboxInputRpm = transmission.inputRpm;
rpm.gearboxOutputRpm = transmission.outputRpm;
rpm.propShaftRpm = driveline.propShaftRpm;
rpm.wheelRpm = {frontLeftRpm, frontRightRpm, rearLeftRpm, rearRightRpm};
rig.update(sink, controls, rpm, deltaSeconds);
```

Le `Sink` applique les deltas aux poses de repos. Les axes glTF du rig sont +X à droite, +Y en haut et −Z vers l’avant. `aim` prend ses deux points dans le repère châssis, aligne le +Y local et convertit la pose vers le parent du nœud. La matrice de placement du véhicule se pose sur le nœud racine. Le GLB garde une piste de racine fixe pour que `LoadSceneGLTF` conserve les descendants dans leur repère local. Brancher les commandes de jeu sur le `Sink` en désactivant la lecture du clip de démonstration. `demo.cpp` montre le flux de poses à partir de la même interface. Le connecteur vers la simulation du jeu reste à brancher côté moteur.

## Fichiers

- `f150-1994-chassis.blend` contient le châssis éditable et ses pneus, la timeline et le studio.
- `f150-1994-chassis.glb` contient l’assemblage animé en mètres, avec les pneus et les matériaux PBR.
- `f150-1994-rig.json` donne les index du GLB, le comptage et les repères d’intégration.
- `cad/` contient les profils numériques et la génération Blender 4.3. `Exporter.py` refait le GLB à partir du `.blend`. Le pneu source est `pneu_255-65R16.glb` dans l’archive `PATCH-004`.
