#pragma once

#include <cstdint>

namespace team_tracker {

// Tells a button that is held from one that was bumped (TT-04).
class SosButton {
public:
    static constexpr std::uint64_t kHold = 3'000'000;  // microseconds
    // A contact that lets go for less than this is still held. Gloves and springs do that.
    static constexpr std::uint64_t kSlip = 150'000;

    // Call at least 20 times a second. Returns true once for each hold of 3 seconds.
    bool Update(bool is_down, std::uint64_t now);

private:
    bool is_held_ = false;
    bool is_done_ = false;
    std::uint64_t since_ = 0;
    std::uint64_t last_down_ = 0;
};

}  // namespace team_tracker
