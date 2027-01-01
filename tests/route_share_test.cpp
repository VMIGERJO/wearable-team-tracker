// A route in pieces, from the flash of one device to the memory of another (TT-07).
#include "team_tracker/route_share.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory>
#include <random>
#include <vector>

#include "simulated_flash.hpp"
#include "team_tracker/crc32.hpp"

using namespace team_tracker;

namespace {

class Sharing : public ::testing::Test {
protected:
    void Store(std::size_t size) {
        route.resize(size);
        for (std::uint8_t& byte : route) {
            byte = static_cast<std::uint8_t>(random());
        }
        ASSERT_EQ(store.Mount(), SafeStore::Status::kOk);
        ASSERT_EQ(store.Begin(size, Crc32(route.data(), size)), SafeStore::Status::kOk);
        ASSERT_EQ(store.Add(route.data(), size), SafeStore::Status::kOk);
        ASSERT_EQ(store.Check(), SafeStore::Status::kOk);
        ASSERT_EQ(store.Commit(), SafeStore::Status::kOk);
    }
    std::vector<RoutePiece> AllPieces() {
        std::vector<RoutePiece> pieces;
        EXPECT_TRUE(sender.Begin(store, 2));
        while (sender.IsSending()) {
            RoutePiece piece;
            EXPECT_TRUE(sender.Get(piece));
            pieces.push_back(piece);
            sender.Next();
        }
        return pieces;
    }
    std::vector<std::uint8_t> Received() {
        std::vector<std::uint8_t> all;
        std::array<std::uint8_t, 64> part{};
        for (std::size_t count = 0;
             (count = receiver->Read(all.size(), part.data(), part.size())) > 0;) {
            all.insert(all.end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(count));
        }
        return all;
    }

    std::mt19937 random{3};
    SimulatedFlash flash{18 * device_kit::kSectorSize, 1};
    SafeStore store{flash};
    RouteSender sender;
    std::unique_ptr<RouteReceiver> receiver = std::make_unique<RouteReceiver>();
    std::vector<std::uint8_t> route;
};

// The limit of TT-07: exactly a fifth is lost, in any place. Sizes around the edges of a piece.
TEST_F(Sharing, TT07_CompleteAfterLosingAFifthOfThePieces) {
    for (const std::size_t size : {1U, 159U, 160U, 161U, 774U, 3000U, 6400U, 10240U}) {
        Store(size);
        const std::vector<RoutePiece> pieces = AllPieces();
        const std::size_t lost = (pieces.size() + 4) / 5;
        for (int attempt = 0; attempt < 20; ++attempt) {
            std::vector<bool> is_lost(pieces.size());
            std::fill_n(is_lost.begin(), lost, true);
            std::shuffle(is_lost.begin(), is_lost.end(), random);
            receiver->Clear();
            for (std::size_t i = 0; i < pieces.size(); ++i) {
                if (!is_lost[i]) {
                    receiver->Take(1, pieces[i]);
                }
            }
            ASSERT_TRUE(receiver->IsComplete()) << size;
            ASSERT_EQ(Received(), route) << size;
        }
    }
}

// All of them next to each other, as when someone walks behind a building.
TEST_F(Sharing, TT07_CompleteAfterAGapOfAFifth) {
    Store(3000);
    const std::vector<RoutePiece> pieces = AllPieces();
    const std::size_t lost = (pieces.size() + 4) / 5;
    for (std::size_t start = 0; start + lost <= pieces.size(); ++start) {
        receiver->Clear();
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            if (i < start || i >= start + lost) {
                receiver->Take(1, pieces[i]);
            }
        }
        ASSERT_EQ(Received(), route) << start;
    }
}

TEST_F(Sharing, TT07_TooFewPiecesGiveNoRoute) {
    Store(3000);
    const std::vector<RoutePiece> pieces = AllPieces();
    for (std::size_t i = 0; i + 1 < PiecesFor(3000); ++i) {
        receiver->Take(1, pieces[i]);
    }
    EXPECT_FALSE(receiver->IsComplete());
    EXPECT_TRUE(Received().empty());
    EXPECT_EQ(receiver->Received(), 18U);
    EXPECT_EQ(receiver->Needed(), 19U);
}

TEST_F(Sharing, TT07_ARouteThatDoesNotFitIsNotSent) {
    Store(kMostShared + 1);
    EXPECT_FALSE(sender.Begin(store, 2));
    Store(kMostShared);
    EXPECT_TRUE(sender.Begin(store, 2));
}

TEST_F(Sharing, TT07_WithoutARouteNothingIsSent) {
    ASSERT_EQ(store.Mount(), SafeStore::Status::kOk);
    EXPECT_FALSE(sender.Begin(store, 2));
    RoutePiece piece;
    EXPECT_FALSE(sender.Get(piece));
}

// The pieces would belong to two routes.
TEST_F(Sharing, TT07_StopsWhenTheRouteIsReplaced) {
    Store(3000);
    ASSERT_TRUE(sender.Begin(store, 2));
    RoutePiece piece;
    ASSERT_TRUE(sender.Get(piece));
    Store(3000);
    EXPECT_FALSE(sender.Get(piece));
    EXPECT_FALSE(sender.IsSending());
}

TEST_F(Sharing, TT07_ANewRouteTakesThePlaceOfTheOneBefore) {
    Store(1000);
    const std::vector<RoutePiece> first = AllPieces();
    Store(500);
    const std::vector<RoutePiece> second = AllPieces();
    receiver->Take(1, first[0]);
    receiver->Take(1, first[1]);
    for (const RoutePiece& piece : second) {
        receiver->Take(3, piece);
    }
    EXPECT_EQ(receiver->From(), 3);
    EXPECT_EQ(Received(), route);
}

TEST_F(Sharing, TT07_ARouteWithAWrongChecksumIsDropped) {
    Store(500);
    std::vector<RoutePiece> pieces = AllPieces();
    pieces[1].bytes[7] ^= 1U;
    for (std::size_t i = 0; i < PiecesFor(500); ++i) {
        receiver->Take(1, pieces[i]);
    }
    EXPECT_FALSE(receiver->IsComplete());
    EXPECT_EQ(receiver->From(), 0);
}

}  // namespace
