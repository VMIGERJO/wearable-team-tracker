// The logic contains no call to a chip or board (TT-15). Such a call needs a header, so this looks at
// every #include in core/. The compiler does the rest: these files are built for a laptop.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <set>
#include <string>

namespace {

const std::set<std::string> kStandard{"algorithm", "array", "cmath", "cstddef", "cstdint"};

TEST(NoChipCalls, TT15_CoreIncludesOnlyItselfTheKitAndTheStandardLibrary) {
    int files = 0;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(std::string(SOURCE_FOLDER) + "/core")) {
        if (entry.path().extension() != ".hpp" && entry.path().extension() != ".cpp") {
            continue;
        }
        ++files;
        std::ifstream file(entry.path());
        for (std::string line; std::getline(file, line);) {
            const auto hash = line.find_first_not_of(" \t");
            if (hash == std::string::npos || line[hash] != '#' ||
                line.find("include") == std::string::npos) {
                continue;
            }
            const auto open = line.find_first_of("<\"");
            ASSERT_NE(open, std::string::npos) << line;
            const std::string name = line.substr(open + 1, line.find_last_of(">\"") - open - 1);
            EXPECT_TRUE(kStandard.count(name) == 1 || name.rfind("team_tracker/", 0) == 0 ||
                        name.rfind("device_kit/", 0) == 0)
                << entry.path() << " includes " << name;
        }
    }
    EXPECT_GE(files, 13);
}

// Only a board's own folder may name the board. The drivers know their own chip, and no processor.
TEST(NoChipCalls, TT15_CoreAndDriversDoNotNameABoard) {
    const std::set<std::string> names{"esp_",   "ESP32",  "nrf",    "NRF",
                                      "zephyr", "t_beam", "t_echo", "board::"};
    for (const char* folder : {"/core", "/drivers"}) {
        for (const auto& entry :
             std::filesystem::recursive_directory_iterator(SOURCE_FOLDER + std::string(folder))) {
            std::ifstream file(entry.path());
            for (std::string line; std::getline(file, line);) {
                for (const std::string& name : names) {
                    EXPECT_EQ(line.find(name), std::string::npos) << entry.path() << ": " << line;
                }
            }
        }
    }
}

}  // namespace
