# PATCH-021 · Fables choisies, Paris, Claude Barbin, 1668

Version gros plan pour le lab véhicules. Le volume fermé conserve le format de 243 × 177 mm. Il compte **325 500 triangles source**, table et modèle de distance exclus. Les plats arrondis, les empreintes des filets, les nerfs, les petits fers dorés et les rives des feuillets modèlent la silhouette. Le grain de veau, la fibre et le jaspage ont leurs propres cartes de matière. L'épaisseur et les fers sont reconstruits d'après la planche de référence.

## Ouvrir dans Blender

Depuis la racine du dépôt Windows, exécuter `py -3 patches\PATCH-021-fables-1668\Reconstituer.py`. Le script vérifie les fragments du patch et écrit `build\revue-assets\Fables-1668.glb`. Importer ce GLB autonome dans Blender et avancer sur la timeline pour ouvrir le volume. Il contient la table et les textures. Le lancement de `drive all` fait aussi l'extraction automatiquement dans son cache et affiche le dossier du GLB.

Dans `drive all`, la table est dans le gazon côté cour, près de l'abribus, à environ 3 m vers l'entrée carrossable. Prendre le livre avec le grip gauche. Près du regard, relâcher progressivement le grip pour l'ouvrir. Amener la main droite vers un coin inférieur, puis vers le dos pour feuilleter. Refermer à fond hors de la zone de lecture pour déposer le volume.

### Sources et génération

- [Exemplaire en veau d'époque, 243 × 177 mm, notice et photographie du catalogue](https://ilab.org/assets/catalogues/catalogs_files_catalogue-camille-sourget-31-bd-planche-eJE0j%281%29.pdf#page=27)
- [Notice BnF, Barbin 1668](https://catalogue.bnf.fr/ark:/12148/cb30715795f)
- [Page de titre](https://commons.wikimedia.org/wiki/File:La_Fontaine_-_Fables_-_1668.png)
- [Gravures de François Chauveau](https://commons.wikimedia.org/wiki/Category:Illustrations_of_Jean_de_La_Fontaine%27s_fables_by_Fran%C3%A7ois_Chauveau), fichiers 01-01 à 01-03
- [Texte de La Fontaine, recueil](https://www.gutenberg.org/ebooks/17941), ici en orthographe modernisée
- [EB Garamond, SIL Open Font License](https://github.com/google/fonts/tree/main/ofl/ebgaramond)

Pour refaire le maillage et les cartes, exécuter `python Fabriquer.py dossier-references EBGaramond.ttf --output dossier-sortie` avec Pillow et NumPy. Les références sont la page de titre à `0.png` et les gravures à `1.png`, `2.png` et `3.png`.
