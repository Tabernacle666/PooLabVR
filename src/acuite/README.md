# Acuité VR · World50 Clever · protocole 3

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

## Mesure

La seule décision étudiée est le remplacement de l’intérieur d’un carré de 500 m. Deux reconstructions de première passe sont possibles, interpolation de Coons ou interpolation complétée par neuf motifs de 3 × 3 avec décalages locaux. Les 40 points extérieurs restent exacts. Aucune fusion de carrés. Le casque présente une fenêtre centrale de 200 m à l’échelle 1:1. Elle contient le maximum de l’écart pour chaque essai modifié. Le test ne qualifie pas les parties hors champ.

Le protocole croise neige, boue et terre sèche avec sol découvert ou feuillus MED et herbe moyenne. Les matériaux sont assignés expérimentalement, indépendamment du biome d’origine. Les deux versions de chaque scène reçoivent les mêmes positions horizontales des plantes, le même pigment et le même éclairage. La scène légère reprend les teintes de la planète, la loi de densité MED, les règles de compétition et les proportions des feuillus. Les couronnes distantes et les touffes d’herbe utilisent une géométrie simplifiée. Pas de conifères, de sous-étage additionnel, de solveur de sol ni de rendu complet du jeu. Une différence de comportement selon le matériau reste à confirmer dans le moteur complet.

- Douze essais comparent, pour chaque contexte, deux reliefs différents admis à 4 et 5 m de pic, à angle, distance et mode identiques. Les deux modèles utilisent neuf motifs. Les autres contraintes sont 1,50 m RMS vertical et 3,2° RMS sur les normales.
- Neuf sondes couvrent des écarts plus faibles, la sensibilité à l’orientation, l’erreur répartie et des écarts plus forts. La distance s’adapte aux réponses précédentes du même contexte. Les cibles angulaires proviennent des essais 5, 20, 16 et 18, 3, 6 du protocole 2. Les limites de cadrage sont indépendantes du panneau. Le bilan indique la projection obtenue.
- Trois témoins identiques vérifient les faux positifs. Les réponses X et B restent distinctes. Un résultat inversé entre deux exemples impose de vérifier l’effet de la forme locale. Aucun seuil n’est appliqué automatiquement au jeu.

Le TXT distingue les octets associés aux exemples de la courbe cumulée du corpus. Un gain marginal de la courbe se mesure à partir de la ligne précédente. Le coût inclut mode et résidus ou références et décalages, sans les bordures communes, matériaux, index global ni dictionnaire partagé. Les 53 917 blocs proviennent de 56 destinations de test, avec 56 autres pour le dictionnaire. Ce corpus de destinations ne représente pas toutes les terres. Les 24 essais ne suffisent pas à certifier une compression globale, la répétition des formes, la physique ou le drainage.

## Reproduction hors ligne

Les données de `Pivot.h` sont des extraits transformés du Copernicus DEM GLO-30 et d’ESA WorldCover 2021 v200 déjà échantillonnés par OASIS Visites. Pour reconstruire la sélection en développement seulement, utiliser `python tools/select_pivot.py <visit-cache>` depuis la racine avec NumPy et SciPy. Le script utilise les fichiers nommés par coordonnées, au pas de 50 m, exclut les blocs incomplets ou majoritairement aquatiques, et bloque tout changement sur le bâti, l’eau, les milieux humides, les mangroves et leur voisinage immédiat. Le dictionnaire est appris sur les lieux pairs du catalogue trié. Pour les autres lieux, les candidats sont classés selon la proximité aux médianes de leur groupe pour l’écart cadré, les normales, le dénivelé et les octets gagnés. La sélection exclut les doublons géographiques par destination.

Pour le test portable, compiler `TestStudy.cpp` et `Report.cpp` ensemble en C++20 sans NDEBUG. Les contrôles couvrent les 24 géométries, le cadrage, les 500 séances simulées, le retour arrière et le bilan.
