#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/stream_codec.hpp"
#include "fast_ofdm_test_pulse.hpp"
#include "fast_test_key.hpp"
#include "../src/fast/acoustic_ofdm.hpp"
#include "../src/fast/fsk_schedule.hpp"
#include "../src/fast/fsk_parallel.hpp"
#include "../src/fast/moving_ofdm_schedule.hpp"
#include "../src/fast/line_code.hpp"
#include "../src/fast/single_carrier_waveform.hpp"
#include "../src/fast/sync_keystream.hpp"
#include "../src/fast/tape_mark.hpp"
#include "../src/search_fft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <stop_token>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace datapump::fast;
using detail::WaveformContext;
using detail::WaveformDomain;
using detail::WireNonce;
using Scalar = std::complex<double>;
namespace fft = datapump::modem::detail::search_fft;

constexpr std::uint64_t first_epoch=0xd015581fea36b2c4ULL;
constexpr std::uint64_t next_epoch=0xdd53b48f415ddae3ULL;
constexpr WireNonce first_nonce{0x66,0x72,0x11,0x9f,0x72,0x80,0x7d,0x27,
    0x4f,0x3a,0x42,0xdb,0x18,0x3a,0x39,0xe4};
constexpr WireNonce next_nonce{0x9e,0xf8,0xd4,0x43,0xf2,0x62,0xb2,0x84,
    0x0b,0xdf,0x22,0x92,0x31,0x10,0xab,0xff};
using Interval=std::array<std::uint8_t,physical_interval_bits>;

void require(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}

auto labels(const WaveformContext& context,WaveformDomain domain,std::uint64_t ordinal,
            std::uint64_t first) {
    std::array<unsigned,32> result{};
    for(std::size_t i=0;i<result.size();++i)result[i]=context.label(domain,ordinal,first+i,22);
    return result;
}

void address_separation() {
    const auto profile=resolve_snr_preset(Channel::acoustic_short,22.).profile;
    const WaveformSettings settings{fast_test::sequence_key(),first_epoch};
    const auto tx=detail::transmit_waveform(profile,settings);
    const auto rx=detail::receive_waveforms(profile,settings,35.);
    require(rx.size()==1&&tx.epoch()==first_epoch&&rx.front().epoch()==tx.epoch(),
        "An explicit epoch changed with acquisition position");
    const auto capture=std::make_shared<std::atomic<double>>(1700000010.25);
    const WaveformSettings live{settings.key,{},capture};
    const auto slot=detail::receive_waveforms(profile,live,10.);
    require(slot.size()==3&&slot[0].epoch()==1700000000&&slot[1].epoch()==1699999999&&slot[2].epoch()==1700000001,
        "Live acquisition did not search only the centered two-second span");
    const auto reference=labels(tx,WaveformDomain::data,15,504);
    require(reference==labels(rx.front(),WaveformDomain::data,15,504),
        "Separate TX/RX contexts disagree across the AES page boundary");
    const std::array alternatives{
        WaveformDomain::opening,WaveformDomain::timing,WaveformDomain::frame,
        WaveformDomain::terminal,WaveformDomain::data,WaveformDomain::fill,WaveformDomain::nonce};
    std::array<decltype(labels(tx,WaveformDomain::data,15,504)),alternatives.size()> domains{};
    for(std::size_t role=0;role<alternatives.size();++role) {
        domains[role]=labels(tx,alternatives[role],15,504);
        for(std::size_t other=0;other<role;++other)
            require(domains[role]!=domains[other],"Two physical symbol roles share one AES stream");
    }
    require(reference!=labels(tx,WaveformDomain::data,16,504),"Two physical ordinals share a stream");
    require(reference!=labels(tx,WaveformDomain::data,15,505),"Adjacent labels share a stream");
    require(reference!=labels(tx,WaveformDomain::data,15,1016),"Adjacent AES pages repeat");
    const auto other_epoch=WaveformContext(profile,settings,next_epoch);
    const auto other_key=WaveformContext(profile,{fast_test::sequence_key(4),first_epoch},first_epoch);
    const auto public_context=WaveformContext(profile,{},first_epoch);
    const auto other_profile=WaveformContext(resolve_snr_preset(Channel::acoustic,25.).profile,settings,first_epoch);
    auto reserved_profile=profile;
    reserved_profile.generous_preamble=true;
    const auto reserved_context=WaveformContext(reserved_profile,settings,first_epoch);
    for(const auto* context:{&other_epoch,&other_key,&public_context,&other_profile,&reserved_context})
        require(reference!=labels(*context,WaveformDomain::data,15,504),
            "The physical mask ignored its epoch, key, or profile domain");
    const auto post_start=labels(tx.with_nonce(first_nonce),WaveformDomain::data,15,504);
    require(post_start!=reference&&post_start!=labels(tx.with_nonce(next_nonce),WaveformDomain::data,15,504)&&
        post_start==labels(rx.front().with_nonce(first_nonce),WaveformDomain::data,15,504),
        "The post-acquisition mask ignored the fresh nonce or disagrees between peers");
    // Nonsequential replay also exercises cache replacement by other contexts.
    for(std::size_t i=reference.size();i>0;--i) {
        const auto address=503+i;
        require(tx.label(WaveformDomain::data,15,address,22)==reference[i-1],
            "The already-addressed AES output changed with access order");
        require(tx.label(WaveformDomain::data,15,address,2)==(reference[i-1]&3U),
            "A two-bit label is not bounded to its four constellation points");
    }
}

void tape_marks_do_not_change_ciphertext() {
    constexpr std::uint64_t early=1577836951,late=1767225600;
    const auto short_qam=resolve_snr_preset(Channel::acoustic_short,-6).profile;
    const auto wide_ofdm=resolve_snr_preset(Channel::acoustic_short,22).profile;
    const auto cable_tested=resolve_snr_preset(Channel::wire,default_expected_snr(Channel::wire));
    const auto cable_generous=resolve_generous_snr_preset(cable_tested,40.,0,{}).profile;
    auto fsk=capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(fsk,fsk_modes().front().id);
    const auto key=fast_test::sequence_key();
    for(const auto& profile:{short_qam,wide_ofdm,fsk,cable_apsk_profile(),cable_generous}) {
        const auto length=tape_mark_samples(profile);
        const auto ordinary=[&](bool marked,std::uint64_t epoch) {
            const auto intervals=cycle_intervals(profile);
            std::size_t sent=0;
            Transmitter tx(profile,[&](auto bits){
                if(sent==intervals)return false;
                std::ranges::fill(bits,0);
                ++sent;
                return true;
            },{},{key,epoch,{},first_nonce,marked});
            std::vector<std::complex<float>> pcm((marked?length:0)+profile.sample_rate/2);
            const auto written=tx.read_analytic(pcm);
            require(written==pcm.size(),"Tape mark did not preserve the ordinary waveform length");
            return pcm;
        };
        const auto first=ordinary(true,early),second=ordinary(true,late);
        require(std::ranges::equal(std::span(first).subspan(length),ordinary(false,early))&&
            std::ranges::equal(std::span(second).subspan(length),ordinary(false,late)),
            "Marked mode changed the ordinary ciphertext symbols after the public mark");
        require(!std::ranges::equal(std::span(first).subspan(length),std::span(second).subspan(length)),
            "Different tape timestamps reused an ordinary opening waveform");
    }
    const auto bits=detail::tape_mark::timestamp_bits(early,32);
    std::vector<float> soft(bits.size());
    std::ranges::transform(bits,soft.begin(),[](auto bit){return bit?1.F:-1.F;});
    for(unsigned byte=0;byte<8;++byte)soft[byte*8]*=-1;
    require(detail::tape_mark::timestamp_from_soft(soft)==early,"Tape timestamp failed error correction");
    std::ranges::fill(soft,0.F);
    require(!detail::tape_mark::timestamp_from_soft(soft),"An empty tape timestamp observation was accepted");
}

