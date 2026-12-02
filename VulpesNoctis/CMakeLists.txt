file(GLOB_RECURSE VN_SOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB_RECURSE VN_HEADERS CONFIGURE_DEPENDS src/*.h)

find_package(flecs CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

# core lib for headless tests
add_library(VulpesNoctisCore STATIC ${VN_SOURCES} ${VN_HEADERS})
target_include_directories(VulpesNoctisCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(VulpesNoctisCore PUBLIC PixelFoxEngine flecs::flecs_static PRIVATE nlohmann_json::nlohmann_json)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/src FILES ${VN_SOURCES} ${VN_HEADERS})

add_executable(VulpesNoctis WIN32 main.cpp VulpesNoctis.rc resource.h)
target_include_directories(VulpesNoctis PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(VulpesNoctis PRIVATE VulpesNoctisCore)
set_target_properties(VulpesNoctis PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY $<TARGET_FILE_DIR:VulpesNoctis>)

add_custom_command(TARGET VulpesNoctis POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:VulpesNoctis>/assets)
