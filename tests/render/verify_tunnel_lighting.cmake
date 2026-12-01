set(disc "$ENV{RAGE_PORT_DISC_CUE}")
if(NOT EXISTS "${disc}")
    set(disc "${SOURCE}/disc/PAL/Rage Racer (Europe).cue")
endif()
set(store "$ENV{RAGE_TEST_TRACK_STORE}")
if(NOT EXISTS "${disc}" OR NOT EXISTS "${store}/active.txt")
    message("SKIP: provide PAL disc and RAGE_TEST_TRACK_STORE for Over Pass City")
    return()
endif()
set(root "${OUTPUT_ROOT}/filament-tunnel-lighting")
file(MAKE_DIRECTORY "${root}/profile")
foreach(enabled IN ITEMS 0 1)
    set(image "${root}/lights-${enabled}.ppm")
    file(REMOVE "${image}" "${root}/game-${enabled}.log")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy
        SDL_MAC_BACKGROUND_APP=1 "RAGE_PORT_PROFILE_ROOT=${root}/profile" "${GAME}" --config "${SOURCE}/rage-port.ini"
        --scenario "${SOURCE}/race-scenario.ini" --set "disc.image=${disc}" --set "tracks.store=${store}"
        --set "diagnostics.log=${root}/game-${enabled}.log" --set tracks.server=
        --set race.class=3 --set race.course=1 --set race.car=3 --set start.player_track_point=50
        --set start.camera=1 --set start.freeze=true --set video.internal_scale=2 --set video.fps=logic
        --set video.aspect=16:9 --set mods.random_time_of_day=false --set input.disable_host=true
        --set "lighting.tunnel_lights=${enabled}" --set diagnostics.modern_dump_offscreen=true
        --set "diagnostics.modern_dump=${image}" --set diagnostics.modern_dump_scene_id=12
        --set diagnostics.modern_dump_timer=380 --set stop.scene=12 --set stop.timer=400 --set run.frames=1800
        WORKING_DIRECTORY "${SOURCE}" TIMEOUT 45 RESULT_VARIABLE result
        OUTPUT_FILE "${root}/stdout-${enabled}.log" ERROR_FILE "${root}/stderr-${enabled}.log")
    if(NOT "${result}" STREQUAL "0" OR NOT EXISTS "${image}")
        message(FATAL_ERROR "Tunnel capture failed for lights=${enabled}: ${root}")
    endif()
endforeach()
execute_process(COMMAND "${CHECK}" tunnel-sodium "${root}/lights-0.ppm" "${root}/lights-1.ppm"
    RESULT_VARIABLE result)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Tunnel lamps failed to illuminate the asphalt: ${root}")
endif()
