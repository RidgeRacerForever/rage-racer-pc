# Reference headings and body angles recorded with unscaled UpdatePlayerCar
# at 25/30 Hz on the same Mythical Coast grid. Steering is held for 200 ms
# in each direction, starting four and five seconds after the standing start.
function(check_pose tick ref_heading ref_yaw)
    if(NOT trace MATCHES "tick=${tick} hz=60 [^\n]* heading=([0-9]+) yaw=([0-9]+) ")
        message(FATAL_ERROR "${standard}: missing pose at tick ${tick}")
    endif()
    math(EXPR heading_error "${CMAKE_MATCH_1} - ${ref_heading}")
    math(EXPR yaw_error "${CMAKE_MATCH_2} - ${ref_yaw}")
    # Eight of the 4096 angle units in one turn is about 0.7 degrees.
    if(heading_error LESS -8 OR heading_error GREATER 8 OR yaw_error LESS -8 OR yaw_error GREATER 8)
        message(FATAL_ERROR "${standard}: heading/yaw errors at tick ${tick}: ${heading_error}/${yaw_error}")
    endif()
endfunction()

foreach(standard pal ntsc)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy
        SDL_MAC_BACKGROUND_APP=1
        RAGE_PORT_RAW_INPUT_SCRIPT=1-472:CROSS,473-484:CROSS+RIGHT,485-532:CROSS,533-544:CROSS+LEFT,545-569:CROSS,570-589:CROSS+LEFT,590-602:CROSS+RIGHT,603-6000:CROSS
        "${GAME}" --scenario race-scenario.ini --set race.transmission=automatic
        --set timing.standard=${standard} --set stop.scene=12 --set stop.timer=430
        --set run.frames=1600 --set diagnostics.race_trace=true
        WORKING_DIRECTORY "${SOURCE}" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 80)
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "${standard}: race failed (${status})")
    endif()
    # Decomp UpdateCarBodyRoll clears the old lock on reversal. On the next
    # update the held button must already build lock in the opposite direction.
    if(NOT trace MATCHES "frame=590 tick=[^\n]* steer_pos=0\n" OR
       NOT trace MATCHES "frame=591 tick=[^\n]* steer_pos=[1-9][0-9]*\n")
        message(FATAL_ERROR "${standard}: delayed digital countersteer")
    endif()
    if(standard STREQUAL "pal")

        check_pose(252 3111 3138)
        check_pose(312 3162 3140)
    else()
        check_pose(252 3120 3154)
        check_pose(312 3175 3147)
    endif()
endforeach()

# Trigger a brake-induced slide in a playable race and countersteer while
# it is active. Check the recovery sequence independently of the speed trace.
execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy
    SDL_MAC_BACKGROUND_APP=1
    RAGE_PORT_RAW_INPUT_SCRIPT=1-603:CROSS,604-646:CROSS+LEFT,647-654:SQUARE+LEFT,655-683:CROSS+RIGHT,684-6000:CROSS
    "${GAME}" --scenario race-scenario.ini --set race.car=12 --set race.transmission=automatic
    --set race.grid=-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1 --set timing.standard=pal
    --set stop.scene=12 --set stop.timer=465 --set run.frames=1500 --set diagnostics.race_trace=true
    WORKING_DIRECTORY "${SOURCE}" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 80)
if(NOT status STREQUAL "0" OR
   NOT trace MATCHES "frame=655 tick=[^\n]* motion=1 [^\n]* steer_pos=0\n" OR
   NOT trace MATCHES "frame=656 tick=[^\n]* motion=1 [^\n]* steer_pos=[1-9][0-9]*\n" OR
   NOT trace MATCHES "frame=740 tick=[^\n]* motion=2 " OR
   NOT trace MATCHES "frame=780 tick=[^\n]* motion=0 ")
    message(FATAL_ERROR "PAL: expected countersteer during slide followed by recovery and normal driving")
endif()
