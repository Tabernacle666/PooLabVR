# Tour du monde en VR

Dans Planète, utiliser la croix directionnelle de la première manette XInput détectée sur le PC. **Droite** ouvre les chutes du Niagara au premier lancement. **Gauche** parcourt le groupe en sens inverse. Le cosmos se trouve entre la dernière et la première escale. **Haut** avance d’un groupe et **bas** recule d’un groupe. Les deux ramènent à la vue d’ensemble. Une nouvelle pression remplace le trajet en cours.

À l’arrivée, la pancarte est sous le centre du paysage. Reprendre le globe avec les mains pour changer le cadrage ou pousser le manche de déplacement vers l’avant pour demander l’atterrissage habituel. La narration utilise une voix française SAPI du PC, en priorité canadienne, et la sortie audio Windows par défaut.

## Visite automatique

Depuis Aventure, appuyer sur **bas**. La quinzième catégorie démarre aux chutes de Kaieteur au Guyana. Chaque étape rejoint le lieu encore inédit le plus proche à la surface du globe, toutes catégories confondues. Le calcul utilise les coordonnées des sites, même si la caméra a été déplacée. Le parcours [des 112 escales](Itineraire.md) se termine au cosmos. Le départ est un choix éditorial. Aucun classement de notoriété ne sert au tri.

La vue d’ensemble laisse trois secondes pour l’annonce du groupe. Chaque arrêt dure six secondes, hors trajet. **Y** suspend ou reprend l’enchaînement après l’arrivée. Les directions gauche et droite permettent de parcourir cette même liste. Une retouche ou une sauvegarde suspend l’enchaînement.

## Cadrer et enregistrer

À l’arrêt, le manche gauche déplace la caméra horizontalement. Le manche droit règle la direction et l’inclinaison. RT monte, LT descend. Les petites déviations sont progressives. Regarder dans la direction à conserver puis appuyer sur **A**. La pancarte confirme l’écriture. Une nouvelle sauvegarde du même lieu remplace son cadrage et conserve les images précédentes. Un cadrage est commun à la visite manuelle et automatique. Le casque reste libre et le roulis physique ne devient pas permanent.

Le dossier `planet-visits` se trouve dans le profil local, à côté de `controls.ini`.

- `views/NOM.view` conserve la position et l’orientation. Déplacer ce fichier hors du dossier avant un lancement rétablit le cadrage calculé du lieu.
- `captures/NOM_DATE.png` contient la vue gauche pleine résolution en compression sans perte, sans la pancarte. Le champ PNG `OASIS` contient les données de la prise.
- `captures/NOM_DATE.txt` reprend ces données si une messagerie convertit le PNG ou supprime les métadonnées. Joindre ce texte à l’image convertie.

La fiche inclut la position du site et celle de la caméra, la hauteur, le cap, l’inclinaison, la projection, les données de l’atlas, le sol, l’eau, l’indice de végétation, l’heure du ciel, la météo active et le réglage MG2. Les données de l’atlas décrivent le terrain prévu. La présence de végétation, d’ouvrages ou d’animaux à l’image reste à examiner.

## Réglage des visites

Ce sont des points de reconnaissance. L’atlas peut manquer de résolution et les monuments ne sont pas ajoutés par le circuit. Vérifier le relief, la position et la présence des ouvrages dans le casque avant de valider chaque escale.

Modifier [EarthDestinations.h](../../src/core/EarthDestinations.h) pour déplacer la cible ou ajuster la largeur en mètres. Réduire la largeur rapproche la caméra. La distance à la cible vaut la demi-largeur divisée par la tangente du demi-angle commun aux deux yeux. À chaque sélection, huit directions sont comparées autour du lieu. Le trajet privilégie le côté où le relief masque le moins la cible et incline la vue pendant l’approche. Le champ `range_m` donne la distance prévue. Les lignes `earth_tour_arrival` donnent les coordonnées de la caméra, l’angle sous l’horizontale et la hauteur au-dessus du terrain sous la caméra. Les bâtiments et les arbres ne participent pas au calcul.

Le nom du lieu est envoyé à la voix française au début du zoom vers la cible. Le groupe est annoncé une fois la vue du globe rétablie. Une nouvelle sélection interrompt l’annonce précédente. Les coordonnées sont en degrés, nord et est positifs. Les noms de panneaux utilisent les majuscules sans accents de la police embarquée.


## 1. Aventure

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Chutes du Niagara | Canada États Unis | 43.0773 | -79.0753 | 480 |
| Grand Canyon | Colorado Arizona | 36.0997 | -112.0939 | 440 |
| Amazonie | Rencontre des eaux Manaus | -3.137 | -59.905 | 4200 |
| Mont Roraima | Venezuela Guyana Brésil | 5.143 | -60.763 | 1900 |
| Everest | Népal Tibet | 27.9881 | 86.925 | 1650 |
| Dune 45 | Namibie | -24.728 | 15.472 | 620 |
| Bora Bora | Mont Otemanu Polynésie | -16.504 | -151.734 | 1100 |
| Mont Erebus | Île de Ross Antarctique | -77.53 | 167.17 | 900 |

