// What each board can do follows from its list of parts (TT-15). The expected values are the table
// in docs/boards.md.
#include "team_tracker/parts.hpp"

#include <gtest/gtest.h>

#include <map>
#include <string>

#include "board.hpp"

using namespace team_tracker;

namespace {

struct Row {
    bool track;
    bool route;
    Arrow arrow;
    bool without_gps;
    bool activity;
    bool usb;
};

TEST(Parts, TT15_EachBoardHasTheFunctionsOfItsVersion) {
    const std::map<std::string, Row> table{
        {"t_beam_supreme", {true, true, Arrow::kAlways, true, true, true}},
        {"t_echo_lite", {true, true, Arrow::kWhileMoving, false, false, true}},
        {"cold_chain", {false, false, Arrow::kNever, false, false, false}},
    };
    const auto row = table.find(BOARD_FOLDER);
    if (row == table.end()) {
        GTEST_SKIP() << "a board that the table does not have yet";
    }
    constexpr Functions functions = FunctionsOf(board::kParts);
    EXPECT_TRUE(functions.share_position);
    EXPECT_EQ(functions.record_track, row->second.track);
    EXPECT_EQ(functions.follow_route, row->second.route);
    EXPECT_EQ(functions.direction_arrow, row->second.arrow);
    EXPECT_EQ(functions.continue_without_gps, row->second.without_gps);
    EXPECT_EQ(functions.recognise_activity, row->second.activity);
    EXPECT_EQ(functions.exchange_over_usb, row->second.usb);
}

TEST(Parts, TT15_AddingPartsToTheLightBoardGivesItTheMissingFunctions) {
    Parts parts{true, false, false, true, true, true};
    EXPECT_FALSE(FunctionsOf(parts).continue_without_gps);
    parts.motion_sensor = true;
    parts.compass = true;
    EXPECT_TRUE(FunctionsOf(parts).continue_without_gps);
    EXPECT_EQ(FunctionsOf(parts).direction_arrow, Arrow::kAlways);
}

}  // namespace
