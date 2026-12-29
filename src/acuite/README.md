# Acuité VR · World50 Clever · protocole 4

Dans Intégration, mettre à jour **Acuité**, compiler, puis jouer en VR. La branche utilise le cœur OpenXR, les entrées, le son et le rendu léger de l’atelier. La séance embarque ses reliefs. Elle ne consulte ni la planète en cours de fabrication ni le réseau.

## Pendant la séance

Regarde la forme du sol. Choisis **B** si tu ne vois aucun changement, **X** si tu le vois mais qu’il est sans importance, **A** s’il compte pour toi. La voix française existante guide la comparaison. Les libellés à l’écran précisent les trois réponses.

| Action | Manette PC | Touch |
|---|---|---|
| Commencer | A | A |
| Marquant, invisible, négligeable | A, B, X | A, B, X |
| Revoir et réécouter | Y | Y |
| Valider | Droite ou RB | Clic du manche droit |
| Revenir et corriger | Gauche ou LB | Clic du manche gauche |
| Pause | Start | Menu gauche |
| Pendant la pause | A reprendre, X recentrer, B finir | Idem |

Chaque validation sauvegarde le bilan dans `.oasis-local/acuite-*.txt`. Le retour rétablit la comparaison précédente. Le fichier s’ouvre à la fin, sans transmission automatique. Le panneau de réponse conserve sa position et sa phase distincte de la présentation.

## Ce qui est testé

Chaque scène montre un bloc complet de 500 × 500 m du cache de visites, à l’échelle 1:1. Ses 121 altitudes au pas de 50 m définissent 200 triangles. La subdivision à 1 m du rendu suit ces triangles, sans inventer de mesures. Les 40 points du bord restent exacts. Le panneau apparaît seul après la comparaison.

Les 21 changements ont tous une erreur verticale maximale de **4 m**, sur des blocs dont le coût baisse précisément en passant de 3 à 4 m. Les autres contraintes restent fixes, 1,5 m RMS vertical et 3,2° RMS de changement des normales. La pente d’origine est libre. Trois témoins identiques vérifient les fausses alertes. Les 24 lieux sont distincts. Seuls l’ordre et la place de l’original varient selon la graine.

La sélection cherche des crans, des arêtes, des sommets locaux, des versants raides, du dénivelé, des changements répartis, des écarts répétés et des motifs replacés sur une pente locale. La recherche de cran utilise une différence seconde et la recherche de sommet exige un point plus haut que ses huit voisins. La caméra teste les deux directions qui conservent la diagonale du maillage. Elle vérifie la visibilité géométrique de la cible et d’au moins un écart de 4 m depuis le centre avant végétation. Le relief est centré verticalement sur l’enveloppe commune des deux versions. L’angle, la distance et le placement des plantes restent identiques dans la paire.

Douze comparaisons côte à côte et douze en alternance croisent neige, boue et terre sèche avec sol découvert ou feuillus MED et herbe moyenne. Les contextes sont expérimentaux et indépendants du biome source. Les quatre modèles de feuillus réutilisent les fonctions de construction du bois et des feuilles du moteur. Le rendu DXR 1.1 partage leurs triangles par instanciation. Le placement reproduit la loi MED dans un habitat commun, jeunes inclus. La teinte des feuilles, l’éclairage, les matériaux et les touffes d’herbe distantes sont simplifiés. L’atelier ne charge ni conifères, ni grimpe, ni simulation du sol.

Le TXT compte les arbres et triangles instanciés par parcelle. Deux requêtes GPU comptent les échantillons du sol visibles à l’œil 0 lors de la première image de référence, avant et après végétation. Cette proportion dépend du cadrage et ne mesure pas le regard. Le bilan distingue une différence invisible d’une différence négligeable. Aucune réponse ne déclenche une modification du jeu ou du fichier World50.

## Recherche de formes et coût

Les candidats sont évalués dans une seule passe. Le script interpole les bords par une surface de Coons et sépare les 81 résidus intérieurs en neuf motifs de 3 × 3. Il retire le niveau moyen local, puis peut aussi retirer les deux composantes d’une pente ajustée par moindres carrés. Il recherche le motif le plus proche dans le dictionnaire commun, avec ou sans les huit symétries du carré. Il remet ensuite le motif dans son orientation, rétablit pente et niveau et mesure l’écart à l’original. Le modèle conserve l’option exacte et choisit le candidat admissible le moins coûteux.

Le calcul compte l’octet de mode, les références de 16 bits, les décalages, les 27 bits d’orientation éventuels arrondis à quatre octets et, si nécessaire, les 18 coefficients de pente. Les séries signées sont chiffrées par leur largeur binaire commune avec un octet de longueur. La courbe exclut les bordures, les matériaux, l’index et le dictionnaire partagé. Elle décrit un modèle de coût intérieur et ne mesure aucune taille mondiale. Il n’y a ni fusion de blocs ni validation des collisions, du drainage ou des déformations.

## Reproduction hors ligne

Les données embarquées sont issues des extraits Copernicus DEM GLO-30 et ESA WorldCover 2021 v200 du cache OASIS Visites. Pour reproduire la sélection en développement, utiliser `python tools/select_pivot.py <visit-cache>` depuis la racine avec NumPy et SciPy. Sur 112 destinations triées, 56 servent à apprendre les 65 536 motifs et les 56 autres à évaluer la reconstruction. Les 53 917 blocs de test excluent les blocs incomplets et majoritairement aquatiques. Les candidats doivent conserver les altitudes du bâti, de l’eau, des milieux humides, des mangroves et de leur voisinage immédiat.

Le test portable se compile avec `g++ -O2 -std=c++20 TestStudy.cpp Report.cpp NativeTrees.cpp -o test` depuis ce dossier. Il construit les quatre feuillus et les deux versions de chaque scène et contrôle le protocole sur 500 graines. Le rendu et la cadence se vérifient sur un PC OpenXR avec DXR 1.1.
