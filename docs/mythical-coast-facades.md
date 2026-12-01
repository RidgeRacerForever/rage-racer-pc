# Mythical Coast facade detail

Rage Racer HD v38 adds four detailed city facade surfaces in all six Mythical
Coast terrain banks. These are the office window grid (reference material 197)
and the three related limestone/window-band surfaces (171–173). Other facade
styles, roofs, signs and distant scenery retain their current textures.

The eight generated tiles provide ordinary and alternate lit-window variants.
They add recessed-looking jambs, slim frames and sills, blinds, subtle interior
depth, restrained glass variation and fine limestone/concrete grain. These are
diffuse texture details; no window meshes, real interiors, normal maps or
additional building polygons are introduced. Existing lighting still shades
the surfaces.

The building geometry and the rounded-road meshes from v37 remain unchanged.
The patch adds 48 texture assignments and eight unique lossless WebP pages.
Each page is 2048 × 2048; the native 32/64 × 16/32 texel repeat periods are
registered at eight times their original resolution. The four original UV
layouts remain authoritative. Bindings follow complete native material keys
across banks rather than assuming material indices stay equal in class 5.
Only verified texture variants 0 and 1 are bound; alternate page variants are
not guessed or overridden indiscriminately.

`tools/rage_texture_tile.c` implements compiled crop/resize/repeat registration.
The narrow generated sheets include white canvas margins; the saved crop
rectangles exclude those margins before the native repeat is baked. No
authoring command is required in the player build.

## Authoring and provenance

The images were made with the **built-in image_gen tool**. The full prompts,
original reference material descriptors, reference hashes, generated image
hashes, crop/repeat settings and all 48 bindings are recorded in
[`facade-authoring.json`](../assets/tracks/mythical-coast/facade-authoring.json).
That file records the complete original → enlarged reference → generated day
tile → generated lit-window tile chain, including the extra generated style
reference used for material 171.

This artwork follows original disc-derived layouts and references and remains
`reworked`. It is carried in the external RRHD pack, not the application/base
archive. Classification is not publication approval; distribution rights remain
pending review under `asset-distribution.md`.

Local final images: `output/mythical-coast-facades/authored/`.
Pack: `output/fleet-realism/Rage-Racer-HD-v38.rrhd`.
Evidence and native captures: `output/mythical-coast-facades/`.

## Verification

- Native before/after captures use identical cameras, settings and v37 geometry.
  Four views cover a close office facade, the related narrow tower, the street
  overview and the normal driving camera.
- Additional native captures cover all six classes, including actual use of
  the alternate palette/window variant. Material-use traces verify submitted
  colour draws for all four targeted surface identities.
- Existing mesh and unrelated texture bindings are unchanged.
- The combined v38 pack passes create/install/integrity validation. A capture
  from its installed form matches the authoring preview exactly.
- Pages remain opaque, including window panes; no transparent holes or extra
  geometry are used to simulate facade depth.

The eight pages total 128 MiB as uncompressed RGBA if all variants are resident;
the compressed pack increase is approximately one MiB. Runtime mipmaps and
texture budgeting remain handled by the existing renderer.
