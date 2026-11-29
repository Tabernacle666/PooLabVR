# OASIS · Atelier du noyau de la lettre I

Cinq niveaux en mètres. Origine au centre du plancher N01 et +Z vers le haut. Emprise initiale du I de 17,2125 × 15,12 m. Les niveaux intermédiaires se répètent. Le socle et la toiture traitent les extrémités.

| Cote de départ | Valeur |
| --- | --- |
| Hauteur libre du plancher fini au dessous du plafond | 2,70 m |
| Zone technique, du dessous du plafond au dessous de la dalle | 1,02 m, dont 45 mm de plafond |
| Dalle de béton | 0,28 m |
| Pas entre deux planchers | 4,00 m |
| Conduit traversable, largeur × hauteur intérieures | 0,75 × 0,50 m |
| Escalier de coin | 24 contremarches par niveau de 167 mm et giron de 280 mm |

## Modifier dans Blender

- **01 Atelier · coupe** montre les cinq étages avec leurs plafonds suspendus. **02 Complet · enveloppe** remet les façades. **03 Réseaux · plénums ouverts** retire visuellement le plafond pour montrer les conduits et les réseaux. **04 Ouvertures · trémies et façades** montre les volumes de découpe.
- **00 · COTES DU BÂTIMENT** → Propriétés d’objet → Propriétés personnalisées. Change l’emprise, le pas d’étage, la dalle ou le plénum. La hauteur libre est calculée. Vérifie le coin d’escalier et replace les baies si tu changes l’emprise.
- **CTRL · CONDUITS TRAVERSABLES** règle la largeur et la hauteur libres ainsi que l’altitude sous la dalle. Dans **Parcours des conduits**, les repères **coude A**, **coude B** et **sortie** ajustent le tracé de chaque étage. Le départ suit le mur de cage, les mitres suivent les coudes. Garde la première section perpendiculaire au mur et vérifie les dégagements après modification.
- Le conduit ouvre directement dans la cage à chaque étage et se termine par une grille et un accès depuis le bureau. Sur une **GRILLE AMOVIBLE**, mets la propriété **ouvrir** à 1 pour dégager la bouche. Sur le **panneau accès conduit**, la même propriété coulisse le panneau du faux plafond. Ces objets sont séparés pour permettre une interaction ultérieure.
- **TOIT · POSER LA BOUCHE** déplace ou oriente la bouche au-dessus de la cage. Le solin et la réservation dans la dalle suivent. La grille en façade de la bouche masque le coude à 90° qui descend dans la cage.
- Les volumes **DIM** règlent les trémies de l’ascenseur, de la gaine technique et de l’escalier. Les **FENÊTRES** déplacent l’ouverture et leur cadre. Les **CTRL** de réseau règlent les colonnes et les piquages distincts du parcours traversable. Gaz jaune, électricité rouge, données bleues, drain noir, ventilation métallique, eau chaude bronze, eau froide PEX blanc.

## Référence bâtiment et règles OASIS

Les 2,70 m libres et la dalle de 280 mm sont des cotes de maquette. Le CNB 2020 demande une résistance au feu à l’ensemble plancher selon l’usage et la hauteur, pas une épaisseur de dalle universelle. Pour la catégorie de grande hauteur de bureaux du modèle national, voir la division B, 3.2.2.56. Pour les exigences sur la gaine d’ascenseur, voir la division B, 3.5.3.1. Le passage ouvert qui permet de circuler de la ventilation à la cage et depuis le toit est une convention de jeu, comme l’échantillon d’escalier unique.

- [Code de construction du Québec, édition 2020 modifiée](https://www.cnrc.canada.ca/fr/certifications-evaluations-normes/codes-canada/publications-codes-canada/code-construction-quebec-chapitre-i-batiment-code-national-batiment-canada-2020-modifie)
- [CNB Canada 2020, division B](https://publications.gc.ca/collections/collection_2022/cnrc-nrc/NR24-28-2020-eng.pdf)

Envoie le .blend édité. Les pièces, ouvertures et sections portent des identifiants stables. Les parcours traversables, les grilles et les panneaux sont prêts à servir de références pour les nouvelles règles de génération et d’interaction.