void nonce_word() {
    const auto coded=detail::encode_waveform_nonce(first_nonce);
    std::array<float,detail::waveform_nonce_bits> soft{};
    std::ranges::transform(coded,soft.begin(),[](auto bit) {return bit?4.F:-4.F;});
    for(std::size_t i=0;i<20;++i)soft[i*8]=-soft[i*8];
    require(detail::decode_waveform_nonce(soft)==first_nonce,"Fixed nonce code lost correctable unknown errors");
    // Thirty-four low-confidence, one-bit errors exceed the ordinary RS
    // unknown-error limit of twenty bytes. Their weak bit metrics identify
    // the affected bytes, so bounded GMD can mark a subset as erasures while
    // leaving enough parity to correct the remaining errors.
    std::ranges::transform(coded,soft.begin(),[](auto bit) {return bit?4.F:-4.F;});
    for(std::size_t byte=0;byte<34;++byte) {
        const auto bit=byte*8;
        soft[bit]=coded[bit]?-.05F:.05F;
    }
    require(!detail::decode_waveform_nonce(soft),
        "Ordinary waveform nonce decoder exceeded its RS error budget");
    std::stop_source running;
    require(detail::decode_waveform_nonce_gmd(soft,running.get_token())==first_nonce,
        "Soft-confidence GMD did not recover the nonce beyond the ordinary RS error budget");
    std::stop_source cancelled;
    cancelled.request_stop();
    require(!detail::decode_waveform_nonce_gmd(soft,cancelled.get_token()),
        "Cancelled nonce GMD continued decoding");
    std::ranges::transform(coded,soft.begin(),[](auto bit) {return bit?4.F:-4.F;});
    std::fill_n(soft.begin(),8,0.F);
    for(std::size_t byte=1;byte<40;++byte) {
        const auto bit=byte*8;
        soft[bit]=coded[bit]?-.05F:.05F;
    }
    require(detail::decode_waveform_nonce_gmd(soft,running.get_token())==first_nonce,
        "One observed erasure prevented GMD from reaching the full 40-byte erasure budget");
    std::ranges::transform(coded,soft.begin(),[](auto bit) {return bit?4.F:-4.F;});
    std::fill_n(soft.begin(),40*8,0.F);
    require(detail::decode_waveform_nonce(soft)==first_nonce,"Fixed nonce code lost correctable erasures");
    // A valid RS word with the wrong checksum must not select a context.
    const auto bad=datapump::fec::rs_encode(datapump::Bytes(20),40);
    for(std::size_t i=0;i<soft.size();++i)soft[i]=(bad[i/8]>>(7-i%8))&1U?4.F:-4.F;
    require(!detail::decode_waveform_nonce(soft),"Invalid nonce credential survived its checksum");
    require(!detail::decode_waveform_nonce_gmd(soft,running.get_token()),
        "Extended GMD accepted an invalid nonce credential");
    require(!detail::decode_waveform_nonce(std::span(soft).first(soft.size()-1)),
        "Truncated nonce was treated as complete");

    std::array<std::uint8_t,detail::extended_waveform_nonce_bits> long_word{};
    std::array<float,long_word.size()> long_soft{};
    detail::encode_waveform_nonce(first_nonce,long_word);
    std::ranges::transform(long_word,long_soft.begin(),[](auto bit) {return bit?4.F:-4.F;});
    for(std::size_t byte=0;byte<30;++byte)long_soft[byte*8]=-long_soft[byte*8];
    require(detail::decode_waveform_nonce(long_soft)==first_nonce,
        "Long nonce code lost its 30-byte unknown-error correction budget");
    std::ranges::transform(long_word,long_soft.begin(),[](auto bit) {return bit?4.F:-4.F;});
    std::fill_n(long_soft.begin(),8,0.F);
    for(std::size_t byte=1;byte<60;++byte) {
        const auto bit=byte*8;
        long_soft[bit]=long_word[bit]?-.05F:.05F;
    }
    require(detail::decode_waveform_nonce_gmd(long_soft,running.get_token())==first_nonce,
        "Extended GMD did not reach the long code's 60-byte erasure budget");
}

Interval coded_interval(const Profile& p) {
    // Pass deliberately redundant, actual line-coded symbols into the PHY.
    std::vector<std::uint8_t> data(detail::line_input_bits(p));
    for(std::size_t i=0;i<data.size();++i)data[i]=static_cast<std::uint8_t>((i/5+i/17)%2);
    Interval bits{};
    detail::encode_line_interval(p,data,bits);
    const auto width=modulation_bits_per_symbol(p);
    require(std::equal(bits.begin(),bits.begin()+width,bits.begin()+width),
        "Fixture bypassed the line code's repeated-label rule");
    return bits;
}

unsigned data_label(const Interval& bits,std::size_t offset,unsigned width) {
    unsigned label=0;
    for(unsigned i=0;i<width;++i)label=(label<<1)|(offset+i<bits.size()?bits[offset+i]:0U);
    return label;
}

void check_single_carrier_mapping(Profile profile,const Interval& bits,const WaveformSettings& settings,
                                  std::vector<unsigned>& transmitted) {
    const auto context=detail::transmit_waveform(profile,settings).with_nonce(*settings.nonce);
    const auto width=modulation_bits_per_symbol(profile);
    const bool fsk_mode=profile.modulation==ModulationFamily::fsk;
    // A pair of equal intervals ensures the ordinal matters even when DATA is identical.
    constexpr std::size_t intervals=2;
    std::size_t supplied=0;
    std::vector<std::complex<float>> points;
    Transmitter tx(profile,[&](std::span<std::uint8_t> out) {
        if(supplied==intervals)return false;
        ++supplied;
        std::ranges::copy(bits,out.begin());
        return true;
    },[&](auto point) {points.push_back(point);},settings);
    std::array<float,4096> chunk{};
    while(tx.read(chunk)) {}
    require(tx.samples_generated()==transmission_samples(profile,intervals),
        "Single-carrier length changed its fixed symbol schedule");
    const auto per_interval=(physical_interval_bits+width-1)/width;
    require(points.size()==intervals*per_interval,"DATA observer changed its fixed interval geometry");
    for(std::size_t index=0;index<points.size();++index) {
        const auto label_index=index%per_interval;
        const auto masking=context.label(WaveformDomain::data,index/per_interval,label_index,width);
        const auto expected=data_label(bits,label_index*width,width)^masking;
        Scalar point;
        if(fsk_mode)point={2.*fsk::label_to_tone(expected)/(profile.fsk_tones-1)-1.,0.};
        else point=detail::single_carrier_point(profile.constellation,expected,cable_apsk_shape(profile));
        require(std::abs(static_cast<Scalar>(points[index])-point)<1e-6,
            "Emitted DATA is not the post-line-coding ciphertext constellation point");
        transmitted.push_back(expected);
    }
    require(!std::equal(transmitted.begin(),transmitted.begin()+per_interval,transmitted.begin()+per_interval),
        "Identical pre-mask intervals repeat their on-air DATA");
}

