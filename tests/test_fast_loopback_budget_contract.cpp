#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/session.hpp"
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
    check(qam_budget.audio_limit_samples==75ULL*qam.sample_rate&&qam_budget.wall_limit_seconds==110.,
        "Legacy QAM cable-test audio/wall bounds changed");
    check(qam_estimate.samples<qam_budget.audio_limit_samples&&
          qam_budget.deadline==std::chrono::steady_clock::time_point{},
        "Legacy QAM budget did not admit a small exact source or changed relative-deadline behavior");

    auto fsk=profile(Channel::wire);
    apply_fsk_mode(fsk,"4-31.25spacing_31.25rate-FSK");
    const auto fsk_estimate=estimate(fsk,"budget");
    includes_quiet_tail(fsk,fsk_estimate);
    const auto fsk_budget=loopback_budget(fsk,effects,fsk_estimate);
    check(fsk_budget.audio_limit_samples>=fsk_estimate.samples&&
          fsk_budget.audio_limit_samples<=1200ULL*fsk.sample_rate&&
          fsk_budget.wall_limit_seconds>fsk_estimate.seconds&&fsk_budget.wall_limit_seconds<=1200.&&
          fsk_budget.deadline==std::chrono::steady_clock::time_point{},
        "FSK source-derived budget omitted its quiet tail, exceeded its hard caps, or changed legacy deadline mode");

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
            low=encoded_bytes+1;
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
