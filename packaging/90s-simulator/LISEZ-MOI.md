# 90's simulator — atelier de conception physique

Direction artistique : catalogue de 1994, lumière ordinaire, téléphone à cordon et machine à coudre. Tous les dessins sont des vecteurs originaux, sans images matricielles ni dépendances externes. Le texte reste du texte (Arial/Helvetica ; Courier New si nécessaire). Ouvrir les SVG dans Inkscape, Illustrator ou Affinity Designer. Les groupes sont des calques Inkscape nommés.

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
- Les quatre miniatures sont des illustrations vectorielles, **pas des captures réelles du jeu**. Remplacer si souhaité par des captures du build distribué.
- Le code-barres est un emplacement réservé, pas un UPC/EAN valide. Pas de logos de certification fictifs.
- Avant BAT, relire tous les textes, confirmer les spécifications et tester les commandes. Exporter une copie PDF selon les spécifications de l'imprimeur (fond perdu, PDF/X, CMJN/ICC si demandé). Garder les SVG éditables ; convertir les polices en chemins uniquement sur une copie de production.

Le bouton « Jaquettes DVD » ouvre l'atelier local : les fichiers absents sont copiés sans jamais remplacer les fichiers retouchés. Les originaux de la branche restent propres.
