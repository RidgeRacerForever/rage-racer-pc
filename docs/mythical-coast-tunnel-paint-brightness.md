# Rock-tunnel road paint brightness (HD v46)

The v45 texture/UV fix retained retail baked vertex brightness on the paint.
Unlike the asphalt's albedo, those RGB values already darkened the old tunnel
lighting. They range from 17 to 160, so the modern shader's colour modulation
could attenuate the bright yellow paint to 13% before lighting it again.

The `--neutral-paint` option in compiled `rage-tunnel-road-fix` neutralizes RGB
to 127 on the 48 existing rock-tunnel paint triangles. Alpha is retained. It
uses exactly the v45 texture and UVs. Compared with v45, each of the six class
meshes differs in only **360 RGB bytes**; every other byte, including city paint,
positions, normals, UVs, indices, triangle counts and source records, is exact.
There are no new textures, triangles, lights or emissive road-paint effects.
The default tool mode continues to reproduce v45 for historical authoring.

A separate build defect was found during diagnosis: the GPU's checked-in SPIR-V
and Metal headers still described 72 lights while C uploaded space for 80.
The two production lighting fragments now match the current GLSL, including
80-light scene offsets and the tunnel diffuser mask. Metal entrypoints and
sampler bindings are preserved. Maintainers can regenerate and validate these
headers with `cmake --build build/release --target rage-native-lighting-shaders`.
Normal/player builds use checked-in headers and need no shader compiler.

`native_scene_light_contract` checks every production scene-block member offset
in both SPIR-V fragments, Metal capacity, entrypoint and texture/shadow slots.
`native_lighting_sources` rejects stale source/header hashes, including shared
GLSL dependencies. CLI checks cover deterministic output, exclusive creation,
wrong scope rejection, legacy compatibility and ASan/UBSan. Native Metal
captures cover classes 1 and 6 plus the city tunnel. GP and Extra GP each
complete two laps. Source data changes are limited to rock-tunnel paint; the
shared shader correction also makes both tunnels use the intended diffuser
mask and the correct atmosphere uniform layout.

The updated build and `output/fleet-realism/Rage-Racer-HD-v46.rrhd` are both
required for the complete correction. The pack is created, installed and
verified in `output/fleet-realism/installed-v46`. Authoring and checksums:
`assets/tracks/mythical-coast/tunnel-paint-brightness-authoring.json`.
Comparison: `output/mythical-coast-tunnel-paint-fix/comparison.html`.

The complete track package remains reworked/external-mod content. Its unchanged
independent asphalt texture and original generation prompt remain recorded by
v45; no new image generation is involved in this fix.
