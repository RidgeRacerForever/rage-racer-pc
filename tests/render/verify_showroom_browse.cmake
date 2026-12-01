cmake_minimum_required(VERSION 3.20)
# Exercise pointer input, both alternating model slots and return to a cached
# car in one live session. Cold launches cannot catch these regressions.
foreach(fps logic vsync)
    set(root "${OUTPUT_ROOT}/showroom-browse-${fps}")
    file(MAKE_DIRECTORY "${root}")
    file(GLOB old "${root}/frame-*")
    if(old)
        file(REMOVE ${old})
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1
        SDL_AUDIODRIVER=dummy SDL_MAC_BACKGROUND_APP=1 "${GAME}"
        --config "${SOURCE}/rage-port.ini"
        --set "disc.image=$ENV{RAGE_TEST_DISC}"
        --set "hd.store=$ENV{RAGE_TEST_HD_STORE}" --set mods.directory=
        --set ui.reduced_motion=true --set "video.fps=${fps}" --set video.internal_scale=3
        --set input.disable_host=true --set run.frames=3000
        --set stop.scene=8 --set stop.timer=1100
        --set hooks.menu_sweep=1 --set hooks.menu_screen_limit=4
        --set hooks.menu_own_all=true --set hooks.menu_browse_pointer=true
        --set hooks.menu_car=3 --set hooks.menu_variant=0
        --set input.state_script=4@40:DOWN,4@44:CONFIRM,8@550:RIGHT,8@720:RIGHT,8@890:LEFT
        --set "diagnostics.modern_dump=${root}/frame"
        --set diagnostics.modern_dump_scene_id=8
        --set diagnostics.modern_dump_timer=530
        --set diagnostics.modern_dump_every=80
        --set diagnostics.modern_dump_offscreen=true
        --set diagnostics.modern_dump_info=true
        --set diagnostics.car_material_hashes=true
        WORKING_DIRECTORY "${SOURCE}" TIMEOUT 90 RESULT_VARIABLE result
        OUTPUT_VARIABLE output ERROR_VARIABLE error)
    file(WRITE "${root}/run.log" "${output}${error}")
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Showroom browse failed: ${root}/run.log")
    endif()
    file(GLOB captures "${root}/frame-*.info.txt")
    list(LENGTH captures count)
    if(count LESS 7)
        message(FATAL_ERROR "Missing sequential showroom captures")
    endif()
    unset(stage_projection)
    foreach(bank 28 38 46)
        unset(stage_camera_${bank})
    endforeach()
    foreach(capture IN LISTS captures)
        file(READ "${capture}" info)
        string(REGEX MATCH "nativeCamera[^\n]+" camera "${info}")
        if(NOT camera)
            message(FATAL_ERROR "Missing showroom camera: ${capture}")
        endif()
        string(REGEX REPLACE "^nativeCamera pos=[^ ]+ " "" projection "${camera}")
        if(DEFINED stage_projection AND NOT projection STREQUAL stage_projection)
            message(FATAL_ERROR "Showroom camera rotates or changes projection: ${capture}")
        endif()
        set(stage_projection "${projection}")
        string(REGEX MATCH "nativeCar[^\n]+component=0[^\n]+orientation=([^\n]+)" body "${info}")
        set(body_orientation "${CMAKE_MATCH_1}")
        string(REGEX MATCH "nativeCar[^\n]+component=2[^\n]+orientation=([^\n]+)" axle "${info}")
        if(NOT CMAKE_MATCH_1 STREQUAL body_orientation)
            message(FATAL_ERROR "Showroom wheels spin independently of the parked body: ${capture}")
        endif()
        string(REGEX MATCH "scene=8 timer=([0-9]+)" matched "${info}")
        set(timer ${CMAKE_MATCH_1})
        if(timer LESS 550)
            set(bank 28)
        elseif(timer LESS 720 OR timer GREATER_EQUAL 930)
            set(bank 38)
        else()
            set(bank 46)
        endif()
        # Cars are framed to their bounds. Returning to the same car must
        # reproduce its stage, including after switching model banks.
        if(DEFINED stage_camera_${bank} AND NOT camera STREQUAL stage_camera_${bank})
            message(FATAL_ERROR "Inconsistent framing for bank ${bank}: ${capture}")
        endif()
        set(stage_camera_${bank} "${camera}")
        string(REGEX MATCHALL "nativeCar[^\n]+" parts "${info}")
        list(LENGTH parts count)
        if(NOT count EQUAL 4)
            message(FATAL_ERROR "Incomplete car after browsing: ${capture}")
        endif()
        foreach(part IN LISTS parts)
            if(NOT part MATCHES "set=0 bank=${bank} ")
                message(FATAL_ERROR "Wrong car after pointer browse: ${capture}: ${part}")
            endif()
        endforeach()
    endforeach()
    set(warm_${fps} "${output}${error}")
endforeach()
# A car reached through a carousel must decode exactly the same atlas as a
# cold start with that car. The old shared VRAM snapshot passed bank checks
# while decoding the previous car's pixels and paint mask.
foreach(car 4 5)
    if(car EQUAL 4)
        set(bank 38)
    else()
        set(bank 46)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1
        SDL_AUDIODRIVER=dummy SDL_MAC_BACKGROUND_APP=1 "${GAME}"
        --config "${SOURCE}/rage-port.ini"
        --set "disc.image=$ENV{RAGE_TEST_DISC}"
        --set "hd.store=$ENV{RAGE_TEST_HD_STORE}" --set mods.directory=
        --set video.fps=logic --set input.disable_host=true
        --set run.frames=1500 --set stop.scene=8 --set stop.timer=590
        --set hooks.menu_sweep=1 --set "hooks.menu_car=${car}"
        --set hooks.menu_variant=0 --set hooks.menu_own_all=true
        --set input.state_script=4@40:DOWN,4@44:CONFIRM
        --set diagnostics.car_material_hashes=true
        WORKING_DIRECTORY "${SOURCE}" TIMEOUT 55 RESULT_VARIABLE result
        OUTPUT_VARIABLE output ERROR_VARIABLE error)
    file(WRITE "${OUTPUT_ROOT}/showroom-browse-cold-${bank}.log" "${output}${error}")
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Cold showroom failed for bank ${bank}")
    endif()
    string(REGEX MATCHALL "car-material bank=${bank} [^\n]+" cold "${output}${error}")
    if(NOT cold)
        message(FATAL_ERROR "No material evidence for bank ${bank}")
    endif()
    list(REMOVE_DUPLICATES cold)
    list(SORT cold)
    foreach(fps logic vsync)
        string(REGEX MATCHALL "car-material bank=${bank} [^\n]+" warm "${warm_${fps}}")
        list(REMOVE_DUPLICATES warm)
        list(SORT warm)
        if(NOT "${warm}" STREQUAL "${cold}")
            message(FATAL_ERROR "Carousel changed bank ${bank} pixels in ${fps}: cold=${cold}; warm=${warm}")
        endif()
    endforeach()
endforeach()
message(STATUS "Pointer browse: forward, forward, back, in logic and vsync modes")
