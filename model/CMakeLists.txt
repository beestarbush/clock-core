cmake_minimum_required(VERSION 3.20)
project(bee_clock_model LANGUAGES CXX)

add_library(bee_clock_model Applications.cpp Model.cpp)
target_compile_features(bee_clock_model PUBLIC cxx_std_20)
target_include_directories(bee_clock_model PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(bee_clock_model PRIVATE -Wall -Wextra -Wpedantic)

option(BEE_BUILD_TESTS "Build clock model tests" ON)
if(BEE_BUILD_TESTS)
    add_executable(bee_clock_model_tests tests/ModelTests.cpp)
    target_link_libraries(bee_clock_model_tests PRIVATE bee_clock_model)
    target_compile_options(bee_clock_model_tests PRIVATE -Wall -Wextra -Wpedantic)

    enable_testing()
    add_test(NAME clock-model COMMAND bee_clock_model_tests)
endif()
