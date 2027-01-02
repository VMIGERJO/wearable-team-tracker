#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <stdexcept>

#include "emulator.hpp"
#include "under_test.hpp"

namespace {

std::string FromEnvironment(const char* name) {
    const char* const value = std::getenv(name);
    if (value == nullptr) {
        throw std::runtime_error(std::string(name) + " is not set");
    }
    return value;
}

// Its own copy of the flash for each test, and what the chip writes to its log next to it.
std::unique_ptr<Processor> Make() {
    namespace fs = std::filesystem;
    static int count = 0;
    const fs::path folder = fs::temp_directory_path() / ("team_tracker_" + std::to_string(getpid()) +
                                                         "_" + std::to_string(++count));
    fs::create_directories(folder);
    const std::string flash = (folder / "flash.bin").string();
    fs::copy_file(FromEnvironment("TEAM_TRACKER_FLASH"), flash, fs::copy_options::overwrite_existing);
    return std::make_unique<Emulator>(
        std::vector<std::string>{FromEnvironment("TEAM_TRACKER_QEMU"), "-M", "esp32s3", "-display",
                                 "none", "-monitor", "none", "-nic", "none", "-icount",
                                 "shift=4,sleep=off", "-drive", "file=" + flash + ",if=mtd,format=raw",
                                 "-chardev",
                                 "file,id=log,path=" + (folder / "log.txt").string() + ",append=on",
                                 "-serial", "chardev:log"},
        (folder / "line").string());
}

}  // namespace

const UnderTest kUnderTest{"the T-Beam Supreme in an emulator", 128, 64, false, true, 12, Make};
