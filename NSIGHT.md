# OASIS — Nsight : baseline reproductible

## One-click (nice run)

Double-cliquer `nsight.bat` : UAC administrateur (exigence NVIDIA), pull ff-only, détection/installation MSI NVIDIA Systems signée si absente, compilation, capture LOD, export, journal compact, commit local automatique uniquement. Vérifier et pousser manuellement dans GitHub Desktop. Aucun push ni demande interactive d'identifiants par le lanceur ; si le pull nécessite une authentification, effectuer le fetch/pull dans Desktop. Graphics est installé si absent après la capture, en best effort. Aucun changement de TDR, pilote ou whitelist Aftermath. Pas de redémarrage forcé. `nsight.bat lod nobuild` conserve le contrôle de provenance de l'exécutable. En cas de blocage MSI/UAC, le script signale l'erreur sans simuler de capture. Les MSI sont conservés dans `.oasis-local/nsight-install`. Windows réel non testé.

## Référence et qualification

[Nsight Systems](https://developer.nvidia.com/nsight-systems/get-started) et [Nsight Graphics](https://developer.nvidia.com/nsight-graphics) : installateurs MSI officiels, signature Authenticode NVIDIA obligatoire. Le CLI Windows nécessite les droits administrateur. Aucun changement de pilote.

1. `pull_compile_run.bat lod` : référence sans instrumentation, mêmes paramètres, cache et configuration Quest. Après le commit local des diagnostics, compiler le même code si le contrôle d'identité du lanceur le demande (ne pas masquer ce contrôle).
2. `nsight.bat lod build` : pull fast-forward et compilation, puis capture. Si l'exécutable correspond déjà au HEAD, `nsight.bat lod nobuild` suffit. Le lanceur refuse un profiler absent ; si besoin `set "OASIS_NSYS_EXE=C:\chemin\nsys.exe"`. Ne pas comparer des versions moteur différentes.
3. Option séparée : `set OASIS_NSYS_GPU_METRICS=1` puis lancer la capture pour ajouter des compteurs matériels à 1 kHz. `set OASIS_NSYS_GPU_METRICS=` pour revenir au profil standard. Disponibilité/permissions dépendantes du pilote ; aucun fallback silencieux.

Les options sont détectées via `nsys profile --help` sur la version installée, et la version via `nsys --version`. Les options absentes sont consignées, jamais passées au CLI. Les traces DX12/WDDM restent demandées ; les autres sources dépendent des capacités annoncées. Le mode WDDM étendu est privilégié, avec `--wddm-memory-trace=false` si disponible (NVIDIA documente l'incompatibilité des deux modes). Les fichiers d'aide/version restent locaux et les omissions figurent dans le résumé.

Trace du lancement jusqu'à la sortie : API DX12 et OpenXR, annotations disponibles, queues GPU par batch, attentes de fences, WDDM (mémoire et scheduling), NVTX si l'application ou ses bibliothèques en émettent. Le code moteur de nice run n'est pas modifié. Aucun nouveau marqueur NVTX natif ou SDK Aftermath n'est ajouté dans ce commit. Un profil instrumenté peut modifier les timings ; ne pas remplacer le benchmark normal par celui-ci.

## Fichiers

Dans diagnostics/sessions/<session>/ : OASIS.log et session.json (révision, SHA256 exe, version et arguments Nsight, statut, taille et SHA256 de la trace). Dans nsight/ : OASIS.nsys-rep, OASIS.sqlite si export réussi, sorties du profiler, GPU/pilote avant lancement. Les fichiers lourds ne sont pas commités. Le code de sortie du profiler n'est pas le code de sortie de l'application. Un rapport présent n'est pas une preuve de collecte complète : vérifier les pistes et warnings dans le GUI. En cas d'échec CLI, consulter profile.stderr.txt ; aucune relance automatique sans profiler.

## Maîtriser les trois outils

- **Systems** : ouvrir le .nsys-rep, suivre CPU/render/worker, queues Direct/Compute/Copy, fences, xrWaitFrame/xrEndFrame, WDDM allocations/transferts/budgets, changements de contexte. Comparer démarrage, première image, mouvement et arrêt sur le journal OASIS. Contrôler si les pistes existent, la durée GPU et les gaps, les attentes CPU et la concurrence. Export SQLite pour analyse hors GUI ; schéma dépend de la version. [Guide](https://docs.nvidia.com/nsight-systems/UserGuide/).
- **Graphics / GPU Trace** : lancer OASIS.exe depuis build/bin/Release (working directory identique), arguments --interactive --diagnostic avec chemin local distinct, variable OASIS_SESSION_MODE=lod, cache OASIS_BAKE_CACHE identique. Capture courte d'un passage représentatif, séparée de Systems ; analyser saturation GPU, unités, barrières, passes et dispatches. Préserver le fichier .ngfx-gputrace produit selon la version. [Guide](https://docs.nvidia.com/nsight-graphics/UserGuide/gpu-trace-overview.html).
- **Aftermath** : avant le premier lancement, ouvrir GPU Crash Dump Monitor, mode Whitelist pour OASIS.exe, choisir un dossier local (par exemple .oasis-local/aftermath), activer la collecte des crash dumps. Faire un run distinct avec call stack capturing si nécessaire (surcoût). En cas de DEVICE_HUNG/REMOVED, conserver .nv-gpudmp, les éventuels fichiers .nvdbg, le journal, le binaire et les shaders exacts ; inspecter dans Nsight Graphics. Ne pas provoquer de TDR sur le moteur de référence. La validation d'un dump réel reste à faire ; les shaders de production sont stripés, la résolution symbolique est donc limitée. Intégration SDK et symboles optionnels à étudier séparément avant modification moteur. [Guide](https://docs.nvidia.com/nsight-graphics/UserGuide/gpu-crash-dump-setting-up.html).

Ne pas empiler les captures lourdes ; mesurer leur overhead. Ne pas modifier la densité, le seuil MG2, les queues ni la résidence pour obtenir une capture. Avant PATRIMOINE, conserver le run normal et le rapport Systems et vérifier les pistes nécessaires. Avant RESIDENCE, étudier les sources NVIDIA RTXMG/vk_lod_clusters comme prévu.
