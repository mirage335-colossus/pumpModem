#include "datapump/virtual_radio/flac.hpp"

#include <algorithm>
#include <cstring>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace datapump::virtual_radio {
namespace {

using Byte = unsigned char;
using S32 = std::int32_t;
struct Encoder;
struct Decoder;
struct Metadata;

using EWrite = int (*)(const Encoder*, const Byte*, std::size_t, unsigned, unsigned, void*);
using ESeek = int (*)(const Encoder*, std::uint64_t, void*);
using ETell = int (*)(const Encoder*, std::uint64_t*, void*);
using EMeta = void (*)(const Encoder*, const Metadata*, void*);
using DRead = int (*)(const Decoder*, Byte*, std::size_t*, void*);
using DSeek = int (*)(const Decoder*, std::uint64_t, void*);
using DTell = int (*)(const Decoder*, std::uint64_t*, void*);
using DLength = int (*)(const Decoder*, std::uint64_t*, void*);
using DEof = int (*)(const Decoder*, void*);
using DWrite = int (*)(const Decoder*, const void*, const S32* const[], void*);
using DMeta = void (*)(const Decoder*, const Metadata*, void*);
using DError = void (*)(const Decoder*, int, void*);

struct Api {
#if defined(_WIN32)
    HMODULE library{};
#else
    void* library{};
#endif
    Encoder* (*encoder_new)(){};
    void (*encoder_delete)(Encoder*){};
    int (*set_verify)(Encoder*, int){};
    int (*set_level)(Encoder*, unsigned){};
    int (*set_channels)(Encoder*, unsigned){};
    int (*set_bps)(Encoder*, unsigned){};
    int (*set_rate)(Encoder*, unsigned){};
    int (*set_total)(Encoder*, std::uint64_t){};
    int (*encoder_init)(Encoder*, EWrite, ESeek, ETell, EMeta, void*){};
    int (*process)(Encoder*, const S32[], unsigned){};
    int (*encoder_finish)(Encoder*){};
    Decoder* (*decoder_new)(){};
    void (*decoder_delete)(Decoder*){};
    int (*set_md5)(Decoder*, int){};
    int (*decoder_init)(Decoder*, DRead, DSeek, DTell, DLength, DEof,
                        DWrite, DMeta, DError, void*){};
    int (*decode_all)(Decoder*){};
    int (*decoder_finish)(Decoder*){};
    unsigned (*get_channels)(const Decoder*){};
    unsigned (*get_bps)(const Decoder*){};
    unsigned (*get_rate)(const Decoder*){};
    std::uint64_t (*get_total)(const Decoder*){};
    unsigned (*get_blocksize)(const Decoder*){};
    int (*get_decode_position)(const Decoder*, std::uint64_t*){};
    bool ready{};

