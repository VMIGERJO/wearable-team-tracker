# Builds the device logic and its tests for a laptop.
cmake_minimum_required(VERSION 3.24)
project(team_tracker_host LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(TEAM_TRACKER_SANITIZE "Stop on memory errors and undefined behaviour" ON)
if(TEAM_TRACKER_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()

include(FetchContent)
FetchContent_Declare(googletest
  URL https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
  URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
  SYSTEM)
set(INSTALL_GTEST OFF)
FetchContent_MakeAvailable(googletest)

include(cmake/device_kit.cmake)
include(cmake/radiolib.cmake)
add_library(radiolib STATIC ${RADIOLIB_SOURCES})
# It copies 0 bytes from a null pointer for commands without data. That is harmless.
target_compile_options(radiolib PRIVATE -w -fno-sanitize=nonnull-attribute)
target_include_directories(radiolib SYSTEM PUBLIC ${RADIOLIB_INCLUDE})

add_compile_options(-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror)

include(core/sources.cmake)
add_library(team_tracker_core STATIC ${TEAM_TRACKER_SOURCES})
target_include_directories(team_tracker_core PUBLIC core/include)
target_link_libraries(team_tracker_core PUBLIC device_kit)
# The logic can't use exceptions on the chip (TT-15).
target_compile_options(team_tracker_core PRIVATE -fno-exceptions)

# They use the wires of a board through the interfaces in bus.hpp, so they run on a laptop too.
include(drivers/sources.cmake)
add_library(team_tracker_drivers STATIC ${TEAM_TRACKER_DRIVERS})
target_include_directories(team_tracker_drivers PUBLIC drivers/include)
target_link_libraries(team_tracker_drivers PUBLIC team_tracker_core radiolib)
target_compile_options(team_tracker_drivers PRIVATE -fno-exceptions)

add_library(simulated_chips STATIC
  simulation/chips/bench_board.cpp
  simulation/chips/chips.cpp
  simulation/chips/simulated_sx1262.cpp)
target_include_directories(simulated_chips PUBLIC simulation/chips)
target_link_libraries(simulated_chips PUBLIC team_tracker_drivers)

add_library(team_tracker_simulation STATIC
  simulation/bench.cpp
  simulation/recording.cpp
  simulation/simulated_net.cpp
  simulation/simulated_screen.cpp
  simulation/simulated_team.cpp
  simulation/simulated_walk.cpp
  simulation/simulated_wearable.cpp
  simulation/walks_without_gps.cpp)
target_include_directories(team_tracker_simulation PUBLIC simulation)
find_package(Threads REQUIRED)
target_link_libraries(team_tracker_simulation PUBLIC
  team_tracker_core device_kit_testing Threads::Threads)

# The same tests for every board. A new folder in boards/ is found by itself (TT-15).
enable_testing()
include(GoogleTest)
file(GLOB BOARDS CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/boards boards/*/board.hpp)
foreach(BOARD_FILE ${BOARDS})
  get_filename_component(BOARD ${BOARD_FILE} DIRECTORY)
  add_executable(tests_${BOARD}
    tests/activity_test.cpp
    tests/course_test.cpp
    tests/dead_reckoning_test.cpp
    tests/exchange_test.cpp
    tests/frame_test.cpp
    tests/guide_test.cpp
    tests/guided_walk_test.cpp
    tests/heard_test.cpp
    tests/jump_check_test.cpp
    tests/line_test.cpp
    tests/magnetic_north_test.cpp
    tests/no_chip_calls_test.cpp
    tests/pages_test.cpp
    tests/parts_test.cpp
    tests/position_test.cpp
    tests/radio_choice_test.cpp
    tests/route_follower_test.cpp
    tests/route_share_test.cpp
    tests/route_test.cpp
    tests/safe_store_test.cpp
    tests/simulated_walk_test.cpp
    tests/slot_clock_test.cpp
    tests/sos_button_test.cpp
    tests/spare_pieces_test.cpp
    tests/step_counter_test.cpp
    tests/team_exchange_test.cpp
    tests/team_losses_test.cpp
    tests/team_memory_test.cpp
    tests/team_message_test.cpp
    tests/team_setup_test.cpp
    tests/team_test.cpp
    tests/tilt_compass_test.cpp
    tests/track_recorder_test.cpp
    tests/track_test.cpp
    tests/walk_test.cpp
    tests/walks_without_gps_test.cpp
    tests/way_back_test.cpp
    tests/words_test.cpp)
  target_include_directories(tests_${BOARD} PRIVATE boards/${BOARD} tests)
  target_compile_definitions(tests_${BOARD} PRIVATE
    SOURCE_FOLDER="${CMAKE_CURRENT_SOURCE_DIR}" BOARD_FOLDER="${BOARD}")
  target_link_libraries(tests_${BOARD} PRIVATE
    team_tracker_simulation device_kit_testing device_kit_psa GTest::gtest_main)
  gtest_discover_tests(tests_${BOARD} TEST_PREFIX "${BOARD}: ")
endforeach()

# The drivers do not depend on the board, so their tests run once.
add_executable(driver_tests
  tests/drivers/axp2101_test.cpp
  tests/drivers/l76k_test.cpp
  tests/drivers/lora_radio_test.cpp
  tests/drivers/qmc63xx_test.cpp
  tests/drivers/qmi8658_test.cpp
  tests/drivers/screens_test.cpp)
target_link_libraries(driver_tests PRIVATE
  simulated_chips team_tracker_simulation GTest::gtest_main)
gtest_discover_tests(driver_tests TEST_PREFIX "drivers: ")

# The complete program of each board that has one, with its drivers, on the processor of the laptop.
foreach(BOARD t_beam_supreme t_echo_lite)
  file(GLOB BOARD_SOURCES CONFIGURE_DEPENDS boards/${BOARD}/*.cpp)
  list(FILTER BOARD_SOURCES EXCLUDE REGEX "/in_emulator.cpp$")
  add_executable(device_tests_${BOARD} tests/device/device_test.cpp ${BOARD_SOURCES})
  target_include_directories(device_tests_${BOARD} PRIVATE boards/${BOARD} tests tests/device)
  target_compile_definitions(device_tests_${BOARD} PRIVATE
    SOURCE_FOLDER="${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(device_tests_${BOARD} PRIVATE
    simulated_chips team_tracker_simulation device_kit_testing device_kit_psa GTest::gtest_main)
  gtest_discover_tests(device_tests_${BOARD} TEST_PREFIX "${BOARD} program: ")
endforeach()

# The same tests with the program for the T-Beam Supreme in an emulated ESP32-S3. Build that first: see
# docs/firmware.md. TEAM_TRACKER_QEMU and TEAM_TRACKER_FLASH say where the emulator and the program are.
add_executable(device_tests_emulator
  simulation/emulator.cpp
  boards/t_beam_supreme/in_emulator.cpp
  tests/device/device_test.cpp)
target_include_directories(device_tests_emulator PRIVATE
  boards/t_beam_supreme tests tests/device)
target_compile_definitions(device_tests_emulator PRIVATE
  SOURCE_FOLDER="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(device_tests_emulator PRIVATE
  team_tracker_simulation device_kit_testing device_kit_psa GTest::gtest_main)

# A simulated tracker that the Python tool talks to (TT-13, TT-01).
add_executable(usb_device simulation/usb_device.cpp)
target_link_libraries(usb_device PRIVATE team_tracker_simulation device_kit_testing device_kit_psa)

# Prints the table in docs/test-report-m5.md: a team that changes its radio setting, and teams that
# keep one (TT-05, TT-06).
add_executable(compare_settings simulation/compare_settings.cpp)
target_link_libraries(compare_settings PRIVATE
  team_tracker_simulation device_kit_testing device_kit_psa)

# Prints the table in docs/test-report-m6.md: walkers who lose GPS (TT-10, TT-11).
add_executable(lose_gps simulation/lose_gps.cpp)
target_link_libraries(lose_gps PRIVATE
  team_tracker_simulation device_kit_testing device_kit_psa)

# Writes what the activity model sees in a recording, to train it (TT-12).
add_executable(activity_windows simulation/activity_windows.cpp)
target_link_libraries(activity_windows PRIVATE team_tracker_simulation)

# Draws the pictures in docs/screen.md (TT-16).
add_executable(show_screens simulation/show_screens.cpp)
target_compile_definitions(show_screens PRIVATE SOURCE_FOLDER="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(show_screens PRIVATE
  team_tracker_simulation device_kit_testing device_kit_psa)
