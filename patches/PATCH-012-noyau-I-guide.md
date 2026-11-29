# OASIS · Atelier du noyau de la lettre I

Cinq niveaux en mètres. Origine au centre du plancher N01 et +Z vers le haut. Emprise initiale du I de 17,2125 × 15,12 m. Les niveaux intermédiaires se répètent. Le socle et la toiture traitent les extrémités.

| Cote de départ | Valeur |
| --- | --- |
| Hauteur libre du plancher fini au dessous du plafond | 2,70 m |
| Zone technique, du dessous du plafond au dessous de la dalle | 1,02 m, dont 45 mm de plafond |
| Dalle de béton | 0,28 m |
| Pas entre deux planchers | 4,00 m |
| Conduit traversable, largeur × hauteur intérieures | 0,75 × 0,50 m |
| Trémie unique de la cage commune | 2,58 × 2,66 m |
| Escalier de coin | 24 contremarches par niveau de 167 mm et giron de 280 mm |

## Modifier dans Blender

- **01 Atelier · coupe** montre les cinq étages avec leurs plafonds suspendus. **02 Complet · enveloppe** remet les façades. **03 Réseaux · plénums ouverts** dégage les conduits d’étage. **04 Ouvertures · trémies et façades** montre les volumes de découpe. **05 Cage seule · échelle et réseaux** isole l’intérieur derrière la paroi sud.
- **00 · COTES DU BÂTIMENT** → Propriétés d’objet → Propriétés personnalisées. Change l’emprise, le pas d’étage, la dalle ou le plénum. La hauteur libre est calculée. Vérifie le coin d’escalier et replace les baies si tu changes l’emprise.
- **CTRL · CONDUITS TRAVERSABLES** règle la largeur et la hauteur libres ainsi que l’altitude sous la dalle. Dans **Parcours des conduits**, les repères **coude A**, **coude B** et **sortie** ajustent le tracé de chaque étage. Le départ suit le mur de cage, les mitres suivent les coudes. Garde la première section perpendiculaire au mur et vérifie les dégagements après modification.
- **Cage commune**. Le mur est porte les six réseaux. Le mur ouest porte une échelle continue de 65 barreaux jusqu’à la bouche de toit. Les murs nord et sud s’ouvrent vis-à-vis à chacun des cinq niveaux. Au-dessus de l’ouverture nord, le conduit du plénum débouche dans la cage. Le volume d’air libre autour de la cabine assure la continuité verticale.
- Sur une **GRILLE AMOVIBLE**, la propriété **ouvrir** à 1 dégage la bouche. Sur le **panneau accès conduit**, la même propriété coulisse le panneau du faux plafond.
- **TOIT · POSER LA BOUCHE** règle la position de la bouche et son décalage latéral depuis l’échelle. Le solin et la réservation dans la dalle suivent. L’échelle reste à portée de la descente par le coude.
- Les volumes **DIM** règlent les trémies de la cage commune et de l’escalier. Les **FENÊTRES** déplacent l’ouverture et son cadre. Les **CTRL** des réseaux règlent l’implantation des colonnes, les diamètres et les piquages. Les traversées individuelles dans le mur est suivent les réseaux. Gaz jaune, électricité rouge, données bleues, drain noir, eau chaude bronze, eau froide PEX blanc. Les conduits horizontaux sont métalliques.

## Référence bâtiment et règles OASIS

Les 2,70 m libres et la dalle de 280 mm sont des cotes de maquette. Le CNB 2020 demande une résistance au feu à l’ensemble plancher selon l’usage et la hauteur, pas une épaisseur de dalle universelle. Pour la catégorie de grande hauteur de bureaux du modèle national, voir la division B, 3.2.2.56. Pour les exigences sur la gaine d’ascenseur, voir la division B, 3.5.3.1. Le passage ouvert qui permet de circuler de la ventilation à la cage et depuis le toit est une convention de jeu, comme l’échantillon d’escalier unique.

- [Code de construction du Québec, édition 2020 modifiée](https://www.cnrc.canada.ca/fr/certifications-evaluations-normes/codes-canada/publications-codes-canada/code-construction-quebec-chapitre-i-batiment-code-national-batiment-canada-2020-modifie)
- [CNB Canada 2020, division B](https://publications.gc.ca/collections/collection_2022/cnrc-nrc/NR24-28-2020-eng.pdf)

Envoie le .blend édité. Les pièces, ouvertures et sections portent des identifiants stables. Les parcours traversables, les grilles et les panneaux sont prêts à servir de références pour les nouvelles règles de génération et d’interaction.
