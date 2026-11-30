# OASIS LEAN — lot 1, proxy extérieur natif expérimental

Base 4da422e6a73593317d6adbb1ddf2765a5907cbc8. Mode opt-in, moteur normal inchangé dans son comportement prévu. Une pièce analytique partagée, trois axes (porte ouverte/fermée, trois températures, quatre couleurs de mur), zéro mobilier et lumière intérieure résidentiels. Sous-sols, réseaux, ascenseurs et pièces non générés dans la scène LEAN. Façades, silhouette, toit et escalier extérieur conservés. Le plan logique original subsiste. Cache secteur/campus contourné; journal utilisateur non réutilisé. AppendWorktop non appelé dans le mode LEAN.

Le shader approxime les meubles et volumes de la pièce par intersection analytique par œil; pas encore de bake photoréaliste. Les fenêtres distantes convergent vers une radiance moyenne. Le chemin vitrage reste natif transparent. Un bureau visuel par baie. L'agrégation de façade et la reconstruction d'un véritable relief texturé restent à faire.

Impact XYZ synthétique par intersection des parties de façade avec une boîte locale; vitrages touchés retirés, journal et reconstruction locale existants. Pas une bombe simulée en vol, ni une mise à jour de texture de relief. La forêt et le parcours sont inchangés.

## Benchmark
- benchmark_lean.bat baseline : CHOKEPOINT normal, sans agrégation expérimentale.
- benchmark_lean.bat clean : même CHOKEPOINT, LEAN sans impact.
- benchmark_lean.bat : LEAN avec événement synthétique à 45 m de la façade, journal lean_blast (XYZ et parties touchées).
Comparer intervalles image, temps de préparation/rendu, VRAM, routes, et stabilité. GPU timing facultatif identique pour chaque run. Isoler les images transitoires de publication. Vérifier MSVC/DXC, rendu deux yeux, persistance de la brèche. Aucun résultat compilé ou VR revendiqué.

## Suite
Retrouver projection de pièce (6d1fdbbfbe75a55d8e9333ce932829260eec6285), publication de relief modifié (78f9bbf31a8bd4b61e22005335249d830d95baf4), sans restaurer globalement le moteur supprimé (5f7047be2824d2ae3530eee86c780278ffbfecd5). Remplacer le proxy natif par façade agrégée couleur/profondeur, atlas de la seule pièce, invalidation locale de page par XYZ et publication atomique. Comparer au présent lot, pas de nouveau moteur généraliste.
