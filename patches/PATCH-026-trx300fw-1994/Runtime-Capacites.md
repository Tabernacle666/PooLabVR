# Réception runtime — CAPACITÉS

Le `run.bat` ordinaire (BETA) stage le FourTrax, via `tools/RunSession.ps1`; les
benchmarks planétaires continuent sans véhicule. Le terrain technique de
1 000 × 1 000 m (`NativeMudTerrain`) et sa recette stratifiée sont inchangés.

- Commandes héritées du Big Red : prise/assise, démarrage avec les deux
  poignées, direction relative recalibrable, accélérateur, freins et sélecteur.
- X gauche (ancienne commande de phare) ou B droit court à bord : bascule
  gratte haute/basse, sans maintenir le bouton. B long : quitter le siège.
- Gratte haute au stationnement et après remise à zéro; alimentation des
  phares lorsque le moteur tourne. Course 13°, environ 1,13 s par sens;
  tambour et câble suivent les points d'ancrage réels du GLB.
- Quatre contacts (AV 0,2921 m / AR 0,3048 m), essieux couplés au rapport
  de transfert, boîte semi-automatique et courbe de couple de la fiche.
  L'AV et l'AR ont chacun leur vitesse angulaire d'essieu; ce premier
  modèle n'implémente pas les différentiels gauche/droite individuels.
- DSP FourTrax300 dédié, mono quatre-temps 281,7 cm³, admission et échappement
  de la fiche. Ralenti usé 1 150 tr/min (série 1 400 ± 100), raté mécanique
  intermittent à bas régime ou près du régime limite avec suppression
  correspondante d'une impulsion DSP.
- La lame basse transfère la matière mobile dans le solveur existant
  suivant son arête et le trajet balayé. Le volume est conservé; le
  substrat incompressible et le gravier compact ne sont pas excavés.
  Première approximation de résistance passive; pas de traction d'un
  autre véhicule par le treuil, ni de bascule anti-obstacle complète.

Les paramètres de masse en charge (385 kg avec équipement et pilote),
inerties châssis, embrayage, acoustique et pression de lame sont des
calibrations initiales, pas des mesures instrumentées.

## Tests sur hôte C++20

```sh
g++ -std=c++20 -O2 -Isrc/app tools/test_fourtrax.cpp src/app/VehicleEngineDsp.cpp -o test_fourtrax
./test_fourtrax
```

Résultats : ralenti 1124–1150 tr/min sur 10 s; signal DSP fini et différent
avec raté; quatre charges positives; transfert de lame avec conservation
à 2,8e-18 m³ près; avance de 7,52 m en cinq secondes dans le bac d'essai.
`test_bigred_drive`, `test_bigred_extremes` et `test_bigred_soil` passent
également. La compilation DX12/OpenXR et l'écoute dans le casque restent
à établir sous Windows; aucune mesure VR/72 Hz n'est revendiquée.
