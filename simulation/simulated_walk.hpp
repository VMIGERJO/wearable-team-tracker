#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <random>
#include <vector>

#include "team_tracker/devices.hpp"

// Metres on an invented map. North is up.
struct Place {
    double east = 0;
    double north = 0;
};

// The corner of the map in the world. This point is in the North Sea, so no real place is on it.
inline constexpr team_tracker::Position kMapCorner{515000000, 30000000};
team_tracker::Position ToPosition(const Place& place);
Place ToPlace(const team_tracker::Position& position);

// Trees, where GPS is less precise.
struct Wood {
    Place middle;
    double radius = 0;
};
inline constexpr std::array<Wood, 3> kWoods{{{{850, 330}, 135}, {{250, 505}, 95}, {{560, 75}, 70}}};

// A closed path over the map, with smooth corners.
class Path {
public:
    Path();
    double Length() const { return length_; }
    // Goes round again after the end.
    Place At(double distance) const;
    // Degrees from true north, clockwise.
    double Direction(double distance) const;
    // Metres from the start to the part that is closest to this place.
    double Nearest(const Place& place) const;

private:
    std::vector<Place> points_;
    std::vector<double> distances_;
    double length_ = 0;
};

// The same numbers for a seed on every computer, which std::normal_distribution does not promise.
class Noise {
public:
    explicit Noise(std::uint32_t seed) : random_(seed) {}
    double Uniform();  // from 0 to 1
    double Normal();   // average 0, standard deviation 1

private:
    std::mt19937 random_;
};

// What differs from one walker and one place to the next. The sizes are estimates.
struct Person {
    double step_length = 0.72;  // metres, at the usual speed
    double length_varies = 0;   // as a share, over about two minutes: soft ground, slopes, tiredness
    double pace_varies = 0;     // as a share, over about five minutes
    double magnetic_north = 2;  // degrees east of true north, invented
    double metal = 6;           // degrees at most that metal on the body pulls the compass aside
    double metal_at = 40;       // the direction in which that is zero, in degrees west of north
    double worn_at = 0;         // degrees that the device is turned from where the walker goes
    double compass_wanders = 0;  // degrees, over about a minute: metal along the path

    // Someone else for each seed.
    static Person Random(std::uint32_t seed);
};

// Someone who walks round the path with the device on. All sensors belong to the same walker, so
// they agree with each other as far as their errors allow. The sizes of the errors are estimates.
class SimulatedWalk {
public:
    static constexpr double kUsualSpeed = 1.3;  // metres per second
    static constexpr double kRunningSpeed = 2.8;

    explicit SimulatedWalk(std::uint32_t seed, const Person& person = {});

    void AdvanceSecond();
    void SetStanding(bool standing) { standing_ = standing; }
    // On the back, without moving. Getting up takes no time.
    void SetLying(bool lying) { lying_ = lying; }
    bool IsLying() const { return lying_; }
    void SetSpeed(double metres_per_second) { usual_speed_ = metres_per_second; }
    // Puts the walker at another part of the path, before the walk begins.
    void StartAt(double distance) { distance_ = distance; }

    // Leaves the path and walks straight on in this direction, in degrees from true north. Call it
    // again to turn.
    void Steer(double degrees);
    // Walks to the closest part of the path and follows it again.
    void BackToPath();
    bool OnPath() const { return going_ == Going::kPath; }

    // What really happens. The device never sees this.
    std::uint32_t Seconds() const { return seconds_; }
    double Distance() const { return distance_; }
    // All metres walked, also away from the path.
    double Walked() const { return walked_; }
    Place TruePlace() const { return OnPath() ? path_.At(distance_) : place_; }
    double TrueDirection() const { return OnPath() ? path_.Direction(distance_) : direction_; }
    std::uint32_t TrueSteps() const { return static_cast<std::uint32_t>(steps_); }
    const Path& Way() const { return path_; }

    // GPS.
    void BlockGps(bool blocked) { gps_blocked_ = blocked; }
    void JumpGps(std::uint32_t seconds) { jump_left_ = seconds; }
    // The receiver has to search again after its power was off.
    void RestartGps() { search_left_ = kSearchSeconds; }
    bool HasFix() const { return !gps_blocked_ && search_left_ == 0; }
    Place GpsPlace() const { return gps_place_; }
    std::uint8_t Satellites() const { return satellites_; }

