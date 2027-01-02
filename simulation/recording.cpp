#include "recording.hpp"

#include <algorithm>
#include <fstream>
#include <stdexcept>

std::vector<RecordedSample> ReadRecording(const std::string& file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) {
        throw std::runtime_error("Can't read " + file);
    }
    std::vector<RecordedSample> samples(static_cast<std::size_t>(in.tellg()) /
                                        sizeof(RecordedSample));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(samples.data()),
            static_cast<std::streamsize>(samples.size() * sizeof(RecordedSample)));
    return samples;
}

bool Replay::Second() {
    if (at_ + kSecond > samples_.size()) {
        return false;
    }
    for (team_tracker::Acceleration& sample : second_) {
        sample = samples_[at_++].acceleration;
    }
    const std::uint32_t before = steps_.Steps();
    steps_.Add(second_.data(), second_.size());
    has_step_ = steps_.Steps() > before;
    return true;
}

std::int16_t Replay::Label() const {
    constexpr std::size_t kWindow = team_tracker::MotionWindow::kSamples;
    if (at_ < kWindow) {
        return 0;
    }
    const std::int16_t label = samples_[at_ - 1].label;
    const auto last = samples_.begin() + static_cast<std::ptrdiff_t>(at_);
    return std::all_of(last - static_cast<std::ptrdiff_t>(kWindow), last,
                       [label](const RecordedSample& sample) { return sample.label == label; })
               ? label
               : std::int16_t{0};
}
