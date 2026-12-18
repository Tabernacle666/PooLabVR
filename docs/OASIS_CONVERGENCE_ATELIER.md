# OASIS — Convergence : SOCIAL

Branche permanente : `team/social`. Statut : à auditer et réaliser.

Document maître : [programme de convergence](https://github.com/Tabernacle666/PooLabVR/blob/integration/docs/OASIS_CONVERGENCE_SIMULATEURS.md). Le suivi canonique reste dans les issues GitHub; ce fichier constitue le mandat local, non un deuxième backlog.

## C10 — Vie économique et sociale émergente : métiers, services et loisirs

Billet canonique : [#280](https://github.com/Tabernacle666/PooLabVR/issues/280).

Branche : `team/social`. Billets existants : #259 #260 #261 #262 #263 #264 #40 #41 #42 #51.

À partir des PNJ cognitifs, créer besoins, horaires, foyers, professions, demande de biens/services, commandes, transactions, inventaires, prix et stocks persistants avec CAPACITES; circulation, passagers, taxi, livreurs, facteur, autobus, commerce, hôtellerie, écoles, clinique, animalerie, barber shop, vétérinaire, pépinière, ferme laitière, fromagerie et épicerie. Filière fourrage→lait→collecte→fromagerie→magasin→foyer; panne de froid crée demande de réparation; routes et véhicules réels. Loisirs autonomes: parc, arcade, jeux collectifs, sport, camping, amis; aucun métier ou économie obligatoire. Respecter perception locale et simulation agrégée distante; pas de LLM par PNJ à chaque frame. Réception: demande réelle, déplacement, livraison/vente, panne et service, puis reprise persistante; interaction sociale crédible. Raccorder multijoueur #59, permissions #40 et échanges #41 sans duplication.

## Contrat commun
Audit du code et des billets cités avant intervention; ce billet consolide les dépendances, ne remplace pas les billets existants et n'autorise pas de réimplémentation. Cible DX12/OpenXR, Quest 3S 72 Hz, RTX 5060 Ti 16 Gio; expérience audiovisuelle immersive et interactive, monde continu persistant, époque 1990–1994. Pas de plafond arbitraire ni de minijeu isolé; simulation détaillée où utile, agrégée ailleurs. Livrer commit, preuve observable et état de réception; ne pas fermer sans validation pertinente. Respecter OASIS_ORGANISATION_ATELIERS.md. Source: mandat créateur, discussion des 17–18 décembre 2026.
