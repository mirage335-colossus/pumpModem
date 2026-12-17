#pragma once

#include "datapump/crypto.hpp"
#include "datapump/fast/amateur_key.hpp"
#include "datapump/fast/profile.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace datapump::fast {

using SourceReader = std::function<std::size_t(std::span<std::uint8_t>)>;
class StreamEncoder;
class StreamDecoder;
enum class SourceEncoding;
namespace testing {
// Reproducible regression waveform only. Never selected by production settings.
StreamEncoder deterministic_encoder(Profile,const Crypto&,SourceReader,std::uint64_t seed);
StreamEncoder deterministic_encoder(Profile,const std::optional<Crypto>&,SourceReader,std::uint64_t seed,SourceEncoding);
// Incomplete receptions retain opaque fixed source areas, including flags and
// padding. Available only after physical end; null for a hole, an absent area,
// or a successfully completed stream whose areas were compacted into its file.
std::optional<Bytes> retained_source_area(const StreamDecoder&,std::uint64_t ordinal);
}
// Readers return zero only at EOF. They never receive a remotely chosen size.
SourceReader file_source(const std::filesystem::path&);
// Owns the caller's local bytes (for text); each read stays within its span.
SourceReader byte_source(Bytes);
std::size_t cycle_intervals(const Profile&);
// LDPC geometry for one locally configured capacity coding cycle.
std::size_t capacity_information_bytes(const Profile&);
std::size_t capacity_coded_bits(const Profile&);
// One source flag is subtracted here; a final cycle additionally needs one
// padding byte. Each cycle uses interleave_depth LDPC frames.
std::size_t capacity_source_bytes_per_cycle(const Profile&,bool encrypted);
// GF(65536) parity symbols (two bytes each), rounded up to even at >=0.3%.
std::size_t capacity_parity_symbols(const Profile&);
struct TransmitEstimate { std::uint64_t intervals=0,samples=0; double seconds=0,source_bps=0; };
struct SourceDescription { std::uint64_t bytes; bool attachment=false; };
// Commitment to the UTC start of the transmitted waveform. The nonce is
// independent per transmission. Private and signed transfers authenticate
// the commitment through their existing transfer-salt authentication.
struct WaveformTimeAnchor {
    std::uint64_t epoch;
    std::array<std::uint8_t,16> nonce;
    std::uint16_t milliseconds=0;
};
// Geometry of bytes supplied directly to StreamEncoder. Includes the private
// whole-source MAC or the AMATEUR signature when selected. Production passes
// encoded XZ bytes here. Use estimate_xz_transmission for original sources.
TransmitEstimate estimate_transmission(const Profile&,bool encrypted,std::uint64_t encoded_bytes,
                                       bool amateur_signed=false,bool mark_tape=false,
                                       std::optional<SourceDescription> source={});
TransmitEstimate estimate_transmission_upper_bound(const Profile&,bool encrypted,std::uint64_t encoded_bound,
                                    bool amateur_signed,bool mark_tape,SourceDescription);

std::size_t ciphertext_bytes(const Profile&);
// In capacity mode there is one group per coding cycle; the returned area
// includes the protected continuation/final flag and final padding.
std::size_t source_bytes_per_group(const Profile&,bool encrypted);

class ReceivedFile {
public:
    // A locally generated, fully sent attachment is saveable without a
    // reception or authentication claim. The caller owns the retention quota.
    static std::shared_ptr<const ReceivedFile> local_attachment(std::string_view filename,Bytes contents);
    ~ReceivedFile();
    std::uint64_t size() const;
    bool is_attachment() const;
    bool authenticated() const;
    bool clipboard_allowed(bool shellcode_mode=false) const;
    bool save_allowed(bool shellcode_mode=false) const;
    // Available only for a successfully authenticated, physically complete
    // reception whose salt contains this epoch and nonce commitment.
    std::optional<std::int64_t> waveform_start_microseconds(
        std::uint64_t epoch,const std::array<std::uint8_t,16>& nonce) const;
    // Received names are safe suggestions and may have been substituted.
    const std::string& filename() const;
    // Loopback checks the original envelope without exposing its raw name.
    bool matches_attachment_prefix(std::string_view expected) const;
    // Exact content bytes; a completed attachment's leading envelope is omitted.
    std::span<const std::uint8_t> bytes() const;
    // Exclusive creation: an existing destination is never overwritten.
    void save(const std::filesystem::path&,bool shellcode_mode=false) const;
private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
    explicit ReceivedFile(std::shared_ptr<Impl>);
    friend class StreamDecoder;
};

struct DecodeSnapshot {
    bool physical_end = false, complete = false, failed = false;
    // A corrupt source area makes the file incomplete, but later fixed areas
    // are still decoded. Fatal bootstrap, quota or internal failures stop work.
    bool decoding_stopped = false;
    bool encrypted = false, authenticated = false;
    // Private groups move from checksum_groups only after the whole-source MAC passes.
    std::uint64_t intervals = 0, authenticated_groups = 0, source_bytes = 0;
    std::uint64_t checksum_groups = 0;
    std::uint64_t corrected_bytes = 0, erased_bytes = 0, spool_bytes = 0;
    // Coding cycles include bootstrap. Spool bytes include fixed holes;
    // verified bytes count only retained integrity-checked opaque source areas.
    std::uint64_t coding_cycles = 0, failed_cycles = 0, verified_bytes = 0;
    std::uint64_t repaired_burst_cycles = 0;
    // LDPC changes are diagnostics until whole-cycle integrity succeeds.
    std::uint64_t ldpc_frames = 0, ldpc_failed_frames = 0, ldpc_iterations = 0, ldpc_changed_bits = 0;
    std::string status = "Waiting for fast stream";
};

