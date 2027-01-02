#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "team_tracker/devices.hpp"
#include "team_tracker/frame.hpp"
#include "team_tracker/guide.hpp"
#include "team_tracker/safe_store.hpp"
#include "team_tracker/team.hpp"
#include "team_tracker/tracker.hpp"

namespace team_tracker {

// The codes never change. docs/usb.md describes the messages.
enum class Ask : std::uint8_t {
    kHello = 1,
    kWalks = 2,
    kSlots = 3,
    kBeginRoute = 4,
    kRoutePart = 5,
    kEndWalk = 6,
    kEraseWalks = 7,
    kSetUpTeam = 8,
    kTeam = 9,
};

enum class Refusal : std::uint8_t {
    kUnknown = 1,   // no such message, or not as long as it should be
    kStorage = 2,   // the flash reported an error
    kChanged = 3,   // something was recorded since, or is being recorded
    kTooLong = 4,   // the route does not fit
    kDamaged = 5,   // what arrived is not what was announced. Begin again
    kNoRoute = 6,   // it can't be read as a route. The one before is still there
    kNoTeam = 7,    // it can't be read as a team. The one before is still there
};

// Routes in and walks out, over the USB cable (TT-13), and the team with its positions (TT-01). The computer asks and the device answers, one
// message at a time. Each question can be asked again, so a pulled cable needs no clean-up: the
// computer goes on with the next slot, or the next byte, that it misses.
class Exchange {
public:
    static constexpr std::uint8_t kVersion = 1;
    static constexpr std::size_t kSlotsPerReply = 32;
    static constexpr std::size_t kWalksPerReply = 32;
    // Ending a walk over USB stops the recording. Without a message for this many seconds the
    // cable is out, and a new walk starts by itself.
    static constexpr std::uint32_t kQuiet = 60;

    // All of them must outlive the exchange. Without a team, questions about it are refused.
    Exchange(UsbLink& link, Tracker& tracker, Guide& guide, SafeStore& routes,
             std::uint64_t device_id, Team* team = nullptr)
        : link_(link),
          tracker_(tracker),
          guide_(guide),
          routes_(routes),
          device_id_(device_id),
          team_(team) {}

    // Call after Tracker::Boot. Loads the stored route and follows it, if there is one.
    RouteStatus Boot();
    // Call often. Answers what came in. `now` is in seconds since power-on.
    void Poll(std::uint32_t now);
    // Keeps the route of a teammate in the place of the own one, and follows it. Returns false when
    // it is not complete or can't be read. The own route is then still there.
    bool TakeOffer(const RouteReceiver& offer);

private:
    // A message that is being written, lowest byte of each number first.
    class Reply {
    public:
        template <typename Number>
        void Put(Number value) {
            PutAt(size_, value);
            size_ += sizeof(Number);
        }
        template <typename Number>
        void PutAt(std::size_t at, Number value) {
            for (std::size_t i = 0; i < sizeof(Number); ++i) {
                bytes_[at + i] = static_cast<std::uint8_t>(value >> (8U * i));
            }
        }
        void Clear() { size_ = 0; }
        const std::uint8_t* Data() const { return bytes_.data(); }
        std::size_t Size() const { return size_; }

    private:
        std::array<std::uint8_t, kMostMessage> bytes_{};
        std::size_t size_ = 0;
    };
    struct Question;

    void Answer();
    bool Fill(const Question& question, Refusal& refusal);
    void Hello();
    bool SetUpTeam(const Question& question, Refusal& refusal);
    void ShowTeam();
    bool Walks(std::uint32_t from);
    bool Slots(std::uint32_t from, std::uint32_t to);
    bool BeginRoute(std::uint32_t size, std::uint32_t crc, Refusal& refusal);
    bool RoutePart(std::uint32_t offset, const std::uint8_t* data, std::size_t size,
                   Refusal& refusal);
    bool FinishRoute(Refusal& refusal);
    RouteStatus LoadStored();
    bool MoveTo(std::uint32_t slot);

    UsbLink& link_;
    Tracker& tracker_;
    Guide& guide_;
    SafeStore& routes_;
    std::uint64_t device_id_;
    Team* team_;
    FrameReader reader_;
    Reply reply_;
    // Where the last reply with slots ended, so that the next one need not search from the start.
    device_kit::HashLog::Cursor cursor_;
    std::uint32_t last_message_ = 0;
};

}  // namespace team_tracker
