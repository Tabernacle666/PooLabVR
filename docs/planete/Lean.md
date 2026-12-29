# Planète Lean · Comparaison des variantes World50

Lancer **Planète Lean** dans Intégration avec le parcours habituel de compilation et de jeu VR solo. La Terre démarre en main, sur le globe historique. Le comparateur de surface occupe le premier écran du poignet.

| Commande | Action |
| --- | --- |
| Manette PC, LB ou RB | Surface précédente ou suivante |
| Manette PC, X | Masquer ou réafficher la page de comparaison |
| Quest, A lorsque la Terre est en main | Surface suivante |
| ORBIT, main droite vide | Maintenir SELECT et incliner le stick horizontalement pour changer de surface. AUX quitte la page ou la rappelle depuis la racine. |
| Croix directionnelle | Visites et catégories habituelles |

La liste défile sur trois lignes. Le compteur donne la position dans la liste entière. La ligne encadrée est active et la flèche signale une demande en attente. Le panneau de droite donne la taille de la version choisie et le gain par rapport à la référence, sols compris. Une valeur négative indique une archive plus grosse. Une erreur de décodage isole la version concernée et ramène le joueur sur Legacy. Les blocs lus sont cumulés depuis le démarrage et comptent les décodages hors cache.

## Val-Jalbert · 1 km de chaque côté de la chute Ouiatchouan

Après **Pull → Compiler**, le producteur local lit le catalogue de World50 et les données vectorielles incluses dans la recette. Il publie une seule archive `.oasis-local/world50/variants/valjalbert/<empreinte>/world50-valjalbert.gpu`. Les deux entrées apparaissent ensemble après vérification. Aucune installation SIG ni connexion aux serveurs du Québec sur le PC de jeu.

- **VALJ BERGES** prolonge la pente mesurée sur le premier mètre de rive.
- **VALJ LIDAR** utilise les altitudes témoins aux mêmes sommets. Les deux vues partagent le chenal, les triangles, l'éclairage et les coordonnées. La taille affichée comprend les deux surfaces.
- **A sur le globe** avance dans le cycle. **LB et RB** permettent les allers-retours. L'entrée dans le tronçon lance le cadrage de la chute. Passer directement d'une vue à l'autre conserve le cadrage. À pied, la hauteur suit le changement de sol.
- **Deux mains** pour rapprocher ou tourner. Dans ces deux vues, relâcher laisse le terrain en main à cette échelle. Pousser ensuite le stick gauche en avant pour descendre sur le point choisi. La croix directionnelle recentre le tronçon. Le menu de retour au globe le recadre aussi.
- Le poignet indique la distance horizontale interpolée à la rive sous le joueur. Sur l'eau, il donne la distance vers la terre. Au-delà du maillage, il indique **HORS TRONCON**. Le vide est traversable, la marche y conserve l'altitude sans collision avec World50.

### Ce que mesure le test

L'axe RH_L suit la route Horton de la GRHQ-HR au voisinage du repère de chute. On projette ce repère sur la ligne orientée et on coupe à ±1 000 m de chaînage en Lambert Québec. Le polygone RH_S fixe les rives. Les sections de début et de fin ne servent jamais à prédire une pente. Le diamètre du plus grand disque inscrit dans le chenal découpé donne la largeur de test de chaque côté, ici environ 53,3 m. Ce choix ne présume aucune distance de fidélité.

Les hauteurs proviennent du MNT LiDAR de 2025, au pas de 1 m, avec interpolation bilinéaire. La limite de l'eau provient du polygone cartographié, dont la mise à jour locale date de 2017. La surface bleue représente le relief dans ce polygone. Il ne s'agit ni d'une bathymétrie, ni d'une simulation de débit ou de chute libre. Les triangulations sont contraintes aux rives. Les échantillons de terre s'espacent avec la distance au bord. Les deux vues ont la même résolution locale.

