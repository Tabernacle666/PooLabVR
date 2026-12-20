# OASIS · Torque

**Invariant de Torque — augmenter la richesse visuelle que les deux yeux peuvent recevoir à cadence constante.** À 72 Hz, le budget par image stéréo est de 13,89 ms. On compare à résolution, point de vue et erreur projetée identiques.

[Le cœur seul, cube inclus](https://github.com/Tabernacle666/PooLabVR/tree/e6013337336383c654c7db611d773ebe2376f53a) est le premier commit de cette branche indépendante. Il contient 226 372 octets de fichiers. Il ne consulte aucune autre branche. Garder une copie locale du ZIP pour pouvoir repartir sans GitHub OASIS. Le premier lancement utilise encore les serveurs publics des fournisseurs.

## Démarrage

Utiliser un dossier dédié, Windows x64, Visual Studio avec C++ et SDK Windows, CMake 3.24 ou plus récent, un pilote NVIDIA avec CLAS et PTLAS, et un casque connecté au runtime OpenXR actif. Le premier lancement télécharge et vérifie les versions fixées de meshoptimizer, OpenXR, NVAPI, Agility SDK et DXC. Le répertoire build conserve les dépendances.

| Commande | Résultat |
| --- | --- |
| `run.bat` | Un cube de 36 cm, un tour en 24 s. Aucun HUD. |
| `run.bat torque` | Un astrolabe animé et des orbites de sphères et d’anneaux, avec un HUD fixe. |
| Stick horizontal Touch ou flèches gauche et droite | Diminue ou augmente la charge. Revenir au centre conserve le réglage. |
| Échap | Quitte la session. |

## Marée inverse

La stratégie est le point d’entrée de la campagne. Les quatre commandes ouvrent la même sauvegarde pour une graine donnée. Une partie commence en pause. On peut donner ses ordres avant de lancer la première offensive.

| Commande | Objectif |
|---|---|
| `run.bat strategie` | Gérer la concession et détruire le QG rouge |
| `run.bat marche` | Activer les trois temples pour provoquer une éclipse |
| `run.bat vol` | Franchir les 2 048 sections de mine et rapporter du minerai |
| `run.bat tactique` | Récupérer le noyau de la raffinerie et extraire l’équipe |

La graine par défaut est 1993. Avec `run.bat strategie 42` puis `run.bat vol 42`, on joue sur la même autre campagne. À la fermeture normale, la sauvegarde est écrite dans `build/bin/maree-42.sav`. Conserver ce fichier avant de supprimer le dossier build. Les modèles, les matériaux, les signaux sonores et les caractères du panneau sont générés par le programme.

**Y** ouvre le menu des échelles. Viser de la main droite et presser puis relâcher la gâchette droite. Le bouton **Recentrer** reprend la position du casque et replace la table au QG, le marcheur sur la rive ou les axes du vaisseau au neutre. **Quitter** termine la session. Une perte de focus suspend les commandes.

### Concession

La table fait face au joueur avec une plongée de 55°. Le suivi des yeux reste celui d’OpenXR. Turquoise désigne la colonie, rouge désigne l’adversaire, or désigne le minerai. Le premier convoi travaille automatiquement.

- **X** lance ou suspend la stratégie. La commande Lancer du panneau fait la même chose.
- **Stick gauche** déplace la table. La prise droite permet de l’agripper et de la tirer. Le radar déplace directement le centre. Le stick droit tourne et zoome. Les sticks ont une zone morte de 24 %.
- **Gâchette droite** sélectionne une unité. Pointer ensuite une destination ou une cible ennemie. Glisser depuis une unité donne un ordre en un geste. Glisser depuis le sol trace une sélection rectangulaire. Donner un ordre de déplacement à un bâtiment de production règle son point de rassemblement.
- **A** sélectionne toute l’armée. **B** annule le placement ou la sélection. Après victoire ou défaite, A recommence la concession active.
- **Mémo** enregistre la sélection. **Groupe** la rappelle. Maintenir la prise droite en choisissant Groupe passe au groupe suivant parmi quatre.
- Déposer un bâtiment depuis le panneau ou cliquer son bouton puis le terrain. Un emplacement valide se trouve sur terrain sec à moins de 27 mètres d’un bâtiment alimenté. La construction prend six secondes. Une rupture de liaison coupe les bâtiments isolés. Les accumulateurs déchargent jusqu’à 30 unités de puissance chacun.
- Une caserne forme des gardes. Une usine produit blindés et mortiers. Un hangar produit des drones. La raffinerie construit des bennes. Les unités sortent automatiquement de la file. Les bennes ramènent le minerai ou récupèrent les épaves. Pour réparer, choisir Réparer puis viser l’allié endommagé.
- L’adversaire produit des renforts et lance sa première offensive après 75 secondes de simulation. Les dômes absorbent les impacts dans un rayon de 16 mètres. Les mortiers peuvent tirer au-delà de la portée des tours.

### Planète et persistance

**Y puis Planète** affiche les quatre directions et les coordonnées de la concession. Les touches +100 et -100 règlent le chargement de minerai à emporter. Choisir une direction pour partir, ou Origine pour retourner à la première colonie. La destination est créée à la première visite. Les concessions déjà visitées sont marquées Colonie. Chaque concession offre une grille de 45 par 45 centres espacés de 6 mètres, soit 264 mètres d’un bord de la grille à l’autre. La campagne réutilise le relief de base de sa graine. L’amplitude, la distribution des gisements, la végétation, les machines et les salles varient selon les coordonnées.

La navigation entre concessions se fait par la carte. La stratégie reste suspendue dans les autres échelles et les concessions absentes. Les visites, l’état des machines, les unités, les ordres, les chantiers, les stocks et la mission tactique active de chaque concession restent en mémoire jusqu’à la sauvegarde. Partir avec du minerai le déduit de la concession d’origine.

### Marche

Sans sélection, le départ se fait sur la rive. Avec un allié sélectionné, passer de la stratégie à Marche place le marcheur près de lui si le terrain est sec. Utiliser le stick gauche pour marcher, le droit pour pivoter, A pour courir, la gâchette gauche pour monter sur les constructions et la prise droite pour plonger. Les cristaux surmontés d’un anneau signalent les temples. À moins de huit mètres, presser la gâchette droite. Le troisième temple déclenche trois minutes d’éclipse. Le niveau d’eau s’abaisse pendant que les bancs lumineux montent. Le marcheur peut observer les ruines exposées et les bâtiments de sa propre colonie.

### Vol

Le stick gauche commande la translation horizontale et le droit le lacet et le tangage. Maintenir B et déplacer le stick droit pour le roulis. Gâchette gauche pour monter, prise droite pour descendre. A consomme de l’énergie pour accélérer. X bascule entre freinage automatique et inertie. Le panneau permet de rétablir l’horizon et d’annuler la vitesse. Viser et tirer avec la gâchette droite. Les cinq aiguilles suivent la coque, l’énergie, la vitesse, la chaleur et la progression. La longueur axiale est de 110 592 mètres. Détruire un rotor ou un drone rapporte 20 unités de minerai et restaure une partie de la coque. Une destruction renvoie au dernier palier de 1 080 mètres.

### Incident

Sélectionner une raffinerie avant de passer en Tactique pour choisir le site. À défaut, la mission utilise la raffinerie alliée la plus proche de la table. L’intérieur apparaît en coupe au-dessus de son emplacement. Une seule mission est conservée par concession. Sélectionner un autre site remplace cette mission.

Choisir un membre de l’équipe puis son action. Le déplacement coûte un point par case. Le tireur pénètre mieux les obstacles et le médecin soigne davantage. Les caisses et vitres se brisent. Les vannes produisent vapeur et eau, le panneau électrique réduit la portée ennemie. Veille permet une réaction pendant le tour adverse. X termine le tour. Utiliser Usage contre la balise dorée puis rejoindre le bord sud marqué en turquoise et utiliser Usage sur chaque membre à évacuer. Une extraction réussie rapporte 450 unités de minerai et déclenche une éclipse de 80 secondes.

### Mesure reproductible

Après configuration, les deux cibles suivantes sont indépendantes du casque. Elles ne sont pas construites au lancement du jeu.

```bat
cmake --build build --config Release --target MareeLogic MareeMeasure --parallel
build\Release\MareeLogic.exe
build\Release\MareeMeasure.exe
```

MareeLogic exerce 50 graines, les entrées synthétiques, l’économie, les conséquences inter-échelles, les transferts, la restauration et les conditions de fin. MareeMeasure chronomètre la préparation initiale du catalogue puis la simulation, le panneau CPU et la préparation des instances MG2. Les séries sont stratégie, marche, vol, tactique, puis bataille avec 1 000 combattants supplémentaires. Les 61 premières images de chaque série sont écartées. La simulation est alimentée par des dates synthétiques espacées de 1/72 s. Le programme tourne aussi vite que le processeur le permet. Le chronomètre exclut OpenXR, les commandes DX12, l’audio et le GPU.

Sur le poste VR, chaque lancement de Marée remplace `build/bin/maree-cpu.csv`. Les colonnes donnent médiane, 95e percentile et maximum en millisecondes sur des groupes de 72 images ou moins. Le mode vaut 0 pour la stratégie, 1 pour la marche, 2 pour le vol et 3 pour le tactique. Le bloc play mesure entrées, jeu, HUD et caméras. Acquire mesure les attentes du swapchain. Draw va jusqu’à la soumission DX12 et inclut les attentes de réutilisation des buffers. Interval sépare deux soumissions successives, attente de la prochaine image OpenXR comprise. Ces mesures côté application ne donnent pas le temps GPU isolé.

Le coût visuel est piloté par la sélection stéréo MG2 à 1,1 pixel. La stratégie calcule les événements par pas de 50 ms et interpole les trajets horodatés. MT2 module la publication des poses selon la distance, l’angle de vue, la vitesse et l’importance de l’unité. Ce réglage ne change ni les dégâts ni les stocks. Les gestes, la caméra et le pilotage suivent chaque image. Le shader évalue les matériaux sur la géométrie, trace les ombres et les reflets et traverse jusqu’à six intersections successives. Le son est synthétisé en stéréo sur la sortie Windows par défaut.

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
