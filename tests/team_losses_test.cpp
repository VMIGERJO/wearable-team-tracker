// A team that loses messages: repair data, another radio setting, and a route by radio (TT-05 to
// TT-07).
#include <array>
#include <map>
#include <memory>

#include "simulated_flash.hpp"
#include "team_of.hpp"
#include "team_tracker/crc32.hpp"

namespace {

class Losses : public TeamOf {
protected:
    // All devices, or all but one.
    bool AllUse(std::uint8_t setting, std::size_t except = 0) {
        for (std::size_t number = 1; number <= team->members.size(); ++number) {
            if (number != except && Device(number).Setting() != setting) {
                return false;
            }
        }
        return true;
    }
    // With many losses, the next change can begin before the last device has followed the first.
    bool AllHaveMoreReach(std::size_t except = 0) {
        for (std::size_t number = 1; number <= team->members.size(); ++number) {
            if (number != except && Device(number).Setting() == kUsualSetting) {
                return false;
            }
        }
        return true;
    }
    void Blocked(std::size_t number, bool is_blocked) { team->net.Block(number - 1, is_blocked); }
    // The worst share of positions that arrived, over all pairs of devices.
    double WorstShare(bool with_repair) {
        double worst = 1;
        for (std::uint8_t own = 1; own <= team->members.size(); ++own) {
            for (std::uint8_t other = 1; other <= team->members.size(); ++other) {
                if (own != other) {
                    worst = std::min(worst, Share(Device(own).Row(other), with_repair));
                }
            }
        }
        return worst;
    }
    static double Share(const TeamRow& row, bool with_repair) {
        const double sent = row.direct + row.repaired + row.missing;
        return sent == 0 ? 0 : (row.direct + (with_repair ? row.repaired : 0)) / sent;
    }
};

// TT-06

TEST_F(Losses, TT06_With30PercentLostAtLeast90PercentOfThePositionsArrive) {
    Create(8);
    team->Advance(300);
    team->net.SetLoss(0.3);
    team->Advance(4 * kHour);
    EXPECT_GE(WorstShare(true), 0.9);
    EXPECT_LT(WorstShare(false), 0.75) << "the losses are real";
    const auto lost = static_cast<double>(team->net.Count(SimulatedNet::Fate::kLost));
    const auto heard = static_cast<double>(team->net.Count(SimulatedNet::Fate::kHeard));
    EXPECT_NEAR(lost / (lost + heard), 0.3, 0.03);
}

// The numbers that a device counts are compared with what was really sent.
TEST_F(Losses, TT06_TheDeviceCountsWhatItMissed) {
    Create(3);
    team->Advance(300);
    const TeamRow before = Device(1).Row(2);
    const std::size_t sent_before = SentBy(2);
    team->net.SetLoss(0.5);
    team->Advance(3000);
    team->net.SetLoss(0);
    const std::size_t sent = SentBy(2);
    ASSERT_LE(Until([&] { return SentBy(2) > sent; }, 100), 61);
    team->Advance(2);
    const TeamRow after = Device(1).Row(2);
    EXPECT_EQ(after.direct + after.repaired + after.missing -
                  (before.direct + before.repaired + before.missing),
              sent + 1 - sent_before);
    EXPECT_GT(after.missing, before.missing);
    EXPECT_GT(after.repaired, before.repaired);
}

// The repaired positions are where the teammate really was, at that moment.
TEST_F(Losses, TT06_RepairedPositionsAreRight) {
    others_parts = kNoCompass;
    Create(2);
    std::map<std::uint64_t, Place> places;
    team->on_tick = [&] {
        if (team->net.Now() % kSecond == 0) {
            places[team->net.Now() / kSecond] = Member(2).walk.TruePlace();
        }
    };
    team->Advance(300);
    team->net.SetLoss(0.4);
    int repaired = 0;
    for (int i = 0; i < 60; ++i) {
        // Without GPS it sends an older position, and that changes the time of all of them.
        Member(2).walk.BlockGps(i % 3 == 1);
        team->Advance(100);
        std::array<TrailPoint, Team::kTrailPoints> trail;
        const std::size_t count = Device(1).Trail(2, trail);
        ASSERT_GT(count, 0U);
        for (std::size_t j = 0; j < count; ++j) {
            ASSERT_TRUE(j == 0 || trail[j].at > trail[j - 1].at);
            const Place shown = ToPlace(trail[j].position);
            const Place real = places.at(trail[j].at / kSecond);
            // GPS drifts, and the time is exact to a few seconds.
            EXPECT_LT(std::hypot(shown.east - real.east, shown.north - real.north), 30);
            repaired += trail[j].is_repaired ? 1 : 0;
        }
    }
    EXPECT_GT(repaired, 20);
}

TEST_F(Losses, TT06_ARestartOfATeammateIsNoLoss) {
    Create(2);
    team->Advance(1000);
    Member(2).SwitchOff();
    team->Advance(10);
    ASSERT_TRUE(Member(2).SwitchOn());
    team->Advance(600);
    EXPECT_EQ(Device(1).Row(2).missing, 0U);
    EXPECT_EQ(Device(1).Row(2).repaired, 0U);
}

// TT-05

TEST_F(Losses, TT05_WithoutLossesTheSettingStays) {
    Create(8);
    team->Advance(300);  // a board without GPS has to find the others first
    const std::size_t before = team->net.Count(SimulatedNet::Fate::kOtherSetting);
    team->Advance(2 * kHour);
    EXPECT_TRUE(AllUse(kUsualSetting));
    EXPECT_EQ(Collisions(), 0U);
    EXPECT_EQ(team->net.Count(SimulatedNet::Fate::kOtherSetting), before);
}

// At this range the usual setting reaches few of the others, and the furthest one reaches more.
TEST_F(Losses, TT05_TheTeamChangesTogetherWhenMessagesGetLost) {
    Create(8);
    team->Advance(600);
    team->net.SetRange(600);
    team->net.SetFading(6);
    ASSERT_LE(Until([&] { return !AllUse(kUsualSetting); }, 3000), 1500);
    EXPECT_LE(Until([&] { return AllUse(Device(8).Setting()); }, 300), 250);
    EXPECT_GT(Device(1).Setting(), kUsualSetting);
    team->Advance(1800);
    const std::uint8_t setting = Device(1).Setting();
    EXPECT_TRUE(AllUse(setting));
    for (std::size_t number = 1; number <= 8; ++number) {
        ExpectWithinLimits(number);
    }
}

TEST_F(Losses, TT05_ANewSettingStartsForEveryoneAtTheSameMoment) {
    Create(8);
    team->Advance(600);
    team->net.SetLoss(0.45);
    std::uint64_t first = 0;
    std::uint64_t last = 0;
    team->on_tick = [&] {
        if (first == 0 && !AllUse(kUsualSetting)) {
            first = team->net.Now();
        }
        if (first != 0 && last == 0 && AllUse(kStrongSetting)) {
            last = team->net.Now();
        }
    };
    team->Advance(900);
    ASSERT_GT(first, 0U);
    ASSERT_GT(last, 0U);
    EXPECT_LE(last - first, kSecond);
    const std::uint64_t phase = first % SlotClock::kAllRounds;
    EXPECT_NEAR(static_cast<double>(phase),
                static_cast<double>(Team::kCommonRounds * SlotClock::kCycle), 1e6);
}

// The losses from before the change say nothing about the new setting.
TEST_F(Losses, TT05_OneChangeIsEnoughWhenItHelps) {
    Create(8);
    team->Advance(600);
    team->net.SetLoss(0.45);
    ASSERT_LE(Until([&] { return AllUse(kStrongSetting); }, 3000), 1500);
    team->net.SetLoss(0);
    team->Advance(900);
    EXPECT_TRUE(AllUse(kStrongSetting));
}

// Number 1 stands between the two others and hears both. They hear each other badly, and say so.
TEST_F(Losses, TT05_TheTeamDoesNotGoBackWhileAnyTwoMissEachOther) {
    Create(3);
    StandAll();
    Member(2).walk.StartAt(0);
    Member(1).walk.StartAt(100);
    Member(3).walk.StartAt(200);
    team->Advance(1);
    const Place a = Member(2).walk.TruePlace();
    const Place b = Member(3).walk.TruePlace();
    team->net.SetRange(0.546 * std::hypot(a.east - b.east, a.north - b.north));
    team->net.SetFading(6);
    ASSERT_LE(Until([&] { return AllUse(kFarSetting); }, 3 * kHour), 2 * kHour);
    bool stays = true;
    team->on_tick = [&] { stays = stays && AllUse(kFarSetting); };
    team->Advance(4 * kHour);
    EXPECT_TRUE(stays);
}

// The limit of TT-05. The device is out of reach while the others change, at many moments.
TEST_F(Losses, TT05_ADeviceThatMissedTheChangeIsBackWithinTenMinutes) {
    Create(5);
    team->Advance(600);
    Blocked(3, true);
    team->net.SetLoss(0.45);
    ASSERT_LE(Until([&] { return AllHaveMoreReach(3); }, 3000), 1500);
    team->net.SetLoss(0);
    ASSERT_EQ(Device(3).Setting(), kUsualSetting);
    team->Advance(77);
    Blocked(3, false);
    const double seconds = Until(
        [&] {
            return Device(3).Setting() == Device(1).Setting() &&
                   Device(3).Row(2).heard_ago < 60 && Device(1).Row(3).heard_ago < 60;
        },
        1000);
    EXPECT_LE(seconds, 600);
    team->Advance(120);
    EXPECT_LE(Device(4).Row(3).heard_ago, 60U);
}

TEST_F(Losses, TT05_BackWithinTenMinutesAtAnyMomentAndWithLosses) {
    int late = 0;
    constexpr int kAttempts = 24;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        NewTeam(static_cast<std::uint32_t>(attempt + 1));
        Create(3, static_cast<std::uint32_t>(attempt + 1));
        team->Advance(500);
        Blocked(2, true);
        team->net.SetLoss(0.5);
        ASSERT_LE(Until([&] { return AllHaveMoreReach(2); }, 4000), 4000);
        team->net.SetLoss(0.3);
        team->Advance(attempt * 10);
        Blocked(2, false);
        late += Until([&] { return Device(2).Setting() == Device(1).Setting(); }, 700) > 600;
    }
    EXPECT_EQ(late, 0);
}

