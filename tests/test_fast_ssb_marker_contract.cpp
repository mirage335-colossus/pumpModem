#include "datapump/fast/modem.hpp"
#include "fast/single_carrier_waveform.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>

using namespace datapump::fast;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
std::array<std::complex<double>,256> public_word() {
    // Fixed AES-CTR reference quadrants, independently generated from the
    // public counter with OpenSSL and the adjacent-quadrant restriction.
    constexpr std::string_view quadrants=
        "2302031032320131321202302302101202013023230232102323121313231230"
        "1201230323031321310132012313120323010230203032131310213020130231"
        "0103231321021021320301313023131032131302313120203013202101313130"
        "1301010312123212130212132323131020310210232121323212032313230120";
    static_assert(quadrants.size()==256);
    std::array<std::complex<double>,256> result{};
    const double a=1./std::sqrt(2.);
    for(std::size_t i=0;i<result.size();++i) {
        const auto quadrant=quadrants[i]-'0';
        result[i]={(quadrant&1)?-a:a,(quadrant&2)?-a:a};
    }
    return result;
}
void geometry_and_identity() {
    auto p=capacity_profile(Channel::ssb);
    check(p.frame_marker==FrameMarker::short_word,"SSB capacity preset lost the short marker default");
    const auto short_identity=profile_id(p);
    const auto word=public_word();
    for(const auto marker:{FrameMarker::short_word,FrameMarker::unique}) {
        p.frame_marker=marker;
        const std::size_t count=marker==FrameMarker::short_word?64:256;
        const detail::SingleCarrierSchedule schedule(p);
        check(schedule.marker_span==count&&schedule.marker_cadence==1&&schedule.training_count==2048,
              "SSB public marker or preamble geometry changed");
        for(std::size_t ordinal:{0U,1U,3U,17U}) {
            check(schedule.marker_symbols(ordinal)==count,"SSB interval omitted its selected public marker");
            for(std::size_t k=0;k<count;++k) {
                const auto slot=schedule.position(ordinal,k);
                check(slot.kind==detail::SingleCarrierSchedule::Kind::marker&&slot.known_value==word[k],
                      "SSB public marker differs from its fixed AES reference");
            }
            const auto data=schedule.position(ordinal,count);
            const auto pilot=schedule.position(ordinal,count+schedule.pilot_stride);
            check(data.kind==detail::SingleCarrierSchedule::Kind::data&&data.bit_offset==0&&
                  pilot.kind==detail::SingleCarrierSchedule::Kind::pilot&&schedule.pilot_count==16,
                  "SSB marker changed the first payload or fine pilot coordinates");
        }
        check(schedule.total_interval_symbols(5)==5*schedule.interval_symbols(0),
              "SSB marker cadence and sample-count geometry disagree");
    }
    auto invalid=p;invalid.marker_spacing_intervals=4;
    bool rejected=false;
    try {validate(invalid);}catch(const std::exception&) {rejected=true;}
    check(rejected,"Manual SSB marker cadence silently bypassed the fixed public geometry");
    const auto id=profile_id(p);
    check(std::string(id.begin(),id.begin()+16)=="datapump/fast/v6"&&id!=short_identity,
          "SSB marker wire revision or selected length is not integrity-bound");

    auto acoustic=capacity_profile(Channel::acoustic_short);
    acoustic.acoustic_ofdm=false;acoustic.ofdm_training_blocks=16;acoustic.ldpc_frame_bits=1944;
    acoustic.constellation=4;acoustic.carrier_hz=1800.;acoustic.symbol_rate=1000.;
    const detail::SingleCarrierSchedule compact(acoustic);
    check(compact.marker_span==64,"Compact acoustic preset lost the short marker default");
    for(std::size_t k=0;k<compact.marker_span;++k)check(compact.position(0,k).known_value==word[k],
          "Compact acoustic short word differs from the fixed AES reference");
    const detail::SingleCarrierSchedule fm(capacity_profile(Channel::fm));
    check(fm.marker_span==64&&fm.marker_cadence==4&&fm.marker_symbols(1)==0,
          "SSB marker revision changed FM geometry");
}
void transmitted_public_support() {
    auto p=capacity_profile(Channel::ssb);p.frame_marker=FrameMarker::unique;
    const detail::SingleCarrierSchedule schedule(p);
    std::size_t sent=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> bits) {
        if(sent==2)return false;
        for(std::size_t k=0;k<bits.size();++k)bits[k]=static_cast<std::uint8_t>((k+sent)&1);
        ++sent;return true;
    });
    std::vector<std::complex<float>> waveform;
    std::array<std::complex<float>,4093> block{};
    while(const auto n=tx.read_analytic(block))waveform.insert(waveform.end(),block.begin(),block.begin()+n);
    check(waveform.size()==transmission_samples(p,2),"SSB transmitted sample count omitted recurring public support");
    const auto word=public_word();
    const auto radius=detail::single_carrier_pulse_radius(p);
    const auto sps=p.sample_rate/p.symbol_rate;
    // The middle marker sample depends only on public marker symbols. Its
    // complete finite pulse support lies beyond the original 64-symbol word.
    for(std::size_t ordinal:{0U,1U}) {
        const auto before=preamble_symbols(p)+schedule.total_interval_symbols(ordinal);
        const auto tick=static_cast<std::size_t>(std::llround((before+radius+128)*sps));
        std::complex<double> reference{};
        for(std::size_t k=0;k<word.size();++k) {
            const auto coordinate=double(tick)/sps-before-radius-k;
            if(std::abs(coordinate)<=radius)
                reference+=word[k]*root_raised_cosine(coordinate,p.rolloff);
        }
        reference*=p.amplitude*std::polar(1.,2*std::numbers::pi*p.carrier_hz*tick/p.sample_rate);
        check(std::abs(std::complex<double>(waveform[tick])-reference)<2e-6,
              "Transmitted SSB marker omitted its independent extended public symbols");
    }
}
void coherent_marker_end_phase() {
    auto p=capacity_profile(Channel::ssb);p.sample_rate=44100;p.ldpc_frame_bits=64800;p.frame_marker=FrameMarker::unique;
    using Bits=std::array<std::uint8_t,physical_interval_bits>;
    std::array<Bits,3> expected{};
    std::mt19937 random(0x2671);
    for(auto& interval:expected)for(auto& bit:interval)bit=static_cast<std::uint8_t>(random()&1);
    std::size_t sent=0,received=0;
    auto shifted=p;shifted.carrier_hz+=.35;
    Transmitter tx(shifted,[&](std::span<std::uint8_t> bits) {
        if(sent==expected.size())return false;
        std::ranges::copy(expected[sent++],bits.begin());return true;
    });
    Receiver rx(p,[&](std::span<const float> soft) {
        check(received<expected.size(),"SSB coherent marker manufactured an interval");
        for(std::size_t i=0;i<soft.size();++i)check(soft[i]!=0.F&&(soft[i]>0)==bool(expected[received][i]),
              "SSB first-64 carrier estimate was not projected to the full marker end");
        ++received;
    });
    check(rx.backend_name()=="standard-ssb","Fallback marker fixture did not exercise coherent reception");
    std::array<float,1201> block{};
    while(const auto n=tx.read(block))rx.push(std::span(block).first(n));
    check(!rx.progress().physical_complete,"SSB coherent EOF manufactured physical completion");
    block.fill(0.F);
    for(auto left=end_silence_samples(p);left;) {
        const auto n=static_cast<std::size_t>(std::min<std::uint64_t>(left,block.size()));
        rx.push(std::span(block).first(n));left-=n;
    }
    rx.finish();
    check(received==expected.size()&&rx.progress().physical_complete,
          "SSB coherent recurring marker changed source positions or physical quiet completion");
}
}
int main() try {
    geometry_and_identity();transmitted_public_support();coherent_marker_end_phase();
    std::cout<<"Fast SSB fixed public marker contracts passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
