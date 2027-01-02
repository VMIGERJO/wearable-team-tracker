#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "device_kit/radio.hpp"
#include "team_tracker/calibration.hpp"
#include "team_tracker/canvas.hpp"
#include "team_tracker/devices.hpp"
#include "team_tracker/exchange.hpp"
#include "team_tracker/guide.hpp"
#include "team_tracker/parts.hpp"
#include "team_tracker/team.hpp"
#include "team_tracker/tracker.hpp"

namespace team_tracker {

// Whether the device has a part, and whether it answers.
enum class PartState : std::uint8_t { kWorks, kNotOnBoard, kBroken };

// What the board turned out to have at power-on (TT-16).
struct FoundParts {
    PartState gps = PartState::kNotOnBoard;
    PartState motion = PartState::kNotOnBoard;
    PartState compass = PartState::kNotOnBoard;
};

struct PagesDevices {
    Screen& screen;
    device_kit::Clock& clock;
    Buttons* buttons = nullptr;
    Battery* battery = nullptr;
    Calibration* calibration = nullptr;
};

// What the wearer sees and does. A short press of the select button goes to the next page, and a
// press of about a second does what the page offers. On a board with one button that button is the
// one for SOS too, which takes three seconds (TT-04).
class Pages {
public:
    enum class Page : std::uint8_t {
        kGuide,
        kTeam,
        kOffer,  // a route of a teammate
        kWalk,
        kBackToStart,
        kBackToPoint,
        kShare,
        kCompass,
        kStatus,
    };
    static constexpr std::uint64_t kSecond = 1'000'000;
    static constexpr std::uint64_t kLong = 700'000;       // from here on a press is a long one
    static constexpr std::uint64_t kTooLong = 2'500'000;  // on its way to SOS
    static constexpr std::uint64_t kStaysOn = 30 * kSecond;   // without a button (TT-17)
    static constexpr std::uint64_t kStartPage = 12 * kSecond;  // what is missing, after power-on
    static constexpr std::uint64_t kNoteStays = 4 * kSecond;
    static constexpr std::uint64_t kPaperNoteStays = 10 * kSecond;
    static constexpr std::uint64_t kRemindsAfter = 60 * kSecond;
    // For a screen of paper. A button or a warning draws at once.
    static constexpr std::uint64_t kPaper = 60 * kSecond;
    static constexpr std::uint64_t kPaperGuiding = 20 * kSecond;

    Pages(const PagesDevices& devices, const Functions& functions, const FoundParts& found,
          Tracker& tracker, Guide& guide, Team& team, Exchange& exchange, SafeStore& routes)
        : devices_(devices),
          canvas_(devices.screen),
          functions_(functions),
          found_(found),
          tracker_(tracker),
          guide_(guide),
          team_(team),
          exchange_(exchange),
          routes_(routes) {}

    // After every start, when the others have started.
    void Boot();
    // Call at least 20 times a second. `stored` is what Tracker::Second said last.
    void Poll(RecordStatus stored);

    Page Current() const { return page_; }
    bool IsOn() const { return is_on_; }
    std::uint32_t Refreshes() const { return refreshes_; }

private:
    // Each is a bit, the most urgent first. Teammate n who calls for help has bit kMates + n.
    enum Alert : std::uint32_t {
        kCallUnanswered = 1U << 0U,
        kCallAnswered = 1U << 1U,
        kMemory = 1U << 11U,
        kOffRoute = 1U << 12U,
        kOffered = 1U << 13U,
    };
    static constexpr std::uint32_t kMates = 1;

    std::uint32_t FindAlerts(RecordStatus stored);
    void CheckAlerts(RecordStatus stored);
    void ReadButton(std::uint64_t now);
    void Next();
    bool Has(Page page) const;
    void Act();
    void Note(const Words& words);
    std::size_t MatesPerPage() const;
    std::size_t MatePages() const;

    void Draw();
    void DrawStart();
    void DrawAlert(std::uint32_t alert);
    void DrawGuide();
    void DrawTeam();
    void DrawMate(int row, const TeamRow& mate);
    void DrawWalk();
    void DrawCompass();
    void DrawStatus();
    void DrawOffer(const char* title, const Words& text);
    void Title(const Words& words) { canvas_.Write(0, 0, words, true); }

    PagesDevices devices_;
    Canvas canvas_;
    Functions functions_;
    FoundParts found_;
    Tracker& tracker_;
    Guide& guide_;
    Team& team_;
    Exchange& exchange_;
    SafeStore& routes_;

    Page page_ = Page::kGuide;
    std::size_t part_ = 0;  // of the list of teammates, when it does not fit on one screen
    bool is_starting_ = true;
    std::uint64_t started_ = 0;
    bool is_on_ = true;
    std::uint64_t woken_ = 0;
    bool is_down_ = false;
    bool only_wakes_ = false;
    std::uint64_t down_since_ = 0;
    std::uint64_t down_last_ = 0;
    bool is_sos_down_ = false;
    std::uint64_t sos_since_ = 0;
    std::uint32_t alerts_ = 0;
    std::uint32_t closed_ = 0;  // those that the wearer has seen
    Words note_;
    std::uint64_t note_until_ = 0;
    bool must_draw_ = true;
    std::uint64_t drawn_ = 0;
    std::uint32_t picture_ = 0;
    std::uint32_t refreshes_ = 0;
};

}  // namespace team_tracker
