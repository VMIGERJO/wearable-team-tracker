#pragma once

#include <cstdint>

#include "device_kit/hash.hpp"
#include "device_kit/sealed_message.hpp"
#include "team_tracker/exchange.hpp"
#include "team_tracker/guide.hpp"
#include "team_tracker/pages.hpp"
#include "team_tracker/parts.hpp"
#include "team_tracker/storage.hpp"
#include "team_tracker/team.hpp"
#include "team_tracker/tilt_compass.hpp"
#include "team_tracker/tracker.hpp"

namespace team_tracker {

// What a board has, as its own folder fills it in. What the board does not have, or what did not
// answer at power-on, is null (TT-16).
struct WearableDevices {
    Clock& clock;
    device_kit::Clock& micros;
    device_kit::FlashDevice& flash;  // all of it goes through Storage
    TeamRadio& radio;
    Screen* screen = nullptr;
    Buttons* buttons = nullptr;
    PositionSource* gps = nullptr;
    SecondPulse* pulse = nullptr;
    MotionSensor* motion = nullptr;
    MagneticSensor* magnetic = nullptr;
    UsbLink* usb = nullptr;
    Battery* battery = nullptr;
};

// The whole device: everything that runs on every board with GPS and a screen. It is about 60 kB, so
// it belongs in a global and not on a stack.
class Wearable {
public:
    Wearable(const WearableDevices& devices, const Parts& parts, device_kit::Sha256 sha256,
             const device_kit::Aes256Gcm& cipher, std::uint64_t device_id);

    // Once after the power comes on. Each part that fails is left out, so the rest still starts.
    void Boot();
    // Call at least 20 times a second.
    void Step();

    Tracker& Track() { return tracker_; }
    Guide& Way() { return guide_; }
    Team& Mates() { return team_; }
    Exchange& Usb() { return exchange_; }
    Pages& Display() { return pages_; }
    SafeStore& Routes() { return routes_; }
    TiltCompass& Magnet() { return compass_; }
    RecordStatus Stored() const { return stored_; }

private:
    // For boards that lack a part that the code below can't do without.
    class NoScreen : public Screen {
    public:
        int Width() const override { return 128; }
        int Height() const override { return 64; }
        void SetDot(int, int, bool) override {}
        bool Refresh() override { return true; }
        bool IsBusy() override { return true; }
        bool IsPaper() const override { return true; }
        void Switch(bool) override {}
    };
    class NoUsb : public UsbLink {
    public:
        std::size_t Read(std::uint8_t*, std::size_t) override { return 0; }
        bool Write(const std::uint8_t*, std::size_t) override { return false; }
    };
    class NoMagnet : public MagneticSensor {
    public:
        bool Read(Magnetic&) override { return false; }
    };
    class NoMotion : public MotionSensor {
    public:
        std::size_t Read(Acceleration*, std::size_t) override { return 0; }
    };

    static FoundParts Find(const WearableDevices& devices, const Parts& parts);
    static bool HasCompass(const WearableDevices& devices) {
        return devices.magnetic != nullptr && devices.motion != nullptr;
    }

    NoScreen no_screen_;
    NoUsb no_usb_;
    NoMagnet no_magnet_;
    NoMotion no_motion_;
    WearableDevices devices_;
    Storage storage_;
    TiltCompass compass_;
    Tracker tracker_;
    Guide guide_;
    Team team_;
    SafeStore routes_;
    Exchange exchange_;
    Pages pages_;
    RecordStatus stored_ = RecordStatus::kOk;
    std::uint32_t second_ = 0;
};

}  // namespace team_tracker
