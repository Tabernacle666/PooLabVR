# Atelier du lac Kénogami

Sur `team/objets-1994`, lancer `run.bat` en VR. Le chantier habituel de la planète accueille une cuisine ouverte et le cabanon PATCH-016. Le sol, la végétation, la marche et les véhicules restent ceux du chantier. Les autres points de départ et les benchmarks conservent leur recette.

## Visite

- Approcher la main ou pointer la poignée. Le reflet pulsé indique la cible retenue. Serrer progressivement le grip et le maintenir. La prise se verrouille à 56 % et se relâche sous 13 %. La gâchette permet d'agir avec moins d'amplitude. La touche habituelle de changement d'outil donne toujours accès au MatterGun.
- Sur le cabanon, tirer le loquet vers soi. La pelle, la fourche et la hache sont sur les supports extérieurs. La buse verte reste reliée au rouleau. Maintenir sa gâchette pour arroser. Le seau peut recevoir le jet ou récupérer de l'eau sur le sol avec la gâchette.
- Tourner une poignée chromée au poignet ou déplacer la main latéralement. L'ouverture reste en place au relâchement. Pour vider l'évier, saisir le bouchon et le soulever. Pour remettre le bouchon, le pousser vers le bas.
- Remplir le chaudron sous le jet, puis le déposer sur le brûleur avant gauche. Tourner le bouton avant gauche et renverser la boîte au-dessus du chaudron. La cuisson est accélérée. Pencher le chaudron cuit au-dessus de l'assiette.
- Le câble rouge alimente la lumière, le chauffage et le téléviseur. Le bleu transporte le signal et commence débranché. Saisir la jonction et tourner le poignet pour réunir les conducteurs. Une deuxième personne peut aussi maintenir RT sur une manette XInput pour refaire le raccord vidéo pendant la cuisson. C'est une aide locale limitée à ce raccord.
- Frapper un carreau avec la bouilloire ou la pelle. Prendre un éclat par son bord large. Le gros feuillu se trouve à droite de l'établi. Écrire avec la pointe ou maintenir la gâchette pour prolonger le contact. Comparer sur le bois, l'inox et l'asphalte devant l'évier. Les traces durent la session.

## Réutilisation

`src/core/Manipulation.h` traite le grip analogique, les points de prise multiples, les contraintes, le filtrage et les propriétés de contact en coordonnées métriques locales. Fournir une pose et un profil par objet. Les seuils de rupture, de coupe et de rayure sont des paramètres de jeu. `src/core/ContactMesh.h` indexe les triangles rigides une fois. La géométrie des troncs est interrogée directement dans `TreeClimbing::Bark` en soustrayant l'origine planétaire avant conversion en flottants.

`EarthSoilAdmission::ExchangeWater` accepte un volume signé en m³ et renvoie la quantité effectivement échangée. La couche libre s'ajoute au niveau natif. L'écoulement local utilise les altitudes du sol déformé et des cellules de 10 cm. Il reste dans la région réceptrice. Le jet et les récipients ont un modèle de débit et de capacité, sans résolution volumique interne. Les marques sont des sillons visuels attachés au point de contact, sans découpe du maillage porteur.

## Vérifications

Compiler avec un compilateur C++20 et donner le dossier de l'atlas terrestre décompressé en argument.

```sh
g++ -O2 -std=c++20 -Isrc/core -Isrc/app tools/test_workshop.cpp -o test_workshop
./test_workshop chemin/vers/earth
```

Le test couvre le grip, la persistance de la vanne, les propriétés des outils, la rupture, le circuit, la cuisson, les contacts répétés sur 80 000 triangles, le point d'arrivée et le bilan d'un débordement. Mesurer séparément sur le casque le confort de prise, la lisibilité des traces SPOM, le reflet de la cuisine dans le chrome, la stabilité stéréo et le temps GPU avec l'eau ouverte.
