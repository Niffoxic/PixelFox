add_executable(PixelFoxSandbox main.cpp)
target_link_libraries(PixelFoxSandbox PRIVATE PixelFoxEngine)
set_target_properties(PixelFoxSandbox PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/VulpesNoctis)
add_custom_command(TARGET PixelFoxSandbox POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            ${CMAKE_SOURCE_DIR}/VulpesNoctis/assets $<TARGET_FILE_DIR:PixelFoxSandbox>/assets)