## 2. Constructions titanesques

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Grande Muraille de Chine | Badaling | 40.3597 | 116.0201 | 360 |
| Barrage LG2 | Robert Bourassa Québec | 53.78572 | -77.45432 | 1400 |
| Canal de Panama | Écluses de Miraflores | 8.996 | -79.591 | 880 |
| Pyramides de Gizeh | Égypte | 29.9792 | 31.1342 | 390 |
| Golden Gate | San Francisco | 37.8199 | -122.4783 | 1300 |
| Barrage Hoover | Nevada Arizona | 36.0156 | -114.7378 | 510 |
| Barrage Itaipu | Brésil Paraguay | -25.408 | -54.588 | 2100 |
| Canal de Suez | Ismaïlia Égypte | 30.585 | 32.315 | 920 |

## 3. Chutes et cascades

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Chutes Victoria | Zambie Zimbabwe | -17.924 | 25.856 | 900 |
| Gorge du Diable | Iguazu Argentine Brésil | -25.695 | -54.437 | 450 |
| Chute Montmorency | Québec | 46.8906 | -71.147 | 220 |
| Salto Angel | Venezuela | 5.968 | -62.536 | 520 |
| Dettifoss | Islande | 65.814 | -16.384 | 310 |
| Chutes du Rhin | Suisse | 47.678 | 8.615 | 340 |
| Chutes de Kaieteur | Guyana | 5.175 | -59.481 | 360 |
| Chutes du Nil Bleu | Éthiopie | 11.491 | 37.588 | 560 |

## 4. Canyons et gorges

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Horseshoe Bend | Arizona | 36.879 | -111.51 | 1100 |
| Gorges du Verdon | Point Sublime France | 43.795 | 6.398 | 660 |
| Canyon de Colca | Pérou | -15.61 | -71.904 | 820 |
| Canyon de la Fish River | Namibie | -27.59 | 17.61 | 1600 |
| Gorges du Tigre | Yunnan Chine | 27.23 | 100.13 | 740 |
| Canyon de Waimea | Kauai Hawaï | 22.072 | -159.661 | 1200 |
| Gorges du Tarn | Les Détroits France | 44.31 | 3.26 | 540 |
| Canyon de Blyde | Afrique du Sud | -24.57 | 30.8 | 1450 |

## 5. Toits du monde

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Mont Blanc | Alpes | 45.8326 | 6.8652 | 1200 |
| Cervin | Suisse Italie | 45.9763 | 7.6586 | 880 |
| Denali | Alaska | 63.069 | -151.007 | 2100 |
| Aconcagua | Argentine | -32.653 | -70.011 | 1750 |
| K2 | Karakoram | 35.881 | 76.515 | 1400 |
| Kilimandjaro | Tanzanie | -3.076 | 37.353 | 2200 |
| Mont Cook | Nouvelle Zélande | -43.595 | 170.142 | 1280 |
| Puncak Jaya | Papouasie Indonésie | -4.078 | 137.158 | 1100 |

## 6. Volcans

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Mont Fuji | Japon | 35.3606 | 138.7274 | 990 |
| Vésuve | Italie | 40.821 | 14.426 | 820 |
| Etna | Sicile | 37.751 | 14.993 | 1250 |
| Bromo | Java Indonésie | -7.942 | 112.953 | 760 |
| Kilauea | Hawaï | 19.407 | -155.283 | 1800 |
| Nyiragongo | Congo Kinshasa | -1.52 | 29.25 | 1700 |
| Cotopaxi | Équateur | -0.681 | -78.437 | 940 |
| Piton de la Fournaise | La Réunion | -21.244 | 55.708 | 1380 |

## 7. Déserts

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Sahara | Erg Chebbi Maroc | 31.15 | -3.98 | 780 |
| Rub al Khali | Liwa Émirats | 22.98 | 53.79 | 940 |
| Gobi | Khongoryn Els Mongolie | 43.76 | 102.31 | 1600 |
| Atacama | Vallée de la Lune Chili | -22.924 | -68.295 | 810 |
| Uluru | Australie | -25.344 | 131.036 | 2600 |
| Vallée de la Mort | Badwater Californie | 36.23 | -116.767 | 1120 |
| Wadi Rum | Jordanie | 29.576 | 35.42 | 1500 |
| Désert du Thar | Sam Inde | 26.83 | 70.53 | 690 |

