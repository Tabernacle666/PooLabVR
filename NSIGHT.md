# OASIS — qualification Nsight passive, session complète

Double-cliquer nsight.bat depuis le bureau normal (non administrateur). Pull fast-forward, détection/installation Systems si nécessaire, compilation et lancement direct OASIS. Seul le collecteur demande l'élévation UAC. Aucun push automatique, aucun changement moteur/shaders/pilote.

## Durée et référence

Baseline LOD23 : diagnostics/sessions/20261128-030110-138-lod-15220/session.json, début nominal du dossier 03:01:10.138 et fin enregistrée 03:04:17.455, soit 187,317 s entre ces deux repères (pas une mesure exacte du chargement). Le code nice run src/app/SessionLaunch.h définit warmup 6 s + 5 blocs × 4 segments × 4 s = 86 s. AppSession.cpp écrit lod_result=complete et 20 lod_segment_end en fin de benchmark ; le journal LOD est tamponné en RAM, donc pas une jauge live fiable.

La collecte WDDM est system-wide selon NVIDIA. nsys profile cible uniquement un petit processus PowerShell sentinelle, qui signale son lancement et attend application.done. Le vrai OASIS est démarré normalement par RunSession, indépendamment du profiler, après la confirmation sentinelle. Aucun DX12/OpenXR/NVTX injecté dans OASIS. CPU sampling et context switches désactivés explicitement. Fin de collecte à la sortie du moteur via stop-on-exit=true du processus sentinelle. Le compteur console indique le temps réellement écoulé, sans inventer un pourcentage ni une phase. Le délai préflight de 60 s concerne uniquement la disponibilité du collecteur, pas le démarrage OASIS.

La limite de sécurité de 300 s concerne uniquement la collecte, car NVIDIA ne supporte pas officiellement les sessions plus longues ; elle laisse 113 s de marge sur la référence mesurée et ne termine jamais OASIS. Si atteinte, rapport partiel explicite, pas de qualification complète, pas de relance. Le watchdog de démarrage de nice run (900 s sans progrès) reste intact.

Qualification = code application 0, code profiler 0, rapport non vide, sentinelle prête avant lancement, fin de collecte après sortie, journal LOD complet et 20 segments non vides. Un échec du profiler ne bloque pas le lancement normal. Les horodatages sont sauvegardés. Aucun export SQLite automatique ; nsys survey si disponible extrait un texte compact du rapport existant (sans export SQLite), conservé dans le résumé local et le commit. Les gros rapports restent hors Git. Le temps de génération du rapport est distinct du temps OASIS. Documentation : https://docs.nvidia.com/nsight-systems/UserGuide/ (WDDM system-wide, stop-on-exit, survey, limite de cinq minutes).

Windows réel non testé. Cette observation WDDM ne fournit pas encore les appels DX12/OpenXR détaillés ni les marqueurs Aftermath. Ne pas confondre capture réussie et validation moteur ; comparer le benchmark normal.
