# Modern track prototype

A track is a self-contained glTF 2.0 binary (.glb), with geometry in metres and Y up. The active glTF scene has an extras.rrTrack object with version (1), id (stable string) and an optional inspectionPath (ordered XYZ positions for the viewer camera). Put the display name in the glTF scene name. The viewer traverses the scene graph, including transformed mesh nodes.

Assign the custom string property rrSurface = road to a glTF material to mark its faces as pavement. Other materials default to scenery. Multiple visual materials can describe pavement. In Blender, add the property to the material, export as GLB and enable Custom Properties. Preserve the scene metadata when exporting an edited project. Mesh positions and indices define surface height and camber. The inspection path carries no width or collision parameters and can be deleted without affecting the surface or picking.

## Convert Mythical Coast

The compiled importer and existing native tools read the extracted PAL disc data, bake both track texture pages, round eligible bends, assemble the placed meshes in world coordinates and weld matching vertices within each material. The output contains ordinary indexed meshes and embedded PNGs. It has no cell grid or runtime bank references. For indexed roadside materials, the converter compares the sampled UV footprint and palette against the image uploads on each page. Ambiguous regions use the course section nearest the face. Both pages use the shared final palettes, as in the game. Geometry roles are inferred at import using height, material and proximity to the original banked road. Review the classifications before using them for racing.

From the repository root, with a desktop build configured:

```sh
cmake --build build/release --target rage-racer rage-track-round rage-coast-import rage-mod-cli
cmake -DBUILD=build/release -DRAW=output/car-textures-v1/disc/raw \
      -DOUTPUT=output/modern-tracks/mythical-coast.glb -P tools/track-viewer/convert.cmake
```

RAW is the directory containing the player's extracted asset_005.bin, asset_087.bin and asset_088.bin. Choose a fresh output filename. The converter validates the generated GLB before publishing it. Reuse the output without access to the source banks. This first layout includes static terrain and placed course models. Animated scenery, race rules, audio, AI and in-game loading are outside this viewer prototype.

## Open the viewer

```sh
npm ci --prefix tools/track-viewer
node tools/track-viewer/serve.mjs output/modern-tracks/mythical-coast.glb
```

Open the printed loopback URL. Orbit, pan, zoom, use the distance slider or click a face for its surface type and metre coordinates. Road surface changes material display on the same meshes. Open GLB loads another local track into the viewer. Three.js runs locally and retains its MIT notice in the installed package.

## All courses and the external runtime pack

Use the extracted PAL authoring source with assets 005 and 087–134. The
following builds all 22 GLBs, exports animated course objects and cooks the
runtime meshes and material bindings into a fresh pack directory.

```sh
cmake -DBUILD=build/release -DRAW=output/car-textures-v1/disc/raw \
      -DMETADATA=../rage-track-models/pack.json -DDEST=output/track-release -P tools/track-viewer/build-pack.cmake
node tools/track-viewer/serve.mjs output/track-release/models
build/release/rage-hd-publish output/track-release/pack output/track-release/release http://127.0.0.1:39183
build/release/rage-hd-server output/track-release/release 39183
```

The directory viewer offers course and class selection. For a local first-run
download, set `tracks.server=http://127.0.0.1:39183`. The release origin is
`https://rage-hd.polanka.ovh/tracks` (build override
`RAGE_TRACK_PACK_ORIGIN`). Deploy the separate pack service under that prefix
and generate the catalog with that public URL after publication approval.
Distribution metadata uses PAL as the model edition. The renderer uses the
same meshes for all disc regions. The road and object-placement blocks are
byte-identical across all 22 playable banks in the three editions.
The rendered pavement triangles also determine the contact height, slope and
lateral limits of the cars. The disc supplies route progress, AI, events and
timing. The importer welds the road across texture seams and at lap closure.
To verify an exported bank, run `rage-coast-import --audit-road asset_088.bin
world.rmesh` using the world.88 mesh path from the cooked pack's mod.toml.
The audit checks the two continuous road rims, shared edges, cross-sections,
face slopes and height samples on both sides of the triangle edges. The pack
compiler fits corners and road grades for all four retail courses. It reads
each class variant’s own driving mesh and inspection path. The Coast fork
markings and repairs to named scenery remain specific to Mythical Coast.

To audit every playable class variant in a cooked or installed PAL pack:

```sh
cmake -DBUILD=build/release -DRAW=output/car-textures-v1/disc/raw \
      -DPACK=/path/to/unpacked-track-pack -P tools/track-viewer/audit-pack.cmake
```

The game installs to the user profile under `track-packs/PAL`, separately from
HD textures and cars. A verified install works offline. The normal game
requires the track pack. Standalone smoke fixtures can opt into the full
startup path with `tracks.store` or `tracks.server`.

### Optional R4 pilot

Helter Skelter uses the first custom course slot. Its authoring model, gameplay banks and release archive live in a separate private repository. To rebuild it, run convert.cmake with BANK=136, RAW containing the converted R4 banks 135 and 136 and shared palette bank 005, OUTPUT pointing to models/track-136.glb, and RUNTIME_DIR pointing to objects. Then run:

    rage-coast-import --pack-r4 models objects staging pack.json

Publish the staging directory to a dedicated .rrhd catalog. The edition key for this pilot is PAL. In the desktop game, Options → Packs & Data → Add R4 disc checks a CUE or data BIN before requesting the catalog. For local testing, set r4.server to the loopback catalog origin. The player can select the installed course in Custom Race and use it offline.

R4 layered materials carry a signed integer `rrDepthBias` in glTF material
extras. Opposite artwork on coincident sign faces uses glTF single-sided
materials. The cooker preserves both properties. For the R4 road it samples
the driving mesh over a three-metre footprint and stores smooth chassis
normals per vertex. Contact height still comes from the driving triangles.
