# Realistic HD fleet completion

This work upgrades every remaining rival body to the accepted player-car standard:
geometry, visible cabin behind new glazing, modeled lenses, new wheels, HD livery,
and correct native-renderer materials. The older rounded-fleet migration is not
proof that this later realistic/HD pass is finished.

Scope includes all 28 rival source bodies in the rounded catalog: nine Compact
A/B/C class variants and nineteen rival variants of the named player cars.
Every registered class/course alias must also receive suitable texture and lamp
bindings, including classes that reuse geometry with a different atlas. Existing
13 player cars and 19 upgrades must remain intact.

The working inventory is `output/fleet-realism/status.json`; source renders,
texture references, material identities and dimensions are recorded alongside it.
An authored OBJ or a passing generic test alone does not complete an entry.
Completion requires visual native-renderer checks, geometry/material regression
checks, all relevant pack bindings, provenance, and verification of the installed
combined Rage Racer HD pack. Game-derived models and images remain `reworked`.
Runtime/import/build tooling remains compiled; offline Blender authoring is not
a player prerequisite. Automated game runs remain hidden and silent.

## Class-specific lamp geometry

The remaining 41 class/course bindings collapse into 11 additional lamp variants:
Compact A/B/C early bodies in bank 96, Compact A/B/C middle bodies in bank 112,
two early Esperanzas in bank 96, late Esperanza in banks 102 and 112, and Pegase
in bank 94. All four lamp UV rectangles and physical positions differ from each
variant's canonical source. Reusing the canonical mesh would retain wrong lenses.

The offline fleet authoring scripts accept `--key … --bank …` and write separate
`-bankNN` candidates. Body corrections and material IDs use the source geometry's
bank; lens definitions use the target bank. This distinction is required for
Pegase's fender treatment. `rival_lamps.py` reads the same definitions as the
renderer. The canonical files are not overwritten.

The alias plan, native geometry audit and provenance are recorded under
`output/fleet-realism/alias-*.json`. The separate `CPU-alias-geometry-v1.rrhd`
is a local geometry-only QA package, using imported original textures. It is
not the complete HD pack. The v23 combined candidate now includes all 41 extra
body bindings and 82 wheel bindings; the installed-byte audit covers all 156
rival body bindings and 312 wheel bindings in the full fleet. Native on/off
reviews cover the eleven representative alias geometries and the first three
HD aliases (Pro Compact A/B/C, numbers 54/82/44, and Early Compact A/B/C,
numbers 55/27/14), plus Esperanza bank96 #07, alternate bank96 #92 and late
bank102 #09, late bank112 #12 and Pegase bank94 #75. All eleven additional
variants now have their 34 HD palette atlases and representative front/rear
lights-on/off reviews. Full class/course, dynamic and LOD acceptance remains.
Portable v27 contains every alias and uses native bank materials for all 864
model bindings. Its lossless optimizer validates exact RGBA for 941 source
texture files, deduplicates them to 537 unique images and preserves model bytes.
The installed archive is 325,021,016 bytes, below the existing 1 GiB cap.
`installed-optimized-audit.json` checks installed bytes and manifest preservation;
this is separate from full-fleet visual and motion acceptance.

The no-embedded player audit subsequently found that v27 omitted banks 10–36:
Erriso, Abeille, Pegase and Esperanza, including ten upgrades. V28 adds their
308 mesh bindings without changing geometry. It contains all 32 player banks
(13 cars plus 19 upgrades), 704 player parts, 156 CPU bodies and 312 CPU wheel
bindings: 1,172 mesh bindings total. The archive is 353,942,052 bytes. Installed
bytes and preservation of every v27 asset are checked by `installed-v28-audit.json`.

Native player LOD selection now checks for complete near/far assemblies in the
active external pack instead of depending on embedded-car compilation. Partial
overrides, mixed override roots and raw models without a complete replacement
must not select an unrelated distant body or the original shadow plate.
All 32 player variants were captured near and far in the no-embedded build;
`lod-v28/selection-audit.json` verifies body and all wheel components and records
their actual geometry reduction. Fourteen variants do not meet the original
base-Erriso fixture's 30% reduction budget; this is recorded separately from
correct selection, rather than silently treating those budget checks as passes.
The original Erriso test still requires 30%. Its near/far frames are byte-identical
between embedded and no-embedded builds (`v28-embedded-comparison.json`).

Twenty-four class/course runs captured 240 frames using route autopilot, with
48 frames inspected in contact sheets. This is not a physics test or proof that
every CPU body was visible at a useful size. Native main rendering republishes
complete close CPU assemblies; missing CPU far overrides do not cause old
silhouettes to reappear. Experimental CPU LODs are not included in v28.
Detailed CPU motion/livery review subsequently captured all 39 authored CPU
variants (28 canonical and 11 class aliases), six close views each. The camera
follows actual CPU physics without moving the car; capture checks verify changing
position/wheel rotation and exact native body/rear axle/front wheel bindings.
All 234 images were inspected as focused contact sheets. Some individual views
are occluded by traffic or terrain; companion views cover the car. This is sample
coverage, not a proof against clipping in every possible suspension/steering state.
The alternate Hijack's forced Grand Prix profile has zero acceleration; its
motion review uses Extra GP with the same bank/model and nonzero retail
acceleration. No AI gameplay values were changed to pass the test.
Evidence: `motion/follow-v2/visual-review.json` and the referenced capture reports.

Ghepardo player and CPU both retain a single central seat inside the cockpit.
A compiled check confirms the CPU wing cap's four retail UV corners and two
top triangles. Pegase's unused miniature label audit uses native top-down V
coordinates (OBJ import flips V): no intersection across 105 body/wheel bindings
in the five affected banks. Future low-detail geometry must not reuse that island
without correcting it. Extreme low diagnostic views also expose inherited
underbody livery; dedicated underbody detailing is outside this fleet pass.

