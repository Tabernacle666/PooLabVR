# CAPACITES — projecteur de boue et de neige

## Réception

Dans la scène du sol technique, SCORIA démarre en brun (boue amusante). A droit cycle brun → blanc bleuté (neige) → main vide → BASALT → brun. La gâchette droite tire une impulsion, ou maintenue répète à 5 Hz maximum en continu. Déposer sur l'asphalte libre de la piste, puis embarquer sur le FourTrax ; le projecteur n'intercepte jamais ses commandes. Hors de la scène technique, le cycle et le lanceur de tasses sont inchangés.

Tuning initial : 32 litres de volume de référence par impulsion (4 paquets × 8 L, 10 m/s, cône étroit, empreinte de dépôt de rayon 25 cm). 160 L/s en maintien nominal. La source est volontairement génératrice de matière ; une fois émis, le volume se conserve à l'intérieur du domaine de sol existant. Il n'est pas récupéré d'une réserve ni simulé individuellement grain par grain. Hors du domaine technique, le bord absorbe les paquets comme pour le transport natif. Les autres couches gardent les règles de mélange du SoilPatch.

## Chemin de production

- `AppSession.cpp` / `OrbitTool` : commande et sélection, sans passer par le projectile spectacle, ni le lanceur de corps rigides en céramique.
- `NativeMudTerrain::ProjectMatter` → `EmitMatter` → `SoilMobility::Supply` : un lot de quatre paquets de matière, sans objet WorldRegistry, sans BLAS de projectile. La première intégration se fait sur l'intervalle suivant leur émission.
- `SoilMobility::Step` : trajectoire balistique et collision avec le champ de hauteur courant, demi-cellule maximum par segment horizontal ; pas de BVH de véhicule pour le jet. `DepositParcel` répartit le volume sur les cellules 10 cm par aire d'intersection de l'empreinte ; `SoilPatch::Deposit` conserve la recette, réveille le voisinage et déclenche la publication de la géométrie native. Le FourTrax utilise ces mêmes colonnes pour le contact des pneus et la lame.
- `NativeMudTerrain::PublishClods` et `SoilSprayVS/PS` : échantillons raster stéréo procéduraux. Une impulsion ajoute 4 enregistrements de 64 octets (256 octets de données de jet par image tant que les quatre paquets sont en vol), et 256 échantillons visibles au maximum. Aucun buffer par grain, aucun objet persistant par grain. Le shader réduit la dispersion de ces échantillons autour du volume transporté. Le rendu des projections de pneus n'est pas modifié.
- Le SCORIA garde son mesh ; sa couleur est un paramètre de l'instance main droite, pas un asset supplémentaire ou HUD. La matière au sol conserve le chemin de géométrie et de publication existant, ainsi que la consolidation des blocs stabilisés introduite par a429b44b.

## Invariants et coût

Invariant créateur : seul le résultat perceptible — trajectoire crédible, volume qui s'accumule réellement, couleur/matière lisibles, réaction mécanique des pneus et lame, état persistant — doit être préservé. Il ne faut pas assimiler l'exactitude perceptive à l'identité des grains.

1. **Un grain visible = un corps/une collision** : inutile. Quatre paquets transportent tout le volume ; le nombre d'échantillons raster est indépendant du volume exact des grains. Au grain nominal du moteur (rayon 4 mm boue / 3 mm neige), 32 L auraient demandé environ 119 000 / 283 000 échantillons, contre 256 ici. Réduction du nombre d'échantillons d'environ 465× / 1 100×, pas une mesure de frametime. L'impact est élargi plutôt qu'un empilement de quatre sphères hautes et rigides.
2. **Chaque grain intervient dans DXR et projette sa propre ombre** : inutile en vol. On garde les contributions raster stéréo avec profondeur ; le matériau déposé garde la géométrie et l'éclairage DXR du sol. Les guides NVIDIA signalent la dépense de construction d'AS pour les particules et géométries très dynamiques. Aucun pipeline RT supplémentaire.
3. **Le jet doit interagir exactement avec tous les obstacles** : assoupli pour ce chantier. Il heurte la surface native mais ne colle pas au capot, ne rebondit pas sur les arbres et ne simule pas les collisions entre gouttes. Les dépôts, eux, réagissent aux pneus et à la lame. La cohésion, le contact et la densité des matières déposées ne sont pas remplacés par une simple texture.
4. **Une trace persiste en tant qu'objets physiques actifs** : inutile. Une fois au sol, le paquet est détruit ; seul l'état clairsemé des colonnes subsiste et le chemin de publication/gel asynchrone préexistant gère le maillage. Aucune réécriture des cellules stables par le projecteur. Le cycle complet de publication DX12 doit cependant encore être validé sur la RTX ; aucune garantie de 72 Hz à ce stade.
5. **Exactitude de toutes les microgéométries/actualisation à chaque image** : ne pas modifier les contacts ou les ombres de scène pour obtenir artificiellement 72 Hz. Si une dette reste, examiner le nombre de cellules réveillées, les pages en attente et les BLAS de blocs stabilisés. Les changements de quelques millimètres déjà traités par le seuil de publication ne justifient pas une reconstruction planétaire. Le délai entre hauteur canonique et snapshot prêt est celui du moteur existant ; il faut le garder borné et visible par la télémétrie, non augmenter aveuglément les seuils.

DX12 permet aussi de compacter les draws visibles avec compute + ExecuteIndirect, mais ce serait une seconde architecture inutile pour ce jet borné : les blocs 64 grains sont déjà un draw instancié dans `GraphicsRender.cpp`. En cas de coût mesuré du spray résiduel, le culling par bloc/coverage et les densités pilotées par la taille angulaire des grains sont les suites logiques, sans toucher la matière au sol.

Références techniques :
- NVIDIA, [Ray Tracing Best Practices](https://developer.nvidia.com/blog/ray-tracing-best-practices/)
- Microsoft, [Indirect drawing and GPU culling](https://learn.microsoft.com/en-us/windows/win32/direct3d12/indirect-drawing-and-gpu-culling-)

## Vérification effectuée

`tools/test_soil_projector.cpp` (test fonctionnel C++20 portable, pas un benchmark VR) : cinq impulsions de 32 L sur l'asphalte du modèle de champ 1 km², séparément pour chaque matière. Volume déposé de 160 L conservé, hauteur maximale 20,37 cm, zéro cellule active et zéro nouvelle modification de surface pendant 72 pas au repos. Contact du châssis FourTrax et déplacement de matière par sa propre lame validés ; force de lame dans ce scénario synthétique : 263 N boue / 23 N neige. Les tests existants sol/mud/BigRedSoil et FourTrax sont exécutés séparément. Compilation Windows, shader DXC et réception visuelle DX12/OpenXR restent à vérifier sur le matériel cible.
