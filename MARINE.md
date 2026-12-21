# Équipe Marine · Essai 1 sur 2

**Invariant local** — Garder le contact avec le monde de la forêt aux abysses. Un geste sur le fond, une prise et un objet déplacé doivent laisser une conséquence perceptible.

Dans le lanceur d’intégration, choisir **Équipe Marine**, puis Pull, Compiler et Jouer selon l’état affiché. `run.bat` et `run.bat marine` ouvrent la même session PCVR. Les commandes explicites de Moteur comme `run.bat chantier` restent disponibles. L’image du prototype est soumise au casque OpenXR uniquement.

## Le parcours

1. En forêt, avancer vers la trouée avec le stick gauche. Traverser la plage. En flottaison, incliner la tête à la ligne d’eau pour comparer les yeux. Les vagues peuvent mouiller la vue sans déclencher une plongée.
2. Pour arriver exactement au site de fouille, presser **A depuis la forêt**. Entre la grande algue à gauche et le corail orange à droite, explorer la bande de sable à gauche de la conserve, devant le crabe. Garder la gâchette enfoncée pour prolonger la main vers le bas. Balayer le fond jusqu’à la vibration, saisir la coquille avec le grip, puis relâcher la gâchette en gardant le grip. Déposer la coquille ailleurs. Remuer les algues et tirer sur le corail.
3. Presser **A** pour rejoindre le chalutier à 300 m. Approcher une main de la pieuvre, essayer les rambardes, éteindre la lampe puis regarder au-dessus de la cabine. Une baleine passe à intervalles réguliers.
4. Presser **A** pour descendre au fond à 10 900 m. Approcher la main du nez de l’avion bleu et blanc. Repérer les rubans lumineux qui traversent le fuselage et le crustacé sur la vase. Essayer la prise sur une pale.
5. Revenir deux fois avec **B** et vérifier le trou et la position de la coquille. L’état dure jusqu’à la fermeture du programme.

| Commande Quest | Effet |
|---|---|
| Stick gauche | Marche et nage de secours selon la tête |
| Stick droit | Virage horizontal et montée ou plongée verticale |
| Bras | Pousser l’eau vers l’arrière et ramener lentement la main. Tirer vers le bas pour monter, ramasser vers le haut pour plonger. Une seule main suffit. |
| Grip de chaque main | Saisir un objet ou se tirer sur une structure. Relâcher pour lâcher. |
| Gâchette de chaque main | Allonger la main de 36 cm vers le bas et fouiller le sable. Suspend la propulsion de cette main. |
| A et B | Étape suivante et précédente. Pendant un déplacement assisté, l’un ou l’autre l’interrompt. |
| X et Y | Lampe frontale et retour au départ, respectivement |
| Clic gauche | Recentrer le repère assis |
| Clic droit | Basculer l’assistance de regard, active au départ |
| Menu gauche | Quitter |

## Portée de la validation

Le transect local rapproche horizontalement les paliers. Les profondeurs sont en mètres. Le transit accéléré dure trois à quatre secondes. Le fond et la faune utilisent des formes procédurales. Une seule espèce représente chaque mouvement retenu. Les prises sont des segments associés à la géométrie. Le joueur peut encore traverser les coques et les branches. La fouille couvre 4 × 4 m par pas de 5 cm. Le sable déplacé ne se redépose pas encore. Le filtre calcule la portion immergée du trajet lumineux de chaque œil avec une approximation de la surface. La réfraction complète reste à faire.

Cette passe DX12 utilise la session XR, les manettes, la file graphique et les cibles stéréo de Moteur. Le terrain, la forêt, la traction, la végétation, les sons et les animaux sont locaux à l’essai. Les mesures de ce prototype ne qualifient ni MG2, ni MT2, ni l’hydraulique planétaire.

Le journal `.oasis-local/marine-latest.log` du répertoire Marine indique notamment les paires soumises par seconde, les images où les yeux sont de part et d’autre de la surface et l’état de la coquille. La cadence de soumission ne mesure pas le temps GPU.

Test portable depuis la racine du dépôt avec `g++ -std=c++20 -O2 tests/Marine.cpp -o marine-test` puis `./marine-test`. Il couvre la simulation et la génération de géométrie. La compilation MSVC/DXC, l’immersion stéréo, l’audio et le confort se vérifient sous Windows avec le casque.

## Décision avant l’essai 2

Valider la force et le sens des brassées, la liberté du regard, la transition entre les deux milieux, la traction, la lisibilité de la fouille et l’intérêt de chaque profondeur. La déclinaison des espèces, les sept populations par biome, les migrations et la mise en charge planétaire attendent ce verdict.
