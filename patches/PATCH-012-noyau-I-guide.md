# OASIS · Atelier du noyau de la lettre I

Cinq niveaux en mètres, origine au centre du premier plancher. +Z monte dans Blender. L’emprise initiale (17,2125 × 15,12 m) reprend les cotes du I après l’application du facteur horizontal OASIS. La façade sert de gabarit. Le modèle porte les repères d’une future recette de bâtiment.

## Pour modifier le modèle

- La vue **01 Atelier · coupe** ouvre deux façades, le dessus et les plafonds. Le menu **View Layer** de Blender propose aussi l’enveloppe entière, les réseaux en vue dégagée et toutes les ouvertures.
- **00 · COTES DU BÂTIMENT** → Propriétés d’objet → Propriétés personnalisées. Change largeur, profondeur, pas d’étage, dalle, plénum et épaisseur du panneau de plafond. Si tu changes l’emprise, ajuste les baies et le coin d’escalier au nouveau contour. Le plénum part à **0,85 m**, sous une dalle de **0,23 m** par étage de **3,333 m**. La hauteur libre est calculée. Les niveaux, volées et raccords suivent la cote.
- Sous **00 · CONTRÔLES PRINCIPAUX**, déplace le **GROUPE CENTRAL**, ou les contrôles **ASCENSEUR**, **GAINE TECHNIQUE** et **ESCALIER** individuellement (G, R Z). Dans **04 → Trémies verticales**, les objets **DIM** règlent largeur et profondeur (S X, S Y). Les murs de cage, les guides, les ouvertures des paliers et les volées suivent leurs contrôles. Les dimensions de la cabine témoin et des portes se règlent séparément pour garder leurs jeux.
- Dans **04 Ouvertures · trémies et façades**, ouvre la collection du niveau et sélectionne une **FENÊTRE**. Déplace-la le long du mur ou en hauteur, redimensionne-la ou oriente-la. Les murs d’un étage sont des solides séparés. La découpe reste booléenne et les cadres suivent la fenêtre. Les fenêtres appartiennent à leur façade, donc les axes locaux sont les plus pratiques. Pour atteindre le plénum, sélectionne **TRAPPE PLÉNUM** du niveau. Elle suit le plafond en hauteur et reste libre dans le plan. Les passages techniques se règlent dans **Passages techniques et portes**. Préserve les booléens et les liens de parenté.
- Dans **03 Réseaux · plénums ouverts**, les **CTRL** de réseau déplacent les colonnes. Leurs propriétés règlent la section et l’altitude des piquages au-dessus du plafond. Déplace un coude ou une attente via **05 · REPÈRES TECHNIQUES**. Chaque tronçon s’oriente et s’étire entre ses deux repères. Un volume rectangulaire de passage par niveau libère la sortie de gaine. Les diamètres et dispositions sont un point de départ pour le décor.
- **Gaz jaune · électricité rouge · réseau bleu · drain noir · ventilation métal · eau chaude bronze · eau froide PEX blanc.** Les tronçons portent les identifiants de leurs extrémités. La simulation de coupure reste à intégrer dans OASIS.

## Pour le retour vers OASIS

Envoie le .blend édité. Les objets portent des identifiants de pièce, de réservation et de réseau. L’échantillon représente une cage centrale, sa gaine technique adjacente, un seul escalier en coin et cinq plateaux nus. Les fins de maquette sont traitées à part. On pourra reprendre un niveau intermédiaire comme motif répétable. Les ouvertures et les réseaux seront les entrées de la future recette de bâtiment.
