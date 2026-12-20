# Fairlady • Atelier Devil

Dans le lanceur, ouvrir **Fairlady**, puis **F6**. Les cartes avec la mention **F9** donnent accès aux cinq pages de réglages et à la rangée de cylindres. W ou RT accélère, S ou LT freine. Les curseurs de gaz et de pente restent accessibles. Le bouton **Passage 4** de la Cobra reproduit la montée de 1 350 à 3 600 tr/min puis le retour à 2 250 tr/min, à 62 % de charge. Sur les cinq autres cartes, la reprise de 25 s impose une trajectoire de régime et de charge pour comparer deux sons. Un coup de pédale ou Espace reprend la main.

Les plages ci-dessous sont les limites de l’éditeur. Les coefficients du mixage et de l’écoute sont des choix de restitution. Ils ne décrivent pas des dimensions d’usine. La voiture verte utilise ses propres efforts et son propre habitacle. Les sauvegardes du laboratoire restent locales.

## Fabriquer un V4

Charger **V4 Devil** pour travailler sur une copie de base de 1,48 L, ou partir du V8 Devil et sélectionner 4 cylindres. À chaque changement de nombre, l’atelier conserve l’ordre relatif des cylindres restants puis ajoute les nouveaux à la fin. La cylindrée totale se règle séparément. Cliquer sur un rang d’allumage échange deux cylindres. Sélectionner ensuite chaque cylindre par son numéro pour régler le banc, la phase et son tube. Avec l’ordre 1-3-2-4 et les cylindres impairs à gauche, les arrivées se groupent par paires. Essayer 1-2-3-4 pour alterner. Utiliser **Bloc seul** pour comparer les efforts avant de régler les tuyaux.

La Cobra démarre sur le bloc isolé. Cliquer sur **Bloc seul** pour entendre le mix complet et les modifications d’échappement. Les réglages de transmission, de couple et de turbo se jugent à la pédale. La reprise impose sa propre charge.

Les trois emplacements A, B et C appartiennent à chaque carte. **Sauver** conserve la recette et les réglages du banc, **Charger** reprend l’emplacement, **Usine** recharge le modèle sans effacer les copies. F6 → Mes réglages enregistrés recharge A pour les cartes Devil. F3 reste disponible pour la forme d’onde, les harmoniques et les chambres du silencieux, F5 pour le mélangeur. Les fichiers des anciens moteurs gardent leurs clés distinctes.

## Cylindres

| Réglage | Plage | Pièce ou trajet | Effet |
|---|---|---|---|
| Nombre | 1 à 12 | Cylindres actifs | À régime égal, le nombre de combustions par seconde vaut tr/min × nombre / 120. |
| Ordre | Chaque cylindre une fois | Vilebrequin et distribution | Détermine quelle ligne reçoit le prochain coup. |
| Banc | G ou D par cylindre | Rangée de cylindres et collecteur | Répartit les forces et les impulsions entre sorties. |
| Phase | −90 à +90° par cylindre | Décalage de l’événement complet | Change les intervalles. Pour la Viper, −18° sur les cylindres pairs donne 54° puis 90°. |
| Correction primaire | −0,25 à +0,35 m | Tube de chaque cylindre | Change le délai et les pertes. Longueur effective minimale de 3 cm. |
| Turbo | Avec ou sans | Suralimentation | Modifie la charge, sans imposer de note de sifflet. |

## Bloc

| Réglage | Plage | Pièce ou trajet | Effet |
|---|---|---|---|
| Angle du V | 0 à 180 ° | Orientation des bancs | Modifie la projection des efforts du piston. |
| Axe rayonnant | -180 à 180 ° | Face du bloc écoutée | Fait ressortir un banc ou additionne les deux. |
| Mode du bloc | 70 à 1200 Hz | Résonance du carter | Du grondement grave à une note plus haute. |
| Amortissement | 0,01 à 0,8  | Rigidité et pertes du bloc | De la résonance prolongée au coup sec. |
| Masse du bloc | 60 à 420 kg | Masse vibrante | Un bloc lourd rayonne moins à force égale. |
| Alésage | 0,05 à 0,13 m | Diamètre du piston | Plus de surface augmente la force à pression égale. |
| Cylindrée | 0,25 à 8 L | Volume balayé | Change le remplissage et la pression par combustion. |
| Pression crête | 2000000 à 12000000 Pa | Chambre de combustion | Plafond de pression et niveau relatif de la détente. |
| Ouverture éch. | 60 à 220 ° | Came d’échappement après PMH | Décale la détente par rapport au coup de bloc. |
| Admission | 240 à 520 ° | Came d’admission avant PMH | Décale l’aspiration par rapport à la combustion. |

## Souffle

