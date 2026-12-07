// Bounded Fast test using the production transmitter, channel and decoder.
#include "datapump/audio.hpp"
#include "datapump/crypto.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/tuning.hpp"
#include "fast/cable_loopback.hpp"
#include "fast/fsk_parallel.hpp"
#include "fast/receive_pcm_queue.hpp"
#include "fast/ssb_receiver.hpp"
#include "fast/fsk_receiver.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/tape_mark.hpp"
#include "channel_random_process.hpp"
#include "fast_short_matrix_channel.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <complex>
#include <condition_variable>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>
#include <openssl/evp.h>
#ifdef __linux__
#include <fcntl.h>
#include <unistd.h>
#endif

using namespace datapump;
using namespace datapump::fast;

namespace {
using Clock = std::chrono::steady_clock;
namespace fft=datapump::modem::detail::search_fft;
constexpr auto source_quota = 1ULL << 20;
constexpr unsigned standard_fixture_bytes = 512 * 1024, gap_fixture_bytes = 2 * 1024 * 1024;
constexpr unsigned extended_fixture_bytes = 5 * 1024 * 1024;
constexpr unsigned long_cable_fixture_bytes = 50'000'000;
constexpr auto decoder_quota = 256ULL * 1024 * 1024;
constexpr auto large_estimate_bytes = 50'000'000ULL;
constexpr std::string_view filename = "fast-test.bin";
constexpr std::size_t block_samples = 4096;
// Legacy probe captures retain the compact Short transfer and its receive tail.
constexpr std::size_t retained_capture_seconds = 105;
constexpr std::uint32_t default_probe_sample_rate = 48000;
constexpr double standard_audio_seconds = 600, standard_wall_seconds = 900;
constexpr double extended_audio_seconds = 1200, extended_wall_seconds = 1500;
constexpr double long_cable_audio_seconds = 1800, long_cable_wall_seconds = 2100;
constexpr double radio_audio_seconds = 3600, radio_wall_seconds = 4200;

struct TxGap {
    double start_seconds, duration_seconds;
    double noise_rms;
};

struct AudioFilterSettings {
    std::string name;
    double highpass_hz, lowpass_hz;
    double notch_db=0.;
};

struct FmLinkSettings {
    bool repeater = false;
    double deviation_hz = 2500.;
    double rf_offset_hz = 0.;
    double echo_db = -20.;
    double keyup_ms = 0.;
    std::optional<double> rf_cn_db;
};

struct SsbOfdmOverride {
    unsigned fft_size=32768, receiver_memory=4096, pilot_stride=6;
    double low_hz=300., high_hz=2700.;
    bool interleaved=false, long_delay=false;
};

struct ExpectedChoice {
    std::string id;
    Channel channel = Channel::acoustic_short;
    bool short_option = false;
    bool uses_noise_equivalent_loss = false;
    double declared_snr_db = 0;
    std::optional<double> expected_snr_db;
    std::optional<GenerousBudget> budget;
};

bool acoustic_expected_channel(Channel channel) {
    return channel==Channel::acoustic||channel==Channel::acoustic_short;
}

struct Options {
    Profile profile = capacity_profile(Channel::ssb);
    SimulationSettings channel;
    std::optional<ChannelAssumptions> assumptions;
    std::optional<ExpectedChoice> expected;
    OfdmPolicy ofdm_policy=OfdmPolicy::automatic;
    std::string base_oscillator = "crystal", shift_oscillator = "ic-7100", spread = "hf-worst";
    std::string capture_device, playback_device;
    std::filesystem::path retain_capture;
    std::filesystem::path replay_capture;
    std::string text;
    std::uint64_t seed = 417;
    std::optional<std::uint64_t> waveform_epoch;
    std::optional<TxGap> tx_gap;
    std::optional<AudioFilterSettings> ssb_filter;
    std::optional<FmLinkSettings> fm_link;
    std::optional<double> fm_af_snr_db;
    double ssb_frequency_loss_position = .5;
    unsigned source_bytes = 384;
    double max_audio_seconds = 75, max_wall_seconds = 90, tx_gain = 1;
    bool encryption = true, live = false, exclusive = false;
    bool profile_override = false, tx_gain_specified = false;
    bool text_specified = false, source_bytes_specified = false;
    bool bootstrap_gate = false, bootstrap_only = false;
    bool replay_paced = false, mark_tape = false;
    bool acoustic_many_ray = false, acoustic_frequency_loss = false;
    bool wire_frequency_loss = false, ssb_frequency_loss = false, ssb_loss_causal = false, ssb_many_ray = false;
    bool fm_frequency_loss = false;

    bool ofdm_frequency_loss() const {return wire_frequency_loss||ssb_frequency_loss||fm_frequency_loss;}
    bool many_ray() const {return acoustic_many_ray||ssb_many_ray;}
    bool extended_fixture(Channel channel) const {
        return channel==Channel::wire||((channel==Channel::ssb||channel==Channel::fm)&&expected.has_value());
    }
    bool long_cable_fixture(Channel channel) const {
        return channel==Channel::wire&&(expected.has_value()||uses_cable_apsk(profile));
    }
    unsigned fixture_bytes(Channel channel) const {
        if(long_cable_fixture(channel))return long_cable_fixture_bytes;
        if(extended_fixture(channel))return extended_fixture_bytes;
        return tx_gap?gap_fixture_bytes:standard_fixture_bytes;
    }
};

struct Metrics {
    std::uint64_t count = 0, clipped = 0, nonfinite = 0;
    double peak = 0, energy = 0;
    void add(std::span<const float> samples) {
        for (const double x : samples) {
            ++count;
            if(!std::isfinite(x)) {++nonfinite;continue;}
            peak = std::max(peak, std::abs(x));
            energy += x * x;
            clipped += std::abs(x) >= .999;
        }
    }
    double rms() const { return count>nonfinite ? std::sqrt(energy / (count-nonfinite)) : 0; }
};

std::uint64_t splitmix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

WaveformSettings diagnostic_waveform(const Options& options,const std::optional<Crypto>& key) {
    WaveformSettings waveform{key,options.waveform_epoch};
    waveform.mark_tape=options.mark_tape;
    if(!options.live&&options.replay_capture.empty()) {
        std::array<std::uint8_t,16> nonce{};
        for(std::size_t i=0;i<nonce.size();++i)
            nonce[i]=static_cast<std::uint8_t>(splitmix((options.seed^0x73821df9bdc5942eULL)+i)>>56);
        waveform.nonce=nonce;
    }
    return waveform;
}

Bytes payload(unsigned count, std::uint64_t seed) {
    Bytes bytes(count);
    for (std::size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::uint8_t>(splitmix(seed + i) >> 56);
    return bytes;
}

bool valid_utf8(std::string_view text) {
    for(std::size_t i=0;i<text.size();) {
        const auto lead=static_cast<unsigned char>(text[i]);
        if(lead<0x80) {++i;continue;}
        std::size_t length=0;
        std::uint32_t codepoint=0;
        if(lead>=0xc2 && lead<=0xdf) {length=2;codepoint=lead&0x1f;}
        else if(lead>=0xe0 && lead<=0xef) {length=3;codepoint=lead&0x0f;}
        else if(lead>=0xf0 && lead<=0xf4) {length=4;codepoint=lead&0x07;}
        else return false;
        if(i+length>text.size())return false;
        for(std::size_t j=1;j<length;++j) {
            const auto continuation=static_cast<unsigned char>(text[i+j]);
            if((continuation&0xc0)!=0x80)return false;
            codepoint=(codepoint<<6)|(continuation&0x3f);
        }
        if((length==3 && codepoint<0x800) || (length==4 && codepoint<0x10000) ||
           (codepoint>=0xd800 && codepoint<=0xdfff) || codepoint>0x10ffff)return false;
        i+=length;
    }
    return true;
}

std::optional<Crypto> test_key(const Options& options) {
    if (!options.encryption) return std::nullopt;
    // Independent deterministic roots for this local test fixture only.
    std::array<std::uint8_t, 64> aes{}, serpent{};
    for (std::size_t i = 0; i < aes.size(); ++i) {
        aes[i] = static_cast<std::uint8_t>(splitmix((options.seed ^ 0x4c6ba4113b244b1aULL) + i) >> 56);
        serpent[i] = static_cast<std::uint8_t>(splitmix((options.seed ^ 0x69b5801e8aebdaecULL) + i) >> 56);
    }
    return Crypto::from_independent_roots(serpent, aes);
}

std::string json_string(std::string_view value) {
    std::string out = "\"";
    for (const auto c : value) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c == '\n') out += "\\n";
        else if (static_cast<unsigned char>(c) < 32) out += ' ';
        else out += c;
    }
    return out + '"';
}

template<class T>
void optional_json(const std::optional<T>& value) {
    if (value) std::cout << *value;
    else std::cout << "null";
}

struct ProcessMemory {
    std::uint64_t vm_size_kib,vm_peak_kib,vm_rss_kib,vm_hwm_kib;
};

std::optional<ProcessMemory> process_memory() noexcept {
#ifdef __linux__
    const auto file=::open("/proc/self/status",O_RDONLY|O_CLOEXEC);
    if(file<0)return {};
    std::array<char,4096> buffer{};
    const auto count=::read(file,buffer.data(),buffer.size());
    ::close(file);
    if(count<=0)return {};
    const std::string_view status(buffer.data(),static_cast<std::size_t>(count));
    const auto field=[&](std::string_view name)->std::optional<std::uint64_t> {
        const auto start=status.find(name);
        if(start==std::string_view::npos)return {};
        auto first=start+name.size();
        while(first<status.size() && (status[first]==' ' || status[first]=='\t'))++first;
        std::uint64_t value=0;
        const auto parsed=std::from_chars(status.data()+first,status.data()+status.size(),value);
        if(parsed.ec!=std::errc{})return {};
        return value;
    };
    const auto size=field("\nVmSize:"),peak=field("\nVmPeak:");
    const auto rss=field("\nVmRSS:"),high_water=field("\nVmHWM:");
    if(size && peak && rss && high_water)return ProcessMemory{*size,*peak,*rss,*high_water};
#endif
    return {};
}

void memory_json(const std::optional<ProcessMemory>& memory) {
    if(!memory) {std::cout << "null";return;}
    std::cout << "{\"vm_size_kib\":" << memory->vm_size_kib << ",\"vm_peak_kib\":" << memory->vm_peak_kib
              << ",\"vm_rss_kib\":" << memory->vm_rss_kib << ",\"vm_hwm_kib\":" << memory->vm_hwm_kib << '}';
}

std::string digest(std::span<const std::uint8_t> bytes) {
    std::array<unsigned char,32> hash{};
    unsigned size = 0;
    if (EVP_Digest(bytes.data(), bytes.size(), hash.data(), &size, EVP_sha256(), nullptr) != 1 || size != hash.size())
        throw Error("cannot compute probe SHA-256 digest");
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (const auto value : hash) out << std::setw(2) << static_cast<unsigned>(value);
    return out.str();
}

double elapsed(Clock::time_point from) {
    return std::chrono::duration<double>(Clock::now() - from).count();
}

void usage() {
    std::cout << "fast_channel_probe --channel ssb --encryption yes --transmit-watts W --path-loss-db dB\n"
        "  --base-oscillator ID|off --shift-oscillator ID|off|baseband-clock --spread ID\n"
        "  --selective-depth D --margin N --shift-hz Hz [--noise-dbm-hz dBm/Hz|off]\n"
        "  [--spread-evolution fixed|gaussian]\n"
        "  [--assume-base-oscillator ID|off --assume-shift-oscillator ID|off|baseband-clock\n"
        "   --assume-spread ID --assume-selective-depth D --assume-shift-hz Hz --assume-margin N]\n"
        "  [--assume-selective-slow-depth D --assume-selective-fast-depth D]\n"
        "  [--seed N] [--source-bytes N] [--text UTF8] [--max-audio-seconds S] [--max-wall-seconds S]\n"
        "  [--sample-rate Hz]               Logical modem/PCM rate for simulation, live or replay (default 48000)\n"
        "  [--tx-gap-at S --tx-gap-seconds S] Mute an interior DATA span from the first TX sample\n"
        "                                     Base interruption probe limit is 2 MiB and 1200 audio/1500 wall seconds\n"
        "  [--tx-gap-noise-rms RMS]         For an offline wire, SSB or FM gap, add bounded white PCM instead of muting\n"
        "                                     RMS is in normalized PCM units (0 < RMS <= 1/sqrt(3))\n"
        "  [--acoustic-expected ID]          Resolve an acoustic GUI Expected choice for simulation, live or replay\n"
        "                                     IDs: manual, 22 (Short) or 25 (Bulk), generous-baseline,\n"
        "                                     generous:20/10/0/-10/-20/-30\n"
        "                                     Offline noise override uses the same selected waveform\n"
        "  [--wire-expected ID]              Resolve a wire GUI Expected choice with spread None\n"
        "                                     IDs: manual, Tested SNR number, generous-baseline,\n"
        "                                     generous:60/50/40/20/10/0/-10/-20/-30\n"
        "  [--cable-apsk]                    Use the fixed 70 dB single-carrier cable APSK waveform\n"
        "  [--wire-frequency-loss]          In offline wire Generous tests, erase the reserved contiguous OFDM bins\n"
        "                                     Wire Expected supports 50 MB and 1800 audio/2100 wall seconds\n"
        "  [--ssb-expected ID]               Resolve an IC-7100 SSB GUI Expected choice, default spread ft8-disturbed\n"
        "                                     IDs: manual, Tested SNR number, generous-baseline,\n"
        "                                     generous:60/50/40/30/20/10/0/-10/-20/-30\n"
        "                                     SSB Expected simulations support 5 MiB and 3600 audio/4200 wall seconds\n"
        "  [--ssb-frequency-loss]            In offline SSB Generous OFDM tests, erase the reserved contiguous bins\n"
        "  [--ssb-frequency-loss-position 0..1] Place the SSB erasure from lower to upper edge (default 0.5)\n"
        "  [--ssb-frequency-loss-causal]     Use a continuous causal band stop for the SSB erasure\n"
        "                                     Other SSB Generous simulations use noise-equivalent frequency loss\n"
        "  [--ssb-many-ray]                  Use 8 or 16 diffuse Gaussian paths across the selected SSB delay support\n"
        "  [--ssb-capture-offset-hz Hz] [--ssb-audio-offset-hz Hz]  Receiver aperture and optional fixed simulated SSB audio shift\n"
        "  [--ssb-filter off|nominal|tight|ripple] Apply a time-invariant receive filter in offline SSB simulation\n"
        "                                     Fourth-order shoulders at 360/2640 Hz (nominal) or 520/2440 Hz (tight)\n"
        "                                     Ripple adds a 10 dB in-band dip at 1750 Hz to the nominal response\n"
        "  [--ssb-filter-highpass-hz Hz] [--ssb-filter-lowpass-hz Hz] Override each shoulder (0 bypasses that edge)\n"
        "  [--fm-expected ID]               Resolve an IC-7100 FM GUI Expected choice, default spread None\n"
        "                                     FM Expected simulations support 5 MiB and 3600 audio/4200 wall seconds\n"
        "  [--fm-link direct|repeater]      Offline FM RF modulation and discriminator fixture, None or HF Best\n"
        "  [--fm-rf-cn-db dB]               RF carrier/noise in the modeled IF, independently of modem input noise\n"
        "  [--fm-rf-offset-hz Hz]           Constant residual RF tuning error on the first hop\n"
        "  [--fm-af-snr-db dB]              Override post-discriminator AWGN relative to nominal TX power in 2.4 kHz\n"
        "  [--expected-test-noise]          Use the GUI suite's cryptographic noise at the named Expected SNR\n"
        "  [--mark-tape]                    Transmit a public tape mark and acquire its time from PCM\n"
        "  [--fm-frequency-loss]            Erase the reserved Generous OFDM bins in offline FM audio-only simulation\n"
        "  [--fm-echo-db dB] [--fm-deviation-hz Hz] [--fm-keyup-ms ms]  Echo/path power, deviation and opening mute\n"
        "  [--acoustic-many-ray]            Use 8 or 16 diffuse Gaussian paths in acoustic matrix tests\n"
        "  [--acoustic-frequency-loss]      Apply explicit Generous carrier loss where supported\n"
        "  --short-expected ID, --short-many-ray and --short-frequency-loss retain Short probe compatibility\n"
        "  [--ofdm-disabled]                Resolve Auto and Expected choices with OFDM forced off\n"
        "  [--bootstrap-gate]                Continue the short SSB trial only after a verified bootstrap\n"
        "  [--bootstrap-only]                Stop an offline gated trial at the first coding cycle\n"
        "  [--profile-override [--expected-snr dB] [--fsk-mode ID] [--constellation N] [--code-rate R] [--depth N]\n"
        "     [--symbol-rate baud] [--pilot-spacing N] [--marker-spacing N] [--rolloff R] [--ldpc-bits 16200|64800]\n"
        "     [--ssb-ofdm-fft-size N] [--ssb-ofdm-memory N] [--ssb-ofdm-pilot-stride N]\n"
        "     [--ssb-ofdm-low-hz Hz] [--ssb-ofdm-high-hz Hz] [--ssb-ofdm-interleaved|--ssb-ofdm-long-delay]\n"
        "     [--ssb-burst-data N --ssb-burst-parity N]]\n"
        "  [--live (--device NAME | --capture-device NAME --playback-device NAME) [--tx-gain G]\n"
        "     [--exclusive] [--retain-capture NEW_F32LE_PATH]]\n"
        "  --replay-capture F32LE_PATH          Replay retained mono PCM through the canonical receiver\n"
        "    --waveform-epoch N                Use the original receipt's epoch for replay\n"
        "    [--replay-paced]                  Deliver replay blocks on the original sample clock\n";
}

