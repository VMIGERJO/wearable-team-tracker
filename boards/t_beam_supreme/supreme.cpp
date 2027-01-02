#include "supreme.hpp"

#include "board.hpp"

using namespace team_tracker;

namespace {

// Which regulator feeds what: 1 the screen and the magnetic sensor, 2 the motion sensor, 3 the
// radio, 4 GPS.
constexpr std::uint8_t kRails =
    Axp2101::kAldo1 | Axp2101::kAldo2 | Axp2101::kAldo3 | Axp2101::kAldo4;

// How both sensors are turned on the board is not in its documents. These say "as the screen", and
// have to be checked on a real board.
constexpr Mounting kMagneticMounting{};
constexpr Mounting kMotionMounting{};

// The screen answers at one of these. On the boards whose magnetic sensor has the first, it is the
// second.
constexpr std::uint8_t kScreen = 0x3C;
constexpr std::uint8_t kOtherScreen = 0x3D;

}  // namespace

Supreme::Supreme(const Wires& wires)
    : wires_(wires),
      power_(wires.power, wires.delay),
      magnetic_(wires.sensors, wires.delay, kMagneticMounting),
      motion_(wires.motion, wires.delay, kMotionMounting),
      gps_(wires.gps, wires.clock),
      radio_(wires.radio, kRadio, wires.clock),
      screen_(wires.sensors, kScreen),
      other_screen_(wires.sensors, kOtherScreen) {}

Supreme::Found Supreme::Start(bool restart) {
    Found found;
    found.power = power_.Begin(kRails, restart);
    found.magnetic = magnetic_.Begin();
    found.motion = motion_.Begin();
    if (magnetic_.Address() != kScreen && screen_.Begin()) {
        found.screen = &screen_;
    } else if (other_screen_.Begin()) {
        found.screen = &other_screen_;
    }
    radio_.Begin();
    for (std::uint32_t waited = 0; waited < kGpsStartsWithin && !gps_.Answers(); waited += kStep) {
        wires_.delay.WaitMs(kStep);
        gps_.Poll();
    }
    found.gps = gps_.Answers();
    gps_.Begin();
    return found;
}

void Supreme::Begin(device_kit::Sha256 sha256, const device_kit::Aes256Gcm& cipher, std::uint64_t id) {
    Found found = Start(false);
    if (!found.All()) {
        // A chip that is stuck may come back after a moment without power.
        found = Start(true);
    }
    has_power_chip_ = found.power;
    has_motion_ = found.motion;
    WearableDevices devices{gps_, wires_.clock, wires_.flash, radio_};
    devices.screen = found.screen;
    devices.buttons = &buttons_;
    devices.gps = found.gps ? &gps_ : nullptr;
    devices.pulse = found.gps ? &gps_ : nullptr;
    devices.motion = found.motion ? &motion_ : nullptr;
    devices.magnetic = found.magnetic ? &magnetic_ : nullptr;
    devices.usb = &wires_.usb;
    devices.battery = found.power ? &power_ : nullptr;
    device_.emplace(devices, board::kParts, sha256, cipher, id);
    device_->Boot();
}

void Supreme::Step() {
    gps_.Poll();
    if (has_motion_) {
        motion_.Poll();
    }
    select_is_down_ = has_power_chip_ && power_.IsButtonDown();
    device_->Step();
}
