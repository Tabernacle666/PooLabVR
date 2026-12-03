# OASIS — Lucioles : recherche, pulsation et renouvellement spatial

## Sources et limites

- Buck & Case, *Control of flashing in fireflies. I. The lantern as a neuroeffector organ*, 1961. https://doi.org/10.2307/1539429 — durées rapportées de 100 à 1000 ms, latence variable et extinction sensible aux conditions.
- *Expression of the nos gene and firefly flashing*, 2014. https://pmc.ncbi.nlm.nih.gov/articles/PMC4207525/ — délai de 100–150 ms entre le signal nerveux et le maximum lumineux, à ne pas assimiler à la seule montée visible.
- *Embracing firefly flash pattern variability with data-driven species classification*, 2024. https://doi.org/10.1038/s41598-024-53671-3 — variabilité réelle des durées et intervalles entre individus/espèces.
- *Light from a firefly at temperatures considerably higher and lower than normal*, 2021. https://doi.org/10.1038/s41598-021-91839-3 — mesures temporelles et influence de la température.
- NatureServe, *Pyractomena angulata*. https://explorer.natureserve.org/Taxon/ELEMENT_GLOBAL.2.747835/Pyractomena_angulata — scintillement orange de 0,5–1 s répété toutes les 2–4 s. Inspiration de cadence seulement, pas reproduction exacte de l'espèce.

Les 50–100 ms de montée, 20–60 ms de plateau et 150–300 ms d'extinction à 15 % de duty sont des choix de simulation (220–460 ms au total). La période nominale individuelle est 2,6–3,4 s, avec décalage variable par événement jusqu'à 0,38 s. Les couleurs bleue/violette et le plafond 7 m/s sont des choix du créateur, pas des mesures entomologiques. L'orientation est approximée par la direction de déplacement; le corps anatomique n'est pas modélisé séparément.

## LEAN et hystérésis

Deux cohortes de 12 pistes maximum; la seconde privilégie des contacts plus en avant et la direction anticipée du déplacement. Admission sur végétation résidente à 2–7,1 m; retraite hors de la zone visible (8,5 m ou derrière). Retrait/réutilisation des pistes hors champ, admission dans l'obscurité, vitesse plafonnée à 7 m/s. Aucun seuil marche/course/voiture ni quota de visibilité imposé. Le nombre de cohortes effectivement visibles dépend du terrain, de la vitesse et du frustum; le comportement souhaité doit être confirmé en VR.

Suppression complète des traces surfaciques E-066; ancien ordinal ORBIT réservé pour compatibilité. Pulsation unique alimentant corps/halo, PBR et fog, aucun changement de gamma ou de puissance. Autorisation de la nuit éclairée par la lune. Pas de nouvelle passe ni de géométrie individuelle; seule la liste lumineuse compacte est envoyée au shader.

## Validation à exécuter

- BETA, forêt de nuit et nuit avec lune, immobilité 30 s; examiner les flashes en déplacement et leur extinction.
- Marche continue à 5 km/h, course puis véhicule; traverser plusieurs limites de tuiles sans tourner la tête, puis refaire en tournant. Observer renouvellement devant le joueur et chevauchement naturel, pas de téléportation lumineuse.
- Contrôler absence de lumière résiduelle après extinction, aucune exposition globale modifiée, cohérence stéréo et occlusion.
- Comparer frametime avant/après sur mêmes trajectoires et réglages; surveiller les limites du micro-éclairage.
- Compilation Windows/DX12, validation Quest et mesures matérielles non exécutées dans cet environnement.
