# Planète Prisme

Dans Intégration, compiler **Planète Prism**, puis choisir **Jouer**. La compilation démarre le chantier en arrière-plan. World50 reste en lecture seule dans le dossier de Prisme, de Lean ou de Visites. La variable `OASIS_LEAN_SOURCE` permet de désigner le fichier local. Aucun téléchargement du relief ni duplication de World50.

La préparation arrête les anciennes tâches Prisme connues de Lean et efface le chantier partagé `1e7e25`. Le nouveau dossier `.oasis-local/world50/jobs/prisme/prism-live-v1` est indépendant. Les compilations suivantes reprennent son journal. Le bouton de pause conserve les blocs terminés. Une fois la construction terminée, le jeu lit directement les fichiers P4 de ce dossier.

## En jeu

La Terre apparaît dans les mains. La croix directionnelle fonctionne aussi à pied et au guidon.

- Haut et bas affichent le guide, parcourent ses catégories et le masquent au passage entre les deux extrémités. Cette opération laisse le pilote en selle.
- Gauche et droite choisissent un lieu dans la catégorie, même quand le guide est masqué. Le voyage libère le pilote. Une arrivée manuelle cherche un emplacement compatible avec le joueur, le FourTrax et le Big Red au ralenti. La visite automatique conserve son survol.
- La narration utilise les voix françaises SAPI installées. Le menu gauche permet de reprendre le globe.

## Construction et publication

Au départ, le fond cartographique assure la continuité du globe. Une première passe conserve la moyenne et les 80 composantes cosinus dominantes par grille de 144 × 144 échantillons. La recherche CUDA Prisme complète reprend les altitudes originales de World50 et conserve le contrôle de référence du laboratoire. La taille de 324 octets concerne une grille de relief avant compactage. La couverture du sol et les index sont comptés séparément.

Le jeu transmet la destination choisie ou sa position courante. Dans le degré du joueur, le premier lot de blocs exacts remplace localement les ondes avant la fin de la tuile. Le reste du chantier progresse par proximité sphérique. Sans position, la couverture par ondes est terminée en premier.

Chaque fichier publié est immuable. Le journal indique son degré, sa passe et son CRC. Les contacts, les véhicules et les zones déformées gardent leur support précédent pendant la session. Une transition spatiale raccorde le support à la nouvelle surface. Les anciennes pages restent affichées jusqu'à disponibilité des nouvelles. Un retour dans une nouvelle session lit les dernières générations validées.

La source de relief de World50 est Copernicus GLO-30. La couche ESA WorldCover à 10 m renseigne l'occupation du sol. Le chantier s'arrête après la passe complète sur World50.

## Contrôle sur le poste VR

Vérifier la reprise du chantier, la rotation du globe et un voyage guidé. Au volant, parcourir puis masquer le guide. Marquer le sol, s'arrêter sur une trace pendant une publication, vérifier le contact sous les roues et la continuité du relief en repartant. Répéter après changement de continent et sur la rive d'un cours d'eau.
