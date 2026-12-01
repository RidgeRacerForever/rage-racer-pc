string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef id)
set(root "${OUTPUT_ROOT}/modern-features-${id}")
file(MAKE_DIRECTORY "${root}")
function(run_feature name aspect filtering post grading width expected_hash)
    set(brightness 1.0)
    if(ARGC GREATER 7)
        set(brightness "${ARGV7}")
    endif()
    set(capture "${root}/${name}.ppm")
    set(scenario "${root}/${name}.ini")
    file(WRITE "${scenario}" "[modern]\nassets = disc\n[video]\nrenderer = modern\ninternal_scale = 1\naspect = ${aspect}\nfps = logic\ntexture_filter = ${filtering}\npost = ${post}\ngrading = ${grading}\n[diagnostics]\nmodern_dump = ${capture}\nmodern_dump_scene_id = 12\nmodern_dump_timer = 120\n[race]\nenabled = true\nmode = grand-prix\nseries = gp\nclass = 0\ncourse = 0\ncar = 3\n[run]\nframes = 2500\n[stop]\nscene = 12\ntimer = 130\n")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy
        RAGE_PORT_DISABLE_HOST_INPUT=1 RAGE_PORT_SYNC_RANDOM=12@0=1
        "${GAME}" --scenario "${scenario}" --set "video.brightness=${brightness}"
        --set modern.authored_cars=0 --set "hd.store=${root}/no-hd" --set mods.directory=
        WORKING_DIRECTORY "${SOURCE}" TIMEOUT 165
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT result EQUAL 0 OR NOT EXISTS "${capture}")
        message(FATAL_ERROR "Modern ${name} capture failed: ${root}\n${output}${error}")
    endif()
    execute_process(COMMAND "${CHECK}" nonempty "${capture}" ${width} 240 RESULT_VARIABLE check_result)
    if(NOT check_result EQUAL 0)
        message(FATAL_ERROR "Modern ${name} capture is invalid: ${root}")
    endif()
    file(SHA256 "${capture}" actual_hash)
    if(NOT actual_hash STREQUAL expected_hash)
        message(FATAL_ERROR "Modern ${name} reference changed: ${actual_hash}")
    endif()
    set("${name}_hash" "${actual_hash}" PARENT_SCOPE)
endfunction()
# Stock imported geometry isolates these presentation references from local HD
# mod packs. References include the new native HUD and brighter 100% baseline.
run_feature(baseline auto nearest none off 320 3df4d3516fdeebe3ce13cb9ebbb8a427cf772cdb998c1502e894ef152292c440)
run_feature(enhanced 16:9 linear fxaa vibrant 426 6d46811fd3564e2fff3a17bd82e79168213447a46d1ffce458bc3fe6dc66ad51)
run_feature(neutral auto nearest none off 320 2a5f3ca5d25596494b97778175faffc07336049deaf3b15018f1ddf7bef001f2 0.8695652174)
if(baseline_hash STREQUAL enhanced_hash)
    message(FATAL_ERROR "Modern enhancement pipeline did not affect output: ${root}")
endif()
