# Planète Prisme

Dans Intégration, compiler **Planète Prism**, puis choisir **Jouer**. La compilation démarre le chantier en arrière-plan. World50 reste en lecture seule dans le dossier de Prisme, de Lean ou de Visites. La variable `OASIS_LEAN_SOURCE` permet de désigner le fichier local. Aucun téléchargement du relief ni duplication de World50.

La préparation arrête les anciennes tâches Prisme connues de Lean et efface le chantier partagé `1e7e25`. Le nouveau dossier `.oasis-local/world50/jobs/prisme/prism-live-v1` est indépendant. Les compilations suivantes reprennent son journal. Le bouton de pause conserve les blocs terminés. Une fois la construction terminée, le jeu lit directement les fichiers P4 de ce dossier.

## Lire la progression

La légende est commune aux six barres et à la carte. Chaque barre compte les tuiles ayant franchi cette étape ou déjà terminées. Une tuile finale de l’ancienne construction est acquise pour les six barres. Les compteurs de blocs améliorés concernent uniquement les comparaisons réellement effectuées. Une tuile traitée peut conserver tous ses blocs d’origine.

| Passe | Travail effectué sur le bloc |
| --- | --- |
| Ondes | Moyenne et 80 composantes cosinus dominantes. Le lieu devient jouable. |
| Bosses et creux | Essai de 80 gaussiennes. En cas d’échec, essai de remplacements individuels dans le mélange existant. |
| Ruptures droites | Recherche des 720 profils droits sur le résidu courant. |
| Ruptures courbes | Recherche des 576 profils courbes sur le nouveau résidu. |
| Réajustement | Jusqu’à cinq balayages. Arrêt au premier balayage inchangé. Une famille précédemment écartée peut revenir si le bloc a changé entre-temps. |
| Compétition complète | Recherche de référence sur World50, avec les quatre familles en concurrence pour chaque instruction et les cinq balayages originaux. |

Les deux passes de ruptures font chacune une analyse spectrale du résidu du bloc. Chaque groupe de 16 orientations offre un candidat. Les candidats passent par ordre de corrélation et leur amplitude est recalculée à chaque tentative. La dernière passe refait la recherche conjointe complète indépendamment des résultats intermédiaires.

Chaque grille garde sa moyenne et 80 mots, soit 324 octets avant compactage. L’évaluation porte sur le paquet décodé et exclut les échantillons de remplissage en bordure. Les propositions intermédiaires doivent réduire à la fois l’erreur absolue moyenne et l’erreur quadratique. Pour départager la référence finale et le meilleur intermédiaire, la plus petite erreur absolue moyenne l’emporte. L’erreur quadratique départage les égalités. Ces critères ne garantissent pas une amélioration en chaque point.

Le cercle indique la tuile en traitement. La grille en dessous de la carte suit les blocs dans leur position géographique. Le blanc indique le lot actif, le gris les blocs conservés ou calculés en attente du verdict, la couleur de la passe les gagnants. Les écarts et les gains viennent de la dernière comparaison publiée. L’estimation concerne uniquement la passe active. Le temps GPU de la compétition exclut la relecture finale. Réduire la fenêtre suspend le dessin et laisse le calcul avancer.

## Reprise et priorité

La compilation remplace la fenêtre des deux anciennes versions de Prisme, y compris pendant le calcul. Le dernier lot non enregistré peut être recalculé. Une pause existante est conservée. Le bouton **Reprendre** relance la vérification. World50 et les tuiles finales valides sont conservées. Les fichiers partiels des quatre passes intermédiaires portent la signature de la tuile précédente. Un bloc dont la proposition a échoué est aussi enregistré.

Le processus vérifie sa priorité Windows inférieure à la normale. Les flux CUDA de préparation demandent la priorité la plus basse disponible. Le débit reste libre. Le décodeur en jeu garde sa priorité habituelle. La fin du chantier exige la relecture de chaque tuile finale, son en-tête source et ses deux CRC. Le fichier `verified` contient le nombre de tuiles, leur taille et l’empreinte des avis finaux.

