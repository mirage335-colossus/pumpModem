#include "fast_test_key.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_compatibility.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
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
constexpr std::array<std::string_view,8> retired_ids{{
    "4-125spacing_31.25rate-FSK",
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
    for(const auto channel:{Channel::acoustic,Channel::acoustic_short})for(const auto id:expected_ids) {
        auto p=capacity_profile(channel);apply_fsk_mode(p,id);
        validate(p);
        check(fsk::uses_active_training(p),"Acoustic FSK did not select the active waveform");
        p.carrier_hz+=100.;
        rejected([&]{validate(p);},"A custom acoustic FSK carrier selected a retired waveform");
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
    auto p=capacity_profile(Channel::ssb);apply_fsk_mode(p,"4-31.25spacing_31.25rate-FSK");
    const auto identity=profile_id(p);
    constexpr std::string_view domain="datapump/fast/fsk/v6";
    check(identity.size()>=domain.size()&&std::equal(domain.begin(),domain.end(),identity.begin()),
          "FSK identity lost its independent version domain");
    check(fsk_public_minimum_hardware_rate==44100&&read_u64(identity,domain.size())==44100,
          "FSK identity omitted its fixed 44100 Hz public hardware requirement");
    check(read_u64(identity,domain.size()+8)==p.sample_rate,
          "FSK identity omitted its nominal logical sample rate");
    constexpr auto settling_offset=domain.size()+16+9*8;
    std::array<std::uint8_t,fsk::active_opening_symbols> opening{};
    std::ranges::copy(fsk::active_opening_word(p.fsk_tones),opening.begin());
    check(read_u64(identity,settling_offset)==fsk::active_settling_symbols&&
          read_u64(identity,settling_offset+8)==fsk::active_training_groups&&contains(identity,opening),
          "FSK identity omitted its opening calendar");
    constexpr std::array<std::uint8_t,4> gray{{0,1,3,2}};
    check(contains(identity,gray),"FSK Gray tone labeling table is not integrity-bound");
    check(contains_text(identity,"DataPump/Fast/FSK/active-leading-and-terminal-amplitude-ramp/v1")&&
          contains_text(identity,"DataPump/Fast/FSK/constellation-close-and-scored-quiet/v1")&&
          contains_text(identity,"DataPump/Fast/FSK/absolute-symbol-clock-4-over-125-seconds/v1")&&
          contains_text(identity,"DataPump/Fast/FSK/tone-centers-symmetric-about-carrier/v1")&&
          contains_text(identity,"DataPump/fast/short-source/v1")&&
          contains_text(identity,"DataPump/fast/short-source/v1/first-cycle-salt-prefix-and-group")&&
          contains_text(identity,"DataPump/fast/short-source/v1/public/group")&&
          contains_text(identity,"DataPump/fast/capacity/v3/private/cbc")&&
          contains_text(identity,"DataPump/fast/capacity/v3/private/bootstrap-credential")&&
          contains_text(identity,"DataPump/fast/capacity/v3/private/ciphertext-area-check")&&
          contains_text(identity,"DataPump/fast/capacity/v3/private/source-mac"),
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
        const auto intervals=estimate_transmission(p,encrypted,source.size()).intervals;
        check(wire.size()==intervals*physical_interval_bits,
              "FSK codec used a different interval budget from the source estimator");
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
void independent_four_tone_spectral_trace(const Profile& p,const detail::FskCompatibility& receipt) {
    const auto mass=std::pow(receipt.doppler_hz*.5/3.025,2);
    const std::array<double,3> offsets{{0.,3.025,-3.025}};
    const std::array<double,3> weights{{1.-mass,.5*mass,.5*mass}};
    const detail::FskProjectionBank bank(p,receipt);
    for(unsigned sent=0;sent<p.fsk_tones;++sent) {
        const auto incoming=p.carrier_hz+(sent-(p.fsk_tones-1)*.5)*p.fsk_spacing_hz;
        std::array<double,4> traces{};
        // Use direct real sinusoid sums and an off-grid three-line PSD.
        // Its second moment is exactly (B/2)^2 and it need not be Gaussian.
        for(std::size_t line=0;line<offsets.size();++line) {
            for(unsigned candidate=0;candidate<p.fsk_tones;++candidate) {
                const auto frequency=bank.frequencies_hz(candidate).front();
                std::array<double,1> cc{},cs{},sc{},ss{};
                for(std::size_t n=0;n<receipt.core_count;++n) {
                    const auto t=(n-(receipt.core_count-1)*.5)/p.sample_rate;
                    const auto input_phase=2*std::numbers::pi*(incoming+offsets[line])*t;
                    const auto basis_phase=2*std::numbers::pi*frequency*t;
                    cc[0]+=std::cos(input_phase)*std::cos(basis_phase);
                    cs[0]+=std::cos(input_phase)*std::sin(basis_phase);
                    sc[0]+=std::sin(input_phase)*std::cos(basis_phase);
                    ss[0]+=std::sin(input_phase)*std::sin(basis_phase);
                }
                traces[candidate]+=weights[line]*(bank.score(candidate,cc,cs)+bank.score(candidate,sc,ss))/
                    receipt.core_count;
            }
        }
        check(traces[sent]+1.e-10>=receipt.ideal_correct_energy_lower,
              "off-grid spectral trace fell below the correct-tone certificate");
        traces[sent]=0.;
        check(std::ranges::max(traces)<=receipt.ideal_competing_energy_upper+1.e-10,
              "off-grid spectral trace exceeded the strongest competing tone certificate");
    }
}
void four_tone_ssb_hf_common_receipt() {
    auto p=capacity_profile(Channel::ssb);
    apply_fsk_mode(p,"4-31.25spacing_31.25rate-FSK");
    ChannelAssumptions a;
    a.baseband_ppm=100.;
    a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
    a.delay_ms=2.;a.doppler_hz=1.;
    validate_receiver_assumptions(p,a);
    auto beyond_delay=a;
    beyond_delay.delay_ms=2.01;
    rejected([&]{validate_receiver_assumptions(p,beyond_delay);},
             "Fast continuous radio FSK accepted differential delay beyond its local aperture");
    auto beyond_doppler=a;
    beyond_doppler.doppler_hz=1.01;
    rejected([&]{validate_receiver_assumptions(p,beyond_doppler);},
             "Fast continuous radio FSK accepted diffuse width beyond its tested aperture");
    const detail::FskReceiveGeometry geometry{48000,true};
    const auto receipt=detail::fsk_compatibility(p,a,geometry);
    check(receipt.admitted,receipt.reason.c_str());
    for(const auto reserve:detail::fsk_four_tone_timing_base_candidates) {
        if(reserve<=receipt.timing_base_seconds)break;
        check(!detail::fsk_compatibility(p,a,geometry,reserve).admitted,
              "four-tone HF Common skipped a larger independently certified timing reserve");
    }
    check(receipt.bucket_half_width==0,
          "four-tone HF Common receipt unnecessarily expanded its center tone buckets");
    const auto work=detail::fsk_operational_work(p,receipt);
    check(work.admitted,work.reason.c_str());
    detail::validate_fsk_operational_work(p,receipt);
    detail::validate_fsk_supported_expected_snr(20.,2400.);
    check(receipt.fsk_tones==4&&receipt.fsk_spacing_hz==31.25&&receipt.delay_ms>=2.&&
          receipt.doppler_hz>=1.&&receipt.sample_rate==48000&&receipt.unconverted_input&&
          receipt.input_support_seconds>0.&&receipt.correct_energy_lower>=.75&&
          receipt.correct_energy_lower-receipt.competing_energy_upper>=.375,
          "4-FSK common-spread receipt omitted its physical, raw-input, or energy margins");
    const auto edge=receipt.timing_error_seconds+receipt.transmit_ramp_support_seconds+
        receipt.input_support_seconds;
    const auto leading=static_cast<std::size_t>(std::ceil(receipt.sample_rate*(edge+.001*receipt.delay_ms)))+
        receipt.transmit_boundary_samples;
    const auto trailing=static_cast<std::size_t>(std::ceil(receipt.sample_rate*edge))+
        receipt.transmit_boundary_samples;
    check(receipt.core_first==leading&&receipt.core_count+leading+trailing==receipt.full_count,
          "coherent tone core omitted an input edge guard or misapplied causal delay");
    independent_four_tone_spectral_trace(p,receipt);
    check(work.tone_bin_pair_evaluations_upper>0&&work.reference_work_units_upper>0,
          "4-FSK common-spread receipt omitted its bounded acquisition-work charge");
    std::cout<<"4fsk_auto_timing_reserve_ms="<<receipt.timing_base_seconds*1000.
        <<" core_s="<<receipt.core_seconds<<'\n';
    const auto source_end=fsk::data_transmission_samples(p,1);
    const auto marker_end=transmission_samples(p,1);
    const auto marker_samples=fsk::symbol_tick(p.sample_rate,28+4*48);
    check(marker_end==source_end+marker_samples&&end_silence_samples(p)==7ULL*p.sample_rate,
          "FSK must supply the complete legal-tone terminal followed by six seconds plus one second of quiet reserve");
    std::cout<<"ssb_hf_common_4fsk_receipt raw_Fs="<<receipt.sample_rate
        <<" timing_reserve_ms="<<receipt.timing_base_seconds*1000.
        <<" bucket_half_width="<<receipt.bucket_half_width
        <<" core_s="<<receipt.core_seconds
        <<" correct_lower="<<receipt.correct_energy_lower
        <<" competing_upper="<<receipt.competing_energy_upper
        <<" work_units="<<work.reference_work_units_upper<<'\n';
}
void two_tone_ssb_aurora_receipt() {
    const detail::FskReceiveGeometry geometry{48000,true};
    ChannelAssumptions a;
    a.baseband_ppm=100.;
    a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
    a.delay_ms=3.;a.doppler_hz=10.;
    auto p=capacity_profile(Channel::ssb);
    apply_fsk_mode(p,expected_ids[0]);
    const auto tight=detail::fsk_compatibility(p,a,geometry);
    check(tight.admitted&&!detail::fsk_operational_work(p,tight).admitted,
          "Four-tone Aurora Best selection lacked the physical-quiet timing reserve check");
    apply_fsk_mode(p,expected_ids[1]);
    const auto receipt=detail::fsk_compatibility(p,a,geometry);
    check(receipt.admitted,receipt.reason.c_str());
    check(receipt.fsk_spacing_hz==62.5&&receipt.correct_energy_lower>=.75&&
          receipt.correct_energy_lower>=3.*receipt.competing_energy_upper,
          "wide two-tone fallback omitted its spacing or protected energy ratio");
    detail::validate_fsk_operational_work(p,receipt);

    a.delay_ms=7.;a.doppler_hz=30.;
    const auto worst=detail::fsk_compatibility(p,a,geometry);
    check(worst.admitted,"HF Worst fixture lost its physically separated tone projection");
    const auto service=detail::fsk_operational_work(p,worst);
    check(!service.admitted&&service.reason.find("timing reserve")!=std::string::npos,
          "Tone separation alone admitted HF Worst without physical-quiet timing holdover");
}
}
int main() try {
    catalog_and_rates();application_and_channel_geometry();identities();identity_binds_final_schedule();
    four_tone_ssb_hf_common_receipt();two_tone_ssb_aurora_receipt();codec_roundtrips();
    std::cout<<"Fast FSK profile and codec contracts passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
