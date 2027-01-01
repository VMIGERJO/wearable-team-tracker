#include "simulated_net.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr std::uint64_t kHour = 3'600'000'000;
}

std::size_t SimulatedNet::AddRadio() {
    radios_.emplace_back();
    return radios_.size() - 1;
}

bool SimulatedNet::Reaches(std::size_t from, std::size_t to) const {
    const RadioState& a = radios_.at(from);
    const RadioState& b = radios_.at(to);
    return !a.is_blocked && !b.is_blocked &&
           std::hypot(a.place.east - b.place.east, a.place.north - b.place.north) <= range_;
}

bool SimulatedNet::Send(std::size_t radio, const device_kit::Message& message) {
    sent_.push_back(
        {radio, now_, now_ + device_kit::AirtimeMicros(lora_, message.size), message});
    return true;
}

void SimulatedNet::Advance(std::uint64_t micros) {
    now_ += micros;
    // All messages are equally long, so they end in the order in which they began.
    for (; done_ < sent_.size() && sent_[done_].end <= now_; ++done_) {
        const Transmission& transmission = sent_[done_];
        for (std::size_t radio = 0; radio < radios_.size(); ++radio) {
            if (radio == transmission.from) {
                continue;
            }
            const Fate fate = FateOf(transmission, radio);
            ++fates_.at(static_cast<std::size_t>(fate));
            if (fate == Fate::kHeard) {
                radios_[radio].arrived = transmission.message;
            }
            if (on_fate) {
                on_fate(transmission, radio, fate);
            }
        }
    }
}

SimulatedNet::Fate SimulatedNet::FateOf(const Transmission& transmission, std::size_t radio) {
    if (!Reaches(transmission.from, radio)) {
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
        if (Reaches(other->from, radio)) {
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

std::uint64_t SimulatedNet::BusiestHour(std::size_t radio) const {
    // An hour can only be the busiest if it ends together with a transmission.
    std::uint64_t busiest = 0;
    for (const Transmission& last : sent_) {
        std::uint64_t sum = 0;
        for (const Transmission& one : sent_) {
            const std::uint64_t from = last.end > kHour ? last.end - kHour : 0;
            if (last.from == radio && one.from == radio && one.end <= last.end && one.end > from) {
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
