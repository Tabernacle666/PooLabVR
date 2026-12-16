# PATCH-026 | FourTrax 300 4×4 — laboratoire CAPACITÉS

**Branche de réception : `team/capacites`**, pas `main` ni `team/vehicules`.
Base avant dépôt : `bd74002832084ab6796c7173184e1b7058122a49`.

## Contenu
- `trx300fw-1994.blend` : modèle source éditable, scène métrique, collection véhicule séparée du studio. Rig de pièces rigides nommé, propriétés natives et animations. Aucun plugin externe requis.
- `../PATCH-026-trx300fw-1994.zip` : GLB sans studio, fichier rig, fiche audio humaine et JSON DSP. Export +X à droite, +Y haut, -Z avant, comme le Big Red.
- `Fabriquer.py` : reconstruction originale reproductible. Blender 4.3.2 ; lancer avec `--no-render` pour générer seulement le modèle et GLB.
- `Verifier.py`, `Verification.json`, `mesh-stats.json` : mesures et contrôles automatiques du modèle et du GLB.
- `Fiche-technique-DSP.md`, `trx300fw-1994-dsp.json`, `trx300fw-1994-rig.json` : statuts de provenance, données nommées pour l'intégrateur audio et sol.
- Aperçus : avant, arrière, cockpit, gratte relevée.

## Utilisation Blender
Ouvrir le .blend ; la racine TRX_ROOT est sélectionnée. Lancer la timeline 1–150 ou aller aux repères : 1 lame basse, 36 haute, 85 basse, 97 orientée, 120 bascule avec levée flottante. Démo de 5 s à 30 i/s. Le câble suit la sortie de guide et le crochet par contrainte de suivi et un driver de longueur. Le tambour est lié à la longueur de câble.

Pour poser à la main : TRX_ROOT > Object Properties > Custom Properties. Désactiver/délier l'action TRX_PLOW_DEMO dans l'Action Editor si l'on veut manipuler sans que les images clés reprennent la main. `PLOW_LIFT_DEG` 0–13, `PLOW_ANGLE_DEG` ±25, `PLOW_TRIP_DEG` -25–0, `WINCH_TOGGLE` -1/0/+1. Le déplacement du câble est géométrique. Les propriétés incluent direction, compression des deux roues AV, bras AR, roulage, cabochons, bouchon, selle, gâchette, freins, sélecteur, clé et éclairage. Le pivot du guidon est incliné. Les bras/ressorts visibles sont des mécanismes modélisés mais leurs cinématiques détaillées ne sont pas contraintes en temps réel.

## Import OASIS
`tools/StageVehicle.ps1 -Vehicle fourtrax` sait extraire le GLB et le rig dans le cache véhicule conventionnel. Le GLB contient une animation TRX_PLOW_DEMO synchronisée. Ce n'est pas encore un véhicule sélectionnable par run.bat : aucun détournement du modèle Big Red, aucun remplacement du solveur actuel à trois contacts.

Le runtime doit connecter le contrôleur FourTrax à quatre contacts, le rig et les surfaces de collision. La lame doit appliquer un déplacement de matière conservatif dans le sol technique, pas écraser éternellement une surface en produisant du volume à partir de rien :
- balayage de l'arête basse de la lame d'une pose à la suivante, sur neige/terre/sable ; redistribution vers le bourrelet et le côté d'éjection de lame ;
- en position levée, aucun balayage de matière tant que la lame ne rencontre pas effectivement un matériau ;
- float : câble en traction seulement ; sur obstacle, soulever le porteur de lame et/ou basculer selon la charge. Pas de collision volumique avec le véhicule entier afin de "labourer" ;
- accroche de crochet à l'œil de lame pour levage, ou à un point de récupération d'un autre véhicule avec mou/traction, jamais simultanément ;
- la simulation du treuil est un état local par véhicule (longueur, mou, moteur UP/DOWN/STOP, courant/charge, butées), pas un simple toggle circulant sur tous les quads ;
- choix d'accessibilité : commande up/down activable d'une main, sans maintien obligatoire des deux grips, sans HUD imposé.
- ne pas modifier le comportement, les meshes, le DSP ou les contrôles Big Red existants.

## Validation
Le .blend a été rouvert en Blender headless ; le rapport vérifie les quatre diamètres/largeurs de carcasse et crampons, les voies 840 mm, l'empattement 1238 mm, la lame 48 po et le suivi du câble à chaque image. Le GLB est analysé avec sa hiérarchie, ses pivot nodes et ses animations, et archivé avec contrôle CRC. Les triangulations restent géométriques (pas de textures alpha pour les crampons). La qualité visuelle est une reconstruction manuelle paramétrique d'après photos et fiche ; ce n'est pas une garantie de copie parfaite du véhicule réel. Le dessin exact du moule OHTSU et des décalques reste à confirmer, le treuil/gratte génériques ne portent pas une marque commerciale 1994 arbitraire. Les dimensions nominales vérifiées ne garantissent pas la fidélité du moindre sous-ensemble. Windows, MG2 in-game, FPS VR, conduite, déformation et remorquage non encore testés.
