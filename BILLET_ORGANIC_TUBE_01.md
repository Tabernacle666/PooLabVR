# ORGANIC-TUBE-01 — Déchirure de la nuit noire

Mandat créateur du 2 décembre 2026. Un seul commit d'implémentation cohérent sur main, après lecture de la doctrine LEAN, du parfait assistant au créateur et des sources. Invariant : l'expérience audiovisuelle et interactive du joueur. Ne pas ouvrir de chantier de moteur de portails généraliste.

## Expérience demandée

- Exclusivement pour ce premier essai : `run.bat beta night` / `pull_compile_run.bat beta night`.
- À 30 m de la façade d'OASIS, côté forêt accessible depuis le spawn BETA, une déchirure circulaire de l'espace, verticale. Le flanc ne montre que la tranche du cerceau luminescent, visible dans le noir ; de face l'ouverture montre réellement le cordon V18.2 dans le sens visuellement privilégié. Pas de disque opaque, vidéo, texture plate, tourbillon générique, panneau ou indication de mission.
- Implantation déterministe sur sol praticable, sans arbre dans le passage. Distance mesurée depuis la façade et non le centre du logo. Diamètre et largeur du bord relèvent du codeur (proposition : ouverture 3 m, bord fin), position journalisée ; ne pas ajouter de détour ni déplacer le spawn, le Big Red ou la navette. Aucun arc narratif supplémentaire.
- Franchir physiquement l'ouverture à pied transporte dans le tube sans écran de chargement ni coupure artificielle. L'aperçu et l'intérieur partagent la même transformation et phase temporelle : pas de saut de direction, d'échelle, de motif ou de couleur au seuil. Rendu stéréo avec parallaxe réelle, occulté correctement par les arbres/objets au premier plan. La tranche n'affiche pas le contenu hors de l'ouverture.
- Une fois dedans, aucun portail retour, aucune extrémité, même en revenant en arrière : domaine procédural non borné dans les deux sens longitudinaux. Ne pas téléporter périodiquement à l'origine ni recycler visiblement un tronçon. L'avancement suit le cordon sinueux (repère curviligne continu, corps maintenu dans le volume navigable sans contraindre la tête ; gérer marche arrière, rotation, suivi HMD). Aucune animation de locomotion forcée.
- MENU gauche : une pression dans le tube fait respawn au `BetaSpawn(*building)` devant OASIS. Deux pressions rapides quittent l'application comme aujourd'hui, y compris lorsque la première vient de faire respawn. Hors tube, ne pas changer la fonction existante du simple MENU. Réutiliser l'action `actions.quit` et le même `menuClick` de `AppSession.cpp` (fenêtre existante de 2 secondes), sans réinitialiser ce dernier lors du retour. Double pression prioritaire, pas de double action par bouton maintenu. Pas de redémarrage OpenXR, ni de restauration du monde initial ; conserver l'état de la session.
- Si les véhicules ne sont pas compatibles avec le passage dans ce premier commit, ne pas les aspirer ni les téléporter : passage piéton, sans inventer de conduite dans le tube. Ce point est une limite de périmètre proposée, pas un besoin narratif.

## Source autoritaire / sens de navigation

Archives immuables dans [heritage/OrganicTube_V18_2](heritage/OrganicTube_V18_2/README.md), commit `239867fb8858da03336201d6eec4f51309d483af`. Le GLSL est l'original approuvé ; le HLSL est le port VR historique avec rayons par œil et panneau propre au visualiseur. Travailler sur une copie d'intégration, ne pas importer ce panneau ni modifier les archives.

La note créateur est essentielle : la marche était fabuleuse dans un sens seulement. Sens privilégié à reproduire : vers -Z shader, à contre-courant de l'onde, non le +Z de la caméra Shadertoy d'origine. `phaseOnde(z)=1.38*z-1.35*t` confirme une vitesse de propagation +0.978 unité/s. Initialiser au centre `C(0)=(axeRepos(0),0)`, orienter le corps selon `normalize(C(-3)-C(0))` (ou tangente négative locale). Transformer le repère du seuil vers ce repère intérieur : avancer physiquement à travers l'ouverture continue vers -Z shader. Ne pas forcer la tête à regarder dans ce sens, ne pas inverser l'éclairage ou l'onde pour obtenir l'effet. Le souvenir visuel du créateur prime sur la seule déduction mathématique. Vérifier les deux sens en VR ; le ratio de fréquences dépend de la vitesse, pas de valeur fixe garantie.

