# Reach ROUND through the 480-line menus, rather than booting directly into a
# race. Both 240-line framebuffer pages must lose the previous menu contents.
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef id)
set(root "${OUTPUT_ROOT}/round-loading-${RENDERER}-${id}")
file(MAKE_DIRECTORY "${root}")
foreach(timer 39 40)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1
        SDL_AUDIODRIVER=dummy SDL_MAC_BACKGROUND_APP=1 "${GAME}"
        --config "${SOURCE}/rage-port.ini" --scenario "${SOURCE}/race-scenario.ini"
        --set modern.assets=disc --set "video.renderer=${RENDERER}"
        --set video.fps=144 --set video.internal_scale=2
        --set boot.direct=false --set boot.skip_sequences=true --set input.disable_host=true
        --set mods.random_time_of_day=false --set run.frames=1600
        --set stop.scene=10 --set "stop.timer=${timer}"
        --set "capture.path=${root}/${timer}.ppm"
        WORKING_DIRECTORY "${SOURCE}" TIMEOUT 55 RESULT_VARIABLE result
        OUTPUT_VARIABLE output ERROR_VARIABLE error)
    file(WRITE "${root}/${timer}.log" "${output}${error}")
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "ROUND capture failed: ${root}/${timer}.log")
    endif()
    execute_process(COMMAND "${CHECK}" round-loading "${root}/${timer}.ppm"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "ROUND retains old menu pixels: ${root}\n${output}${error}")
    endif()
endforeach()
