# Capacités · accueil de la souffleuse Bercomac

Branche `team/capacites` · [modèle Blender et repères](CAPACITES_BERCOMAC_BLENDER.md) · [banc C++ autonome](../tools/test_bercomac_contract.cpp)

Le pilote accroche la souffleuse et entend immédiatement le GX390 au ralenti. Au premier contact, le moteur encaisse la charge, le papillon ouvre, le son se remplit et la portée augmente avec le régime. L’objectif sous charge est **2 200 tr/min**. Quand l’entrée déborde, le surplus reste devant la machine. Une fois la passe terminée, le jet se vide, le moteur redescend au ralenti et le bourrelet retombe au repos MT2. La boucle doit fonctionner sur le terrain déjà déformé.

Étape 1 livrée dans le code, modèle 48 po avec GX390, au repos près de la gratte. Les comportements ci-dessous décrivent la suite. Le banc autonome reste distinct du jeu.

## 1 · Un seul attelage

- Le lanceur et `BetaVehicleManager.h` chargent le GLB autonome avec ses pivots dans la session FourTrax de Montréal. Le retour à l’origine replace la souffleuse. En conservant cette origine indépendante, faire passer la tête du stationnement à l’attelage.
- Dans `VehicleFourTraxSession.h`, remplacer le masque unique `implement_` par trois groupes, support commun, tête de gratte et souffleuse. Revoir `ParkedPart`, `ParkBlade` et `Apply` ensemble. L’état actif est exclusif, libre, gratte ou souffleuse. Garder la lame détachée à son ancre monde en double précision. Le support et le câble ne se déplacent qu’une fois. Utiliser le même treuil, le même pivot de relevage et le transform neutre de YAW pour BRC_ROOT.
- Emplacements vus du pilote, gratte à −3 m, souffleuse à −1,5 m. B bref accroche l’outil libre le plus proche du raccord et décroche l’outil actif là où il est. Départager les distances égales en faveur de la gratte. B maintenu conserve la sortie et B bref à pied conserve la pelle. Le bouton de relevage gauche agit sur l’outil actif. Retour à l’origine avec le VTT, les deux outils reviennent à leurs places sans effacer les traces.
- Dans `VehicleFourTraxDynamics.h`, conserver les réglages, la transmission, le couple et les quatre traces de Moteur. Le GX390 a son propre arbre. Dans `VehicleBigRedSoil.h::Resolve`, choisir une seule branche de travail. Le chemin gratte utilise encore `PlowSweep`. La souffleuse évalue la résistance sans éditer le sol puis prélève une fois sur le déplacement résolu. Utiliser les coins transformés de BRC_INTAKE, y compris en virage et sur pente. Le neutre mécanique est à 0°, la commande basse existante atteint −8° avant compensation du contact. Recalculer le flottement depuis les patins de la tête retenue.
- L’ensemble pèse plus de 200 lb (90,7 kg). Mesurer ou régler la masse et le centre de gravité au-delà de cette borne. Répartir le poids entre l’attache, les patins et les roulettes, puis transférer la charge au VTT au relevage. Résoudre le moment de tangage et la réaction au bord d’attaque avant la motricité. La souffleuse ne doit pas escalader un tas par correction de hauteur. Quand la résistance dépasse l’adhérence ou le couple disponible, les pneus patinent, le VTT glisse ou son moteur cale. Tester la même butte sans outil puis avec outil. Le GX390 reste mécaniquement indépendant.
- Stick gauche avec souffleuse attelée, X tourne la goulotte, Y règle le déflecteur. Arbitrer avec la caméra existante, préserver le clic de retour et restaurer la commande de caméra au dételage. Les axes ne sont pas encore affectés à la souffleuse stationnée.

## 2 · Charge et réponse du GX390

