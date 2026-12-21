# Radio de la GT sur team/audio

[Branchement de FL Studio et commandes dans la GT](tools/radio/Guide.txt)

Lance `radio.bat` pour l’éditeur et `run.bat` pour la route après compilation.
Le départ de cette branche remplace le départ à pied décrit dans le guide
véhicules ci-dessous. La GT démarre en première personne sur la voie ouest.
Le laboratoire Big Red de `team/audio` reste accessible par `audio_bigred.bat`.

# La traversée canadienne en VR

Sur `team/vehicules`, lancer `run.bat` en jeu libre. La base est `team/capacites` au commit `7c32651`. Le parcours utilise les vrais axes géographiques de la planète et une route panoramique fictive. Le mode de mesure planétaire et le mode historique ne chargent pas cette flotte.

## Départ à Montréal

On apparaît à pied face au FourTrax, avec le Big Red à gauche et la XL500R à droite. Le lanceur ne prépare plus l’autobus ni les deux Civic. Le sol brun autour du stationnement conserve sa boue sous les pneus.

**Une fois assis, cliquer sur le stick droit (R3) pour basculer entre première et troisième personne.** La touche **V** reste disponible au clavier. À pied, **R3** conserve le vol libre. Le diagnostic de profondeur OpenXR reste sur **F8**.

Approcher la tête à moins de 1,80 m du siège. Presser complètement une poignée pour monter, puis les deux pour démarrer. Maintenir **B** pour descendre, normalement 1,4 s. Relâcher les poignées entre deux véhicules. Un clic du stick gauche rappelle la machine à son point de départ. Le FourTrax conserve le cycle de destinations de Capacités.

| Véhicule | Conduite | Fonctions secondaires |
| --- | --- | --- |
| Big Red ATC250ES | Guidon avec les mains, gaz gâchette droite, frein avant gâchette gauche, frein arrière A | Stick droit horizontal pour les rapports, X pour le phare |
| FourTrax TRX300FW | Guidon, gâchette droite pour avancer, gauche pour freiner et passer en recul, A pour le frein arrière | B court accroche ou décroche la Bercomac si l’avant du quad se trouve à moins de 2,25 m de la souffleuse. X lève ou abaisse. Stick gauche pour la chute |
| XL500R | Guidon et rotation du poignet droit pour les gaz, embrayage gâchette gauche, frein avant gâchette droite, frein arrière A | Stick droit horizontal pour les rapports, X pour le phare. Après calage, faire varier la prise |
| Pépine municipale | Stick gauche pour diriger et gâchettes pour avancer ou reculer. Stick droit pour lever et basculer le godet | À l’arrêt, B court pivote le siège et déploie les stabilisateurs. Stick gauche pour rotation et balancier, droit pour flèche et godet. B replie. Voir les autres commandes ci-dessous |
| Sea-Doo SPX 1994 | Stick gauche pour direction et transfert de poids, gâchette droite pour la poussée, gauche pour couper les gaz | B court limite les gaz pour manœuvrer. Elle apparaît à flot, orientée vers l’eau libre. Aucune marche arrière |

Sur la pépine, X commande le blocage central, ou celui du pont avant ou arrière avec le stick gauche à gauche ou à droite. À sa place de départ, outils vides, siège en avant, stabilisateurs rentrés, X et stick vers le haut échangent le godet abaissé et la lame. X et stick vers le bas échangent la rétro et la boîte niveleuse. A commande l’essuie-glace, A avec le stick vers un côté commande la porte correspondante et A avec le stick vers le bas commande la ventilation.

## Engins à moins de 100 m

Les modèles de la SPX, de la pépine et de la Bercomac sont préparés au chargement. Une seule instance de chaque engin peut apparaître sur le parcours. Un engin occupé ou un outil accroché reste avec le joueur.

- La SPX se place au bord de l’eau navigable de l’atlas. La détection vérifie le dégagement de la coque, y compris près des ponts et des quais. Le clic du stick gauche la ramène à son dernier mouillage.
- Dès 1 400 m d’altitude, la route traverse des bandes de neige travaillable de 60 cm de profondeur. Les 32 stationnements déneigés en pente douce accueillent la Bercomac. Pour s’en servir, arriver en FourTrax. La gratte a été retirée.
- La pépine attend sur le roc dans les 261 dépôts générés le long de la route. Chaque dépôt comporte deux zones à creuser, l’une en gravelle et l’autre en sable, sur 2,50 m de profondeur. Les accessoires de rechange sont à côté de la machine.

## Parcours

Au milieu de la cour, tourner à droite pour Sept-Îles ou à gauche pour Vancouver. La route fait 11 m de large. Le tracé de 4 827 km passe au nord des Grands Lacs, traverse les Prairies et les Rocheuses puis rejoint le quai à 49,22° N et 123,202° O. Les passages sur l’eau reprennent les triangles du terrain avec des parapets visuels. Il n’y a pas de navigation sous les ponts. Les bandes de 100 m sur chaque rive de la route passent des feuillus aux herbes de 2 m, à la boue fatale en Alberta et aux grands feuillus à échelle quadruple près de Vancouver.

Au bout du quai, prendre la SPX. Garder le cap initial vers l’ouest. La traversée fait environ 54 km dans cet atlas. La plage d’arrivée est aménagée autour de 49,218° N et 123,95° O. Relâcher les gaz en approchant. L’inertie peut faire échouer la coque. L’île combine herbes hautes, fruitiers et saule Fontaine repris de `team/vegetation` à `a3e6fcb`.

## Ressources et vérifications

Le moteur audio synthétise le son de la SPX avec deux allumages par tour et la charge en eau de la turbine. Les longueurs acoustiques, gains et résonances restent des estimations. Voir le [cahier de spécifications Sea-Doo 1988–2003, SPX 5871](https://hollandsport.nl/wp-content/uploads/2024/10/seadoo-1988-2003-specifications.pdf#page=30).

Pour le banc CPU, utiliser le répertoire contenant world.geo et les données de Montréal extraites par le lanceur.

```sh
g++ -std=c++20 -O2 tools/test_canada.cpp src/app/VehicleEngineDsp.cpp -o panorama
./panorama /chemin/vers/earth
```

Ce test contrôle les raccords de la ligne centrale, les types de paysages, les matériaux à Montréal et aux arrêts, les seuils d’apparition, quatre approches du quai, les marques sur asphalte et leur retour, la marche avant et arrière, les sorties DSP et une traversée motorisée jusqu’à l’échouage. La validation finale sur Windows doit inclure le lancement à froid, la montée et la descente de chaque véhicule, la perception des commandes et des sons au casque, la visibilité des traces et les temps de trame dans les bosquets.
