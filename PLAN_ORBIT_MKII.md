# PHOSPHOR ORBIT MK II — ORBIT-01 / coquille interactive

Base: 62861bdc97f24f10793f47ec71abafb0de6cc557 (VEH-03B conservé). Mandat: tester la forme, pas recalibrer BETA.
- PERFORMANCE / GRAPHICS / WEATHER / EDITOR, trois niveaux (RETOUR est une ligne).
- SELECT + grip + stick circulaire; Stick.Click entre / RETOUR remonte. Un clic pendant toute saisie Orbit est consommé, hors saisie comportement existant.
- AUX existant: saisir une fois pour avancer A/B/C selon le contexte. Lettre procédurale rétroéclairée en couleur de coque. Pas de GLB à régénérer.
- ADJUST et S: brouillons RAM isolés, crans historiques et repères usine/custom, snap traversant. S haut mémorise le repère de démonstration; bas l'efface. Aucun nouveau paramètre live ni écriture du profil de réglages.
- COLOR et accès Édifice/Plâtrier historiques préservés. Le profil et les valeurs BETA existants restent chargés par les chemins d'origine.
- Vue centrale A contextuelle, B explicative ou graphique selon le contexte, C graphique pour les fonctions graphiques. Variantes dédiées: DLSS, transmission fog, altitude fog, lune, anticrénelage, angle du lobe, vagues. Courbes DEMO non télémétriques. Tachymètre historique dans PERFORMANCE. FPS réel existant et MS MOY = 1000/FPS mesuré sur fenêtre, pas frametime individuel.
- Les 26 paramètres existants figurent dans le catalogue; les autres entrées sont des maquettes. Toutes les plages de démonstration ne sont pas les plages runtime (DLSS en particulier).
- Droite réservée aux états appliqués, et en EDITOR aux identités / coordonnées. Non connecté à ce stade.
- Prochaine phase, seulement après approbation créateur: raccorder les setters existants, les repères/profils et la droite contextuelle, puis l'historique réel, les nouveaux paramètres et l'inspection. Pas de nouvelle fonctionnalité world ici.

## Validation BETA
Lancer la commande BETA habituelle après pull/compile. Vérifier la lisibilité en casque, les quatre racines, RETOUR, toutes les lignes y compris la neuvième dans MEMBRANE, l'absence de noclip et d'équipement accidentel, AUX A/B/C et cinq couleurs, ADJUST + S + snap sur brouillons, et COLOR / pages historiques. Vérifier qu'un changement de brouillon ne modifie ni le monde ni le profil. La compilation Windows et le test XR restent à exécuter.

## ORBIT-02 — approuvé, raccordement historique
- Les 26 OrbitFeature sont pilotés par les setters, plages, crans, valeurs usine et clés de profil historiques, sans changement de valeurs au démarrage. Les entrées hors contexte sont inactives.
- Courbes temporelles réelles: intervalle QPC des images soumises (pas cadence physique du casque), temps CPU de Graphics.Render (pas GPU), maxima par fenêtre ~250 ms, 80 points, marqueur de demande de réglage; seuils cible et demi-cadence. Météo: intensité physique, vitesse du vent, rayon audio, transmission fog; VRAM et nombre de routes CPU. Aucun nouveau readback GPU.
- EDITOR: coordonnées de la tête, accès direct aux pages Building/Plaster historiques par clic sur une feuille. Asset/transform/matériau universels, nouvelles consignes météo/audio/ciel et statistiques GPU/visibilité indisponibles restent à connecter; pas de faux slider actif. Les pictogrammes théoriques sont distincts des graphes mesurés.
- Test BETA: vérifier les valeurs existantes au démarrage, régler puis mémoriser une valeur et relancer, tester snap/ON-OFF/pluie-neige, graphe réel, DLSS selon disponibilité, AUX et navigation. Compilation Windows/XR non réalisée côté agent.

## ORBIT-03 — extensions météo/audio live
- CYCLE: vitesse de l'enveloppe météo 25–400%, 100% conserve le cycle historique (déjà cinq fois ralenti). Horloge intégrée sans saut de phase; ne change pas les autres horloges.
- VOLUME VENT / PLUIE: 0–100%, gain linéaire, usine 100%. FONDU SPATIAL: 0–30 m, usine 17 m; zéro coupe à la limite physique sans division par zéro. Les profils conservent les nouvelles clés indépendamment des anciennes. Aucun changement de défaut.
- Test: régler le vent et la pluie séparément, revenir aux repères usine, vérifier le rayon+fondu, la persistance et le cycle. Le plafond de recherche d'émetteurs existant reste 112 m. Le ciel et l'éditeur universel ne sont pas inclus.