    template<class T> bool load(T& out, const char* name) {
#if defined(_WIN32)
        out = reinterpret_cast<T>(GetProcAddress(library, name));
#else
        out = reinterpret_cast<T>(dlsym(library, name));
#endif
        return out != nullptr;
    }
    Api() {
#if defined(_WIN32)
        const char* names[] = {"libFLAC.dll", "FLAC.dll"};
        for (auto name : names) if ((library = LoadLibraryA(name))) break;
#else
        const char* names[] = {"libFLAC.so.14", "libFLAC.so.12", "libFLAC.so"};
        for (auto name : names) if ((library = dlopen(name, RTLD_NOW | RTLD_LOCAL))) break;
#endif
        if (!library) return;
        ready = load(encoder_new, "FLAC__stream_encoder_new") &&
            load(encoder_delete, "FLAC__stream_encoder_delete") &&
            load(set_verify, "FLAC__stream_encoder_set_verify") &&
            load(set_level, "FLAC__stream_encoder_set_compression_level") &&
            load(set_channels, "FLAC__stream_encoder_set_channels") &&
            load(set_bps, "FLAC__stream_encoder_set_bits_per_sample") &&
            load(set_rate, "FLAC__stream_encoder_set_sample_rate") &&
            load(set_total, "FLAC__stream_encoder_set_total_samples_estimate") &&
            load(encoder_init, "FLAC__stream_encoder_init_stream") &&
            load(process, "FLAC__stream_encoder_process_interleaved") &&
            load(encoder_finish, "FLAC__stream_encoder_finish") &&
            load(decoder_new, "FLAC__stream_decoder_new") &&
            load(decoder_delete, "FLAC__stream_decoder_delete") &&
            load(set_md5, "FLAC__stream_decoder_set_md5_checking") &&
            load(decoder_init, "FLAC__stream_decoder_init_stream") &&
            load(decode_all, "FLAC__stream_decoder_process_until_end_of_stream") &&
            load(decoder_finish, "FLAC__stream_decoder_finish") &&
            load(get_channels, "FLAC__stream_decoder_get_channels") &&
            load(get_bps, "FLAC__stream_decoder_get_bits_per_sample") &&
            load(get_rate, "FLAC__stream_decoder_get_sample_rate") &&
            load(get_total, "FLAC__stream_decoder_get_total_samples") &&
            load(get_blocksize, "FLAC__stream_decoder_get_blocksize") &&
            load(get_decode_position, "FLAC__stream_decoder_get_decode_position");
    }
};

Api& api() { static Api value; return value; }
constexpr std::size_t max_samples = 48'000;
constexpr std::size_t max_starter_samples = 48'000 * 300;
constexpr std::size_t max_starter_bytes = 32U << 20;

struct EncodeState { std::vector<std::byte> bytes; std::size_t cursor{}; bool failed{}; };
int write_encoded(const Encoder*, const Byte* data, std::size_t n, unsigned, unsigned,
                  void* opaque) {
    auto& s = *static_cast<EncodeState*>(opaque);
    constexpr std::size_t max_encoded = 1U << 20;
    if (s.cursor > max_encoded || n > max_encoded - s.cursor) { s.failed = true; return 1; }
    auto begin = reinterpret_cast<const std::byte*>(data);
    if (s.cursor + n > s.bytes.size()) s.bytes.resize(s.cursor + n);
    std::memcpy(s.bytes.data() + s.cursor, begin, n);
    s.cursor += n;
    return 0;
}
int seek_encoded(const Encoder*, std::uint64_t offset, void* opaque) {
    auto& s = *static_cast<EncodeState*>(opaque);
    if (offset > s.bytes.size()) return 1;
    s.cursor = static_cast<std::size_t>(offset);
    return 0;
}
int tell_encoded(const Encoder*, std::uint64_t* offset, void* opaque) {
    if (!offset) return 1;
    *offset = static_cast<EncodeState*>(opaque)->cursor;
    return 0;
}

struct StreamInfo { std::size_t samples{}; std::size_t audio_offset{}; };
std::uint32_t be24(const std::byte* p) {
    return (std::to_integer<std::uint32_t>(p[0]) << 16) |
        (std::to_integer<std::uint32_t>(p[1]) << 8) | std::to_integer<std::uint32_t>(p[2]);
}
StreamInfo inspect_streaminfo(std::span<const std::byte> bytes, std::size_t limit_samples,
                              std::size_t limit_bytes) {
    if (bytes.size() < 4 || std::memcmp(bytes.data(), "fLaC", 4) != 0 ||
        bytes.size() > limit_bytes)
        throw std::invalid_argument("invalid or oversized FLAC stream");
    std::size_t pos = 4;
    bool last = false;
    bool first = true;
    std::size_t sample_count = 0;
    while (!last) {
        if (bytes.size() - pos < 4) throw std::invalid_argument("truncated FLAC metadata");
        const unsigned header = std::to_integer<unsigned>(bytes[pos]);
        last = (header & 0x80U) != 0;
        const unsigned type = header & 0x7fU;
        const std::size_t length = be24(bytes.data() + pos + 1);
        pos += 4;
        if (length > bytes.size() - pos) throw std::invalid_argument("truncated FLAC metadata block");
        if (first && (type != 0 || length != 34))
            throw std::invalid_argument("FLAC must begin with a canonical 34-byte STREAMINFO block");
        if (type == 0) {
            if (!first) throw std::invalid_argument("duplicate FLAC STREAMINFO block");
            const auto* d = bytes.data() + pos;
            const unsigned rate = (std::to_integer<unsigned>(d[10]) << 12) |
                (std::to_integer<unsigned>(d[11]) << 4) |
                (std::to_integer<unsigned>(d[12]) >> 4);
            const unsigned channels = ((std::to_integer<unsigned>(d[12]) >> 1) & 7U) + 1;
            const unsigned bits = (((std::to_integer<unsigned>(d[12]) & 1U) << 4) |
                                   (std::to_integer<unsigned>(d[13]) >> 4)) + 1;
            const std::uint64_t total =
                (static_cast<std::uint64_t>(std::to_integer<unsigned>(d[13]) & 0x0fU) << 32) |
                (static_cast<std::uint64_t>(std::to_integer<unsigned>(d[14])) << 24) |
                (static_cast<std::uint64_t>(std::to_integer<unsigned>(d[15])) << 16) |
                (static_cast<std::uint64_t>(std::to_integer<unsigned>(d[16])) << 8) |
                std::to_integer<unsigned>(d[17]);
            bool has_md5 = false;
            for (std::size_t i = 18; i < 34; ++i) has_md5 |= d[i] != std::byte{0};
            if (rate != 48'000 || channels != 1 || bits != 16 || total == 0 ||
                total > limit_samples || !has_md5)
                throw std::invalid_argument("FLAC STREAMINFO must contain bounded 48 kHz mono s16 with MD5");
            sample_count = static_cast<std::size_t>(total);
        }
        first = false;
        pos += length;
    }
    if (first || !sample_count) throw std::invalid_argument("missing FLAC STREAMINFO");
    return {sample_count, pos};
}

struct DecodeState {
    std::span<const std::byte> bytes;
    std::size_t cursor{};
    std::size_t expected{};
    std::vector<std::int16_t> samples;
    bool failed{};
};
int read_encoded(const Decoder*, Byte* out, std::size_t* n, void* opaque) {
    auto& s = *static_cast<DecodeState*>(opaque);
    if (!n || !*n) return 2;
    if (s.cursor == s.bytes.size()) { *n = 0; return 1; }
    const std::size_t count = std::min(*n, s.bytes.size() - s.cursor);
    std::memcpy(out, s.bytes.data() + s.cursor, count);
    s.cursor += count;
    *n = count;
    return 0;
}
int write_decoded(const Decoder* decoder, const void*, const S32* const channels[], void* opaque) {
    auto& s = *static_cast<DecodeState*>(opaque);
    if (!channels || !channels[0]) { s.failed = true; return 1; }
    auto& a = api();
    const unsigned blocksize = a.get_blocksize(decoder);
    if (blocksize == 0 || blocksize > 65'535 || a.get_channels(decoder) != 1 ||
        a.get_bps(decoder) != 16 || a.get_rate(decoder) != 48'000 ||
        blocksize > s.expected - std::min(s.expected, s.samples.size())) {
        s.failed = true;
        return 1;
    }
    for (unsigned i = 0; i < blocksize; ++i) {
        const S32 v = channels[0][i];
        if (v < std::numeric_limits<std::int16_t>::min() ||
            v > std::numeric_limits<std::int16_t>::max()) { s.failed = true; return 1; }
        s.samples.push_back(static_cast<std::int16_t>(v));
    }
    return 0;
}
int tell_decoded(const Decoder*, std::uint64_t* offset, void* opaque) {
    if (!offset) return 1;
    *offset = static_cast<DecodeState*>(opaque)->cursor;
    return 0;
}
void decode_error(const Decoder*, int, void* opaque) { static_cast<DecodeState*>(opaque)->failed = true; }

struct EncoderOwner {
    Api& a; Encoder* p{};
    ~EncoderOwner() { if (p) a.encoder_delete(p); }
};
struct DecoderOwner {
    Api& a; Decoder* p{}; bool initialized{};
    ~DecoderOwner() { if (p) { if (initialized) a.decoder_finish(p); a.decoder_delete(p); } }
};

} // namespace

