cmake_minimum_required(VERSION 3.20)
project(bee_clock_core LANGUAGES CXX)

option(BEE_BUILD_TESTS "Build clock core tests" ON)

if(NOT DEFINED BEE_VERSION OR BEE_VERSION STREQUAL "")
    find_package(Git QUIET)
    set(_bee_tag "0.0.0")
    set(_bee_hash "unknown")
    set(_bee_dirty "")
    if(GIT_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" describe --tags --abbrev=0
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            RESULT_VARIABLE _tag_rc
            OUTPUT_VARIABLE _tag_out
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(_tag_rc EQUAL 0 AND NOT _tag_out STREQUAL "")
            string(REGEX REPLACE "^v" "" _bee_tag "${_tag_out}")
        endif()
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" rev-parse --short HEAD
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            RESULT_VARIABLE _hash_rc
            OUTPUT_VARIABLE _hash_out
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(_hash_rc EQUAL 0 AND NOT _hash_out STREQUAL "")
            set(_bee_hash "${_hash_out}")
        endif()
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" status --porcelain
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            RESULT_VARIABLE _dirty_rc
            OUTPUT_VARIABLE _dirty_out
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(_dirty_rc EQUAL 0 AND NOT _dirty_out STREQUAL "")
            set(_bee_dirty "-dirty")
        endif()
    endif()
    set(BEE_VERSION "${_bee_tag}-${_bee_hash}${_bee_dirty}" CACHE STRING "Bee build version" FORCE)
endif()

add_compile_definitions(BEE_VERSION="${BEE_VERSION}")

add_subdirectory(model)
add_subdirectory(runtime)
add_subdirectory(import)
