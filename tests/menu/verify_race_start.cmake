# Exercise the title and both preparation screens with a new smoke profile.
set(modes grand-prix time-attack custom duel)
list(FIND modes "${MODE}" down_count)
if(down_count LESS 0)
    message(FATAL_ERROR "Unknown race mode ${MODE}")
endif()
set(script "")
while(down_count GREATER 0)
    math(EXPR timer "44 - 4 * ${down_count}")
    string(APPEND script "4@${timer}:DOWN,")
    math(EXPR down_count "${down_count} - 1")
endwhile()
string(APPEND script "4@44:CONFIRM")
set(class_index 0)
if(CONFIGURE_RULES)
    # Select class 3, then return to Choose Car in the same screen.
    string(APPEND script ",8@130@1:DOWN,8@140@1:RIGHT,8@150@1:RIGHT,8@160@1:UP")
    set(class_index 2)
endif()
string(APPEND script ",8@200@1:CONFIRM")

set(grid "${MODE}")
set(rivals 11)
set(duel 0)
if(MODE STREQUAL "time-attack")
    set(rivals 0)
elseif(MODE STREQUAL "duel")
    set(grid custom)
    set(rivals 1)
    set(duel 1)
endif()
set(laps 3)
set(series 0)
if(CONFIGURE_RULES)
    # Setup opens on the first adjustable row. Move up to Start Race,
    # then past Controls to CPU rivals,
    # Direction and Laps. Return to Car and start the configured race.
    string(APPEND script ",8@400@4:R1,8@410@4:UP,8@420@4:UP,8@430@4:UP,8@440@4:LEFT"
        ",8@450@4:UP,8@460@4:RIGHT,8@470@4:UP,8@480@4:RIGHT"
        ",8@540@4:L1,8@560@4:CONFIRM")
    set(laps 4)
    set(series 1)
    set(rivals 0)
else()
    string(APPEND script ",8@450@4:CONFIRM")
endif()
if(NOT "$ENV{RAGE_TEST_DISC}" STREQUAL "")
    set(disc --set "disc.image=$ENV{RAGE_TEST_DISC}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1
    SDL_MAC_BACKGROUND_APP=1 SDL_AUDIODRIVER=dummy "${GAME}" ${disc}
    --set input.disable_host=true --set input.raw_script=0:UP
    --set "input.state_script=${script}" --set video.fps=logic
    --set stop.scene=12 --set stop.timer=90 --set run.frames=5000
    WORKING_DIRECTORY "${SOURCE}" RESULT_VARIABLE result
    OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT error MATCHES "scene=12 timer=90" OR
   NOT output MATCHES "gp_class=${class_index} " OR
   NOT output MATCHES "${grid}-grid laps=${laps} series=${series} rivals=${rivals} duel=${duel}")
    message(FATAL_ERROR "Starting ${MODE} from the title produced an unexpected race:\n${output}\n${error}")
endif()
