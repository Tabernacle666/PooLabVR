# E-067 — Shadow stereo

## Cause et correction
Le prépass historique utilisait les résultats de l'œil 0 pour alimenter SolarSpatialBuild, puis SolarSpatialLookup seulement pour view>0. Chaque œil applique désormais le même algorithme indépendamment. La table historique n'est plus dispatchée ni lue dans le chemin actif ; allocations et PSO historiques restent en place pour limiter le chantier.

## GRAPHICS / LIGHTING / OMBRES SOLEIL
- LOW : un témoin par bloc 4×4 avant les rayons, partage binaire seulement si propriétaire, normale, distance tangentielle, épaisseur, empreinte et direction solaire compatibles ; sinon rayon individuel. Pas de pixellisation après HIGH.
- MEDIUM : deux témoins diagonaux 2×2, repli sur rayon individuel si désaccord. Ancien adaptatif sans partage interœil.
- HIGH : chemin DXR exact historique, pas de partage solaire entre pixels. VRS OFF pour référence 1×1 ; VRS ON peut réduire les fragments évalués. Si le prépass est indisponible, LOW revient au partage 2×2 du pixel shader ; les coupes actives gardent le chemin exact.
- VRS indépendant, GRAPHICS / IMAGE / VRS. La carte VRS existante est commune aux deux yeux. Le shader de profondeur des récepteurs est plein taux.
- Profil orbit.ini shadow_quality et live.shadow_quality. Migration de solar_visibility : ancien adaptatif -> MEDIUM, exact -> HIGH, sans ombres -> MEDIUM. Le bypass reste pour les diagnostics.
- SER et familles micro RT indépendants.

## Audit des lumières locales
StaticShadow (scene.hlsl) : atlas commun en coordonnées monde, PCF 3×3, caches de faces/slots dans GraphicsLighting.cpp ; pas de partage gauche/droite. Visibility multiplie le résultat statique par le rayon dynamique si nécessaire. Les microsources ont des familles EMISSIF/PBR/PBR+DXR distinctes ; aucun changement d'atlas, de nombre de lumières ni de familles RT. Ce réglage concerne l'astre global, pas les ombres locales. Pas de promesse de gain nocturne sans astre dominant.

## Validation non exécutée
Même position, orientation, scène, résolution, AA, DLSS, SER et lumière ; comparer LOW/MEDIUM/HIGH × VRS ON/OFF en beta et beta night. Vérifier les deux yeux, bords de surfaces et mouvement. Capturer les compteurs échantillonnés Optical (rayons 2, ancres 25, partages 26, interœil 28 = 0, fallback 30/31), Solar.Visibility, Opaque et frametime global. Ne pas extrapoler un nombre exact de rayons. LOW doit réellement réduire le travail/frametime ; sinon refus ou retour. Aucune mesure matérielle ni validation visuelle effectuée.
