# Modern car textures and authored paint

The local texture study covers Erriso, Abeille, Pegase and Esperanza, including
their fourteen player variants. It replaces body atlases while keeping the
existing geometry, glazing, wheels and two-channel paint selection. New art is
1254 × 1254; the requested generation size was not the delivered size.

The renderer supports optional high-resolution `.paintmask` companions to
`.paintable` textures. The contract is documented in `mod-manifest.md`.
Unlike the old retail mask path, this preserves detail in the replacement
artwork while changing paint hue. The old path is unchanged for existing mods.

## Local assets

- `output/car-textures-v1/generated/`: four built-in ImageGen outputs.
- `output/car-textures-v1/provenance.json`: prompts, references and hashes.
- `output/car-textures-v1/build_mask.c`: compiled authoring utility. It reads
  extracted car-bank palette semantics and produces reference masks and
  material-specific palette variants; it is not a runtime dependency.
- `output/car-textures-v1/mod/`: standalone car texture overrides.
- `output/car-textures-v1/pack-final/`: local HD package source, combined with
  the previously active local HD pack to preserve the other HD assets.
- `output/car-textures-v1/Modern-Cars.rrhd`: installable local preview package.
- `output/car-textures-v1/installed/`: isolated installed preview store.

All derived atlases and masks are **reworked**, including the AI outputs.
They stay outside the base executable and release archive. No remote upload
or publication is part of this change. See `assets/provenance.json`.

The Pegase roof uses a small, stretched, constant-colour atlas swatch. The
authoring utility retains its solid material colour instead of stretching
generated grille detail over it. Other material variants retain their palette
differences; using one uncalibrated image for every palette produced incorrect
roof and trim colours.

## Validation

`car_paint` checks detail preservation, independent primary/secondary colours,
protected pixels, artwork alpha and rejection of malformed masks. The local
mask authoring run checks all 18 primary and secondary colours across 137
material bindings in 14 banks, including unchanged protected pixels and alpha.
These are 18 paired selections per binding, not every possible combination.

The renderer review captures base and highest-upgrade cars, plus red, blue and
two-tone Erriso, and checks the four base cars in the native selection screen.
The preview package is also installed and checked through the normal HD path.
Automated launches use the real GPU with a hidden window and dummy audio.

`race.paint_primary` and `race.paint_secondary` optionally select palette
indices 0–17 in a scenario, for reproducible paint reviews. They change the
normal car-table selection before race loading. They do not alter saved user
preferences in the isolated smoke profile.

For a local review launch, select the preview HD store with
`--set hd.store=output/car-textures-v1/installed`; do not combine it with a
second car texture override directory. Existing runtime settings and the
previous HD store have not been replaced.

## Pegase number correction

The two Pegase number roundels use dark digits on light ivory backgrounds,
matching the original side-panel palette. The earlier generated atlas inverted
those colors; multiplying it by the original palette also produced metallic
looking streaks. These are fixed decals, not selectable paint.

The compiled `output/car-textures-v1/build_mask.c` authoring utility now accepts
an optional last `roundels.png` argument. For Pegase, pass
`output/car-corrections-v2/pegase-roundels.png`. It copies only the two roundel
disks from that edited image and gives them mask code zero. The remaining
atlas pixels keep the prior artwork and palette conversion, including the
constant fabric-roof swatch. Both banks (24/26), all 22 page-11 material bindings,
and 18 paired paint selections per binding are checked during generation.

The full edit prompt and reference hashes are recorded in
`output/car-textures-v1/provenance.json`; this remains **reworked** content.
The corrected package is `output/car-corrections-v2/Modern-Cars.rrhd`, installed
in the same local preview store, `output/car-textures-v1/installed`.
