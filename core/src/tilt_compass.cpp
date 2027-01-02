#include "team_tracker/tilt_compass.hpp"

#include <algorithm>
#include <cmath>

#include "team_tracker/crc32.hpp"

namespace team_tracker {
namespace {

using Vector = std::array<float, 3>;

// In microtesla. Everywhere on earth the field is between 22 and 67.
constexpr float kWeakest = 18.0F;
constexpr float kStrongest = 75.0F;
// Without this much of it along the ground there is no direction in it.
constexpr float kLeastLevel = 5.0F;
constexpr float kMostError = 2.5F;
// Of the diameter, in each direction.
constexpr float kSpan = 0.8F;
constexpr std::uint32_t kLeastPoints = 100;
// The sensor gives 10 of them a second, and the motion sensor 50. Both then follow in about a second,
// in which the swing of one step is gone.
constexpr float kFieldShare = 0.2F;
constexpr float kUpShare = 0.03F;
constexpr std::size_t kStored = 6;

Vector Cross(const Vector& a, const Vector& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

float Length(const Vector& a) { return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }

// Of the upper half, row by row.
constexpr std::size_t At(std::size_t row, std::size_t column) {
    return row * 5 - row * (row + 1) / 2 + column;
}

}  // namespace

void SphereFit::Add(float x, float y, float z) {
    const std::array<float, 3> point{x, y, z};
    for (std::size_t i = 0; i < 3; ++i) {
        low_[i] = count_ == 0 ? point[i] : std::min(low_[i], point[i]);
        high_[i] = count_ == 0 ? point[i] : std::max(high_[i], point[i]);
    }
    const double a = x;
    const double b = y;
    const double c = z;
    const std::array<double, 5> row{a, b, c, 1.0, a * a + b * b + c * c};
    for (std::size_t i = 0; i < 5; ++i) {
        for (std::size_t j = i; j < 5; ++j) {
            sums_[At(i, j)] += row[i] * row[j];
        }
    }
    ++count_;
}

float SphereFit::LeastSpan() const {
    return std::min({high_[0] - low_[0], high_[1] - low_[1], high_[2] - low_[2]});
}

// A point p on a sphere around m has p·p = 2 m·p + (r² - m·m), which is linear in the four unknowns
// 2m and r² - m·m. This is their least squares solution.
bool SphereFit::Get(std::array<float, 3>& middle, float& radius, float& error) const {
    if (count_ < 10) {
        return false;
    }
    std::array<std::array<double, 5>, 4> table{};
    for (std::size_t i = 0; i < 4; ++i) {
        for (std::size_t j = 0; j < 5; ++j) {
            table[i][j] = sums_[i <= j ? At(i, j) : At(j, i)];
        }
    }
    for (std::size_t i = 0; i < 4; ++i) {
        std::size_t best = i;
        for (std::size_t j = i + 1; j < 4; ++j) {
            best = std::abs(table[j][i]) > std::abs(table[best][i]) ? j : best;
        }
        std::swap(table[i], table[best]);
        if (std::abs(table[i][i]) < 1e-3) {
            return false;
        }
        for (std::size_t j = 0; j < 4; ++j) {
            if (j == i) {
                continue;
            }
            const double share = table[j][i] / table[i][i];
            for (std::size_t k = i; k < 5; ++k) {
                table[j][k] -= share * table[i][k];
            }
        }
    }
    std::array<double, 4> found{};
    double square = sums_[At(4, 4)];
    for (std::size_t i = 0; i < 4; ++i) {
        found[i] = table[i][4] / table[i][i];
        square -= found[i] * sums_[At(i, 4)];
    }
    const double radius_squared =
        found[3] + (found[0] * found[0] + found[1] * found[1] + found[2] * found[2]) / 4;
    if (radius_squared <= 0) {
        return false;
    }
    for (std::size_t i = 0; i < 3; ++i) {
        middle[i] = static_cast<float>(found[i] / 2);
    }
    radius = static_cast<float>(std::sqrt(radius_squared));
    // The differences are in squares, and r² changes by 2r for each microtesla.
    error = static_cast<float>(std::sqrt(std::max(square, 0.0) / count_)) / (2 * radius);
    return true;
}

void TiltCompass::Boot() {
    std::array<std::uint8_t, kStored> bytes{};
    if (store_.Mount() != SafeStore::Status::kOk ||
        store_.Read(0, bytes.data(), bytes.size()) != bytes.size()) {
        return;
    }
    for (std::size_t i = 0; i < 3; ++i) {
        const auto value = static_cast<std::int16_t>(bytes[2 * i] | bytes[2 * i + 1] << 8U);
        correction_[i] = static_cast<float>(value) / 100.0F;
    }
    has_correction_ = true;
    state_ = CalibrationState::kDone;
}

void TiltCompass::Begin() {
    fit_.Clear();
    began_ = clock_.NowMicros();
    state_ = CalibrationState::kRunning;
}

void TiltCompass::Poll() {
    Magnetic raw;
    if (magnetic_.Read(raw)) {
        const Vector field{static_cast<float>(raw.x) / 100.0F, static_cast<float>(raw.y) / 100.0F,
                           static_cast<float>(raw.z) / 100.0F};
        for (std::size_t i = 0; i < 3; ++i) {
            field_[i] = has_field_ ? field_[i] + kFieldShare * (field[i] - field_[i]) : field[i];
        }
        has_field_ = true;
        field_at_ = clock_.NowMicros();
        if (state_ == CalibrationState::kRunning) {
            fit_.Add(field[0], field[1], field[2]);
            Finish();
        }
    }
    if (state_ == CalibrationState::kRunning && clock_.NowMicros() - began_ > kLongest) {
        state_ = CalibrationState::kFailed;
    }
}

std::uint8_t TiltCompass::Progress() const {
    Vector middle{};
    float radius = 0.0F;
    float error = 0.0F;
    if (!fit_.Get(middle, radius, error)) {
        return 0;
    }
    const float span = fit_.LeastSpan() / (2 * radius * kSpan);
    const float points = static_cast<float>(fit_.Count()) / static_cast<float>(kLeastPoints);
    return static_cast<std::uint8_t>(99.0F * std::clamp(std::min(span, points), 0.0F, 1.0F));
}

void TiltCompass::Finish() {
    Vector middle{};
    float radius = 0.0F;
    float error = 0.0F;
    if (fit_.Count() < kLeastPoints || !fit_.Get(middle, radius, error) ||
        fit_.LeastSpan() < 2 * radius * kSpan || radius < kWeakest || radius > kStrongest ||
        error > kMostError) {
        return;
    }
    std::array<std::uint8_t, kStored> bytes{};
    for (std::size_t i = 0; i < 3; ++i) {
        const auto value = static_cast<std::uint16_t>(
            std::lround(std::clamp(middle[i] * 100.0F, -32000.0F, 32000.0F)));
        bytes[2 * i] = static_cast<std::uint8_t>(value);
        bytes[2 * i + 1] = static_cast<std::uint8_t>(value >> 8U);
    }
    correction_ = middle;
    has_correction_ = true;
    // It also counts when the flash fails, until the power goes off.
    state_ = CalibrationState::kDone;
    using Status = SafeStore::Status;
    if (store_.Begin(bytes.size(), Crc32(bytes.data(), bytes.size())) == Status::kOk &&
        store_.Add(bytes.data(), bytes.size()) == Status::kOk && store_.Check() == Status::kOk) {
        store_.Commit();
    }
}

std::size_t TiltCompass::Read(Acceleration* samples, std::size_t max) {
    const std::size_t count = motion_.Read(samples, max);
    for (std::size_t i = 0; i < count; ++i) {
        const Vector sample{static_cast<float>(samples[i].x) / 1000.0F,
                            static_cast<float>(samples[i].y) / 1000.0F,
                            static_cast<float>(samples[i].z) / 1000.0F};
        for (std::size_t axis = 0; axis < 3; ++axis) {
            up_[axis] = has_up_ ? up_[axis] + kUpShare * (sample[axis] - up_[axis]) : sample[axis];
        }
        has_up_ = true;
    }
    return count;
}

bool TiltCompass::Read(std::uint16_t& heading) {
    if (!has_correction_ || !has_field_ || !has_up_ || clock_.NowMicros() - field_at_ > kFresh) {
        return false;
    }
    const float gravity = Length(up_);
    const Vector field{field_[0] - correction_[0], field_[1] - correction_[1],
                       field_[2] - correction_[2]};
    const float strength = Length(field);
    if (gravity < 0.5F || strength < kWeakest || strength > kStrongest) {
        return false;
    }
    const Vector up{up_[0] / gravity, up_[1] / gravity, up_[2] / gravity};
    // Without the part of the field that goes down into the ground, what is left points north.
    const Vector east = Cross(field, up);
    const float level = Length(east);
    if (level < kLeastLevel) {
        return false;
    }
    const Vector north = Cross(up, east);
    // y is the direction in which the wearer looks.
    const float degrees = std::atan2(east[1], north[1]) * 57.29578F;
    heading = static_cast<std::uint16_t>((std::lround(degrees * 100.0F) + 36000) % 36000);
    return true;
}

}  // namespace team_tracker
