# Own HUD validation — 2026-11-14

Validated on macOS using the Release build and Metal. All automated game runs
used PSYZ_HEADLESS=1 and SDL_AUDIODRIVER=dummy. No visible or audible test runs.
Classic and the existing car-asset sources were unchanged.

- Release build passed with the embedded own atlas and strict warnings for
  the new HUD library. The generated C byte array uses short physical lines
  for MSVC compatibility; cross builds do not execute the authoring tool.
- Unit/functional suite: 475 registered tests, 474 passed, one fixture-dependent
  render-angle test skipped. This includes source-to-canonical-art reproduction
  and the isolated native online start/finish/results/next-round lifecycle.
- Both targeted GPU/session tests passed: actual premultiplied sprite drawing,
  transparent central/instrument areas, atlas reuse and offline-VRAM isolation.
- Source PNGs, canonical atlas and region table are present. Reproduction uses
  only the four approved source images; all semantic pieces are nonempty,
  nonoverlapping and in bounds. Pixels satisfy premultiplied-alpha invariants.
- PAL gameplay captures at 1280x720 and 2560x1440 show new labels, counters,
  lap times and time limit with the existing HD speedometer. Own artwork also
  works without the HD pack; that pack remains independent.
- Actual countdown and Time Attack finish/replay were captured. READY/3/2/1/GO,
  wrong-way/finish/replay, HUD options, 4:3/16:9, anchors and one to six laps
  have layout coverage. Finish keeps the final lap time instead of reading an
  empty next-lap slot. World-publication checks report zero CPU car instances
  during the no-rivals Time Attack replay.
- The real GPU game ran against the isolated lifecycle fixture, including
  classified finish, results and the next round. Its own HUD and existing
  online tachometer were captured. No public multiplayer server was used.

Evidence is in build/hud-correction/own-hud-*.png (not shipped) and the
/tmp/rage-own-hud-*.log task logs. The source/ownership records are in
assets/ui/hud/generated-v1/generation.json, assets/provenance.json and
own-hud-assets.txt. Windows/Linux/Android runtime execution was not performed
in this session; this is not a cross-platform release certification.
