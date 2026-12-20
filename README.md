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