TEST_F(Losses, TT05_ARestartedDeviceFindsTheSettingOfTheTeam) {
    Create(4);
    team->Advance(600);
    team->net.SetLoss(0.45);
    ASSERT_LE(Until([&] { return AllHaveMoreReach(); }, 3000), 1500);
    team->net.SetLoss(0);
    Member(2).SwitchOff();
    team->Advance(100);
    ASSERT_TRUE(Member(2).SwitchOn());
    EXPECT_EQ(Device(2).Setting(), kUsualSetting);
    EXPECT_LE(Until([&] { return Device(2).Setting() == Device(1).Setting(); }, 700), 300);
    EXPECT_GT(Device(1).Setting(), kUsualSetting) << "it must not pull the others back";
}

// It can't tell which round it is, so it waits at the setting where all come by.
TEST_F(Losses, TT05_ADeviceWithoutTimeFindsATeamOnAnySetting) {
    Create(4);
    Member(2).walk.BlockGps(true);
    Member(2).SwitchOff();
    team->Advance(600);
    team->net.SetLoss(0.45);
    ASSERT_LE(Until([&] { return AllHaveMoreReach(2); }, 3000), 1500);
    team->net.SetLoss(0);
    team->Advance(50);
    ASSERT_TRUE(Member(2).SwitchOn());
    EXPECT_LE(Until([&] { return Device(1).Row(2).was_heard && Device(1).Row(2).heard_ago < 5; },
                    700),
              600);
    team->Advance(300);
    EXPECT_EQ(Device(2).Setting(), Device(1).Setting());
}

