#include "echo_lite.hpp"

#include "board.hpp"

using namespace team_tracker;

EchoLite::EchoLite(const Wires& wires)
    : wires_(wires),
      screen_(wires.paper, wires.delay, wires.clock),
      gps_(wires.gps, wires.clock),
      radio_(wires.radio, kRadio, wires.clock),
      button_(wires.button) {}

void EchoLite::Begin(device_kit::Sha256 sha256, const device_kit::Aes256Gcm& cipher,
                     std::uint64_t id) {
    const bool has_screen = screen_.Begin();
    radio_.Begin();
    for (std::uint32_t waited = 0; waited < kGpsStartsWithin && !gps_.Answers(); waited += kStep) {
        wires_.delay.WaitMs(kStep);
        gps_.Poll();
    }
    gps_.Begin();
    const bool has_gps = gps_.Answers();
    WearableDevices devices{gps_, wires_.clock, wires_.flash, radio_};
    devices.screen = has_screen ? &screen_ : nullptr;
    devices.buttons = &button_;
    devices.gps = has_gps ? &gps_ : nullptr;
    devices.pulse = has_gps ? &gps_ : nullptr;
    devices.usb = &wires_.usb;
    devices.battery = &wires_.battery;
    device_.emplace(devices, board::kParts, sha256, cipher, id);
    device_->Boot();
}

void EchoLite::Step() {
    gps_.Poll();
    device_->Step();
}
