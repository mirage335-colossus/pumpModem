#include "datapump/tunnel/transmit.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/sonate_page.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "virtual_radio/packet_relay.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<class F>
void rejects(F&& fn, const char* message) {
    try { fn(); }
    catch (const std::exception&) { return; }
    throw std::runtime_error(message);
}

std::vector<std::uint8_t> from_hex(const std::string& hex) {
    require(hex.size() % 2 == 0, "bad test fixture hex length");
    std::vector<std::uint8_t> bytes;
    bytes.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
    return bytes;
}

std::vector<float> reference_audio(std::span<const std::uint8_t> packed, std::size_t bit_count) {
    std::vector<float> expected;
    expected.reserve(bit_count * 40);
    double phase = 0.0;
    double frequency = 1200.0;
    for (std::size_t bit_index = 0; bit_index < bit_count; ++bit_index) {
        const bool one = ((packed[bit_index / 8] >> (bit_index % 8)) & 1u) != 0;
        if (!one) frequency = frequency == 1200.0 ? 2200.0 : 1200.0;
        for (unsigned i = 0; i < 40; ++i) {
            expected.push_back(0.7f * static_cast<float>(std::sin(phase)));
            phase += 2.0 * std::numbers::pi * frequency / 48000.0;
            if (phase >= 2.0 * std::numbers::pi) phase -= 2.0 * std::numbers::pi;
        }
    }
    return expected;
}

namespace vr = datapump::virtual_radio;
namespace tunnel = datapump::tunnel;
namespace sn = tunnel::sonate;
constexpr datapump::satellite::Site cedar{30.5052,-97.8203,240.};

struct Uplink {
    std::vector<std::uint8_t> up,down;
    std::vector<float> audio;
    unsigned changes=0;

    explicit Uplink(const datapump::Bytes& field)
        :up(tunnel::transmit_tones("AB3PI","DP0SNX",field,{})),
         down(tunnel::transmit_tones("AB3PI","DP0SNX",field,{true,18,4})),
         audio(tunnel::transmit("AB3PI","DP0SNX",field)) {
        // 45 opening flags, 23 command bytes, 96 info bytes, FCS, 3
        // closing flags. This address vector requires one stuffed bit
        // at the F0/brace boundary. The FCS can add up to three more.
        constexpr unsigned body_start=(45+23+3)*8+1;
        constexpr unsigned symbols=(45+23+96+2+3)*8+1;
        require(field.size()==96&&up.size()>=symbols&&up.size()<=symbols+3&&
                audio.size()==up.size()*tunnel::samples_per_bit,
                "scheduled frame exceeded its fixed uplink envelope");
        // Read the 93 binary symbols from the emitted NRZI tone choices.
        // Neither pilot nor data may insert stuffed bits, extend a hold
        // beyond five bit times, or change the next character's line state.
        const auto alphabet=tunnel::binary_alphabet();
        unsigned hold=1;
        for(unsigned i=3;i<field.size();++i) {
            const auto offset=body_start+8*(i-3);
            require(field[i]==alphabet[0]||field[i]==alphabet[1],"unexpected scheduled alphabet");
            for(unsigned bit=0;bit<8;++bit) {
                const auto n=offset+bit;
                const bool changed=up[n]!=up[n-1];
                require(changed!=bool((field[i]>>bit)&1),"stuffing or NRZI mismatch inside field");
                changes+=changed;
                hold=changed?1:hold+1;
                require(hold<=5,"scheduled field extended a Bell 202 tone hold");
            }
            require(up[offset+7]==up[offset-1],"scheduled character changed the NRZI line state");
        }
    }
};