Initialiser les constantes HLSL d'après les defines du GLSL V18.2 : Behaviour0=(1.35,.18,.052,3.8), Behaviour1=(1.55,2,.75,.40), cinq couples RGB/part + opacité min/max lus exactement dans le GLSL. `FrameInfo.w>0.5` active le rendu du tube historique ; `FrameInfo.z=0` désactive le panneau/reticule du visualiseur. Vérifier convention de couleur et gamma pour la cible OASIS, sans double tone mapping. Conserver la péristaltique, les cellules, pigments, transparence, caustiques et fog ; aucun nouveau choix esthétique.

## Intégration LEAN

1. Une instance de portail, une route de rendu procédurale V18.2 partagée par aperçu et intérieur ; stencil/depth/masque d'ouverture ou équivalent éprouvé dans DX12. N'évaluer le shader coûteux que pour les pixels réellement visibles de l'ouverture, aucun render-to-texture plein écran permanent ni rendu récursif. Préparer PSO et constantes avant le franchissement, pas de compilation au seuil.
2. État de session extérieur / tube, transition unique sur franchissement réel du plan dans le disque, pas déclenchée par proximité ni par mouvement de tête seul. Conserver continuité 6DoF, repère des mains et locomotion ; utiliser les poses et tangentes OpenXR par œil, une seule phase/position du corps commune. Le retour réancre proprement le corps au spawn BETA existant et invalide les historiques temporels si nécessaire.
3. Dans le tube, ne pas soumettre inutilement forêt, bâtiment, météo, ombres ou ray queries du monde extérieur ; ne pas détruire leurs états. Budget mémoire/streaming selon architecture existante. Le tube est analytique, non une forêt de meshlets ni un nouveau monde PhysX. Aucun chargement d'un second moteur, aucune dépendance nouvelle.
4. Respecter la cadence cible 72 Hz sur Quest 3S / RTX 5060 Ti. Le shader historique comporte jusqu'à 144 pas primaires, 8 raffinements et 6 échantillons fog avec recherche de source : le coût réel VR n'est pas présumé faible. Mesurer aperçu et plein écran, optimiser le travail redondant sans supprimer la signature visuelle ; pas de 36 Hz déclaré acceptable. Ne pas modifier les autres modes ni les chantiers en cours.

## Critères d'acceptation / test

```bat
pull_compile_run.bat beta night
```

- Trouver le cerceau à 30 m de la façade ; vérifier tranche, face, occlusion et parallaxe en se déplaçant latéralement.
- Traverser à pied : continuité visuelle, spawn orienté -Z, marche dans le sens privilégié, puis demi-tour, marche arrière et déplacement prolongé dans chaque sens sans extrémité ni sortie accidentelle. Vérifier tête 6DoF et absence de traversée de paroi due à la courbure.
- MENU une fois : devant OASIS, même nuit et état des véhicules. Rentrer à nouveau ; MENU deux fois dans la fenêtre historique : quitter. Tester également double MENU extérieur et BETA ordinaire.
- Compilation Windows, shaders et télémétrie GPU (aperçu visible/masqué, tube), journaliser position du portail, entrée/sortie, direction et frametime sans spam par image. Le retour visuel du créateur est indispensable pour valider la fidélité V18.2.

Livrer en un commit d'implémentation sur main si les validations disponibles le permettent. Mentionner explicitement toute limitation ou test non exécuté ; ne pas marquer le patrimoine intégré avant validation. Hors périmètre : portail permanent dans BETA normale, fréquence de la nuit noire naturelle, scénario, récompense, sortie physique, nouvelles capacités ORBIT, modification des sources archivées.