TEST_F(Losses, TT05_TheTeamGoesBackWhenItIsCloseTogetherAgain) {
    Create(4);
    team->Advance(600);
    team->net.SetLoss(0.45);
    ASSERT_LE(Until([&] { return AllHaveMoreReach(); }, 3000), 1500);
    team->net.SetLoss(0);
    EXPECT_LE(Until([&] { return AllUse(kUsualSetting); }, 3 * kHour), 2 * kHour);
}

TEST_F(Losses, TT05_ACallArrivesInEverySetting) {
    for (const std::uint8_t setting : {kUsualSetting, kStrongSetting, kFarSetting}) {
        NewTeam(1);
        Create(3);
        for (const auto& member : team->members) {
            member->Team().KeepSetting(setting);
        }
        team->Advance(600);
        HoldSos(2);
        EXPECT_LE(Until([&] { return Device(2).Sos() == SosState::kConfirmed; }, 60), 22)
            << "setting " << int{setting};
        EXPECT_EQ(Collisions(), 0U);
        team->Advance(3600);
        ExpectWithinLimits(1);
        ExpectWithinLimits(2);
    }
}

// Someone far away is out of reach of the usual setting. The common rounds still bring the call.
TEST_F(Losses, TT05_ACallFromFurtherAwayArrivesInTheCommonRounds) {
    Create(2);
    team->Advance(600);
    Member(1).walk.SetStanding(true);
    Member(2).walk.SetStanding(true);
    team->Advance(1);
    const Place a = Member(1).walk.TruePlace();
    const Place b = Member(2).walk.TruePlace();
    team->net.SetRange(std::hypot(a.east - b.east, a.north - b.north) / 1.8);
    HoldSos(2);
    EXPECT_LE(Until([&] { return Device(2).Sos() == SosState::kConfirmed; }, 600), 270);
}