double number(const std::string& value, const char* name) {
    std::size_t used = 0;
    const auto result = std::stod(value, &used);
    if (used != value.size() || !std::isfinite(result)) throw Error(std::string("invalid ") + name);
    return result;
}

template<class T>
T integer(std::string_view value, const char* name) {
    T result{};
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end) throw Error(std::string("invalid ") + name);
    return result;
}

SnrPreset resolve_expected_choice(ExpectedChoice& expected,const ChannelAssumptions& assumptions,
                                  OfdmPolicy policy,std::optional<std::uint32_t> sample_rate) {
    const auto channel=expected.channel;
    const auto reference=default_expected_snr(channel);
    const auto tested_id=std::to_string(std::lround(reference));
    auto tested=[&] {
        try {return resolve_snr_preset(channel,reference,assumptions,policy);}
        catch(const Error&) {
            if(policy==OfdmPolicy::automatic||expected.id=="manual"||expected.id==tested_id)throw;
            return resolve_snr_preset(channel,reference,assumptions,OfdmPolicy::automatic);
        }
    }();
    tested.profile.extended_training|=requires_extended_training(assumptions);
    expected.declared_snr_db=reference;
    const auto apply_sample_rate=[&](SnrPreset& preset) {
        if(sample_rate&&preset.profile.sample_rate!=*sample_rate) {
            preset.profile.sample_rate=*sample_rate;
            validate(preset.profile);
        }
    };
    if(expected.id=="manual"||expected.id==tested_id) {
        apply_sample_rate(tested);
        if(expected.id==tested_id)expected.expected_snr_db=reference;
        return tested;
    }
    unsigned additional_loss=0;
    if(expected.id!="generous-baseline") {
        if(!std::string_view(expected.id).starts_with("generous:"))
            throw Error("Unknown Fast GUI Expected choice");
        constexpr std::array allowed{20,10,0,-10,-20,-30};
        const auto declared=integer<int>(std::string_view(expected.id).substr(9),"Expected SNR");
        const bool wire=channel==Channel::wire;
        const bool stronger_wire=wire&&(declared==60||declared==50||declared==40);
        const bool stronger_radio=(channel==Channel::ssb&&declared>=30&&declared<=60&&declared%10==0)||
            (channel==Channel::fm&&(declared==30||declared==40));
        if(std::ranges::find(allowed,declared)==allowed.end()&&!stronger_wire&&!stronger_radio)
            throw Error("Unknown Fast GUI Generous SNR");
        expected.declared_snr_db=declared;
        additional_loss=generous_additional_loss(channel,declared);
    }
    auto resolved=resolve_generous_snr_preset(tested,expected.declared_snr_db,additional_loss,
        assumptions,policy,expected.id=="generous-baseline");
    const bool rate_changed=sample_rate&&resolved.profile.sample_rate!=*sample_rate;
    apply_sample_rate(resolved);
    if(rate_changed&&resolved.profile.acoustic_ofdm&&resolved.generous) {
        // A different sample clock moves the FFT bins relative to the fixed
        // audio band. Recount the rounded reserve for the selected geometry.
        const auto previous=*resolved.generous;
        resolved.generous=generous_budget(resolved.profile,expected.declared_snr_db,additional_loss);
        auto adjustment=resolved.expected_snr_db-previous.design_snr_db;
        if(adjustment>0.&&previous.lost_carriers&&resolved.generous->total_carriers) {
            const auto surviving=[](const GenerousBudget& b) {
                return 1.-static_cast<double>(b.lost_carriers)/b.total_carriers;
            };
            adjustment+=10.*std::log10(surviving(previous)/surviving(*resolved.generous));
        }
        resolved.expected_snr_db=resolved.generous->design_snr_db+adjustment;
    }
    expected.expected_snr_db=resolved.expected_snr_db;
    expected.budget=resolved.generous;
    return resolved;
}

