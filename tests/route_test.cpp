// Reading a route in the format of the routes app (TT-08).
#include "team_tracker/route.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <random>
#include <string>

#include "simulated_walk.hpp"
#include "test_support.hpp"

using namespace team_tracker;

namespace {

RouteStatus Read(const std::string& text, Route& route) {
    // A copy of exactly this size, so that the address sanitizer sees one byte too many.
    const auto copy = std::make_unique<char[]>(text.size());
    std::copy(text.begin(), text.end(), copy.get());
    return ReadRoute(copy.get(), text.size(), route);
}

RouteStatus Read(const std::string& text) {
    const auto route = std::make_unique<Route>();
    return Read(text, *route);
}

TEST(ReadRoute, TT08_ReadsWhatTheRoutesAppMade) {
    Route route;
    ASSERT_EQ(Read(RouteFile("loop.json"), route), RouteStatus::kOk);
    EXPECT_NEAR(route.line.Length(), 2430, 5);  // `dist` in the file
    EXPECT_EQ(route.margin, 1);
    ASSERT_EQ(route.cue_count, 7U);
    EXPECT_EQ(route.cues[0].turn, Turn::kSlightLeft);
    EXPECT_EQ(route.cues[2].turn, Turn::kLeft);
    EXPECT_EQ(route.cues[6].turn, Turn::kFinish);
    EXPECT_EQ(route.cues[6].point, route.line.Count() - 1);
    // It is the path of the simulated walker.
    const Path path;
    const Spot corner = route.line.ToSpot(kMapCorner);
    for (std::size_t i = 0; i < route.line.Count(); ++i) {
        const Place place{route.line.Point(i).east - corner.east,
                          route.line.Point(i).north - corner.north};
        const Place on_path = path.At(path.Nearest(place));
        EXPECT_LT(std::hypot(place.east - on_path.east, place.north - on_path.north), 2.5) << i;
    }
}

TEST(ReadRoute, TT08_OrderSpacesAndNewFieldsDoNotMatter) {
    Route route;
    ASSERT_EQ(Read(R"( { "new" : {"a":[1,{"b":"]}\""}],"c":null}, "cues" : [ [ 1 , 3 , "Right, \"path\"" , 5 ] ],
                   "err":4, "more":-1.5e3, "pts" : [ 5000000 , 400000 , 0, 100, -100 ,0 ], "v" : 1 } )",
                   route),
              RouteStatus::kOk);
    EXPECT_EQ(route.line.Count(), 3U);
    EXPECT_EQ(route.margin, 4);
    ASSERT_EQ(route.cue_count, 2U);
    EXPECT_EQ(route.cues[0].turn, Turn::kRight);
    EXPECT_EQ(route.cues[1].turn, Turn::kFinish) << "added when the route has none";
    EXPECT_NEAR(route.line.Point(1).east, 71.5, 0.2);
    EXPECT_NEAR(route.line.Point(2).north, -111.3, 0.3);
}

TEST(ReadRoute, TT08_LeavesOutWhatIsNoTurn) {
    Route route;
    ASSERT_EQ(Read(R"({"v":1,"pts":[0,0,9,9,9,9],"cues":[[0,0,"Start"],[1,1,"On"],[1,42,"New"],[2,10,"Finish"]]})",
                   route),
              RouteStatus::kOk);
    EXPECT_EQ(route.cue_count, 1U);
}

