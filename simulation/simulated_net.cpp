#include "simulated_net.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr std::uint64_t kHour = 3'600'000'000;
constexpr double kPerStep = 2.6;  // from the datasheet of the SX1262: 13 dB from factor 7 to 12
// In 125 kHz, with the noise of the receiver itself.
constexpr double kNoiseDbm = -118;
constexpr double kLeastToNoise = -12.5;  // for a spreading factor of 9
constexpr double kMostToNoise = 12;      // more than this the chip hardly reports
}

std::size_t SimulatedNet::AddRadio() {
    radios_.emplace_back();
    return radios_.size() - 1;
}

double SimulatedNet::Margin(const Transmission& transmission, std::size_t to) const {
    constexpr double kLossPerTenfold = 35;
    const RadioState& a = radios_.at(transmission.from);
    const RadioState& b = radios_.at(to);
    const double distance =
        std::max(1.0, std::hypot(a.place.east - b.place.east, a.place.north - b.place.north));
    const team_tracker::RadioSetting& usual = team_tracker::kRadioSettings[0];
    return transmission.setting.power_dbm - usual.power_dbm +
           kPerStep * (transmission.setting.lora.spreading_factor - usual.lora.spreading_factor) +
           kLossPerTenfold * std::log10(range_ / distance);
}

team_tracker::Signal SimulatedNet::SignalAt(const Transmission& transmission, std::size_t to,
                                            double fading) const {
    // A higher factor does not make the signal stronger. It makes do with less.
    const int steps = transmission.setting.lora.spreading_factor -
                      team_tracker::kRadioSettings[0].lora.spreading_factor;
    const double to_noise = kLeastToNoise + Margin(transmission, to) + fading - kPerStep * steps;
    team_tracker::Signal signal;
    signal.strength_dbm = static_cast<std::int16_t>(std::lround(std::max(kNoiseDbm + to_noise, -255.0)));
    signal.to_noise = static_cast<std::int8_t>(
        std::lround(4 * std::clamp(to_noise, -32.0, kMostToNoise)));
    return signal;
}

void SimulatedNet::Use(std::size_t radio, const team_tracker::RadioSetting& setting) {
    radios_.at(radio).setting = setting;
    radios_.at(radio).setting_since = now_;
}

bool SimulatedNet::Send(std::size_t radio, const device_kit::Message& message) {
    const team_tracker::RadioSetting& setting = radios_.at(radio).setting;
    in_the_air_.push_back(sent_.size());
    sent_.push_back({radio, now_, now_ + device_kit::AirtimeMicros(setting.lora, message.size),
                     message, setting});
    return true;
}

void SimulatedNet::Advance(std::uint64_t micros) {
    now_ += micros;
    const auto finish = [this](std::size_t number) {
        const Transmission& transmission = sent_[number];
        if (transmission.end > now_) {
            return false;
        }
        for (std::size_t radio = 0; radio < radios_.size(); ++radio) {
            if (radio == transmission.from) {
                continue;
            }
            double fading = 0;
            const Fate fate = FateOf(transmission, radio, fading);
            ++fates_.at(static_cast<std::size_t>(fate));
            if (fate == Fate::kHeard) {
                radios_[radio].arrived = transmission.message;
                radios_[radio].signal = SignalAt(transmission, radio, fading);
            }
            if (on_fate) {
                on_fate(transmission, radio, fate);
            }
        }
        return true;
    };
    in_the_air_.erase(std::remove_if(in_the_air_.begin(), in_the_air_.end(), finish),
                      in_the_air_.end());
}

SimulatedNet::Fate SimulatedNet::FateOf(const Transmission& transmission, std::size_t radio,
                                        double& fading) {
    const auto same = [](const team_tracker::RadioSetting& a, const team_tracker::RadioSetting& b) {
        return a.frequency_hz == b.frequency_hz &&
               a.lora.spreading_factor == b.lora.spreading_factor;
    };
    const RadioState& receiver = radios_.at(radio);
    const auto is_blocked = [this](std::size_t number) { return radios_.at(number).is_blocked; };
    if (is_blocked(radio) || is_blocked(transmission.from)) {
        return Fate::kTooFar;
    }
    if (!same(receiver.setting, transmission.setting) ||
        receiver.setting_since > transmission.start) {
        return Fate::kOtherSetting;
    }
    fading = fading_ > 0 ? fading_ * noise_.Normal() : 0;
    if (Margin(transmission, radio) + fading < 0) {
        return Fate::kTooFar;
    }
    // No message lasts a second, so only the last few can overlap.
    for (auto other = sent_.rbegin(); other != sent_.rend(); ++other) {
        if (other->start + 1'000'000 < transmission.start) {
            break;
        }
        const bool overlaps = other->start < transmission.end && transmission.start < other->end;
        if (!overlaps || (other->from == transmission.from && other->start == transmission.start)) {
            continue;
        }
        if (other->from == radio) {
            return Fate::kBusy;
        }
        // Messages with different spreading factors hardly disturb each other.
        if (same(other->setting, transmission.setting) && !is_blocked(other->from) &&
            Margin(*other, radio) >= 0) {
            return Fate::kCollided;
        }
    }
    return noise_.Uniform() < loss_ ? Fate::kLost : Fate::kHeard;
}

bool SimulatedNet::Receive(std::size_t radio, device_kit::Message& message) {
    std::optional<device_kit::Message>& arrived = radios_.at(radio).arrived;
    if (!arrived) {
        return false;
    }
    message = *arrived;
    radios_[radio].read_signal = radios_[radio].signal;
    arrived.reset();
    return true;
}

void SimulatedNet::Intrude(const device_kit::Message& message) {
    for (RadioState& radio : radios_) {
        if (!radio.is_blocked) {
            radio.arrived = message;
        }
    }
}

std::uint64_t SimulatedNet::BusiestHour(std::size_t radio, team_tracker::Band band) const {
    // An hour can only be the busiest if it ends together with a transmission.
    std::uint64_t busiest = 0;
    for (const Transmission& last : sent_) {
        std::uint64_t sum = 0;
        for (const Transmission& one : sent_) {
            const std::uint64_t from = last.end > kHour ? last.end - kHour : 0;
            if (last.from == radio && one.from == radio && last.setting.band == band &&
                one.setting.band == band && one.end <= last.end && one.end > from) {
                sum += one.end - std::max(one.start, from);
            }
        }
        busiest = std::max(busiest, sum);
    }
    return busiest;
}

std::uint64_t SimulatedNet::LongestSilence(std::size_t radio, std::uint64_t from,
                                           std::uint64_t to) const {
    std::uint64_t longest = 0;
    std::uint64_t last = from;
    for (const Transmission& one : sent_) {
        if (one.from == radio && one.start >= from && one.start <= to) {
            longest = std::max(longest, one.start - last);
            last = one.start;
        }
    }
    return std::max(longest, to - last);
}
