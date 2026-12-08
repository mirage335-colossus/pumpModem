#pragma once

#include "datapump/fast/codec.hpp"
#include <stop_token>
#include <string_view>

namespace datapump::fast {
// The production source is one XZ stream with LZMA2 and CRC32, independent of
// the raw Fast coding API. Reader calls and scratch stay locally bounded.
SourceReader xz_source(SourceReader,std::uint64_t source_quota=256ULL*1024*1024,
                       std::stop_token={});
// Incrementally encodes bounded source chunks as one standard XZ stream.
// Unlike xz_source, this reader has no total source quota and sync-flushes
// after each chunk so callers can transmit an indefinite source live.
SourceReader live_xz_source(SourceReader,std::size_t chunk_bytes,std::stop_token={});
struct PreparedXzSource {
    Bytes encoded;
    std::uint64_t source_bytes=0;
    bool attachment=false;
    SourceDescription source_description() const noexcept { return {source_bytes,attachment}; }
};
// Prepare one bounded immutable XZ stream before opening playback. This keeps
// variable compression work off the live audio producer.
PreparedXzSource prepare_xz_source(SourceReader,std::uint64_t source_quota=256ULL*1024*1024,
                                  std::stop_token={});
// Classify an existing Console attachment envelope without inserting a prefix.
PreparedXzSource prepare_xz_text(std::string_view,std::uint64_t source_quota=256ULL*1024*1024,
                                std::stop_token={});
// Attachment payload sizes exclude the bounded envelope; XZ bytes include it.
PreparedXzSource prepare_xz_attachment(SourceReader,std::string_view filename,
    std::uint64_t content_quota=256ULL*1024*1024,std::stop_token={});
// Decoding is invoked only after physical completion and coding/integrity checks.
Bytes decode_xz(std::span<const std::uint8_t>,std::uint64_t output_quota);
// Bound for this pinned streaming encoder (one block, no intermediate flush),
// for a source whose compressed content is not yet known.
std::uint64_t xz_size_bound(std::uint64_t source_bytes);
// Conservative encoded-size bound for live_xz_source, including per-chunk
// synchronization flush overhead. Short reads are coalesced into chunks.
std::uint64_t live_xz_size_bound(std::uint64_t source_bytes,std::size_t chunk_bytes);
// Streams a local compression prepass without retaining the complete source.
// The returned airtime includes actual XZ bytes and physical end silence;
// source_bps counts original source bytes, not XZ bytes.
TransmitEstimate estimate_xz_transmission(const Profile&,bool encrypted,SourceReader,
    std::uint64_t source_quota=256ULL*1024*1024,std::stop_token={},bool amateur_signed=false,bool mark_tape=false,
    std::size_t attachment_prefix_bytes=0);
}
