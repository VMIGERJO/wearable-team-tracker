// Routes in and walks out over a cable that is pulled, on a device that loses its power (TT-13).
#include "team_tracker/exchange.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <random>
#include <string>

#include "board.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_walk.hpp"
#include "team_tracker/parts.hpp"
#include "test_support.hpp"
#include "usb_computer.hpp"

using namespace team_tracker;
using device_kit::kSectorSize;

namespace {

constexpr Functions kFunctions = FunctionsOf(board::kParts);

// What the routes app sends at most: 800 points and 400 turns with texts of 48 characters.
std::string LongestRoute() {
    std::string text = R"({"v":1,"id":"00000000-0000-4000-8000-000000000002","name":")" +
                       std::string(40, 'x') + R"(","dist":99999,"err":30,"pts":[5150099,300173)";
    for (int i = 1; i < 800; ++i) {
        text += i % 2 == 0 ? ",1999,-1999" : ",-1999,-1999";
    }
    text += "],\"cues\":[[0,0,\"Start\"]";
    for (int i = 1; i < 400; ++i) {
        text += ",[" + std::to_string(i * 2 - 1) + ",3,\"" + std::string(48, 'y') + "\"]";
    }
    text += R"(,[799,10,"Finish"]],"rural":[1],"rev":1000000})";
    return text;
}

class UsbExchange : public ::testing::Test {
protected:
    static constexpr std::uint64_t kDevice = 0x7A000001;

    void SetUp() override {
        if (!kFunctions.exchange_over_usb) {
            GTEST_SKIP() << board::kName << " has no track or route to exchange";
        }
        PowerOn();
    }

    void PowerOn() {
        log_flash.RestorePower();
        number_flash.RestorePower();
        route_flash.RestorePower();
        walk.RestartGps();
        walk.Samples().clear();
        clock.PowerOn();
        cable.PlugIn();
        cable.to_device.clear();
        TrackerDevices devices{clock, log_flash};
        devices.gps = &gps;
        devices.motion = board::kParts.motion_sensor ? &motion : nullptr;
        devices.compass = board::kParts.compass ? &compass : nullptr;
        devices.numbers = &number_flash;
        exchange.reset();
        guide = std::make_unique<Guide>();
        tracker.emplace(devices, HostSha256, kDevice);
        routes = std::make_unique<SafeStore>(route_flash);
        ASSERT_EQ(tracker->Boot(), RecordStatus::kOk);
        exchange = std::make_unique<Exchange>(cable, *tracker, *guide, *routes, kDevice);
        exchange->Boot();
    }

    void Seconds(int count) {
        for (; count > 0; --count) {
            walk.AdvanceSecond();
            ASSERT_EQ(tracker->Second(), RecordStatus::kOk);
            guide->Update(tracker->Here(), clock.Uptime());
            exchange->Poll(clock.Uptime());
        }
    }

    // The data of every whole slot of a walk, straight from the flash.
    Bytes Stored(std::uint16_t number) {
        class Sink : public device_kit::SlotSink {
        public:
            explicit Sink(std::uint16_t walk) : walk_(walk) {}
            void OnSlot(const device_kit::SlotBytes& slot) override {
                if ((slot[30] | slot[31] << 8U) == walk_) {
                    bytes.insert(bytes.end(), slot.begin(), slot.begin() + 32);
                }
            }
            Bytes bytes;

        private:
            std::uint16_t walk_;
        } sink(number);
        EXPECT_EQ(tracker->Recorder().Log().ForEach(sink), device_kit::LogStatus::kOk);
        return sink.bytes;
    }

    void EndAndStart() {
        ASSERT_EQ(tracker->EndWalk(), RecordStatus::kOk);
        ASSERT_EQ(tracker->StartWalk(), RecordStatus::kOk);
    }
    std::optional<Bytes> Erase(std::uint16_t last) {
        return computer.Ask(Ask::kEraseWalks, static_cast<std::uint32_t>(tracker->UsedSlots()), last);
    }

