#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <optional>
#include <vector>

#include "team_tracker/crc32.hpp"
#include "team_tracker/exchange.hpp"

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

// The other side of the cable, written from docs/usb.md and apart from the device's own code.
inline Bytes PackFrame(Bytes message) {
    const std::uint32_t crc = team_tracker::Crc32(message.data(), message.size());
    for (unsigned i = 0; i < 4; ++i) {
        message.push_back(static_cast<std::uint8_t>(crc >> (8U * i)));
    }
    Bytes frame{0};
    Bytes block;
    const auto close = [&frame, &block] {
        frame.push_back(static_cast<std::uint8_t>(block.size() + 1));
        frame.insert(frame.end(), block.begin(), block.end());
        block.clear();
    };
    for (const std::uint8_t byte : message) {
        if (block.size() == 254) {
            close();
        }
        if (byte == 0) {
            close();
        } else {
            block.push_back(byte);
        }
    }
    close();
    frame.push_back(0);
    return frame;
}

inline void PutNumber32(Bytes& bytes, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (8U * i)));
    }
}

inline std::uint32_t Number32(const Bytes& bytes, std::size_t at) {
    std::uint32_t value = 0;
    for (std::size_t i = 4; i > 0; --i) {
        value = value << 8U | bytes.at(at + i - 1);
    }
    return value;
}

class Computer {
public:
    // `poll` lets the device work.
    Computer(SimulatedCable& cable, std::function<void()> poll)
        : cable_(cable), poll_(std::move(poll)) {}

    // The reply without its header, or nothing when none came. After a refusal `refusal` is set.
    std::optional<Bytes> Ask(team_tracker::Ask code, const Bytes& data = {}) {
        refusal = 0;
        ++number_;
        Bytes message{static_cast<std::uint8_t>(code), number_};
        message.insert(message.end(), data.begin(), data.end());
        cable_.Send(PackFrame(message));
        poll_();
        std::optional<Bytes> reply;
        while (!cable_.to_computer.empty()) {
            const std::uint8_t byte = cable_.to_computer.front();
            cable_.to_computer.pop_front();
            if (reader_.Add(byte) && reader_.Message()[1] == number_) {
                reply = Bytes(reader_.Message(), reader_.Message() + reader_.Size());
            }
        }
        if (!reply) {
            return {};
        }
        if (reply->at(0) == 0xFF) {
            refusal = reply->at(2);
            return {};
        }
        reply->erase(reply->begin(), reply->begin() + 2);
        return reply;
    }
    std::optional<Bytes> Ask(team_tracker::Ask code, std::uint32_t a, std::uint32_t b) {
        Bytes data;
        PutNumber32(data, a);
        PutNumber32(data, b);
        return Ask(code, data);
    }
    std::optional<Bytes> Ask(team_tracker::Ask code, std::uint32_t a) {
        Bytes data;
        PutNumber32(data, a);
        return Ask(code, data);
    }

    // Goes on where the device says it is. Returns false when the cable was pulled, or after a
    // refusal.
    bool SendRoute(const std::string& text) {
        const Bytes bytes(text.begin(), text.end());
        const auto begun = Ask(team_tracker::Ask::kBeginRoute, static_cast<std::uint32_t>(bytes.size()),
                               team_tracker::Crc32(bytes.data(), bytes.size()));
        if (!begun) {
            return false;
        }
        std::uint32_t at = Number32(*begun, 0);
        began_at = at;
        while (at < bytes.size()) {
            Bytes part;
            PutNumber32(part, at);
            const std::size_t end = std::min<std::size_t>(bytes.size(), at + 1000);
            part.insert(part.end(), bytes.begin() + at, bytes.begin() + static_cast<std::ptrdiff_t>(end));
            const auto reply = Ask(team_tracker::Ask::kRoutePart, part);
            if (!reply) {
                return false;
            }
            at = Number32(*reply, 0);
        }
        return true;
    }

    struct Walk {
        std::uint16_t number = 0;
        bool has_ended = false;
        std::uint32_t first = 0;
        std::uint32_t end = 0;
        std::uint32_t slots = 0;
    };
    std::vector<Walk> Walks() {
        std::vector<Walk> walks;
        std::uint32_t from = 0;
        do {
            const auto reply = Ask(team_tracker::Ask::kWalks, from);
            if (!reply) {
                return walks;
            }
            for (std::size_t at = 4; at < reply->size(); at += 20) {
                walks.push_back({static_cast<std::uint16_t>(reply->at(at) | reply->at(at + 1) << 8U),
                                 (reply->at(at + 2) & 1U) != 0, Number32(*reply, at + 4),
                                 Number32(*reply, at + 8), Number32(*reply, at + 16)});
            }
            from = Number32(*reply, 0);
        } while (from != 0);
        return walks;
    }

    // Adds the slots that are still missing, and returns whether that was all of them.
    bool CopyWalk(const Walk& walk, std::uint32_t& next, Bytes& copied) {
        while (next < walk.end) {
            const auto reply = Ask(team_tracker::Ask::kSlots, next, walk.end);
            if (!reply) {
                return false;
            }
            next = Number32(*reply, 0);
            copied.insert(copied.end(), reply->begin() + 4, reply->end());
        }
        return true;
    }

    std::uint8_t refusal = 0;
    std::uint32_t began_at = 0;

private:
    SimulatedCable& cable_;
    std::function<void()> poll_;
    team_tracker::FrameReader reader_;
    std::uint8_t number_ = 0;
};