Le prédicteur échantillonne la rive et le point situé un mètre vers la terre. Son voisinage grandit avec la distance à la rive. Les normales orientées vers le point à prévoir pondèrent les contributions. Plusieurs bras d'un méandre peuvent ainsi contribuer sans raccord brutal. La référence indépendante est lue après ce calcul. Le jeu utilise la sphère habituelle avec une origine locale en double précision. Les autres surfaces restent invisibles. La simulation générale de Lean continue en arrière-plan.

Les écarts verticaux absolus concernent les sommets secs, sans pondération par aire. Le premier mètre est exclu. Ces valeurs ne donnent pas le seuil de perception en VR.

| Distance à la rive | Médiane | 90e centile |
| --- | ---: | ---: |
| 1 à 2 m | 0,04 m | 0,25 m |
| 2 à 4 m | 0,24 m | 1,43 m |
| 4 à 8 m | 0,99 m | 4,31 m |
| 8 à 16 m | 3,06 m | 8,66 m |
| 16 à 32 m | 5,94 m | 14,37 m |
| 32 à 53,3 m | 9,02 m | 25,23 m |

### Reproduction et provenance

Données modifiées par découpage, fusion, triangulation et extrapolation. © Gouvernement du Québec, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). [GRHQ-HR](https://www.donneesquebec.ca/recherche/dataset/geobase-du-reseau-hydrographique-du-quebec-a-haute-resolution-grhq-hr), unité 06AH, et [MNT LiDAR](https://www.donneesquebec.ca/recherche/dataset/donnees-lidar-du-quebec), tuiles 2025 7216_4839 et 7237_4838. Repère initial de la [chute Ouiatchouan](https://www.openstreetmap.org/node/5067067748), © contributeurs OpenStreetMap, [ODbL](https://www.openstreetmap.org/copyright). Le repère sert à chercher le tronçon.

Pour régénérer l'extrait hors jeu avec les bibliothèques SIG indiquées dans le script, exécuter `python tools/hydro_survey.py cache reach.xz`. Le jeu n'exécute que la recette Python standard. Pour un autre site, fournir le paquet et les tuiles correspondants, le repère et la demi-longueur. L'importateur actuel demande une route continue et un polygone d'eau couvrant l'axe. Il rejette une couverture incomplète. Les réseaux sans polygone, les changements de schéma et la consolidation mondiale restent à traiter.

## World50Snake · crêtes et creux au pas de World50

Une fois les archives prêtes, le cycle est **5 500 m + 112 lieux → World50 → Spatial → World50Snake**. Les autres variantes disponibles suivent. Le jeu commence sur la grille historique avec les cartes de visite locales. Une nouvelle archive apparaît sans changer le choix actif, même si Spatial termine après Snake.

### Préparer le fichier

Faire **Pull → Compiler** dans Planète Lean. Dès que le `world50.gpu` local est disponible, le producteur travaille en arrière-plan, en lecture seule sur la source Z3. Il ne modifie ni cette source ni `world50-spatial.gpu`. Il écrit dans `jobs/snake/<empreinte>/output.part` et reprend les degrés déjà vérifiés après interruption. Un changement du catalogue source invalide la reprise, car une coupe peut traverser une frontière de degré.

Après contrôle, le fichier complet apparaît dans `.oasis-local/world50/variants/snake/<empreinte>/world50snake.gpu`. Les compilations suivantes réutilisent le résultat pour cette recette. On peut jouer pendant le travail. Le poignet propose **WORLD50SNAKE** dès la fin de l’indexation. Appuyer sur **A** avec la Terre en main ou utiliser **LB / RB**. L’expérience C1 à environ 6,18 km est retirée du cycle et des nouvelles fabrications. Ses archives existantes restent sur disque.

### Ce que représentent les lignes

Le réseau couvre la sphère de rayon 6 371 km. Les crêtes vont du gris au blanc et les creux du bleu au turquoise. La luminosité favorise les chaînes reliées de même signe à l’intérieur du degré. Les segments isolés restent présents. Une vallée peut être sèche. La couleur et le diamètre apparent du câble ne mesurent ni la présence ni la largeur d’un cours d’eau.

Le producteur examine chaque sommet de World50 à son pas natif nominal de **50 m**. Les diagonales sont plus longues et le pas est-ouest varie avec la latitude. Il lit aussi les bords des degrés voisins, y compris à l’antiméridien. Il écarte les observations à altitude zéro classées eau ou sans couverture, ce qui peut masquer de l’eau intérieure au niveau zéro. Les zones absentes restent vides.

Sur chacun des quatre axes, il vérifie les deux flancs et la coupe voisine. Il choisit la direction la mieux étayée vers une cime ou un creux. Un col peut porter les deux signes. Chaque segment conserve son origine sur la grille, sa direction, sa polarité, la classe eau à l’origine, les cinq hauteurs de la coupe transversale et la hauteur à l’arrivée. La comparaison entre une courbe quadratique et deux paliers distingue une pente continue d’un cran. Une coupe incomplète reste signalée. `Snake::Section` expose le profil orienté pour une future extrusion.

### Lecture en jeu

L’archive vectorielle `OASW50N1` contient un répertoire par degré, des blocs de 128 × 128 échantillons avec CRC, des aperçus et les segments en coordonnées différentielles. Chaque degré porte l’empreinte du degré Z3 correspondant. Le lecteur mappe le fichier en lecture seule et conserve une ligne représentative par bloc occupé. Un travailleur charge le détail visible selon les deux yeux et le budget en pixels de MG2. Les aperçus sélectionnent des lignes du réseau déjà calculé. Quand un pas devient discernable, le lecteur décode les segments individuels avec les deux altitudes.

Le poignet affiche le nombre de segments et la taille du fichier vectoriel. Le sol, les contacts et la navigation utilisent toujours World50. Une comparaison du poids des lignes seules avec une planète jouable complète ne permet donc pas de conclure à un rapport de compression du terrain.

Les essais `tools/test_world50_snake.py` et `tools/test_world50_snake.cpp` vérifient deux lignes de signes opposés distantes d’un seul pas, la traversée de ±180°, les quatre modes Z3, la reprise, le contrôle d’intégrité et le cycle en lecture progressive. `tools/test_world50_snake_visits.cpp` vérifie les altitudes au centre des 112 cartes et les profils extraits de leurs échantillons. Ces essais sur processeur ne mesurent ni la taille de l’archive mondiale ni la cadence en VR.

## Retrouver les versions

Les Pull conservent leur fonctionnement habituel. La prochaine compilation de Lean parcourt les recettes déclarées dans l’historique local de la branche, y compris les révisions intermédiaires du premier parent. Chaque contenu distinct du répertoire d’une équipe est identifié par son empreinte Git. Une modification du jeu en dehors de ce répertoire ne déclenche aucune nouvelle fabrication de cette variante.

Dans `.oasis-local/world50/`, le fichier **catalogue.json** associe les recettes à leur premier commit, leur empreinte et leur sortie prévue. Une entrée au catalogue ne signifie pas que la fabrication est terminée. Les archives prêtes apparaissent au poignet.

| Emplacement | Contenu |
| --- | --- |
| `world50.gpu` et `world50-spatial.gpu` | Référence et Spatial historiques, conservées sur place |
| `jobs/<équipe>/<empreinte>/recipe.zip` | Sources de la recette à cette révision |
| `jobs/<équipe>/<empreinte>/output.part` | Fabrication inachevée, réservée au producteur |
| `variants/<équipe>/<empreinte>/<fichier>` | Version publiée, même si une autre version porte exactement le même nom |
| `catalogue-errors.log` et `jobs/<équipe>/<empreinte>/error.log` | Déclarations invalides et erreurs de fabrication |

Le lecteur surveille aussi le dossier `variants` des dépôts voisins `OASIS-*` sous le même parent. Il ouvre leurs archives sur place en lecture partagée. Aucun programme de ces répertoires de données n’est chargé. Pour une archive fabriquée indépendamment, publier le fichier complet dans `.oasis-local/world50/variants/` par renommage depuis un emplacement de travail extérieur à ce dossier. Chaque version doit avoir un chemin distinct. Les archives ouvertes restent immuables pour toute la séance.

## Contrat pour les équipes

Pour enregistrer une fabrication automatique, livrer dans **Planète Lean** un répertoire autonome `tools/world50_variants/<équipe>/`. L’identifiant utilise les minuscules ASCII, chiffres, tirets et traits de soulignement. Le fichier `recipe.json` engage la fabrication de la révision. Le publier avec `build.py` quand la recette est prête. Un exemple de déclaration est `{"output":"relief.delta"}`. L’extension est libre. Le code du répertoire est exécuté comme du code de compilation approuvé, y compris les versions intermédiaires. Conserver les dépendances de la recette dans ce répertoire.

La fonction Python `build(reader, partial, progress)` reçoit un flux binaire de la référence ouvert en lecture seule, un chemin Path où reprendre ou créer la sortie, puis une fonction de progression. Fermer les écritures avant de rendre la main. Appeler régulièrement `progress("PACK", tuiles_finies, tuiles_totales, octets_source_traites, octets_source_totaux)`. Employer `RESUME` pour la validation du travail partiel. Chaque appel permet la pause. Le producteur reste responsable de la reprise de son propre format et de ses contrôles de fidélité.

Le superviseur contrôle les empreintes, la couverture, les dimensions et le pied W50READY avant publication. Il ne conclut pas à l’identité visuelle de deux techniques. Le conteneur classique conserve son index de blocs de 128 × 128 et ses CRC. Le format global décrit ci-dessous rend cet index facultatif. Z2, Z3 et S1 sont déjà lus. Pour une compression de bloc inédite, ajouter un en-tête distinct et durable `src/core/world50_codecs/OASW50XX.h` par version de format. Remplacer XX par deux lettres majuscules ou chiffres libres. Le nom, la signature de huit octets et le namespace doivent correspondre. Le lecteur appelle la fonction suivante après validation de l’index et du CRC.

```cpp
namespace OASIS::OASW50XX {
inline void Decode(const uint8_t* payload, unsigned lengthA, unsigned lengthB,
                   unsigned width, unsigned height, WorldPixels& result);
}
```

Le corps doit écrire les hauteurs et les classes de couverture, ou lever une exception en cas d’erreur. Garder les anciens décodeurs dans la branche pour pouvoir comparer les versions précédentes. Une compilation enregistre automatiquement les nouveaux décodeurs. Une archive compatible ajoutée pendant la séance apparaît sans relancer le jeu.

Les commits qui ont précédé ce contrat n’ont pas enregistré de recettes par version. Leurs fichiers existants restent utilisables. Un Pull seul ne produit aucune archive et les données de plusieurs gigaoctets restent hors Git.

## Dictionnaires planétaires et instructions de placement partagées

La recette, son historique Git et le cycle de compilation restent les mêmes. Le format **W50DICT1** regroupe dans un seul fichier les motifs, les transformations, les dictionnaires d’instructions, les index et les données locales éventuelles. Le poids au poignet inclut l’ensemble. La structure interne de la zone globale appartient au codec. Elle peut contenir plusieurs tables et des références sur 64 bits. Chaque archive utilise sa propre vue mémoire en lecture seule.

Le lecteur demande toujours au décodeur une région de sortie de 128 × 128 points au maximum, avec les dimensions exactes aux bords. Les formes stockées peuvent couvrir plusieurs régions, franchir les limites des tuiles et être réutilisées sur plusieurs continents. Prévoir un accès direct à chaque région, même quand le premier appel concerne le dernier bloc de la planète.

| Option de GlobalWriter | Zone commune | Données dans chaque tuile |
| --- | --- | --- |
| `global_placements=False` | Dictionnaire commun à toutes les tuiles | Index de 12 octets par bloc, instructions locales et résidus éventuels. Les longueurs A et B sont des entiers non signés de 16 bits, A est positif. |
| `global_placements=True` | Dictionnaire et toutes les instructions de placement, regroupées librement | Uniquement l’en-tête géographique de 36 octets. Aucun index ni flux par bloc n’est imposé. |

### Écriture depuis build.py

Importer `GlobalWriter` depuis `world50_dictionary`. Le code suivant illustre la phase d’émission après construction du dictionnaire et choix de l’ordre des tuiles. Le flux du dictionnaire est positionné au début des données à intégrer. La signature `OASW50XX` est un exemple à remplacer par un identifiant libre.

```python
from world50_dictionary import GlobalWriter

def emit(partial, dictionary_stream, headers, progress, source_bytes):
    # headers contient les tuples HEADER obtenus avec world50_spatial.read_tile.
    with partial.open("w+b") as out:  # première création seulement
        writer = GlobalWriter(out, "OASW50XX", dictionary_stream, global_placements=True)
        for i, (header, consumed) in enumerate(headers, 1):
            writer.tile(header)
            progress("PACK", i, len(headers), consumed, source_bytes)
        writer.finish()
```

En mode indexé, passer à `writer.tile(header, payload)` l’index complet suivi des octets locaux. Changer éventuellement le sommet avec `peak=`. La construction des motifs et le contrôle de fidélité sont à la charge de la recette.

À la reprise, ouvrir la sortie privée en `r+b` et appeler `GlobalWriter.resume(out)` lorsque le dictionnaire est complet. Vérifier `writer.codec` et `writer.global_placements` puis reprendre à `writer.count` dans le même ordre. L’outil vérifie le dictionnaire, les tuiles entières et les CRC locaux. Il retire la dernière écriture incomplète ou le pied à régénérer. Une empreinte invalide déclenche une exception. Avant la fin de la construction du dictionnaire, conserver ses propres points de reprise dans le dossier du travail. Le paramètre optionnel `on_bytes` reçoit le nombre d’octets émis pendant la création, ou le nombre lu et le total lors de la reprise.

### Lecture

Ajouter `src/core/world50_codecs/global/OASW50XX.h` avec une signature unique parmi tous les codecs. CMake découvre ce fichier et produit le registre au prochain lancement de la compilation. Aucune modification du lanceur ou du chargeur n’est nécessaire.

```cpp
namespace OASIS::OASW50XX {
inline void Decode(const WorldBlockContext& ctx, const uint8_t* payload,
                   unsigned lengthA, unsigned lengthB,
                   unsigned width, unsigned height, WorldPixels& result);
}
```

- `ctx.dictionary.Size()` donne la taille de la zone globale. `ctx.dictionary.Slice(offset, length)` donne une vue bornée sans copie. Les décalages commencent à zéro dans le dictionnaire. Vérifier les calculs d’offset avant toute multiplication ou addition susceptible de déborder.
- `ctx.blockIndex` est le numéro global sur 64 bits à partir de zéro, dans l’ordre des tuiles du fichier. Dans une tuile, X varie en premier. `ctx.blockX` et `ctx.blockY` sont des indices locaux de bloc.
- `ctx.latitude` et `ctx.longitude` sont les coordonnées entières du coin sud-ouest. `ctx.tileWidth` et `ctx.tileHeight` donnent les dimensions en points.
- Lorsque `ctx.globalPlacements` est vrai, `payload` vaut `nullptr` et les deux longueurs valent zéro. Dans l’autre mode, le lecteur fournit le flux local après contrôle de son CRC.
- Remplir les deux tableaux de `WorldPixels` sur `width * height` éléments exactement. Lever une exception si une référence est invalide. Ne conserver aucun pointeur dans une variable globale partagée entre variantes.

### Format et contrôle

Les entiers sont en petit-boutiste. Le préfixe de 32 octets `<8s8sQII` contient W50DICT1, la signature du codec, la longueur en octets du dictionnaire, le mode 0 ou 1 puis le CRC32 du dictionnaire prolongé par les 28 premiers octets du préfixe. Viennent le dictionnaire, les tuiles, le CRC32 de leurs en-têtes concaténés puis le pied W50READY habituel. L’indexation lit le dictionnaire une fois en arrière-plan pour le vérifier. Le décodage utilise ensuite la vue du fichier mappé.

L’exemple exécutable `tools/test_world50_dictionary.py` et le décodeur d’essai `tools/tests/world50_dictionary/OASW50T9.h` couvrent les deux modes. Ils emploient des données synthétiques et ne créent aucune candidature en jeu.

## Suivi sur le PC

La fenêtre de Planète Visites est réutilisée sous le titre **Planète Lean • Spatial**. Elle démarre à la compilation si une préparation est nécessaire. Chaque étape affiche sa propre progression et son estimation du temps restant. La fabrication tient compte des octets de la référence déjà traités. La durée de relecture des tuiles conservées et les pauses sont exclues de la vitesse de compression.

La croix et Échap réduisent la fenêtre. Le bouton de pause permet de reprendre dans la même fenêtre. Le processus est indépendant d’Intégration. Si le processus lui-même a disparu, Intégration mis à jour relance la préparation grâce aux tickets de reprise propres à chaque fabrication. Une pause volontaire est conservée. La reprise utilise le convertisseur de la compilation initiale. Le jeu et le poignet restent utilisables pendant le travail.

## Fabrication historique de Spatial

La compilation de la cible de déploiement démarre un processus local de priorité basse. La fenêtre de jeu peut s'ouvrir pendant son travail. Le processus lit `../OASIS-PLANETE-VISITES/.oasis-local/world50/world50.gpu` avec GENERIC_READ et partage lecture, écriture et suppression. Le chemin peut être redirigé par OASIS_LEAN_SOURCE. Il ne prend aucun verrou du producteur de Visites. Seul le processus Spatial prend son propre verrou dans le dossier Lean.

1. Copier la référence Z3 dans `.oasis-local/world50/world50.gpu`. Le répertoire est propre à Lean. Une référence existante d'une autre origine doit être identique pour être adoptée.
2. Lire les blocs 128 × 128 et leurs bords partiels, vérifier les empreintes des tuiles et les CRC des blocs, inverser DEFLATE et la pyramide Z3 en entiers.
3. Prédire la hauteur du quatrième coin avec les trois voisins connus. Coder l'écart signé et la classe de couverture par fréquences locales adaptatives. Les voisinages de signe opposé partagent les mêmes compteurs. Les bords initiaux sont codés avec des voisins absents à zéro. Chaque bloc est indépendant.
4. Décoder le candidat et comparer les hauteurs et la couverture entières. Si le candidat ne réduit pas le poids, conserver le bloc Z3 original. Le marqueur de tuile OASW50S1 et une seconde longueur nulle indiquent un bloc Spatial. Une seconde longueur positive conserve les deux flux Z3 et leur étiquette.
5. Publier `.oasis-local/world50/world50-spatial.gpu` seulement après contrôle du catalogue et des tuiles. À la prochaine compilation, la copie et la conversion reprennent sur les fichiers partiels. Une autre génération de la source ne remplace jamais une référence publiée.

Pour World50 et Spatial seuls, prévoir au plus deux fois la taille de la source, hors outils et journaux. Prévoir en plus la place nécessaire aux archives Snake et aux autres variantes. L'original de Visites reste en place. Aucun téléchargement de géographie n'est exécuté. La construction standard d'OASIS garde ses dépendances NVIDIA.

## Portée

Legacy utilise la grille historique world.geo complétée par les 112 cartes de visite. World50 et Spatial partagent les règles de raccord, la simulation et la végétation OASIS. La bascule maintient la direction et la position géographique. À pied, la hauteur est ajustée au changement de sol. Le décodage des blocs spécifiques à Spatial est sur CPU. Les blocs Z3 restent sur le chemin CUDA nvCOMP du moteur. Le nombre de blocs effectivement réencodés dépend du lieu. Les archives sont des ressources locales et ne sont pas enregistrées dans Git.

Les tests hôtes test_world50_spatial.cpp et test_world50_spatial.py vérifient les primitives, les modes, la copie et la reprise. test_spatial_switch.cpp emploie la sortie CUDA connue du jeu de test polaire. Ces essais ne mesurent pas le temps de trame OpenXR.
