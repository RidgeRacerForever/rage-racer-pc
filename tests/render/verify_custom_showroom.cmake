cmake_minimum_required(VERSION 3.20)
set(root "${OUTPUT_ROOT}/custom-showroom")
file(MAKE_DIRECTORY "${root}")
file(GLOB stale "${root}/frame-*")
if(stale)
    file(REMOVE ${stale})
endif()
# Use the real course confirmation: a direct screen jump skips the CPU bank.
set(input "4@40:DOWN,4@44:DOWN,4@48:CONFIRM,8@200@1:CONFIRM")
foreach(i RANGE 0 20)
    math(EXPR timer "550 + ${i} * 170")
    string(APPEND input ",8@${timer}:RIGHT")
endforeach()
string(APPEND input ",8@4200:LEFT")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1
    SDL_AUDIODRIVER=dummy SDL_MAC_BACKGROUND_APP=1 "${GAME}"
    --config "${SOURCE}/rage-port.ini"
    --set "disc.image=$ENV{RAGE_TEST_DISC}"
    --set "hd.store=$ENV{RAGE_TEST_HD_STORE}" --set mods.directory=
    --set video.fps=vsync --set video.internal_scale=3
    --set input.disable_host=true --set run.frames=6500
    --set stop.scene=8 --set stop.timer=4400
    --set hooks.menu_browse_pointer=true --set "input.state_script=${input}"
    --set "diagnostics.modern_dump=${root}/frame"
    # Sample midway between browse inputs so vsync pacing cannot skip a selection.
    --set diagnostics.modern_dump_scene_id=8 --set diagnostics.modern_dump_timer=465
    --set diagnostics.modern_dump_every=170 --set diagnostics.modern_dump_offscreen=true
    --set diagnostics.modern_dump_info=true --set diagnostics.modern_dump_scene=true
    WORKING_DIRECTORY "${SOURCE}" TIMEOUT 150 RESULT_VARIABLE result
    OUTPUT_VARIABLE output ERROR_VARIABLE error)
file(WRITE "${root}/run.log" "${output}${error}")
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Custom showroom run failed: ${root}/run.log")
endif()
file(GLOB captures "${root}/frame-*.info.txt")
list(LENGTH captures count)
if(count LESS 20)
    message(FATAL_ERROR "Incomplete custom showroom sequence")
endif()
set(rivalMeshes)
foreach(capture IN LISTS captures)
    file(READ "${capture}" info)
    string(REGEX MATCHALL "nativeCar[^\n]+" parts "${info}")
    list(LENGTH parts count)
    if(NOT count EQUAL 4)
        message(FATAL_ERROR "Custom showroom lost multipart car: ${capture}")
    endif()
    foreach(part IN LISTS parts)
        if(part MATCHES "set=3 bank=88 mesh=([0-9]+) component=0 ")
            list(APPEND rivalMeshes ${CMAKE_MATCH_1})
        endif()
    endforeach()
    if(NOT info MATCHES "vertices=[1-9][0-9]* spans=[1-9][0-9]* [^\n]*complete=1")
        message(FATAL_ERROR "Custom showroom has no complete visible GPU geometry: ${capture}")
    endif()
endforeach()
foreach(mesh 0 5 10 15 20 25 30)
    if(NOT mesh IN_LIST rivalMeshes)
        message(FATAL_ERROR "Custom showroom missed CPU body ${mesh}")
    endif()
endforeach()
# Binary scene dumps are temporary evidence; screenshots and draw summaries remain.
file(GLOB scratch "${root}/*.bin")
file(REMOVE ${scratch})
message(STATUS "Custom showroom: player cars, all seven CPU bodies and palette variants")
