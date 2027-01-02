cmake_minimum_required(VERSION 3.22)
set(EXTRA_COMPONENT_DIRS ../components)
set(COMPONENTS main)
set(SDKCONFIG_DEFAULTS "../sdkconfig.common;sdkconfig.defaults")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# RadioLib's own pin code is not used here, so its timing does not matter.
idf_build_set_property(COMPILE_DEFINITIONS "RADIOLIB_RELAX_RTOS_TICK=1" APPEND)
project(team_tracker_emulator)
