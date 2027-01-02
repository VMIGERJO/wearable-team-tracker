# The program for the T-Beam Supreme: the logic, the drivers, and what they need from ESP-IDF.
idf_component_register(
  SRCS
    ../../supreme.cpp
    chip.cpp
  INCLUDE_DIRS . ../.. ../../../../core/include ../../../../drivers/include
  REQUIRES esp_driver_gpio esp_driver_ledc esp_driver_spi esp_partition esp_timer mbedtls
  PRIV_REQUIRES esp_hw_support esp_rom)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra)

set(TOP ${CMAKE_CURRENT_LIST_DIR}/../../../..)
set(DEVICE_KIT_ONLY_FILES ON)
include(${TOP}/cmake/device_kit.cmake)
include(${TOP}/cmake/radiolib.cmake)
include(${TOP}/core/sources.cmake)
include(${TOP}/drivers/sources.cmake)
target_sources(${COMPONENT_LIB} PRIVATE
  ${TEAM_TRACKER_SOURCES} ${TEAM_TRACKER_DRIVERS} ${DEVICE_KIT_FILES}
  ${RADIOLIB_SOURCES} ${RADIOLIB_ESP_SOURCES})
set_source_files_properties(${RADIOLIB_SOURCES} ${RADIOLIB_ESP_SOURCES} PROPERTIES COMPILE_OPTIONS -w)
target_include_directories(${COMPONENT_LIB} PUBLIC ${DEVICE_KIT_INCLUDE})
target_include_directories(${COMPONENT_LIB} SYSTEM PUBLIC ${RADIOLIB_INCLUDE})
