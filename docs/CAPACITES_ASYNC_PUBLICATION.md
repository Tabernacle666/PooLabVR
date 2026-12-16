# CAPACITES — publication asynchrone du sol technique

Invariant créateur : expérience audiovisuelle immersive et interactive ; préserver le plaisir du Big Red, les matériaux, la physique, les traces et viser 72 Hz (13,89 ms). Un changement local ne doit pas imposer un rendez-vous général au rendu de la planète.

## État de départ
Le lot runtime mesh attendait les fences Compute/Copy, soumettait copies + BLAS à Direct puis imposait son fence aux deux autres files. Le sol et SurfaceSupply partagent ce chemin. La densité de neige corrigée réduit le travail, pas cette dépendance.

## P1 — producteur indépendant (implanté)
- Réutiliser les plages réservées existantes des six buffers géométriques et les BLAS par emplacement. Les emplacements publiés sont immuables ; toute nouvelle génération utilise un emplacement libre.
- En scène sans géométrie source GPU writable, confier toutes les écritures runtime à une seule file Direct de priorité NORMAL, indépendante des trois files foreground. DX12 autorise un écrivain et plusieurs lecteurs sur des plages disjointes (Enhanced Barriers, section Single-Queue Simultaneous Access). Pas de barrière inter-file de la production vers le rendu ni de lecture d'un emplacement avant le signal terminé.
- La publication CPU vérifie le fence producteur sans attente et conserve l'ancienne route jusqu'à la nouvelle génération prête. SurfaceSupply et NativeMudTerrain utilisent la même file ; la retraite conserve l'attente des slots/fences lecteurs existante plus le fence producteur.
- Bootstrap/arrêt/remplacement de scène drainent explicitement le producteur. Ce ne sont pas des attentes par image.
- Log: runtime_mesh_producer mode=async_reserved_slots foreground_waits=0. Les scènes spectacle à géométrie GPU modifiable conservent volontairement le chemin sérialisé (mode=shared_writable_serial) : pas deux écrivains concurrents des mêmes buffers.

## P2 — service de production territorial
- Vérifier que toutes les lectures GPU des plages runtime passent par des routes publiées ; profiler les soumissions via PIX/Nsight et valider DX12 debug layer. En cas de second écrivain, séparer le backing/descripteurs des ressources runtime du spectacle, pas de suppression aveugle de fences.
- Mutualiser demandes de sol, SurfaceSupply et autres producteurs ; coalescer par identité/révision, priorité proximité/contact puis anticipation ; admission selon crédits mesurés et âge, jamais supprimer une modification physique. Éviter l'affamement du rendu et des requêtes lointaines. Déporter la préparation CPU des snapshots si son coût est mesuré sur le chemin critique.
- Persistance territoriale : historique stable, streaming des représentations, LOD des traces distantes, reprise à l'identique. La présence d'une ville et la distance parcourue ne doivent pas augmenter le travail actif à charge locale égale.
- Une autorité de sol pour les fondations, les routes, tunnels, ponts et collisions. Pas de duplication des surfaces ; une publication atomique pour raster, DXR et contact. Le présent commit ne modifie pas ces raccords urbains.

## Réception avant fusion urbanisme
1. Rejouer la même conduite sur neige/pelouse, boue et les autres îlots du km², puis immobilité et retour sur les traces.
2. Mesurer FPS / frametime p50,p95,p99, waits foreground, délai de publication, cellules actives, stock de pages et VRAM. Les anciennes déformations au repos ne doivent générer aucun travail.
3. Répéter avec charges de publication multipliées (sources concurrentes), puis ville représentative ; vérifier absence de croissance du backlog et de starvation, conservation des matériaux et traces, 72 Hz visé sans changement de qualité.
4. Valider compilation Windows et exécution DX12/OpenXR ; ce document ne constitue pas une mesure de performance.

Référence : https://microsoft.github.io/DirectX-Specs/d3d/D3D12EnhancedBarriers.html
