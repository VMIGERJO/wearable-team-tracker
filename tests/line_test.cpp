#include "team_tracker/line.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <random>
#include <vector>

using namespace team_tracker;

namespace {

// Where the line is closest to a spot, tried at every 10 cm.
float Slowly(const Line& line, const Spot& spot, float from, float to) {
    float best = 1e9F;
    for (float place = from; place <= to; place += 0.1F) {
        best = std::min(best, Distance(line.SpotAt(place), spot));
    }
    return best;
}

TEST(Line, FindsThePlaceAndTheSpot) {
    Line line;
    line.Start({});
    for (const Spot& spot : {Spot{0, 0}, Spot{100, 0}, Spot{100, 50}}) {
        ASSERT_TRUE(line.Add(spot));
    }
    EXPECT_FLOAT_EQ(line.Length(), 150);
    EXPECT_NEAR(line.SpotAt(120).north, 20, 0.01);
    EXPECT_NEAR(line.SpotAt(1000).north, 50, 0.01);
    EXPECT_NEAR(line.SpotAt(-5).east, 0, 0.01);
    const Line::Near near = line.Nearest({110, 30}, 0, 150);
    EXPECT_NEAR(near.distance, 10, 0.01);
    EXPECT_NEAR(near.place, 130, 0.01);
}

TEST(Line, SearchesOnlyBetweenTheTwoPlaces) {
    Line line;
    line.Start({});
    line.Add({0, 0});
    line.Add({1000, 0});
    EXPECT_NEAR(line.Nearest({500, 3}, 0, 200).place, 200, 0.01);
    EXPECT_NEAR(line.Nearest({500, 3}, 700, 900).place, 700, 0.01);
}

// The search skips parts of the line, and must never skip the closest one.
TEST(Line, FindsTheClosestPlaceOfAWindingLine) {
    Line line;
    line.Start({});
    for (int i = 0; i < 400; ++i) {
        const float a = 3.14159F * static_cast<float>(i) / 200;
        const float r = 3000 + 700 * std::sin(5 * a) + 150 * std::sin(31 * a);
        line.Add({r * std::sin(a), r * std::cos(a)});
    }
    std::mt19937 random(3);
    for (int i = 0; i < 40; ++i) {
        const Spot spot{static_cast<float>(random() % 8000) - 4000,
                        static_cast<float>(random() % 8000) - 4000};
        const Line::Near near = line.Nearest(spot, 0, line.Length());
        EXPECT_NEAR(near.distance, Slowly(line, spot, 0, line.Length()), 0.2);
        EXPECT_NEAR(Distance(line.SpotAt(near.place), spot), near.distance, 0.2);
    }
}

TEST(Line, ThinningStaysWithinWhatItReports) {
    const auto line = std::make_unique<Line>();
    const auto before = std::make_unique<Line>();
    std::mt19937 random(4);
    line->Start({});
    Spot spot;
    float direction = 0;
    while (line->Add(spot)) {
        direction += (static_cast<float>(random() % 100) - 49.5F) / 100;
        spot.east += 10 * std::sin(direction);
        spot.north += 10 * std::cos(direction);
    }
    *before = *line;
    line->Thin();
    const float moved = line->Moved();
    EXPECT_LE(line->Count(), Line::kMostPoints * 3 / 4);
    EXPECT_GT(line->Count(), Line::kMostPoints / 4);
    EXPECT_GT(moved, 0);
    EXPECT_LT(moved, 6);
    for (std::size_t i = 0; i < before->Count(); ++i) {
        EXPECT_LE(line->Nearest(before->Point(i), 0, line->Length()).distance, moved + 0.01F);
    }
    EXPECT_NEAR(Distance(line->SpotAt(line->Length()), spot), 10, 0.1);  // the end stays
    line->TurnAround();
    EXPECT_EQ(line->Moved(), moved);
    line->CutAt(line->At(200) + 1);
    EXPECT_LE(line->Moved(), moved);
    line->Thin();  // nothing to do
    EXPECT_EQ(line->Count(), 202U);
}

// A whole day of walking is thinned many times.
TEST(Line, ThinningAgainAndAgainStaysWithinWhatItReports) {
    const auto line = std::make_unique<Line>();
    std::vector<Spot> all;
    line->Start({});
    for (int i = 0; i < 6000; ++i) {
        const auto x = static_cast<float>(i) * 8;
        all.push_back({x, 60 * std::sin(x / 90) + 25 * std::sin(x / 31)});
        if (!line->Add(all.back())) {
            line->Thin();
            line->Add(all.back());
        }
    }
    float furthest = 0;
    for (const Spot& spot : all) {
        furthest = std::max(furthest, line->Nearest(spot, 0, line->Length()).distance);
    }
    EXPECT_GT(furthest, 1);
    EXPECT_LE(furthest, line->Moved());
}

TEST(Line, ACutPieceKeepsWhatWasLeftOutOfIt) {
    const auto line = std::make_unique<Line>();
    line->Start({});
    for (int i = 0; i < 800; ++i) {
        line->Add({static_cast<float>(i) * 10, i % 2 == 0 ? 0.0F : 1.0F});
    }
    line->Thin();
    ASSERT_GT(line->At(1), 15);
    line->CutAt(line->At(1) * 0.9F);
    EXPECT_EQ(line->Count(), 2U);
    EXPECT_GE(line->Moved(), 1);
}

TEST(Line, DirectionsAndTurns) {
    EXPECT_NEAR(Direction({0, 0}, {1, 0}), 90, 0.01);
    EXPECT_NEAR(Direction({0, 0}, {-1, 1}), 315, 0.01);
    EXPECT_NEAR(TurnBetween(350, 10), 20, 0.01);
    EXPECT_NEAR(TurnBetween(10, 350), -20, 0.01);
}

}  // namespace