## ORBIT-04 — SKY / PERFORMANCE
- SKY: vitesse solaire 25–400%, usine 100%, phase 0–24 h (12 = phase zéro historique). Horloge du seul soleil/lune indépendante des véhicules et du monde. Cycle orbital analytique existant, pas une journée terrestre imposée. SET mémorise la phase initiale ou la vitesse; SET bas revient à l'usine. Phase, élévation réelle, indicateurs soleil/lune. Masque CPU élargi à 64 bits; encodage historique des lignes conservé pour compatibilité.
- PERFORMANCE: dernier échantillon timestamp déjà résolu, max des sommes de batches par queue (pas un span inter-queues), Direct et Compute séparés, historique en fenêtres de 250 ms, VRAM réelle, routes CPU, candidats caméra, triangles/clusters MG2 soumis (pas total des pixels visibles). Pas de nouveau timestamp, readback, diagnostic ou attente. Si le timestamp est indisponible ou périmé, afficher un tiret. Visibilité exacte et triangles natifs effectivement rasterisés non disponibles.
- Validation BETA: contrôler 100% et la phase initiale sans profil; régler la vitesse, chercher minuit/midi, SET et relancer; vérifier phase continue hors seek, lune/soleil, absence d'effet véhicule; parcourir GPU/SCENE. Compilation Windows et VR à exécuter.

## ORBIT-05A + FAUNE
Nouvelle racine FAUNE, MOUCHE (activité historique, taille, hauteur), LUCIOLE (duty, intensité, rayons surface/fog, gains). Réglages live, profil et repères, aucun essaim supplémentaire. Defaults : dix lucioles, 15% de duty, rayon 75 cm surfaces / 60 cm fog, gains .38/.65. BRDF botanique humide et diffusion fog selon altitude/densité approximées, ancien tint supprimé. Aucun cluster, ray query ou pass ajouté ; coût GPU à mesurer. Test beta : jour mouches, nuit sans lune lucioles, fog et rosée, SET et relance. Compilation Windows / VR non vérifiées.

## ORBIT-05B + VEHICULE
VEHICLES / BIG RED : ralenti, inertie, couple bas, capacité clutch, creux engagement (cible approximative hors misfire, selon inertie), fréquences misfire indépendantes, puissance phare, gains veilleuse/frein et six coordonnées de la courbe volume. Points usine 920 RPM/300%, 3500/200%, 7800/150% ; Hermite monotone avec extrapolation des tangentes, gain borné 0–500%, abscisses ordonnées par plages disjointes. DSP : gain par modèle avant soft limiter, lissage 18 ms et profils autres véhicules à 100% inchangés. AUX : graphe de la courbe avec points et curseur RPM, historique RPM 10 s sur les autres paramètres. Profil SET haut mémorise, bas usine. Aucun shader pass ni readback supplémentaire. Test beta : régler six coordonnées et gains, vérifier son, ralenti, reprise, feu arrière et freins, SET et relance. Compilation Windows et VR à valider.

## FIREFLY-02 — refus visuel et restauration
Retour créateur : halo sphérique ~1 m, aucune lecture des surfaces. Restauration exacte du composite lumineux de dd3dadd2 (noyau, halo optique, fog 28 cm, tint local historique), suppression du bloc BRDF expérimental et restauration du rayon de projection historique. Les réglages FAUNE de pulsation/intensité restent disponibles ; les quatre réglages optiques expérimentaux sont retirés du menu, leurs IDs/clés réservés et sans effet, pour éviter de réactiver le rendu refusé via profil. Aucun rollback VEHICULE ni des commandes SKY. Une éventuelle microsource d'éclairage commune luciole/feu arrière sera un chantier séparé, avec preuve sur surfaces et mesure GPU. Test : pull_compile_run.bat beta, nuit noire, réglages intensité/pulsation usine, vérifier l'apparence historique ; compilation/VR non réalisées par l'agent.
