# Marine · la baie des Fidji

Dans le lanceur d’intégration, choisir **team/marine** en VR solo puis Pull, Compiler et Jouer. La commande de cette branche est `run.bat`. Le départ de Kénogami reste disponible avec `run.bat chantier`.

## Parcours en SPX

Depuis la forêt des Fidji, marcher 24 m vers la mer. La SPX 1994 de Moteur attend à 4 m du bord, nez au large. Serrer un grip près de la selle jusqu’au bout du trajet. Lâcher les deux grips une fois assis. La direction, la gâchette droite des gaz et la commande de frein gauche restent celles de la SPX. **B court** bascule le mode lent.

Les pancartes sont lisibles à l’aller et au retour. Elles sont décalées sur le côté pour laisser la voie libre. À chaque arrêt, suivre le cordage à bagues lumineuses. La scène se trouve à quelques mètres vers l’axe de la baie.

| Pancarte | Distance du bord | Profondeur locale | À chercher |
| --- | ---: | ---: | --- |
| Récif | 10 m | 1,8 m | Corail, laminaire, crabe et coquillage sous le sable |
| 300 M | 150 m | 30 m | Chalutier, pieuvre, méduse, requins et thons |
| 10 900 M | 320 m | 70 m | Avion bleu et blanc, boue et neige marine |
| Baleine | 645 m | Bouée avec ligne de 21 m | Passage du cétacé à 20 m au large de la bouée |

Les quatre repères occupent la même baie. Les deux grandes profondeurs désignent les expériences. Le relief est comprimé pour l’essai. Seules des cellules océaniques de l’atlas reçoivent un profil de fond. Le sable reste celui de `EarthMatter` et `SoilPatch`.

## Observer la baleine

Continuer sur le même cap pendant 325 m après la pancarte de la fosse. La bouée BALEINE marque un poste d’observation fixe. Descendre au bout de sa ligne et regarder vers le large. La baleine de 60 m passe de gauche à droite à environ 21 m sous la surface, une fois toutes les 4 min 13 s. Son chant donne sa direction sous l’eau. Elle reste en mouvement pendant les passages à terre et ne se téléporte pas à l’arrivée du joueur.

## Plongée dans la fosse

Allumer la lampe avec **A** depuis la main libre avant de suivre le câble de la pancarte. À 52 m de profondeur locale, la lumière ambiante s’éteint complètement. La lampe éclaire les surfaces et la neige en suspension. Son faisceau décroît entre 12 et 18 m. La lentille et le faisceau doivent être visibles en eau libre. Un changement de suivi ou d’état de la lampe produit une ligne `marine_beam` dans le journal du moteur. Elle indique si la lampe est active, quelles poses sont suivies et la distance entre l’œil et la lentille. Balayer le fond avec la main libre pour soulever la vase.

Pour trouver le calmar, sortir du fuselage, repérer le nez vitré et continuer dans son axe vers la côte. Monter à environ 5 m au-dessus du fond et avancer lentement. Sa zone se trouve à environ 35 m du nez. Il s’approche de profil et suit le plongeur du regard. Le calmar mesure 14,09 m déployé. Le globe de 25 cm dépasse du repli de la paupière. À bord de l’avion, il reste hors du faisceau.

## Commandes de la visite

- **A** fait défiler main libre, lampe, Basalt, Scoria et sa variante neige. La lampe suit la main droite. Les armes restent inactives au guidon. **Y** garde la capture en jeu.
- **Sur la selle**, baisser une main libre et effleurer les vagues. Les doigts profitent d’une extension de portée graduelle sous la poitrine. Regarder le fond près du rivage.
- **B maintenu** pendant 1,4 s par défaut déclenche une sortie sur la droite en 0,72 s. La SPX attend sur place. Pour remonter, revenir à la surface à moins de 1,8 m de la selle, relâcher puis serrer un grip.
- **Dans l’eau**, avancer au stick gauche dans la direction du regard. Le gain monte progressivement jusqu’à ×10 en butée, soit 100 km/h. Le stick droit tourne et permet aussi de monter ou descendre sans incliner la tête. Aucun mouvement de nage ne propulse le joueur.
- **Grip** pour prendre un objet ou se tirer contre le corail ou une épave. Avec une main libre, maintenir la gâchette dans le sable à gauche de la conserve pour dégager la coquille. Agiter la main près des algues et des tentacules.
- **Réapparition** dans le menu ramène le joueur en forêt et la SPX à la plage.

