cmake_minimum_required(VERSION 3.20)
project(Filament90FpsShooter LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default to Release for 90 FPS performance if not specified
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Path to prebuilt Google Filament SDK (set -DFILAMENT_DIR=/path/to/filament)
set(FILAMENT_DIR "" CACHE PATH "Path to extracted Google Filament release directory")
if(NOT FILAMENT_DIR)
    message(FATAL_ERROR "Please set -DFILAMENT_DIR=/path/to/filament (extracted Filament SDK)")
endif()

find_package(SDL2 REQUIRED)

# Material compiler (matc) from Filament SDK
find_program(MATC_EXECUTABLE matc HINTS "${FILAMENT_DIR}/bin" REQUIRED)

set(MAT_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/materials/lit.mat")
set(MAT_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/assets/lit.filamat")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/assets")

add_custom_command(
    OUTPUT "${MAT_OUTPUT}"
    COMMAND "${MATC_EXECUTABLE}" -p desktop -a all -o "${MAT_OUTPUT}" "${MAT_SOURCE}"
    DEPENDS "${MAT_SOURCE}"
    COMMENT "Compiling Filament PBR material lit.mat -> lit.filamat"
)
add_custom_target(compile_materials ALL DEPENDS "${MAT_OUTPUT}")

add_executable(filament_shooter
    src/main.cpp
    src/game.cpp
)
add_dependencies(filament_shooter compile_materials)

target_include_directories(filament_shooter PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${FILAMENT_DIR}/include"
)

target_compile_definitions(filament_shooter PRIVATE
    LIT_MATERIAL_PATH="${MAT_OUTPUT}"
)

# Link Filament static libraries
set(FILAMENT_LIB_DIR "${FILAMENT_DIR}/lib/x86_64")
if(APPLE)
    set(FILAMENT_LIB_DIR "${FILAMENT_DIR}/lib/universal")
elseif(WIN32)
    set(FILAMENT_LIB_DIR "${FILAMENT_DIR}/lib/x86_64/mt")
endif()

target_link_directories(filament_shooter PRIVATE "${FILAMENT_LIB_DIR}")

target_link_libraries(filament_shooter PRIVATE
    filament
    backend
    filabridge
    filaflat
    utils
    math
    ibl
    SDL2::SDL2
)

if(UNIX AND NOT APPLE)
    find_package(X11 REQUIRED)
    target_link_libraries(filament_shooter PRIVATE
        bluegl
        bluevk
        ${X11_LIBRARIES}
        pthread
        dl
    )
elseif(APPLE)
    target_link_libraries(filament_shooter PRIVATE
        "-framework Cocoa"
        "-framework Metal"
        "-framework QuartzCore"
        "-framework CoreVideo"
    )
elseif(WIN32)
    target_link_libraries(filament_shooter PRIVATE
        bluegl
        bluevk
        gdi32
        user32
    )
endif()