void single_carrier_mapping() {
    bool rejected_label=false;
    try {(void)detail::single_carrier_point(cable_apsk_order,cable_apsk_order);}
    catch(const std::out_of_range&) {rejected_label=true;}
    require(rejected_label,"Fast cable APSK accepted an out-of-range label");
    auto qam=profile(Channel::wire);
    // Six bits exercises the partial final label of each 2048-bit interval.
    qam.constellation=64;
    qam.line_code=LineCode::arbitrary;
    auto fsk4=profile(Channel::acoustic_short);
    apply_fsk_mode(fsk4,fsk_modes().front().id);
    const auto tested=resolve_snr_preset(Channel::wire,default_expected_snr(Channel::wire));
    const auto generous40=resolve_generous_snr_preset(tested,40.,0,{}).profile;
    const auto generous50=resolve_generous_snr_preset(tested,50.,0,{}).profile;
    const auto generous60=resolve_generous_snr_preset(tested,60.,0,{}).profile;
    ChannelAssumptions hf_typical;
    hf_typical.doppler_hz=.5;
    hf_typical.delay_ms=1.;
    const auto tested_room=resolve_snr_preset(Channel::acoustic,default_expected_snr(Channel::acoustic),hf_typical);
    const auto compact_room=resolve_generous_snr_preset(tested_room,0.,generous_additional_loss(Channel::acoustic,0.),
        hf_typical).profile;
    require(detail::single_carrier_nonce_bits(compact_room)==detail::extended_waveform_nonce_bits,
        "Weak compact Bulk waveform lost the extended nonce");
    auto old_opening=compact_room;
    old_opening.extended_single_carrier_nonce=false;
    require(profile_id(old_opening)!=profile_id(compact_room)&&preamble_symbols(old_opening)<preamble_symbols(compact_room),
        "Extended nonce is missing from the fixed opening length or waveform identity");
    require(uses_cable_apsk(generous40)&&modulation_bits_per_symbol(generous40)==13,
        "Cable waveform fixture lost its odd-width APSK schedule");
    for(auto p:{qam,fsk4,cable_apsk_profile(),tested.profile,generous40,generous50,generous60,compact_room}) {
        p.line_code=LineCode::arbitrary;
        const auto bits=coded_interval(p);
        const auto key=fast_test::sequence_key();
        std::vector<unsigned> one,two;
        check_single_carrier_mapping(p,bits,{key,first_epoch,{},first_nonce},one);
        check_single_carrier_mapping(p,bits,{key,next_epoch,{},next_nonce},two);
        require(one!=two,"Equal single-carrier sources emitted the same DATA in different epochs");
    }

    const auto wire_tested=resolve_snr_preset(Channel::wire,62.);
    for(const auto expected:{40.,50.,60.}) {
        const auto dense=resolve_generous_snr_preset(wire_tested,expected,0,{}).profile;
        const auto width=modulation_bits_per_symbol(dense);
        require(!dense.acoustic_ofdm&&detail::line_input_bits(dense)==(physical_interval_bits/width-2)*width,
                "Fixture must exercise the full-interval cable line blocks");
        const auto coded=coded_interval(dense);
        std::array<float,physical_interval_bits> soft{};
        std::ranges::transform(coded,soft.begin(),[](auto bit){return bit?4.F:-4.F;});
        std::vector<float> decoded(detail::line_input_bits(dense));
        detail::decode_line_interval(dense,soft,decoded);
        for(std::size_t i=0;i<decoded.size();++i)
            require((decoded[i]>0)==bool((i/5+i/17)%2),"Full cable line block did not recover the coded bits");
        std::vector<unsigned> labels;
        check_single_carrier_mapping(dense,coded,{fast_test::sequence_key(),first_epoch,{},first_nonce},labels);
    }
    auto protected_wire=wire_tested.profile;
    protected_wire.burst_data_cycles=32;
    StreamEncoder encoder(protected_wire,std::nullopt,byte_source(datapump::Bytes{7,19,23}));
    std::array<std::uint8_t,physical_interval_bits> parity{};
    std::size_t intervals=0;
    while(encoder.next_interval(parity))++intervals;
    require(intervals==(2+protected_wire.burst_parity_cycles)*cycle_intervals(protected_wire)&&
            protected_wire.burst_parity_cycles,"Wire waveform test fixture did not produce a repair interval");
    std::vector<unsigned> labels;
    check_single_carrier_mapping(protected_wire,parity,
        {fast_test::sequence_key(),first_epoch,{},first_nonce},labels);
}

double out_of_band_fraction(std::span<const std::complex<float>> signal,double rate,double low,double high) {
    constexpr std::size_t n=16384;
    std::vector<Scalar> bins(n);
    fft::DoublePlan plan(n);
    double outside=0.,total=0.;
    // An unaligned window includes joins between independently addressed tiles.
    for(std::size_t start=197;start<48000;start+=4093) {
        for(std::size_t i=0;i<n;++i) {
            const auto taper=.5-.5*std::cos(2*std::numbers::pi*i/n);
            bins[i]=taper*signal[start+i].real();
        }
        fft::fft(bins,false,plan);
        for(std::size_t k=0;k<=n/2;++k) {
            const auto power=std::norm(bins[k]);
            total+=power;
            const auto frequency=k*rate/n;
            if(frequency<low-250.||frequency>high+250.)outside+=power;
        }
    }
    return outside/total;
}

