# HYDRO-02 — habitat before botanical placement

Supersedes the post-population removal policy of HYDRO-01.
- Existing ForestDensity noise and .15 opening threshold retained. No new water candidate outside the existing opening mask. Building/access protection uses a nonzero sampling clearance.
- Classify connected openings before generating any plants: dry clearing only if inscribed width <30 m AND area <=1500 m²; remaining openings with width <200 m are marsh; wider ones are lake. These thresholds reduce the dry-clearing proportion without new noise or a quota.
- Forest: existing candidate recipes, adult trees unchanged. Young tree uniform instance scale x1.5; fern scale x2; fruit shrub scale x3. Existing seeds, random choices, density controls and stable IDs retained.
- Clearing: no tree or fern candidates admitted; fruit shrubs and grass remain. Marsh: grass only. Lake: no tree, fern, fruit or grass admission at any depth, including shallow water. No post-population erasure, no islands around trees.
- Existing optical water shader, GPU geometry/LOD selection, physical support and gameplay unchanged. The wet shoreline is filtered by the existing mip chain; habitat selection is world-space and independent of viewer.
- Beta freeplay only; MG2 review unchanged. No Windows/VR build or visual performance verification in this environment.
