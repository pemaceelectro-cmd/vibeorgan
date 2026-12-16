cmake_minimum_required(VERSION 3.22)
project(VibeOrganStudioNative LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Match the engine's static MSVC CRT (set again here: VibeOrganPlugins/ sets it only in its own scope).
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(ORGAN_BUILD_APPS OFF CACHE BOOL "Build plugins" FORCE)
include(CTest)
# Shared engine and nlohmann/json; also defines VIBEORGAN_LOCAL_DEPS.
add_subdirectory(../VibeOrganPlugins core)
set(STUDIO_EXAMPLES "${CMAKE_CURRENT_SOURCE_DIR}/../../../examples")

# --- Documents, MIDI, analysis and editor operations; command line ----------

add_library(studio_core STATIC
    src/Documents.cpp
    src/Midi.cpp
    src/MidiStream.cpp
    src/VoiceAnalysis.cpp
    src/EditorOperations.cpp
    src/EditorLabels.cpp
    src/AudioPreferences.cpp
    src/Scope.cpp)
target_link_libraries(studio_core PUBLIC organ_core nlohmann_json::nlohmann_json)
target_include_directories(studio_core PUBLIC src)

add_executable(studio_cli src/Cli.cpp)
target_link_libraries(studio_cli PRIVATE studio_core)

# --- Tcl/Tk desktop application ----------------------------------------------

option(STUDIO_GUI "Build native Tk desktop application" ON)
if(STUDIO_GUI)
    find_library(STUDIO_TCL NAMES tcl8.6 tcl86t tcl86 REQUIRED)
    find_library(STUDIO_TK NAMES tk8.6 tk86t tk86 REQUIRED)
    find_path(STUDIO_TCL_HEADERS tcl.h PATH_SUFFIXES tcl8.6 tcl)
    find_library(STUDIO_PORTAUDIO NAMES portaudio portaudio_x64 HINTS "${VIBEORGAN_LOCAL_DEPS}")
    if(NOT STUDIO_PORTAUDIO)
        find_file(STUDIO_PORTAUDIO_RUNTIME NAMES libportaudio.so.2
            PATHS /usr/lib /usr/lib/x86_64-linux-gnu /usr/lib/aarch64-linux-gnu /lib /lib/x86_64-linux-gnu)
        if(STUDIO_PORTAUDIO_RUNTIME)
            set(STUDIO_PORTAUDIO "${STUDIO_PORTAUDIO_RUNTIME}")
        endif()
    endif()

    add_executable(vibeorgan_studio src/Main.cpp src/Playback.cpp src/MidiInput.cpp)
    target_link_libraries(vibeorgan_studio PRIVATE studio_core ${STUDIO_TK} ${STUDIO_TCL})
    if(STUDIO_TCL_HEADERS)
        target_include_directories(vibeorgan_studio PRIVATE ${STUDIO_TCL_HEADERS})
        target_compile_definitions(vibeorgan_studio PRIVATE STUDIO_TCL_HEADERS=1)
    endif()
    if(STUDIO_PORTAUDIO)
        target_compile_definitions(vibeorgan_studio PRIVATE STUDIO_AUDIO=1)
        target_link_libraries(vibeorgan_studio PRIVATE ${STUDIO_PORTAUDIO})
    endif()

    set(_app_dir "$<TARGET_FILE_DIR:vibeorgan_studio>")
    if(WIN32)
        enable_language(RC)
        set(STUDIO_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/VibeOrgan.ico")
        target_sources(vibeorgan_studio PRIVATE resources/VibeOrgan.rc)
        set_source_files_properties(resources/VibeOrgan.rc PROPERTIES OBJECT_DEPENDS "${STUDIO_ICON}")
        target_include_directories(vibeorgan_studio PRIVATE resources)
        target_compile_definitions(vibeorgan_studio PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
        target_link_libraries(vibeorgan_studio PRIVATE winmm)
        # The icon and the runtime files from dependencies/local (see its README) go beside
        # the executable, so the build tree runs as is and the installer reads it directly.
        set(_runtime_files "${STUDIO_ICON}")
        foreach(_runtime libportaudio64bit.dll tcl86t.dll tk86t.dll zlib1.dll vcruntime140.dll)
            if(EXISTS "${VIBEORGAN_LOCAL_DEPS}/${_runtime}")
                list(APPEND _runtime_files "${VIBEORGAN_LOCAL_DEPS}/${_runtime}")
            endif()
        endforeach()
        add_custom_command(TARGET vibeorgan_studio POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_runtime_files} "${_app_dir}")
        if(EXISTS "${VIBEORGAN_LOCAL_DEPS}/lib")
            add_custom_command(TARGET vibeorgan_studio POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory "${VIBEORGAN_LOCAL_DEPS}/lib" "${_app_dir}/lib")
        endif()
    endif()

    # Tcl scripts and factory voices are refreshed on every build, after the executable.
    add_custom_target(studio_ui ALL
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/ui/studio.tcl" "${CMAKE_CURRENT_SOURCE_DIR}/ui/editors.tcl" "${_app_dir}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${STUDIO_EXAMPLES}/voices" "${_app_dir}/factory-voices"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ui/studio.tcl" "${CMAKE_CURRENT_SOURCE_DIR}/ui/editors.tcl")
    add_dependencies(studio_ui vibeorgan_studio)
endif()

# --- Regression tests --------------------------------------------------------

if(BUILD_TESTING)
    # studio_test(<test> <program> <source>): one program run on the examples folder.
    function(studio_test test program source)
        add_executable(${program} tests/${source})
        target_link_libraries(${program} PRIVATE studio_core)
        add_test(NAME ${test} COMMAND ${program} "${STUDIO_EXAMPLES}")
    endfunction()
    studio_test(studio_workflows studio_test StudioTest.cpp)
    studio_test(studio_calibration studio_calibration_test CalibrationTest.cpp)
    studio_test(studio_editor_operations studio_editor_operations_test EditorOperationsTest.cpp)
    studio_test(studio_scope_preferences studio_scope_preferences_test ScopePreferencesTest.cpp)
    studio_test(studio_editor_labels studio_editor_labels_test EditorLabelsTest.cpp)

    if(STUDIO_GUI AND STUDIO_PORTAUDIO)
        # Opt-in hardware/virtual-device smoke test. Never open a user's audio
        # device as a side effect of the ordinary regression suite.
        add_executable(studio_audio_test tests/AudioDeviceTest.cpp src/Playback.cpp)
        target_compile_definitions(studio_audio_test PRIVATE STUDIO_AUDIO=1)
        target_link_libraries(studio_audio_test PRIVATE studio_core ${STUDIO_PORTAUDIO})
    endif()
endif()