std::vector<float> verify_ofdm(const Profile& p,const Interval& bits,const WaveformSettings& settings,
                              std::size_t intervals) {
    const auto opening_context=detail::transmit_waveform(p,settings);
    const auto context=opening_context.with_nonce(*settings.nonce);
    const auto reader=[&bits,intervals,supplied=std::size_t{}](std::span<std::uint8_t> out) mutable {
        if(supplied==intervals)return false;
        ++supplied;
        std::ranges::copy(bits,out.begin());
        return true;
    };
    Transmitter tx(p,reader,{},settings), analytic_tx(p,reader,{},settings);
    const std::size_t n=p.ofdm_fft_size;
    const auto count=cycle_intervals(p);
    const auto cycle_bits=count*physical_interval_bits;
    const auto preamble=preamble_symbols(p);
    const auto width=modulation_bits_per_symbol(p);
    const auto first=static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*n/p.sample_rate));
    const auto last=static_cast<std::size_t>(std::floor(p.ofdm_high_hz*n/p.sample_rate));
    const auto active=last-first+1;
    // The addressed pilot grid keeps room for 128 held-out and 128 fitting
    // tones. Smaller OFDM profiles consequently use denser spacing.
    const auto stride=std::max<std::size_t>(2,std::min<std::size_t>(p.ofdm_pilot_stride,active/258));
    const bool staggered_comb=p.channel==Channel::wire||(p.channel==Channel::ssb&&!p.ofdm_long_delay);
    std::vector<bool> stationary_timing(n);
    if(staggered_comb) {
        std::size_t pair=0;
        for(auto track=first;track<=last;track+=2*stride,++pair) {
            stationary_timing[track]=true;
            if(track+stride<=last)
                stationary_timing[std::min(track+stride+pair%stride,last)]=true;
        }
    }
    const auto is_data_bin=[&](std::size_t bin) {
        // Long-delay verification stays on bins that are 1 modulo 4
        // even when the fitting comb leaves more of the lattice for DATA.
        if(p.ofdm_long_delay)return bin%p.ofdm_pilot_stride!=0&&bin%4!=1;
        return staggered_comb?!stationary_timing[bin]:(bin-first)%stride!=0;
    };
    std::vector<std::size_t> data_bins;
    for(auto bin=first;bin<=last;++bin)if(is_data_bin(bin))data_bins.push_back(bin);
    const auto bits_per_block=data_bins.size()*width;
    std::array<std::uint8_t,detail::extended_waveform_nonce_bits> nonce_storage;
    const bool stationary_diversity=!p.ofdm_long_delay&&(staggered_comb||
        ((p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)&&p.constellation==4));
    const bool split_nonce=p.ofdm_long_delay&&p.channel==Channel::ssb;
    const bool shorter_ssb=split_nonce&&n==8192;
    const auto minimum_data=active/2;
    const auto long_nonce_labels=(detail::extended_waveform_nonce_bits+width-1)/width;
    const bool extended_nonce=split_nonce||(p.ofdm_interleaved?
        minimum_data*width>=detail::extended_waveform_nonce_bits:
        stationary_diversity&&minimum_data>=long_nonce_labels+2*acoustic_ofdm::short_marker_tones);
    auto nonce_bits=std::span(nonce_storage).first(extended_nonce?
        detail::extended_waveform_nonce_bits:detail::waveform_nonce_bits);
    detail::encode_waveform_nonce(*settings.nonce,nonce_bits);
    const auto nonce_labels=(nonce_bits.size()+width-1)/width;
    const auto nonce_parts=shorter_ssb?4:(split_nonce?2:1);
    const auto labels_per_tile=nonce_labels/nonce_parts;
    const auto nonce_observations=stationary_diversity&&extended_nonce?
        std::max<std::size_t>(1,std::min<std::size_t>(8,data_bins.size()/(2*nonce_labels))):1;
    const std::size_t nominal_nonce_tiles=shorter_ssb?12:(p.ofdm_long_delay?6:1);
    const auto training_samples=static_cast<std::size_t>(minimum_preamble_seconds(p))*p.sample_rate;
    const auto minimum_tiles=(training_samples+n-1)/n;
    const auto minimum_training=uses_fast_acoustic_opening(p)?minimum_tiles-nominal_nonce_tiles:minimum_tiles;
    const auto baseline=std::max<std::size_t>(p.ofdm_training_blocks,minimum_training)+nominal_nonce_tiles;
    const auto nonce_tiles=nominal_nonce_tiles+(uses_fast_acoustic_opening(p)?preamble-baseline:0);
    const auto nonce_start=preamble-nonce_tiles;
    std::vector<std::vector<std::optional<std::size_t>>> nonce_positions(
        nonce_tiles,std::vector<std::optional<std::size_t>>(n));
    for(std::size_t tile=0;tile<nonce_tiles;++tile) {
        auto nonce_bins=data_bins;
        // Rotate a fresh bank so rounding an earlier offset cannot shift a
        // later observation. The known opening context lasts through this bank.
        const auto step=tile<nominal_nonce_tiles?2*tile:2*(tile-nominal_nonce_tiles)+1;
        const auto rotation=step*nonce_bins.size()/(2*nominal_nonce_tiles);
        std::rotate(nonce_bins.begin(),nonce_bins.begin()+rotation,nonce_bins.end());
        auto& positions=nonce_positions[tile];
        for(std::size_t observation=0;observation<labels_per_tile*nonce_observations;++observation) {
            const auto bin=nonce_bins[observation*nonce_bins.size()/(labels_per_tile*nonce_observations)];
            require(!positions[bin],"OFDM nonce observations reused a physical bin");
            const auto part=(tile%nonce_parts)*labels_per_tile;
            positions[bin]=(part+observation%labels_per_tile)*width;
        }
    }
    if(p.ofdm_long_delay) {
        const auto fifths=p.generous_preamble?(p.channel==Channel::acoustic_short?6:7):5;
        const auto data_tones=shorter_ssb?(p.ofdm_pilot_stride==4?204U:102U):
            (split_nonce?205U:(acoustic_ofdm::matches_narrow_long_delay_band(p)?448U:747U));
        require(preamble==(baseline*fifths+4)/5&&
            data_bins.size()==data_tones&&nonce_bits.size()==detail::extended_waveform_nonce_bits,
            "Long-delay geometry lost its extended nonce or pilot lattice");
    }
    const auto wire_labels=(cycle_bits+width-1)/width;
    const std::size_t long_observations=shorter_ssb?(p.ofdm_interleaved?2:1):4;
    const auto group_width=data_bins.size()/long_observations;
    const auto blocks_per_cycle=p.ofdm_long_delay?
        (wire_labels+group_width-1)/group_width:p.ofdm_interleaved?
        (2*wire_labels+data_bins.size()-1)/data_bins.size():
        (cycle_bits+bits_per_block-1)/bits_per_block;
    const auto interleave_step=[&] {
        if(!p.ofdm_interleaved&&!shorter_ssb)return std::size_t{};
        auto step=wire_labels*618/1000;
        while(std::gcd(step,wire_labels)!=1)++step;
        return step;
    }();
    // Build a per-tile slot map independently of the production mapper.
    std::vector<std::vector<std::size_t>> data_offsets(
        blocks_per_cycle,std::vector<std::size_t>(data_bins.size(),cycle_bits));
    std::vector<std::vector<std::size_t>> observation_tiles(wire_labels);
    std::vector<std::vector<std::size_t>> observation_bins(wire_labels);
    if(p.ofdm_long_delay) {
        // Spread each label from its unshifted location into every frequency
        // group, distributing the observation times through the cycle.
        for(std::size_t serial=0;serial<wire_labels;++serial) {
            const auto label=serial*interleave_step%wire_labels;
            const auto frequency=serial%group_width;
            const auto unshifted_tile=serial/group_width;
            for(std::size_t group=0;group<long_observations;++group) {
                const auto stagger=group*blocks_per_cycle/long_observations;
                const auto tile=(unshifted_tile+blocks_per_cycle-stagger)%blocks_per_cycle;
                const auto lane=frequency+group*group_width;
                data_offsets[tile][lane]=label*width;
                observation_tiles[label].push_back(tile);
                observation_bins[label].push_back(lane);
            }
        }
    } else {
        // The other interleaved schedule distributes two observations across
        // the tiles and spreads each tile's slots over its ordered DATA bins.
        // Noninterleaved mapping retains the historical consecutive schedule.
        for(std::size_t tile=0;tile<blocks_per_cycle;++tile) {
            if(!interleave_step) {
                for(std::size_t lane=0;lane<data_bins.size();++lane) {
                    const auto bit=(tile*data_bins.size()+lane)*width;
                    if(bit<cycle_bits)data_offsets[tile][lane]=bit;
                }
                continue;
            }
            const auto slots=2*wire_labels;
            const auto tile_slots=(slots+blocks_per_cycle-1-tile)/blocks_per_cycle;
            for(std::size_t ordinal=0;ordinal<tile_slots;++ordinal) {
                const auto past_lane=((ordinal+1)*data_bins.size()+tile_slots-1)/tile_slots;
                const auto serial=ordinal*blocks_per_cycle+tile;
                const auto shift=blocks_per_cycle>1&&wire_labels%blocks_per_cycle==0?1U:0U;
                const auto unpermuted=serial<wire_labels?serial:(serial-wire_labels+shift)%wire_labels;
                const auto label=(unpermuted*interleave_step)%wire_labels;
                data_offsets[tile][past_lane-1]=label*width;
                observation_tiles[label].push_back(tile);
                observation_bins[label].push_back(past_lane-1);
            }
        }
    }
    if(p.ofdm_long_delay) {
        for(std::size_t label=0;label<wire_labels;++label) {
            auto& times=observation_tiles[label];
            auto& frequencies=observation_bins[label];
            std::ranges::sort(times);
            std::ranges::sort(frequencies);
            require(times.size()==long_observations&&frequencies.size()==long_observations&&
                std::ranges::adjacent_find(times)==times.end()&&
                std::ranges::adjacent_find(frequencies)==frequencies.end(),
                "Long-delay OFDM put its DATA observations on the same tile or frequency");
        }
    } else if(p.ofdm_interleaved) {
        for(std::size_t label=0;label<wire_labels;++label)
            require(observation_tiles[label].size()==2&&observation_tiles[label][0]!=observation_tiles[label][1],
                "Interleaved OFDM did not place both observations of each DATA label on distinct tiles");
        if(uses_short_acoustic_waveform(p)&&p.ofdm_low_hz==500.&&p.ofdm_high_hz==18000.) {
            require(data_bins.size()==2715&&wire_labels==3072&&blocks_per_cycle==3,
                "Full-band Short geometry lost its expected three-tile duplicate-observation schedule");
            auto minimum_separation=std::numeric_limits<double>::infinity();
            for(std::size_t label=0;label<wire_labels;++label) {
                const auto a=data_bins[observation_bins[label][0]];
                const auto b=data_bins[observation_bins[label][1]];
                minimum_separation=std::min(minimum_separation,
                    std::abs(static_cast<double>(a)-static_cast<double>(b))*p.sample_rate/n);
            }
            require(minimum_separation>=8736.,
                "Full-band Short paired observations lost their minimum frequency separation");
        }
    }
    const auto cycles=intervals/count;
    const auto tiles=preamble+cycles*(blocks_per_cycle+1);
    const auto scale=2*p.amplitude*n/(4.5*std::sqrt(2.*active));
    std::vector<std::complex<float>> raw(tiles*n),analytic(raw.size());
    std::vector<float> wave(raw.size());
    std::vector<Scalar> spectrum(n);
    fft::DoublePlan plan(n);
    for(std::size_t ordinal=0;ordinal<tiles;++ordinal) {
        std::ranges::fill(spectrum,Scalar{});
        const auto cycle_position=ordinal<preamble?0:(ordinal-preamble)%(blocks_per_cycle+1);
        auto lane=std::size_t{};
        for(std::size_t bin=first;bin<=last;++bin) {
            WaveformDomain role=WaveformDomain::opening;
            unsigned logical=0;
            if(ordinal+1==tiles)role=WaveformDomain::terminal;
            else if(ordinal>=nonce_start&&ordinal<preamble) {
                if(!is_data_bin(bin))role=WaveformDomain::timing;
                else if(const auto at=nonce_positions[ordinal-nonce_start][bin]) {
                    role=WaveformDomain::nonce;
                    for(unsigned bit=0;bit<width;++bit)
                        logical=(logical<<1)|(*at+bit<nonce_bits.size()?nonce_bits[*at+bit]:0U);
                } else role=WaveformDomain::fill;
            }
            else if(ordinal>=preamble) {
                if(cycle_position==blocks_per_cycle)role=WaveformDomain::frame;
                else if(!is_data_bin(bin))role=WaveformDomain::timing;
                else if(data_offsets[cycle_position][lane]>=cycle_bits) {
                    role=WaveformDomain::fill;
                    ++lane;
                }
                else {
                    role=WaveformDomain::data;
                    auto offset=data_offsets[cycle_position][lane++];
                    for(unsigned bit=0;bit<width;++bit,++offset)
                        logical=(logical<<1)|(offset<cycle_bits?bits[offset%bits.size()]:0U);
                }
            }
            const auto& selected=ordinal<preamble?opening_context:context;
            const auto expected=logical^selected.label(role,ordinal,bin,width);
            spectrum[bin]=detail::square_qam_point(p.constellation,expected);
        }
        fft::fft(spectrum,true,plan);
        for(std::size_t i=0;i<n;++i)raw[ordinal*n+i]=static_cast<std::complex<float>>(scale*spectrum[i]);
    }
    for(std::size_t start=0;start<wave.size();start+=727) {
        const auto part=std::span(wave).subspan(start,std::min<std::size_t>(727,wave.size()-start));
        require(tx.read(part)==part.size(),"OFDM real output ended within its fixed schedule");
    }
    for(std::size_t start=0;start<analytic.size();start+=4093) {
        const auto part=std::span(analytic).subspan(start,std::min<std::size_t>(4093,analytic.size()-start));
        require(analytic_tx.read_analytic(part)==part.size(),"OFDM analytic output ended within its fixed schedule");
    }
    std::array<float,1> more_pcm{};
    std::array<std::complex<float>,1> more_analytic{};
    require(tx.read(more_pcm)==0&&tx.finished()&&analytic_tx.read_analytic(more_analytic)==0&&analytic_tx.finished()&&
        tx.samples_generated()==transmission_samples(p,intervals)&&analytic_tx.samples_generated()==tx.samples_generated(),
        "Prefix-free OFDM emitted samples outside its fixed physical geometry");
    // Independently synthesize each addressed constellation tile, place
    // zeros on every inactive bin, and convolve the complete raw burst. This
    // checks the actual waveform at starts, joins and the cropped terminal.
    const auto low=first*p.sample_rate/static_cast<double>(n);
    const auto high=last*p.sample_rate/static_cast<double>(n);
    const auto pulse=fast_test::ofdm_reference_pulse(p.sample_rate,low,high);
    const std::span<const std::complex<float>> raw_samples(raw);
    for(std::ptrdiff_t i=0;i<static_cast<std::ptrdiff_t>(raw.size());++i) {
        const auto expected=fast_test::ofdm_reference_sample(raw_samples,i,pulse);
        require(std::abs(static_cast<Scalar>(analytic[i])-expected)<2e-6&&
            std::abs(wave[i]-expected.real())<2e-6,
            "OFDM output differs from the pulse-shaped addressed ciphertext lattice");
    }
    if(p.extended_training) {
        const auto raw_leakage=out_of_band_fraction(raw,p.sample_rate,low,high);
        require(raw_leakage>0.&&out_of_band_fraction(analytic,p.sample_rate,low,high)<.1*raw_leakage,
            "OFDM pulse did not suppress opening skirts away from the configured band");
    }
    require(!std::equal(wave.begin(),wave.begin()+n,wave.begin()+n),
        "Adjacent OFDM opening tiles repeat");
    return wave;
}

