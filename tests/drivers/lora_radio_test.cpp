#include "team_tracker/drivers/lora_radio.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "simulated_sx1262.hpp"

using namespace team_tracker;
using device_kit::Message;

namespace {

constexpr RadioWiring kPlain{10, 1, 5, 4, Voltage1V8};
constexpr RadioWiring kTwoSwitches{11, 40, 7, 14, Voltage3V0, 33, 27};

Message MessageOf(const std::string& text) {
    Message message;
    message.size = text.size();
    std::copy(text.begin(), text.end(), message.bytes.begin());
    return message;
}
std::string TextOf(const Message& message) {
    return {message.bytes.begin(), message.bytes.begin() + static_cast<std::ptrdiff_t>(message.size)};
}

class ChipClock : public device_kit::Clock {
public:
    explicit ChipClock(SimulatedSx1262& chip) : chip_(chip) {}
    std::uint64_t NowMicros() override { return chip_.micros(); }

private:
    SimulatedSx1262& chip_;
};

struct Lora : ::testing::TestWithParam<RadioWiring> {
    Lora() {
        chip.on_send = [this](const Message& message, std::uint32_t) {
            sent.push_back(TextOf(message));
            to_sender = chip.AntennaToSender();
        };
    }
    void Wait(std::uint32_t ms) {
        for (std::uint32_t i = 0; i < ms; i += 50) {
            chip.delay(50);
            Message message;
            if (radio.Receive(message, 0)) {
                received.push_back(TextOf(message));
            }
        }
    }
    SimulatedSx1262 chip{GetParam()};
    ChipClock clock{chip};
    LoraRadio radio{chip, GetParam(), clock};
    std::vector<std::string> sent;
    std::vector<std::string> received;
    bool to_sender = false;
};

TEST_P(Lora, TT05_ListensWithTheSettingOfTheTeam) {
    ASSERT_TRUE(radio.Begin());
    for (const RadioSetting& setting : kRadioSettings) {
        ASSERT_TRUE(radio.Use(setting));
        EXPECT_TRUE(chip.IsListening());
        EXPECT_NEAR(chip.FrequencyHz(), setting.frequency_hz, 1);
        EXPECT_EQ(chip.Settings().spreading_factor, setting.lora.spreading_factor);
        EXPECT_EQ(chip.Settings().bandwidth_hz, 125'000U);
        EXPECT_EQ(chip.Settings().coding_rate, setting.lora.coding_rate);
        EXPECT_EQ(chip.Settings().preamble_symbols, setting.lora.preamble_symbols);
        EXPECT_TRUE(chip.ChecksMessages());
    }
}

// The chip has a table of power values. At the highest one it gives 22 dBm (158 mW), which only the
// strong band allows. In the usual band 14 dBm is the limit.
TEST_P(Lora, TT06_SendsNoStrongerThanTheBandAllows) {
    ASSERT_TRUE(radio.Begin());
    ASSERT_TRUE(radio.Use(kRadioSettings[kUsualSetting]));
    const auto usual = std::make_pair(chip.PowerAmplifier(), chip.PowerSetting());
    ASSERT_TRUE(radio.Use(kRadioSettings[kStrongSetting]));
    const auto strong = std::make_pair(chip.PowerAmplifier(), chip.PowerSetting());
    EXPECT_NE(usual, strong);
    EXPECT_EQ(strong.second, 22);
}

TEST_P(Lora, TT03_DoesNotWaitWhileItSends) {
    ASSERT_TRUE(radio.Begin());
    const std::uint64_t before = clock.NowMicros();
    ASSERT_TRUE(radio.Send(MessageOf("here")));
    EXPECT_LT(clock.NowMicros() - before, 10'000U);
    EXPECT_EQ(sent, std::vector<std::string>{"here"});
    EXPECT_FALSE(radio.Send(MessageOf("too soon")));
    EXPECT_FALSE(radio.Use(kRadioSettings[kStrongSetting]));
    Wait(200);
    EXPECT_TRUE(chip.IsListening());
    EXPECT_TRUE(radio.Use(kRadioSettings[kStrongSetting]));
    EXPECT_TRUE(radio.Send(MessageOf("again")));
    EXPECT_EQ(sent.size(), 2U);
    EXPECT_EQ(radio.Failures(), 0U);
}

TEST_P(Lora, TT18_ReceivesWithTheSignal) {
    ASSERT_TRUE(radio.Begin());
    Signal signal;
    EXPECT_FALSE(radio.ReadSignal(signal));
    ASSERT_TRUE(chip.Hear(MessageOf("first"), {-97, -38}));
    Wait(50);
    ASSERT_EQ(received, std::vector<std::string>{"first"});
    ASSERT_TRUE(radio.ReadSignal(signal));
    EXPECT_EQ(signal.strength_dbm, -97);
    EXPECT_EQ(signal.to_noise, -38);
    ASSERT_TRUE(chip.Hear(MessageOf("second"), {-60, 40}));
    Wait(50);
    EXPECT_EQ(received.size(), 2U);
}

TEST_P(Lora, TT03_LeavesOutADamagedMessage) {
    ASSERT_TRUE(radio.Begin());
    chip.DamageNextMessage();
    ASSERT_TRUE(chip.Hear(MessageOf("damaged"), {-120, -60}));
    Wait(50);
    EXPECT_TRUE(received.empty());
    EXPECT_EQ(radio.Failures(), 0U);
    ASSERT_TRUE(chip.Hear(MessageOf("whole"), {-120, -60}));
    Wait(50);
    EXPECT_EQ(received, std::vector<std::string>{"whole"});
}

TEST_P(Lora, TT15_ConnectsTheAntennaOnBoardsThatAskForIt) {
    ASSERT_TRUE(radio.Begin());
    EXPECT_TRUE(chip.SwitchesAntenna());
    const bool has_switches = GetParam().send_switch != RADIOLIB_NC;
    EXPECT_EQ(chip.AntennaToReceiver(), has_switches);
    EXPECT_FALSE(chip.AntennaToSender());
    ASSERT_TRUE(radio.Send(MessageOf("here")));
    EXPECT_EQ(to_sender, has_switches);
    EXPECT_FALSE(chip.AntennaToReceiver());
    Wait(300);
    EXPECT_EQ(chip.AntennaToReceiver(), has_switches);
    EXPECT_FALSE(chip.AntennaToSender());
}

TEST_P(Lora, TT15_GivesTheClockOfTheChipItsVoltage) {
    ASSERT_TRUE(radio.Begin());
    EXPECT_EQ(chip.OscillatorVoltage(), GetParam().clock_voltage == Voltage1V8 ? 2 : 6);
}

TEST_P(Lora, TT16_KeepsTryingAChipThatDoesNotAnswer) {
    chip.SetConnected(false);
    const std::uint64_t before = clock.NowMicros();
    EXPECT_FALSE(radio.Begin());
    EXPECT_LT(clock.NowMicros() - before, 50'000U) << "the buttons wait for this";
    EXPECT_FALSE(radio.Send(MessageOf("here")));
    const unsigned failures = radio.Failures();
    Wait(1000);
    EXPECT_EQ(radio.Failures(), failures) << "it should leave two seconds between attempts";
    chip.SetConnected(true);
    Wait(2000);
    EXPECT_TRUE(radio.Send(MessageOf("here")));
}

// A dip in the supply, which the program does not see.
TEST_P(Lora, TT15_StartsAgainAfterTheChipForgotEverything) {
    ASSERT_TRUE(radio.Begin());
    ASSERT_TRUE(radio.Use(kRadioSettings[kFarSetting]));
    ASSERT_TRUE(radio.Send(MessageOf("lost")));
    chip.Restart();
    Wait(3000);
    EXPECT_EQ(radio.Failures(), 1U);
    EXPECT_TRUE(chip.IsListening());
    EXPECT_EQ(chip.Settings().spreading_factor, 10);
}

INSTANTIATE_TEST_SUITE_P(Boards, Lora, ::testing::Values(kPlain, kTwoSwitches),
                         [](const auto& one) {
                             return one.param.send_switch == RADIOLIB_NC ? "TBeamSupreme"
                                                                         : "TEchoLite";
                         });

}  // namespace
