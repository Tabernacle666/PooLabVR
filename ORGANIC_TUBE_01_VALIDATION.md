# ORGANIC-TUBE-01 — validation en attente
- BETA NIGHT seulement, position journalisée à 30 m de la façade avant, ouverture 3 m, bord 11 cm. Recherche déterministe d'un emplacement libre.
- V18.2 : archive intacte, copie intégrée avec paramètres GLSL, phase +Z et traversée -Z, deux PSO utilisant le même intégrateur et les vues OpenXR. Pas de panneau, texture intermédiaire ni rendu récursif.
- MENU conserve le même compteur 2 s. Intérieur : pas de préparation de scène ni de soumission extérieure. Le corps suit l'axe de repos et un rayon conservateur de 1,5 m ; la tête reste suivie sans contrainte. Les poses des mains restent suivies, mais les modèles de mains extérieurs ne sont pas dessinés dans le tube.
- L'occlusion de l'ouverture utilise la profondeur opaque : les matériaux transparents de premier plan sans profondeur écrite ne sont pas couverts par ce premier essai.
- Les coordonnées du shader restent flottantes : pas de recyclage périodique mais précision décroissante à très grande distance.
- Diagnostic organic_gpu : échantillons GPU une fois par seconde pour ouverture visible/masquée et tube, nombre d'échantillons passant la profondeur et durée du draw (pas le coût total de la frame).
- À exécuter sous Windows : `pull_compile_run.bat beta night`, puis vérifier tous les critères du billet, 72 Hz et fidélité avec le créateur. Compilation MSVC/DXC, test casque et mesures non exécutés dans l'environnement de l'agent. Ne pas marquer patrimoine intégré.
