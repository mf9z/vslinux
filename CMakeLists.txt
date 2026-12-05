cmake_minimum_required(VERSION 3.21)

project(VisualStudioLinux
    VERSION 17.0.0
    DESCRIPTION "A Visual Studio 2022 style C/C++ IDE for Linux, powered by GCC and GDB"
    HOMEPAGE_URL "https://github.com/mf9z/vslinux"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(VSL_BUILD_TESTS "Build the unit tests" ON)
option(VSL_ENABLE_LTO "Enable link-time optimisation for release builds" ON)
option(VSL_UPDATER "Build the self-updater (scripts/install.sh turns this on)" OFF)
option(VSL_NATIVE "Tune for the build machine's CPU (-march=native)" OFF)

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    message(WARNING "Visual Studio Linux is developed and tested with GCC; ${CMAKE_CXX_COMPILER_ID} is untested.")
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Svg Concurrent)
qt_standard_project_setup()

if(VSL_ENABLE_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release")
    include(CheckIPOSupported)
    check_ipo_supported(RESULT vsl_ipo OUTPUT vsl_ipo_msg LANGUAGES CXX)
    if(vsl_ipo)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
    endif()
endif()

add_subdirectory(src)

if(VSL_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