bool flac_available() noexcept { return api().ready; }

std::vector<std::byte> encode_flac(std::span<const std::int16_t> samples) {
    if (samples.empty() || samples.size() > max_samples)
        throw std::invalid_argument("FLAC block must contain 1 to 48000 samples");
    auto& a = api();
    if (!a.ready) throw std::runtime_error("in-process libFLAC is unavailable");
    EncoderOwner owner{a, a.encoder_new()};
    if (!owner.p) throw std::runtime_error("libFLAC encoder allocation failed");
    if (!a.set_verify(owner.p, 1) || !a.set_level(owner.p, 3) ||
        !a.set_channels(owner.p, 1) || !a.set_bps(owner.p, 16) ||
        !a.set_rate(owner.p, 48'000) || !a.set_total(owner.p, samples.size()))
        throw std::runtime_error("libFLAC rejected fixed recording parameters");
    EncodeState state;
    if (a.encoder_init(owner.p, write_encoded, seek_encoded, tell_encoded, nullptr, &state) != 0)
        throw std::runtime_error("libFLAC encoder initialization failed");
    std::vector<S32> input(samples.begin(), samples.end());
    if (!a.process(owner.p, input.data(), static_cast<unsigned>(input.size())) ||
        !a.encoder_finish(owner.p) || state.failed || state.bytes.empty())
        throw std::runtime_error("libFLAC encoding failed");
    return std::move(state.bytes);
}

std::vector<std::int16_t> decode_flac(std::span<const std::byte> encoded,
                                      std::size_t expected_samples) {
    if (expected_samples == 0 || expected_samples > max_samples)
        throw std::invalid_argument("invalid bounded FLAC block");
    const auto info = inspect_streaminfo(encoded, max_samples, 1U << 20);
    if (info.samples != expected_samples)
        throw std::invalid_argument("FLAC STREAMINFO sample count does not match index");
    auto& a = api();
    if (!a.ready) throw std::runtime_error("in-process libFLAC is unavailable");
    DecoderOwner owner{a, a.decoder_new()};
    if (!owner.p) throw std::runtime_error("libFLAC decoder allocation failed");
    DecodeState state{encoded, 0, expected_samples, {}, false};
    state.samples.reserve(expected_samples);
    if (!a.set_md5(owner.p, 1)) throw std::runtime_error("libFLAC MD5 checking setup failed");
    if (a.decoder_init(owner.p, read_encoded, nullptr, tell_decoded, nullptr, nullptr,
                       write_decoded, nullptr, decode_error, &state) != 0)
        throw std::runtime_error("libFLAC decoder initialization failed");
    owner.initialized = true;
    const bool processed = a.decode_all(owner.p) != 0;
    if (!processed || state.failed || a.get_channels(owner.p) != 1 ||
        a.get_bps(owner.p) != 16 || a.get_rate(owner.p) != 48'000 ||
        a.get_total(owner.p) != expected_samples || state.samples.size() != expected_samples)
        throw std::runtime_error("FLAC stream failed format, checksum, size, or trailing-data validation");
    std::uint64_t decoded_position = 0;
    if (!a.get_decode_position(owner.p, &decoded_position) || decoded_position != encoded.size())
        throw std::runtime_error("FLAC stream has unread or trailing bytes");
    if (!a.decoder_finish(owner.p))
        throw std::runtime_error("libFLAC stream finalization or MD5 check failed");
    owner.initialized = false;
    return std::move(state.samples);
}

std::vector<std::int16_t> decode_starter_flac(std::span<const std::byte> encoded) {
    const auto info = inspect_streaminfo(encoded, max_starter_samples, max_starter_bytes);
    auto& a = api();
    if (!a.ready) throw std::runtime_error("in-process libFLAC is unavailable");
    DecoderOwner owner{a, a.decoder_new()};
    if (!owner.p) throw std::runtime_error("libFLAC decoder allocation failed");
    DecodeState state{encoded, 0, info.samples, {}, false};
    state.samples.reserve(info.samples);
    if (!a.set_md5(owner.p, 1)) throw std::runtime_error("libFLAC MD5 checking setup failed");
    if (a.decoder_init(owner.p, read_encoded, nullptr, tell_decoded, nullptr, nullptr,
                       write_decoded, nullptr, decode_error, &state) != 0)
        throw std::runtime_error("libFLAC decoder initialization failed");
    owner.initialized = true;
    const bool processed = a.decode_all(owner.p) != 0;
    if (!processed || state.failed || a.get_channels(owner.p) != 1 ||
        a.get_bps(owner.p) != 16 || a.get_rate(owner.p) != 48'000 ||
        a.get_total(owner.p) != info.samples || state.samples.size() != info.samples)
        throw std::runtime_error("starter FLAC failed format, checksum, or sample-count validation");
    std::uint64_t decoded_position = 0;
    if (!a.get_decode_position(owner.p, &decoded_position) || decoded_position != encoded.size())
        throw std::runtime_error("starter FLAC has unread or trailing bytes");
    if (!a.decoder_finish(owner.p))
        throw std::runtime_error("starter FLAC MD5 check failed");
    owner.initialized = false;
    return std::move(state.samples);
}

} // namespace datapump::virtual_radio