Alias texture sources come from isolated, silent native marker captures,
decoded by the compiled VRAM extraction helper. Their 34 separate palettes are
listed in `alias-texture-plan.json`; front, rear and side palettes must not be
interchanged. AI prompts and exact input/output hashes are recorded in
`alias-texture-provenance.json` and linked from `assets/provenance.json`.


## Rear feedback revision v32 — 2026-11-17

Only the 19 reported player/CPU variants are included in the new visual review,
under output/rear-feedback/artifacts. Original versus corrected captures are
1700×1080; the interactive review crops them to 1100×720 without resampling.
Accepted fleet members are omitted.

Fatalita wings retain the retail profile and UV direction. Squaldon's thin lip
is closed, dark and retains the retail silhouette; its windows and all Acceron
windows have substantially reduced transparency. Acceron's final-grade wing
uses the original UVs. Esperanza grade 2/3 glass is four planar convex panes
(12 triangles), removing the alternating triangular highlights. Bayonet's rear
deck samples plain paint. Istante hardware is neutral steel, with green paint
regions still controlled by the colour mask. Bulshade's hatch ornament is
restored and rear fender streaks/reflections reduced.

CPU Esperanza94 uses the correct original red/orange CLUT images, enlarged
faithfully rather than regenerated HD detail. Hijack94/112 and Acceron96 have
dark underbody material instead of stretched livery; Ghepardo94 has a recessed
continuous rear bulkhead. Its intended side recesses remain.

The external candidate is Rage-Racer-HD-fleet-v32-complete.rrhd. All content
remains reworked; see assets/provenance.json for hashes and input chains.
The binding audit compared 1172 mesh bindings: exactly 20 expected bindings
changed, and accepted meshes remained byte-identical. Mesh audits report no
degenerate triangles or invalid normals. Native showroom/browse and car asset
slot regression checks passed (4 tests). Hidden silent GPU captures cover the
final geometry/material changes. These checks do not cover every steering,
suspension or lighting state.


### Acceron / Bayonet follow-up v33

All four player Accerons and Bayonet now have four planar glass panes with
uniform normals facing outward. A compiled check validates all ten near/far
bindings: each has four plane groups, consistent normals, upward-facing sloped
glass, and no non-planar vertices. The generic mesh audit reports no degenerate
triangles or invalid normals.

The previous Grade 4 wing height cut removed fragments of subdivided faces
while selecting no complete source quads. Its replacement is now selected by
retail material face identities 10/11/12, preserving the full profile and UVs.
Bayonet's generated chrome frame, hinges and filler are removed from the rear
engine cover; only two groups of three restrained vents remain. Its primary
body-paint mask is retained rather than using the secondary accent colour.

Only these five variants appear in the new before/after/front review under
output/acceron-glass-fix/artifacts. The package is
Rage-Racer-HD-fleet-v33-complete.rrhd; ten of 1172 mesh bindings changed.
Other model bindings are byte-identical to v32.


### Fleet glass rendering correction — 2026-11-17

The triangular patches were principally a shared transparent-surface ordering
bug. Only Vainqure used the depth-writing blended-glass pipeline. Other cars
allowed farther window triangles to blend over the nearest pane, exposing
triangulation and making opacity appear ineffective. The native GPU renderer
now uses the same depth-writing pipeline for clear glass on every player and
CPU vehicle. Other transparent surface types keep their existing pipeline.

Controlled captures of Fatalita, Istante and Squaldon use identical v33 models,
materials, camera and frozen race state before/after the renderer-only change.
They demonstrate the correction without modifying the meshes. The current
v33 RRHD archive remains byte-identical; no new car package is required.
Evidence, complete capture inventory, model identities and source/package
hashes are recorded in output/fleet-glass-review/review-report.json. The
comparison widget includes only visibly corrected examples. Material tests
and native player/CPU showroom checks passed (4 tests).

Final coverage: 71 rear/side variant captures, plus 17 front/side views.
All 88 captures completed; CPU bank/model identity was checked against the
requested inventory. Five rear and two front contact sheets were inspected.
This samples fixed review cameras rather than every gameplay state.


### Istante rear window v34

The base Istante rear pane (native Y=63..95, Z=62..79) shared a retail
paint palette and was incorrectly kept as coated paint. Its generated atlas
therefore coloured the pane gold/green. It now uses neutral clear glass on
the same 22 triangles, with a dedicated .94 opacity. The authoring generator
recognises this geometrical window region on future exports.

A compiled regression compares v33/v34 meshes as triangle sets: positions,
triangle counts and attributes outside the rear pane are unchanged for both
near and far meshes. All 22 rear triangles use neutral outward-facing glass.
Only 2 of 1172 bindings changed; other models and every atlas remain intact.
The Grade 2 engine-cover construction and already glazed CPU variant were
checked against their own source and retained. Three native GPU angles were
reviewed. Evidence: output/istante-rear-glass; external package v34.


### Squaldon rear fascia v35

The rebuilt upper lip was already black, but its vertical backing above the
rear light still sampled invented yellow vent artwork in the HD atlas. The
28 existing fascia triangles now use opaque black material, consistent with
the retail rear panel. The physical rear lamp keeps its original mesh and UVs.
The same selection is applied by the authoring generator on future exports.

A compiled v34/v35 triangle-set comparison confirms unchanged positions and
triangle counts for near/far bodies. It checks that only the fascia material,
colour and UVs change; all lamp and other triangle attributes remain intact.
Only 2 of 1172 bindings change. Three hidden native GPU angles were inspected.
Evidence: output/squaldon-rear-lip; external package v35.
