# Honda FourTrax 300 4×4 — TRX300FW, millésime 1994
## OASIS | Fiche véhicule et passation à TEAM AUDIO

**Identité** : TRX300FWR, modèle TE15, code produit HM5 selon la fiche de référence. Version rouge, configuration nord-américaine, transmission 4×4 permanente. Le MOTEUR et le SOL TECHNIQUE restent indépendants de ce patch. Le modèle est une reconstruction géométrique originale, pas un scan Honda. Les accessoires sont une proposition de montage d'époque non certifiée à une référence commerciale particulière.

Légende de provenance : **D** = documentation technique / microfiche ; **M** = déduit ou mesuré sur la maquette Blender ; **E** = estimation provisoire pour simulation/audio, à remplacer par mesure réelle, jamais vendre comme une spécification Honda.

## Encombrement et organes de roulement
| Paramètre | Valeur | Statut |
|---|---:|---|
| Longueur sans accessoires | 1 910 mm | D [1] |
| Largeur / hauteur hors tout sans accessoires | 1 110 / 1 085 mm | D [1] |
| Empattement / voies avant et arrière | 1 238 / 840 / 840 mm | D [1] |
| Hauteur de selle / repose-pieds | 780 / 305 mm | D [1] |
| Garde au sol | 160 mm | D [1] |
| Masse à sec | 239 kg | D [1,2] |
| Réservoir / réserve | 12,5 / 2,5 L | D [1] |
| Pneus AV | OHTSU AT504, 23×8-11 ; Ø 584,2 mm × 203,2 mm | D [2,3] |
| Pneus AR | OHTSU AT502, 24×9-11 ; Ø 609,6 mm × 228,6 mm | D [2,4,5] |
| Jante AV / AR | 11×6,5 / 11×7,5 in ; diamètre au talon 279,4 mm | D [1,3,4] |
| Pression AV / AR | 30 / 20 kPa, AR chargé 25 kPa | D [1] |
| Suspension AV / AR | double triangulation / bras oscillant, course 130 mm chacune | D [1] |
| Freins | tambours AV hydrauliques, tambour AR mécanique | D [1] |
| Masse à vide avec plow/winch et carburant | ~287–310 kg (plage de simulation) | E |
| Masse du conducteur | propre au joueur ; ne pas intégrer à la masse à vide | choix OASIS |

Les cotes pneumatiques sont des dimensions nominales, pas des rayons de roulement sous charge. Les références OHTSU sont des options OEM documentées. Goodyear est aussi listé en 1994. Le montage OHTSU a été retenu. Pavés, nombre et géométrie de crampons sont reconstruits visuellement, **pas homologués identiques au moule original**. Aucun substitut moderne intentionnel. Chaque roue a son nœud, son flanc, ses jantes, quatre écrous et cabochon indépendant.

## Groupe motopropulseur

| Paramètre | Valeur | Statut |
|---|---:|---|
| Cycles / cylindres | 4 temps, 1 cylindre incliné de 20°, refroidi par air | D [1] |
| Cylindrée | 281,7 cm³ (0,2817 L) | D [1] |
| Alésage / course | 74,0 / 65,5 mm | D [1] |
| Rapport volumétrique | 9,0:1 | D [1] |
| Chambre au PMH (calcul déplacement / (9−1)) | 35,21 cm³ | dérivé D |
| Distribution | ACT entraîné par chaîne, soupapes mécaniques | D [1] |
| Carburateur | VE91A, venturi 32 mm, dépression | D [1,2] |
| Gicleurs principal / ralenti / starter | 125 / 40 / 85 | D [2] |
| Ralenti usine | 1 400 ± 100 tr/min | D [1,2] |
| Allumage | DC-CDI, NGK DPR8EA-9, jeu 0,8–0,9 mm | D [1,2] |
| Avance initiale / pleine avance | 13° avant PMH au ralenti / 31° avant PMH à 4 500 ± 100 tr/min | D [1,2] |
| Admission (après 1990) | ouverture 11° avant PMH échappement, fermeture 32° après PMB | D [1] |
| Échappement (après 1990) | ouverture 43° avant PMB détente, fermeture 2° après PMH échappement | D [1] |
| Alternateur / batterie | 220 W à 5 000 tr/min / 12 V 12 Ah | D [1] |
| Limite régime pour première simulation | 7 200 tr/min ; ne pas prendre pour limite Honda | E |
| Inertie vilebrequin initiale | 0,080 kg·m² | E |
| Masse acoustique bloc | 37 kg | E |

Une explosion utile toutes les **720° vilebrequin**, même si la stratégie CDI éventuellement à étincelle perdue reste à vérifier. Ne pas produire un bruit de combustion toutes les 360°.

