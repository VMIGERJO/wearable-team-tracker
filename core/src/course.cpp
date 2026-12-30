#include "team_tracker/course.hpp"

namespace team_tracker {

void Course::Add(const Position& position, std::uint32_t now) {
    if (!has_from_ || now - last_ > kKeep) {
        has_from_ = true;
        from_ = position;
    }
    last_ = now;
    const Spot moved = OffsetMetres(from_, position);
    if (Distance({}, moved) < kStep) {
        return;
    }
    is_known_ = true;
    degrees_ = Direction({}, moved);
    measured_ = now;
    from_ = position;
}

bool Course::Get(std::uint32_t now, float& degrees) const {
    degrees = degrees_;
    return is_known_ && now - measured_ <= kKeep;
}

}  // namespace team_tracker
