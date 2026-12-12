# Forest photographic materials (CC0 1.0)

Poly Haven: https://polyhaven.com/license. Official 2K photo sources staged at build:
- https://polyhaven.com/a/tree_bark_03 — established broadleaf bark.
- https://polyhaven.com/a/pine_bark — conifer bark.
- https://polyhaven.com/a/fever_tree_bark — juvenile bark surface proxy (not a maple scan).
- https://polyhaven.com/a/island_tree_02 — diffuse and alpha leaf scans. Interior pigment transferred to the existing broadleaf and understory silhouettes, not a species-specific maple scan.

Cached locally; no binary downloads committed here. Population, branch recipes and leaf sizes remain unchanged.
Tall clearing grass, species-specific foliage silhouettes, ground-biome blends and forest shadow integration are outside this delivery.

## Permanent BETA soil — ambientCG Ground037

- https://ambientcg.com/view?id=Ground037 — CC0 1.0, surface photogrammetry, 2.1 × 2.1 m, native 8192 × 8192 PNG archive (Color, NormalGL, Roughness, Displacement).
- Color BC7 sRGB, NormalGL BC5 and roughness BC7 linear; complete mip chains cooked once by the pinned Microsoft DirectXTex oct2025 texconv x64 release (MIT). Source displacement retained on disk, not sampled. No procedural tint, orientation overlay, new geometry or altitude-dependent substitution.
- The three DDS payloads total 268435536 bytes (approximately 256 MiB), before GPU allocation alignment. Source archive and cooked textures stay in the build cache, not Git. Existing explicit material overrides remain respected.

## Urbanisme #244 — asphalt source

- https://polyhaven.com/a/asphalt_01 — CC0 photographic asphalt; 2K color, OpenGL normal and roughness maps. Loaded by UrbanGeometry with independent color, normal and roughness maps. Historical PATCH-020 textures are retained for provenance, not rendered by UrbanGeometry.
- https://polyhaven.com/a/leafy_grass — CC0 photographed green grass with scattered leaves, 2 m reference extent, 2K color, OpenGL normal and roughness maps. Used for the parvis verge surface; not a new volumetric botanical asset.
