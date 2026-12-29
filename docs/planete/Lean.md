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

## CABLES · crêtes et creux

Après **Pull → Compiler**, Lean lance la fabrication de `world50-cables.gpu` en arrière-plan dès que la référence locale est disponible. On peut jouer pendant la fabrication. Après vérification, **CABLES** suivi de six caractères apparaît dans le même sélecteur. Avec le globe en main, appuyer sur **A** pour y passer. **LB / RB** fonctionnent aussi. Le poignet affiche le nombre de segments et **VECTEURS**. La taille du réseau seul ne mesure pas la compression du terrain.

La vue montre la sphère de rayon 6 371 km sur fond noir, avec les mains et le poignet. Les crêtes vont du gris au blanc, les creux du bleu au turquoise. Une branche qui collecte davantage de stations devient plus lumineuse. Le diamètre apparent sert à la lecture. Il ne donne aucune largeur de rivière. Les deux yeux partagent le même réseau et gardent leurs propres projections. La surface Z3 reste disponible pour les déplacements, les contacts et le retour au terrain. La vue remplace la composition finale, les travaux de simulation et de préparation de la scène continuent.

### Échelle et provenance

Le producteur relit le Z3 sans modifier la référence ni Spatial. Une station regroupe les observations terrestres d'une maille. Le nombre de mailles par degré reprend le nombre de rangées de blocs source, soit 18. Le pas nord-sud vaut donc environ **6,18 km**. Le pas est-ouest varie avec la latitude. Les échantillons à altitude nulle marqués eau ou sans couverture sont écartés. Cette convention peut aussi écarter de l'eau intérieure au niveau zéro. Les zones absentes restent vides. Une interruption conserve les degrés vérifiés dans `stations.part`. Le tracé global se refait après la réduction.

On suit la plus forte descente métrique parmi les huit voisins, puis on recommence sur les hauteurs inversées. Un plateau est relié à ses sorties connues. Une cuvette fermée peut rester fermée. Un départ de ligne demande un extremum transversal confirmé sur deux stations adjacentes ou la réunion de deux branches étayées. Le tracé rejoint ensuite la terminaison. Un creux peut être sec. Les observations de couverture d'eau sont conservées séparément. Cette échelle ne permet ni un inventaire exhaustif des cours d'eau ni une mesure de la berge locale.

### Contrat vectoriel C1

L'enveloppe globale `W50DICT1` porte la signature `OASW50C1`. Son contenu commence par `CABLES01`, le nombre de stations par degré et la taille d'un segment, les deux en uint32 petit-boutiste. Chaque enregistrement de 32 octets suit le format Python `<IIIf6hbbBB`.

| Donnée | Usage |
| --- | --- |
| Deux clés de station | Origine et destination orientées. La clé vaut `y × (360 × grille) + x`, à partir du nord-ouest. Chaque station est au centre de sa maille. |
| Nombre de stations collectées | Importance relative, distincte d'une aire physique ou d'un débit |
| Pas transversal en mètres | Espacement des cinq échantillons, de gauche à droite dans le sens du segment |
| Six altitudes en mètres | Cinq hauteurs en travers dont le centre donne l'origine, puis hauteur de destination |
| Polarité | +1 sur la montée vers les cimes, −1 sur la descente vers les creux |
| Forme | 0 pour une courbe, ±1 ou ±2 pour la rupture la plus proche ou la plus éloignée du côté signé, 127 pour un profil incomplet |
| Ordre et eau | Ordre de Strahler et fraction de couverture en eau de la station codée sur un octet |

La forme minimise l'erreur quadratique entre un profil continu et deux paliers. Le signe du côté est positif à droite dans le sens de parcours. `ReliefCables::Arc::TransverseHeight` évalue cette coupe en mètres autour du centre. Un profil incomplet ou une distance hors de la coupe ne produit aucune hauteur. Le lecteur relie chaque segment dessiné à son enregistrement via `profileForSegment`. Le lissage horizontal des stations intermédiaires laisse les confluences, les extrémités et les altitudes en place. Le maillage entre lignes reste à construire.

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

Le dossier Lean doit pouvoir contenir la copie et le candidat. Les deux fichiers de données occupent au plus deux fois la taille de la source, hors outils et journaux. L'original de Visites reste en place. Aucun téléchargement de géographie n'est exécuté. La construction standard d'OASIS garde ses dépendances NVIDIA.

## Portée

Legacy conserve la grille world.geo avant remplacement par la croûte. World50 et Spatial partagent les règles de raccord, la simulation et la végétation OASIS. La bascule maintient la direction et la position géographique. À pied, la hauteur est ajustée au changement de sol. Le décodage des blocs spécifiques à Spatial est sur CPU. Les blocs Z3 restent sur le chemin CUDA nvCOMP du moteur. Le nombre de blocs effectivement réencodés dépend du lieu. Les archives sont des ressources locales et ne sont pas enregistrées dans Git.

Les tests hôtes test_world50_spatial.cpp et test_world50_spatial.py vérifient les primitives, les modes, la copie et la reprise. test_spatial_switch.cpp emploie la sortie CUDA connue du jeu de test polaire. Ces essais ne mesurent pas le temps de trame OpenXR.