// A matched waveform check, not a model of the spacecraft's bit recovery.
// The virtual relay compares actual PCM to the keyed station's declared
// Bell 202 tones. Any one missing symbol must invalidate the whole return.
bool repeated(vr::SatellitePaths& paths,const tunnel::Relay& relay,
              double utc,double rate,const Uplink& frame,bool dropout=false) {
    vr::PacketRelay satellite(relay.norad);
    vr::Input input;
    input.id=1;
    auto& radio=input.radio;
    radio.site_valid=1;
    radio.latitude=cedar.latitude_deg;
    radio.longitude=cedar.longitude_deg;
    radio.altitude_m=cedar.altitude_m;
    radio.power_w=50;
    radio.tunnel_norad=relay.norad;
    radio.tx_mode=radio.rx_mode=vr::Mode::fm;
    const auto tuning=tunnel::doppler_tuning(relay,rate);
    radio.tx_hz=tuning.uplink_hz;
    radio.rx_hz=tuning.downlink_hz;
    radio.bandwidth_hz=12000;
    constexpr auto per_block=vr::block_size/tunnel::samples_per_bit;
    static_assert(per_block==24);
    std::size_t block=0;
    input.transmitting=1;
    for(;block*vr::block_size<frame.audio.size();++block) {
        input.relay={};
        input.relay.start=block==0;
        const auto pack=[&](const auto& tones,auto& bits,auto& count) {
            const auto pos=block*per_block;
            while(count<per_block&&pos+count<tones.size()) {
                bits|=std::uint32_t(tones[pos+count])<<count;
                ++count;
            }
        };
        pack(frame.up,input.relay.up_tones,input.relay.up_count);
        pack(frame.down,input.relay.tones,input.relay.count);
        const auto n=block*vr::block_size;
        input.samples.fill(0);
        std::copy_n(frame.audio.data()+n,std::min(vr::block_size,frame.audio.size()-n),input.samples.begin());
        if(dropout&&block==40)std::fill_n(input.samples.begin(),tunnel::samples_per_bit,0.f);
        satellite.advance({&input,1},utc+double(n)/vr::sample_rate,paths);
    }
    input.transmitting=0;
    input.samples.fill(0);
    input.relay={};
    input.relay.complete=1;
    satellite.advance({&input,1},utc+double(block*vr::block_size)/vr::sample_rate,paths);
    const auto ray=satellite.downlink(radio,utc+1.7);
    return ray&&ray->carrier.size()==frame.down.size()*tunnel::samples_per_bit;
}

void scheduled_uplinks() {
    const auto* relay=tunnel::relay("sonate-2");
    require(relay,"missing scheduled relay");
    const datapump::satellite::Orbit orbit(datapump::satellite::builtin_elements().at(relay->norad));
    const auto passes=datapump::satellite::predict_passes(orbit,cedar,orbit.epoch_utc(),48*3600.);
    const auto longest=std::ranges::max_element(passes,{},[](const auto& p){return p.end_utc-p.start_utc;});
    require(longest!=passes.end(),"no pass in the scheduled uplink fixture");
    const auto first=sn::slot_after((longest->start_utc+longest->end_utc-sn::spacing*sn::slots)*.5);
    vr::SatellitePaths paths(vr::RelayTranslation{});
    unsigned active=0,single_changes=0,pair_changes=0,single_ok=0,pair_ok=0,both=0;
    for(unsigned i=0;i<sn::slots;++i) {
        const auto key=sn::slot_at(first.utc+i*sn::spacing);
        const auto a=(166+31*i)%256,b=(57+49*i)%256;
        const Uplink single(sn::field(key.pilot,a)),pair(sn::paired_field(key.pilot,a,b));
        single_changes+=single.changes;
        pair_changes+=pair.changes;
        if(!sn::field_plan(key,sn::Profile::balanced).active)continue;
        ++active;
        // The same nominal midpoint dial for both packets, independent
        // of the few extra FCS bits and the simulator's true trajectory.
        const auto look=orbit.at(key.utc+.565,cedar);
        require(look&&look->elevation_deg>=5.,"matched key outside operating footprint");
        const auto rate=look->range_rate_km_s;
        const bool s=repeated(paths,*relay,key.utc,rate,single),p=repeated(paths,*relay,key.utc,rate,pair);
        single_ok+=s;
        pair_ok+=p;
        if(!s||!p)continue;
        ++both;
        if(both==1)
            require(!repeated(paths,*relay,key.utc,rate,single,true)&&
                    !repeated(paths,*relay,key.utc,rate,pair,true),
                    "virtual relay accepted a missing symbol in a scheduled field");
    }
    std::cout<<"SONATE-2 Sensitive/Balanced transitions over 96 pilots "<<single_changes<<'/'<<pair_changes
             <<", modeled returns on "<<active<<" common keys starting "<<std::int64_t(first.utc)
             <<" UTC "<<single_ok<<'/'<<pair_ok<<", both "<<both<<'\n';
    require(active==64&&both>0,"no common successful scheduled control for the dropout test");
    // This matched fixture has no FCS-length straddles at the model's
    // greeting, traffic or capture boundaries. Do not generalize to RF.
    require(single_ok==both&&pair_ok==both,"scheduled variants diverged on matched relay inputs");
}

} // namespace