Options parse(int argc, char** argv) {
    Options o;
    Channel channel = Channel::ssb;
    std::optional<double> expected_snr, symbol_rate, rolloff;
    std::optional<double> gap_at, gap_duration, gap_noise_rms;
    std::optional<double> filter_highpass, filter_lowpass, ssb_loss_position;
    std::optional<std::string> filter_name;
    std::optional<std::string> fm_link_name;
    std::optional<double> fm_rf_cn, fm_rf_offset, fm_echo, fm_deviation, fm_keyup;
    std::optional<SsbOfdmOverride> ofdm_override;
    std::optional<unsigned> burst_data, burst_parity;
    std::optional<unsigned> constellation, depth, pilot_spacing, marker_spacing, ldpc_bits;
    std::optional<std::uint32_t> sample_rate;
    std::optional<std::string> code_rate, fsk_mode;
    std::string assume_base = "off", assume_shift = "off", assume_spread = "none";
    bool manual_noise=false, spread_specified=false, expected_test_noise=false, cable_apsk=false;
    std::optional<Channel> expected_channel;
    const auto declared = [&]() -> ChannelAssumptions& {
        if(!o.assumptions)o.assumptions.emplace();
        return *o.assumptions;
    };
    const auto ofdm = [&]() -> SsbOfdmOverride& {
        if(!ofdm_override)ofdm_override.emplace();
        return *ofdm_override;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string option = argv[i];
        if (option == "--help" || option == "-h") { usage(); std::exit(0); }
        auto value = [&]() -> std::string {
            if (++i == argc) throw Error("missing value for " + option);
            return argv[i];
        };
        if (option == "--channel") channel = parse_channel(value());
        else if (option == "--encryption") {
            const auto mode = value();
            if (mode != "yes" && mode != "no") throw Error("encryption must be yes or no");
            o.encryption = mode == "yes";
        } else if (option == "--transmit-watts") o.channel.transmit_watts = number(value(), "transmit watts");
        else if (option == "--path-loss-db") o.channel.path_loss_db = number(value(), "path loss");
        else if (option == "--base-oscillator") o.base_oscillator = value();
        else if (option == "--shift-oscillator") o.shift_oscillator = value();
        else if (option == "--spread") {
            o.spread = value();
            spread_specified = true;
        }
        else if (option == "--spread-evolution") {
            const auto law=value();
            if(law=="fixed")o.channel.spread_evolution=SpreadEvolution::fixed;
            else if(law=="gaussian")o.channel.spread_evolution=SpreadEvolution::gaussian;
            else throw Error("spread evolution must be fixed or gaussian");
        } else if(option=="--assume-base-oscillator") {
            declared();assume_base=value();
        } else if(option=="--assume-shift-oscillator") {
            declared();assume_shift=value();
        } else if(option=="--assume-spread") {
            declared();assume_spread=value();
        } else if(option=="--assume-selective-depth") {
            const auto depth=number(value(),"declared selective depth");
            declared().selective_slow_depth=declared().selective_fast_depth=depth;
        } else if(option=="--assume-selective-slow-depth")
            declared().selective_slow_depth=number(value(),"declared slow selective depth");
        else if(option=="--assume-selective-fast-depth")
            declared().selective_fast_depth=number(value(),"declared fast selective depth");
        else if(option=="--assume-shift-hz") declared().shift_hz=number(value(),"declared shift frequency");
        else if(option=="--assume-margin") declared().margin=number(value(),"declared search margin");
        else if (option == "--selective-depth") {
            o.channel.selective_slow_depth = number(value(), "selective depth");
            o.channel.selective_fast_depth = o.channel.selective_slow_depth;
        } else if (option == "--selective-slow-depth") o.channel.selective_slow_depth = number(value(), "slow selective depth");
        else if (option == "--selective-fast-depth") o.channel.selective_fast_depth = number(value(), "fast selective depth");
        else if (option == "--margin") o.channel.margin = number(value(), "margin");
        else if (option == "--shift-hz") o.channel.shift_hz = number(value(), "shift frequency");
        else if (option == "--noise-dbm-hz") {
            manual_noise=true;
            const auto noise = value();
            if (noise == "off") o.channel.noise_dbm_hz.reset();
            else o.channel.noise_dbm_hz = number(noise, "noise density");
        } else if (option == "--seed") o.seed = integer<std::uint64_t>(value(), "seed");
        else if (option == "--waveform-epoch") o.waveform_epoch = integer<std::uint64_t>(value(),"waveform epoch");
        else if (option == "--mark-tape") o.mark_tape = true;
        else if (option == "--source-bytes") {
            o.source_bytes = integer<unsigned>(value(), "source byte count");
            o.source_bytes_specified = true;
        } else if (option == "--text") {
            o.text = value();
            o.text_specified = true;
        }
        else if (option == "--max-audio-seconds") o.max_audio_seconds = number(value(), "audio limit");
        else if (option == "--max-wall-seconds") o.max_wall_seconds = number(value(), "wall limit");
        else if (option == "--tx-gap-at") gap_at = number(value(), "TX gap start");
        else if (option == "--tx-gap-seconds") gap_duration = number(value(), "TX gap duration");
        else if (option == "--tx-gap-noise-rms") gap_noise_rms = number(value(), "TX gap noise RMS");
        else if (option == "--bootstrap-gate") o.bootstrap_gate = true;
        else if (option == "--bootstrap-only") o.bootstrap_only = true;
        else if (option == "--profile-override") o.profile_override = true;
        else if (option == "--cable-apsk") cable_apsk = true;
        else if (option == "--ofdm-disabled") o.ofdm_policy=OfdmPolicy::disabled;
        else if (option == "--acoustic-expected" || option == "--short-expected" ||
                option == "--wire-expected" || option == "--ssb-expected" || option == "--fm-expected") {
            if(o.expected)throw Error("Only one Fast GUI Expected choice may be specified");
            auto& expectation=o.expected.emplace();
            expectation.id=value();
            expectation.short_option=option=="--short-expected";
            if(option=="--wire-expected")expected_channel=Channel::wire;
            if(option=="--ssb-expected")expected_channel=Channel::ssb;
            if(option=="--fm-expected")expected_channel=Channel::fm;
            if(expectation.short_option)expected_channel=Channel::acoustic_short;
        }
        else if (option == "--acoustic-many-ray" || option == "--short-many-ray") o.acoustic_many_ray=true;
        else if (option == "--acoustic-frequency-loss" || option == "--short-frequency-loss") o.acoustic_frequency_loss=true;
        else if (option == "--wire-frequency-loss") o.wire_frequency_loss=true;
        else if (option == "--ssb-frequency-loss") o.ssb_frequency_loss=true;
        else if (option == "--ssb-frequency-loss-position") ssb_loss_position=number(value(),"SSB frequency loss position");
        else if (option == "--ssb-frequency-loss-causal") o.ssb_loss_causal=true;
        else if (option == "--ssb-many-ray") o.ssb_many_ray=true;
        else if (option == "--ssb-capture-offset-hz") o.channel.ssb_capture_offset_hz=number(value(),"SSB capture offset bound");
        else if (option == "--ssb-audio-offset-hz") o.channel.ssb_capture_error_hz=number(value(),"SSB captured audio translation");
        else if (option == "--ssb-filter") filter_name=value();
        else if (option == "--ssb-filter-highpass-hz") filter_highpass=number(value(),"SSB filter high-pass edge");
        else if (option == "--ssb-filter-lowpass-hz") filter_lowpass=number(value(),"SSB filter low-pass edge");
        else if (option == "--fm-link") fm_link_name=value();
        else if (option == "--fm-rf-cn-db") fm_rf_cn=number(value(),"FM RF carrier/noise");
        else if (option == "--fm-rf-offset-hz") fm_rf_offset=number(value(),"FM RF tuning error");
        else if (option == "--fm-af-snr-db") o.fm_af_snr_db=number(value(),"FM audio SNR");
        else if (option == "--expected-test-noise") expected_test_noise=true;
        else if (option == "--fm-frequency-loss") o.fm_frequency_loss=true;
        else if (option == "--fm-echo-db") fm_echo=number(value(),"FM RF echo");
        else if (option == "--fm-deviation-hz") fm_deviation=number(value(),"FM RF deviation");
        else if (option == "--fm-keyup-ms") fm_keyup=number(value(),"FM key-up mute");
        else if (option == "--ssb-ofdm-fft-size") ofdm().fft_size=integer<unsigned>(value(),"SSB OFDM FFT size");
        else if (option == "--ssb-ofdm-memory") ofdm().receiver_memory=integer<unsigned>(value(),"SSB OFDM receiver memory");
        else if (option == "--ssb-ofdm-pilot-stride") ofdm().pilot_stride=integer<unsigned>(value(),"SSB OFDM pilot stride");
        else if (option == "--ssb-ofdm-low-hz") ofdm().low_hz=number(value(),"SSB OFDM lower band edge");
        else if (option == "--ssb-ofdm-high-hz") ofdm().high_hz=number(value(),"SSB OFDM upper band edge");
        else if (option == "--ssb-ofdm-interleaved") ofdm().interleaved=true;
        else if (option == "--ssb-ofdm-long-delay") ofdm().long_delay=true;
        else if (option == "--ssb-burst-data") burst_data=integer<unsigned>(value(),"SSB DATA row count");
        else if (option == "--ssb-burst-parity") burst_parity=integer<unsigned>(value(),"SSB repair row count");
        else if (option == "--sample-rate") {
            if(sample_rate)throw Error("--sample-rate may be specified only once");
            sample_rate=integer<std::uint32_t>(value(),"sample rate");
        }
        else if (option == "--fsk-mode") fsk_mode = value();
        else if (option == "--expected-snr") expected_snr = number(value(), "expected SNR");
        else if (option == "--constellation") constellation = integer<unsigned>(value(), "constellation");
        else if (option == "--code-rate") code_rate = value();
        else if (option == "--depth") depth = integer<unsigned>(value(), "interleave depth");
        else if (option == "--symbol-rate") symbol_rate = number(value(), "symbol rate");
        else if (option == "--pilot-spacing") pilot_spacing = integer<unsigned>(value(), "pilot spacing");
        else if (option == "--marker-spacing") marker_spacing = integer<unsigned>(value(), "marker spacing");
        else if (option == "--rolloff") rolloff = number(value(), "rolloff");
        else if (option == "--ldpc-bits") ldpc_bits = integer<unsigned>(value(), "LDPC frame bits");
        else if (option == "--live") o.live = true;
        else if (option == "--exclusive") o.exclusive = true;
        else if (option == "--device") o.capture_device = o.playback_device = value();
        else if (option == "--capture-device") o.capture_device = value();
        else if (option == "--playback-device") o.playback_device = value();
        else if (option == "--retain-capture") {
            o.retain_capture = value();
            if(o.retain_capture.empty())throw Error("capture retention requires a new output path");
        } else if (option == "--replay-capture") {
            o.replay_capture = value();
            if(o.replay_capture.empty())throw Error("capture replay requires an input path");
        } else if (option == "--replay-paced") {
            if(o.replay_paced)throw Error("--replay-paced may be specified only once");
            o.replay_paced = true;
        } else if (option == "--tx-gain") {
            o.tx_gain = number(value(), "transmit gain");
            o.tx_gain_specified = true;
        }
        else throw Error("unknown option: " + option);
    }
    const bool has_override = expected_snr || constellation || code_rate || depth ||
        symbol_rate || pilot_spacing || marker_spacing || rolloff || ldpc_bits || fsk_mode ||
        ofdm_override || burst_data || burst_parity;
    if(ssb_loss_position) {
        if(!o.ssb_frequency_loss||*ssb_loss_position<0.||*ssb_loss_position>1.)
            throw Error("SSB frequency-loss position requires --ssb-frequency-loss and a value from 0 to 1");
        o.ssb_frequency_loss_position=*ssb_loss_position;
    }
    if(o.ssb_loss_causal&&!o.ssb_frequency_loss)
        throw Error("Causal SSB frequency loss requires --ssb-frequency-loss");
    if(filter_name||filter_highpass||filter_lowpass) {
        if(channel!=Channel::ssb||o.live||!o.replay_capture.empty())
            throw Error("The SSB receive filter requires offline SSB simulation");
        const auto name=filter_name.value_or("nominal");
        if(name!="off"&&name!="nominal"&&name!="tight"&&name!="ripple")
            throw Error("SSB receive filter must be off, nominal, tight or ripple");
        const auto highpass=filter_highpass.value_or(name=="off"?0.:name=="tight"?520.:360.);
        const auto lowpass=filter_lowpass.value_or(name=="off"?0.:name=="tight"?2440.:2640.);
        const auto valid_edge=[](double hz) {return hz==0.||(hz>=50.&&hz<=6000.);};
        if(!valid_edge(highpass)||!valid_edge(lowpass)||(highpass>0.&&lowpass>0.&&highpass>=lowpass))
            throw Error("SSB filter edges must be zero or inside 50..6000 Hz, with high-pass below low-pass");
        if(highpass||lowpass||name=="ripple")
            o.ssb_filter=AudioFilterSettings{name,highpass,lowpass,name=="ripple"?10.:0.};
    }
    if(ofdm_override&&(channel!=Channel::ssb||fsk_mode||symbol_rate||pilot_spacing||rolloff||
                       o.ofdm_policy==OfdmPolicy::disabled))
        throw Error("An explicit SSB OFDM geometry requires SSB and compatible OFDM controls");
    if((burst_data||burst_parity)&&(channel!=Channel::ssb||!burst_data||!burst_parity))
        throw Error("Explicit SSB DATA and repair rows must be supplied together");
    if((channel==Channel::wire||channel==Channel::fm)&&!spread_specified)o.spread="none";
    if(cable_apsk&&(channel!=Channel::wire||o.expected||o.profile_override||
       tuning::parse_fast_spread_preset(o.spread).id!="none"))
        throw Error("--cable-apsk requires Audio cable, spread None and its fixed waveform");
    if(expected_channel==Channel::ssb&&!spread_specified)o.spread=tuning::fast_hf_common_spread.id;
    if(o.fm_af_snr_db) {
        if(channel!=Channel::fm||o.live||!o.replay_capture.empty()||manual_noise||
           *o.fm_af_snr_db< -40.||*o.fm_af_snr_db>100.)
            throw Error("FM audio SNR requires offline FM, -40..100 dB, and no explicit noise density");
        manual_noise=true;
        o.channel.noise_dbm_hz=30.+10.*std::log10(o.channel.transmit_watts)-o.channel.path_loss_db-
            *o.fm_af_snr_db-10.*std::log10(expected_snr_reference_band(Channel::fm).bandwidth_hz());
    }
    if(fm_link_name||fm_rf_cn||fm_rf_offset||fm_echo||fm_deviation||fm_keyup) {
        if(channel!=Channel::fm||o.live||!o.replay_capture.empty()||!fm_link_name)
            throw Error("FM radio effects require --fm-link in offline FM simulation");
        if(*fm_link_name!="direct"&&*fm_link_name!="repeater")
            throw Error("FM link must be direct or repeater");
        const auto& spread=tuning::parse_fast_spread_preset(o.spread);
        if((spread.id!="none"&&spread.id!="hf-best")||o.channel.shift_hz!=0.||
            o.channel.selective_slow_depth!=0.||o.channel.selective_fast_depth!=0.)
            throw Error("FM radio effects require None or HF Best spread and no simulated audio mixer or selective AM");
        if(fm_echo&&spread.id=="none")
            throw Error("An FM RF echo requires HF Best spread");
        auto& settings=o.fm_link.emplace();
        settings.repeater=*fm_link_name=="repeater";
        settings.rf_cn_db=fm_rf_cn;
        settings.rf_offset_hz=fm_rf_offset.value_or(settings.rf_offset_hz);
        settings.echo_db=fm_echo.value_or(settings.echo_db);
        settings.deviation_hz=fm_deviation.value_or(settings.deviation_hz);
        settings.keyup_ms=fm_keyup.value_or(settings.keyup_ms);
        if((fm_rf_cn&&(*fm_rf_cn<5.||*fm_rf_cn>100.)) || settings.echo_db< -80. || settings.echo_db>0. ||
           std::abs(settings.rf_offset_hz)>2000.||settings.deviation_hz<500.||settings.deviation_hz>5000.||
           settings.keyup_ms<0.||settings.keyup_ms>1500.)
            throw Error("FM bounds are 5..100 dB RF C/N, -80..0 dB RF echo, +/-2000 Hz RF tuning error, "
                "500..5000 Hz deviation and 0..1500 ms key-up mute");
    }
    if(auto& expectation=o.expected) {
        if(expectation->short_option&&channel!=Channel::acoustic_short)
            throw Error("--short-expected requires the acoustic-short channel");
        const auto matching_channel=expected_channel?channel==*expected_channel:acoustic_expected_channel(channel);
        if(!matching_channel||o.assumptions||has_override||o.bootstrap_gate||
           o.channel.selective_slow_depth!=0. || o.channel.selective_fast_depth!=0.)
            throw Error("A Fast GUI Expected choice requires its matching channel and injected and declared assumptions");
        if(channel==Channel::wire&&(o.acoustic_many_ray||o.acoustic_frequency_loss||
                                    tuning::parse_fast_spread_preset(o.spread).id!="none"))
            throw Error("A wire Expected choice requires spread None and wire-only test effects");
        if(channel!=Channel::wire&&o.wire_frequency_loss)
            throw Error("--wire-frequency-loss requires --wire-expected");
        if(channel!=Channel::ssb&&o.ssb_frequency_loss)
            throw Error("--ssb-frequency-loss requires --ssb-expected");
        if(o.fm_frequency_loss&&(channel!=Channel::fm||o.fm_link))
            throw Error("--fm-frequency-loss requires --fm-expected without the RF link fixture");
        if(channel==Channel::fm) {
            const auto id=tuning::parse_fast_spread_preset(o.spread).id;
            if(id!="none"&&id!="hf-best")throw Error("An FM Expected choice requires None or HF Best spread");
        }
        if(channel!=Channel::ssb&&o.ssb_many_ray)
            throw Error("--ssb-many-ray requires --ssb-expected");
        if(!acoustic_expected_channel(channel)&&(o.acoustic_many_ray||o.acoustic_frequency_loss))
            throw Error("Acoustic matrix effects require an acoustic Expected choice");
        const auto frequency_loss=o.acoustic_frequency_loss||o.ofdm_frequency_loss();
        if((o.live||!o.replay_capture.empty())&&(o.many_ray()||frequency_loss))
            throw Error("Many-ray and explicit frequency-loss fixtures are only available in offline simulation");
        if(manual_noise&&(o.live||!o.replay_capture.empty()||(frequency_loss&&!o.fm_frequency_loss)))
            throw Error("An Expected noise override requires offline simulation without the calibrated frequency-loss fixture");
        expectation->channel=channel;
        auto& a=declared();
        assume_base=o.base_oscillator;
        assume_shift=o.shift_oscillator;
        assume_spread=o.spread;
        a.margin=o.channel.margin;
        a.shift_hz=o.channel.shift_hz;
    } else {
        if(o.acoustic_many_ray||o.acoustic_frequency_loss||o.ofdm_frequency_loss())
            throw Error("Matrix effects require a matching Fast GUI Expected choice");
        if(o.ssb_many_ray&&(channel!=Channel::ssb||!o.profile_override||o.live||!o.replay_capture.empty()))
            throw Error("SSB many-ray simulation requires an Expected choice or an offline SSB profile override");
    }
    if(o.text_specified && o.source_bytes_specified)
        throw Error("--text and --source-bytes are mutually exclusive");
    if(o.text_specified && (o.text.empty() || o.text.size()>512*1024 || !valid_utf8(o.text)))
        throw Error("text must be nonempty valid UTF-8 no larger than 524288 bytes");
    if (has_override != o.profile_override) throw Error("use --profile-override together with an explicit profile control");
    if (ldpc_bits && (channel != Channel::ssb || (*ldpc_bits != 16200 && *ldpc_bits != 64800)))
        throw Error("Fast SSB LDPC frame override must be 16200 or 64800 bits");
    if (o.bootstrap_only && (!o.bootstrap_gate || o.live || !o.replay_capture.empty()))
        throw Error("bootstrap-only requires an offline bootstrap-gated trial");
    if(o.replay_paced && o.replay_capture.empty())
        throw Error("--replay-paced requires --replay-capture");
    constexpr double radians = std::numbers::pi / 180;
    if(auto& a=o.assumptions) {
        a->ssb_capture_offset_hz=o.channel.ssb_capture_offset_hz;
        if(assume_base!="off") {
            const auto base=tuning::parse_oscillator_preset(assume_base);
            if(!base.baseband_supported)throw Error("the declared baseband oscillator only describes an RF reference");
            a->baseband_ppm=base.clock_error_ppm;
            a->baseband_phase_rad_sqrt_s=base.phase_noise_degrees_per_sqrt_second*radians;
        }
        a->shared_reference=assume_shift=="baseband-clock";
        if(!a->shared_reference&&assume_shift!="off") {
            const auto shift=tuning::parse_oscillator_preset(assume_shift);
            a->shift_ppm=shift.clock_error_ppm;
            a->shift_phase_rad_sqrt_s=shift.phase_noise_degrees_per_sqrt_second*radians;
        }
        const auto spread=tuning::parse_fast_spread_preset(assume_spread);
        a->delay_ms=spread.delay_ms;
        a->doppler_hz=spread.doppler_hz;
        if(o.ssb_many_ray&&spread.doppler_hz<=0.)
            throw Error("--ssb-many-ray requires a declared nonzero Doppler width");
        if(channel==Channel::ssb&&(o.expected||o.ssb_many_ray)&&(spread.delay_ms>0.||spread.doppler_hz>0.))
            a->spread_evolution=SpreadEvolution::gaussian;
    }
    if(expected_test_noise&&(!o.expected||o.expected->id=="manual"||!o.replay_capture.empty()||
       manual_noise||o.acoustic_frequency_loss||o.ofdm_frequency_loss()))
        throw Error("Expected test noise requires a named Expected test without a separate noise or frequency-loss override");
    const auto snr = expected_snr.value_or(cable_apsk?cable_apsk_minimum_snr_db:default_expected_snr(channel));
    if(o.expected) {
        const auto resolved=resolve_expected_choice(*o.expected,*o.assumptions,o.ofdm_policy,sample_rate);
        o.profile=resolved.profile;
        if(o.ofdm_frequency_loss()&&(!resolved.generous||!o.profile.acoustic_ofdm||!resolved.generous->lost_carriers))
            throw Error("Explicit OFDM frequency loss requires a Generous OFDM choice that reserves carriers for loss");
        if(expected_test_noise) {
            o.channel.expected_noise_snr_db=o.expected->declared_snr_db;
            o.channel.noise_dbm_hz.reset();
        } else if(o.live||!o.replay_capture.empty())o.channel.noise_dbm_hz.reset();
        else if(!manual_noise) {
            auto noise_snr=resolved.expected_snr_db;
            if(resolved.generous&&(channel==Channel::wire||channel==Channel::ssb||channel==Channel::fm||
                                   o.acoustic_frequency_loss)) {
                noise_snr=resolved.generous->design_snr_db;
                o.expected->uses_noise_equivalent_loss=!o.ofdm_frequency_loss()&&
                    resolved.generous->bandwidth_loss_percent>0.;
            }
            if(o.ofdm_frequency_loss()) {
                // Design SNR includes the rounded carrier loss. Undo that
                // term here because the fixture erases these bins directly.
                // The remaining padded reference AWGN stays in the simulation.
                const auto& budget=*resolved.generous;
                const auto surviving=static_cast<double>(budget.total_carriers-budget.lost_carriers)/
                    budget.total_carriers;
                noise_snr-=10.*std::log10(surviving);
            }
            o.channel.noise_dbm_hz=30.+10.*std::log10(o.channel.transmit_watts)-o.channel.path_loss_db-
                noise_snr-10.*std::log10(resolved.reference_bandwidth_hz);
        }
    } else if(cable_apsk) o.profile=cable_apsk_profile();
    else o.profile = fsk_mode||ofdm_override ? datapump::fast::profile(channel) :
        resolve_snr_preset(channel,snr,o.assumptions.value_or(ChannelAssumptions{}),o.ofdm_policy).profile;
    if(fsk_mode)apply_fsk_mode(o.profile,*fsk_mode);
    if(ofdm_override) {
        const auto& config=*ofdm_override;
        o.profile.acoustic_ofdm=true;
        o.profile.ofdm_fft_size=config.fft_size;
        o.profile.ofdm_receiver_memory_samples=config.receiver_memory;
        o.profile.ofdm_pilot_stride=config.pilot_stride;
        o.profile.ofdm_low_hz=config.low_hz;
        o.profile.ofdm_high_hz=config.high_hz;
        o.profile.ofdm_interleaved=config.interleaved||config.long_delay;
        o.profile.ofdm_long_delay=config.long_delay;
        o.profile.ldpc_frame_bits=64800;
    }
    if(burst_data) {
        o.profile.burst_data_cycles=*burst_data;
        o.profile.burst_parity_cycles=*burst_parity;
    }
    if (constellation) o.profile.constellation = *constellation;
    if (code_rate) o.profile.code_rate = parse_code_rate(*code_rate);
    if (depth) o.profile.interleave_depth = *depth;
    if (symbol_rate) o.profile.symbol_rate = *symbol_rate;
    if (pilot_spacing) o.profile.pilot_spacing_symbols = *pilot_spacing;
    if (marker_spacing) o.profile.marker_spacing_intervals = *marker_spacing;
    if (rolloff) o.profile.rolloff = *rolloff;
    if (ldpc_bits) o.profile.ldpc_frame_bits = *ldpc_bits;
    else o.profile=normalize_ssb_frame_size(o.profile);
    if(!ofdm_override) {
        o.profile.ofdm_interleaved=o.profile.ofdm_interleaved&&supports_ofdm_interleaving(o.profile);
        o.profile.ofdm_long_delay=o.profile.ofdm_long_delay&&supports_ofdm_long_delay(o.profile);
    }
    if(sample_rate&&!o.expected) {
        o.profile.sample_rate=*sample_rate;
        validate(o.profile);
    }
    if(!o.expected)validate_fast_expected_snr(o.profile,snr,o.assumptions.value_or(ChannelAssumptions{}));
    else if(o.expected->expected_snr_db)
        validate_fast_expected_snr(o.profile,*o.expected->expected_snr_db,*o.assumptions);
    o.profile.extended_training |= o.channel.selective_slow_depth>0.||o.channel.selective_fast_depth>0.||
        (o.assumptions&&requires_extended_training(*o.assumptions));
    if (gap_at.has_value() != gap_duration.has_value())
        throw Error("use --tx-gap-at and --tx-gap-seconds together");
    if(gap_noise_rms) {
        if(!gap_at||(channel!=Channel::wire&&channel!=Channel::ssb&&channel!=Channel::fm)||
           o.live||!o.replay_capture.empty())
            throw Error("--tx-gap-noise-rms requires a paired TX gap in offline wire, SSB or FM simulation");
        if(*gap_noise_rms<=0.||*gap_noise_rms>1./std::numbers::sqrt3)
            throw Error("TX gap noise RMS must be positive and at most 1/sqrt(3) in normalized PCM units");
    }
    if(gap_at) {
        if(!o.replay_capture.empty() || o.bootstrap_only)
            throw Error("a TX gap requires a transmitting probe beyond bootstrap");
        if(*gap_at<0. || *gap_duration<=0. || *gap_at>=o.max_audio_seconds ||
           *gap_duration>o.max_audio_seconds-*gap_at)
            throw Error("TX gap start and positive duration must fit the selected audio limit");
        o.tx_gap=TxGap{*gap_at,*gap_duration,gap_noise_rms.value_or(0.)};
    }
    const auto extended_limits=o.extended_fixture(channel)||o.tx_gap.has_value()||o.channel.expected_noise_snr_db.has_value();
    const auto fixture_limit=o.fixture_bytes(channel);
    const bool extended_radio=(channel==Channel::ssb||channel==Channel::fm)&&o.expected&&
        !o.live&&o.replay_capture.empty();
    const auto duration_limit=extended_radio?radio_audio_seconds:o.long_cable_fixture(channel)?long_cable_audio_seconds:
        extended_limits?extended_audio_seconds:standard_audio_seconds;
    // Keep the established PCM memory and work ceiling when running at a
    // higher logical sample rate. Lower rates keep the same duration limit.
    const auto audio_limit=duration_limit*std::min(1.,static_cast<double>(default_probe_sample_rate)/o.profile.sample_rate);
    const auto wall_limit=extended_radio?radio_wall_seconds:o.long_cable_fixture(channel)?long_cable_wall_seconds:
        extended_limits?extended_wall_seconds:standard_wall_seconds;
    if (o.max_audio_seconds < .05 || o.max_audio_seconds > audio_limit ||
        o.max_wall_seconds < .05 || o.max_wall_seconds > wall_limit ||
        !o.source_bytes || o.source_bytes > fixture_limit)
        throw Error("Probe bounds must be 0.05.."+std::to_string(static_cast<unsigned>(audio_limit))+
            " audio and 0.05.."+std::to_string(static_cast<unsigned>(wall_limit))+
            " wall seconds; source must be 1.."+std::to_string(fixture_limit)+" bytes");
    if(o.exclusive&&!o.live)throw Error("--exclusive requires a live cable test");
    if (o.live) {
        if (o.capture_device.empty() || o.playback_device.empty())
            throw Error("live requires explicit capture and playback devices");
        audio::Options audio_options;
        audio_options.transmit_gain = o.tx_gain;
        audio_options.exclusive = o.exclusive;
        audio::validate_options(audio_options);
    } else if (!o.capture_device.empty() || !o.playback_device.empty() || o.tx_gain != 1 || !o.retain_capture.empty()) {
        throw Error("audio devices, transmit gain and capture retention apply only to a live cable test");
    }
    if(!o.replay_capture.empty() && (o.live || !o.capture_device.empty() || !o.playback_device.empty() ||
       o.tx_gain_specified || !o.retain_capture.empty() || o.bootstrap_gate || o.bootstrap_only))
        throw Error("capture replay cannot open audio, apply a TX gain, retain another capture or use bootstrap gating");
    if(!o.replay_capture.empty()&&!o.waveform_epoch)
        throw Error("capture replay requires its original waveform epoch");
    if(o.live&&o.waveform_epoch)throw Error("explicit waveform epochs are for offline probes");
    if(o.mark_tape&&(!o.replay_capture.empty()||o.tx_gap||o.acoustic_frequency_loss||o.ofdm_frequency_loss()))
        throw Error("Tape mark probe requires a new transmission without diagnostic DATA edits");
    if(!o.live&&!o.waveform_epoch)o.waveform_epoch=o.mark_tape?
        detail::tape_mark::simulated_epoch():splitmix(o.seed^0x3b9a30edfa43cd96ULL);
    if(o.assumptions)validate_receiver_assumptions(o.profile,*o.assumptions);
    if (o.base_oscillator != "off") {
        const auto base = tuning::parse_oscillator_preset(o.base_oscillator);
        if (!base.baseband_supported) throw Error("the selected oscillator only describes an RF reference");
        o.channel.baseband_ppm = base.clock_error_ppm;
        o.channel.baseband_phase_rad_sqrt_s = base.phase_noise_degrees_per_sqrt_second * radians;
        o.base_oscillator = base.id;
    }
    o.channel.shared_reference = o.shift_oscillator == "baseband-clock";
    if (!o.channel.shared_reference && o.shift_oscillator != "off") {
        const auto shift = tuning::parse_oscillator_preset(o.shift_oscillator);
        o.channel.shift_ppm = shift.clock_error_ppm;
        o.channel.shift_phase_rad_sqrt_s = shift.phase_noise_degrees_per_sqrt_second * radians;
        o.shift_oscillator = shift.id;
    }
    const auto spread = tuning::parse_fast_spread_preset(o.spread);
    o.spread = spread.id;
    o.channel.doppler_hz = spread.doppler_hz;
    o.channel.delay_ms = spread.delay_ms;
    if(o.ssb_many_ray&&spread.doppler_hz<=0.)
        throw Error("--ssb-many-ray requires an injected nonzero Doppler width");
    if((o.expected||o.ssb_many_ray)&&spread.doppler_hz>0.)o.channel.spread_evolution=SpreadEvolution::gaussian;
    o.channel.seed = o.seed;
    o.profile.extended_training |= requires_extended_training(channel_assumptions(o.channel))||
        (o.assumptions&&requires_extended_training(*o.assumptions));
    // Injected effects independently constrain the waveform, even when the
    // caller supplied no receiver declaration. Reject before constructing
    // the encoder/transmitter or requesting any source samples.
    validate_waveform_assumptions(o.profile,channel_assumptions(o.channel));
    // Captured PCM already includes the actual audio environment and any
    // selected TX-side stress. The report must not imply a second modeled
    // receive link budget/noise stage was applied during replay.
    auto declaration_effects=o.channel;
    // The actual finite-noise channel validates again with the per-carrier
    // pre-loss noise density when it is constructed below.
    if(o.acoustic_frequency_loss||o.ofdm_frequency_loss())declaration_effects.noise_dbm_hz.reset();
    o.assumptions=receiver_assumptions_for_effects(o.profile,declaration_effects,o.assumptions,
        (o.live||!o.replay_capture.empty())?ChannelPurpose::live_playback:ChannelPurpose::receiver_simulation);
    if(o.bootstrap_gate && (o.profile.ldpc_frame_bits!=16200 || !ssb_capacity_framing(o.profile)))
        throw Error("the bootstrap gate requires the standard short Fast SSB profile");
    return o;
}

