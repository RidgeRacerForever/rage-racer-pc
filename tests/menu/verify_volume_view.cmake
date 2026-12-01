set(disc "$ENV{RAGE_PORT_DISC_CUE}")
if(NOT EXISTS "${disc}")
    message("SKIP: volume view needs RAGE_PORT_DISC_CUE")
    return()
endif()
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef id)
set(root "${OUTPUT_ROOT}/volume-view-${id}")
file(MAKE_DIRECTORY "${root}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_AUDIODRIVER=dummy PSYZ_HEADLESS=1
    "${GAME}" --set "disc.image=${disc}" --set run.frames=900 --set hooks.option_sweep=1
    --set input.state_script=4@40:UP,4@44:UP,4@48:CONFIRM
    --set "diagnostics.overlay_dump=${root}/audio.ppm" --set diagnostics.overlay_dump_page=2
    WORKING_DIRECTORY "${SOURCE}" TIMEOUT 120 RESULT_VARIABLE result
    OUTPUT_FILE "${root}/game.log" ERROR_FILE "${root}/game.log")
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Audio options run failed; see ${root}/game.log")
endif()
execute_process(COMMAND "${CHECK}" volume "${root}/audio.ppm" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Audio options labels or sliders are missing; see ${root}")
endif()
file(REMOVE_RECURSE "${root}")
