# Bayonet shading symmetry and coherent tunnel roads (HD v47)

Bayonet's coated body positions and triangle topology already mirror across X.
Its exported corner normals did not: mirrored rear corners differed by up to
72–86 degrees across its three grades. `rage-mesh-symmetric-normals` pairs
mirrored triangles and their individual corners, preserving hard edges. It
copies the +X normals to −X and normalizes center-plane normals. This changes
only the normals of coated body surface 8, not positions, UVs, materials,
liveries, indices or counts. All six near/far external meshes are corrected.
The CMake import pipeline applies the same compiled postprocess to the six
Bayonet OBJ exports, so a future export or embedded fallback retains the fix.
Editable OBJ/Blender sources are preserved. Interiors and their deliberate
steering/seat asymmetry are not mirrored.

Both Mythical Coast tunnels and their immediate approach/portal road materials
now use the actual exterior material 144 asphalt. Its road quarter is repeated
into the road UV windows. The existing exterior paint supplies a dedicated
paint window, sampled away from asphalt edges to avoid dark mip bleed. The
source is derived from the game; these registered atlases remain **reworked**.
Both environment palette variants follow the exterior equivalents. The old
blue/purple rock-road and yellow city-road vertex tints are neutralized to 127,
with alpha retained. Colour now comes from modern lighting. Positions, normals,
indices and counts remain exact across all six class terrain banks. HD-required
material flags keep custom UV registration out of the disc-only fallback.

Ceiling spot RGB is now (3.0, 1.9, 0.16), and diffuser emission is
(0.95, 0.68, 0.10): a yellow sodium-style appearance. The existing eight-light
budget, culling, attenuation and geometry are unchanged. There are no added
triangles, bigger textures, lights or per-frame allocations.

Validation: eight targeted CTests including hard-edge/UV symmetry fixture,
exclusive output and asymmetric input rejection, tunnel-light colours, material
uniforms, rmesh, HD package, and GPU shader-layout/hash contracts. Separate byte
audits cover all twelve meshes and CLI deterministic/exclusive/wrong-scope
behaviour. Native Metal hidden/silent 1440p captures cover both tunnels,
approaches, the final class and Bayonet grades 1/3. GP and Extra GP each finish
two automated laps. The package is created, installed and verified through the
production CLI.

Current deliverables:

- `output/fleet-realism/Rage-Racer-HD-v47.rrhd`
- `output/fleet-realism/pack-v47-complete`
- `output/fleet-realism/installed-v47`
- `assets/tracks/mythical-coast/bayonet-tunnel-refinement-authoring.json`
- `output/bayonet-tunnel-refinement/comparison.html`

The updated native build is required for the sodium-light colours; the RRHD
contains the road and car mesh changes. No Classic code is changed.