    SimulatedFlash log_flash{64 * kSectorSize, 21};
    SimulatedFlash number_flash{2 * kSectorSize, 22};
    SimulatedFlash route_flash{18 * kSectorSize, 23};
    SimulatedWalk walk{21};
    SimulatedGps gps{walk};
    SimulatedMotion motion{walk};
    SimulatedCompass compass{walk};
    SimulatedClock clock{walk};
    SimulatedCable cable;
    std::optional<Tracker> tracker;
    std::unique_ptr<Guide> guide;
    std::unique_ptr<SafeStore> routes;
    std::unique_ptr<Exchange> exchange;
    Computer computer{cable, [this] { exchange->Poll(clock.Uptime()); }};
};

TEST_F(UsbExchange, TT13_SaysWhatItIs) {
    ASSERT_NO_FATAL_FAILURE(Seconds(30));
    const auto hello = computer.Ask(Ask::kHello);
    ASSERT_TRUE(hello);
    ASSERT_EQ(hello->size(), 32U);
    EXPECT_EQ(hello->at(0), 1) << "version";
    EXPECT_EQ(hello->at(1), 1) << "recording";
    EXPECT_EQ(hello->at(2), 1) << "walk";
    EXPECT_EQ(Number32(*hello, 4), kDevice);
    EXPECT_EQ(Number32(*hello, 12), tracker->UsedSlots());
    EXPECT_EQ(Number32(*hello, 16), 64 * kSectorSize / 64);
    EXPECT_EQ(Number32(*hello, 20), 0U) << "no route yet";
    EXPECT_EQ(Number32(*hello, 28), 9 * kSectorSize - 32);
}

TEST_F(UsbExchange, TT13_TheRouteSurvivesAPowerCut) {
    const std::string text = RouteFile("loop.json");
    ASSERT_TRUE(computer.SendRoute(text));
    EXPECT_EQ(guide->Mode(), GuideMode::kRoute);
    ASSERT_NO_FATAL_FAILURE(Seconds(600));
    Guidance before;
    ASSERT_TRUE(guide->Get(before));
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    EXPECT_TRUE(guide->HasRoute());
    ASSERT_NO_FATAL_FAILURE(Seconds(60));
    Guidance after;
    ASSERT_TRUE(guide->Get(after));
    EXPECT_FALSE(after.is_off);
    EXPECT_NEAR(after.to_end, before.to_end - 60 * SimulatedWalk::kUsualSpeed, 40);
}