    // Degrees from magnetic north, with its errors.
    double CompassDirection() const { return compass_; }

    // The samples since they were last taken. The sensor keeps three seconds.
    std::deque<team_tracker::Acceleration>& Samples() { return samples_; }

private:
    static constexpr std::uint32_t kSearchSeconds = 4;

    enum class Going { kPath, kFree, kToPath };

    void Walk();
    void Move(double metres);
    void TurnToPath();
    void Measure(double up, double sideways);
    void MoveGps();
    void MoveCompass();

    Path path_;
    Noise noise_;
    Person person_;
    // For what changes slowly. Its own row of numbers, so that the rest stays the same without it.
    Noise slow_;
    double length_now_ = 0;
    double pace_now_ = 0;
    double wander_now_ = 0;
    std::uint32_t seconds_ = 0;
    double usual_speed_ = kUsualSpeed;
    bool standing_ = false;
    bool lying_ = false;
    double speed_ = 0;
    double distance_ = 0;
    double walked_ = 0;
    // Used away from the path.
    Going going_ = Going::kPath;
    Place place_;
    double direction_ = 0;
    double steps_ = 0;

    bool gps_blocked_ = false;
    std::uint32_t search_left_ = kSearchSeconds;
    std::uint32_t jump_left_ = 0;
    Place drift_;
    Place gps_place_;
    std::uint8_t satellites_ = 0;
    double compass_ = 0;
    std::deque<team_tracker::Acceleration> samples_;
};

// The walk as the device sees it.
class SimulatedGps : public team_tracker::PositionSource {
public:
    explicit SimulatedGps(SimulatedWalk& walk) : walk_(walk) {}
    bool Read(team_tracker::Fix& fix) override;

private:
    SimulatedWalk& walk_;
};

class SimulatedMotion : public team_tracker::MotionSensor {
public:
    explicit SimulatedMotion(SimulatedWalk& walk) : walk_(walk) {}
    std::size_t Read(team_tracker::Acceleration* samples, std::size_t max) override;

private:
    SimulatedWalk& walk_;
};

// The field of the earth at the place of the walker, in a device that has a magnet in it. It agrees
// with the directions of gravity in SimulatedWalk::Measure.
class SimulatedMagnetic : public team_tracker::MagneticSensor {
public:
    static constexpr double kLevel = 20;  // microtesla along the ground, about as in Belgium
    static constexpr double kDown = 45;

    explicit SimulatedMagnetic(SimulatedWalk& walk) : walk_(walk) {}
    // Gives a new measurement at every second call: ten a second when it is called twenty times.
    bool Read(team_tracker::Magnetic& field) override;
    // What the chip would measure now.
    team_tracker::Magnetic Now();

    std::array<double, 3> magnet{14, -31, 22};  // what the device itself adds
    bool is_turning = false;  // the wearer turns it in all directions
    double bends = 0;         // as a share: iron close by, which makes the sphere an egg

private:
    SimulatedWalk& walk_;
    Noise noise_{77};
    std::uint32_t calls_ = 0;
    std::uint32_t turned_ = 0;
};

class SimulatedCompass : public team_tracker::Compass {
public:
    explicit SimulatedCompass(SimulatedWalk& walk) : walk_(walk) {}
    bool Read(std::uint16_t& heading) override;

private:
    SimulatedWalk& walk_;
};

// Runs from power-on, and knows the date only after the first GPS position.
class SimulatedClock : public team_tracker::Clock {
public:
    static constexpr std::uint32_t kStartOfWalk = 1799053200;  // 4 January 2027, 09:00 UTC

    explicit SimulatedClock(SimulatedWalk& walk) : walk_(walk) {}
    void PowerOn() {
        power_on_ = walk_.Seconds();
        is_set_ = false;
    }
    std::uint32_t Uptime() override { return walk_.Seconds() - power_on_; }
    bool Now(std::uint32_t& seconds) override;

private:
    SimulatedWalk& walk_;
    std::uint32_t power_on_ = 0;
    bool is_set_ = false;
};
