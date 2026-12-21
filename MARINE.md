# Marine · première validation dans OASIS

Base de travail `team/moteur` au commit `55f7b235`. Dans le lanceur d’intégration, choisir **team/marine** en VR solo puis Pull, Compiler et Jouer. La commande de cette branche est `run.bat`. Le départ de Kénogami reste disponible avec `run.bat chantier`.

## Parcours

1. Départ sur une côte boisée des Fidji. Marcher vers la mer sur environ 24 m. Vérifier les mains à l’arrêt, pendant la marche, puis à la limite de flottaison. Le sol existant mène à du sable planétaire de 30 cm.
2. Avancer jusqu’à flotter. Incliner la tête pour passer une vague à hauteur des yeux. Pousser l’eau vers le haut pour descendre, vers le bas pour remonter. Une main suffit. Le retour lent limite le freinage. Le stick gauche déplace, le droit oriente et change la profondeur. **X** dans l’eau active ou coupe le suivi du mouvement par le regard.
3. À la ligne d’eau, **A** permet de rejoindre directement le récif. En y allant à la nage, le récif est déjà l’étape active. Saisir le corail à droite avec le grip et tirer. Brasser les laminaires à gauche. Maintenir la gâchette sur le fond à gauche de la conserve pour déplacer le sable et découvrir le coquillage. Le grip permet de ramasser la coquille, la bouteille, la conserve ou le galet.
4. **A** rejoint le chalutier à environ 300 m. Examiner la pieuvre et la méduse. Lever les yeux pour la baleine, le requin et le thon. Les mouvements des mains agitent les tentacules et les poissons s’écartent. La source sonore suit la baleine.
5. **A** rejoint la fosse des Mariannes vers 10 900 m. Chercher les hélices, les cylindres des moteurs et les algues qui sortent du fuselage. S’agripper aux couples exposés. **B** revient d’une étape. La réapparition du menu revient en forêt.

## Ce que vérifie le premier essai

Le trajet des Fidji au chalutier est continu. La fosse est un deuxième site géographique. Les profondeurs et les épaves sont des compositions pour l’essai. Les cellules terrestres de l’atlas restent intactes. Seules des cellules océaniques reçoivent un profil de fond. Le sable est celui de `EarthMatter` et `SoilPatch`. La déformation des colonnes est publiée par le chemin habituel. La vue utilise la profondeur de scène et la position de chaque œil.

La géométrie est produite en mètres à l’ouverture de la session. Les modèles animés alimentent les maillages, os et poids natifs de `SceneAnimation` et `DeformMain`. La baleine dispose d’une peau détaillée et d’une version distante sur le même squelette. La sélection et la visibilité des polypes utilisent `Mg2Refine` avec la focale et le seuil du moteur. Les prises et le contact de la tête utilisent les triangles rigides du corail et des épaves.

Il s’agit d’un spécimen par type. Les trajectoires sont locales, avec réaction au joueur. Le son de la baleine est synthétisé. Ni le peuplement massif et les migrations, ni la navigation en véhicule ou le raccord hydraulique généralisé ne font partie de cet essai. Le contrôle sur casque doit encore confirmer la transition, la stabilité des mains, les mouvements et le coût GPU.

## Tests reproductibles hors casque

```sh
g++ -std=c++20 -O2 tests/Marine.cpp -o marine-terrain
./marine-terrain
g++ -std=c++20 -O2 tests/MarineGeometry.cpp -o marine-geometry
./marine-geometry
```

Avec les données planétaires, passer à `marine-terrain` le répertoire contenant `world.geo` et `crust.bin`. Le test ajoute les 145 contacts du trajet, huit contrôles de recette de sable et la comparaison de 1 209 points terrestres avec Marine désactivée. Le deuxième test vérifie les indices, normales, poids, poses, ancrages et contacts des épaves. Ces tests ne lancent ni Windows, ni OpenXR, ni DX12.
