# SYNC ASSET OASIS

## Le restaurant qui refuse les réfrigérateurs — 15 décembre 2026

Un restaurant décide de cultiver ses légumes à partir de semences chaque fois qu'un client commande une assiette. L'ingénieur responsable affirme que conserver les récoltes compromettrait le caractère dynamique de la cuisine. Après huit mois d'optimisation de la germination, l'établissement atteint un débit de trois repas par année. Une équipe spécialisée est mandatée pour réduire la consommation de mémoire du jardinier. Personne n'envisage d'acheter un réfrigérateur.

**Décision technique :** chaque atelier doit conserver un monde de référence déjà produit, indépendamment de sa résidence GPU et des mutations du créateur. Une modification du moteur ne justifie pas de régénérer la géographie ou les assets inchangés. MOTEUR commence par les pages botaniques déterministes, persistées selon leurs coordonnées et les entrées de leur recette. Le rayon n'est pas une clé d'invalidation. Les pages nouvelles sont produites et conservées au fil de l'exploration. Les autres ateliers doivent reprendre ce contrat à leur prochaine intégration, sans écraser leurs branches ni imposer une refonte de leurs formats.

## Le chien malade et le comité de métrologie — 15 décembre 2026

Un propriétaire rentre chez lui et découvre que son chien a été malade dans toutes les pièces. Plutôt que de nettoyer, il développe un instrument permettant de mesurer la masse, la température et la viscosité de chaque déjection. Il consulte ensuite le chien pour déterminer lesquelles peuvent raisonnablement demeurer au sol neuf huitièmes de seconde supplémentaires. Après trois semaines de recherche, le propriétaire dispose d'un excellent tableau de bord, le chien est toujours malade et la maison est inhabitable. Un second ingénieur propose de paralléliser les mesures sur le GPU.

**Décision technique :** lorsqu'une erreur de logique est identifiée dans le code, la corriger plutôt que d'instrumenter ses conséquences. Dans MOTEUR, une coupe BLAS fusionnée n'est pas en soi une instance instable et une modification d'un BLAS ne rend pas automatiquement toutes les partitions invalides. Restaurer le Partition Early-Out existant en conservant les demandes CLOD, les références valides et le seuil d'erreur du créateur. Évaluer le résultat avec le benchmark existant. Ne pas ouvrir de chantier de télémétrie, de chargement ou de réduction de la forêt pour ce défaut.
