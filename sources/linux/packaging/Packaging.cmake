# Desktop integration and Debian packages for the Linux applications.
#
#   cmake --build build/linux-release
#   cpack --config build/linux-release/CPackConfig.cmake -B build/linux-release/packages
#
# (with -B on a Linux file system when the repository sits on a Windows drive: the packages
# take their file permissions from the staging folder) gives vibeorgan-vpo_<version>_<arch>.deb (component vpo) and
# vibeorgan-studio_<version>_<arch>.deb (component studio). Each package holds its programs,
# its desktop entry and icon, its examples and its copyright file; the library dependencies
# are computed by dpkg-shlibdeps.

# "Name <address>" for the Maintainer field and the changelog.
set(VIBEORGAN_DEB_MAINTAINER "VibeOrgan <https://github.com/pemaceelectro-cmd/vibeorgan>"
    CACHE STRING "Maintainer field of the Debian packages")

set(VIBEORGAN_PACKAGING "${CMAKE_CURRENT_LIST_DIR}")
include(GNUInstallDirs)

# vibeorgan_desktop(<component> <package> <title>): desktop entry, icon and copyright file.
function(vibeorgan_desktop component package title)
    if(VIBEORGAN_BUILD_GUI)
        install(FILES "${VIBEORGAN_PACKAGING}/${package}.desktop"
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications COMPONENT ${component}
                PERMISSIONS ${VIBEORGAN_DATA_PERMISSIONS})
        install(FILES "${VIBEORGAN_PACKAGING}/vibeorgan.png"
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/512x512/apps
                RENAME ${package}.png COMPONENT ${component}
                PERMISSIONS ${VIBEORGAN_DATA_PERMISSIONS})
    endif()
    set(PACKAGE_TITLE "${title}")
    configure_file("${VIBEORGAN_PACKAGING}/copyright.in"
                   "${CMAKE_BINARY_DIR}/packaging/${package}/copyright" @ONLY)
    # Debian native packages carry their changelog compressed with gzip -9n.
    set(PACKAGE_NAME "${package}")
    configure_file("${VIBEORGAN_PACKAGING}/changelog.in"
                   "${CMAKE_BINARY_DIR}/packaging/${package}/changelog" @ONLY)
    find_program(VIBEORGAN_GZIP gzip)
    set(documents "${CMAKE_BINARY_DIR}/packaging/${package}/copyright")
    if(VIBEORGAN_GZIP)
        execute_process(COMMAND "${VIBEORGAN_GZIP}" -9nf changelog
                        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/packaging/${package}")
        list(APPEND documents "${CMAKE_BINARY_DIR}/packaging/${package}/changelog.gz")
    endif()
    install(FILES ${documents}
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/${package} COMPONENT ${component}
            PERMISSIONS ${VIBEORGAN_DATA_PERMISSIONS})
endfunction()

set(components)
if(VIBEORGAN_BUILD_VPO)
    vibeorgan_desktop(vpo vibeorgan-vpo "VibeOrgan VPO")
    list(APPEND components vpo)
endif()
if(VIBEORGAN_BUILD_STUDIO)
    vibeorgan_desktop(studio vibeorgan-studio "VibeOrgan Studio")
    list(APPEND components studio)
endif()

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME vibeorgan)
set(CPACK_PACKAGE_VENDOR VibeOrgan)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_COMPONENTS_ALL ${components})
set(CPACK_DEB_COMPONENT_INSTALL ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${VIBEORGAN_DEB_MAINTAINER}")
set(CPACK_DEBIAN_PACKAGE_SECTION sound)
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE https://github.com/pemaceelectro-cmd/vibeorgan)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_STRIP_FILES ON)
set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)

set(CPACK_DEBIAN_VPO_PACKAGE_NAME vibeorgan-vpo)
set(CPACK_DEBIAN_STUDIO_PACKAGE_NAME vibeorgan-studio)
set(CPACK_COMPONENT_VPO_DESCRIPTION "Virtual pipe organ console
VibeOrgan VPO plays the VibeOrgan physical-model pipe organs from MIDI
keyboards, pedalboards and controllers, with registrations, combination
pistons, a crescendo pedal, MIDI Learn and the VibeVerb room acoustics.
Includes the Qt console VibeOrganVPOApp, the command line VibeOrganVPO and
the example organs.
The late reverberation is a scattering delay network patented in the
United States: see /usr/share/doc/vibeorgan-vpo/copyright.")
set(CPACK_COMPONENT_STUDIO_DESCRIPTION "Pipe organ voice, stop and organ editor
VibeOrgan Studio edits the VibeOrgan voices, stops and organs, calibrates
pipe banks, analyses and auditions pipes, and renders MIDI files through the
organ (MIDI Offline, with a piano roll). Includes the Qt editor
vibeorgan_studio, the command line studio_cli and the example documents.
The late reverberation is a scattering delay network patented in the
United States: see /usr/share/doc/vibeorgan-studio/copyright.")
# The Qt platform plug-ins (xcb, Wayland) are a separate package on Debian and Ubuntu.
if(VIBEORGAN_BUILD_GUI)
    set(CPACK_DEBIAN_VPO_PACKAGE_DEPENDS qt6-qpa-plugins)
    set(CPACK_DEBIAN_STUDIO_PACKAGE_DEPENDS qt6-qpa-plugins)
endif()
set(CPACK_DEBIAN_VPO_PACKAGE_RECOMMENDS libasound2-plugins)
set(CPACK_DEBIAN_STUDIO_PACKAGE_RECOMMENDS libasound2-plugins)

include(CPack)
