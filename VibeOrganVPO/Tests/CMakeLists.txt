add_test(NAME vibeorgan_vpo_help COMMAND VibeOrganVPO --help)
set_tests_properties(vibeorgan_vpo_help PROPERTIES PASS_REGULAR_EXPRESSION "Virtual Pipe Organ")

add_test(NAME vibeorgan_vpo_invalid_instrument COMMAND VibeOrganVPO
    "${CMAKE_CURRENT_BINARY_DIR}/not-present.organ.json")
set_tests_properties(vibeorgan_vpo_invalid_instrument PROPERTIES WILL_FAIL TRUE)

if(ORGAN_TEST_BANK)
    add_test(NAME vibeorgan_vpo_load COMMAND VibeOrganVPO "${ORGAN_TEST_BANK}")
endif()

add_executable(vibeorgan_vpo_console_test ConsoleTest.cpp)
target_link_libraries(vibeorgan_vpo_console_test PRIVATE vibeorgan_vpo_model)
add_test(NAME vibeorgan_vpo_console COMMAND vibeorgan_vpo_console_test
    WORKING_DIRECTORY
    "${CMAKE_CURRENT_SOURCE_DIR}/../../examples/organs")

add_executable(vibeorgan_vpo_midi_test MidiTest.cpp)
find_package(Threads REQUIRED)
target_link_libraries(vibeorgan_vpo_midi_test PRIVATE vibeorgan_vpo_model Threads::Threads)
set(vpo_midi_fixture
    "${CMAKE_CURRENT_SOURCE_DIR}/../../examples/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json")
set(vpo_keys_fixture "${vpo_midi_fixture}")
if(ORGAN_TEST_BANK)
    set(vpo_keys_fixture "${ORGAN_TEST_BANK}")
endif()
add_test(NAME vibeorgan_vpo_midi COMMAND vibeorgan_vpo_midi_test
    "${vpo_keys_fixture}" "${vpo_midi_fixture}")

add_executable(vibeorgan_vpo_audio_test AudioTest.cpp)
target_link_libraries(vibeorgan_vpo_audio_test PRIVATE vibeorgan_vpo_model Threads::Threads)
add_test(NAME vibeorgan_vpo_audio COMMAND vibeorgan_vpo_audio_test "${vpo_midi_fixture}")

add_executable(vibeorgan_vpo_registration_test RegistrationTest.cpp)
target_link_libraries(vibeorgan_vpo_registration_test PRIVATE vibeorgan_vpo_model)
add_test(NAME vibeorgan_vpo_registration
    COMMAND vibeorgan_vpo_registration_test "${vpo_midi_fixture}")

add_executable(vibeorgan_vpo_session_test SessionTest.cpp)
target_link_libraries(vibeorgan_vpo_session_test PRIVATE vibeorgan_vpo_model)
add_test(NAME vibeorgan_vpo_session COMMAND vibeorgan_vpo_session_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../Examples")
set(vpo_missing_session "${CMAKE_CURRENT_BINARY_DIR}/missing-organ.vpo.json")
file(GENERATE OUTPUT "${vpo_missing_session}"
    CONTENT "{\"format\":\"vpo-session\",\"version\":1,\"organ\":\"missing.organ.json\"}\n")
add_test(NAME vibeorgan_vpo_missing_organ COMMAND VibeOrganVPO --resume "${vpo_missing_session}")
set_tests_properties(vibeorgan_vpo_missing_organ PROPERTIES
    PASS_REGULAR_EXPRESSION "Saved organ unavailable")

add_executable(vibeorgan_vpo_ui_test UiTest.cpp)
target_link_libraries(vibeorgan_vpo_ui_test PRIVATE vibeorgan_vpo_ui Threads::Threads)
add_test(NAME vibeorgan_vpo_ui COMMAND vibeorgan_vpo_ui_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../../examples/organs")

if(WIN32 AND VPO_PORTAUDIO_LIBRARY AND VPO_PORTAUDIO_RUNTIME)
    set_tests_properties(vibeorgan_vpo_console vibeorgan_vpo_midi vibeorgan_vpo_audio
        vibeorgan_vpo_registration vibeorgan_vpo_session vibeorgan_vpo_ui PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:VibeOrganVPO>")
endif()

# Offline render benchmark; the CTest entry is a short smoke run of the same code.
add_executable(vibeorgan_vpo_benchmark PerformanceBenchmark.cpp)
target_link_libraries(vibeorgan_vpo_benchmark PRIVATE vibeorgan_vpo_model)
if(WIN32)
    target_link_libraries(vibeorgan_vpo_benchmark PRIVATE psapi)
endif()
add_test(NAME vibeorgan_vpo_benchmark_smoke
    COMMAND vibeorgan_vpo_benchmark --quick "${vpo_midi_fixture}")
