# LumenRay build. Read top to bottom: project settings, warnings, the library, the program, the tests.
cmake_minimum_required(VERSION 3.28)
project(LumenRay VERSION 0.0.1 LANGUAGES CXX)

# C++23 exactly, with no compiler-specific extensions, so the code stays portable.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# We use headers, not C++20 modules. Scanning for modules adds GCC-only flags that clang-tidy rejects.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
# Writes compile_commands.json, which clang-tidy and editors read to know how each file is compiled.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(LUMENRAY_WERROR "Treat compiler warnings as errors" ON)
option(LUMENRAY_BUILD_TESTS "Build the unit tests" ON)

# Warnings live on an "interface" target: it compiles nothing itself, and anything that links it
# inherits the flags. This keeps our strict warnings off third-party code such as GoogleTest.
add_library(lumenray_warnings INTERFACE)
target_compile_options(lumenray_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
    $<$<BOOL:${LUMENRAY_WERROR}>:-Werror>)

# The renderer is a library, so the program and the tests use exactly the same code.
add_library(lumenray_core
    src/lumenray/version.cpp)
target_include_directories(lumenray_core PUBLIC src)
target_link_libraries(lumenray_core PRIVATE lumenray_warnings)
target_compile_definitions(lumenray_core PRIVATE
    LUMENRAY_VERSION_STRING="${PROJECT_VERSION}")

# The command-line program is a thin wrapper around the library.
add_executable(lumenray src/main.cpp)
target_link_libraries(lumenray PRIVATE lumenray_core lumenray_warnings)

if(LUMENRAY_BUILD_TESTS)
    enable_testing()
    include(FetchContent)
    # Pinned to the full commit of the v1.17.0 tag (ADR 0004): a tag can be moved, a commit cannot.
    FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG 52eb8108c5bdec04579160ae17225d66034bd723 # v1.17.0
        EXCLUDE_FROM_ALL)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_executable(lumenray_tests tests/version_test.cpp)
    target_link_libraries(lumenray_tests PRIVATE lumenray_core lumenray_warnings GTest::gtest_main)
    include(GoogleTest)
    # Registers each TEST() with CTest separately, so failures are reported by name.
    gtest_discover_tests(lumenray_tests)
endif()
