# The program for the T-Echo Lite, with Zephyr. docs/firmware.md tells how to build it.
cmake_minimum_required(VERSION 3.24)
set(BOARD t_echo_lite/nrf52840)
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_LIST_DIR})
# West finds the modules only from inside its own folder, so they are named here.
if(NOT DEFINED ZEPHYR_MODULES)
  cmake_path(SET MODULES NORMALIZE $ENV{ZEPHYR_BASE}/../modules)
  set(ZEPHYR_MODULES
    ${MODULES}/hal/cmsis_6 ${MODULES}/hal/nordic ${MODULES}/crypto/mbedtls
    ${MODULES}/crypto/tf-psa-crypto)
endif()
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(team_tracker_t_echo_lite LANGUAGES C CXX)

set(TOP ${CMAKE_CURRENT_LIST_DIR}/../../..)
set(DEVICE_KIT_ONLY_FILES ON)
include(${TOP}/cmake/device_kit.cmake)
include(${TOP}/cmake/radiolib.cmake)
include(${TOP}/core/sources.cmake)
include(${TOP}/drivers/sources.cmake)
target_sources(app PRIVATE
  src/main.cpp
  src/wires.cpp
  ../echo_lite.cpp
  ${TEAM_TRACKER_SOURCES} ${TEAM_TRACKER_DRIVERS} ${DEVICE_KIT_FILES} ${RADIOLIB_SOURCES})
set_source_files_properties(${RADIOLIB_SOURCES} PROPERTIES COMPILE_OPTIONS -w)
target_include_directories(app PRIVATE
  src .. ${TOP}/core/include ${TOP}/drivers/include ${DEVICE_KIT_INCLUDE})
target_include_directories(app SYSTEM PRIVATE ${RADIOLIB_INCLUDE})
# RadioLib does not know Zephyr. It then asks for a RadioLibHal, which is in src/wires.cpp.
target_compile_definitions(app PRIVATE RADIOLIB_GENERIC)
