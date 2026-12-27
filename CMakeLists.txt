# ============================================================================
# RTI 3D Volumetric Simulator - Build Configuration
# ============================================================================
#   cmake -B build
#   cmake --build build
#   ctest --test-dir build
#
# dependencies are found on the system if they're installed, and downloaded
# (pinned by checksum) if they aren't. there's nothing to set up first.
# ============================================================================

cmake_minimum_required(VERSION 3.24)

project(rti-simulator
    VERSION 1.0.0
    DESCRIPTION "3D Radio Tomographic Imaging Simulator"
    LANGUAGES CXX
)

option(RTI_BUILD_TESTS "Build the test suite" ON)
option(RTI_WARNINGS_AS_ERRORS "Fail the build on any compiler warning" OFF)
option(RTI_SANITIZE "Build with address and undefined behaviour sanitizers" OFF)
option(RTI_COVERAGE "Build with coverage instrumentation" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# an unoptimised Eigen is many times slower, so default to a release build
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---- dependencies ----

include(FetchContent)

# only the headers are needed, so SOURCE_SUBDIR points at a folder that doesn't
# exist to skip Eigen's own (large) build
FetchContent_Declare(Eigen3
    URL https://gitlab.com/libeigen/eigen/-/archive/3.4.1/eigen-3.4.1.tar.gz
    URL_HASH SHA256=b93c667d1b69265cdb4d9f30ec21f8facbbe8b307cf34c0b9942834c6d4fdbe2
    SOURCE_SUBDIR headers-only
    FIND_PACKAGE_ARGS 3.4 NO_MODULE
)
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    FIND_PACKAGE_ARGS 3.11
)
FetchContent_MakeAvailable(Eigen3 nlohmann_json)

if(NOT TARGET Eigen3::Eigen)
    add_library(rti-eigen INTERFACE)
    target_include_directories(rti-eigen SYSTEM INTERFACE ${eigen3_SOURCE_DIR})
    add_library(Eigen3::Eigen ALIAS rti-eigen)
endif()

# ---- flags shared by everything built here ----

add_library(rti-flags INTERFACE)
if(MSVC)
    target_compile_options(rti-flags INTERFACE /W4 /permissive- /utf-8)
    if(RTI_WARNINGS_AS_ERRORS)
        target_compile_options(rti-flags INTERFACE /WX)
    endif()
else()
    target_compile_options(rti-flags INTERFACE -Wall -Wextra -Wpedantic -Wshadow=local)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(rti-flags INTERFACE -Wno-unknown-warning-option)
    endif()
    if(RTI_WARNINGS_AS_ERRORS)
        target_compile_options(rti-flags INTERFACE -Werror)
    endif()
    if(RTI_SANITIZE)
        target_compile_options(rti-flags INTERFACE
            -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
        target_link_options(rti-flags INTERFACE -fsanitize=address,undefined)
    endif()
    if(RTI_COVERAGE)
        target_compile_options(rti-flags INTERFACE --coverage -O0 -g)
        target_link_options(rti-flags INTERFACE --coverage)
    endif()
endif()

# ---- the core: physics and maths, no files or output ----

add_library(rti-core STATIC
    src/evaluation.cpp
    src/forward_model.cpp
    src/node.cpp
    src/recording.cpp
    src/reconstructor.cpp
    src/scene.cpp
    src/tracker.cpp
    src/voxel_grid.cpp
    src/walk.cpp
)
target_include_directories(rti-core PUBLIC src)
target_link_libraries(rti-core PUBLIC Eigen3::Eigen PRIVATE rti-flags)

if(EMSCRIPTEN)
    # ---- the browser build. see web/README.md ----
    add_executable(rti-web web/bindings.cpp)
    target_link_libraries(rti-web PRIVATE rti-core rti-flags)
    target_compile_options(rti-core PRIVATE -msimd128)
    target_link_options(rti-web PRIVATE
        -sMODULARIZE -sEXPORT_ES6 -sENVIRONMENT=web,node -sFILESYSTEM=0
        -sALLOW_MEMORY_GROWTH -sEXPORTED_FUNCTIONS=_malloc,_free
        -sEXPORTED_RUNTIME_METHODS=HEAPF64,HEAPU8)
    set_target_properties(rti-web PROPERTIES OUTPUT_NAME rti SUFFIX .mjs)
    return()
endif()

# ---- everything else except main() ----

# the 3D page template and its drawing code, compiled in as a header
set(embedded ${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_viewer.h)
set(embedded_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/web/page-template.html
    ${CMAKE_CURRENT_SOURCE_DIR}/viewer/js/room.js
)
add_custom_command(
    OUTPUT ${embedded}
    COMMAND ${CMAKE_COMMAND}
        -DOUTPUT=${embedded}
        -DTEMPLATE=${CMAKE_CURRENT_SOURCE_DIR}/web/page-template.html
        -DROOM_JS=${CMAKE_CURRENT_SOURCE_DIR}/viewer/js/room.js
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
    DEPENDS ${embedded_sources} cmake/embed.cmake
    VERBATIM
)

add_library(rti STATIC
    src/cli.cpp
    src/scene_json.cpp
    src/study.cpp
    src/visualiser.cpp
    src/walk_study.cpp
    ${embedded}
)
target_include_directories(rti PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(rti
    PUBLIC rti-core
    PRIVATE nlohmann_json::nlohmann_json rti-flags
)

add_executable(rti-simulator src/main.cpp)
target_link_libraries(rti-simulator PRIVATE rti rti-flags)

include(GNUInstallDirs)
install(TARGETS rti-simulator)

# ---- tests ----

if(RTI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
