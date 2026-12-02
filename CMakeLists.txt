cmake_minimum_required(VERSION 3.25)

project(VulpesNoctis VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT VulpesNoctis)

option(PIXELFOX_BUILD_TESTS "Build the Google Test suite" ON)

# shared compile settings
add_library(pixelfox_options INTERFACE)
target_compile_definitions(pixelfox_options INTERFACE
    PIXELFOX_STATIC NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(pixelfox_options INTERFACE
    /W4 /permissive- /utf-8 /MP /Zc:__cplusplus
    $<$<NOT:$<CONFIG:Debug>>:/O2 /Oi /GL /fp:fast /Zi>)
# release builds keep pdb
target_link_options(pixelfox_options INTERFACE $<$<NOT:$<CONFIG:Debug>>:/LTCG /DEBUG /OPT:REF /OPT:ICF>)

add_subdirectory(PixelFoxCore)
add_subdirectory(PixelFoxMath)
add_subdirectory(PixelFoxEngine)
add_subdirectory(PixelFoxSandbox)
add_subdirectory(VulpesNoctis)

if (PIXELFOX_BUILD_TESTS)
    enable_testing()
    add_subdirectory(PixelFoxGTests)
endif()
