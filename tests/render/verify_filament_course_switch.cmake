set(disc "$ENV{RAGE_PORT_DISC_CUE}")
if(NOT EXISTS "${disc}")
    set(disc "${SOURCE}/disc/PAL/Rage Racer (Europe).cue")
endif()
set(store "$ENV{RAGE_TEST_TRACK_STORE}")
if(NOT EXISTS "${disc}" OR NOT EXISTS "${store}/active.txt")
    message("SKIP: provide a disc and RAGE_TEST_TRACK_STORE for a two-course race")
    return()
endif()
set(root "${OUTPUT_ROOT}/filament-app-course-switch")
file(MAKE_DIRECTORY "${root}/profile")
file(REMOVE "${root}/game.log" "${root}/second.ppm")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy
    SDL_MAC_BACKGROUND_APP=1 "RAGE_PORT_PROFILE_ROOT=${root}/profile" "${GAME}"
    --config "${SOURCE}/rage-port.ini" --scenario "${SOURCE}/race-scenario.ini"
    --set "disc.image=${disc}" --set "tracks.store=${store}" --set tracks.server=
    --set "diagnostics.log=${root}/game.log" --set race.class=3 --set race.course=0
    --set race.repeat_course=1 --set race.after_finish=repeat --set autopilot.enabled=true
    --set autopilot.speed=12000 --set autopilot.races=2 --set input.disable_host=true
    --set mods.random_time_of_day=false --set video.internal_scale=2 --set video.fps=logic
    --set diagnostics.modern_dump_offscreen=true --set "diagnostics.modern_dump=${root}/second.ppm"
    --set diagnostics.modern_dump_frame=2300 --set diagnostics.modern_dump_scene_id=12
    --set diagnostics.modern_dump_timer=380 WORKING_DIRECTORY "${SOURCE}"
    TIMEOUT 150 RESULT_VARIABLE result)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Course switch failed: ${root}/game.log")
endif()
file(READ "${root}/game.log" log)
string(FIND "${log}" "autopilot race finished=1 target=2" finish)
if(finish LESS 0)
    message(FATAL_ERROR "First race never finished")
endif()
string(SUBSTRING "${log}" 0 ${finish} first)
string(SUBSTRING "${log}" ${finish} -1 second)
if(NOT first MATCHES "external track world 112 loaded" OR
   NOT first MATCHES "autopilot start point=[0-9]+ course=0 " OR
   NOT first MATCHES "autopilot lap=3 target=3 " OR
   NOT second MATCHES "scenario repeat entered next race via menus" OR
   NOT second MATCHES "external track world 114 loaded" OR
   NOT second MATCHES "modern dump frame=" OR
   NOT second MATCHES "autopilot start point=[0-9]+ course=1 " OR
   NOT second MATCHES "autopilot lap=6 target=3 " OR
   NOT second MATCHES "autopilot result=complete races=2")
    message(FATAL_ERROR "Unexpected race sequence: ${root}/game.log")
endif()
execute_process(COMMAND "${CHECK}" nonempty "${root}/second.ppm" 852 480 COMMAND_ERROR_IS_FATAL ANY)
string(REGEX MATCHALL "filament-live ticks=[1-9][0-9]* [^\n]*mirror_frames=[1-9][0-9]* [^\n]*missing_meshes=0 missing_textures=0" healthy "${log}")
list(LENGTH healthy count)
if(NOT count EQUAL 2)
    message(FATAL_ERROR "Expected complete main and rear views for both courses: ${root}/game.log")
endif()
