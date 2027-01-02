// Draws the pages of the screen for docs/screen.md, as PBM pictures: the complete device on a
// simulated walk, on the screens of both boards. tools/screens.py turns them into one PNG.
//
// Usage: show_screens <folder>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "device_kit/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_wearable.hpp"

using namespace team_tracker;
using Page = Pages::Page;

namespace {

void Save(const SimulatedWearable& device, const std::string& file) {
    const SimulatedScreen& screen = device.screen;
    std::ofstream out(file + ".pbm");
    out << "P1\n" << screen.Width() << " " << screen.Height() << "\n";
    for (const bool dot : screen.Shown()) {
        out << (dot ? "1 " : "0 ");
    }
}

void ShowAll(const std::string& folder, const Parts& parts, int width, int height, bool is_paper) {
    SimulatedTeam team(1);
    SimulatedWearable device(team, parts, width, height, is_paper, HostSha256,
                             device_kit::PsaAes256Gcm());
    const device_kit::RadioKey key{1, 2, 3};
    const std::vector<std::string> names{"Anna", "Bram", "Cleo", "Daan", "Elif"};
    for (std::uint8_t i = 1; i < names.size(); ++i) {
        team.members.push_back(std::make_unique<SimulatedMember>(
            team.net, team.net.AddRadio(), 50U + i, Parts{true, true, true, true, true, true},
            HostSha256, device_kit::PsaAes256Gcm()));
        team.members.back()->walk.StartAt(260.0 * i);
        const auto setup = SetupMessage(static_cast<std::uint8_t>(i + 1), key, names);
        team.members.back()->SwitchOn();
        team.members.back()->Team().SetUp(setup.data(), setup.size());
    }
    const double settle = is_paper ? 5 : 1;
    const auto save = [&](const char* name) {
        team.Advance(settle);
        Save(device, folder + "/" + (is_paper ? "paper-" : "oled-") + name);
    };
    const auto go_to = [&](Page page) {
        team.Advance(40);
        device.Next();
        for (int i = 0; i < 14 && device.Device().Display().Current() != page; ++i) {
            device.Next();
        }
    };
    device.PowerOn();
    save("start");
    device.Close();
    const auto setup = SetupMessage(1, key, names);
    device.Device().Mates().SetUp(setup.data(), setup.size());
    std::ifstream file(std::string(SOURCE_FOLDER) + "/simulation/routes/loop.json");
    const std::string route{std::istreambuf_iterator<char>(file), {}};
    device.Device().Way().Load(route.data(), route.size());
    device.magnetic.is_turning = true;
    device.Device().Magnet().Begin();
    team.Advance(40);
    device.magnetic.is_turning = false;
    team.Advance(100);
    go_to(Page::kGuide);
    save("route");
    go_to(Page::kTeam);
    save("team");
    go_to(Page::kWalk);
    save("walk");
    go_to(Page::kStatus);
    save("status");
    team.members[2]->Team().Call();
    for (int i = 0; i < 90 && !device.screen.Shows("SOS Daan"); ++i) {
        team.Advance(1);
    }
    save("sos");
    device.Next();
    device.walk.Steer(device.walk.TrueDirection() + 90);
    for (int i = 0; i < 90 && !device.screen.Shows("OFF ROUTE"); ++i) {
        team.Advance(1);
    }
    save("off");
}

}  // namespace

int main(int count, char** arguments) {
    if (count != 2) {
        std::fprintf(stderr, "Usage: show_screens <folder>\n");
        return 1;
    }
    ShowAll(arguments[1], {true, true, true, true, true, true}, 128, 64, false);
    ShowAll(arguments[1], {true, false, false, true, true, true}, 176, 192, true);
    return 0;
}
