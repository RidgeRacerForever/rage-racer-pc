# Authored car lamp texture revision

Erriso, Abeille, Pegase and Esperanza retain their accepted geometry, UV layout,
paint masks and decals. Four separately generated atlas edits add molded lens
ribs, reflector detail and red/amber tail-lens detail. A compiled SDL3/libwebp
preparation tool transfers only measured lens regions to the active installed
paintable variants; it preserves all pixels outside those regions and leaves
all paint-mask files unchanged. The full prompts, references and hashes live in
`output/car-lamps-v2/provenance.json`; region masks and patch counts are beside it.
These remain **reworked** assets for external mod delivery, not base-game content.

Authored headlamp materials in banks 10–36 use the same restrained,
texture-modulated emission as Vainqure. Circular lenses retain circular masks;
rectangular lenses use rounded rectangular masks. Retail geometry and rival
materials retain their previous emission. GLSL, SPIR-V and Metal are regenerated
together. Uniform tests cover all fourteen authored grades and retail emission.

Geometry review used neutral-material Blender front/rear views plus runtime
mesh audits. Base-car totals including wheels: Erriso 8,468; Abeille 8,648;
Pegase 9,864; Esperanza 8,056. No comparable noisy-normal defect was observed.
Pegase's angular front-fender transitions and Abeille's pronounced side creases
remain candidates for a later silhouette review; no fender dimensions changed.

Vainqure's final cleanup is included: redundant coplanar subdivisions removed,
paint normals smoothed, and all shared panel positions retained to avoid cracks
at T-junctions. Total 17,486 triangles versus 17,754 before. See
`docs/vainqure-realism.md`. The earlier v4 package is superseded.

Local review archive: `output/car-lamps-v2/Rage-Racer-HD.rrhd`.
Native captures use brightness 125% to expose details in shadow; default game
brightness is unchanged. No visible or audible automated game runs are used.
