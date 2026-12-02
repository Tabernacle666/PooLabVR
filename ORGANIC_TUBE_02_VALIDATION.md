# ORGANIC-TUBE-02 — Interaction et optique

Le créateur a validé la présence nocturne et la fidélité visuelle de ORGANIC-TUBE-01. Les sources heritage restent intactes. Réutilisation du rendu stéréo, du profil et des view models existants.

- FLORE / PORTAIL / CRISTAUX ACTIFS : 0–100 %, pas de 1 %, usine 100 %. La sélection stable par identifiant de microfacette agit sur la transmission, pas sur la géométrie ni la palette du vitrail. À 100 %, aucune contribution V18.2 n'est retirée.
- FOG : 0–400 %, pas de 5 %, usine 100 % = 0,052. Densité uniforme, même intégrateur à six pas, mêmes rayons réfractés. Les deux réglages alimentent l'aperçu extérieur et l'intérieur, profil existant, SET et auto-snap.
- Gants et Orbit : draw existant après le tube, profondeur stéréo existante. Le stick droit est réservé au réglage pendant sa manipulation. Les armes ne sont pas utilisables dans le tube ; leur sélection extérieure est conservée. Éclairage analytique supplémentaire des surfaces opaques des view models par un seul échantillon de transmission par pixel, écran holographique inchangé. Aucun nouveau passage de scène.
- Indication DANS LE PORTAIL ; retour du contexte édifice à la sortie. Les données GPU de l'extérieur ne sont pas présentées comme mesures du tunnel. Le log organic_gpu conserve sa mesure du shader du tube uniquement, hors coût des mains.

## Validation créateur (non exécutée sur cet environnement)

`pull_compile_run.bat beta night`

1. À 100/100, vérifier fidélité au rendu validé et progression -Z à contre-courant.
2. Entrer et vérifier les deux gants, le tool, le libellé en bas, le contrôle de sélection, le stick sans rotation involontaire.
3. Régler CRISTAUX à 0, 25, 100 % : projections paroi/fog/mains varient sans disparition du vitrail. Fog à 0, 100, 400 % : les faisceaux prennent du volume et le voile reste uniforme. Revenir à 100/100.
4. Vérifier SET, redémarrage, restauration usine, menu simple/double et absence de modification des modes sans portail.
5. Mesurer le frametime global et la cadence cible 72 Hz (11,11 ms), ainsi que organic_gpu. Le coût du nouvel éclairage des mains est à mesurer ; pas de validation 72 Hz revendiquée.
