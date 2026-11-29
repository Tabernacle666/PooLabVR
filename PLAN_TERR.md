# OASIS — TERR-00 / TERR-01

Statut TERR-00 : référence acceptée par le propriétaire (« Nice exposant yeah »), capture ef0f3ca3, moteur e8e8af8e, exit 0. Parcours 180 s / 227,9 m longitudinaux observés ; 83 publications MG2. Référence de performance non équivalente aux anciens masques.

Statut TERR-01 : sol carré permanent intégré, LOD v5 complet sur 09002fab ; défaut visuel ouvert. Expérience de tessellation ab44b1c2 annulée (glitch inchangé selon le créateur, capture 2b1225b8). TERR-02 peut avancer sans considérer TERR-01 visuellement qualifié. Géométrie et hauteur partagent le datum du sol historique et les empreintes des sous-sols ; un seul objet natif permanent, sans fixture SF8, sans forêt ni rivière. Navette non chargée en production (exception diagnostic target). Cache campus séparé. Le cycle soleil/lune et les cratères du sol permanent restent à qualifier/intégrer ; aucun changement de bâtiment ou de précision MG2. TERR-02 : catalogue implicite et publication de pages intégrés ; qualification du chemin sol seul en attente. TERR-03 raccordera la première source vivante et sa demande.

## Références
- Architecture territoriale pré-SF8 : d6e643f8.
- Moteur réellement exécuté pour « oh yeah » : bcb2df1972a1f78ee69b16e48c19ba6424eb49f1 ; session 00a532c4, exit 0. MG2-A01 à A21 acquis.
- Nice run : dcc5e794, session 2f62b442. 31 commits de delta, dont LOD-21/23 ; ne pas réintroduire ces mécanismes dans TERR-00.
- Publication historique de 20 extents : oh yeah 0,456 s, nice run 41,806 s. Même contenu, mais anciens masques et sauts de caméra.

## TERR-00 — nouvelle référence
Restaurer le moteur de oh yeah, conserver V03, les assets/patches et les diagnostics indépendants. L'ancien producteur SF8 n'est conservé que comme fixture de démarrage du benchmark à 20 extents, pour isoler le changement de parcours ; PageUp ne déclenche plus la croissance. Ne pas confondre cette fixture avec le futur continent permanent. Pas de LOD-21/23/24/25. Benchmark lod : une scène complète, altitude artificielle constante au niveau du sol, pose physique OpenXR vivante, translation +Z à 5 km/h, six fenêtres de 30 s, 250 m nominaux, aucun saut ni masque. En cas de blocage, pas de rattrapage par téléportation ; tracer la distance effectivement parcourue. Un seul point de départ avant la première image. Comparer les logs sans prétendre à une comparaison FPS identique aux anciens masques.
Commande : pull_compile_run.bat lod ; option verbose disponible.

