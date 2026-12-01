# Development build only. Uses the same game and provider objects as the smoke host.
get_target_property(lab_sources rage-racer-smoke SOURCES)
add_executable(rage-racer-filament-lab EXCLUDE_FROM_ALL ${lab_sources})
add_executable(rage-lab-steering-check EXCLUDE_FROM_ALL "${CMAKE_CURRENT_LIST_DIR}/steering_check.cpp")
target_compile_features(rage-lab-steering-check PRIVATE cxx_std_20)
add_dependencies(rage-racer-filament-lab rage-lab-steering-check)
target_compile_definitions(rage-racer-filament-lab PRIVATE RAGE_SMOKE_TARGET=1 RAGE_FILAMENT_LAB=1)
add_executable(rage-racer-filament EXCLUDE_FROM_ALL ${RAGE_APP_SOURCES})
target_compile_definitions(rage-racer-filament PRIVATE RAGE_FILAMENT_LAB=1)
set(shader "${CMAKE_CURRENT_BINARY_DIR}/render-lab/race_material.inc")
set(glass_shader "${CMAKE_CURRENT_BINARY_DIR}/render-lab/transparent_material.inc")
set(halo_shader "${CMAKE_CURRENT_BINARY_DIR}/render-lab/lamp_halo.inc")
add_custom_command(OUTPUT "${halo_shader}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/render-lab"
    COMMAND "${RAGE_FILAMENT_SDK}/bin/matc" -p desktop -a metal -f header -o "${halo_shader}"
        "${CMAKE_CURRENT_LIST_DIR}/lamp_halo.mat"
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/lamp_halo.mat" VERBATIM)
set(native_asphalt "${CMAKE_SOURCE_DIR}/src/port/modern/shaders/native_texture.frag.glsl")
set(race_source "${CMAKE_CURRENT_BINARY_DIR}/render-lab/live.mat")
add_custom_command(OUTPUT "${shader}" "${glass_shader}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/render-lab"
    COMMAND ${CMAKE_COMMAND} "-Dnative=${native_asphalt}" "-Dtemplate=${CMAKE_CURRENT_LIST_DIR}/live.mat"
        "-Doutput=${race_source}" -P "${CMAKE_CURRENT_LIST_DIR}/road_material.cmake"
    COMMAND "${RAGE_FILAMENT_SDK}/bin/matc" -p desktop -a metal -f header -o "${shader}"
        "${race_source}"
    COMMAND "${RAGE_FILAMENT_SDK}/bin/matc" -p desktop -a metal -f header -Pblending=transparent
        -DTRANSPARENT_SURFACE=1 -o "${glass_shader}" "${race_source}"
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/live.mat" "${native_asphalt}" "${CMAKE_CURRENT_LIST_DIR}/road_material.cmake" VERBATIM)
enable_language(ASM)
add_executable(rage-lab-bake-clouds EXCLUDE_FROM_ALL "${CMAKE_CURRENT_LIST_DIR}/bake_clouds.cpp")
target_compile_features(rage-lab-bake-clouds PRIVATE cxx_std_20)
target_include_directories(rage-lab-bake-clouds PRIVATE src/port)
set(cloud_field "${CMAKE_CURRENT_BINARY_DIR}/render-lab/cloud-field.bin")
add_custom_command(OUTPUT "${cloud_field}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/render-lab"
    COMMAND rage-lab-bake-clouds "${cloud_field}"
    DEPENDS rage-lab-bake-clouds VERBATIM)
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/cloud_field.S" PROPERTIES
    OBJECT_DEPENDS "${cloud_field}" COMPILE_DEFINITIONS "RAGE_LAB_CLOUD_FILE=\"${cloud_field}\"")
add_library(rage-filament-live STATIC "${CMAKE_CURRENT_LIST_DIR}/cloud_field.S" "${cloud_field}" "${CMAKE_CURRENT_LIST_DIR}/live.cpp" "${shader}" "${glass_shader}" "${halo_shader}")
target_compile_features(rage-filament-live PRIVATE cxx_std_20)
target_include_directories(rage-filament-live PRIVATE "${RAGE_FILAMENT_SDK}/include" src src/port)
target_include_directories(rage-filament-live PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/render-lab")
foreach(lib filament backend filabridge filaflat utils geometry ibl shaders bluegl bluevk smol-v perfetto abseil zstd)
    list(APPEND filament_libs "${RAGE_FILAMENT_SDK}/lib/${CMAKE_HOST_SYSTEM_PROCESSOR}/lib${lib}.a")
endforeach()
target_link_libraries(rage-filament-live PRIVATE ${filament_libs} "-framework Metal" "-framework Foundation"
    "-framework Cocoa" "-framework CoreVideo" "-framework QuartzCore" "-framework CoreGraphics"
    "-framework IOKit" "-framework CoreMedia" "-framework VideoToolbox")
target_link_libraries(rage-racer-filament-lab PRIVATE rage-filament-live)
target_link_libraries(rage-racer-filament PRIVATE rage-filament-live)
list(APPEND RAGE_PORT_TARGETS rage-racer-filament-lab rage-racer-filament)
# SDL GPU has no public native-texture accessor. Restrict the bridge to this lab.
enable_language(OBJC OBJCXX)
target_sources(rage-filament-live PRIVATE "${CMAKE_CURRENT_LIST_DIR}/metal_queues.mm")
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/metal_queues.mm" PROPERTIES COMPILE_OPTIONS "-fobjc-arc;-std=c++20")
add_library(rage-lab-metal STATIC "${CMAKE_CURRENT_LIST_DIR}/metal_interop.m")
target_include_directories(rage-lab-metal PRIVATE $<TARGET_PROPERTY:SDL3-static,INCLUDE_DIRECTORIES>)
target_compile_definitions(rage-lab-metal PRIVATE USING_GENERATED_CONFIG_H SDL_STATIC_LIB)
target_compile_options(rage-lab-metal PRIVATE -fobjc-arc -Wno-deprecated-declarations)
target_link_libraries(rage-filament-live PRIVATE rage-lab-metal)
add_executable(rage-lab-gpu-retirement EXCLUDE_FROM_ALL "${CMAKE_CURRENT_LIST_DIR}/gpu_retirement.c")
target_link_libraries(rage-lab-gpu-retirement PRIVATE rage-lab-metal SDL3-static "-framework Metal" "-framework Foundation")
foreach(name FullscreenVert BlitFrom2D BlitFrom2DArray BlitFrom3D BlitFromCube BlitFromCubeArray)
    target_compile_definitions(rage-lab-metal PRIVATE
        ${name}_metallib=RenderLab_${name}_metallib ${name}_metallib_len=RenderLab_${name}_metallib_len)
endforeach()
