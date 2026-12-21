# Objets 1994 • La maison de la plage

Lancer `run.bat` sur `team/objets-1994` après compilation. `run.bat objets` demande la même scène. Les passes explicites de Moteur, dont `run.bat chantier`, restent accessibles. Le labo utilise le sol du Kénogami à 4 m est et 14 m nord du repère de plage. Aucun véhicule ni stock de sable préparé.

## Première visite

**A** fait défiler la main libre, la pelle, la pince, le couteau, la roche, la bouilloire, la boîte de macaroni, le MatterGun boue puis neige. La gâchette droite agit sur le premier contact à portée. Relâcher entre deux gestes. Le petit point sur la matière indique le contact visé. La portée assistée est de 2 m. On peut également frapper par un mouvement de l’outil.

| Où | Essai | Résultat attendu |
|---|---|---|
| À gauche | Maintenir la gâchette et écrire sur la face de l’arbre au couteau. Relâcher entre les lettres. | Traits clairs sur l’écorce. |
| À droite | Frotter la roche sur la dalle. | Trace grise au point de contact. |
| Devant la fenêtre | Frapper avec une bouilloire, une roche ou la pelle. | Les éclats restent au pied du cadre. Une seule vitre par session. |
| À droite de la porte | Viser le câble rouge avec la pince ou la pelle. | Le plafonnier, la lampe extérieure, le téléviseur et la plaque perdent leur alimentation. |
| Sur une coupure | Viser le milieu des deux bouts à main libre, maintenir la gâchette environ une demi-seconde. Une rotation du poignet accélère le raccord. | Le contact se referme. L’autre réseau conserve son état. |
| Au comptoir | Raccorder le fil bleu, initialement ouvert, à gauche de la télé. | Si le courant passe, la neige et le souffle cèdent à la mire STAND BY. |
| Dans le sable à découvert | Prélever, changer d’outil, revenir à la pelle et déposer ailleurs. | La charge suit la pelle. Le MatterGun de Moteur permet aussi de préparer son propre tas. |

## Deux personnes au comptoir

Le joueur en VR vise le chaudron avec la bouilloire pleine et verse l’eau. La boîte ajoute les pâtes. À main libre, un clic allume la plaque. L’eau bout en environ 9 s et la cuisson prend ensuite 12 s sous tension. Une panne laisse le chaudron refroidir et conserve les progrès. Quand les pâtes deviennent jaunes, un clic à main libre égoutte le chaudron. Utiliser la boîte pour ajouter le fromage et reprendre la main libre pour servir. Le robinet remplit la bouilloire vide.

La première manette XInput commande un poste fixe sur le coaxial. Maintenir RT pour le raccorder ou presser LT pour le sectionner. Relâcher entre les gestes. Les deux participants partagent le même circuit et la même horloge. Le poste auxiliaire n’a ni déplacement ni caméra indépendante.

## Ce que démontre ce premier labo

- Les propriétés de la partie active et les résistances de la cible déterminent rupture, coupe ou rayure. Un nouveau profil physique peut agir sur les cibles existantes sans ajouter de règle par paire. Les services, récipients ou procédés inédits demandent encore leur propre modèle.
- Le réseau propage les services électricité et RF à chaque changement de continuité. Une boucle déconnectée de sa source perd son courant. Aucun recalcul de connectivité au repos.
- Les recettes visuelles sont assemblées au chargement. La maison et ses états passent par WorldRegistry. La main et le bruit vidéo utilisent les contributions de rendu. Le poste, les lampes et le chaudron lisent les états de simulation.
- Les marques sont des segments de surface conservés en session. Elles ne retirent pas de volume. Leur coût croît avec le nombre de traits. Les chocs utilisent la pointe balayée et des volumes approchés. Le verre a deux états. Les fils ont une coupure à la fois. Le raccord est assisté. La cuisine couvre une portion, avec égouttage et service simplifiés.
- La pelle adapte les neuf prélèvements de HandlingShovel de Capacités 92e4411 au sol planétaire de Moteur 55f7b23. Les fonctions propres au bassin et au lancer de liquide restent dans l’atelier d’origine.

## Vérification reproductible

Avec un atlas matérialisé contenant world.geo et les données du Kénogami, compiler en C++20 avec les assertions actives depuis la racine du dépôt.

```sh
g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/test_objects94.cpp -o /tmp/objects94
/tmp/objects94 assets/earth
```

Ce test couvre le réseau avec boucle, les gestes simultanés, les refus de contact, les traits, la cuisson, les volumes de marche, la génération des maillages, la prise et le dépôt sur le sol planétaire ainsi que le projecteur. La réception visuelle, le mixage audio, les contrôleurs et le coût à 72 Hz restent à vérifier sur Windows et Quest.
