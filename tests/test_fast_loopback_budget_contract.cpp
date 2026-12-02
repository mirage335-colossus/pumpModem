#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/session.hpp"
#include <cmath>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace datapump;
using namespace datapump::fast;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
TransmitEstimate estimate(const Profile& profile,const std::string& source) {
    return estimate_xz_transmission(profile,false,byte_source(Bytes(source.begin(),source.end())));
}
void includes_quiet_tail(const Profile& profile,const TransmitEstimate& value) {
    check(value.samples==transmission_samples(profile,value.intervals)+end_silence_samples(profile),
        "The local XZ estimator omitted or double-counted physical quiet samples");
}
}

int main() {
    const SimulationSettings effects{};
    const auto qam=profile(Channel::wire);
    const auto qam_estimate=estimate(qam,"budget");
    includes_quiet_tail(qam,qam_estimate);
    const auto qam_budget=loopback_budget(qam,effects,qam_estimate);
    check(qam_budget.audio_limit_samples>=qam_estimate.samples+90ULL*qam.sample_rate&&
          qam_budget.audio_limit_samples<=1200ULL*qam.sample_rate&&qam_budget.wall_limit_seconds>qam_estimate.seconds&&
          qam_budget.deadline==std::chrono::steady_clock::time_point{},
        "QAM budget omitted the source or fallback observation, exceeded its finite cap, or changed relative-deadline behavior");

    auto selective=effects;
    selective.selective_slow_depth=.25;
    const auto selective_budget=loopback_budget(qam,selective,qam_estimate);
    auto extended_qam=qam;
    extended_qam.extended_training=true;
    const auto extended_qam_estimate=estimate(extended_qam,"budget");
    check(selective_budget.estimated_seconds==extended_qam_estimate.seconds&&
          extended_qam_estimate.samples>qam_estimate.samples,
          "Selective-AM loopback budget omitted its rounded extended-training samples");

    // The IC-7100 FM voice-band and SSB 2.4 kHz profiles can carry long
    // selected files. A real modem schedule with more than 75 seconds of
    // transmitted waveform must fit the finite source-derived budget.
    for(const auto channel:{Channel::fm,Channel::ssb}) {
        const auto radio=capacity_profile(channel);
        const auto long_radio_source=estimate_transmission(radio,false,100'000);
        check(transmission_samples(radio,long_radio_source.intervals)>=75ULL*radio.sample_rate,
              "Radio fixture did not produce 75 seconds of actual transmitted waveform");
        const auto radio_budget=loopback_budget(radio,effects,long_radio_source);
        check(radio_budget.audio_limit_samples>long_radio_source.samples&&
              radio_budget.audio_limit_samples<=1200ULL*radio.sample_rate,
              "Radio QAM cable budget rejected the selected schedule or omitted finite capture guards");
        check(radio_budget.wall_limit_seconds>long_radio_source.seconds&&radio_budget.wall_limit_seconds<=1200.,
              "Radio QAM source-derived wall budget did not include playback margin or stay under its cap");
    }

    auto fsk=profile(Channel::wire);
    apply_fsk_mode(fsk,fsk_modes().front().id);
    const auto fsk_estimate=estimate(fsk,"budget");
    includes_quiet_tail(fsk,fsk_estimate);
    const auto fsk_budget=loopback_budget(fsk,effects,fsk_estimate);
    check(fsk_budget.audio_limit_samples>=fsk_estimate.samples&&
          fsk_budget.audio_limit_samples<=1200ULL*fsk.sample_rate&&
          fsk_budget.wall_limit_seconds>fsk_estimate.seconds&&fsk_budget.wall_limit_seconds<=1200.&&
          fsk_budget.deadline==std::chrono::steady_clock::time_point{},
        "FSK source-derived budget omitted its quiet tail, exceeded its hard caps, or changed legacy deadline mode");

    auto acoustic_fsk=profile(Channel::acoustic_short);
    apply_fsk_mode(acoustic_fsk,"4-31.25spacing_31.25rate-FSK");
    constexpr std::uint64_t pilot_symbols=28,group_labels=16,bits_per_label=2;
    constexpr auto group_symbols=pilot_symbols+group_labels;
    constexpr auto nonce_groups=(60*8)/(bits_per_label*group_labels);
    constexpr auto startup_symbols=750+48+(12+nonce_groups)*group_symbols;
    constexpr auto interval_symbols=(2048/(bits_per_label*group_labels))*group_symbols;
    constexpr std::uint64_t terminal_symbols=192;
    for(const auto rate:{44100U,48000U}) {
        acoustic_fsk.sample_rate=rate;
        const auto acoustic_estimate=estimate(acoustic_fsk,"budget");
        const auto symbol_tick=[&](std::uint64_t symbol) {return (symbol*4*rate+124)/125;};
        const auto data_end=startup_symbols+interval_symbols*acoustic_estimate.intervals;
        const auto waveform_end=symbol_tick(data_end+pilot_symbols+terminal_symbols);
        const auto quiet=end_silence_samples(acoustic_fsk);
        check(quiet==7ULL*rate&&acoustic_estimate.samples==waveform_end+quiet&&
              transmission_samples(acoustic_fsk,acoustic_estimate.intervals)==waveform_end&&
              acoustic_estimate.seconds==static_cast<double>(waveform_end+quiet)/rate,
            "Active acoustic FSK budget did not include the nonce, DATA, terminal, and quiet observation");
        const auto budget=loopback_budget(acoustic_fsk,effects,acoustic_estimate);
        check(budget.estimated_seconds==acoustic_estimate.seconds&&budget.audio_limit_samples>acoustic_estimate.samples&&
              budget.audio_limit_samples<=1200ULL*rate&&budget.wall_limit_seconds>acoustic_estimate.seconds&&
              budget.wall_limit_seconds<=1200.&&budget.deadline==std::chrono::steady_clock::time_point{},
            "Active acoustic FSK loopback budget omitted the waveform or exceeded its finite capture limits");
    }

    bool fsk_wall_cap_reached=false;
    std::uint64_t low=1,high=10'000'000;
    while(low<=high) {
        const auto encoded_bytes=low+(high-low)/2;
        const auto candidate=estimate_transmission(fsk,false,encoded_bytes);
        try {
            const auto budget=loopback_budget(fsk,effects,candidate);
            if(budget.wall_limit_seconds==1200.&&budget.audio_limit_samples<1200ULL*fsk.sample_rate) {
                fsk_wall_cap_reached=true;break;
            }
            if(budget.audio_limit_samples==1200ULL*fsk.sample_rate)high=encoded_bytes-1;
            else low=encoded_bytes+1;
        } catch(const Error&) {high=encoded_bytes-1;}
    }
    check(fsk_wall_cap_reached,"FSK derived wall-time cap did not bind before the audio hard cap");

    bool fsk_audio_cap_rejected=false;
    try {
        const auto oversized=estimate_transmission(fsk,false,10'000'000);
        (void)loopback_budget(fsk,effects,oversized);
    } catch(const Error& error) {
        fsk_audio_cap_rejected=std::string(error.what()).find("1200-second loopback audio limit")!=std::string::npos;
    }
    check(fsk_audio_cap_rejected,"FSK local estimate exceeded the 1200-second audio cap without rejection");

    // Session takes an absolute monotonic receipt deadline. Its launch path
    // checks expiry synchronously before starting the source-preparation worker
    // or opening audio. The public Session API has no injectable SourceReader;
    // a deliberately missing file distinguishes the deadline result from a
    // source-open attempt.
    auto expired=qam_budget;
    expired.deadline=std::chrono::steady_clock::now()-std::chrono::seconds(1);
    Settings settings;settings.profile=qam;settings.device="deadline-fixture";
    Session session;session.configure(settings);
    const auto absent_source=std::filesystem::temp_directory_path()/(
        "datapump-fast-loopback-expired-source-never-opened-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    bool expired_before_start=false;
    try {session.test_loopback_file(effects,absent_source,expired);}
    catch(const Error& error) {
        expired_before_start=std::string(error.what()).find("preflight budget expired before audio handoff")!=std::string::npos;
    }
    check(expired_before_start&&!session.active()&&!session.poll().active,
        "Expired absolute deadline launched Session source preparation or audio handoff");
    session.close();

    std::cout<<"Fast loopback budget contract checks passed\n";
}
