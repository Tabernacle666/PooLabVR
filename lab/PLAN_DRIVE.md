# Conduite VR · labo véhicules

## Commandes du labo

| Véhicule | Conduite libre en VR | Démo automatique et benchmark |
|---|---|---|
| Honda XL500R | `run.bat drive bike` | `run.bat demo bike` |
| Honda Big Red | `run.bat drive bigred` | `run.bat demo bigred` |
| Ford F-150 | `run.bat drive truck` | `run.bat demo truck` |

`drive` donne les commandes du véhicule au joueur. `demo` lance un parcours reproductible et laisse le joueur observer avec le suivi de tête OpenXR. Les deux modes utilisent le même terrain, le même véhicule, la même simulation et le même rig. Les feuillus d’OASIS se chargent par tuiles autour du joueur dans les six modes. La zone d’embarquement reste dégagée. Les arbres servent de repères visuels sans collision dans le labo. La démo journalise le véhicule, le scénario, la révision, les temps de frame et les événements de conduite pour l'analyse. Elle se termine à la fin de son parcours et garde le journal. Chaque commande choisit un véhicule par session.

Ordre de livraison : bike, bigred, truck. Bike, Big Red et Ford partagent le lanceur et la boucle VR.

`pull_compile_run.bat drive all` ouvre les trois véhicules dans la même clairière, avec 12 m entre les emplacements. Marche avec le stick gauche et tourne avec le droit. Appuie brièvement sur B près d’une selle ou du côté conducteur du Ford. Maintiens B 0,75 s en conduite pour revenir à pied. Les essais Honda en solo réutilisent la même marche hors selle et conservent leur départ.

Le soleil visible fournit l’éclairage directionnel dans toutes les sessions véhicules. Le cycle dure 150 secondes et commence en fin d’après-midi. Le soleil se couche après environ 25 secondes de simulation d’affichage. Pendant la nuit, les phares et les instruments restent actifs selon leurs commandes. Le soleil suivant se lève après environ 100 secondes.

## Première livraison · Honda XL500R 1982

Après `pull_compile_run.bat drive bike`, le terrain permanent TERR de 10 × 10 km sert de session VR dédiée. En mode `drive`, le joueur apparaît à côté de la moto au point mort. Après l’embarquement, l’ancrage suit la translation et le cap de la moto en préservant les six degrés de liberté du casque. En mode `demo`, le parcours démarre en selle. Les modes `drive` et `demo` passent par la même dynamique à 120 pas par seconde et par le même rig.

Ce premier modèle simule le moteur, le glissement de l'embrayage, la traction arrière, le braquage et les deux freins sur le terrain plat. La courbe de couple, l'inertie et l'adhérence sont des valeurs de réglage. Le comportement sur bosses, les suspensions chargées et le roulis restent à modéliser. Les 72 Hz sont à mesurer au casque.

Le lanceur extrait le GLB et le fichier de repères du PATCH-013 vers le build ignoré. Le rig du PATCH-013 est repris dans `XL500R82Rig.h`. Le moteur indexe les nœuds du GLB au chargement et applique les poses calculées du guidon, des aiguilles, des roues et de la chaîne. Employer le repère métrique du GLB et la conversion au point d'appel. Empattement 1,405 m, selle 0,895 m et rayons de roulement 0,343 m avant et 0,323 m arrière selon le rig. Conserver les rayons des roues en géométrie à 2 m.

## Commandes Quest dédiées

| Entrée | Action |
|---|---|
| B près de la selle | Appui bref pour monter, maintenir 0,75 s pour descendre |
| Deux grips | Tenir 0,30 s pour démarrer. Un seul suffit ensuite. Relâcher les deux coupe le moteur, avec le contact encore allumé en selle. |
| Ligne entre les poignets | Braquage du guidon avec les deux grips |
| Twist de chaque poignée | Gaz de la XL500R, seulement sur la poignée tenue. Clic stick gauche pour fixer le zéro aux poses courantes. |
| Gâchettes gauche / droite | XL500R, embrayage / frein avant. Big Red, frein avant / accélérateur. |
| A / X | Frein arrière / interrupteur du phare |
| Stick droit X+ / X− | Monter / descendre d’un rapport, recentrer entre deux ordres |
| Stick gauche X− / X+ | Avancer / reculer le torse |
| Stick gauche Y+ / Y− | Incliner le torse à droite / à gauche |

