# Empty Mythical Coast grid. Accelerate for 4 s, brake for 1 s, coast for
# 1 s and reapply the throttle. The unsteered car brushes the track edge.
function(check_sample tick expected_x expected_speed x_tolerance speed_tolerance)
    if(NOT trace MATCHES "tick=${tick} hz=60 x=(-?[0-9]+) z=-?[0-9]+ speed=(-?[0-9]+) ")
        message(FATAL_ERROR "${region}: missing live sample ${tick}")
    endif()
    math(EXPR dx "${CMAKE_MATCH_1} - ${expected_x}")
    math(EXPR dv "${CMAKE_MATCH_2} - ${expected_speed}")
    if(dx LESS -${x_tolerance} OR dx GREATER x_tolerance OR
       dv LESS -${speed_tolerance} OR dv GREATER speed_tolerance)
        message(FATAL_ERROR "${region} tick ${tick}: x error ${dx}, speed error ${dv}")
    endif()
endfunction()

foreach(region pal ntsc)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy
        SDL_MAC_BACKGROUND_APP=1 RAGE_PORT_RAW_INPUT_SCRIPT=1-472:CROSS,473-532:SQUARE,593-6000:CROSS
        "${GAME}" --scenario race-scenario.ini --set race.grid=-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
        --set race.transmission=automatic --set timing.standard=${region}
        --set stop.scene=12 --set stop.timer=475 --set run.frames=1600 --set diagnostics.race_trace=true
        WORKING_DIRECTORY "${SOURCE}" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 80)
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "${region}: race failed (${status})")
    endif()
    # Compare after exactly 0.8 s with the pedal held. Tick 240 already
    # includes the first brake update, so tick 287 completes the 48th.
    if(region STREQUAL "pal")
        set(reference_rpm 2337)
    else()
        set(reference_rpm 2335)
    endif()
    if(NOT trace MATCHES "tick=287 hz=60 [^\n]* rpm=([0-9]+) gear=2 ")
        message(FATAL_ERROR "${region}: missing second-gear braking sample")
    endif()
    math(EXPR rpm_error "${CMAKE_MATCH_1} - ${reference_rpm}")
    if(rpm_error LESS -10 OR rpm_error GREATER 10)
        message(FATAL_ERROR "${region}: braking RPM error ${rpm_error} after 0.8 s")
    endif()
    # Reference coordinates and speeds from the 25/30 Hz simulation.
    # Allow roughly one regional step of travel at each sample.
    if(region STREQUAL "pal")
        check_sample(240 45150 469 32 8)
        check_sample(300 44407 301 24 8)
        check_sample(360 43946 245 24 6)
        check_sample(480 42807 317 30 6)
    else()
        check_sample(240 44382 563 40 10)
        if(NOT trace MATCHES "tick=301 hz=60 [^\n]* gear=2 " OR
           NOT trace MATCHES "tick=302 hz=60 [^\n]* gear=1 ")
            message(FATAL_ERROR "NTSC: expected second-to-first shift at 5.033 s")
        endif()
        check_sample(300 43364 311 24 6)
        check_sample(360 42860 220 12 3)
        check_sample(480 41553 372 30 7)
    endif()
endforeach()
