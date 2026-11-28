# OASIS — PLAN RTX : investigation du Heisenbug et instrumentation opt-in

**Chantier actif. Statut : plan à intégrer.** Un seul commit d'intégration cohérent sur main, puis diagnostic Windows. Ce document remplace les anciens plans de chantier et le protocole NSIGHT.md. Ne pas entreprendre une nouvelle refonte LOD/MG2 dans ce chantier.

## 1. Référence et faits

- Nice run : [2f62b442](https://github.com/Tabernacle666/PooLabVR/commit/2f62b442ad9fa21e57cd445dd0f28f6b65a64e5c), restauré par [ce273533](https://github.com/Tabernacle666/PooLabVR/commit/ce27353333737f37502e318449ba0d692b83f407). Les runs normaux sont déjà validés par le testeur. Binaire RESTORE SHA256 45AA1686CDF58267C7EBEE87E8AD96BC9AB4C319B18E4F7727E088F6649368A2. [Journal LOD réussi](diagnostics/sessions/20261128-154342-937-lod-22948/OASIS.log).
- [013d8a08 — SF8](https://github.com/Tabernacle666/PooLabVR/commit/013d8a08e427cb1d69c5518100bd7fccbd6e16be) : DRED forcé, noms des listes/queues, lectures non bloquantes des fences, journal des soumissions. [f817ec54 — Heisenbug](https://github.com/Tabernacle666/PooLabVR/commit/f817ec54a38d920c5d40bd02fa57d055019956d4) : cosmos réussi après ajout de diagnostics ; pas de correction causale prouvée.
- [36ea23d3 — WDDM](https://github.com/Tabernacle666/PooLabVR/commit/36ea23d31c009c3f2f44eeb9a4c63b1b2fc7f65e) et [90205e5e — Blackwell 100 Hz](https://github.com/Tabernacle666/PooLabVR/commit/90205e5e51cc039b3c29291073b8c8077dd0b635) : même exécutable, 16 images soumises puis DEVICE_HUNG 0x887A0006, fail-fast 0xC0000409 dans RuntimeIPCServiceClient_64.dll au même offset. Aucun segment LOD terminé. Les premières images sont comparables au run normal ; le hang existait avant ces outils. Ni WDDM ni l'accumulation de fences ne sont des causes nécessaires démontrées.
- Les mesures externes peuvent déplacer la fenêtre de manifestation du défaut. Conserver les deux modes Nsight déjà fonctionnels comme moyens de reproduction, sans les cumuler ni imposer leur réussite pour lancer OASIS. Une exécution réussie ne prouve pas la disparition du défaut.

## 2. Interface définitive

| Commande | Effet |
|---|---|
| pull_compile_run.bat lod | Inchangé : pull ff-only, compilation et LOD normal. |
| pull_compile_run.bat lod verbose | Même parcours, avec investigation RTX opt-in. |
| run.bat lod verbose | Exécutable local, même vérification de provenance, LOD instrumenté. |
| run.bat verbose | Cosmos instrumenté, mode par défaut de run.bat. |
| pull_compile_run.bat verbose | Cosmos instrumenté avec pull et compilation. |
| run.bat lod | Aucun nouveau collecteur. Comportement historique. |

Deux arguments sont parfaitement possibles en batch Windows. run.bat utilise déjà son deuxième argument comme OASIS_DEPTH_MODE : reconnaître le mot réservé verbose séparément, conserver les valeurs historiques et leur effet, refuser les combinaisons inconnues explicitement. Ne jamais passer verbose dans OASIS_DEPTH_MODE. Ne pas modifier l'environnement global ; propager un switch PowerShell -VerboseRtx (pas le paramètre commun -Verbose). Les autres modes existants restent compatibles. nsight.bat devient une entrée de compatibilité des profils Nsight, pas un second système de session.

Le profil par défaut de verbose est **léger : NVML + conservation des diagnostics natifs existants + récupération des preuves de crash disponibles**. Choix avancé, uniquement si demandé : variable locale OASIS_RTX_PROFILE=nvml|aftermath|nsight-wddm|nsight-metrics. Chaque profil est indépendant ; pas d'empilement automatique. Documenter la préparation initiale des outils, sans réinstallation à chaque run. Aucun push automatique, aucun identifiant Git interactif. Le testeur publie son commit local via GitHub Desktop.

## 3. Intégration ordonnée

| Billet | Statut | Opération et critère |
|---|---|---|
| RTX-01 Interface | À faire | Auditer les deux .bat et RunSession.ps1, factoriser le parseur, préserver les modes et OASIS_DEPTH_MODE. Réutiliser le lancement normal, les arguments, le cache, le journal, le contrôle SHA de l'exe et le commit local. Tester la matrice des arguments sans lancer le moteur. |
| RTX-02 NVML | À faire | Collecteur externe, indépendant, non injecté, priorité normale ou basse. Découverte de l'adaptateur par UUID/PCI ; lecture NVML ou nvidia-smi persistant à cadence initiale 1 Hz : GPU/mémoire, VRAM, puissance, fréquences, température, P-state, PCIe si supporté, motifs de limitation si disponibles. Éviter un nouveau processus par échantillon. Mesurer coût du collecteur et intervalle réel ; distinguer métrique indisponible de zéro. Données GPU globales, non attribution par processus. |
| RTX-03 DRED / crash | Existant partiel | Auditer Graphics.cpp::DumpRemovedDevice, GraphicsSetup, GraphicsRender et les 128 premières tentatives XR. DRED est déjà activé dans nice run ; ne pas le réactiver par un second dispositif. Récupérer journal, événements Windows Application Error/WER et événements pilote/display accessibles, motif DXGI et dumps existants. Comprendre pourquoi aucun dred_begin dans les captures fautives avant de proposer un point de collecte. L'échec du runtime Meta peut précéder ou interrompre la collecte : aucune attribution causale automatique. |
| RTX-04 Aftermath | À faire | Vérifier la compatibilité RTX 5060 Ti / pilote / SDK / DX12 et les conditions NVIDIA. Préparer un profil séparé Crash Dump Monitor, whitelist OASIS.exe uniquement, dossier de session, conserver .nv-gpudmp / .nvdbg, provenance des shaders et exe. Ne pas modifier TDR, pilote, registre global, runtime Meta ou déclencher un crash artificiel. Préférer la collecte externe ; si SDK natif nécessaire, établir un mandat séparé avec option runtime et coût mesuré. Pas de réécriture du rendu. |
| RTX-05 Nsight | Collecteurs fonctionnels, runs incomplets | Réutiliser la sentinelle et l'observation system-wide existantes, profils WDDM et GPU metrics séparés. Conserver le run de reproduction entier et la limite de sécurité du collecteur documentée, jamais une limite du moteur. Export sélectif uniquement après la sortie. Vérifier couverture des valeurs, pas seulement durée du conteneur : dernier échantillon 94,23 s sur 111,48 s de rapport Blackwell. |
| RTX-06 Corrélation | À faire | Un identifiant de session, UTC et horloge monotone, PID OASIS, version outils/pilote/Meta, SHA exécutable/shaders, profil et fréquence effective. Début avant création du processus, arrêt à sa sortie ; compteur réel, pas un pourcentage fictif. Préserver les données partielles en cas de hang, déclarer toute lacune. Réunir dans le résumé les premiers rendus, dernières soumissions, chronologie des fences/générations et GPU removal. |
| RTX-07 Audit Heisenbug | À faire | Lire sans modifier le code des pools de frames, allocateurs de commandes, descripteurs, ressources et générations MG2, publications raster/DXR, PTLAS/TLAS/BLAS, files Direct/Compute/Copy et producteur, swapchains XR et retrait des ressources. Rechercher la frontière des 16 images rendues : ne pas supposer qu'un pool de 16 existe. Pour chaque invariant, identifier propriétaire, durée de vie, fence de dernière utilisation et consommateur ; confronter les deux traces fautives au run RESTORE. Étudier priorité/préemption et contrat XR. Distinguer preuve, hypothèse et test discriminant. |
| RTX-08 Qualification | À faire | Parser nativement tous les scripts PowerShell modifiés, vérifier la matrice CLI et l'identité des sources/shaders/paramètres de référence ; aucun succès Windows annoncé avant exécution réelle. Vérifier la télémétrie par le premier run verbose, qu'il réussisse ou reproduise le hang. Pas de cinquième run normal exigé. |

## 4. Règles d'observation et livrables

- Démarrage à la création du processus, observation du chargement, des 86 s de LOD (6 s warmup + 5 × 16 s), puis fermeture. Référence complète RESTORE environ 184 s ; Heisenbug cosmos n'est pas le même scénario. Ne pas arrêter la mesure à 30 s. NVML suit la vie réelle du processus ; les limites propres à Nsight doivent rester explicites et signaler une couverture partielle. Aucun watchdog moteur ajouté.
- Les collecteurs ne sont pas des dépendances du rendu : pas de fence, GPU wait, changement de priorités moteur, instrumentation par image non bornée, disque synchrone sur le render thread, déplacement du benchmark, quota VRAM, changement artistique ou cache réinitialisé. Si un outil manque ou échoue, OASIS peut continuer ; diagnostic marqué indisponible, jamais présenté comme un succès.
- Un dossier diagnostics/sessions/<session>/ : OASIS.log, session.json, rtx-summary.log, séries de télémétrie compactes. Les captures/dumps/SQLite lourds restent locaux et ne sont jamais ajoutés au commit. L'extraction lourde se fait après l'exécution. Enregistrer séparément code moteur et code collecteur. Aucune relance automatique.
- Qualification distincte : moteur complet (LOD 20 segments et lod_result=complete), mesure complète, crash exploitable. Un hang reproduit avec une preuve utile est un succès d'investigation, pas un succès moteur. Ne pas optimiser le rendu pour obtenir une belle trace.
- Avant toute correction de production : identifier un invariant violé ou une hypothèse testable, montrer les sources et les événements concordants. Une intervention moteur ultérieure nécessite un mandat distinct.

## 5. Références de travail

NVIDIA [NVML](https://developer.nvidia.com/management-library-nvml), [Nsight Systems](https://docs.nvidia.com/nsight-systems/UserGuide/), [Aftermath SDK](https://developer.nvidia.com/nsight-aftermath), [GPU Crash Dump Monitor](https://docs.nvidia.com/nsight-graphics/UserGuide/gpu-crash-dump-setting-up.html), Microsoft [DRED](https://learn.microsoft.com/en-us/windows/win32/direct3d12/use-dred), [résidence D3D12](https://learn.microsoft.com/en-us/windows/win32/direct3d12/residency), Khronos [OpenXR](https://registry.khronos.org/OpenXR/specs/1.1/html/xrspec.html). Vérifier les versions et interfaces réellement installées avant implémentation.

Les anciens chantiers restent consultables dans l'historique Git à la révision 90205e5e51cc039b3c29291073b8c8077dd0b635. Leur retrait de l'arbre courant n'est ni une suppression des assets ni une réécriture de l'historique.
