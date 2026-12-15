# VibeOrgan VPO for Linux: command line, Qt 6 desktop application and regression tests.
# The console model, MIDI, audio host and control thread come from ../core.

add_executable(VibeOrganVPO Application/Main.cpp)
target_link_libraries(VibeOrganVPO PRIVATE vibeorgan_vpo_model)

if(VIBEORGAN_BUILD_GUI)
    # The window without main(), shared by the application and its Qt test.
    add_library(vibeorgan_vpo_qt STATIC
        Gui/Canvas.cpp Gui/Canvas.h
        Gui/ConsoleWidgets.cpp Gui/ConsoleWidgets.h
        Gui/ConsoleTab.cpp Gui/ConsoleTab.h
        Gui/JsonFormWidget.cpp Gui/JsonFormWidget.h
        Gui/SettingsPages.cpp Gui/SettingsPages.h
        Gui/MainWindow.cpp Gui/MainWindow.h)
    target_include_directories(vibeorgan_vpo_qt PUBLIC Gui)
    # The shared console code names members "slots" and "signals": Qt uses Q_SIGNALS here.
    target_compile_definitions(vibeorgan_vpo_qt PUBLIC QT_NO_KEYWORDS)
    target_compile_definitions(vibeorgan_vpo_qt PRIVATE
        VIBEORGAN_EXAMPLE_ORGANS="${VIBEORGAN_EXAMPLES}/organs")
    target_link_libraries(vibeorgan_vpo_qt PUBLIC vibeorgan_vpo_ui Qt6::Widgets)
    add_executable(VibeOrganVPOApp Gui/Main.cpp)
    target_link_libraries(VibeOrganVPOApp PRIVATE vibeorgan_vpo_qt)
    install(TARGETS VibeOrganVPOApp RUNTIME DESTINATION bin COMPONENT vpo
            PERMISSIONS ${VIBEORGAN_PROGRAM_PERMISSIONS})
endif()
install(TARGETS VibeOrganVPO RUNTIME DESTINATION bin COMPONENT vpo
        PERMISSIONS ${VIBEORGAN_PROGRAM_PERMISSIONS})
# The example organs, where Load organ... starts once installed.
install(DIRECTORY "${VIBEORGAN_EXAMPLES}/organs/" DESTINATION share/vibeorgan-vpo/organs
        COMPONENT vpo FILE_PERMISSIONS ${VIBEORGAN_DATA_PERMISSIONS})

if(BUILD_TESTING)
    add_subdirectory(Tests)
endif()