struct TxGapSamples {
    std::uint64_t first, end;
    std::uint64_t noise_seed;
    double noise_rms;
    std::uint64_t next = 0, affected = 0;
    double noise_energy = 0.;

    static std::optional<TxGapSamples> for_transfer(const Options& options,std::size_t intervals) {
        if(!options.tx_gap)return {};
        const auto& p=options.profile;
        const auto& request=*options.tx_gap;
        const auto tick=[&](double seconds) {
            return static_cast<std::uint64_t>(std::round(seconds*p.sample_rate));
        };
        const auto first=tick(request.start_seconds);
        const auto end=first+tick(request.duration_seconds);
        if(end>static_cast<std::uint64_t>(options.max_audio_seconds*p.sample_rate))
            throw Error("Rounded TX gap exceeds the selected audio sample limit");
        const auto preamble=preamble_symbols(p);
        auto data_end=simulation_source_data_end_sample(p,intervals);
        std::uint64_t data_start;
        if(p.acoustic_ofdm) {
            data_start=preamble*p.ofdm_fft_size;
        } else if(p.modulation==ModulationFamily::fsk) {
            namespace bank=fsk::parallel;
            data_start=bank::uses_bank(p)?bank::leading_samples+preamble*bank::cell_samples:
                fsk::symbol_tick(p.sample_rate,preamble);
        } else {
            // Clear the preamble's pulse support and stop at the first
            // terminal symbol, before its overlap with the last DATA pulse.
            data_start=transmission_samples(p,0);
            data_end=static_cast<std::uint64_t>(std::floor(
                (preamble+total_interval_symbols(p,intervals))*p.sample_rate/p.symbol_rate));
        }
        if(first>=end||first<data_start||end>data_end)
            throw Error("TX gap must lie entirely in DATA, between source samples "+
                std::to_string(data_start)+" and "+std::to_string(data_end));
        return TxGapSamples{first,end,splitmix(options.seed^0x31f9817f9f470a63ULL),request.noise_rms};
    }

    void apply(std::span<std::complex<float>> samples) {
        const auto begin=std::max(first,next);
        const auto stop=std::min(end,next+samples.size());
        if(begin<stop) {
            auto span=samples.subspan(begin-next,stop-begin);
            if(noise_rms>0.) {
                // A sample-indexed uniform draw keeps the bounded white burst
                // identical across different channel request block sizes.
                const auto peak=std::numbers::sqrt3*noise_rms;
                for(std::size_t i=0;i<span.size();++i) {
                    const auto draw=static_cast<double>(splitmix(noise_seed+begin+i)>>11);
                    const auto noise=static_cast<float>(peak*((draw+.5)*0x1p-52-1.));
                    span[i]+=noise;
                    noise_energy+=static_cast<double>(noise)*noise;
                }
            } else {
                std::ranges::fill(span,std::complex<float>{});
            }
            affected+=span.size();
        }
        next+=samples.size();
    }

    bool fully_applied() const {return affected==end-first;}
};

struct OfdmLossBand {
    std::size_t active_first, active_count, first, count;
    double bin_hz;

    OfdmLossBand(const Profile& profile,const GenerousBudget& budget,double position)
        : active_first(static_cast<std::size_t>(std::ceil(profile.ofdm_low_hz*profile.ofdm_fft_size/profile.sample_rate))),
          active_count(budget.total_carriers),first(active_first),count(budget.lost_carriers),
          bin_hz(static_cast<double>(profile.sample_rate)/profile.ofdm_fft_size) {
        if(!count||count>=active_count||active_first+active_count>profile.ofdm_fft_size/2)
            throw Error("Invalid OFDM carrier-loss fixture");
        first+=static_cast<std::size_t>((active_count-count)*position);
    }
};

// Ideal carrier erasure fixture. Transform each complete analytic OFDM tile
// on the transmitter's grid, then send it through the canonical clock and
// AWGN model. A causal hardware filter would also have transition and edge
// responses; this fixture isolates the exact declared carrier-loss budget.
class OfdmCarrierLoss {
    using Sample = std::complex<float>;
public:
    OfdmCarrierLoss(const Profile& profile,OfdmLossBand band)
        : plan_(profile.ofdm_fft_size),tile_(profile.ofdm_fft_size),offset_(tile_.size()),band_(band) {}

    template<class Emit>
    std::size_t read(std::span<Sample> output,Emit&& emit) {
        if(offset_==tile_.size()) {
            const auto count=emit(std::span(tile_));
            if(!count)return 0;
            if(count!=tile_.size())throw Error("Incomplete OFDM tile during carrier loss");
            fft::fft(tile_,false,plan_);
            const auto bins=std::span(tile_);
            std::ranges::fill(bins.subspan(band_.first,band_.count),Sample{});
            // Preserve the erasure after the simulator projects the analytic
            // waveform to real audio, including any residual mirror leakage.
            std::ranges::fill(bins.subspan(tile_.size()-band_.first-band_.count+1,band_.count),Sample{});
            fft::fft(tile_,true,plan_);
            offset_=0;
        }
        const auto count=std::min(output.size(),tile_.size()-offset_);
        std::ranges::copy(std::span(tile_).subspan(offset_,count),output.begin());
        offset_+=count;
        return count;
    }

    std::size_t first_bin() const {return band_.first;}
    std::size_t workspace_bytes() const {
        return tile_.capacity()*sizeof(Sample)+plan_.working_bytes();
    }

private:
    fft::FloatPlan plan_;
    std::vector<Sample> tile_;
    std::size_t offset_;
    OfdmLossBand band_;
};

// Linear, time-invariant alternative to the tile-aligned erasure. Tune the
// symmetric windowed-sinc stop so the loss threshold is halfway between the
// outer erased carrier centers and the adjacent retained carriers.
class CausalOfdmBandStop {
    using Sample = std::complex<float>;
    static constexpr std::size_t fft_size=16384;
public:
    static constexpr std::size_t group_delay=4096;
    static constexpr double loss_db=40.;

    CausalOfdmBandStop(const Profile& p,OfdmLossBand band)
        : band_(band),sample_rate_(p.sample_rate),plan_(fft_size),spectrum_(fft_size),
          tile_(fft_size),history_(2*group_delay) {
        const auto middle=(band_.first+.5*(band_.count-1))*band_.bin_hz;
        const auto edge=.5*band_.count*band_.bin_hz;
        auto narrow=edge;
        auto wide=edge+6.*sample_rate_/group_delay;
        const auto threshold=std::pow(10.,-loss_db/20.);
        for(unsigned i=0;i<26;++i) {
            const auto half_width=.5*(narrow+wide);
            design(middle-half_width,middle+half_width);
            const auto shoulder=std::max(response(middle-edge),response(middle+edge));
            (shoulder>threshold?narrow:wide)=half_width;
        }
        cutoff_low_=middle-wide;
        cutoff_high_=middle+wide;
        design(cutoff_low_,cutoff_high_);
        for(std::size_t k=band_.active_first;k<band_.active_first+band_.active_count;++k) {
            const auto erased=std::abs(response(k*band_.bin_hz))<=threshold;
            const auto reserved=k>=band_.first&&k-band_.first<band_.count;
            if(erased!=reserved)
                throw Error("Causal SSB notch cannot isolate the reserved carrier centers");
        }
        fft::fft(spectrum_,false,plan_);
    }

    template<class Emit>
    std::size_t read(std::span<Sample> output,Emit&& emit) {
        if(output.empty())return 0;
        auto block=output.first(std::min(output.size(),tile_.size()-history_.size()));
        std::size_t count=0;
        if(!source_finished_) {
            count=emit(block);
            source_finished_=count==0;
        }
        if(source_finished_) {
            count=std::min(tail_left_,block.size());
            tail_left_-=count;
            std::ranges::fill(block.first(count),Sample{});
        }
        if(!count)return 0;
        const auto overlap=history_.size();
        std::ranges::copy(history_,tile_.begin());
        std::ranges::copy(block.first(count),tile_.begin()+overlap);
        std::ranges::fill(std::span(tile_).subspan(overlap+count),Sample{});
        std::copy_n(tile_.begin()+count,overlap,history_.begin());
        fft::fft(tile_,false,plan_);
        for(std::size_t i=0;i<tile_.size();++i)tile_[i]*=spectrum_[i];
        fft::fft(tile_,true,plan_);
        std::ranges::copy(std::span(tile_).subspan(overlap,count),block.begin());
        return count;
    }

    std::size_t first_bin() const {return band_.first;}
    double cutoff_low() const {return cutoff_low_;}
    double cutoff_high() const {return cutoff_high_;}
    std::size_t workspace_bytes() const {
        return (spectrum_.capacity()+tile_.capacity()+history_.capacity())*sizeof(Sample)+plan_.working_bytes();
    }

private:
    void design(double low_hz,double high_hz) {
        constexpr auto pi=std::numbers::pi;
        const auto low=low_hz/sample_rate_,high=high_hz/sample_rate_;
        spectrum_[group_delay]=static_cast<float>(1.-2.*(high-low));
        for(std::size_t n=1;n<=group_delay;++n) {
            const auto x=pi*n/group_delay;
            const auto window=.42+.5*std::cos(x)+.08*std::cos(2.*x);
            const auto coefficient=-window*(std::sin(2.*pi*high*n)-std::sin(2.*pi*low*n))/(pi*n);
            spectrum_[group_delay-n]=spectrum_[group_delay+n]=static_cast<float>(coefficient);
        }
    }

    double response(double hz) const {
        const auto omega=2.*std::numbers::pi*hz/sample_rate_;
        double gain=spectrum_[group_delay].real();
        for(std::size_t n=1;n<=group_delay;++n)gain+=2.*spectrum_[group_delay+n].real()*std::cos(omega*n);
        return gain;
    }

    OfdmLossBand band_;
    double sample_rate_,cutoff_low_=0.,cutoff_high_=0.;
    fft::FloatPlan plan_;
    std::vector<Sample> spectrum_,tile_,history_;
    std::size_t tail_left_=2*group_delay;
    bool source_finished_=false;
};

// A stationary analog-style fixture applied to receiver PCM after modeled
// propagation. Each section keeps its state across block and quiet boundaries.
// It also shapes channel noise, so the configured C/N0 is measured before it.
class ProbeAudioFilter {
public:
    ProbeAudioFilter(const AudioFilterSettings& config,double sample_rate):sample_rate_(sample_rate) {
        constexpr std::array butterworth_q{.541196100146197,1.306562964876377};
        for(auto q:butterworth_q) {
            if(config.highpass_hz>0.)add_shoulder(config.highpass_hz,q,true);
            if(config.lowpass_hz>0.)add_shoulder(config.lowpass_hz,q,false);
        }
        if(config.notch_db>0.) {
            const auto omega=2.*std::numbers::pi*notch_hz/sample_rate_;
            const auto middle=-2.*std::cos(omega);
            const auto alpha=std::sin(omega)/(2.*notch_q);
            const auto gain=std::pow(10.,-config.notch_db/40.);
            add(1.+alpha*gain,middle,1.-alpha*gain,1.+alpha/gain,middle,1.-alpha/gain);
        }
    }

    void process(std::span<float> samples) {
        for(auto& sample:samples)sample=static_cast<float>(process_sample(sample));
    }

    double process_sample(double value) {
        for(std::size_t index=0;index<count_;++index)value=sections_[index].process(value);
        return value;
    }

    double power_response(double hz) const {
        const auto z=std::polar(1.,-2.*std::numbers::pi*hz/sample_rate_);
        const auto z2=z*z;
        double power=1.;
        for(std::size_t index=0;index<count_;++index) {
            const auto& s=sections_[index];
            power*=std::norm((s.b0+s.b1*z+s.b2*z2)/(1.+s.a1*z+s.a2*z2));
        }
        return power;
    }

    double average_power_response(double lo,double hi) const {
        constexpr std::size_t points=512;
        double sum=0.;
        for(std::size_t i=0;i<points;++i)
            sum+=power_response(lo+(hi-lo)*(i+.5)/points);
        return sum/points;
    }

    static constexpr double notch_hz=1750.,notch_q=8.;

private:
    struct Biquad {
        double b0,b1,b2,a1,a2;
        double first=0.,second=0.;
        double process(double input) {
            const auto output=b0*input+first;
            first=b1*input-a1*output+second;
            second=b2*input-a2*output;
            return output;
        }
    };

