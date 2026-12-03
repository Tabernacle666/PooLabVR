# OASIS · Bureau informatique 1994 premium

[Aperçu du plateau](Apercu.jpg) · [Détails avant, arrière et dessous](Detail.jpg) · [Master Blender](Bureau-1994-Premium.blend) · [Catalogue et résultats des contrôles](Catalogue.json) · [Provenance et cotes](provenance/References.md)

Le lot comporte onze géométries et dix-huit GLB. Trois CRT, trois claviers mécaniques, trois souris à boule et deux types de tapis. Les collections Blender portent le même nom que les GLB. Les variantes ABS et tapis ont des matériaux éditables.

| Famille | Géométries et variantes |
| --- | --- |
| CRT | 14 po Office Classic ivoire ou jauni, 15 po Office Standard crème ou beige, 17 po Office Executive ivoire |
| Claviers | 101 DIN 5 blanc cassé ou usé, 101 Mini-DIN 6 bicolore, 101 compact Mini-DIN 6 crème |
| Souris | Deux boutons ivoire et gris, deux boutons angulaire beige, trois boutons PS/2 gris perle |
| Tapis | Rectangle textile ou carré stratifié, chacun gris, bleu ou aux couleurs de l’entreprise fictive Sylve |

## Importer un appareil

Dans Blender, ajouter la collection voulue depuis le master. Déplacer sa racine pour conserver le plan de pose, les pivots et les câbles. Les variantes hors plateau sont masquées dans le master. Réactiver leurs objets dans l’Outliner et les rendre visibles au rendu selon le besoin. Hors Blender, charger le GLB individuel.

- **Axes.** Le plan de pose est à l’origine et une unité vaut un mètre. Face avant −Y et Z vers le haut dans Blender. Face avant +Z et Y vers le haut en glTF. Le départ du câble des souris correspond au bord opposé à la façade définie pour le bureau.
- **CRT.** Affecter la texture vidéo à `CRT_SCREEN`, qui est une surface bombée séparée du châssis. Ses UV sont dans le domaine 0–1 et le raster est 4:3. Les réglages `POWER`, `CONTRAST`, `BRIGHTNESS` et le voyant `POWER_LED` sont indépendants. `CRT_SWIVEL` et `CRT_TILT` exposent les axes du socle. Les valeurs en degrés, les séquences clavier et les repères détaillés sont dans le catalogue.
- **Claviers.** Chaque pivot `KEY_…` entraîne son capuchon et sa légende. L’interaction déplace ce pivot en −Z local. Le catalogue donne la touche, sa course, la boîte locale de saisie et le scancode Set 2 en hexadécimal. Le point de pose de chaque touche donne XYZ dans le repère Blender du clavier. Après import direct du GLB, laisser le nœud assurer la conversion de ses axes locaux.
- **Souris.** `MOUSE_GRIP` guide la prise en main, `CLICK_…` la charnière et `CLICK_POINT_…` le point où appliquer le clic. La bille et sa bague sont visibles sous la souris. Le DB9 des câbles série est un DE-9 femelle.
- **Tapis.** Remplacer l’image dans le matériau `MOUSEPAD_SURFACE` ou la retoucher à sa résolution native. Les UV du dessus sont plans. Tranche et semelle sont des objets avec leurs propres matériaux.
- **Câbles.** Sélectionner `CABLE_…` et éditer sa courbe Bézier. Garder chaque extrémité au centre de son manchon. Les fiches sont des pivots indépendants, et les prises CRT possèdent leurs repères. Les terminaisons libres sont posées à hauteur de tablette. Les GLB contiennent des câbles maillés statiques. Si le châssis est incliné ou tourné dans Blender, raccorder à nouveau les extrémités CRT au niveau des manchons.

## Reconstruction

Blender 4.3, Python et NumPy fournis avec Blender. Depuis ce dossier :

```sh
blender -b -t 8 --python-exit-code 1 --python Fabriquer.py
blender -b -t 8 --python-exit-code 1 --python Valider.py
```

La première commande reconstruit Blender, GLB, catalogue et deux images. `-- --sans-rendus` fabrique les fichiers 3D seuls. `-- --rendus-seuls` prend les photos depuis le master enregistré. `-- --out /chemin` permet de reconstruire ailleurs. La seconde commande réimporte et vérifie tous les GLB et complète la section `validation` de chaque modèle. Le catalogue distingue les triangles instanciés par les nœuds (`triangles_glb`) des triangles effectivement stockés une fois par maillage (`triangles_glb_stockés`). Le placement sur plateau et ses éclairages figurent dans le master.

Les notices et catalogues historiques vérifient la disponibilité d’époque. La provenance indique quelles cotes viennent de la documentation et quelles dimensions, courbures ou finitions sont estimées. Le grain de l’ABS et le nuançage procédural du master deviennent des valeurs PBR uniformes par matériau en GLB. Les finitions, les touches de remplacement, leurs légendes et les textures embarquées des tapis restent distinctes dans les GLB.

Les dix-huit GLB ont été réimportés dans Blender 4.3.2. Un damier asymétrique à quatre coins colorés, appliqué aux GLB 14, 15 et 17 po et rendu en 640 × 480, a confirmé l’orientation du raster. La course d’une touche et de sa légende a été vérifiée indépendamment de la touche voisine sur chaque clavier. Les contrôles mesurent les surfaces UV, l’écartement des touches, la pose au sol, 17 liaisons câblées, les pivots de clic et l’ouverture physique des évents latéraux des CRT. Les deux planches photographient le master enregistré et permettent d’inspecter les commandes avant, le profil, les prises arrière et les souris sous plusieurs vues. Le runtime DX12/OpenXR et l’usage à un doigt en casque restent à vérifier lors de l’intégration.
