# Vainqure — modern geometry, corrected revision

Bank 68 uses one central racing seat and a side console, tinted canopy,
full-bezel headlight relief, reworked wheels and distance LOD in races and
the native showroom. There is no steering wheel or invented mirror.

The rounded source had raised the front arch crown to 51 units over a
radius-43 tire, versus 46 in the retained retail reference. A continuous
front-body transform restores a 46.92-unit crown across paint and inner lining;
it does not enlarge the fenders or change tire dimensions. The geometry audit
checks this limit and verifies that the headrest is central rather than a pair.
Near geometry totals 17,486 triangles including all wheels; distant geometry
uses 13,040. Rivals retain their previous revision.

Vainqure's canopy has a separate default tint/opacity; other cars retain their
materials. A depth-writing blended canopy pass prevents rear panes from
overpainting the front pane through the cockpit. Authored Vainqure headlights use individually fitted trapezoidal insets and
texture-modulated emission, preserving the lens ribs. Their defaults apply only
to the authored lamp surface; retail geometry keeps its original light mapping.
GLSL, SPIR-V and Metal sources are regenerated together.

The cabin has additional paint-surface subdivisions and a continuous rounded
roof/frame deformation. The rear wing is rebuilt as a closed airfoil with
mirrored endplates and two identical tapered supports. Rear lamp masks are
centered on the HD lenses. Gray side wear is replaced with blue gradients.

The new 1254-square atlas is generated from the original 256-square atlas.
`output/vainqure-v3/provenance.json` records the full prompt, source chain and
hashes. Compiled mask preparation preserves authored non-paint detail and
supports all 18 selectable paint colors. No low-resolution palette image is
burned into the new albedo. `output/car-lamps-v2/Rage-Racer-HD.rrhd` contains
this revision's models/textures alongside the existing HD texture pack.

These assets remain **reworked**, for external mod delivery; the package is a
local review build, not publication permission. Geometry provenance lives in
`assets/cars/realistic/provenance.json`. Offline Blender authoring is explicitly
authorized; runtime, import, build and tests have no Blender/Python dependency.

Validation covers mesh topology/normals, symmetry, arch and headrest regression
checks, lamp uniforms, paint masks, showroom loading, native race captures and
RRHD installation/integrity. Review captures use brightness 1.25 to expose
details in the shaded starting area; the game default remains unchanged.

The final cleanup reduces body geometry from 12,058 to 11,790 triangles.
Nearly coplanar side subdivisions are dissolved with UV/material protection.
All panel positions remain fixed: independently smoothing vertices opened
T-junction seams, so that intermediate experiment was discarded. Local
area-weighted paint normals remove the inherited noisy shading field.
The final package is `output/car-lamps-v2/Rage-Racer-HD.rrhd`; the intermediate
`output/vainqure-v4` package is superseded and must not be installed.
# Rear correction — 2026-11-17

The current local fleet package is `output/fleet-realism/Rage-Racer-HD-fleet-v29-complete.rrhd`.
The retained disc reference in `assets/cars/rounded/vainqure-body.blend`
supplies the rear wing silhouette: top skin from (y=130,z=-22) to
(136,-85), lower skin from (113,-21) to (120,-73). The closed wing now
retains this thickness and rake; its closed supports mirror the reference's
right triangular support and retain its UVs. Near/far exports contain
11,778 / 10,740 triangles. The central cockpit, wheel arches and texture
assets are unchanged by this correction. Provenance remains `reworked`.

Runtime glazing uses a darker tint and 68% base opacity (72% for Vainqure),
with the existing grazing-angle Fresnel response. These are renderer defaults;
exact mod material properties still override them.


## Rear design correction — fleet v30

Restores red upper and amber lower rear lenses and the twin-exhaust dark recess. The invented silver central panel is removed. Rear sharp edges have a restrained 1.5-unit, three-segment bevel; a 120-triangle curved lower return closes the fascia-to-undertray gap within the retail rear bounds. Near/far exports remain separate, with the far cabin simplified. Authoring evidence and before/after views are in `output/vainqure-rear-fix`; the external candidate is `output/fleet-realism/Rage-Racer-HD-fleet-v30-complete.rrhd`.

## Rebuild from the rounded source — fleet v31

The v29/v30 tail treatment is superseded. `tools/blender/rebuild_vainqure.py`
starts again from `assets/cars/rounded/vainqure-body.blend`, retaining its curved
panel tessellation. Paint normals average only faces meeting at the same
position, instead of faces anywhere within the old 28-unit smoothing radius.
The generated HD atlas and its paint masks are removed for bank 68: the game
imports the original atlas and colours from the player's disc. This is an
intentional fidelity baseline; its texture resolution is still original.
The car keeps its single-seat cabin and curved canopy, with new open twin
exhaust tubes and red/amber rear lens geometry. Near/far meshes have 8,856 /
7,818 triangles, and pass the compiled finite-normal/degenerate-triangle audit.

The external candidate is `output/fleet-realism/Rage-Racer-HD-fleet-v31-complete.rrhd`.
A complete rear-view review includes 71 player, upgrade, CPU and alias pairs in
`output/rear-fleet-review`, captured through the in-game native renderer.
During capture an additional race atlas lifetime bug was found: serialized car
image pointers outlived their load buffer. Each of the two car slots now retains
its 32 KiB painted atlas; model relocation preserves that retained image.
