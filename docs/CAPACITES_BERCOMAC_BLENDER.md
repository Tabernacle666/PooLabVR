# Berco 48 po et Honda GX390 · modèle Blender

![Placement à Montréal, rendu Blender des GLB du jeu](Berco48-FourTrax.jpg)

La souffleuse est stationnée entre la gratte et le FourTrax. Le rendu présente les trois modèles à leurs positions relatives sur un sol de studio. Le point d’attache de la souffleuse se trouve à 1,50 m à gauche du VTT et 0,74 m devant son origine. La lèvre tombe ainsi à 1,568 m devant l’origine, comme la lame. Les patins et roulettes touchent le sol au neutre. La machine garde sa position quand le VTT ou la gratte se déplace.

| Vue de travail | Côté pilote |
|---|---|
| ![Tarière et turbine](Berco48-Avant.jpg) | ![Moteur auxiliaire](Berco48-GX390.jpg) |

## Fichiers

[BERCO-48-GX390.zip](../patches/BERCO-48-GX390.zip) contient le maître éditable `berco48.blend` et le modèle `berco48.glb` utilisé par le jeu. Le lanceur extrait uniquement le GLB, sans Blender. Le modèle est autonome, sans texture externe. Il compte 49 448 triangles. Les commandes de reconstruction à la racine du dépôt sont les suivantes.

```sh
blender -b --factory-startup --python-exit-code 1 -P tools/berco_blender_rig.py -- build/berco
python tools/berco_blender_check.py patches/PATCH-026-trx300fw-1994.zip build/berco/BERCO-48-GX390.zip
```

Le [générateur](../tools/berco_blender_rig.py) et le [moteur](../tools/berco_engine.py) utilisent Blender 4.3.2. Réexporter le maître après une retouche manuelle et remplacer l’archive en gardant les deux noms internes. Une reconstruction depuis le script recrée le dessin procédural.

## Interface pour la prochaine étape

Toutes les distances sont en mètres. Blender X droite, Y avant, Z haut. glTF X droite, Y haut, −Z avant. OASIS X droite, Y haut, +Z avant. Les nœuds de commande ont des rotations locales neutres. Les axes ci-dessous sont exprimés en glTF.

| Pièce | Repère |
|---|---|
| Fixation | BRC_ROOT est une racine indépendante à l’identité. En futur montage sous TRX_PLOW_LIFT, employer la translation neutre de TRX_PLOW_YAW (0, 0.007, −0.982). Conserver le même triangle, l’œil, le crochet et le treuil. |
| Lèvre | BRC_INTAKE_L et R à (±0.6096, −0.212, −0.828). Coupe de 1,2192 m, largeur totale sur patins de 1,34 m. |
| GX390 | BRC_GX390, avec BRC_CRANK sur −Z et BRC_THROTTLE sur Y. Course visuelle provisoire de 36°. |
| Transmission | BRC_DRIVER sur l’axe du vilebrequin, deux courroies BRC_BELTS tangentes aux deux gorges. Rayons de travail de 43 et 107,5 mm. BRC_PTO et BRC_IMPELLER sur le même axe −Z. |
| Turbine et tarière | Éventail de 381 mm à quatre pales. BRC_AUGER_L et R tournent sur le même axe X avec pas opposés. 1 tour de vis pour 5 tours de turbine, hypothèse à confirmer. À 2 200 tr/min au vilebrequin, la turbine serait à 880 et la vis à 176. |
| Chute | BRC_CHUTE_YAW autour de Y. BRC_DEFLECTOR autour de (0.7071, 0, 0.7071) dans son parent. BRC_OUTLET et son enfant BRC_OUTLET_AIM suivent les deux pivots. Pose initiale à 45° droite et 45° haut. |

La [suite en jeu](CAPACITES_BERCOMAC_INTEGRATION.md) couvrira l’accrochage, la charge, le stick gauche, l’animation et la projection. À cette étape, le modèle est exposé au repos. Les vis et la turbine ont été vérifiées contre le caisson à 36 angles chacune. La compatibilité au relevage avec le treuil sous tension reste à tester en configuration attelée.

## Références

La [Berco Versatile 700480-1](https://salempwr.com/content/bercomacmanuals/700480-1-EN.pdf) guide la silhouette et la mécanique à deux phases. La [Versatile Plus](https://bercomac.com/fr_CA/products/nosku-0-souffleuse-48-versatile-moteur-vtt) documente la vis dentelée et l’éventail de 15 po à quatre pales. Le [manuel Honda de 1990](https://www.pressurewashersdirect.com/manuals/hondagx240_gx270_gx340_gx390manual_secured.pdf) documente le GX390. L’[historique Bercomac](https://bercomac.com/fr_CA/article/1994-2) ne confirme pas le millésime de cet ensemble. Le montage, les poulies et les cotes hors largeur sont des choix de modélisation OASIS.
