#include "simulated_walk.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRadians = kPi / 180;
constexpr double kMetresPerDegree = 40075000.0 / 360;
constexpr double kStepsPerDegree = 1e7;

constexpr double kSlowestRun = 2.2;  // metres per second
// The share of a running step that a foot is on the ground. Between two steps the runner floats.
constexpr double kOnTheGround = 0.6;
constexpr double kRunningSway = 700;  // thousandths of g

// The invented path goes past these places, and then back to the first.
constexpr std::array<Place, 17> kCorners{{{120, 110},
                                          {260, 90},
                                          {420, 130},
                                          {560, 100},
                                          {720, 150},
                                          {860, 120},
                                          {920, 260},
                                          {840, 380},
                                          {700, 360},
                                          {600, 450},
                                          {640, 540},
                                          {480, 560},
                                          {380, 470},
                                          {250, 520},
                                          {130, 470},
                                          {170, 340},
                                          {90, 230}}};

double MetresPerDegreeEast() {
    return kMetresPerDegree * std::cos(kMapCorner.latitude / kStepsPerDegree * kRadians);
}

double Between(const Place& a, const Place& b) {
    return std::hypot(b.east - a.east, b.north - a.north);
}

// A curve through b and c, with a and d on either side (Catmull-Rom).
double Curve(double a, double b, double c, double d, double t) {
    return 0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t +
                  (3 * b - a - 3 * c + d) * t * t * t);
}

// Thousandths of g along the body of a runner, for this part of a step. Pushing off has to make up
// for floating, because the average stays 1 g.
double RunningUp(double part) {
    return part < kOnTheGround ? 1000 * kPi / (2 * kOnTheGround) * std::sin(kPi * part / kOnTheGround)
                               : 0;
}

double Turned(double degrees) {
    const double rest = std::fmod(degrees, 360.0);
    return rest < 0 ? rest + 360 : rest;
}

// The next second of something that changes slowly, with an average of 0 and a deviation of 1. After
// this many seconds most of it is new.
double Drift(double now, double seconds, Noise& noise) {
    const double keep = std::exp(-1 / seconds);
    return keep * now + std::sqrt(1 - keep * keep) * noise.Normal();
}

}  // namespace

Person Person::Random(std::uint32_t seed) {
    Noise noise(seed ^ 0x50455253U);
    Person person;
    person.step_length = 0.72 + 0.06 * noise.Normal();
    person.length_varies = 0.04;
    person.pace_varies = 0.07;
    person.magnetic_north = 2 + noise.Normal();
    person.metal = 8 * noise.Uniform();
    person.metal_at = 360 * noise.Uniform();
    person.worn_at = 5 * noise.Normal();
    person.compass_wanders = 4;
    return person;
}

team_tracker::Position ToPosition(const Place& place) {
    return {kMapCorner.latitude + static_cast<std::int32_t>(std::lround(
                                      place.north / kMetresPerDegree * kStepsPerDegree)),
            kMapCorner.longitude + static_cast<std::int32_t>(std::lround(
                                       place.east / MetresPerDegreeEast() * kStepsPerDegree))};
}

Place ToPlace(const team_tracker::Position& position) {
    return {(position.longitude - kMapCorner.longitude) / kStepsPerDegree * MetresPerDegreeEast(),
            (position.latitude - kMapCorner.latitude) / kStepsPerDegree * kMetresPerDegree};
}

Path::Path() {
    constexpr int kPieces = 24;
    constexpr std::size_t kCount = kCorners.size();
    for (std::size_t i = 0; i < kCount; ++i) {
        const Place& a = kCorners[(i + kCount - 1) % kCount];
        const Place& b = kCorners[i];
        const Place& c = kCorners[(i + 1) % kCount];
        const Place& d = kCorners[(i + 2) % kCount];
        for (int piece = 0; piece < kPieces; ++piece) {
            const double t = static_cast<double>(piece) / kPieces;
            points_.push_back({Curve(a.east, b.east, c.east, d.east, t),
                               Curve(a.north, b.north, c.north, d.north, t)});
        }
    }
    points_.push_back(points_.front());
    distances_.push_back(0);
    for (std::size_t i = 1; i < points_.size(); ++i) {
        length_ += Between(points_[i - 1], points_[i]);
        distances_.push_back(length_);
    }
}

