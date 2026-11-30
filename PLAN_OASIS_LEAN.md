# OASIS LEAN — tradition de création perception-first

Socle 4da422e6a73593317d6adbb1ddf2765a5907cbc8. Les commits expérimentaux LEAN suivants sont écartés du patrimoine courant, sans réécrire l'historique de main. Une seule recette native, active aussi en jeu normal. Aucun changement de shader, MG2, forêt, qualité des GLB ou représentation dérivée.

## Contrat de création
Le joueur devant OASIS doit percevoir le même patrimoine de qualité. Chaque instance doit justifier sa présence. Supprimer les instances inutiles, jamais une catégorie visible entière par convenance. Mutualiser les ressources identiques. Pas de plafond arbitraire, pas de redistribution, pas de faux mobilier, pas de conversion des pièces en nouveaux bureaux. Ne pas supprimer une fonction non demandée. Conserver les variantes, l'éclairage original, le mobilier et les accessoires originaux des pièces avant. Une seule tasse candidate par surface, priorité clavier/écran/souris/tasse sur le bureau; le fit physique existant conserve son rôle. Aucun ajout de modèle.

## Premier lot
- Supprimer les pièces arrière et les pièces du sous-sol (prévision: 587 + 51), sans supprimer l'enveloppe, les dalles, les accès, les escaliers ou les ascenseurs.
- Supprimer les toilettes, lavabos, miroirs, distributeurs cachés, réseaux techniques internes et chambre technique du sous-sol. Les assets de toit et leur éclairage restent.
- Conserver les programmes d'origine des pièces avant (~549 dont ~191 bureaux de travail et les vraies autres fonctions), les portes originales et leurs poses ouvertes/fermées, les finitions et les sources lumineuses d'origine. Les bureaux ne deviennent pas des copies cubiques. Supprimer la chaise visiteur supplémentaire d'un poste de travail, conserver les autres assises de façade, les accessoires de toutes catégories et leurs placements physiques existants.
- Les sources du catalogue dont les hôtes sanitaires/techniques ont disparu ne sont pas préparées comme héros; les profils de façade demeurent. Pas de suppression sur simple supposition de non-visibilité des autres objets. Le GLB de la tasse d'origine reste importé.
- Le plafond historique de placement des accessoires (antérieur à LEAN) n'est pas modifié; aucun nouveau plafond. Le nombre exact de tasses réellement acceptées dépend des supports et du fit, pas d'une promesse de 191.
- Cache invalidé par les empreintes de producteurs déjà présentes dans CMake. Journal de jeu conservé; les anciens dommages peuvent concerner des hôtes supprimés.

## Comparaison
A et B doivent être exécutés sur le socle 4da422e6 (pas sur une ancienne version du trajet).
A : pull_compile_run.bat chokepoint (OASIS_ARCHITECTURAL_BENCH absent, timestamps GPU absents).
B : benchmark_chokepoint.bat (mutualisation exacte active, timestamps GPU absents).
C : benchmark_lean.bat sur le nouveau main (mutualisation exacte active, timestamps GPU absents).
Même 300 -> 5 m, 5 km/h, 10 s warmup, 212.4 s mesure, forêt désactivée, caméra verrouillée, soleil 8. Comparer bench_image/chokepoint_image par distance, P50/P95, durée du creux, résidence, VRAM, pas seulement FPS moyens. Les mesures A/B historiques ne sont pas certifiées ici; une observation 22 -> 36 FPS correspond à +63.6%.
lean_inventory / lean_hero / lean_worktop par lettre : compte de patrimoine et fit théorique des surfaces, pas résidence instantanée. Les profils d'accessoires des pièces sont conservés, non inventoriés individuellement dans ce premier compteur. La mesure effective de la résidence reste dans CHOKEPOINT. Compilation MSVC et VR à valider. Ne pas déclarer un gain mesuré avant un résultat Windows.
