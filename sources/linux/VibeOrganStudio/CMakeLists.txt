# VibeOrgan Studio for Linux: the command line studio_cli and the Qt 6 application
# vibeorgan_studio. The documents, MIDI, analysis and playback come from core/ (studio_core,
# studio_playback); the Qt interface replaces the Windows Tcl/Tk interface.

# The Studio commands shared with the Windows interface, and their list format.
add_library(studio_session STATIC src/StudioSession.cpp src/CommandList.cpp)
target_link_libraries(studio_session PUBLIC studio_playback)
target_include_directories(studio_session PUBLIC src)

add_executable(studio_cli src/Cli.cpp)
target_link_libraries(studio_cli PRIVATE studio_core)
install(TARGETS studio_cli RUNTIME DESTINATION bin COMPONENT studio
        PERMISSIONS ${VIBEORGAN_PROGRAM_PERMISSIONS})

if(VIBEORGAN_BUILD_GUI)
    add_library(vibeorgan_studio_qt STATIC
        gui/Widgets.cpp
        gui/StudioWindow.cpp
        gui/Workspaces.cpp
        gui/Dialogs.cpp
        gui/Monitor.cpp
        gui/Acoustics.cpp
        gui/PianoRoll.cpp)
    target_include_directories(vibeorgan_studio_qt PUBLIC gui)
    target_compile_definitions(vibeorgan_studio_qt PUBLIC QT_NO_KEYWORDS)
    target_link_libraries(vibeorgan_studio_qt PUBLIC studio_session Qt6::Widgets)

    add_executable(vibeorgan_studio gui/Main.cpp)
    target_compile_definitions(vibeorgan_studio PRIVATE
        VIBEORGAN_EXAMPLES_DIR="${VIBEORGAN_EXAMPLES}")
    target_link_libraries(vibeorgan_studio PRIVATE vibeorgan_studio_qt)

    # The factory voices of the pipe preset list go beside the executable in the build tree
    # and in share/vibeorgan-studio/factory-voices once installed.
    add_custom_command(TARGET vibeorgan_studio POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${VIBEORGAN_EXAMPLES}/voices"
                "$<TARGET_FILE_DIR:vibeorgan_studio>/factory-voices")
    install(TARGETS vibeorgan_studio RUNTIME DESTINATION bin COMPONENT studio
            PERMISSIONS ${VIBEORGAN_PROGRAM_PERMISSIONS})
    install(DIRECTORY "${VIBEORGAN_EXAMPLES}/voices/"
            DESTINATION share/vibeorgan-studio/factory-voices COMPONENT studio
            FILE_PERMISSIONS ${VIBEORGAN_DATA_PERMISSIONS})
endif()

# The examples (organs, compositions, voices, stops, tonal libraries, room presets), where the
# file dialogs start once installed.
install(DIRECTORY "${VIBEORGAN_EXAMPLES}/" DESTINATION share/vibeorgan-studio/examples
        COMPONENT studio FILE_PERMISSIONS ${VIBEORGAN_DATA_PERMISSIONS}
        PATTERN "README.md" EXCLUDE)

if(BUILD_TESTING)
    # studio_test(<test> <program> <source>): one program run on the examples folder.
    function(studio_test test program source)
        add_executable(${program} tests/${source})
        target_link_libraries(${program} PRIVATE studio_core)
        add_test(NAME ${test} COMMAND ${program} "${VIBEORGAN_EXAMPLES}")
    endfunction()
    studio_test(studio_workflows studio_test StudioTest.cpp)
    studio_test(studio_calibration studio_calibration_test CalibrationTest.cpp)
    studio_test(studio_editor_operations studio_editor_operations_test EditorOperationsTest.cpp)
    studio_test(studio_scope_preferences studio_scope_preferences_test ScopePreferencesTest.cpp)
    studio_test(studio_editor_labels studio_editor_labels_test EditorLabelsTest.cpp)

    add_executable(studio_session_test tests/SessionTest.cpp)
    target_link_libraries(studio_session_test PRIVATE studio_session)
    add_test(NAME studio_session COMMAND studio_session_test "${VIBEORGAN_EXAMPLES}")
    set_tests_properties(studio_session PROPERTIES
        ENVIRONMENT "VIBEORGAN_STUDIO_AUDIO_PREFS=${CMAKE_CURRENT_BINARY_DIR}/test-audio.json")

    # Opt-in hardware or virtual device test: never open a user's audio device as a side
    # effect of the ordinary regression suite (run studio_audio_test by hand).
    add_executable(studio_audio_test tests/AudioDeviceTest.cpp)
    target_link_libraries(studio_audio_test PRIVATE studio_playback)

    if(VIBEORGAN_BUILD_GUI)
        add_executable(studio_qt_test tests/QtGuiTest.cpp)
        target_link_libraries(studio_qt_test PRIVATE vibeorgan_studio_qt Qt6::Test)
        add_test(NAME studio_qt_fixtures COMMAND studio_qt_test "${VIBEORGAN_EXAMPLES}")
        add_test(NAME studio_qt_blank COMMAND studio_qt_test --blank "${VIBEORGAN_EXAMPLES}")
        set_tests_properties(studio_qt_fixtures studio_qt_blank PROPERTIES
            TIMEOUT 600
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;VIBEORGAN_STUDIO_AUDIO_PREFS=${CMAKE_CURRENT_BINARY_DIR}/test-audio.json")
    endif()
endif()