// TT-07

class SharingByRadio : public Losses {
protected:
    void Store(std::size_t size) {
        route.resize(size);
        for (std::size_t i = 0; i < size; ++i) {
            route[i] = static_cast<std::uint8_t>(i * 31 + i / 7);
        }
        ASSERT_EQ(store.Mount(), SafeStore::Status::kOk);
        ASSERT_EQ(store.Begin(size, Crc32(route.data(), size)), SafeStore::Status::kOk);
        ASSERT_EQ(store.Add(route.data(), size), SafeStore::Status::kOk);
        ASSERT_EQ(store.Check(), SafeStore::Status::kOk);
        ASSERT_EQ(store.Commit(), SafeStore::Status::kOk);
    }
    bool HasRoute(std::size_t number) {
        std::vector<std::uint8_t> got(route.size());
        return Device(number).Offered().IsComplete() &&
               Device(number).Offered().Read(0, got.data(), got.size()) == got.size() &&
               got == route;
    }

    SimulatedFlash flash{18 * device_kit::kSectorSize, 1};
    SafeStore store{flash};
    std::vector<std::uint8_t> route;
};

TEST_F(SharingByRadio, TT07_CompleteAfterLosingAFifthOfThePieces) {
    Create(3);
    Store(3000);
    team->Advance(600);
    team->net.SetLoss(0.2);
    ASSERT_TRUE(Device(2).ShareRoute(store, 1));
    EXPECT_LE(Until([&] { return HasRoute(1); }, 900), 400);
    EXPECT_EQ(Device(1).Offered().From(), 2);
    EXPECT_EQ(Device(3).Offered().From(), 0) << "it is not for number 3";
    Until([&] { return !Device(2).Sharing().IsSending(); }, 900);
    EXPECT_FALSE(Device(2).Sharing().IsSending());
}

