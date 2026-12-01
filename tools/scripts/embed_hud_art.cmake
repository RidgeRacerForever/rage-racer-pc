file(READ "${INPUT}" bytes HEX)
string(REGEX REPLACE "(..)" "0x\\1," bytes "${bytes}")
# Keep physical source lines short for MSVC as well as Clang/GCC.
set(line_pattern "")
foreach(index RANGE 0 15)
    string(APPEND line_pattern "0x[0-9a-f][0-9a-f],")
endforeach()
string(REGEX REPLACE "(${line_pattern})" "\\1\n" bytes "${bytes}")
file(WRITE "${OUTPUT}" "/* Bundled own HUD artwork. Generated; see assets/provenance.json. */\nstatic const unsigned char s_hudPng[]={\n${bytes}\n};\n")
