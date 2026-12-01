cmake_minimum_required(VERSION 3.20)

# Exercise the real menu loader and native GPU, rather than a detached studio.
set(root "${OUTPUT_ROOT}/native-showroom")
file(MAKE_DIRECTORY "${root}")
set(cases "0,0,10" "0,1,12" "0,2,14" "0,3,16"
    "1,0,18" "1,1,20" "1,2,22" "2,0,24" "2,1,26"
    "3,0,28" "3,1,30" "3,2,32" "3,3,34" "3,4,36" "8,0,62" "8,1,64" "4,0,38" "4,1,40" "4,2,42" "4,3,44" "5,0,46" "5,1,48" "5,2,50" "6,0,52" "6,1,54" "9,0,66" "11,0,70" "12,0,72" "10,0,68" "7,0,56" "7,1,58" "7,2,60")
foreach(case IN LISTS cases)
    string(REPLACE "," ";" fields "${case}")
    list(GET fields 0 car)
    list(GET fields 1 variant)
    list(GET fields 2 bank)
    set(fps logic)
    if(car EQUAL 3)
        set(fps vsync)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1
        SDL_AUDIODRIVER=dummy SDL_MAC_BACKGROUND_APP=1 "${GAME}"
        --config "${SOURCE}/rage-port.ini"
        --set "disc.image=$ENV{RAGE_TEST_DISC}"
        --set "hd.store=$ENV{RAGE_TEST_HD_STORE}" --set mods.directory=
        --set "video.fps=${fps}" --set video.internal_scale=3
        --set input.disable_host=true --set run.frames=1500
        --set stop.scene=8 --set stop.timer=590
        --set hooks.menu_sweep=1 --set "hooks.menu_car=${car}"
        --set "hooks.menu_variant=${variant}"
        --set input.state_script=4@40:DOWN,4@44:CONFIRM
        --set "diagnostics.modern_dump=${root}/car-${car}-grade-${variant}.ppm"
        --set diagnostics.modern_dump_scene_id=8
        --set diagnostics.modern_dump_timer=555
        --set diagnostics.modern_dump_offscreen=true
        --set diagnostics.modern_dump_scene=true
        WORKING_DIRECTORY "${SOURCE}" TIMEOUT 55 RESULT_VARIABLE result
        OUTPUT_VARIABLE output ERROR_VARIABLE error)
    file(WRITE "${root}/car-${car}-grade-${variant}.log" "${output}${error}")
    if(NOT result EQUAL 0 OR NOT EXISTS "${root}/car-${car}-grade-${variant}.ppm.draws.txt")
        message(FATAL_ERROR "Showroom ${car} did not capture: ${root}/car-${car}-grade-${variant}.log")
    endif()
    file(STRINGS "${root}/car-${car}-grade-${variant}.ppm.draws.txt" spans REGEX "^s ")
    set(kinds)
    set(wheels)
    foreach(span IN LISTS spans)
        string(REPLACE " " ";" fields "${span}")
        list(GET fields 3 asset_set)
        list(GET fields 4 asset_key)
        list(GET fields 5 mesh)
        list(GET fields 8 material)
        if(NOT asset_set EQUAL 0 OR NOT asset_key EQUAL bank)
            message(FATAL_ERROR "Showroom ${car} used a stale/wrong car bank: ${span}")
        endif()
        math(EXPR kind "${material} / 4096")
        list(GET fields 14 painted)
        if((car GREATER_EQUAL 10 AND painted) OR
           (car LESS 10 AND NOT painted))
            message(FATAL_ERROR "Showroom ${car} applied another car's paint policy: ${span}")
        endif()
        list(GET fields 18 roughness)
        list(GET fields 20 shading)
        if(kind EQUAL 6 AND (roughness GREATER 0.1 OR NOT shading EQUAL 1))
            message(FATAL_ERROR "Showroom ${car} lost its clear-glass material to atlas properties")
        endif()
        if(kind EQUAL 8 AND NOT car EQUAL 10 AND roughness GREATER 0.4)
            message(FATAL_ERROR "Showroom ${car} lost its coated-paint material")
        endif()
        if(kind EQUAL 8 AND car EQUAL 10 AND roughness LESS 0.6)
            message(FATAL_ERROR "Vainqure lost its satin retail body finish")
        endif()
        list(APPEND kinds ${kind})
        if(mesh GREATER 0)
            list(APPEND wheels ${mesh})
        endif()
    endforeach()
    set(required_kinds 6 7 8 9 10)
    # Vainqure retains coloured retail lenses rather than generated lamp patches.
    if(NOT car EQUAL 10)
        list(APPEND required_kinds 11)
    endif()
    foreach(kind IN LISTS required_kinds)
        if(NOT kind IN_LIST kinds)
            message(FATAL_ERROR "Showroom ${car} missing realistic material class ${kind}")
        endif()
    endforeach()
    list(REMOVE_DUPLICATES wheels)
    list(LENGTH wheels wheel_count)
    if(wheel_count LESS 2)
        message(FATAL_ERROR "Showroom ${car} missing multipart front/rear wheels")
    endif()
    file(READ "${root}/car-${car}-grade-${variant}.ppm.draws.txt" draws LIMIT 256)
    if(NOT draws MATCHES "complete=1")
        message(FATAL_ERROR "Showroom ${car} native world incomplete")
    endif()
endforeach()
message(STATUS "Showroom cars and grades use race banks, clear glazing, interiors, paint and new wheels")
