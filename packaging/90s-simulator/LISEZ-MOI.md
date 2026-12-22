# 90's simulator — atelier de conception physique

Direction artistique : catalogue de 1994, lumière ordinaire, téléphone à cordon et machine à coudre. Édition photographique fidèle à la maquette approuvée : typographie, mise en page, diagrammes et repères en SVG vectoriel ; photographies originales séparées dans le dossier `photos/` et liées par des chemins relatifs. Conserver ce sous-dossier à côté des SVG (ou incorporer les images dans une copie via Inkscape). Les photos peuvent être remplacées directement sans modifier le texte. Le texte reste du texte (Arial/Helvetica ; Courier New si nécessaire). Ouvrir les SVG dans Inkscape, Illustrator ou Affinity Designer. Les groupes sont des calques Inkscape nommés.

## Fichiers

| Source | Format fini | Taille de la page |
|---|---|---|
| 01-jaquette-exterieure.svg | 273 × 183 mm (dos 129,5 / tranche 14 / recto 129,5) | 279 × 189 mm |
| 02-jaquette-interieure.svg | mêmes dimensions, verso optionnel du papier | 279 × 189 mm |
| 03-empreinte-dvd.svg | DVD Ø120 mm ; zone provisoire Ø116 / Ø23 mm | 120 × 120 mm |
| 04-feuillet-exterieur-p4-p1.svg | feuillet ouvert 240 × 180 mm, plié 120 × 180 mm | 246 × 186 mm |
| 05-feuillet-interieur-p2-p3.svg | même feuillet, pages 2 et 3 | 246 × 186 mm |

3 mm de fond perdu sur les jaquettes et le feuillet. Les repères de coupe/pli et de diamètre sont des calques masqués (les afficher seulement pour le contrôle). Les dimensions sont des hypothèses standard, pas un gabarit certifié par un imprimeur : demander ses dimensions exactes, son diamètre imprimable et son profil colorimétrique. Vérifier aussi l'orientation du verso avec son gabarit.

## Édition

- Modifier directement les SVG avec l'outil Texte, y compris le slogan, les descriptions, les commandes, la configuration requise et les mentions légales. Les champs sensibles ont des identifiants explicites (front-slogan, requirements-1, disc-slogan, etc.).
- La configuration n'est pas arrêtée : les champs « to confirm » sont intentionnels. Les commandes VR de base reprennent src/app/input.ini sur main (révision 91fcf215da8d3d068da7b1461edcda707173d1f3); les actions contextuelles, les commandes PC définitives et les véhicules restent à valider contre le build distribué.
- Les quatre miniatures sont des photographies de concept, **pas des captures réelles du jeu**. Remplacer si souhaité par des captures du build distribué.
- Le code-barres est un emplacement réservé, pas un UPC/EAN valide. Pas de logos de certification fictifs.
- Avant BAT, relire tous les textes, confirmer les spécifications et tester les commandes. Exporter une copie PDF selon les spécifications de l'imprimeur (fond perdu, PDF/X, CMJN/ICC si demandé). Garder les SVG éditables ; convertir les polices en chemins uniquement sur une copie de production.

Le bouton « Jaquettes DVD » ouvre l'atelier local `90s-simulator-assets/edition-photographique` (l'ancien dossier reste intact) : les fichiers absents sont copiés sans jamais remplacer les fichiers retouchés. Les originaux de la branche restent propres.

Les photographies de concept permettent de valider le BAT visuel ; vérifier la définition effective avec l'imprimeur avant le tirage. Conserver les champs de texte et images sur leurs calques distincts.

Les fichiers `apercu-jaquette.jpg` et `apercu-dvd.jpg` sont les rendus visuels de référence au moment de la livraison ; ils ne se régénèrent pas après vos retouches. Les sources photographiques cuisine 885 × 887, vignettes 440 × 440 et DVD 1254 × 1254 px sont des assets de concept ; la définition effective de la cuisine est d'environ 170 ppp à taille finie. Remplacer par des sources plus définies si l'imprimeur l'exige.
