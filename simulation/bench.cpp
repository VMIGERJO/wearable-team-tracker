#include "bench.hpp"

#include <algorithm>
#include <sstream>
#include <stdexcept>

using namespace team_tracker;

// --- The processor of a laptop ---

void LaptopProcessor::PowerOn() {
    Stop();
    has_power_ = true;
    has_question_ = false;
    has_answer_ = false;
    thread_ = std::thread([this] {
        try {
            program_([this](const std::string& question) { return Exchange(question); });
        } catch (const PowerCut&) {
        } catch (const std::exception& error) {
            const std::lock_guard<std::mutex> guard(mutex_);
            error_ = error.what();
            changed_.notify_all();
        }
    });
}

void LaptopProcessor::Stop() {
    {
        const std::lock_guard<std::mutex> guard(mutex_);
        has_power_ = false;
        changed_.notify_all();
    }
    if (thread_.joinable()) {
        thread_.join();
    }
}

std::string LaptopProcessor::Exchange(const std::string& question) {
    std::unique_lock<std::mutex> lock(mutex_);
    question_ = question;
    has_question_ = true;
    changed_.notify_all();
    changed_.wait(lock, [this] { return has_answer_ || !has_power_; });
    if (!has_answer_) {
        throw PowerCut{};
    }
    has_answer_ = false;
    return answer_;
}

std::string LaptopProcessor::Receive() {
    std::unique_lock<std::mutex> lock(mutex_);
    changed_.wait(lock, [this] { return has_question_ || !error_.empty(); });
    if (!has_question_) {
        throw std::logic_error("the program stopped: " + error_);
    }
    has_question_ = false;
    return question_;
}

void LaptopProcessor::Send(const std::string& line) {
    const std::lock_guard<std::mutex> guard(mutex_);
    answer_ = line;
    has_answer_ = true;
    changed_.notify_all();
}

// --- The world ---

namespace {

std::string Hex(const std::uint8_t* data, std::size_t size) {
    constexpr char kDigits[] = "0123456789abcdef";
    std::string text;
    for (std::size_t i = 0; i < size; ++i) {
        text += kDigits[data[i] >> 4U];
        text += kDigits[data[i] & 0x0FU];
    }
    return text;
}

Bytes FromHex(const std::string& text) {
    Bytes bytes;
    for (std::size_t i = 0; i + 1 < text.size(); i += 2) {
        bytes.push_back(static_cast<std::uint8_t>(std::stoul(text.substr(i, 2), nullptr, 16)));
    }
    return bytes;
}

// The setting that a radio has with these numbers.
const RadioSetting& Setting(std::uint32_t hertz, int factor, int power) {
    const auto found = std::find_if(kRadioSettings.begin(), kRadioSettings.end(), [&](const auto& one) {
        return std::max(one.frequency_hz, hertz) - std::min(one.frequency_hz, hertz) <= 1 &&
               one.lora.spreading_factor == factor;
    });
    // In the chip, 22 is the setting for the strong band. What the usual band gets is a row of its
    // table for 14 dBm, which the test of the driver checks.
    if (found == kRadioSettings.end() || (found->band == Band::kStrong) != (power == 22)) {
        throw std::logic_error("no team uses the radio like this: " + std::to_string(hertz) + " Hz, factor " +
                               std::to_string(factor) + ", power " + std::to_string(power));
    }
    return *found;
}

}  // namespace

Bench::Bench(Processor& processor, SimulatedTeam& team, int width, int height, std::uint32_t seed)
    : walk(seed),
      radio(team.net, team.net.AddRadio()),
      screen(width, height, false),
      processor_(processor),
      team_(team) {
    team_.on_tick = [this] {
        if (team_.net.Now() % SimulatedTeam::kSecond == 0) {
            Second();
        }
    };
}

void Bench::Second() {
    walk.AdvanceSecond();
    team_.net.Move(0, walk.TruePlace());
    seconds_.push_back(team_.net.Now() / SimulatedTeam::kSecond);
}

void Bench::PowerOn() {
    walk.RestartGps();
    walk.Samples().clear();
    processor_.PowerOn();
}

void Bench::CutPower() { processor_.CutPower(); }

void Bench::Advance(double seconds) {
    const std::uint64_t until =
        team_.net.Now() + static_cast<std::uint64_t>(seconds * SimulatedTeam::kSecond);
    while (team_.net.Now() < until) {
        processor_.Send(Answer(processor_.Receive()));
    }
}

