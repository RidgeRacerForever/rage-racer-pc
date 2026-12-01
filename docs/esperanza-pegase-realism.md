# Esperanza, Pegase, Erriso and Abeille — authored geometry

The base player models (banks 28, 24, 10 and 18) use the new geometry in the
race and native showroom. All ten upgrades use their own reworked grade geometry;
rivals retain their existing authored models. Classic is unchanged. Physics, collision, wheel radii, track width and
steering assembly remain unchanged. Liveries still use imported/HD textures.

## Geometry revision, 2026-11-15

| Car | Previous triangles | Near model | Distant model |
| --- | ---: | ---: | ---: |
| Esperanza | 37466 | 8056 | 3850 |
| Pegase | 41448 | 9864 | 5618 |
| Erriso | 38042 | 8512 | 4210 |
| Abeille | 38534 | 8648 | 4186 |

Counts include the body, glazing, cabin and four wheels, before extra shadow
passes. The rear-wheel mesh contains both wheels; the front mesh is placed
and steered twice by the original assembly.

Tires retain rounded shoulders and a broad tread groove. Fine grooves and
inside-face duplicate hardware were removed. Rims have one detailed exterior
face, coherent spoke walls, a brake disc, hub and bolts. The fast-rotation
variant is lighter than the stationary variant. Tire beads remain open under
the rim instead of adding invisible internal caps. All shared wheel edges
have coherent winding and no edge has more than two adjacent faces.

Each cabin originally fell from 6834 to 526 triangles; the subsequent cleanup
removes the steering-wheel ring and spokes entirely, as requested. Continuous seat shells replace
intersecting cushion/bolster boxes. Floors and dashboards omit hidden bottom
faces; door panels, headrests, console and gear lever remain.
The handle pair fell from 376 to 88 triangles. No exterior mirrors are invented.

Roof panels gain actual silhouette vertices and a shallow crown. Existing
rounded panel seams are retained: beveling across the imported triangulated
material boundaries caused pinched shading and redundant junctions. Fascia
polygons are clipped with interpolated UVs/colors, and the bumper band is
replaced by an offset skin with dark return walls. This preserves the original
paint and gives visible bumpers thickness and separation without leaving a
coincident original extrusion cap underneath.

Pegase's closed yellow front wings fell from 3632 to 992 triangles. Their
winding is corrected and original inner closures stay below the shells.
The paint samples a plain paint texel, preserving recoloring. All four exterior
models are mirrored; opposite-side livery UVs are retained. Steering wheels
remain on the driver's side. The Abeille duplicate paint triangle is removed.

## Modeled lights and materials

The lamps retain their existing original/HD artwork. The authoring step clips
actual UV-mapped triangles around each lens, replaces the underlying skin with
a shallow curved relief and builds narrow return walls. UVs and vertex colors
are interpolated from the original surface; no new reflector artwork, generic
bulbs, colored discs or transparent overlay replaces the existing image.
The physical outline follows that image rather than a separately sized sphere.
Erriso's paint retains the rounded source model's authored corner-normal field
through bumper reconstruction and lamp UV cuts. New paint vertices interpolate
that field instead of recomputing faceted normals at the new topology boundaries.
Lamp surfaces keep their own curved normals.

`LAMP_LENS` is an opaque, neutral textured surface (roughness 0.38). It keeps
the full lamp texture and the existing luminous UV regions from
`src/render/car_lamps.c`, preserving headlight, tail and brake behavior.
It does not use the cabin-glass Fresnel/tint path or erase the atlas pixels.
The earlier experimental reflector bowls, sampled-color emitters, transparent
headlamp covers and uniformly red rear covers have been removed.
Cabin glazing retains `CLEAR_GLASS`; upholstery uses `INTERIOR`, body paint
uses `COATED_PAINT`, and wheels use `SOLID_RUBBER`/`SOLID_METAL`.

New surface classes do not inherit base-atlas HD material properties. An old
opaque/rough HD atlas must not turn transmitting glazing into an opaque pane.
Texture and paint overrides remain available, and an explicit surface-slot
material override still takes precedence. Legacy surface overrides retain
their previous behavior.

## Runtime detail selection

The fourteen local authored player banks reserve unused modern shadow-plate slot 1 for
the distant body and wheel slots 4/5 for distant front/rear wheels. Near wheels
use 2/3 or the lighter fast variants 12/13. Every selector remains populated.
Native rendering selects the distant assembly beyond 350 world units, using
the closer active camera when a mirror is present. Selection operates on the
GPU renderer's owned scene copy, preserving simulation/interpolation state.

