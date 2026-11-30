#include "fast_test_key.hpp"
#include "fast/fsk_schedule.hpp"
#include "datapump/fast/codec.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>

using namespace datapump;
using namespace datapump::fast;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
void rejected(auto&& action,const char* message) {
    bool did_reject=false;
    try {action();} catch(const Error&) {did_reject=true;}
    check(did_reject,message);
}
constexpr std::array<std::string_view,2> expected_ids{{
    "4-31.25spacing_31.25rate-FSK",
    "2-62.5spacing_31.25rate-FSK"
}};
constexpr std::array<std::string_view,7> retired_ids{{
    "256-6.25spacing_6.25rate-FSK",
    "64-6.25spacing_6.25rate-FSK",
    "16-6.25spacing_6.25rate-FSK",
    "4-6.25spacing_6.25rate-FSK",
    "64-62.5spacing_6.25rate-FSK",
    "16-62.5spacing_6.25rate-FSK",
    "4-62.5spacing_6.25rate-FSK"
}};
void catalog_and_rates() {
    check(fsk_modes().size()==expected_ids.size(),"FSK catalog size changed");
    for(std::size_t i=0;i<expected_ids.size();++i) {
        const auto mode=parse_fsk_mode(expected_ids[i]);
        check(mode.id==expected_ids[i]&&fsk_modes()[i].id==expected_ids[i],"FSK mode ID/order changed");
        auto p=capacity_profile(Channel::wire);apply_fsk_mode(p,mode.id);validate(p);
        check(p.modulation==ModulationFamily::fsk&&p.fsk_tones==mode.tones&&
              p.fsk_spacing_hz==mode.spacing_hz&&p.symbol_rate==mode.symbol_rate&&
              p.symbol_rate==31.25,
              "FSK catalog geometry or 31.25 baud setting changed");
        const auto bits=static_cast<unsigned>(std::countr_zero(mode.tones));
        check(modulation_bits_per_symbol(p)==bits,"FSK label bit width changed");
        check(std::abs(gross_bitrate(p)-31.25*bits)<1e-12,"FSK uncoded bit rate changed");
        const double span=(mode.tones-1)*mode.spacing_hz;
        check(std::abs(occupied_bandwidth_hz(p)-span)<1e-9&&
              std::abs(occupied_lower_hz(p)-(p.carrier_hz-span/2))<1e-9&&
              std::abs(occupied_upper_hz(p)-(p.carrier_hz+span/2))<1e-9,
              "FSK tone-center span was truncated or recentered");
    }
    for(const auto id:retired_ids)
        rejected([&]{(void)parse_fsk_mode(id);},"retired FSK catalog ID remains accepted");
    rejected([]{(void)parse_fsk_mode("16-31.25spacing_31.25rate-FSK");},"unsupported FSK tone count remains accepted");
    rejected([]{auto p=capacity_profile(Channel::wire);p.modulation=ModulationFamily::fsk;p.symbol_rate=6.5;validate(p);},
             "manual FSK baud outside the fixed catalog remained valid");
    rejected([]{auto p=capacity_profile(Channel::wire);p.modulation=ModulationFamily::fsk;p.fsk_tones=8;validate(p);},
             "manual FSK tone count outside the fixed catalog remained valid");
    rejected([]{auto p=capacity_profile(Channel::wire);p.modulation=ModulationFamily::fsk;p.fsk_spacing_hz=std::numeric_limits<double>::quiet_NaN();validate(p);},
             "nonfinite FSK spacing remained valid");
}
void application_and_channel_geometry() {
    auto dirty=capacity_profile(Channel::acoustic_short);
    dirty.compact_convolutional=true;dirty.robust=true;dirty.constellation=4194304;
    dirty.fsk_minimum_hardware_rate=384000;
    const auto id=expected_ids[0];apply_fsk_mode(dirty,id);validate(dirty);
    check(dirty.modulation==ModulationFamily::fsk&&dirty.capacity_mode&&!dirty.acoustic_ofdm&&
          !dirty.compact_convolutional&&!dirty.robust&&dirty.constellation==4&&
          dirty.fsk_minimum_hardware_rate==0&&
          dirty.ldpc_frame_bits==1944&&dirty.code_rate==CodeRate::half&&dirty.interleave_depth==1&&
          dirty.symbol_rate==31.25&&source_bootstrap_framing(dirty)&&!compact_acoustic_framing(dirty),
          "FSK application did not select the shared 1944-bit half-rate source-bootstrap format");
    for(const auto channel:{Channel::wire,Channel::ssb,Channel::fm,Channel::acoustic,Channel::acoustic_short}) {
        auto p=capacity_profile(channel);apply_fsk_mode(p,"2-62.5spacing_31.25rate-FSK");
        check(source_bootstrap_framing(p),"FSK source bootstrap is not shared across channels");
        validate(p);
    }
    for(const auto rate:{44100U,48000U,192000U})for(const auto id:expected_ids) {
        auto p=capacity_profile(Channel::wire);p.sample_rate=rate;apply_fsk_mode(p,id);validate(p);
        check(occupied_lower_hz(p)>=50&&occupied_upper_hz(p)<=rate*.45,
              "FSK catalog no longer fits a supported local sample rate");
    }
    auto ssb=capacity_profile(Channel::ssb);
    for(std::size_t i=0;i<expected_ids.size();++i) {
        auto p=ssb;apply_fsk_mode(p,expected_ids[i]);
        validate(p);
    }
}
void identities() {
    auto qam=capacity_profile(Channel::wire);
    const auto original=profile_id(qam);
    auto unused=qam;unused.fsk_tones=1024;unused.fsk_spacing_hz=std::numeric_limits<double>::quiet_NaN();
    unused.fsk_minimum_hardware_rate=std::numeric_limits<std::uint32_t>::max();
    validate(unused);
    check(profile_id(unused)==original,"unused FSK fields changed the QAM profile identity");

    auto fsk=capacity_profile(Channel::wire);apply_fsk_mode(fsk,"4-31.25spacing_31.25rate-FSK");
    const auto fixed=profile_id(fsk);
    auto local=fsk;local.amplitude=.7;
    check(profile_id(local)==fixed,"local output amplitude changed FSK peer identity");
    auto different_rate=fsk;different_rate.sample_rate=44100;
    check(profile_id(different_rate)!=fixed,"nominal logical sample rate was omitted from FSK peer identity");
    for(const auto floor:{8000U,16000U,fsk_public_minimum_hardware_rate,384000U,120000000U}) {
        auto selected=fsk;selected.fsk_minimum_hardware_rate=floor;validate(selected);
        check(profile_id(selected)==fixed,"local FSK hardware floor changed peer identity");
    }
    auto carrier=fsk;carrier.carrier_hz+=10;
    check(profile_id(carrier)!=fixed,"FSK carrier change was omitted from identity");
    auto tones=fsk;tones.fsk_tones=8;
    rejected([&]{validate(tones);},"FSK tone count outside the reduced catalog remained valid");
    auto spacing=fsk;apply_fsk_mode(spacing,"2-62.5spacing_31.25rate-FSK");
    check(profile_id(spacing)!=fixed,"FSK spacing and tone geometry change was omitted from identity");
    for(const auto floor:{1U,63U,120000001U}) {
        auto invalid=fsk;invalid.fsk_minimum_hardware_rate=floor;
        rejected([&]{validate(invalid);},"invalid local FSK hardware floor remained valid");
    }
}
bool contains(const Bytes& identity,std::span<const std::uint8_t> value) {
    return std::search(identity.begin(),identity.end(),value.begin(),value.end())!=identity.end();
}
bool contains_text(const Bytes& identity,std::string_view value) {
    return contains(identity,std::span(reinterpret_cast<const std::uint8_t*>(value.data()),value.size()));
}
std::uint64_t read_u64(const Bytes& bytes,std::size_t offset) {
    check(offset<=bytes.size()&&bytes.size()-offset>=8,"FSK identity ended before a fixed geometry field");
    std::uint64_t value=0;
    for(std::size_t i=0;i<8;++i)value=(value<<8)|bytes[offset+i];
    return value;
}
void identity_binds_final_schedule() {
    auto p=capacity_profile(Channel::wire);apply_fsk_mode(p,"4-31.25spacing_31.25rate-FSK");
    const auto identity=profile_id(p);
    constexpr std::string_view domain="datapump/fast/fsk/v2";
    check(identity.size()>=domain.size()&&std::equal(domain.begin(),domain.end(),identity.begin()),
          "FSK identity lost its independent version domain");
    check(fsk_public_minimum_hardware_rate==44100&&read_u64(identity,domain.size())==44100,
          "FSK identity omitted its fixed 44100 Hz public hardware requirement");
    check(read_u64(identity,domain.size()+8)==p.sample_rate,
          "FSK identity omitted its nominal logical sample rate");
    // The v1 wire identity did not include the public audio requirement.
    check(identity[domain.size()-1]=='2',"FSK peer identity did not advance past the unbounded v1 contract");
    // Public floor and nominal sample rate, nine geometry integers, then
    // leading OFF, preamble ON, and per-group OFF.
    constexpr std::size_t group_off_identity_offset=domain.size()+16+11*8;
    check(fsk::group_off_symbols==4&&read_u64(identity,group_off_identity_offset)==4,
          "FSK identity does not bind the four-symbol group OFF calendar");
    auto old_calendar=identity;old_calendar[group_off_identity_offset+7]=1;
    check(old_calendar!=identity&&read_u64(old_calendar,group_off_identity_offset)==1,
          "Old one-symbol OFF calendar aliases the current FSK identity");
    check(contains(identity,fsk::preamble_pattern)&&contains(identity,fsk::sync_pattern),
          "FSK preamble or recurring sync pattern is not integrity-bound");
    constexpr std::array<std::uint8_t,4> gray{{0,1,3,2}};
    check(contains(identity,gray),"FSK Gray tone labeling table is not integrity-bound");
    check(contains_text(identity,"DataPump/Fast/FSK/raised-cosine-on-off-amplitude-ramp/v1")&&
          contains_text(identity,"DataPump/Fast/FSK/absolute-symbol-clock-4-over-125-seconds/v1")&&
          contains_text(identity,"DataPump/Fast/FSK/tone-centers-symmetric-about-carrier/v1")&&
          contains_text(identity,"DataPump/fast/short-source/v1")&&
          contains_text(identity,"DataPump/fast/short-source/v1/first-cycle-salt-prefix-and-group")&&
          contains_text(identity,"DataPump/fast/short-source/v1/public/group")&&
          contains_text(identity,"DataPump/fast/short-source/v1/serpent-aes-v4/group"),
          "FSK ramp or fixed source-bootstrap codec identity is not integrity-bound");
}
Bytes transmit(const Profile& p,const std::optional<Crypto>& key,std::span<const std::uint8_t> source) {
    auto encoder=datapump::fast::testing::deterministic_encoder(p,key,byte_source(Bytes(source.begin(),source.end())),0x71,
                                                SourceEncoding::raw);
    std::array<std::uint8_t,physical_interval_bits> interval{};Bytes result;
    while(encoder.next_interval(interval))result.insert(result.end(),interval.begin(),interval.end());
    return result;
}
void codec_roundtrips() {
    const std::array<std::uint8_t,3> source{{0x41,0x00,0xb7}};
    for(const auto id:expected_ids)for(const bool encrypted:{false,true}) {
        auto p=capacity_profile(Channel::wire);apply_fsk_mode(p,id);validate(p);
        const std::optional<Crypto> key=encrypted?std::optional<Crypto>(fast_test::sequence_key()):std::nullopt;
        const auto wire=transmit(p,key,source);
        check(wire.size()==cycle_intervals(p)*physical_interval_bits,
              "FSK codec did not encode one source-bootstrap coding cycle");
        StreamDecoder decoder(p,key);
        std::array<float,physical_interval_bits> soft{};
        for(std::size_t base=0;base<wire.size();base+=physical_interval_bits) {
            for(std::size_t i=0;i<soft.size();++i)soft[i]=wire[base+i]?12.F:-12.F;
            decoder.push_interval(soft);
        }
        check(!decoder.result(),"FSK codec exposed source before explicit physical completion");
        decoder.finish(true);
        check(decoder.result()&&std::ranges::equal(decoder.result()->bytes(),source),
              encrypted?"keyed FSK codec cycle failed roundtrip":"public FSK codec cycle failed roundtrip");
        check(encrypted?decoder.snapshot().authenticated:decoder.snapshot().checksum_groups==1,
              "FSK source cycle lost keyed authentication or public checksum status");
    }
}
}
int main() try {
    catalog_and_rates();application_and_channel_geometry();identities();identity_binds_final_schedule();codec_roundtrips();
    std::cout<<"Fast FSK profile and codec contracts passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
