file(GLOB_RECURSE PIXELFOX_ENGINE_SOURCES CONFIGURE_DEPENDS include/*.cpp)
file(GLOB_RECURSE PIXELFOX_ENGINE_HEADERS CONFIGURE_DEPENDS include/*.h)

add_library(PixelFoxEngine STATIC ${PIXELFOX_ENGINE_SOURCES} ${PIXELFOX_ENGINE_HEADERS})
target_include_directories(PixelFoxEngine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(PixelFoxEngine
    PUBLIC  PixelFoxCore PixelFoxMath pixelfox_options
    PRIVATE d3d11 dxgi d3dcompiler WindowsCodecs)
target_precompile_headers(PixelFoxEngine PRIVATE pch.h)
find_package(Stb REQUIRED)
target_include_directories(PixelFoxEngine PRIVATE ${Stb_INCLUDE_DIR})
# third party c file
set_source_files_properties(include/pixel_engine/audio/audio_vorbis.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON COMPILE_OPTIONS "/W0")
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/include FILES ${PIXELFOX_ENGINE_SOURCES} ${PIXELFOX_ENGINE_HEADERS})

# only file built for avx2
set_source_files_properties(include/pixel_engine/gfx/simd_avx2.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
