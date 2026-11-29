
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

function(pixel_executable name source)
    add_executable(${name} ${source})

    target_include_directories(${name} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        ${FONTCONFIG_INCLUDE_DIRS}
    )

    # Let Text find the bundled fonts regardless of the working directory.
    target_compile_definitions(${name} PRIVATE
        PIXEL_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fonts"
    )

    target_link_libraries(${name} PRIVATE
        SDL2::SDL2
        Freetype::Freetype
        ${FONTCONFIG_LIBRARIES}
    )
endfunction()

pixel_executable(Pixel example/main.cpp)

# The shell itself is header-only: main.cpp only needs
#   #include <pixel.hpp>
#   Pixel::Shell::sh();   // or Pixel::Shell::_sh();

# Optional CPU-only benchmarks. The numbers in README.md are produced with
# these targets in the default Release configuration.
option(PIXEL_BUILD_BENCHMARKS "Build reproducible performance benchmarks" OFF)

if(PIXEL_BUILD_BENCHMARKS)
    function(pixel_benchmark name source)
        add_executable(${name} benchmark/${source})
        target_include_directories(${name} PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "${CMAKE_CURRENT_SOURCE_DIR}/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            ${FONTCONFIG_INCLUDE_DIRS}
        )
        target_compile_definitions(${name} PRIVATE
            PIXEL_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fonts"
        )
        target_link_libraries(${name} PRIVATE
            SDL2::SDL2
            Freetype::Freetype
            ${FONTCONFIG_LIBRARIES}
        )
    endfunction()

    pixel_benchmark(pixel_primitives_bench primitives_bench.cpp)
    pixel_benchmark(pixel_text_bench text_bench.cpp)
    pixel_benchmark(pixel_window_bench window_bench.cpp)
    pixel_benchmark(pixel_frame_bench frame_bench.cpp)
    pixel_benchmark(pixel_window_regression window_regression.cpp)
    pixel_benchmark(pixel_shell_bench shell_bench.cpp)
    pixel_benchmark(pixel_shell_test shell_test.cpp)
endif()
