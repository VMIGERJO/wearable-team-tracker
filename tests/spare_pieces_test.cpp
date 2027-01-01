// Spare pieces that replace lost ones (TT-07).
#include "team_tracker/spare_pieces.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <random>
#include <vector>

using namespace team_tracker;

namespace {

class Spares : public ::testing::Test {
protected:
    // All pieces, with the spare ones behind the others.
    void Make(std::size_t count) {
        pieces.assign(count, {});
        for (PieceBytes& piece : pieces) {
            for (std::uint8_t& byte : piece) {
                byte = static_cast<std::uint8_t>(random());
            }
        }
        for (std::size_t spare = 0; spare < SparesFor(count); ++spare) {
            PieceBytes sum{};
            for (std::size_t i = 0; i < count; ++i) {
                AddToSpare(spare, i, pieces[i], sum);
            }
            pieces.push_back(sum);
        }
    }
    // Gives them in this order, and checks the result.
    void ExpectAllBack(std::size_t count, const std::vector<std::size_t>& order) {
        collector->Begin(count);
        for (std::size_t i = 0; i < count; ++i) {
            ASSERT_FALSE(collector->IsComplete());
            ASSERT_EQ(collector->Add(order[i], pieces[order[i]]), i + 1 == count);
        }
        for (std::size_t i = 0; i < count; ++i) {
            ASSERT_EQ(collector->Data(i), pieces[i]) << "piece " << i << " of " << count;
        }
    }

    std::mt19937 random{1};
    std::vector<PieceBytes> pieces;
    std::unique_ptr<PieceCollector> collector = std::make_unique<PieceCollector>();
};

TEST_F(Spares, TT07_AnyPiecesAreEnoughWhenThereAreAsManyAsTheDataHas) {
    for (std::size_t count = 1; count <= kMostPieces; ++count) {
        Make(count);
        std::vector<std::size_t> order(pieces.size());
        for (std::size_t i = 0; i < order.size(); ++i) {
            order[i] = i;
        }
        ExpectAllBack(count, order);
        // As many spare ones as there are.
        std::reverse(order.begin(), order.end());
        ExpectAllBack(count, order);
        for (int i = 0; i < 5; ++i) {
            std::shuffle(order.begin(), order.end(), random);
            ExpectAllBack(count, order);
        }
    }
}

// Every way to lose three pieces out of eight.
TEST_F(Spares, TT07_EveryCombinationOfLossesOfASmallRoute) {
    constexpr std::size_t kCount = 4;
    Make(kCount);
    ASSERT_EQ(pieces.size(), 9U);
    int combinations = 0;
    for (unsigned kept = 0; kept < 1U << pieces.size(); ++kept) {
        std::vector<std::size_t> order;
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            if ((kept >> i & 1U) != 0) {
                order.push_back(i);
            }
        }
        if (order.size() == kCount) {
            ExpectAllBack(kCount, order);
            ++combinations;
        }
    }
    EXPECT_EQ(combinations, 126);
}

TEST_F(Spares, TT07_TheSamePieceTwiceCountsOnce) {
    Make(3);
    collector->Begin(3);
    EXPECT_FALSE(collector->Add(4, pieces[4]));
    EXPECT_FALSE(collector->Add(4, pieces[4]));
    EXPECT_EQ(collector->Count(), 1U);
    EXPECT_FALSE(collector->Add(0, pieces[0]));
    EXPECT_FALSE(collector->Add(0, pieces[0]));
    EXPECT_TRUE(collector->Add(5, pieces[5]));
    EXPECT_FALSE(collector->Add(1, pieces[1])) << "already complete";
    EXPECT_EQ(collector->Data(1), pieces[1]);
    EXPECT_EQ(collector->Data(2), pieces[2]);
}

TEST_F(Spares, TT07_APieceThatCannotExistIsLeftOut) {
    Make(2);
    collector->Begin(2);
    EXPECT_FALSE(collector->Add(2 + SparesFor(2), pieces[0]));
    EXPECT_EQ(collector->Count(), 0U);
}

TEST_F(Spares, TT07_TheLastPieceOfARouteMayBePartlyEmpty) {
    EXPECT_EQ(PiecesFor(1), 1U);
    EXPECT_EQ(PiecesFor(kPieceBytes), 1U);
    EXPECT_EQ(PiecesFor(kPieceBytes + 1), 2U);
    EXPECT_EQ(PiecesFor(kMostShared), kMostPieces);
}

}  // namespace
