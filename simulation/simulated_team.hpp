#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "device_kit/sealed_message.hpp"
#include "simulated_flash.hpp"
#include "simulated_net.hpp"
#include "simulated_walk.hpp"
#include "team_tracker/dead_reckoning.hpp"
#include "team_tracker/jump_check.hpp"
#include "team_tracker/parts.hpp"
#include "team_tracker/step_counter.hpp"
#include "team_tracker/team.hpp"

// How a team is set up over USB: the message that Team::SetUp reads.
std::vector<std::uint8_t> SetupMessage(std::uint8_t own, const device_kit::RadioKey& key,
                                       const std::vector<std::string>& names);

// One invented teammate: someone who walks, with a device that runs the project's own team code.
// Its crystal runs a little too fast or too slow.
class SimulatedMember {
public:
    SimulatedMember(SimulatedNet& net, std::size_t radio, std::uint32_t seed,
                    const team_tracker::Parts& parts, device_kit::Sha256 sha256,
                    const device_kit::Aes256Gcm& cipher);

    void SwitchOff() { team_.reset(); }
    // Returns what Team::Boot says.
    bool SwitchOn();
    bool IsOn() const { return team_ != nullptr; }
    team_tracker::Team& Team() { return *team_; }

    // Call when a second of the simulation has passed, and Poll 20 times in between.
    void Second();
    void Poll();

    SimulatedWalk walk;
    NetRadio radio;
    SimulatedFlash keys;
    SimulatedFlash memory;
    SimulatedFlash setup;
    bool is_sos_down = false;
    team_tracker::HeardSink* heard = nullptr;  // from the next SwitchOn on
    double crystal_error = 0;  // as a share: 20 ppm is 0.00002

private:
    // Microseconds since power-on, as its own crystal counts them.
    class Crystal : public device_kit::Clock {
    public:
        explicit Crystal(SimulatedMember& member) : member_(member) {}
        std::uint64_t NowMicros() override { return At(member_.net_.Now()); }
        std::uint64_t At(std::uint64_t moment) const;

    private:
        SimulatedMember& member_;
    };
    class GpsPulse : public team_tracker::SecondPulse {
    public:
        explicit GpsPulse(SimulatedMember& member) : member_(member) {}
        bool Read(team_tracker::Pulse& pulse) override;

    private:
        SimulatedMember& member_;
    };
    class SosDown : public team_tracker::Buttons {
    public:
        explicit SosDown(SimulatedMember& member) : member_(member) {}
        bool IsDown(team_tracker::Button button) override {
            return button == team_tracker::Button::kSos && member_.is_sos_down;
        }

    private:
        SimulatedMember& member_;
    };

    SimulatedNet& net_;
    std::size_t radio_number_;
    team_tracker::Parts parts_;
    device_kit::Sha256 sha256_;
    device_kit::Aes256Gcm cipher_;
    std::uint64_t device_id_;
    Crystal crystal_{*this};
    GpsPulse pulse_{*this};
    SosDown buttons_{*this};
    std::uint64_t power_on_ = 0;
    std::unique_ptr<team_tracker::Team> team_;
    team_tracker::JumpCheck jumps_;
    team_tracker::StepCounter steps_;
    team_tracker::DeadReckoning reckoning_;
    float magnetic_north_;
};

// Several of them on the same path, with one key.
class SimulatedTeam {
public:
    static constexpr std::uint64_t kTick = 50'000;  // microseconds
    static constexpr std::uint64_t kSecond = 1'000'000;

    explicit SimulatedTeam(std::uint32_t seed) : net(seed) {}

    void Advance(double seconds);
    // One tick of time for the net and the members. Advance does this.
    void Tick();

    SimulatedNet net;
    std::vector<std::unique_ptr<SimulatedMember>> members;
    // Called after every tick.
    std::function<void()> on_tick;
};
