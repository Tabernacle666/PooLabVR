# OASIS LEAN — nettoyage du contenu natif, exclusivement

Annule intégralement le lot 8c4f09e0 (shader de faux bureau, faux impact benchmark et branche relief). Base fonctionnelle 4da422e6a73593317d6adbb1ddf2765a5907cbc8. Pas de modification du moteur de rendu, de HLSL, MG2, de la forêt, du chemin VR, des algorithmes de destruction, ni du parcours CHOKEPOINT.

## Contenu
Une seule recette géométrique native de bureau, utilisée pour chaque pièce d'origine réellement adjacente à une baie vitrée extérieure, y compris les anciennes fonctions non-bureau. Le plan d'origine conserve les positions et identités. Une table, une chaise, un CRT, une porte ouverte ou fermée, un luminaire et une vraie lumière chaude/neutre par bureau. Quatre teintes existantes de mur. Les meubles sont des solides simples partageant le maillage natif de boîte; ce n'est pas un atlas ni un nouveau maillage fusionné. Les dimensions physiques du mobilier sont constantes; les murs suivent les pièces existantes. Le catalogue des meubles détaillés n'est pas importé dans LEAN. Aucune tasse, clavier, décoration, plomberie, toilette, évier, réseau, ascenseur, escalier intérieur ou sous-sol n'est généré. Les dalles sont simplifiées sans boucher le vide du O. Façades, vitrages, toits, escaliers extérieurs et terrain sont conservés. La porte de chaque bureau est géométrique, pas un état simulé par shader.

Les sources natives participent au même rendu et à la même admission existante que les autres parties du bâtiment. La simplification ne force pas MG2 et n'ajoute pas de sélection LOD. Les dégâts existants s'appliquent aux parties effectivement présentes. Le mode LEAN utilise une recette fraîche et ne touche pas au journal joueur existant; le cache secteur est contourné. Le moteur standard demeure inchangé hors option.

## Exécution
- benchmark_lean.bat : CHOKEPOINT standard, contenu natif LEAN.
- benchmark_lean.bat baseline : même parcours et scène d'origine, plan frais dans les deux modes.
- Une seule ligne lean_inventory agrège les cinq lettres: pièces, parties natives sources, fenêtres, lumières intérieures/toit, services, et quantités de la recette LEAN. Les colonnes mobilier de la baseline sont des valeurs non comptées (0), pas un inventaire de l'original.
- Comparer les logs par distance, intervalle des images, temps de préparation/rendu, routes, VRAM, stabilité. Aucune explosion injectée ni changement de parcours.
- Aucun résultat de compilation MSVC ou VR n'est revendiqué. Valider l'apparence, les vrais volumes en stéréo et la performance avant d'envisager le relief ou le prochain chantier.
