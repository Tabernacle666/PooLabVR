# PATCH-022 · Bureau informatique 1994

[Aperçu](Apercu.jpg) · [Détail de la connectique](Detail.jpg) · [Blender](Bureau-informatique-1994.blend) · [Catalogue GLB](Catalogue.json)

| Famille | Modèles |
| --- | --- |
| CRT 4:3 | Vista 14 po ivoire ou jauni, Vista 15 po crème ou beige, Vista 17 po ivoire |
| Claviers | 101 touches DIN blanc cassé ou usé, compact PS/2 sans pavé numérique |
| Souris à bille | Microsoft blanche et grise à deux boutons, souris série angulaire à deux boutons, PS/2 compacte à trois boutons |

Les 14, 15 et 17 po désignent le tube. Les diagonales visibles modélisées sont respectivement de 13, 14 et 16 po. Vista est une marque fictive du jeu. La souris Microsoft est une interprétation de modèle d’époque.

## Monter un bureau

- Prendre un GLB par appareil dans `GLB/`. Chaque appareil a sa racine au plan de pose, à l’échelle 1 unité = 1 m. Dans Blender, la façade regarde vers −Y et le haut vers +Z. Après conversion en glTF, la façade regarde vers +Z et le haut vers +Y.
- Affecter la sortie VGA au matériau `CRT_SCREEN`. La dalle est une surface bombée indépendante, avec des UV 0–1 et les inscriptions hors écran. Les commandes `POWER`, `POWER_LED`, `CONTRAST` et `BRIGHTNESS` ont chacune un nœud distinct et une propriété glTF `extras.commande`.
- Tirer les variantes de CRT, de clavier et de souris indépendamment et garder le résultat par bureau. Pour commencer, 45 % de 14 po, 45 % de 15 po et 10 % de 17 po donnent un parc mélangé. Ce sont des poids artistiques modifiables. Les matériaux ABS restent recolorables et certaines variantes portent des marques de frottement ou des touches dépareillées.
- Dans le .blend, activer au besoin la collection du modèle dans l’Outliner. Les câbles sont des courbes Bézier éditables, avec fiches séparées. Dans les GLB, ce sont des maillages statiques. Déplacer les fils et leurs fiches dans Blender avant export pour les faire passer derrière le bureau ou rejoindre un boîtier. La fiche VGA bleue est laissée visible à côté du port dans le pack.

## Reconstruire

```sh
blender -b -t 8 --python-exit-code 1 --python Fabriquer.py
```

Ajouter `-- --sans-rendus` pour produire uniquement le .blend, les 11 fichiers GLB et le catalogue. Les deux vues sont rendues à partir du même fichier de génération. L’intégration des assets dans les bureaux et le branchement de la texture VGA se font dans le moteur.
