# OASIS — Mandat de fabrication : bureau informatique 1994 premium

## Autorité et invariant
Mandat approuvé par le créateur le 3 décembre 2026. Fabriquer et livrer les assets, pas une nouvelle étude de faisabilité ou un plan seul. OASIS se déroule en 1994. Fidélité industrielle et nostalgie en VR prioritaires : autant de polygones que nécessaire, sans plafond arbitraire. LEAN conserve l'expérience; optimiser ensuite sans l'appauvrir. Aucun logo réel visible. Le créateur ne manipule aucun fichier et ne doit pas gérer les licences lui-même.
Travailler sur la branche existante lab/vehicules. Préparer localement tous les livrables, limiter les connexions GitHub et publier en un seul commit cohérent. Ne pas créer de branche ni de PR, ne pas fusionner dans main. Ne pas toucher au moteur DX12/OpenXR, aux bureaux existants, à l'émulateur ou au gameplay dans ce mandat.

## Point de départ
Conserver intact patches/PATCH-022-bureau-informatique-1994/ pour comparaison. Ses cinq CRT proviennent de la même fonction monitor() : variations de taille et couleur, peu d'identité industrielle. Le 14 pouces livré mesure 355 mm de large et 341 mm de profondeur de coque; le NEC MultiSync 3D de référence mesure 355 x 363 x 406 mm (L x H avec socle x P, confirmer dans documentation primaire). Écart de profondeur de 65 mm pour cette référence, pas une généralisation à tous les CRT. Le créateur a aimé le contre-exemple GLB sans marque inspiré du NEC, avec dalle indépendante et silhouette plus fidèle. Ce prototype local n'a pas été versé dans Git : le reconstruire si indisponible.

## Recherche préalable obligatoire
Pour chaque famille, retrouver des références effectivement commercialisées au plus tard en 1994 : manuels, catalogues, photos face/profil/arrière, cotes hors tout, diagonale visible, angles, socle, commandes, connectique. Exemples à vérifier : NEC MultiSync 3D (1990), NEC MultiSync 3V, Sony Multiscan 15sf, ViewSonic, Gateway 2000 CrystalScan, Packard Bell. Documenter les URLs, modèles, dates, cotes et estimations dans provenance/. Ne pas inventer de fiche technique. Ne pas incorporer de photographies, logos, plans tiers sans droits; géométrie, textures et légendes originales. L'agent traite la conformité sans renvoyer cette tâche au créateur.

## 01 — Moniteurs CRT
- CRT14_Office_Classic : référence NEC, 14 pouces, dalle visible autour de 13 pouces si confirmée, coque profonde, tube bombé, commandes inférieures, base orientable. Variantes ivoire et jauni.
- CRT15_Office_Standard : véritable géométrie distincte de 15 pouces, référence documentée, crème et beige.
- CRT17_Office_Executive : 17 pouces, masse et profondeur distinctes, ivoire.
- CRT15_TrinitronLike : bonus, référence historique Sony sans logo, courbure essentiellement horizontale. Non bloquant.
- Chaque CRT : coque avant/arrière, joint de moulage, ouverture de dalle avec lèvre et profondeur, verre courbe, évents creux et grilles crédibles, socle et pieds, vis et connecteurs, IEC ou alimentation captive selon référence, VGA HD15 bleu avec fiche et câble, câble secteur. POWER, POWER_LED, CONTRAST, BRIGHTNESS distincts selon modèle. Dalle CRT_SCREEN indépendante, UV 0–1, orientation vérifiée, 4:3, prête à recevoir la future texture VGA. Aucun faux écran peint dans la coque.
- Ne jamais produire les différentes tailles par simple changement d'échelle d'une coque générique.

## 02 — Claviers mécaniques
- Keyboard_101_Mech_DIN : grand clavier mécanique 101 touches, référence d'époque (p. ex. IBM Model M, à vérifier), DIN 5, blanc cassé et usé.
- Keyboard_101_Mech_PS2 : format complet, Mini-DIN 6, référence ou variante documentée.
- Keyboard_Compact_PS2 : compact historique, implantation réelle.
- Frappe à un doigt en VR : grosses touches hautes, profil de rangées, espace entre touches, légendes lisibles, touches F et pavés distincts. Pas de chiclets. Respecter les dimensions physiques et le pas standard d'environ 19,05 mm quand applicable.
- Chaque touche possède un nom stable (KEY_A, KEY_ENTER, etc.), pivot, course et légende solidaire. Documenter mapping scancode et repères/hitbox utiles à l'intégration. Ne pas fusionner toutes les touches du master. Agrégats dérivés facultatifs, jamais à la place du master interactif.
- Matériaux éditables coque, touches, légendes, LED, câble. Usure raisonnable : espace lustré, jaunissement, légendes partiellement effacées, quelques touches dépareillées.

