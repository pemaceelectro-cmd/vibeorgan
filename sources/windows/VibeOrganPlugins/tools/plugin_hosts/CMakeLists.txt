# Minimal VST3 and CLAP test hosts for the VibeOrgan plug-ins (Windows).
# Standalone project: cmake -S VibeOrganPlugins/tools/plugin_hosts -B build/hosts -G "Visual Studio 17 2022" -A x64
cmake_minimum_required(VERSION 3.20)
project(VibeOrganPluginHosts CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(IPLUG_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../dependencies/iPlug2/Dependencies/IPlug"
    CACHE PATH "iPlug2 Dependencies/IPlug folder (VST3_SDK, CLAP_SDK)")
set(VST3_SDK "${IPLUG_DEPS}/VST3_SDK")
set(CLAP_SDK "${IPLUG_DEPS}/CLAP_SDK")

add_library(host_common STATIC host_common.cpp)
target_include_directories(host_common PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(clap_test_host clap_host.cpp)
target_include_directories(clap_test_host PRIVATE "${CLAP_SDK}/include")
target_link_libraries(clap_test_host PRIVATE host_common)

file(GLOB VST3_BASE "${VST3_SDK}/base/source/*.cpp" "${VST3_SDK}/base/thread/source/*.cpp"
     "${VST3_SDK}/pluginterfaces/base/*.cpp")
add_executable(vst3_test_host vst3_host.cpp ${VST3_BASE}
    "${VST3_SDK}/public.sdk/source/common/commoniids.cpp"
    "${VST3_SDK}/public.sdk/source/common/memorystream.cpp"
    "${VST3_SDK}/public.sdk/source/common/commonstringconvert.cpp"
    "${VST3_SDK}/public.sdk/source/common/threadchecker_win32.cpp"
    "${VST3_SDK}/public.sdk/source/vst/vstinitiids.cpp"
    "${VST3_SDK}/public.sdk/source/vst/utility/stringconvert.cpp"
    "${VST3_SDK}/public.sdk/source/vst/hosting/connectionproxy.cpp"
    "${VST3_SDK}/public.sdk/source/vst/hosting/eventlist.cpp"
    "${VST3_SDK}/public.sdk/source/vst/hosting/hostclasses.cpp"
    "${VST3_SDK}/public.sdk/source/vst/hosting/module.cpp"
    "${VST3_SDK}/public.sdk/source/vst/hosting/module_win32.cpp"
    "${VST3_SDK}/public.sdk/source/vst/hosting/parameterchanges.cpp"
    "${VST3_SDK}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp"
    "${VST3_SDK}/public.sdk/source/vst/hosting/plugprovider.cpp"
    "${VST3_SDK}/public.sdk/source/vst/hosting/processdata.cpp")
target_include_directories(vst3_test_host PRIVATE "${VST3_SDK}")
target_compile_definitions(vst3_test_host PRIVATE RELEASE=1 UNICODE _UNICODE NOMINMAX)
target_link_libraries(vst3_test_host PRIVATE host_common ole32 shell32)
if(MSVC)
    target_compile_options(vst3_test_host PRIVATE /utf-8 /W1)
endif()
