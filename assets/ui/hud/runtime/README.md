# Bundled own HUD

`atlas.png` is the canonical 2048×2048 **premultiplied RGBA** atlas prepared
from the four approved sources in `../generated-v1`. `regions.inc` assigns
semantic pieces to rectangles; no original game UVs/pages are used.

Build the compiled host tool and reproduce these files:

```
cmake --build build/release --target rage-hud-art-build
build/release/rage-hud-art-build assets/ui/hud/generated-v1 assets/ui/hud/runtime
```

The regular build embeds the canonical PNG through CMake; it does not execute
the authoring tool, including in Android/cross builds. The game decodes the
embedded PNG and uploads it once per GPU-device lifetime. No external asset
files, downloads, editor commands or additional player data are required.

Source PNGs remain unchanged. Preparation removes isolated alpha flecks and
retains soft coverage near solid artwork, adds transparent gutters, resamples
and premultiplies pixels before packing. See `tools/rage_hud_art.c` and the
source prompt/provenance records. Bundling was approved by the project owner
on 2026-11-14; the shared release notice is `docs/own-hud-assets.txt`.

Use the same command with `--verify` to reproduce the approved source chain in
memory and compare it with the canonical atlas/regions without writing files.
This is also covered by the `own_hud_asset_sources` test.
