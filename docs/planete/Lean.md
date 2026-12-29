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

Le superviseur contrôle les empreintes, la couverture, les dimensions et le pied W50READY avant publication. Il ne conclut pas à l’identité visuelle de deux techniques. Le conteneur World50 conserve son index de blocs de 128 × 128 et ses CRC. Z2, Z3 et S1 sont déjà lus. Pour une compression de bloc inédite, ajouter un en-tête distinct et durable `src/core/world50_codecs/OASW50XX.h` par version de format. Remplacer XX par deux lettres majuscules ou chiffres libres. Le nom, la signature de huit octets et le namespace doivent correspondre. Le lecteur appelle la fonction suivante après validation de l’index et du CRC.

```cpp
namespace OASIS::OASW50XX {
inline void Decode(const uint8_t* payload, unsigned lengthA, unsigned lengthB,
                   unsigned width, unsigned height, WorldPixels& result);
}
```

Le corps doit écrire les hauteurs et les classes de couverture, ou lever une exception en cas d’erreur. Garder les anciens décodeurs dans la branche pour pouvoir comparer les versions précédentes. Une compilation enregistre automatiquement les nouveaux décodeurs. Une archive compatible ajoutée pendant la séance apparaît sans relancer le jeu.

Les commits qui ont précédé ce contrat n’ont pas enregistré de recettes par version. Leurs fichiers existants restent utilisables. Un Pull seul ne produit aucune archive et les données de plusieurs gigaoctets restent hors Git.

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
