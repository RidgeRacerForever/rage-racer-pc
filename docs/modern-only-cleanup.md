# Modern-only cleanup

The main application now has one renderer. Classic remains a separate local
repository in `classic/` and is neither built nor linked by the main project.

Removed from the main runtime:

- Classic polygon presentation and its pause-label reconstruction.
- Classic polygon correspondence/interpolation and capture metadata buffers.
- F10 switching, its automation hooks and the renderer row in Esc settings.
- Duplicate Classic presentation, FPS and loading-screen test routes.

Legacy `renderer=classic` and `renderer=compat` preferences normalize to Modern.
A missing explicit native-asset cache still fails startup; legacy preferences
cannot bypass asset validation. The compiled disc importer remains the normal
startup path. Frame-rate and screen-effect settings keep their live update path.

The retained `model_packet_bridge.c` is the portable original-game model
submission bridge used by captures, diagnostics and menu previews. It is not an
alternate renderer. The bitmap HUD, speedometer, original menu artwork and FMV
adapter remain. Replacing this UI/preview plumbing is a separate migration;
removing the selectable renderer does not complete that work.

Validation on macOS with the PAL Track 01 BIN:

- Full build of the game, smoke runner and test targets.
- 474 unit/functional test entries: 470 passed and four skipped for unavailable
  fixture inputs. The three skipped online checks were then rerun with the disc
  supplied: driver overlap, presentation and full race lifecycle all passed.
- Native world, fog, sky, atmosphere, VRAM snapshot, settings GPU, live effects,
  live FPS, ROUND loading, mirror and HUD restoration checks passed.
- Legacy config migration and refusal of a missing native cache passed.
- Production executable with a fresh profile and unrelated working directory
  imported native assets directly from the disc and reached the race.
- Default, enhanced and neutral-brightness captures were byte-identical to the
  pre-cleanup source at `83439a55f`. The old feature-image hashes were stale;
  all three were refreshed after this comparison and visual inspection.

The authored-asset checkout also exposed two existing build/test issues: an
inherited authored-car macro conflicted with the embedded online simulation,
and optional authored cars contaminated synthetic asset-loader fixtures.
The simulation now receives only its own macro value; fixture tests exclude
optional authored meshes. Production car replacement behavior is unchanged.

No Windows/Linux runtime validation or release packaging was performed for this
cleanup branch.

## Follow-up simplification

Removed the singleton renderer enum/field from `RagePortConfig`, its redundant
assignments and its serialized preference. The old INI key remains accepted as
a compatibility no-op, including validation of its historical values. Only
actual presentation settings are carried and compared at runtime.

`ModernPresentationActive` is now the sole readiness API; initialization and
teardown guards remain. Removed the unreachable overlay menu path for an
inactive renderer, renderer-dependent disabled-row styling/help and the public
setting-availability wrapper. Input row bounds checks remain in the model.
Single-value renderer test loops were flattened.

Validation: full build; 474 unit/functional entries with 470 passing and four
fixture skips; eleven focused image, HUD, menu, settings, FPS, loading and mirror
checks passing; clean-profile production startup passing. The custom replay
scenario also passes after correcting its stale START input: the boot already
reaches the interactive main menu before that press, so it was selecting Grand
Prix before the test could choose Custom. The old script reproduced this
failure with the pre-cleanup executable.

Further candidates are diagnostic 3D face snapshots (separating frame-readiness
metadata from optional geometry dumps) and the remaining menu-preview packet
bridge. These need a dedicated migration because the presenter currently uses
face counts to distinguish 3D scenes and schedule texture snapshots.
