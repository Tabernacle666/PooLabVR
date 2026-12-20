# La traversée canadienne en VR

Sur `team/vehicules`, lancer `run.bat` en jeu libre. La base est `team/capacites` au commit `7c32651`. Le parcours utilise les vrais axes géographiques de la planète et une route panoramique fictive. Le mode de mesure planétaire et le mode historique ne chargent pas cette flotte.

## Départ à Montréal

On apparaît à pied face au FourTrax. En regardant vers le nord, les places vont de la SPX à gauche vers la Civic turquoise, la XL500R, le Big Red, le FourTrax, l’autobus et la Civic blanche à droite. La pépine est avancée dans la cour pour laisser du dégagement à ses accessoires. Les châssis Ford et les pièces en vrac restent au catalogue.

Approcher la tête à moins de 1,80 m du siège. Presser complètement une poignée pour monter, puis les deux pour démarrer. Maintenir **B** pour descendre, normalement 1,4 s. Relâcher les poignées entre deux véhicules. Un clic du stick gauche rappelle la machine à son point de départ. Le FourTrax conserve le cycle de destinations de Capacités.

| Véhicule | Conduite | Fonctions secondaires |
| --- | --- | --- |
| Big Red ATC250ES | Guidon avec les mains, gaz gâchette droite, frein avant gâchette gauche, frein arrière A | Stick droit horizontal pour les rapports, X pour le phare |
| FourTrax TRX300FW | Guidon, gâchette droite pour avancer, gauche pour freiner et passer en recul, A pour le frein arrière | B court décroche. B avec stick gauche à gauche choisit la lame, à droite la Bercomac. X lève ou abaisse. Stick gauche pour la chute |
| XL500R | Guidon et rotation du poignet droit pour les gaz, embrayage gâchette gauche, frein avant gâchette droite, frein arrière A | Stick droit horizontal pour les rapports, X pour le phare. Après calage, faire varier la prise |
| Civic CX 1994, deux versions | Stick gauche pour diriger, gâchette droite pour avancer, gauche pour freiner puis reculer. Cinq rapports et embrayage assistés | À l’arrêt, B court ouvre les portes et X le hayon. A pour les essuie-glaces, A avec stick gauche en haut pour les vitres, en bas pour les phares |
| Autobus Ford F256 | Mêmes commandes de route, convertisseur et boîte Allison AT545 | À l’arrêt, B court pour les portes, X pour le capot et A pour la palette d’arrêt. A avec stick gauche en haut pour la vitre conducteur, en bas pour les phares |
| Pépine municipale | Stick gauche pour diriger et gâchettes pour avancer ou reculer. Stick droit pour lever et basculer le godet | À l’arrêt, B court pivote le siège et déploie les stabilisateurs. Stick gauche pour rotation et balancier, droit pour flèche et godet. B replie. Voir les autres commandes ci-dessous |
| Sea-Doo SPX 1994 | Stick gauche pour direction et transfert de poids, gâchette droite pour la poussée, gauche pour couper les gaz | B court limite les gaz pour manœuvrer. À Montréal, X ou les gaz met la SPX à l’eau dans le Saint-Laurent. Au Pacifique, elle flotte déjà. Aucune marche arrière |

Sur la pépine, X commande le blocage central, ou celui du pont avant ou arrière avec le stick gauche à gauche ou à droite. À sa place de départ, outils vides, siège en avant, stabilisateurs rentrés, X et stick vers le haut échangent le godet abaissé et la lame. X et stick vers le bas échangent la rétro et la boîte niveleuse. A commande l’essuie-glace, A avec le stick vers un côté commande la porte correspondante et A avec le stick vers le bas commande la ventilation.

## Parcours

Au milieu de la cour, tourner à droite pour Sept-Îles ou à gauche pour Vancouver. La route fait 11 m de large. Le tracé de 4 827 km passe au nord des Grands Lacs, traverse les Prairies et les Rocheuses puis rejoint le quai à 49,22° N et 123,202° O. Les passages sur l’eau reprennent les triangles du terrain avec des parapets visuels. Il n’y a pas de navigation sous les ponts. Les bandes de 100 m sur chaque rive de la route passent des feuillus aux herbes de 2 m, à la boue fatale en Alberta et aux grands feuillus à échelle quadruple près de Vancouver.

Au bout du quai, prendre la seconde SPX. Garder le cap initial vers l’ouest. La traversée fait environ 54 km dans cet atlas. La plage d’arrivée est aménagée autour de 49,218° N et 123,95° O. Relâcher les gaz en approchant. L’inertie peut faire échouer la coque. Le clic du stick gauche ramène la SPX du Pacifique au quai. L’île combine herbes hautes, fruitiers et saule Fontaine repris de `team/vegetation` à `a3e6fcb`.

## Ressources et vérifications

Le lanceur cherche l’atelier Blender 013 du F256 dans le dossier voisin BlenderConnector. La variable OASIS_BUS_BLEND permet de désigner le fichier de travail. Sans scène ou sans Blender portable, CanadaCoach.py construit un autobus de remplacement simplifié, avec le même empattement et le même groupe motopropulseur.

Les sons sont synthétisés. Les deux CX partagent la mécanique du quatre cylindres 1,5 L canadien. Le diesel Ford utilise le régime du turbo simulé. La SPX utilise deux allumages par tour et la charge en eau de la turbine. Les longueurs acoustiques, gains et résonances restent des estimations. Les hypothèses du convertisseur et de la transmission sont dans BusPowertrain.h et dans le dossier PATCH-026-F-Series-1994.

Les références mécaniques complémentaires sont le [cahier de spécifications Sea-Doo 1988–2003, SPX 5871](https://hollandsport.nl/wp-content/uploads/2024/10/seadoo-1988-2003-specifications.pdf#page=30) et la [présentation canadienne de la gamme Civic CX de cette génération](https://archive.sdgcounties.ca/uploads/r/seaway-news/e/5/6/e56af64e432b5eb4e483ab4fd8c0d029b12391c69a6a6316a9691fc8b6802640/1992-12-14.pdf#page=30).

Pour le banc CPU, utiliser le répertoire contenant world.geo et les données de Montréal extraites par le lanceur.

```sh
g++ -std=c++20 -O2 tools/test_canada.cpp src/app/VehicleEngineDsp.cpp -o panorama
./panorama /chemin/vers/earth
```

Ce test contrôle les raccords de la ligne centrale, les types de paysages, les marques sur asphalte et leur retour, la marche avant et arrière, les sorties DSP et une traversée motorisée jusqu’à l’échouage. La validation finale sur Windows doit inclure le lancement à froid, la montée et la descente de chaque véhicule, la perception des commandes et des sons au casque, la visibilité des traces et les temps de trame dans les bosquets.
