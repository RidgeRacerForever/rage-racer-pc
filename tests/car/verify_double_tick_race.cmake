if(NOT DEFINED GAME OR NOT DEFINED SOURCE)
    message(FATAL_ERROR "GAME and SOURCE are required")
endif()

# Both legacy preferences must run at the fixed rate. Release and reapply gas.
function(drive_race rate standard retail_ticks)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env
            PSYZ_HEADLESS=1 SDL_MAC_BACKGROUND_APP=1 SDL_AUDIODRIVER=dummy
            RAGE_PORT_SCENARIO=1
            RAGE_PORT_SCENARIO_MODE=1
            RAGE_PORT_SCENARIO_SERIES=1
            RAGE_PORT_SCENARIO_CLASS=4
            RAGE_PORT_SCENARIO_COURSE=3
            RAGE_PORT_SCENARIO_CAR=12
            RAGE_PORT_SMOKE_FRAMES=6000
            RAGE_PORT_SMOKE_STOP_SCENE=12
            RAGE_PORT_SMOKE_STOP_SCENE_TIMER=490
            RAGE_PORT_RAW_INPUT_SCRIPT=1-300:CROSS,450-620:CROSS,621-700:SQUARE,701-6000:CROSS
            "${GAME}"
            --set boot.direct=true
            --set boot.skip_sequences=true
            --set video.renderer=modern
            --set race.transmission=automatic
            --set start.freeze=false
            --set diagnostics.race_trace=1
            --set timing.standard=${standard}
            --set game.tick_rate=${rate}
        WORKING_DIRECTORY "${SOURCE}"
        TIMEOUT 100
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE error)
    if(NOT result STREQUAL "0")
        message(FATAL_ERROR "race failed (${rate}, ${result}):\n${out}${error}")
    endif()
    foreach(tick 300 360)
        if(NOT error MATCHES "racetrace frame=[0-9]+ tick=${tick} hz=60 x=(-?[0-9]+) z=(-?[0-9]+) speed=([1-9][0-9]*) [^\n]* timer=([0-9]+) accelerator=256 ")
            message(FATAL_ERROR "${standard}: no acceleration at live tick ${tick}")
        endif()
        set(position_${tick} "${CMAKE_MATCH_1},${CMAKE_MATCH_2}")
        set(timer_${tick} "${CMAKE_MATCH_4}")
    endforeach()
    math(EXPR elapsed "${timer_360} - ${timer_300}")
    if(NOT elapsed EQUAL retail_ticks OR position_300 STREQUAL position_360)
        message(FATAL_ERROR "${standard}: unexpected clock advance or stationary car")
    endif()
    if(NOT error MATCHES "tick=150 hz=60 [^\n]* accelerator=0 ")
        message(FATAL_ERROR "${standard}: releasing the accelerator was lost")
    endif()
    if(NOT error MATCHES "tick=466 hz=60 [^\n]* speed=([0-9]+) [^\n]* accelerator=0 [^\n]* brake=256 ")
        message(FATAL_ERROR "${standard}: brake input missing before reapplying gas")
    endif()
    set(braking_speed "${CMAKE_MATCH_1}")
    if(NOT error MATCHES "tick=540 hz=60 [^\n]* speed=([0-9]+) [^\n]* accelerator=256 [^\n]* brake=0 ")
        message(FATAL_ERROR "${standard}: accelerator input missing after braking")
    endif()
    if(CMAKE_MATCH_1 LESS_EQUAL braking_speed)
        message(FATAL_ERROR "${standard}: car failed to accelerate after braking")
    endif()
endfunction()

drive_race(retail pal 25)
drive_race(double ntsc 30)
