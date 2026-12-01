# Mythical Coast triumphal arch remaster (HD v43)

The arch at road point 266 now has a smooth elliptical barrel, beveled voussoirs,
stepped cornices, dentils, engaged pilasters, shallow rosettes and modeled frames
for new carved-stone panels. Its original raised roof plinth and open passage
remain. Five private materials receive new limestone, ornament and cut-stone
textures. No other terrain triangle or unrelated texture binding changes.

The compiled `rage-arch-remesh` tool replaces exactly 108 original arch triangles
in each of the six class banks. It rejects mismatched source scope and existing
outputs. It retains every other indexed source vertex, attribute and submesh
order, and validates its output before publication.

## Geometry and memory limits

- Final arch: **2866 triangles**, with a generator/test ceiling of **3000**.
- First draft: 7170 triangles. Optimization removed about 60% while retaining
  the 48-segment inner vault and the visible architectural silhouette.
- Decorative voussoirs use 32 segments per face. Rosette relief uses an 8×8
  grid. Lower carvings use a texture on a framed slab rather than a dense mesh.
- Buried surfaces are omitted; opaque ornament panels replace the wall behind
  them. Flat masonry uses atlas UV mapping without geometry splits per tile.
- Four 1024² maps and one 512² map occupy **17 MiB** at RGBA8 base level,
  compared with 80 MiB for the initial five 2048² maps. This excludes mipmaps
  and any palette variant duplication.
- Geometry is generated offline. There is no procedural arch generation in a
  rendered frame.

Custom arch UVs require their replacement textures. The RMESH material flag
`RAGE_RUNTIME_MATERIAL_REQUIRES_TEXTURE_OVERRIDE` marks this dependency. If
replacement textures are disabled, the loader uses imported geometry in the
modern renderer. The normal low-memory HD-store suspension also applies. A
manual-mod test checks the dependency guard even when a mod is loaded outside
that store. The helper scans referenced textured vertices only; unused records
and `UINT32_MAX` untextured vertices do not create a dependency. Enabling
replacement textures again allows previously skipped meshes to load.

## Verification

`arch_model`, `rmesh_texture_dependency`, `rmesh`, `texture_tile`, `mod_manifest`
and `hd_pack` pass. The geometry test checks the 3000-triangle ceiling, finite
positions, UV limits, nondegenerate faces, winding/normals, both passage
directions and solid piers/attic/roof. ASan and UBSan pass for model generation.
A separate six-bank comparison checks that only the 108 original arch faces
were removed. CLI checks cover deterministic output, exclusive creation and
wrong source scope rejection. Native Metal captures cover both sides in all
six classes; automated GP and Extra GP runs complete two laps each.

Two paired local 2560×1440 tests measured an additional **0.12–0.19 ms median
CPU preparation**. Total frame medians were 7.58→8.15 ms in one pair and
7.46→6.66 ms in another. Host load affects these intervals: they include pacing
and GPU backpressure, so neither pair proves a universal FPS change or a
speedup. Runs use a frozen identical camera without rivals, hidden windows,
dummy audio, 500 CPU preparation repetitions and 599 frame interval samples.

## Content and deliverables

`output/fleet-realism/Rage-Racer-HD-v43.rrhd` is created, installed in
`output/fleet-realism/installed-v43`, and verified with the production pack CLI.
It includes all v42 content plus this arch. The authoring record contains its
exact hash, six mesh hashes, texture bindings, successful AI prompts, retained
reference images and hashes, source chain and test evidence:

`assets/tracks/mythical-coast/arch-remaster-authoring.json`

Content remains **reworked**, delivered through an external RRHD mod. This
local preview does not grant publication rights. Base-game bundled assets and
Classic are unaffected. The interactive before/after comparison is retained at
`output/mythical-coast-arch-remaster/comparison-remaster.html`.
