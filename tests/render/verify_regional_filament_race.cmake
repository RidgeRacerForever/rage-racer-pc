set(disc "$ENV{RAGE_TEST_DISC_${REGION}}")
set(store "$ENV{RAGE_TEST_TRACK_STORE}")
if(NOT EXISTS "${disc}" OR NOT EXISTS "${store}/active.txt")
    message("SKIP: provide RAGE_TEST_DISC_${REGION} and RAGE_TEST_TRACK_STORE")
    return()
endif()
if(REGION STREQUAL "NTSC_U")
    set(boot SLUS_004.03)
else()
    set(boot SLPS_006.00)
endif()
string(REPLACE "_" "-" identity "${REGION}")
set(root "${OUTPUT_ROOT}/filament-app-${REGION}")
file(MAKE_DIRECTORY "${root}/profile")
file(REMOVE "${root}/race.ppm" "${root}/game.log")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy
    SDL_MAC_BACKGROUND_APP=1 "RAGE_PORT_PROFILE_ROOT=${root}/profile" "${GAME}"
    --config "${SOURCE}/rage-port.ini" --scenario "${SOURCE}/race-scenario.ini"
    --set "disc.image=${disc}" --set "tracks.store=${store}" --set tracks.server=
    --set "diagnostics.log=${root}/game.log" --set race.class=3 --set race.course=0
    --set race.after_finish=exit --set autopilot.enabled=true --set autopilot.races=1
    --set autopilot.speed=12000 --set input.disable_host=true --set mods.random_time_of_day=false
    --set video.internal_scale=2 --set video.aspect=16:9 --set video.fps=logic
    --set diagnostics.modern_dump_offscreen=true --set "diagnostics.modern_dump=${root}/race.ppm"
    --set diagnostics.modern_dump_scene_id=12 --set diagnostics.modern_dump_timer=380
    WORKING_DIRECTORY "${SOURCE}" TIMEOUT 90 RESULT_VARIABLE result)
if(NOT "${result}" STREQUAL "0" OR NOT EXISTS "${root}/race.ppm")
    message(FATAL_ERROR "Regional race failed: ${root}/game.log")
endif()
file(READ "${root}/game.log" log)
string(FIND "${log}" "disc ${boot} region=${identity}" region_match)
if(region_match LESS 0 OR NOT log MATCHES "timing=ntsc base_hz=60" OR
   NOT log MATCHES "mounted external track pack " OR
   NOT log MATCHES "autopilot lap=3 target=3" OR NOT log MATCHES "autopilot result=complete races=1" OR
   NOT log MATCHES "filament-live ticks=[1-9][0-9]* [^\n]*mirror_frames=[1-9][0-9]* [^\n]*missing_meshes=0 missing_textures=0")
    message(FATAL_ERROR "Check disc identity, timing, finish and renderer assets: ${root}/game.log")
endif()
execute_process(COMMAND "${CHECK}" nonempty "${root}/race.ppm" 852 480 RESULT_VARIABLE result)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Invalid regional race image: ${root}/race.ppm")
endif()