    void add_shoulder(double hz,double q,bool highpass) {
        const auto omega=2.*std::numbers::pi*hz/sample_rate_;
        const auto c=std::cos(omega);
        const auto alpha=std::sin(omega)/(2.*q);
        const auto edge=(highpass?1.+c:1.-c)*.5;
        add(edge,(highpass?-2.:2.)*edge,edge,1.+alpha,-2.*c,1.-alpha);
    }

    void add(double b0,double b1,double b2,double a0,double a1,double a2) {
        sections_[count_++]={b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
    }

    double sample_rate_;
    std::array<Biquad,5> sections_{};
    std::size_t count_=0;
};

// A causal complex-envelope FM fixture. The limiter's amplitude normalization
// cancels when taking the argument of successive complex samples. The wrapped
// instantaneous phase difference retains the discriminator's threshold effect.
class FmRfHop {
public:
    FmRfHop(const FmLinkSettings& settings,double rate,double delay_ms,double doppler_hz,double offset_hz,
            std::uint64_t seed)
        : rate_(rate), deviation_step_(2.*std::numbers::pi*settings.deviation_hz/rate),
          offset_step_(2.*std::numbers::pi*offset_hz/rate),
          if_alpha_(1.-std::exp(-2.*std::numbers::pi*if_pole_hz/rate)),
          noise_scale_(settings.rf_cn_db?
              std::sqrt(.5*std::pow(10.,-*settings.rf_cn_db/10.)*(2.-if_alpha_)/if_alpha_):0.),
          echo_scale_(std::pow(10.,settings.echo_db/20.)),
          delay_samples_(delay_ms*.001*rate),
          echo_(doppler_hz>0.?
              std::optional<channel_model::detail::FixedGaussianRay>(std::in_place,doppler_hz,seed):std::nullopt),
          history_(echo_?static_cast<std::size_t>(std::ceil(delay_samples_))+1:0,{1.,0.}),
          noise_(seed^0x464d2d52462d4951ULL) {}

    double process(double input) {
        clipped_+=std::abs(input)>1.;
        phase_=std::remainder(phase_+offset_step_+deviation_step_*std::clamp(input,-1.,1.),2.*std::numbers::pi);
        auto signal=std::polar(1.,phase_);
        if(echo_) {
            history_[cursor_]=signal;
            const auto lag=static_cast<std::size_t>(delay_samples_);
            const auto between=delay_samples_-lag;
            const auto newer=(cursor_+history_.size()-lag)%history_.size();
            const auto older=(newer+history_.size()-1)%history_.size();
            const auto delayed=history_[newer]*(1.-between)+history_[older]*between;
            signal+=echo_scale_*echo_->value(static_cast<long double>(samples_)/rate_)*delayed;
            cursor_=(cursor_+1)%history_.size();
        }
        if(noise_scale_!=0.)signal+=noise_scale_*std::complex<double>{normal_(noise_),normal_(noise_)};
        const auto previous=if_output_;
        if_output_+=if_alpha_*(signal-if_output_);
        ++samples_;
        return std::arg(if_output_*std::conj(previous))/deviation_step_;
    }

    std::uint64_t clipped() const {return clipped_;}
    double noise_equivalent_bandwidth_hz() const {return rate_*if_alpha_/(2.-if_alpha_);}
    std::size_t workspace_bytes() const {return history_.capacity()*sizeof(std::complex<double>);}
    static constexpr double if_pole_hz=9000.;

private:
    const double rate_, deviation_step_, offset_step_, if_alpha_, noise_scale_, echo_scale_, delay_samples_;
    std::optional<channel_model::detail::FixedGaussianRay> echo_;
    std::vector<std::complex<double>> history_;
    std::mt19937_64 noise_;
    std::normal_distribution<double> normal_;
    std::complex<double> if_output_{1.,0.};
    double phase_=0.;
    std::uint64_t samples_=0, clipped_=0;
    std::size_t cursor_=0;
};

class FmRadioLink {
public:
    FmRadioLink(const FmLinkSettings& config,const SimulationSettings& settings,double rate)
        : first_(config,rate,settings.delay_ms*settings.margin,settings.doppler_hz*settings.margin,config.rf_offset_hz,
                 settings.seed.value_or(0)^0x464d2d484f502d31ULL),
          repeater_(config.repeater?std::optional<FmRfHop>(std::in_place,config,rate,0.,0.,0.,
                    settings.seed.value_or(0)^0x464d2d484f502d32ULL):std::nullopt),
          repeater_voice_({"voice",300.,2700.},rate), receive_audio_({"data",250.,3200.},rate),
          keyup_(static_cast<std::uint64_t>(std::round(config.keyup_ms*.001*rate))),
          tail_(static_cast<std::size_t>(std::ceil((.06+settings.delay_ms*.001*settings.margin)*rate))),
          tail_left_(tail_) {}

    template<class Emit>
    std::size_t read(std::span<std::complex<float>> output,Emit&& emit) {
        auto count=source_ended_?0:emit(output);
        if(count==0) {
            source_ended_=true;
            count=std::min(output.size(),tail_left_);
            std::ranges::fill(output.first(count),std::complex<float>{});
            tail_left_-=count;
        }
        for(auto& sample:output.first(count)) {
            const double emitted=sample.real();
            auto audio=first_.process(emitted);
            if(repeater_)audio=repeater_->process(repeater_voice_.process_sample(audio));
            audio=receive_audio_.process_sample(audio);
            const auto value=muted_samples_<keyup_?0.F:static_cast<float>(audio);
            muted_samples_+=muted_samples_<keyup_;
            emitted_energy_+=emitted*emitted;
            recovered_energy_+=static_cast<double>(value)*value;
            sample={value,0.F};
        }
        samples_+=count;
        return count;
    }

    static SimulationSettings audio_transport(SimulationSettings settings) {
        // RF propagation already happened. Preserve the converter clock and
        // downstream audio noise on real, demodulated PCM.
        settings.delay_ms=0.;
        settings.doppler_hz=0.;
        settings.baseband_phase_rad_sqrt_s=0.;
        return settings;
    }

    std::size_t tail_samples() const {return tail_;}
    std::uint64_t muted_samples() const {return muted_samples_;}
    std::uint64_t transmit_clipped() const {return first_.clipped();}
    std::uint64_t repeater_clipped() const {return repeater_?repeater_->clipped():0;}
    double noise_equivalent_bandwidth_hz() const {return first_.noise_equivalent_bandwidth_hz();}
    double emitted_rms() const {return samples_?std::sqrt(emitted_energy_/samples_):0.;}
    double recovered_rms() const {return samples_?std::sqrt(recovered_energy_/samples_):0.;}
    std::size_t workspace_bytes() const {
        return sizeof(*this)+first_.workspace_bytes()+(repeater_?repeater_->workspace_bytes():0);
    }

private:
    FmRfHop first_;
    std::optional<FmRfHop> repeater_;
    ProbeAudioFilter repeater_voice_, receive_audio_;
    const std::uint64_t keyup_;
    std::uint64_t muted_samples_=0, samples_=0;
    double emitted_energy_=0., recovered_energy_=0.;
    const std::size_t tail_;
    std::size_t tail_left_;
    bool source_ended_=false;
};

struct Probe {
    struct PrefixComparison {
        std::size_t hard_sign_errors = 0, neutral = 0, nonfinite = 0;
        double evm = 0.;
    };
    struct MemoryObservation {
        std::string_view stage;
        std::optional<std::uint64_t> wire_cycle;
        double receiver_wall_seconds = 0;
        std::optional<ProcessMemory> memory;
    };
    const std::optional<ProcessMemory> baseline_memory=process_memory();
    const Options& options;
    const Bytes& source;
    const std::size_t encoded_bytes;
    const std::string encoded_hash;
    const TransmitEstimate estimate;
    std::optional<TxGapSamples> tx_gap;
    const WaveformSettings waveform;
    StreamEncoder encoder;
    Transmitter tx;
    std::optional<datapump::fast::probe::AcousticMatrixChannel> matrix_channel;
    std::optional<OfdmCarrierLoss> ofdm_carrier_loss;
    std::optional<CausalOfdmBandStop> causal_ofdm_loss;
    std::optional<FmRadioLink> fm_radio_link;
    const std::uint64_t modeled_preroll;
    std::uint64_t modeled_preroll_remaining;
    SimulationChannel channel;
    std::optional<ProbeAudioFilter> ssb_receive_filter;
    StreamDecoder decoder;
    Receiver receiver;
    Metrics digital, captured;
    std::uint64_t samples = 0, peak_spool_bytes = 0;
    std::optional<std::uint64_t> acquired_samples;
    std::array<std::array<std::uint8_t,physical_interval_bits>,2> transmitted_prefix{};
    std::array<PrefixComparison,2> compared_prefix{};
    std::size_t prefix_sent = 0, prefix_compared = 0;
    const std::size_t intervals_per_cycle;
    const std::uint64_t bootstrap_limit_samples;
    std::stop_source& receiver_stop;
    std::uint64_t submitted_intervals=0;
    bool bootstrap_checked=false, bootstrap_validated=false;
    std::size_t bootstrap_nonfinite_llrs=0;
    std::optional<std::uint64_t> last_requested_feedback,last_validated_feedback;
    std::string_view receiver_stage="receiver_dsp";
    std::array<MemoryObservation,32> memory_trace{};
    std::size_t memory_observations=0;
    double receiver_wall = 0, max_push_wall = 0;
    std::optional<Clock::time_point> receiver_work_started;
    double ideal_finish_seconds = 0, modeled_backlog_seconds = 0;

    Probe(const Options& o, const Bytes& input, const std::optional<Crypto>& key, PreparedXzSource xz,
          std::stop_source& stop)
        : options(o), source(input), encoded_bytes(xz.encoded.size()), encoded_hash(digest(xz.encoded)),
          estimate(estimate_transmission(o.profile, o.encryption, encoded_bytes,false,o.mark_tape)),
          tx_gap(TxGapSamples::for_transfer(o,estimate.intervals)),
          waveform(diagnostic_waveform(o,key)),
          encoder(datapump::fast::testing::deterministic_encoder(o.profile, key, byte_source(std::move(xz.encoded)),
              o.seed ^ 0x4267e23dba723f99ULL, SourceEncoding::xz)),
          tx(o.profile, [&](std::span<std::uint8_t> bits) {
              if (!encoder.next_interval(bits)) return false;
              if (!options.live && prefix_sent<transmitted_prefix.size())
                  std::ranges::copy(bits,transmitted_prefix[prefix_sent++].begin());
              return true;
          },{},waveform),
          matrix_channel((o.expected&&acoustic_expected_channel(o.profile.channel))||o.ssb_many_ray?
              std::optional<datapump::fast::probe::AcousticMatrixChannel>(
              std::in_place,o.profile,o.channel,o.ssb_many_ray?std::nullopt:o.expected->budget,
              o.many_ray(),o.acoustic_frequency_loss,
              transmission_samples(o.profile,estimate.intervals)+(o.mark_tape?tape_mark_samples(o.profile):0)):std::nullopt),
          ofdm_carrier_loss(o.ofdm_frequency_loss()&&!o.ssb_loss_causal?
              std::optional<OfdmCarrierLoss>(std::in_place,o.profile,
                  OfdmLossBand{o.profile,*o.expected->budget,o.ssb_frequency_loss_position}):std::nullopt),
          causal_ofdm_loss(o.ssb_loss_causal?
              std::optional<CausalOfdmBandStop>(std::in_place,o.profile,
                  OfdmLossBand{o.profile,*o.expected->budget,o.ssb_frequency_loss_position}):std::nullopt),
          fm_radio_link(o.fm_link?std::optional<FmRadioLink>(std::in_place,*o.fm_link,o.channel,o.profile.sample_rate):
              std::nullopt),
          modeled_preroll(!o.live&&o.replay_capture.empty()&&fsk::parallel::uses_bank(o.profile)?
              datapump::fast::detail::cable_capture_preroll(o.profile.sample_rate):0),
          modeled_preroll_remaining(modeled_preroll),
          channel(o.profile, matrix_channel?matrix_channel->settings():
              fm_radio_link?FmRadioLink::audio_transport(o.channel):o.channel, [&](std::span<std::complex<float>> out) {
              // Model observed ambient before the physical waveform. The
              // live path already observes capture before starting playback.
              if(modeled_preroll_remaining) {
                  const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(out.size(),modeled_preroll_remaining));
                  std::ranges::fill(out.first(count),std::complex<float>{});
                  modeled_preroll_remaining-=count;
                  return count;
              }
              const auto emit=[&](auto samples) {
                  const auto count=tx.read_analytic(samples);
                  if(tx_gap&&tx_gap->noise_rms==0.)tx_gap->apply(samples.first(count));
                  return count;
              };
              const auto impaired=[&](std::span<std::complex<float>> samples) {
                  const auto count=ofdm_carrier_loss?ofdm_carrier_loss->read(samples,emit):
                      causal_ofdm_loss?causal_ofdm_loss->read(samples,emit):emit(samples);
                  // Add the local interfering audio after a modeled carrier erasure.
                  if(tx_gap&&tx_gap->noise_rms>0.)tx_gap->apply(samples.first(count));
                  return count;
              };
              return matrix_channel?matrix_channel->read(out,impaired):
                  fm_radio_link?fm_radio_link->read(out,impaired):impaired(out);
          },
              (o.live||!o.replay_capture.empty())?ChannelPurpose::live_playback:ChannelPurpose::receiver_simulation,
              o.replay_capture.empty()?
                std::optional{simulation_source_data_end_sample(o.profile,estimate.intervals)+modeled_preroll+
                (o.mark_tape?tape_mark_samples(o.profile):0)}:std::nullopt,
              o.tx_gain),
          ssb_receive_filter(o.ssb_filter?std::optional<ProbeAudioFilter>(std::in_place,*o.ssb_filter,
              o.profile.sample_rate):std::nullopt),
          decoder(o.profile, key, decoder_quota, SourceEncoding::xz),
          receiver(make_receiver(o,stop.get_token())),intervals_per_cycle(o.profile.capacity_mode?cycle_intervals(o.profile):0),
          // Allow public pilot lookahead and, for cable, the actual capture
          // preroll. This is a probe budget only, outside the receiver.
          bootstrap_limit_samples(o.bootstrap_gate?transmission_samples(o.profile,intervals_per_cycle)+
              o.profile.sample_rate/(o.live?2:4)+modeled_preroll+(o.mark_tape?tape_mark_samples(o.profile):0):0),
          receiver_stop(stop) {
        if(o.expected)
            channel.reserve_quiet_observation(detail::cable_completion_grace_samples(o.profile));
        record_memory("receiver_ready");
    }

    void record_memory(std::string_view stage,std::optional<std::uint64_t> cycle={}) noexcept {
        const auto service=receiver_wall+(receiver_work_started?elapsed(*receiver_work_started):0.);
        memory_trace[memory_observations++%memory_trace.size()]={stage,cycle,service,process_memory()};
    }

    Receiver make_receiver(const Options& o,std::stop_token stop) {
        const auto submit = [this](std::span<const float> soft,bool feedback) {
            receiver_stage="codec";
            // Offline receipt only. The receiver and decoder never consume
            // the transmitter's protected bits or the comparison result.
            if (!options.live && options.replay_capture.empty() &&
                prefix_compared<prefix_sent && soft.size()==physical_interval_bits) {
                const auto& expected=transmitted_prefix[prefix_compared];
                auto& receipt=compared_prefix[prefix_compared++];
                receipt.evm=progress().evm;
                for(std::size_t i=0;i<soft.size();++i) {
                    if(!std::isfinite(soft[i]))++receipt.nonfinite;
                    else if(soft[i]==0.F)++receipt.neutral;
                    else receipt.hard_sign_errors+=(soft[i]>0.F)!=bool(expected[i]);
                }
            }
            const bool closing=intervals_per_cycle && submitted_intervals%intervals_per_cycle==intervals_per_cycle-1;
            const bool check_bootstrap=options.bootstrap_gate && submitted_intervals==intervals_per_cycle-1;
            if(options.bootstrap_gate && submitted_intervals<intervals_per_cycle)
                bootstrap_nonfinite_llrs+=static_cast<std::size_t>(std::ranges::count_if(soft,[](float llr) {
                    return !std::isfinite(llr);
                }));
            if(closing) {
                const auto cycle=submitted_intervals/intervals_per_cycle;
                if(feedback)last_requested_feedback=cycle;
                record_memory("before_codec_cycle",cycle);
            }
            auto event=decoder.push_interval(soft,feedback||check_bootstrap);
            if(feedback && event)last_validated_feedback=event->wire_ordinal;
            if(check_bootstrap) {
                const auto validation=options.encryption?CapacityCycleValidation::bootstrap_credential_verified:CapacityCycleValidation::checksummed;
                bootstrap_checked=true;
                bootstrap_validated=event && event->wire_ordinal==0 && event->validation==validation;
                if(!bootstrap_passed() || options.bootstrap_only)receiver_stop.request_stop();
            }
            if(closing)record_memory("after_codec_cycle",submitted_intervals/intervals_per_cycle);
            ++submitted_intervals;
            peak_spool_bytes=std::max(peak_spool_bytes,decoder.snapshot().spool_bytes);
            receiver_stage="receiver_dsp";
            return feedback?std::move(event):std::nullopt;
        };
        auto receive_waveform=waveform;
        if(o.mark_tape)receive_waveform.epoch.reset();
        return Receiver(o.profile,submit,{},{},stop,o.assumptions,{},ReceiverInputModel::unknown,std::move(receive_waveform));
    }

