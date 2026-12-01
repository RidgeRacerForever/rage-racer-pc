# Rage Racer PC

This macOS preview offers two renderers for the same game. Download the Apple Silicon ZIP from [Releases](https://github.com/RidgeRacerForever/rage-racer-pc/releases), extract the folder, and open the app you want to play. Both require macOS 14 or later.

| App | Renderer |
| --- | --- |
| **Rage Racer.app** | SDL GPU |
| **Rage Racer Filament.app** | Filament for the 3D race scene |

To switch, quit the game and open the other app. Both use the same local track installation.

## First launch and track download

1. Have your legally obtained Rage Racer disc image ready. For a multi-track dump, keep the CUE and its BIN files together and select the CUE. You can also select the data-track BIN.
2. Open either app and select the image when prompted. The game opens the disc before requesting the track mod from the external asset server.
3. Allow about 249 MB for the download, plus space for installation. The game checks the archive size and SHA-256, installs the track models, and starts. Subsequent launches verify and reuse the installed pack, including offline. Keep the disc image available.

The **1.0-preview.46** track pack covers Mythical Coast, Over Pass City, Lakeside Gate and The Extreme Oval. Its PAL edition supplies the same track models for the supported European, US and Japanese game discs. Car upgrades are separate. The track pack is a mod for use with a copy of Rage Racer you own. The asset server supplies the reworked track models. You supply the disc image.

The game stores tracks under `~/Library/Application Support/Rage Racer/track-packs/PAL/`. If you already tested an older preview, quit both apps and move its `active.txt` out of this folder before launching. This requests the current pack and keeps the previous installation available. A valid installed pack otherwise remains active.

Archive SHA-256 for the track pack:

```text
530f96b6c64916e86675987145aec4dbbef24fa6e7fb219f7abe4bf17ca4837e
```
