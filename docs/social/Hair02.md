# Lara17 • Hair02 XPBD

## Essai sur Quest 3S

Au départ, Lara est en pose fixe, les cheveux libres à sec, à la longueur de référence et à la densité centrale de 73 384 fibres. Le vent d'essai est coupé. **A seul déclenche le saut**. Si Lara est au sol, elle se relève avant de sauter. Une pression maintenue ne relance pas le saut. Start enchaîne ragdoll, marche, gel du corps (Freeze), puis ragdoll. La pause de Lara garde le casque et les commandes actifs.

**Back seul** change de page au relâchement. La croix du haut montre l'axe horizontal et celle du bas l'axe vertical. Chaque pression éclaire l'axe utilisé et affiche la nouvelle valeur. La page initiale est Cheveux.

| Page | Gauche et droite | Bas et haut |
|---|---|---|
| Cheveux | 66 598, 73 384 ou 80 170 fibres, mêmes guides | Court, référence ou long. La coupe conserve la direction brossée |
| Tenue et souffle | Brume, Galbe, Brume HD, Galbe HD et Brume realHD (au départ) | Silence et dix profils audio. **Profil 2 au départ** |
| Visage | Automatique ou l'une des 13 formes de bouche | Automatique ou l'une des quatre expressions des sourcils |
| Météo | Vent coupé ou actif | Pluie coupée ou active |
| Posture | Neuf poses de référence. La sélection quitte la marche ou le ragdoll | Limites articulaires désactivées ou activées |

Les axes cycliques reviennent au début après la dernière valeur. Sur un réglage binaire, gauche ou bas coupe, droite ou haut active. Les anciens raccourcis Back maintenu avec gauche, droite ou bas restent disponibles pour commuter le vent, commuter la pluie ou réinitialiser la pose et les cheveux. Ils conservent la page sélectionnée. Les réglages de coiffure et de météo survivent au retour initial.

| Commande | Action |
|---|---|
| Stick gauche | Déplacer Lara dans chacune des quatre postures |
| Stick droit latéral | Regarder sans pivoter. Maintenir la butée pour tourner après le regard |
| Stick droit vers le haut | Debout, monter sur les pointes. Dévier légèrement pour regarder, maintenir la diagonale haute pour pivoter sur les pointes |
| Stick droit vers le bas | S'accroupir, passer à quatre pattes et ramper. Relâcher au niveau voulu. Haut inverse la progression |
| L3 seul, R3 seul | L3 lâche le corps en ragdoll, R3 commute le vol du joueur |
| Manettes Quest | X change la posture du joueur, Y capture. Chaque gâchette règle le contact de son gant et la traction de la pince. La poignée saisit et relâche Lara indépendamment |
| Gamepad de Lara | Y démarre la télémétrie. Un deuxième appui la termine et ouvre le TXT. B, X, L1, R1, L2 et R2 restent libres. Les gâchettes sont disponibles pour des actions analogiques |

La durée de l'avis vient du paramètre Windows d'accessibilité des notifications. Si la lecture échoue, le repli utilise la durée système du double-clic. Le vrai menu de pause reste prioritaire. Le panneau réutilise son plan stéréo à 1,4 m, sa grille de 720 × 480, ses marges, sa palette et ses lignes de 42 unités. Les deux colonnes prévoient neuf caractères pour le mot le plus long et un espace. Les croix occupent trois cases sur trois avec une marge. Le choix de page et les valeurs passent ensemble au rendu.

