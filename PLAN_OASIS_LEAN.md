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

## LEAN II — Lightweight (travail en cours, 30 novembre 2026)

Référence mesurée et visuellement validée : 916254d7dcd20e53695b8936e99f5d4b07c78329 (exécutable cf959c06). CHOKEPOINT : 12 278 images, 57.80 FPS moyens, intervalle P95 28.34 ms, 95 272 routes résidentes initiales, 87 893 candidats caméra sur le plateau. Le prochain résultat doit conserver exactement le parcours et la configuration de cette capture.

Ordre de travail retenu : II-A mobilier rigide exact ; II-B surfaces internes et doublons certifiés ; II-C consolidation architecturale compatible avec les identités de destruction ; II-D résidence dormante et réactivation anticipée selon les façades et l'intérieur ; II-E éclairage non contributif, sans plafond arbitraire. Les lots B à E ne sont pas livrés. Chaque lot est comparé au précédent, pas de réduction arbitraire du patrimoine visible.

### II-A — livré dans 9d7d2159335f55d5caf5919a99212cfe620d8ed9
- Regroupement au chargement des GLB de mobilier et accessoires rigides opaques par matériau original exact. Aucun remplacement de modèle, décimation, suppression de triangle, réécriture des UV ou changement de matériau.
- Exclusion des assemblages nommés (porte, bureau), animés, transparents, des matériaux à traitement unlit et des données de volume destructible. Les groupes non compatibles conservent leurs routes originales. Reconstruction des meshlets par FinishRange, vérification des comptes de sommets/indices avant publication.
- Le producteur Mg2Catalog.cpp est déjà inclus dans la clé du cache CampusBake ; le nouveau patrimoine sera recuit. Journal lean2_rigid : clé d'asset, nombre de primitives avant/après, triangles conservés. Ces lignes sont produites à la préparation, éventuellement absentes au cache chaud.
- Aucun changement de forêt, seuil MG2, éclairage, parcours, géométrie structurelle ou placement. Aucune compilation MSVC ni validation VR disponible côté agent.
- Lancer uniquement benchmark_lean.bat (mutualisation active, timestamps GPU absents). Comparer frametime par distance, candidats caméra, routes résidentes, triangles MG2 sélectionnés, P95 et largeur du creux. Les triangles source sont invariants ; le nombre de triangles sélectionnés par MG2 peut varier car les partitions changent. Ne pas modifier le diagnostic pour ce lot.

Suite après capture : déterminer le gain réel et le volume de routes retirées. Auditer ensuite les interfaces internes sans supprimer les surfaces susceptibles d'être exposées par la destruction ; conserver les sources et les identités de dommage. La restauration dynamique du patrimoine arrière et intérieur reste un chantier distinct, à brancher sur le système de résidence des pièces déjà existant.


### II-A — résultat Windows validé
Capture cbf93008d1fdcf7283c71cab0cb4ad7454a7a04d, exécutable 8d51c9c0, 12 371/12 371 images soumises, même parcours complet. Retour utilisateur : aucune régression visuelle. Routes résidentes 95 272 -> 91 888 (-3,55 %), plateau candidats 87 893 -> 84 368 (-4,01 %), render_ms P95 4,816 -> 4,731 ms. Triangles sélectionnés moyens 45 946 -> 46 164, clusters 808 -> 820. Le creux médian 220–140 m demeure; l'intervalle >=25 ms occupe 77,85 s contre 79,62 s. Meta Link/ASW cadence les images (36 Hz ou environ 60–72 Hz selon le retour utilisateur); aucun objectif de FPS moyen, aucune attribution directe de render_ms au GPU. 

### II-B — compaction exacte et audit de surfaces
Code 2975a6f20f4daa89bb0b9fb96c3be225d0a55836. Après II-A, réutiliser uniquement les sommets à représentation binaire identique dans chaque route opaque rigide mobilier/accessoires. Conserver les routes, tous les triangles, leur ordre, leur orientation, les attributs, les matériaux et les identités d'objets. Refaire les meshlets via FinishRange; vérifier chaque coin de triangle contre son payload initial avant publication. Exclure les sources nommées, animées, transparentes, unlit, avec triangleSolids ou morphs; rejeter toute partition non conforme. Les fichiers GLB sources restent intacts.
Diagnostic de cuisson lean2_surface : routes, vertices_before/after, triangles, duplicate_oriented (même payload et orientation), coincident_opposite (mêmes positions, orientations opposées dans une route), faces_removed=0. Ce dernier compteur est volontaire : une coïncidence ne prouve pas qu'une surface est intérieure ni que sa suppression est compatible avec la destruction. Ne pas extrapoler ces compteurs aux interfaces entre routes ou aux surfaces partiellement superposées. La suppression certifiée de faces reste conditionnée par une preuve d'identité et d'exposition après dommage.
Lancer benchmark_lean.bat, sans modifier le parcours ni le diagnostic CHOKEPOINT. Comparer à cbf93008 : render_ms et interval_ms par distance, résidence, candidats, triangles/clusters MG2, données de cuisson si présentes, VRAM. Aucun gain présumé. MSVC et VR restent à valider sous Windows.
Suite : exploiter lean2_surface pour décider si une suppression certifiée est justifiée; sinon conserver la compaction si bénéfique et aborder II-C (consolidation architecturale respectant les identités de destruction).