| Régime | Pulses utiles/sec |
|---:|---:|
| 1 400 | 11,67 Hz |
| 3 000 | 25 Hz |
| 4 500 | 37,5 Hz |
| 6 200 | 51,67 Hz |
| 7 200 | 60 Hz |

### Boîte et embrayage
Boîte à cinq vitesses avant incluant Super Low, pignons constamment engrenés, sélecteur au pied gauche N–SL–1–2–3–4, marche arrière séparée N–R. Embrayage humide centrifuge semi-automatique. Arbres et couples coniques, pas de chaîne finale, pas de CVT. Rapports authentifiés dans le manuel 1988–1994 [1].

| Étage | Rapport exact |
|---|---:|
| Primaire | 65/27 = 2,4074 |
| SL | 49/12 = 4,0833 |
| 1 | 43/18 = 2,3889 |
| 2 | 37/23 = 1,6087 |
| 3 | 33/28 = 1,1786 |
| 4 | 28/33 = 0,8485 |
| R | (34/12) × (40/21) = 5,3968 |
| Réduction finale AV | (19/13) × (38/10) = 5,5538 |
| Réduction finale AR | (19/13) × (35/9) = 5,6838 |

Les quatre roues ont des rayons nominaux différents AV/AR. Un solveur quatre roues doit gérer les vitesses angulaires et le glissement de chaque essieu sans contraindre simultanément les quatre surfaces à rouler sans slip ; ne pas reprendre les trois contacts du Big Red. Le DSP reçoit RPM moteur, rapport, capacité d'embrayage/friction, torque transmis, et charge réelle. Le sifflement des engrenages dépend du régime d'arbre et du rapport ; bruit du couple conique dépend de la vitesse de roue, pas de l'accélérateur seul.

### Courbe de couple initiale (estimée, aucune mesure dynamométrique disponible)
| RPM | Couple maximal (N·m) |
|---:|---:|
| 1000 | 13,5 |
| 1400 | 16,0 |
| 2200 | 19,0 |
| 3000 | 21,0 |
| 4300 | 23,0 |
| 5200 | 22,0 |
| 6200 | 20,5 |
| 7000 | 17,0 |
| 7200 | 15,5 |

Interpoler linéairement, et maintenir le régulateur de ralenti séparé. Courbe E, ~13,31 kW à 6200 tr/min (17,85 hp) à pleine charge, non homologuée. La fiche ne prétend pas connaître la courbe réelle. Charge acoustique = couple indiqué / couple de crête estimé (23 N·m), borné 0–1 ; ne pas faire monter le gain uniquement parce que la vitesse véhicule monte. En décélération avec embrayage couplé, conserver frein moteur, bruit mécanique, aspiration et éventuels afterfires faibles ; à N garder le régime libre.

## Échappement et admission — géométrie et acoustique

Échappement d'origine visé : collecteur courbe unique, tube longitudinal côté droit, silencieux arrière et sortie distincte. Nœuds spatiaux fournis : `TRX_AUDIO_EXHAUST`, `TRX_AUDIO_INTAKE`, `TRX_AUDIO_BLOCK`. En glTF : sortie (0,25 ; 0,552 ; +0,924) m, rien à gauche.
Les cotes ci-dessous sont celles de la **reconstruction** (M), pas des mesures du silencieux usine. Le parcours est subdivisé de façon à alimenter le DSP existant sans modifier les profils validés.

| Pièce | Valeur géométrique / valeur DSP | Statut |
|---|---|---|
| Collecteur + raccord jusqu'au silencieux | polyligne reconstruite ~1,08 m (somme des segments de la ligne centrale, sans correction de courbure) ; Ø ext. 36 mm | M |
| Passage interne du collecteur | Ø 31 mm, longueur acoustique tête 0,20 m + downpipe 0,88 m | E |
| Corps silencieux | 360 × Ø 128 mm, enveloppe cylindrique 4,63 L | M |
| Chambres équivalentes | 0,18 m × Ø 0,110 m + 0,14 m × Ø 0,100 m ; ~2,81 L d'air géométriques avant cloisons | E |
| Interconnexion chambres | 0,050 m × Ø 0,031 m | E |
| Embout de sortie | 0,045 m visible, Ø ext. 52 mm, rayon trou 17 mm | M |
| Tube terminal acoustique | 0,085 m × Ø 0,034 m | E |
| Boîte à air enveloppe | 240 × 250 × 170 mm (10,2 L extérieur) | M |
| Volume airbox acoustique | 3,2 L ; col / runner 0,22 × Ø 0,032 m | E |
| Température gaz effective | 640 K | E |
| Pertes par paroi | 0,22 échappement / 0,82 admission | E |
| Absorption des chambres | 0,70 / 0,78 | E |
| Damping / résonance bloc | 0,27 / 325 Hz | E |

