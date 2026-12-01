# Mythical Coast control tower and grandstands

Local review pack: `output/fleet-realism/Rage-Racer-HD-v40.rrhd`, built from v39.
Installed verification store: `output/fleet-realism/installed-v40`.

The control tower by the start/finish line has higher-resolution panel cladding,
expansion joints, metal trims, and three-bay smoked glazing. Its lit-window
palette uses a separate authored texture. Terrace panels retain the original
horizontal step arrangement, with concrete detail and metal nosings. Grandstand
canopies have ribbed metal and the original triangular trim. Empty and occupied
stands are separate textures, retaining the original per-class occupancy.

The full tower atlas is patched only in native rectangle `[224,32,32,32]`.
The compiled compositor verifies every RGBA pixel outside it remains unchanged,
including transparency and RGB hidden under alpha. Windowed textures repeat at
the original native periods. Cross-class aliases match the complete material
key (page, CLUT, window size and offset), including differing crowd descriptors.
No geometry, collision, sign artwork or unrelated texture assignment changes.
Shared identical material keys also receive their matching updated surface.

Authoring: `assets/tracks/mythical-coast/grandstand-authoring.json` records exact
prompts, reference chains, source/output hashes, registration and package hash.
These disc-derived edits are **reworked**, delivered only through an external
RRHD mod. Local preview does not assert publication rights.

Reproduction tools and evidence:

- `output/mythical-coast-grandstands/prepare.cjs`: compiled texture registration
  and lossless WebP generation.
- `output/mythical-coast-grandstands/package.cjs`: v39 composition, binding audit,
  package creation, install and verification.
- `output/mythical-coast-grandstands/capture.cjs`: hidden, silent Metal captures
  with submitted-material tracing, 2560×1440, frozen matching cameras.
- `output/mythical-coast-grandstands/captures/`: before/after captures.

Validation: `texture_tile`, `mod_manifest`, `hd_pack`; installed package native
captures for all six classes, tower and grandstands. No visible/audible test run.