## En jeu

La Terre apparaît dans les mains. La croix directionnelle fonctionne aussi à pied et au guidon.

- Haut et bas affichent le guide, parcourent ses catégories et le masquent au passage entre les deux extrémités. Cette opération laisse le pilote en selle.
- Gauche et droite choisissent un lieu dans la catégorie, même quand le guide est masqué. Le voyage libère le pilote. Une arrivée manuelle cherche un emplacement compatible avec le joueur, le FourTrax et le Big Red au ralenti. La visite automatique conserve son survol.
- La narration utilise les voix françaises SAPI installées. Le menu gauche permet de reprendre le globe.

## Construction et publication

Au départ, le fond cartographique assure la continuité du globe. Une première passe conserve la moyenne et les 80 composantes cosinus dominantes par grille de 144 × 144 échantillons. La recherche CUDA Prisme complète reprend les altitudes originales de World50 et conserve le contrôle de référence du laboratoire. La taille de 324 octets concerne une grille de relief avant compactage. La couverture du sol et les index sont comptés séparément.

Le jeu transmet la destination choisie ou sa position courante. Le degré du joueur et ses blocs les plus proches passent en premier, sans extrapolation de trajectoire. Le premier lot gagnant de la compétition peut paraître pendant le calcul des autres blocs. Sans position, la couverture mondiale avance passe par passe. Dans une passe, la priorité suit la réduction d’erreur moyenne par seconde de calcul mesurée lors de l’étape précédente. Le fichier local `yield` conserve cet ordre et les résultats par famille.

Chaque fichier publié est immuable. Le journal indique son degré, sa passe et son CRC. Les contacts, les véhicules et les zones déformées gardent leur support précédent pendant la session. Une transition spatiale raccorde le support à la nouvelle surface. Les anciennes pages restent affichées jusqu'à disponibilité des nouvelles. Un retour dans une nouvelle session lit les dernières générations validées.

La source de relief de World50 est Copernicus GLO-30. La couche ESA WorldCover à 10 m renseigne l'occupation du sol. Le chantier s'arrête après la passe complète sur World50.

## Prévision pour les lieux marqués, hors de cette version

L’extension prévue laisse le catalogue et le journal de World50 autonomes. Un marquage explicite fournira la position, l’emprise du lieu et la clé géographique de sa tuile. Cette clé indépendante de la résolution vaut `(latitude sud + 90) × 360 + longitude ouest + 180`, en degrés entiers. Elle servira à grouper les demandes et à les dédupliquer. La position courante seule ne créera aucune demande.

En jeu, le lieu marqué actif sera prioritaire avec publication des améliorations par blocs visibles. Hors jeu, seuls les lieux marqués en attente seront repris par clé de tuile croissante. Le fournisseur distant devra accepter des lectures bornées à l’emprise demandée. Une absence de couverture ou une coupure laissera World50 utilisable. Aucun parcours du catalogue mondial distant ne sera autorisé.

Un espace local distinct conservera la provenance, la version, la résolution effective, le référentiel vertical, les empreintes, les blocs et le journal de cette source. La comparaison des deux terrains devra se faire sur les mêmes points de la source fine. Les nouvelles pages devront respecter le maintien des appuis, ornières et traces. Le fournisseur de relief et sa résolution restent à confirmer. Cette version ne branche ni commande de marquage, ni file de téléchargement, ni accès distant.

## Contrôle sur le poste VR

Vérifier la reprise du chantier, la rotation du globe et un voyage guidé. Au volant, parcourir puis masquer le guide. Marquer le sol, s'arrêter sur une trace pendant une publication, vérifier le contact sous les roues et la continuité du relief en repartant. Répéter après changement de continent et sur la rive d'un cours d'eau.
