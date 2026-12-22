# OASIS — Convergence : URBANISME

Branche permanente : `team/urbanisme`. Statut : à auditer et réaliser.

Document maître : [programme de convergence](https://github.com/Tabernacle666/PooLabVR/blob/integration/docs/OASIS_CONVERGENCE_SIMULATEURS.md). Le suivi canonique reste dans les issues GitHub; ce fichier constitue le mandat local, non un deuxième backlog.

## C03 — Immeubles et réseaux municipaux raccordables en un clic

Billet canonique : [#273](https://github.com/Tabernacle666/PooLabVR/issues/273).

Branche : `team/urbanisme`. Billets existants : #269 #244 #138 #139 #140 #141 #150 #151 #152 #153 #154 #155 #156 #157 #131 #132 #128 #241.

Enrichir les 96 recettes existantes: prises murales réparties, panneaux au sous-sol, points d'entrée au footing, espaces techniques autorisés horizontaux près des conduits d'air, gaines verticales dédiées près des cages d'ascenseur (pas dans le volume de circulation de cabine), accès de maintenance. Un bouton ORBIT génère, texture, raccorde câbles et tuyaux: appareil vers prise/port compatible le plus proche suivant chemin admissible et capacité; prises vers circuits/panneaux; appareils sanitaires vers collecteurs, bâtiment vers réseaux municipaux suivant la voirie vectorielle. Corridors routiers mutualisés eau potable/égout/gaz/électricité/télécom; croisements, niveaux, intersections, ponts et stationnements à étages cohérents; générateur indépendant de la ville (Montréal, Munich, Barcelone). Respecter séparation des réseaux et accessibilité; chemins déterministes, pas de traversée de murs hors passages autorisés, pas de double raccord lors de régénération, préserver modifications manuelles. Réception: quartier multiétage raccordé automatiquement, inspection et intervention manuelle, coupure locale, reprise après sauvegarde; étendre sans règles par bâtiment.

## Contrat commun
Audit du code et des billets cités avant intervention; ce billet consolide les dépendances, ne remplace pas les billets existants et n'autorise pas de réimplémentation. Cible DX12/OpenXR, Quest 3S 72 Hz, RTX 5060 Ti 16 Gio; expérience audiovisuelle immersive et interactive, monde continu persistant, époque 1990–1994. Pas de plafond arbitraire ni de minijeu isolé; simulation détaillée où utile, agrégée ailleurs. Livrer commit, preuve observable et état de réception; ne pas fermer sans validation pertinente. Respecter OASIS_ORGANISATION_ATELIERS.md. Source: mandat créateur, discussion des 17–18 décembre 2026.
