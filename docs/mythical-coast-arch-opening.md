# Mythical Coast triumphal arch opening

Corrected preview: `output/fleet-realism/Rage-Racer-HD-v42.rrhd`.

The v41 building-shell authoring scope accidentally included the triumphal arch
at road point 266, near the end of the first straight. Closing its boundary
loops sealed the central passage. It is an intentionally open architectural
structure, not an incomplete solid building.

The corrected plans exclude this component. Exactly two generated patches
(619 triangles) are removed from each of six terrain variants. Original arch
faces remain unchanged. A separate triangle-stream multiset comparison checks
that every other triangle, including completed walls/roofs elsewhere and the
rounded road, remains byte-identical. All texture and car bindings are retained.

`assets/tracks/mythical-coast/protected-openings.txt` defines the protected world
bounds around this arch: minimum X/Y/Z followed by maximum X/Y/Z. The compiled
`rage-building-shell` tool accepts this optional file after the output path and
rejects any generated triangle whose bounds overlap it. Existing input geometry
is preserved and may occupy the region. This is intentionally conservative and
specific to audited open structures.

New authoring plans: `building-shells-openings-BANK.txt` under the same asset
directory. The old v41 plans remain unchanged so its provenance can still be
verified. Runtime/player workflows do not change.

Verification:

- Original v41 plan fails the compiled protected-opening check and publishes no
  output. All six corrected plans pass.
- Every corrected bank has precisely 619 fewer triangles, all within the arch
  bounds; there are no new triangles or changes elsewhere.
- Native hidden/silent 2560×1440 captures view the arch from both directions
  in all six classes.
- `building_shell`, `mod_manifest`, `hd_pack`; package creation, installation
  and integrity verification.

Exact hashes and reference chain:
`assets/tracks/mythical-coast/arch-opening-authoring.json`.
Evidence: `output/mythical-coast-arch-fix/`.
All content remains **reworked**, for external RRHD distribution, with publication
rights subject to separate review.
