# The storage, radio and encryption code that this project shares with others, in the version that
# every build of this project uses. demo/cpp/build.sh has the same one.
include(FetchContent)
FetchContent_Declare(device_kit
  URL https://github.com/VMIGERJO/device-kit/archive/45a96c7648900676676a0a248dac4c52c9fa19c6.tar.gz
  URL_HASH SHA256=1f295d1efb76f7cad4c934cf11c6471353b583cc4e05b44278689fac702fdd9d
  ${DEVICE_KIT_OPTIONS})
FetchContent_MakeAvailable(device_kit)
