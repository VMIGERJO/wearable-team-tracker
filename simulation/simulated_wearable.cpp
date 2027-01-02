#include "simulated_wearable.hpp"

using namespace team_tracker;

class SimulatedWearable::Parts : public device_kit::Clock,
                                 public SecondPulse,
                                 public Buttons,
                                 public Battery {
public:
    explicit Parts(SimulatedWearable& device)
        : gps(device.walk), motion(device.walk), clock(device.walk), device_(device) {}

    std::uint64_t NowMicros() override { return device_.team_.net.Now() - device_.power_on_; }
    bool Read(Pulse& pulse) override {
        const std::uint64_t now = device_.team_.net.Now();
        const std::uint64_t second = now / SimulatedTeam::kSecond;
        const std::uint64_t moment = second * SimulatedTeam::kSecond;
        if (!device_.walk.HasFix() || moment < device_.power_on_) {
            return false;
        }
        pulse.at = moment - device_.power_on_;
        pulse.unix_seconds = SimulatedClock::kStartOfWalk + static_cast<std::uint32_t>(second);
        return true;
    }
    bool IsDown(Button button) override {
        return device_.has_one_button  ? device_.select_down || device_.sos_down
               : button == Button::kSos ? device_.sos_down
                                        : device_.select_down;
    }
    bool ReadMillivolts(std::uint16_t& millivolts) override {
        millivolts = device_.millivolts;
        return true;
    }

    SimulatedGps gps;
    SimulatedMotion motion;
    SimulatedClock clock;

private:
    SimulatedWearable& device_;
};

SimulatedWearable::SimulatedWearable(SimulatedTeam& team, const team_tracker::Parts& parts,
                                     int width, int height, bool is_paper, device_kit::Sha256 sha256,
                                     const device_kit::Aes256Gcm& cipher, std::uint32_t seed)
    : walk(seed),
      flash(256 * device_kit::kSectorSize, seed),
      screen(width, height, is_paper),
      radio(team.net, team.net.AddRadio()),
      team_(team),
      parts_(parts),
      sha256_(sha256),
      cipher_(cipher),
      hardware_(std::make_shared<Parts>(*this)) {
    team_.on_tick = [this] { Tick(); };
}

void SimulatedWearable::PowerOn() {
    device_.reset();
    flash.RestorePower();
    walk.RestartGps();
    walk.Samples().clear();
    power_on_ = team_.net.Now();
    hardware_->clock.PowerOn();
    WearableDevices devices{hardware_->clock, *hardware_, flash, radio};
    devices.screen = parts_.screen ? &screen : nullptr;
    devices.buttons = parts_.sos_button ? &*hardware_ : nullptr;
    devices.gps = parts_.gps && !broken.gps ? &hardware_->gps : nullptr;
    devices.pulse = parts_.gps && !broken.gps ? &*hardware_ : nullptr;
    devices.motion = parts_.motion_sensor && !broken.motion ? &hardware_->motion : nullptr;
    devices.magnetic = parts_.compass && !broken.magnetic ? &magnetic : nullptr;
    devices.battery = &*hardware_;
    device_ = std::make_unique<Wearable>(devices, parts_, sha256_, cipher_, 0x7A000001);
    device_->Boot();
}

void SimulatedWearable::Tick() {
    if (team_.net.Now() % SimulatedTeam::kSecond == 0) {
        walk.AdvanceSecond();
        team_.net.Move(0, walk.TruePlace());
    }
    screen.Tick();
    if (device_) {
        device_->Step();
    }
}

void SimulatedWearable::Press(Button button, double seconds) {
    bool& is_down = button == Button::kSos ? sos_down : select_down;
    is_down = true;
    team_.Advance(seconds);
    is_down = false;
    team_.Advance(0.6);  // until it is drawn
}

void SimulatedWearable::Close() { Next(); }
