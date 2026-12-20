# Fairlady Studio · Banque et banc d’écoute

Choisir **Fairlady** dans le lanceur. Une carte ouvre directement la recette et ses réglages. Le retour par **F6** coupe la synthèse et rouvre la banque. Sauvegarder avant de changer de carte. Tous les essais et toutes les sauvegardes restent dans Fairlady.

## Choisir le bon moteur

| Famille | Ce qui est modifiable |
|---|---|
| Z31 du 17 juillet, Z31 V8, K10 350, 6,2 IDI et 6BT | Bloc, séquence, admission, injection ou carburateur selon le modèle, onde harmonique ou impulsion diesel, deux chambres, boîte, banc et égalisation |
| Viper, Gallardo, Cobra, Devil V4, V6 et V8 | De 1 à 12 cylindres, bancs, phase, corrections des primaires, lignes séparées, turbo optionnel, reprise. La Cobra ouvre le bloc seul. Désactiver ce réglage pour libérer la ligne. |
| Dix instruments mono OASIS | Paramètres du profil sonore natif. La motomarine a sa turbine à eau, le Bercomac son rotor et ses actionneurs, les diesels leur charge de pompe. Le banc commun fournit régime et charge. Il ne simule pas le déplacement réel d’un bateau ou d’un souffleur. |
| GT94 originale et GT94 verte | Deux variantes V8 fixes. Ordre, bancs, conduit, ligne, orientation de tête, isolation, pneus et ambiance. La verte possède aussi deux sorties Devil réglables. |
| Ford Grognon R2 et WRX | Fiches mécaniques avec courbe à dix points, cabine et console stéréo. F10 ouvre le Ford. L’ancien F190 mono demeure accessible sur sa carte distincte. |

La page **Banc** des cartes historiques trace la courbe utilisée par la simulation. Le point vert suit le régime. Les réglages de la pédale, du frein du banc, de la pente et du master restent accessibles. Les boutons de **solo** à droite isolent une source sans modifier la sauvegarde. Recliquer la réintègre au mix. Un mécanisme peut rester silencieux tant qu’il est déchargé ou que son rayonnement est nul. Les soupapes du simulateur mono se jugent en décélération. La piste de boîte demande un rapport engagé. Dans le DSP à écoulement, le souffle du turbo passe par l’admission. Les EQ de pistes apparaissent quand on les active dans **Console**. Dans la console Fairlady classique, activer un carter initialement muet amorce son rayonnement à 0,002.

Les mémoires **A, B et C** des cartes historiques partent de la référence. Les flèches copient vers la mémoire suivante. **Sauver** écrit une fiche texte dans le dossier Studio local et vérifie sa relecture. **Charger** reprend la mémoire sélectionnée, **Origine** la remet au réglage initial. Déposer une fiche **.flpatch** ouvre la recette en A et garde la référence en B et C. Le fichier conserve la famille de synthèse, les paramètres accessibles et l’ordre des cylindres. Il nécessite toujours le DSP de cette famille. Les connexions se font selon la famille. Le studio ne permet pas de câbler librement des modules entre DSP différents.

## Ford 6,6 TD et WRX 2,0 T

Les deux cartes de tête ont leurs propres mémoires **A/B** et un format de fiche distinct. Sur le Ford, ouvrir **Injection** puis copier A en B avec les quatre effets coupés. À partir de la fiche d’origine, A donne la R2 et B retrouve la première version, avec son gain initial. Quatre paramètres acoustiques permettent d’isoler la flexion longitudinale, la différence de trajet entre les groupes de trois cylindres, les chocs de culasse et la dispersion d’injection. La turbine et la ligne de sortie restent communes. Ces choix sont des hypothèses d’écoute. Le couple et les rapports restent identiques.

### Première écoute

1. Choisir **Ford**, maintenir le frein avec S ou LT pour immobiliser le camion en prise. Passer de l’extérieur à l’habitacle, puis couper et remettre **Relief**. Sur F5, écouter la piste Caisse en solo. La vibration du support change, le compte-tours reste à 700 tr/min.
2. Choisir **WRX**, copier A vers B, sélectionner B et activer **Primaires égaux**. Comparer A et B pendant une accélération. La longueur moyenne et l’ordre d’allumage restent identiques. Seule la distribution des trajets change. Les mémoires partagent le mouvement en cours.
3. Sur **F5**, mettre la piste Sortie en solo. Sur **Collecteur** ou **Air et ligne**, cliquer successivement sur Collecteur, Turbine, Avant pot, Sortie. Le point d’écoute remplace la source de cette tranche en conservant son traitement. Pour entendre le signal sans l’isolation de la cabine, choisir **Direct** sur cette tranche. Revenir à **Sortie** et effacer les solos avant de juger le mix complet.
4. Pour travailler la reprise, accélérer, laisser monter les rapports, relâcher puis remettre les gaz sur une pente de 4 %. Comparer la pression du turbo, le régime, le glissement ou l’embrayage, le couple et le bruit de boîte.

