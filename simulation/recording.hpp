#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "team_tracker/activity.hpp"
#include "team_tracker/step_counter.hpp"

// A recording of a real person, as model/recordings.py writes it.
struct RecordedSample {
    std::int16_t label = 0;  // an Activity, 0 when it is not known, or 100 plus a label of PAMAP2
    team_tracker::Acceleration acceleration;
};
static_assert(sizeof(RecordedSample) == 8);

// Throws when the file can't be read.
std::vector<RecordedSample> ReadRecording(const std::string& file);

// Gives a recording to the code of the tracker, one second at a time.
class Replay {
public:
    static constexpr std::size_t kSecond = team_tracker::MotionSensor::kSamplesPerSecond;

    explicit Replay(const std::vector<RecordedSample>& samples) : samples_(samples) {}

    // Returns false at the end.
    bool Second();
    const std::array<team_tracker::Acceleration, kSecond>& Samples() const { return second_; }
    bool HasStep() const { return has_step_; }
    // What the person did in the whole window that the model sees now, or 0 when that changed.
    std::int16_t Label() const;

private:
    const std::vector<RecordedSample>& samples_;
    std::size_t at_ = 0;
    std::array<team_tracker::Acceleration, kSecond> second_{};
    team_tracker::StepCounter steps_;
    bool has_step_ = false;
};
