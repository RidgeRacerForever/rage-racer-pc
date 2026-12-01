# Mythical Coast curve geometry

The Modern HD pack replaces `track.big1.terrain` through
`track.big6.terrain` with rounded terrain banks. All 22 curve sections are
covered in each bank. The separately maintained Classic project is unaffected.

`rage-track-round` is a compiled, offline authoring tool. It reads an original
track pack and its exported terrain RMESH, resolves terrain instances, and
applies an explicit audited surface list from
`assets/tracks/mythical-coast/rounding-materials-BANK.txt`. Only selected road,
shoulder, retaining-wall, ground and railing faces may be remeshed. All other
faces, including facades, roofs, windows and signs, retain their original vertex
records byte-for-byte. The previous corridor-only selection also bent nearby
architecture and has been replaced. Selected surfaces bake the runtime's existing
boundary snap and neighbouring-cell seam weld.
It then constructs shared-edge cubic Hermite patches guided by the road's
interpolated headings. Asphalt, painted lines, shoulders and adjacent barriers
follow the same edge curves. UVs, vertex colours and material flags retain their
original bindings. Curvature fades outside the road corridor and at other
elevations; long scenery spans and edges spanning opposing hairpin arms are
excluded.

Original mesh endpoints are retained after the existing seam correction.
Shared edges against rigid faces are pinned to their original straight geometry.
Unsafe thin transition patches pin their edges and rebuild the bank rather than
folding or breaking the boundary. Only curved patches are subdivided, four times
along each triangle edge.
Neighbouring patches evaluate the same curve in either traversal direction.
Straight edges remain straight. Height remains the original face's linear
interpolation. Road points, widths, arc references, AI, collisions, visibility
regions and model order are not edited.

The writer rejects inverted generated triangles and instanced terrain models
whose world-space deformation would be ambiguous. Exact vertex compaction
preserves UV/normal/material boundaries and verifies the resulting indexed
triangle stream before writing. A separate compiled comparison verifies every
protected source triangle, including its submesh, positions, normals, UVs, colours
and material flags, against the output. Existing output files are never overwritten.

## Reproduction

Build the existing native application and the authoring tool:

```sh
cmake --build build/release --target rage-racer rage-track-round
mkdir -p output/mythical-coast/source
PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy SDL_MAC_BACKGROUND_APP=1 \
  'build/release/Rage Racer.app/Contents/MacOS/Rage Racer' \
  --set tools.track_export=path/to/raw/asset_088.bin \
  --set tools.track_bank=88 \
  --set tools.track_output=output/mythical-coast/source \
  > output/mythical-coast/source/geometry.json
build/release/rage-track-round path/to/raw/asset_088.bin \
  output/mythical-coast/source/terrain.rmesh \
  output/mythical-coast/rounded.rmesh \
  assets/tracks/mythical-coast/rounding-materials-88.txt
```

Repeat with banks 96, 104, 112, 120 and 128 for the other five variants.
Export each bank separately: its scenery and material bindings may differ.
The first two rounded banks are byte-identical and share one payload in the
pack. Bind each full bank through its corresponding `track.bigN.terrain`
entry in the existing RRHD `[meshes]` section.

No authoring command is needed by players. The generated meshes are installed
through the existing RRHD mechanism. This is disc-derived `reworked` content;
it is excluded from the application/base archive and remains subject to the
distribution review described in `asset-distribution.md`.

## Local verification, 2026-11-17

- Six banks, all 22 arcs in every bank; deterministic generation and no inverted
  generated triangles.
- 333 authoritative road points remain unchanged. Maximum added horizontal
  displacement is 36.1439 world units.
- Bank 88: 18,130 original triangles become 38,305; 47,010 distinct vertices.
  Other variants contain 38,305–38,477 triangles. Only 1,345 original
  triangles per bank need curved patches. All 15,024–15,196 protected triangles
  per bank are byte-identical to their source.
- Rounded banks occupy approximately 2.3–2.4 MB each after exact indexing.
  The additional triangles increase rendering work; this is not a zero-cost
  visual change. No per-frame spline evaluation is introduced.
- Native before/after captures cover all 22 arc sections at 2560 × 1440.
- Twelve hidden, silent route runs complete two laps each: classes 0–5,
  Grand Prix and Extra GP. This exercises streaming/rendering around the full
  route in both directions; the debug route driver is not a physics driving test.
- `track_round`, `track_pack` and `terrain_seams_runtime` pass. Unit coverage
  includes circular approximation, fixed endpoints, reversed shared edges,
  adjacent patch continuity, heading wrap, height/corridor fades and straight edges.
- The combined Rage Racer HD v37 pack retains every pre-existing texture/car
  binding, adds six terrain bindings with five unique payloads, and passes
  installation/integrity validation.
- A native capture from the installed pack is pixel-identical to the current
  authoring preview. The algorithm unit test also passes AddressSanitizer and
  UndefinedBehaviorSanitizer; malformed inputs and existing outputs are rejected.

Local evidence and high-resolution captures are under
`output/mythical-coast-rounding/`. Generated game-derived payloads remain outside
Git. The deliverable is `output/fleet-realism/Rage-Racer-HD-v37.rrhd`.