L’embarquement allume les instruments avec le moteur à l’arrêt. Le mouvement du torse agit sur la vue. Le centre de gravité physique reste fixe.

## Transmission à l'échelle du PATCH-013

Primaire 69/29. Le GLB a 15 dents à l'avant et 43 à l'arrière, donc finale 43/15. La fiche Honda consultée donne 41/15 pour la configuration qu'elle documente. La denture 15/43 du modèle correspond au montage répertorié par JT pour la XL500R Pro Link 1982.

| Rapport | Denture Honda | Réduction moteur → roue, configuration PATCH-013 |
|---|---:|---:|
| 1 | 32/13 | 16,7894 |
| 2 | 28/17 | 11,2341 |
| 3 | 25/20 | 8,5259 |
| 4 | 23/23 | 6,8207 |
| 5 | 21/25 | 5,7294 |

Stocker les fractions exactes. Grille 1–N–2–3–4–5. Au point mort, aucun couple moteur transmis. Simuler le glissement progressif de l'embrayage et le frein moteur. À embrayage verrouillé, régime roue = régime moteur / réduction totale. Le couple transmis à la roue suit le couple à l'embrayage multiplié par la réduction totale et le rendement. Avec le rayon arrière effectif, la relation sans patinage est v = 2π × rayon × RPM roue / 60. Le régime effectif alimente l'aiguille et le son, la rotation effective du pignon entraîne les maillons et le témoin vert suit le point mort. Conserver le moteur, la boîte, l'embrayage et la roue comme états de simulation.

