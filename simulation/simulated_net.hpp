#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "device_kit/lora.hpp"
#include "device_kit/radio.hpp"
#include "simulated_walk.hpp"

// The air between any number of radios, with one clock for all. A message is lost when the receiver
// is too far away, was sending itself, or hears two at once. Real radios sometimes still understand
// the stronger of two. Hills, houses and bodies are not in here, and the range is an assumption.
class SimulatedNet {
public:
    struct Transmission {
        std::size_t from;
        std::uint64_t start;
        std::uint64_t end;
        device_kit::Message message;
    };
    enum class Fate : std::uint8_t { kHeard, kTooFar, kBusy, kCollided, kLost };

    SimulatedNet(const device_kit::LoraSettings& lora, std::uint32_t seed)
        : lora_(lora), noise_(seed) {}

    // Returns the number of the new radio, from 0.
    std::size_t AddRadio();
    std::size_t Radios() const { return radios_.size(); }
    void Move(std::size_t radio, const Place& place) { radios_.at(radio).place = place; }
    void SetRange(double metres) { range_ = metres; }
    // Loses this share of all messages, from 0 to 1, for each receiver apart.
    void SetLoss(double loss) { loss_ = loss; }
    // Nothing comes in or out, as in a cellar.
    void Block(std::size_t radio, bool is_blocked) { radios_.at(radio).is_blocked = is_blocked; }
    bool IsBlocked(std::size_t radio) const { return radios_.at(radio).is_blocked; }

    // Microseconds since the start.
    std::uint64_t Now() const { return now_; }
    void Advance(std::uint64_t micros);

    // The message is out after its airtime. Time does not move here, so others can go on.
    bool Send(std::size_t radio, const device_kit::Message& message);
    bool Receive(std::size_t radio, device_kit::Message& message);
    // Someone else, close to everyone, sends this.
    void Intrude(const device_kit::Message& message);

    const std::vector<Transmission>& Transmissions() const { return sent_; }
    // What became of a transmission, for a radio. Tells it for the newest ones and in total.
    std::size_t Count(Fate fate) const { return fates_.at(static_cast<std::size_t>(fate)); }
    std::function<void(const Transmission&, std::size_t radio, Fate)> on_fate;
    // The most airtime that a radio used within any hour, in microseconds.
    std::uint64_t BusiestHour(std::size_t radio) const;
    // The longest time without a message of this radio, between two moments.
    std::uint64_t LongestSilence(std::size_t radio, std::uint64_t from, std::uint64_t to) const;

private:
    struct RadioState {
        Place place;
        bool is_blocked = false;
        std::optional<device_kit::Message> arrived;
    };
    bool Reaches(std::size_t from, std::size_t to) const;
    Fate FateOf(const Transmission& transmission, std::size_t radio);

    device_kit::LoraSettings lora_;
    Noise noise_;
    std::uint64_t now_ = 0;
    double range_ = 3000;
    double loss_ = 0;
    std::vector<RadioState> radios_;
    std::vector<Transmission> sent_;
    std::size_t done_ = 0;  // transmissions that have ended
    std::array<std::size_t, 5> fates_{};
};

// One radio of them, as the device sees it.
class NetRadio : public device_kit::Radio {
public:
    NetRadio(SimulatedNet& net, std::size_t number) : net_(net), number_(number) {}
    bool Send(const device_kit::Message& message) override {
        if (fail_sends > 0) {
            --fail_sends;
            return false;
        }
        return net_.Send(number_, message);
    }
    bool Receive(device_kit::Message& message, std::uint32_t) override {
        return net_.Receive(number_, message);
    }
    int fail_sends = 0;

private:
    SimulatedNet& net_;
    std::size_t number_;
};
