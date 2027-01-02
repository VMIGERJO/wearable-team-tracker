#include "team_tracker/pages.hpp"

#include <algorithm>
#include <cmath>

namespace team_tracker {
namespace {

// Contacts of a button bounce for some milliseconds.
constexpr std::uint64_t kSlip = 60'000;
constexpr std::uint64_t kDrawEvery = 500'000;
constexpr int kColumnsForOneLine = 20;

}  // namespace

void Pages::Boot() {
    started_ = woken_ = devices_.clock.NowMicros();
    page_ = functions_.follow_route ? Page::kGuide : Page::kTeam;
    devices_.screen.Switch(true);
}

void Pages::Poll(RecordStatus stored) {
    const std::uint64_t now = devices_.clock.NowMicros();
    if (is_starting_ && now - started_ >= kStartPage) {
        is_starting_ = false;
        must_draw_ = true;
    }
    if (note_until_ != 0 && now >= note_until_) {
        note_until_ = 0;
        must_draw_ = true;
    }
    CheckAlerts(stored);
    ReadButton(now);
    Screen& screen = devices_.screen;
    if (!screen.IsPaper()) {
        const bool stays = now - woken_ < kStaysOn || is_starting_;
        if (is_on_ != stays) {
            is_on_ = stays;
            must_draw_ = must_draw_ || is_on_;
            screen.Switch(is_on_);
        }
        if (!is_on_) {
            return;
        }
    }
    const bool is_guiding = page_ == Page::kGuide && guide_.Mode() != GuideMode::kNone;
    const std::uint64_t every = !screen.IsPaper() ? kDrawEvery
                                : is_guiding      ? kPaperGuiding
                                                  : kPaper;
    if ((must_draw_ || now - drawn_ >= every) && !screen.IsBusy()) {
        must_draw_ = false;
        drawn_ = now;
        Draw();
        if (canvas_.Picture() != picture_ && screen.Refresh()) {
            picture_ = canvas_.Picture();
            ++refreshes_;
        }
    }
}

std::uint32_t Pages::FindAlerts(RecordStatus stored) {
    std::uint32_t alerts = 0;
    const auto add = [&alerts](bool is_so, std::uint32_t alert) { alerts |= is_so ? alert : 0U; };
    add(team_.Sos() == SosState::kCalling, kCallUnanswered);
    add(team_.Sos() == SosState::kConfirmed, kCallAnswered);
    for (std::uint8_t number = 1; number <= team_.Count(); ++number) {
        if (number != team_.Own()) {
            const SosState sos = team_.Row(number).sos;
            add(sos == SosState::kCalling || sos == SosState::kConfirmed, 1U << (kMates + number));
        }
    }
    add(stored == RecordStatus::kFull || stored == RecordStatus::kStorageError, kMemory);
    Guidance guidance;
    add(guide_.Get(guidance) && guidance.is_off, kOffRoute);
    add(team_.Offered().IsComplete(), kOffered);
    return alerts;
}

// A new one puts the screen on. One that is over may come back later as a new one.
void Pages::CheckAlerts(RecordStatus stored) {
    const std::uint32_t now = FindAlerts(stored);
    if ((now & ~alerts_) != 0) {
        woken_ = devices_.clock.NowMicros();
        is_starting_ = false;
    }
    must_draw_ = must_draw_ || now != alerts_;
    alerts_ = now;
    closed_ &= now;
    // Someone who calls for help lights the screen again until the wearer has seen it.
    constexpr std::uint32_t kAllMates = ((1U << kMostMembers) - 1U) << (kMates + 1U);
    if ((alerts_ & ~closed_ & kAllMates) != 0 &&
        devices_.clock.NowMicros() - woken_ >= kRemindsAfter) {
        woken_ = devices_.clock.NowMicros();
    }
}

void Pages::ReadButton(std::uint64_t now) {
    if (devices_.buttons == nullptr) {
        return;
    }
    const bool is_sos = devices_.buttons->IsDown(Button::kSos);
    if (is_sos) {
        woken_ = now;
        sos_since_ = is_sos_down_ ? sos_since_ : now;
    }
    // Tells that it goes to SOS, at the moment that a press becomes a long one.
    const bool was_long = is_sos_down_ && drawn_ - std::min(drawn_, sos_since_) >= kLong;
    must_draw_ = must_draw_ || is_sos != is_sos_down_ || (is_sos && now - sos_since_ >= kLong && !was_long);
    is_sos_down_ = is_sos;

    if (devices_.buttons->IsDown(Button::kSelect)) {
        if (!is_down_) {
            is_down_ = true;
            down_since_ = now;
            only_wakes_ = !is_on_;  // who looks at a dark screen does not know what the press does
        }
        woken_ = down_last_ = now;
        return;
    }
    if (!is_down_ || now - down_last_ < kSlip) {
        return;
    }
    is_down_ = false;
    const std::uint64_t held = down_last_ - down_since_;
    if (only_wakes_ || held >= kTooLong) {
        return;
    }
    must_draw_ = true;
    if (is_starting_) {
        is_starting_ = false;
    } else if (const std::uint32_t open = alerts_ & ~closed_; open != 0) {
        closed_ |= open & (~open + 1U);  // the one that is shown
        if ((open & (~open + 1U)) == kOffered) {
            page_ = Page::kOffer;
        } else if ((open & (~open + 1U)) == kOffRoute) {
            page_ = Page::kGuide;
        }
    } else if (held >= kLong) {
        Act();
    } else {
        Next();
    }
}

bool Pages::Has(Page page) const {
    switch (page) {
        case Page::kGuide:
            return functions_.follow_route;
        case Page::kTeam:
        case Page::kStatus:
            return true;
        case Page::kOffer:
            return team_.Offered().IsComplete();
        case Page::kWalk:
        case Page::kBackToStart:
            return functions_.record_track;
        case Page::kBackToPoint:
            return tracker_.Recorder().SavedPoints() > 0;
        case Page::kShare:
            return team_.IsSetUp() && guide_.HasRoute();
        case Page::kCompass:
            return devices_.calibration != nullptr;
    }
    return false;
}

void Pages::Next() {
    note_until_ = 0;
    if (page_ == Page::kTeam && part_ + 1 < MatePages()) {
        ++part_;
        return;
    }
    part_ = 0;
    constexpr int kPages = static_cast<int>(Page::kStatus) + 1;
    do {
        page_ = static_cast<Page>((static_cast<int>(page_) + 1) % kPages);
    } while (!Has(page_));
}

void Pages::Note(const Words& words) {
    note_ = words;
    note_until_ = devices_.clock.NowMicros() + (devices_.screen.IsPaper() ? kPaperNoteStays : kNoteStays);
}

void Pages::Act() {
    switch (page_) {
        case Page::kGuide:
            if (guide_.Mode() != GuideMode::kNone) {
                guide_.Stop();
            } else if (!guide_.FollowRoute()) {
                Note("No route");
            }
            break;
        case Page::kOffer: {
            const bool is_taken = exchange_.TakeOffer(team_.Offered());
            team_.ForgetOffer();
            page_ = Page::kGuide;
            Note(is_taken ? "New route" : "Not readable");
            break;
        }
        case Page::kWalk:
            if (tracker_.SavePoint() == RecordStatus::kOk) {
                Note(Words("Point ").Number(tracker_.Recorder().SavedPoints()).Add(" saved"));
            } else {
                Note("Not saved");
            }
            break;
        case Page::kBackToStart:
        case Page::kBackToPoint: {
            const std::uint8_t target = page_ == Page::kBackToStart
                                            ? WayBack::kStartOfWalk
                                            : tracker_.Recorder().SavedPoints();
            if (guide_.GoBack(tracker_.Recorder(), target, false)) {
                page_ = Page::kGuide;
            } else {
                Note("No track yet");
            }
            break;
        }
        case Page::kShare:
            Note(team_.ShareRoute(routes_, kEveryone) ? "Sending" : "Can't send");
            break;
        case Page::kCompass:
            devices_.calibration->Begin();
            break;
        case Page::kTeam:
        case Page::kStatus:
            break;
    }
}

void Pages::Draw() {
    canvas_.Clear();
    const bool is_long =
        is_sos_down_ && devices_.clock.NowMicros() - sos_since_ >= kLong;
    const std::uint32_t open = alerts_ & ~closed_;
    if (is_starting_) {
        DrawStart();
    } else if (open != 0) {
        DrawAlert(open & (~open + 1U));
    } else {
        switch (page_) {
            case Page::kGuide:
                DrawGuide();
                break;
            case Page::kTeam:
                DrawTeam();
                break;
            case Page::kOffer:
                DrawOffer("Route offered",
                          Words(Plain(team_.Row(team_.Offered().From()).name))
                              .Add(" sent a route. Hold to follow it."));
                break;
            case Page::kWalk:
                DrawWalk();
                break;
            case Page::kBackToStart:
                DrawOffer("Back to start", "Hold to go back along your track.");
                break;
            case Page::kBackToPoint:
                DrawOffer("Back to point",
                          Words("Hold to go to point ")
                              .Number(tracker_.Recorder().SavedPoints())
                              .Add(", along your track."));
                break;
            case Page::kShare:
                if (team_.Sharing().IsSending()) {
                    DrawOffer("Share route",
                              Words("Sent ")
                                  .Number(static_cast<std::uint32_t>(team_.Sharing().Sent()))
                                  .Add(" of ")
                                  .Number(static_cast<std::uint32_t>(team_.Sharing().Count()))
                                  .Add(" pieces"));
                } else {
                    DrawOffer("Share route", "Hold to send your route to the team.");
                }
                break;
            case Page::kCompass:
                DrawCompass();
                break;
            case Page::kStatus:
                DrawStatus();
                break;
        }
    }
    const int last = canvas_.Rows() - 1;
    if (is_long) {
        const bool is_calling =
            team_.Sos() == SosState::kCalling || team_.Sos() == SosState::kConfirmed;
        canvas_.Write(0, last, is_calling ? "Hold: end SOS" : "Hold: SOS", true);
    } else if (note_until_ != 0) {
        canvas_.Write(0, last, note_, true);
    }
}

// The first thing after power-on (TT-16).
void Pages::DrawStart() {
    Title("Team tracker");
    int row = 1;
    const auto tell = [&](PartState state, const char* absent, const char* broken,
                          const char* effect) {
        if (state != PartState::kWorks) {
            row = canvas_.WriteLines(
                row, Words(state == PartState::kBroken ? broken : absent).Add(effect));
        }
    };
    tell(found_.gps, "No GPS: ", "GPS broken: ", "no track");
    tell(found_.compass, "No compass: ", "Compass broken: ", "arrow only when walking");
    if (devices_.calibration != nullptr &&
        devices_.calibration->State() == CalibrationState::kNone) {
        row = canvas_.WriteLines(row, "Compass not set: arrow only when walking");
    }
    tell(found_.motion, "No step sensor: ", "Step sensor broken: ", "needs GPS all the time");
    if (row == 1) {
        canvas_.WriteLines(row, "All parts found");
    }
}

void Pages::DrawAlert(std::uint32_t alert) {
    int row = 2;
    switch (alert) {
        case kCallUnanswered:
            Title("SOS sent");
            row = canvas_.WriteLines(row, "No answer yet. Sending again every minute.");
            break;
        case kCallAnswered:
            Title("SOS heard");
            row = canvas_.WriteLines(
                row, team_.ConfirmedBy() == 0
                         ? Words("A teammate knows.")
                         : Words(Plain(team_.Row(team_.ConfirmedBy()).name)).Add(" knows."));
            break;
        case kMemory:
            Title("Memory");
            row = canvas_.WriteLines(row, "The track is not being stored. Full or broken.");
            break;
        case kOffRoute:
            DrawGuide();
            return;
        case kOffered:
            DrawOffer("Route offered",
                      Words(Plain(team_.Row(team_.Offered().From()).name)).Add(" sent a route."));
            return;
        default: {
            std::uint8_t number = 1;
            while (number < kMostMembers && alert != 1U << (kMates + number)) {
                ++number;
            }
            const TeamRow mate = team_.Row(number);
            Title(Words("SOS ").Add(Plain(mate.name).Text()));
            if (mate.has_distance) {
                canvas_.Write(0, 2, Words().Metres(mate.distance).Add(' ').Direction(mate.direction));
            } else {
                canvas_.Write(0, 2, mate.has_position ? "No own place" : "Place unknown");
            }
            if (mate.has_position) {
                canvas_.Write(0, 3, Words().Age(mate.age).Add(" ago"));
            }
            row = 4;
            break;
        }
    }
    canvas_.Write(0, std::max(row + 1, canvas_.Rows() - 2), "Press to close");
}

void Pages::DrawOffer(const char* title, const Words& text) {
    Title(title);
    canvas_.WriteLines(2, text);
}

void Pages::DrawGuide() {
    Guidance guidance;
    if (guide_.Mode() == GuideMode::kNone) {
        DrawOffer("Route", guide_.HasRoute() ? "Hold to follow the route." : "No route loaded.");
        return;
    }
    if (!guide_.Get(guidance)) {
        DrawOffer("Route", found_.gps == PartState::kWorks ? "Searching for GPS." : "No GPS.");
        return;
    }
    const std::uint16_t heading = tracker_.TrueHeading();
    float degrees = 0.0F;
    const bool has_arrow = guide_.Arrow(tracker_.HasHeading() ? &heading : nullptr, degrees);
    // Beside the text on a wide screen, and above it on a high one.
    const int arrow_rows = canvas_.IsWide() ? canvas_.Rows() - 2 : canvas_.Rows() / 2;
    const int column = canvas_.IsWide() ? canvas_.Columns() / 2 - 1 : 0;
    int row = canvas_.IsWide() ? 1 : arrow_rows + 1;
    if (guidance.is_off) {
        Title(Words("OFF ROUTE ").Metres(guidance.off));
    } else {
        Title(guide_.Mode() == GuideMode::kRoute ? "Route" : "Way back");
    }
    if (guidance.is_finished) {
        canvas_.WriteLines(2, "You are there.");
        return;
    }
    if (has_arrow) {
        canvas_.Arrow(canvas_.IsWide() ? 0 : 3, 1, arrow_rows, degrees);
    } else {
        canvas_.Write(canvas_.IsWide() ? 0 : 4, canvas_.IsWide() ? 3 : arrow_rows / 2,
                      Words("go ").Direction(guidance.direction));
    }
    if (!guidance.is_off) {
        canvas_.Write(column, row, NameOf(guidance.next));
        canvas_.Write(column, row + 1, Words("in ").Metres(guidance.to_next));
        row += 2;
    }
    canvas_.Write(column, row, Words().Metres(guidance.to_end).Add(" to go"));
    if (tracker_.Here().is_estimated) {
        canvas_.Write(0, canvas_.Rows() - 1,
                      Words("No GPS ~").Metres(tracker_.Here().radius));
    }
}

std::size_t Pages::MatesPerPage() const {
    const int rows = canvas_.Columns() >= kColumnsForOneLine ? canvas_.Rows() : canvas_.Rows() / 2;
    return static_cast<std::size_t>(rows);
}

std::size_t Pages::MatePages() const {
    const std::size_t mates = team_.Count() > 0 ? team_.Count() - 1U : 0U;
    return std::max<std::size_t>((mates + MatesPerPage() - 1) / MatesPerPage(), 1);
}

// Name, distance, direction and age for up to eight teammates (TT-01).
void Pages::DrawTeam() {
    if (!team_.IsSetUp()) {
        DrawOffer("Team", "No team yet. Set it up over USB.");
        return;
    }
    const std::size_t per_page = MatesPerPage();
    std::size_t place = 0;
    for (std::uint8_t number = 1; number <= team_.Count(); ++number) {
        if (number == team_.Own()) {
            continue;
        }
        if (place / per_page == part_) {
            DrawMate(static_cast<int>(place % per_page), team_.Row(number));
        }
        ++place;
    }
}

void Pages::DrawMate(int row, const TeamRow& mate) {
    constexpr std::size_t kName = 8;
    const bool is_calling = mate.sos == SosState::kCalling || mate.sos == SosState::kConfirmed;
    const auto columns = static_cast<std::size_t>(canvas_.Columns());
    Words where;
    if (mate.has_distance) {
        where.Add(mate.is_estimated ? "~" : "").Metres(mate.distance);
        where.EndAt(0, 6).Add(' ').Direction(mate.direction);
    } else {
        where.Add(mate.has_position ? "  ?" : mate.was_heard ? "no place" : "not heard");
    }
    Words line(Plain(mate.name));
    const std::uint32_t age = mate.has_position ? mate.age : mate.heard_ago;
    if (columns >= static_cast<std::size_t>(kColumnsForOneLine)) {
        line.To(kName).Add(where.Text());
        if (mate.was_heard) {
            const std::size_t at = line.To(17).Length();
            line.Age(age).EndAt(at, 21);
        }
        canvas_.Write(0, row, line, is_calling);
        return;
    }
    if (mate.was_heard) {
        const std::size_t at = line.To(columns - 3).Length();
        line.Age(age).EndAt(at, columns);
    }
    canvas_.Write(0, 2 * row, line, is_calling);
    canvas_.Write(2, 2 * row + 1, where);
}

void Pages::DrawWalk() {
    constexpr std::array<const char*, 5> kNames{"", "lying", "upright", "walking", "running"};
    TrackRecorder& recorder = tracker_.Recorder();
    Title(Words("Walk ").Number(recorder.Walk()).Add(recorder.IsRecording() ? "" : " ended"));
    int row = 1;
    if (found_.motion == PartState::kWorks) {
        canvas_.Write(0, row++, Words().Number(tracker_.Steps()).Add(" steps"));
        canvas_.Write(0, row++, kNames[static_cast<std::size_t>(tracker_.Activity())]);
    }
    canvas_.WriteLines(row + 1, "Hold to save this place.");
}

void Pages::DrawCompass() {
    const Words turn("Turn the device slowly in all directions.");
    switch (devices_.calibration->State()) {
        case CalibrationState::kRunning:
            Title(Words("Compass ").Number(devices_.calibration->Progress()).Add('%'));
            canvas_.WriteLines(2, turn);
            return;
        case CalibrationState::kNone:
            DrawOffer("Compass", "Not set yet. Hold to begin.");
            return;
        case CalibrationState::kDone:
            DrawOffer("Compass", "Set. Hold to do it again.");
            return;
        case CalibrationState::kFailed:
            DrawOffer("Compass", "Failed. Stay away from metal. Hold to try again.");
            return;
    }
}

void Pages::DrawStatus() {
    Title("Device");
    int row = 1;
    const auto line = [&](const char* name, PartState state, const Words& value) {
        Words words(name);
        words.To(8);
        words.Add(state == PartState::kNotOnBoard ? "none"
                  : state == PartState::kBroken   ? "broken"
                                                  : value.Text());
        canvas_.Write(0, row++, words, state == PartState::kBroken);
    };
    const std::uint32_t satellites = tracker_.Satellites();
    line("GPS", found_.gps, satellites > 0 ? Words().Number(satellites).Add(" sat") : "search");
    const bool is_set = devices_.calibration == nullptr ||
                        devices_.calibration->State() != CalibrationState::kNone;
    line("Compass", found_.compass,
         !is_set ? "to set" : tracker_.HasHeading() ? "ok" : "silent");
    line("Steps", found_.motion, Words().Number(tracker_.Steps() % 1'000'000));
    line("Radio", team_.RadioWorks() ? PartState::kWorks : PartState::kBroken,
         team_.IsSetUp() ? "ok" : "team?");
    const device_kit::HashLog& log = tracker_.Recorder().Log();
    const std::size_t slots = std::max<std::size_t>(log.CapacitySlots(), 1);
    line("Memory", PartState::kWorks,
         Words().Number(static_cast<std::uint32_t>(tracker_.UsedSlots() * 100 / slots)).Add('%'));
    std::uint16_t millivolts = 0;
    if (devices_.battery != nullptr && devices_.battery->ReadMillivolts(millivolts)) {
        const std::uint32_t hundredths = (millivolts + 5U) / 10U;
        line("Battery", PartState::kWorks,
             Words().Number(hundredths / 100).Add('.').Number(hundredths / 10 % 10)
                 .Number(hundredths % 10).Add('V'));
    }
}

}  // namespace team_tracker
