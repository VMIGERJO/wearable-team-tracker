// Compares a team that changes its radio setting with teams that keep one, on the same walks and
// under the same simulated conditions (TT-05, TT-06). Everything here is simulated, so the numbers
// say how the settings differ and not how far a real radio reaches.
//
// Usage: compare_settings [<name of one of the conditions>]
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "device_kit/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_team.hpp"

using namespace team_tracker;

namespace {

constexpr std::size_t kMembers = 8;
constexpr int kSeeds = 5;
constexpr int kHours = 4;
constexpr int kChanges = -1;  // the team decides

struct Result {
    double sent = 0;  // positions, for each receiver apart
    double direct = 0;
    double repaired = 0;
    double usual_seconds = 0;   // of airtime in an hour for one device, in each band
    double strong_seconds = 0;
    double joules = 0;          // radiated in an hour by one device
};

// `each_minute` changes the conditions.
void Run(int setting, std::uint32_t seed,
         const std::function<void(SimulatedNet&, int minute)>& each_minute, Result& sum) {
    SimulatedTeam team(seed);
    device_kit::RadioKey key{1, 2, 3};
    const std::vector<std::string> names{"1", "2", "3", "4", "5", "6", "7", "8"};
    for (std::size_t i = 0; i < kMembers; ++i) {
        team.members.push_back(std::make_unique<SimulatedMember>(
            team.net, team.net.AddRadio(), seed * 100 + static_cast<std::uint32_t>(i),
            Parts{true, true, true, true, true, true}, HostSha256, device_kit::PsaAes256Gcm()));
        SimulatedMember& member = *team.members.back();
        member.walk.StartAt(250.0 * static_cast<double>(i));
        member.walk.SetSpeed(1.0 + 0.1 * static_cast<double>(i % 4));
        member.crystal_error = (i % 2 == 0 ? 1 : -1) * 20e-6;
        const auto setup = SetupMessage(static_cast<std::uint8_t>(i + 1), key, names);
        member.SwitchOn();
        member.Team().SetUp(setup.data(), setup.size());
        if (setting != kChanges) {
            member.Team().KeepSetting(static_cast<std::uint8_t>(setting));
        }
    }
    for (int minute = 0; minute < 60 * kHours; ++minute) {
        each_minute(team.net, minute);
        team.Advance(60);
    }
    for (const auto& own : team.members) {
        for (std::uint8_t other = 1; other <= kMembers; ++other) {
            const TeamRow row = own->Team().Row(other);
            sum.sent += row.direct + row.repaired + row.missing;
            sum.direct += row.direct;
            sum.repaired += row.repaired;
        }
    }
    for (const SimulatedNet::Transmission& one : team.net.Transmissions()) {
        const double seconds = static_cast<double>(one.end - one.start) / 1e6;
        const double share = seconds / (1.0 * kSeeds * kMembers * kHours);
        (one.setting.band == Band::kUsual ? sum.usual_seconds : sum.strong_seconds) += share;
        sum.joules += share * std::pow(10, one.setting.power_dbm / 10.0) / 1000;
    }
}

}  // namespace

int main(int count, char** arguments) {
    struct Condition {
        const char* name;
        std::function<void(SimulatedNet&, int)> each_minute;
    };
    const auto close = [](SimulatedNet& net) { net.SetRange(3000); };
    const auto apart = [](SimulatedNet& net) { net.SetRange(400); };
    const std::vector<Condition> conditions{
        {"Everyone in reach", [&](SimulatedNet& net, int) { close(net); }},
        {"30% lost at random",
         [&](SimulatedNet& net, int) {
             close(net);
             net.SetLoss(0.3);
         }},
        {"Spread out",
         [&](SimulatedNet& net, int) {
             net.SetFading(6);
             apart(net);
         }},
        {"Spread out for one hour of four",
         [&](SimulatedNet& net, int minute) {
             net.SetFading(6);
             minute >= 60 && minute < 120 ? apart(net) : close(net);
         }},
    };
    std::printf("%d devices, %d hours, %d runs\n\n", static_cast<int>(kMembers), kHours, kSeeds);
    std::printf("| Conditions | Setting | Messages lost | Positions missing after repair | "
                "Airtime in the 1%% band | Airtime in the 10%% band | Radiated |\n");
    std::printf("| --- | --- | --- | --- | --- | --- | --- |\n");
    const std::vector<int> settings{0, 1, 2, kChanges};
    for (const Condition& condition : conditions) {
        if (count > 1 && std::string(arguments[1]) != condition.name) {
            continue;
        }
        for (const int setting : settings) {
            Result sum;
            for (std::uint32_t seed = 1; seed <= kSeeds; ++seed) {
                Run(setting, seed, condition.each_minute, sum);
            }
            const char* const names[] = {"Changes", "Usual", "Strong", "Far"};
            std::printf("| %s | %s | %.1f%% | %.1f%% | %.1f s/h | %.1f s/h | %.1f J/h |\n",
                        condition.name, names[setting + 1],
                        100 * (1 - sum.direct / sum.sent),
                        100 * (1 - (sum.direct + sum.repaired) / sum.sent), sum.usual_seconds,
                        sum.strong_seconds, sum.joules);
        }
    }
}
