#include "team_tracker/spare_pieces.hpp"

#include <algorithm>

namespace team_tracker {
namespace {

// Multiplying in the field is adding logarithms.
struct Field {
    std::array<std::uint8_t, 510> power{};  // twice, so that a sum of two logarithms fits
    std::array<std::uint8_t, 256> logarithm{};
};

constexpr Field MakeField() {
    Field field;
    unsigned value = 1;
    for (std::size_t i = 0; i < 255; ++i) {
        field.power[i] = static_cast<std::uint8_t>(value);
        field.power[i + 255] = static_cast<std::uint8_t>(value);
        field.logarithm[value] = static_cast<std::uint8_t>(i);
        value <<= 1U;
        if (value > 0xFF) {
            value ^= 0x11DU;  // the polynomial that most Reed-Solomon codes use
        }
    }
    return field;
}

constexpr Field kField = MakeField();

std::uint8_t Inverse(std::uint8_t a) {
    return kField.power[255U - kField.logarithm[a]];
}

std::uint8_t Times(std::uint8_t a, std::uint8_t b) {
    return a == 0 || b == 0
               ? std::uint8_t{0}
               : kField.power[static_cast<std::size_t>(kField.logarithm[a]) + kField.logarithm[b]];
}

// Cauchy's matrix: whichever rows and columns are left, it can be solved.
std::uint8_t FactorOf(std::size_t spare, std::size_t index) {
    static_assert(kMostPieces + kMostSpares <= 256);
    return Inverse(static_cast<std::uint8_t>((kMostPieces + spare) ^ index));
}

// In this field, adding and subtracting are the same.
void AddTimes(std::uint8_t factor, const PieceBytes& from, PieceBytes& to) {
    for (std::size_t i = 0; i < from.size(); ++i) {
        to[i] = static_cast<std::uint8_t>(to[i] ^ Times(factor, from[i]));
    }
}

}  // namespace

void AddToSpare(std::size_t spare, std::size_t index, const PieceBytes& data, PieceBytes& sum) {
    AddTimes(FactorOf(spare, index), data, sum);
}

void PieceCollector::Begin(std::size_t pieces) {
    needed_ = pieces;
    count_ = 0;
}

bool PieceCollector::Add(std::size_t index, const PieceBytes& bytes) {
    const auto end = index_.begin() + static_cast<std::ptrdiff_t>(count_);
    if (IsComplete() || index >= needed_ + SparesFor(needed_) ||
        std::find(index_.begin(), end, index) != end) {
        return false;
    }
    bytes_[count_] = bytes;
    index_[count_] = static_cast<std::uint8_t>(index);
    ++count_;
    if (!IsComplete()) {
        return false;
    }
    Solve();
    return true;
}

// Each spare piece is an equation with the missing pieces as the unknowns. There are as many of
// both. Gauss's method solves them, and works on the pieces where they are.
void PieceCollector::Solve() {
    constexpr std::uint8_t kMissing = 0xFF;
    std::array<std::uint8_t, kMostSpares> spares{};   // places in bytes_
    std::array<std::uint8_t, kMostSpares> unknown{};  // data indices
    std::size_t size = 0;
    place_.fill(kMissing);
    for (std::size_t i = 0; i < count_; ++i) {
        if (index_[i] < needed_) {
            place_[index_[i]] = static_cast<std::uint8_t>(i);
        } else {
            spares[size++] = static_cast<std::uint8_t>(i);
        }
    }
    std::size_t found = 0;
    for (std::size_t i = 0; i < needed_; ++i) {
        if (place_[i] == kMissing) {
            unknown[found++] = static_cast<std::uint8_t>(i);
        }
    }
    std::array<std::array<std::uint8_t, kMostSpares>, kMostSpares> matrix{};
    for (std::size_t row = 0; row < size; ++row) {
        const std::size_t spare = index_[spares[row]] - needed_;
        // What the known pieces gave goes out of the sum.
        for (std::size_t i = 0; i < needed_; ++i) {
            if (place_[i] != kMissing) {
                AddToSpare(spare, i, bytes_[place_[i]], bytes_[spares[row]]);
            }
        }
        for (std::size_t column = 0; column < size; ++column) {
            matrix[row][column] = FactorOf(spare, unknown[column]);
        }
    }
    // No rows have to change places: in this matrix the number on the diagonal is never 0.
    for (std::size_t pivot = 0; pivot < size; ++pivot) {
        PieceBytes& solved = bytes_[spares[pivot]];
        const std::uint8_t scale = Inverse(matrix[pivot][pivot]);
        for (std::uint8_t& value : matrix[pivot]) {
            value = Times(scale, value);
        }
        for (std::uint8_t& value : solved) {
            value = Times(scale, value);
        }
        for (std::size_t row = 0; row < size; ++row) {
            const std::uint8_t factor = matrix[row][pivot];
            if (row == pivot || factor == 0) {
                continue;
            }
            for (std::size_t column = 0; column < size; ++column) {
                matrix[row][column] = static_cast<std::uint8_t>(
                    matrix[row][column] ^ Times(factor, matrix[pivot][column]));
            }
            AddTimes(factor, solved, bytes_[spares[row]]);
        }
        place_[unknown[pivot]] = spares[pivot];
    }
}

}  // namespace team_tracker
