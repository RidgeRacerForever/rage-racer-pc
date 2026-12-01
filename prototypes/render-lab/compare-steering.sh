#!/bin/sh
# Run the same 60 Hz input sequence through both playable renderers.
set -eu
: "${DISC:?Set DISC to your disc image}" "${MODS:?Set MODS to the installed mod directory}" "${TRACKS:?Set TRACKS to the track store}"
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
out=${1:-build/render-lab/steering}
mkdir -p "$out"
script='1-472:CROSS,473-484:CROSS+RIGHT,485-532:CROSS,533-544:CROSS+LEFT,545-569:CROSS,570-589:CROSS+LEFT,590-602:CROSS+RIGHT,603-900:CROSS'
for host in rage-racer-smoke rage-racer-filament-lab; do
    set --
    if [ "${STEERING_CAPTURE:-1}" != 0 ]; then
        set -- --set "diagnostics.modern_dump=$out/$host.ppm" --set diagnostics.modern_dump_frame=630
    fi
    PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy SDL_MAC_BACKGROUND_APP=1 \
        "build/release/$host" --scenario race-scenario.ini \
        --set "disc.image=$DISC" --set "mods.directory=$MODS" --set "tracks.store=$TRACKS" \
        --set race.transmission=automatic --set start.camera=1 --set start.player_track_point=295 \
        --set timing.standard=pal --set input.disable_host=true --set "input.raw_script=$script" \
        --set run.frames=800 --set video.fps=120 --set video.internal_scale=4 \
        --set test.display_sync=true --set diagnostics.modern_dump_offscreen=true \
        "$@" \
        --set diagnostics.performance=true --set diagnostics.frame_timing=true \
        --set diagnostics.chase_trace=true --set diagnostics.race_trace=true >"$out/$host.log" 2>&1
    grep '^racetrace ' "$out/$host.log" >"$out/$host.physics"
    grep -q '^chase-pose ' "$out/$host.log"
    build/release/rage-lab-steering-check "$out/$host.log"
    # Guard against matching idle traces if input mapping or scenario startup changes.
    grep -Eq 'speed=[1-9][0-9]* .*steer_pos=-?[1-9][0-9]*$' "$out/$host.physics"
done
cmp "$out/rage-racer-smoke.physics" "$out/rage-racer-filament-lab.physics"
wc -l "$out/rage-racer-smoke.physics"
