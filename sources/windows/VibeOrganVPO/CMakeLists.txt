# VibeOrgan VPO, added by VibeOrganPlugins/CMakeLists.txt when ORGAN_BUILD_VPO is ON.

# --- Model: console, MIDI, configuration, audio host, engine bridge ----------

add_library(vibeorgan_vpo_model STATIC
    Application/ProcessMemory.cpp
    Application/SleepInhibitor.cpp
    Application/TimerResolution.cpp
    Application/VpoSession.cpp
    Audio/VpoAudioHost.cpp
    Audio/WavRecorder.cpp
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
    target_link_libraries(vibeorgan_vpo_model PRIVATE winmm psapi shell32 ole32)
endif()

# --- PortAudio (optional): import library and, on Windows, the DLL to ship ---

find_library(VPO_PORTAUDIO_LIBRARY NAMES portaudio portaudio_x64 HINTS "${VIBEORGAN_LOCAL_DEPS}")
if(NOT VPO_PORTAUDIO_LIBRARY AND UNIX AND NOT APPLE)
    find_file(VPO_PORTAUDIO_SONAME NAMES libportaudio.so.2
        PATHS /usr/lib/${CMAKE_LIBRARY_ARCHITECTURE} /lib/${CMAKE_LIBRARY_ARCHITECTURE})
    if(VPO_PORTAUDIO_SONAME)
        set(VPO_PORTAUDIO_LIBRARY "${VPO_PORTAUDIO_SONAME}")
    endif()
endif()
set(_runtime_default "")
if(WIN32 AND EXISTS "${VIBEORGAN_LOCAL_DEPS}/libportaudio64bit.dll")
    set(_runtime_default "${VIBEORGAN_LOCAL_DEPS}/libportaudio64bit.dll")
endif()
set(VPO_PORTAUDIO_RUNTIME "${_runtime_default}" CACHE FILEPATH
    "Optional PortAudio DLL to place beside VibeOrganVPO")
set(VPO_SHIP_PORTAUDIO_RUNTIME OFF)
if(VPO_PORTAUDIO_LIBRARY)
    target_compile_definitions(vibeorgan_vpo_model PRIVATE VPO_PORTAUDIO=1)
    target_include_directories(vibeorgan_vpo_model PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../VibeOrganStudio/src")
    target_link_libraries(vibeorgan_vpo_model PRIVATE "${VPO_PORTAUDIO_LIBRARY}")
    if(WIN32 AND VPO_PORTAUDIO_RUNTIME)
        set(VPO_SHIP_PORTAUDIO_RUNTIME ON)
    endif()
endif()

# vpo_executable(<name> [WIN32] <sources>...): an application linked to the model,
# with the PortAudio DLL copied beside it when there is one.
function(vpo_executable name)
    add_executable(${name} ${ARGN})
    if(MINGW)
        target_link_options(${name} PRIVATE -municode)
    endif()
    if(VPO_SHIP_PORTAUDIO_RUNTIME)
        add_custom_command(TARGET ${name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${VPO_PORTAUDIO_RUNTIME}" "$<TARGET_FILE_DIR:${name}>"
            VERBATIM)
    endif()
endfunction()

# --- Command line ------------------------------------------------------------

vpo_executable(VibeOrganVPO Application/Main.cpp)
target_link_libraries(VibeOrganVPO PRIVATE vibeorgan_vpo_model)

# --- Console tab model, layout and control thread (no graphics SDK) ----------

add_library(vibeorgan_vpo_ui STATIC
    UI/ConsoleController.cpp
    UI/ConsoleGeometry.cpp
    UI/ConsoleModel.cpp
    UI/JsonForm.cpp)
target_include_directories(vibeorgan_vpo_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../VibeOrganPlugins/ui")
target_link_libraries(vibeorgan_vpo_ui PUBLIC vibeorgan_vpo_model PRIVATE nlohmann_json::nlohmann_json)

# --- Desktop application (Win32/GDI+) ----------------------------------------

option(VPO_BUILD_GUI "Build the VibeOrgan VPO graphical application" ON)
if(VPO_BUILD_GUI AND WIN32)
    set(VPO_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../VibeOrganStudio/resources/VibeOrgan.ico")
    set(VPO_RESOURCES "${CMAKE_CURRENT_BINARY_DIR}/VibeOrganVPOApp.rc")
    file(GENERATE OUTPUT "${VPO_RESOURCES}" CONTENT "1 ICON \"${VPO_ICON}\"\n")
    set_source_files_properties("${VPO_RESOURCES}" PROPERTIES OBJECT_DEPENDS "${VPO_ICON}")
    vpo_executable(VibeOrganVPOApp WIN32
        UI/Canvas.cpp
        UI/SettingsView.cpp
        UI/ConsoleTab.cpp
        UI/ConsoleWidgets.cpp
        UI/VpoGuiMain.cpp
        "${VPO_RESOURCES}")
    target_link_libraries(VibeOrganVPOApp PRIVATE vibeorgan_vpo_ui gdiplus comdlg32 shell32 advapi32)
    target_compile_definitions(VibeOrganVPOApp PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
    if(MSVC)
        target_compile_options(VibeOrganVPOApp PRIVATE /utf-8)
    endif()
endif()

# --- Staging: only VPO and its notices, even when the plugin targets are enabled ---

install(TARGETS VibeOrganVPO RUNTIME DESTINATION . COMPONENT VibeOrganVPO)
if(TARGET VibeOrganVPOApp)
    install(TARGETS VibeOrganVPOApp RUNTIME DESTINATION . COMPONENT VibeOrganVPO)
endif()
install(FILES README.md TEST_REPORT.md DESTINATION . COMPONENT VibeOrganVPO)
install(FILES Configuration/FORMATS.md DESTINATION Configuration COMPONENT VibeOrganVPO)
install(FILES ../VibeOrganPlugins/installer/licenses/nlohmann-json.txt
    DESTINATION licenses COMPONENT VibeOrganVPO)
if(VPO_PORTAUDIO_LIBRARY)
    install(FILES ../VibeOrganPlugins/installer/studio/licenses/PortAudio.txt
        DESTINATION licenses COMPONENT VibeOrganVPO)
endif()
if(VPO_SHIP_PORTAUDIO_RUNTIME)
    install(FILES "${VPO_PORTAUDIO_RUNTIME}" DESTINATION . COMPONENT VibeOrganVPO)
    # A PortAudio DLL built with ASIO contains Steinberg ASIO SDK code, which this
    # distribution redistributes under GPLv3 (the SDK's alternative to its own license).
    file(STRINGS "${VPO_PORTAUDIO_RUNTIME}" _asio_exports LIMIT_COUNT 1
        REGEX "PaAsio_ShowControlPanel")
    if(_asio_exports)
        message(STATUS "VibeOrgan VPO: PortAudio runtime with ASIO; staging GPLv3 notices")
        install(FILES ../VibeOrganPlugins/installer/licenses/ASIO_SDK.txt ../VibeOrganPlugins/installer/licenses/GPL-3.0.txt
            DESTINATION licenses COMPONENT VibeOrganVPO)
    endif()
endif()

if(BUILD_TESTING)
    add_subdirectory(Tests)
endif()