**W / S**, RT / LT ou les deux curseurs pilotent le véhicule. Les curseurs restent en position. Espace les relâche. **Arrêt 0** remet le véhicule au départ. **À plat** annule pente et frein du banc. **Maj + glisser** affine le réglage par un facteur dix. **M** coupe la sortie générale. **F11** bascule le plein écran.

## Données et limites

| Base | Données de référence | Choix de simulation |
|---|---|---|
| Ford 401 turbo diesel, courbe 1991 de 170 hp bruts | Six en ligne, 1-5-3-6-2-4, 4,40 × 4,40 po, ralenti 700 à 750 tr/min, 403 lb·pi à 1 800 tr/min et 167 hp nets à 2 600 tr/min | Châssis court du F190 du jeu, 4 200 kg, pont 4,30, roues arrière jumelées. AT545 à quatre rapports avec convertisseur. Cible sous charge à 2 600 tr/min. Le régime maximal à vide dépend du régulateur réel. |
| Impreza WRX américaine 2002 | Boxer turbo de 1 994 cm³, 1-3-2-4, 92 × 75 mm, ralenti de référence 750 tr/min, 294 Nm à 4 000 tr/min et 169 kW à 6 000 tr/min | Boîte cinq rapports avec embrayage et passages assistés, pont 3,90. Régulation choisie à 7 000 tr/min. Primaires estimés à 39, 123, 46 et 131 cm par numéro de cylindre. |

**DOC** indique l’origine du réglage de référence. **EST** signale une estimation ou un choix du simulateur. **MIX** indique les réglages d’écoute. Une étoile marque les écarts par rapport à la base. Sur **F4**, les deux points documentés par moteur viennent du couple publié et de la conversion de la puissance nette en couple. Les points intermédiaires Ford suivent une lecture du graphe. Le point de ralenti Ford et le reste de la courbe Subaru sont estimés. La ligne est l’enveloppe nette, le point vert le couple délivré. La pression transitoire réduit le remplissage pendant la montée en charge. Modifier un tube modifie le son, sans recalculer la courbe de couple au banc.

Le bloc, les tubes, les volumes, les supports, la caisse et les pneus sont des modèles acoustiques simplifiés. Les modes de résonance, l’injection, les longueurs de conduits, la loi du convertisseur, les niveaux relatifs, l’isolation et les pneus demandent encore des mesures sur les véhicules. La géométrie et l’ordre d’allumage déterminent les événements. Le studio n’utilise ni bande-son enregistrée ni couche Devil.

À 700 tr/min, le six cylindres quatre temps produit 35 combustions par seconde. Un modèle de flexion oppose les deux bouts du bloc au centre. Le support réglé près de 23,5 Hz renforce la composante à deux cycles par tour, soit 23,3 Hz. Ce choix vise la pulsation ressentie d’un six à environ 467 tr/min. **Relief** renforce le support et l’échappement sans toucher au régime ni au couple. La composante à 23 Hz dépend beaucoup du système d’écoute.

## De la pièce au mixeur

| Page | Réglage et effet |
|---|---|
| Moteur · F2 | Alésage, course et compression pour l’impulsion. Inertie pour la réponse au gaz. Durée de combustion, dispersion, résonance et amortissement pour l’attaque. Cliquer sur un cylindre le permute avec le suivant. |
| Collecteur | Un tube par cylindre, de 0,10 à 2,40 m. Le retard varie avec la température des gaz. Le volume du collecteur et la turbine modifient les résonances et les aigus. |
| Air et ligne | Conduit, entrée et plénum pour l’admission. Pression de 0 à 1,6 bar et réponse de 0,05 à 1,6 s. Descente, réflexion du silencieux, absorption et diamètre de sortie pour l’échappement. |
| Transmission | Rapports, pont, passage, masse, traînée et capacité du convertisseur Ford. La charge et le régime pilotent le son. |
| Pneus | Empreinte statique estimée par pneu à partir du poids par roue, de la pression et de la largeur utile. Les 20 à 115 pavés par tour donnent la cadence. Le pas variable, le contact, la gomme et le sol modifient le spectre. Asphalte, béton et gravier sont disponibles. |
| Carrosserie | Vitrage, isolation, résonance des panneaux, supports de 15 à 95 Hz, couplage, ouverture, vent, place de l’auditeur et choc de boîte. Écoute stéréo fixe. |
| Couple · F4 | Dix ordonnées réglables de 0 à 1 200 Nm. Les abscisses se modifient dans la fiche. |
| Console · F5 | Bloc, distribution, admission, turbo, sortie, boîte, roulement et caisse. Gain de −60 à +12 dB, panoramique, coupe-bas de 15 à 500 Hz, coupe-haut de 600 à 20 000 Hz, mute, solo, crête et RMS par tranche. Routage vers avant, arrière, structure, dehors ou direct. Master de −24 à +12 dB avec affichage de la réduction du limiteur. |

