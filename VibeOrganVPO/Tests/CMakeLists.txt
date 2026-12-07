set(vpo_organs "${CMAKE_CURRENT_SOURCE_DIR}/../../examples/organs")
set(vpo_midi_fixture "${vpo_organs}/02 French Romantic - Le Havre - Sacre Coeur.organ.json")
set(vpo_keys_fixture "${vpo_midi_fixture}")
if(ORGAN_TEST_BANK)
    set(vpo_keys_fixture "${ORGAN_TEST_BANK}")
endif()

# vpo_test(<name> <source> <library> <arguments>...): test program vibeorgan_vpo_<name>_test
# and its CTest entry vibeorgan_vpo_<name>.
set(vpo_device_tests)
function(vpo_test name source library)
    add_executable(vibeorgan_vpo_${name}_test ${source})
    target_link_libraries(vibeorgan_vpo_${name}_test PRIVATE ${library} Threads::Threads)
    add_test(NAME vibeorgan_vpo_${name} COMMAND vibeorgan_vpo_${name}_test ${ARGN})
    set(vpo_device_tests ${vpo_device_tests} vibeorgan_vpo_${name} PARENT_SCOPE)
endfunction()

# --- Command line ------------------------------------------------------------

add_test(NAME vibeorgan_vpo_help COMMAND VibeOrganVPO --help)
set_tests_properties(vibeorgan_vpo_help PROPERTIES PASS_REGULAR_EXPRESSION "Virtual Pipe Organ")

add_test(NAME vibeorgan_vpo_invalid_instrument COMMAND VibeOrganVPO
    "${CMAKE_CURRENT_BINARY_DIR}/not-present.organ.json")
set_tests_properties(vibeorgan_vpo_invalid_instrument PROPERTIES WILL_FAIL TRUE)

if(ORGAN_TEST_BANK)
    add_test(NAME vibeorgan_vpo_load COMMAND VibeOrganVPO "${ORGAN_TEST_BANK}")
endif()

set(vpo_missing_session "${CMAKE_CURRENT_BINARY_DIR}/missing-organ.vpo.json")
file(GENERATE OUTPUT "${vpo_missing_session}"
    CONTENT "{\"format\":\"vpo-session\",\"version\":1,\"organ\":\"missing.organ.json\"}\n")
add_test(NAME vibeorgan_vpo_missing_organ COMMAND VibeOrganVPO --resume "${vpo_missing_session}")
set_tests_properties(vibeorgan_vpo_missing_organ PROPERTIES
    PASS_REGULAR_EXPRESSION "Saved organ unavailable")

# --- Model and console tab ---------------------------------------------------

vpo_test(console ConsoleTest.cpp vibeorgan_vpo_model)
set_tests_properties(vibeorgan_vpo_console PROPERTIES WORKING_DIRECTORY "${vpo_organs}")
vpo_test(midi MidiTest.cpp vibeorgan_vpo_model "${vpo_keys_fixture}" "${vpo_midi_fixture}")
vpo_test(audio AudioTest.cpp vibeorgan_vpo_model "${vpo_midi_fixture}")
vpo_test(registration RegistrationTest.cpp vibeorgan_vpo_model "${vpo_midi_fixture}")
vpo_test(session SessionTest.cpp vibeorgan_vpo_model "${CMAKE_CURRENT_SOURCE_DIR}/../Examples")
vpo_test(ui UiTest.cpp vibeorgan_vpo_ui "${vpo_organs}")

# These programs load the PortAudio DLL that sits beside VibeOrganVPO.
if(VPO_SHIP_PORTAUDIO_RUNTIME)
    set_tests_properties(${vpo_device_tests} PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:VibeOrganVPO>")
endif()

# --- Offline render benchmark; the CTest entry is a short smoke run ----------

add_executable(vibeorgan_vpo_benchmark PerformanceBenchmark.cpp)
target_link_libraries(vibeorgan_vpo_benchmark PRIVATE vibeorgan_vpo_model)
if(WIN32)
    target_link_libraries(vibeorgan_vpo_benchmark PRIVATE psapi)
endif()
add_test(NAME vibeorgan_vpo_benchmark_smoke
    COMMAND vibeorgan_vpo_benchmark --quick "${vpo_midi_fixture}")