Le document machine `trx300fw-1994-dsp.json` est un point de départ explicitement calibrable pour les structs actuelles `CylinderSound`, `GasPath`, `EngineSoundProfile` (source `src/app/VehicleEngineDsp.h`, base capacité bd740028). Ne jamais réutiliser silencieusement le profil BigRed250 ou XL500R. Le pic de pression est à caler séparément de la courbe d'avance : dans le moteur actuel `ignitionTrimDegrees` est un décalage relatif du tir, pas la table d'avance CDI. Une valeur fixe de 31° sur cette entrée serait erronée.

### Protocole TEAM AUDIO
1. Démarrage / démarreur électrique, stabilisation 1300–1500 rpm, arrêt, démarrage à chaud.
2. Régime libre 1400, 2200, 3000, 4500, 6200 ; confirmer le fondamental combustion RPM/120, pas RPM/60.
3. Charge constante en SL puis 1–4, forte charge en neige/boue, décélération embrayée. Vérifier transition, phase continue et pas de zipper noise.
4. Source admission, bloc, échappement séparées ou pondérées spatialement ; comparer à un enregistrement du TRX300FW 1994 stock si disponible (aucun enregistrement calibré n'est fourni).
5. Treuil : moteur DC + réduction, vitesse du tambour liée au déplacement du câble ; courant/charge déterminent hauteur et intensité. Treuil libre ≠ treuil bloqué ≠ poussée. Bruit de ressort et gratte indépendant du moteur thermique.
6. Bruit roue, crampons, neige, sable, gravelle et boue via contacts, pas duplicata de gain moteur. FourTrax 4×4 permanent : intégrer le son arbre/engrenages.
7. Ajuster seulement les paramètres E, conserver identité et données D. Capture sèche/chargée pour réestimer vrai couple, RPM maximum et volume interne des chicanes.

## Cockpit / accessoires et lien sol technique
- Témoins N vert, R rouge, température d'huile rouge : 12 V / 1,7 W, deux phares 12 V 25/25 W, feu AR 12 V 5 W [1]. État séparé dans Blender et matériaux/maillages nommés dans GLB. Pas de cadran à aiguille inventé : aucun établi par la documentation nord-américaine consultée.
- Gratte cintrée acier 48 po (1219,2 mm), angle ±25°, basculement sur obstacle, patins et couteau ; treuil électrique frontal 12 V et commande momentanée montée/descente. Accessoire générique period-compatible, pas un modèle commercial attesté. Voir le contrat rig.
- Éviter de faire pousser la matière par un déplacement visuel seul : la pose publiée du couteau doit alimenter un volume balayé dans le sol technique et restituer une réaction mécanique ; mode float et câble en traction seulement.
- Enlèvement du crochet de l'œil de gratte = passage récupération ; pas de câble rigide qui pousse, pas de force de traction doublée. La simulation d'un autre véhicule est une étape runtime distincte.

## Sources
[1] Manuel d'atelier Honda TRX300 / TRX300FW 1988–1994, aperçu chap. 1, p. 1-4 à 1-6, révisions après '92/'93 : https://www.emanualonline.com/powersports/atv/honda/trx/trx-300fw/1988-1994-honda-trx300-trx300fw-fourtrax-service-manual-emo-61041  
[2] Fiche 1994, manuel 61HC406 / propriétaire 31HM5600 : https://atvmanual.com/honda/trx300fw/1994-specs  
[3] Microfiche 1994 roue avant, 44711-HC4-013, 44701-HC5-970 : https://www.partzilla.com/catalog/honda/atv/1994/trx300fw-an-fourtrax-300-4x4/front-wheel  
[4] Microfiche 1994 roue arrière, 42710-HA7-673, 42701-HC5-970 : https://www.partzilla.com/catalog/honda/atv/1994/trx300fw-an-fourtrax-300-4x4/rear-wheel  
[5] Référence de remplacement AT502 : https://www.pieces-honda.ca/honda-moto/affectation_pieces_detachees/42710HC5013  
[6] Catalogue éclaté 1994 : https://www.motorcyclespareparts.eu/en/honda-parts/1994-trx300fw-atv-quad  
[7] Référence visuelle véhicule 1994 : https://offerup.com/item/detail/bfe31e44-38d8-3857-97c0-75f8f8ac791d ; référence carrosserie proche 1993–1995, pas un plan de fabrication.