enum class CapacityCycleValidation { bootstrap_credential_verified, checksummed };

struct ValidatedCapacityCycle {
    // Zero carries the bootstrap (and the first source area in the public
    // short format). Each timed capacity cycle advances the ordinal,
    // including rejected cycles and cycles that contain erased intervals.
    std::uint64_t wire_ordinal;
    CapacityCycleValidation validation;
    // Complete line-coded physical cycle, including its fixed alignment fill.
    Bytes protected_bits;
};

enum class SourceEncoding { raw, xz };

class StreamEncoder {
public:
    // Encryption is a matching local choice. There is no wire negotiation or
    // fallback between private, signed AMATEUR and public-zero operation.
    // SourceEncoding binds source interpretation into bootstrap integrity;
    // callers supply already encoded bytes (xz_source performs compression).
    StreamEncoder(Profile, const std::optional<Crypto>&, SourceReader,
                  SourceEncoding = SourceEncoding::raw,
                  const std::optional<AmateurKey>& = {});
    StreamEncoder(Profile, const std::optional<Crypto>&, Bytes, SourceDescription,
                 SourceEncoding, const std::optional<AmateurKey>&, bool mark_tape=false,
                 std::optional<WaveformTimeAnchor> waveform_time_anchor={});
    // Incrementally encode ordinary XZ wire data without preparing the
    // complete source. AMATEUR signing reads the local source description at EOF.
    static StreamEncoder stream_xz(Profile, const std::optional<Crypto>&, SourceReader encoded,
                                   std::function<SourceDescription()> describe,
                                   const std::optional<AmateurKey>&, bool mark_tape=false,
                                   std::optional<WaveformTimeAnchor> waveform_time_anchor={});
    ~StreamEncoder();
    StreamEncoder(StreamEncoder&&) noexcept;
    StreamEncoder& operator=(StreamEncoder&&) noexcept;
    bool next_interval(std::span<std::uint8_t> bits);
    std::uint64_t source_bytes() const;
    std::uint64_t intervals_emitted() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    explicit StreamEncoder(std::unique_ptr<Impl>);
    StreamEncoder(Profile,const std::optional<Crypto>&,SourceReader,std::function<Bytes(std::size_t)>,
                  SourceEncoding,const std::optional<AmateurKey>& = {});
    friend StreamEncoder testing::deterministic_encoder(Profile,const Crypto&,SourceReader,std::uint64_t);
    friend StreamEncoder testing::deterministic_encoder(Profile,const std::optional<Crypto>&,SourceReader,std::uint64_t,SourceEncoding);
};

class StreamDecoder {
public:
    // Raw source mode preserves low-level coding vectors and studies; production
    // Session/WAV APIs explicitly request XZ without an automatic raw fallback.
    StreamDecoder(Profile, const std::optional<Crypto>&, std::uint64_t memory_quota = 256ULL*1024*1024,
                  SourceEncoding = SourceEncoding::raw,
                  const std::optional<AmateurKey>& = {}, bool shellcode_mode=false,
                  std::optional<unsigned> decode_threads={});
    ~StreamDecoder();
    StreamDecoder(StreamDecoder&&) noexcept;
    StreamDecoder& operator=(StreamDecoder&&) noexcept;
    // Positive soft values mean one; zero means an unknown timed position.
    void push_interval(std::span<const float> soft_bits);
    // Optional local channel tracking evidence. Only the push that completes
    // an integrity-checked capacity cycle can return its reconstructed bits.
    // This evidence has no effect on source interpretation or completion.
    std::optional<ValidatedCapacityCycle> push_interval_with_feedback(std::span<const float> soft_bits);
    std::optional<ValidatedCapacityCycle> push_interval(std::span<const float> soft_bits,bool request_feedback);
    // Only the DSP's verified terminal or observed loss-of-lock deadline may pass true here.
    // EOF/cancellation pass false and cannot make a source available.
    // XZ source decoding, when locally requested, also waits for this event.
    void finish(bool physical_end);
    DecodeSnapshot snapshot() const;
    std::shared_ptr<const ReceivedFile> result() const;
    // Available only for AMATEUR zeros received with Shellcode mode and
    // complete checked wire geometry at physical end, even if file admission
    // fails. This time reference has no sender authentication.
    std::optional<std::int64_t> public_waveform_start_microseconds(
        std::uint64_t epoch,const std::array<std::uint8_t,16>& nonce) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::optional<ValidatedCapacityCycle> ingest_interval(std::span<const float>,bool want_feedback);
    friend std::optional<Bytes> testing::retained_source_area(const StreamDecoder&,std::uint64_t);
};

namespace testing {
// Deterministic wire-vector hooks. Production obtains salt/key/IV from RAND.
Bytes capacity_whitening_mask(const Profile&,std::size_t bits,std::uint64_t cycle,
    const std::optional<Crypto>& key={},std::span<const std::uint8_t> salt={});
std::size_t capacity_interleave_rotation(const Profile&,std::size_t column);
Bytes seal_group(const Profile&, const Crypto&, std::span<const std::uint8_t> salt,
    std::span<const std::uint8_t> shredding_key,
    std::uint64_t ordinal, std::span<const std::uint8_t> iv,
    std::span<const std::uint8_t> plaintext);
Bytes open_group(const Profile&, const Crypto&, std::span<const std::uint8_t> salt,
    std::span<const std::uint8_t> shredding_key,
    std::uint64_t ordinal, std::span<const std::uint8_t> systematic);
}
}