Place Path::At(double distance) const {
    const double along = std::fmod(distance, length_);
    const auto after = std::upper_bound(distances_.begin() + 1, distances_.end() - 1, along);
    const auto i = static_cast<std::size_t>(after - distances_.begin());
    const double share = (along - distances_[i - 1]) / (distances_[i] - distances_[i - 1]);
    const Place& a = points_[i - 1];
    const Place& b = points_[i];
    return {a.east + share * (b.east - a.east), a.north + share * (b.north - a.north)};
}

double Path::Direction(double distance) const {
    const Place here = At(distance);
    const Place ahead = At(distance + 2);
    return Turned(std::atan2(ahead.east - here.east, ahead.north - here.north) / kRadians);
}

double Path::Nearest(const Place& place) const {
    double best = 0;
    for (double distance = 1; distance < length_; ++distance) {
        if (Between(At(distance), place) < Between(At(best), place)) {
            best = distance;
        }
    }
    return best;
}

double Noise::Uniform() { return (static_cast<double>(random_()) + 0.5) / 4294967296.0; }

double Noise::Normal() {
    // Two separate lines, because the order inside one expression is up to the compiler.
    const double size = std::sqrt(-2 * std::log(Uniform()));
    return size * std::cos(2 * kPi * Uniform());
}

SimulatedWalk::SimulatedWalk(std::uint32_t seed, const Person& person)
    : noise_(seed), person_(person), slow_(seed ^ 0x534C4F57U) {
    MoveGps();
    MoveCompass();
}

void SimulatedWalk::AdvanceSecond() {
    ++seconds_;
    Walk();
    MoveGps();
    MoveCompass();
}

void SimulatedWalk::Steer(double degrees) {
    place_ = TruePlace();
    direction_ = Turned(degrees);
    going_ = Going::kFree;
}

void SimulatedWalk::BackToPath() {
    if (OnPath()) {
        return;
    }
    // A little ahead, so that the corner is not too sharp.
    distance_ = path_.Nearest(place_) + 4;
    going_ = Going::kToPath;
}

void SimulatedWalk::TurnToPath() {
    const Place goal = path_.At(distance_);
    if (Between(place_, goal) < 1) {
        going_ = Going::kPath;
        return;
    }
    direction_ = Turned(std::atan2(goal.east - place_.east, goal.north - place_.north) / kRadians);
}

void SimulatedWalk::Move(double metres) {
    walked_ += metres;
    if (OnPath()) {
        distance_ += metres;
        return;
    }
    place_.east += metres * std::sin(direction_ * kRadians);
    place_.north += metres * std::cos(direction_ * kRadians);
}

void SimulatedWalk::Walk() {
    constexpr int kRate = team_tracker::MotionSensor::kSamplesPerSecond;
    constexpr std::size_t kKept = 3 * kRate;
    // Somewhat faster and slower all the time.
    length_now_ = Drift(length_now_, 120, slow_);
    pace_now_ = Drift(pace_now_, 300, slow_);
    const double pace = usual_speed_ * (1 + person_.pace_varies * pace_now_);
    speed_ = standing_ || lying_ ? 0 : pace * (1 + 0.06 * noise_.Normal());
    const double step_length = person_.step_length * std::sqrt(pace / kUsualSpeed) *
                               (1 + person_.length_varies * length_now_);
    const bool runs = speed_ > kSlowestRun;
    const double bounce = 250 * speed_ / kUsualSpeed;
    for (int i = 0; i < kRate; ++i) {
        if (going_ == Going::kToPath) {
            TurnToPath();
        }
        Move(speed_ / kRate);
        steps_ += speed_ / step_length / kRate;
        const double phase = 2 * kPi * steps_;
        const double up = runs ? RunningUp(steps_ - std::floor(steps_))
                               : 1000 + bounce * (std::sin(phase) +
                                                  0.3 * std::sin(2 * phase + 0.8));
        const double sway = runs ? kRunningSway : 0.3 * bounce;
        Measure(up, sway * std::sin(phase / 2));
    }
    while (samples_.size() > kKept) {
        samples_.pop_front();
    }
}

// One sample of the motion sensor, for a device that hangs at an angle.
void SimulatedWalk::Measure(double up, double sideways) {
    const auto sample = [this](double value) {
        return static_cast<std::int16_t>(std::lround(value + 25 * noise_.Normal()));
    };
    team_tracker::Acceleration a;
    if (lying_) {
        // On the back, gravity comes from the front of the wearer.
        a.x = sample(0.00 * up);
        a.y = sample(0.83 * up);
        a.z = sample(-0.56 * up);
    } else {
        a.x = sample(0.20 * up + 0.98 * sideways);
        a.y = sample(0.55 * up - 0.11 * sideways);
        a.z = sample(0.81 * up - 0.16 * sideways);
    }
    samples_.push_back(a);
}

