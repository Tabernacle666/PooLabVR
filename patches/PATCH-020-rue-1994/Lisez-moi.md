# PATCH-020 · Rue de desserte OASIS, 1994

Source paramétrique en mètres. X suit la rue, Y est vertical, Z va vers la forêt. Le code du patch construit la géométrie dans le même format de meshlets que les GLB. Le lanceur prépare depuis le ZIP le GLB de matériaux et ses textures intégrées.

- 200 m en vingt sections de 10 m. Chaussée de 8 m, deux voies de 3,50 m et deux rives de 0,50 m. Dévers de 2 % et bordure visible de 155 mm.
- Le trottoir côté bureaux donne 1,80 m hors de la face inclinée de la bordure. Côté forêt, le module nominal fait 1,65 m. Les joints de 4,4 mm suivent le pas de 1,20 m du PATCH-008 sur toute la longueur.
- Le passage carrossable à X = 12 m offre 4,80 m entre les raccords latéraux. Le bombement et la descente sont échantillonnés sur les triangles de la chaussée. Six lampadaires occupent la rive OASIS, avec le quai de l’abribus en retrait du chemin piéton.
- L’asphalte comprend des reprises localisées. La ligne jaune discontinue est usée et suit les deux pans du bombement. La texture de granulat, le béton, le gazon et la peinture sont générés depuis une graine fixe par `BuildSurface.py` (Python, NumPy et Pillow).

Le support opaque répète le même mesh de section courante. Les extrémités et le passage carrossable ont leurs variantes. Les lignes, les joints et les reprises restent des détails distincts du support cuisiné pour MG2. La route et ses accessoires sont installés dans la session `drive all` de la branche véhicules. Les zones de regards à réserver viendront avec le lot de drainage, où le cadre et le tampon de PATCH-007 resteront indépendants.
