# Marine · première validation dans OASIS

Base de travail `team/moteur` au commit `55f7b235`. Dans le lanceur d’intégration, choisir **team/marine** en VR solo puis Pull, Compiler et Jouer. La commande de cette branche est `run.bat`. Le départ de Kénogami reste disponible avec `run.bat chantier`.

## Parcours en SPX

Depuis la forêt des Fidji, marcher 24 m vers la mer. La SPX 1994 de Moteur attend à 4 m du bord, nez au large. Serrer un grip près de la selle jusqu’au bout du trajet. Lâcher les deux grips une fois assis. La direction, la gâchette droite des gaz et la commande de frein gauche restent celles de la SPX. **B court** bascule le mode lent.

Les pancartes sont lisibles à l’aller et au retour. Elles sont décalées sur le côté pour laisser la voie libre. À chaque arrêt, suivre le cordage à bagues lumineuses. La scène se trouve à quelques mètres vers l’axe de la baie.

| Pancarte | Distance du bord | Profondeur locale | À chercher |
| --- | ---: | ---: | --- |
| Récif | 10 m | 1,8 m | Corail, laminaire, crabe et coquillage sous le sable |
| 300 M | 150 m | 30 m | Chalutier, pieuvre, méduse, baleine, requin et thon |
| 10 900 M | 320 m | 70 m | Avion bleu et blanc, hélices et algues dans le fuselage |

Les trois sites occupent la même baie. Les deux grandes profondeurs désignent les expériences. Le relief est comprimé pour l’essai. Seules des cellules océaniques de l’atlas reçoivent un profil de fond. Le sable reste celui de `EarthMatter` et `SoilPatch`.

## Commandes de la visite

- **A** fait défiler main libre, lampe, Basalt, Scoria et sa variante neige. La lampe suit la main droite. Les armes restent inactives au guidon. **Y** garde la capture en jeu.
- **Sur la selle**, baisser une main libre et effleurer les vagues. Les doigts profitent d’une extension de portée graduelle sous la poitrine. Regarder le fond près du rivage.
- **B maintenu** pendant 1,4 s par défaut déclenche une sortie sur la droite en 0,72 s. La SPX attend sur place. Pour remonter, revenir à la surface à moins de 1,8 m de la selle, relâcher puis serrer un grip.
- **Dans l’eau**, avancer au stick gauche dans la direction du regard. Le gain monte progressivement jusqu’à ×10 en butée, soit 100 km/h. Le stick droit tourne et permet aussi de monter ou descendre sans incliner la tête. Aucun mouvement de nage ne propulse le joueur.
- **Grip** pour prendre un objet ou se tirer contre le corail ou une épave. Avec une main libre, maintenir la gâchette dans le sable à gauche de la conserve pour dégager la coquille. Agiter la main près des algues et des tentacules.
- **Réapparition** dans le menu ramène le joueur en forêt et la SPX à la plage.

## Portée du premier essai

La vue utilise la profondeur de scène et la position de chaque œil. Le cône de la lampe s’applique aux surfaces visibles dans la passe de présentation, sans ombres portées propres. Les anneaux des mains modifient les reflets et la réfraction en surface.

La géométrie est produite en mètres à l’ouverture de la session. Les modèles animés alimentent les maillages, os et poids natifs de `SceneAnimation` et `DeformMain`. La baleine dispose d’une peau détaillée et d’une version distante sur le même squelette. La sélection et la visibilité des polypes utilisent `Mg2Refine` avec la focale et le seuil du moteur. Les prises et le contact de la tête utilisent les triangles rigides du corail et des épaves.

Il s’agit d’un spécimen par type. Les trajectoires sont locales, avec réaction au joueur. Le son de la baleine est synthétisé. Le peuplement massif, les migrations et le raccord hydraulique généralisé restent à faire. Le contrôle sur casque doit encore confirmer la transition, la stabilité des mains, les mouvements et le coût GPU.

## Tests reproductibles hors casque

```sh
g++ -std=c++20 -O2 tests/Marine.cpp -o marine-terrain
./marine-terrain
g++ -std=c++20 -O2 tests/MarineGeometry.cpp -o marine-geometry
./marine-geometry
```

Avec les données planétaires, passer à `marine-terrain` le répertoire contenant `world.geo` et `crust.bin`. Le test simule la SPX sur une coupe du fond avec la dynamique native à 120 Hz. Il ajoute les 145 contacts du trajet, huit contrôles de recette de sable et la comparaison de 1 209 points terrestres avec Marine désactivée. Le deuxième test vérifie les indices, normales, poids, poses, ancrages et contacts des épaves. Ces tests ne lancent ni Windows, ni OpenXR, ni DX12.
