# Race renderer experiment

Configure the normal macOS release build with an extracted Filament SDK.

```sh
cmake -S . -B build/release -DRAGE_FILAMENT_SDK="$FILAMENT_SDK"
cmake --build build/release --target rage-racer-filament rage-racer-filament-lab rage-racer-smoke
```

On macOS the desktop build produces `Rage Racer Filament.app` and a development symlink named `rage-racer-filament`. The application includes the online library and uses a local ad hoc signature. The other two accept the same smoke scenarios. Only the prototype replaces the race world. The game still supplies simulation, cameras, cars, HUD, menus and the installed asset packages. Its Filament shaders are compiled into the executable.

To compare two consecutive races, run each host separately. Supply the local disc, mod directory and track store through the usual scenario settings.

```sh
for host in rage-racer-smoke rage-racer-filament-lab; do
  PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy SDL_MAC_BACKGROUND_APP=1 \
    "build/release/$host" --scenario race-scenario.ini \
    --set "disc.image=$DISC" --set "mods.directory=$MODS" --set "tracks.store=$TRACKS" \
    --set race.class=3 --set race.after_finish=repeat \
    --set autopilot.enabled=true --set autopilot.races=2 --set autopilot.speed=12000 \
    --set run.frames=7000 --set diagnostics.frame_timing=true --set diagnostics.performance=true \
    --set diagnostics.modern_dump_offscreen=true --set test.display_sync=true \
    --set video.internal_scale=4 --set video.fps=120 >"$host.log" 2>&1
done
```

For timing runs, enable offscreen rendering without a capture path. A PPM capture waits for the GPU and writes the file synchronously, introducing a hitch at the selected frame. Measure consecutive benchmark-frame timestamps within each autopilot lap separately from simulation service timestamps. The synthetic high-speed lap traversal exercises scene changes. Manual steering, full-length race duration and display compositor timing need separate tests. The Filament-only timing line excludes HUD composition and presentation.

On Metal, `gpu_p99_ms` and `gpu_max_ms` in the lap report measure intervals between GPU completion timestamps for consecutive HUD submissions. The other interval columns include host callback scheduling. Older logs and non-Metal runs show `nan` in the GPU columns. The compositor's presentation interval is measured separately when a drawable is available.

With performance and frame timing diagnostics enabled, asynchronous Metal handoffs lasting at least 20 ms produce a `filament-handoff` record. Its three durations cover time from encoding the dependency to GPU start, the portion of the GPU interval preceding the world-completion signal, and the portion following it. The middle interval can include both world rendering and delivery of its completion callback. The lap profiler uses the GPU end timestamp to match this breakdown to the same submission even when presentation skips a simulation snapshot.

The zero-readback path uses Metal texture sharing and private details of the pinned SDL Metal backend. The diagnostic environment setting `RR_LAB_CPU_TRANSFER=1` exercises the slower readback path. Both are macOS experiments. Road markings, translucent materials, sky and water still need visual parity tests.

The Godot experiment loads the track GLB after splitting its primitives across multiple nodes. The snapshot converter writes a camera-matched scene for the imported track. Movie capture using the Metal driver verifies that the scene renders. Movie export time includes encoding and cannot be compared with race frame timing.

For a sustained comparison, use `autopilot.speed=1100` and `run.frames=40000` in the command above. Six laps take about six minutes of active racing on the PAL Mythical Coast test. Compile `lap_profile.cpp` with C++20 and run it on each log to obtain per-lap simulation and presentation rates, frame-interval percentiles, the worst interval and its track point. Preparation and submission columns average renderer profiling windows ending within the lap. Submission includes different work in each backend.

To replay a race camera in Godot, set `RR_LAB_CAMERA_TRACE` to an output file for a single race in the Filament host. Build `godot_snapshot.cpp` with C++17, the `src` include directory and `librage-render-world.a`. Pass a captured world snapshot, the destination scene and the camera trace to the converter. Place the scene beside the imported `coast.glb` in the local Godot project. The animation reproduces the recorded camera path. The track preview runs independently of vehicle simulation and HUD composition.

During a race Filament owns the main and rear 3D views, starting with the countdown. The prototype releases the SDL world renderer's geometry buffers, shadow maps and textures while these views are active. The menu and online preview recreate the SDL resources on demand. The Metal bridge imports the HUD's color targets directly. The readback path uses separate readable swap chains and remains useful for comparing captures.

Enabling `diagnostics.performance` reports individual renderer calls taking more than 20 ms. The reported stages distinguish scene preparation, draw submission, waiting for Filament to finish, and waiting for outstanding SDL commands. Captures with `diagnostics.modern_dump_scene` include the semantic world used for the Filament frame.

With the same `DISC`, `MODS` and `TRACKS` environment variables, run `sh prototypes/render-lab/compare-steering.sh` for a scripted chase-camera drive. It compares the simulation trace tick by tick across the two renderers. Each log also includes interpolated body and camera positions, screen coordinates and frame timings. Capture and trace instrumentation affect frame times.

Set `STEERING_CAPTURE=0` to run the digital-pad steering sequence without a screenshot. The checker compares the planar position and yaw of each presented body pose during the turns with the two surrounding physics samples and verifies that intermediate poses were exercised in both steering directions.

Set `RR_LAB_BATCH_VIEWS=1` to submit the main and rear views in one Filament frame when using Metal texture sharing. The default uses separate frames. The lap profiler reports the overlapping game-loop phases of each lap's longest frame interval, including phases that finish after the frame timestamp is logged.

The playable Metal prototype orders SDL and Filament with GPU events. SDL waits for the last world view before composing the HUD. The host retains one submitted Metal command buffer until completion. SDL recycles its fence and pooled resources while the game continues to service input and physics. In frame-timing logs the Metal completion callback timestamps finished frames. Its `hud_gpu_ms` covers the HUD command buffer, including its wait for the world texture. Set `RR_LAB_SYNC_HANDOFF=1` for the synchronous reference. Separate game-loop measurements cover VSync, display environment, ordering tables and input.

Build and run the macOS target `rage-lab-gpu-retirement` to check that 256 uploads reuse at most two texture backing allocations. This test runs without a disc or visible window.

The world-to-HUD handoff reuses a Metal shared event for the lifetime of the race renderer. Each asynchronous submission waits for its own increasing value. If the previous completion is still pending, Filament drains the current submission synchronously. With performance diagnostics enabled, `filament-sync` reports event allocations and asynchronous handoffs when the renderer shuts down. The Filament settings regression checks reuse across graphics changes.

### Rust / Bevy track comparison

The independent Bevy 0.20.1 program loads the split Mythical Coast GLB into Bevy PBR and captures the fixed race camera used in the Godot comparison. Set `COAST_ASSETS` to the absolute directory containing the exported `coast.glb` and its textures, and `COAST_CAPTURE` to a destination PNG. Run `PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy cargo run --locked --manifest-path prototypes/render-lab/bevy/Cargo.toml`. The program uses an offscreen target and exits after readback. Its capture exercises asset loading and rendering. The game simulation, HUD and audio run in the native game. Cargo is only needed for this independent comparison.

Set `COAST_CAMERA_TRACE` to a camera trace recorded with `RR_LAB_CAMERA_TRACE` to replay the camera-to-world poses. The probe interpolates translation and rotation at 60 samples per second of recorded time and saves the final view. The sample rate is independent of the host frame rate. The comparison uses the fixed dusk environment and fog distances from the reference capture.