## Peuplement et rendu

Les emplacements du récif, des laminaires, des bancs de poissons et des requins dépendent des coordonnées et de la profondeur du fond. La densité augmente entre le chalutier et la fosse. Le couvert végétal disparaît progressivement avant la boue. Une grille de sondage de 100 m sur l’atlas des Fidji donne environ 434 km² de fond propice au récif. Vingt-cinq pages de 14 m de côté suivent le joueur, soit 70 × 70 m chargés à la fois. Les épaves et les grands animaux gardent leur propre position.

Hors du parcours, la branche marine utilise le masque océanique et les relevés régionaux de profondeur de l’atlas. La profondeur est comprimée au-delà de 35 m et le relief local est procédural. En l’absence de relevé, la même fonction spatiale dessine des hauts-fonds et des bassins. Le peuplement utilise des rangées géographiques avec bouclage à 180°. La latitude, la profondeur et les variations locales répartissent récifs, laminaires, bancs et requins. Des crabes habitent le fond profond et des méduses occupent la colonne d’eau. Les couloirs des baleines ne sont admis qu’après sondage de la trajectoire et de ses marges.

À terre, le registre retire les habitants en une transition puis saute le parcours des pages, l’animation et les déformations. Les plages d’os inactives sont exclues des calculs de matrices et des copies vers le GPU. Les panneaux restent visibles dans la baie. Le contrôle d’entrée dans l’eau, le catalogue initial des modèles et les allocations de la scène restent présents. La simulation reprend à l’heure courante au bord de l’eau.

Les instances d’un même type partagent leurs surfaces et leur squelette. Le corail complet avec ses 860 polypes, les épaves et les surfaces rigides des animaux utilisent les pages MG2. Les parties qui se déforment utilisent les os du moteur. Les contacts restent calculés sur les branches et les épaves.

Le registre met en sommeil les objets entièrement masqués par l’eau. Leurs positions et leurs interactions persistent. La transmission vers le fond s’annule après 9,5 m d’eau depuis la surface. Sous l’eau, le contraste des fonds disparaît progressivement entre 23 et 34 m. Dans la fosse, la portée de la lampe détermine la visibilité. La baleine suit ses articulations pour évaluer si une partie du corps peut encore dépasser de l’eau.

La forêt marine charge uniquement les quatre recettes de feuillus. Les adresses réservées aux conifères restent vides afin que les identifiants des plantes basses et de l’herbe conservent leur sens. Aucun maillage, atlas, déplacement SPOM ou volume de collision de conifère n’est construit.

Le calcul de cadence dans `marine/Shelf.h` applique les critères MT2 aux mouvements et aux grains. Il prend en compte la focale, le seuil du moteur, le champ de vision, la vitesse apparente et le contact. Chaque instance peut demander la mise à jour de sa peau commune. Le mouvement reste calé sur le temps de la session, avec un minimum de 24 échantillons par seconde lorsque le débit le permet. Les sols gardent la cadence du moteur. Les remous, la neige, les nuages de vase et la lampe sont évalués dans les shaders à chaque image. La lampe ne projette pas d’ombre propre. Les pancartes sont exclues des ombres et des réflexions par lancer de rayons.

## Tests reproductibles hors casque

```sh
g++ -std=c++20 -O2 tests/Marine.cpp -o marine-terrain
./marine-terrain
g++ -std=c++20 -O2 tests/MarineGeometry.cpp -o marine-geometry
./marine-geometry
```

Avec les données planétaires, passer à `marine-terrain` le répertoire contenant `world.geo` et `crust.bin`. Le test simule la SPX sur une coupe du fond avec la dynamique native à 120 Hz. Il vérifie la continuité du rivage, huit recettes de sable, la boue, 1 209 points terrestres, les cadences de simulation et la répartition des espèces. Le deuxième test vérifie les indices, normales, poids, poses, ancrages, contacts des épaves, dimensions de la baleine et du calmar et la rotation des crochets. Ces tests ne lancent ni Windows, ni OpenXR, ni DX12.