    const ModemProgress& progress() const {
        return receiver.progress();
    }
    std::optional<std::uint64_t> completion_tick() const {
        return receiver.physical_completion_input_tick();
    }

    bool bootstrap_passed() const { return bootstrap_validated && !bootstrap_nonfinite_llrs; }
    bool bootstrap_pending() const { return bootstrap_limit_samples && !bootstrap_passed(); }
    std::uint64_t input_limit(std::uint64_t full_limit) const {
        return bootstrap_pending()?std::min(bootstrap_limit_samples,full_limit):full_limit;
    }

    const char* bootstrap_end_reason() const {
        if(!bootstrap_checked)return nullptr;
        if(!bootstrap_passed())return "bootstrap_rejected";
        return options.bootstrap_only?"bootstrap_verified":nullptr;
    }

    const char* input_limit_reason(std::uint64_t full_limit) const {
        if(samples<input_limit(full_limit))return "wall_limit";
        if(bootstrap_pending() && bootstrap_limit_samples<=full_limit)
            return "bootstrap_audio_limit";
        return "audio_limit";
    }

    std::size_t produce(std::span<float> out) {
        const auto n = channel.read(out);
        if(ssb_receive_filter)ssb_receive_filter->process(out.first(n));
        digital.add(out.first(n));
        return n;
    }
    void consume(std::span<const float> pcm) {
        captured.add(pcm);
        const auto started = Clock::now();
        receiver_work_started=started;
        const auto record_time=[&] {
            const auto duration=elapsed(started);
            receiver_wall+=duration;
            receiver_work_started.reset();
            max_push_wall=std::max(max_push_wall,duration);
            if(!options.live && !options.replay_paced) {
                // Replay measured block service against ideal arrivals. This
                // estimate applies to unpaced input, where no real inter-block
                // arrivals can be observed.
                const auto arrival=static_cast<double>(samples+pcm.size())/options.profile.sample_rate;
                ideal_finish_seconds=std::max(ideal_finish_seconds,arrival)+duration;
                modeled_backlog_seconds=std::max(modeled_backlog_seconds,ideal_finish_seconds-arrival);
            }
        };
        std::size_t consumed=0;
        try {
            consumed=receiver.consume(pcm);
        } catch(...) {
            record_time();
            throw;
        }
        record_time();
        samples += consumed;
        if (!acquired_samples && progress().acquired) acquired_samples = samples;
    }
    bool exact() const {
        const auto result = decoder.result();
        if(!result || !std::ranges::equal(result->bytes(), source))return false;
        return options.text_specified ? !result->is_attachment() :
            result->is_attachment() && result->filename()==filename;
    }
};

void write_fsk_acquisition_json(const Receiver& receiver) {
    std::cout<<",\"fsk_acquisition\":";
    const auto* native=datapump::fast::detail::ReceiverDiagnostics::fsk(receiver);
    if(!native){std::cout<<"null";return;}
    const auto q=native->quiet_progress();
    std::cout<<"{\"timing_publications\":"<<q.timing_qualified_publications
        <<",\"pilot_attempts\":"<<q.groups<<",\"positive_pilots\":"<<q.sync_present
        <<",\"erased_data_groups\":"<<q.erased_data_groups
        <<",\"timing_width_max_input_samples\":"<<q.timing_width_max
        <<",\"timing_origin_input_tick\":"<<native->timing_origin_input_tick()
        <<",\"worker_budget\":"<<native->worker_budget()<<",\"started_helpers\":"<<native->started_helpers()
        <<",\"receiver_peak_workspace_bytes\":"<<receiver.workspace_bytes()<<'}';
    std::cout<<",\"fsk_quiet\":{\"received_tick\":"<<q.received_tick
        <<",\"longest_ledger_ticks\":"<<q.longest_ledger_ticks
        <<",\"ledger_ticks\":"<<q.ledger_ticks
        <<",\"active_terminal_margin\":"<<q.active_terminal_margin<<'}';
}

struct RetainedCapture {
    std::uint64_t observed_samples = 0;
    std::size_t recorded_samples = 0, workspace_bytes = 0;
    bool discontinuity_reported = false;
    Metrics levels;
    std::string sha256, error;
};

std::string save_capture(const std::filesystem::path& path,std::span<float> samples) {
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
    if constexpr(std::endian::native!=std::endian::little) {
        for(auto& sample:samples) {
            const auto word=std::bit_cast<std::uint32_t>(sample);
            sample=std::bit_cast<float>((word<<24)|((word&0xff00)<<8)|((word>>8)&0xff00)|(word>>24));
        }
    }
    const auto bytes=std::span(reinterpret_cast<const std::uint8_t*>(samples.data()),samples.size_bytes());
    auto hash=digest(bytes);
#ifdef _WIN32
    auto* file=_wfopen(path.c_str(),L"wbx");
#else
    auto* file=std::fopen(path.c_str(),"wbx");
#endif
    if(!file)throw Error("cannot exclusively create retained Fast capture");
    const bool written=std::fwrite(bytes.data(),1,bytes.size(),file)==bytes.size();
    const bool closed=std::fclose(file)==0;
    if(!written || !closed) {
        std::error_code ignored;
        std::filesystem::remove(path,ignored);
        throw Error("cannot write retained Fast capture");
    }
    return hash;
}

struct Run {
    struct ReplayPacing {
        Clock::time_point origin;
        std::uint64_t maximum_waiting_samples = 0;
        double maximum_block_lag_seconds = 0.;
    };
    std::string end_reason, error, audio_error;
    std::optional<audio::StreamFormat> capture_format, playback_format;
    std::optional<ProcessMemory> audio_ready_memory;
    std::size_t fifo_bytes = 0, fifo_capacity_samples = 0, maximum_backlog_samples = 0;
    std::size_t capture_pending_at_stop = 0;
    std::optional<std::uint64_t> failed_input_first_sample;
    std::size_t failed_input_samples = 0;
    std::optional<RetainedCapture> retained_capture;
    std::filesystem::path replay_capture_path;
    std::uint64_t replay_capture_samples = 0;
    std::optional<ReplayPacing> replay_pacing;
    std::string_view failed_receiver_stage;
};

bool receive_block(Probe& probe,std::span<const float> pcm,Run& run) {
    const auto first=probe.samples;
    try {
        probe.consume(pcm);
        const auto failure=probe.progress().failure;
        if(failure.empty())return true;
        run.error=failure;
    } catch(const std::exception& error) {
        run.error=error.what();
    }
    probe.record_memory("receiver_failure");
    run.failed_input_first_sample=first;
    run.failed_input_samples=pcm.size();
    run.failed_receiver_stage=probe.receiver_stage;
    run.end_reason="receiver_error";
    return false;
}

Run offline(Probe& probe, Clock::time_point deadline, std::uint64_t limit) {
    Run run;
    const auto& profile=probe.options.profile;
    std::array<float, block_samples> pcm{};
    while (probe.samples < probe.input_limit(limit) && Clock::now() < deadline) {
        const auto request = static_cast<std::size_t>(std::min<std::uint64_t>(pcm.size(), probe.input_limit(limit) - probe.samples));
        const auto n = probe.produce(std::span(pcm).first(request));
        if (!n) { run.end_reason = "simulated_channel_eof"; return run; }
        if(!receive_block(probe,std::span(pcm).first(n),run))return run;
        if(const auto reason=probe.bootstrap_end_reason()) { run.end_reason=reason; return run; }
        if (probe.progress().physical_complete) {
            if(probe.bootstrap_pending()) { run.end_reason="bootstrap_missing"; return run; }
            // The local model's DATA endpoint guards this measurement only.
            // The native receiver derives completion from its observations.
            const auto complete=probe.completion_tick();
            const auto data_end=simulation_completion_guard_sample(profile,probe.channel.report());
            run.end_reason = complete&&data_end&&*complete>=*data_end ?
                "physical_completion":"early_physical_completion";
            return run;
        }
    }
    run.end_reason = probe.input_limit_reason(limit);
    return run;
}

Run replay_capture(Probe& probe, Clock::time_point deadline, std::uint64_t limit) {
    Run run;
    const auto& o=probe.options;
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
    run.replay_capture_path=o.replay_capture;
    std::ifstream input(o.replay_capture,std::ios::binary|std::ios::ate);
    if(!input)throw Error("cannot open retained Fast PCM capture");
    const auto bytes=input.tellg();
    if(bytes<=0)throw Error("retained Fast PCM capture is empty");
    if(static_cast<std::uint64_t>(bytes)%sizeof(float))
        throw Error("retained Fast PCM capture ends with a partial float sample");
    const std::uint64_t samples=static_cast<std::uint64_t>(bytes)/sizeof(float);
    if(samples>limit)throw Error("retained Fast PCM capture exceeds the selected audio limit");
    run.replay_capture_samples=samples;
    input.seekg(0);
    if(o.replay_paced)run.replay_pacing.emplace(Clock::now());
    const auto rate=o.profile.sample_rate;
    const auto duration=[&](std::uint64_t count) {
        return std::chrono::duration<double>(static_cast<double>(count)/rate);
    };
    const auto arrived=[&](Clock::time_point now) {
        const auto elapsed=std::chrono::duration<double>(now-run.replay_pacing->origin).count();
        const auto count=std::clamp(elapsed*rate,0.,static_cast<double>(samples));
        return static_cast<std::uint64_t>(count);
    };
    const auto record_waiting=[&](Clock::time_point now,std::uint64_t dispatched) {
        const auto due=arrived(now);
        auto& peak=run.replay_pacing->maximum_waiting_samples;
        if(due>dispatched)peak=std::max(peak,due-dispatched);
    };

    // Decode bounded little-endian float32 blocks. The captured stream is the
    // receiver input: do not regenerate, reshape, attenuate or add model noise.
    std::array<std::uint8_t,block_samples*sizeof(float)> raw{};
    std::array<float,block_samples> pcm{};
    std::uint64_t read_samples=0;
    const auto stop_at_deadline=[&] {
        const auto now=Clock::now();
        if(now<deadline)return false;
        if(run.replay_pacing)record_waiting(now,probe.samples);
        run.end_reason="wall_limit";
        probe.receiver_stop.request_stop();
        return true;
    };
    run.end_reason="capture_eof";
    while(input && read_samples<samples) {
        if(stop_at_deadline())break;
        const auto request=static_cast<std::streamsize>(std::min<std::uint64_t>(
            raw.size(),(samples-read_samples)*sizeof(float)));
        input.read(reinterpret_cast<char*>(raw.data()),request);
        const auto read_bytes=input.gcount();
        if(read_bytes<=0 || read_bytes%sizeof(float))
            throw Error("retained Fast PCM capture changed or was truncated during replay");
        const auto count=static_cast<std::size_t>(read_bytes/sizeof(float));
        for(std::size_t i=0;i<count;++i) {
            const auto at=i*sizeof(float);
            const std::uint32_t word=std::uint32_t(raw[at])|
                (std::uint32_t(raw[at+1])<<8)|(std::uint32_t(raw[at+2])<<16)|
                (std::uint32_t(raw[at+3])<<24);
            pcm[i]=std::bit_cast<float>(word);
            if(!std::isfinite(pcm[i]))
                throw Error("retained Fast PCM capture contains a non-finite sample");
        }

        std::size_t offset=0;
        const auto block_end=read_samples+count;
        if(run.replay_pacing) {
            const auto ready=run.replay_pacing->origin+std::chrono::ceil<Clock::duration>(duration(block_end));
            // A fixed monotonic origin preserves the original cadence after a
            // slow push. If late, consume overdue samples without sleeping.
            if(Clock::now()<ready)std::this_thread::sleep_until(std::min(ready,deadline));
        }
        while(offset<count && !probe.progress().physical_complete) {
            if(stop_at_deadline())return run;
            const auto before=probe.samples;
            if(run.replay_pacing)record_waiting(Clock::now(),before);
            const bool received=receive_block(probe,std::span<const float>(pcm).subspan(offset,count-offset),run);
            if(run.replay_pacing) {
                const auto now=Clock::now();
                // As with a real queue, exclude the PCM already handed to
                // this push while counting samples that arrived behind it.
                record_waiting(now,block_end);
                const auto lag=std::chrono::duration<double>(now-run.replay_pacing->origin)-duration(probe.samples);
                auto& peak=run.replay_pacing->maximum_block_lag_seconds;
                peak=std::max(peak,lag.count());
            }
            if(!received)
                return run;
            if(run.replay_pacing && stop_at_deadline())return run;
            const auto consumed=probe.samples-before;
            if(!consumed) {
                if(probe.progress().physical_complete)break;
                run.end_reason="receiver_stopped";
                probe.receiver_stop.request_stop();
                return run;
            }
            offset+=static_cast<std::size_t>(consumed);
            read_samples+=consumed;
        }
        if(probe.progress().physical_complete) {
            run.end_reason="physical_completion";
            break;
        }
        if(!input && !input.eof())throw Error("cannot read retained Fast PCM capture");
    }
    if(read_samples<samples && run.end_reason!="physical_completion" && run.end_reason!="wall_limit")
        throw Error("retained Fast PCM capture stopped before its declared length");
    return run;
}

Run live(Probe& probe, Clock::time_point deadline, std::uint64_t limit) {
    const auto& o=probe.options;
    Run run;
    if(!o.retain_capture.empty() && std::filesystem::exists(o.retain_capture))
        throw Error("retained Fast capture output already exists");
    auto capture_limit=std::min(static_cast<std::size_t>(limit),
        retained_capture_seconds*std::min(o.profile.sample_rate,default_probe_sample_rate));
    if(o.extended_fixture(o.profile.channel))capture_limit=static_cast<std::size_t>(limit);
    else if(o.expected&&o.expected->channel==Channel::acoustic)
        capture_limit=std::min(static_cast<std::size_t>(limit),
            static_cast<std::size_t>(standard_audio_seconds*o.profile.sample_rate));
    std::vector<float> retained_pcm(o.retain_capture.empty()?0:capture_limit);
    if(!retained_pcm.empty()) {
        run.retained_capture.emplace();
        run.retained_capture->workspace_bytes=retained_pcm.capacity()*sizeof(float);
    }
    namespace native=datapump::fast::detail;
    const native::CableOptions options{o.profile,o.capture_device,o.playback_device,audio::ChannelMode::left_mono,
        o.tx_gain,native::cable_upper_hz(o.profile,probe.channel.report()),o.exclusive,limit,deadline};
    native::CableCallbacks callbacks;
    callbacks.produce=[&](std::span<float> pcm) {
        const auto count=probe.produce(pcm);
        const auto& report=probe.channel.report();
        return native::CableProduced{count,report.quiet_start_sample.has_value()};
    };
    callbacks.consume=[&](std::span<const float> pcm,bool) {
        const auto previous=probe.samples;
        if(receive_block(probe,pcm,run)) {
            if(const auto reason=probe.bootstrap_end_reason())run.end_reason=reason;
            else if(probe.progress().physical_complete)
                run.end_reason=probe.bootstrap_pending()?"bootstrap_missing":"physical_completion";
        }
        const auto failure=probe.progress().failure;
        return native::CableConsumed{static_cast<std::size_t>(probe.samples-previous),
            !run.end_reason.empty()&&failure.empty(),failure};
    };
    callbacks.input_limit=[&]{return probe.input_limit(limit);};
    callbacks.has_acquired=[&]{return probe.progress().acquired;};
    if(run.retained_capture)callbacks.capture_observer=[&](std::span<const float> pcm) {
        auto& receipt=*run.retained_capture;
        const auto output=std::span(retained_pcm).subspan(receipt.recorded_samples);
        const auto count=std::min(output.size(),pcm.size());
        std::ranges::copy(pcm.first(count),output.begin());
        receipt.recorded_samples+=count;
        receipt.observed_samples+=pcm.size();
        return true;
    };
    callbacks.playback_ready=[&]{run.audio_ready_memory=process_memory();};
    const auto transport=native::run_cable_loopback(options,callbacks,probe.receiver_stop);
    run.maximum_backlog_samples=transport.peak_samples;
    run.capture_pending_at_stop=transport.pending_samples;
    run.fifo_capacity_samples=transport.capacity_samples;
    run.fifo_bytes=transport.workspace_bytes;
    run.capture_format=transport.capture_format;
    run.playback_format=transport.playback_format;
    if(transport.end!=native::CableEnd::receiver_failure)run.audio_error=transport.error;
    if(run.error.empty()) {
        if(!run.audio_error.empty()) {
            run.error=run.audio_error;
            run.end_reason="audio_error";
        } else if(transport.end!=native::CableEnd::receiver) {
            run.end_reason=transport.end==native::CableEnd::audio_limit?probe.input_limit_reason(limit):
                std::string(native::cable_end_name(transport.end));
        }
    }
    if(run.end_reason=="physical_completion") {
        const auto complete=probe.completion_tick();
        const auto& report=probe.channel.report();
        const auto minimum=native::cable_terminal_completion_minimum(o.profile,report,*o.assumptions,transport);
        if(!complete||!minimum||*complete<*minimum||*complete>transport.consumed_samples)
            run.end_reason="early_physical_completion";
    }
    if(run.retained_capture) {
        auto& receipt=*run.retained_capture;
        receipt.discontinuity_reported=transport.capture_discontinuity;
        auto samples=std::span(retained_pcm).first(receipt.recorded_samples);
        receipt.levels.add(samples);
        try {
            if(samples.empty())throw Error("no audio samples were available to retain");
            receipt.sha256=save_capture(o.retain_capture,samples);
        } catch(const std::exception& error) {
            receipt.error=error.what();
            if(run.error.empty()) {
                run.error=receipt.error;
                run.end_reason="capture_retention_error";
            }
        }
    }
    return run;
}

