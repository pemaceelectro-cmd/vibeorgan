# VibeOrgan CLAP, VST3 and standalone (iPlug2), included by VibeOrganPlugins/CMakeLists.txt
# when ORGAN_BUILD_APPS is ON. Paths are relative to VibeOrganPlugins/.

set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../dependencies/iPlug2" CACHE PATH "iPlug2 checkout")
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

# Platform resources are generated from the user's SDK checkout, not a second SDK copy.
set(_template "${IPLUG2_DIR}/Examples/IPlugInstrument/resources")
set(_resources "${CMAKE_CURRENT_SOURCE_DIR}/resources")
file(MAKE_DIRECTORY "${_resources}")
if(WIN32)
    file(COPY "${_template}/resource.h" DESTINATION "${_resources}")
    file(READ "${_template}/main.rc" _rc)
    string(REPLACE "IPlugInstrument" "VibeOrgan" _rc "${_rc}")
    string(REPLACE "AcmeInc" "VibeOrgan" _rc "${_rc}")
    # The template hard-codes its own version: use the project version instead.
    set(_rc_version "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0")
    string(REGEX REPLACE "(FILE|PRODUCT)VERSION [0-9]+,[0-9]+,[0-9]+,[0-9]+"
           "\\1VERSION ${_rc_version}" _rc "${_rc}")
    string(REGEX REPLACE "VALUE \"(File|Product)Version\", \"[^\"]*\""
           "VALUE \"\\1Version\", \"${PROJECT_VERSION}\"" _rc "${_rc}")
    file(WRITE "${_resources}/main.rc" "${_rc}")
    # Keep a custom VibeOrgan.ico; the template icon is only a fallback.
    if(NOT EXISTS "${_resources}/VibeOrgan.ico")
        file(COPY_FILE "${_template}/IPlugInstrument.ico" "${_resources}/VibeOrgan.ico")
    endif()
endif()
if(APPLE)
    foreach(_type macOS VST3 CLAP)
        if(EXISTS "${_template}/IPlugInstrument-${_type}-Info.plist")
            file(READ "${_template}/IPlugInstrument-${_type}-Info.plist" _plist)
            string(REPLACE "IPlugInstrument" "VibeOrgan" _plist "${_plist}")
            string(REPLACE "AcmeInc" "VibeOrgan" _plist "${_plist}")
            file(WRITE "${_resources}/VibeOrgan-${_type}-Info.plist" "${_plist}")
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
    RESOURCES "${_template}/fonts/Roboto-Regular.ttf"
    RC_INCLUDE_DIRS "${_template}/fonts"
    FORMATS CLAP VST3 APP
    UI IGRAPHICS)

foreach(_format clap vst3 app)
    set(_target VibeOrgan-${_format})
    if(NOT TARGET ${_target})
        message(FATAL_ERROR "Missing ${_target}: install the required iPlug2 SDKs and reconfigure")
    endif()
    if(NOT WIN32)
        continue()
    endif()
    get_target_property(_sources ${_target} SOURCES)
    if(NOT "${_sources}" MATCHES "main\\.rc")
        target_sources(${_target} PRIVATE "${_resources}/main.rc")
    endif()
    target_include_directories(${_target} PRIVATE "${_template}/fonts" "${_resources}")
    if(MSVC)
        # All formats share the product name. Keep linker intermediates
        # separate so parallel links cannot overwrite each other's files.
        set(_link_dir "${CMAKE_CURRENT_BINARY_DIR}/link/${_format}")
        set_target_properties(${_target} PROPERTIES
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
            ARCHIVE_OUTPUT_DIRECTORY "${_link_dir}"
            PDB_OUTPUT_DIRECTORY "${_link_dir}")
        target_compile_options(${_target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
    endif()
endforeach()