## 8. Mondes de glace

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Antarctique | Vallée Taylor | -77.72 | 162.27 | 2800 |
| Groenland | Fjord de glace Ilulissat | 69.16 | -50.98 | 3200 |
| Glacier Perito Moreno | Argentine | -50.48 | -73.04 | 980 |
| Mer de Glace | Chamonix France | 45.917 | 6.94 | 770 |
| Glacier Athabasca | Alberta | 52.19 | -117.26 | 1540 |
| Lagune de Jokulsarlon | Islande | 64.05 | -16.18 | 1200 |
| Glacier Franz Josef | Nouvelle Zélande | -43.49 | 170.18 | 860 |
| Svalbard | Glacier de Monaco | 79.49 | 12.56 | 2600 |

## 9. Îles et lagons

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Grande Barrière de corail | Île Heron Australie | -23.442 | 151.914 | 1250 |
| Maldives | Malé | 4.175 | 73.51 | 2400 |
| Seychelles | Anse Source Argent | -4.371 | 55.827 | 420 |
| Santorin | Caldeira Grèce | 36.404 | 25.396 | 5400 |
| Galapagos | Bartolomé Équateur | -0.285 | -90.55 | 980 |
| Île de Pâques | Rano Kau Chili | -27.186 | -109.435 | 1850 |
| Fidji | Île Monuriki | -17.609 | 177.039 | 920 |
| Palawan | El Nido Philippines | 11.15 | 119.32 | 1360 |

## 10. Fjords et falaises

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Fjord du Saguenay | Cap Trinité Québec | 48.36 | -70.34 | 1300 |
| Geirangerfjord | Sept Soeurs Norvège | 62.107 | 7.095 | 1450 |
| Milford Sound | Pic Mitre Nouvelle Zélande | -44.636 | 167.836 | 1680 |
| Falaises de Moher | Irlande | 52.972 | -9.43 | 550 |
| Étretat | Porte Aval France | 49.707 | 0.195 | 350 |
| Douze Apôtres | Victoria Australie | -38.665 | 143.104 | 490 |
| Cap de Bonne Espérance | Afrique du Sud | -34.357 | 18.474 | 920 |
| Baie de Ha Long | Vietnam | 20.85 | 107.09 | 1720 |

## 11. Fleuves et deltas

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Delta du Nil | Rosette Égypte | 31.47 | 30.36 | 2150 |
| Delta du Gange | Sundarbans Bangladesh | 21.93 | 89.59 | 4200 |
| Delta de la Léna | Sibérie | 72.5 | 126.7 | 8800 |
| Delta du Mékong | Vietnam | 9.63 | 106.52 | 4900 |
| Delta de Okavango | Botswana | -19.3 | 22.8 | 3200 |
| Mississippi | Louisiane | 29.15 | -89.25 | 5400 |
| Danube | Sulina Roumanie | 45.16 | 29.66 | 1850 |
| Saint Laurent | Tadoussac Québec | 48.134 | -69.71 | 2300 |

## 12. Lacs extraordinaires

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Lac Baïkal | Olkhon Russie | 53.2 | 107.34 | 2800 |
| Lac Titicaca | Île du Soleil Bolivie | -16.02 | -69.18 | 3100 |
| Mer Morte | Littoral de Ein Gedi | 31.46 | 35.4 | 1600 |
| Lac Louise | Alberta | 51.416 | -116.218 | 1800 |
| Lac de cratère | Île Wizard Oregon | 42.94 | -122.15 | 1200 |
| Lac Natron | Tanzanie | -2.36 | 36 | 3500 |
| Lac Toba | Samosir Indonésie | 2.65 | 98.86 | 7800 |
| Lac Léman | Château de Chillon Suisse | 46.414 | 6.9275 | 300 |

## 13. Héritage humain

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Machu Picchu | Pérou | -13.1631 | -72.545 | 430 |
| Pétra | Jordanie | 30.322 | 35.451 | 360 |
| Angkor Vat | Cambodge | 13.4125 | 103.867 | 1250 |
| Taj Mahal | Agra Inde | 27.1751 | 78.0421 | 330 |
| Colisée | Rome Italie | 41.8902 | 12.4922 | 290 |
| Chichen Itza | Mexique | 20.6829 | -88.5686 | 230 |
| Borobudur | Java Indonésie | -7.6079 | 110.2038 | 270 |
| Grand Zimbabwe | Zimbabwe | -20.267 | 30.934 | 520 |

## 14. Villes du monde

| Lieu | Repère | Latitude | Longitude | Largeur (m) |
| --- | --- | ---: | ---: | ---: |
| Montréal | Mont Royal Québec | 45.504 | -73.587 | 970 |
| Rio de Janeiro | Pain de Sucre Brésil | -22.949 | -43.156 | 690 |
| Paris | Tour Eiffel France | 48.8583 | 2.2945 | 610 |
| Istanbul | Bosphore Turquie | 41.045 | 29.034 | 1750 |
| Hong Kong | Port Victoria | 22.29 | 114.17 | 2100 |
| Sydney | Baie de Sydney Australie | -33.853 | 151.213 | 1050 |
| Le Cap | Montagne de la Table | -33.962 | 18.41 | 1800 |
| New York | Liberté sur Hudson | 40.6892 | -74.0445 | 280 |
