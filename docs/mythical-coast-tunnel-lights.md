# Mythical Coast tunnel materials and lighting (HD v44)

The two tunnels use a new 1024² concrete/metal/diffuser atlas and a separate
1024² repeated ceiling strip. The texture layout and existing geometry are
retained. Private material descriptors identify all six class variants,
including the shifted class-6 material indices. This replaces 144 texture
bindings; unrelated textures and every mesh binding remain unchanged.

Ceiling lamp centres are interpolated from the actual imported/reworked mesh
UV triangles. The rock tunnel's repeating ceiling strip and city tunnel's
recessed two-lamp panel have distinct semantic coordinates. Split triangles
and overlapping source faces do not create duplicate lamps. Walls reusing
that atlas are rejected. These positions are cached during asset preparation,
not rebuilt during high-FPS presentation. Source/session/track retirement
invalidates the cache; a failed mod scan is remembered until retirement.

The cache contains 230 sources for each current class bank and occupies about
10 KiB. Selection uses live instance transforms and camera distance. At most
**8 nearby ceiling lights** are uploaded, in addition to the existing **72
vehicle-light slots**. Distant lights fade before retirement. Main and mirror
views share the selected sources and independently frustum-cull their light
spheres. A down-facing cone confines the light below the roof. These lights
illuminate surfaces through the existing local-light shader without extra
passes or shadow maps. They do not add any geometry triangles. As with the
existing car lights, they do not cast local-light shadows; nearby surfaces
within an unoccluded cone can receive light across an obstruction.

Ceiling diffuser rectangles use a luminance-masked emission mode so metal and
concrete stay non-emissive. The mask works with imported and HD textures.
Low-memory mode can suspend the HD pack and retain real tunnel lighting on
imported geometry in the modern renderer. Classic is unaffected.

## Verification and performance

`tunnel_lights` tests UV interpolation across subdivided faces, duplicate
triangles/views, rejection of walls/other asset banks, class aliases, transforms,
nearest-source budget and distance culling. The material-uniform test checks
ceiling masks and that vehicle materials receive none. ASan/UBSan checks pass
for the algorithm and all six real terrain banks. Native captures cover both
tunnels for classes 1 and 6. Runtime checks cover both tunnels, an outdoor
section and the low-memory profile; GP and Extra GP complete two laps each.

A local paired test at 2560×1440, with the same final textures and frozen camera
inside the rock tunnel, measured median frame intervals of **5.56 ms off** and
**5.91 ms on**, about **0.36 ms** difference. CPU preparation medians remained
about **0.69 ms**. The runs use hidden Metal windows, dummy audio, 399 sampled
frame intervals and 500 CPU preparation repetitions. Frame intervals include
pacing and host/GPU load, rather than isolated GPU timestamps; this is not an
FPS guarantee for other systems. `lighting.tunnel_lights=0` allows comparison
without changing materials.

## Deliverables and provenance

- External mod: `output/fleet-realism/Rage-Racer-HD-v44.rrhd` (all v43 content
  plus tunnel textures), installed in `output/fleet-realism/installed-v44`.
- Authoring, exact hashes, prompt, references, texture transforms and evidence:
  `assets/tracks/mythical-coast/tunnel-authoring.json`.
- Interactive native 1440p comparison:
  `output/mythical-coast-tunnels/comparison.html`.

The atlas was reworked from a player-disc reference using built-in image_gen;
compiled `rage-texture-tile` resizes and expands the original texture window.
Its category remains **reworked**, external mod only. The local preview does
not grant publication rights. This requires the updated modern-renderer build
for real illumination; the RRHD contains textures, not executable lighting code.

## v45: separate the rock-tunnel road material

The lower atlas rectangle (V=192..255) used by material 117 is asphalt,
not wall concrete. The v44 broad atlas replacement incorrectly changed the
road's lane paint and introduced transverse panel seams. v45 gives this road
material a new independently generated asphalt tile, without baked light bands,
with bright continuous yellow edge lines on dark asphalt. The full 1024² page
contains four vertical repeats of a 1024×256 tile; it contains no original
atlas pixels. Source image, exact prompt, empty reference list and transform
chain are retained. This texture is recorded as own, with distribution review
pending; the complete existing track mod remains reworked.

All six class banks (class 6 uses material 115) and all four variants use this
road material. Every other v44 texture binding and the lighting implementation stay unchanged.
Only UVs and material indices on 48 existing rock-tunnel paint triangles per
bank are registered to the bright stripe of the new road page. Positions,
normals, colours, triangle order/count and city paint remain exact. City tunnel materials 88/89 are untouched.
The updated external mod is output/fleet-realism/Rage-Racer-HD-v45.rrhd;
its source chain and binding audit are in
assets/tracks/mythical-coast/tunnel-road-fix-authoring.json.
