# ORBIT — Interfaces et configuration (BETA VR)

- Tool : réglages et observations en direct.
- PARAMETRES : panneau VR stéréoscopique, simulation suspendue.
- Stick droit : haut/bas = ligne ; gauche/droite = entrer/revenir dans les dossiers, ajuster une valeur dans les feuilles.
- A : entrer ou sauvegarder. B : remonter, puis reprendre au niveau racine. X : AUX (ou mute dans les actions haptiques). Y : valeur usine / action SET négative. Le menu physique gauche permet aussi de remonter.
- Les identifiants et clés des réglages sont conservés. Pas de nouveau profil à fusionner, pas de configuration desktop.

## Réglages rarement modifiés, hors interface BETA

Dans le profil existant `.oasis-local/orbit.ini` (modifier jeu fermé). Lorsqu'une clé `live.` correspondante existe, elle a priorité sur la clé sauvegardée : modifier les deux valeurs ou retirer la clé `live.`.

| Clé | Unité | Plage |
| --- | --- | --- |
| weather_radius | m | 3–112 |
| weather_audio_tail | m | 0–30 |
| membrane_glitter_width | degrés | 5–35 |
| membrane_wave_speed | multiplicateur | 0.25–2.5 |
| membrane_wave_duration | s | 0.25–2 |

Les formes d'onde haptiques restent dans le profil `haptic_library.ini`. Les autres fichiers de profils ne sont ni supprimés ni réinitialisés. Le menu classique est réservé au jeu libre BETA extérieur ; le portail organique intérieur et les parcours de diagnostic gardent leur interface historique.

## Confort VR

PARAMETRES > CONFORT VR > IMMERSIVE > ECHELLE VR : conserve exactement la calibration Unreal (stéréo et tracking). Usine : 100 %. Valeur utilisateur initiale : 136 %, activée et enregistrée une seule fois dans le profil local. Les réglages explicites ultérieurs sont conservés, y compris le retour usine. Les autres méthodes restent disponibles.

Le Tool seul est compensé par l'inverse du facteur Unreal (100/136 = 73,5294 % à 136 %), avec son ancrage au poignet inchangé. Son modèle et sa visée utilisent le même facteur verrouillé pour chaque frame XR. Aucun changement de taille des mains, des armes ou de la forêt.

## Ciel

CIEL / METEO > SKY > MODE CIEL : CYCLE, JOUR, NUIT, NUIT NOIRE, FIGE.
Le cycle normal utilise une journée de 24 h à 100 %, le réglage de vitesse existant et un soleil culminant à 60 degrés. Les commandes de lancement beta sun / beta night démarrent respectivement en jour / nuit noire. La nuit noire supprime la contribution lunaire sans supprimer les étoiles ou les éclairages locaux.