TEST(ReadRoute, TT08_RefusesWhatIsNoRoute) {
    EXPECT_EQ(Read(""), RouteStatus::kNotReadable);
    EXPECT_EQ(Read("[]"), RouteStatus::kNotReadable);
    EXPECT_EQ(Read(R"({"v":2,"pts":[1,1,1,1]})"), RouteStatus::kOtherVersion);
    EXPECT_EQ(Read(R"({"pts":[1,1,1,1]})"), RouteStatus::kOtherVersion);
    EXPECT_EQ(Read(R"({"v":1})"), RouteStatus::kWrong);
    EXPECT_EQ(Read(R"({"v":1,"pts":[1,1]})"), RouteStatus::kWrong);
    EXPECT_EQ(Read(R"({"v":1,"pts":[1,1,1]})"), RouteStatus::kNotReadable);
    EXPECT_EQ(Read(R"({"v":1,"pts":[1,1,1.5,1]})"), RouteStatus::kNotReadable);
    EXPECT_EQ(Read(R"({"v":1,"pts":[1,1,99999999999,1]})"), RouteStatus::kNotReadable);
    EXPECT_EQ(Read(R"({"v":1,"pts":[9000000,1,1,1]})"), RouteStatus::kWrong);
    EXPECT_EQ(Read(R"({"v":1,"pts":[1,1,1,1],"cues":[[2,3,"Right"]]})"), RouteStatus::kWrong);
    EXPECT_EQ(Read(R"({"v":1,"pts":[1,1,1,1],"cues":[[-1,3,"Right"]]})"), RouteStatus::kWrong);
    EXPECT_EQ(Read(R"({"v":1,"pts":[1,1,1,1],"cues":[[1,3,"R"],[0,3,"R"]]})"), RouteStatus::kWrong);
    EXPECT_EQ(Read(R"({"v":1,"pts":[1,1,1,1],"err":5000})"), RouteStatus::kWrong);
    EXPECT_EQ(Read(R"({"v":1,"pts":[1,1,1,1]} x)"), RouteStatus::kNotReadable);
}

std::string LongRoute(std::size_t points, std::size_t turns) {
    std::string text = R"({"v":1,"pts":[5000000,400000)";
    for (std::size_t i = 1; i < points; ++i) {
        text += ",9,9";
    }
    text += "],\"cues\":[[0,0,\"\"]";
    for (std::size_t i = 0; i < turns; ++i) {
        text += ",[" + std::to_string(i + 1) + ",3,\"\"]";
    }
    return text + "]}";
}

TEST(ReadRoute, TT08_RefusesMoreThanFits) {
    EXPECT_EQ(Read(LongRoute(Line::kMostPoints, 399)), RouteStatus::kOk);
    EXPECT_EQ(Read(LongRoute(Line::kMostPoints + 1, 3)), RouteStatus::kTooLong);
    EXPECT_EQ(Read(LongRoute(Line::kMostPoints, 400)), RouteStatus::kTooLong);
    EXPECT_EQ(Read(LongRoute(Line::kMostPoints, 401)), RouteStatus::kTooLong);
}

TEST(ReadRoute, TT08_ACutOffRouteIsNeverAccepted) {
    std::string text = RouteFile("loop.json");
    text.erase(text.find_last_not_of('\n') + 1);
    for (std::size_t size = 0; size < text.size(); ++size) {
        ASSERT_NE(Read(text.substr(0, size)), RouteStatus::kOk) << size;
    }
}

// Whatever comes in, it reads nothing outside the text, and what it accepts can be followed.
TEST(ReadRoute, TT08_DamagedTextDoesNoHarm) {
    const std::string text = RouteFile("out_and_back.json");
    const std::string characters = "{}[]\",:-0123456789e.\\ v\n";
    std::mt19937 random(8);
    Route route;
    int accepted = 0;
    for (int i = 0; i < 5000; ++i) {
        std::string damaged = text;
        for (std::size_t n = random() % 4 + 1; n > 0; --n) {
            const std::size_t at = random() % damaged.size();
            const char character = characters[random() % characters.size()];
            if (random() % 3 == 0) {
                damaged.erase(at, random() % 20);
            } else if (random() % 2 == 0) {
                damaged[at] = character;
            } else {
                damaged.insert(at, 1, character);
            }
        }
        if (Read(damaged, route) != RouteStatus::kOk) {
            continue;
        }
        ++accepted;
        ASSERT_GE(route.line.Count(), 2U);
        ASSERT_GE(route.cue_count, 1U);
        for (std::size_t cue = 0; cue < route.cue_count; ++cue) {
            ASSERT_LT(route.cues[cue].point, route.line.Count());
        }
    }
    EXPECT_GT(accepted, 100);
}

}  // namespace