[Honda, manuel © 1990](https://www.pressurewashersdirect.com/manuals/hondagx240_gx270_gx340_gx390manual_secured.pdf) donne 389 cm³, 88 × 64 mm, un ralenti de 1 400 ± 150 tr/min et un couple maximal de 2,7 kgf·m vers 2 500 tr/min. La consigne de travail vient du joueur. [Le manuel 700480-1](https://salempwr.com/content/bercomacmanuals/700480-1-EN.pdf) cite notamment les GX610 et GX620. L’association GX390 et Bercomac dans le jeu reste un choix de conception.

1. À l’accrochage, initialiser le moteur au ralenti. Au pas physique existant de 120 Hz, détecter la matière accessible à la lèvre et le contenu encore en transit dans le caisson. Une courte hystérésis de contact évite le pompage entre deux cellules. Lever la tête coupe la prise dès qu’elle quitte la matière. Laisser finir le contenu et les vols engagés. Au décrochage, couper l’allumage, dissiper l’inertie, déposer tout résidu au pied de l’outil avant un déplacement de son ancre.
2. Régulateur proportionnel-intégral borné avec anti-saturation, suivi d’un retard de papillon. Intégrer `J × dω/dt = couple moteur − pertes − couple outil ramené au vilebrequin`. Inclure les inerties ramenées par le carré des rapports de vitesse. Les couples de coupe, de transport et d’éjection consomment le même budget. Une surcharge réduit la vitesse et la portée. Éviter toute affectation directe du régime à la consigne en cours de travail.
3. La force longitudinale du VTT vient de la coupe et de l’accumulation contre le caisson. La réaction du jet dépend du débit massique et du changement de vitesse, avec moment au point d’application. À 24,384 kg/s et 12 m/s, la seule contribution de sortie atteint environ 293 N, dont 146 N vers la gauche en repère véhicule. Soustraire le flux entrant dans le même repère. Éviter de compter deux fois l’effort de coupe et de débiter la puissance du GX390 aux roues.
4. Un cycle de monocylindre quatre temps couvre 720°, donc 18,33 combustions possibles par seconde à 2 200 tr/min. Garder la phase moteur indépendante du rendu. Déclencher les ratés sur des cycles identifiés quand le moteur peine, avec graine reproductible et injection forcée pour test. Un raté supprime le travail du cycle et la même impulsion sonore. Interdire les ratés aléatoires à vide stable.
5. Ajouter un profil GX390 distinct dans `VehicleEngineDsp.h/.cpp`. Alimenter une voix moteur spatialisée en BRC_GX390 par régime, papillon, charge et événement de raté horodaté. Conserver la voix du FourTrax. La phase entraîne la tringlerie, les vis et l’éventail. Le passage des quatre pales à 880 tr/min donne 58,7 Hz. Le bruit d’air varie avec la turbine et le bruit de neige avec le débit réel.

## 3 · Débit sans simulation de fluide

Pour une coupe rectangulaire pleine de 10 cm à 4 km/h, `Q = largeur × épaisseur × vitesse normale`. Le débit d’entrée réel est l’intégrale des recouvrements sur les colonnes rencontrées. Conversion en pieds cubes par minute, `CFM = Q en m³/s × 60 / 0,028316846592`.

| Largeur | m³/s en place | CFM de neige | kg/s à 180 kg/m³ | L par 1/24 s |
|---|---:|---:|---:|---:|
| 48 po · 1,2192 m | 0,13547 | 287,0 | 24,384 | 5,64 |

La masse volumique vient de `SoilPatch.h::PowderSnow`. Les CFM d’air exigent une seconde estimation, section libre de la goulotte × vitesse moyenne d’air. À titre de calcul, une sortie circulaire de 150 mm et 14 m/s donne 524 CFM d’air à vide. Remplacer la section par celle du GLB et caler la vitesse sur l’éventail. Faire varier le souffle avec le régime et l’obstruction. Aucune cote de débit constructeur confirmée. Ces CFM d’air guident le visuel et le son et ne créditent jamais le sol.

Le banc utilise 25 N·m à pleine ouverture, 2 N·m de pertes, J équivalent 0,105 kg·m², papillon à 100 ms, rendement de 65 %, rapport turbine/moteur 0,40 et vitesse de neige égale à 68 % de la vitesse de pointe du rotor de 381 mm. À 2 200 tr/min cela donne 880 tr/min et 11,94 m/s. Le rig adopte provisoirement une réduction supplémentaire de 5 pour la tarière.

Limiter la prise par le minimum de la demande, de la capacité mécanique des vis et de la puissance disponible. Le banc explore une capacité de 0,16 m³/s au régime de travail, proportionnelle aux tours, et réserve 5 % du couple utile. Le travail par kg inclut `v²/2 + g × élévation + énergie de désagrégation` avec 30 J/kg provisoires et 1 m de montée. À terme, employer la hauteur réelle et la résistance de la couche. La masse déjà dans le caisson reste comptée quand la vitesse chute. Le banc ne simule ni bourrage complet ni calage.

## 4 · De la lèvre au dépôt, une seule quantité de matière

1. Transformer le segment de lèvre précédent et courant dans le plan tangent de la région. Intégrer la bande réellement balayée et l’épaisseur accessible dans `ActiveDepth`. Garder la composition `ActiveHistory` de chaque tranche. Une tête immobile ne peut reprendre que la matière qui arrive dans le volume des vis. Sur l’asphalte nu, aucun prélèvement. Tester aussi la transition neige sur herbe. Une autre matière en contact charge le moteur selon sa résistance et conserve sa composition si elle est entraînée. Un fond rigide reste en place.
2. Débiter seulement le volume admis par la capacité restante du caisson. `SoilPatch::Extract` retourne une épaisseur, la multiplier par la surface de cellule. Garder un petit inventaire par composition avec âge de transit. Si deux flux se mélangent, pondérer les historiques par volume. Ne pas générer de neige depuis la commande du projecteur.
3. Extraire de `EarthSoilAdmission::Project` le chemin commun vers `SoilMobility::Supply`. Le projecteur manuel fournit quatre fois 8 L de matière neuve par tir. La souffleuse fournit exactement sa sortie d’inventaire et son historique. Débiter l’inventaire après acceptation de chaque paquet. En cas de refus, le conserver, limiter la prise suivante ou redéposer le résidu. Préserver `DepositParcel`, le premier contact balistique et la répartition par aire.
4. Transformer BRC_OUTLET et BRC_OUTLET_AIM avec les deux pivots de la chute et le relevage. Normaliser la différence en monde. La direction initiale vaut (0,5 · 0,70710678 · 0,5) dans le repère droite, haut, avant du VTT à plat. Ajouter à la vitesse relative de sortie celle du point d’éjection, y compris en virage. Projeter sur les axes east, north et up de la région. Les angles commandés au stick doivent coïncider avec le jet visible et son impact.
5. **Risque vérifié à la lecture de SoilMobility.h**. Dans le chemin `supplyFootprintM`, sortir de `InDomain` termine actuellement le vol sans transfert. Un disque de dépôt à cheval sur la frontière peut aussi inclure des poids que `Deposit` refusera. Avant validation planétaire, confier le paquet à la région voisine au premier franchissement, en coordonnées monde double précision avec vitesse, temps restant, historique et volume. Répartir le disque entre les propriétaires réels des cellules, sans double dépôt. Conserver les transferts en attente si le destinataire manque. Vérifier un départ à moins d’un mètre de la limite et un impact centré dessus.
6. Sur toute passe sans projecteur externe, vérifier à chaque pas que la somme des variations de volume du terrain, du caisson, du vol et des transferts en attente reste nulle à la tolérance numérique près. Inclure les pneus dans le bilan mobile. Ne jamais effacer un paquet lors d’un respawn.

## 5 · MT2 et poussière

Le pas physique traite la lèvre, le régulateur et les vols. Regrouper les prélèvements compatibles en paquets de volume, en conservant leur temps de départ. Émettre immédiatement le début et la fin d’une passe. Pour le flux continu, viser un paquet par intervalle de publication de 1/24 s et utiliser la cadence existante de la région. Éviter deux fenêtres de 41,7 ms en série, une pour l’émission et une pour la publication. Garder le jet apparent continu par interpolation, sans attendre le prochain dépôt pour le montrer.

| Zone | Signal et mouvement de la poudre visuelle |
|---|---|
| Devant les vis | Aux endroits où la lèvre prend de la neige, boucles courtes tangentes aux hélices qui convergent vers le centre |
| Derrière les vis | Tourbillon partiellement occulté dans la volute, lié à la phase et à la charge de l’éventail |
| Sortie de la chute | Halo entraîné par le jet, dispersion sur les bords, puis vent commun du monde |
| Impact | Émettre à la première collision réelle du paquet, en éventail tangent au talus, avec une brève remontée puis dérive |

Quatre sources visuelles mutualisées, intensité liée à la fraction de neige et au débit. Réutiliser le vent et la profondeur stéréo, mesurer le surdessin dans les deux yeux. Aucune cellule, collision, voix ni mise à jour CPU par flocon. Transporter les impacts comme événements compacts issus du premier contact. Couper l’émission à vide et laisser mourir les particules restantes. Les grains visuels ne modifient jamais le bilan.

Au-delà de la pente d’équilibre, réveiller uniquement les colonnes receveuses et leurs voisines instables. Après stabilisation, conserver le dépôt comme sol technique ordinaire, vider la file active et cesser les publications. Une empreinte de pneu ou une nouvelle passe peut réveiller la zone. Mesurer le temps CPU, GPU, les paquets, les cellules actives et les publications à vide, en charge et au repos sur la cible 72 Hz. Un GX390 au ralenti garde sa voix, sans travail de terrain.

## 6 · Recette et résultats de préparation

```sh
g++ -std=c++20 -O2 tools/test_bercomac_contract.cpp -o berco
./berco <répertoire-atlas-décompressé>
```

Banc exécuté sur les données de Montréal avec les assertions actives. Le premier test exerce le régulateur simplifié sous une demande constante. Le second injecte un paquet à 12 m/s depuis 1 m au-dessus du tarmac, VTT immobile. Les deux essais sont indépendants.

| Mesure du banc | 48 po |
|---|---:|
| Régime stabilisé | 2 200 tr/min |
| Ouverture simulée du papillon | 80,3 % |
| Minimum après un cycle manqué imposé | 2 094 tr/min |
| Retour au ralenti après 6 s | 1 399 tr/min |

Sur le tas NEIGE de la cour, 5,644 L extraits de six cellules, puis 5,644 L retrouvés au sol après 132 pas à 72 Hz. Dernière position en vol à 15,44 m horizontalement, composantes droite et avant égales. Bilan vérifié à 10⁻⁷ m³, aucun volume mobile ni travail de mobilité à la fin. Ce test reste dans une région. Il ne mesure ni le débit réel de la machine ni les performances VR.

### Conditions de livraison en jeu

- Rejouer les tests FourTrax, gratte, pelle, projecteur, mobilité et cour. Comparer une séquence de pilotage sans outil à la base Moteur, puis attacher et détacher chaque tête. Valider B bref, maintien, relevage et retour à l’origine au-dessus du même sol déformé.
- Passer à 4 km/h sur 10 cm de neige avec la 48 po, puis en plein tas, en biais, en recul, à l’arrêt, tête haute et à la transition vers le tarmac. Journaliser consigne, régime réel, papillon, couple, ratés, débit entrant et sortant, inventaire et réaction à l’attache. Vérifier le retard puis la reprise et la baisse de portée sous surcharge.
- Rejouer avec un talus sur le trajet, un arrêt en plein jet, un retour à l’origine et les deux cas de frontière. Vérifier la conservation globale et l’arrêt des publications après stabilisation. Vérifier les quatre zones de poussière et les deux moteurs audibles au casque, sous la même séquence de ratés.
