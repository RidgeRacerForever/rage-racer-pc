# Modern asset distribution

Project direction agreed on 2026-11-13. This is the target distribution contract,
not a statement that the current build already satisfies it or that an asset
has received legal clearance. Classic remains a separate project.

## Three categories

| Category | Definition | Delivery |
| --- | --- | --- |
| `own` | Independently created project content with documented rights to distribute it. | Included in the Modern game package. |
| `reworked` | Content based on existing game assets: edits, remeshes, upscales, repainting, reference-based reconstructions or other adaptations. | Separate mod packages downloaded from an external mod server; not embedded in the executable or base release archive. |
| `original` | Unmodified game content imported from the player's legally obtained disc image. | Imported locally; not included in release archives or mod-server packages. |

The long-term target for `original` is **music and sound effects only**.
Textures, track geometry, car geometry, HUD, menus and other visuals must migrate
to independently authored `own` content or separately delivered `reworked`
content, according to their actual provenance. The current release still
imports many visual assets; this is a migration, not an accomplished state.

Changing geometry does not by itself establish independence. An edited exported
mesh remains `reworked`; a genuinely independent model can be `own` after its
source/reference history and rights are checked. File extensions, polygon count,
AI generation, a different author or a new filename do not determine category.

## Distribution category and legal review are separate

Hosting a mod on an external server is still distribution. The server location
and the label "mod" do not grant permission to publish an adaptation. Both base
release content and external packs require documented grounds for publication.
A missing grant or unclear source history is a release-review issue, not a fourth
asset category. Keep such content out of an approved distributable set until
resolved. This policy does not assert that a particular adaptation is lawful or
unlawful; that assessment depends on its rights and relevant jurisdictions.

The original disc input requirement is retained. Local extraction/conversion is
not blanket legal clearance for distributing the original files, the converted
files, the game code, or trademarks. Replacing visuals also does not settle the
separate status of the program's code or the Rage Racer name/logo.

For AI work, keep the complete prompt, supplied image references and their
provenance, tool/provider, date, source output and subsequent edits. Reworking
an original sprite through AI remains `reworked`. Siblings of our independently
generated rank artwork keep the same independent reference chain, subject to
review; the mere absence of an uploaded game sprite is not a legal guarantee.
Use broad art direction for new work rather than requesting copied logos or
specific retail artwork. Provider output terms are not a warranty of exclusive
copyright ownership or third-party clearance.

## Records

`assets/provenance.json` starts the inventory. Each game-content record needs:

- Stable ID and `own`, `reworked` or `original` classification.
- Source files and SHA-256 for distributable binaries/images.
- Author/tool and all source/reference/parent dependencies.
- Rights holder or applicable permission/terms, with evidence retained.
- Required notices/attribution and any use/modification restrictions.
- Independent review status; classification is not an approval flag.
- Expected delivery channel, current packaging and target migration action.

The initial inventory is scoped to this UI work and observed distribution
issues. It is not an exhaustive asset audit or an automated release gate.
No new project-wide license is granted by this document or registry;
`LICENSE.md` currently records that none has been selected. A redistribution
license for project-authored assets must be recorded explicitly before they
are represented as openly licensed.

Fonts/codecs/libraries retain their own licenses and required notices. Bundling
an OFL font does not make that font our copyright or change the license of
independently drawn UI. Their license records accompany the content inventory.

## Implementation sequence

1. Inventory existing embedded, packaged, downloaded and disc-imported content;
   establish sources before treating any "authored" file as independent.
2. Package reviewed `own` content with the game and its notices.
3. Move `reworked` payloads out of embedded/base-package paths into versioned,
   separately delivered mod packs, after distribution rights are reviewed.
4. Resolve/install required mod packs through the in-game flow and existing
   compiled importer; validate versions/hashes and cache for subsequent runs.
   No separate launcher, authoring command or manual asset generation is needed.
5. Keep `original` imports local. Replace their visual uses until only audio
   remains in the original category. Missing assets must produce an actionable
   in-game state; no silent fallback to Classic.
6. Add a compiled release check over the registry and actual package/executable
   inputs. Checking ZIP filenames alone cannot detect an embedded car mesh.

Download separation is not implemented by this document. In particular, the
current default `RAGE_EMBED_AUTHORED_CARS` build option can embed meshes under
`assets/cars`; authoring documentation describes exported original geometry
and packed original references. These cannot be certified as independent `own`
content merely because the option or folder says "authored". Review and migrate
that path before asserting compliance with this shipping policy.

## Initial observations

- The generated rank family has saved prompts and a project-generated reference
  chain. The modern native menu now embeds this own family together with the
  independent menu wireframe in assets/ui/menu/runtime/atlas.png. The project
  owner authorized its runtime use; the registry retains source prompts and
  hashes. No open project asset licence has been selected.
- The generated race HUD family was approved by the project owner on 2026-11-14
  as independent own content for bundling. Its canonical atlas is embedded in
  the executable; source prompts, mechanical derivation and the distribution
  authorization are recorded under assets/ui/hud and in the registry. The
  contextual screenshot mockup is excluded from the shipping inputs.
- New native chrome and procedural decoration have no disc-sprite inputs;
  similarity/reference history still belongs in the review record.
- The actual main-menu crest is currently decoded from the user's loaded disc
  atlas (`menu_logo.c`): `original`, not project-owned artwork. Its visual use
  needs migration to meet the final audio-only original-content target.
- Car OBJ/Blender authoring includes exported/retained original sources and
  embedded references. These are initially routed as `reworked`, pending a
  per-file audit; CMake currently embeds them by default when present.
- Existing HD packs and contributed launcher/application art require their own
  source/grant review; a README credit alone is not proof of all required rights.
- The new native UI embeds IBM Plex Sans. Its existing OFL notice was present
  in source but absent from the shared release-docs list; this audit adds it.

## Primary references checked on 2026-11-13

- [OpenAI Europe Terms of Use](https://openai.com/policies/eu-terms-of-use/):
  input rights, output ownership as between parties, non-uniqueness and user
  responsibility. The actual account/service's applicable terms must be retained.
- [OpenAI Services Agreement](https://openai.com/policies/services-agreement/):
  the alternative business/API contract must not be confused with consumer terms.
- [SIL Open Font License 1.1](https://openfontlicense.org/open-font-license-official-text/):
  redistribution conditions and font notices.
- [U.S. Copyright Office: derivative works](https://www.copyright.gov/circs/circ14.pdf):
  new material does not itself establish rights to underlying material. This is
  a U.S. reference, not a universal determination for every release territory.
