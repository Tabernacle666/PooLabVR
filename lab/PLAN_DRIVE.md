# Conduite VR · labo véhicules

## Commandes du labo

| Véhicule | Conduite libre en VR | Démo automatique et benchmark |
|---|---|---|
| Honda XL500R | `run.bat drive bike` | `run.bat demo bike` |
| Honda Big Red | `run.bat drive bigred` | `run.bat demo bigred` |
| Ford F-150 | `run.bat drive truck` | `run.bat demo truck` |

`drive` donne les commandes du véhicule au joueur. `demo` lance un parcours reproductible et laisse le joueur observer avec le suivi de tête OpenXR. Les deux modes utilisent le même terrain, le même véhicule, la même simulation et le même rig. Seule la source des commandes de conduite change. La démo journalise le véhicule, le scénario, la révision, les temps de frame et les événements de conduite pour l'analyse. Elle se termine à la fin de son parcours et garde le journal. Chaque commande choisit un véhicule par session.

Ordre de livraison : bike, bigred, truck. Ces commandes sont la cible du plan.

Le module `src/app/VehicleLabControls.h` fournit les réductions exactes, l'état des commandes de la moto et le scénario de démo de 25 secondes. Le lanceur reconnaît les six commandes du tableau. Pour `bike`, il extrait le modèle et les repères du PATCH-013 dans `build/vehicle-lab` avec `py -3`, puis signale que le branchement moteur est en attente. Le cache est indexé par le SHA-256 de l’archive. OpenXR, la scène TERR, la simulation et le rig restent à relier.

## Première livraison · Honda XL500R 1982

Commande cible `run.bat drive bike` après compilation via `pull_compile_run.bat drive bike`. Prolonger le routage de LaunchSession.ps1 vers RunSession.ps1 et SessionLaunch.h lorsque la session moteur est prête. Dans AppSession, réutiliser le terrain permanent de TERR (10 × 10 km) et son échantillonnage de hauteur. Créer la scène de test avec le sol et la moto uniquement et laisser le joueur rouler librement. Démarrer assis sur la moto au point mort. La pose du siège fournit l'ancrage de conduite et OpenXR conserve les six degrés de liberté de la tête. Le mode de conduite est choisi au lancement, sans état monter/descendre ni traitement de locomotion à pied. Les 72 Hz sont à mesurer au casque.

Le lanceur extrait le GLB et le fichier de repères du PATCH-013 vers le build ignoré. Réutiliser XL500R82Rig.hpp et résoudre les nœuds une fois au chargement. Appliquer les deltas aux poses de repos et remplacer le clip de démonstration par les poses calculées. Employer le repère métrique du GLB et la conversion au point d'appel. Empattement 1,405 m, selle 0,895 m et rayons de roulement 0,343 m avant et 0,323 m arrière selon le rig. Conserver les rayons des roues en géométrie à 2 m.

## Commandes Quest dédiées

| Entrée | Action |
|---|---|
| Ligne entre les poignets | Braquage du guidon |
| Twist des poignets, axe de chaque poignée | Gaz selon la plus grande ouverture, poignée droite animée |
| Index gauche / droit | Embrayage / frein avant |
| Stick droit vers le bas | Frein arrière |
| Stick gauche haut / bas | Monter / descendre d'un rapport, recentrage avant le prochain ordre |

Calibrer les poses neutres au démarrage. En cas de perte de suivi, couper la demande de gaz et inhiber les changements de rapport jusqu'au retour du suivi et des commandes au neutre. La caméra reste liée au siège et à la pose du casque.

## Transmission à l'échelle du PATCH-013

Primaire 69/29. Le GLB a 15 dents à l'avant et 43 à l'arrière, donc finale 43/15. La fiche Honda consultée donne 41/15 pour la configuration qu'elle documente. La denture 15/43 du modèle correspond au montage répertorié par JT pour la XL500R Pro Link 1982.

| Rapport | Denture Honda | Réduction moteur → roue, configuration PATCH-013 |
|---|---:|---:|
| 1 | 32/13 | 16,7894 |
| 2 | 28/17 | 11,2341 |
| 3 | 25/20 | 8,5259 |
| 4 | 23/23 | 6,8207 |
| 5 | 21/25 | 5,7294 |

Stocker les fractions exactes. Grille 1–N–2–3–4–5. Au point mort, aucun couple moteur transmis. Simuler le glissement progressif de l'embrayage et le frein moteur. À embrayage verrouillé, régime roue = régime moteur / réduction totale. Le couple transmis à la roue suit le couple à l'embrayage multiplié par la réduction totale et le rendement. Avec le rayon arrière effectif, la relation sans patinage est v = 2π × rayon × RPM roue / 60. Le régime effectif alimente l'aiguille et le son, la rotation effective du pignon entraîne les maillons et le témoin vert suit le point mort. Conserver le moteur, la boîte, l'embrayage et la roue comme états de simulation.

[Manuel d'atelier Honda](https://www.hondaxl.it/download/Manuali/1_15_HondaXL400R_XL500R.pdf) · [Denture 15/43 répertoriée par JT](https://www.jtsprockets.com/catalogue/model/s518/)

## Validation

Depuis la racine du worktree, lancer `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/LaunchSession.ps1 -SelfTest` pour valider le routage. Puis `run.bat drive bike` doit préparer le PATCH-013 et afficher le message d’attente moteur. Un second appel avec `run.bat demo bike` doit réutiliser le cache.

Vérifier les cinq réductions à régime connu, l'absence de traction au neutre, le démarrage progressif à l'embrayage, les deux freins, la perte de suivi et la continuité de la chaîne. Faire ensuite une session Quest avec démarrage, changements de rapports, freinage et arrêt. Relever le temps de frame et confirmer l'échelle de déplacement et le braquage en stéréo. Après la moto, ajouter le Big Red comme profil dédié, puis le F‑150 avec le rig PATCH-019 et son interface de régimes indépendants.
