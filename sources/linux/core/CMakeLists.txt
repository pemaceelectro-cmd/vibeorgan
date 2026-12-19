# Libraries shared by the Linux VibeOrgan VPO and VibeOrgan Studio:
#   organ_core           the native engine (copy of sources/windows/VibeOrganPlugins/src)
#   vibeorgan_native     the C ABI used by the Python applications
#   vibeorgan_vpo_model  VPO console, MIDI (ALSA sequencer), configuration, audio host
#   vibeorgan_vpo_ui     VPO console tab model, geometry and control thread (no toolkit)
#   studio_core          Studio documents, MIDI files, analysis and editor operations
#   studio_playback      Studio PortAudio playback and live ALSA MIDI input

set(VIBEORGAN_EXAMPLES "${CMAKE_CURRENT_SOURCE_DIR}/../../../examples" CACHE PATH
    "Repository examples folder (organs, voices, stops)")
set(ORGAN_TEST_BANK
    "${VIBEORGAN_EXAMPLES}/organs/02 French Symphonic - 1880 - Three manuals.organ.json"
    CACHE FILEPATH "Optional .organ.json fixture for CTest")

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
pkg_check_modules(PORTAUDIO REQUIRED IMPORTED_TARGET portaudio-2.0)
pkg_check_modules(DBUS REQUIRED IMPORTED_TARGET dbus-1)

