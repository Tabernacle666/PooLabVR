# Honda vehicle surfaces — authoring sources and limitations

The source assets are PATCH-013 XL500R 1982 and PATCH-014 ATC250ES 1985.
Original archive inventory: 51 and 34 distinct material slots respectively;
neither GLB has images or TEXCOORD_0. Their geometry, rig, gauges, lens
geometry and lamp logic remain the source of truth.

Reference parts catalogues:
- https://www.partzilla.com/catalog/honda/motorcycle/1982/xl500r-a
- https://www.partzilla.com/catalog/honda/atv/1985/atc250es-a-big-red
- https://www.bike-parts-honda.ca/honda-motorcycle/250-ATV/ATC/1985/ATC250ESF/91

The authoring script creates actual embedded 1024-square PBR images, with
metric UV charts, separate recipes for rubber, cast metal, brushed metal,
vinyl, painted panels, pressed/fluted lens glass and colored cabochons.
The texture density is defined by the physical tile length, not the size
of the vehicle. No texture is downloaded or generated during rendering.
The recipe is built once per cache key; original packages are untouched.

These are procedural authored materials, not scanned Honda surfaces.
Exact lettering, model-specific decals, individual wear, and UV chart seam
appearance require further artistic qualification. Existing geometry carries
the tread, chain, controls, dial marks and physical details; this change
does not invent geometry or alter mechanics. No claim of VR/AAA validation.