## Sauvegarder et importer

**Sauver** écrit la mémoire active dans le dossier Studio sous la racine FairladyLab, normalement `%LOCALAPPDATA%\FairladyLab\Studio`. La version précédente devient un fichier `.bak`. **Dossier** ouvre le répertoire. **Charger** rappelle la mémoire choisie. **Origine** réinitialise la mémoire active. Sauvegarder avant de quitter ou de changer de modèle. Les deux mémoires sont réinitialisées à l’ouverture d’un modèle.

Une fiche texte partielle hérite de sa base. Déposer un seul fichier `.flrig` dans la fenêtre charge la fiche en A et garde la référence en B. Exemple de variante à quatre tubes égaux, en mètres, avec le séparateur décimal point.

```text
FairladyRig 2 WRX02
order 1 3 2 4
tube[0] 0.8475
tube[1] 0.8475
tube[2] 0.8475
tube[3] 0.8475
```

Pour le camion, utiliser `FairladyRig 2 Ford66`. Les anciennes fiches de version 1 sont lues avec le réglage Ford initial. Sauver une fiche complète donne toutes les clés. La ligne `rpm` contient dix régimes strictement croissants et `nm0` à `nm9` leurs couples. Les tubes sont indexés à partir de zéro, les cylindres à partir de un. Un ordre invalide, une clé inconnue, un doublon ou une valeur hors plage annule le chargement.

## Vérification

Le test `rack_check` compare chaque carte historique à son chemin audio initial sur une commande de banc identique. Il vérifie le rechargement, une modification du bloc et, sur les lignes ouvertes, le solo et une modification de la géométrie.

Le test `studio_check` vérifie les deux cylindrées, les couples de référence, les fréquences du ralenti, les solos, le silence, le changement de tubes, le rechargement, les limites et les passages de rapports. Passer un dossier existant en argument à cet exécutable écrit les deux parcours bruts de 32 s en stéréo 48 kHz flottant 32 bits. Les fichiers Ford66.f32 et WRX02.f32 y seront remplacés.

| Temps | Essai |
|---|---|
| 0 à 4 s | Frein maintenu, extérieur puis habitacle à 2 s |
| 4 à 14 s | Ouverture progressive jusqu’à 88 % et accélération |
| 14 à 17 s | Allègement à 17 % |
| 17 à 25 s | Pleins gaz à 4 % de pente, extérieur à 19 s, retour à plat à 23 s |
| 25 à 32 s | Lever de pied en cabine, freinage à 27 s |

## Documents techniques

- [Ford 1991, caractéristiques et courbe du 6,6 L, page 5](https://www.dtnaecomponents.com/Ford/DataBooks/1991Ford600Through9000SeriesDataBook/1991Ford600Through9000SeriesDataBookEnginesDiesel.pdf#page=5)
- [Ford, diagnostic du 6,6 et du 7,8, section 19-6](https://www.dtnaecomponents.com/Ford/DieselEngine/19866_6LiterAnd7_8LiterDieselEngineInstructorsGuide/Ford19866_6LiterAnd7_8LiterDieselEngineInstructorsGuideDieselDiagnostics.pdf#page=7)
- [Ford 1991, transmissions](https://www.dtnaecomponents.com/Ford/DataBooks/1991Ford600Through9000SeriesDataBook/1991Ford600Through9000SeriesDataBookClutchDrivelineTransmission.pdf#page=17)
- [Subaru Impreza 2002, manuel d’atelier, caractéristiques générales](https://www.seccs.org/tech/2002%20WRX/Service%20Manual/1%20-%20General%20Info.pdf#page=8)