## Incident TERR-01 (4d366426)
La compilation Windows réussit. Session 04:33:50 : sol 130 triangles, 112536 instances, première génération MG2 publiée (283 clusters), dernière soumission XR 74 à 0,577 s, VRAM 2335 Mio / budget 15284 Mio. Aprèsmath : page fault lecture 0x81ff000, DEVICE_HUNG. Pas de causalité démontrée. Correction du contrat des ranges vides (descripteur Invalid, contrôle d'appartenance à la range), et appel DRED avant Fail/ExitProcess lors de la détection de perte du GPU. Ne pas valider TERR-01 ni entamer TERR-02 avant un run complet. Aucun changement de MG2, PTLAS, géométrie ou far clip.

## LOD v5 — expérience jeu libre
Le propriétaire observe que le défaut suit lod et ne se produit pas en jeu libre. Dissocier LOD de PRISM : mêmes contrôleurs réels, profil Orbit et soleil, locomotion V03/collision, aucun diagnostic GPU profond/optique/pass-timing forcé, aucun screenshot automatique. Seuls le spawn, la commande horizontale +Z à 5 km/h, la durée 180 s et l'observateur des compteurs existants restent spécifiques. Garder le format prism_image/lod_segment pour comparaison ; aucun changement du moteur graphique ni du territoire. Comparaison FPS avec v4 non strictement contrôlée (options graphiques et soleil libres). Validation Windows/Quest en attente.

## Incident visuel et décision de poursuite
Sur 09002fab (ce515b9c), LOD v5 complet : 7381 images / 180.013 s. Le créateur observe des cristaux bruns du sol et un flicker qui cessent lorsque le regard est incliné de +/-45 degrés ou que le tool est devant lui. L'expérience ab44b1c2 (130 -> 56698 triangles) ne supprime pas le glitch ; 7022 images / 180.011 s sur 2b1225b8. Le sol originel est restauré, sans perte du journal ni du manifeste. Cause non établie ; conserver la piste profondeur/couleur/reprojection XR, sans nouveau test dédié demandé. Ne pas confondre ce défaut avec le streaming territorial.

## Référentiel de qualification — obligatoire avant TERR-03
af10a98d (« 100km flawless ») : cosmos sur le même exécutable que les deux LOD défaillants ; 6293 soumissions, 98.094 s mesurées, 68.1 FPS après 10 s, 2292 Mio maximum échantillonné, 263 publications MG2, exit 0. Le retour visuel valide le jeu libre, pas l'outil de mesure. Les dumps 04:35:11, 05:36:53 et 05:39:47 montrent le même page fault de lecture 0x081ff000. Les départs toit et sol diffèrent (61 800 vs 112 078 instances CPU), de même que le chemin de télémétrie. Ne pas conclure à la cause exclusive du benchmark. Suspendre TERR-03 jusqu'à qualification d'un diagnostic reproductible.

Nouvel observateur BENCH indépendant de PRISM et LOD : benchroof = départ cosmos, commandes manuelles ; bench = départ sol historique, 10 s sans marche automatique puis 180 s à 5 km/h via Locomotion V03. Les deux conservent le profil normal Orbit, le soleil, les poses et collisions ; pas de capture automatique, pas de diagnostics GPU supplémentaires forcés ; le mode développeur normal reste inchangé. Journal RAM, observation par image après EndFrame, échantillons de compteurs existants à 1 Hz. L'ancien LOD reste disponible pour l'investigation, pas comme référence. Aucun changement de src/core, shaders, territoire ou MG2. Validation Windows/Quest en attente. Les 180 s mesurées excluent le warmup et le dernier échantillon hors fenêtre ; complete signifie durée couverte et journal sans perte, pas 72 FPS ni 250 m validés. Comparer d'abord les deux départs ; ne pas déclarer le nouvel outil fiable sur la seule compilation.

## TERR-02 — intégration
Conserver le sol plat analytique et l'intégralité du carré permanent. Dissocier les sources immuables (géométrie et matériaux partagés), les identités territoriales déterministes et les routes résidentes. Réutiliser WorldRegistry/GpuSceneCache et leurs fences de retraite ; pas de second registre, pas de SF8, pas de plafond VRAM arbitraire. Le fond continu reste visible à l'horizon et les collisions restent indépendantes de la résidence. Étudier le coût des routes caméra/ray avant de créer des pages supplémentaires ; ne pas streamer pour le seul principe de streamer une surface plane. Construire le catalogue et l'admission/éviction qui serviront ensuite aux feuillus et fruitiers. Aucun changement d'architecture ni d'assets du bâtiment. Le glitch reste une anomalie ouverte distincte.

### Acquis TERR-02
Catalogue implicite 1000 x 1000 cellules de 10 m, 250 x 250 pages logiques de 4 x 4 cellules (40 m) ; ce découpage ne remplace pas les pages physiques WorldRegistry. Identités stables par producteur/cellule/sous-route ; positions reproductibles dans la cellule, requête de pages par rectangle de demande sans balayage du continent ; empreintes et collisions restent dans PermanentTerrain. Une seule route de support, 130 triangles, géométrie/matériau identiques et cache campus existant inchangé. Le catalogue ne consomme pas un million de records et ne fabrique pas de géométrie en jeu. Publication/éviction explicites des pages demandées, différentielles par identité, paires canopy indivisibles à l'admission ; WorldRegistry est l'unique registre résident. Le producteur choisit la demande et prépare les recettes de sources partagées ; aucune portée imposée ni plafond VRAM. TERR-02 ne fabrique pas de fausse végétation pour tester le streaming, donc le chemin d'admission des plantes n'est pas encore exercé dans le produit. TERR-03 devra raccorder la demande, la préparation hors boucle et les sources de feuillus, mesurer la latence de publication, puis TERR-04 les fruitiers. Glitch XR toujours ouvert. Compilation Windows non exécutée.

## TERR-01 — invariants artistiques (intégration sol, validation en attente)
- Continent permanent carré 10 000 x 10 000 m, plat, sol le plus simple possible, bord net. Immeuble OASIS au centre, intégralement inchangé.
- Tuile de 10 x 10 m : un gros feuillu actuel et une plante fruitière existante, placement pseudo-aléatoire déterministe. Variabilité de taille actuelle si compatible MG2, sinon 12–18 m. Refuser ou réduire l'arbre chevauchant le bâtiment, aucun dégagement arbitraire.
- Rivière supprimée, navette non chargée. Soleil au-dessus le jour, lune à l'autre extrémité la nuit ; pas de soleil sous le continent. Vérifier trajectoire et azimut.
- Liberté de représentation au-delà de 100 m, pas de seuil de résidence/culling imposé ni faux relief obligatoire. Continuité visuelle et physique.
- Pas de génération territoriale concentrique en jeu. Patrimoine permanent, sources partagées, fabrication hors jeu, admission/éviction indépendantes de la superficie totale. Ne pas matérialiser deux millions de routes simultanément au démarrage.

## Ordre
TERR-00 : qualifier le nouveau benchmark.
TERR-01 : sol seul 100 km², supprimer la fixture et le chemin SF8 du runtime de production.
TERR-02 : catalogue permanent implicite, cache partagé existant, sol continu épinglé et interface de publication/éviction différentielle (intégré, qualification en attente).
TERR-03 : un feuillu par tuile, qualification indépendante.
TERR-04 : une plante fruitière par tuile, qualification indépendante.
TERR-05 : coexistence complète avec OASIS. Runs indépendants à parcours continu et identique ; ne pas utiliser de masque seulement visuel pour simuler une réduction de résidence.

Aucune limite arbitraire de VRAM ni dégradation de précision MG2. Qualification réelle sur RTX 5060 Ti 16 Go, DDR4 64 Go, Quest 3S 72 Hz. La compilation Windows n'est pas effectuée ici.
