// Data that is replaced without ever being without (TT-13).
#include "team_tracker/safe_store.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <random>
#include <vector>

#include "simulated_flash.hpp"
#include "team_tracker/crc32.hpp"

using namespace team_tracker;
using Status = SafeStore::Status;
using Bytes = std::vector<std::uint8_t>;

namespace {

Bytes Random(std::size_t size, unsigned seed) {
    std::mt19937 random(seed);
    Bytes bytes(size);
    for (auto& byte : bytes) {
        byte = static_cast<std::uint8_t>(random());
    }
    return bytes;
}

Status Put(SafeStore& store, const Bytes& data, std::size_t part = 100) {
    Status status = store.Begin(data.size(), Crc32(data.data(), data.size()));
    for (std::size_t at = 0; at < data.size() && status == Status::kOk; at += part) {
        status = store.Add(data.data() + at, std::min(part, data.size() - at));
    }
    status = status == Status::kOk ? store.Check() : status;
    return status == Status::kOk ? store.Commit() : status;
}

Bytes Get(SafeStore& store) {
    Bytes data(store.Size());
    for (std::size_t at = 0; at < data.size();) {
        const std::size_t count = store.Read(at, data.data() + at, 77);
        if (count == 0) {
            return {};
        }
        at += count;
    }
    return data;
}

TEST(SafeStore, TT13_KeepsTheNewestThroughRestarts) {
    SimulatedFlash flash(6 * device_kit::kSectorSize, 1);
    for (unsigned i = 0; i < 20; ++i) {
        SafeStore store(flash);
        ASSERT_EQ(store.Mount(), Status::kOk);
        ASSERT_EQ(store.HasData(), i > 0);
        if (i > 0) {
            ASSERT_EQ(Get(store), Random(i * 500, i - 1));
        }
        ASSERT_EQ(Put(store, Random((i + 1) * 500, i), i * 13 + 1), Status::kOk);
        ASSERT_EQ(Get(store), Random((i + 1) * 500, i)) << "without a restart too";
    }
    EXPECT_EQ(flash.IllegalWrites(), 0U);
}

TEST(SafeStore, TT13_HoldsWhatItSaysAndNoMore) {
    SimulatedFlash flash(2 * device_kit::kSectorSize, 1);
    SafeStore store(flash);
    ASSERT_EQ(store.Mount(), Status::kOk);
    EXPECT_EQ(Put(store, Random(store.MostBytes(), 1)), Status::kOk);
    EXPECT_EQ(Put(store, Random(store.MostBytes() + 1, 2)), Status::kTooLong);
    EXPECT_EQ(Put(store, {}), Status::kTooLong);
    EXPECT_EQ(Get(store), Random(store.MostBytes(), 1));
    ASSERT_EQ(store.Begin(10, 0), Status::kOk);
    EXPECT_EQ(store.Add(Random(11, 1).data(), 11), Status::kTooLong);
}

// The number of the older data now says that it is the newest. Its header no longer fits its checksum.
TEST(SafeStore, TT13_ADamagedHeaderDoesNotBringTheOldDataBack) {
    SimulatedFlash flash(4 * device_kit::kSectorSize, 1);
    SafeStore store(flash);
    ASSERT_EQ(store.Mount(), Status::kOk);
    ASSERT_EQ(Put(store, Random(500, 1)), Status::kOk);
    ASSERT_EQ(Put(store, Random(600, 2)), Status::kOk);
    Bytes sector(device_kit::kSectorSize);
    ASSERT_TRUE(flash.Read(0, sector.data(), sector.size()));
    sector[4] = 200;
    ASSERT_TRUE(flash.EraseSector(0));
    ASSERT_TRUE(flash.Write(0, sector.data(), sector.size()));
    ASSERT_EQ(store.Mount(), Status::kOk);
    EXPECT_EQ(Get(store), Random(600, 2));
}

TEST(SafeStore, TT13_APowerCutLeavesTheOldOrTheNew) {
    const Bytes before = Random(3000, 1);
    const Bytes after = Random(5000, 2);
    int olds = 0;
    for (std::size_t cut = 1;; ++cut) {
        SimulatedFlash flash(4 * device_kit::kSectorSize, static_cast<std::uint32_t>(cut));
        bool was_cut = false;
        {
            SafeStore store(flash);
            ASSERT_EQ(store.Mount(), Status::kOk);
            ASSERT_EQ(Put(store, before), Status::kOk);
            flash.CutPowerAfter(cut);
            try {
                ASSERT_EQ(Put(store, after), Status::kOk);
            } catch (const PowerCut&) {
                was_cut = true;
            }
            flash.RestorePower();
        }
        SafeStore store(flash);
        ASSERT_EQ(store.Mount(), Status::kOk);
        const Bytes found = Get(store);
        ASSERT_TRUE(found == before || found == after) << cut;
        olds += found == before;
        ASSERT_EQ(Put(store, after), Status::kOk) << "the next attempt works";
        ASSERT_EQ(Get(store), after);
        if (!was_cut) {
            break;
        }
    }
    EXPECT_GT(olds, 5000);
}

TEST(SafeStore, TT13_DamageIsNoticed) {
    SimulatedFlash flash(2 * device_kit::kSectorSize, 1);
    SafeStore store(flash);
    ASSERT_EQ(store.Mount(), Status::kOk);
    const Bytes old = Random(50, 1);
    ASSERT_EQ(Put(store, old), Status::kOk);
    // On the way in.
    const Bytes wrong = Random(300, 3);
    ASSERT_EQ(store.Begin(wrong.size(), 12345), Status::kOk);
    ASSERT_EQ(store.Add(wrong.data(), wrong.size()), Status::kOk);
    EXPECT_EQ(store.Check(), Status::kDamaged);
    EXPECT_EQ(Get(store), old);
    // By the chip.
    flash.CorruptNextWrite();
    EXPECT_EQ(Put(store, wrong), Status::kDamaged);
    EXPECT_EQ(Get(store), old);
    // Later, in flash. Then the one before is still there.
    ASSERT_EQ(Put(store, wrong), Status::kOk);
    flash.FlipBit(device_kit::kSectorSize + 32 + 40, 3);
    SafeStore again(flash);
    ASSERT_EQ(again.Mount(), Status::kOk);
    EXPECT_EQ(Get(again), old);
    flash.FailNextRead();
    EXPECT_EQ(again.Mount(), Status::kFlashError);
}

}  // namespace
