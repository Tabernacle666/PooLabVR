# Forest SPOM (Legacy DX12)
- Tool: FLORE / FORET / SPOM, ENABLE by default; DISABLE selects the original ray PSO, including its solar receiver variant. No SPOM shader instructions or height samples in the original variant. Height textures are staged and uploaded at startup for live switching.
- Source: Poly Haven mature tree_bark_03, pine_bark, fever_tree_bark CC0 displacement; linear R16, mip chain. Existing UV, pigment, normal and roughness maps retained; sample them at the same displaced UV.
- Only committed opaque bark hits: analytic metric UV gradients, 32 height layers, interpolated crossing, shared stereo-center distance fade 6m to 2m; each eye's own ray. First-pass hit/depth, alpha and MG2 selection unchanged.
- Full material amplitude at proximity or while held, with smooth target fade (0.30s in, 0.45s out), two hands supported and last tree retained during a fall. Grazing-angle fade limits silhouette artifacts. The height field does not alter silhouettes, collision or external shadow geometry.
- Initial amplitudes are artist choices: mature 45mm, conifer 35mm, juvenile 22mm.
- Acceptance: run beta sun / beta night; approach bark, rotate head, climb, release and catch, toggle OFF/ON in place; compare GPU time and OFF appearance, without altering forest distribution or geometry. Windows DXC/MSVC and Quest validation required.
