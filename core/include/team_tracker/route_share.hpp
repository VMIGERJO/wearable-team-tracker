#pragma once

#include <cstddef>
#include <cstdint>

#include "team_tracker/safe_store.hpp"
#include "team_tracker/spare_pieces.hpp"
#include "team_tracker/team_message.hpp"

namespace team_tracker {

inline constexpr std::uint8_t kEveryone = 0;

// Cuts the stored route into pieces and calculates the spare ones (TT-07). Needs memory for one
// piece only, because it reads the route again for each spare one.
class RouteSender {
public:
    // Returns false when there is no route, or when it is too long for the radio.
    bool Begin(SafeStore& store, std::uint8_t to);
    void Stop() { store_ = nullptr; }
    bool IsSending() const { return store_ != nullptr; }
    std::size_t Sent() const { return next_; }
    std::size_t Count() const { return pieces_ + SparesFor(pieces_); }
    // Any of them, for the whole route.
    std::size_t Needed() const { return pieces_; }

    // The next piece. Returns false, and stops, when the route was replaced meanwhile.
    bool Get(RoutePiece& piece);
    // It is out, so the one after it is next. Stops after the last.
    void Next();

private:
    bool ReadPiece(std::size_t index, PieceBytes& bytes);

    SafeStore* store_ = nullptr;
    std::uint8_t to_ = kEveryone;
    std::size_t size_ = 0;
    std::uint32_t crc_ = 0;
    std::size_t pieces_ = 0;
    std::size_t next_ = 0;
};

// Collects the pieces of one route. A piece of another one starts again with that one.
class RouteReceiver {
public:
    void Take(std::uint8_t sender, const RoutePiece& piece);
    void Clear();

    std::uint8_t From() const { return from_; }  // 0 when there is nothing
    std::size_t Needed() const { return pieces_.Needed(); }
    std::size_t Received() const { return pieces_.Count(); }
    bool IsComplete() const { return from_ != 0 && pieces_.IsComplete(); }

    std::size_t Size() const { return size_; }
    std::uint32_t Crc() const { return crc_; }
    // Once it is complete. Returns how many bytes were read, and 0 at the end.
    std::size_t Read(std::size_t offset, std::uint8_t* data, std::size_t most) const;

private:
    std::uint8_t from_ = 0;
    std::size_t size_ = 0;
    std::uint32_t crc_ = 0;
    PieceCollector pieces_;
};

}  // namespace team_tracker