## 03 — Souris
- Mouse_2Button_MSLike_Serie : souris à boule blanche/grise, silhouette Microsoft documentée sans logo, DB9.
- Mouse_2Button_Angular_Serie : deuxième silhouette angulaire indépendante, DB9.
- Mouse_3Button_PS2 : trois boutons, usage X11 crédible.
- Pas de molette anachronique. Boutons séparés avec pivots/repères de clic, coque, dessous, bille, anneau, patins, joint, passage de câble. Origine de pose et repère de saisie. Câble et fiche inclus, éditables. Trois silhouettes, pas trois couleurs d'une souris moderne.

## 04 — Tapis de souris
- Mousepad_Rect_Soft : textile sur mousse/caoutchouc, coins arrondis.
- Mousepad_Square_Firm : mince/rigide, référence d'époque.
- Au moins trois finitions gris, bleu, couleur d'entreprise fictive. Dessus indépendant MOUSEPAD_SURFACE avec UV planes 0–1 et texture remplaçable sans refaire le mesh. Dessous, tranche et usure distincts. Aucun logo réel.

## 05 — Câbles
Chaque appareil câblé : VGA, secteur, clavier, souris. Courbes Bézier éditables dans Blender, diamètres et gaine crédibles; GLB en maillage continu avec fiches et pivots distincts. Connecteurs HD15 (broches et vis), IEC/NEMA, DB9, DIN 5, Mini-DIN 6 selon modèle. Position par défaut plausible, fiches non flottantes, repères de connexion. Trajectoire, teinte et longueur apparente facilement modifiables. La simulation de flexion dans OASIS est hors périmètre.

## 06 — Matériaux et conventions
1 unité = 1 m, origine au plan de pose. Blender façade -Y, haut +Z; glTF façade +Z, haut +Y (convention PATCH-022, vérifier après export). ABS crème/ivoire/beige, jaunissement, rugosité et usure crédibles. Matériaux indépendants pour plastique, touches, boutons, câble, tapis, dalle. Textures originales rééditables, UV propres, nœuds actionnables distincts. Aucun plafond de triangles; rapporter les comptes réels. La géométrie visible prime sur la réduction artificielle.

## 07 — Livraison
Créer patches/PATCH-023-bureau-1994-premium/ (ou prochain numéro libre).
- Bureau-1994-Premium.blend : master éditable, collections par modèle.
- Fabriquer.py : script reproductible de fabrication ou d'assemblage/export, sources additionnelles nécessaires.
- Catalogue.json : identifiants, famille, références, cotes, triangles, variantes, matériaux recolorables, chemins GLB, pivots et nœuds d'interaction, repères, mapping clavier, validation.
- Lisez-moi.md : reconstruction, import d'un appareil isolé, conventions, texture VGA/tapis, modification câbles/teintes, limites.
- Apercu.jpg et Detail.jpg : deux vrais rendus du master final (global et détails face/profil/arrière, connectique et touches). Pas de mockup généré à la place de la géométrie.
- GLB/ : modèles individuels et variantes utiles, directement accessibles, aucun RAR/ZIP.
- provenance/ : références historiques, cotes et hypothèses, licences des éventuels éléments externes.
Minimum : 3 géométries CRT, 3 claviers, 3 souris, 2 géométries de tapis avec 3 finitions au moins, câblage complet. Les recolorations ne comptent pas comme silhouettes nouvelles. Bonus non bloquants : Trinitron-like, haut-parleurs, disquettes, repose-poignets et autres accessoires d'époque.

## 08 — Validation avant publication
1. Inspecter les modèles réels sous plusieurs angles et comparer dimensions/proportions aux références.
2. Réimporter tous les GLB; vérifier échelle, axes, dimensions, normales, matériaux, UV CRT_SCREEN et MOUSEPAD_SURFACE. Damier 4:3 non retourné.
3. Vérifier la possibilité d'animer une touche séparément avec légende, pivots des boutons, câbles/prises sans pièces flottantes ou intersections visibles.
4. Générer les deux rendus depuis le master final.
5. Rapporter les tests effectués et limites; ne pas prétendre avoir testé en VR si indisponible.
6. Un seul commit sur lab/vehicules. Si conflit, inspecter le nouveau HEAD sans écraser le travail d'un autre agent. Ne pas multiplier les connexions/retries. Remettre SHA et liens vers les deux rendus, modèles et limitations.

## Intégration future (hors mandat)
Sélection stable par bureau, priorité aux 14 et 15 pouces, 17 minoritaires. Proportions artistiques à régler plus tard, pas des statistiques historiques. Chaque moniteur devra pouvoir recevoir une texture VGA 4:3, chaque clavier permettre la frappe à un doigt, souris saisissable, tapis repeinturable. Ne pas implémenter ces systèmes ici.

## Message de reprise
Lis intégralement patches/PLAN_BUREAU_1994_PREMIUM.md puis fabrique le pack approuvé. Références industrielles documentées, modèles distincts, aucun logo, câbles complets, clavier mécanique à touches indépendantes, souris à boule et tapis repeinturables. Livrer Blender, GLB individuels, script, catalogue, provenance et deux rendus du vrai modèle. Préparer localement puis un seul commit sur lab/vehicules. Ne touche pas à main.
