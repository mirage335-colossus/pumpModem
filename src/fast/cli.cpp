#include "datapump/fast/cli.hpp"
#include "datapump/fast/file_transfer.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/ldpc.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/signing_keyfile.hpp"
#include "datapump/audio_entropy.hpp"
#include "datapump/runtime.hpp"
#include "datapump/received_text.hpp"
#include "fsk_parallel.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <csignal>
#include <iostream>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <thread>
#include <utility>

namespace datapump::fast {
namespace {
volatile std::sig_atomic_t interrupted=0;
void on_interrupt(int){interrupted=1;}
const char* help=R"(Fast Modem text and file transfer (separate from regular mode)
  pump fast-keygen --output KEY [--device DEVICE] [--pad PATH]
  pump fast-keygen --output KEY --amateur-authentication
  pump fast-info [profile options]
  pump fast-tx (--text TEXT | --input FILE) (--output WAV | --device DEVICE)
  pump fast-rx --input WAV [--epoch N] [--save FILE]
  pump fast-listen [--device DEVICE] [--seconds N] [--save FILE]

Matching local settings (no negotiation or received lengths):
  --profile wire|ssb|fm|acoustic|acoustic-short   Default wire
  --expected-snr DB                  Select modeled defaults over the ORIGINAL channel bandwidth
                                    Cable 70..25 dB / 17.45 kHz; acoustic 30..-27 dB / 17.5 kHz
                                    SSB 40..-20 and FM 20..-20 dB / 2.4 kHz
                                    Cable at 70 dB uses 24-bit APSK with LDPC 6/7.
                                    Explicit waveform overrides at cable 70 dB start from 22-bit QAM.
                                    Weak presets narrow the occupied bandwidth.
                                    Assumed, not measured or negotiated. Explicit waveform and coding overrides are checked against this assumption.
  --delay-ms MS --doppler-hz HZ     Declare maximum differential delay and diffuse Doppler width (2 RMS)
  --spread-margin N                 Multiply the declared spread bounds by 1..3 (default 1)
                                    With nonzero spread, Auto uses the profile's default Expected SNR when omitted.
  --qam 4|16|64|256|1024|4096|16384|65536|262144|1048576|4194304
                                    Select square QAM. At 70 dB, 4194304 selects the 22-bit cable waveform.
  --cable-apsk                      Fixed single-carrier 24-bit APSK, LDPC 5/6
                                    Audio cable only, at least 70 dB over 17.45 kHz
                                    Defaults to a 70 dB declaration. Match this option at both ends.
  --fsk-mode ID                     Select a fixed FSK waveform:
                                    4-31.25spacing_31.25rate-FSK
                                    2-62.5spacing_31.25rate-FSK
                                    2-125spacing_15.625rate-FSK (acoustic profiles, 48 kHz)
                                    2-125spacing_15.625rate-32bank-FSK (acoustic profiles, 48 kHz)
                                    Single-group acoustic FSK uses a 4000 Hz nominal carrier
                                    Parallel mode uses 7250 Hz. The default reference for either 125 Hz mode is 22 dB in 17.5 kHz
                                    Conflicts with --qam; Expected SNR, if supplied, must support it
  --code-rate 1/2|2/3|3/4|7/9|5/6|6/7|8/9|9/10
                                    5/6 and punctured 6/7 are cable-only LDPC rates
  --interleave 1..16                 Defaults: cable/radio 4, acoustic 8, acoustic-short 1
  --sample-rate 44100..192000        Default 48000 Hz
  --symbol-rate HZ --carrier HZ --rolloff N --amplitude N
  --marker-spacing 1..16|64         64 intervals is for dense single-carrier Audio cable
  --pilot-spacing 16..1024           Single-carrier capacity data symbols per pilot group (256)
  --ofdm-fft 768 or 2048..32768 --ofdm-pilots 2..32
  --ofdm-equalizer-memory SAMPLES   OFDM receiver-only delay support
  --ofdm-low HZ --ofdm-high HZ      Acoustic OFDM defaults: FFT 32768, equalizer memory 4096, pilots 16
                                    Band 500..18000 Hz; 48000 Hz audio required
  --estimate-bytes N                fast-info: estimate airtime for N encoded source bytes
  --estimate-original-bytes N       Original payload size for the signing policy, default N encoded bytes
  --estimate-attachment             Estimate signing for an attachment, even below 129 original bytes
  --keyfile KEY                     Enable encryption using this keyfile
  --amateur-zeros                  Use the public zero encryption key
  --amateur-keyfile KEY             Sign with a private bundle or verify asymmetric signatures with its .pub file
  --encrypt                        Require encryption and --keyfile
  --no-encryption                  Alias for --amateur-zeros
  --key-name NAME                    Select a named encryption key
  --pad PATH                         External pad for a private keyring
  --quota-mb N                      Local storage quota, default 256 MiB
  --stereo                          Same waveform on both outputs
  --mono                            Left output only (default for every profile)
  --right-mono                      Right output only; left silent
  --json                            Machine-readable result

Fast key generation writes the private keyfile and its matching .pub verification file.

Every physical interval has 2048 inner-coded bits plus fixed sync/pilots.
Public zero-key operation is the default. Files require encryption or a signing key.
Text is at most 32768 UTF-8 bytes and uses the same wire format as file bytes.
WAV output includes the profile's terminal waveform and trailing silence.
The receiver accepts a verified terminal as soon as it is observed.
Live fast-tx reports its transmission epoch as exact UTC Unix seconds. Save
that value with a radio or tape recording, then pass it to fast-rx --epoch.
Fast WAV exports carry a separate random waveform identifier in dpfe metadata,
which fast-rx reads automatically. JSON reports waveform_epoch as a decimal string.
EOF/cancellation is not physical end.
SNR simulation is available only in the fast_regression test executable.
Output routing is local; peers need not use the same --mono/--right-mono/--stereo setting.
)";
struct Args {
    std::map<std::string,std::string> values;
    Args(int argc,char** argv) {
        const std::set<std::string> flags{"help","json","stereo","mono","right-mono","encrypt","no-encryption","amateur-zeros","amateur-authentication","estimate-attachment","cable-apsk"};
        const std::set<std::string> options{"input","text","output","save","epoch","keyfile","amateur-keyfile","key-name","pad","profile","qam","fsk-mode","code-rate","interleave","sample-rate","device","quota-mb","seconds","symbol-rate","carrier","rolloff","amplitude","marker-spacing","pilot-spacing","estimate-bytes","estimate-original-bytes","ofdm-fft","ofdm-equalizer-memory","ofdm-low","ofdm-high","ofdm-pilots","expected-snr","delay-ms","doppler-hz","spread-margin"};
        for(int i=2;i<argc;++i) {
            std::string name=argv[i];if(!name.starts_with("--"))throw Error("Expected a fast --option");name.erase(0,2);
            if(values.contains(name))throw Error("Duplicate fast option: "+name);
            if(flags.contains(name))values.emplace(name,"1");
            else {
                if(!options.contains(name))throw Error("Unknown fast option: "+name);
                if(++i>=argc)throw Error("Missing fast option value: "+name);
                if(name=="text" && std::string_view(argv[i]).size()>text_byte_limit)
                    throw Error("Fast text exceeds the 32768-byte local limit");
                values.emplace(name,argv[i]);
            }
        }
    }
    bool has(const std::string& k)const{return values.contains(k);}
    std::string get(const std::string& k,std::string fallback={})const {auto it=values.find(k);return it==values.end()?fallback:it->second;}
    std::uint64_t integer(const std::string& k,std::uint64_t fallback)const {
        if(!has(k))return fallback;
        const auto text=get(k);std::uint64_t n=0;
        const auto parsed=std::from_chars(text.data(),text.data()+text.size(),n);
        if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size())throw Error("Invalid fast integer: "+k);
        return n;
    }
    double real(const std::string& k,double fallback)const {
        if(!has(k))return fallback;
        const auto text=get(k);double n=0;
        const auto parsed=std::from_chars(text.data(),text.data()+text.size(),n);
        if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!std::isfinite(n))throw Error("Invalid fast number: "+k);
        return n;
    }
};
bool encryption_enabled(const Args& a) {
    if(a.has("encrypt")&&(a.has("no-encryption")||a.has("amateur-zeros")||a.has("amateur-keyfile")))throw Error("--encrypt conflicts with AMATEUR mode");
    if(a.has("no-encryption")&&a.has("amateur-keyfile"))throw Error("--no-encryption conflicts with --amateur-keyfile");
    if(a.has("amateur-zeros")&&a.has("amateur-keyfile"))throw Error("--amateur-zeros conflicts with --amateur-keyfile");
    if(a.has("keyfile")&&(a.has("amateur-zeros")||a.has("amateur-keyfile")||a.has("no-encryption")))throw Error("--keyfile conflicts with AMATEUR mode");
    if(a.has("encrypt")&&!a.has("keyfile"))throw Error("--encrypt requires --keyfile");
    if(!a.has("keyfile")&&a.has("key-name"))throw Error("--key-name requires --keyfile");
    if(!a.has("keyfile")&&!a.has("amateur-keyfile")&&a.has("pad"))
        throw Error("--pad requires a private keyring");
    return !a.has("no-encryption") && a.has("keyfile");
}
std::optional<std::filesystem::path> pad_path(const Args& a) {
    return a.has("pad")?std::optional<std::filesystem::path>(a.get("pad")):std::nullopt;
}
void generate_keyfiles(const Args& a) {
    for(const auto& [option,value]:a.values) {
        (void)value;
        if(option!="output"&&option!="amateur-authentication"&&option!="device"&&option!="pad")
            throw Error("--"+option+" is not valid for fast-keygen");
    }
    if(a.get("output").empty())throw Error("fast-keygen requires --output PATH");
    const std::filesystem::path path=a.get("output");
    if(a.has("amateur-authentication")) {
        if(a.has("pad")||a.has("device"))throw Error("--device and --pad are only for private encryption keyrings");
        AmateurKey::generate().save_pair(path);
    } else {
        KeyfileGenerationOptions generation;
        generation.audio=audio::keyfile_audio_source(a.get("device","default"));
        generation.allow_audio_fallback=true;
        generation.progress=[](std::string_view stage){std::cerr<<stage<<"...\n";};
        const auto result=create_signing_keyring(path,{"Fast"},pad_path(a),generation);
        if(!result.warning.empty())std::cerr<<"WARNING: "<<result.warning<<'\n';
    }
    std::cout<<"Created Fast keyfile "<<a.get("output")<<" and verification file "<<a.get("output")<<".pub\n";
}
Settings settings(const Args& a,bool load_key,bool transmitting=false) {
    Settings s;const auto channel=parse_channel(a.get("profile","wire"));
    const bool cable_apsk=a.has("cable-apsk");
    constexpr std::array waveform_options{"qam","fsk-mode","code-rate","interleave","symbol-rate","carrier",
        "rolloff","marker-spacing","pilot-spacing","ofdm-fft","ofdm-equalizer-memory","ofdm-low","ofdm-high","ofdm-pilots"};
    if(cable_apsk) {
        if(channel!=Channel::wire)throw Error("--cable-apsk requires the Audio cable profile");
        for(const auto* option:waveform_options)
            if(a.has(option))throw Error(std::string("--cable-apsk fixes the waveform and conflicts with --")+option);
    }
    if(a.has("fsk-mode")&&a.has("qam"))throw Error("--fsk-mode conflicts with --qam");
    if(a.has("delay-ms")||a.has("doppler-hz")||a.has("spread-margin")) {
        auto& declared=s.receiver_assumptions.emplace();
        declared.delay_ms=a.real("delay-ms",0.);
        declared.doppler_hz=a.real("doppler-hz",0.);
        declared.margin=a.real("spread-margin",1.);
        validate(declared);
    }
    const auto declaration=s.receiver_assumptions.value_or(ChannelAssumptions{});
    const bool extended_training=requires_extended_training(declaration);
    if(cable_apsk||a.has("expected-snr")||(extended_training&&!a.has("fsk-mode")))
        s.expected_snr_db=a.real("expected-snr",cable_apsk?cable_apsk_minimum_snr_db:default_expected_snr(channel));
    s.profile=cable_apsk?cable_apsk_profile():capacity_profile(channel);
    if(a.has("fsk-mode")) {
        const auto mode=parse_fsk_mode(a.get("fsk-mode"));
        apply_fsk_mode(s.profile,mode.id);
        if(fsk::parallel::uses_bank(s.profile)&&!s.expected_snr_db)
            s.expected_snr_db=channel==Channel::acoustic_short?default_expected_snr(channel):
                fsk::parallel::bulk_minimum_snr_db;
    }
    else if(s.expected_snr_db&&!cable_apsk) {
        s.profile=resolve_snr_preset(channel,*s.expected_snr_db,declaration).profile;
        const bool manual_waveform=a.has("amplitude")||
            std::ranges::any_of(waveform_options,[&](const auto* option){return a.has(option);});
        if(uses_cable_apsk(s.profile)&&manual_waveform)
            s.profile=cable_tested_qam_profile();
    }
    if(a.has("ofdm-fft")&&!a.has("fsk-mode")&&s.expected_snr_db&&!s.profile.acoustic_ofdm) {
        if(const auto ofdm=spread_acoustic_ofdm_profile(channel,*s.expected_snr_db,declaration))s.profile=*ofdm;
    }
    if(a.has("qam")&&s.profile.modulation==ModulationFamily::fsk)
        throw Error("--qam conflicts with the FSK profile selected for declared spread");
    if(a.has("fsk-mode")&&((a.has("code-rate")&&a.get("code-rate")!="1/2")||
       (a.has("interleave")&&a.integer("interleave",1)!=1)))
        throw Error("Fast FSK requires its fixed 1/2 coding rate and interleave depth 1");
    const auto order=a.integer("qam",s.profile.constellation),depth=a.integer("interleave",s.profile.interleave_depth),rate=a.integer("sample-rate",48000);
    if((a.has("qam")&&order>4194304)||depth>16||rate>192000)throw Error("Fast profile value exceeds local bound");
    s.profile.constellation=static_cast<unsigned>(order);s.profile.interleave_depth=static_cast<unsigned>(depth);s.profile.sample_rate=static_cast<std::uint32_t>(rate);
    s.profile.code_rate=parse_code_rate(a.get("code-rate",std::string(code_rate_name(s.profile.code_rate))));
    s.profile.symbol_rate=a.real("symbol-rate",s.profile.symbol_rate);s.profile.carrier_hz=a.real("carrier",s.profile.carrier_hz);
    s.profile.rolloff=a.real("rolloff",s.profile.rolloff);s.profile.amplitude=a.real("amplitude",s.profile.amplitude);
    if(s.profile.channel==Channel::wire&&s.profile.constellation<4096&&
       s.profile.marker_spacing_intervals==dense_cable_marker_spacing)
        s.profile.marker_spacing_intervals=profile(channel).marker_spacing_intervals;
    const auto markers=a.integer("marker-spacing",s.profile.marker_spacing_intervals),pilots=a.integer("pilot-spacing",s.profile.pilot_spacing_symbols);
    if(markers>dense_cable_marker_spacing||pilots>1024)throw Error("Fast marker/pilot spacing exceeds local bound");
    s.profile.marker_spacing_intervals=static_cast<unsigned>(markers);s.profile.pilot_spacing_symbols=static_cast<unsigned>(pilots);
    if(s.profile.acoustic_ofdm) {
        for(const auto* option:{"symbol-rate","carrier","rolloff","marker-spacing","pilot-spacing"})
            if(a.has(option))throw Error(std::string("--")+option+" is only applicable to single-carrier waveforms");
        const auto fft=a.integer("ofdm-fft",s.profile.ofdm_fft_size);
        const auto memory=a.integer("ofdm-equalizer-memory",s.profile.ofdm_receiver_memory_samples);
        if(fft>32768||memory>32768)throw Error("OFDM geometry exceeds its local bound");
        s.profile.ofdm_fft_size=static_cast<unsigned>(fft);
        s.profile.ofdm_receiver_memory_samples=static_cast<unsigned>(memory);
        const auto pilot_stride=a.integer("ofdm-pilots",s.profile.ofdm_pilot_stride);
        if(pilot_stride>32)throw Error("OFDM pilot stride exceeds its local bound");
        s.profile.ofdm_pilot_stride=static_cast<unsigned>(pilot_stride);
        s.profile.ofdm_low_hz=a.real("ofdm-low",s.profile.ofdm_low_hz);s.profile.ofdm_high_hz=a.real("ofdm-high",s.profile.ofdm_high_hz);
    } else for(const auto* option:{"ofdm-fft","ofdm-equalizer-memory","ofdm-low","ofdm-high","ofdm-pilots"})
        if(a.has(option))throw Error("OFDM options require an acoustic capacity profile");
    if(unsigned(a.has("mono"))+unsigned(a.has("right-mono"))+unsigned(a.has("stereo"))>1)
        throw Error("--mono, --right-mono and --stereo conflict");
    s.device=a.get("device","default");
    s.mono=!a.has("stereo");
    s.channel_mode=a.has("right-mono")?audio::ChannelMode::right_mono:
        s.mono?audio::ChannelMode::left_mono:audio::ChannelMode::stereo;
    auto quota=a.integer("quota-mb",256);if(!quota||quota>256)throw Error("Fast quota must be 1..256 MiB");s.quota_bytes=quota*1024*1024;
    s.profile=normalize_ssb_frame_size(std::move(s.profile));
    if(a.has("qam"))s.profile=normalize_dense_cable_burst(std::move(s.profile));
    s.profile.ofdm_interleaved=s.profile.ofdm_interleaved&&supports_ofdm_interleaving(s.profile);
    s.profile.ofdm_long_delay=s.profile.ofdm_long_delay&&supports_ofdm_long_delay(s.profile);
    s.profile.extended_training|=extended_training;
    if(s.receiver_assumptions)validate_receiver_assumptions(s.profile,declaration);
    else validate(s.profile);
    if(s.expected_snr_db)validate_fast_expected_snr(s.profile,*s.expected_snr_db,declaration);
    if(encryption_enabled(a)&&load_key) {
        auto ring=load_signing_keyring(a.get("keyfile"),pad_path(a));
        if(ring.entries.empty())throw Error("Fast keyfile has no keys");
        if(a.has("key-name")) {
            auto it=std::find_if(ring.entries.begin(),ring.entries.end(),[&](const auto& entry){return entry.name==a.get("key-name");});
            if(it==ring.entries.end())throw Error("Requested fast key name not found");
            s.key=it->key;
        } else s.key=ring.entries.front().key;
        s.private_signing_key=std::move(ring.signing_key);
    }
    if(a.has("amateur-keyfile")&&load_key) {
        s.amateur_key=load_amateur_key(a.get("amateur-keyfile"),pad_path(a));
        if(transmitting&&!s.amateur_key->can_sign())
            throw Error("Fast transmission requires the signing half of the selected AMATEUR keyfile");
    }
    return s;
}
void report(const Snapshot& s,bool json) {
    if(json) {
        std::cout<<"{\"complete\":"<<(s.complete?"true":"false")<<",\"physical_complete\":"<<(s.physical_complete?"true":"false")
        <<",\"cancelled\":"<<(s.cancelled?"true":"false")<<",\"source_bytes\":"<<s.source_bytes<<",\"intervals\":"<<s.intervals
        <<",\"encrypted\":"<<(s.encrypted?"true":"false")<<",\"confidential\":"<<(s.encrypted?"true":"false")<<",\"authenticated\":"<<(s.authenticated?"true":"false")
        <<",\"authenticated_groups\":"<<s.authenticated_groups<<",\"checksum_groups\":"<<s.checksum_groups<<",\"corrected_bytes\":"<<s.corrected_bytes<<",\"erased_bytes\":"<<s.erased_bytes
        <<",\"ldpc_frames\":"<<s.ldpc_frames<<",\"ldpc_failed_frames\":"<<s.ldpc_failed_frames
        <<",\"ldpc_iterations\":"<<s.ldpc_iterations<<",\"ldpc_changed_bits\":"<<s.ldpc_changed_bits
        <<",\"decoding_stopped\":"<<(s.decoding_stopped?"true":"false")<<",\"coding_cycles\":"<<s.coding_cycles
        <<",\"failed_cycles\":"<<s.failed_cycles<<",\"verified_bytes\":"<<s.verified_bytes
        <<",\"estimated_seconds\":"<<s.estimated_seconds<<",\"transmit_fraction\":"<<s.transmit_fraction
        <<",\"evm\":"<<s.evm<<",\"goodput_bps\":"<<s.goodput_bps
        <<",\"is_attachment\":"<<(s.complete&&s.file&&s.file->is_attachment()?"true":"false")
        <<",\"filename\":\""<<json_escape(received_text(s.complete&&s.file?s.file->filename():std::string{}))<<"\""
        <<",\"status\":\""<<json_escape(s.status)<<"\",\"error\":\""<<json_escape(s.error)<<"\"";
        if(s.waveform_epoch)std::cout<<",\"waveform_epoch\":\""<<*s.waveform_epoch<<"\"";
        std::cout<<"}\n";
        return;
    }
    std::cout<<s.status<<"; "<<s.source_bytes<<" source bytes, "<<s.intervals<<" fixed intervals; confidentiality "<<(s.encrypted?"on":"off")
        <<(s.waveform_epoch?"; waveform epoch "+std::to_string(*s.waveform_epoch):"")
        <<(s.complete?(s.authenticated?"; authenticated":"; checksum checked"):"")
        <<(s.failed_cycles?"; "+std::to_string(s.failed_cycles)+" damaged coding cycles":"")
        <<(s.error.empty()?"":"; "+s.error)<<'\n';
}
}
int cli_main(int argc,char** argv) {
    Args a(argc,argv);const std::string command=argv[1];
    if(a.has("help")){std::cout<<help;return 0;}
    if(command=="fast-keygen"){generate_keyfiles(a);return 0;}
    if(command!="fast-info"&&command!="fast-tx"&&command!="fast-rx"&&command!="fast-listen")throw Error("Unknown fast command");
    if(a.has("amateur-authentication"))throw Error("--amateur-authentication is only available for fast-keygen");
    if(a.has("epoch")&&command!="fast-rx")throw Error("--epoch is only available for fast-rx");
    const auto encrypted=encryption_enabled(a);
    if(command!="fast-info"&&a.has("estimate-bytes"))throw Error("--estimate-bytes is only available for fast-info");
    if((a.has("estimate-original-bytes")||a.has("estimate-attachment"))&&!a.has("estimate-bytes"))
        throw Error("Source estimate options require --estimate-bytes");
    if(command=="fast-tx") {
        if(a.has("input")==a.has("text")||a.has("output")==a.has("device")||a.has("save"))
            throw Error("fast-tx requires exactly one of --text/--input and exactly one of --output/--device");
    } else if(a.has("text"))throw Error("--text is only available for fast-tx");
    auto s=settings(a,command!="fast-info",command=="fast-tx");
    if(command=="fast-info") {
        const auto& p=s.profile;
        // Fractional baud is part of the authenticated local profile. Preserve
        // enough decimal digits for a JSON reader to reconstruct that value.
        std::string modulation_configuration;
        bool parallel_fsk=false;
        if(p.modulation==ModulationFamily::fsk) {
            const auto catalog=fsk_modes(p.channel);
            const auto mode=std::find_if(catalog.begin(),catalog.end(),[&](const auto& item) {
                return item.tones==p.fsk_tones&&item.spacing_hz==p.fsk_spacing_hz&&item.symbol_rate==p.symbol_rate;
            });
            if(mode==catalog.end())throw Error("Validated Fast FSK profile is absent from its catalog");
            parallel_fsk=fsk::parallel::matches(p)||fsk::parallel::matches_ssb(p);
            const auto waveform_mode=fsk::parallel::matches_ssb_dense(p)?fsk::parallel::ssb_dense_mode_id:
                fsk::parallel::matches_ssb(p)?fsk::parallel::ssb_mode_id:
                parallel_fsk?fsk::parallel::mode_id:mode->id;
            modulation_configuration=",\"fsk_mode\":\""+std::string(waveform_mode)+"\",\"fsk_tones\":"+
                std::to_string(p.fsk_tones)+",\"fsk_spacing_hz\":"+std::to_string(p.fsk_spacing_hz);
            if(parallel_fsk)modulation_configuration+=",\"fsk_groups\":"+std::to_string(p.fsk_groups)+
                ",\"fsk_group_spacing_hz\":"+std::to_string(fsk::parallel::Schedule(p).center_step()*fsk::parallel::bin_hz);
        } else modulation_configuration=",\"constellation\":"+std::to_string(p.constellation);
        std::cout<<std::setprecision(std::numeric_limits<double>::max_digits10);
        std::cout<<"{\"profile\":\""<<channel_name(p.channel)<<"\",\"sample_rate\":"<<p.sample_rate<<",\"symbol_rate\":"<<(p.acoustic_ofdm?double(p.sample_rate)/p.ofdm_fft_size:p.symbol_rate)
            <<",\"format\":\"capacity\",\"code_rate\":\""<<code_rate_name(p.code_rate)<<"\""
            <<",\"carrier_hz\":"<<(p.acoustic_ofdm?(occupied_lower_hz(p)+occupied_upper_hz(p))*.5:p.carrier_hz)<<",\"occupied_bandwidth_hz\":"<<occupied_bandwidth_hz(p)
            <<",\"modulation\":\""<<(p.modulation==ModulationFamily::fsk?"fsk":uses_cable_apsk(p)?"apsk":"qam")<<"\""
            <<modulation_configuration
            <<",\"amplitude\":"<<p.amplitude
            <<",\"mono\":"<<(s.mono?"true":"false")
            <<",\"audio_channels\":\""<<(s.channel_mode==audio::ChannelMode::stereo?"stereo":s.channel_mode==audio::ChannelMode::right_mono?"right":"left")<<"\""
            <<",\"shannon_snr_db_assumed\":30,\"shannon_capacity_bps\":"<<occupied_bandwidth_hz(p)*std::log2(1001.)
            <<",\"shannon_capacity_at_40db_bps\":"<<occupied_bandwidth_hz(p)*std::log2(10001.)
            <<",\"shannon_capacity_at_60db_bps\":"<<occupied_bandwidth_hz(p)*std::log2(1000001.)
            <<",\"gross_bitrate\":"<<gross_bitrate(p)<<",\"physical_interval_bits\":2048,\"interval_symbols\":"<<interval_symbols(p)
            <<",\"cycle_intervals\":"<<cycle_intervals(p)<<",\"ciphertext_bytes\":"<<ciphertext_bytes(p)
            <<",\"encrypted\":"<<(encrypted?"true":"false")<<",\"confidential\":"<<(encrypted?"true":"false")
            <<",\"ciphertext_randomized\":true,\"security_mode\":\""<<(encrypted?"confidential":a.has("amateur-keyfile")?"amateur-authenticated":"amateur-zeros")
            <<"\",\"source_bytes_per_group\":"<<source_bytes_per_group(p,encrypted);
        {
            const auto parity=capacity_parity_symbols(p)*2;
            const auto info=capacity_information_bytes(p);
            std::cout<<",\"source_bytes_per_cycle\":"<<capacity_source_bytes_per_cycle(p,encrypted);
            std::cout<<",\"ldpc_blocks_per_cycle\":"<<p.interleave_depth;
            std::cout<<",\"rs_parity_bytes\":"<<parity<<",\"rs_parity_data_ratio\":"<<static_cast<double>(parity)/((info&~std::size_t{1})-parity);
            if(p.burst_parity_cycles)
                std::cout<<",\"burst_data_cycles\":"<<p.burst_data_cycles<<",\"burst_parity_cycles\":"<<p.burst_parity_cycles;
            if(!p.acoustic_ofdm)std::cout<<",\"marker_spacing_intervals\":"<<p.marker_spacing_intervals<<",\"pilot_spacing_symbols\":"<<p.pilot_spacing_symbols;
        }
        std::cout<<",\"waveform\":\""<<(parallel_fsk?"parallel-fsk":p.modulation==ModulationFamily::fsk?"fsk":
            p.acoustic_ofdm?"ofdm":"single-carrier")<<"\"";
        if(const auto& declaration=s.receiver_assumptions) {
            std::cout<<",\"receiver_assumptions\":{\"delay_ms\":"<<declaration->delay_ms
                <<",\"doppler_hz\":"<<declaration->doppler_hz<<",\"margin\":"<<declaration->margin<<'}';
        }
        if(s.expected_snr_db) {
            const auto expected=*s.expected_snr_db;
            const auto reference=expected_snr_reference_band(p.channel).bandwidth_hz();
            const auto selected=expected+10*std::log10(reference/occupied_bandwidth_hz(p));
            const bool automatic=!a.has("fsk-mode")&&!a.has("cable-apsk");
            const auto preset=automatic?std::optional<SnrPreset>(resolve_snr_preset(p.channel,expected,
                s.receiver_assumptions.value_or(ChannelAssumptions{}))):std::nullopt;
            std::cout<<",\"expected_snr_db\":"<<expected<<",\"snr_reference_bandwidth_hz\":"<<reference
                <<",\"selected_band_snr_db_assumed\":"<<selected
                <<",\"snr_preset_unmodified\":"<<(preset&&profile_id(p)==profile_id(preset->profile)?"true":"false")
                <<",\"reference_band_shannon_capacity_bps\":"<<reference*std::log2(1+std::pow(10.,expected/10.));
        }
        if(p.acoustic_ofdm)std::cout<<",\"ofdm_fft_size\":"<<p.ofdm_fft_size<<",\"ofdm_receiver_memory_samples\":"<<p.ofdm_receiver_memory_samples<<",\"ofdm_pilot_stride\":"<<p.ofdm_pilot_stride
            <<",\"ofdm_low_hz\":"<<p.ofdm_low_hz<<",\"ofdm_high_hz\":"<<p.ofdm_high_hz
            <<",\"occupied_lower_hz\":"<<occupied_lower_hz(p)<<",\"occupied_upper_hz\":"<<occupied_upper_hz(p);
        if(p.ofdm_interleaved)std::cout<<",\"ofdm_interleaved\":true";
        if(p.ofdm_long_delay)std::cout<<",\"ofdm_long_delay\":true";
        if(p.channel==Channel::acoustic_short)
            std::cout<<",\"ldpc_frame_bits\":"<<p.ldpc_frame_bits<<",\"ofdm_training_blocks\":"<<p.ofdm_training_blocks;
        if(p.channel==Channel::ssb)
            std::cout<<",\"ldpc_frame_bits\":"<<p.ldpc_frame_bits;
        if(a.has("estimate-bytes")) {
            const auto signed_mode=a.has("amateur-keyfile");
            const auto encoded=a.integer("estimate-bytes",0);
            const SourceDescription source{a.integer("estimate-original-bytes",encoded),a.has("estimate-attachment")};
            const auto estimate=estimate_transmission(p,encrypted,encoded,signed_mode,false,source);
            std::cout<<",\"estimated_seconds\":"<<estimate.seconds<<",\"estimated_source_bps\":"<<8.*static_cast<double>(source.bytes)/estimate.seconds
                <<",\"estimated_intervals\":"<<estimate.intervals<<",\"estimated_samples\":"<<estimate.samples;
        }
        std::cout<<"}\n";return 0;
    }
    Snapshot result;
    if(command=="fast-tx") {
        if(a.has("output")) {
            result=a.has("text")?transmit_text_wave(s,a.get("text"),a.get("output")):transmit_wave(s,a.get("input"),a.get("output"));
            report(result,a.has("json"));return 0;
        }
    } else if(command=="fast-rx") {
        if(!a.has("input")||a.has("device")||a.has("output"))throw Error("fast-rx requires --input WAV; use fast-listen for audio input");
        if(a.has("epoch")) {
            s.receive_epoch=a.integer("epoch",0);
            if(!*s.receive_epoch)throw Error("Fast replay epoch must be nonzero");
        }
        result=receive_wave(s,a.get("input"));
        if(result.complete&&a.has("save"))result.file->save(a.get("save"));
        report(result,a.has("json"));return result.complete?0:2;
    } else if(a.has("input")||a.has("output"))throw Error("fast-listen uses audio hardware");
    interrupted=0;auto previous=std::signal(SIGINT,on_interrupt);
    struct Restore {decltype(previous) value;~Restore(){std::signal(SIGINT,value);}} restore{previous};
    Session session;session.configure(s);
    if(command=="fast-tx") {
        if(a.has("text"))session.transmit_text(a.get("text"));else session.transmit(a.get("input"));
    } else session.listen();
    const auto start=std::chrono::steady_clock::now();const auto seconds=a.integer("seconds",0);
    auto last_progress=start-std::chrono::seconds(1);
    while(session.active()) {
        const auto now=std::chrono::steady_clock::now();
        if(command=="fast-tx"&&!a.has("json")&&now-last_progress>=std::chrono::seconds(1)) {
            const auto current=session.poll();
            std::cerr<<"TX "<<static_cast<int>(100*current.transmit_fraction)<<"% · estimated "<<current.estimated_seconds<<" s total\n";
            last_progress=now;
        }
        if(interrupted||(seconds&&std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()>=static_cast<double>(seconds)))session.cancel();
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    result=session.poll();if(result.complete&&a.has("save"))session.save(a.get("save"));report(result,a.has("json"));
    return result.error.empty()&&!result.cancelled&&(command=="fast-tx"||result.complete)?0:2;
}
}
