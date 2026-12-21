# Logitech G27 dans OASIS VR

Embarque avec une poignée Quest comme d'habitude. Relâche les gaz. La GT94 démarre en automatique même si le levier est resté dans un rapport avant. Si le levier est en marche arrière ou si tu conduis un autre véhicule, repasse au point mort. Garde le bouton noir du bas enfoncé 0,85 s pour démarrer. Les deux poignées Quest fonctionnent aussi. La détection commence une fois assis dans la GT94, le F190 ou la pépine.

Le profil de départ suppose le G27 en mode PC avec les trois pédales séparées. La course et les seuils sont adaptés dans le jeu. Le pilote doit exposer les axes X, Y, Rz et Slider 0 à DirectInput. Le jeu ne modifie aucun réglage Windows ou Logitech.

## Commandes communes

| Commande | Effet |
|---|---|
| D-pad | À l'arrêt, revient en cabine et déplace la sélection. En roulant, conserve le point de vue. |
| Noir du haut, près du D-pad | Valide la sélection. Sur SOS de la GT94, maintenir 1,5 s à l'arrêt, gaz relâchés. |
| Noir du bas | Carte ouverte, retour immédiat aux options. Hors carte, marche ou arrêt moteur. Maintenir 0,85 s à l'arrêt, gaz relâchés. |
| Noir de gauche | Retour en automatique au neutre ou, sur la GT94, avec un rapport avant engagé. |
| Noir de droite | À l'arrêt, cycle de sensibilité équivalent à 900, 540 ou 270 degrés pour un G27 configuré à 900 degrés. La butée physique reste inchangée. |
| Volant gauche, de haut en bas | Clignotant gauche, essuie-glaces, feux de détresse. |
| Volant droit, de haut en bas | Clignotant droit, phares, feux de route. |
| Rouge tout à droite | Vue intérieure ou extérieure sur GT94 et F190. Sur la pépine, libère les trois différentiels. |
| Quest B maintenu | Descendre du véhicule. |

Aucun bouton du G27 ne redémarre la partie. Les clignotants se coupent après le retour au centre ou par une seconde pression. Le frein arrête le véhicule, même si on garde le pied dessus. Pour reculer, immobilise le véhicule, pousse le levier en bas à droite en l'enfonçant, puis accélère.

## Profils

- **GT94 verte** — Le D-pad parcourt les huit tuiles du CRT. MAP, en bas à droite, ouvre [la carte et les points d’intérêt](../gt94/README.md#carte). Les deux palettes imposent un rapport pendant 2,5 s après la dernière impulsion en automatique. Le régime, la demande à la pédale, la pente et la résistance du sol interviennent dans la reprise. Sous KM/H, A1 à A6 indique le rapport automatique. Le point clignote pendant la priorité des palettes. Pour passer en manuel, pars du point mort et engage un rapport en H. Le point reste alors fixe, le neutre débraye et la pédale d’embrayage devient active. En automatique, même avec les palettes, cette pédale n’a aucun effet.
- **F190 blanc** — Le D-pad fait défiler les tirettes éclairées en ambre. LIGHTS commande les phares, WIPER les balais, PARK le frein de stationnement à l'arrêt et AUX la vitre gauche. La boîte conserve ses quatre rapports et son convertisseur. En H, les positions 5 et 6 donnent le neutre. En automatique les palettes ont la même priorité que sur la GT94.
- **Pépine** — Les trois premiers rouges commandent, dans l'ordre, les blocages avant, central et arrière. Le quatrième libère tout. Sur la console de droite, le D-pad parcourt ces trois blocages, le balai, les projecteurs et la vitre arrière. Une commande active garde son témoin allumé. Les positions avant du levier commandent l'avancement, R le recul. Le modèle conserve sa transmission de travail. Les sticks Quest gardent la priorité pour la pelle arrière, l'attelage et les commandes de cabine.

L'embrayage module le couple de façon progressive. Le régulateur de ralenti de la GT et le convertisseur du camion permettent une reprise sans calage selon la charge et l'adhérence. Un changement de sens incompatible ou un rapport manuel qui provoquerait un surrégime est refusé. Repasser par le neutre pour le redemander.

## Repli et validation

Sans G27, une fois assis, les commandes Quest restent disponibles. Sur manette XInput, le stick gauche dirige, RT accélère et LT freine puis recule. La croix, A et Start reprennent la navigation, la validation et le maintien pour le moteur. Le branchement à chaud attend le relâchement des gaz et applique les mêmes règles de levier qu’au démarrage. Les touches maintenues durant une reconnexion sont ignorées jusqu'à une nouvelle pression.

Depuis la racine, lancer `python tools/g27/test.py` avec un compilateur C++20 de type g++ pour les essais sans casque. Le script extrait la structure CanadaDrive du fichier de production pour tester les équations sans charger DirectX. Les essais sur machine Windows doivent aussi couvrir le sens des pédales, les pivots des balais, les témoins dans les deux yeux, la perte du câble en accélération puis le retour aux poignées. Aucun retour de force piloté par le jeu dans ce profil.
