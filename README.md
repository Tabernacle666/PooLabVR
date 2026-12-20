# OASIS · Torque

**Invariant de Torque — augmenter la richesse visuelle que les deux yeux peuvent recevoir à cadence constante.** À 72 Hz, le budget par image stéréo est de 13,89 ms. On compare à résolution, point de vue et erreur projetée identiques.

[Le cœur seul, cube inclus](https://github.com/Tabernacle666/PooLabVR/tree/e6013337336383c654c7db611d773ebe2376f53a) est le premier commit de cette branche indépendante. Il contient 226 372 octets de fichiers. Il ne consulte aucune autre branche. Garder une copie locale du ZIP pour pouvoir repartir sans GitHub OASIS. Le premier lancement utilise encore les serveurs publics des fournisseurs.

## Démarrage

Utiliser un dossier dédié, Windows x64, Visual Studio avec C++ et SDK Windows, CMake 3.24 ou plus récent, un pilote NVIDIA avec CLAS et PTLAS, et un casque connecté au runtime OpenXR actif. Le premier lancement télécharge et vérifie les versions fixées de meshoptimizer, OpenXR, NVAPI, Agility SDK et DXC. Le répertoire build conserve les dépendances.

Dans le lanceur OASIS, choisir **Torque → Pull → Compiler → Jouer**. **Compiler** exécute `build.bat` sans ouvrir le casque. Le lanceur vérifie `build/bin/Release/OASIS.exe` et inscrit son identité. **Jouer** ouvre la stratégie avec cet exécutable. Les sauvegardes, réglages et mesures restent dans `build/bin`.

En ligne de commande, indiquer le mode pour compiler puis jouer directement.

| Commande | Résultat |
| --- | --- |
| `build.bat` | Compile uniquement. |
| `run.bat` | Stratégie si le lanceur a validé la révision courante, cube sinon. |
| `run.bat cube` | Un cube de 36 cm, un tour en 24 s. Aucun HUD. |
| `run.bat torque` | Un astrolabe animé et des orbites de sphères et d’anneaux, avec un HUD fixe. |
| Stick horizontal Touch ou flèches gauche et droite | Diminue ou augmente la charge. Revenir au centre conserve le réglage. |
| Échap | Quitte la session. |

## Marée inverse

La stratégie est le point d’entrée de la campagne. Les trois commandes ouvrent la même sauvegarde pour une graine donnée. Une partie commence en pause. On peut donner ses ordres avant de lancer la première offensive.

| Commande | Objectif |
|---|---|
| `run.bat strategie` | Gérer la concession et détruire le QG rouge |
| `run.bat marche` | Parcourir la colonie à pied, réveiller les temples et les relais |
| `run.bat tactique` | Ouvrir le plateau intérieur de la mission |

La graine par défaut est 1993. Avec `run.bat strategie 42` puis `run.bat marche 42`, on joue sur la même autre campagne. À la fermeture normale, la sauvegarde est écrite dans `build/bin/maree-42.sav`. Conserver ce fichier avant de supprimer le dossier build. Les modèles, les matériaux, les signaux sonores et les caractères du panneau sont générés par le programme.

**Recentrage.** Au lancement, au clic du stick gauche ou via **Y → Recentrer**, prendre la position habituelle de jeu et regarder droit devant soi. Le décompte « 3, 2, 1, SNAP » reste dans le champ de vision. La voix Windows le lit sur la sortie par défaut. Si la synthèse vocale est indisponible, une tonalité accompagne chaque étape. Au SNAP, le milieu des deux yeux et l’orientation du casque deviennent la référence commune aux yeux et à la visée. Le roulis et l’inclinaison de la tête au repos sont compensés. Le suivi normal reprend depuis cette pose. Une perte de suivi pendant le décompte le fait recommencer. Le recentrage système du repère local OpenXR relance aussi cette séquence.

**Y** ou le pictogramme Menu à côté de la carte ouvre le menu. Viser de la main droite et relâcher la gâchette sur le bouton. **B** revient à la page précédente. **Y** revient directement au jeu. **Quitter** enregistre la partie et les réglages puis ferme la session.

### Confort

Les commandes sont à droite, la carte et les pictogrammes à gauche. Le vide entre les panneaux laisse passer la visée. Le fond est translucide, les chiffres et les icônes restent opaques.

- **Menu → Confort** règle la distance Z du menu et du HUD de 82 à 150 cm, le décalage latéral X, la hauteur Y et l’opacité des fonds. Les coins turquoise indiquent la position du HUD. Maintenir **A** pour prévisualiser le HUD entier.
- **Vers siège** règle séparément le point de vue dans le monde et le cockpit. Z positif recule la vue, X positif la décale vers la droite et Y positif la relève. Le décompte de recentrage conserve ces réglages.
- Les pages de confort restent devant le joueur pendant le réglage. Glisser à la gâchette ou viser une ligne et incliner le stick droit horizontalement pour ajuster par petits pas. **Défauts** réinitialise la page affichée. Le fichier local `build/bin/maree-interface.cfg` conserve les réglages pour toutes les concessions à la fermeture normale.

### Options visuelles

**Menu → Options** fige la scène pendant la comparaison. Maintenir **X** pour voir le rendu d’origine ou **A** pour voir les réglages choisis, sans le panneau. Relâcher pour reprendre les ajustements. Les changements sont immédiats. La sélection stéréo MG2 reste à 1,1 pixel.

| Curseur | Origine | Détail à observer |
|---|---|---|
| Ombres | Nettes | Sur le sol éclairé, les bords des ombres deviennent plus doux avec 4, 8 ou 12 rayons. |
| Reflets | 60 m | La portée sur le métal et l’opale va jusqu’à 220 m. Les deux derniers niveaux adoucissent aussi les reflets proches sur le fer et le cuivre. |
| Eau | Vagues | Les niveaux suivants ajoutent les rides à la surface, l’écume au rivage puis les dessins lumineux des caustiques sur le fond. |
| Verre | 6 couches | De 2 à 10 intersections successives pour traverser les vitres, les dômes, l’eau et les effets superposés. |

Essayer un seul curseur à la fois dans une vue où la matière est présente. Les ombres douces et les reflets satinés demandent des rayons supplémentaires. Les gains et les coûts dépendent de ce que regarde le joueur.

### Concession

La table fait face au joueur avec une plongée de 55°. Le suivi des yeux reste celui d’OpenXR. Turquoise désigne la colonie, rouge désigne l’adversaire, or désigne le minerai. Le premier convoi travaille automatiquement.

- **X** lance ou suspend la stratégie. La commande Lancer du panneau fait la même chose.
- **Stick gauche** déplace la table. La prise droite permet de l’agripper et de la tirer. Pointer la carte déplace directement le centre de la table. **QG** ramène la vue à la base. Le stick droit tourne et zoome. Maintenir la gâchette gauche et pousser le stick droit verticalement règle la plongée de 25° à 90° sur les deux tables. Le recentrage rétablit 55° et conserve le secteur observé en stratégie. Les sticks ont une zone morte de 24 %.
- **Gâchette droite** sélectionne une unité. Pointer ensuite une destination ou une cible ennemie. Glisser depuis une unité donne un ordre en un geste. Glisser depuis le sol trace une sélection rectangulaire. Donner un ordre de déplacement à un bâtiment de production règle son point de rassemblement.
- **A** sélectionne toute l’armée. **B** annule le placement ou la sélection. Après victoire ou défaite, A recommence la concession active.
- **Mémo** enregistre la sélection. **Groupe** la rappelle. Maintenir la prise droite en choisissant Groupe passe au groupe suivant parmi quatre.
- Déposer un bâtiment depuis le panneau ou cliquer son bouton puis le terrain. Un emplacement valide se trouve sur terrain sec à moins de 27 mètres d’un bâtiment alimenté. La construction prend six secondes. Une rupture de liaison coupe les bâtiments isolés. Les accumulateurs déchargent jusqu’à 30 unités de puissance chacun.
- Une caserne forme des gardes. Une usine produit blindés et mortiers. Un hangar produit des drones. La raffinerie construit des bennes. Les unités sortent automatiquement de la file. Les bennes ramènent le minerai ou récupèrent les épaves. Pour réparer, choisir Réparer puis viser l’allié endommagé.
- L’adversaire produit des renforts et lance sa première offensive après 75 secondes de simulation. Les dômes absorbent les impacts dans un rayon de 16 mètres. Les mortiers peuvent tirer au-delà de la portée des tours.

### Planète et persistance

**Y puis Planète** affiche les quatre directions et les coordonnées de la concession. Les touches +100 et -100 règlent le chargement de minerai à emporter. Choisir une direction pour partir, ou Origine pour retourner à la première colonie. La destination est créée à la première visite. Les concessions déjà visitées sont marquées Colonie. Chaque concession offre une grille de 441 par 441 centres espacés de 6 mètres, soit 2 640 mètres d’un bord de la grille à l’autre. La campagne réutilise le relief de base de sa graine. L’amplitude, la distribution des gisements, la végétation, les machines et les salles varient selon les coordonnées.

La navigation entre concessions se fait par la carte. Si la stratégie est lancée, le temps continue à pied et en vol de surface. Le menu, la tactique, la mine et les concessions absentes suspendent la bataille. Pour explorer à son rythme, mettre la stratégie en pause avant de descendre. Les visites, l’état des machines, les unités, les ordres, les chantiers, les stocks et la mission tactique active de chaque concession restent en mémoire jusqu’à la sauvegarde. Partir avec du minerai le déduit de la concession d’origine.

### La concession à pied et en navette

Le pictogramme **Pied** à côté de la carte descend de la table dans la concession. Si un allié est sélectionné, on apparaît à proximité. Sinon on retrouve sa dernière position à pied. Le pictogramme devient **Table** et ramène à la stratégie au même endroit.

La navette se pilote uniquement après avoir embarqué à pied. Sur la carte locale de 312 m de côté, le losange or indique la navette et reste au bord de la carte si elle est plus loin. Suivre la distance sous la carte puis appuyer sur **B** à moins de six mètres. Le pictogramme du cockpit reprend l’action contextuelle de B pour se poser ou franchir le puits. Quitter le pilotage par le menu gare automatiquement la navette sur une zone dégagée à proximité ou, en pleine mer, à la base.

- À pied, le stick gauche déplace, le droit fait pivoter. **A** permet de courir. La gâchette gauche aide à monter sur une construction et la prise droite permet de plonger. Viser les cristaux et presser la gâchette droite dans un rayon de huit mètres.
- Les trois temples du centre provoquent ensemble une éclipse de trois minutes. L’eau se retire et les bancs lumineux s’élèvent au-dessus des ruines. Les 24 relais extérieurs se reconnaissent à leurs trois couronnes et aux bancs volants. Chaque relais réactivé donne 180 unités de minerai et 25 MW. Il permet d’établir un réseau à 27 m du pylône, même loin du QG.
- En vol, stick gauche pour les translations, stick droit pour le lacet et le tangage. Maintenir la prise gauche pour le roulis. Gâchette gauche pour monter, prise droite pour descendre. **A** accélère en consommant de l’énergie. **X** alterne freinage automatique et inertie. La gâchette droite attaque les rouges ou extrait du minerai des filons et des épaves. Les défenses rouges ripostent. **B** lance la pose assistée sur terrain sec puis rend la main au marcheur. Une seconde pression pendant l’approche l’annule.
- Près de l’anneau violet au nord de l’aire de départ, **B** plonge dans le puits. **B** ramène à la surface et conserve la progression souterraine. Les 2 048 sections couvrent 110 592 m. Détruire un rotor ou un drone rapporte 20 unités de minerai et restaure une partie de la coque. Une destruction renvoie au dernier palier de 1 080 m.

### Les Faucheurs

Les Faucheurs remontent par le puits pour détourner le flux des temples. Les équipements de la salle indiquent ce que la colonie risque de perdre. Sélectionner un bâtiment allié terminé puis **Y → Tactique**. La concession disparaît pendant l’intervention. Une mission en cours est conservée par concession. En l’absence de choix, la raffinerie la plus proche est prioritaire. Après extraction ou défaite, sélectionner un autre bâtiment sur la table pour changer de mission.

| Site | Opération | Effet de l’extraction |
|---|---|---|
| Raffinerie | Récupérer le noyau | 450 unités de minerai et 80 s d’éclipse |
| Centrale | Stabiliser le flux | 180 s d’éclipse |
| Caserne | Sauver la garde | Un garde en renfort |
| Usine | Reprendre la forge | Un blindé en renfort |
| Hangar | Libérer le drone | Un drone en renfort |
| QG | Sauver les codes | Prochaine offensive retardée de 75 s |

Chaque succès répare le bâtiment et rapporte 150 unités de minerai, portées à 450 dans la raffinerie. Les renforts rejoignent la file de production du site. Sur le plateau, utiliser le stick gauche pour se déplacer, le droit pour pivoter et zoomer. Choisir un membre puis une action. Un déplacement coûte un point par case. Le tireur pénètre mieux les obstacles et le médecin soigne davantage. Les caisses et les vitres se brisent. Les vannes libèrent vapeur et eau. Couper le courant réduit la portée ennemie. Veille permet une réaction pendant le tour adverse. **X** termine le tour.

Utiliser **Usage** à côté de la balise dorée, rejoindre les chevrons du bord sud puis appliquer **Usage** sur chaque membre à évacuer. Au moins un membre doit sortir avec l’objectif acquis.

Les Faucheurs évaluent les tirs et les déplacements de trois cases au plus en tenant compte des blessés, de la visibilité, des abris, du feu, de l’eau et du terminal. Sur 100 créneaux de décision, 62 privilégient le meilleur score. Les autres choisissent parmi les options moins bien classées quand il y en a. Une même mission reproduit les mêmes choix à situation identique. Cette règle porte sur les décisions tactiques. Elle laisse les dégâts et les conditions de victoire inchangés.

### Mesure reproductible

Après configuration, les deux cibles suivantes sont indépendantes du casque. Elles ne sont pas construites au lancement du jeu.

```bat
cmake --build build --config Release --target MareeLogic MareeMeasure --parallel
build\Release\MareeLogic.exe
build\Release\MareeMeasure.exe
```

MareeLogic exerce 50 graines, les entrées synthétiques, l’économie, les conséquences inter-échelles, les transferts, la restauration et les conditions de fin. MareeMeasure chronomètre la préparation initiale du catalogue puis la simulation, le panneau CPU et la préparation des instances MG2. Les séries couvrent la stratégie, la marche, le vol de surface, le puits, la tactique, les retours entre plateaux et une bataille avec 1 000 combattants supplémentaires. Les 61 premières images de chaque série sont écartées. La simulation est alimentée par des dates synthétiques espacées de 1/72 s. Le programme tourne aussi vite que le processeur le permet. Le chronomètre exclut OpenXR, les commandes DX12, l’audio et le GPU.

Sur le poste VR, chaque lancement de Marée remplace `build/bin/maree-cpu.csv`. Les colonnes donnent médiane, 95e percentile et maximum en millisecondes sur des groupes de 72 images ou moins. Le mode vaut 0 pour la stratégie, 1 pour la marche, 2 pour le vol et 3 pour le tactique. Le bloc play mesure entrées, jeu, HUD et caméras. Acquire mesure les attentes du swapchain. Draw va jusqu’à la soumission DX12 et inclut les attentes de réutilisation des buffers. Interval sépare deux soumissions successives, attente de la prochaine image OpenXR comprise. Ces mesures côté application ne donnent pas le temps GPU isolé.

Le coût visuel est piloté par la sélection stéréo MG2 à 1,1 pixel. La stratégie calcule les événements par pas de 50 ms et interpole les trajets horodatés. MT2 module la publication des poses selon la distance, l’angle de vue, la vitesse et l’importance de l’unité. Ce réglage ne change ni les dégâts ni les stocks. Les gestes, la caméra et le pilotage suivent chaque image. Le shader évalue les matériaux sur la géométrie, trace les ombres et les reflets et traverse par défaut jusqu’à six intersections successives. Le son est synthétisé en stéréo sur la sortie Windows par défaut.

## Lire les mesures

| Indicateur | Ce que Torque mesure |
| --- | --- |
| TRI. SOURCE | Somme des triangles des modèles d’origine pour toutes les instances présentes. |
| TRI. MG2 | Somme des triangles des coupes retenues dans les structures de ray tracing, même masquées. |
| TRI. VISIBLES VR | Triangles distincts atteints par les rayons primaires des deux yeux réunis, hors HUD. La clé réunit instance, cluster et primitive. Un triangle commun aux deux yeux compte une fois. Le signe >= indique une borne inférieure si la table de comptage sature. |
| GPU | Moyenne lissée du temps GPU entre le début du travail MG2 et la fin du retour de visibilité, hors images de recensement. |
| IPS | Cadence lissée des images produites par l’application. Le compositeur peut en présenter une quantité différente. |

Chacun des douze intervalles du curseur double le nombre cible d’orbites. Une orbite ajoute 256 instances. La montée et la descente admettent ou retirent jusqu’à 32 orbites par image. Les emplacements libérés deviennent réutilisables après la fin des commandes GPU. La capacité maximale allouée reste en mémoire pendant la session.

Le recensement a lieu deux fois par seconde. Le lancement suivant de Torque remplace `build/bin/torque.csv`. Sauvegarder ce relevé avant de changer de version. La colonne gpu_sample_ms inclut le travail du recensement. Les valeurs lissées décrivent le fonctionnement récent. Le compteur de triangles visibles dépend de la résolution et du cadrage.

## Comparer deux versions

Garder le même casque, pilote, champ de vision, éclairage, taille de rendu et seuil de 1,1 pixel. Une fois le chargement stabilisé, relever 30 secondes à chaque position de 0, 25, 50, 75 et 100 %, puis redescendre. Refaire le trajet en tournant la tête puis en revenant au centre. Examiner aussi les transitions, l’occlusion et les écarts entre les yeux. Un gain exploitable conserve la qualité de l’image et se reproduit sur une scène de jeu. Publier les mesures et le changement réutilisable séparément du décor de Torque.

## Repartir du cœur

Dans le premier commit, remplacer le contenu de `CreateScene` dans `Cube.h`. `Scene::models` reçoit des maillages opaques indexés, avec normales et couleurs linéaires. `Place` crée une instance permanente. `Distribute` reçoit un espacement, une échelle maximale et une fonction de peuplement en coordonnées planétaires. Cette fonction peut s’exécuter sur un autre fil et doit donner le même résultat au retour sur une page. Elle renvoie une pose ou une absence.

`Scene::surface` accepte une couleur et un relief radial optionnel. La surface adaptative et les objets MG2 partagent la profondeur stéréo. La surface est triangulée côté CPU. La branche ne contient aucune carte terrestre. Le catalogue accepte 32 modèles partagés et la structure DXR adresse 16 777 216 emplacements à la fois, remplissage compris.

MT2 conserve la cadence de publication de 24 Hz utilisée pour les traces. Le rendu et le suivi du casque restent pilotés par OpenXR. MS2 reste une étude sur les indices sonores suffisants pour reconnaître un environnement.
