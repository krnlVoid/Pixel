
cmake_minimum_required(VERSION 3.16)

project(Pixel)

# Without a build type CMake compiles with no optimisation at all, which
# makes the per-pixel transform path unusably slow. Default to Release
# unless the caller explicitly picked a configuration.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SDL2 REQUIRED)
find_package(Freetype REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FONTCONFIG REQUIRED fontconfig)

add_executable(Pixel
    example/main.cpp
)

target_include_directories(Pixel PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    ${FONTCONFIG_INCLUDE_DIRS}
)

# Let Text find the bundled fonts regardless of the current working directory.
target_compile_definitions(Pixel PRIVATE
    PIXEL_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fonts"
)

target_link_libraries(Pixel PRIVATE
    SDL2::SDL2
    Freetype::Freetype
    ${FONTCONFIG_LIBRARIES}
)
