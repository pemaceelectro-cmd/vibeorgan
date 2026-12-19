set(vpo_organs "${VIBEORGAN_EXAMPLES}/organs")
set(vpo_midi_fixture "${vpo_organs}/02 French Symphonic - 1880 - Three manuals.organ.json")
set(vpo_keys_fixture "${vpo_midi_fixture}")
if(ORGAN_TEST_BANK)
    set(vpo_keys_fixture "${ORGAN_TEST_BANK}")
endif()

# vpo_test(<name> <source> <library> <arguments>...): program vibeorgan_vpo_<name>_test and
# its CTest entry vibeorgan_vpo_<name>.
function(vpo_test name source library)
    add_executable(vibeorgan_vpo_${name}_test ${source})
    target_link_libraries(vibeorgan_vpo_${name}_test PRIVATE ${library} Threads::Threads)
    add_test(NAME vibeorgan_vpo_${name} COMMAND vibeorgan_vpo_${name}_test ${ARGN})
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

add_test(NAME vibeorgan_vpo_list_midi COMMAND VibeOrganVPO --list-midi)

# --- Model and console tab ---------------------------------------------------

vpo_test(midi MidiTest.cpp vibeorgan_vpo_model "${vpo_keys_fixture}" "${vpo_midi_fixture}")
vpo_test(audio AudioTest.cpp vibeorgan_vpo_model "${vpo_midi_fixture}")
vpo_test(recording RecordingTest.cpp vibeorgan_vpo_model "${vpo_midi_fixture}")
vpo_test(registration RegistrationTest.cpp vibeorgan_vpo_model "${vpo_midi_fixture}")
vpo_test(session SessionTest.cpp vibeorgan_vpo_model "${CMAKE_CURRENT_SOURCE_DIR}/../Examples")
vpo_test(ui UiTest.cpp vibeorgan_vpo_ui "${vpo_organs}")

# --- Qt application, without a display ------------------------------------------

if(VIBEORGAN_BUILD_GUI)
    add_executable(vibeorgan_vpo_qt_test QtGuiTest.cpp)
    target_link_libraries(vibeorgan_vpo_qt_test PRIVATE vibeorgan_vpo_qt Qt6::Test)
    add_test(NAME vibeorgan_vpo_qt COMMAND vibeorgan_vpo_qt_test "${vpo_midi_fixture}")
    set_tests_properties(vibeorgan_vpo_qt PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;VPO_SESSION_FILE=${CMAKE_CURRENT_BINARY_DIR}/qt-test.vpo.json"
        TIMEOUT 300)
endif()

# --- Offline render benchmark; the CTest entry is a short smoke run ----------

add_executable(vibeorgan_vpo_benchmark PerformanceBenchmark.cpp)
target_link_libraries(vibeorgan_vpo_benchmark PRIVATE vibeorgan_vpo_model)
add_test(NAME vibeorgan_vpo_benchmark_smoke
    COMMAND vibeorgan_vpo_benchmark --quick "${vpo_midi_fixture}")