This local authored-bank selection does not rewrite session-provider or
unmodified external-mod geometry. Menu, near race views and attached mirrors
retain the detailed model. The GPU regression verifies both body/wheel slots
and a reduction of submitted car vertices in a distant view.


## All upgrade grades

Each upgrade retains its own widened body, aero parts, livery UVs, wheel radius,
width and original assembly centers. Interior, glazing, textured lamp relief,
materials and wheel construction match the base rework. Source corner normals
are transferred to the rebuilt paint. The curved wide-body arch shells are retained; coplanar window grids are
merged before adding pane curvature and seals. All complete upgraded cars
remain below 18,000 triangles, including the cabin and four wheels.
No mirrors absent from the source are added.

| Upgrade (zero-based game variant) | Bank | Near triangles | Distant triangles |
| --- | ---: | ---: | ---: |
| Erriso 1 | 12 | 8232 | 4170 |
| Erriso 2 | 14 | 15104 | 10892 |
| Erriso 3 | 16 | 16040 | 11930 |
| Abeille 1 | 20 | 8342 | 4104 |
| Abeille 2 | 22 | 8222 | 4048 |
| Pegase 1 | 26 | 9642 | 5556 |
| Esperanza 1 | 30 | 7958 | 3944 |
| Esperanza 2 | 32 | 7968 | 3954 |
| Esperanza 3 | 34 | 16094 | 11728 |
| Esperanza 4 | 36 | 15822 | 11600 |

Generate all upgrades with `--upgrades --no-render`, or restrict one family with
`--upgrades --car erriso --no-render`. Each grade has separate OBJ/MTL and Blender
files. Source and output hashes remain in the local reworked provenance record.

## Authoring and provenance

`tools/blender/realistic_cars.py` runs inside Blender in background mode. The
user explicitly approved this authoring exception on 2026-11-14. Runtime,
import, ordinary builds and tests use the compiled toolchain and do not require
Blender or Python. `--no-render` exports/saves authoring files without spending
time on studio renders; omit it for front/rear review images.

```sh
build/tools/Blender.app/Contents/MacOS/Blender --background --threads 4 \
  --python tools/blender/realistic_cars.py
cmake --build build/release -j 8
```

The optional `RAGE_EMBED_REALISTIC_CARS` development switch uses all 112 local
OBJ exports when present. The compiled `rage-mesh-obj` importer generates the
native assets. Without local authoring exports the existing modern authored
registry remains buildable. No player-run authoring command is introduced.

All combined models, including source geometry and packed reference textures
in Blender files, remain **reworked**. They are ignored local authoring assets;
the target delivery is an external mod, not the base release. Per-file source,
script and output hashes are recorded in local `provenance.json`, with routing
under `assets/provenance.json`. This revision grants no publication rights.

## Validation

`authored_car_asset` checks all fourteen complete player assemblies: triangle budgets,
LOD reductions, no degenerate/duplicate triangles, coherent shared wheel
edges, material bindings and textured lens UV ranges
at every original lamp, Pegase paint/symmetry and retained hood decal UVs.
It also checks camera/mirror LOD decisions and untouched unrelated banks.

`modern_material_uniform` checks all fourteen player banks' textured front and rear lamps,
including tail-to-brake intensity. `render_material` checks HD property
isolation and preservation of original lamp pixels. `native_car_showroom` captures all fourteen grades in the native car-selection
screen and verifies race-bank/material/wheel use; it exercises
logic and unlocked presentation. `authored_car_lod_runtime` verifies actual
near/distant native GPU draws. Rendering tests run headless with dummy audio.

The inherited multi-surface body is not asserted to be a single watertight
solid: glazing openings, panel seams and independently fitted parts retain
separate boundaries. Geometry checks distinguish those boundaries from
invalid shared-edge winding and duplicate faces.

## Geometry cleanup

Fascia and lamp return walls now exclude collinear edges shared with adjacent
patches, including differently subdivided seams. Boundary matching uses a
0.001-unit tolerance independently of vertex coordinates. Window seals omit
internal end caps. Erriso front fascia returns retain the painted material
and interpolated UVs instead of the dark interior material. Reprojected paint
normals are accepted only when facing the new surface; perpendicular returns
retain their own normals. Cabin steering wheels have been removed.

Across the fourteen detailed bodies this removes 6,814 triangles (74,614 to
67,800), without reducing the wheel meshes. The geometry regression check also
rejects corner normals that point into their triangle. Shared junctions remain
where separate decals, rear lips, seals and fascia returns meet; the meshes are
not intended as watertight fabrication solids.
