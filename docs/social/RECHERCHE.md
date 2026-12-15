# SOCIAL — Recherche vivante
État initial : 2026-12-15. À lire avant chaque intervention, enrichir seulement quand une contrainte, preuve, technique ou décision change. Ne pas faire de ce fichier un backlog : les mandats sont #259–#264. Le résultat perceptif prime sur l'implémentation.

## Sources consultées et décisions provisoires
| Sujet | Source primaire | Conséquence |
|---|---|---|
| Agents sociaux | Park et al., UIST 2023, https://arxiv.org/abs/2304.03442 | Observations, mémoire, planification et réflexion permettent des comportements émergents; adapter, ne pas copier une architecture cloud. |
| LLM local | https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md et https://github.com/ggml-org/llama.cpp/blob/master/tools/completion/README.md | GGUF, CPU, nombre de threads, priorité, cache de prompt, sortie structurée. Une instance résidente, pas un modèle par PNJ. |
| Modèle de départ | https://huggingface.co/Qwen/Qwen3-0.6B et https://huggingface.co/Qwen/Qwen3-1.7B | Candidats multilingues compacts quantifiés, sans mode reasoning pour les répliques. Comparer pertinence et coût sur la machine réelle; aucune présomption de meilleur modèle ni débit garanti. |
| Capture | https://learn.microsoft.com/en-us/windows/win32/coreaudio/wasapi | Endpoint capture Windows partagé, sélection Quest Link; disponibilité et routage à vérifier. |
| ASR | https://github.com/ggml-org/whisper.cpp | CPU, VAD et exemple de streaming. Candidat Whisper tiny/base multilingue, qualité du français québécois à tester. |
| TTS | https://github.com/OHF-Voice/piper1-gpl et https://github.com/OHF-Voice/piper1-gpl/blob/main/docs/VOICES.md | Voix locales; GPLv3 pour le moteur actuel, licences individuelles des voix à vérifier. Ne pas intégrer ou distribuer sans analyse des obligations. Comparer solutions compatibles avec le produit commercial. |
| Génération contrainte | https://github.com/mxgmn/WaveFunctionCollapse | Inspiration propagation/entropie et choix pondéré. Pas une simulation quantique; contraintes familiales sur graphe plutôt que tuiles spatiales. Prévoir retour arrière local. |

## État de la preuve
Faits : interfaces et méthodes existent dans les références; Legacy possède AppSession, WorldRegistry, Jobs, AudioClip, GhostWorkers, Animation, XR. Leur intégration effective reste à auditer en #259. Hypothèses : un seul thread de calcul LLM peut suffire en phase 1; 0.6B ou 1.7B suffisent peut-être aux réactions brèves. À mesurer sur CPU 6c/12t, 64 Go DDR4, RTX 5060 Ti 16 Go, Quest 3S 72 Hz; aucune mesure locale réalisée. 13.89 ms par image à 72 Hz; les tâches sociales ne doivent pas imposer de synchronisation ni saturation du chemin critique. CPU-only pour l'inférence initiale; ne pas transformer ce choix en invariant éternel.
Mémoire brute des poids à 4 bits : 0.6B ~0.30 Go, 1.7B ~0.85 Go, avant métadonnées, quantification réelle, KV, buffers, ASR et TTS. Débit dépend de CPU et DDR4. Un thread ne garantit pas l'absence de contention mémoire ou thermique.
Comparer génération, préfill, mémoire, délai parole->voix, qualité et P95/P99 frame avec scène native. Tester silence, surprise, témoin distant, phrases québécoises, joueur parti, plusieurs PNJ, événements non verbaux. Préférer un changement causal éprouvé à une accumulation de limites arbitraires.

## Contrat de veille
Si qualité insuffisante : chercher comparatifs et modèles actuels, essayer un autre modèle ou prompt compact. Si CPU/DDR4 perturbe VR : profiler contention, placement, quantification, priorité, préfill, caches avant de mutiler l'expérience. Si voix artificielle : chercher modèles et licences adaptés aux âges et langues. Si comportement incohérent : examiner la perception, les contraintes, les mémoires et les préconditions plutôt que gonfler le modèle. À chaque nouvelle preuve consigner date, URL/version, faits, mesures, hypothèses, choix et inconnues. Épingler révisions et empreintes avant distribution; ne pas prétendre que les candidats sont les plus récents. Aucun téléchargement automatique ni service réseau imposé. Pas de données personnelles réelles dans les personas.
