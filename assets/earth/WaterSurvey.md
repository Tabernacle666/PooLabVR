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
- `--body` accepte `open` par défaut, `river`, `wetland`, `lake`, `deep-lake`, `sea` et `ocean`. Choisir `deep-lake` sur indication hydrographique. Le profil comprimé de la plongée aux Fidji reste local.
- `--depth` est facultatif. Fournir la profondeur positive sous la surface en mètres. Les pixels sans valeur ou de profondeur nulle conservent le profil existant. Les données régionales de Kénogami estiment la profondeur à partir des berges. Sans profil local, le film historique de 14 cm reste une approximation de contact. La grille océanique à 0,2 degré reste une indication optique au large.
- `--bed` est facultatif. Les codes sont 0 pour le matériau par défaut, 1 pour le sable, 2 pour la boue, 3 pour les éboulis, 4 pour la roche et 5 pour la tourbe représentée par la mousse. Les lacs profonds, mers et océans prennent la boue de Marine par défaut. Les rivières, marécages et lacs ordinaires conservent le terrain disponible sous l’eau. Le tronçon dynamique garde la priorité.
- Consigner la date, la licence, la provenance, les unités et les limites des relevés avec la fenêtre. Les observations modernes demandent une vérification avant de modifier un lieu de 1994.

## Vérification

```sh
g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/test_water_survey.cpp -o test_water_survey
python tools/test_water_survey.py "$ATLAS" ./test_water_survey
```

Le test crée des GeoTIFF temporaires et vérifie les classes de fond, la profondeur lue par la motomarine et le sol, les limites de matière MG2 et les pixels sans donnée. Il n’installe aucune fenêtre dans le jeu. Le test de lancement à Kénogami utilise les données du dépôt.
