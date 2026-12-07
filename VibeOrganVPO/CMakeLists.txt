add_library(vibeorgan_vpo_model STATIC
    Application/ProcessMemory.cpp
    Application/TimerResolution.cpp
    Application/VpoSession.cpp
    Audio/VpoAudioHost.cpp
    Configuration/MidiJson.cpp
    Configuration/RegistrationJson.cpp
    Configuration/SessionBindings.cpp
    Configuration/SessionSerializer.cpp
    Console/OrganConsole.cpp
    Engine/VpoEngineBridge.cpp
    MIDI/MidiDeviceManager.cpp
    MIDI/MidiFeedback.cpp
    MIDI/MidiLearn.cpp
    MIDI/MidiRouter.cpp
    MIDI/SystemMidiBackend.cpp
    Registration/Registration.cpp)
target_include_directories(vibeorgan_vpo_model PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(vibeorgan_vpo_model PUBLIC organ_core PRIVATE nlohmann_json::nlohmann_json)

if(WIN32)
    target_link_libraries(vibeorgan_vpo_model PRIVATE winmm psapi)
endif()

add_executable(VibeOrganVPO Application/Main.cpp)
target_link_libraries(VibeOrganVPO PRIVATE vibeorgan_vpo_model)

find_library(VPO_PORTAUDIO_LIBRARY NAMES portaudio portaudio_x64)
if(NOT VPO_PORTAUDIO_LIBRARY AND UNIX AND NOT APPLE)
    find_file(VPO_PORTAUDIO_SONAME NAMES libportaudio.so.2
        PATHS /usr/lib/${CMAKE_LIBRARY_ARCHITECTURE} /lib/${CMAKE_LIBRARY_ARCHITECTURE})
    if(VPO_PORTAUDIO_SONAME)
        set(VPO_PORTAUDIO_LIBRARY "${VPO_PORTAUDIO_SONAME}")
    endif()
endif()
set(VPO_PORTAUDIO_RUNTIME "" CACHE FILEPATH "Optional PortAudio DLL to place beside VibeOrganVPO")
if(VPO_PORTAUDIO_LIBRARY)
    target_compile_definitions(vibeorgan_vpo_model PRIVATE VPO_PORTAUDIO=1)
    target_include_directories(vibeorgan_vpo_model PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../cpp_studio/src")
    target_link_libraries(vibeorgan_vpo_model PRIVATE "${VPO_PORTAUDIO_LIBRARY}")
    if(WIN32 AND VPO_PORTAUDIO_RUNTIME)
        add_custom_command(TARGET VibeOrganVPO POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${VPO_PORTAUDIO_RUNTIME}" "$<TARGET_FILE_DIR:VibeOrganVPO>"
            VERBATIM)
    endif()
endif()
if(MINGW)
    target_link_options(VibeOrganVPO PRIVATE -municode)
endif()

# Console tab model, layout and control thread: independent of the graphics SDK.
add_library(vibeorgan_vpo_ui STATIC
    UI/ConsoleController.cpp
    UI/ConsoleGeometry.cpp
    UI/ConsoleModel.cpp
    UI/JsonForm.cpp)
target_include_directories(vibeorgan_vpo_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../cpp/ui")
target_link_libraries(vibeorgan_vpo_ui PUBLIC vibeorgan_vpo_model PRIVATE nlohmann_json::nlohmann_json)

option(VPO_BUILD_GUI "Build the VibeOrgan VPO graphical application" ON)
if(VPO_BUILD_GUI AND WIN32)
    set(VPO_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../cpp_studio/resources/VibeOrgan.ico")
    set(VPO_RESOURCES "${CMAKE_CURRENT_BINARY_DIR}/VibeOrganVPOApp.rc")
    file(GENERATE OUTPUT "${VPO_RESOURCES}" CONTENT "1 ICON \"${VPO_ICON}\"
")
    add_executable(VibeOrganVPOApp WIN32
        UI/Canvas.cpp
        UI/SettingsView.cpp
        UI/ConsoleTab.cpp
        UI/ConsoleWidgets.cpp
        UI/VpoGuiMain.cpp
        "${VPO_RESOURCES}")
    set_source_files_properties("${VPO_RESOURCES}" PROPERTIES OBJECT_DEPENDS "${VPO_ICON}")
    target_link_libraries(VibeOrganVPOApp PRIVATE vibeorgan_vpo_ui gdiplus comdlg32 shell32 advapi32)
    target_compile_definitions(VibeOrganVPOApp PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
    if(MINGW)
        target_link_options(VibeOrganVPOApp PRIVATE -municode)
    endif()
    if(MSVC)
        target_compile_options(VibeOrganVPOApp PRIVATE /utf-8)
    endif()
    if(WIN32 AND VPO_PORTAUDIO_RUNTIME)
        add_custom_command(TARGET VibeOrganVPOApp POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${VPO_PORTAUDIO_RUNTIME}" "$<TARGET_FILE_DIR:VibeOrganVPOApp>"
            VERBATIM)
    endif()
endif()

# Stage only VPO and its notices, even when the plugin targets are enabled.
install(TARGETS VibeOrganVPO RUNTIME DESTINATION . COMPONENT VibeOrganVPO)
if(TARGET VibeOrganVPOApp)
    install(TARGETS VibeOrganVPOApp RUNTIME DESTINATION . COMPONENT VibeOrganVPO)
endif()
install(FILES README.md TEST_REPORT.md DESTINATION . COMPONENT VibeOrganVPO)
install(FILES Configuration/FORMATS.md DESTINATION Configuration COMPONENT VibeOrganVPO)
install(FILES ../cpp/installer/licenses/nlohmann-json.txt
    DESTINATION licenses COMPONENT VibeOrganVPO)
if(VPO_PORTAUDIO_LIBRARY)
    install(FILES ../cpp/installer/studio/licenses/PortAudio.txt
        DESTINATION licenses COMPONENT VibeOrganVPO)
    if(WIN32 AND VPO_PORTAUDIO_RUNTIME)
        install(FILES "${VPO_PORTAUDIO_RUNTIME}" DESTINATION . COMPONENT VibeOrganVPO)
    endif()
endif()

if(BUILD_TESTING)
    add_subdirectory(Tests)
endif()