// The error of GPS is mostly a slow drift. Leaves and trunks make it larger.
void SimulatedWalk::MoveGps() {
    const Place here = TruePlace();
    const bool under_trees = std::any_of(kWoods.begin(), kWoods.end(), [&](const Wood& wood) {
        return Between(wood.middle, here) < wood.radius;
    });
    const double size = under_trees ? 6.0 : 2.5;
    constexpr double kKeep = 0.97;  // the drift is a new one after about half a minute
    const double change = size * std::sqrt(1 - kKeep * kKeep);
    drift_.east = kKeep * drift_.east + change * noise_.Normal();
    drift_.north = kKeep * drift_.north + change * noise_.Normal();
    gps_place_ = {here.east + drift_.east + 0.4 * noise_.Normal(),
                  here.north + drift_.north + 0.4 * noise_.Normal()};
    const double satellites = (under_trees ? 7 : 12) + 1.2 * noise_.Normal();
    satellites_ = static_cast<std::uint8_t>(std::lround(std::max(4.0, satellites)));
    if (jump_left_ > 0) {
        --jump_left_;
        // Away from the nearest edges, so that it stays on the map.
        gps_place_.east += here.east < 500 ? 190 : -190;
        gps_place_.north += here.north < 310 ? 130 : -130;
    }
    if (search_left_ > 0) {
        --search_left_;
    }
}

void SimulatedWalk::MoveCompass() {
    const double direction = TrueDirection() + person_.worn_at;
    const double metal = person_.metal * std::sin((direction + person_.metal_at) * kRadians);
    wander_now_ = Drift(wander_now_, 60, slow_);
    compass_ = Turned(direction - person_.magnetic_north + metal +
                      person_.compass_wanders * wander_now_ + 5 * noise_.Normal());
}

bool SimulatedGps::Read(team_tracker::Fix& fix) {
    if (!walk_.HasFix()) {
        return false;
    }
    fix.position = ToPosition(walk_.GpsPlace());
    fix.satellites = walk_.Satellites();
    return true;
}

std::size_t SimulatedMotion::Read(team_tracker::Acceleration* samples, std::size_t max) {
    auto& waiting = walk_.Samples();
    const std::size_t count = std::min(max, waiting.size());
    std::copy_n(waiting.begin(), count, samples);
    waiting.erase(waiting.begin(), waiting.begin() + static_cast<std::ptrdiff_t>(count));
    return count;
}

bool SimulatedCompass::Read(std::uint16_t& heading) {
    heading = static_cast<std::uint16_t>(std::lround(walk_.CompassDirection() * 100) % 36000);
    return true;
}

bool SimulatedMagnetic::Read(team_tracker::Magnetic& field) {
    ++calls_;
    if (calls_ % 2 != 0) {
        return false;
    }
    field = Now();
    return true;
}

team_tracker::Magnetic SimulatedMagnetic::Now() {
    using Vector = std::array<double, 3>;
    Vector all{};
    if (is_turning) {
        // A line that winds from pole to pole over the sphere, in 20 seconds.
        const double down = std::cos(turned_ * 0.0157);
        const double round = turned_ * 0.35;
        ++turned_;
        const double strength = std::hypot(kLevel, kDown);
        const double level = std::sqrt(1 - down * down);
        all = {strength * level * std::cos(round), strength * level * std::sin(round),
               strength * down};
    } else {
        const Vector right{0.98, -0.11, -0.16};
        const Vector up = walk_.IsLying() ? Vector{0.0, 0.83, -0.56} : Vector{0.20, 0.55, 0.81};
        const Vector forward = walk_.IsLying() ? Vector{0.19, -0.55, -0.81} : Vector{0.0, 0.826, -0.561};
        const double heading = walk_.CompassDirection() * kRadians;
        for (std::size_t i = 0; i < 3; ++i) {
            all[i] = kLevel * (std::cos(heading) * forward[i] - std::sin(heading) * right[i]) -
                     kDown * up[i];
        }
    }
    all[0] *= 1 + bends;
    const auto stored = [&](std::size_t i) {
        return static_cast<std::int16_t>(std::lround(100 * (all[i] + magnet[i] + 0.4 * noise_.Normal())));
    };
    return {stored(0), stored(1), stored(2)};
}

bool SimulatedClock::Now(std::uint32_t& seconds) {
    is_set_ = is_set_ || walk_.HasFix();
    seconds = is_set_ ? kStartOfWalk + walk_.Seconds() : 0;
    return is_set_;
}
