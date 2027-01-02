#pragma once

// Simulated devices that share one net. Number 1 has the parts of the board under test. The others
// are the full version.
#include "team_tracker/team.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>

#include "board.hpp"
#include "device_kit/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_team.hpp"

using namespace team_tracker;

inline constexpr std::uint64_t kSecond = SimulatedTeam::kSecond;
inline constexpr std::uint64_t kMinute = 60 * kSecond;
inline constexpr Parts kFull{true, true, true, true, true, true};
// Without GPS this one has only its last position.
inline constexpr Parts kNoCompass{true, true, false, true, true, true};
inline constexpr double kHour = 3600;

// A board without GPS hears someone who stands still only when all use the same setting, which is
// every four minutes.
inline constexpr double kToBeHeard = board::kParts.gps ? 120 : 300;

inline const std::vector<std::string> kNames{"Anna", "Bram", "Cleo",  "Daan", "Elif",
                                      "Finn", "Gita", "Hugo", "Iris"};

class TeamOf : public ::testing::Test {
protected:
    void Create(std::size_t count, std::uint32_t seed = 1) {
        names.assign(kNames.begin(), kNames.begin() + static_cast<std::ptrdiff_t>(count));
        for (std::size_t i = 0; i < key.size(); ++i) {
            key[i] = static_cast<std::uint8_t>(i * 7 + 3);
        }
        for (std::size_t i = 0; i < count; ++i) {
            team->members.push_back(std::make_unique<SimulatedMember>(
                team->net, team->net.AddRadio(), seed * 100 + static_cast<std::uint32_t>(i),
                i == 0 ? board::kParts : others_parts, HostSha256, device_kit::PsaAes256Gcm()));
            SimulatedMember& member = *team->members.back();
            member.walk.StartAt(static_cast<double>(i) * 250);
            // Crystals in these boards are at most 10 to 20 millionths off.
            member.crystal_error = (i % 2 == 0 ? 1 : -1) * 20e-6;
            ASSERT_TRUE(member.SwitchOn());
            const auto setup = SetupMessage(static_cast<std::uint8_t>(i + 1), key, names);
            ASSERT_EQ(member.Team().SetUp(setup.data(), setup.size()), Team::SetupStatus::kOk);
        }
        if (!board::kParts.gps) {
            Stand(1);  // it has a fixed place
        }
    }
    SimulatedMember& Member(std::size_t number) { return *team->members.at(number - 1); }
    Team& Device(std::size_t number) { return Member(number).Team(); }
    void Stand(std::size_t number) { Member(number).walk.SetStanding(true); }
    void StandAll() {
        for (const auto& member : team->members) {
            member->walk.SetStanding(true);
        }
    }
    void HoldSos(std::size_t number, double seconds = 3.2) {
        Member(number).is_sos_down = true;
        team->Advance(seconds);
        Member(number).is_sos_down = false;
    }
    std::size_t SentBy(std::size_t number) {
        const auto& all = team->net.Transmissions();
        return static_cast<std::size_t>(std::count_if(
            all.begin(), all.end(), [&](const auto& one) { return one.from == number - 1; }));
    }
    const SimulatedNet::Transmission& LastOf(std::size_t number) {
        const auto& all = team->net.Transmissions();
        return *std::find_if(all.rbegin(), all.rend(),
                             [&](const auto& one) { return one.from == number - 1; });
    }
    // Returns the seconds until it is so, or more than `most`.
    double Until(const std::function<bool()>& is_so, double most) {
        double seconds = 0;
        while (!is_so() && seconds <= most) {
            team->Advance(0.05);
            seconds += 0.05;
        }
        return seconds;
    }
    // 1% of an hour in the usual band, and 10% in the other.
    void ExpectWithinLimits(std::size_t number) {
        EXPECT_LE(team->net.BusiestHour(number - 1, Band::kUsual), 36 * kSecond);
        EXPECT_LE(team->net.BusiestHour(number - 1, Band::kStrong), 360 * kSecond);
    }
    std::size_t Collisions() {
        return team->net.Count(SimulatedNet::Fate::kCollided) +
               team->net.Count(SimulatedNet::Fate::kBusy);
    }

    // The members point to the net, so they go first.
    void NewTeam(std::uint32_t seed) {
        team = std::make_unique<SimulatedTeam>(seed);
    }

    std::unique_ptr<SimulatedTeam> team = std::make_unique<SimulatedTeam>(1);
    std::vector<std::string> names;
    Parts others_parts = kFull;
    device_kit::RadioKey key;
};
