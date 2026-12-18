# OASIS — Convergence : CAPACITES

Branche permanente : `team/capacites`. Statut : à auditer et réaliser.

Document maître : [programme de convergence](https://github.com/Tabernacle666/PooLabVR/blob/integration/docs/OASIS_CONVERGENCE_SIMULATEURS.md). Le suivi canonique reste dans les issues GitHub; ce fichier constitue le mandat local, non un deuxième backlog.

## C02 — Réseaux universels : électricité, eau, gaz, air et thermique

Billet canonique : [#272](https://github.com/Tabernacle666/PooLabVR/issues/272).

Branche : `team/capacites`. Billets existants : #20 #21 #22 #24 #25 #27 #32 #37 #46 #51 #52.

Unifier le graphe de connexions typées sans confondre les lois physiques. Électricité: sources et consommateurs à puissance signée (W), énergie stockée Wh, tension, courant, compatibilité, protections, interrupteurs, pannes, batteries, réseau municipal. Eau: volume, pression, débit, pompes, vannes, fuite, eau potable/évacuation distinctes; gaz, pneumatique, ventilation, chaleur, froid et réfrigération, télécom/données via interfaces communes. Chaque objet expose ports, états et actions. Génération/édition de topologie en partenariat URBANISME/MOTEUR; raccordement automatique aux ports compatibles disponibles. Les coupures, fuites, réparations et pannes modifient réellement les équipements. Réception: bouilloire, batterie, réfrigérateur, robinet et pompe fonctionnels, déconnexion et restauration persistantes, conséquences observables; Electrician/Plumber/Frigoriste/HVAC comme objectifs concurrentiels, aucune qualification professionnelle réelle prétendue.

## C04 — Matière, eau, petits objets, assemblage et loisirs physiques

Billet canonique : [#274](https://github.com/Tabernacle666/PooLabVR/issues/274).

Branche : `team/capacites`. Billets existants : #6 #10 #11 #13 #14 #15 #16 #17 #18 #19 #26 #27 #33 #35 #36 #37 #57 #267 #270.

Capitaliser sur sol multicouche, projecteur matière, excavation #267, escalade. Primitives: collisions/roulement/rebond précis à petite échelle, projectiles jouets mousse/eau/peinture et détection laser ludique, contraintes corde/poulie/ressort/charnière, assemblage et découpe/jonction génériques, dépôt/adhérence/nettoyage, friction glace/neige/sable, eau libre avec flottabilité/courant/immersion, jets et réservoirs, surface mouillée, cohésion sable humide/neige et transformation thermique. Développer par démonstrations réutilisables: Nerf, watergun, château de sable et fossé, fort de neige, boule de neige, piscine, glissade, plongeon, billes/dominos, billard/quilles/ping-pong/ballon, trampoline, balançoire/tyrolienne, cabane/radeau. Les mêmes primitives servent métiers, plomberie, peinture, soudure, menuiserie, terrassement, cuisine et réparation. Réception: construire/détruire et retrouver un château, faire flotter un objet, arroser, jouer avec projectile jouet et assembler/démonter une structure, sans minijeu isolé ni dette persistante. Raccorder lampe de poche déjà documentée et escalade générique aux aventures.

## Contrat commun
Audit du code et des billets cités avant intervention; ce billet consolide les dépendances, ne remplace pas les billets existants et n'autorise pas de réimplémentation. Cible DX12/OpenXR, Quest 3S 72 Hz, RTX 5060 Ti 16 Gio; expérience audiovisuelle immersive et interactive, monde continu persistant, époque 1990–1994. Pas de plafond arbitraire ni de minijeu isolé; simulation détaillée où utile, agrégée ailleurs. Livrer commit, preuve observable et état de réception; ne pas fermer sans validation pertinente. Respecter OASIS_ORGANISATION_ATELIERS.md. Source: mandat créateur, discussion des 17–18 décembre 2026.
