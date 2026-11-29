
cmake_minimum_required(VERSION 3.16)

project(Pixel)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Freetype REQUIRED)
find_package(PkgConfig REQUIRED)
find_package(SDL2 REQUIRED)

pkg_check_modules(FONTCONFIG REQUIRED fontconfig)

add_executable(Pixel
    example/main.cpp
)

target_include_directories(Pixel PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(Pixel PRIVATE SDL2::SDL2)

target_link_libraries(Pixel PRIVATE
    Freetype::Freetype
)

target_include_directories(Pixel PRIVATE
    ${FONTCONFIG_INCLUDE_DIRS}
)

target_link_libraries(Pixel PRIVATE
    Freetype::Freetype
    ${FONTCONFIG_LIBRARIES}
)