# nlohmann/json: the repository's single header, then the system package, then a download.
set(VIBEORGAN_JSON_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../dependencies/json/include"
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

# --- Engine --------------------------------------------------------------------

set(engine engine/src)
add_library(organ_core STATIC
    ${engine}/OrganEngine.cpp
    ${engine}/OrganEngineControls.cpp
    ${engine}/OrganEngineRender.cpp
    ${engine}/OrganDocument.cpp
    ${engine}/OrganDocumentValidation.cpp
    ${engine}/PipeCompiler.cpp
    ${engine}/RoomCompiler.cpp
    ${engine}/CoefficientDesign.cpp
    ${engine}/sdn/SdnTopology.cpp
    ${engine}/sdn/SdnGeometry.cpp
    ${engine}/sdn/SdnCoupling.cpp
    ${engine}/sdn/SdnAtmosphere.cpp
    ${engine}/sdn/SdnFilters.cpp
    ${engine}/sdn/SdnDecayAnalysis.cpp
    ${engine}/sdn/SdnNetwork.cpp
    ${engine}/sdn/SdnPresets.cpp
    ${engine}/sdn/SdnRoomMetrics.cpp)
target_include_directories(organ_core PUBLIC ${engine})
option(ORGAN_SDN_PROFILE "Sample acoustic stage timings for the offline audit" OFF)
if(ORGAN_SDN_PROFILE)
    target_compile_definitions(organ_core PUBLIC ORGAN_SDN_PROFILE)
endif()
target_link_libraries(organ_core PRIVATE nlohmann_json::nlohmann_json PUBLIC Threads::Threads)
set_target_properties(organ_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(organ_core PRIVATE -Wall -Wextra -Wpedantic)

# Python and other native clients load the same engine (python/native_abi.py).
add_library(vibeorgan_native SHARED ${engine}/NativeApi.cpp)
target_link_libraries(vibeorgan_native PRIVATE organ_core)
target_include_directories(vibeorgan_native PUBLIC ${engine})

# Keyboard and console layout headers shared with the plugin interface.
add_library(organ_console_layout INTERFACE)
target_include_directories(organ_console_layout INTERFACE engine/ui)

# --- VPO model -----------------------------------------------------------------

add_library(vibeorgan_vpo_model STATIC
    vpo/Application/ProcessMemory.cpp
    vpo/Application/SleepInhibitor.cpp
    vpo/Application/VpoSession.cpp
    vpo/Audio/VpoAudioHost.cpp
    vpo/Audio/WavRecorder.cpp
    vpo/Configuration/MidiJson.cpp
    vpo/Configuration/RegistrationJson.cpp
    vpo/Configuration/SessionBindings.cpp
    vpo/Configuration/SessionSerializer.cpp
    vpo/Console/OrganConsole.cpp
    vpo/Engine/VpoEngineBridge.cpp
    vpo/MIDI/MidiDeviceManager.cpp
    vpo/MIDI/MidiFeedback.cpp
    vpo/MIDI/MidiLearn.cpp
    vpo/MIDI/MidiRouter.cpp
    vpo/MIDI/SystemMidiBackend.cpp
    vpo/Registration/Registration.cpp)
target_include_directories(vibeorgan_vpo_model PUBLIC vpo)
target_compile_definitions(vibeorgan_vpo_model PRIVATE VPO_PORTAUDIO=1)
target_include_directories(vibeorgan_vpo_model PRIVATE studio)
target_link_libraries(vibeorgan_vpo_model
    PUBLIC organ_core
    PRIVATE nlohmann_json::nlohmann_json PkgConfig::ALSA PkgConfig::PORTAUDIO PkgConfig::DBUS)

add_library(vibeorgan_vpo_ui STATIC
    vpo/UI/ConsoleController.cpp
    vpo/UI/ConsoleGeometry.cpp
    vpo/UI/ConsoleModel.cpp
    vpo/UI/JsonForm.cpp)
target_link_libraries(vibeorgan_vpo_ui
    PUBLIC vibeorgan_vpo_model organ_console_layout
    PRIVATE nlohmann_json::nlohmann_json)

# --- Studio core ---------------------------------------------------------------

add_library(studio_core STATIC
    studio/Documents.cpp
    studio/Midi.cpp
    studio/MidiStream.cpp
    studio/VoiceAnalysis.cpp
    studio/EditorOperations.cpp
    studio/EditorLabels.cpp
    studio/AudioPreferences.cpp
    studio/Scope.cpp)
target_link_libraries(studio_core PUBLIC organ_core nlohmann_json::nlohmann_json)
target_include_directories(studio_core PUBLIC studio)

add_library(studio_playback STATIC studio/Playback.cpp studio/MidiInput.cpp)
target_compile_definitions(studio_playback PUBLIC STUDIO_AUDIO=1)
target_link_libraries(studio_playback PUBLIC studio_core PkgConfig::PORTAUDIO PkgConfig::ALSA)

# --- Engine tools and regression tests -----------------------------------------

# organ_tool(<name> <source> [LINK <libs>...] [TEST]). TEST keeps assertions in Release.
function(organ_tool name source)
    cmake_parse_arguments(ARG "TEST" "" "LINK" ${ARGN})
    add_executable(${name} engine/tests/${source})
    target_link_libraries(${name} PRIVATE ${ARG_LINK})
    target_include_directories(${name} PRIVATE ${engine})
    if(ARG_TEST)
        target_compile_options(${name} PRIVATE -UNDEBUG)
    endif()
endfunction()

organ_tool(organ_core_test core_test.cpp LINK organ_core TEST)
organ_tool(organ_console_test console_test.cpp LINK organ_core TEST)
organ_tool(organ_document_test document_test.cpp LINK organ_core TEST)
organ_tool(organ_upgrade_test upgrade_test.cpp LINK organ_core nlohmann_json::nlohmann_json TEST)
organ_tool(organ_render_benchmark benchmark_render.cpp LINK organ_core)
organ_tool(organ_stereo_benchmark benchmark_pipe_stereo.cpp LINK organ_core)
organ_tool(organ_compile_test compile_document.cpp LINK organ_core)
organ_tool(organ_pipe_profile profile_pipe.cpp LINK organ_core nlohmann_json::nlohmann_json)
organ_tool(organ_jet_benchmark benchmark_jet_drive.cpp LINK organ_core nlohmann_json::nlohmann_json)
# A/B measurement of the jet-drive mouth couplings (docs/jet_drive/06_IMPEDANCE_COUPLING.md).
organ_tool(jet_coupling_ab jet_coupling_ab.cpp LINK organ_core)
organ_tool(organ_late_reverb_benchmark benchmark_late_reverb.cpp LINK organ_core)
organ_tool(sdn_audit sdn_audit.cpp LINK organ_core nlohmann_json::nlohmann_json)
add_executable(sdn_calibrate engine/tools/sdn_calibration/sdn_calibrate.cpp)
target_link_libraries(sdn_calibrate PRIVATE organ_core nlohmann_json::nlohmann_json)

if(BUILD_TESTING)
    organ_tool(console_layout_test console_layout_test.cpp LINK organ_console_layout TEST)
    organ_tool(realtime_exchange_test realtime_exchange_test.cpp LINK Threads::Threads TEST)
    organ_tool(render_tile_test render_tile_test.cpp LINK organ_core TEST)
    organ_tool(pitch_resampler_test pitch_resampler_test.cpp TEST)
    organ_tool(fast_tanh_test fast_tanh_test.cpp TEST)
    organ_tool(sdn_test sdn_test.cpp LINK organ_core TEST)
    organ_tool(acoustic_integration_test acoustic_integration_test.cpp
               LINK organ_core nlohmann_json::nlohmann_json TEST)
    organ_tool(character_test character_test.cpp LINK organ_core nlohmann_json::nlohmann_json TEST)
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
        "${VIBEORGAN_EXAMPLES}/organs/*.organ.json"
        "${VIBEORGAN_EXAMPLES}/organs/compositions/*.organ.json")
    if(ORGAN_EXAMPLE_DOCUMENTS)
        add_test(NAME organ_documents_48k COMMAND organ_document_test 48000 ${ORGAN_EXAMPLE_DOCUMENTS})
    endif()
endif()
