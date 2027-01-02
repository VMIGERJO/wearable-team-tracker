# The library for the radio chip, in the version that every build of this project uses: the tests on a
# laptop and the firmware of both boards. Gives RADIOLIB_SOURCES and RADIOLIB_INCLUDE.
include(FetchContent)
FetchContent_Declare(radiolib
  URL https://github.com/jgromes/RadioLib/archive/refs/tags/8.0.0.tar.gz
  URL_HASH SHA256=82e3c968da9e53d45d299935ff2deb519014184863d1213f7f9274d7772d60df
  SOURCE_SUBDIR not-used)  # its own CMakeLists.txt is for another use
FetchContent_MakeAvailable(radiolib)
file(GLOB_RECURSE RADIOLIB_SOURCES ${radiolib_SOURCE_DIR}/src/*.cpp)
list(FILTER RADIOLIB_SOURCES EXCLUDE REGEX "/src/hal/")
# For the boards with an ESP32.
file(GLOB RADIOLIB_ESP_SOURCES ${radiolib_SOURCE_DIR}/src/hal/ESP-IDF/*.cpp)
set(RADIOLIB_INCLUDE ${radiolib_SOURCE_DIR}/src)
