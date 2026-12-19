cmake_minimum_required(VERSION 3.22)
# CMP0091 must be NEW before enabling C/C++ (also implied by minimum 3.22).
cmake_policy(SET CMP0091 NEW)
project(VibeOrgan VERSION 0.6.5 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Match iPlug2's static MSVC CRT in every configuration and every target.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# --- Options -----------------------------------------------------------------

option(ORGAN_BUILD_APPS "Build iPlug2 CLAP, VST3 and standalone" ON)
option(ORGAN_BUILD_VPO "Build the standalone VibeOrgan VPO application" OFF)
set(ORGAN_TEST_BANK
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json"
    CACHE FILEPATH "Optional .organ.json fixture for CTest")
# Local binaries that are not versioned (PortAudio, Tcl/Tk runtime): see its README.
set(VIBEORGAN_LOCAL_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/../../../dependencies/local"
    CACHE PATH "Folder of local binary dependencies (PortAudio, Tcl/Tk runtime)")
include(CTest)

# --- nlohmann/json: local single header, then a system package, then a pinned download ---

set(VIBEORGAN_JSON_INCLUDE_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../dependencies/json/include"
    CACHE PATH "Directory containing nlohmann/json.hpp")
if(EXISTS "${VIBEORGAN_JSON_INCLUDE_DIR}/nlohmann/json.hpp")
    add_library(vibeorgan_json INTERFACE)
    target_include_directories(vibeorgan_json SYSTEM INTERFACE "${VIBEORGAN_JSON_INCLUDE_DIR}")
    add_library(nlohmann_json::nlohmann_json ALIAS vibeorgan_json)
else()
    find_package(nlohmann_json 3.11 QUIET CONFIG)
    if(NOT TARGET nlohmann_json::nlohmann_json)
        include(FetchContent)
        set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
        set(JSON_Install OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(nlohmann_json
            URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(nlohmann_json)
    endif()
endif()
find_package(Threads REQUIRED)

# --- Shared engine -----------------------------------------------------------

add_library(organ_core STATIC
    src/OrganEngine.cpp
    src/OrganEngineControls.cpp
    src/OrganEngineRender.cpp
    src/OrganEngineState.h
    src/OrganDocument.cpp
    src/OrganDocumentValidation.cpp
    src/OrganDocumentInternal.h
    src/PipeCompiler.cpp
    src/RoomCompiler.cpp
    src/CoefficientDesign.cpp
    src/PipeStereo.h
    src/dsp/DspMath.h
    src/dsp/DspPrimitives.h
    src/dsp/NativeBankReader.h
    src/dsp/NativeParameters.h
    src/dsp/PipeModel.h
    src/dsp/RoomAcoustics.h
    src/dsp/Tremulant.h
    src/sdn/SdnPresetId.h
    src/sdn/SdnTopology.h
    src/sdn/SdnTopology.cpp
    src/sdn/SdnGeometry.h
    src/sdn/SdnGeometry.cpp
    src/sdn/SdnCoupling.h
    src/sdn/SdnCoupling.cpp
    src/sdn/SdnScattering.h
    src/sdn/SdnBands.h
    src/sdn/SdnMaterials.h
    src/sdn/SdnAtmosphere.h
    src/sdn/SdnAtmosphere.cpp
    src/sdn/SdnFilters.h
    src/sdn/SdnFilters.cpp
    src/sdn/SdnDecayAnalysis.h
    src/sdn/SdnDecayAnalysis.cpp
    src/sdn/SdnNetwork.h
    src/sdn/SdnNetwork.cpp
    src/sdn/SdnPresets.h
    src/sdn/SdnPresets.cpp
    src/sdn/SdnPresetCalibration.inc
    src/sdn/SdnRoomMetrics.h
    src/sdn/SdnRoomMetrics.cpp)
# Keep every translation unit that uses the private engine layout in sync,
# including on localized MSVC/Ninja installations that miss showIncludes dependencies.
set_source_files_properties(src/OrganEngine.cpp src/OrganEngineControls.cpp src/OrganEngineRender.cpp
    PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/OrganEngineState.h")
# These files share the concrete SDN object layout across translation units.
set_property(SOURCE
    src/OrganEngine.cpp src/OrganEngineControls.cpp src/OrganEngineRender.cpp
    src/sdn/SdnNetwork.cpp src/sdn/SdnPresets.cpp
    tests/sdn_test.cpp tests/sdn_audit.cpp tools/sdn_calibration/sdn_calibrate.cpp
    APPEND PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sdn/SdnNetwork.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sdn/SdnPresets.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sdn/SdnTopology.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sdn/SdnCoupling.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sdn/SdnFilters.h")
set_property(SOURCE src/sdn/SdnPresets.cpp APPEND PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sdn/SdnPresetCalibration.inc")
target_include_directories(organ_core PUBLIC src)
option(ORGAN_SDN_PROFILE "Sample acoustic stage timings for the offline audit" OFF)
if(ORGAN_SDN_PROFILE)
    target_compile_definitions(organ_core PUBLIC ORGAN_SDN_PROFILE)
endif()
target_link_libraries(organ_core PRIVATE nlohmann_json::nlohmann_json PUBLIC Threads::Threads)
set_target_properties(organ_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(organ_core PRIVATE /W4 /fp:precise /utf-8)
else()
    target_compile_options(organ_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Python and other native clients use the same DSP static core as iPlug2.
add_library(vibeorgan_native SHARED src/NativeApi.cpp)
target_link_libraries(vibeorgan_native PRIVATE organ_core)
target_include_directories(vibeorgan_native PUBLIC src)

# --- Tools and test programs (built in every configuration) ------------------

# organ_tool(<name> <source> [LINK <libs>...] [TEST]): one executable from VibeOrganPlugins/tests.
# TEST keeps assertions in Release, as every regression program needs.
function(organ_tool name source)
    cmake_parse_arguments(ARG "TEST" "" "LINK" ${ARGN})
    add_executable(${name} tests/${source})
    target_link_libraries(${name} PRIVATE ${ARG_LINK})
    if(ARG_TEST)
        if(MSVC)
            target_compile_options(${name} PRIVATE /UNDEBUG)
        else()
            target_compile_options(${name} PRIVATE -UNDEBUG)
        endif()
    endif()
endfunction()

# The four regression programs take a document, so they are also useful tools.
organ_tool(organ_core_test core_test.cpp LINK organ_core TEST)
organ_tool(organ_console_test console_test.cpp LINK organ_core TEST)
organ_tool(organ_document_test document_test.cpp LINK organ_core TEST)
organ_tool(organ_upgrade_test upgrade_test.cpp LINK organ_core nlohmann_json::nlohmann_json TEST)
# Development-only benchmarks and coefficient inspection, independent of iPlug2.
organ_tool(organ_render_benchmark benchmark_render.cpp LINK organ_core)
organ_tool(organ_stereo_benchmark benchmark_pipe_stereo.cpp LINK organ_core)
organ_tool(organ_compile_test compile_document.cpp LINK organ_core)
organ_tool(organ_pipe_profile profile_pipe.cpp LINK organ_core nlohmann_json::nlohmann_json)
organ_tool(organ_jet_benchmark benchmark_jet_drive.cpp LINK organ_core nlohmann_json::nlohmann_json)
# A/B measurement of the jet-drive mouth couplings (docs/jet_drive/06_IMPEDANCE_COUPLING.md).
organ_tool(jet_coupling_ab jet_coupling_ab.cpp LINK organ_core)
# Shared FDN versus SDN late field on a real instrument (cost and finite output).
organ_tool(organ_late_reverb_benchmark benchmark_late_reverb.cpp LINK organ_core)
organ_tool(sdn_audit sdn_audit.cpp LINK organ_core nlohmann_json::nlohmann_json)
# Offline calibration and measurement of the SDN presets (docs/SDN_IMPLEMENTATION.md).
add_executable(sdn_calibrate tools/sdn_calibration/sdn_calibrate.cpp)
target_link_libraries(sdn_calibrate PRIVATE organ_core nlohmann_json::nlohmann_json)
target_include_directories(sdn_calibrate PRIVATE src)

# --- Regression tests --------------------------------------------------------

if(BUILD_TESTING)
    organ_tool(console_layout_test console_layout_test.cpp TEST)
    organ_tool(realtime_exchange_test realtime_exchange_test.cpp LINK Threads::Threads TEST)
    target_include_directories(realtime_exchange_test PRIVATE src)
    if(MSVC)
        target_compile_options(realtime_exchange_test PRIVATE /utf-8)
    endif()
    organ_tool(render_tile_test render_tile_test.cpp LINK organ_core TEST)
    organ_tool(pitch_resampler_test pitch_resampler_test.cpp TEST)
    target_include_directories(pitch_resampler_test PRIVATE src)
    organ_tool(fast_tanh_test fast_tanh_test.cpp TEST)
    target_include_directories(fast_tanh_test PRIVATE src)
    organ_tool(sdn_test sdn_test.cpp LINK organ_core TEST)
    organ_tool(acoustic_integration_test acoustic_integration_test.cpp
               LINK organ_core nlohmann_json::nlohmann_json TEST)
    organ_tool(character_test character_test.cpp
               LINK organ_core nlohmann_json::nlohmann_json TEST)
    organ_tool(jet_drive_test jet_drive_test.cpp LINK organ_core TEST)
    organ_tool(resonator_impedance_test resonator_impedance_test.cpp LINK organ_core TEST)
    organ_tool(jet_coupling_test jet_coupling_test.cpp LINK organ_core TEST)

    add_test(NAME console_layout_regression COMMAND console_layout_test)
    add_test(NAME realtime_exchange_regression COMMAND realtime_exchange_test)
    add_test(NAME pitch_resampler_regression COMMAND pitch_resampler_test)
    add_test(NAME fast_tanh_regression COMMAND fast_tanh_test)
    add_test(NAME sdn_regression COMMAND sdn_test)
    add_test(NAME jet_drive_regression COMMAND jet_drive_test)
    # With the test instrument, also checks that it still compiles and loads.
    add_test(NAME resonator_impedance_regression
             COMMAND resonator_impedance_test "${ORGAN_TEST_BANK}")
    add_test(NAME jet_coupling_regression COMMAND jet_coupling_test)
    # The calibration tool on one family: renders, measures and checks the
    # Clear / Neutral / Warm orderings (the full run is documented, not a test).
    add_test(NAME sdn_calibration_studio
             COMMAND sdn_calibrate --strict --only studio_clear,studio_neutral,studio_warm
                     --report "${CMAKE_CURRENT_BINARY_DIR}/sdn_calibration_studio.json")
    if(ORGAN_TEST_BANK)
        add_test(NAME render_tile_regression COMMAND render_tile_test "${ORGAN_TEST_BANK}")
        add_test(NAME organ_core_regression COMMAND organ_core_test "${ORGAN_TEST_BANK}")
        add_test(NAME organ_console_regression COMMAND organ_console_test "${ORGAN_TEST_BANK}")
        add_test(NAME organ_upgrade_regression COMMAND organ_upgrade_test "${ORGAN_TEST_BANK}")
        set_tests_properties(organ_upgrade_regression PROPERTIES TIMEOUT 90)
        add_test(NAME voice_character_regression COMMAND character_test "${ORGAN_TEST_BANK}")
        add_test(NAME acoustic_integration COMMAND acoustic_integration_test "${ORGAN_TEST_BANK}")
        set_tests_properties(acoustic_integration PROPERTIES TIMEOUT 900)
    endif()
    file(GLOB ORGAN_EXAMPLE_DOCUMENTS
        "${CMAKE_CURRENT_SOURCE_DIR}/../../../examples/organs/*.organ.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/../../../examples/organs/compositions/*.organ.json")
    if(ORGAN_EXAMPLE_DOCUMENTS)
        add_test(NAME organ_documents_48k COMMAND organ_document_test 48000 ${ORGAN_EXAMPLE_DOCUMENTS})
    endif()
endif()

# --- Applications ------------------------------------------------------------

if(ORGAN_BUILD_APPS)
    include(cmake/VibeOrganPlugin.cmake)
endif()
if(ORGAN_BUILD_VPO)
    add_subdirectory(../VibeOrganVPO VibeOrganVPO)
endif()
