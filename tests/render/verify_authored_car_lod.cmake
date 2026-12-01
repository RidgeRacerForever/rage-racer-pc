cmake_minimum_required(VERSION 3.20)
if(NOT DEFINED CAR)
    set(CAR 0)
endif()
if(NOT DEFINED VARIANT)
    set(VARIANT 0)
endif()
if(NOT DEFINED BANK)
    set(BANK 10)
endif()
if(NOT DEFINED MAX_FAR_PERCENT)
    # The original Erriso fixture promises 30% savings. Fleet callers may
    # supply a different budget while retaining exact body/wheel selection
    # checks; preserved upgrade bodies have different geometry costs.
    set(MAX_FAR_PERCENT 70)
endif()
if(MAX_FAR_PERCENT LESS 1 OR MAX_FAR_PERCENT GREATER 100)
    message(FATAL_ERROR "Invalid distant geometry budget")
endif()
set(root "${OUTPUT_ROOT}/authored-car-lod")
file(MAKE_DIRECTORY "${root}")
foreach(view near far)
    if(view STREQUAL near)
        set(distance 210)
        set(body_mesh 0)
        set(wheel_front 2)
        set(wheel_rear 3)
    else()
        set(distance 600)
        set(body_mesh 1)
        set(wheel_front 4)
        set(wheel_rear 5)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1
        SDL_AUDIODRIVER=dummy SDL_MAC_BACKGROUND_APP=1 "${GAME}"
        --config "${SOURCE}/rage-port.ini" --scenario "${SOURCE}/tests/scenarios/authored_erriso.ini"
        --set "disc.image=$ENV{RAGE_TEST_DISC}" --set "hd.store=$ENV{RAGE_TEST_HD_STORE}"
        --set mods.directory= --set video.fps=logic --set video.internal_scale=3
        --set race.class=0 --set "race.car=${CAR}" --set "race.variant=${VARIANT}"
        --set mods.random_time_of_day=false
        --set start.player_track_point=0 --set run.frames=1800 --set stop.timer=550
        --set start.rival_track_points=180,182,184,186,188,190,192,194,196,198,200
        --set diagnostics.review_camera=true --set diagnostics.review_target_x=57344
        --set diagnostics.review_target_y=-5601 --set diagnostics.review_target_z=-15194
        --set "diagnostics.review_distance=${distance}" --set diagnostics.review_azimuth=315
        --set diagnostics.review_elevation=14
        --set "diagnostics.modern_dump=${root}/${view}.ppm"
        --set diagnostics.modern_dump_scene_id=12 --set diagnostics.modern_dump_timer=520
        --set diagnostics.modern_dump_offscreen=true --set diagnostics.modern_dump_scene=true
        WORKING_DIRECTORY "${SOURCE}" TIMEOUT 55 RESULT_VARIABLE result
        OUTPUT_VARIABLE output ERROR_VARIABLE error)
    file(WRITE "${root}/${view}.log" "${output}${error}")
    if(NOT result EQUAL 0 OR NOT EXISTS "${root}/${view}.ppm.draws.txt")
        message(FATAL_ERROR "LOD capture ${view} failed: ${root}/${view}.log")
    endif()
    file(STRINGS "${root}/${view}.ppm.draws.txt" spans REGEX "^s ")
    set(body_found FALSE)
    set(front_found FALSE)
    set(rear_found FALSE)
    set(vertices 0)
    foreach(span IN LISTS spans)
        string(REPLACE " " ";" fields "${span}")
        list(GET fields 3 set)
        list(GET fields 4 bank)
        if(NOT set EQUAL 0 OR NOT bank EQUAL BANK)
            continue()
        endif()
        list(GET fields 2 count)
        list(GET fields 5 mesh)
        list(GET fields 17 component)
        math(EXPR vertices "${vertices}+${count}")
        if(component EQUAL 0)
            if(NOT mesh EQUAL body_mesh)
                message(FATAL_ERROR "Wrong ${view} body mesh ${mesh}")
            endif()
            set(body_found TRUE)
        elseif(component EQUAL 2)
            if(NOT mesh EQUAL wheel_rear)
                message(FATAL_ERROR "Wrong ${view} rear wheel mesh ${mesh}")
            endif()
            set(rear_found TRUE)
        elseif(component EQUAL 3 OR component EQUAL 4)
            if(NOT mesh EQUAL wheel_front)
                message(FATAL_ERROR "Wrong ${view} front wheel mesh ${mesh}")
            endif()
            set(front_found TRUE)
        endif()
    endforeach()
    if(NOT body_found OR NOT front_found OR NOT rear_found)
        message(FATAL_ERROR "Incomplete ${view} car assembly")
    endif()
    set(${view}_vertices ${vertices})
endforeach()
math(EXPR limit "${near_vertices}*${MAX_FAR_PERCENT}/100")
if(NOT far_vertices LESS limit)
    message(FATAL_ERROR "Distant car did not reduce submitted geometry: ${near_vertices} / ${far_vertices}")
endif()
message(STATUS "Native GPU LOD body/wheels verified: near=${near_vertices} far=${far_vertices} vertices")
