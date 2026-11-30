cmake_minimum_required(VERSION 3.16)

project(Pixel LANGUAGES CXX)

# Without a build type CMake compiles with no optimisation at all, which
# makes the per-pixel transform path unusably slow. Default to Release
# unless the caller explicitly picked a configuration.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# VSCode/IntelliSense needs the real compile flags instead of guessing.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(SDL2 REQUIRED)
find_package(Freetype REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FONTCONFIG REQUIRED fontconfig)

# Older FindSDL2/FindFreetype modules expose only the plural variables.
if(NOT TARGET SDL2::SDL2)
    add_library(SDL2::SDL2 INTERFACE IMPORTED)
    set_target_properties(SDL2::SDL2 PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${SDL2_INCLUDE_DIRS}"
        INTERFACE_LINK_LIBRARIES "${SDL2_LIBRARIES}"
    )
endif()

if(NOT TARGET Freetype::Freetype)
    add_library(Freetype::Freetype INTERFACE IMPORTED)
    set_target_properties(Freetype::Freetype PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${FREETYPE_INCLUDE_DIRS}"
        INTERFACE_LINK_LIBRARIES "${FREETYPE_LIBRARIES}"
    )
endif()

# One shared dependency target keeps the executable and benchmark links
# identical, including non-standard Fontconfig library directories.
add_library(pixel_deps INTERFACE)
target_include_directories(pixel_deps INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    ${FONTCONFIG_INCLUDE_DIRS}
)
target_link_directories(pixel_deps INTERFACE ${FONTCONFIG_LIBRARY_DIRS})
target_link_libraries(pixel_deps INTERFACE
    SDL2::SDL2
    Freetype::Freetype
    ${FONTCONFIG_LIBRARIES}
)
target_compile_definitions(pixel_deps INTERFACE
    PIXEL_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fonts"
)

# Public header-only target for projects that add Pixel with
# add_subdirectory(): target_link_libraries(app PRIVATE Pixel::Pixel).
add_library(pixel_interface INTERFACE)
add_library(Pixel::Pixel ALIAS pixel_interface)
target_link_libraries(pixel_interface INTERFACE pixel_deps)

function(pixel_executable name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE Pixel::Pixel)
endfunction()

pixel_executable(Pixel example/main.cpp)

# Two explicit frontends for the two supported display setups. `Pixel` stays
# the auto/demo target; these make the choice deterministic:
#   PixelWindow -> SDL window (desktop, needs DISPLAY/WAYLAND_DISPLAY)
#   PixelScreen -> /dev/fb0 framebuffer (real TTY, no SDL window)
pixel_executable(PixelWindow example/main_window.cpp)
pixel_executable(PixelScreen example/main_screen.cpp)

# The shell itself is header-only: main.cpp only needs
#   #include <pixel.hpp>
#   Pixel::Shell::sh();   // or Pixel::Shell::_sh();

# Optional CPU-only benchmarks. The numbers in README.md are produced with
# these targets in the default Release configuration.
option(PIXEL_BUILD_BENCHMARKS "Build reproducible performance benchmarks" OFF)

if(PIXEL_BUILD_BENCHMARKS)
    function(pixel_benchmark name source)
        add_executable(${name} benchmark/${source})
        target_link_libraries(${name} PRIVATE pixel_deps)
    endfunction()

    pixel_benchmark(pixel_primitives_bench primitives_bench.cpp)
    pixel_benchmark(pixel_text_bench text_bench.cpp)
    pixel_benchmark(pixel_window_bench window_bench.cpp)
    pixel_benchmark(pixel_frame_bench frame_bench.cpp)
    pixel_benchmark(pixel_window_regression window_regression.cpp)
    pixel_benchmark(pixel_render_scale_test render_scale_test.cpp)
    pixel_benchmark(pixel_polygon_test polygon_test.cpp)
    pixel_benchmark(pixel_dezimal_test dezimal_test.cpp)
    pixel_benchmark(pixel_bind_test bind_test.cpp)
    pixel_benchmark(pixel_structured_api_test structured_api_test.cpp)
    pixel_benchmark(pixel_shell_bench shell_bench.cpp)
    pixel_benchmark(pixel_shell_test shell_test.cpp)

    # One command for all regression binaries: ctest --test-dir build
    enable_testing()
    foreach(pixel_test IN ITEMS
            pixel_bind_test
            pixel_dezimal_test
            pixel_polygon_test
            pixel_shell_test
            pixel_window_regression
            pixel_render_scale_test
            pixel_structured_api_test)
        add_test(NAME ${pixel_test} COMMAND ${pixel_test})
        set_tests_properties(${pixel_test} PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            ENVIRONMENT "SDL_VIDEODRIVER=dummy"
        )
    endforeach()
endif()
