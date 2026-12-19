# Bercomac sur FourTrax 1994 · mandat Blender

Branche `team/capacites` · véhicule de référence `a79871ed` · [accueil dans le jeu et banc d’essai](CAPACITES_BERCOMAC_INTEGRATION.md)

## Ce que le pilote doit reconnaître

Depuis la selle, la goulotte en tôle tournée à droite, le petit Honda à essence indépendant, les flancs du caisson, le treuil tendu. De face, deux vis de pas opposés ramènent la neige vers le réducteur central et la fenêtre ouverte sur la turbine. De profil, le chemin entre la turbine et la bouche doit être possible. Conserver la vue sur le bord d’attaque et le travail au sol autant que le permet l’encombrement réel. Vérifier ces trois angles en lumière du jour.

### Références et époque

- [Bercomac, 1993](https://bercomac.com/fr_CA/article/1993-historique) décrit la première souffleuse pour tracteur de jardin. [La page 1994](https://bercomac.com/fr_CA/article/1994-2) évoque ensuite plusieurs années de développement puis le VTT. Aucune des deux largeurs VTT n’est datée avec certitude de 1994.
- [Catalogue des manuels, 700226](https://bercomac.com/services-and-support/owner-manual?page=2&productNumber=) pour la Kimpex 44 po à deux phases. [Manuel Berco Versatile 48 po, 700480-1](https://salempwr.com/content/bercomacmanuals/700480-1-EN.pdf) pour les proportions, la photo de couverture, le caisson, les patins, la courroie protégée et les éclatés. Ces modèles servent de références visuelles. L’identité exacte des deux machines du joueur reste ouverte.
- [Versatile Plus actuelle](https://bercomac.com/fr_CA/products/nosku-0-souffleuse-48-versatile-moteur-vtt) pour la vis dentelée et l’éventail à quatre pales de 15 po (381 mm) sur la 48. Sa fixation commerciale diffère de celle demandée dans OASIS.
- [Manuel Honda © 1990](https://www.pressurewashersdirect.com/manuals/hondagx240_gx270_gx340_gx390manual_secured.pdf) pour le GX390 à arbre horizontal, lanceur, réservoir en tôle, culasse, filtre, échappement, régulateur et tringlerie. Le couple GX390 et fixation de la gratte est une adaptation OASIS. Éviter un millésime de fabrication inventé, un afficheur ou des commandes modernes.

Proposition de production pour un seul outil en jeu au départ, la 48 po. Décliner la 44 po depuis le même fichier maître, en raccourcissant le caisson et les vis de 50,8 mm de chaque côté. Garder au format réel les pièces communes, le moteur, le raccord et la goulotte. Relever les dimensions finales de la bouche, du rotor et de la lèvre pour le calcul de débit.

## Interface mesurée sur PATCH-026

Unité mètre. Blender X droite, Y avant, Z haut. glTF X droite, Y haut, −Z avant. OASIS X droite, Y haut, +Z avant. Toutes les cotes ci-dessous sont locales glTF en pose neutre. Le fichier du véhicule reste intact.

| Nœud | Parent | Position ou contrat |
|---|---|---|
| TRX_PLOW_MOUNT | TRX_CHASSIS | (0, 0.205, −0.300) |
| TRX_PLOW_LIFT | TRX_PLOW_MOUNT | identité, pivot X commun |
| TRX_PLOW_YAW | TRX_PLOW_LIFT | (0, 0.007, −0.982), pose de référence du raccord |
| BRC_ROOT | racine du GLB séparé | identité. Le jeu applique la translation du raccord sous LIFT, soit (0, 0.212, −1.282) depuis TRX_ROOT au neutre |
| BRC_INTAKE_L / R | BRC_ROOT | (∓0.6096, −0.212, −d) en 48 po ou (∓0.5588, −0.212, −d) en 44 po. Mesurer d sur la lèvre |
| BRC_AUGER_L / R | BRC_ROOT | X gauche négatif, droite positif. Même Y et Z, axe X, même vitesse signée sur l’arbre, pas des vis inversés |
| BRC_IMPELLER | BRC_ROOT | centre de la turbine derrière les vis, axe longitudinal. Vérifier le sens d’évacuation vers la volute |
| BRC_GX390 | BRC_ROOT | centre du moteur, origine audio et vibration. Articuler la tringlerie sous ce nœud |
| BRC_OUTLET | BRC_ROOT | centre de la section libre de sortie, goulotte fixe |
| BRC_OUTLET_AIM | BRC_OUTLET | décalage de 0.10 m dans la direction (0.5, 0.70710678, −0.5) |

Réutiliser triangle, œil de levage, crochet, câble et treuil. La branche de lame YAW n’entraîne jamais la souffleuse. Ne pas exporter de duplicata TRX. Les points d’attache apparaissent une seule fois dans le jeu. Enveloppes de la courroie et du bloc moteur compatibles avec le passage du câble.

## Recette de livraison

1. Livrer le fichier maître éditable et un GLB métrique séparé par largeur. Nommer les exports `berco48.glb` et `berco44.glb`. Pivots en TRS avec échelles unitaires et rotations neutres, maillages enfants. Les pales ne doivent pas être fusionnées au carter. Aucune animation de démonstration dans les GLB du jeu.
2. Vérifier les extrêmes mécaniques **−8°, 0° et +13°** de `BladeCommandRadians()`, le flottement sur les patins, les roues braquées, le capot, le pare-chocs, le guidon et le câble. La lèvre au neutre passe au sol. La butée de travail dépend du contact des patins. Signaler toute interférence avant modification du véhicule.
3. Remettre au programmeur la position des deux coins, le diamètre de la turbine, la section libre de sortie, les rapports observables de poulies et trois vues de contrôle. Indiquer explicitement les dimensions estimées. Faire tourner l’ensemble à la main pour vérifier le sens de convoyage et les dégagements sur un tour.
4. Exécuter le [contrôle des repères](../tools/berco_blender_check.py) sous Python 3.10 ou supérieur. Les collisions et la conformité des maillages restent à vérifier dans Blender.

```sh
python tools/berco_blender_check.py patches/PATCH-026-trx300fw-1994.zip berco48.glb --width 48
python tools/berco_blender_check.py patches/PATCH-026-trx300fw-1994.zip berco44.glb --width 44
```

## Démarrage dans Blender

Le [générateur](../tools/berco_blender_rig.py) écrit deux scènes et leurs GLB de contrôle dans un répertoire de travail. Chaque scène contient neuf repères, sans maillage. Les paramètres `--depth`, `--auger-height`, `--fan-height`, `--engine-height` et `--outlet-height` servent au calage. La profondeur de 0,65 m et la hauteur de sortie de 0,90 m par défaut sont provisoires. Travailler sur une copie avant de relancer le générateur. Retirer les indicateurs `markers_only` et `provisional_geometry` à la livraison finale.

```sh
blender -b --factory-startup --python-exit-code 1 -P tools/berco_blender_rig.py -- --out build/berco-rig
python tools/berco_blender_check.py patches/PATCH-026-trx300fw-1994.zip build/berco-rig/berco-48-markers.glb --width 48
python tools/berco_blender_check.py patches/PATCH-026-trx300fw-1994.zip build/berco-rig/berco-44-markers.glb --width 44
```
