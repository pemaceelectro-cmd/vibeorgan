cmake_minimum_required(VERSION 3.22)
# CMP0091 must be NEW before enabling C/C++ (also implied by minimum 3.22).
cmake_policy(SET CMP0091 NEW)
project(VibeOrgan VERSION 0.1.0 LANGUAGES C CXX)
# Match iPlug2's static MSVC CRT in every configuration.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(ORGAN_BUILD_APPS "Build iPlug2 CLAP, VST3 and standalone" ON)
option(ORGAN_BUILD_VPO "Build the standalone VibeOrgan VPO application" OFF)
# Prefer a local single-header copy, then a system package, then a pinned SDK.
set(VIBEORGAN_JSON_INCLUDE_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/json/include"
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
    src/dsp/DspMath.h
    src/dsp/NativeBankReader.h
    src/dsp/DspPrimitives.h
    src/PipeStereo.h
    src/dsp/NativeParameters.h
    src/dsp/PipeModel.h
    src/dsp/RoomAcoustics.h
    src/dsp/Tremulant.h)
# Keep every translation unit that uses the private engine layout in sync,
# including on localized MSVC/Ninja installations that miss showIncludes dependencies.
set_source_files_properties(src/OrganEngine.cpp src/OrganEngineControls.cpp src/OrganEngineRender.cpp
    PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/OrganEngineState.h")
target_include_directories(organ_core PUBLIC src)
find_package(Threads REQUIRED)
target_link_libraries(organ_core PRIVATE nlohmann_json::nlohmann_json PUBLIC Threads::Threads)
set_target_properties(organ_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(organ_core PRIVATE /W4 /fp:precise /utf-8)
else()
    target_compile_options(organ_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_executable(organ_core_test tests/core_test.cpp)
target_link_libraries(organ_core_test PRIVATE organ_core)
add_executable(organ_render_benchmark tests/benchmark_render.cpp)
target_link_libraries(organ_render_benchmark PRIVATE organ_core)
add_executable(organ_stereo_benchmark tests/benchmark_pipe_stereo.cpp)
target_link_libraries(organ_stereo_benchmark PRIVATE organ_core)
add_executable(organ_console_test tests/console_test.cpp)
target_link_libraries(organ_console_test PRIVATE organ_core)
add_executable(organ_document_test tests/document_test.cpp)
target_link_libraries(organ_document_test PRIVATE organ_core)
# Development-only coefficient inspection, independent of iPlug2.
add_executable(organ_compile_test tests/compile_document.cpp)
target_link_libraries(organ_compile_test PRIVATE organ_core)
if(MSVC)
    set_target_properties(
        organ_core organ_core_test organ_document_test organ_compile_test
        organ_console_test organ_render_benchmark organ_stereo_benchmark
        PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
set(ORGAN_TEST_BANK
    "${CMAKE_CURRENT_SOURCE_DIR}/../examples/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json"
    CACHE FILEPATH "Optional .organ.json fixture for CTest")
include(CTest)
if(BUILD_TESTING)
    add_executable(console_layout_test tests/console_layout_test.cpp)
    add_test(NAME console_layout_regression COMMAND console_layout_test)
    find_package(Threads REQUIRED)
    add_executable(realtime_exchange_test tests/realtime_exchange_test.cpp)
    target_include_directories(realtime_exchange_test PRIVATE src)
    target_link_libraries(realtime_exchange_test PRIVATE Threads::Threads)
    if(MSVC)
        target_compile_options(realtime_exchange_test PRIVATE /utf-8)
    endif()
    add_test(NAME realtime_exchange_regression COMMAND realtime_exchange_test)
    add_executable(render_tile_test tests/render_tile_test.cpp)
    target_link_libraries(render_tile_test PRIVATE organ_core)
    if(ORGAN_TEST_BANK)
        add_test(NAME render_tile_regression COMMAND render_tile_test "${ORGAN_TEST_BANK}")
    endif()
    add_executable(pitch_resampler_test tests/pitch_resampler_test.cpp)
    target_include_directories(pitch_resampler_test PRIVATE src)
    add_test(NAME pitch_resampler_regression COMMAND pitch_resampler_test)
    add_executable(fast_tanh_test tests/fast_tanh_test.cpp)
    target_include_directories(fast_tanh_test PRIVATE src)
    add_test(NAME fast_tanh_regression COMMAND fast_tanh_test)
endif()

if(BUILD_TESTING AND ORGAN_TEST_BANK)
    add_test(NAME organ_core_regression COMMAND organ_core_test "${ORGAN_TEST_BANK}")
    add_test(NAME organ_console_regression COMMAND organ_console_test "${ORGAN_TEST_BANK}")
endif()
if(BUILD_TESTING)
    file(GLOB ORGAN_EXAMPLE_DOCUMENTS "${CMAKE_CURRENT_SOURCE_DIR}/../examples/organs/*.organ.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/../examples/organs/compositions/*.organ.json")
    if(ORGAN_EXAMPLE_DOCUMENTS)
        add_test(NAME organ_documents_48k COMMAND organ_document_test 48000 ${ORGAN_EXAMPLE_DOCUMENTS})
    endif()
endif()
if(ORGAN_BUILD_APPS)
    set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/iPlug2" CACHE PATH "iPlug2 checkout")
    if(NOT EXISTS "${IPLUG2_DIR}/iPlug2.cmake")
        message(FATAL_ERROR "Set IPLUG2_DIR to an installed iPlug2 checkout (see README).")
    endif()
    include("${IPLUG2_DIR}/iPlug2.cmake")
    # VibeOrgan uses IGraphics without an embedded browser. iPlug2's
    # find module otherwise downloads WIL and WebView2 at configure time.
    if(WIN32 AND NOT TARGET iPlug2::Extras::IWebViewControl)
        add_library(iPlug2::Extras::IWebViewControl INTERFACE IMPORTED)
    endif()
    find_package(iPlug2 REQUIRED)
    # Prepare the platform resources from the user's SDK checkout, not a second SDK copy.
    set(_template "${IPLUG2_DIR}/Examples/IPlugInstrument/resources")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/resources")
    if(WIN32)
        file(COPY "${_template}/resource.h" DESTINATION "${CMAKE_CURRENT_SOURCE_DIR}/resources")
        file(READ "${_template}/main.rc" _rc)
        string(REPLACE "IPlugInstrument" "VibeOrgan" _rc "${_rc}")
        string(REPLACE "AcmeInc" "VibeOrgan" _rc "${_rc}")
        # The template hard-codes its own version: use the project version instead.
        set(_rc_version "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0")
        string(REGEX REPLACE "(FILE|PRODUCT)VERSION [0-9]+,[0-9]+,[0-9]+,[0-9]+"
               "\\1VERSION ${_rc_version}" _rc "${_rc}")
        string(REGEX REPLACE "VALUE \"(File|Product)Version\", \"[^\"]*\""
               "VALUE \"\\1Version\", \"${PROJECT_VERSION}\"" _rc "${_rc}")
        file(WRITE "${CMAKE_CURRENT_SOURCE_DIR}/resources/main.rc" "${_rc}")
        # Keep a custom VibeOrgan.ico; the template icon is only a fallback.
        if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/VibeOrgan.ico")
            file(COPY_FILE "${_template}/IPlugInstrument.ico" "${CMAKE_CURRENT_SOURCE_DIR}/resources/VibeOrgan.ico")
        endif()
    endif()
    if(APPLE)
        foreach(_type macOS VST3 CLAP)
            if(EXISTS "${_template}/IPlugInstrument-${_type}-Info.plist")
                file(READ "${_template}/IPlugInstrument-${_type}-Info.plist" _plist)
                string(REPLACE "IPlugInstrument" "VibeOrgan" _plist "${_plist}")
                string(REPLACE "AcmeInc" "VibeOrgan" _plist "${_plist}")
                file(WRITE "${CMAKE_CURRENT_SOURCE_DIR}/resources/VibeOrgan-${_type}-Info.plist" "${_plist}")
            endif()
        endforeach()
    endif()
    iplug_add_plugin(VibeOrgan
        SOURCES
            VibeOrgan.cpp
            VibeOrgan.h
            src/OrganEngine.h
            src/ConsoleControls.h
            ui/ConsolePanel.cpp
            ui/ConsolePanel.h
            ui/KeyboardLayout.h
            ui/ConsoleLayout.h
            ui/ConsoleTheme.h
            ui/DivisionStopPages.h
        LINK organ_core
        RESOURCES "${IPLUG2_DIR}/Examples/IPlugInstrument/resources/fonts/Roboto-Regular.ttf"
        RC_INCLUDE_DIRS "${_template}/fonts"
        FORMATS CLAP VST3 APP
        UI IGRAPHICS)
    foreach(_format clap vst3 app)
        if(NOT TARGET VibeOrgan-${_format})
            message(FATAL_ERROR "Missing VibeOrgan-${_format}: install the required iPlug2 SDKs and reconfigure")
        endif()
        if(WIN32)
            get_target_property(_sources VibeOrgan-${_format} SOURCES)
            if(NOT "${_sources}" MATCHES "main\\.rc")
                target_sources(VibeOrgan-${_format} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/resources/main.rc")
            endif()
            target_include_directories(VibeOrgan-${_format} PRIVATE "${_template}/fonts" "${CMAKE_CURRENT_SOURCE_DIR}/resources")
            if(MSVC)
                # All formats share the product name. Keep linker intermediates
                # separate so parallel links cannot overwrite each other's files.
                set(_link_dir "${CMAKE_CURRENT_BINARY_DIR}/link/${_format}")
                set_target_properties(VibeOrgan-${_format} PROPERTIES
                    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
                    ARCHIVE_OUTPUT_DIRECTORY "${_link_dir}"
                    PDB_OUTPUT_DIRECTORY "${_link_dir}")
                target_compile_options(VibeOrgan-${_format} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
            endif()
        endif()
    endforeach()
endif()


# Tests must retain assertions even in Release configurations.
if(BUILD_TESTING)
    foreach(test organ_core_test organ_console_test organ_document_test console_layout_test realtime_exchange_test render_tile_test pitch_resampler_test fast_tanh_test)
        if(MSVC)
            target_compile_options(${test} PRIVATE /UNDEBUG)
        else()
            target_compile_options(${test} PRIVATE -UNDEBUG)
        endif()
    endforeach()
endif()

# Python and other native clients use the same DSP static core as iPlug2.
add_library(vibeorgan_native SHARED src/NativeApi.cpp)
target_link_libraries(vibeorgan_native PRIVATE organ_core)
target_include_directories(vibeorgan_native PUBLIC src)
if(BUILD_TESTING)
    add_executable(organ_upgrade_test tests/upgrade_test.cpp)
    target_link_libraries(organ_upgrade_test PRIVATE organ_core)
    if(MSVC)
        target_compile_options(organ_upgrade_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(organ_upgrade_test PRIVATE -UNDEBUG)
    endif()
    if(ORGAN_TEST_BANK)
        add_test(NAME organ_upgrade_regression COMMAND organ_upgrade_test "${ORGAN_TEST_BANK}")
        set_tests_properties(organ_upgrade_regression PROPERTIES TIMEOUT 90)
    endif()
endif()
add_executable(organ_pipe_profile tests/profile_pipe.cpp)
target_link_libraries(organ_pipe_profile PRIVATE organ_core nlohmann_json::nlohmann_json)

if(ORGAN_BUILD_VPO)
    add_subdirectory(../VibeOrganVPO VibeOrganVPO)
endif()
