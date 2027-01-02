#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <vector>

#include "team_tracker/devices.hpp"

using Bytes = std::vector<std::uint8_t>;

// A cable that can be pulled at any byte. What was on its way is then gone.
class SimulatedCable : public team_tracker::UsbLink {
public:
    std::size_t Read(std::uint8_t* data, std::size_t max) override {
        std::size_t count = 0;
        for (; count < max && !to_device.empty(); ++count) {
            data[count] = to_device.front();
            to_device.pop_front();
        }
        return count;
    }
    bool Write(const std::uint8_t* data, std::size_t size) override {
        for (std::size_t i = 0; i < size; ++i) {
            Carry(to_computer, data[i]);
        }
        return !IsOut();
    }
    void Send(const Bytes& bytes) {
        for (const std::uint8_t byte : bytes) {
            Carry(to_device, byte);
        }
    }

    void PullAfter(std::size_t bytes) { left_ = bytes; }
    bool IsOut() const { return left_ == 0; }
    void PlugIn() {
        left_ = kForever;
        to_computer.clear();
    }

    std::deque<std::uint8_t> to_device;
    std::deque<std::uint8_t> to_computer;

private:
    static constexpr std::size_t kForever = std::numeric_limits<std::size_t>::max();

    void Carry(std::deque<std::uint8_t>& way, std::uint8_t byte) {
        if (left_ == 0) {
            return;
        }
        if (left_ != kForever) {
            --left_;
        }
        way.push_back(byte);
    }
    std::size_t left_ = kForever;
};