void write_audio_format(const std::optional<audio::StreamFormat>& format) {
    if (!format) { std::cout << "null"; return; }
    std::cout << "{\"logical_rate\":" << format->logical_rate << ",\"hardware_rate\":" << format->hardware_rate
              << ",\"usable_passband_hz\":" << format->usable_passband_hz << ",\"workspace_bytes\":" << format->workspace_bytes
              << ",\"hardware_channels\":" << format->hardware_channels << ",\"selected_capture_channel\":";
    optional_json(format->selected_capture_channel);
    std::cout << '}';
}

int finish(Probe& probe, const Run& run, Clock::time_point start, std::clock_t cpu_start) {
    const auto& o = probe.options;
    const auto& p = o.profile;
    const auto& c = o.channel;
    const auto& cr = probe.channel.report();
    const auto extra_source_tail=(probe.matrix_channel?probe.matrix_channel->tail_samples():0)+
        (probe.causal_ofdm_loss?2*CausalOfdmBandStop::group_delay:0)+
        (probe.fm_radio_link?probe.fm_radio_link->tail_samples():0);
    const auto extra_propagation_tail=static_cast<std::uint64_t>(std::ceil(
        extra_source_tail/(1.+cr.sample_clock_error_ppm*1e-6)));
    const auto transport_finished=Clock::now();
    probe.record_memory("transport_stopped");
    const bool physical = run.end_reason == "physical_completion" && !probe.bootstrap_pending();
    const auto finish_started = Clock::now();
    probe.receiver_work_started=finish_started;
    probe.receiver.finish();
    const auto receiver_finished=Clock::now();
    const auto end_reason=run.replay_pacing && run.end_reason=="capture_eof" && probe.receiver_stop.stop_requested()
        ? std::string_view("wall_limit") : std::string_view(run.end_reason);
    probe.decoder.finish(physical);
    probe.record_memory("after_decoder_finish");
    probe.receiver_wall += elapsed(finish_started);
    probe.receiver_work_started.reset();
    const auto progress = probe.progress();
    const auto d = probe.decoder.snapshot();
    const auto result = probe.decoder.result();
    const auto exact = probe.exact();
    const bool gap_applied=!probe.tx_gap||probe.tx_gap->fully_applied();
    const bool success = physical && d.complete && exact && gap_applied && (!o.encryption || d.authenticated);
    const bool bootstrap_success=o.bootstrap_only && run.end_reason=="bootstrap_verified" &&
        probe.bootstrap_passed() && !probe.digital.nonfinite && !probe.captured.nonfinite;
    std::string status(end_reason);
    if(!gap_applied)status="tx_gap_not_observed";
    else if (success) status = "complete";
    else if(run.end_reason=="bootstrap_verified" && !bootstrap_success)status="bootstrap_invalid_samples";
    else if (physical) status = d.complete && !exact ? "payload_mismatch" : "decode_failed";
    else if (end_reason == "simulated_channel_eof")
        status = progress.acquired ? "physical_end_missing" : "no_acquisition";
    else if (end_reason == "capture_eof")
        status = progress.acquired ? "capture_eof_before_physical_completion" : "no_acquisition";
    const double wall = elapsed(start);
    const double cpu = static_cast<double>(std::clock() - cpu_start) / CLOCKS_PER_SEC;
    const double sampled = static_cast<double>(probe.samples) / p.sample_rate;
    const auto bulk = estimate_transmission(p, o.encryption, large_estimate_bytes);
    std::cout << std::setprecision(16) << std::boolalpha
        << "{\"schema\":\"fast_channel_probe.v1\",\"status\":" << json_string(status)
        << ",\"end_reason\":" << json_string(end_reason) << ",\"live\":" << o.live
        << ",\"input_mode\":" << json_string(o.live ? "physical_live_audio" :
            (o.replay_capture.empty() ? "simulated_channel" : "retained_capture_replay"))
        << ",\"model_channel_effects_applied\":" << o.replay_capture.empty()
        << ",\"receiver_backend\":" << json_string(probe.receiver.backend_name())
        << ",\"encrypted\":" << o.encryption << ",\"authenticated\":" << d.authenticated
        << ",\"complete\":" << d.complete << ",\"physical_complete\":" << progress.physical_complete
        << ",\"bootstrap_gate\":" << o.bootstrap_gate << ",\"bootstrap_only\":" << o.bootstrap_only
        << ",\"bootstrap_checked\":" << probe.bootstrap_checked
        << ",\"bootstrap_validated\":" << probe.bootstrap_validated
        << ",\"bootstrap_nonfinite_llrs\":" << probe.bootstrap_nonfinite_llrs
        << ",\"bootstrap_input_limit_samples\":" << probe.bootstrap_limit_samples
        << ",\"exact_bytes\":" << exact << ",\"source_bytes\":" << probe.source.size()
        << ",\"received_bytes\":" << (result ? result->size() : 0)
        << ",\"source_hash\":" << json_string(digest(probe.source))
        << ",\"received_hash\":" << json_string(result ? digest(result->bytes()) : "")
        << ",\"encoded_source_bytes\":" << probe.encoded_bytes << ",\"encoded_source_hash\":" << json_string(probe.encoded_hash)
        << ",\"source_encoding\":" << json_string(o.text_specified ? "xz-text" : "xz-attachment")
        << ",\"seed\":" << cr.seed
        << ",\"source_samples\":" << cr.source_samples << ",\"output_samples\":" << cr.output_samples
        << ",\"quiet_start_sample\":";
    if(o.replay_capture.empty())optional_json(cr.quiet_start_sample);else std::cout << "null";
    if(const auto& gap=probe.tx_gap) {
        const auto adds_noise=gap->noise_rms>0.;
        std::cout << ",\"tx_gap\":{\"effect\":" << json_string(adds_noise?"additive_white_pcm":"mute")
            << ",\"first_source_sample\":" << gap->first << ",\"requested_samples\":" << gap->end-gap->first
            << ",\"affected_samples\":" << gap->affected << ",\"muted_samples\":" << (adds_noise?0:gap->affected)
            << ",\"fully_applied\":" << gap->fully_applied();
        if(adds_noise) {
            std::cout << ",\"requested_noise_rms\":" << gap->noise_rms << ",\"observed_noise_rms\":";
            optional_json(gap->affected?std::optional{std::sqrt(gap->noise_energy/gap->affected)}:std::nullopt);
        }
        std::cout << '}';
    }
    std::cout << ",\"physical_completion_input_tick\":";
    const auto completion_tick=probe.completion_tick();
    optional_json(completion_tick);
    const auto elapsed_from_model_output=[&](std::optional<std::uint64_t> start_tick) -> std::optional<double> {
        // Only offline simulation delivers PCM on the modeled output clock.
        if(o.live||!o.replay_capture.empty()||!completion_tick||!start_tick||*completion_tick<*start_tick)
            return {};
        return static_cast<double>(*completion_tick-*start_tick)/p.sample_rate;
    };
    std::cout << ",\"observed_quiet_after_tail_seconds\":";
    optional_json(elapsed_from_model_output(cr.quiet_start_sample));
    auto modeled_data_tail=o.replay_capture.empty()?cr.data_end_sample:std::nullopt;
    // Source-side fixture tails are added before clock conversion.
    // The earliest physical-completion guard continues to use the first path.
    if(modeled_data_tail) {
        *modeled_data_tail+=extra_propagation_tail;
        if(*modeled_data_tail>cr.output_samples)modeled_data_tail.reset();
    }
    std::cout << ",\"modeled_data_tail_end_sample\":";
    optional_json(modeled_data_tail);
    std::cout << ",\"observed_seconds_after_modeled_data_tail\":";
    optional_json(elapsed_from_model_output(modeled_data_tail));
    std::cout << ",\"offline_prefix_comparison\":[";
    for(std::size_t i=0;i<probe.prefix_compared;++i) {
        if(i)std::cout << ',';
        const auto& interval=probe.compared_prefix[i];
        std::cout << "{\"ordinal\":" << i << ",\"hard_sign_errors\":" << interval.hard_sign_errors
                  << ",\"neutral\":" << interval.neutral << ",\"nonfinite\":" << interval.nonfinite
                  << ",\"evm\":";
        if(std::isfinite(interval.evm))std::cout << interval.evm;
        else std::cout << "null";
        std::cout << '}';
    }
    std::cout << ']';
    std::cout << ",\"sampled_seconds\":" << sampled << ",\"wall_seconds\":" << wall
        << ",\"process_cpu_seconds\":" << cpu << ",\"receiver_wall_seconds\":" << probe.receiver_wall
        << ",\"maximum_receiver_push_wall_seconds\":" << probe.max_push_wall
        << ",\"modeled_realtime_backlog_seconds\":";
    if(run.replay_pacing)std::cout << "null";
    else std::cout << probe.modeled_backlog_seconds;
    std::cout << ",\"receiver_realtime_ratio\":" << (sampled ? probe.receiver_wall / sampled : 0)
        << ",\"source_goodput_bps\":" << (success && sampled ? 8 * probe.source.size() / sampled : 0)
        << ",\"fixture_estimated_airtime_seconds\":" << probe.estimate.seconds
        << ",\"bulk_estimated_encoded_bytes\":" << large_estimate_bytes
        << ",\"bulk_estimated_encoded_bps\":" << bulk.source_bps
        << ",\"acquired\":" << progress.acquired << ",\"acquired_by_sample\":";
    optional_json(probe.acquired_samples);
    std::cout << ",\"receiver_acquired_clock_error_ppm\":";
    optional_json(progress.acquired?std::optional{progress.clock_error_ppm}:std::nullopt);
    std::cout << ",\"receiver_acquired_carrier_error_hz\":";
    optional_json(progress.acquired?std::optional{progress.carrier_error_hz}:std::nullopt);
    std::cout << ",\"intervals\":" << d.intervals << ",\"verified_bytes\":" << d.verified_bytes
        << ",\"failed_cycles\":" << d.failed_cycles << ",\"repaired_burst_cycles\":" << d.repaired_burst_cycles
        << ",\"ldpc_frames\":" << d.ldpc_frames
        << ",\"ldpc_failed_frames\":" << d.ldpc_failed_frames << ",\"ldpc_iterations\":" << d.ldpc_iterations
        << ",\"dsp_workspace_bytes\":" << (probe.channel.workspace_bytes() + probe.tx.workspace_bytes() +
            probe.receiver.workspace_bytes()+(probe.ofdm_carrier_loss?probe.ofdm_carrier_loss->workspace_bytes():0)+
            (probe.causal_ofdm_loss?probe.causal_ofdm_loss->workspace_bytes():0)+
            (probe.fm_radio_link?probe.fm_radio_link->workspace_bytes():0))
        << ",\"probe_pcm_workspace_bytes\":" << (run.fifo_bytes + block_samples*sizeof(float) +
            (run.retained_capture?run.retained_capture->workspace_bytes:0))
        << ",\"decoder_memory_quota_bytes\":" << decoder_quota << ",\"peak_decoder_spool_bytes\":" << probe.peak_spool_bytes
        << ",\"maximum_capture_backlog_samples\":" << run.maximum_backlog_samples
        << ",\"capture_fifo_capacity_samples\":" << run.fifo_capacity_samples
        << ",\"capture_pending_samples_at_stop\":" << run.capture_pending_at_stop
        << ",\"digital_statistics_scope\":\"channel_output_before_live_tx_gain\""
        << ",\"requested_playback_peak_before_clamp\":";
    if (o.live) std::cout << probe.digital.peak * o.tx_gain;
    else std::cout << "null";
    std::cout << ",\"digital_peak\":" << probe.digital.peak << ",\"digital_rms\":" << probe.digital.rms()
        << ",\"digital_clipped_samples\":" << probe.digital.clipped
        << ",\"digital_nonfinite_samples\":" << probe.digital.nonfinite;
    if(o.ssb_filter&&probe.ssb_receive_filter) {
        const auto& config=*o.ssb_filter;
        const auto& filter=*probe.ssb_receive_filter;
        const auto band=expected_snr_reference_band(Channel::ssb);
        std::cout << ",\"ssb_receive_filter\":{\"kind\":" << json_string(config.name)
            << ",\"placement\":\"after_propagation_and_noise\""
            << ",\"highpass_hz\":" << config.highpass_hz << ",\"lowpass_hz\":" << config.lowpass_hz
            << ",\"notch_center_hz\":" << (config.notch_db>0.?ProbeAudioFilter::notch_hz:0.)
            << ",\"notch_depth_db\":" << config.notch_db
            << ",\"reference_band_noise_gain_db\":" << 10.*std::log10(filter.average_power_response(band.lower_hz,band.upper_hz))
            << ",\"gain_at_300_hz_db\":" << 10.*std::log10(filter.power_response(300.))
            << ",\"gain_at_1500_hz_db\":" << 10.*std::log10(filter.power_response(1500.))
            << ",\"gain_at_2700_hz_db\":" << 10.*std::log10(filter.power_response(2700.)) << '}';
    }
    if(o.fm_link&&probe.fm_radio_link) {
        const auto& config=*o.fm_link;
        const auto& link=*probe.fm_radio_link;
        std::cout << ",\"fm_radio_link\":{\"route\":" << json_string(config.repeater?"repeater":"direct")
            << ",\"rf_hops\":" << (config.repeater?2:1) << ",\"if_pole_hz\":" << FmRfHop::if_pole_hz
            << ",\"if_noise_equivalent_bandwidth_hz\":" << link.noise_equivalent_bandwidth_hz()
            << ",\"rf_cn_db\":";
        optional_json(config.rf_cn_db);
        std::cout << ",\"reflected_path_db\":";
        optional_json(c.delay_ms>0.?std::optional{config.echo_db}:std::nullopt);
        std::cout << ",\"spread_delay_ms\":" << c.delay_ms*c.margin
            << ",\"diffuse_doppler_width_hz\":" << c.doppler_hz*c.margin
            << ",\"audio_noise_snr_override_db\":";
        optional_json(o.fm_af_snr_db);
        std::cout << ",\"deviation_hz\":" << config.deviation_hz
            << ",\"rf_offset_hz\":" << config.rf_offset_hz
            << ",\"receive_audio_highpass_hz\":250,\"receive_audio_lowpass_hz\":3200"
            << ",\"repeater_audio_highpass_hz\":" << (config.repeater?300:0)
            << ",\"repeater_audio_lowpass_hz\":" << (config.repeater?2700:0)
            << ",\"opening_mute_ms\":" << config.keyup_ms
            << ",\"muted_samples\":" << link.muted_samples()
            << ",\"emitted_audio_rms\":" << link.emitted_rms()
            << ",\"demodulated_audio_rms_before_added_audio_noise\":" << link.recovered_rms()
            << ",\"transmit_limited_samples\":" << link.transmit_clipped()
            << ",\"repeater_limited_samples\":" << link.repeater_clipped() << '}';
    }
    std::cout << ",\"capture_statistics_scope\":\"receiver_input\""
        << ",\"capture_statistics_samples\":" << probe.captured.count
        << ",\"capture_peak\":" << probe.captured.peak << ",\"capture_rms\":" << probe.captured.rms()
        << ",\"capture_clipped_samples\":" << probe.captured.clipped
        << ",\"capture_nonfinite_samples\":" << probe.captured.nonfinite
        << ",\"audio_error\":" << json_string(run.audio_error)
        << ",\"retained_capture\":";
    if(const auto& capture=run.retained_capture) {
        std::cout << "{\"path\":" << json_string(o.retain_capture.string()) << ",\"format\":\"mono-f32le\""
            << ",\"sample_rate\":" << p.sample_rate << ",\"first_input_sample\":0"
            << ",\"observed_samples\":" << capture->observed_samples
            << ",\"recorded_samples\":" << capture->recorded_samples
            << ",\"saved_bytes\":" << (capture->sha256.empty()?0:capture->recorded_samples*sizeof(float))
            << ",\"workspace_bytes\":" << capture->workspace_bytes
            << ",\"discontinuity_reported\":" << capture->discontinuity_reported
            << ",\"cap_truncated\":" << (capture->recorded_samples<capture->observed_samples)
            << ",\"peak\":" << capture->levels.peak << ",\"nonfinite_samples\":" << capture->levels.nonfinite
            << ",\"clipped_samples\":" << capture->levels.clipped
            << ",\"sha256\":" << json_string(capture->sha256)
            << ",\"error\":" << json_string(capture->error) << '}';
    } else std::cout << "null";
    std::cout << ",\"replay_capture\":";
    if(!run.replay_capture_path.empty()) {
        std::cout << "{\"path\":" << json_string(run.replay_capture_path.string())
                  << ",\"format\":\"mono-f32le\",\"sample_rate\":" << p.sample_rate
                  << ",\"declared_samples\":" << run.replay_capture_samples
                  << ",\"processed_samples\":" << probe.samples
                  << ",\"paced\":" << run.replay_pacing.has_value();
        if(const auto& pacing=run.replay_pacing) {
            const auto transport=std::chrono::duration<double>(transport_finished-pacing->origin).count();
            const auto finished=std::chrono::duration<double>(receiver_finished-pacing->origin).count();
            const auto live_capacity=datapump::fast::detail::receive_pcm_capacity(p);
            std::cout << ",\"paced_metrics\":{\"block_samples\":" << block_samples
                      << ",\"transport_wall_seconds\":" << transport
                      << ",\"receiver_end_to_end_wall_seconds\":" << finished
                      << ",\"transport_lag_seconds\":" << std::max(0.,transport-sampled)
                      << ",\"receiver_end_to_end_lag_seconds\":" << std::max(0.,finished-sampled)
                      << ",\"receiver_finish_wall_seconds\":" <<
                            std::chrono::duration<double>(receiver_finished-finish_started).count()
                      << ",\"maximum_block_completion_lag_seconds\":" << pacing->maximum_block_lag_seconds
                      << ",\"maximum_arrival_queue_equivalent_samples\":" << pacing->maximum_waiting_samples
                      << ",\"comparison_live_fifo_capacity_samples\":" << live_capacity
                      << ",\"arrival_queue_exceeds_comparison_capacity\":" <<
                            (pacing->maximum_waiting_samples>live_capacity)
                      << '}';
        }
        std::cout << '}';
    } else std::cout << "null";
    std::cout << ",\"receiver_failure_first_sample\":";
    optional_json(run.failed_input_first_sample);
    std::cout << ",\"receiver_failure_input_samples\":" << run.failed_input_samples
              << ",\"receiver_failure_stage\":";
    if(run.failed_receiver_stage.empty())std::cout << "null";
    else std::cout << json_string(run.failed_receiver_stage);
    std::cout << ",\"last_requested_feedback_wire_ordinal\":";
    optional_json(probe.last_requested_feedback);
    std::cout << ",\"last_validated_feedback_wire_ordinal\":";
    optional_json(probe.last_validated_feedback);
    std::cout << ",\"process_memory\":{\"baseline\":";
    memory_json(probe.baseline_memory);
    std::cout << ",\"audio_ready\":";
    memory_json(run.audio_ready_memory);
    std::cout << ",\"recent_observations\":[";
    const auto retained=std::min(probe.memory_observations,probe.memory_trace.size());
    const auto first=probe.memory_observations-retained;
    for(std::size_t i=0;i<retained;++i) {
        if(i)std::cout << ',';
        const auto& reading=probe.memory_trace[(first+i)%probe.memory_trace.size()];
        std::cout << "{\"stage\":" << json_string(reading.stage) << ",\"wire_cycle\":";
        optional_json(reading.wire_cycle);
        std::cout << ",\"receiver_wall_seconds\":" << reading.receiver_wall_seconds << ",\"memory\":";
        memory_json(reading.memory);
        std::cout << '}';
    }
    std::cout << "]}";
    write_fsk_acquisition_json(probe.receiver);
    std::cout << ",\"waveform_epoch\":" << probe.tx.waveform_epoch() << ",\"marked_tape_epoch\":";
    optional_json(probe.progress().marked_tape_epoch);
    std::cout << ",\"profile\":{\"channel\":" << json_string(channel_name(p.channel));
    if(waveform_channel(p)!=p.channel)
        std::cout << ",\"waveform_channel\":" << json_string(channel_name(waveform_channel(p)));
    std::cout << ",\"identity_sha256\":" << json_string(digest(profile_id(p)))
        << ",\"overridden\":" << o.profile_override << ",\"capacity_mode\":" << p.capacity_mode
        << ",\"ofdm\":" << p.acoustic_ofdm << ",\"ofdm_fft_size\":" << p.ofdm_fft_size
        << ",\"ofdm_receiver_memory_samples\":" << p.ofdm_receiver_memory_samples
        << ",\"ofdm_interleaved\":" << p.ofdm_interleaved
        << ",\"ofdm_long_delay\":" << p.ofdm_long_delay
        << ",\"ofdm_pilot_stride\":" << p.ofdm_pilot_stride
        << ",\"ofdm_training_blocks\":" << p.ofdm_training_blocks << ",\"ldpc_frame_bits\":" << p.ldpc_frame_bits
        << ",\"compact_convolutional\":" << p.compact_convolutional << ",\"amplitude\":" << p.amplitude
        << ",\"sample_rate\":" << p.sample_rate << ",\"symbol_rate\":"
        << (p.acoustic_ofdm?double(p.sample_rate)/p.ofdm_fft_size:p.symbol_rate)
        << ",\"carrier_hz\":" << p.carrier_hz << ",\"occupied_lower_hz\":" << occupied_lower_hz(p)
        << ",\"occupied_upper_hz\":" << occupied_upper_hz(p) << ",\"rolloff\":" << p.rolloff
        << ",\"gross_bitrate\":" << gross_bitrate(p) << ",\"constellation\":" << p.constellation
        << ",\"modulation\":" << json_string(p.modulation==ModulationFamily::fsk?"fsk":uses_cable_apsk(p)?"apsk":"qam")
        << ",\"fsk_tones\":" << p.fsk_tones << ",\"fsk_groups\":" << p.fsk_groups
        << ",\"fsk_spacing_hz\":" << p.fsk_spacing_hz
        << ",\"fsk_observations\":" << p.fsk_observations
        << ",\"code_rate\":" << json_string(code_rate_name(p.code_rate)) << ",\"interleave_depth\":" << p.interleave_depth
        << ",\"burst_data_cycles\":" << p.burst_data_cycles << ",\"burst_parity_cycles\":" << p.burst_parity_cycles
        << ",\"marker_spacing_intervals\":" << p.marker_spacing_intervals << ",\"pilot_spacing_symbols\":" << p.pilot_spacing_symbols << '}'
        << ",\"channel\":{\"transmit_watts\":" << c.transmit_watts << ",\"path_loss_db\":" << c.path_loss_db
        << ",\"noise_dbm_hz\":";
    optional_json(probe.matrix_channel?probe.matrix_channel->settings().noise_dbm_hz:c.noise_dbm_hz);
    std::cout << ",\"base_oscillator\":" << json_string(o.base_oscillator) << ",\"shift_oscillator\":" << json_string(o.shift_oscillator)
        << ",\"baseband_ppm\":" << c.baseband_ppm << ",\"shift_ppm\":" << c.shift_ppm
        << ",\"baseband_phase_rad_sqrt_s\":" << c.baseband_phase_rad_sqrt_s
        << ",\"shift_phase_rad_sqrt_s\":" << c.shift_phase_rad_sqrt_s
        << ",\"shared_reference\":" << c.shared_reference << ",\"shift_hz\":" << c.shift_hz
        << ",\"ssb_capture_offset_hz\":" << c.ssb_capture_offset_hz
        << ",\"spread\":" << json_string(o.spread) << ",\"delay_ms\":" << c.delay_ms << ",\"doppler_hz\":" << c.doppler_hz
        << ",\"margin\":" << c.margin << ",\"selective_slow_depth\":" << c.selective_slow_depth
        << ",\"selective_fast_depth\":" << c.selective_fast_depth
        << ",\"link_budget_applied\":" << cr.link_budget_applied << ",\"received_power_dbm\":";
    if(cr.link_budget_applied)std::cout << cr.received_power_dbm;else std::cout << "null";
    std::cout << ",\"cn0_db_hz\":";
    optional_json(cr.cn0_db_hz);
    if(cr.expected_noise_snr_db)
        std::cout << ",\"expected_test_noise_snr_db\":" << *cr.expected_noise_snr_db
            << ",\"expected_test_noise_variance\":" << cr.expected_noise_variance;
    if(o.fm_af_snr_db)std::cout << ",\"fm_af_snr_override_db\":" << *o.fm_af_snr_db;
    const bool composed_paths=probe.matrix_channel&&probe.matrix_channel->path_count()>2;
    const auto modeled_paths=probe.matrix_channel?probe.matrix_channel->path_count():
        cr.spread_delay_ms>0.||cr.spread_doppler_hz>0.?2:1;
    std::cout << ",\"spread_delay_ms\":" << (composed_paths?c.delay_ms*c.margin:cr.spread_delay_ms)
        << ",\"spread_doppler_hz\":" << (composed_paths?c.doppler_hz*c.margin:cr.spread_doppler_hz)
        << ",\"path_count\":" << modeled_paths
        << ",\"spread_evolution\":" << json_string(composed_paths||cr.spread_evolution==SpreadEvolution::gaussian?"gaussian":"fixed")
        << ",\"gaussian_doppler_width_hz\":" << (composed_paths?c.doppler_hz*c.margin:cr.gaussian_doppler_width_hz)
        << ",\"propagation_frequency_allowance_hz\":"
        << (composed_paths?3.*c.doppler_hz*c.margin:cr.propagation_frequency_allowance_hz)
        << ",\"selective_spacing_hz\":" << cr.selective_spacing_hz << ",\"noise_variance\":" << cr.noise_variance
        << ",\"nominal_signal_power\":" << cr.nominal_signal_power << ",\"sample_clock_error_ppm\":" << cr.sample_clock_error_ppm
        << ",\"shift_error_hz\":" << cr.shift_error_hz << ",\"clock_bound_ppm\":" << cr.clock_bound_ppm
        << ",\"frequency_bound_hz\":" << cr.frequency_bound_hz << ",\"propagation_tail_samples\":"
        << cr.propagation_tail_samples+extra_propagation_tail << '}'
        << ",\"receiver_assumptions\":";
    if(o.assumptions) {
        const auto bounds=receiver_assumption_bounds(p,*o.assumptions);
        const auto write_bounds=[](const ChannelBounds& b) {
            std::cout << "{\"clock_ppm\":" << b.clock_ppm << ",\"frequency_hz\":" << b.frequency_hz
                << ",\"delay_ms\":" << b.delay_ms << '}';
        };
        std::cout << "{\"requested\":";
        write_bounds(bounds.requested);
        std::cout << ",\"admitted\":";
        write_bounds(bounds.admitted);
        std::cout << '}';
    } else std::cout << "null";
    if(o.expected) {
        const auto& choice=*o.expected;
        std::cout << (choice.channel==Channel::wire?",\"wire_expectation\":{":
            choice.channel==Channel::ssb?",\"ssb_expectation\":{":
            choice.channel==Channel::fm?",\"fm_expectation\":{":
            choice.short_option?",\"short_expectation\":{":",\"acoustic_expectation\":{")
            << "\"id\":" << json_string(choice.id);
        if(!choice.short_option)
            std::cout << ",\"requested_channel\":" << json_string(channel_name(choice.channel));
        std::cout << ",\"declared_snr_db\":";
        optional_json(choice.id=="manual"?std::nullopt:std::optional{choice.declared_snr_db});
        std::cout << ",\"expected_snr_db\":";
        optional_json(choice.expected_snr_db);
        if(choice.budget)std::cout << ",\"design_snr_db\":" << choice.budget->design_snr_db
            << ",\"bandwidth_loss_percent\":" << choice.budget->bandwidth_loss_percent
            << ",\"lost_carriers\":" << choice.budget->lost_carriers
            << ",\"total_carriers\":" << choice.budget->total_carriers;
        const auto loss_model=probe.matrix_channel&&acoustic_expected_channel(choice.channel)?
            probe.matrix_channel->loss_model():
            probe.causal_ofdm_loss?"causal-ofdm-band-stop":
            probe.ofdm_carrier_loss?(o.ssb_frequency_loss_position==.5?"centered-ofdm-bin-erasure":"offset-ofdm-bin-erasure"):
            choice.uses_noise_equivalent_loss?"noise-equivalent-loss-budget":"none";
        if(probe.ofdm_carrier_loss||probe.causal_ofdm_loss)
            std::cout << ",\"first_erased_bin\":" << (probe.ofdm_carrier_loss?probe.ofdm_carrier_loss->first_bin():
                probe.causal_ofdm_loss->first_bin())
                << ",\"frequency_loss_position\":" << o.ssb_frequency_loss_position;
        if(probe.causal_ofdm_loss)
            std::cout << ",\"causal_loss_cutoff_low_hz\":" << probe.causal_ofdm_loss->cutoff_low()
                << ",\"causal_loss_cutoff_high_hz\":" << probe.causal_ofdm_loss->cutoff_high()
                << ",\"causal_loss_attenuation_db\":" << CausalOfdmBandStop::loss_db
                << ",\"causal_loss_group_delay_samples\":" << CausalOfdmBandStop::group_delay;
        std::cout << ",\"path_count\":" << modeled_paths
            << ",\"loss_model\":" << json_string(loss_model)
            << ",\"reserved_quiet_seconds\":" <<
                double(detail::cable_completion_grace_samples(p))/p.sample_rate
            << ",\"preloss_reference_snr_db\":";
        const auto reference=expected_snr_reference_band(p.channel).bandwidth_hz();
        optional_json(cr.cn0_db_hz?std::optional{*cr.cn0_db_hz-10.*std::log10(reference)}:std::nullopt);
        std::cout << '}';
    }
    std::cout << ",\"max_audio_seconds\":" << o.max_audio_seconds << ",\"max_wall_seconds\":" << o.max_wall_seconds
        << ",\"ofdm_policy\":" << json_string(o.ofdm_policy==OfdmPolicy::disabled?"disabled":"auto")
        << ",\"capture_device\":" << json_string(o.capture_device) << ",\"playback_device\":" << json_string(o.playback_device)
        << ",\"exclusive\":" << o.exclusive << ",\"tx_gain\":" << o.tx_gain << ",\"capture_format\":";
    write_audio_format(run.capture_format);
    std::cout << ",\"playback_format\":";
    write_audio_format(run.playback_format);
    std::cout << ",\"status_text\":" << json_string(d.status) << ",\"error\":" << json_string(run.error) << "}\n";
    return success || bootstrap_success ? 0 : 2;
}
} // namespace

