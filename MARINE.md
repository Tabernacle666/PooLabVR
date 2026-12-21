# Marine · essai 1 dans OASIS

Dans le lanceur intégration, choisir **team/marine** en VR solo, puis Pull, Compiler et Jouer. Dans la copie de cette branche, `run.bat` et `run.bat marine` ouvrent la même session BETA. `run.bat chantier` garde le départ de Kénogami.

## Parcours au casque

1. Depuis la clairière de Lord Howe, avancer droit devant sur le sentier. Traverser le sable et continuer dans l’eau. Revenir à pied pour vérifier la sortie. Incliner la tête à la ligne de flottaison pour comparer les yeux.
2. **A** depuis la forêt rejoint directement le corail. En arrivant à la nage, cette étape est déjà acquise. **B** ramène à l’étape précédente.
3. Au récif, tirer sur le corail avec le grip. Passer la main dans les laminaires à gauche. Maintenir la gâchette au ras du fond, légèrement à gauche devant soi, pour dégager le coquillage. Le grip saisit aussi la conserve, le galet et le flotteur.
4. **A** rejoint le chalutier à environ 300 m de profondeur. Chercher la pieuvre et la méduse, regarder plus haut pour la baleine. Les rampes servent de prises.
5. **A** rejoint la fosse des Mariannes vers 10 900 m. Explorer les couples du fuselage blanc et bleu et les longues frondes qui le traversent. **B** revient au chalutier.

Chaque bras propulse en sens inverse du geste. Ramener la main lentement. Pousser vers le bas pour remonter, vers le haut pour plonger. Le gain diminue près du fond. Le stick gauche déplace, le droit tourne et règle la profondeur. **X** dans l’eau bascule le suivi du mouvement par le regard. La commande de réapparition du menu revient à la forêt.

## Périmètre pour Moteur

La session utilise le point d’entrée OASIS, OpenXR, SolarPassage, le peuplement terrestre, WorldRegistry, la géométrie MG2 et les parcelles SoilPatch existantes. La branche ajoute deux reliefs d’essai à EarthAtlas. Le littoral et le chalutier partagent une pente continue. Les Mariannes constituent un autre site géographique. La bathymétrie est dessinée pour l’essai.

La surface optique et la nage utilisent le même niveau de vague. Le fond est une matière terrestre exposée au contact sous le volume d’eau. Une rivière hydraulique active conserve la priorité dans le composite. Le raccord hydraulique complet et la navigation en véhicule ne sont pas validés ici.

Les modèles sont procéduraux. Les prises fixes couvrent les branches et les armatures, sans collision complète du fuselage ou de la coque. Les mouvements de la faune sont locaux. La densité par biome, les migrations, les performances à grande échelle et la validation en casque restent ouvertes.

## Contrôle hors casque

Compiler `g++ -std=c++20 -O2 tests/Marine.cpp -o marine-tests` puis exécuter `./marine-tests`. Ajouter le répertoire de données contenant world.geo et crust.bin comme premier argument pour inclure les contacts radiaux de la planète et les 145 points du parcours. Ces contrôles n’exécutent ni DirectX ni OpenXR.
