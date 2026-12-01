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
