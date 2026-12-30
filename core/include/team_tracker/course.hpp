#pragma once

#include <cstdint>

#include "team_tracker/position.hpp"

namespace team_tracker {

// The direction of walking, from positions alone. A board without a compass needs it for its arrow.
class Course {
public:
    static constexpr float kStep = 10.0F;          // metres. With less, the error of GPS decides
    static constexpr std::uint32_t kKeep = 15;     // seconds. Who stands still has no direction

    // `now` is in seconds since power-on.
    void Add(const Position& position, std::uint32_t now);
    // Degrees from true north. Returns false when it is not known.
    bool Get(std::uint32_t now, float& degrees) const;

private:
    bool has_from_ = false;
    Position from_;
    std::uint32_t last_ = 0;  // the newest position
    bool is_known_ = false;
    float degrees_ = 0.0F;
    std::uint32_t measured_ = 0;
};

}  // namespace team_tracker
