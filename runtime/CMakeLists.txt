cmake_minimum_required(VERSION 3.20)
project(bee_clock_runtime LANGUAGES CXX)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDBUSCPP REQUIRED IMPORTED_TARGET sdbus-c++)

if(NOT TARGET bee_clock_model)
    add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../model"
        "${CMAKE_CURRENT_BINARY_DIR}/clock-model")
endif()

add_executable(clock-core
    src/main.cpp
    src/Config.cpp
    src/Serializer.cpp
    src/DbusServer.cpp
    src/CommandHandler.cpp
    src/Runtime.cpp
    src/adapters/FileOccurrenceStore.cpp
    src/adapters/StoreAdapter.cpp
    src/adapters/AudioAdapter.cpp
    src/adapters/BacklightAdapter.cpp
    src/adapters/SensorsAdapter.cpp
    src/adapters/HealthAdapter.cpp
    src/adapters/NotificationAdapter.cpp
    src/adapters/ServiceDirectoryAdapter.cpp
)
target_compile_features(clock-core PRIVATE cxx_std_20)
target_include_directories(clock-core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(clock-core PRIVATE bee_clock_model PkgConfig::SDBUSCPP)
target_compile_options(clock-core PRIVATE -Wall -Wextra -Wpedantic -Werror)

include(GNUInstallDirs)
install(TARGETS clock-core RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