TEST_F(UsbExchange, TT13_TheRouteGoesOnAfterAPulledCable) {
    const std::string old = RouteFile("out_and_back.json");
    const std::string text = RouteFile("loop.json");
    for (std::size_t bytes = 1;; bytes += 7) {
        ASSERT_TRUE(computer.SendRoute(old));
        cable.PullAfter(bytes);
        const bool complete = computer.SendRoute(text);
        if (!complete) {
            const std::size_t received = routes->Received();
            cable.PlugIn();
            ASSERT_TRUE(computer.SendRoute(text)) << bytes;
            // Either it was stored already, or nothing is sent twice.
            EXPECT_TRUE(computer.began_at == received || computer.began_at == text.size());
        }
        ASSERT_EQ(routes->Crc(), Crc32(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
        cable.PlugIn();
        if (complete) {
            break;
        }
    }
}

// A computer that missed a reply sends the same part again, also when it was the last one.
TEST_F(UsbExchange, TT13_APartOfARouteThatComesTwiceIsStoredOnce) {
    const std::string text = RouteFile("loop.json");
    const auto size = static_cast<std::uint32_t>(text.size());
    const auto send = [&](std::uint32_t from, std::uint32_t to) {
        Bytes part;
        PutNumber32(part, from);
        part.insert(part.end(), text.begin() + from, text.begin() + to);
        return computer.Ask(Ask::kRoutePart, part);
    };
    ASSERT_TRUE(computer.Ask(Ask::kBeginRoute, size,
                             Crc32(reinterpret_cast<const std::uint8_t*>(text.data()), size)));
    for (const std::uint32_t from : {0U, 0U, 400U, 400U}) {
        const std::uint32_t to = from == 0 ? 400U : size;
        const auto reply = send(from, to);
        ASSERT_TRUE(reply) << from;
        EXPECT_EQ(Number32(*reply, 0), to);
    }
    EXPECT_TRUE(guide->HasRoute());
    EXPECT_EQ(routes->Size(), size);
}

TEST_F(UsbExchange, TT13_ARouteThatIsNoneLeavesTheOldOne) {
    ASSERT_TRUE(computer.SendRoute(RouteFile("loop.json")));
    const float length = guide->Followed().line.Length();
    EXPECT_FALSE(computer.SendRoute(R"({"v":2,"pts":[1,1,1,1]})"));
    EXPECT_EQ(computer.refusal, static_cast<int>(Refusal::kNoRoute));
    EXPECT_FLOAT_EQ(guide->Followed().line.Length(), length);
    EXPECT_FALSE(computer.SendRoute(std::string(routes->MostBytes() + 1, ' ')));
    EXPECT_EQ(computer.refusal, static_cast<int>(Refusal::kTooLong));
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    EXPECT_TRUE(guide->HasRoute());
    EXPECT_FLOAT_EQ(guide->Followed().line.Length(), length);
}

TEST_F(UsbExchange, TT13_TheLongestRouteFits) {
    const std::string text = LongestRoute();
    ASSERT_TRUE(computer.SendRoute(text)) << text.size();
}

TEST_F(UsbExchange, TT13_ALongRouteGoesOnWhereItWas) {
    const std::string text = LongestRoute();
    for (const std::size_t bytes : {3000U, 9999U, 20000U}) {
        ASSERT_TRUE(computer.SendRoute(RouteFile("loop.json")));
        cable.PullAfter(bytes);
        ASSERT_FALSE(computer.SendRoute(text));
        const std::size_t received = routes->Received();
        ASSERT_GT(received, 1000U);
        cable.PlugIn();
        ASSERT_TRUE(computer.SendRoute(text));
        EXPECT_EQ(computer.began_at, received);
    }
}

TEST_F(UsbExchange, TT13_ListsTheWalksAndCopiesThem) {
    ASSERT_NO_FATAL_FAILURE(Seconds(700));
    ASSERT_EQ(tracker->SavePoint(), RecordStatus::kOk);
    ASSERT_NO_FATAL_FAILURE(EndAndStart());
    ASSERT_NO_FATAL_FAILURE(Seconds(200));
    const auto walks = computer.Walks();
    ASSERT_EQ(walks.size(), 2U);
    EXPECT_TRUE(walks[0].has_ended);
    EXPECT_FALSE(walks[1].has_ended);
    EXPECT_EQ(walks[1].end, tracker->UsedSlots());
    for (const auto& listed : walks) {
        std::uint32_t next = listed.first;
        Bytes copied;
        ASSERT_TRUE(computer.CopyWalk(listed, next, copied));
        EXPECT_EQ(copied.size(), listed.slots * 32);
        EXPECT_EQ(copied, Stored(listed.number));
    }
}

TEST_F(UsbExchange, TT13_ListsMoreWalksThanFitInOneReply) {
    for (int i = 1; i < 70; ++i) {
        ASSERT_NO_FATAL_FAILURE(EndAndStart());
    }
    const auto walks = computer.Walks();
    ASSERT_EQ(walks.size(), 70U);
    for (std::size_t i = 0; i < walks.size(); ++i) {
        EXPECT_EQ(walks[i].number, i + 1);
        EXPECT_EQ(walks[i].has_ended, i < 69);
    }
}

TEST_F(UsbExchange, TT13_ListsExactlyAsManyWalksAsFitInOneReply) {
    for (int i = 1; i < 32; ++i) {
        ASSERT_NO_FATAL_FAILURE(EndAndStart());
    }
    EXPECT_EQ(computer.Walks().size(), 32U);
}

TEST_F(UsbExchange, TT13_TheCopyGoesOnAfterAPulledCable) {
    ASSERT_NO_FATAL_FAILURE(Seconds(1500));
    ASSERT_EQ(tracker->EndWalk(), RecordStatus::kOk);
    const auto walks = computer.Walks();
    ASSERT_EQ(walks.size(), 1U);
    const Bytes stored = Stored(1);
    std::mt19937 random(5);
    for (int i = 0; i < 100; ++i) {
        std::uint32_t next = walks[0].first;
        Bytes copied;
        cable.PullAfter(random() % 3000 + 1);
        while (!computer.CopyWalk(walks[0], next, copied)) {
            cable.PlugIn();
            cable.PullAfter(random() % 3000 + 1);
        }
        cable.PlugIn();
        ASSERT_EQ(copied, stored);
    }
}

// A slot that was damaged in the flash is left out. The list already tells how many to expect.
TEST_F(UsbExchange, TT13_LeavesOutDamagedSlots) {
    ASSERT_NO_FATAL_FAILURE(Seconds(300));
    ASSERT_EQ(tracker->EndWalk(), RecordStatus::kOk);
    log_flash.FlipBit(5 * 64 + 9, 2);
    log_flash.FlipBit(0, 2);  // the start of the walk
    const auto walks = computer.Walks();
    ASSERT_EQ(walks.size(), 1U);
    EXPECT_EQ(walks[0].number, 1);
    EXPECT_EQ(walks[0].first, 1U);
    std::uint32_t next = walks[0].first;
    Bytes copied;
    ASSERT_TRUE(computer.CopyWalk(walks[0], next, copied));
    EXPECT_EQ(copied.size(), walks[0].slots * 32);
    EXPECT_EQ(copied.size(), (tracker->UsedSlots() - 2) * 32);
}

TEST_F(UsbExchange, TT13_ErasesOnlyWhatTheComputerSaw) {
    ASSERT_NO_FATAL_FAILURE(Seconds(100));
    EXPECT_FALSE(Erase(1)) << "a walk is being recorded";
    EXPECT_EQ(computer.refusal, static_cast<int>(Refusal::kChanged));
    EXPECT_FALSE(computer.Ask(Ask::kEndWalk, 2));
    ASSERT_TRUE(computer.Ask(Ask::kEndWalk, 1));
    EXPECT_TRUE(computer.Ask(Ask::kEndWalk, 1)) << "asked twice";
    EXPECT_FALSE(tracker->Recorder().IsRecording());
    EXPECT_FALSE(computer.Ask(Ask::kEraseWalks, static_cast<std::uint32_t>(tracker->UsedSlots()) - 1, 1));
    EXPECT_EQ(computer.refusal, static_cast<int>(Refusal::kChanged));
    EXPECT_FALSE(Erase(2));
    EXPECT_EQ(computer.Walks().size(), 1U);
    ASSERT_TRUE(Erase(1));
    EXPECT_TRUE(computer.Walks().empty());
    EXPECT_EQ(tracker->UsedSlots(), 0U);
}

TEST_F(UsbExchange, TT13_ReadsTheNewWalkAfterAnErase) {
    ASSERT_NO_FATAL_FAILURE(Seconds(200));
    ASSERT_TRUE(computer.Ask(Ask::kEndWalk, 1));
    std::uint32_t next = 0;
    Bytes copied;
    ASSERT_TRUE(computer.CopyWalk(computer.Walks().at(0), next, copied));
    ASSERT_TRUE(Erase(1));
    // Longer than the first one, and asked from the place where that one ended.
    ASSERT_NO_FATAL_FAILURE(Seconds(600));
    ASSERT_EQ(tracker->EndWalk(), RecordStatus::kOk);
    const Bytes stored = Stored(2);
    const auto reply = computer.Ask(Ask::kSlots, next, next + 2);
    ASSERT_TRUE(reply);
    EXPECT_EQ(Bytes(reply->begin() + 4, reply->end()),
              Bytes(stored.begin() + next * 32, stored.begin() + (next + 2) * 32));
}

TEST_F(UsbExchange, TT13_ANewWalkStartsWhenTheCableIsOut) {
    ASSERT_NO_FATAL_FAILURE(Seconds(100));
    ASSERT_TRUE(computer.Ask(Ask::kEndWalk, 1));
    ASSERT_TRUE(Erase(1));
    for (int i = 0; i < 5; ++i) {
        ASSERT_NO_FATAL_FAILURE(Seconds(50));
        ASSERT_TRUE(computer.Ask(Ask::kHello));
        ASSERT_FALSE(tracker->Recorder().IsRecording()) << "the computer is still there";
    }
    ASSERT_NO_FATAL_FAILURE(Seconds(61));
    ASSERT_TRUE(tracker->Recorder().IsRecording());
    EXPECT_EQ(tracker->Recorder().Walk(), 2) << "no number is used twice";
    ASSERT_NO_FATAL_FAILURE(Seconds(50));
    const auto walks = computer.Walks();
    ASSERT_EQ(walks.size(), 1U);
    EXPECT_GE(walks[0].slots, 5U);
}

TEST_F(UsbExchange, TT13_ThePowerFailsAtAnyMomentOfAnErase) {
    for (std::size_t cut = 1;; ++cut) {
        const std::uint16_t last = tracker->Recorder().Walk();
        ASSERT_NO_FATAL_FAILURE(Seconds(40));
        ASSERT_EQ(tracker->EndWalk(), RecordStatus::kOk);
        bool was_cut = false;
        SimulatedFlash& flash = cut % 2 == 0 ? log_flash : number_flash;
        flash.CutPowerAfter(cut / 2 + 1);
        try {
            ASSERT_TRUE(Erase(last));
        } catch (const PowerCut&) {
            was_cut = true;
        }
        ASSERT_NO_FATAL_FAILURE(PowerOn());
        // Either the walk is still there as a whole, or all of it is gone. Never a part of it with
        // new points behind it.
        ASSERT_TRUE(tracker->Recorder().IsRecording());
        ASSERT_EQ(tracker->Recorder().Walk(), last + 1) << cut;
        const auto walks = computer.Walks();
        ASSERT_LE(walks.size(), 2U);
        ASSERT_EQ(walks.back().number, last + 1);
        ASSERT_TRUE(walks.size() == 1 || walks.front().has_ended);
        if (!was_cut && cut > 200) {
            break;
        }
    }
}

TEST_F(UsbExchange, TT13_AFullLogCanBeCopiedAndErased) {
    for (int second = 0; tracker->Recorder().Log().FreeSlots() > 0; ++second) {
        ASSERT_LT(second, 50000);
        walk.AdvanceSecond();
        tracker->Second();
    }
    const auto walks = computer.Walks();
    ASSERT_EQ(walks.size(), 1U);
    std::uint32_t next = walks[0].first;
    Bytes copied;
    ASSERT_TRUE(computer.CopyWalk(walks[0], next, copied));
    EXPECT_EQ(copied, Stored(1));
    ASSERT_TRUE(computer.Ask(Ask::kEndWalk, 1));
    ASSERT_TRUE(Erase(1));
    ASSERT_NO_FATAL_FAILURE(Seconds(100));
    EXPECT_EQ(tracker->Recorder().Walk(), 2);
    EXPECT_TRUE(tracker->Recorder().IsRecording());
}

TEST_F(UsbExchange, TT13_RecordsOnWithoutTheNumbers) {
    ASSERT_NO_FATAL_FAILURE(Seconds(100));
    exchange.reset();
    number_flash.FailNextRead();
    EXPECT_EQ(tracker->Boot(), RecordStatus::kOk);
    EXPECT_TRUE(tracker->Recorder().IsRecording());
}

TEST_F(UsbExchange, TT13_RefusesWhatItDoesNotKnow) {
    EXPECT_FALSE(computer.Ask(static_cast<Ask>(99)));
    EXPECT_EQ(computer.refusal, static_cast<int>(Refusal::kUnknown));
    EXPECT_FALSE(computer.Ask(Ask::kSlots, 1)) << "too short";
    EXPECT_EQ(computer.refusal, static_cast<int>(Refusal::kUnknown));
    EXPECT_FALSE(computer.Ask(Ask::kRoutePart, 0, 0)) << "no route was announced";
    EXPECT_EQ(computer.refusal, static_cast<int>(Refusal::kDamaged));
    EXPECT_TRUE(computer.Ask(Ask::kSlots, 50, 10));
    EXPECT_TRUE(computer.Ask(Ask::kSlots, 0xFFFFFFFF, 0xFFFFFFFF));
    EXPECT_TRUE(computer.Ask(Ask::kWalks, 0xFFFFFFFF));
}

TEST_F(UsbExchange, TT13_AnyMessageDoesNoHarm) {
    ASSERT_NO_FATAL_FAILURE(Seconds(200));
    std::mt19937 random(6);
    for (int i = 0; i < 5000; ++i) {
        Bytes data(random() % 3 == 0 ? random() % 1000 : random() % 3 * 4);
        for (auto& byte : data) {
            byte = random() % 2 == 0 ? std::uint8_t{0} : static_cast<std::uint8_t>(random());
        }
        computer.Ask(static_cast<Ask>(random() % 11), data);
    }
    ASSERT_NO_FATAL_FAILURE(PowerOn());
    EXPECT_TRUE(computer.Ask(Ask::kHello));
}

}  // namespace
