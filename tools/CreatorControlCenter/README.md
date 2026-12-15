# OASIS — Creator Control Center

**Invariant : le créateur consacre son temps à expérimenter OASIS, et non à administrer son développement.**

Application native Windows 10 x64, C# WPF, plein écran sans bordure compatible avec la VR, indépendante du moteur. Aucun service en ligne autre que Git. Branche unique `tools/creator-control-center` ; aucun changement dans main, team/*, moteur, assets ou caches.

## Dispatch

| Mandat | Zone exclusive | Responsable |
|---|---|---|
| #252 | Solution, contrats communs, composition, configuration globale, publication et .bat racine | Intégrateur |
| #253 | UI/ | Agent cockpit |
| #254 | Git/ | Agent Git |
| #255 | Execution/ | Agent exécution |
| #256 | Artifacts/ | Agent captures et logs |
| #257 | Telemetry/ | Agent télémétrie |
| #258 | MidiAudio/ | Agent MIDI/audio |

Chemins relatifs à `tools/CreatorControlCenter/`. L'intégrateur publie le squelette compilable et les interfaces C# communes en premier ; les autres agents n'écrivent que dans leur zone, sans modifier la solution ou les contrats en parallèle. Toute évolution des contrats passe par l'intégrateur. Synchronisation fast-forward, commits complets, aucun force-push. Aucun agent n'est automatiquement lancé par la création des billets. Le chantier est livré comme un seul produit ; les sous-billets ne constituent pas six applications.

## Contrats communs à figer par l'intégrateur

Les noms ci-dessous sont le contrat fonctionnel initial, pas des interfaces C# déjà implémentées.

- TeamId : nom de branche Git complet + identité stable du checkout ; TeamConfig : chemin absolu, remote/upstream attendu, profils de commandes et dossiers de captures/logs configurables. Aucun changement de checkout. Les douze équipes team/* sont visibles ; le cockpit ne se surveille pas lui-même.
- TeamSnapshot : identité, disponibilité, HEAD local/distant, avance/retard/divergence ou inconnu, dernière révision binaire vérifiée, dernière révision testée, état opérationnel, derniers commits (SHA/titre/date).
- Git : découverte, lecture, fetch, historique ; TESTÉ persiste la révision effectivement exécutée. Le runner exécute pull. Ne pas assimiler HEAD à la révision binaire.
- Execution : commande typée (Pull, Compile, Run, PullCompileRun, Stop), TeamId cible fixé au déclenchement, résultat (étape, code retour, état, identifiant session, révision réelle si connue), flux de ConsoleEvent (UTC, équipe, tâche, stream stdout/stderr/système, texte). Historique disque et mémoire bornée. Aucun appel bloquant sur le thread UI. Annulation ciblée, un travail mutateur par checkout et une session VR à la fois ; jamais tuer une autre session sans demande.
- Artifacts : dernière capture, dernier log build/runtime (chemin, heure, type, miniature) et actions CopyImage / CopyLogFile / CopyLogText / OpenFolder. Le service clipboard annonce succès/échec réel, marshaling STA si nécessaire.
- Telemetry : snapshot horodaté, métriques nullable avec unité/source, historiques bornés. Une mesure absente n'est pas zéro.
- MidiAudio : événements de commandes typées passant par le même dispatcher que l'UI ; sélection et action utilisent la même identité d'équipe. Confirmation sonore découplée de l'exécution. Apprentissage MIDI et conflit de port gérés explicitement.
- UI : consomme snapshots et événements ; aucune lecture directe de Git, aucun processus ni API matérielle dans la vue. Console toutes équipes visible, filtre facultatif, aucun changement d'équipe nécessaire pour suivre les opérations.
- Configuration : fichier JSON local hors Git (LocalAppData), écrit atomiquement ; chemins personnalisables, mappings MIDI, sélection, marqueurs testés, paramètres de télémétrie. Aucune écriture dans les dépôts utilisateurs hors actions de build/pull/run explicitement demandées.
- Threads : services asynchrones, annulation et disposal explicites, événements marshalés vers Dispatcher WPF. Pas de polling lourd ni de métriques fictives.

## Conventions vérifiées sur team/audio

`git pull --ff-only` puis `pull_compile_run.bat` sans argument. Ce .bat appelle LaunchSession.ps1 -Build, pas Git. Run seul : `run.bat` sans argument. Build.ps1 -Target all compile dans build/bin/Release et écrit logs/OASIS-build_*.log. RunSession.ps1 vérifie OASIS.session-revision.json et le SHA256 de OASIS.exe ; compilation seule doit respecter ce contrat, sans falsifier une révision. Les autres branches peuvent diverger : détecter et configurer, ne pas présumer. Aucun argument beta/sun/night obligatoire.

## Réception unique

Depuis Windows 10 réel : démarrer par un .bat, détecter les checkouts, choisir une équipe, pull/build/run, voir flux multi-équipes, comparer métriques au gestionnaire des tâches, marquer révision testée, copier véritable capture et log dans ChatGPT, piloter au MK2 sous casque. Valider échecs de build et Git, conflit MIDI éventuel, collage de fichier selon navigateur (copie texte en secours). Aucun faux état VR prête ou upload réussi. Livraison avec publication autonome et instructions minimales ; compilation CI utile mais ne remplace pas l'essai matériel. Ne pas multiplier les tests et rapports au détriment de la réalisation.


## Première version implantée
Lancer `creator_control.bat` depuis un checkout séparé de cette branche. .NET 10 SDK x64 requis pour la première publication locale ; l'exécutable publié est autonome. `creator_control.bat build` republique après pull. Aucun build du moteur n'est effectué par ce .bat.
La configuration est dans %LOCALAPPDATA%\OASIS\CreatorControlCenter\settings.json. La racine par défaut D:\GITLINK est configurable. Les dossiers de capture et log peuvent être renseignés pour chaque équipe. F11 alterne fenêtre et plein écran. MIDI : ouvrir le panneau MIDI, choisir une action, cliquer Apprendre et presser un pad ; les notes réelles sont enregistrées. Libérer le port si le labo audio doit l'utiliser. Les quatre palettes sont disponibles immédiatement. Les courbes mesurent PDH et NVML, sans processus nvidia-smi périodique.
Attention : le lanceur team/moteur actuel peut faire un reset --keep si divergence. Le cockpit utilise donc pour cette équipe pull --ff-only + Build.ps1 + run.bat, avec contrôle de la provenance. Pour les onze autres, le lanceur combiné effectue déjà son pull. Le code est à valider sous Windows et en VR ; ne pas assimiler publication source à validation matérielle.
