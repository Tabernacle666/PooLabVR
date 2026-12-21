# Aventure • Mac-Mac

Dans le lanceur integration, choisir team/aventure, compiler et jouer. En ligne de commande, build.bat puis run.bat. Le départ chantier de Kénogami reste disponible avec `run.bat chantier`.

Le point de repère est la chute Mac-Mac, Mpumalanga, Afrique du Sud, 25,00052° S, 30,81610° E. La dénivellation de référence est de 65 m. Sources géographiques [Mapcarta](https://mapcarta.com/24926144) et [South African History Online](https://sahistory.org.za/place/mac-mac-falls). Le relief local de la gorge, la division des deux nappes, les peuplements et les pistes sont une interprétation OASIS. L'eau utilise la couverture planétaire. Le débit de la cascade n'est pas simulé.

Le 90 pointe vers le sud. La piste de boue fatale commence environ 5 m devant lui et monte vers la chute. La parallèle de sable est à gauche, à une trentaine de mètres par la bande de terre. Les deux communiquent en haut. Les profondeurs initiales sont de 1 m et 76 cm. La recette géographique est indépendante du départ et reste dans l'atlas. Les ornières suivent la durée de vie habituelle de la session.

## Commandes Quest

À proximité du siège gauche, serrer progressivement une poignée pour embarquer. B maintenu pour descendre. Le moteur tourne déjà. Première longue engagée. Gâchette droite pour les gaz, gauche pour le frein. L'embrayage accompagne le changement de vitesse et le démarrage.

| Entrée | Près du siège | En conduite |
|---|---|---|
| A | Déployer ou replier la toile | Essuie-glaces |
| B court | Basculer le pare-brise | Basculer le pare-brise |
| X | Poser ou retirer la roue de secours | Frein de stationnement |
| Gâchette gauche + A | Ouvrir ou fermer le capot | Frein et essuie-glaces |
| Clic du stick gauche | Recentrage habituel | Replacer le 90 |

Tenir le volant avec un ou deux grips. Relâcher à droite pour approcher un levier. La prise surlignée guide le gant. Les changements de prise préservent l'angle du volant. Le stick gauche offre une direction de secours.

- Le grand levier suit un H. Vers l'avant, R tout à gauche puis 1, 3 et 5. Vers l'arrière, 2 et 4. Traverser le point mort pour changer de couloir. Lâcher le grip pour valider la fin du geste.
- Sur le petit levier, pousser pour les courtes, tirer pour les longues, relâcher au centre pour le neutre. Changer de gamme à moins de 5 km/h. Un geste latéral à gauche verrouille le différentiel central, à droite le libère.
- Lever le frein à main ou le repousser, ou utiliser X.

## Fabrication

Le volant est à gauche pour permettre le changement de rapport de la main droite. Le modèle sans marques utilise un empattement de 2 360 mm et les rapports LT77 et LT230 du [catalogue 1991](https://autocatalogarchive.com/wp-content/uploads/2017/05/Land-Rover-Defender-1991-UK.pdf). Les pneus reprennent la géométrie nominale du [Bogger B-150](https://www.intercotire.com/tire/bogger) de 35,3 po, avec une sculpture directionnelle originale à trois longueurs, jantes noires 15 × 8,5 et rehausse de 50,8 mm. La sculpture, les réglages des ressorts et la synthèse sonore sont des choix de modélisation. Les butées limitent la compression, sans découpe de la carrosserie.

Le paquet livré suffit au jeu. Pour régénérer les volumes, lancer `python tools/build_aventure.py` avec NumPy. Le contrôle portable `tools/test_aventure.cpp` prend en argument le dossier earth préparé. Il vérifie les deux sols, la direction à une main, les deux leviers et la mise en mouvement. La compilation Windows et la sensation au casque restent à vérifier sur la machine cible.