double Bench::Until(const std::function<bool()>& is_so, double most) {
    const std::uint64_t from = team_.net.Now();
    const auto passed = [&] { return static_cast<double>(team_.net.Now() - from) / 1e6; };
    while (!is_so() && passed() <= most) {
        Advance(0.05);
    }
    return passed();
}

void Bench::Press(double seconds) {
    select_down = true;
    Advance(seconds);
    select_down = false;
    Advance(0.6);
}

std::string Bench::Answer(const std::string& question) {
    std::istringstream words(question);
    std::string what;
    words >> what;
    if (what == "tick") {
        std::uint64_t micros = 0;
        words >> micros;
        return Moment(micros);
    }
    if (what == "boot") {
        int reason = 0;
        std::uint64_t micros = 0;
        words >> reason >> micros;
        starts.push_back(reason);
        power_on_ = team_.net.Now() - std::min(micros, team_.net.Now());
        seconds_.clear();
        std::string parts;
        for (const std::string& part : broken) {
            parts += part + " ";
        }
        return parts;
    }
    if (what == "tune") {
        std::uint32_t hertz = 0;
        int factor = 0;
        int power = 0;
        words >> hertz >> factor >> power;
        team_.net.Use(0, Setting(hertz, factor, power));
    } else if (what == "send" || what == "usb") {
        std::string hex;
        words >> hex;
        const Bytes bytes = FromHex(hex);
        if (what == "usb") {
            cable.Write(bytes.data(), bytes.size());
        } else {
            device_kit::Message message;
            message.size = bytes.size();
            std::copy(bytes.begin(), bytes.end(), message.bytes.begin());
            team_.net.Send(0, message);
            ++sent;
        }
    } else if (what == "screen") {
        std::string hex;
        words >> screen.is_on >> hex;
        const Bytes bytes = FromHex(hex);
        std::vector<bool> dots;
        for (const std::uint8_t eight : bytes) {
            for (unsigned bit = 0; bit < 8; ++bit) {
                dots.push_back((eight >> bit & 1) != 0);
            }
        }
        if (dots.size() != static_cast<std::size_t>(screen.Width() * screen.Height())) {
            throw std::logic_error("a picture of another size");
        }
        screen.Show(dots);
        ++screen.refreshes;
    } else if (what == "note") {
        notes.push_back(question.substr(5));
    } else {
        throw std::logic_error("the board says " + question);
    }
    return "ok";
}

std::string Bench::Moment(std::uint64_t micros) {
    std::ostringstream out;
    if (hangs) {
        hangs = false;
        return "hang";
    }
    const std::uint64_t before = team_.net.Now();
    while (team_.net.Now() < power_on_ + micros) {
        team_.Tick();
    }
    for (const std::uint64_t second : seconds_) {
        const std::uint64_t moment = second * SimulatedTeam::kSecond;
        if (moment < power_on_) {
            continue;
        }
        out << "gps " << moment - power_on_;
        if (walk.HasFix()) {
            const Position place = ToPosition(walk.GpsPlace());
            out << ' ' << SimulatedClock::kStartOfWalk + second << ' ' << place.latitude << ' '
                << place.longitude << ' ' << int{walk.Satellites()} << ';';
        } else {
            out << " 0;";
        }
    }
    seconds_.clear();
    // Spread over the second.
    samples_due_ += static_cast<double>(team_.net.Now() - before) / SimulatedTeam::kSecond *
                    MotionSensor::kSamplesPerSecond;
    auto& samples = walk.Samples();
    for (; samples_due_ >= 1; --samples_due_) {
        if (!samples.empty()) {
            const Acceleration one = samples.front();
            samples.pop_front();
            out << "move " << one.x << ' ' << one.y << ' ' << one.z << ';';
        }
    }
    const Magnetic field = magnetic.Now();
    out << "field " << field.x << ' ' << field.y << ' ' << field.z << ";press "
        << int{select_down} << ' ' << int{sos_down} << ";battery " << millivolts << ';';
    device_kit::Message message;
    while (radio.Receive(message, 0)) {
        Signal signal;
        radio.ReadSignal(signal);
        out << "hear " << signal.strength_dbm << ' ' << int{signal.to_noise} << ' '
            << Hex(message.bytes.data(), message.size) << ';';
    }
    if (!cable.to_device.empty()) {
        const Bytes bytes(cable.to_device.begin(), cable.to_device.end());
        cable.to_device.clear();
        out << "type " << Hex(bytes.data(), bytes.size()) << ';';
    }
    return out.str();
}
