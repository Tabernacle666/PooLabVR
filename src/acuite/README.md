# Perception du relief • Séance de 24 questions

Dans Intégration, installer ou mettre à jour **Acuité**, compiler puis jouer en VR. La voix québécoise fictive est intégrée à l’exécutable et utilise la sortie audio par défaut. Le casque et les manettes passent par le cœur OpenXR d’OASIS. La comparaison utilise une scène D3D12 légère. L’atelier ne lit ni ne modifie la planète lossless et peut fonctionner pendant sa fabrication.

## Dans le casque

Regarde devant toi, puis appuie sur A. Compare la **forme du sol**. Le vent dans les herbes peut continuer même si la forme est identique. Le rythme est libre.

- **Côte à côte** présente les deux versions en même temps. Chacune est orientée vers le siège avec le même angle et à la même distance.
- **Alternance** bascule toutes les 1,5 secondes entre les deux versions, au même emplacement. Les réponses sont activées après le premier changement.
- Les terrains ont tout le champ pendant six secondes. Le panneau de confirmation apparaît ensuite au centre. Tu peux répondre pendant la comparaison pour passer directement au panneau. La voix guide les deux premières rencontres avec chaque mode puis revient à la demande.

| Action | Manette PC | Touch |
|---|---|---|
| Oui, non, j’hésite | A, B, X | A, B, X |
| Revoir et réécouter | Y | Y |
| Valider et avancer | Droite ou RB | Clic du manche droit |
| Revenir et corriger | Gauche ou LB | Clic du manche gauche |
| Pause | Start | Menu gauche |
| Pendant la pause | A reprendre, X recentrer, B finir | Idem |

Chaque validation remplace le bilan provisoire dans `.oasis-local/acuite-*.txt`. Le retour annule la dernière validation et recalcule la suite. La fin ouvre le bilan complet ou partiel, sans transmission automatique. Une nouvelle séance réutilise les 24 parcelles du protocole 2 en réassignant les conditions et l’ordre.

## Ce que l’on teste

Les 24 parcelles de 10 × 10 m sont distinctes de celles du protocole 1. Terrains.h contient les sources USGS 3DEP, les coordonnées UTM du premier échantillon au nord-ouest et les hauteurs relatives en mm au pas de 1 m. Les régions sont l’Utah, la Californie et le Vermont. Les 31 motifs communs résultent d’un regroupement k-means de 11 774 résidus normalisés, hors parcelles d’essai et voisines immédiates. La sélection couvre huit niveaux de rugosité par région.

Chaque milieu (sol nu, herbe irrégulière, sous-bois) est vu sous deux inclinaisons (16 et 42 degrés). À chaque angle et dans chaque milieu, une alternance à 12 m, une à 30 m et deux paires simultanées à 30 m utilisent des parcelles différentes. Les comparaisons entre modes se font à 30 m. À 12 m, une paire entière de 10 × 10 m de chaque côté demanderait un large mouvement de tête. Les 12 questions par mode équilibrent la place de la référence. Trois paires identiques, une par milieu, contrôlent les fausses détections. Chaque autre paire compare un relevé à une reconstruction qui conserve ses 40 points de bord.

- Les bords seuls fournissent un premier modèle de surface par interpolation transfinie.
- Le dictionnaire ajoute un motif partagé, une symétrie du carré et un gain signé. De 0 à 64 des 81 hauteurs intérieures peuvent rester à leur valeur exacte pour corriger les plus gros écarts.
- Dans chaque combinaison de milieu et de présentation, au moins un essai impose zéro correction intérieure. Les autres choisissent la reconstruction la plus proche des deux indices visés, en minimisant le plus grand écart logarithmique sur les changements de normales et la projection angulaire de l’erreur verticale.
- Le premier bilan sert à positionner les essais initiaux, plus difficiles à distinguer sur le sol nu. Un non augmente la différence recherchée et un oui la réduit. Une hésitation recentre le prochain essai sur une difficulté comparable. Une fois les deux réponses franches rencontrées, la cible est la moyenne géométrique des deux observations les plus récentes de signes opposés. Les paires identiques restent hors de ce calcul.

Après la séance, une projection CPU estime la fraction du sol laissée visible par les plantes et l’écart vertical RMS sur ces pixels. Elle reprend la position nominale centrée, la focale du premier œil et la phase initiale du vent. Les changements de silhouette, l’animation, les mouvements de tête et la transmission vidéo peuvent aussi contribuer à la détection. Les positions des vues stéréo du casque sont consignées sous forme de plages de distance et d’angle.

Le TXT sélectionne les cas de mutualisation intégrale à revérifier. Une non-détection isolée ne définit aucun seuil universel. Le prochain contrôle en environnement complet devra inclure les contacts, la déformation et l’eau. Aucune économie de stockage n’est déduite de la seule fraction de réponses négatives.

TestStudy.cpp et Report.cpp constituent le test portable C++20. Il vérifie les bordures, la géométrie appariée, le cadrage nominal, l’estimation de visibilité, la navigation et la répartition des questions sur 500 séances.