int main(int argc, char** argv) try {
    const auto options = parse(argc, argv);
    const auto start = Clock::now();
    const auto cpu_start = std::clock();
    const auto source = options.text_specified ? Bytes(options.text.begin(),options.text.end()) :
        payload(options.source_bytes, options.seed);
    const auto key = test_key(options);
    const auto deadline = start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(options.max_wall_seconds));
    std::stop_source receiver_stop;
    auto prepared=options.text_specified ? prepare_xz_source(byte_source(source),source_quota) :
        prepare_xz_attachment(byte_source(source),filename,options.fixture_bytes(options.profile.channel));
    Probe probe(options, source, key, std::move(prepared),
                receiver_stop);
    std::jthread watchdog;
    if (!options.live && (options.profile.modulation==ModulationFamily::fsk ||
                         options.replay_paced)) watchdog=std::jthread([&](std::stop_token stop) {
        std::mutex mutex;
        std::condition_variable_any condition;
        std::unique_lock lock(mutex);
        condition.wait_until(lock,stop,deadline,[] { return false; });
        if (!stop.stop_requested()) receiver_stop.request_stop();
    });
    const auto limit = static_cast<std::uint64_t>(options.max_audio_seconds * options.profile.sample_rate);
    const auto run = options.live ? live(probe, deadline, limit) :
        (!options.replay_capture.empty() ? replay_capture(probe, deadline, limit) : offline(probe, deadline, limit));
    return finish(probe, run, start, cpu_start);
} catch (const std::exception& error) {
    std::cout << "{\"schema\":\"fast_channel_probe.v1\",\"status\":\"error\",\"reason\":" << json_string(error.what())
              << ",\"process_memory_after_error\":";
    memory_json(process_memory());
    std::cout << "}\n";
    return 2;
}
