# Lara17 • Clothe01 • Brume et Atelier 94

## Essai sur Quest 3S

Au départ, Lara porte Brume realHD. La branche ne charge pas les cheveux et ne lance aucune vidéo automatique. **A seul déclenche le saut**. Si Lara est au sol, elle se relève avant de sauter. Une pression maintenue ne relance pas le saut. **Start** lance la marche depuis une pose fixe, puis alterne entre Marche et Freeze. Freeze garde la posture affichée et permet de la manipuler avec les poignées. La pause de Lara garde le casque et les commandes actifs.

**Back seul** change de page au relâchement. La croix du haut montre l'axe horizontal et celle du bas l'axe vertical. La page initiale est Haut et bas. Comme dans Hair02, quand le panneau est masqué, le premier appui sur la croix le réveille. Relâcher la croix avant de modifier une valeur.

| Page | Gauche et droite | Bas et haut |
|---|---|---|
| Haut et bas | Brume HD → Bustier → Brume V → Élan → Aube → Sillage → Rivage → Iris | Brume → Élan → Aube → Sillage → Rivage → Iris |
| Visage | Automatique ou l'une des 13 formes de bouche | Automatique ou l'une des quatre expressions des sourcils |
| Météo | Vent coupé ou actif | Pluie coupée ou active |
| Posture | Neuf poses de référence. La sélection quitte Marche ou Freeze | Limites articulaires désactivées ou activées |
| Souffle | — | Silence et dix profils audio. **Profil 2 au départ** |

Les axes cycliques reviennent au début après la dernière valeur. Sur un réglage binaire, gauche ou bas coupe, droite ou haut active. Les raccourcis Back avec gauche ou droite commutent le vent ou la pluie. **L3 seul** remet Lara debout et lui renfile les deux pièces de la tenue courante, même si elles sont tombées. La demande attend que le haut et le bas soient présents dans la scène. Le nom de la tenue apparaît et la page sélectionnée est conservée. Les réglages de météo survivent au retour initial.

| Commande | Action |
|---|---|
| Stick gauche | Déplacer Lara dans chacune des quatre postures |
| Stick droit latéral | Regarder sans pivoter. Maintenir la butée pour tourner après le regard |
| Stick droit vers le haut | Debout, monter sur les pointes. Dévier légèrement pour regarder, maintenir la diagonale haute pour pivoter sur les pointes |
| Stick droit vers le bas | S'accroupir, passer à quatre pattes et ramper. Relâcher au niveau voulu. Haut inverse la progression |
| L3 | Réinitialiser Lara et lui renfiler sa tenue en un seul appui, depuis toute page |
| R3 | Commuter le vol du joueur |
| Manettes Quest | X change la posture du joueur, Y capture. La gâchette règle la pression du gant sur le tissu. Le frottement ne peut entraîner le tissu que pendant le contact. La poignée saisit et relâche Lara indépendamment |
| Gamepad de Lara | Y démarre la télémétrie. Un deuxième appui la termine et ouvre le TXT. B, X, L1, R1, L2 et R2 restent libres. Les gâchettes sont disponibles pour des actions analogiques |

La durée de l'avis vient du paramètre Windows d'accessibilité des notifications. Si la lecture échoue, le repli utilise la durée système du double-clic. Le vrai menu de pause reste prioritaire. Le panneau réutilise son plan stéréo à 1,4 m, sa grille de 720 × 480, ses marges, sa palette et ses lignes de 42 unités. Les deux colonnes prévoient neuf caractères pour le mot le plus long et un espace. Les croix occupent trois cases sur trois avec une marge. Le choix de page et les valeurs passent ensemble au rendu.