void check_ofdm_receive(const Profile& p,const Interval& expected,std::span<const float> pcm,
                        const WaveformSettings& settings,std::size_t intervals) {
    const auto feed=[](Receiver& rx,std::span<const float> samples) {
        for(std::size_t start=0;start<samples.size();start+=727)
            rx.push(samples.subspan(start,std::min<std::size_t>(727,samples.size()-start)));
    };
    std::size_t decoded=0,errors=0,erasures=0;
    std::optional<std::size_t> first_error;
    Receiver rx(p,[&](std::span<const float> soft) {
        for(std::size_t i=0;i<expected.size();++i) {
            if(expected[i]?soft[i]>0:soft[i]<0)continue;
            if(!first_error)first_error=decoded*expected.size()+i;
            if(soft[i]==0)++erasures;
            else ++errors;
        }
        ++decoded;
    },{},{},{},ReceiverInputModel::unknown,{settings.key,settings.epoch});
    feed(rx,pcm);
    require(!rx.progress().physical_complete,"A terminal without observed quiet completed");
    const std::vector<float> silence(end_silence_samples(p));
    feed(rx,silence);
    rx.finish();
    if(!rx.progress().acquired||!rx.progress().physical_complete||decoded!=intervals||errors||erasures) {
        std::cerr<<"Acquired "<<rx.progress().acquired<<", quiet completed "<<rx.progress().physical_complete
                 <<", received intervals "<<decoded<<" of "<<intervals<<", bit errors "<<errors
                 <<", erasures "<<erasures;
        if(first_error)std::cerr<<", first affected bit "<<*first_error;
        std::cerr<<'\n';
        throw std::runtime_error("Matched OFDM did not recover the original pre-mask wire intervals");
    }

    const auto must_reject=[&](std::span<const float> input,const WaveformSettings& context) {
        Receiver reject(p,[](std::span<const float>) {},{},{},{},ReceiverInputModel::unknown,context);
        feed(reject,input);
        feed(reject,silence);
        reject.finish();
        require(!reject.progress().physical_complete,"Receiver completed with a missing terminal or wrong epoch");
        return reject.progress().acquired;
    };
    const auto wrong_epoch=settings.epoch==first_epoch?next_epoch:first_epoch;
    require(!must_reject(pcm,{settings.key,wrong_epoch}),"Receiver acquired the wrong waveform epoch");
    require(must_reject(pcm.first(pcm.size()-p.ofdm_fft_size),{settings.key,settings.epoch}),
        "Missing-terminal control did not exercise an acquired receiver");
    auto no_nonce=std::vector<float>(pcm.begin(),pcm.end());
    const auto nonce_samples=(p.ofdm_long_delay?6:1)*p.ofdm_fft_size;
    const auto at=preamble_symbols(p)*p.ofdm_fft_size-nonce_samples;
    std::fill_n(no_nonce.begin()+static_cast<std::ptrdiff_t>(at),nonce_samples,0.F);
    require(!must_reject(no_nonce,{settings.key,settings.epoch}),"Receiver acquired without a valid transmitted nonce");
}

