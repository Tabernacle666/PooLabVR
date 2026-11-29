# OASIS — R0 Renaissance

**R0 : restauration intégrée ; qualification Windows/Quest à effectuer (R1).** Lire MANIFOLD.md avant tout chantier. Aucun nouveau chantier MG2 actif. LOD-25 est archivé dans PLAN_LOD25_ARCHIVE_20261129.md, non validé ; les commits et journaux restent accessibles.

## Provenance et périmètre

- Nice original : dcc5e79440b0428a335252b6c782a24531a3b228, attesté par 2f62b442. Restauration intermédiaire : ce273533, attestée par 2895dab6.
- Socle de restauration : bd52675192c7fb8c0c20c9f9f2db51f6560f3b0e (nice restauré + diagnostics et LOD sans extent). Le diff des arbres dcc5e794→bd526751 concerne seulement AppSession.cpp/h, BuildingCampus.h, SessionLaunch.h, TerrainExpansion.h, main.cpp, GraphicsDiagnostics.cpp et GraphicsRender.cpp dans src/shaders. Les fichiers géométriques centraux et shaders sont identiques au nice original.
- Retour des blobs graphiques et shaders modifiés par LOD-25 au socle bd526751 ; retrait ArchitecturalPatrimony.h et compteurs associés. BuildingSession.cpp/h = socle bd526751 + seuls hunks V03 de 247aad0e. Caméra/locomotion V03, marche continue, outils RTX, assets et historique conservés. Aucun changement de politique MG2, erreur, densité ou budget mémoire.
- LOD v2 : un départ sur sol initial effectivement publié, +Z vers campus, 5 km/h, maximum 30 s, 3 fenêtres de 10 s, pas de téléportation ni extent réel ou optique fictif ; aucun masque de scène ni head-lock diagnostique, suivi HMD normal. Le départ est choisi avant la première image, puis les collisions et le corps V03 gouvernent la marche. Pas de rattrapage par saut en cas de frame lente. La distance théorique de 41,67 m peut être réduite par collisions/pertes de focus/frame longue ; vérifier les coordonnées du journal. Projection selon le monde publié. Les anciens tests à extents ou masques ne sont pas directement comparables.
- Le protocole conserve les options de rendu de référence LOD (DLSS off, native, réflexions full, solaire adaptive). Les diagnostics sont opt-in selon les scripts existants. La mesure globale complète n'isole pas automatiquement les coûts des quatre domaines ; ne pas inventer d'attribution.

## Validation R1 (sur machine du testeur)

1. pull_compile_run.bat lod (mesure normale) puis, si nécessaire, run.bat lod verbose (instrumentation RTX).
2. Vérifier revision/exe hash, lod_version=2, extents=0, jump_windows=0, lod_walk_start, trois lod_segment_end non vides, lod_result=complete, sortie 0. Vérifier déplacement, framerate applicatif, absence de sablier, stabilité V03 ; le run peut échouer et n'est pas prévalidé.
3. Examiner p50/p95/p99 et incidents de frame time, cadence XR, coûts CPU/GPU, depth, MG2, CLAS/BLAS, TLAS, upload et VRAM, par fenêtres et coordonnées. Identifier les compteurs manquants et coûts partagés. Comparer jeu libre forêt/immeuble. Le prochain chantier R2 sera décidé par les résultats, pas par LOD-25.

**Limite de validation :** restauration contrôlée par Git et application exacte des hunks, compilation Windows/HLSL, test GPU et expérience Quest non exécutés ici. Ne pas déclarer le socle qualifié à 72 Hz avant les mesures.

**Reprise :** Lire MANIFOLD.md et PLAN_R0.md, qualifier le socle restauré avec le journal de pull_compile_run.bat lod, puis identifier la cause dominante mesurée sans réintroduire LOD-25.
