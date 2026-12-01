# Original-style HUD artwork — approved v1

New, text-prompted artwork generated with the built-in image_gen tool. The
original HUD and the accepted upgraded speedometer were inspected for art
direction. No existing image was supplied to the generator. Exact prompts and
SHA-256 hashes are in generation.json; distribution review is recorded in
assets/provenance.json. This documentation does not grant a license.

- labels.png — RANK, RECORD, LAP, BEST LAP, TOTAL TIME, TIME ATTACK on red strips;
  floating white TIME LIMIT and LAP TIME.
- rank-digits-gold.png — ten gold position numerals, 0–9.
- timer-digits-white.png — ten white timer numerals, colon, dot, slash, minus,
  plus, apostrophe, double quote and percent.
- race-announcements.png — READY, GO!, FINISH, WRONG WAY, REPLAY and 3/2/1.

All files are RGBA PNGs with actual transparent backgrounds. English text and
all requested digits were visually checked. Source files are kept unchanged.
The project owner approved bundling these independently generated assets on
2026-11-14. The compiled preparation tool builds the canonical runtime atlas
in ../runtime with semantic regions, clean alpha gutters and normalized
rendering. The game composes live numbers and timers from these pieces.
Generated grid spacing is not an engine layout contract.

The existing upgraded speedometer is deliberately not regenerated or replaced.
The rejected charcoal-panel HUD has been removed from the game. The own HUD is active in races, replays and online sessions. Music,
menu resolution, Time Attack replay and record keyboard fixes remain.
