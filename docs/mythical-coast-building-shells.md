# Mythical Coast building shells

Local preview: `output/fleet-realism/Rage-Racer-HD-v41.rrhd`, based on v40.
This is disc-derived **reworked** geometry, distributed through the external
RRHD mod only. Classic and the base application are unchanged.

The pack adds missing side/rear walls, roof caps and foundation returns to
explicitly audited architectural boundaries. It covers 67 architectural
components and 155 boundary patches per bank; components include separate
parts of the same building. Each of six variants gains 4,185 triangles over
its existing rounded terrain bank. Every pre-existing indexed triangle,
including position, UV, normal, colour, material and submesh, is verified
byte-identical. All texture and car bindings remain unchanged.

Wall completion follows actual horizontal boundary slices. A shortest-area
triangulation alone can cut a diagonal across a recessed building; the tool
rejects those faces. Complex boundaries are split at source height levels,
including cornices and sloping foundations. Interpolated boundary points
reference source endpoints and their interpolation fraction. Roof/foundation
caps follow their source perimeter. Facade modules use the existing material
rectangle, repeated at the source module dimensions, without atlas bleeding.
Roofs currently use a simple opaque matte gray material.

New walls clear original near-only and ordering flags so they remain solid
shadow casters. Palette/fog semantics survive. Existing roofs and facade
ornamentation are retained. Road points, collision, visibility grid and
original terrain geometry are not edited. This does not turn unmodelled land
outside the circuit into scenery.

## Reproduction

Build `rage-building-shell` with the repository's compiled toolchain. For each
bank 88, 96, 104, 112, 120 and 128:

```sh
build/release/rage-building-shell \
  path/to/raw/asset_088.bin \
  output/mythical-coast-rounding/banks/88/terrain.rmesh \
  path/to/current-rounded-terrain.rmesh \
  assets/tracks/mythical-coast/building-shells-88.txt \
  path/to/new-terrain.rmesh
```

The authored plan is a series of records. A header contains point count,
prototype submesh and prototype triangle's first source index. Each following
point contains source submesh/index pairs for two endpoint vertices, fraction,
and world X/Y/Z. Equal endpoint pairs with fraction zero identify unchanged
source points. Coordinates are verified against the source before writing.
Output publication uses exclusive creation and rejects existing paths.

Source hashes, all six plans, source mesh hashes, base v40 mesh hashes and
final RRHD checksum are in
`assets/tracks/mythical-coast/building-shell-authoring.json`.

## Verification

- Unit checks: roof/floor/rear-wall areas, reversed loops, translations,
  recessed footprints, concave caps, malformed and non-finite inputs.
  Checks remain active in Release builds.
- ASan/UBSan unit run; deterministic generation and existing-output protection.
- `building_shell`, `track_round`, `track_pack`, `mod_manifest`, `hd_pack`.
- Hidden, silent native Metal captures from both sides and above, with the
  installed v41 pack. A normal grid view also exercises native sun shadows.
- Twelve route runs: six classes × GP/Extra GP, two laps each. The route driver
  exercises streaming/rendering; it is not a physics driving test.
- Package create, install and integrity verification; only six terrain
  bindings change relative to v40.

Evidence and reproducible authoring scripts are under
`output/mythical-coast-building-shells/`. Generated game-derived payloads stay
outside Git and publication rights remain subject to separate review.
