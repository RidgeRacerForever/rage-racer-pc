# Mythical Coast starting-straight buildings

Rage Racer HD v39 adds detailed window ribbons, fluted limestone facade modules,
entrance piers and cornices around the starting straight. It retains the v38
facade set, v37 rounded-road meshes and the existing fleet unchanged.

The stock forward starting grid is near `(46877, 12475)` in game X/Z, around
road point 297. Track point zero is elsewhere on this circuit; start/finish
verification must use the stock grid rather than assuming point zero is the
starting line. Review cameras cover the street and close views of the adjacent
Art Deco towers.

## Surfaces

Two source atlases are updated: reference material 174 (horizontal office
window ribbons) and 329 (fluted stone towers and entrance details). Registered
window variants 200, 307, 326 and 327 are extracted from those same updated
atlases, preserving their original offsets and repeat periods. All identities
are matched across six banks by complete native texture keys, including the
different slot ordering in class 5.

The patch includes ten image_gen outputs: two facade modules, two ribbon-window
modules, a portico and a cornice, plus lit-window versions of the four window
modules. Details include frames, reveals, blinds, carved fluting, dentils,
fine limestone/concrete grain and restrained interior variation. These remain
texture details; there are no new polygons or changes to building geometry.

The compiled `rage-texture-tile --patch` mode upscales the original atlas with
nearest-neighbour sampling, replaces only explicit native-coordinate rectangles,
and checks every RGBA pixel outside those rectangles against the original.
This includes source text, foliage, transparent pixels and unrelated atlas
regions. Windowed materials are then extracted and repeated from the assembled
atlas, so the shared surface artwork cannot drift between material identities.
The original and alternate-palette atlas backgrounds are captured separately.

Twelve lossless WebP pages at 2048 × 2048 provide 72 assignments, limited to
variants 0 and 1. Existing geometry and unrelated texture assignments are
unchanged. The compressed pack increases by about 2.6 MB. All twelve pages
would occupy 192 MiB as uncompressed RGBA if simultaneously resident; the
existing HD memory budget and mipmap system continue to apply.

## Provenance

Artwork was generated with the built-in **image_gen** tool from disc-derived
layout references. The full prompts, reference hashes, original atlas captures,
generated image paths/hashes, selective composition rectangles, derived-column
crop and cross-bank bindings are recorded in
[`start-authoring.json`](../assets/tracks/mythical-coast/start-authoring.json).

The complete result is `reworked`, including retained original regions in the
composite atlases. It is delivered only in the external RRHD mod package, with
publication rights pending review under `asset-distribution.md`.

Final authoring images: `output/mythical-coast-start/authored/`.
Deliverable: `output/fleet-realism/Rage-Racer-HD-v39.rrhd`.
Native captures and audits: `output/mythical-coast-start/`.

## Verification

- Before/after native captures use the same geometry, camera and settings at
  2560 × 1440, including the stock grid and close building views.
- Both a stock-grid capture and a facade close view cover all six classes.
  Actual submitted material-use traces verify targeted main/mirror draws.
- The installed pack passes integrity validation and matches its authoring
  preview in a native image comparison.
- `texture_tile` tests exact preservation of opaque, translucent and hidden-RGB
  pixels outside a patch, plus rejection of invalid rectangles without altering
  existing output. `mod_manifest` and `hd_pack` also pass.
