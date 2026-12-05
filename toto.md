# OASIS Vulkan — chantier BASALT

La base reprend `05da4b4` pour conserver le rendu de la forêt MG2, l'escalade, le Tool et un seul PTLAS sur un sol plat de 10 × 10 km. Le lampadaire et la borne fontaine de `main` sont devant le point de départ. Leurs textures de couleur glTF sont chargées dans l'atlas existant. BASALT reprend le modèle équipé et l'alignement de la visée de `main`. Les quatre éléments ont une bascule dans le Tool. La profondeur de coupe et les interactions de destruction restent à implémenter.

## Contrat de réception

**Invariant d'OASIS.** La main, le trait, le son, le bouchon Matrix, la chute et l'état retrouvé au retour doivent raconter la même action. Le trait s'arrête au premier obstacle dans les 5 m. Une pièce séparée tombe, expose sa tranche et se recoupe après l'arrêt. La coupe ne doit pas réinitialiser la forêt, ni modifier les autres arbres.

La géométrie et les matériaux répondent aux gestes observables. La simulation locale du corps utilise une masse, un pivot ou un petit proxy de contact. L'intérieur exposé est une surface fermée avec un repère matière local. Un bref effet de fumée masque la tranche en mouvement. La surface Matrix détaillée se révèle au repos, avec un atlas ou une petite animation de matériau commune. Elle ne déclenche aucun nouveau calcul de géométrie.

## Séquence d'intégration

1. **Sélection et premier geste.** Partir de la coupe étroite et des fragments résidents de `a18dc37` sur `main`. Relier la pose BASALT à un seul rayon sur demande, avec la même portée pour le trait et le contact. Comparer les distances du hit de forêt déjà rayable et du hit local des objets. Au cours d'un geste continu, agréger les échantillons dans le repère de la cible. Le trait et le retour de contact sont immédiats. La validation ne crée une coupe que si la trace traverse la section utile.
2. **Coupe d'un objet et recoupe.** Employer une recette commune pour chaque objet admissible. L'enveloppe fermée de destruction et ses attaches sont préparées avec l'asset. Le GPU découpe les parties touchées, réutilise les surfaces intactes et ferme les deux tranches. Le lampadaire et la borne passent par la même commande et le même matériau de cap. Réutiliser `matrix_core.hlsli` comme référence visuelle. Le premier et le deuxième morceau conservent leur repère matière et une identité distincte. Lors d'une recoupe, viser le fragment, jamais son objet parent.
3. **Chute et persistance.** Publier ensemble suppression de l'ancien corps et installation des fragments cohérents. Maintenir la collision avec un proxy local par fragment, puis enregistrer les poses au repos. Journaliser une fois par coupe validée, avec identifiants parent/enfants, recette/version d'asset, plan de coupe en mètres locaux et poses. Un journal partiellement écrit ne doit ni doubler un corps ni faire repousser un objet. Tester le retour sur place et un relancement après une coupe et une recoupe.
4. **Arbre réel du catalogue.** Réserver une identité d'arbre à partir de sa cellule, indépendante du slot GPU. Lorsqu'il est sélectionné, remplacer uniquement cette instance par une souche et un fragment détaché portant la partie haute et sa canopée. Conserver le modèle partagé des autres arbres. Si un grip dépend de l'arbre coupé, le résoudre sur le fragment correspondant ou le relâcher. Après le retour de la parcelle, remplacer la même instance depuis le journal.
5. **Impacts superficiels, après la preuve de coupe.** Pour le ricochet contre un mur, retirer localement la couche de peinture et révéler le même matériau Matrix via un masque ancré au mur. Enregistrer la marque seule. La géométrie n'entre en jeu que si l'impact doit réellement percer ou séparer le support.

## Budget et limites utiles

- Réserver les ressources des fragments. La sélection n'entraîne ni allocation lourde ni attente de readback. Limiter le travail à l'objet et au voisinage modifiés, et étaler la publication des cas plus coûteux. Lors d'un débordement, laisser le corps cohérent jusqu'à ce que la coupe soit prête.
- Réutiliser l'accélération existante tant que la topologie le permet. Pour un changement de topologie, mettre à jour ou reconstruire localement l'accélération du fragment, puis publier son instance. Éviter de rééditer la géométrie de toute une espèce pour un arbre coupé.
- Démonstration en trois gestes sur la même scène. Couper le lampadaire et recouper un morceau au sol. Couper ensuite la borne puis un arbre de la forêt native. Vérifier les faces, le contact, le retour après relance et le voisinage. Comparer à vue égale le temps GPU de l'image de séparation, des images de chute et du retour au repos. La cible est 72 Hz avec une échéance de 13,89 ms par image.
- Le coût ne peut pas rester borné si la commande doit découper toutes les surfaces de n'importe quel GLB, sans préparation ni délai, et produire un nombre arbitraire de fragments simultanés. Le contrat joueur autorise des enveloppes préparées, une file GPU locale et une chute visuellement crédible. Aucun de ces choix ne retire la recoupe ou la persistance.

## Reporté hors du chantier

- **Vaisseau.** Reprendre le vaisseau original de `main` avec son cockpit, ses organes et son pilote. Le port de commandes, de poussées, de travel, de SEEK et de son dans `483d9df` reste consultable dans l'historique. La coque automobile Nissan Z31 est exclue de la reprise.
- **Moto et Big Red.** Le port de `1d5cf32` reste dans l'historique. Corriger leur visibilité depuis le point de départ et vérifier matériaux, commandes, son et transitions en VR.
- **Immeuble.** Reprendre les plans de `main` avec l'ouverture du O, des escaliers rigides avec contact, et le feu rouge d'aviation au toit. Réintégrer la façade, le mobilier et les matériaux détaillés après le chantier.
- **Monde et rendu.** Courbure et réglages de brume, cycle jour/nuit et éclairages avancés, terrain irrégulier, eau et reflets. Garder les anciens commits pour reprendre chaque comportement validé séparément.
- **Forêt.** Le carré actuel reste la scène de mesure. Reporter l'extension continue par parcelles, les fruitiers, les fougères et autres masses du sous-bois, ainsi que les teintes botaniques mesurées. Garder les identifiants d'arbres persistants lors de l'extension.
- **Interactions.** Extincteur, livre et projectiles reviennent après la preuve du chemin de destruction local. Les textures importées pour les deux cibles sont les cartes de couleur. Les autres cartes PBR et leurs finitions restent à reprendre.
