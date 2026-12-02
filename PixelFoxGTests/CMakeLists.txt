find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

# containers and maths
add_executable(PixelFoxGTests test.cpp)
target_include_directories(PixelFoxGTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PixelFoxGTests PRIVATE PixelFoxCore PixelFoxMath pixelfox_options GTest::gtest GTest::gtest_main)
gtest_discover_tests(PixelFoxGTests DISCOVERY_MODE PRE_TEST)

# engine and gameplay tests
add_executable(VulpesNoctisTests
    engine/test_job_system.cpp
    engine/test_renderer.cpp
    engine/test_input.cpp
    engine/test_audio.cpp
    game/test_tilemap.cpp
    game/test_combat.cpp
    game/test_soak.cpp
    game/test_progress.cpp)
target_link_libraries(VulpesNoctisTests PRIVATE VulpesNoctisCore GTest::gtest GTest::gtest_main)
target_compile_definitions(VulpesNoctisTests PRIVATE VN_ASSET_DIR="${CMAKE_SOURCE_DIR}/VulpesNoctis/assets")
gtest_discover_tests(VulpesNoctisTests DISCOVERY_MODE PRE_TEST)
