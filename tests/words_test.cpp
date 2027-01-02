// The short texts of the screen (TT-01, TT-08).
#include "team_tracker/words.hpp"

#include <gtest/gtest.h>

#include <string>

using namespace team_tracker;

namespace {

std::string Metres(float metres) { return Words().Metres(metres).Text(); }
std::string Age(std::uint32_t seconds) { return Words().Age(seconds).Text(); }
std::string Direction(float degrees) { return Words().Direction(degrees).Text(); }

TEST(Words, TT01_DistancesAreShort) {
    EXPECT_EQ(Metres(0), "0m");
    EXPECT_EQ(Metres(999.4F), "999m");
    EXPECT_EQ(Metres(999.6F), "1.0km");
    EXPECT_EQ(Metres(1249), "1.2km");
    EXPECT_EQ(Metres(9949), "9.9km");
    EXPECT_EQ(Metres(9960), "10km");
    EXPECT_EQ(Metres(123456), "123km");
    EXPECT_EQ(Metres(-5), "0m");
}

TEST(Words, TT01_AgesAreAtMostThreeLetters) {
    EXPECT_EQ(Age(99), "99s");
    EXPECT_EQ(Age(100), "1m");
    EXPECT_EQ(Age(5999), "99m");
    EXPECT_EQ(Age(6000), "1h");
    EXPECT_EQ(Age(99 * 3600), "99h");
    EXPECT_EQ(Age(100 * 3600), "4d");
}

TEST(Words, TT01_EightDirections) {
    EXPECT_EQ(Direction(0), "N");
    EXPECT_EQ(Direction(22), "N");
    EXPECT_EQ(Direction(23), "NE");
    EXPECT_EQ(Direction(180), "S");
    EXPECT_EQ(Direction(337), "NW");
    EXPECT_EQ(Direction(359.9F), "N");
    EXPECT_EQ(Direction(-90), "W");
}

TEST(Words, TT01_NamesLoseTheirAccentsButNotTheirLength) {
    EXPECT_STREQ(Plain("Zo\u00eb").Text(), "Zoe");
    EXPECT_STREQ(Plain("\u00c5sa \u00d1u").Text(), "Asa Nu");
    EXPECT_STREQ(Plain("\u0141ukasz").Text(), "?ukasz");
    EXPECT_STREQ(Plain("\u674e").Text(), "?");
    EXPECT_STREQ(Plain("A\xC3").Text(), "A?");  // cut in the middle of a letter
}

TEST(Words, WhatDoesNotFitIsLeftOut) {
    Words words;
    for (int i = 0; i < 200; ++i) {
        words.Add('x');
    }
    EXPECT_EQ(words.Length(), Words::kMost);
    EXPECT_EQ(std::string(words.Text()).size(), Words::kMost);
    EXPECT_STREQ(Words("abcdef").To(3).Text(), "abc");
    EXPECT_STREQ(Words("ab").To(4).Text(), "ab  ");
    EXPECT_STREQ(Words("ab12").EndAt(2, 6).Text(), "ab  12");
    EXPECT_STREQ(Words("ab12").EndAt(2, 3).Text(), "ab12");
}

}  // namespace
