# Native menu artwork

The canonical 2048×1024 atlas uses straight RGBA alpha. It contains only independently generated own artwork: the approved position family (1–3 v3, 4–12 v2) and the reference-free top-view wireframe. It contains no car textures, game models, logo, disc screenshots or third-party UI sprites.

Reproduce with the compiled host tool:

```sh
cmake --build build/release --target rage-menu-art-build
build/release/rage-menu-art-build docs/prototypes/assets/menu/car-wireframe-top-v1.png docs/prototypes/assets assets/ui/menu/runtime/atlas.png
```

Ranks occupy 512×256 cells in three columns and four rows. The wireframe occupies x=1536, y=0, width=512, height=768. The normal CMake build embeds this checked-in PNG; no editor, download, script interpreter or extra user input is required at runtime or in cross builds. The game lazily decodes one 8 MiB CPU atlas; the menu surface uses it directly, without a second artwork GPU atlas.

The source paths, checksums, prompts and complete generated reference chain are recorded under assets/provenance.json (ui.menu.runtime-atlas.v1 and its source records). The project owner authorized these independent assets for the modern game. This does not grant an open asset licence: see LICENSE.md and docs/asset-distribution.md. Existing source licensing records remain applicable. The real Rage Racer logo is imported separately from the player's disc and is excluded from this atlas.