| Réglage | Plage | Pièce ou trajet | Effet |
|---|---|---|---|
| Conduit adm. | 0,08 à 1,5 m | Pipe d’admission | Retarde et atténue l’aspiration. |
| Plénum | 0,0008 à 0,016 m³ | Volume du collecteur d’admission | Plus de volume abaisse la résonance. |
| Primaire | 0,08 à 1,8 m | Tube du collecteur | Longueur commune avant corrections par cylindre. |
| Pertes paroi | 0 à 2 Np/m | Paroi des tubes | Atténue davantage les trajets longs. |
| Passage turbo | 0,05 à 1  | Turbine de la ligne commune | Transmet plus de pression à pleine charge. |
| Attaque | 1 à 18 ° | Début de levée de soupape | Petit angle pour un claquement plus vif. |
| Détente | 4 à 65 ° | Vidange du cylindre | Allonge la queue de chaque impulsion. |
| Jet initial | 0 à 2 × | Détente à l’ouverture | Ajoute du mordant à chaque coup sous charge. |
| Entrée d’air | 0 à 1 × | Micro de la bouche d’admission | Fait ressortir l’aspiration. |
| Bloc direct | 0 à 2 × | Micro du bloc | Dose le choc mécanique au centre. |

## Tuyaux

| Réglage | Plage | Pièce ou trajet | Effet |
|---|---|---|---|
| Ligne gauche | 0,3 à 4 m | Échappement gauche | Décale ses impulsions et ses retours. |
| Ligne droite | 0,3 à 4 m | Échappement droit | Un écart change les interférences entre bancs. |
| Retour 1 | -0,8 à 0,8  | Première réflexion du tube | Renforce ou creuse certaines fréquences selon le signe. |
| Retour 2 | -0,5 à 0,5  | Deuxième réflexion du tube | Modifie la couleur du deuxième écho. |
| Pertes retour | 300 à 8000 Hz | Absorption des parois | Laisse davantage d’aigus dans les échos. |
| Coupe-bas | 15 à 180 Hz | Filtre de sortie | Enlève progressivement le sous-grave. |
| Coupe-haut | 600 à 12000 Hz | Filtre du silencieux | Laisse passer les harmoniques aiguës. |
| Seuil du grain | 180 à 4000 Hz | Filtre de présence | Choisit où l’accent sur le claquement commence. |
| Grain | 0 à 3 × | Accent de présence | Renforce les fronts et le râpeux du jet. |
| Saturation | 1 à 130 × | Compression des lignes | Arrondit les crêtes et densifie les coups. |

## Écoute

| Réglage | Plage | Pièce ou trajet | Effet |
|---|---|---|---|
| Lignes séparées | 0 à 0,008  | Niveau des deux sorties | Du bloc seul avec admission aux sorties dominantes. |
| Ligne commune | 0 à 16 × | Sortie du silencieux commun | Dose la partie réunie des deux collecteurs. |
| Oreille opposée | 0 à 1 × | Diffraction autour de la tête | Atténue la séparation gauche et droite. |
| Retard opposé | 0 à 36 éch. | Trajet entre oreilles à 48 kHz | Décale l’arrivée de 0 à 0,75 ms. |
| Ombre tête | 400 à 12000 Hz | Filtrage de l’oreille opposée | Restitue les aigus du côté éloigné. |
| Sol | 0 à 2 × | Réflexions courtes du sol | Du son direct à un espace plus présent. |
| Étage chaud | 50 à 1500 × | Gain avant limiteur | Augmente la densité et comprime les sommets. |
| Sortie | 0,02 à 0,8 × | Gain après limiteur | Ajuste le niveau sans déplacer la saturation. |
| Gain général | -20 à 20 dB | Mixage général | Ajuste le niveau final avant protection. |
| Rayonnement | 0 à 0,5  | Surface du bloc | Change l’énergie rayonnée par le carter. |

## Banc

| Réglage | Plage | Pièce ou trajet | Effet |
|---|---|---|---|
| Ralenti | 500 à 1800 tr/min | Régulateur du ralenti | Déplace le régime de repos. |
| Régime max. | 2500 à 9500 tr/min | Limiteur et banc de reprise | Change la hauteur en haut de plage. |
| Couple crête | 25 à 1000 Nm | Couple du moteur | Change la vitesse de montée en charge. |
| Inertie | 0,05 à 1,2 kg·m² | Vilebrequin et volant | Ralentit les variations de régime. |
| Pression cible | 0 à 0,94 bar | Wastegate du turbo | Change la charge si le turbo est présent. |
| Rapport de pont | 2 à 6  | Couple conique | Rapport court à droite, plus de tours à vitesse égale. |
| Décrochage | 1200 à 4200 tr/min | Convertisseur au démarrage | Déplace la montée en régime avant transmission. |
| Débit essence | 5 à 90 g/s | Limite d’alimentation | Limite l’énergie disponible à haut régime. |
| Charge du banc | 0 à 6000 N | Frein du dynamomètre | Freine les roues pour écouter sous charge. |
| Pente | -10 à 10 % | Inclinaison de la route | De la descente à la reprise en montée. |
