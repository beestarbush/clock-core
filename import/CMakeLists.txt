cmake_minimum_required(VERSION 3.20)
project(bee_clock_import LANGUAGES CXX)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDBUSCPP REQUIRED IMPORTED_TARGET sdbus-c++)

add_executable(clock-import src/main.cpp src/Importer.cpp)
target_compile_features(clock-import PRIVATE cxx_std_20)
target_link_libraries(clock-import PRIVATE PkgConfig::SDBUSCPP)
target_compile_options(clock-import PRIVATE -Wall -Wextra -Wpedantic -Werror)

include(GNUInstallDirs)
install(TARGETS clock-import RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