Les dix jeux de filtres audio sont repris de [LaraBreath.h dans Social](https://github.com/Tabernacle666/PooLabVR/blob/dff0cdce29ed7dd0be9f2ac30fcbf57ba38ac9e1/src/app/LaraBreath.h). Le cycle respiratoire visuel est conservé. Le délai de 95 ms entre les poses intermédiaires et les plages du visage viennent du contrôleur précédent.

Comparer d'abord la raie, les tempes, les contours des oreilles et la nuque à distance identique. Écarter les cheveux en pressant la gâchette, glisser une mèche derrière l'oreille puis retirer la main. Observer si le contact résiste au repos et si une secousse de tête le défait. Répéter après mouillage. Le test échoue visuellement si la mèche se remet automatiquement en place, traverse la peau ou demeure soudée à l'oreille. Il n'y a ni attache temporisée ni seuil de secousse.

## Vidéo des changements de tenue

Chaque changement de tenue visible démarre un clip dès la première image de la nouvelle tenue. La tenue de démarrage ne déclenche rien. Le clip comprend 300 images de jeu consécutives, soit environ 4,17 s à 72 Hz. Si la tenue change à nouveau, le clip en cours continue et un autre commence. Les deux utilisent les mêmes images pendant le chevauchement.

La vidéo reprend le rendu final de l’œil gauche, mains comprises. Le GPU réduit la résolution par moyennage si elle dépasse le nombre de pixels du Full HD et range les images NV12 en mémoire. Une fois les 300 images rendues, un fil séparé attend la fin de leur transfert puis utilise [Media Foundation](https://learn.microsoft.com/windows/win32/medfound/tutorial--using-the-sink-writer-to-encode-video) pour créer un MP4 H.264 sans audio. Le débit cible reprend le budget par pixel et par image de cet exemple. La capture ajoute du travail GPU et de la mémoire, sans attente du codeur dans le rendu.

Le fichier est publié après finalisation dans `.oasis-local` avec le nom de la tenue, la révision de l’exécutable fournie par le lanceur et un identifiant de prise. En lancement direct sans journal, le dossier temporaire de Windows sert de destination. Une sortie normale termine les clips complets et abandonne les prises incomplètes.

## Télémétrie sur Y du gamepad

La télémétrie est désactivée au démarrage. Y la lance en mémoire. Y la ferme après réception des images déjà en cours et ouvre le TXT. Le coût de lecture et la mémoire occupée par les résumés s’appliquent tant que la capture est active.

Pour distinguer une chute d’un glissement ou d’une correction géométrique, lire ensemble les champs suivants.

| Champs | Interprétation |
|---|---|
| `simulation_ms`, `enfilage`, `reset_cheveux` | Temps physique cumulé depuis le premier échantillon et changements d’état. Les déplacements ne sont pas comparés à l’ancienne géométrie lors d’une réinitialisation. |
| `y_min`, `y_max`, `sous_sol_mm` | Hauteurs extrêmes des sommets de chaque pièce et profondeur maximale de leur centre sous le sol. |
| `peau`, `glisse`, `normale_N` | Sommets en charge contre la peau, nombre qui glissent et somme des intensités des réactions normales estimées à partir des multiplicateurs physiques. Cette somme inclut les réactions horizontales. |
| `ruban_pct` | Allongement positif moyen des triangles du ruban selon le fil circonférentiel du patron. Ce champ apparaît uniquement si la pièce a un ruban. |
| `ecart_mm`, `id_ecart` | Plus grand écart entre déplacement observé et vitesse finale multipliée par le pas. Inclut les corrections géométriques et les variations de vitesse en cours de pas. |
| `cheveux_tissu`, `main_tissu`, `plis`, `projections_peau_cheveux` | Compteurs GPU existants des échanges d’impulsion et des projections de guides depuis l’intérieur de la peau. |
| `equilibre_ms` | Temps de la reprise des tensions et de la validation des contacts, déjà compris dans `tissu`. |

La capture en mémoire suit le casque, les deux gants et l'origine de Lara en mètres. À chaque image, le TXT donne un repère fixe par groupe et les positions avant et après du point qui s’est le plus déplacé. Le nombre de points mobiles, la moyenne quadratique des déplacements (RMS) et le maximum en millimètres couvrent tous les sommets de la peau, tous les nœuds des guides et les deux pièces de la tenue. Les fibres de rendu interpolées ne sont pas des points simulés indépendants.

Les chronos GPU reprennent les passes existantes. `intervalle` mesure l’écart en millisecondes entre deux prédictions d’affichage XR. `casque_Hz` donne la cadence de session et `pas_ms` la durée réellement envoyée aux shaders de physique. Les coûts de la copie GPU et de la lecture CPU de la télémétrie sont rapportés séparément. La lecture utilise les images déjà terminées. À la fermeture de la capture, le fichier `lara-telemetrie-*.txt` est écrit en arrière-plan dans `.oasis-local` à côté du journal GPU (répertoire temporaire Windows en lancement direct sans journal). La commande Y du Quest reste une capture d'écran.

### Trouver la passe dans une capture Y

Le premier tableau du TXT regroupe les pas actifs de chaque tenue par pièce, hors enfilage. `hausses` compte les augmentations d’énergie de la passe, `dont_pas_en_hausse` celles où la pièce finit aussi le pas avec plus d’énergie. `pic` et `image` renvoient à l’événement à examiner. Les valeurs sont signées, en joules, sans seuil. La précision est celle des états et des réductions GPU en virgule flottante.

Pour une pièce posée au sol, lire `bilan` sur plusieurs images. `dE_pas` compare le début et la fin du même pas. `W_appuis` additionne le produit de chaque impulsion finale par la vitesse imposée de sa surface. Le sol fixe fournit un travail nul. `reste` soustrait ce travail à la variation nette. Il peut encore contenir échanges entre pièces, réactions des cheveux, dissipation et erreurs numériques. Une hausse locale suivie d’une baisse égale dans la même image ne démontre aucune accumulation.

| Ligne | État observé |
|---|---|
| `Dress`, `Textile.gravite`, `Textile.preprojection` | Départ, prédiction libre reconstruite, puis mouvement sur les ancrages existants avant la membrane. |
| `Textile.tuiles`, `Textile.coutures` | Prédiction déchargée destinée au contact, vitesse d’essai déduite du trajet. |
| `TextileContact`, `TextileLift`, `HairFaces.tissu` | Position provisoire du solveur, détection des appuis de face sans déplacement, puis retrait des éléments rompus. |
| `TextileResolve.impulsion` | Effet cinétique des impulsions entre plis en attente. Clothe01 ne lance aucune simulation capillaire. |
| `TextileBalance` | Évaluation sur les plans retenus avant et après les balayages inverses. |
| `TextileGather.fils` | État chargé par les bretelles et les limites des fils, avant le calcul de la tension des boucles. |
| `TextileEquilibrium` | Position de départ du calcul global et déplacement proposé avant la réaction couplée des appuis. |
| `TextileCandidate`, `TextileCandidate.final` | Réaction couplée puis vitesse retenue dans le repère de l’appui. Ces deux lignes ont la même position. |

Chaque ligne décompose la variation en énergie cinétique, gravité et énergie élastique. La gravité est relative au début du pas. Le calcul élastique utilise le tenseur de la pièce, le cisaillement, le ruban en extension et l’angle signé des charnières. Il exclut les contraintes de compliance nulle et les éléments rompus. Les travaux de contact sont des estimations cumulées au stade indiqué, à ne pas additionner entre stades. Les pics indiquent l’indice global du sommet. `decroche` et `raccroche` comptent les transitions entre adhérence et glissement au cours de la résolution.

`ordre_30479` donne les dispatchs réellement exécutés, avec la référence de l’état après chacun. Le nœud 30479 est le point 3 du guide 802 en base zéro. Une même référence indique que la passe ne réécrit pas le nœud. FibreContacts donne sa prédiction libre. HairSolve et HairProject donnent les positions intermédiaires et le registre de vitesse brut, qui peut contenir le mouvement d’un appui. HairFinish fournit la vitesse incidente, la vitesse avant les dernières projections et la vitesse finale, avec le déplacement par rapport à l’entrée de l’image. Les quatre chiffres de `modes` décrivent la peau, le gant, le sol et le tissu dans cet ordre. Un zéro signifie libre, un 1 glissement, un 2 adhérence. Une initialisation, un changement de longueur et un transport discontinu sont signalés.

Les variantes de capture lisent les mêmes valeurs intermédiaires dans la résolution. Les autres sondes observent les tampons sans écrire dans la simulation. Les résumés sont réduits sur le GPU et lus une fois l’image terminée. Pendant Y les temps des passes comprennent l’instrumentation et `copie_GPU` inclut la réduction finale. En dehors de Y, le moteur utilise les shaders ordinaires et n’émet aucune commande de sonde. Les ressources sont libérées à la retraite des dernières images enregistrées.

## Tenues

Chaque cran correspond à une coupe physique. La seconde colonne compte la membrane XPBD. La troisième inclut la doublure géométrique et les tranches aux bords libres.

| Tenue | Triangles physiques | Triangles affichés | Construction |
|---|---:|---:|---|
| Brume | 2 552 | 5 736 | Brassière souple en maille et culotte |
| Galbe | 4 816 | 10 376 | Bonnets moulés à trois couches, pont, dos et bretelles extensibles |
| Brume HD | 10 208 | 25 472 | Maille souple, bretelles et bords arrondis |
| Galbe HD | 19 264 | 44 480 | Bonnets moulés, bretelles doubles et bords arrondis |
| Brume realHD | 31 016 | 68 976 | Deux bonnets formés séparément, bretelles doublées, bas taille haute et empiècements latéraux |

#### Brume realHD

`python tools/social/brume.py` produit uniquement `art/social/Lara17.brume.xpbd`. Les quatre autres tenues restent dans leur archive. Le plafond de 70 000 triangles inclut les deux faces et la fermeture des 868 bords libres. Les 13 968 triangles du haut et 17 048 du bas alimentent le solveur habituel.

Chaque bonnet est taillé sur une demi-enveloppe du buste. Trois plis de maille forment une coque de 1,95 mm. Le pont doublé stabilise les bonnets sans souder les deux coques en un seul bloc rigide. La bretelle de 12,7 mm de large fait 1,30 mm d’épaisseur nominale. Ses quatre points d’attache par extrémité sont partagés avec le bonnet et le dos. Le patron spécifie un allongement longitudinal nul à l’avant et une limite de 20 % après le sommet de l’épaule. Les limites du patron ne garantissent pas leur respect exact à chaque image.

Ces choix adaptent [le pont stabilisé de Make Bra](https://learning.makebra.com/instructions/full-band-bra/), [les bretelles mixtes de Bra-Makers Supply](https://www.braandcorsetsupplies.com/wp-content/uploads/2016/09/What-do-I-need-to-make-a-bra.pdf) et [les ailes de maintien](https://brasewingbee.com/wp-content/uploads/2021/08/Adding-Support-to-a-Bralette.pdf). La largeur reprend le demi-pouce de Brume. Les tissus du projet servent de substituts aux étoffes de confection.

La ceinture est centrée à la taille naturelle. Sa longueur au repos vise 85 % du tour mesuré, d’après [la finition de taille de Sinclair Kiki](https://sinclairpatterns.com/products/kiki-underwear-briefs-knickers-undies-pdf-sewing-pattern). La réduction diminue progressivement jusqu’au bassin. Le devant, le dos et le fond doublé restent opaques. Seuls les empiècements latéraux du bas et les ailes du haut ont une maille ajourée. Le motif de feuilles est réservé aux bonnets. Le ruban reçoit des coutures longitudinales et un zigzag. Couleur, couverture, relief et rugosité partagent les mêmes coordonnées de coupe.

La densité, l’épaisseur, la flexion et les limites d’allongement viennent de chaque panneau. Les panneaux ajourés utilisent les propriétés de la maille de bain pour ces données. Le format XPD4 conserve un seul tenseur de membrane par pièce. Le nombre de couches, les bandes élastiques et les coques utilisent les mécanismes existants. Le maintien sur le corps et le comportement en mouvement restent à vérifier en VR.

#### Brume HD et Galbe HD

Les deux versions HD divisent chaque intervalle du patron en deux dans chaque direction. Les deux bandes de la bretelle partagent une rangée centrale. Les longueurs sur papier restent de 12 pouces pour Brume et de 11 pouces pour Galbe. La hauteur de la culotte reste de 4 pouces pour Brume et de 5 pouces pour Galbe. Le tour prévu situe la ceinture sur le versant supérieur des hanches.

#### Épaisseur et plis

La coque a une surface médiane mobile et deux faces séparées par l’épaisseur du patron. Les bretelles ont une épaisseur nominale de 0,65 mm pour Brume et de 1,10 mm pour Galbe. Les trois épaisseurs du bonnet moulé totalisent 1,65 mm. Un sommet partagé conserve le rayon de la pile la plus épaisse qui arrive à la couture. Ce rayon reste fixe en mètres pendant la simulation. La projection peut occuper moins d’un pixel selon la distance et l’angle de vue.

Sur les deux versions HD, quatre facettes ferment chaque tranche en demi-cercle. Le rendu suit la position résolue et le rayon de contact du sommet. Le volume total peut varier avec la surface du tissu. Le modèle ne simule pas un solide tétraédrique.

Le volume de recherche englobe le coin le plus épais. Pour un contact entre plis HD, le solveur additionne le rayon du point et le rayon interpolé là où il touche le triangle opposé. Deux triangles cousus le long d’une arête peuvent entrer en contact lorsque le sommet opposé se replie au-delà de cette arête. La couture commune reste exclue. Aucun ressort ni déplacement après résolution ne vient ouvrir le pli. Une détection sommet-face peut encore manquer un croisement entre deux arêtes.

Le [modèle de Wang, O’Brien et Ramamoorthi, section 3.2](https://graphics.berkeley.edu/papers/Wang-DDE-2011-08/Wang-DDE-2011-08.pdf) décrit la flexion selon la courbure et l’orientation. Les [tableaux de paramètres](https://jamesobrien.com/papers/Wang-DDE-2011-08/material_parameters.pdf) donnent cinq coefficients par direction pour Ivory Rib Knit et White Swim Solid. OASIS conserve le premier coefficient par direction et la loi de flexion existante. Aucun rayon minimal de pli n’est déduit de ces données.

Quand les coutures dépassent la mémoire partagée d’un groupe GPU, le chargement les répartit par composantes sans sommet commun dans la même passe. Chaque contrainte conserve ses points et sa couleur.

#### Allongements de travail

Les valeurs sont des références de confection de tissus comparables. Les éprouvettes de Wang fournissent les raideurs initiales. Elles n’ont pas de mesure de rupture dans ce catalogue. Les pourcentages ci-dessous expriment un gain de longueur par rapport au repos. Les protocoles de mesure varient selon la source.

| Matière | En travers U | En longueur V | Référence retenue |
|---|---:|---:|---|
| Maille et maille des culottes | 100 % | 20 % | [Gala Fabrics, côte 2×2 coton 95 %, élasthanne 5 %](https://www.galafabrics.com/shop/fabrics/fashion/cotton-fabrics/cotton-rib-knit-2x2-white/) |
| Maille de bain | 50,80 % | 58,24 % | [Materials 15, 6512, tableau 5](https://doi.org/10.3390/ma15196512), limite élastique WE14 |

Le [tableau III du devis canadien W8486-207133](https://buyandsell.gc.ca/cds/public/2021/03/02/f2c64939fbad69a784cc14b976339e88/ABES.PROD.PW__PR.B770.F79785.ATTA1.PDF) donne 125 % d’allongement nominal du ruban. Un ruban cousu et son fourreau partagent la plus petite des deux limites. Le module sécant du ruban provient de la borne basse de [Balaji Super Spandex](https://www.narrowfabrics.co.in/faqpage.html), 240 grammes-force par centimètre de largeur à 50 % d’allongement, soit 470,72 N/m. Il agit une seule fois, quel que soit le nombre de plis. `elasticTapeCompliance` règle sa souplesse.

`dress.py` conserve le patron de référence et ajoute la longueur manquante dans chaque direction quand le trajet d’enfilage l’exige. La coque moulée reprend la forme ajustée. Le fichier XPD4 conserve le module de ruban, les deux allongements et les coordonnées du motif dans le repère des panneaux. Les bretelles utilisent leur propre longueur de tissu. La bande sous la poitrine et la ceinture ont un élastique.

Auparavant, les contacts pouvaient encore allonger les bretelles après le calcul de leur limite. Le relevé CPU de dix secondes de la version `3042bda` donnait 41,5 et 44,9 cm pour une cible de 33,1 cm. Ces chiffres précèdent la nouvelle résolution.

Clothe01 calcule les limites de travail avant l’équilibre global. La translation d’un bonnet moulé reste commune à ses sommets dans le graphe condensé.

- `TextileStrap` intègre la dérivée longitudinale sur la largeur de chaque section de la bretelle et la normalise par la longueur autorisée par le patron. Deux sections consécutives partagent une rangée de sommets. Le système linéarisé des tensions est donc tridiagonal. Le calcul direct de contraintes voisines reprend le principe de [Deul et al.](https://animation.rwth-aachen.de/publication/0557/). L’adaptation au ruban utilise une réduction cyclique parallèle et libère les sections en compression. Chaque changement d’ensemble actif résout le même instant.
- `TextileLimits` et `TextileGather` appliquent ensemble les limites des deux axes du patron. Chaque nœud reçoit la somme des tractions divisée par sa masse et la contribution des bretelles. Le solveur réévalue les contacts modifiés sur les plans déjà trouvés.

Ces calculs utilisent le stockage temporaire du solveur. Ils ne modifient ni les modules des tissus, ni les vitesses incidentes, ni la cadence. La convergence complète sous contact et le coût GPU en VR restent à vérifier.

#### Élastiques fermés de Clothe01

Le chargement retrouve les triangles marqués comme élastiques dans XPD4. Il regroupe ceux qui partagent une arête et reconnaît une bande fermée par ses deux contours et sa caractéristique d’Euler nulle. Le bit 30 du marquage en mémoire identifie ces faces. Le fichier de patron reste inchangé. La ceinture et la bande sous-poitrine ont chacune leur propre boucle. Les bordures ouvertes gardent leur loi locale.

`TextileLoops` mesure l’allongement signé de chaque triangle dans la direction circonférentielle du patron. Avec l’aire au repos du ruban simple $A_i$, le rapport de longueur $l_i$ et le module $K$ en N/m, la déformation commune est $e=\max(0,\sum_i A_i(l_i-1)/\sum_i A_i)$. À largeur constante, elle correspond à la variation relative du tour complet. La tension par unité de largeur vaut $K e$ et l’énergie vaut $K e^2\sum_i A_i/2$. Un pli de tissu supplémentaire dans la gaine ne double donc pas le caoutchouc.

Le lien entre tension et pression est illustré sur cylindre dans [la mesure de textiles compressifs de Teyeme et coll., §3.4.1](https://www.mdpi.com/1996-1944/14/16/4461). La réduction à une déformation moyenne est propre à OASIS. Sur Lara, le gradient de cette énergie tire selon les directions réelles des triangles et les contacts produisent la pression. Aucune force radiale supplémentaire, position de taille ou attache au squelette n’intervient. La première face rompue désactive la mise en commun sur ce ruban. Les faces intactes reprennent une traction locale.

Pendant Y, `Er` additionne les énergies de chaque boucle et des élastiques ouverts. Les lignes de départ, de fin de traction des fils et de fin de pas donnent `boucles` (nombre de boucles intactes, même détendues) et `tension_max_N_m` (maximum des tensions par unité de largeur). La valeur après `TextileGather` correspond à l’état utilisé par `TextileLoops`. La valeur finale décrit la déformation après contact. L’ancien `ruban_pct` reste une moyenne des allongements positifs locaux, bordures comprises.

À la fabrication, `dress.py` coupe les triangles du corps au niveau de chaque bande. Le périmètre de l’enveloppe convexe exclut les bras. Le rapport entre le ruban de référence de 35,56 cm et la taille naturelle de Lara donne la réduction commune des bandes et ceintures au repos. Les bretelles suivent l’épaule lors de l’enfilage. Les contacts et les tensions déterminent ensuite leur maintien.

La membrane utilise les déformations par triangle de [Baraff et Witkin](https://publications.ri.cmu.edu/large-steps-in-cloth-simulation) avec [XPBD](https://mmacklin.com/xpbd.pdf) sur GPU. Les groupes de calcul partagent les particules de couture. Les épaisseurs par couche sont des spécifications du patron de 0,65 mm pour la maille côtelée et de 0,55 mm pour la maille de bain.

Dans `art/social/Lara17.materials.json`, le multiplicateur global `compliance` se combine par produit avec celui de chaque matière. Une valeur supérieure à 1 assouplit la membrane. Les coques moulées gardent leur forme au repos. `breakWorkJm2` définit le travail de traction par unité de surface qui retire un triangle. La valeur nulle désactive la rupture en attendant son étalonnage. L’ancien Sport correspond au ressenti de la pellicule alimentaire. L’ordre perçu et les anciens seuils sont conservés dans `tearReference`.

### Cadence et recherche des contacts

Le moteur utilise la [fréquence active du casque](https://registry.khronos.org/OpenXR/specs/1.1/man/html/xrGetDisplayRefreshRateFB.html) ou la fréquence demandée si la lecture est indisponible. Les [prédictions OpenXR](https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrFrameState.html) restent disponibles pour le suivi et la présentation. Le corps, les cheveux et les vêtements partagent un pas par image active. À 72 Hz, chaque pas dure 1/72 s, même si deux prédictions sont presque identiques ou espacées de plusieurs périodes. Un changement de fréquence du casque adapte le pas. Si le jeu fournit durablement moins d’images, la simulation de Lara ralentit sans rattrapage.

La pose initiale, la pause, la perte de focus et une nouvelle préparation du même identifiant d’image ne font pas avancer la physique. Le champ historique de fréquence est réservé et ignoré. Le chargeur et le fichier de patrons XPD4 sont à mettre à jour ensemble. La télémétrie conserve la clé `sous_pas` avec 1 en simulation textile et 0 sans pas. À temps nul, une tenue déjà en place garde son drapé. Sans pas actif, la première pose vient du patron et les contacts prennent effet au premier pas.

Le principe repris de [Macklin et coll., Small Steps in Physics Simulation, §4.2](https://mmacklin.com/smallsteps.pdf) est la réutilisation des contacts prévus sur l’intervalle de l’image. Le papier les partage entre plusieurs sous-pas. OASIS partage les triangles candidats entre deux contrôles géométriques du même pas.

1. Le chargement associe chaque face à son premier sommet et enregistre les sommets voisins qui en délimitent la zone.
2. `TextilePlanes` parcourt l’arbre corps et gants avec la trajectoire du sommet et les positions prévues des faces associées. Les candidats de peau sont conservés dans l’espace temporaire disponible avant la passe des cheveux. Les plans de soutien proches sont conservés jusqu’à une épaisseur de tissu. `TextileContact` réutilise les plans retenus après le partage des masses. La pression reste nulle tant que le jeu est positif.
3. `TextileEnvelope` consulte ces candidats après déplacement des sommets pour traiter les arêtes et l’intérieur des faces. Une sortie de zone complète la recherche sur la partie non couverte. Si la liste remplit l’espace disponible, le parcours reprend après la dernière feuille mémorisée lorsque la face reste dans la zone prévue. Cette recherche a lieu pendant les pas actifs.
4. Les autocollisions et les cheveux interrogent le maillage provisoire issu des contacts. Ils utilisent l’arbre textile commun, distinct des candidats de peau.

### Contacts entre cheveux et tissu et entre plis

La [figure 4 de Macklin et coll., Unified Particle Physics for Real-Time Applications](https://mmacklin.com/uppfrta_preprint.pdf) illustre le rebond artificiel produit quand un déplacement de dégagement devient une vitesse. Hair02 adapte le principe de séparation entre position et vitesse au pas existant.

Les positions initiales et provisoires servent à détecter les traversées et à réveiller les guides. Pour la réponse, `fabricMotion` interpole les vitesses des trois sommets du triangle. `fabricImpact` ne transmet une impulsion que si les surfaces se rapprochent. Le frottement est borné par cette impulsion. La projection géométrique des guides précède le calcul de l’impulsion dans `HairFinish`.

`TextilePairs` conserve chaque contact retenu. Les plis et les fibres comptent ensemble les contacts de chaque sommet pour partager sa masse lors des résolutions parallèles. `TextileResolve` relit les contacts sans reparcourir l’arbre. Pour deux plis immobiles qui se chevauchent, l’impulsion vaut zéro. Le chevauchement fournit les directions à contraindre dans la résolution des tensions.

### Mémoire du contact et équilibre

Le principe de [mémoire de l’erreur tangentielle de PhysX](https://nvidia-omniverse.github.io/PhysX/physx/5.2.1/_build/physx/latest/struct_px_material_flag.html) est adapté au maillage mobile. Un sommet adhérent conserve son point d’appui en coordonnées barycentriques, dans le repère du crâne ou sur le plan fixe de la dalle. Un triangle adjacent peut reprendre le même point. La perte de charge, le changement de surface et le glissement libèrent cet appui. Le décalage intervient dans la loi de Coulomb, sans entrer dans la vitesse de la surface. Les multiplicateurs sont recalculés à chaque pas.

Au début du pas, un sommet adhérent peut conserver une charge normale même à vitesse nulle. Sur le même point matériel encore en contact, la dernière force normale exprimée en newtons donne une estimation de la traction tangentielle disponible pour la prédiction. Le solveur retire cette préprojection avant de calculer les charges réelles. Le glissement, le décollage et un nouvel enfilage effacent cette mémoire. Seule la réaction finale passe au corps.

`TextileLift` fournit la direction et la profondeur des appuis de face. Après la mise en charge des fils, `TextileSeparate` évalue les directions bloquées entre plis sur le même intervalle. Ces deux passes laissent les sommets en place. Les directions contraignent le calcul global.

### Tension et appuis dans le même pas

Le principe des plans réutilisables vient de [Chris Lewin, Frostbite, GDC 2018, sections 3 et 4](https://media.contentapi.ea.com/content/dam/eacom/frostbite/files/gdc2018-chrislewin-clothselfcollisionwithpredictivecontacts.pdf). OASIS conserve les plans de ses propres triangles balayés et les déplacements des surfaces. Le calcul de tension reprend le multiplicateur cumulé de [XPBD, équation 18](https://mmacklin.com/xpbd.pdf).

La prédiction conserve les multiplicateurs de la membrane et des bordures ouvertes. `TextileBalance` reprend les coutures puis les panneaux en ordre inverse sur les contacts existants. Le temps, la gravité, la flexion et la recherche de contacts ne sont pas répétés. La butée de courbure reste dans `fold()` et utilise l’épaisseur à la charnière.

Une fois les tractions connues, `TextileTangent` assemble la membrane et le gradient de chaque boucle. `TextileEquilibrium` traite la pièce entière. La première direction de descente reste disponible même si le résidu est inférieur au budget lié à l’épaisseur. `TextileCandidate` publie la position et transmet les impulsions à `ChestLoads` et à `ApplyLoads`. Pour un point adhérent à la peau seule, `TextileFinish` lit le déplacement effectif de son point d’appui après toutes les réactions. Il en déduit la vitesse reprise à l’image suivante et lue par Y dans `TextileCandidate.final`. Aucune reprise des fils ou des plis ne redéplace ensuite les sommets.

La priorité donnée à l’équilibre autorise des écarts locaux d’allongement et de courbure sous contrainte. Une pénétration préexistante peut subsister. Le solveur approché ne garantit pas une décroissance de l’énergie à chaque pas. Le maintien sur le corps, le repos au sol et le coût GPU de cette version restent à évaluer en VR.

Les archives actuelles suffisent. Pour modifier les coupes hors jeu, les générateurs sont `tools/social/dress.py` et `tools/social/brume.py` (NumPy et SciPy).

## Marche et contacts au sol

Les postures, cadences, angles et seuils de manette proviennent de [team/social, dff0cdce](https://github.com/Tabernacle666/PooLabVR/blob/dff0cdce29ed7dd0be9f2ac30fcbf57ba38ac9e1/src/app/LaraWalk.h). Le squelette et les commandes de la chevelure restent ceux de Lara17. La commande X de la manette Quest agit sur la posture du joueur.

La zone morte est de 17 %. Après remappage, le seuil de butée de 0,965 et le relâchement à 0,84 évitent de basculer près de la limite. Le regard culmine à 45°. La temporisation de 0,34 s sert aussi à séparer regard et pivot en diagonale, au lieu de tester l'égalité avec un angle atteint progressivement. Pour la diagonale, le seuil vertical de 0,50 sert aussi à distinguer une intention latérale franche. Le rayon minimal de 0,81 permet d'utiliser une manette à course circulaire. Le délai entre changements de posture vient de Social et vaut 0,56 s avant la prochaine temporisation.

La rotation du pied de 0,55 rad reste celle de Social. La montée de cheville vient du point le plus bas de la plante tournée. La paume utilise le même calcul sur la main. Les appuis sont mesurés sur les sommets de peau en coordonnées articulaires, puis réfléchis pour le côté opposé. Le genou prend en compte les poids cuisse et tibia. Le déplacement vers les appuis bas est continu. Chaque segment de membre conserve sa portée pendant la transition. Les appuis de marche visent la dalle du laboratoire. Le solveur capillaire lit aussi la chaussée en dehors de cette dalle.

## Saut vertical à deux pieds

[Étude sur onze volleyeuses universitaires, méthode et tableau 2](https://www.mdpi.com/2411-5142/8/3/137). La colonne retenue est celle du saut avec balancement des bras avant entraînement. Les chiffres sont des moyennes de plateforme de force. Le bassin de Lara sert d'approximation du centre de masse. Les articulations sont reconstruites par cinématique inverse. Ce modèle ne reproduit pas une capture de mouvement individuelle.

| Grandeur | Origine et emploi |
|---|---|
| Descente de 39,51 cm et saut de 33,84 cm | Profondeur et hauteur mesurées. La hauteur fixe la vitesse de départ par √(2gh) avec la même gravité de 9,81 m/s² que la chevelure. Le vol dure environ 0,525 s |
| Décollage en 992,13 ms | Freinage de 201,41 ms et propulsion de 336,59 ms. La première descente dure donc 454,13 ms |
| Vitesse au début du freinage | Impulsion nette moyenne de 96,46 N·s divisée par la masse moyenne de 72,42 kg, soit environ 1,33 m/s. Le freinage est supposé uniforme, puis des cubiques relient les positions et vitesses aux frontières |
| Appuis et tronc | Même rotation des pointes et mêmes flexions que dans la marche. La plante fournit la montée de cheville et sa dérivée. La puissance de la courbe de déroulé égalise les vitesses au décollage |
| Bras et réception | Le protocole démarre bras au-dessus de la tête. Le passage depuis les bras bas reprend la durée de propulsion, soit 336,59 ms supplémentaires avant la descente. Les épaules parcourent un demi-tour. La réception inverse la trajectoire verticale de préparation pour reprendre la vitesse de chute sans rupture. Ces transitions sont des choix d'animation |

[Étude distincte sur le mouvement de la poitrine, tableau 1](https://pmc.ncbi.nlm.nih.gov/articles/PMC4519221/). Les sauts à terre avec soutien sportif donnent une excursion verticale moyenne de 41 ± 16 mm et une vitesse de pointe de 0,32 ± 0,11 m/s. La population, le geste et le vêtement diffèrent de ceux du premier protocole. Le réglage historique de la réponse verticale du saut, à 20,8714 rad/s, reste une approximation. Le tableau ci-dessous concerne ce calibrage sur un axe.

### Mouvement de la poitrine

Le squelette fournit la pose du torse et la respiration. La passe GPU `ChestMotion` utilise deux masses mobiles en trois dimensions. Elles sont estimées à partir de la masse du modèle répartie sur la surface et pondérée par le canal 23. La distance latérale moyenne des points concernés définit la transition entre les côtés. Cette répartition ne mesure pas le volume anatomique.

La gravité agit avec ou sans tenue. Les deux centres suivent le déplacement des points animés avec inertie et amortissement critique. La pulsation du saut est réutilisée pour les trois axes, y compris en marche et en ragdoll. Le changement de tenue ne réinitialise pas cette réponse. Le tissu exerce ses efforts par les contacts existants. Dans le même pas, `ChestLoads` reçoit la part commune et `ApplyLoads` la part locale. Pour une impulsion $J$ sur une masse $M$, le déplacement supplémentaire vaut $h e^{-\omega h}J/M$ et la variation de vitesse vaut $(1-\omega h)e^{-\omega h}J/M$. Cette superposition utilise le même amortissement que le mouvement libre et ne réapplique ni le temps ni la gravité. Aucune bretelle n’est attachée au corps.

#### Partage des masses de contact

Tous les points textiles qui pressent sur le même sommet de peau ou sur le même centre mobile doivent partager sa réponse. Clothe01 adapte le [partage de masse de Tonge et coll., section 4](https://www.richardtonge.com/papers/Tonge-2012-MassSplittingForJitterFreeParallelRigidBodySimulation-preprint.pdf) aux poids barycentriques et aux masses des points textiles. Les impulsions finales sont additionnées sur les masses physiques entières.

Pour le contact $i$ et la coordonnée mobile $k$, $B_{ik}$ est le poids barycentrique local ou le poids interpolé du centre gauche ou droit. `TextilePlanes` accumule $P_k=\sum_j B_{jk} m_j$. Avec la mobilité $w_k$ de chaque coordonnée, `TextileContact` utilise $\sum_k B_{ik} w_k P_k/m_i$. Pour un seul contact on retrouve $\sum_k B_{ik}^2 w_k$. Pour plusieurs points de même masse sur un même appui, la masse disponible se répartit entre eux. Les plans proches encore sans pression participent au partage, car ils peuvent se fermer pendant le pas. Cette approximation peut sous-estimer la réaction si ces plans restent libres. Aucun gain ni résultat en VR n’est mesuré pour cette adaptation.

La réponse verticale isolée du saut reste dans le calcul hors jeu. Le champ de capture `chestOffset` a été retiré car il décrivait uniquement cette réponse. Le tableau ne mesure pas le nouveau mouvement en jeu.

| Fréquence du rejeu | Hauteur mesurée sous les pieds | Excursion du canal 23 | Vitesse de pointe |
|---|---:|---:|---:|
| 72 Hz | 33,823 cm | 41,00 mm | 0,292 m/s |
| 90 Hz | 33,837 cm | 41,12 mm | 0,294 m/s |
| 120 Hz | 33,840 cm | 41,20 mm | 0,295 m/s |

## Surface et densité

La version de départ de team/hair02 est 1f2b9117. Le lanceur utilise Lara17.bin, Lara17.face, Lara17.rig et Lara17.xpbd. La surface capillaire est une estimation sur le vrai maillage. Lara17 ne comporte pas de masque biologique des follicules.

HairScalp.h utilise les 112 sommets du dernier anneau extérieur de la coiffe sculptée, indices 3472 à 3583 du bloc 28226. Ce contour définit des hauteurs selon l'azimut. Le centre transversal est celui du modèle et l'origine en profondeur est à mi-chemin entre les deux tempes du contour. Le calcul découpe chaque triangle de peau selon les hauteurs interpolées à ses sommets. Il conserve la composante connectée au sommet de la tête. Il exclut ainsi 17 sommets internes et 1,44 cm² de faux cuir chevelu. La coiffe et les accessoires de tresse sont retirés du rendu.

Les positions suivent exactement LaraReview.h et LaraPhysics.h. Coordonnées quantifiées divisées par 16 000, échelle linéaire de 1,6002 / (1,806 − 0,0159375). Aire de chaque triangle découpé égale à la moitié de la norme du produit vectoriel, convertie en cm². Les quatre régions sont une convention de projection par composante dominante de la normale extérieure. Les deux côtés sont réunis. Une frontière anatomique différente changerait le total.

[Étude thaïlandaise, tableau 2](https://pmc.ncbi.nlm.nih.gov/articles/PMC7035527/), colonne femmes, 160 participantes. Chaque densité est une moyenne locale de tiges visibles par cm². On extrapole ces points de mesure à la région correspondante. Les variantes de comparaison ajoutent ou retirent un écart-type régional en gardant le diamètre fixe. Ce sont des essais visuels, sans interprétation de percentile individuel.

| Région | Aire en cm² | Tiges/cm² ± écart-type | Diamètre en µm | Basse | Cible | Haute |
|---|---:|---:|---:|---:|---:|---:|
| Avant | 23,681099 | 153,9 ± 13,5 | 81,2 | 3 325 | 3 645 | 3 964 |
| Sommet | 119,090852 | 162,6 ± 12,9 | 80,7 | 17 828 | 19 364 | 20 900 |
| Côtés | 225,581171 | 133,2 ± 14,2 | 80,3 | 26 844 | 30 047 | 33 251 |
| Arrière | 126,969384 | 160,1 ± 13,6 | 80,1 | 18 601 | 20 328 | 22 055 |
| Total | 495,322505 | Moyenne cible de 148,154 | Moyenne pondérée de 80,395 | 66 598 | 73 384 | 80 170 |

Deux contrôles de plausibilité donnent une idée des différences humaines. Chez [90 femmes en Égypte, tableau 1](https://pmc.ncbi.nlm.nih.gov/articles/PMC9672870/), les densités moyennes avant, temporale et arrière atteignent 189,5, 154 et 180 avec des diamètres de 62,7, 59,8 et 60,9 µm. Des cheveux plus fins peuvent donc être plus nombreux. Dans [une étude américaine, tableau 2](https://pmc.ncbi.nlm.nih.gov/articles/PMC6219221/), les trois moyennes au sommet sont 149, 178 et 226 tiges/cm² selon le groupe. La cible résulte du choix d'un profil complet mesuré sur quatre sites. Elle n'est pas un plafond ni une propriété connue de Lara.

## Paramètres et provenance

| Calcul | Valeur ou règle | Justification et limite |
|---|---|---|
| Racines | Arrondi cumulatif des surfaces par région. Séquence de Halton en bases 2 et 3 convertie en coordonnées barycentriques par racine carrée | Densité par aire réelle, échantillons stables entre essais. Les deux premières bases premières donnent les deux coordonnées de surface. Répartition de fibres individuelles sans modéliser les bouquets folliculaires. |
| Guides | 878 | Rayon limité à un demi-segment au repos, même diamètre et même côté de la raie. Les trois densités partagent ces guides. Convergence visuelle et coût à mesurer. |
| Discrétisation | 38 points, 37 segments par guide, 33 364 points simulés | Même résolution longitudinale que tools/social/hair17.py et style17.py pour la coiffure de référence. Un groupe par guide. Les passes de boîtes GPU reprennent les 64 fils de DeformMain, sans limite sur la population. |
| Longueur libre | 38,73 à 55,78 cm en mode central | Distance verticale de chaque ancrage à la pointe de la tresse fournie. Cette approximation de longueur ne tient pas compte de son enroulement. Les variantes ajoutent ou retranchent la proportion de longueur comprise entre nuque et pointe, rapportée à la hauteur front-pointe. |
| Pose initiale | Raie centrale, peigne vers le côté et l'arrière, puis chute derrière les épaules | Proposition artistique. Le rayon de courbure initial vient de la demi-largeur du cuir chevelu. Les repères sont issus de la peau animée. La courbe initiale ne sert jamais de collision ou de rappel élastique. |
| Gravité, masse volumique et module | 9,81 m/s², 1 300 kg/m³ et 4 GPa | Même gravité que LaraPhysics.h. Ordres de grandeur du [modèle de Goldstein et coll.](https://arxiv.org/abs/1204.0371) pour des fibres humaines. La section circulaire est une approximation. |
| [XPBD](https://mmacklin.com/xpbd.pdf) | Un pas par image active à la fréquence de la session. Le maximum reste de 19 balayages. Chaque guide arrête les balayages lorsque tous ses points se déplacent d’au plus un rayon de fibre au cours du balayage. | Bloc tridiagonal de longueur par réduction cyclique parallèle et trois couleurs de flexion. Compliance déduite de EA et EI. |
| Inertie | Le follicule suit le crâne. Le premier segment retient aussi la direction donnée par la brosse. | Intégration dans le monde, contacts inclus dans les balayages. La réparation d’un chevauchement ne crée pas de vitesse de rebond. |
| Frottement | 0,14 et 0,23 selon le sens du glissement | [Bhushan, figure 5.1a](https://ndl.ethernet.edu.et/bitstream/123456789/54670/1/2.pdf#page=102), cheveux vierges contre film de polyuréthane. Substitut expérimental pour les surfaces du banc. À chaque balayage, la correction tangentielle cumulée est bornée par le coefficient multiplié par la réaction normale cumulée. Le déplacement se mesure par rapport à la surface mobile. Les deux multiplicateurs repartent de zéro à chaque image. Le point matériel d’adhérence persiste sous charge. Voir le [traitement des contacts XPBD](https://matthias-research.github.io/pages/publications/PBDBodies.pdf#page=7). |
| Vent | Air standard 1,225 kg/m³. Traînée quadratique par largeur projetée avec coefficient unitaire | Le calcul utilise la vitesse relative perpendiculaire au segment. Pour N fibres, le diamètre du cylindre de même section vaut d √N et la masse est multipliée par N. Cette approximation du faisceau compact ignore sa porosité et la traînée axiale. Le banc impose un flux vers +Z équivalent à la vitesse de chute sur la hauteur front-pointe, environ 3,15 m/s. Le déplacement réel contribue via la vitesse relative. Ce mode ne pilote aucune moto. |
| Mouillage | Masse supplémentaire de 30 %, rapprochement progressif des fibres vers leur guide de la racine à la pointe | [Mesures de sorption rapportées à Manchester](https://pure.manchester.ac.uk/ws/portalfiles/portal/75066660/FULL_TEXT.PDF#page=30). La valeur représente une hypothèse de fibre mouillée. Le regroupement linéaire est une approximation visuelle. Le banc commute deux états sans simulation de gouttes ni séchage. |
| Rendu mat | Quatre bruns de style17.py, exposant 2,2 de LaraReview.h, lampe de SocialLab.h | Rubans stéréo avec couverture sous le pixel et écriture de la profondeur des échantillons couverts. Lumière diffuse simplifiée. Ni passe d'ombre capillaire ni reflet spéculaire dédié. La couleur de la lampe reste celle du décor initial. |

## Vérifications et limites

La tête possède une enveloppe commune calculée une fois au chargement. Elle contient les sommets de peau dont le premier canal est celui de la tête (3) et les deux maillages oculaires. Les quatre repères existants du cuir chevelu donnent son orientation. Les six faces de la carte échantillonnent chacune un quart des 112 intervalles du tour de crâne. Avec les deux extrémités, cela donne 29 × 29 échantillons par face, soit 5 046 plans. Chaque plan laisse tous les sommets du côté intérieur. Les combinaisons bilinéaires préservent cette propriété. Cette enveloppe convexe peut combler un creux près des oreilles et du nez. Les expressions qui déforment la peau ne modifient pas l’enveloppe de référence.

Pour un segment proche de la tête, les deux extrémités libres partagent le même plan de protection. Les fibres décalées utilisent les plans de leur guide jusque dans le dessin. L’implantation reste sur le véritable triangle de peau. Le premier segment quitte le plan local du follicule. Le reste du corps garde les triangles animés, les plis du vêtement et le sol. Une dernière vérification de la hauteur de la dalle protège aussi les pointes après les corrections de longueur et de contact.

La gâchette active la brosse. Le mouvement du gant par rapport à la racine oriente le départ dans le repère local de la peau. Au-delà du rayon de la fibre, le mouvement tangentiel est pris en compte. Le premier segment brossé conserve cette direction jusqu’au geste suivant ou à la remise à zéro volontaire. La main immobile et le souffle de Lara ne réécrivent pas ce choix. Le contact garde le même côté du gant à la tangence. Si ce côté devient inaccessible même à pleine extension du guide, le contact cède. La longueur change par rééchantillonnage de la courbe et prolongement éventuel de la dernière tangente. La forme initiale se recharge au démarrage et sur commande de réinitialisation.

Pour la rotation, le déplacement du point de contact se calcule à partir des quatre repères du crâne entre les deux poses. La prédiction reste inertielle dans le monde. Chaque segment conserve son plan de protection pendant la résolution des longueurs et la finition. Une projection hors de la zone couverte peut demander un nouveau plan.

`HairFinish` clôt le pas après `HairProject`, avant que la membrane ne consomme les impulsions. Il établit les vitesses, les réactions et la mémoire des contacts. Un guide ne peut réutiliser son état que si les déplacements et vitesses des points libres sont nuls, sans échange actif avec le corps, la main ou le tissu. La recherche de contacts reste active. `HairCull` lit les positions finales et produit la liste de dessin sans modifier la simulation. Le journal GPU calcule l’erreur finale de longueur et le mouvement des pointes après la finition.

Les relevés antérieurs à cette modification décrivent la régression. La tenue sur le corps, le retour au repos, la rotation et le coût GPU de cette version restent à vérifier en VR.

Les triangles d’une main entrent dans la hiérarchie seulement lorsque la gâchette correspondante est pressée et le suivi valide. Pour une pression p strictement positive, la masse inverse effective ajoutée au dénominateur vaut w (1 − p) / p, avec w la masse inverse du point. La réaction normale d’un contact isolé vaut donc p fois la réaction à pleine pression. Cette compliance évite de réappliquer un gain à chaque balayage. L’ouverture de la mâchoire et le déplacement de la pince faciale suivent la même commande.

Le GPU regroupe les mises à jour des boîtes par sous-arbres de 128 enfants et met les collisions des guides dans une passe indépendante. La sélection de dessin borne la largeur maximale de chaque ruban à partir des positions simulées, des décalages des racines et des matrices de toutes les vues. Le dessin indirect conserve l’identifiant, le rang de couverture et la teinte d’origine. La densité simulée reste inchangée. Le compteur `drawn` mesure les instances retenues, y compris celles qui seront occultées.

Le calcul ne garantit pas une longueur exacte en fin de pas. Le journal donne son erreur maximale.

Recalcul hors jeu depuis la racine du dépôt avec un compilateur C++20.

```sh
g++ -std=c++20 -O2 tools/social/measure_hair02.cpp -o measure_hair02
./measure_hair02 art/social roots.csv
```

La dernière colonne de poids est implicite dans le CSV. Le poids du premier sommet vaut 1 − u − w. Chaque masque de fibre identifie les versions où elle est visible. Les tests vérifient les coordonnées, les comptes et l'inclusion des trois populations. Le CSV est facultatif et le jeu n'en dépend pas.

Le test `tools/social/test_hair02_walk.cpp` rejoue 1 183 images à 72 Hz. Il utilise les en-têtes XInput et Bullet du projet. Le lancer depuis la racine, avec `art/social` comme premier argument facultatif. Il vérifie les chaînes articulaires, le regard, les appuis des pointes et des paumes, les pivots et les déplacements jusqu'au retour debout. Il contrôle aussi les pressions de la manette, le déclenchement depuis la position couchée, le calibrage et les trois fréquences du saut.

## Archives des essais antérieurs à la refonte GPU

Les mesures qui suivent ne caractérisent pas les nouvelles tenues.

### Essai au sol et retrait de la main

Reproduction CPU isolée du calcul de `HairSolve` à 72 Hz, avec une dalle plane et un seul guide sec de 51,8 cm, diamètre 81,2 µm. Les 18 premiers segments descendent vers le sol et les 19 suivants reposent à plat. Après trois secondes de stabilisation, la racine descend et remonte de 10 cm suivant une sinusoïde, une fois par seconde pendant quatre secondes. La mesure couvre aussi les deux secondes suivantes. Le témoin sans frottement met les deux coefficients à zéro dans la reproduction uniquement.

| Débattement horizontal de la pointe | 695fcb1c | Avec correction |
|---|---:|---:|
| Coefficients habituels | 112,91 mm | 37,53 mm |
| Frottement nul | 112,96 mm | 88,65 mm |

Dans un essai indépendant, un triangle vertical déplace la mèche latéralement puis disparaît après une demi-seconde. Au bout de 5,5 secondes supplémentaires, le plus grand décalage latéral parmi les points du guide atteint 56,35 mm sur la dalle et 0,16 mm quand la mèche pend librement. L’ancienne version perdait le contact du triangle sur la dalle. Le test réduit ne reproduit ni les triangles du gant complet, ni le crâne, ni le rendu. Les mesures de marche et de stabilité ci-dessous précèdent cette correction.

En VR, abaisser la tête plusieurs fois au-dessus de la dalle, puis déplacer une mèche avec le gant et le retirer. Comparer la forme du pli, le déplacement des pointes par rapport au sol et la reprise de la tension quand la tête remonte. Refaire le geste sur une mèche suspendue. Les compteurs de contact mesurent les réactions du solveur avant le contrôle final des longueurs. Un même point peut produire deux contacts.

### Stabilité et visibilité des versions précédentes

À l'arrêt, conserver la norme du mouvement incident permettait à la gravité de relancer une oscillation latérale à chaque correction. La vitesse transmise dépend maintenant de la projection du mouvement incident sur le déplacement permis. Une racine ou un contact en mouvement peut toujours entraîner le guide. Aucun seuil de sommeil, amortissement supplémentaire ou rappel à une coiffure imposée.

Dans une reproduction CPU à tête fixe, sur 936 images à 72 Hz et les 3 196 guides, le déplacement absolu des pointes a été moyenné sur la dernière seconde. Le tableau sépare la moyenne et le plus grand déplacement individuel observé dans la même fenêtre. Les poses secondaires du visage, la respiration et les gants du joueur sont absents.

| Essai | Moyenne par image | Maximum individuel |
|---|---:|---:|
| À sec, version 93a465cb | 6,641 mm | 12,89 mm |
| À sec, projection de la vitesse | 0,166 mm | 7,38 mm |
| Dernière seconde après la rafale | 0,339 mm | 23,58 mm |

Le vent actif des images 432 à 503 produit une moyenne de 12,57 mm par image. Après la rafale, quelques guides restent plus mobiles que la moyenne. Sur un saut séparé à 72 Hz, un guide sur seize, soit 200 guides, donne une chute verticale moyenne racine-pointe de 46,62 cm avant le saut, un minimum de 41,50 cm pendant le mouvement et une moyenne de 45,59 cm sur la dernière seconde du rejeu.

La passe de présentation peut substituer le ciel à une couleur dont la profondeur vaut zéro. Auparavant le dessin des cheveux laissait la profondeur de l'arrière-plan. Les fibres passent désormais après les opaques et avant les vitres. Un échantillon couvert écrit sa propre profondeur, un échantillon écarté conserve la scène. L'élargissement des rubans sous le pixel agit uniquement sur les coordonnées de l'image. Le masque des surfaces animées permet d'omettre une partie secondaire absente sans couper les cheveux. La peau portant les racines reste indispensable.

La couverture utilise un rang fixe par fibre partagé entre les yeux. Le multiplicateur 0x9e3779b9 est la partie entière de (φ − 1) × 2³². La permutation par le nombre d'or disperse les identifiants voisins. Le rang utilise le milieu des intervalles des 24 bits de poids fort, précision du flottant simple. Le seuil est la largeur projetée en pixels, sans opacité choisie à la main. Pour toute largeur uniforme, `measure_hair02` mesure l'écart maximal à la fraction théorique sur l'ensemble des identifiants. Il vaut 0,1044 point de pourcentage au plus en basse densité, 0,0898 au centre et 0,0035 en haute densité. Cette vérification ne mesure ni les superpositions, ni le grain, ni la stabilité visuelle locale quand le joueur bouge.

Pour contrôler la profondeur dans les deux yeux, placer une même mèche devant la peau, le ciel, le bord du toit et la vitre en déplaçant la tête. Vérifier que le bord opaque masque la mèche, que le ciel la laisse visible et que les vitres se superposent dans le bon ordre. Cette correction porte sur l'occultation. Les murs et le toit ne sont pas des surfaces physiques du solveur capillaire.

### Comparaison de la marche hors casque

Sur les 1 183 images de marche, deux reproductions CPU du calcul des guides ont utilisé les 3 196 guides, les triangles de peau de Lara17 et le réglage central à sec. Elles approchent les canaux secondaires du visage et des articulations par leurs os parents. Les mains du joueur sont absentes. Le test de marche seul ne reproduit pas le calcul GPU.

| Mesure sur les 1 183 images | Calcul de 980ff511 | Après correction |
|---|---:|---:|
| Plus grande longueur cumulée d'un guide | 133,40 cm | 55,76 cm |
| Plus grand écart absolu sur un segment | 158,64 mm | < 0,001 mm |
| Nombre maximal de boîtes visitées en une image | 82 151 856 | 29 781 204 |
| Nombre moyen de boîtes visitées par image | 12 899 985 | 12 740 208 |

Ces nombres comptent des opérations et des distances. Le coût GPU, le passage de la main derrière l'oreille et le rendu stéréo demandent un essai dans le casque. Les valeurs de `max_err_before_mm` et `max_err_after_mm` du journal comparent les deux étapes de la nouvelle version dans une même image.

Le nouveau champ `max_tip_step_mm` donne le maximum de déplacement des pointes en coordonnées monde entre deux images, y compris le déplacement de Lara. Comparer les séquences avec la tête immobile. Les captures incluent la page, le profil de souffle, le temps du saut et le déplacement secondaire.

## Vérifications hors casque du repos et du brossage

Rejeu des noyaux HLSL avec DXC vers SPIR-V et Vulkan logiciel. Le mannequin de référence est fixe, sans respiration ni animation faciale. Les essais ont un pas de 1/72 s. Les chronométrages logiciels ne prédisent pas le coût sur la carte graphique du joueur.

* Sans mains ni vent, sur 75 images, le contrôle des segments des 73 384 fibres reconstituées avec le décalage de dessin trouve 696 fibres entrant au moins une fois dans l’enveloppe convexe d’un œil avec e2873b84 et aucune après correction. Ce contrôle géométrique exclut les effets de largeur à l’écran. Sur les 14 derniers intervalles, le déplacement moyen des pointes des guides passe de 1,139 à 0,491 mm par image et le maximum de 20,726 à 2,570 mm. Seuls 4 guides sur 878 avaient atteint le repos complet à la fin de ce court essai.
* Un triangle de contact défilant vers l’arrière a orienté 269 guides. Pendant les 15 images suivant son retrait, aucun de ces guides n’a perdu sa direction mémorisée. Le déplacement maximal mesuré du premier point libre de la courbe initiale, désormais orienté par le brossage, est inférieur à 0,001 mm. La main Quest réelle reste à vérifier.
* Avec une dalle surélevée à 1,27 m et un triangle de gant maintenu immobile à partir de l’image 9, le déplacement moyen par pas entre les images 34 et 48 passe de 1,319 à 0,036 mm près du gant et de 0,746 à 0,566 mm au sol. On mesure les points présents aux deux instants dans l’emprise du triangle à portée de leur faisceau ou posés sur la dalle. Le mouvement au sol comprend le glissement pendant la chute des longueurs.

## Mesures avec la refonte

Le journal `.oasis-local/social-gpu-*.log` sépare surfaces, textile, contacts des guides, résolution, projection, finition et dessin. `repaired` compte les points classés à l’intérieur et reprojetés.
