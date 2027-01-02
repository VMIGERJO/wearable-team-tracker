#include "team_tracker/wearable.hpp"

namespace team_tracker {
namespace {

PartState StateOf(bool is_on_board, bool answers) {
    return answers ? PartState::kWorks : is_on_board ? PartState::kBroken : PartState::kNotOnBoard;
}

}  // namespace

FoundParts Wearable::Find(const WearableDevices& devices, const Parts& parts) {
    FoundParts found;
    found.gps = StateOf(parts.gps, devices.gps != nullptr);
    found.motion = StateOf(parts.motion_sensor, devices.motion != nullptr);
    // A compass needs the motion sensor too, to know which way is up.
    found.compass = StateOf(parts.compass, HasCompass(devices));
    return found;
}

Wearable::Wearable(const WearableDevices& devices, const Parts& parts, device_kit::Sha256 sha256,
                   const device_kit::Aes256Gcm& cipher, std::uint64_t device_id)
    : devices_(devices),
      storage_(devices.flash),
      compass_(devices.magnetic != nullptr ? *devices.magnetic : no_magnet_,
               devices.motion != nullptr ? *devices.motion : no_motion_, storage_.compass,
               devices.micros),
      tracker_({devices.clock, storage_.track, devices.gps,
                devices.motion != nullptr ? &compass_ : nullptr,
                HasCompass(devices) ? &compass_ : nullptr, &storage_.numbers},
               sha256, device_id),
      team_({devices.micros, devices.radio, storage_.keys, storage_.memory, storage_.setup,
             devices.pulse, devices.buttons, &tracker_},
            sha256, cipher, device_id),
      routes_(storage_.route),
      exchange_(devices.usb != nullptr ? *devices.usb : no_usb_, tracker_, guide_, routes_, device_id,
                &team_),
      pages_({devices.screen != nullptr ? *devices.screen : no_screen_, devices.micros,
              devices.buttons, devices.battery, HasCompass(devices) ? &compass_ : nullptr},
             FunctionsOf(parts), Find(devices, parts), tracker_, guide_, team_, exchange_, routes_) {}

void Wearable::Boot() {
    compass_.Boot();
    stored_ = tracker_.Boot();
    team_.Boot();
    exchange_.Boot();
    pages_.Boot();
    second_ = devices_.clock.Uptime();
}

void Wearable::Step() {
    compass_.Poll();
    team_.Poll();
    const std::uint32_t now = devices_.clock.Uptime();
    if (now != second_) {
        second_ = now;
        const RecordStatus status = tracker_.Second();
        // In the seconds between two points nothing is stored, which says nothing.
        if (now % kSecondsPerPoint == 0) {
            stored_ = status;
        }
        guide_.Update(tracker_.Here(), now);
        team_.Here(tracker_.Here(), tracker_.Steps());
    }
    exchange_.Poll(now);
    pages_.Poll(stored_);
}

}  // namespace team_tracker
