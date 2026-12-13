# MG2 en mouvement · réception du billet 245

Atelier MOTEUR, branche `team/moteur`. Référence avant portage `54f57e618289c110e117b6486ec442707b92b044`. Aucun changement de recette, de densité, de territoire ou de seuil projeté pour le test.

## Démarrer

Dans Windows PowerShell, depuis le répertoire de l’atelier, la commande habituelle met à jour, compile et lance la scène réelle.

```powershell
cd D:\GITLINK\OASIS-MOTEUR
.\pull_compile_run.bat beta sun
```

Le raffinement est actif en jeu libre. Quitter normalement pour écrire le journal en mémoire dans `.oasis-local\mg2-latest.log`. Sur le même exécutable, effectuer les captures une par une. Chaque commande lance le jeu et attend sa fermeture.

```powershell
py -3 tools\mg2_report.py --run walk
py -3 tools\mg2_report.py --run off
py -3 tools\mg2_report.py --run flight
```

- **Marche.** Durant les 5 premières secondes de jeu à pied, regarder une trouée où le trajet mène aux arbres et à l’herbe. Garder les sticks au neutre. La direction horizontale est alors conservée pour 30 s à 5 km/h, soit 41,67 m commandés. À l’arrêt de 5 s, regarder les feuilles, baisser la tête vers l’herbe et la tourner. La marche reprend 5 s, puis les commandes redeviennent libres. Les pertes de suivi ou de focus suspendent l’intégration. Comparer les positions des phases dans `mg2_walk`, une collision peut réduire la distance réelle. Aucun déplacement absolu de la caméra.
- **Témoin.** Le parcours `off` répète la marche avec `OASIS_MG2_TELEMETRY=0`. Vérifier plusieurs numéros croissants dans `completedWithoutReadback` pour les producteurs actifs ainsi que la progression visuelle. Ce sont des fences de production ou des images terminées. La mesure des temps GPU généraux du moteur reste indépendante.
- **Vol.** Dans `flight`, piloter le vaisseau réel, en mode TRAVEL, du point de départ vers la lisière opposée pendant 30 s, revenir au même point, descendre et refaire l’approche à pied. Reproduire le cap, l’altitude et la vitesse. Le pilotage est manuel. Vérifier dans les deux yeux les ombres, le relief, les transitions, les trous et le scintillement. Traverser l’herbe en VTT, s’éloigner et revenir vérifier les traces. Vérifier aussi l’orientation d’un arbre modifié.
- Conserver le même casque, les mêmes fréquences, résolution, options, météo, lumière et sauvegarde. Pour la référence, utiliser les journaux existants ou un exécutable de référence séparé avec la même trajectoire. L’ancien moteur ne mesure pas la convergence locale. Une comparaison perceptuelle avant/après exige donc des captures vidéo synchronisées ou une instrumentation commune. Aucun changement de branche de l’atelier n’est nécessaire.

## Lire les preuves

