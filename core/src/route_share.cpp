#include "team_tracker/route_share.hpp"

#include <algorithm>

#include "team_tracker/crc32.hpp"

namespace team_tracker {

bool RouteSender::Begin(SafeStore& store, std::uint8_t to) {
    if (!store.HasData() || store.Size() > kMostShared) {
        return false;
    }
    store_ = &store;
    to_ = to;
    size_ = store.Size();
    crc_ = store.Crc();
    pieces_ = PiecesFor(size_);
    next_ = 0;
    return true;
}

bool RouteSender::ReadPiece(std::size_t index, PieceBytes& bytes) {
    bytes.fill(0);
    const std::size_t start = index * kPieceBytes;
    const std::size_t size = std::min(kPieceBytes, size_ - start);
    return store_->Read(start, bytes.data(), size) == size;
}

bool RouteSender::Get(RoutePiece& piece) {
    if (store_ == nullptr) {
        return false;
    }
    if (!store_->HasData() || store_->Size() != size_ || store_->Crc() != crc_) {
        Stop();
        return false;
    }
    piece.to = to_;
    piece.index = static_cast<std::uint8_t>(next_);
    piece.size = static_cast<std::uint16_t>(size_);
    piece.crc = crc_;
    if (next_ < pieces_) {
        return ReadPiece(next_, piece.bytes);
    }
    piece.bytes.fill(0);
    PieceBytes data{};
    for (std::size_t i = 0; i < pieces_; ++i) {
        if (!ReadPiece(i, data)) {
            return false;
        }
        AddToSpare(next_ - pieces_, i, data, piece.bytes);
    }
    return true;
}

void RouteSender::Next() {
    ++next_;
    if (next_ == Count()) {
        Stop();
    }
}

void RouteReceiver::Clear() {
    from_ = 0;
    size_ = 0;
    pieces_.Begin(0);
}

void RouteReceiver::Take(std::uint8_t sender, const RoutePiece& piece) {
    if (sender != from_ || piece.size != size_ || piece.crc != crc_) {
        from_ = sender;
        size_ = piece.size;
        crc_ = piece.crc;
        pieces_.Begin(PiecesFor(size_));
    }
    if (!pieces_.Add(piece.index, piece.bytes)) {
        return;
    }
    std::uint32_t crc = 0;
    for (std::size_t i = 0; i < pieces_.Needed(); ++i) {
        crc = Crc32(pieces_.Data(i).data(), std::min(kPieceBytes, size_ - i * kPieceBytes), crc);
    }
    if (crc != crc_) {
        Clear();  // the sender read something else from its flash than it meant to
    }
}

std::size_t RouteReceiver::Read(std::size_t offset, std::uint8_t* data, std::size_t most) const {
    if (!IsComplete() || offset >= size_) {
        return 0;
    }
    const std::size_t count = std::min(most, size_ - offset);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t at = offset + i;
        data[i] = pieces_.Data(at / kPieceBytes)[at % kPieceBytes];
    }
    return count;
}

}  // namespace team_tracker
