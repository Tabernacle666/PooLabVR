# OASIS LEAN — nettoyage du contenu natif exclusivement

Base fonctionnelle 4da422e6. Annule les faux bureaux par shader et les meubles cubiques visibles. Aucun changement HLSL, moteur de rendu, sélection MG2, forêt, destruction ou parcours CHOKEPOINT.

Une recette de bureau avec les GLB originaux, sans réduction de leurs triangles: desk_office01, chair_ergonomic01, monitor_24in01, door_office_solid01 (cadre + battant), light_panel01. Un de chaque par bureau retenu, aucune décoration supplémentaire, deux couleurs de lumière, quatre teintes de mur, porte ouverte/fermée. Le moniteur existant est un écran 24 pouces, pas un CRT. Les supports de collision du bureau, de la porte et du luminaire ne sont pas dessinés lorsque les GLB sont présents. Si un GLB requis manque, LEAN échoue au lieu d'afficher des cubes.

Les assets sont importés une fois, les placements utilisent la résidence existante des pièces, sans substitution de modèle à l'entrée ou selon la distance. Aucune toilette, pièce technique, réseau, ascenseur, escalier intérieur ou sous-sol généré. Dalles simplifiées sans boucher le vide du O. Façades, toit et escaliers extérieurs conservés. Journal joueur intact. Le mode comparatif ne modifie pas le moteur standard.

- benchmark_lean.bat : CHOKEPOINT avec contenu LEAN.
- benchmark_lean.bat baseline : même parcours, contenu historique, plan frais dans les deux modes.
- lean_inventory : cumul des cinq lettres, pièces, parties structurelles, fenêtres, lumières, services et placements logiques de mobilier.
- Compilation MSVC et VR non exécutées dans le connecteur. Vérifier les contacts, les portes, l'éclairage et la visibilité intérieure/extérieure. Comparer ensuite les performances. Le patrimoine natif doit être validé avant toute représentation dérivée.

## Correction soustractive
- Aucun nouveau bureau dans une ancienne salle de réunion, boutique, suite ou autre programme. Seuls les anciens hôtes de bureau Office/Research/Reception au-dessus du sol et en façade peuvent porter le mobilier original. Les autres volumes existants restent vides, sans porte ajoutée ni luminaire.
- Maximum une lumière intérieure calculée par étage et par lettre (150 pour le logo entier); choix de la façade alterné par étage. Les autres luminaires conservés sont les GLB émissifs d'origine. Ce plafond est une hypothèse de budget à valider visuellement, pas un résultat mesuré.
- `lean_inventory` compte les vrais hôtes du mobilier, portes et plafonniers des deux variantes, sans assimiler toutes les pièces à des bureaux. Les recettes de sanitaires ne sont plus générées. Le cache campus standard ne reçoit jamais les assets partiels LEAN.