// Project selected cells into both FSK tones. This checks the actual analytic
// output, not the transmitter's symbol observer, including each physical role.
void parallel_fsk_mapping(Channel channel,unsigned observations,bool dense_ssb=false) {
    namespace bank=datapump::fast::fsk::parallel;
    static_assert(bank::leading_samples==0);
    static_assert(bank::identity_leading_samples==bank::audio_rate/4);
    auto p=capacity_profile(channel);
    apply_fsk_mode(p,dense_ssb?bank::ssb_dense_mode_id:channel==Channel::ssb?bank::ssb_mode_id:bank::mode_id);
    if(channel==Channel::acoustic)p.short_acoustic_waveform=true;
    p.fsk_observations=observations;
    const bank::Schedule schedule(p);
    const unsigned ssb_groups=dense_ssb?8:4;
    if(dense_ssb)require(schedule.groups()==8&&schedule.center(1)-schedule.center(0)==9&&
        schedule.marker_size()==32&&schedule.data_size()==64&&schedule.nonce_size()==80,
        "Dense SSB FSK lost its shared carrier or framing geometry");
    const auto bits=coded_interval(p);
    const WaveformSettings settings{fast_test::sequence_key(),first_epoch,{},first_nonce};
    const auto opening=detail::transmit_waveform(p,settings);
    const auto protected_context=opening.with_nonce(first_nonce);
    std::array<std::uint8_t,detail::extended_waveform_nonce_bits> nonce_memory{};
    const auto nonce=std::span(nonce_memory).first(p.channel==Channel::ssb?
        detail::extended_waveform_nonce_bits:detail::waveform_nonce_bits);
    detail::encode_waveform_nonce(first_nonce,nonce);
    auto reader=[&bits,supplied=false](std::span<std::uint8_t> out) mutable {
        if(supplied)return false;
        supplied=true;
        std::ranges::copy(bits,out.begin());
        return true;
    };
    Transmitter tx(p,reader,{},settings),pcm_tx(p,reader,{},settings);
    const auto end=schedule.first_data()+schedule.interval_size();
    const auto total=bank::leading_samples+(end+schedule.marker_size())*bank::cell_samples;
    std::vector<std::complex<float>> signal(total);
    std::vector<float> pcm(total);
    for(std::size_t at=0;at<total;) {
        const auto n=tx.read_analytic(std::span(signal).subspan(at,std::min<std::size_t>(4093,total-at)));
        require(n>0,"Parallel FSK stopped before its terminal");
        at+=n;
    }
    for(std::size_t at=0;at<total;) {
        const auto n=pcm_tx.read(std::span(pcm).subspan(at,std::min<std::size_t>(4093,total-at)));
        require(n>0,"Parallel FSK PCM stopped before its terminal");
        at+=n;
    }
    std::array<std::complex<float>,1> extra{};
    require(tx.read_analytic(extra)==0&&tx.finished(),"Parallel FSK emitted after the terminal");
    const std::array<std::size_t,11> cells{0,bank::training_cells-1,bank::training_cells,
        bank::training_cells+schedule.nonce_size()-1,schedule.first_data(),
        schedule.first_data()+schedule.marker_size()-1,schedule.first_data()+schedule.marker_size(),
        schedule.first_data()+schedule.cadence_size()-1,schedule.first_data()+schedule.cadence_size(),
        end,end+schedule.marker_size()-1};
    for(const auto cell:cells) {
        WaveformDomain domain=WaveformDomain::timing;
        const auto offset=cell>=schedule.first_data()?cell-schedule.first_data():0;
        if(cell>=end)domain=WaveformDomain::terminal;
        else if(cell<bank::training_cells)domain=WaveformDomain::opening;
        else if(cell<schedule.first_data())domain=WaveformDomain::nonce;
        else if(offset%schedule.cadence_size()>=schedule.marker_size())domain=WaveformDomain::data;
        const auto& context=cell<schedule.first_data()?opening:protected_context;
        for(unsigned lane=0;lane<schedule.groups();++lane) {
            unsigned expected=context.label(domain,cell,lane,1);
            if(domain==WaveformDomain::nonce) {
                auto within=cell-bank::training_cells;
                const auto bit=[&] {
                    if(channel==Channel::ssb)return (within/8*ssb_groups+lane)*8+within%8;
                    const auto logical_lane=(lane+15*(within/16))%32;
                    within%=16;
                    const auto byte=within/8;
                    return byte==1&&logical_lane%8==7?nonce.size():
                        (2*logical_lane-logical_lane/8+byte)*8+within%8;
                }();
                if(bit<nonce.size())expected^=nonce[bit];
            } else if(domain==WaveformDomain::data) {
                const auto slot=offset/schedule.cadence_size()*schedule.data_size()+
                    offset%schedule.cadence_size()-schedule.marker_size();
                const auto pair=slot/2;
                const auto logical_lane=channel==Channel::ssb?(lane+pair)%ssb_groups:
                    (lane+15*(slot/(physical_interval_bits/32)))%32;
                const auto bit=(pair*2*schedule.groups()+2*logical_lane+slot%2+1)%physical_interval_bits;
                expected^=bits[bit];
            }
            std::array<Scalar,2> projection{};
            for(unsigned label=0;label<2;++label) {
                const auto step=std::polar(1.,-2.*std::numbers::pi*schedule.tone(lane,label)/bank::observation_samples);
                Scalar phase{1.,0.};
                const auto start=bank::leading_samples+cell*bank::cell_samples+bank::observation_samples/2;
                for(std::size_t i=0;i<bank::observation_samples;++i) {
                    require(std::abs(pcm[start+i]-signal[start+i].real())<1.e-7F,
                        "Parallel FSK analytic and PCM outputs differ");
                    projection[label]+=static_cast<Scalar>(signal[start+i])*phase;
                    phase*=step;
                }
            }
            require(std::abs(projection[expected])>1.&&
                std::abs(projection[expected^1])<1.e-5*std::abs(projection[expected]),
                "Parallel FSK emitted a tone other than its addressed ciphertext label");
        }
    }
}