TEST_F(SharingByRadio, TT07_ARouteForEveryoneReachesAllOfThem) {
    Create(8);
    Store(10'000);
    team->Advance(600);
    team->net.SetLoss(0.2);
    ASSERT_TRUE(Device(2).ShareRoute(store, kEveryone));
    team->Advance(1200);
    for (const std::size_t number : {1U, 3U, 4U, 5U, 6U, 7U, 8U}) {
        EXPECT_TRUE(HasRoute(number)) << number;
    }
    ExpectWithinLimits(2);
}

// The positions keep their own turns and airtime.
TEST_F(SharingByRadio, TT07_PositionsAndCallsGoOnMeanwhile) {
    Create(4);
    Store(10'000);
    team->Advance(600);
    const std::uint64_t start = team->net.Now();
    ASSERT_TRUE(Device(2).ShareRoute(store, kEveryone));
    team->Advance(200);
    HoldSos(2);
    EXPECT_LE(Until([&] { return Device(2).Sos() == SosState::kConfirmed; }, 60), 22);
    team->Advance(800);
    EXPECT_EQ(Collisions(), 0U);
    for (std::uint8_t other = 3; other <= 4; ++other) {
        EXPECT_EQ(Device(2).Row(other).missing, 0U);
    }
    EXPECT_LE(Device(1).Row(2).heard_ago, 61U);
    EXPECT_GE(team->net.Now() - start, 1000 * kSecond);
    EXPECT_TRUE(HasRoute(3));
}

// Shortly after power-on little airtime is saved. Calls go first, in every round.
TEST_F(SharingByRadio, TT07_PiecesLeaveAirtimeForCalls) {
    Create(2);
    Store(10'000);
    Device(1).KeepSetting(kFarSetting);
    Device(2).KeepSetting(kFarSetting);
    team->Advance(100);
    Blocked(1, true);
    ASSERT_TRUE(Device(2).ShareRoute(store, 1));
    HoldSos(2);
    team->Advance(12);
    const std::uint64_t start = team->net.Now();
    std::uint64_t last = start;
    std::uint64_t longest = 0;
    std::size_t seen = team->net.Transmissions().size();
    team->on_tick = [&] {
        for (; seen < team->net.Transmissions().size(); ++seen) {
            const SimulatedNet::Transmission& one = team->net.Transmissions()[seen];
            if (one.from == 1 && one.message.size == kTeamMessageSize) {
                longest = std::max(longest, one.start - last);
                last = one.start;
            }
        }
    };
    team->Advance(2000);
    EXPECT_LE(longest, 11 * kSecond);
    EXPECT_GT(Device(2).Sharing().Sent(), 0U);
    // Three quarters of 10%, so that no hour can go over it.
    EXPECT_LE(static_cast<double>(team->net.BusiestHour(1, Band::kStrong)),
              0.075 * static_cast<double>(team->net.Now()));
}

TEST_F(SharingByRadio, TT07_ThePiecesCountInTheAirtime) {
    Create(3);
    Store(10'000);
    for (std::size_t number = 1; number <= 3; ++number) {
        Device(number).KeepSetting(kStrongSetting);
    }
    team->Advance(600);
    ASSERT_TRUE(Device(2).ShareRoute(store, 1));
    team->Advance(600);
    const auto pieces = static_cast<std::uint32_t>(Device(2).Sharing().Sent());
    ASSERT_GE(pieces, 50U);
    // Number 3 sends as many positions, and no pieces.
    EXPECT_GE(Device(3).SavedAirtime(), Device(2).SavedAirtime() + pieces * 290'000U);
}

TEST_F(SharingByRadio, TT07_TwoWhoShareTakeTurns) {
    Create(4);
    Store(1500);
    team->Advance(600);
    ASSERT_TRUE(Device(2).ShareRoute(store, 1));
    ASSERT_TRUE(Device(3).ShareRoute(store, 4));
    team->Advance(900);
    EXPECT_TRUE(HasRoute(1));
    EXPECT_TRUE(HasRoute(4));
    EXPECT_EQ(Collisions(), 0U);
}

TEST_F(SharingByRadio, TT07_WithoutATeammateOrRouteNothingIsSent) {
    Create(2);
    ASSERT_EQ(store.Mount(), SafeStore::Status::kOk);
    EXPECT_FALSE(Device(2).ShareRoute(store, 1)) << "no route";
    Store(500);
    EXPECT_FALSE(Device(2).ShareRoute(store, 2)) << "itself";
    EXPECT_FALSE(Device(2).ShareRoute(store, 3)) << "nobody has this number";
    EXPECT_TRUE(Device(2).ShareRoute(store, 1));
}

}  // namespace