Les dix jeux de filtres audio sont repris de [LaraBreath.h dans Social](https://github.com/Tabernacle666/PooLabVR/blob/dff0cdce29ed7dd0be9f2ac30fcbf57ba38ac9e1/src/app/LaraBreath.h). Le cycle respiratoire visuel est conservé. Le délai de 95 ms entre les poses intermédiaires et les plages du visage viennent du contrôleur précédent.

## Télémétrie sur Y du gamepad

La télémétrie est désactivée au démarrage. Y la lance en mémoire. Y la ferme après réception des images déjà en cours et ouvre le TXT. Le coût de lecture et la mémoire occupée par les résumés s’appliquent tant que la capture est active.

Pour distinguer une chute d’un glissement ou d’une correction géométrique, lire ensemble les champs suivants.

| Champs | Interprétation |
|---|---|
| `simulation_ms`, `enfilage` | Temps physique cumulé depuis le premier échantillon et changements d’état. Les déplacements ne sont pas comparés à l’ancienne géométrie lors d’une réinitialisation. |
| `y_min`, `y_max`, `sous_sol_mm` | Hauteurs extrêmes des sommets de chaque pièce et profondeur maximale de leur centre sous le sol. |
| `peau`, `glisse`, `normale_N` | Sommets en charge contre la peau, nombre qui glissent et somme des intensités des réactions normales estimées à partir des multiplicateurs physiques. Cette somme inclut les réactions horizontales des contacts ponctuels. |
| `ruban_pct` | Allongement positif moyen des triangles du ruban selon le fil circonférentiel du patron. Ce champ apparaît uniquement si la pièce a un ruban. |
| `ecart_mm`, `id_ecart` | Plus grand écart entre déplacement observé et vitesse finale multipliée par le pas. Inclut les corrections géométriques et les variations de vitesse en cours de pas. |
| `main_tissu`, `plis` | Nombre de contacts avec impulsion du gant ou d’un autre pli. |
| `contacts_ms` | Temps de l’enveloppe, des plis et de la mise à jour de l’arbre textile, hors contacts ponctuels des sous-pas, inclus dans `tissu`. |

Les indices et les hauteurs décrivent la grille mécanique. La capture en mémoire suit le casque, les deux gants et l'origine de Lara en mètres. À chaque image, le TXT donne un repère fixe par groupe et les positions avant et après du point qui s’est le plus déplacé. Le nombre de points mobiles, la moyenne quadratique des déplacements (RMS) et le maximum en millimètres couvrent tous les sommets de la peau et les deux pièces.

Les chronos GPU reprennent les passes existantes. `intervalle` mesure l’écart en millisecondes entre deux prédictions d’affichage XR. `casque_Hz` donne la cadence de session et `pas_ms` la durée réellement envoyée aux shaders de physique. Les coûts de la copie GPU et de la lecture CPU de la télémétrie sont rapportés séparément. La lecture utilise les images déjà terminées. À la fermeture de la capture, le fichier `lara-telemetrie-*.txt` est écrit en arrière-plan dans `.oasis-local` à côté du journal GPU (répertoire temporaire Windows en lancement direct sans journal). La commande Y du Quest reste une capture d'écran.

### Trouver la passe dans une capture Y

Le premier tableau du TXT regroupe les pas actifs de chaque tenue par pièce, hors enfilage. `hausses` compte les augmentations d’énergie de la passe, `dont_pas_en_hausse` celles où la pièce finit aussi le pas avec plus d’énergie. `pic` et `image` renvoient à l’événement à examiner. Les valeurs sont signées, en joules, sans seuil. La précision est celle des états et des réductions GPU en virgule flottante.

Le bilan compare le début et la fin du pas. Les travaux `W_peau` et `W_gant` couvrent les contacts ponctuels. Le sol immobile fournit un travail nul. Le résidu inclut la dissipation et les échanges entre plis.

| Ligne | État observé |
|---|---|
| `Dress`, `Dress.gravite` | État initial et prédiction libre pour toute la pièce |
| `Textile.tuiles`, `Textile.coutures` | Membrane et flexion, puis éléments traversant une frontière de tuile |
| `TextileContact`, `TextileLift` | Appuis ponctuels, puis contacts complémentaires à l’intérieur des faces |
| `HairFaces.tissu` | Mise à jour des ruptures |
| `TextileFinish` | Vitesse après les impulsions entre plis et état mécanique transmis au rendu |

Chaque ligne décompose la variation en énergie cinétique, gravité et énergie élastique. La gravité est relative au début du pas. Le calcul élastique utilise le tenseur de la pièce, le cisaillement, le ruban en extension et l’angle signé des charnières. Il exclut les contraintes de compliance nulle et les éléments rompus. Les travaux de contact sont des estimations cumulées au stade indiqué, à ne pas additionner entre stades. Les pics indiquent l’indice global du sommet.

Les variantes de capture lisent les mêmes valeurs intermédiaires dans la résolution. Les autres sondes observent les tampons sans écrire dans la simulation. Les résumés sont réduits sur le GPU et lus une fois l’image terminée. Pendant Y les temps des passes comprennent l’instrumentation et `copie_GPU` inclut la réduction finale. En dehors de Y, le moteur utilise les shaders ordinaires et n’émet aucune commande de sonde. Les ressources sont libérées à la retraite des dernières images enregistrées.

## Atelier 94

Gauche et droite changent le haut. Haut et bas changent le bas. Les deux sélections sont indépendantes. Le mécanisme d’enfilage existant replace les deux pièces au changement de combinaison. Depuis Brume, trois pressions à droite puis une vers le haut sélectionnent Élan quand le panneau est visible. Droite et haut font ensuite défiler les autres paires dans l’ordre de la planche.

![Face et dos des dix pièces en pose de départ](Atelier94.jpg)

La projection utilise les positions initiales et les coordonnées de tricot des archives HD, sans gravité, simulation ni rendu du casque. Les chiffres décrivent les archives livrées.

| Paire | Haut | Bas | Sommets simulés | Triangles dessinés |
|---|---|---|---:|---:|
| Brume realHD | Tour de cou cousu | Référence | 1 419 | 52 880 |
| Élan | Maille côtelée jade, dos nageur | Taille basse sport | 1 429 | 53 424 |
| Aube | Encolure cœur et jacquard ivoire | Résille latérale et gousset doublé | 1 487 | 55 536 |
| Sillage | Une épaule et côtes obliques | Ceinture en V | 1 495 | 55 392 |
| Rivage | Maille de bain, tour de nuque continu | Coupe échancrée | 872 | 32 736 |
| Iris | Bandeau long sans bretelles | Taille naturelle, côtés côtelés | 1 723 | 63 312 |

### Mensurations du maillage Lara17

Les valeurs viennent des sections de la pose de référence à l’échelle du jeu. Le ruban suit le périmètre de l’enveloppe convexe de chaque section sans les bras. Les hauteurs sont dans le repère du fichier. Le gousset est repéré à l’intersection des jambes avec le plan médian.

| Repère | Hauteur (cm) | Tour (cm) |
|---|---:|---:|
| Maximum de poitrine | 120,11 | 85,41 |
| Pointes | 119,92 | 85,38 |
| Ligne sous-poitrine de Brume | 112,30 | 50,74 |
| Taille naturelle | 105,20 | 37,78 |
| Saillie arrière du bassin | 89,67 | 66,66 |
| Maximum du bassin au-dessus de l’entrejambe | 82,09 | 70,17 |

La stature vaut 160,02 cm. La distance verticale taille–entrejambe vaut 24,11 cm. L’enveloppe du cou au niveau du col mesure 27,41 cm. La ligne sous-poitrine reprend le repère de coupe de Brume, à 7,62 cm sous les pointes. Le patron conserve les proportions de cette silhouette stylisée.

### Fabrication

Depuis la racine, `python tools/social/atelier.py` avec NumPy et SciPy régénère uniquement les cinq paires. Les cotes de style dans `Style` et les courbes d’encolure sont exprimées sur le quadrillage de confection d’un demi-pouce de Brume. Les coupes sont originales. L’atelier développe localement les panneaux sur le bloc morphologique, forme les bonnets, oriente le fil et coud les bords par sommets communs. Il produit des archives de jeu, sans patron industriel imprimable.

Le ruban reprend la réduction de la [finition Kiki](https://sinclairpatterns.com/products/kiki-underwear-briefs-knickers-undies-pdf-sewing-pattern) comme choix de coupe. Chaque ceinture part du tour mesuré à sa propre hauteur et réserve la longueur nécessaire pour passer le bassin dans la plage d’allongement déclarée. La pose d’enfilage est calculée séparément des dimensions au repos. La coupe dégage les bras en mesurant les intersections latérales entre cage thoracique et bras. Le placement tient compte du demi-calibre de la matière. Le contrôle statique porte sur les centres des sommets mécaniques, sans garantie de dégagement sur toute la surface ou en mouvement.

La maille de bain reprend le matériau `swim` de 0,55 mm par couche. Les autres modèles emploient `rib` de 0,65 mm. Les bordures et le fond sont doubles, les bonnets moulés triples. Les côtes, le jacquard et les ouvertures de la résille relèvent de l’atlas visuel. XPD4 conserve un tenseur de membrane par pièce. Ces propriétés de référence ne constituent pas un étalonnage de produits du commerce.

Le jeu partage 18 maillages de rendu et prépare les 80 associations au chargement. Une seule est simulée et dessinée par image. Les identifiants de capture Y conservent les noms historiques des trois tenues Brume, puis utilisent le nom du haut suivi du bas. Les associations vont de 32 736 à 127 824 triangles affichés. Les grilles ont été dimensionnées pour conserver les nombres de sous-pas de Brume avec les matières livrées. Le calcul existant donne 9 à 72 Hz, 8 à 80 Hz, 7 à 90 Hz et 6 à 120 Hz. Ces résultats ne mesurent pas le débit GPU.

### Intello et Artiste

![Intello et Artiste sur la forme Lara17](Ville94.jpg)

Le mannequin gris reprend le maillage de référence à la pose zéro. Les deux vues de chaque tenue utilisent les archives HD et leurs coordonnées de matière. Éclairage indicatif, échelle agrandie pour Artiste. La projection montre le placement initial avant toute respiration ou action du solveur.

| Depuis Brume, panneau visible | Haut | Bas | Sommets simulés | Triangles dessinés |
|---|---|---|---:|---:|
| Gauche et bas une fois | Artiste, jersey anthracite à encolure plongeante et motif original | Short en denim délavé, trois déchirures et franges | 1 083 | 110 472 |
| Gauche et bas deux fois | Intello, torsades crème, col roulé, manches ajustées puis évasées sur la main | Pantalon brun en velours côtelé taille basse, jambe évasée | 1 839 | 115 776 |

Chaque sélection remplace sa pièce. Seuls le haut et le bas choisis sont présents. Si le panneau est masqué, la première pression le réveille. L3 réenfile la tenue courante.

Depuis la racine, `python tools/social/streetwear.py` produit les deux paires indépendamment de Brume. Le patron se ferme aux épaules et à la fourche. Le devant et le dos ont des largeurs distinctes. Les manches et les jambes suivent les sections réelles des membres. Le bord de la manche crème se termine 30 mm sous la section la plus étroite du poignet. Il épouse le départ de la main et s’élargit autour du pouce.

Le maillage facial de Lara17 contient aussi la partie avant des épaules. Les 634 sommets communs avec le corps ont les mêmes poids de squelette. Les deux groupes participent aux contacts. Le patron suit leurs sections réunies. Le devant et le dos se rejoignent en passant sur le sommet de l’épaule. La surface détaillée est construite sur les triangles mécaniques, en conservant le relief extérieur avant le contrôle du dégagement sur la peau. La préparation est entièrement hors jeu.

Les bas reprennent la coupe de `3c13a0a` sous la ceinture. La position d’enfilage monte de 30 mm partout, y compris à la fourche et aux ourlets. Seule la ceinture de 33 mm est retaillée sur les sections plus étroites de Lara. Le tour supérieur du maillage détaillé à l’enfilage passe de 65,5 à 58,7 cm pour le pantalon et de 59,3 à 52,3 cm pour le short. Le ruban est coupé à la longueur portée divisée par la racine de 1,15. Cela partage les 15 % de capacité d’allongement en deux rapports égaux, soit 7,24 % d’allongement initial et autant de marge relative. La remontée conserve les coordonnées horizontales des sommets mécaniques sous les ceintures. Dans la pose initiale, cette translation produit des intersections avec le mannequin à la fourche et au siège des deux bas et aux genoux du pantalon. Le gris sur la planche montre ces zones avant le premier contact. Le dégagement et le maintien après mouvement restent à évaluer en VR.

| Étoffe | Épaisseur choisie | Référence mécanique |
|---|---:|---|
| Maille crème | 2,2 mm, col et ourlets 4,4 mm | Maille côtelée du projet |
| Jersey anthracite | 0,65 mm | Même référence de maille |
| Velours brun | 1,6 mm, ceinture et revers 3,2 mm | Approximation par le fond denim extensible |
| Denim délavé | 1 mm, ceinture 2 mm | [Wang et coll., 11oz Black Denim, page 2](https://jamesobrien.com/papers/Wang-DDE-2011-08/material_parameters.pdf), masse surfacique de 324 g/m², tenseur initial et flexion b0 |

Le velours reprend le dessin à [huit côtes par pouce et l’extension transversale de 15 %](https://formerlatterfabrics.ca/products/8-wale-stretch-corduroy-jungle). Les deux bas utilisent cette même limite de coupe transversale et une chaîne sans allongement prévu. Les épaisseurs et ces limites sont des choix de confection. Il manque des essais sur les coupons réels pour certifier les valeurs et la tenue en mouvement.

Le rendu forme deux faces et ferme les chants arrondis. Les surpiqûres en relief, les poches plaquées au dos, les ouvertures devant, la poche de montre, les cinq passants, les rivets, le bouton et la braguette suivent le panneau porteur. La glissière est décorative. Les franges et les fils des accrocs suivent le bord de coupe. Les ouvertures sont découpées dans le maillage visible, la grille mécanique reste continue. Les torsades, les côtes, le sergé et le motif imprimé viennent des cartes de couleur, de normales et de rugosité partagées entre les deux ensembles.

Repères photographiques de coupe et de finition utilisés pour le dessin original des pièces

* [Chandail torsadé et manches amples](https://shop-list.com/women/orientaltraffic/ac2503/)
* [Velours brun taille basse, ouverture de jambe](https://www.pacsun.com/pacsun/jade-low-rise-bootcut-jeans-stretch-corduroy-brown-0860454210394.html)
* [T-shirt de concert rééchancré](https://www.missingaudreyvintage.com/listing/559412842/led-zeppelin-hand-distressed-one-of-a)
* [Denim éclairci, trame apparente et bord franc](https://charmingcharlie.com/products/distressed-raw-hem-denim-shorts-15)

## Brume realHD

Les trois hauts historiques partagent le même bas de référence. Ils peuvent également se porter avec les sept autres bas.

* **Brume realHD** conserve le patron de référence, les bretelles sur les épaules et le tour de cou.
* **Brume Bustier** conserve les coques et la résille. La bande doublée s’élargit en courbe sous chaque bonnet. Un second élastique ferme le bord supérieur sur tout le tour, du pont au dos. La coupe ajoute 3 cm de couverture devant pour la descente observée en VR. Ce supplément diminue sur les flancs jusqu’au milieu du dos.
* **Brume V** reprend le bustier. Deux bretelles partent de coutures voisines au centre du tour de cou renforcé et rejoignent directement les bonnets. Le col suit la pente de la nuque au creux de la gorge. Chaque bretelle est coupée à la longueur de ce trajet, sans reprise ni retour sur l’épaule ou au dos.

La bande haute reprend la même réduction totale que la bande basse, répartie sur tout le périmètre supérieur. Le haut et le bas restent deux pièces indépendantes. Le chargeur vérifie les références de la pose, les masses, les lignes de matière, les couleurs de calcul et la topologie des coutures. Il conserve l’ordre des faces utilisé par le motif et les tranches. Une évolution du solveur doit conserver ce contrat et le chargement de l’archive publiée.

Le générateur écrit deux archives communes. Les chiffres ci-dessous décrivent la première tenue, Brume realHD.

* « Lara17.brume.xpbd » contient pour cette tenue les 11 607 sommets et les 22 152 triangles de la surface médiane, les coordonnées du motif et 1 072 arêtes libres. Les deux faces et les tranches arrondies totalisent 52 880 triangles affichés.
* « Lara17.brume.drape » associe chaque sommet visuel à un triangle par ses coordonnées dans le patron, puis contient la grille XPD4 mécanique. Le pas de construction vaut la largeur de la bretelle, soit un demi-pouce. Les deux pièces comptent ensemble 1 419 sommets et 2 488 triangles. La masse du haut est de 71,1 g et celle du bas de 18,9 g.

Après la simulation, le triangle transporte son point barycentrique et le décalage de détail dans son repère local. Les normales sont recalculées sur les faces HD. Les contacts et les plis sont résolus sur la grille mécanique. Les détails plus fins que cette grille peuvent traverser la peau. Les patrons XPD4 dépourvus de liaison et les matériaux dont la rupture est activée utilisent leur grille native pour que les triangles arrachés correspondent aux faces dessinées.

Chaque bonnet est taillé sur une demi-enveloppe du buste. Trois plis de maille forment une coque de 1,95 mm. Le pont en maille élastique doublée est préétiré entre les deux coques. La bretelle de 12,7 mm de large fait 1,30 mm d’épaisseur nominale. Ses quatre points visuels par extrémité sont partagés avec le bonnet et le dos. Un ruban cousu dans le sens de la longueur renforce chaque bretelle. La coupe au repos reprend 5 cm entre le bonnet et la couture de l’épaule. Le segment qui redescend vers le dos garde sa longueur de parcours sans reprise. Le devant de l’épaule se partage entre les maillages du buste et du visage. Les deux grilles suivent désormais un tracé commun sur leur enveloppe. Pour concentrer les points sur le sommet de l’épaule, on espace les coutures sur une courbe parallèle distante d’une largeur de bretelle. Chaque bretelle conserve ses 24 intervalles mécaniques.

Les flancs et le dos utilisent une double épaisseur de maille de bain. Le ruban sous les bonnets perd 10 cm sur sa moitié arrière, soit 5 cm de chaque côté. La maille et sa bordure supérieure gardent leur largeur de coupe. La surface détaillée et la grille mécanique suivent les mêmes sections du buste aux flancs. Le devant de la bande, les coques et le tour de cou gardent leurs dimensions.

Le tour de cou fermé reprend la maille doublée et la largeur des bretelles. Sa coupe suit les surfaces du torse et du cou sur toute la hauteur du ruban. De chaque côté, une patte de tissu partage une couture avec le bord inférieur du col et une autre avec le bord intérieur de la bretelle au sommet de l’épaule. La surface détaillée et la grille mécanique utilisent les mêmes limites de couture. Le tour de cou reste libre de glisser et de se déformer.

Ces choix adaptent [le pont stabilisé de Make Bra](https://learning.makebra.com/instructions/full-band-bra/), [les bretelles mixtes de Bra-Makers Supply](https://www.braandcorsetsupplies.com/wp-content/uploads/2016/09/What-do-I-need-to-make-a-bra.pdf) et [les ailes de maintien](https://brasewingbee.com/wp-content/uploads/2021/08/Adding-Support-to-a-Bralette.pdf). La largeur reprend le demi-pouce de Brume. Les tissus du projet servent de substituts aux étoffes de confection.

Le bas perd deux rangées de 12,7 mm en haut, soit 17,54 cm de réduction cumulée. Le devant rejoint la ligne médiane entre les cuisses. La couture avant du fond remonte d’une demi-largeur de fond. Le fond suit le profil inférieur médian avec le fil extensible dans le sens de la longueur. Les deux grilles partagent les mesures de largeur entre les jambes. À l’enfilage, le fond se place à la jonction des jambes mesurée dans le plan médian. Cette mesure le remonte de 5,45 cm par rapport au point pris sur la cuisse. La ceinture élastique fermée est recousue sur la nouvelle bordure. Chaque segment reprend sa coupe à la taille naturelle avec la réduction à 85 % inspirée de [la finition de taille de Sinclair Kiki](https://sinclairpatterns.com/products/kiki-underwear-briefs-knickers-undies-pdf-sewing-pattern). Sur la grille mécanique, le tour supérieur au repos reste de 32,64 cm. Une fois la coupe établie, la pose d’enfilage remonte le bord supérieur de 20 mm supplémentaires par rapport à la pose de référence à 12,7 mm, sans modifier la coupe au repos. Le déplacement diminue progressivement jusqu’aux ouvertures des jambes et laisse le fond en place. Le devant, le dos et le fond doublé restent opaques. Seuls les empiècements latéraux du bas et les ailes du haut ont une maille ajourée. Le devant reprend en miroir le jacquard des bonnets. La résille en losanges suit la hauteur mesurée depuis la ceinture. Un galon sépare la résille des panneaux opaques. Les doubles surpiqûres et le zigzag suivent le périmètre de la ceinture et le tour de chaque jambe, y compris le passage sur les côtés du fond. Couleur, couverture, relief et rugosité partagent les mêmes coordonnées de coupe.

La densité, l’épaisseur, la flexion et les limites d’allongement viennent de chaque panneau. Les panneaux ajourés utilisent les propriétés de la maille de bain pour ces données. Le format XPD4 conserve un seul tenseur de membrane par pièce. Le nombre de couches, les bandes élastiques et les coques utilisent les mécanismes existants. Le maintien sur le corps et le comportement en mouvement restent à vérifier en VR.

### Épaisseur et plis

Sur le bas HD, un parement extérieur de 0,65 mm porte les bords doublés de 1,30 à 1,95 mm. Le milieu de la tranche avance de la moitié de cette épaisseur et son rayon augmente d’autant. La face intérieure conserve ainsi sa place à la coupe. Ce relief appartient à la surface détaillée. La grille de contact, les masses et les longueurs au repos restent celles de la coupe précédente.

Un sommet partagé conserve le rayon de la pile la plus épaisse à sa couture. Les deux faces restent écartées de l’épaisseur prévue en mètres. Quatre facettes ferment chaque tranche en demi-cercle. La charnière applique le gradient de l’angle dièdre aux quatre sommets de la paire de triangles. L’impulsion angulaire de flexion est bornée dans le même calcul par la courbure admissible du pli, à partir de la plus petite hauteur et de l’épaisseur de la couture. Cette linéarisation et les contacts ultérieurs peuvent laisser un écart angulaire.

Le volume de recherche englobe le coin le plus épais. Pour un contact entre plis, le solveur additionne le rayon du point et le rayon interpolé là où il touche le triangle opposé. Deux triangles cousus le long d’une arête peuvent entrer en contact lorsque le sommet opposé se replie au-delà de cette arête. La couture commune reste exclue. Quand deux plis se chevauchent au repos, la correction de distance est répartie entre le sommet et les trois coins opposés selon les masses et les coordonnées barycentriques. Les corrections simultanées sont moyennées par sommet. Cette séparation géométrique reste distincte de la vitesse. Une détection sommet-face peut encore manquer un croisement entre deux arêtes.

Le [modèle de Wang, O’Brien et Ramamoorthi, section 3.2](https://graphics.berkeley.edu/papers/Wang-DDE-2011-08/Wang-DDE-2011-08.pdf) décrit la flexion selon la courbure et l’orientation. Les [tableaux de paramètres](https://jamesobrien.com/papers/Wang-DDE-2011-08/material_parameters.pdf) donnent cinq coefficients par direction pour Ivory Rib Knit et White Swim Solid. OASIS conserve le premier coefficient par direction et la loi de flexion existante. Aucun rayon minimal de pli n’est déduit de ces données.

Quand les coutures dépassent la mémoire partagée d’un groupe GPU, le chargement les répartit par composantes sans sommet commun dans la même passe. Chaque contrainte conserve ses points et sa couleur.

### Allongements de travail

Les valeurs sont des références de confection de tissus comparables. Les éprouvettes de Wang fournissent les raideurs initiales. Elles n’ont pas de mesure de rupture dans ce catalogue. Les pourcentages ci-dessous expriment un gain de longueur par rapport au repos. Les protocoles de mesure varient selon la source.

| Matière | En travers U | En longueur V | Référence retenue |
|---|---:|---:|---|
| Maille et maille des culottes | 100 % | 20 % | [Gala Fabrics, côte 2×2 coton 95 %, élasthanne 5 %](https://www.galafabrics.com/shop/fabrics/fashion/cotton-fabrics/cotton-rib-knit-2x2-white/) |
| Maille de bain | 50,80 % | 58,24 % | [Materials 15, 6512, tableau 5](https://doi.org/10.3390/ma15196512), limite élastique WE14 |

Le [tableau III du devis canadien W8486-207133](https://buyandsell.gc.ca/cds/public/2021/03/02/f2c64939fbad69a784cc14b976339e88/ABES.PROD.PW__PR.B770.F79785.ATTA1.PDF) donne 125 % d’allongement nominal du ruban. Un ruban cousu et son fourreau partagent la plus petite des deux limites. Le module sécant du ruban provient de la borne basse de [Balaji Super Spandex](https://www.narrowfabrics.co.in/faqpage.html), 240 grammes-force par centimètre de largeur à 50 % d’allongement, soit 470,72 N/m. Il agit une seule fois, quel que soit le nombre de plis. `elasticTapeCompliance` règle sa souplesse.

`dress.py` conserve le patron de référence et ajoute la longueur manquante dans chaque direction quand le trajet d’enfilage l’exige. La coque moulée reprend la forme ajustée. Le fichier XPD4 conserve le module de ruban, les deux allongements et les coordonnées du motif dans le repère des panneaux. Les bretelles, la bande sous la poitrine et la ceinture ont un élastique.

Les allongements de travail interviennent à la coupe. Les bretelles suivent la même loi de membrane et de flexion que les autres panneaux. Un balayage ne garantit ni l’inextensibilité exacte des coques ni le respect de chaque limite après les contacts.

### Solveur commun des vêtements

La pose sert à enfiler le vêtement. Le patron fournit ensuite les masses, les directions du fil, les dimensions au repos, les rigidités et les épaisseurs. Les sommets cousus sont partagés. La simulation ignore le nom du patron et le nombre de boucles.

Le solveur reprend le calcul local de la [version du 30 décembre](https://github.com/Tabernacle666/PooLabVR/blob/ae0264653cef58f6467a4dea676ed9dae0644dfd/shaders/garment.hlsli). Chaque triangle marqué élastique travaille en extension selon son fil U, y compris sur une bande fermée. Le module du ruban est exprimé en N/m dans XPD4. Son énergie vaut $KA\max(0,\lVert u\rVert-1)^2/2$ pour une aire de référence $A$ comptée une fois, même si le fourreau est doublé. La membrane du tissu conserve ses propres plis de matière. Les forces se transmettent par les sommets communs. Au contact du corps ou du gant, la réaction normale du point limite le frottement tangentiel.

La capture Y additionne les énergies des triangles de ruban dans `Er`. Les boucles servent uniquement au relevé. La valeur `tension_max_N_m` donne la plus grande des tensions moyennes des anneaux intacts, pondérées par leur aire au repos. Les bordures ouvertes entrent aussi dans le calcul de l’énergie.

La membrane utilise les déformations par triangle de [Baraff et Witkin](https://publications.ri.cmu.edu/large-steps-in-cloth-simulation) avec [XPBD](https://mmacklin.com/xpbd.pdf) sur GPU. Les groupes de calcul partagent les particules de couture. Les épaisseurs par couche sont des spécifications du patron de 0,65 mm pour la maille côtelée et de 0,55 mm pour la maille de bain.

Dans `art/social/Lara17.materials.json`, le multiplicateur global `compliance` se combine par produit avec celui de chaque matière. Une valeur supérieure à 1 assouplit la membrane. Les coques moulées gardent leur forme au repos. `breakWorkJm2` définit le travail de traction par unité de surface qui retire un triangle. La valeur nulle désactive la rupture en attendant son étalonnage. L’ancien Sport correspond au ressenti de la pellicule alimentaire. L’ordre perçu et les anciens seuils sont conservés dans `tearReference`.

### Cadence et recherche des contacts

Le moteur utilise la [fréquence active du casque](https://registry.khronos.org/OpenXR/specs/1.1/man/html/xrGetDisplayRefreshRateFB.html) ou la fréquence demandée si la lecture est indisponible. Les [prédictions OpenXR](https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrFrameState.html) restent disponibles pour le suivi et la présentation. Le corps, les mains et le tissu avancent sur le même intervalle par image active. À 72 Hz, chaque pas dure 1/72 s, même si deux prédictions sont presque identiques ou espacées de plusieurs périodes. Un changement de fréquence du casque adapte le pas. Si le jeu fournit durablement moins d’images, la simulation de Lara ralentit sans rattrapage.

La pose initiale, la pause, la perte de focus et une nouvelle préparation du même identifiant d’image ne font pas avancer la physique. La scène, les poses et l’arbre de collision corporel sont mis à jour une fois. La subdivision est interne au solveur textile.

Pour chaque pièce, le chargeur retrouve la longueur moyenne des arêtes au repos $\ell$ à partir des gradients de coupe et calcule la masse par aire de matière $\rho$ en comptant les couches. Il estime $c=\sqrt{\max(C_{11},C_{22},C_{33})/\rho}$. La fréquence de calcul est celle d’une onde parcourant deux arêtes moyennes, soit $c/(2\ell)$. Les deux arêtes représentent une crête et un creux sur la grille. Cette approximation numérique ignore le détail des charnières, du ruban et des contacts. Elle ne garantit pas la convergence. Le maximum des deux fréquences donne le même nombre de sous-pas aux deux pièces, arrondi au supérieur sur la durée de l’image. Avec les réglages livrés, Brume donne environ 628,1 Hz et neuf sous-pas internes pour une image à 72 Hz.

Le principe repris de [Macklin et coll., Small Steps in Physics Simulation, §4.2](https://mmacklin.com/smallsteps.pdf) est de conserver les candidats de collision sur une image et de résoudre les contraintes sur des intervalles plus courts. La règle de fréquence et la mise en cache des feuilles sont propres à OASIS.

1. Au premier intervalle, Dress initialise la prédiction. Chaque sous-pas applique la gravité une fois, résout les rangées de membrane et de charnière, puis traite les contacts ponctuels au temps interpolé de la peau et des gants.
2. Chaque sommet garde sa boîte de recherche et sa liste de triangles pour l’image. À chaque intervalle, il vérifie si la boîte couvre son trajet, puis réévalue les contacts sur les triangles aux positions courantes. Si la boîte est dépassée, la recherche reprend sur la nouvelle zone. Une liste pleine reprend le parcours après la dernière feuille stockée.
3. Au dernier intervalle, la liste couvre aussi les faces voisines. TextileEnvelope complète la recherche pour les faces sorties du volume après le contact. TextileLift traite les déplacements qui referment les contacts.
4. La mise à jour des ruptures, les contacts entre plis et la reconstruction de la surface HD ont lieu une fois par image. Les impulsions changent la vitesse et les dégagements entre plis changent la position.

La capture Y conserve les états après la gravité, les tuiles, les coutures éventuelles et les contacts de chaque sous-pas. Le champ « sous_pas » indique le total par image, puis l’indice sur les lignes de détail. La durée « pas_ms » reste celle de l’image. Les travaux sont cumulés jusqu’au stade indiqué. La somme des impulsions normales divisée par la durée de l’image donne la charge moyenne.

### Rejeu CPU de la coupe a96abbf avant ajout des parements

Le rejeu compare la coupe a96abbf à celle de 2ffa876 sur Lara17 après six secondes de respiration synthétique à 72 images simulées par seconde. La hauteur moyenne de la ceinture passe de 1,10235 à 1,11322 m et celle de la bande sous les bonnets de 1,22191 à 1,24017 m. Le centre de chaque coque, pondéré par l’aire des triangles, remonte de 0,59 et 1,12 cm selon le côté. Les attaches avant restent environ 2 cm sous leur position d’enfilage.

Pendant ces 432 images actives, aucun triangle ne présente de normale opposée aux normales moyennes de ses sommets. À la sixième seconde, le contrôle ponctuel de la surface extérieure relève 40 sommets en pénétration locale, avec une profondeur maximale de 0,61 mm. Ce contrôle ne couvre pas toutes les intersections. Le rendu, les mouvements des bras, la manipulation et le coût GPU restent à vérifier en VR.

La [figure 4 de Macklin et coll., Unified Particle Physics for Real-Time Applications](https://mmacklin.com/uppfrta_preprint.pdf) illustre le rebond artificiel produit quand un déplacement de dégagement devient une vitesse. Hair02 adapte le principe de séparation entre position et vitesse au pas existant.

## Marche et contacts au sol

Les postures, cadences, angles et seuils de manette proviennent de [team/social, dff0cdce](https://github.com/Tabernacle666/PooLabVR/blob/dff0cdce29ed7dd0be9f2ac30fcbf57ba38ac9e1/src/app/LaraWalk.h). Le squelette et les commandes de la chevelure restent ceux de Lara17. La commande X de la manette Quest agit sur la posture du joueur.

La zone morte est de 17 %. Après remappage, le seuil de butée de 0,965 et le relâchement à 0,84 évitent de basculer près de la limite. Le regard culmine à 45°. La temporisation de 0,34 s sert aussi à séparer regard et pivot en diagonale, au lieu de tester l'égalité avec un angle atteint progressivement. Pour la diagonale, le seuil vertical de 0,50 sert aussi à distinguer une intention latérale franche. Le rayon minimal de 0,81 permet d'utiliser une manette à course circulaire. Le délai entre changements de posture vient de Social et vaut 0,56 s avant la prochaine temporisation.

Les commandes de déplacement, de regard et de montée sur les pointes ont une réponse à amortissement critique. Le taux de chaque pôle vaut le double de l’ancien taux de réponse pour garder le même retard moyen. Chaque passage entre station debout, position accroupie, quatre pattes et position couchée suit une courbe quintique dont la vitesse et l’accélération sont nulles aux extrémités. Son maximum de pente vaut 15/8. La durée de référence de (15/8)/2,6 seconde maintient le pic sous 2,6 niveaux par seconde. Une demande de saut en pleine descente freine le mouvement avant la remontée. Les changements de mode et de pose partent de la dernière posture affichée, en interpolant les rotations autour des articulations.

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

La gravité et l’amortissement critique agissent sur les deux centres. La pulsation du saut est réutilisée sur les trois axes. `SkinHistory` mémorise les deux positions successives de la surface animée. Les contacts déplacent le tissu uniquement. Le modèle ignore donc la compression de la peau et le soutien de la poitrine par le vêtement. Les bretelles restent libres.

La réponse verticale isolée du saut reste dans le calcul hors jeu. Le champ de capture `chestOffset` a été retiré car il décrivait uniquement cette réponse. Le tableau ne mesure pas le nouveau mouvement en jeu.

| Fréquence du rejeu | Hauteur mesurée sous les pieds | Excursion du canal 23 | Vitesse de pointe |
|---|---:|---:|---:|
| 72 Hz | 33,823 cm | 41,00 mm | 0,292 m/s |
| 90 Hz | 33,837 cm | 41,12 mm | 0,294 m/s |
| 120 Hz | 33,840 cm | 41,20 mm | 0,295 m/s |

## Archives Hair02 • Cheveux désactivés sur Clothe01

La version de départ de team/hair02 est 1f2b9117. La surface capillaire est une estimation sur le vrai maillage. Lara17 ne comporte pas de masque biologique des follicules.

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
