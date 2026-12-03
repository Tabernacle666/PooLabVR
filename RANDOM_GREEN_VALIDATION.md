# BETA — RANDOM GREEN

## Recherche préalable
- [Leaf and Crown Optical Properties of Five Early-, Mid- and Late-Successional Temperate Tree Species and Their Relation to Sapling Light Demand](https://www.mdpi.com/1999-4907/10/10/925) : concentrations de chlorophylle, épaisseur, différences entre espèces et feuillage de soleil/ombre.
- [Developmental changes in the reflectance spectra of temperate deciduous tree leaves](https://doi.org/10.1111/nph.16909) : variation de couleur et de réflectance selon développement et position dans la couronne.
- [Quantifying Leaf Phenology of Individual Trees and Species in a Tropical Forest Using UAV Images](https://www.mdpi.com/2072-4292/11/13/1534) : variabilité de couleur intra- et interspécifique observée depuis les airs.

Les coefficients RGB sont des choix artistiques, pas des mesures spectrales converties en RGB. Palette botanique source préservée.

## Contrat
FLORE / FORET / RANDOM GREEN, 0–100 %, usine 45 %, sauvegarde par clé forest_random_green. 0 % = référence inchangée. Chaque arbre possède une moyenne de luminosité, une tendance chaud/froid et une amplitude intra-couronne indépendantes. Graine par origine de plantation (pas ID transitoire, page ou mesh), phases propres à chaque couronne. Variations interpolées dans l'espace du végétal, non liées au temps ou à la caméra. Ni changement de densité, ni matériau dupliqué, ni mutation MG2 ou CANOPY, ni nouvelle passe. Même fonction sur géométrie raster et réflexion, interpolée par triangle; les approximations géométriques lointaines peuvent changer l'échantillonnage local. Le bois, la faune et les routes de végétation basse marquées LOD_VEGETATION sont exclus.

## Validation
Comparer 0 / 45 / 100 % au sol puis en survol, en BETA SUN et NIGHT, transitions CANOPY et résidence, redémarrage, vérification des troncs et de la végétation basse. Observer absence de motif périodique, conservation des espèces et stabilité des teintes. Vérifier le budget GPU (interpolant et ALU supplémentaires), compilation DXIL/MSVC et Quest. Non exécutés ici.
