# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.20)
project(wxl-modern-adt LANGUAGES CXX)

find_package(WarcraftXL 1.2 CONFIG REQUIRED)

file(GLOB_RECURSE WXL_MODERN_ADT_SRC CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
# The generated baselines are what the native copies started from and are tested against: not in the DLL.
list(FILTER WXL_MODERN_ADT_SRC EXCLUDE REGEX "/src/gen/")

# The readers alone (no client code): linked by the DLL and by the tests.
file(GLOB_RECURSE WXL_MODERN_ADT_FORMAT CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/format/*.cpp")
add_library(wxl-modern-adt-format STATIC ${WXL_MODERN_ADT_FORMAT})
set_target_properties(wxl-modern-adt-format PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_include_directories(wxl-modern-adt-format PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(wxl-modern-adt-format PUBLIC WarcraftXL::sdk)
list(REMOVE_ITEM WXL_MODERN_ADT_SRC ${WXL_MODERN_ADT_FORMAT})

# The far object files and what distance decides for their placements (no client code): linked by the DLL and the tests.
file(GLOB_RECURSE WXL_MODERN_ADT_FAR CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/far/*.cpp")
add_library(wxl-modern-adt-far STATIC ${WXL_MODERN_ADT_FAR})
set_target_properties(wxl-modern-adt-far PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_include_directories(wxl-modern-adt-far PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(wxl-modern-adt-far PUBLIC WarcraftXL::sdk)
list(REMOVE_ITEM WXL_MODERN_ADT_SRC ${WXL_MODERN_ADT_FAR})

# The retail sound emitters as rows and their place on the map grid (no client code; src/sound/play/ is the client's
# side, in the DLL): linked by the DLL and the tests.
file(GLOB WXL_MODERN_ADT_SOUND CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/sound/*.cpp")
add_library(wxl-modern-adt-sound STATIC ${WXL_MODERN_ADT_SOUND})
set_target_properties(wxl-modern-adt-sound PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_include_directories(wxl-modern-adt-sound PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
list(REMOVE_ITEM WXL_MODERN_ADT_SRC ${WXL_MODERN_ADT_SOUND})

# The retail map lights as records and the client's point light terms (no client code; src/maplight/play/ is the client's
# side, in the DLL): linked by the DLL and the tests.
file(GLOB WXL_MODERN_ADT_MAPLIGHT CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/maplight/*.cpp")
add_library(wxl-modern-adt-maplight STATIC ${WXL_MODERN_ADT_MAPLIGHT})
set_target_properties(wxl-modern-adt-maplight PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_include_directories(wxl-modern-adt-maplight PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
list(REMOVE_ITEM WXL_MODERN_ADT_SRC ${WXL_MODERN_ADT_MAPLIGHT})

wxl_add_extension(wxl-modern-adt
    SOURCES ${WXL_MODERN_ADT_SRC}
    MANIFEST wxl.json
    SETTINGS src/native/NativeSettings.hpp
             src/far/FarSettings.hpp
             src/fog/FogSettings.hpp
             src/water/WaterSettings.hpp
             src/sound/SoundSettings.hpp
             src/post/PostSettings.hpp
             src/draw/DiagnosticsSettings.hpp
             src/maplight/MapLightSettings.hpp
    LINK WarcraftXL::offsets wxl-modern-adt-format wxl-modern-adt-far wxl-modern-adt-sound wxl-modern-adt-maplight)
target_include_directories(wxl-modern-adt PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

# The extension's own Direct3D 9 programs (programs/*.hlsl and shaders/*.hlsl: the terrain families, the retail water and
# surface liquids, the fog passes, the colour grading) are not built in this version: no bytecode is produced, nothing is
# embedded, and every feature that draws with one is off (src/draw/OwnPrograms.hpp). The sources stay for the change that
# compiles them when the game runs.
set(WXL_MODERN_ADT_OUTPUT_DIR "${CMAKE_BINARY_DIR}/Extensions/wxl-modern-adt")

# The native programs (wxl.gxnative, a renderer that draws the client's GX stream itself): shaders/native/<name>.hlsl
# compiled by DXC to SPIR-V (SM 6.6, Vulkan 1.3) as FILES, <build>/Extensions/wxl-modern-adt/shaders/<name>.spv, beside
# the DLL (copy the folder to install); nothing is embedded and nothing is compiled when the game runs. The renderer finds
# one by "wxl-modern-adt/<name>". Each file defines PsMain (a pixel program run over a full-screen triangle) -> <name>.spv,
# or CsMain (a compute program, wxl.gxnative version 2) -> <name>.cs.spv. DXC is WXL_DXC, else the Vulkan SDK's
# (VULKAN_SDK), else the PATH's; spirv-val, when found, checks every file (a ctest test). The *.hlsli beside them are
# included, never built alone. Off by default: the settings that use these passes are off by default too.
option(WXL_MODERN_ADT_NATIVE_PROGRAMS "Build the native programs (shaders/native/*.hlsl) to .spv files with DXC" OFF)
if(WXL_MODERN_ADT_NATIVE_PROGRAMS)
    find_program(WXL_DXC NAMES dxc HINTS "$ENV{VULKAN_SDK}/Bin" DOC "DXC with its SPIR-V back end (the Vulkan SDK's)")
    if(NOT WXL_DXC)
        message(FATAL_ERROR "wxl-modern-adt's native programs need DXC with SPIR-V (the Vulkan SDK; WXL_DXC), or -DWXL_MODERN_ADT_NATIVE_PROGRAMS=OFF")
    endif()
    find_program(WXL_SPIRV_VAL NAMES spirv-val HINTS "$ENV{VULKAN_SDK}/Bin" DOC "spirv-val (the Vulkan SDK's)")
    set(WXL_MODERN_ADT_NATIVE_DIR "${WXL_MODERN_ADT_OUTPUT_DIR}/shaders")
    file(GLOB WXL_MODERN_ADT_NATIVE_HLSL CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/native/*.hlsl")
    set(WXL_MODERN_ADT_NATIVE_SPV "")
    file(GLOB WXL_MODERN_ADT_NATIVE_HLSLI CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/native/*.hlsli")
    foreach(_source IN LISTS WXL_MODERN_ADT_NATIVE_HLSL)
        get_filename_component(_name "${_source}" NAME_WE)
        file(READ "${_source}" _text)
        if(_text MATCHES "(^|[^A-Za-z0-9_])CsMain[ \t]*\\(")
            set(_out "${WXL_MODERN_ADT_NATIVE_DIR}/${_name}.cs.spv")
            set(_stage cs_6_6)
            set(_entry CsMain)
        else()
            set(_out "${WXL_MODERN_ADT_NATIVE_DIR}/${_name}.spv")
            set(_stage ps_6_6)
            set(_entry PsMain)
        endif()
        add_custom_command(OUTPUT "${_out}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${WXL_MODERN_ADT_NATIVE_DIR}"
            COMMAND "${WXL_DXC}" -spirv -fspv-target-env=vulkan1.3 -HV 2021 -Zpr -O3 -WX -T ${_stage} -E ${_entry} -Fo "${_out}" "${_source}"
            DEPENDS "${_source}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/RetailFog.hlsli" ${WXL_MODERN_ADT_NATIVE_HLSLI}
            COMMENT "wxl-modern-adt native program ${_name} (DXC, SPIR-V, ${_entry})"
            VERBATIM)
        list(APPEND WXL_MODERN_ADT_NATIVE_SPV "${_out}")
    endforeach()
    add_custom_target(wxl-modern-adt-native-programs ALL DEPENDS ${WXL_MODERN_ADT_NATIVE_SPV})
    add_dependencies(wxl-modern-adt wxl-modern-adt-native-programs)
    install(FILES ${WXL_MODERN_ADT_NATIVE_SPV} DESTINATION "Extensions/wxl-modern-adt/shaders")
endif()

# The fog styles (fog/FogStyles.hpp): the file the extension reads beside its DLL, the retail fog everywhere as shipped;
# copied beside the build's DLL and installed with it.
set(WXL_MODERN_ADT_FOG_STYLES "${CMAKE_CURRENT_SOURCE_DIR}/fog_styles.json")
configure_file("${WXL_MODERN_ADT_FOG_STYLES}" "${WXL_MODERN_ADT_OUTPUT_DIR}/fog_styles.json" COPYONLY)
install(FILES "${WXL_MODERN_ADT_FOG_STYLES}" DESTINATION "Extensions/wxl-modern-adt")

enable_testing()
wxl_add_load_test(wxl-modern-adt)
wxl_add_baseline_check(wxl-modern-adt SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src")
add_subdirectory(tests)
