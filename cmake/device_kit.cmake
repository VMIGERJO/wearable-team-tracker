# The storage, radio and encryption code that this project shares with others, in the version that
# every build of this project uses. demo/cpp/build.sh has the same one. A build for a chip sets
# DEVICE_KIT_ONLY_FILES, because its own build tool has to compile them. It then gets
# DEVICE_KIT_FILES and DEVICE_KIT_INCLUDE instead of a library.
include(FetchContent)
set(DEVICE_KIT_OPTIONS)
if(DEVICE_KIT_ONLY_FILES)
  set(DEVICE_KIT_OPTIONS SOURCE_SUBDIR not-used)
endif()
FetchContent_Declare(device_kit
  URL https://github.com/VMIGERJO/device-kit/archive/45a96c7648900676676a0a248dac4c52c9fa19c6.tar.gz
  URL_HASH SHA256=1f295d1efb76f7cad4c934cf11c6471353b583cc4e05b44278689fac702fdd9d
  ${DEVICE_KIT_OPTIONS})
FetchContent_MakeAvailable(device_kit)
file(GLOB DEVICE_KIT_FILES ${device_kit_SOURCE_DIR}/src/*.cpp)
set(DEVICE_KIT_INCLUDE ${device_kit_SOURCE_DIR}/include)
