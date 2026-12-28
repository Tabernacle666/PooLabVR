# Perception du relief

Dans Intégration, installer **Acuité**, compiler et jouer avec le casque OpenXR actif. Les sept répliques sont celles d’une voix féminine fictive générée en français québécois. Elles sont incluses dans l’exécutable et passent par la sortie audio Windows par défaut. Aucun microphone. Le cœur OASIS gère le casque, les contrôleurs, le suivi tardif et les surfaces stéréo. Seule la scène de comparaison utilise un rendu D3D12 dédié. Ni chargement du monde ni modification du terrain en jeu.

Assis, regarde devant toi et appuie sur A. Deux présentations de trois secondes, séparées par un fondu sur fond chaud, précèdent chaque réponse. Les deux passages sont à l’échelle et au même endroit. Le léger mouvement du support, lorsqu’il existe, est identique aux deux passages. La tête reste libre.

| Action | Manette PC | Touch |
|---|---|---|
| Oui, non, j’hésite | A, B, X | A, B, X |
| Revoir la paire ou réécouter l’accueil | Y | Y |
| Valider et passer à la suite | Droite ou RB | Clic du manche droit |
| Revenir et corriger | Gauche ou LB | Clic du manche gauche |
| Pause | Start | Menu gauche |
| Pendant la pause | A reprendre, X recentrer, B finir | Idem |

La validation écrit le bilan UTF-8 dans `.oasis-local/acuite-*.txt`. Le retour annule la dernière validation et recalcule la suite. La fin ouvre le TXT, complet ou partiel, dans l’application associée. Il reste local. Une nouvelle séance utilise une nouvelle graine.

## Ce que mesure le bilan

Chaque séance croise trois couvertures, deux distances au centre (12 et 30 m) et deux inclinaisons (16 et 42 degrés). Les trajectoires et les racines des plantes sont appariées. Le vent repart à la même phase. L’herbe est irrégulière. Le sous-bois ajoute des arbres et leur ombrage. Leurs formes sont propres au test. La géométrie de jeu, le profil colorimétrique du casque et la compression de la liaison VR peuvent modifier les seuils.

Douze parcelles de 10 × 10 m sont disponibles, tirées de trois relevés publics USGS 3DEP au pas de 1 m. Terrains.h donne les sources et les coordonnées UTM du premier échantillon au nord-ouest. La séance reprend une même parcelle par famille entre conditions pour permettre les comparaisons. Les témoins et le transfert utilisent d’autres tirages. Les hauteurs relatives sont arrondies au millimètre.

- Le dictionnaire reconstruit la surface à partir des quatre bords mesurés, puis applique un motif parmi 31, une symétrie du carré et un gain signé. Les prototypes résultent d’un regroupement k-means des résidus normalisés de ces régions, hors parcelles d’essai. Les sept niveaux conservent de 64 à zéro corrections intérieures sur 81.
- Une autre série déplace progressivement les formes dans le plan horizontal, avec des bords fixes. Le journal mesure aussi les écarts verticaux et les changements de normale sur les triangles.
- Deux recherches par dichotomie situent la première hésitation ou détection, puis la première détection nette. Les niveaux non testés sont inconnus. Les réponses peuvent changer de manière non monotone.
- Chaque condition ajoute une paire identique, un relief saillant, une inversion, un changement de mouvement et un transfert sur une autre parcelle au dernier niveau non détecté du dictionnaire (ou au niveau le plus doux observé à défaut). Ces cinq contrôles ne pilotent pas la recherche.
- Les détails conservent aussi les distances et angles observés aux yeux, la durée active, les changements de réponse et les écarts de cadence prédite. La rotation concerne le support.

Ces résultats servent à choisir des candidats à vérifier dans le moteur complet. Ils ne préjugent ni du nombre d’octets économisés, ni du maintien de la physique, des écoulements ou des contacts des pneus. La cible 80/20 n’entre dans aucune décision.

Le test portable TestStudy.cpp se compile avec Report.cpp en C++20. Il couvre les 36 paires de seuils ordonnés, 500 trajectoires, les bords des parcelles, le couplage des plantes et les contrôles.
