# Enrichir une zone d’eau dans OASIS

Le masque géographique décrit ce qui est couvert d’eau. La profondeur se mesure en mètres sous la surface. Le matériau du fond reste indépendant de ces deux données.

## Import hors ligne

Avec Python, NumPy et GDAL, choisir une fenêtre sur une carte de classes [ESA WorldCover 2021 v200](https://esa-worldcover.org/en/data-access). Les entrées sont des rasters géoréférencés à une bande. Le fichier de sortie va dans `assets/earth/water/`. La compilation de l’atlas copie les fenêtres dans le répertoire du jeu.

```sh
python tools/build_water_survey.py "$WORLD_COVER" assets/earth/water/secteur.owt \
    --bounds "$OUEST" "$SUD" "$EST" "$NORD" --size "$COLONNES" "$LIGNES" \
    --body lake --depth "$PROFONDEURS" --bed "$FONDS"
```

Les bornes sont en degrés WGS84. Utiliser la résolution de la donnée source et des fenêtres disjointes, au plus 16 777 216 pixels par fenêtre. Scinder les fenêtres qui traversent le méridien de changement de date. Une fenêtre couvre un type de plan d’eau. Le compilateur conserve le voisin le plus proche et écrit quatre octets par pixel, dont trois pour la profondeur en millimètres.

- La classe 80 indique une eau permanente. Les classes 90 et 95 signalent un milieu humide ou une mangrove. Elles ne suffisent pas à inonder un sol sec. Les autres classes laissent l’atlas intact.
- `--body` accepte `open` par défaut, `river`, `wetland`, `lake`, `deep-lake`, `sea` et `ocean`. Choisir `deep-lake` sur indication hydrographique.
- `--depth` est facultatif. Fournir la profondeur positive sous la surface en mètres. Les pixels sans valeur ou de profondeur nulle conservent le profil existant. Les données régionales de Kénogami estiment la profondeur à partir des berges. En océan, les sondages locaux ont priorité sur la grille ETOPO à 0,2°. Entre les sondages, le relief détaillé et la pente du rivage sont estimés. En l’absence de grille, le profil océanique est procédural. Les autres eaux sans profondeur connue conservent le film de contact de 14 cm.
- `--bed` est facultatif. Les codes sont 0 pour le matériau par défaut, 1 pour le sable, 2 pour la boue, 3 pour les éboulis, 4 pour la roche et 5 pour la tourbe représentée par la mousse. Par défaut, les lacs profonds et les mers ont un fond de boue. En océan, le fond est sableux jusqu’à 48 m, puis boueux. Les rivières, marécages et lacs ordinaires conservent le terrain disponible sous l’eau. Le tronçon dynamique garde la priorité.
- Consigner la date, la licence, la provenance, les unités et les limites des relevés avec la fenêtre. Les observations modernes demandent une vérification avant de modifier un lieu de 1994.

## Vie marine

Les zones classées `ocean` ou `sea` avec une profondeur positive partagent les mêmes règles. Un relevé de mer intérieure doit donc fournir une profondeur pour activer la plongée. Les positions potentielles sont attachées aux coordonnées géographiques. Le climat des terres voisines, les embouchures, la latitude, le substrat et la profondeur déterminent lesquelles sont occupées. Les rivières, les marécages et les lacs restent hors de ce peuplement.

La lumière disponible au fond se calcule avec les paramètres du rendu dans `src/core/MarineLight.inc`. Le modèle retient un seuil de 1 % de lumière diurne et une extinction complète à 52 m. Les algues restent en place la nuit. Ces réglages reproduisent la visibilité de la plongée et ne mesurent pas la transparence locale. Les habitats sont des estimations, sans parcours ni stations imposées.

## Vérification

```sh
g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/test_water_survey.cpp -o test_water_survey
python tools/test_water_survey.py "$ATLAS" ./test_water_survey
g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/test_marine_planet.cpp -o test_marine_planet
./test_marine_planet "$ATLAS"
g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/test_marine_geometry.cpp -o test_marine_geometry
./test_marine_geometry
```

Le test crée des GeoTIFF temporaires et vérifie les classes de fond, la profondeur lue par la motomarine et le sol, les limites de matière MG2 et les pixels sans donnée. Il n’installe aucune fenêtre dans le jeu. Le test de lancement à Kénogami utilise les données du dépôt.
