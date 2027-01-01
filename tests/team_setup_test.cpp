// A team comes in over USB, and is all there or not at all.
#include "team_tracker/team_setup.hpp"

#include <gtest/gtest.h>

#include <string>

#include "simulated_team.hpp"

using namespace team_tracker;
using device_kit::kSectorSize;

namespace {

device_kit::RadioKey Key() {
    device_kit::RadioKey key;
    for (std::size_t i = 0; i < key.size(); ++i) {
        key[i] = static_cast<std::uint8_t>(3 * i + 1);
    }
    return key;
}

bool Reads(const std::vector<std::uint8_t>& bytes) {
    TeamSetup setup;
    device_kit::RadioKey key;
    return ReadSetup(bytes.data(), bytes.size(), setup, key);
}

TEST(TeamSetup, TT01_ReadsNamesAndKey) {
    const auto bytes = SetupMessage(2, Key(), {"An", "Bo", "Twaalf bytes"});
    TeamSetup setup;
    device_kit::RadioKey key;
    ASSERT_TRUE(ReadSetup(bytes.data(), bytes.size(), setup, key));
    EXPECT_EQ(setup.own, 2);
    EXPECT_EQ(setup.count, 3);
    EXPECT_STREQ(setup.names[0].data(), "An");
    EXPECT_STREQ(setup.names[2].data(), "Twaalf bytes");
    EXPECT_EQ(key, Key());
}

TEST(TeamSetup, TT01_RefusesWhatCannotBeATeam) {
    const std::vector<std::string> nine(9, "x");
    EXPECT_TRUE(Reads(SetupMessage(9, Key(), nine)));
    EXPECT_FALSE(Reads(SetupMessage(1, Key(), std::vector<std::string>(10, "x"))));
    EXPECT_FALSE(Reads(SetupMessage(1, Key(), {"alone"})));
    EXPECT_FALSE(Reads(SetupMessage(0, Key(), {"An", "Bo"})));
    EXPECT_FALSE(Reads(SetupMessage(3, Key(), {"An", "Bo"})));
    EXPECT_FALSE(Reads(SetupMessage(1, Key(), {"An", ""})));
    EXPECT_FALSE(Reads(SetupMessage(1, Key(), {"An", "thirteen byte"})));
    EXPECT_FALSE(Reads(SetupMessage(1, Key(), {"An", "B\n"})));
    EXPECT_FALSE(Reads(SetupMessage(1, device_kit::RadioKey{}, {"An", "Bo"}))) << "an empty key";
    auto bytes = SetupMessage(1, Key(), {"An", "Bo"});
    for (std::size_t size = 0; size < bytes.size(); ++size) {
        EXPECT_FALSE(Reads({bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(size)}));
    }
    bytes.push_back(0);
    EXPECT_FALSE(Reads(bytes));
}

TEST(TeamSetup, TT01_NamesBelongToOneKey) {
    SimulatedFlash flash(2 * kSectorSize, 1);
    SafeStore store(flash);
    const auto bytes = SetupMessage(2, Key(), {"An", "Bo"});
    TeamSetup setup;
    device_kit::RadioKey key;
    ASSERT_TRUE(ReadSetup(bytes.data(), bytes.size(), setup, key));
    ASSERT_EQ(store.Mount(), SafeStore::Status::kOk);
    ASSERT_TRUE(StoreSetup(store, setup, 5));
    SafeStore again(flash);
    TeamSetup loaded;
    ASSERT_TRUE(LoadSetup(again, 5, loaded));
    EXPECT_EQ(loaded.own, 2);
    EXPECT_EQ(loaded.names, setup.names);
    EXPECT_FALSE(LoadSetup(again, 6, loaded));
    EXPECT_EQ(loaded.count, 0);
}

}  // namespace
