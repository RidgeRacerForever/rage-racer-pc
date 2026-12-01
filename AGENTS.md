# Rage Racer PC project rules

## Shipping contract

- A clean release must start by double-clicking it on every supported platform.
- The only game data a player may be asked to provide is their legally obtained
  Rage Racer CUE or Track 01 BIN image.
- The game must generate every native asset required by the modern renderer
  automatically after that selection and then start in the modern renderer.
- Missing generated assets must not be worked around by silently falling back
  to the classic renderer or by asking the player to run a separate command.

## Modern asset distribution

- Record game-content provenance under `assets/provenance.json` using exactly
  three categories: `own`, `reworked`, `original`. See
  `docs/asset-distribution.md` for the target contract and migration status.
- Bundle independently created `own` content only with documented distribution
  rights and required notices. Record AI prompts and the full reference chain.
- Deliver `reworked` game-derived content through external mod packages rather
  than embedding it in the executable or base game archive. External hosting
  does not grant publication rights; review those separately. Distribute mods
  for use with a legally obtained original copy of the matching game. Verify
  the disc in the game before requesting its mod package.
- Import `original` content from the player's legally obtained disc. The target
  is music and sound effects only; current visual imports still need migration.
- A remesh, upscale or AI transformation of an existing game asset remains
  `reworked`; do not classify it as `own` based only on the tool or amount of work.

## Implementation constraints

- Runtime, asset import, tools, builds, and tests must be implemented in C or
  the repository's existing compiled toolchain. Do not add or require Python,
  an embedded Python interpreter, PyInstaller, or Python-based helper programs.
- Remove existing Python components only after their behavior and regression
  coverage have compiled replacements, so the migration remains testable at
  every commit.

## Automated game runs

- When launching the game for tests, use no audible audio and no visible window.
- Set `PSYZ_HEADLESS=1` and `SDL_AUDIODRIVER=dummy`; retain the real GPU backend
  when rendering or capture coverage needs it. Do not use visible or audible
  test runs unless the user explicitly requests them.

## Road sign artwork

- Blocklisted for remastering road signs: Potrace per-channel contour tracing
  from low-resolution tiles (the preview.24 method). Use ImageGen with the
  original signs as references and verify symbols and lettering in-game.