[Manuel d'atelier Honda](https://www.hondaxl.it/download/Manuali/1_15_HondaXL400R_XL500R.pdf) · [Denture 15/43 répertoriée par JT](https://www.jtsprockets.com/catalogue/model/s518/)

## Honda Big Red 250ES 1985

Compiler et lancer avec `pull_compile_run.bat drive bigred`. Après compilation, `run.bat drive bigred` reprend la conduite et `run.bat demo bigred` lance le scénario de 32 secondes sur le même terrain. Les journaux portent les marqueurs `bigred_frame` et `bigred_end`.

Le Big Red démarre au neutre. Avec le contact allumé, le témoin vert indique le neutre et le rouge indique la marche arrière. À l’arrêt au neutre, pousser directement le stick droit vers X− pour reculer. À l’arrêt en marche arrière, pousser vers X+ pour revenir au neutre.

Les réductions du manuel d'atelier sont conservées. Primaire 65/27, finale (19/13) × (35/9), boîte 49/12 (SL), 43/18, 37/23, 33/28 et 29/32. En marche arrière, la boîte utilise (34/12) × (44/17). Le modèle de terrain plat utilise des estimations pour la courbe de couple, la masse en charge et la progressivité de l'embrayage centrifuge. Le projecteur du GLB suit son boîtier détachable.

[Manuel d’atelier Honda ATC250ES](https://www.emanualonline.com/motorbikes/honda/atc-series/atc-250/atc250es-big-red-service-manual-repair-1985-1987-atc-250es-emo-34107)

## Ford F-150 XL 1994

`pull_compile_run.bat drive truck` extrait et vérifie les volumes du PATCH-019 via Python 3.12 ou ultérieur. Après compilation, `run.bat drive truck` donne les commandes du châssis; `run.bat demo truck` déroule l'essai de 32 secondes. Le joueur s'assoit à gauche, derrière le volant. Le modèle reste un châssis nu.

| Entrée Quest | Fonction |
|---|---|
| Rotation du plan dessinée par la ligne entre les poignets | Volant |
| Stick droit vers l'avant | Accélérateur |
| Gâchette gauche / droite | Embrayage / frein |
| Stick gauche haut / bas, embrayage enfoncé | Monter / descendre un rapport |
| Stick gauche vers le bas au neutre, arrêté, embrayage enfoncé | Marche arrière |
| Clic stick gauche | Recentrer le siège et les mains |

La M5OD-R2 utilise 3,90 / 2,25 / 1,49 / 1,00 / 0,80 et 3,39 en marche arrière. Le pont suit le 39/11 du rig. Le modèle calcule le régime du moteur, les vitesses des arbres et des roues. La courbe de couple, la masse et l'adhérence sont des réglages de labo. Le terrain est plat, sans charge de suspension simulée. Le journal contient les marqueurs `truck_frame` et `truck_end`.

[Rapports M5OD-R2](https://www.f150hub.com/trans/m5od-r2.html)

## Validation

Depuis la racine du worktree, lancer `pull_compile_run.bat drive bike`. Appuyer sur B près de la moto. Orienter le casque et les poignets comme en position de conduite, puis cliquer le stick gauche. Vérifier que le twist est à zéro. Tenir les deux grips pour démarrer. Au point mort, presser l’embrayage et pousser le stick droit vers X− pour passer en première. Relâcher progressivement la gâchette en ouvrant les gaz. Une fois l'essai terminé, lancer `run.bat demo bike`. Le scénario de 25 secondes écrit le journal `diagnostics/sessions/*-demo-*/OASIS.log`, avec les lignes `bike_frame` et `bike_end`. Le lanceur conserve les journaux localement.

Vérifier les cinq réductions à régime connu, l'absence de traction au neutre, le démarrage progressif à l'embrayage, les deux freins, la perte de suivi et la continuité de la chaîne. Faire ensuite une session Quest avec démarrage, changements de rapports, freinage et arrêt. Relever le temps de frame et confirmer l'échelle de déplacement et le braquage en stéréo.

## Son moteur procédural

Les modes `drive` et `demo` utilisent les mêmes profils acoustiques. La simulation à 120 Hz fournit le régime du vilebrequin, l’ouverture des gaz et le couple de combustion normalisé. Le DSP interpole ces valeurs et produit le son à 48 kHz sur un thread CPU dédié à XAudio2. Le journal indique `vehicle_audio=xaudio2_procedural_48khz` quand la voix démarre ou `vehicle_audio=unavailable` si elle échoue.

`src/app/VehicleEngineDsp.cpp` regroupe les trois profils. Le cylindre émet une impulsion par cycle de 720°. Le Ford répartit ses six impulsions selon l’ordre 1–5–3–6–2–4. Le bloc, l’admission et le silencieux transforment séparément ces impulsions. Les dimensions acoustiques, les amortissements et les gains sont des réglages de labo. Une chambre plus volumineuse et des chicanes plus absorbantes atténuent les aigus du Big Red. Le profil de la XL500R conserve davantage d’harmoniques quand les gaz s’ouvrent et que les combustions se rapprochent.

Pour étalonner à l’oreille, maintenir un régime stable au neutre, puis retrouver ce régime en charge. Comparer la réponse à la fermeture des gaz ainsi que les trois ralentis. Le rendu actuel est mono centré.

[Ordre d’allumage du Ford 4,9 L](https://charm.li/Ford/1994/F%20150%202WD%20Pickup%20L6-300%204.9L/Repair%20and%20Diagnosis/Powertrain%20Management/Ignition%20System/Firing%20Order/Specifications/)

## Réponse du groupe motopropulseur

Les courbes de couple alimentent le vilebrequin avec les gaz ouverts. Gaz fermés, les pertes par pompage et les frottements le ralentissent. Au point mort, le régulateur ramène le moteur à son ralenti. En prise, l’embrayage échange du couple entre le vilebrequin et l’inertie ramenée des roues par le rapport engagé. Les courbes et les inerties sont des paramètres de labo.

La XL500R engage directement le nouveau rapport au pas de simulation, y compris sans actionner la gâchette d’embrayage. Lorsque l’embrayage est fermé et que la vitesse permet de reprendre le rapport dans la plage moteur, cet échange synchronise les deux côtés au même pas. Sur le Big Red, le changement relâche l’embrayage semi-automatique puis la capacité de transmettre du couple revient progressivement pendant que les arbres se resynchronisent. Le son suit les vitesses et le couple calculés à chaque pas.
