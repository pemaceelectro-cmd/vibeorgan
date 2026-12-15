cmake_minimum_required(VERSION 3.22)
project(VibeOrganLinux VERSION 0.6.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(VIBEORGAN_BUILD_VPO "Build VibeOrgan VPO (command line and Qt application)" ON)
option(VIBEORGAN_BUILD_STUDIO "Build VibeOrgan Studio (command line and Qt application)" ON)
option(VIBEORGAN_BUILD_GUI "Build the Qt 6 desktop applications" ON)
include(CTest)

# Installed files get standard permissions even when the sources sit on a file system that
# reports every file as 0777 (a Windows drive under WSL).
set(CMAKE_INSTALL_DEFAULT_DIRECTORY_PERMISSIONS
    OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
set(VIBEORGAN_DATA_PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ)
set(VIBEORGAN_PROGRAM_PERMISSIONS ${VIBEORGAN_DATA_PERMISSIONS}
    OWNER_EXECUTE GROUP_EXECUTE WORLD_EXECUTE)
find_package(Threads REQUIRED)

add_subdirectory(core)
if(VIBEORGAN_BUILD_GUI)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Test)
    set(CMAKE_AUTOMOC ON)
endif()
if(VIBEORGAN_BUILD_VPO)
    add_subdirectory(VibeOrganVPO)
endif()
if(VIBEORGAN_BUILD_STUDIO)
    add_subdirectory(VibeOrganStudio)
endif()

# Desktop entries, icons, copyright files and the two Debian packages (cpack -G DEB).
include(packaging/Packaging.cmake)
