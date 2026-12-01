if(NOT EXISTS "${SOURCE}/disc/PAL/Rage Racer (Europe).cue")
    message("SKIP: the R4 driving scenario uses the European grid and clock")
    return()
endif()
foreach(model drift grip)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy
        SDL_MAC_BACKGROUND_APP=1
        RAGE_PORT_RAW_INPUT_SCRIPT=1-603:CROSS,604-665:CROSS+LEFT,666-677:SQUARE+LEFT,678-705:CROSS+RIGHT,706-6000:CROSS
        "${GAME}" --scenario race-scenario.ini --set gameplay.driving_model=r4-${model}
        --set race.car=12 --set race.transmission=automatic
        --set race.grid=-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1 --set timing.standard=pal
        --set stop.scene=12 --set stop.timer=520 --set run.frames=1600 --set diagnostics.race_trace=true
        WORKING_DIRECTORY "${SOURCE}" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 60)
    if(NOT status STREQUAL "0" OR NOT trace MATCHES "R4 ${model} player dynamics" OR
       NOT trace MATCHES "racetrace [^\n]*speed=1[0-9][0-9][0-9] rpm=[1-9][0-9]* gear=[2-6] " OR
       NOT trace MATCHES "racetrace [^\n]*brake=256 ")
        message(FATAL_ERROR "${model}: expected player acceleration, upshift and braking")
    endif()
    if(model STREQUAL "drift")
        if(NOT trace MATCHES "R4 slide started" OR NOT trace MATCHES "R4 slide ended")
            message(FATAL_ERROR "The brake and countersteer sequence did not enter and exit an R4 slide")
        endif()
    elseif(trace MATCHES "R4 slide started")
        message(FATAL_ERROR "The grip model entered the drift state")
    endif()
endforeach()
