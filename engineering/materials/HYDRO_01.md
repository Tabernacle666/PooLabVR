# HYDRO-01 — visual acceptance
- Beta sun/night only, no change to MG2 review, distribution, tree IDs, seeds, physical ground, collisions, vehicles, or weather system.
- Existing low-density habitat (ForestDensity < .15) classifies connected openings by inscribed width: under 70 m stays dry; 70–200 m marsh; 200 m+ lake with marsh fringe. No added clearings, no quota.
- Stable 2048-square RGBA8 map with full mip chain (about 21.33 MiB). Computed only at startup. Water uses the permanent soil surface, not an additional mesh or reflection scene. Actual depth is optical only in this delivery.
- Keep the existing trees, fruit and ferns, including isolated flooded trees; retain all marsh grass. Remove only grass stands in the deep lake interior without reassigning IDs.
- Blue-black absorption, filtered multi-scale normals, dielectric Fresnel, existing lighting and shared ray reflections with distant broad environment. Reflected water hits are non-recursive.
- Existing dry soil material is retained. Visual acceptance: fly over the same landscape in beta sun and beta night; small glades remain, broad yellow openings become dark water, wetland grass remains. Near-water visual evaluation in VR.
- No swimming, buoyancy, physical excavation, splash simulation, new sliders or gameplay work in this commit. Windows/DX12/VR compilation and visual performance have not been verified in this environment.
