#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace team_tracker {

// Data cut into pieces, with spare ones that are calculated from all the others. Any pieces
// together that are as many as the data was cut into give all of it back, whichever they are
// (TT-07).
//
// This is a Reed-Solomon code, as on a CD. Each byte of a spare piece is a sum over the bytes at
// the same place in the data pieces, each multiplied by a factor that belongs to the two pieces.
// Adding and multiplying are done in a field of 256 values, so that a byte stays a byte and every
// multiplication can be undone.
inline constexpr std::size_t kPieceBytes = 160;
inline constexpr std::size_t kMostPieces = 64;  // without the spare ones
inline constexpr std::size_t kMostShared = kMostPieces * kPieceBytes;
using PieceBytes = std::array<std::uint8_t, kPieceBytes>;

constexpr std::size_t PiecesFor(std::size_t bytes) {
    return (bytes + kPieceBytes - 1) / kPieceBytes;
}
// One for every two, and three more, because a short route can lose a few in a row.
constexpr std::size_t SparesFor(std::size_t pieces) { return pieces / 2 + 3; }
inline constexpr std::size_t kMostSpares = SparesFor(kMostPieces);

// Adds what data piece `index` gives to spare piece `spare`. Start with zeros, and do this for all.
void AddToSpare(std::size_t spare, std::size_t index, const PieceBytes& data, PieceBytes& sum);

// Keeps pieces in any order until there are enough.
class PieceCollector {
public:
    // Forgets what it had. `pieces` is from 1 to kMostPieces.
    void Begin(std::size_t pieces);
    // The index of a spare piece goes on after those of the data. Returns true once, when the last
    // one that was needed is in and the data is complete.
    bool Add(std::size_t index, const PieceBytes& bytes);

    std::size_t Needed() const { return needed_; }
    std::size_t Count() const { return count_; }
    bool IsComplete() const { return needed_ > 0 && count_ == needed_; }
    // Piece `index` of the data, once it is complete.
    const PieceBytes& Data(std::size_t index) const { return bytes_[place_[index]]; }

private:
    void Solve();

    std::size_t needed_ = 0;
    std::size_t count_ = 0;
    // In the order in which they came.
    std::array<PieceBytes, kMostPieces> bytes_{};
    std::array<std::uint8_t, kMostPieces> index_{};
    // Where the data piece with this index is in `bytes_`.
    std::array<std::uint8_t, kMostPieces> place_{};
};

}  // namespace team_tracker
