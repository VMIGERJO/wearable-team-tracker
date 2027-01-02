// A simulated tracker at the end of a simulated USB cable (TT-13). It opens a pseudo-terminal, which
// other programs on the computer see as a serial port, and prints its name. The Python tool is
// tested against it.
//
// Usage: usb_device <seconds to walk first> [<bytes after which the cable is pulled, each time>]
//                   [team | estimate]
// With `team` it has walked with two teammates (TT-01). With `estimate` it has a compass and a
// motion sensor, and GPS stopped halfway (TT-10).
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <memory>

#include <string>

#include "device_kit/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_team.hpp"
#include "simulated_walk.hpp"
#include "team_tracker/exchange.hpp"

using namespace team_tracker;

namespace {

// Not part of C++17 itself, and every system has it under this name.
int OpenTerminal() {
    const int terminal = posix_openpt(O_RDWR | O_NOCTTY);
    if (terminal < 0 || grantpt(terminal) != 0 || unlockpt(terminal) != 0) {
        std::perror("no pseudo-terminal");
        std::exit(1);
    }
    termios settings{};
    tcgetattr(terminal, &settings);
    cfmakeraw(&settings);
    tcsetattr(terminal, TCSANOW, &settings);
    return terminal;
}

// What is sent after the pull is lost, in both directions, until half a second has passed.
class Terminal : public UsbLink {
public:
    explicit Terminal(std::size_t pull_after)
        : terminal_(OpenTerminal()),
          // Keeps the terminal usable while no program has it open.
          kept_open_(open(ptsname(terminal_), O_RDWR | O_NOCTTY)),
          pull_after_(pull_after),
          left_(pull_after) {}
    ~Terminal() override {
        close(kept_open_);
        close(terminal_);
    }
    const char* Name() const { return ptsname(terminal_); }

    void Wait(int milliseconds) {
        pollfd wanted{terminal_, POLLIN, 0};
        ::poll(&wanted, 1, milliseconds);
    }
    std::size_t Read(std::uint8_t* data, std::size_t max) override {
        pollfd wanted{terminal_, POLLIN, 0};
        if (::poll(&wanted, 1, 0) <= 0) {
            return 0;
        }
        const ssize_t count = ::read(terminal_, data, max);
        return count > 0 ? Carried(static_cast<std::size_t>(count)) : 0;
    }
    bool Write(const std::uint8_t* data, std::size_t size) override {
        size = Carried(size);
        while (size > 0) {
            const ssize_t count = ::write(terminal_, data, size);
            if (count <= 0) {
                return false;
            }
            data += count;
            size -= static_cast<std::size_t>(count);
        }
        return true;
    }

private:
    std::size_t Carried(std::size_t size) {
        if (pull_after_ == 0 || size < left_) {
            left_ -= pull_after_ == 0 ? 0 : size;
            return size;
        }
        const std::size_t carried = left_;
        left_ = pull_after_;
        std::fprintf(stderr, "cable pulled\n");
        usleep(500000);
        tcflush(terminal_, TCIOFLUSH);
        return carried;
    }

    int terminal_;
    int kept_open_;
    std::size_t pull_after_;
    std::size_t left_;
};

}  // namespace

int main(int count, char** arguments) {
    const int seconds = count > 1 ? std::atoi(arguments[1]) : 600;
    const int pull_after = count > 2 ? std::atoi(arguments[2]) : 0;
    constexpr std::uint64_t kDevice = 0x7A000001;  // invented

    SimulatedFlash log(128 * device_kit::kSectorSize, 1);
    SimulatedFlash numbers(2 * device_kit::kSectorSize, 2);
    SimulatedFlash route_flash(18 * device_kit::kSectorSize, 3);
    SimulatedTeam team(1);
    const bool has_team = count > 3 && std::string(arguments[3]) == "team";
    const bool has_estimate = count > 3 && std::string(arguments[3]) == "estimate";
    device_kit::RadioKey key{1, 2, 3};
    for (std::uint8_t i = 0; i < 3; ++i) {
        team.members.push_back(std::make_unique<SimulatedMember>(
            team.net, team.net.AddRadio(), 1 + i, Parts{true, false, false, true, true, true},
            HostSha256, device_kit::PsaAes256Gcm()));
        SimulatedMember& member = *team.members.back();
        member.walk.StartAt(200.0 * i);
        const auto setup =
            SetupMessage(static_cast<std::uint8_t>(i + 1), key, {"Anna", "Bram", "Cleo"});
        if (!member.SwitchOn() || (has_team && member.Team().SetUp(setup.data(), setup.size()) !=
                                                   Team::SetupStatus::kOk)) {
            return 1;
        }
    }
    SimulatedWalk& walk = team.members[0]->walk;
    SimulatedGps gps(walk);
    SimulatedClock clock(walk);
    TrackerDevices devices{clock, log};
    devices.gps = &gps;
    SimulatedMotion motion(walk);
    SimulatedCompass compass(walk);
    if (has_estimate) {
        devices.motion = &motion;
        devices.compass = &compass;
    }
    devices.numbers = &numbers;
    Tracker tracker(devices, HostSha256, kDevice);
    team.members[0]->heard = &tracker;
    if (!team.members[0]->SwitchOn()) {
        return 1;
    }
    const auto guide = std::make_unique<Guide>();
    SafeStore routes(route_flash);
    Terminal terminal(static_cast<std::size_t>(pull_after));
    Exchange exchange(terminal, tracker, *guide, routes, kDevice, &team.members[0]->Team());
    if (tracker.Boot() != RecordStatus::kOk) {
        return 1;
    }
    exchange.Boot();
    for (int second = 0; second < seconds; ++second) {
        if (has_estimate) {
            // Without the team, which would take the samples of the motion sensor.
            walk.BlockGps(second >= seconds / 2);
            walk.AdvanceSecond();
        } else {
            team.Advance(1);
        }
        tracker.Second();
    }
    std::printf("%s\n", terminal.Name());
    std::fflush(stdout);
    // The walk stands still from here on.
    while (true) {
        terminal.Wait(1000);
        exchange.Poll(clock.Uptime());
    }
}
