# Pegase and Erriso geometry corrections

Authoring remains in `tools/blender/realistic_cars.py`; these game-derived
Blender sources and exports remain **reworked** assets for external mods.

## Current result

Pegase banks 24/26 use the original approved front-wing profile again: crown
46, maximum half-width 19 and front endpoint Z=387 in model coordinates.
The larger 55/25/Z=402 profile and the associated nose/liner changes were
reverted. Wheel sizes and steering behavior are unchanged.

Erriso's experimental transverse-coordinate deformation was removed. Its
source has T-junctions: deforming the samples on one side of an edge without
matching the adjacent face can open cracks. The arch position and UVs now
remain exact. A localized smoothing of the exterior normal field addresses
the pinched highlight on the base/grade-1 forward arch. The front bumper's
added relief tapers out before the wheel opening instead of extruding its
edge. Tapered return faces are sanitized before conversion to BMesh, avoiding
repeated corners and zero-area quads.

## Validation

`authored_car_asset` checks the compiled fleet for symmetry, duplicate and
degenerate triangles, inward normals, lamp UV coverage and mesh budgets.
`native_car_showroom` and `authored_car_lod_runtime` cover runtime selection
and distance meshes. Native-renderer visual evidence is in
`output/car-corrections-v2/`.

The earlier sampled tyre-volume check was removed from the acceptance suite:
it motivated an unwanted silhouette change and did not establish that the
reported visible defect was wheel clipping. The older review and enlarged
fender captures are superseded, not evidence for this revision.
