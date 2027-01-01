#pragma once

// Everything the logic needs from a board. Each board has its own folder that fills these in, and
// the simulator fills them in on a laptop. The radio and the storage have the same kind of
// interface in device-kit: device_kit::Radio and device_kit::FlashDevice.

#include <cstddef>
#include <cstdint>

#include "team_tracker/position.hpp"

namespace team_tracker {

// What every interface below shares: it is used through a reference and never copied.
class Device {
public:
    Device() = default;
    virtual ~Device() = default;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
};

struct Fix {
    Position position;
    std::uint8_t satellites = 0;
};

class PositionSource : public Device {
public:
    // The newest position. Returns false when the receiver has none.
    virtual bool Read(Fix& fix) = 0;
};

// In thousandths of g, the acceleration by gravity. Lying still, the three together make 1,000.
struct Acceleration {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t z = 0;
};

class MotionSensor : public Device {
public:
    static constexpr int kSamplesPerSecond = 50;

    // Takes the samples since the last call, oldest first, and returns how many. The sensor chips
    // keep a few seconds of them, so the processor can sleep in between.
    virtual std::size_t Read(Acceleration* samples, std::size_t max) = 0;
};

class Compass : public Device {
public:
    // Hundredths of a degree from magnetic north, clockwise, from 0 to 35,999. Returns false when
    // there is no measurement.
    virtual bool Read(std::uint16_t& heading) = 0;
};

class Clock : public Device {
public:
    // Seconds since the power came on.
    virtual std::uint32_t Uptime() = 0;
    // Seconds since 1970, in UTC. Returns false until the clock was set, for example by GPS.
    virtual bool Now(std::uint32_t& seconds) = 0;
};

// The moment at which a second of world time began. GPS receivers give a pulse for this.
struct Pulse {
    std::uint64_t at = 0;  // microseconds since power-on, on the clock of device_kit::Clock
    std::uint32_t unix_seconds = 0;
};

class SecondPulse : public Device {
public:
    // The newest pulse. Returns false when GPS has no time now.
    virtual bool Read(Pulse& pulse) = 0;
};

class Screen : public Device {
public:
    virtual int Width() const = 0;
    virtual int Height() const = 0;
    virtual void SetDot(int x, int y, bool dark) = 0;
    // Shows the dots that were set. An e-paper screen takes a second or more for this.
    virtual bool Refresh() = 0;
};

enum class Button : std::uint8_t { kSelect, kSos };

class Buttons : public Device {
public:
    virtual bool IsDown(Button button) = 0;
};

// A serial connection over the USB cable.
class UsbLink : public Device {
public:
    virtual std::size_t Read(std::uint8_t* data, std::size_t max) = 0;
    // Returns false when nobody listens.
    virtual bool Write(const std::uint8_t* data, std::size_t size) = 0;
};

class Battery : public Device {
public:
    // Returns false when there is no measurement.
    virtual bool ReadMillivolts(std::uint16_t& millivolts) = 0;
};

}  // namespace team_tracker