Chaque capture est isolée dans `.oasis-local\mg2-<date-heure>\` avec le journal brut, un rapport JSON et, si disponible, le CSV de `nvidia-smi` à une seconde. Lire génération et largeur PCIe **sous charge** avec l’utilisation du GPU. Un fichier vide, une erreur de commande ou une valeur N/A ne donne aucune mesure. Vérifier aussi la version du pilote et la mémoire occupée. Le rapport calcule effectif, médiane, P95 au rang supérieur et maximum. Les durées négatives sont indisponibles. Pour analyser des journaux séparés, passer leurs chemins à `py -3 tools\mg2_report.py`.

| Trace | Interprétation |
| --- | --- |
| `mg2_device`, `mg2_backend`, `mg2_graph` | GPU, pilote, SDK sélectionné, présence de D3D12Core, SM, OPTIONS21, interface liste 10, DXR, NVAPI et besoins de mémoire du graphe. Le SDK choisi ne démontre pas la compatibilité du pilote. |
| `mg2_admission` | Sources et CLAS du catalogue continental construits au démarrage. Leurs octets sont distincts des transferts par image. |
| `mg2_continent`, `mg2_campus` | `executed=2` écrit par le nœud, `1` par le compute. Vérifier la concordance avec `path` et `failure=0`. Le chemin de repli conserve les calculs et la construction indirecte. |
| `scheduleIntervalMs`, `generationAgeMs` | Intervalle entre demandes et âge de la génération à la fin du PTLAS continental ou à la publication hôte du campus. Seules les générations campus retenues sont rapportées. |
| `preGpuMs`, `submitToSelectionMs` | Délai avant le premier timestamp GPU. Le premier inclut l’enregistrement CPU, le second part juste avant soumission. Aucun des deux ne représente une durée d’exécution de shader. |
| `selectionMs`, `preparationMs`, `clasMs`, `blasMs`, `ptlasMs`, `publishMs`, `primaryMs` | Intervalles entre timestamps sur la file concernée. Sur le continent la publication passe par le PTLAS. Sur le campus, les références CLAS sont rassemblées dans l’intervalle BLAS. |
| `mg2_use`, `mg2_vr` | Génération associée à la soumission raster/DXR, vues, durée GPU de l’image et de la trame, consommation locale DXGI en octets. Repère à 72 Hz, 13,89 ms. |
| `mg2_detail` | Temps de la première demande observée non satisfaite jusqu’à la fin du dessin couleur/profondeur avec le détail suffisant, par œil et instance. Échantillon tous les 16 pixels sur chaque axe, à 10 m ou moins, 32 cases par catégorie et par œil. Une disparition ou collision d’identité interrompt la série. Les fragments déformés sont exclus. Ce test ne suit pas un brin individuel et ne mesure pas le délai de la dalle. |
| `local`, `pending` | Nombre d’instances échantillonnées et encore en attente, dans l’ordre feuille gauche, herbe gauche, feuille droite, herbe droite. Vérifier ces séries et les transitions longues. Une absence de transitions ne prouve jamais une convergence instantanée. |
| `requiredReadback`, `diagnosticBytes`, `upload` | Octets de résultats requis par la construction, diagnostics différés et données courantes de caméra, constantes et registre. Hors initialisation, preuves ponctuelles de rendu et mutations de scène. Les anciennes durées des travailleurs retirés valent −1. |

Le journal est borné à 16 Mio. Vérifier `mg2_journal lost=0`. Relever séparément les échecs d’admission `mg2_retry`, les images sans détails proches et la pression mémoire. L’objectif de 500 ms et le gain espéré de 50 à 80 % ne sont pas des mesures.

## Vérification du code

- `GraphicsMg2Forest.cpp` enchaîne sélection, préparation, CLAS, BLAS et publication sur une file productrice. Au plus deux soumissions en attente. Les références des trames protègent les banques, dont le nombre est limité à deux par trame en vol plus deux productrices. Les bornes sont dérivées des sources et du registre. Une allocation refusée conserve la banque publiée. Une coupe invalide ne remplace pas les données d’une banque réutilisable. Une banque froide ne peut servir de copie antérieure.
- `ForestGpu.cpp` garde les CLAS du catalogue et les BLAS discrets partagés résidents. Les impacts de l’image précédente, la fermeture du DAG, les listes ordonnées et les arguments variables restent sur GPU. Deux destinations par coupe modifiable protègent la transition du PTLAS. Les mutations fournissent les identités et fragments possibles. La sélection de la coupe demeure sur GPU. Vérifier la VRAM de cette résidence au démarrage et sur une longue piste de VTT.
- `RefinementGraph.h` utilise un graphe à une entrée pour mesurer les représentants du campus ou amorcer les groupes continentaux. Les mêmes fonctions HLSL sont disponibles en compute. Les autres passes utilisent la liste de commandes, dont ExecuteIndirect et les opérations RTAS. Les lectures optionnelles suivent les fences. La branche continentale garde son PTLAS NVAPI. La branche campus accepte aussi DXR preview.
- Vérifications locales du rapport avec `py -3 tools\test_mg2_report.py`. Les tests autonomes `tools/test_forest_*.cpp` et `tools/test_grass_*.cpp` couvrent les recettes et les identités, sans exécuter D3D12. Les deux bibliothèques de nœuds sont compilées par CMake en `lib_6_8` avec le DXC du projet.