void moving_ofdm_mapping(Channel channel,bool reserve=false) {
    using Schedule=acoustic_ofdm::MovingOfdmSchedule;
    auto p=capacity_profile(channel);
    p.constellation=4;
    p.code_rate=CodeRate::half;
    p.interleave_depth=channel==Channel::acoustic_short?4:1;
    if(channel==Channel::acoustic_short)p.ldpc_frame_bits=1944;
    p.ofdm_fft_size=Schedule::samples_per_tile;
    p.ofdm_receiver_memory_samples=Schedule::delay_support;
    p.ofdm_pilot_stride=2;
    p.ofdm_low_hz=500.;
    p.ofdm_high_hz=18000.;
    const auto count=cycle_intervals(p),cycle_bits=count*physical_interval_bits;
    const auto baseline=Schedule(p,cycle_bits).preamble_tiles();
    p.generous_preamble=reserve;
    const Schedule schedule(p,cycle_bits);
    const auto preamble=schedule.preamble_tiles(),cycle=schedule.cycle_tiles();
    const auto fifths=reserve?(channel==Channel::acoustic_short?6:7):5;
    require(preamble==Schedule::cadence*((baseline/Schedule::cadence*fifths+4)/5),
        "Moving OFDM reserve shifted the DATA cadence or missed the extended duration");
    const auto total=preamble+cycle+Schedule::terminal_tiles;
    const auto bits=coded_interval(p);
    const WaveformSettings settings{fast_test::sequence_key(),first_epoch,{},first_nonce};
    const auto opening=detail::transmit_waveform(p,settings);
    const auto protected_context=opening.with_nonce(first_nonce);
    std::array<std::uint8_t,detail::extended_waveform_nonce_bits> nonce{};
    detail::encode_waveform_nonce(first_nonce,nonce);
    auto reader=[&bits,count,supplied=std::size_t{}](std::span<std::uint8_t> out) mutable {
        if(supplied==count)return false;
        ++supplied;
        std::ranges::copy(bits,out.begin());
        return true;
    };
    Transmitter tx(p,reader,{},settings),pcm_tx(p,reader,{},settings);
    std::vector<std::complex<float>> signal(total*Schedule::samples_per_tile);
    std::vector<float> pcm(signal.size());
    for(std::size_t at=0;at<signal.size();) {
        const auto n=tx.read_analytic(std::span(signal).subspan(at,std::min<std::size_t>(4093,signal.size()-at)));
        require(n>0,"Moving OFDM stopped before its terminal");
        at+=n;
    }
    for(std::size_t at=0;at<pcm.size();) {
        const auto n=pcm_tx.read(std::span(pcm).subspan(at,std::min<std::size_t>(4093,pcm.size()-at)));
        require(n>0,"Moving OFDM PCM stopped before its terminal");
        at+=n;
    }
    std::array<std::complex<float>,1> extra{};
    require(tx.read_analytic(extra)==0&&tx.finished(),"Moving OFDM emitted after the terminal");
    std::vector<std::size_t> tiles{0,preamble-1,preamble,preamble+1,preamble+2,
        preamble+cycle-1,preamble+cycle,total-1};
    if(reserve)for(const auto tile:{std::size_t{1},baseline/2,schedule.bootstrap_origin(0)-1})
        tiles.push_back(tile);
    for(std::size_t bank=0;bank<3;++bank)
        for(const auto t:Schedule::nonce_tiles)tiles.push_back(schedule.bootstrap_origin(bank)+t);
    std::map<std::size_t,std::vector<std::complex<float>>> raw;
    const auto synthesize=[&](std::size_t tile) {
        if(tile>=total||raw.contains(tile))return;
        std::vector<std::complex<float>> samples(Schedule::samples_per_tile);
        const auto scale=2*p.amplitude/(4.5*std::sqrt(2.*281.));
        for(std::size_t bin=8;bin<=288;++bin) {
            const bool payload=(bin-8)%2!=0;
            WaveformDomain role=WaveformDomain::opening;
            unsigned plain=0;
            if(tile>=preamble+cycle)role=WaveformDomain::terminal;
            else if(tile>=preamble) {
                const auto position=tile-preamble;
                if(position%3==0)role=WaveformDomain::frame;
                else if(!payload)role=WaveformDomain::timing;
                else {
                    const auto bit=(position-position/3-1)*280+(bin-9);
                    if(bit>=cycle_bits)role=WaveformDomain::fill;
                    else {
                        role=WaveformDomain::data;
                        plain=(bits[bit%physical_interval_bits]<<1)|bits[(bit+1)%physical_interval_bits];
                    }
                }
            } else if(payload&&tile>=schedule.bootstrap_origin(0)) {
                const auto rel=(tile-schedule.bootstrap_origin(0))%48;
                for(std::size_t t=0;t<3;++t)if(rel==Schedule::nonce_tiles[t]) {
                    const auto bit=t*280+bin-9;
                    if(bit<nonce.size()) {
                        role=WaveformDomain::nonce;
                        plain=(nonce[bit]<<1)|nonce[bit+1];
                    }
                }
            }
            const auto& context=tile<preamble?opening:protected_context;
            const auto label=plain^context.label(role,tile,bin,2);
            auto phase=Scalar{1.,0.};
            const auto step=std::polar(1.,2.*std::numbers::pi*bin/Schedule::samples_per_tile);
            const auto point=scale*detail::square_qam_point(4,label);
            for(auto& sample:samples) {
                sample+=static_cast<std::complex<float>>(point*phase);
                phase*=step;
            }
        }
        raw.emplace(tile,std::move(samples));
    };
    for(const auto tile:tiles) {
        if(tile)synthesize(tile-1);
        synthesize(tile);
        synthesize(tile+1);
    }
    const auto pulse=fast_test::ofdm_reference_pulse(p.sample_rate,p.ofdm_low_hz,p.ofdm_high_hz);
    for(const auto tile:tiles)for(const auto offset:{1U,96U,350U,670U,767U}) {
        const auto at=static_cast<std::ptrdiff_t>(tile*Schedule::samples_per_tile+offset);
        Scalar expected{};
        for(std::ptrdiff_t j=-fast_test::ofdm_reference_radius;j<=fast_test::ofdm_reference_radius;++j) {
            const auto index=at+j;
            if(index<0||index>=static_cast<std::ptrdiff_t>(signal.size()))continue;
            const auto t=static_cast<std::size_t>(index)/Schedule::samples_per_tile;
            const auto i=static_cast<std::size_t>(index)%Schedule::samples_per_tile;
            expected+=static_cast<Scalar>(raw.at(t)[i])*pulse[j+fast_test::ofdm_reference_radius];
        }
        require(std::abs(expected-static_cast<Scalar>(signal[at]))<2.e-6,
            "Moving OFDM PCM differs from independently synthesized masked constellation symbols");
        require(std::abs(expected.real()-pcm[at])<2.e-6,
            "Moving OFDM real PCM differs from independently synthesized masked constellation symbols");
    }
}

