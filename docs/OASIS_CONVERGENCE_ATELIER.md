# OASIS — Convergence : MOTEUR

Branche permanente : `team/moteur`. Statut : à auditer et réaliser.

Document maître : [programme de convergence](https://github.com/Tabernacle666/PooLabVR/blob/integration/docs/OASIS_CONVERGENCE_SIMULATEURS.md). Le suivi canonique reste dans les issues GitHub; ce fichier constitue le mandat local, non un deuxième backlog.

## C01 — Contrat universel du patrimoine fonctionnel et simulation planétaire

Billet canonique : [#271](https://github.com/Tabernacle666/PooLabVR/issues/271).

Branche : `team/moteur`. Billets existants : #238 #4 #5 #8 #9 #58 #59 #60 #247 #251 #242 #2 #3 #265 #270.

Définir avec CAPACITES/OBJETS/URBANISME un schéma versionné d'identités, composants, ports typés, propriétés physiques/électriques/thermiques/biologiques, état, valeur économique, actions et attaches; héritage par type et overrides par instance. Séparer existence, résidence, rendu, activité. Graphe persistant compact des réseaux, événements, agrégation distante, réveil local, sommeil/éviction des états stabilisés; pas de géométrie de tous les câbles de la planète en VRAM. Réplication et conflits multijoueur via #59, sans créer un moteur par métier. Réutiliser MG2 et les journaux existants; préserver la continuité planète, la stéréo et le budget 72 Hz. Réception: un appareil raccordé, modifié, évincé, retrouvé dans son état exact, sans dette de frame ni duplication; fournir mesures CPU/GPU/VRAM et état de chaque dépendance.

## Contrat commun
Audit du code et des billets cités avant intervention; ce billet consolide les dépendances, ne remplace pas les billets existants et n'autorise pas de réimplémentation. Cible DX12/OpenXR, Quest 3S 72 Hz, RTX 5060 Ti 16 Gio; expérience audiovisuelle immersive et interactive, monde continu persistant, époque 1990–1994. Pas de plafond arbitraire ni de minijeu isolé; simulation détaillée où utile, agrégée ailleurs. Livrer commit, preuve observable et état de réception; ne pas fermer sans validation pertinente. Respecter OASIS_ORGANISATION_ATELIERS.md. Source: mandat créateur, discussion des 17–18 décembre 2026.