int main() {
    scheduled_uplinks();
    using datapump::tunnel::transmit;
    const std::array<std::uint8_t, 3> payload{'{', '{', 'D'};
    const auto pcm = transmit("N0CALL-7", "ARISS", payload);
    // Independent wire fixture: AX.25 v2 UI command, destination C=1, source
    // C=0, repeater H=0, control=03, PID=F0, info="{{D", X.25 FCS=81bb.
    // The fully stuffed LSB-first bitstream below was generated from this
    // literal octet vector by a separate reference encoder.
    const auto wire = from_hex("82a0b488a062e09c60868298986e82a492a6a6406103f07b7b44bb81");
    require(wire.size() == 28, "bad AX.25 known-vector fixture");
    require(wire[6] == 0xe0 && wire[13] == 0x6e && wire[20] == 0x61,
            "known-vector address C/H/extension bits are inconsistent");
    require(wire[21] == 0x03 && wire[22] == 0xf0 && wire[26] == 0xbb && wire[27] == 0x81,
            "known-vector UI/PID/payload/FCS fields are inconsistent");
    constexpr std::size_t stuffed_body_bit_count = 225;
    const auto stuffed_body = from_hex("82a0b488a062e09c60868298986e82a492a6a6406103f0f5f688760301");
    require(stuffed_body.size() * 8 >= stuffed_body_bit_count &&
            stuffed_body_bit_count == wire.size() * 8 + 1,
            "bad stuffed AX.25 known-vector fixture");
    std::vector<bool> bits;
    const auto add_flag = [&bits] {
        for (unsigned bit = 0; bit < 8; ++bit) bits.push_back(((0x7e >> bit) & 1u) != 0);
    };
    for (unsigned i = 0; i < 45; ++i) add_flag();
    for (std::size_t i = 0; i < stuffed_body_bit_count; ++i)
        bits.push_back(((stuffed_body[i / 8] >> (i % 8)) & 1u) != 0);
    for (unsigned i = 0; i < 3; ++i) add_flag();
    std::vector<std::uint8_t> packed((bits.size() + 7) / 8, 0);
    for (std::size_t i = 0; i < bits.size(); ++i)
        if (bits[i]) packed[i / 8] |= static_cast<std::uint8_t>(1u << (i % 8));
    const auto expected = reference_audio(packed, bits.size());
    require(pcm.size() == expected.size(), "TX sample count differs from full AX.25 wire vector");
    for (std::size_t i = 0; i < expected.size(); ++i)
        if (std::abs(pcm[i] - expected[i]) >= 1e-6f)
            throw std::runtime_error("Bell 202 PCM differs from full AX.25 vector at sample " + std::to_string(i));

    const auto alternate_source = transmit("N0CALL-8", "ARISS", payload);
    const auto alternate_path = transmit("N0CALL-7", "DP0SNX", payload);
    require(alternate_source != pcm, "source callsign was not encoded into the frame");
    require(alternate_path != pcm, "digipeater path was not encoded into the frame");
    require(pcm == transmit("N0CALL-7", "ARISS", payload), "TX is not deterministic");
    auto regenerated_options = datapump::tunnel::TransmitOptions{};
    regenerated_options.path_repeated = true;
    regenerated_options.opening_flags = 2;
    regenerated_options.closing_flags = 5;
    const auto regenerated = transmit("DP0SNX", "ARISS", payload, regenerated_options);
    require(regenerated != transmit("DP0SNX", "ARISS", payload),
            "simulated regenerated frame did not honor repeated-path/flag options");
    require(regenerated.size() < transmit("DP0SNX", "ARISS", payload).size(),
            "simulated short flag padding did not change frame duration");
    regenerated_options.opening_flags = 45;
    regenerated_options.closing_flags = 3;
    // Keep the repeated-path bit identical. It changes the FCS, which
    // can change the number of stuffed bits independently of audio phase.
    const auto unshifted=transmit("DP0SNX","ARISS",payload,regenerated_options);
    constexpr double initial_phase=.37;
    regenerated_options.initial_phase=initial_phase;
    const auto phased=transmit("DP0SNX","ARISS",payload,regenerated_options);
    require(phased.size()==unshifted.size(),
            "simulated initial phase changed frame duration");
    // The first opening flag starts with a zero bit, taking NRZI from mark
    // to space. The phase shift applies to the whole generated waveform.
    for(std::size_t i=0;i<40;++i) {
        const float expected_phase=.7f*static_cast<float>(std::sin(initial_phase+
            2*std::numbers::pi*2200*i/48000.));
        require(std::abs(phased[i]-expected_phase)<1e-6f,
                "simulated regenerated frame ignored initial phase");
    }
    auto phase_ignored=regenerated_options;
    phase_ignored.path_repeated=false;
    require(transmit("N0CALL-7","ARISS",payload,phase_ignored)==pcm,
            "simulated phase changed a local uplink");
    auto bad_phase=regenerated_options;
    bad_phase.initial_phase=std::numeric_limits<double>::infinity();
    rejects([&] { (void)transmit("DP0SNX","ARISS",payload,bad_phase); },
            "non-finite simulated initial phase accepted");
    bad_phase.initial_phase=-.01;
    rejects([&] { (void)transmit("DP0SNX","ARISS",payload,bad_phase); },
            "negative simulated initial phase accepted");
    bad_phase.initial_phase=2*std::numbers::pi;
    rejects([&] { (void)transmit("DP0SNX","ARISS",payload,bad_phase); },
            "out-of-range simulated initial phase accepted");

    rejects([&] { (void)transmit("n0call", "ARISS", payload); }, "lowercase source callsign accepted");
    rejects([&] { (void)transmit("N0CALL-16", "ARISS", payload); }, "out-of-range SSID accepted");
    rejects([&] { (void)transmit("N0CALL", "WIDE1-1", payload); }, "unsupported path accepted");
    rejects([&] { (void)transmit("N0CALL", "ARISS", std::span<const std::uint8_t>{}); }, "empty payload accepted");
    const std::array<std::uint8_t, 1> binary{0x80};
    rejects([&] { (void)transmit("N0CALL", "ARISS", binary); }, "non-printable payload accepted");
    auto invalid_options = datapump::tunnel::TransmitOptions{};
    invalid_options.opening_flags = 0;
    rejects([&] { (void)transmit("N0CALL", "ARISS", payload, invalid_options); }, "zero opening flags accepted");
    std::array<std::uint8_t, 257> too_long{};
    too_long.fill('A');
    rejects([&] { (void)transmit("N0CALL", "ARISS", too_long); }, "oversized APRS information field accepted");

    std::cout << "Tunnel TX checks passed\n";
}