void ofdm_mapping(bool receive) {
    const auto p=resolve_snr_preset(Channel::acoustic_short,22.).profile;
    require(p.acoustic_ofdm&&p.constellation==4&&p.ofdm_low_hz==500.&&p.ofdm_high_hz==18000.,
        "Fixture must exercise the full-band short room OFDM profile");
    require(p.ofdm_interleaved,"Short Auto did not select the time/frequency map");
    const auto bits=coded_interval(p);
    const WaveformSettings first{{},first_epoch,{},first_nonce},second{{},next_epoch,{},next_nonce};
    const auto intervals=2*cycle_intervals(p);
    const auto one=verify_ofdm(p,bits,first,intervals);
    const auto two=verify_ofdm(p,bits,second,intervals);
    auto legacy=p;
    legacy.ofdm_interleaved=false;
    const auto legacy_wave=verify_ofdm(legacy,bits,first,intervals);
    require(!std::equal(one.begin(),one.end(),legacy_wave.begin()),
        "Legacy and interleaved OFDM emitted the same DATA mapping");
    auto narrow=p;
    const auto first_bin=std::ceil(p.ofdm_low_hz*p.ofdm_fft_size/p.sample_rate);
    narrow.ofdm_high_hz=(first_bin+638.)*p.sample_rate/p.ofdm_fft_size;
    require(acoustic_ofdm::nonce_wire_bits(narrow)==detail::waveform_nonce_bits,
        "Interleaved OFDM tried the longer nonce with fewer than 320 DATA tones");
    (void)verify_ofdm(narrow,bits,first,cycle_intervals(narrow));
    narrow.ofdm_high_hz=(first_bin+639.)*p.sample_rate/p.ofdm_fft_size;
    require(acoustic_ofdm::nonce_wire_bits(narrow)==detail::extended_waveform_nonce_bits,
        "Interleaved OFDM missed the longer nonce with exactly 320 DATA tones");
    const auto split=preamble_symbols(p)*p.ofdm_fft_size;
    require(!std::equal(one.begin(),one.begin()+split,two.begin())&&
        !std::equal(one.begin()+split,one.end(),two.begin()+split),
        "Equal OFDM sources repeated their opening or payload at another epoch");
    if(receive) {
        check_ofdm_receive(p,bits,one,first,intervals);
        check_ofdm_receive(p,bits,two,second,intervals);
    }
    ChannelAssumptions spread;
    spread.delay_ms=2.;spread.doppler_hz=1.;
    const auto extended=resolve_snr_preset(Channel::acoustic_short,20.,spread).profile;
    require(extended.acoustic_ofdm&&extended.extended_training,"Fixture must exercise extended OFDM opening");
    (void)verify_ofdm(extended,coded_interval(extended),first,2*cycle_intervals(extended));
    spread.delay_ms=35.;spread.doppler_hz=.5;
    spread.spread_evolution=SpreadEvolution::gaussian;
    const auto long_delay=resolve_snr_preset(Channel::acoustic_short,22.,spread).profile;
    require(long_delay.ofdm_long_delay,"Fixture must exercise the long-delay acoustic OFDM lattice");
    const auto long_bits=coded_interval(long_delay);
    const auto long_intervals=cycle_intervals(long_delay);
    require(detail::line_input_bits(long_delay)==1960&&long_intervals==2,
        "Short long-delay OFDM lost its two-interval coding cycle");
    const auto long_pcm=verify_ofdm(long_delay,long_bits,first,long_intervals);
    if(receive)check_ofdm_receive(long_delay,long_bits,long_pcm,first,long_intervals);
    const auto ssb=resolve_snr_preset(Channel::ssb,default_expected_snr(Channel::ssb),spread).profile;
    require(ssb.ofdm_long_delay&&ssb.ofdm_fft_size==16384,"SSB needs the narrow split-nonce OFDM fixture");
    (void)verify_ofdm(ssb,coded_interval(ssb),first,cycle_intervals(ssb));

    auto shorter_ssb=ssb;
    shorter_ssb.ofdm_fft_size=8192;
    shorter_ssb.ofdm_receiver_memory_samples=1024;
    (void)verify_ofdm(shorter_ssb,coded_interval(shorter_ssb),first,cycle_intervals(shorter_ssb));
    auto single_observation_ssb=shorter_ssb;
    single_observation_ssb.ofdm_interleaved=false;
    require(profile_id(single_observation_ssb)!=profile_id(shorter_ssb),
        "Both short SSB OFDM schedules used the same profile identity");
    (void)verify_ofdm(single_observation_ssb,coded_interval(single_observation_ssb),first,
        cycle_intervals(single_observation_ssb));
    auto wider_data_ssb=single_observation_ssb;
    wider_data_ssb.ofdm_pilot_stride=4;
    require(profile_id(wider_data_ssb)!=profile_id(single_observation_ssb),
        "The different SSB OFDM pilot grids used the same profile identity");
    (void)verify_ofdm(wider_data_ssb,coded_interval(wider_data_ssb),first,cycle_intervals(wider_data_ssb));
    wider_data_ssb.constellation=64;
    wider_data_ssb.interleave_depth=2;
    (void)verify_ofdm(wider_data_ssb,coded_interval(wider_data_ssb),first,cycle_intervals(wider_data_ssb));

    const WaveformSettings private_waveform{fast_test::sequence_key(),first_epoch,{},first_nonce};
    auto ssb_stationary=profile(Channel::ssb);
    ssb_stationary.constellation=1024;
    ssb_stationary.code_rate=CodeRate::eight_ninths;
    ssb_stationary.ldpc_frame_bits=64800;
    ssb_stationary.acoustic_ofdm=true;
    ssb_stationary.ofdm_fft_size=32768;
    ssb_stationary.ofdm_receiver_memory_samples=4096;
    ssb_stationary.ofdm_pilot_stride=6;
    ssb_stationary.ofdm_low_hz=300.;
    ssb_stationary.ofdm_high_hz=2700.;
    (void)verify_ofdm(ssb_stationary,coded_interval(ssb_stationary),private_waveform,cycle_intervals(ssb_stationary));
    // Pin the cable OFDM air format separately from the Tested selection.
    // A dense alphabet also tests the padded last nonce label.
    auto wire=profile(Channel::acoustic);
    wire.channel=Channel::wire;
    wire.constellation=4096;
    wire.code_rate=CodeRate::seven_ninths;
    const auto wire_band=expected_snr_reference_band(wire.channel);
    wire.ofdm_low_hz=wire_band.lower_hz;
    wire.ofdm_high_hz=wire_band.upper_hz;
    const auto wire_intervals=cycle_intervals(wire);
    require(acoustic_ofdm::nonce_observation_count(wire)==8,"Wire lost its protected nonce diversity");
    (void)verify_ofdm(wire,coded_interval(wire),private_waveform,wire_intervals);
    auto extended_wire=wire;
    extended_wire.extended_line_blocks=true;
    require(detail::line_input_bits(wire)==1776&&detail::line_input_bits(extended_wire)==1944,
        "Extended wire line blocks changed their fixed logical widths");
    require(profile_id(wire)!=profile_id(extended_wire),
        "Distinct cable line blocks used the same waveform identity");
    (void)verify_ofdm(extended_wire,coded_interval(extended_wire),private_waveform,cycle_intervals(extended_wire));
    const auto bulk=resolve_snr_preset(Channel::acoustic,25.).profile;
    require(!uses_short_acoustic_waveform(bulk)&&bulk.acoustic_ofdm&&bulk.ofdm_fft_size==32768,
        "Fixture must exercise native full-band Bulk OFDM");
    (void)verify_ofdm(bulk,coded_interval(bulk),private_waveform,2*cycle_intervals(bulk));
    const auto bulk_spread=resolve_snr_preset(Channel::acoustic,25.,spread);
    const auto& bulk_long_delay=bulk_spread.profile;
    require(!uses_short_acoustic_waveform(bulk_long_delay)&&bulk_long_delay.ofdm_long_delay&&
        bulk_long_delay.ofdm_fft_size==8192,"Fixture must exercise native long-delay Bulk OFDM");
    (void)verify_ofdm(bulk_long_delay,coded_interval(bulk_long_delay),private_waveform,
        2*cycle_intervals(bulk_long_delay));
    const auto narrow_bulk=resolve_generous_snr_preset(bulk_spread,10.,20,spread).profile;
    require(uses_short_acoustic_waveform(narrow_bulk)&&narrow_bulk.ofdm_long_delay&&
        narrow_bulk.interleave_depth>2,"Fixture must exercise the longer narrow Bulk interleaver");
    (void)verify_ofdm(narrow_bulk,coded_interval(narrow_bulk),private_waveform,
        2*cycle_intervals(narrow_bulk));

    Transmitter empty(p,[](std::span<std::uint8_t>){return false;},{},first);
    std::array<float,1> no_source{};
    require(empty.read(no_source)==0&&empty.samples_generated()==0&&empty.finished(),
        "OFDM pulse emitted a waveform without source intervals");
}
} // namespace

int main(int argc,char** argv) {
    try {
        const std::string_view mode=argc==2?argv[1]:"all";
        require(argc<=2&&(mode=="all"||mode=="contexts"||mode=="mapping"||mode=="acoustic-projection"),"Unknown waveform check mode");
        address_separation();
        tape_marks_do_not_change_ciphertext();
        nonce_word();
        if(mode!="contexts"&&mode!="acoustic-projection") {
            single_carrier_mapping();
            ofdm_mapping(mode=="all");
        }
        if(mode!="contexts") {
            moving_ofdm_mapping(Channel::acoustic_short);
            moving_ofdm_mapping(Channel::acoustic,true);
            parallel_fsk_mapping(Channel::acoustic_short,1);
            parallel_fsk_mapping(Channel::acoustic_short,8);
            parallel_fsk_mapping(Channel::acoustic,1);
            parallel_fsk_mapping(Channel::ssb,1);
            parallel_fsk_mapping(Channel::ssb,1,true);
        }
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
