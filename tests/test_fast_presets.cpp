#include "datapump/fast/preset.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/tuning.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <source_location>
#include <stdexcept>

using namespace datapump;
using namespace datapump::fast;
namespace {
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
void check_preamble_duration(const Profile& p) {
    const auto required=minimum_preamble_seconds(p);
    const auto scaled=[&](std::size_t count) {
        const auto fifths=!p.generous_preamble?5U:p.channel==Channel::acoustic_short?6U:7U;
        return (count*fifths+4)/5;
    };
    constexpr unsigned physical_nonce_bits=480;
    if(p.modulation==ModulationFamily::fsk) {
        const auto nonce_groups=physical_nonce_bits/(modulation_bits_per_symbol(p)*16U);
        constexpr auto group=28U+16U;
        const auto baseline=750U+48U+(12U+nonce_groups)*group;
        const auto expected=baseline+((scaled(baseline)-baseline+group-1)/group)*group;
        require(preamble_symbols(p)==expected&&expected/p.symbol_rate>=required,
            "FSK acquisition changed settling, opening, training or nonce duration");
        return;
    }
    if(p.acoustic_ofdm) {
        const auto block=static_cast<std::uint64_t>(p.ofdm_fft_size);
        const auto minimum_samples=static_cast<std::uint64_t>(required)*p.sample_rate;
        const auto training=std::max<std::uint64_t>(p.ofdm_training_blocks,(minimum_samples+block-1)/block);
        const auto symbols=preamble_symbols(p);
        require(symbols==scaled(training+1),"OFDM preamble differs from fixed training plus one nonce block");
        return;
    }
    const auto bps=modulation_bits_per_symbol(p);
    const auto nonce_labels=(physical_nonce_bits+bps-1)/bps;
    const auto nonce_pilots=((nonce_labels+p.pilot_spacing_symbols-1)/p.pilot_spacing_symbols)*
        capacity_pilot_symbols;
    const std::size_t fit_symbols=p.symbol_rate==31.25?1024:2048;
    const auto training=std::max(fit_symbols,static_cast<std::size_t>(
        std::ceil(required*p.symbol_rate/sync_symbols))*sync_symbols);
    require(preamble_symbols(p)==scaled(training+sync_symbols+nonce_labels+nonce_pilots),
        "single-carrier preamble differs from fixed training, opening marker and nonce schedule");
}
auto unreserved_id(Profile p) {
    p.generous_preamble=false;
    return profile_id(p);
}
void check_single_carrier_training(const Profile& p) {
    if(p.acoustic_ofdm)return;
    require(p.modulation==ModulationFamily::fsk||p.symbol_rate>=64.||p.symbol_rate==31.25,
        "single-carrier QAM fell below its supported baud floor");
    const auto bits=std::countr_zero(p.constellation);
    const auto data=(physical_interval_bits+bits-1)/bits;
    const auto groups=(data+p.pilot_spacing_symbols-1)/p.pilot_spacing_symbols;
    const bool dense=p.channel==Channel::wire&&p.extended_line_blocks&&p.burst_data_cycles>32&&p.constellation>=4096;
    const auto pilots=dense?8:capacity_pilot_symbols;
    const bool grouped=dense&&p.marker_spacing_intervals==dense_cable_marker_spacing&&groups==1;
    require(preamble_symbols(p)>0&&interval_symbols(p)==sync_symbols+data+(grouped?0:groups*pilots),
        "Capacity preset dropped common single-carrier training or tracking");
    if(grouped)require(interval_symbols(p,3)==data+pilots,
        "Dense cable preset did not retain its held DATA timing word");
    check_preamble_duration(p);
}
template<class F> void rejects(F f,std::source_location where=std::source_location::current()) {
    bool rejected=false;try {f();}catch(const Error&){rejected=true;}
    if(!rejected)throw std::runtime_error("invalid preset/rate accepted at line "+std::to_string(where.line()));
}
void check_wire_sample_rates(const Profile& p) {
    auto local=p;
    local.sample_rate=44100;
    validate(local);
    require(p.sample_rate==48000&&profile_id(local)==profile_id(p),
        "Cable peers with different PCM sample rates chose different waveform identities");
}
void check_generous_preamble(const Profile& p) {
    auto base=p;
    base.generous_preamble=false;
    const auto baseline=preamble_symbols(base);
    const auto fifths=p.channel==Channel::acoustic_short?6U:7U;
    const auto expected=(baseline*fifths+4)/5;
    require(p.generous_preamble&&preamble_symbols(p)==expected&&profile_id(p)!=profile_id(base),
        "Generous QAM preamble did not gain its rounded, addressed reserve");
    const auto intervals=3*cycle_intervals(base);
    require(total_interval_symbols(p,intervals)==total_interval_symbols(base,intervals)&&gross_bitrate(p)==gross_bitrate(base),
        "Generous preamble reserve changed the steady payload schedule");
    const auto delta=transmission_samples(p,intervals)-transmission_samples(base,intervals);
    const auto samples=static_cast<double>(expected-baseline)*(p.acoustic_ofdm?p.ofdm_fft_size:p.sample_rate/p.symbol_rate);
    require(std::abs(static_cast<double>(delta)-samples)<=1.,
        "Generous airtime changed by more than its preamble reserve");
}
void check_generous_presets() {
    struct Reference {
        Channel channel;
        double snr_db, bandwidth_hz;
        bool acoustic;
    };
    constexpr std::array references{
        Reference{Channel::wire,70.,17450.,false},
        Reference{Channel::ssb,62.,2400.,false},
        Reference{Channel::fm,62.,2400.,false},
        Reference{Channel::acoustic,25.,17500.,true},
        Reference{Channel::acoustic_short,22.,17500.,true},
    };
    const ChannelAssumptions clean;
    for(const auto& [channel,snr,reference,acoustic]:references) {
        const auto tested=resolve_snr_preset(channel,default_expected_snr(channel),clean);
        const auto& p=tested.profile;
        const bool wire=channel==Channel::wire;
        const bool ssb=channel==Channel::ssb;
        const bool fm=channel==Channel::fm;
        const auto loss_percent=wire?0.:ssb?5.:fm?.1:20.;
        const double survivor=1.-loss_percent/100.;
        require(!tested.generous&&!tested.profile.generous_preamble&&
            tested.expected_snr_db==snr&&tested.reference_bandwidth_hz==reference,
            "Generous changed the Tested channel declaration");
        const auto fixed_budget=generous_budget(p,snr,0);
        require(fixed_budget.declared_snr_db==snr&&fixed_budget.bandwidth_loss_percent==loss_percent,
            "Baseline Generous lost its declared SNR or bandwidth allowance");
        double modeled_bandwidth=occupied_bandwidth_hz(p);
        double surviving_fraction=survivor;
        if(p.acoustic_ofdm) {
            const double spacing=double(p.sample_rate)/p.ofdm_fft_size;
            const auto bins=std::floor(p.ofdm_high_hz/spacing)-std::ceil(p.ofdm_low_hz/spacing)+1.;
            const auto lost=std::ceil(loss_percent*bins/100.);
            require(fixed_budget.total_carriers==bins&&fixed_budget.lost_carriers==lost,
                "Generous did not round the frequency loss up to complete active OFDM carriers");
            modeled_bandwidth=bins*spacing;
            surviving_fraction=(bins-lost)/bins;
        } else {
            require(fixed_budget.total_carriers==0&&fixed_budget.lost_carriers==0,
                "Generous rounded single-carrier bandwidth to OFDM bins");
        }
        const auto noise_margin=acoustic?7.:4.;
        const auto ambient=modeled_bandwidth/reference*std::pow(10.,(noise_margin-snr)/10.);
        const auto residual=std::pow(10.,(acoustic?-19.6:wire?-54.:-51.)/10.);
        const auto usable=surviving_fraction*modeled_bandwidth;
        require(std::abs(fixed_budget.usable_bandwidth_hz-usable)<1e-8&&
            std::abs(fixed_budget.design_snr_db-10.*std::log10(usable/reference/(ambient+residual)))<1e-8&&
            std::abs(fixed_budget.capacity_bps-usable*std::log2(1.+1./(ambient+residual)))<1e-7,
            "Generous mixed ambient and residual powers or miscounted the surviving bandwidth");

        auto previous=fixed_budget.capacity_bps;
        for(const auto [declared,extra]:std::array{std::pair{20.,0U},std::pair{10.,20U},
            std::pair{0.,40U},std::pair{-10.,40U},std::pair{-20.,40U},std::pair{-30.,40U}}) {
            const auto extra_loss=generous_additional_loss(channel,declared);
            require(extra_loss==((wire||fm)?unsigned(declared<=0.):ssb?5U*unsigned(declared<=0.):extra),
                "Fast Expected frequency-loss menu changed");
            const auto budget=generous_budget(p,declared,extra_loss);
            require(budget.declared_snr_db==declared&&
                budget.bandwidth_loss_percent==loss_percent+extra_loss&&
                (extra==0?budget.capacity_bps<=previous:budget.capacity_bps<previous),
                "Generous reference levels or loss increments increased the fixed-geometry capacity");
            if(fm&&budget.total_carriers) {
                require(budget.lost_carriers==std::max(1.,
                    std::ceil(budget.total_carriers*(loss_percent+extra_loss)/100.)),
                    "FM Generous did not round the fractional frequency allowance up to carriers");
            }
            previous=budget.capacity_bps;
        }
    }

    for(const auto channel:{Channel::wire,Channel::acoustic_short}) {
        const auto tested=resolve_snr_preset(channel,default_expected_snr(channel),clean);
        const auto generous=resolve_generous_snr_preset(tested,tested.expected_snr_db,0,clean);
        const auto& base=tested.profile;
        const auto& p=generous.profile;
        const auto band=expected_snr_reference_band(channel);
        const bool same_ofdm_family=p.acoustic_ofdm==base.acoustic_ofdm&&
            p.ofdm_fft_size==base.ofdm_fft_size&&p.ofdm_receiver_memory_samples==base.ofdm_receiver_memory_samples&&
            p.ofdm_interleaved==base.ofdm_interleaved&&p.ofdm_low_hz>=base.ofdm_low_hz&&p.ofdm_high_hz<=base.ofdm_high_hz;
        const bool wire_ofdm=channel==Channel::wire&&p.acoustic_ofdm&&p.constellation<=16384&&
            p.ofdm_low_hz>=band.lower_hz&&p.ofdm_high_hz<=band.upper_hz;
        require(generous.generous&&generous.expected_snr_db<=tested.expected_snr_db+1e-9&&p.channel==channel&&
            p.modulation==base.modulation&&(same_ofdm_family||wire_ofdm)&&
            p.constellation<=base.constellation&&code_rate_value(p.code_rate)<=code_rate_value(base.code_rate)&&
            p.ldpc_frame_bits==base.ldpc_frame_bits,
            "Generous escaped the exact Tested waveform family or receiver bounds");
        validate_fast_expected_snr(p,generous.expected_snr_db,clean);
        validate_receiver_assumptions(p,clean);
        check_generous_preamble(p);
        const auto& budget=*generous.generous;
        const auto surviving=budget.total_carriers?1.-double(budget.lost_carriers)/budget.total_carriers:
            1.-budget.bandwidth_loss_percent/100.;
        const auto marker_reserve=channel==Channel::acoustic_short||channel==Channel::wire?
            -10.*std::log10(surviving):0.;
        require(std::abs(generous.expected_snr_db-budget.design_snr_db-marker_reserve)<1e-8,
            "Generous did not preserve the signal level of surviving Short OFDM tones");
        require(code_rate_value(p.code_rate)<surviving,
            "Generous left no coding reserve after accounting for lost carriers");
        if(channel==Channel::wire) {
            require(uses_cable_apsk(p)&&modulation_bits_per_symbol(p)==19&&p.code_rate==CodeRate::six_sevenths&&
                !p.acoustic_ofdm&&p.interleave_depth==16&&generous.generous->design_snr_db>53.&&
                estimate_transmission(p,true,50'000'000).source_bps>252'000.,
                "Cable Baseline did not select the qualified higher-density single-carrier preset");
            const auto mid=resolve_generous_snr_preset(tested,60.,0,clean);
            const auto mid_rate=estimate_transmission(mid.profile,true,50'000'000).source_bps;
            require(uses_cable_apsk(mid.profile)&&modulation_bits_per_symbol(mid.profile)==18&&
                mid.profile.code_rate==CodeRate::eight_ninths&&mid.generous->bandwidth_loss_percent==0.&&
                std::abs(mid.generous->design_snr_db-51.875573972)<1e-6&&
                mid_rate>248'000.&&mid_rate<mid.generous->capacity_bps,
                "60 dB cable did not select the qualified 18-bit APSK preset at the common design budget");
            auto same_order_qam=mid.profile;
            same_order_qam.cable_apsk_shape=CableApskShape::none;
            require(profile_id(same_order_qam)!=profile_id(mid.profile),
                "Same-size cable QAM and APSK must have different waveform identities");
            check_wire_sample_rates(mid.profile);
            const auto high=resolve_generous_snr_preset(tested,50.,0,clean);
            const auto cable=resolve_generous_snr_preset(tested,40.,0,clean);
            const auto& fast=high.profile;
            const auto rate=estimate_transmission(fast,true,50'000'000).source_bps;
            require(uses_cable_apsk(fast)&&fast.constellation==65536&&fast.code_rate==CodeRate::six_sevenths&&
                !fast.acoustic_ofdm&&fast.extended_line_blocks&&fast.burst_data_cycles==255&&
                fast.marker_spacing_intervals==dense_cable_marker_spacing&&
                fast.burst_parity_cycles>=3&&high.generous->bandwidth_loss_percent==0.&&
                rate>217'000.&&rate<high.generous->capacity_bps,
                "50 dB cable did not select the qualified dense single-carrier waveform");
            require(cable.profile.extended_line_blocks&&!cable.profile.acoustic_ofdm&&uses_cable_apsk(cable.profile)&&
                modulation_bits_per_symbol(cable.profile)==13&&cable.profile.code_rate==CodeRate::five_sixths&&
                cable.profile.marker_spacing_intervals==dense_cable_marker_spacing&&
                cable.profile.burst_data_cycles==255&&cable.profile.burst_parity_cycles>=2&&
                cable.generous->bandwidth_loss_percent==0.,
                "40 dB cable failed to select the qualified bulk geometry with its physical reserves");
            require(estimate_transmission(cable.profile,true,50'000'000).source_bps>172'000.,
                "40 dB cable dropped below the qualified sustained file-rate range");
            check_wire_sample_rates(fast);
            check_wire_sample_rates(cable.profile);
        }
        rejects([&]{resolve_generous_snr_preset(generous,tested.expected_snr_db,0,clean);});
    }
    const auto tested=resolve_snr_preset(Channel::acoustic_short,22.,clean);
    const auto narrowed=resolve_generous_snr_preset(tested,10.,20,clean);
    require(narrowed.profile.acoustic_ofdm&&narrowed.profile.ofdm_interleaved&&
        occupied_bandwidth_hz(narrowed.profile)<occupied_bandwidth_hz(tested.profile),
        "Generous weak Short declaration did not narrow within Tested OFDM geometry");
    check_generous_preamble(narrowed.profile);
    const ChannelAssumptions acoustic_worst{.delay_ms=35.,.doppler_hz=.5};
    for(const auto channel:{Channel::acoustic_short,Channel::acoustic}) {
        const auto reference=resolve_snr_preset(channel,default_expected_snr(channel),acoustic_worst);
        check_generous_preamble(resolve_generous_snr_preset(reference,10.,20,acoustic_worst).profile);
    }

    const auto lower=resolve_generous_snr_preset(tested,0.,40,clean);
    const auto& carrier=lower.profile;
    const auto single_tested=resolve_snr_preset(tested.profile.channel,22.,clean,OfdmPolicy::disabled);
    require(carrier.channel==tested.profile.channel&&carrier.modulation==ModulationFamily::qam&&
        carrier.constellation==4&&carrier.code_rate==tested.profile.code_rate&&
        !carrier.acoustic_ofdm&&!carrier.ofdm_interleaved&&!carrier.ofdm_long_delay&&
        carrier.symbol_rate>=64.&&carrier.symbol_rate<single_tested.profile.symbol_rate,
        "The 0 dB Generous Short profile did not narrow to supported single-carrier 4-QAM");
    require(lower.generous&&lower.generous->declared_snr_db==0.&&
        lower.generous->bandwidth_loss_percent==60&&lower.generous->total_carriers==0&&
        lower.generous->lost_carriers==0&&
        std::abs(lower.generous->usable_bandwidth_hz-.4*occupied_bandwidth_hz(carrier))<1e-8&&
        estimate_transmission(carrier,false,1000000).source_bps<lower.generous->capacity_bps,
        "Single-carrier Generous omitted the loss allowance or exceeded its capacity estimate");
    validate_fast_expected_snr(carrier,lower.expected_snr_db,clean);
    validate_receiver_assumptions(carrier,clean);
    const auto slow=resolve_generous_snr_preset(tested,-10.,40,clean);
    const auto& narrow=slow.profile;
    require(narrow.modulation==ModulationFamily::qam&&!narrow.acoustic_ofdm&&
        narrow.constellation==4&&narrow.code_rate==CodeRate::half&&source_bootstrap_framing(narrow)&&
        narrow.symbol_rate==31.25&&occupied_bandwidth_hz(narrow)==37.5&&
        narrow.interleave_depth==1&&narrow.symbol_rate<carrier.symbol_rate,
        "The -10 dB Generous Short profile did not narrow to the slow stationary 4-QAM waveform");
    require(slow.generous&&slow.generous->bandwidth_loss_percent==60&&
        slow.generous->declared_snr_db==-10.&&
        estimate_transmission(narrow,false,1000000).source_bps<slow.generous->capacity_bps,
        "The slow stationary 4-QAM waveform omitted the fixed Generous budget");
    check_single_carrier_training(narrow);
    validate_fast_expected_snr(narrow,slow.expected_snr_db,clean);
    validate_receiver_assumptions(narrow,clean);
    auto diffuse=clean;
    diffuse.delay_ms=1.;
    diffuse.doppler_hz=.5;
    rejects([&]{validate_receiver_assumptions(narrow,diffuse);});
    auto selective=clean;
    selective.selective_slow_depth=.1;
    rejects([&]{validate_receiver_assumptions(narrow,selective);});
    auto unsupported_timing=narrow;
    unsupported_timing.symbol_rate=31.;
    rejects([&]{validate(unsupported_timing);});
    for(const auto declared:{-20.,-30.})
        rejects([&]{resolve_generous_snr_preset(tested,declared,40,clean);});

    auto long_delay=clean;
    long_delay.delay_ms=35.;
    long_delay.doppler_hz=.5;
    const auto spread_tested=resolve_snr_preset(tested.profile.channel,22.,long_delay);
    for(const auto declared:{22.,20.}) {
        const auto expected=resolve_generous_snr_preset(spread_tested,declared,0,long_delay);
        require(expected.profile.ofdm_long_delay&&unreserved_id(expected.profile)==profile_id(spread_tested.profile)&&
            expected.expected_snr_db<declared,
            "Acoustic worst Generous did not admit the Tested long-delay waveform at the reduced design SNR");
        const auto modeled=resolve_snr_preset(tested.profile.channel,expected.expected_snr_db,long_delay);
        require(profile_id(modeled.profile)==unreserved_id(expected.profile),
            "Explicit Short SNR cannot select the supported long-delay waveform");
    }
    const auto weak_long_delay=resolve_generous_snr_preset(spread_tested,10.,20,long_delay);
    require(weak_long_delay.profile.ofdm_long_delay&&weak_long_delay.profile.ofdm_low_hz==500.&&
        weak_long_delay.profile.ofdm_high_hz==11000.&&weak_long_delay.profile.ofdm_fft_size==8192&&
        weak_long_delay.generous&&weak_long_delay.generous->total_carriers==1792&&
        weak_long_delay.generous->lost_carriers==717,
        "Acoustic Worst did not narrow the qualified long-delay waveform for 40% loss");
    require(profile_id(resolve_snr_preset(tested.profile.channel,weak_long_delay.expected_snr_db,long_delay).profile)==
        unreserved_id(weak_long_delay.profile),"Explicit Short SNR did not select the same narrow acoustic waveform");
    rejects([&]{resolve_generous_snr_preset(spread_tested,10.,20,long_delay,OfdmPolicy::disabled);});
    const auto bulk_long_delay=resolve_snr_preset(Channel::acoustic,25.,long_delay);
    for(const auto declared:{0.,-10.,-20.,-30.}) {
        rejects([&]{resolve_generous_snr_preset(spread_tested,declared,40,long_delay);});
        rejects([&]{resolve_generous_snr_preset(bulk_long_delay,declared,40,long_delay);});
    }
    auto shorter=long_delay;
    shorter.delay_ms=5.;
    shorter.doppler_hz=.05;
    const auto shorter_tested=resolve_snr_preset(Channel::acoustic_short,22.,shorter);
    const auto stronger=resolve_generous_snr_preset(shorter_tested,20.,0,shorter);
    const auto weaker=resolve_generous_snr_preset(shorter_tested,10.,20,shorter);
    require(stronger.profile.ofdm_long_delay&&stronger.profile.code_rate==CodeRate::three_quarters&&
        weaker.profile.ofdm_long_delay&&weaker.profile.code_rate==CodeRate::half,
        "Short slow-spread code rate did not respond to the surviving-carrier fraction");
    shorter.delay_ms=.05;
    shorter.doppler_hz=.005;
    const auto shallow=resolve_snr_preset(Channel::acoustic_short,22.,shorter);
    const auto compact=resolve_generous_snr_preset(shallow,0.,40,shorter);
    require(!compact.profile.acoustic_ofdm&&compact.profile.modulation==ModulationFamily::qam&&
        compact.profile.symbol_rate==125., "Short lost its compact QAM at 0 dB for shallow slow spread");
    rejects([&]{generous_budget(tested.profile,22.,80);});
    rejects([&]{generous_budget(tested.profile,std::numeric_limits<double>::quiet_NaN(),0);});
}
void check_ssb_expected_geometry() {
    constexpr Channel channel=Channel::ssb;
    const auto expected=default_expected_snr(channel);
    ChannelAssumptions clean;
    const auto reference=resolve_snr_preset(channel,expected,clean);
    const auto qam=resolve_snr_preset(channel,expected,clean,OfdmPolicy::disabled).profile;
    require(qam.constellation==1024&&qam.symbol_rate==1900.&&qam.code_rate==CodeRate::eight_ninths&&
        qam.burst_data_cycles>=8&&qam.burst_parity_cycles==2&&
        occupied_lower_hz(qam)>300.&&occupied_upper_hz(qam)<2700.,
        "SSB Tested lost its filter or interruption reserve");
    require(reference.profile.acoustic_ofdm&&reference.profile.ofdm_fft_size==32768&&
        reference.profile.constellation==1024&&reference.profile.burst_parity_cycles==2&&
        profile_id(apply_symbol_rate_option(reference.profile,"auto"))==profile_id(reference.profile),
        "SSB Auto lost its protected stationary OFDM geometry");
    auto radio=clean;
    radio.baseband_ppm=100.;
    radio.shift_ppm=1.;
    radio.shift_hz=7.074e6;
    const auto tracked_radio=resolve_snr_preset(channel,expected,radio).profile;
    require(profile_id(tracked_radio)==profile_id(qam),
        "SSB Auto missed the coherent fallback for a supported RF offset");
    validate_receiver_assumptions(tracked_radio,radio);
    const auto lower_radio=resolve_generous_snr_preset(resolve_snr_preset(channel,expected,radio),20.,0,radio);
    require(!lower_radio.profile.acoustic_ofdm&&lower_radio.profile.constellation==16&&
        lower_radio.profile.symbol_rate==tracked_radio.symbol_rate&&lower_radio.profile.pilot_spacing_symbols==64,
        "SSB Generous lost the lower-order coherent path with a supported RF offset");
    radio.shift_hz=7.2e6;
    rejects([&]{validate_receiver_assumptions(tracked_radio,radio);});
    for(const auto db:{0.,-10.}) {
        const auto compact=resolve_generous_snr_preset(reference,db,generous_additional_loss(channel,db),clean).profile;
        require(uses_compact_cabled_qam(compact)&&profile_id(apply_symbol_rate_option(compact,"auto"))==profile_id(compact),
            "SSB symmetric compact geometry changed when reopened with symbol rate Auto");
    }
    auto shallow=clean;
    shallow.delay_ms=.5;
    shallow.doppler_hz=.1;
    const auto shallow_reference=resolve_snr_preset(channel,expected,shallow);
    require(uses_compact_cabled_qam(resolve_generous_snr_preset(shallow_reference,0.,5,shallow).profile),
        "SSB compact QAM lost its qualified low-SNR shallow-spread opening");
    for(const auto db:{30.,40.,50.}) {
        const auto high=resolve_generous_snr_preset(shallow_reference,db,0,shallow).profile;
        require(high.acoustic_ofdm&&high.ofdm_pilot_stride==4&&high.constellation==(db==30.?16U:64U)&&
            high.interleave_depth==2&&high.burst_parity_cycles==(db==30.?2U:3U)&&
            high.code_rate==CodeRate::half,
            "HF Best SSB lost its qualified QAM order or interruption reserve");
    }
    shallow.delay_ms=1.;
    shallow.doppler_hz=.5;
    const auto typical_reference=resolve_snr_preset(channel,expected,shallow);
    rejects([&]{resolve_generous_snr_preset(typical_reference,0.,5,shallow);});
    for(const auto& spread:{tuning::parse_fast_spread_preset("hf-best"),
                            tuning::parse_fast_spread_preset("hf-midlatitude-moderate"),
                            tuning::fast_hf_common_spread}) {
        auto mild=clean;
        mild.delay_ms=spread.delay_ms;
        mild.doppler_hz=spread.doppler_hz;
        const auto tested=resolve_snr_preset(channel,expected,mild);
        const auto generous=resolve_generous_snr_preset(tested,20.,0,mild);
        require(generous.profile.acoustic_ofdm&&generous.profile.ofdm_fft_size==8192&&
            generous.profile.ofdm_pilot_stride==4&&
            !generous.profile.ofdm_interleaved&&generous.profile.burst_parity_cycles==2&&
            generous.generous&&generous.generous->lost_carriers==21&&
            estimate_transmission(generous.profile,true,100000).source_bps>600.,
            "SSB mild-spread Generous lost its faster OFDM and carrier-loss reserve");
    }
    const auto typical_single=resolve_snr_preset(channel,expected,shallow,OfdmPolicy::disabled);
    const auto protected_inner=resolve_generous_snr_preset(typical_single,30.,0,shallow,OfdmPolicy::disabled).profile;
    require(!protected_inner.acoustic_ofdm&&!protected_inner.burst_parity_cycles&&
        protected_inner.ldpc_frame_bits==16200&&protected_inner.constellation==4,
        "Slow SSB retained extra repair rows on its interruption-tolerant inner geometry");
    auto eme=clean;
    eme.delay_ms=.5;
    eme.doppler_hz=6.;
    const auto eme_reference=resolve_snr_preset(channel,expected,eme);
    const auto eme_g20=resolve_generous_snr_preset(eme_reference,20.,0,eme).profile;
    const auto padded_delay_seconds=1.2*eme.delay_ms*.001;
    require(eme_reference.profile.symbol_rate*padded_delay_seconds>.5&&
        eme_reference.profile.extended_single_carrier_nonce&&!eme_g20.extended_single_carrier_nonce&&
        !eme_g20.acoustic_ofdm&&eme_g20.constellation==4&&eme_g20.symbol_rate*padded_delay_seconds<=.5&&
        eme_g20.symbol_rate==750.&&eme_g20.pilot_spacing_symbols==16&&
        eme_g20.burst_data_cycles&&eme_g20.burst_parity_cycles==2&&
        profile_id(apply_symbol_rate_option(eme_g20,"auto"))==profile_id(eme_g20),
        "SSB focused EME did not select tracked QAM with both spread and interruption reserves");
    eme.margin=1.2;
    const auto dense_reference=resolve_snr_preset(channel,expected,eme);
    const auto eme_fallback=resolve_generous_snr_preset(dense_reference,20.,0,eme).profile;
    require(eme_fallback.modulation==ModulationFamily::fsk&&eme_fallback.fsk_groups==8,
        "SSB focused EME lost the faster FSK bank for stronger spread");
    auto acoustic=clean;
    acoustic.delay_ms=tuning::fast_acoustic_worst_spread.delay_ms;
    acoustic.doppler_hz=tuning::fast_acoustic_worst_spread.doppler_hz;
    const auto delayed=resolve_snr_preset(channel,expected,acoustic);
    const auto& ofdm=delayed.profile;
    require(ofdm.ofdm_long_delay&&ofdm.ofdm_fft_size==16384&&ofdm.extended_training&&
        ofdm.ldpc_frame_bits==16200&&normalize_ssb_frame_size(ofdm).ldpc_frame_bits==16200,
        "SSB long-delay OFDM lost its preamble or normalized codec geometry");
    const auto lower=resolve_generous_snr_preset(delayed,20.,0,acoustic);
    require(lower.generous&&lower.generous->lost_carriers==41&&lower.profile.ofdm_long_delay,
        "SSB long-delay OFDM lost the baseline frequency-loss reserve");
    rejects([&]{(void)resolve_generous_snr_preset(delayed,10.,0,acoustic);});
}

void check_fm_expected_geometry() {
    constexpr auto channel=Channel::fm;
    constexpr double reference_snr=62.;
    const auto band=expected_snr_reference_band(channel);
    require(default_expected_snr(channel)==reference_snr&&band.lower_hz==300.&&band.upper_hz==2700.,
        "FM lost its 62 dB reference in 2.4 kHz");

    ChannelAssumptions direct;
    const auto oscillator=tuning::parse_oscillator_preset("crystal");
    direct.baseband_ppm=oscillator.clock_error_ppm;
    direct.baseband_phase_rad_sqrt_s=oscillator.phase_noise_degrees_per_sqrt_second*std::numbers::pi/180.;
    auto shallow=direct;
    const auto spread=tuning::parse_fast_spread_preset("hf-best");
    shallow.doppler_hz=spread.doppler_hz;
    shallow.delay_ms=spread.delay_ms;

    const auto check_passband=[&](const Profile& waveform) {
        require(waveform.channel==channel&&waveform.capacity_mode&&!waveform.robust&&
            occupied_lower_hz(waveform)>=band.lower_hz-1.e-8&&
            occupied_upper_hz(waveform)<=band.upper_hz+1.e-8,
            "FM waveform lost its own capacity codec or escaped its useful audio passband");
    };
    for(const auto& assumptions:{direct,shallow}) {
        const auto tested=resolve_snr_preset(channel,reference_snr,assumptions);
        const auto baseline=resolve_generous_snr_preset(tested,reference_snr,0,assumptions,
            OfdmPolicy::automatic,true);
        require(!tested.generous&&tested.expected_snr_db==reference_snr&&
            tested.reference_bandwidth_hz==band.bandwidth_hz()&&
            tested.profile.modulation==ModulationFamily::qam,
            "FM Tested lost its high-SNR QAM reference");
        require(baseline.generous&&baseline.generous->declared_snr_db==reference_snr&&
            baseline.generous->bandwidth_loss_percent==.1&&
            baseline.expected_snr_db<reference_snr,
            "FM Baseline Generous lost the margin model derived from Tested");
        for(const auto& setting:{tested,baseline}) {
            check_passband(setting.profile);
            validate_receiver_assumptions(setting.profile,assumptions);
            validate_fast_expected_snr(setting.profile,setting.expected_snr_db,assumptions);
        }
        require(estimate_transmission(baseline.profile,true,50'000'000).source_bps<=
            estimate_transmission(tested.profile,true,50'000'000).source_bps+1.e-8,
            "FM baseline exceeded the sustained Tested rate");
    }

    const auto tested=resolve_snr_preset(channel,reference_snr,direct);
    const auto repeater=resolve_snr_preset(channel,reference_snr,shallow);
    const auto narrow=resolve_generous_snr_preset(repeater,10.,0,shallow);
    require(narrow.profile.ofdm_interleaved&&narrow.profile.ofdm_high_hz<band.upper_hz&&
        narrow.generous&&narrow.generous->total_carriers/6>=64+2*((narrow.generous->lost_carriers+11)/12),
        "FM narrowed OFDM needs held markers after calibration and reserved carrier loss");
    auto too_narrow=narrow.profile;
    too_narrow.ofdm_high_hz=2200.;
    rejects([&]{validate(too_narrow);});
    auto excess_delay=direct;
    excess_delay.delay_ms=spread.delay_ms+.01;
    auto excess_doppler=direct;
    excess_doppler.doppler_hz=spread.doppler_hz+.01;
    for(const auto& assumptions:{excess_delay,excess_doppler}) {
        rejects([&]{resolve_snr_preset(channel,reference_snr,assumptions);});
        rejects([&]{resolve_generous_snr_preset(tested,40.,0,assumptions);});
        rejects([&]{validate_receiver_assumptions(tested.profile,assumptions);});
    }

    for(const auto policy:{OfdmPolicy::automatic,OfdmPolicy::disabled}) {
        const auto options=expected_snr_options(channel,policy);
        require(!options.empty()&&options.front()==reference_snr&&
            std::is_sorted(options.begin(),options.end(),std::greater<>())&&
            std::adjacent_find(options.begin(),options.end())==options.end(),
            "FM Expected samples lost their 62 dB reference or descending order");
        rejects([&]{resolve_snr_preset(channel,reference_snr+.1,policy);});
        for(const auto snr:options) {
            const auto setting=resolve_snr_preset(channel,snr,policy);
            check_passband(setting.profile);
            validate_fast_expected_snr(setting.profile,snr);
            require(policy!=OfdmPolicy::disabled||(!setting.profile.acoustic_ofdm&&setting.profile.fsk_groups==1),
                "FM Force Disable offered a multicarrier waveform");
        }
    }
}

void check_tuned_radio_declarations() {
    const auto crystal=tuning::parse_oscillator_preset("crystal");
    const auto radians=std::numbers::pi/180.;
    struct RadioDeclaration {
        Channel channel;
        std::string_view oscillator;
        double rf_hz;
        double allowance_hz;
    };
    constexpr std::array defaults{
        RadioDeclaration{Channel::ssb,"ic-7100",54e6,54.},
        RadioDeclaration{Channel::fm,"ic-7100",450e6,450.}};
    for(const auto& [channel,oscillator,rf_hz,allowance_hz]:defaults) {
        const auto radio=tuning::parse_oscillator_preset(oscillator);
        const auto spread=channel==Channel::ssb?tuning::fast_hf_common_spread:tuning::parse_fast_spread_preset("hf-best");
        SimulationSettings declaration;
        declaration.baseband_ppm=crystal.clock_error_ppm;
        declaration.baseband_phase_rad_sqrt_s=crystal.phase_noise_degrees_per_sqrt_second*radians;
        declaration.shift_ppm=radio.clock_error_ppm;
        declaration.shift_phase_rad_sqrt_s=radio.phase_noise_degrees_per_sqrt_second*radians;
        declaration.shift_hz=rf_hz;
        declaration.margin=1.;
        declaration.delay_ms=spread.delay_ms;
        declaration.doppler_hz=spread.doppler_hz;
        declaration.noise_dbm_hz.reset();
        declaration.seed=417;

        const auto tuned=tuned_radio_audio(channel,declaration);
        const auto& audio=tuned.effects;
        const auto search_hz=channel==Channel::ssb?allowance_hz:0.;
        require(std::abs(tuned.rf_tuning_allowance_hz-allowance_hz)<1.e-8&&audio.shift_hz==0.&&
            audio.shift_ppm==0.&&audio.shift_phase_rad_sqrt_s==0.&&audio.margin==1.&&
            audio.baseband_ppm==declaration.baseband_ppm&&
            audio.baseband_phase_rad_sqrt_s==declaration.baseband_phase_rad_sqrt_s&&
            audio.delay_ms==spread.delay_ms&&audio.doppler_hz==spread.doppler_hz&&audio.seed==declaration.seed&&
            std::abs(audio.ssb_capture_offset_hz-search_hz)<1.e-8,
            "The radio tuning allowance changed nominal audio clock, spread, or simulation settings");

        const auto assumptions=channel_assumptions(audio);
        const auto tested=resolve_snr_preset(channel,default_expected_snr(channel),assumptions);
        const auto baseline=resolve_generous_snr_preset(tested,default_expected_snr(channel),0,assumptions,
            OfdmPolicy::automatic,true);
        require(tested.profile.acoustic_ofdm&&baseline.profile.acoustic_ofdm,
            "Centered radio audio could not use its Tested and Baseline Generous waveforms");
        for(const auto& setting:{tested,baseline}) {
            const auto bounds=receiver_assumption_bounds(setting.profile,assumptions);
            require(bounds.requested.frequency_hz>=search_hz&&bounds.requested.frequency_hz<search_hz+1.,
                "Radio audio missed its bounded carrier and sample-clock envelope");
            SimulationChannel simulation(setting.profile,audio,[](auto){return 0;},ChannelPurpose::live_playback);
            require(std::abs(simulation.report().shift_error_hz)<=search_hz&&simulation.report().spread_delay_ms==spread.delay_ms&&
                simulation.report().spread_doppler_hz==spread.doppler_hz,
                "RF tuning range leaked into sampled audio or removed the declared diffuse spread");
            rejects([&]{validate(setting.profile,declaration,ChannelPurpose::live_playback);});
        }
    }
    SimulationSettings vhf;
    vhf.shift_hz=145e6;
    vhf.shift_ppm=1.;
    const auto tuning=tuned_radio_audio(Channel::ssb,vhf);
    require(std::abs(tuning.rf_tuning_allowance_hz-145.)<1.e-8&&
            tuning.effects.ssb_capture_offset_hz==ssb_capture_offset_limit_hz,
        "SSB must distinguish the declared VHF RF allowance from the captured-audio aperture");
}

void check_generous_fsk_presets() {
    const ChannelAssumptions clean;
    auto common=clean;
    common.delay_ms=2.;
    common.doppler_hz=1.;
    const auto short_tested=resolve_snr_preset(Channel::acoustic_short,22.,common);
    const auto common_bank=resolve_generous_snr_preset(short_tested,20.,0,common);
    require(short_tested.profile.modulation==ModulationFamily::fsk&&short_tested.profile.fsk_groups==32&&
        unreserved_id(common_bank.profile)==profile_id(short_tested.profile),
        "HF Common did not retain its room-qualified 32-pair bank at 20 dB");
    const auto single_reference=resolve_snr_preset(Channel::acoustic_short,22.,common,OfdmPolicy::disabled);
    require(single_reference.profile.modulation==ModulationFamily::qam&&!single_reference.profile.acoustic_ofdm&&
        single_reference.profile.symbol_rate==125.,"HF Common lost its compact tracked 4-QAM when OFDM is disabled");
    const auto design_snr=generous_budget(single_reference.profile,10.,20).design_snr_db;
    require(profile_id(resolve_snr_preset(Channel::acoustic_short,design_snr,common,OfdmPolicy::disabled).profile)==
        profile_id(single_reference.profile),"Explicit Short SNR still uses the broadband QAM floor");
    auto fsk_reference=short_tested;
    apply_fsk_mode(fsk_reference.profile,"4-31.25spacing_31.25rate-FSK");
    for(const auto policy:{OfdmPolicy::automatic,OfdmPolicy::disabled}) {
        const auto selected=resolve_generous_snr_preset(short_tested,10.,20,common,policy);
        require(unreserved_id(selected.profile)==profile_id(single_reference.profile),
            "HF Common did not retain compact QAM when 40% loss excluded the bank");
        const auto fsk=resolve_generous_snr_preset(fsk_reference,10.,20,common,policy);
        const auto& p=fsk.profile;
        require(p.channel==Channel::acoustic_short&&p.modulation==ModulationFamily::fsk&&
            !p.acoustic_ofdm&&p.fsk_groups==1&&p.fsk_tones==4&&p.fsk_spacing_hz==31.25&&p.symbol_rate==31.25,
            "Short at 10 dB and HF Common spread did not choose the catalog single-group 4-FSK");
        require(fsk.generous&&fsk.generous->declared_snr_db==10.&&
            fsk.generous->bandwidth_loss_percent==40&&fsk.generous->total_carriers==0,
            "Short FSK changed the declared SNR or frequency-loss allowance");

        const auto reference=fsk.reference_bandwidth_hz;
        const auto residual=std::pow(10.,-19.6/10.);
        const auto samples_per_symbol=fsk_public_minimum_hardware_rate/p.symbol_rate;
        const auto calibration_residual=residual*samples_per_symbol/std::floor(.5*samples_per_symbol);
        const auto ambient_density=std::pow(10.,(7.-10.)/10.)/reference;
        const auto calibration_band=fsk_public_minimum_hardware_rate/2.;
        const auto wanted_amplitude=std::sqrt(.6)-std::sqrt(calibration_residual);
        const auto timing_cn0=wanted_amplitude*wanted_amplitude/
            (ambient_density+calibration_residual/calibration_band);
        require(std::abs(fsk.expected_snr_db-10.*std::log10(timing_cn0/reference))<1e-8,
            "Short FSK timing did not budget the full residual in the raw calibration aperture");
        const auto bandwidth=occupied_bandwidth_hz(p);
        require(std::abs(fsk.generous->usable_bandwidth_hz-.6*bandwidth)<1e-8&&
            std::abs(fsk.generous->capacity_bps-
                .6*bandwidth*std::log2(1.+1./(ambient_density*bandwidth+residual)))<1e-7,
            "Short FSK changed the surviving-band capacity calculation");
        const auto weaker=generous_budget(p,0.,40);
        require(weaker.design_snr_db<fsk.expected_snr_db&&weaker.capacity_bps<fsk.generous->capacity_bps,
            "A weaker Short declaration improved the FSK budget");
        validate_fast_expected_snr(p,fsk.expected_snr_db,common);
        validate_receiver_assumptions(p,common);
        rejects([&]{resolve_generous_snr_preset(fsk_reference,0.,40,common,policy);});
    }
    auto marginal_fsk=profile(Channel::acoustic_short);
    apply_fsk_mode(marginal_fsk,"2-62.5spacing_31.25rate-FSK");
    // With only 12% of modeled bandwidth surviving, the wanted tone still
    // wins without noise. The opening would have too little contrast once
    // ambient noise is included, even though its timing budget passes.
    const auto marginal_budget=generous_budget(marginal_fsk,22.,68);
    validate_fast_expected_snr(marginal_fsk,marginal_budget.design_snr_db,common);
    validate_receiver_assumptions(marginal_fsk,common);
    constexpr double aperture=.024;
    constexpr double analysis_rate=2000.;
    const auto samples=aperture*analysis_rate;
    const auto spacing=std::numbers::pi*marginal_fsk.fsk_spacing_hz/analysis_rate;
    const auto overlap=std::abs(std::sin(samples*spacing)/(samples*std::sin(spacing)));
    const auto contrast=std::sqrt(.12)*(1.-overlap)-
        2.*std::sqrt(std::pow(10.,-19.6/10.)*.032/aperture);
    require(contrast>0.,"Marginal Short FSK fixture must have positive noiseless contrast");
    const auto ambient_variance=std::pow(10.,(7.-22.)/10.)/(17500.*aperture);
    const auto single_decision_bound=marginal_fsk.fsk_tones*std::exp(-contrast*contrast/(4.*ambient_variance));
    require(single_decision_bound>.05&&single_decision_bound<.25,
        "Marginal Short FSK fixture must separate a loose single-decision screen from a full opening");
    rejects([&]{resolve_generous_snr_preset(short_tested,22.,68,common,OfdmPolicy::disabled);});
    for(const auto& assumptions:{clean,common}) {
        const auto tested=resolve_snr_preset(Channel::ssb,default_expected_snr(Channel::ssb),assumptions);
        require(tested.profile.modulation==ModulationFamily::qam,
            "SSB Tested stopped preferring admitted QAM");
        for(const auto policy:{OfdmPolicy::automatic,OfdmPolicy::disabled}) {
            const auto selected=resolve_generous_snr_preset(tested,10.,0,assumptions,policy);
            const auto& p=selected.profile;
            require(p.channel==Channel::ssb&&p.fsk_groups==1&&
                (policy==OfdmPolicy::automatic||!p.acoustic_ofdm),
                "Lower SSB Generous ignored the configured carrier policy");
            require(selected.generous&&selected.generous->declared_snr_db==10.&&
                selected.generous->bandwidth_loss_percent==5&&
                (selected.generous->total_carriers>0)==p.acoustic_ofdm&&selected.expected_snr_db<=6.,
                "Lower SSB Generous discarded the bandwidth-loss allowance");
            validate_fast_expected_snr(p,selected.expected_snr_db,assumptions);
            validate_receiver_assumptions(p,assumptions);
            require(estimate_transmission(p,false,60).seconds>0.,
                "Selected Generous FSK did not produce an airtime estimate");
            rejects([&]{resolve_generous_snr_preset(tested,-30.,5,assumptions,policy);});
        }
    }
    auto disturbed=common;
    disturbed.delay_ms=3.;
    disturbed.doppler_hz=10.;
    const auto radio_binary=resolve_snr_preset(Channel::ssb,20.,disturbed);
    require(radio_binary.profile.modulation==ModulationFamily::fsk&&radio_binary.profile.fsk_tones==2,
        "The stronger spread test no longer uses the Tested radio binary waveform");
    const auto slow_radio=resolve_generous_snr_preset(radio_binary,10.,0,disturbed);
    require(slow_radio.profile.modulation==ModulationFamily::fsk&&slow_radio.profile.fsk_spacing_hz==125.,
        "Lower SSB Generous lost the admitted wide binary fallback");

    const auto cable=resolve_snr_preset(Channel::wire,36.,clean);
    rejects([&]{resolve_snr_preset(Channel::wire,36.,clean,OfdmPolicy::disabled);});
    const auto tested_cable=resolve_snr_preset(Channel::wire,default_expected_snr(Channel::wire),clean);
    const auto cable_auto=resolve_generous_snr_preset(tested_cable,0.,1,clean);
    require(cable_auto.profile.modulation==ModulationFamily::qam&&cable_auto.profile.acoustic_ofdm&&
            cable_auto.profile.constellation==4&&cable_auto.profile.code_rate==CodeRate::half&&
            cable_auto.generous&&cable_auto.generous->declared_snr_db==0.&&cable_auto.generous->lost_carriers>0,
        "The named 0 dB cable declaration lost its narrow half-rate OFDM waveform");
    auto narrow_cable_ofdm=cable_auto.profile;
    narrow_cable_ofdm.ofdm_low_hz=6000.;
    narrow_cable_ofdm.ofdm_high_hz=6900.;
    validate(narrow_cable_ofdm);
    narrow_cable_ofdm.ofdm_high_hz=6700.;
    rejects([&]{validate(narrow_cable_ofdm);});
    const auto cable_single=resolve_generous_snr_preset(cable,0.,0,clean,OfdmPolicy::disabled);
    require(!cable_single.profile.acoustic_ofdm&&uses_compact_cabled_qam(cable_single.profile),
        "The Tested OFDM reference overrode Force Disable in Generous");
    for(const auto [snr,baud]:{std::pair{-10.,125.},std::pair{-17.,31.25},std::pair{-20.,15.625}}) {
        const auto compact=resolve_generous_snr_preset(cable,snr,1,clean,OfdmPolicy::disabled);
        require(uses_compact_cabled_qam(compact.profile)&&compact.profile.symbol_rate==baud,
            "Weak cable choice did not fit the available compact QAM geometry");
    }
    rejects([&]{resolve_generous_snr_preset(cable,-30.,1,clean,OfdmPolicy::disabled);});

    auto aurora=clean;
    aurora.delay_ms=11.;
    aurora.doppler_hz=55.;
    const auto bank=resolve_snr_preset(Channel::acoustic_short,22.,aurora);
    require(bank.profile.modulation==ModulationFamily::fsk&&bank.profile.fsk_groups==32&&
        bank.profile.fsk_spacing_hz==125.&&bank.profile.symbol_rate==15.625,
        "The Tested acoustic parallel FSK reference lost its tone geometry");
    const auto budget=generous_budget(bank.profile,22.,0);
    require(budget.total_carriers==32&&budget.lost_carriers==7&&budget.design_snr_db<22.,
        "The acoustic parallel FSK budget did not count whole-group losses and receiver SNR");
    auto wide_pair=profile(Channel::acoustic_short);
    apply_fsk_mode(wide_pair,"2-125spacing_15.625rate-FSK");
    const auto wide_budget=generous_budget(wide_pair,10.,20);
    const auto width=occupied_bandwidth_hz(wide_pair);
    const auto reference=expected_snr_reference_band(wide_pair.channel).bandwidth_hz();
    const auto noise=width/reference*std::pow(10.,(7.-10.)/10.)+std::pow(10.,-19.6/10.);
    require(std::abs(wide_budget.design_snr_db-10.*std::log10(.2*width/(reference*noise)))<1e-8,
        "The wide-pair receiver did not charge 40% mean loss to the weaker tone");
    rejects([&]{generous_budget(wide_pair,22.,30);});
    auto shallow=clean;
    shallow.delay_ms=3.;
    shallow.doppler_hz=10.;
    const auto shallow_tested=resolve_snr_preset(Channel::acoustic_short,22.,shallow);
    const auto weak_pair=resolve_generous_snr_preset(shallow_tested,10.,20,shallow,OfdmPolicy::disabled);
    require(weak_pair.profile.modulation==ModulationFamily::fsk&&weak_pair.profile.fsk_groups==1&&
        weak_pair.profile.fsk_spacing_hz==125., "Shallow diffuse G10 lost the admitted single pair");
    validate_fast_expected_snr(wide_pair,wide_budget.design_snr_db,shallow);
    auto deeper=shallow;
    deeper.delay_ms=3.1;
    rejects([&]{validate_fast_expected_snr(wide_pair,wide_budget.design_snr_db,deeper);});
    auto wider=shallow;
    wider.doppler_hz=10.1;
    rejects([&]{validate_fast_expected_snr(wide_pair,wide_budget.design_snr_db,wider);});
    for(const auto policy:{OfdmPolicy::automatic,OfdmPolicy::disabled}) {
        for(const auto declared:{22.,20.}) {
            const auto result=resolve_generous_snr_preset(bank,declared,0,aurora,policy);
            const auto groups=policy==OfdmPolicy::automatic?32U:1U;
            require(result.profile.fsk_groups==groups&&result.profile.fsk_spacing_hz==125.&&
                result.profile.symbol_rate==15.625&&!result.profile.acoustic_ofdm,
                "Aurora Generous did not use the qualified grouping for the OFDM policy");
            require(result.generous&&result.generous->declared_snr_db==declared,
                "Aurora selection changed the user's reference-band declaration");
            const auto loss_db=groups==32?10.*std::log10(25./32.):0.;
            require(std::abs(result.expected_snr_db+loss_db-result.generous->design_snr_db)<1e-8,
                "Aurora admission double-charged the power of missing frequency groups");
            if(groups==32)require(result.generous->lost_carriers==7&&
                estimate_transmission(result.profile,false,1024).seconds<
                    estimate_transmission(wide_pair,false,1024).seconds/10.,
                "Aurora Generous bank lost its measured group reserve or airtime benefit");
        }
        if(policy==OfdmPolicy::disabled) {
            rejects([&]{resolve_generous_snr_preset(bank,10.,20,aurora,policy);});
        } else {
            const auto result=resolve_generous_snr_preset(bank,10.,20,aurora,policy);
            const auto& p=result.profile;
            require(p.fsk_groups==32&&p.fsk_observations==8&&p.fsk_spacing_hz==bank.profile.fsk_spacing_hz&&
                p.symbol_rate==bank.profile.symbol_rate&&result.generous&&result.generous->lost_carriers==13&&
                profile_id(p)!=profile_id(bank.profile),
                "Aurora Generous did not resolve the low-budget parallel FSK schedule");
            validate_fast_expected_snr(p,result.expected_snr_db,aurora);
            validate_receiver_assumptions(p,aurora);
            require(estimate_transmission(p,false,1024).seconds<
                estimate_transmission(wide_pair,false,1024).seconds,
                "Aurora FSK diversity lost the parallel bank's throughput benefit");
            auto invalid=p;
            invalid.fsk_observations=2;
            rejects([&]{validate(invalid);});
            invalid=p;
            invalid.channel=Channel::acoustic;
            rejects([&]{validate(invalid);});
            apply_fsk_mode(invalid,"2-125spacing_15.625rate-FSK");
            require(invalid.fsk_observations==1,
                "Manual Fast FSK did not reset the automatic diversity schedule");
        }
        rejects([&]{resolve_generous_snr_preset(bank,0.,40,aurora,policy);});
    }
    rejects([&]{validate_fast_expected_snr(wide_pair,wide_budget.design_snr_db,aurora);});
    const auto modeled_pair=resolve_snr_preset(Channel::acoustic_short,-5.3,aurora);
    require(modeled_pair.profile.fsk_groups==1&&modeled_pair.profile.fsk_spacing_hz==125.,
        "The ordinary FSK timing floor preempted the lower-SNR Short wide pair");
    rejects([&]{validate_fast_expected_snr(wide_pair,-6.,aurora);});
}

void check_acoustic_generous_coverage() {
    rejects([] { (void)tuning::parse_fast_spread_preset("room-echo"); });
    constexpr std::array numbered{
        std::pair{20.,0U},std::pair{10.,20U},std::pair{0.,40U},std::pair{-10.,40U},
        std::pair{-20.,40U},std::pair{-30.,40U}};
    std::size_t admitted=0,compared=0,extended_dense=0;
    const auto check_spread=[&](tuning::SpreadPreset spread) {
        ChannelAssumptions assumptions;
        assumptions.delay_ms=spread.delay_ms;
        assumptions.doppler_hz=spread.doppler_hz;
        assumptions.baseband_ppm=100.;
        assumptions.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
        const auto short_tested=resolve_snr_preset(Channel::acoustic_short,22.,assumptions);
        const auto bulk_tested=resolve_snr_preset(Channel::acoustic,25.,assumptions);
        require(bulk_tested.profile.channel==Channel::acoustic&&bulk_tested.expected_snr_db==25.,
            "Bulk changed its logical profile or Tested reference");
        if(spread.id=="ft8-disturbed") {
            const auto& p=bulk_tested.profile;
            require(uses_short_acoustic_waveform(p)&&p.modulation==ModulationFamily::qam&&
                !p.acoustic_ofdm&&p.constellation==4&&p.symbol_rate==125.&&p.interleave_depth==4,
                "Bulk HF Common Tested lost the qualified compact 4-QAM fallback");
            const auto forced=resolve_snr_preset(Channel::acoustic,25.,assumptions,OfdmPolicy::disabled);
            require(profile_id(forced.profile)==profile_id(p)&&forced.expected_snr_db==25.&&
                forced.profile.channel==Channel::acoustic&&!forced.profile.acoustic_ofdm,
                "Bulk HF Common Force Disable lost the qualified compact waveform");
            validate_receiver_assumptions(forced.profile,assumptions);
            validate_fast_expected_snr(forced.profile,forced.expected_snr_db,assumptions);
            for(const auto& [snr,loss]:std::array{std::pair{20.,0U},std::pair{10.,20U}}) {
                const auto selected=resolve_generous_snr_preset(forced,snr,loss,assumptions,OfdmPolicy::disabled);
                require(unreserved_id(selected.profile)==profile_id(forced.profile),
                    "Bulk HF Common Force Disable Generous lost the Tested compact waveform");
            }
        }
        const auto resolve=[&](const SnrPreset& tested,double snr,unsigned loss,bool baseline)->std::optional<SnrPreset> {
            try {return resolve_generous_snr_preset(tested,snr,loss,assumptions,OfdmPolicy::automatic,baseline);}
            catch(const Error&) {return {};}
        };
        const auto compare=[&](double short_snr,double bulk_snr,unsigned loss,bool baseline) {
            const auto short_result=resolve(short_tested,short_snr,loss,baseline);
            const auto bulk_result=resolve(bulk_tested,bulk_snr,loss,baseline);
            require(bool(short_result)==bool(bulk_result),"Bulk and Short Generous disagree on acoustic eligibility");
            ++compared;
            if(!bulk_result)return;
            ++admitted;
            require(bulk_result->profile.channel==Channel::acoustic&&
                bulk_result->generous->declared_snr_db==bulk_snr&&
                bulk_result->generous->bandwidth_loss_percent==20+loss,
                "Bulk Generous changed its channel or declared margin");
            validate_fast_expected_snr(bulk_result->profile,bulk_result->expected_snr_db,assumptions);
            validate_receiver_assumptions(bulk_result->profile,assumptions);
            const auto& p=bulk_result->profile;
            if(spread.id=="ft8-disturbed"&&(baseline||bulk_snr==20.||bulk_snr==10.)) {
                require(unreserved_id(p)==profile_id(bulk_tested.profile),
                    "Bulk HF Common Generous changed the qualified compact 4-QAM waveform");
            }
            if(p.ofdm_long_delay&&uses_short_acoustic_waveform(p)) {
                const auto spacing=[](const Profile& profile) {
                    const auto tiles=total_interval_symbols(profile,cycle_intervals(profile));
                    return (tiles/long_delay_data_observations)*profile.ofdm_fft_size;
                };
                const auto burst_span=3ULL*p.sample_rate+p.ofdm_fft_size+p.ofdm_receiver_memory_samples;
                require(p.interleave_depth>short_result->profile.interleave_depth&&spacing(p)>=burst_span,
                    "Bulk dense observations overlap the same three-second interruption");
                auto shallower=p;
                --shallower.interleave_depth;
                require(spacing(shallower)<burst_span,"Bulk dense interleave depth exceeds the required reserve");
                require(estimate_transmission(p,false,50000000).source_bps>=
                    estimate_transmission(short_result->profile,false,50000000).source_bps,
                    "Bulk dense interleaving lowered the sustained payload rate");
                ++extended_dense;
            }
            if(spread.id=="none"&&bulk_snr==10.) {
                require(!uses_short_acoustic_waveform(p)&&p.ldpc_frame_bits==64800&&p.ofdm_interleaved&&
                    estimate_transmission(p,false,50000000).source_bps>
                        2.*estimate_transmission(short_result->profile,false,50000000).source_bps,
                    "Clean Bulk G10 lost its qualified high-throughput diversity geometry");
            }
        };
        compare(short_tested.expected_snr_db,bulk_tested.expected_snr_db,0,true);
        for(const auto& [snr,loss]:numbered)compare(snr,snr,loss,false);
    };
    for(const auto& spread:tuning::spread_presets())check_spread(tuning::parse_fast_spread_preset(spread.id));
    check_spread(tuning::fast_acoustic_worst_spread);
    check_spread(tuning::fast_hf_common_spread);
    require(compared==91&&admitted>=45,"Common acoustic Generous coverage regressed below the live-qualified matrix");
    require(extended_dense>=6,"Bulk dense burst coverage regressed below the current set");
}
}
int main() {try {
    check_generous_presets();
    check_ssb_expected_geometry();
    check_fm_expected_geometry();
    check_tuned_radio_declarations();
    check_generous_fsk_presets();
    check_acoustic_generous_coverage();
    for(const auto channel:{Channel::wire,Channel::acoustic,Channel::ssb}) {
        const auto options=expected_snr_options(channel);
        const auto nominal=channel==Channel::wire?65.:channel==Channel::acoustic?13.:20.;
        const auto top=channel==Channel::ssb?62.:channel==Channel::acoustic?30.:70.;
        const auto bottom=nominal-40.;
        require(default_expected_snr(channel)==(channel==Channel::wire?70.:channel==Channel::ssb?62.:channel==Channel::acoustic?25.:20.),
            "Default expected SNR changed");
        require(std::find(options.begin(),options.end(),default_expected_snr(channel))!=options.end(),
            "Default expected SNR missing from options");
        require(options.front()==top&&options.back()>=bottom&&options.back()<top,
            "SNR menu includes an unsupported lower operating margin or omits its supported upper bound");
        require(std::is_sorted(options.begin(),options.end(),std::greater<>()),"SNR menu is not descending");
        require(std::adjacent_find(options.begin(),options.end())==options.end(),"duplicate SNR options");
        if(channel!=Channel::wire)
            require(profile_id(resolve_snr_preset(channel,nominal).profile)==profile_id(profile(channel)),"nominal profile changed");
        if(channel==Channel::ssb)for(double snr:{23.,26.,30.,33.,36.,40.})
            require(std::find(options.begin(),options.end(),snr)!=options.end(),"Strong SSB Expected SNR missing");
        auto previous=std::numeric_limits<double>::infinity();
        for(const auto snr:options) {
            const auto preset=resolve_snr_preset(channel,snr);const auto& p=preset.profile;
            validate(p);
            validate_fast_expected_snr(p,snr);
            validate_fast_cn0(p,snr+10.*std::log10(preset.reference_bandwidth_hz));
            require(p.capacity_mode&&!p.robust&&p.channel==channel,"preset lost channel/LDPC/sparseRS");
            check_single_carrier_training(p);
            check_preamble_duration(p);
            require(p.code_rate!=CodeRate::half||p.constellation<=16,"Auto selected unqualified dense rate-1/2 QAM");
            const auto bandwidth=occupied_bandwidth_hz(p);
            if(snr<nominal) {
                const auto canonical=std::ldexp(p.acoustic_ofdm?p.ofdm_high_hz:p.symbol_rate,20);
                require(canonical==std::floor(canonical),"computed preset is not canonical across peer math libraries");
            }
            require(bandwidth<=preset.reference_bandwidth_hz+1e-8,"preset escaped reference band");
            const auto actual=estimate_transmission(p,false,50000000).source_bps;
            if(channel==Channel::ssb)
                require(p.ldpc_frame_bits==(snr>=nominal&&snr<30.?16200U:64800U),"SSB SNR preset selected the wrong frame size");
            // The room point is independently chosen for measured echo
            // tolerance. The SSB transition also changes families.
            // Check monotonicity across comparable selections.
            require(actual<=previous+1e-7,"lower SNR increased bulk throughput within the preset family");
            previous=(channel==Channel::ssb&&snr==nominal)||
                (channel==Channel::acoustic&&snr==default_expected_snr(channel))?
                std::numeric_limits<double>::infinity():actual;
            const auto shannon=preset.reference_bandwidth_hz*std::log2(1+std::pow(10.,snr/10.));
            require(actual<shannon,"preset exceeds reference-band Gaussian capacity");
            const auto selected=snr+10*std::log10(preset.reference_bandwidth_hz/bandwidth);
            if(snr<nominal&&!p.acoustic_ofdm)require(selected>=12.99,"weak SC preset ignores marker SNR requirement");
            if(snr<0)require(bandwidth<preset.reference_bandwidth_hz,"negative reference SNR needs narrower waveform");
            const auto rates=symbol_rate_options(p);
            require(rates.front().id=="auto","Auto rate missing");
            const auto current=symbol_rate_option_id(p);
            require(std::any_of(rates.begin(),rates.end(),[&](const auto& r){return r.id==current;}),"actual timing missing from menu");
            require(profile_id(apply_symbol_rate_option(p,current))==profile_id(p),"rate ID loses exact fractional baud");
            for(const auto& option:rates) {
                const auto q=apply_symbol_rate_option(p,option.id);
                require(q.constellation==p.constellation&&q.code_rate==p.code_rate&&q.interleave_depth==p.interleave_depth,
                    "manual symbol-rate override changed coding");
                require(q.acoustic_ofdm||q.modulation==ModulationFamily::fsk||q.symbol_rate>=64.,
                    "single-carrier rate menu exposed unsupported timing below 64 baud");
            }
            std::cout<<channel_name(channel)<<" "<<snr<<"dB "<<p.constellation<<"QAM "<<code_rate_name(p.code_rate)
                <<" "<<(p.acoustic_ofdm?"OFDM":"SC")<<" "<<bandwidth<<"Hz "<<actual<<"bit/s\n";
        }
        rejects([&]{resolve_snr_preset(channel,top+.1);});
        rejects([&]{resolve_snr_preset(channel,bottom-.1);});
        rejects([&]{resolve_snr_preset(channel,std::numeric_limits<double>::quiet_NaN());});
        rejects([&]{resolve_snr_preset(channel,std::numeric_limits<double>::infinity());});
    }
    // Channel IDs and the other capacity frame defaults remain stable.
    require(static_cast<unsigned>(Channel::wire)==0&&static_cast<unsigned>(Channel::ssb)==1&&
        static_cast<unsigned>(Channel::fm)==2&&static_cast<unsigned>(Channel::acoustic)==3,
        "existing channel identity changed");
    for(const auto channel:{Channel::wire,Channel::ssb,Channel::fm,Channel::acoustic}) {
        require(profile(channel).ldpc_frame_bits==(channel==Channel::ssb?16200U:64800U)&&profile(channel).ofdm_training_blocks==16,
            "existing channel frame/training geometry changed");
        auto invalid=profile(channel);invalid.ldpc_frame_bits=16200;
        if(channel!=Channel::ssb)rejects([&]{validate(invalid);});
        invalid=profile(channel);invalid.ofdm_training_blocks=6;
        rejects([&]{validate(invalid);});
    }
    auto impossible_wire=profile(Channel::wire);
    rejects([&]{validate_fast_expected_snr(impossible_wire,13.);});
    validate_fast_expected_snr(impossible_wire,65.);
    auto below_baud=profile(Channel::wire);below_baud.symbol_rate=63.;
    rejects([&]{validate_fast_expected_snr(below_baud,65.);});
    const auto narrow_short=resolve_snr_preset(Channel::acoustic_short,-16).profile;
    validate_fast_expected_snr(narrow_short,-16.);
    const auto short_cn0=-16.+10.*std::log10(expected_snr_reference_band(Channel::acoustic_short).bandwidth_hz());
    validate_fast_cn0(narrow_short,short_cn0);
    auto floor_fsk=capacity_profile(Channel::wire);
    apply_fsk_mode(floor_fsk,fsk_modes().front().id);
    constexpr double fsk_floor=40.5;
    rejects([&]{validate_fast_cn0(floor_fsk,fsk_floor-0.1);});
    validate_fast_cn0(floor_fsk,fsk_floor);
    auto short_fsk=capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(short_fsk,fsk_modes().front().id);
    rejects([&]{validate_fast_expected_snr(short_fsk,-6.);});
    validate_fast_expected_snr(short_fsk,0.);
    auto ofdm_lock=resolve_snr_preset(Channel::acoustic,3.).profile;
    const auto first_bin=std::ceil(ofdm_lock.ofdm_low_hz*ofdm_lock.ofdm_fft_size/ofdm_lock.sample_rate);
    const auto last_bin=std::floor(ofdm_lock.ofdm_high_hz*ofdm_lock.ofdm_fft_size/ofdm_lock.sample_rate);
    const auto active_bins=last_bin-first_bin+1.;
    const auto useful_seconds=static_cast<double>(ofdm_lock.ofdm_fft_size)/ofdm_lock.sample_rate;
    const auto lock_boundary=6.-10.*std::log10(expected_snr_reference_band(Channel::acoustic).bandwidth_hz())+
        10.*std::log10(active_bins/useful_seconds);
    rejects([&]{validate_fast_expected_snr(ofdm_lock,lock_boundary);});
    validate_fast_expected_snr(ofdm_lock,lock_boundary+.1);
    auto long_memory=ofdm_lock;long_memory.ofdm_receiver_memory_samples=long_memory.ofdm_fft_size;
    rejects([&]{validate_fast_expected_snr(long_memory,lock_boundary);});
    validate_fast_expected_snr(long_memory,lock_boundary+.1);
    require(profile_id(ofdm_lock)==profile_id(long_memory)&&
        transmission_samples(ofdm_lock,cycle_intervals(ofdm_lock))==
            transmission_samples(long_memory,cycle_intervals(long_memory)),
        "OFDM receiver equalizer memory changed the peer identity or emitted samples");
    const auto short_ssb=capacity_profile(Channel::ssb);
    auto ssb=short_ssb;ssb.ldpc_frame_bits=64800;
    // Each sixteen-symbol QPSK group reserves two anchor labels, leaving
    // 1792 logical FEC bits in each 2048-bit physical interval.
    constexpr auto short_intervals=(16200+1792-1)/1792;
    require(profile_id(short_ssb)!=profile_id(ssb) && cycle_intervals(short_ssb)==short_intervals &&
        capacity_coded_bits(short_ssb)==16200 && capacity_information_bytes(short_ssb)==900 &&
        preamble_symbols(short_ssb)==preamble_symbols(ssb) &&
        total_interval_symbols(short_ssb,short_intervals)==total_interval_symbols(ssb,short_intervals),
        "Standard short SSB LDPC must retain its waveform and bind the line-coded interval count");
    auto local_short=short_ssb;local_short.sample_rate=44100;local_short.amplitude=.1;
    require(profile_id(normalize_ssb_frame_size(local_short))==profile_id(short_ssb),
        "Local PCM settings or matching manual geometry changed the short SSB wire identity");
    auto manual_ssb=short_ssb;manual_ssb.constellation=4096;manual_ssb.code_rate=CodeRate::eight_ninths;
    const auto promoted=normalize_ssb_frame_size(manual_ssb);
    require(promoted.ldpc_frame_bits==64800 && promoted.constellation==4096 &&
        promoted.code_rate==CodeRate::eight_ninths && profile_id(promoted)!=profile_id(short_ssb),
        "An explicit high-rate SSB edit did not select its ordinary capacity frame");
    const auto narrowed=apply_symbol_rate_option(short_ssb,"sc:1000");
    require(narrowed.symbol_rate==1000 && narrowed.ldpc_frame_bits==64800 &&
        apply_symbol_rate_option(short_ssb,"auto").ldpc_frame_bits==16200,
        "A manual SSB timing change did not preserve the appropriate frame size");
    const auto short_rates=symbol_rate_options(short_ssb);
    require(std::ranges::any_of(short_rates,[](const auto& option){return option.id=="sc:1000";}),
        "Short SSB hid a valid manual timing choice");
    auto short_ssb_qam=short_ssb;short_ssb_qam.constellation=16;
    rejects([&]{validate(short_ssb_qam);});
    auto unsupported_ssb=short_ssb;unsupported_ssb.pilot_spacing_symbols=64;
    rejects([&]{validate(unsupported_ssb);});
    require(parse_channel("acoustic-short")==Channel::acoustic_short&&
        channel_name(Channel::acoustic_short)=="acoustic-short", "short profile name is not canonical");
    const auto short_room_snr=default_expected_snr(Channel::acoustic_short);
    require(short_room_snr==22.,"short profile lost its room SNR");
    const auto short_room=resolve_snr_preset(Channel::acoustic_short,short_room_snr).profile;
    require(short_room.acoustic_ofdm&&short_room.constellation==4&&short_room.code_rate==CodeRate::half&&
        short_room.ldpc_frame_bits==1944&&short_room.interleave_depth==2&&short_room.ofdm_fft_size==8192&&
        short_room.ofdm_receiver_memory_samples==4096&&short_room.ofdm_low_hz==500.&&short_room.ofdm_high_hz==18000.&&
        short_room.ofdm_interleaved&&supports_ofdm_interleaving(short_room),
        "short profile did not retain its room geometry with time/frequency interleaving");
    require(apply_symbol_rate_option(short_room,"ofdm:4096").ofdm_interleaved,
        "a compatible explicit Short OFDM rate lost time/frequency interleaving");
    auto uniform_short=short_room;uniform_short.ofdm_interleaved=false;
    require(profile_id(short_room)!=profile_id(uniform_short),
        "interleaved and consecutive OFDM schedules share the same waveform identity");
    auto interleaved_qam=short_room;interleaved_qam.constellation=16;
    require(supports_ofdm_interleaving(interleaved_qam),
        "OFDM interleaving was restricted to a particular constellation");
    interleaved_qam=short_room;interleaved_qam.ofdm_low_hz=3600.;
    require(supports_ofdm_interleaving(interleaved_qam),
        "OFDM interleaving was restricted to the acoustic Short passband");
    auto incompatible_loading=short_room;incompatible_loading.acoustic_ofdm=false;
    require(!supports_ofdm_interleaving(incompatible_loading),
        "single-carrier profile was reported as OFDM interleaving compatible");
    auto room_fsk=short_room;
    apply_fsk_mode(room_fsk,fsk_modes().front().id);
    require(!room_fsk.ofdm_interleaved,"switching to FSK retained OFDM interleaving");
    require(estimate_transmission(short_room,true,116).seconds<13.&&
        estimate_transmission(short_room,false,116,true).seconds<13.,
        "short room profile exceeds its authenticated airtime target");
    const auto short_options=expected_snr_options(Channel::acoustic_short);
    require(short_options.front()==30.&&
        std::find(short_options.begin(),short_options.end(),default_expected_snr(Channel::acoustic_short))!=short_options.end(),
        "short acoustic menu lost its supported top or default choice");
    for(const auto unsupported_snr:{-20.,-23.,-26.,-27.})
        require(std::find(short_options.begin(),short_options.end(),unsupported_snr)==short_options.end(),
            "short acoustic menu retained a preset below its admitted marker margin");
    for(const auto snr:short_options) {
        const auto selection=resolve_snr_preset(Channel::acoustic_short,snr);
        const auto& p=selection.profile;validate(p);
        validate_fast_expected_snr(p,snr);
        require(p.channel==Channel::acoustic_short&&p.capacity_mode&&
            p.interleave_depth>=1&&p.interleave_depth<=16&&!p.compact_convolutional,
            "short preset lost its fixed LDPC coding geometry");
        check_single_carrier_training(p);
        check_preamble_duration(p);
        require(p.code_rate==CodeRate::half||p.code_rate==CodeRate::two_thirds||
            p.code_rate==CodeRate::three_quarters,
            "short preset selected an unsupported coding rate");
        require(p.acoustic_ofdm?(p.ofdm_training_blocks>=6&&p.ofdm_training_blocks<=16):p.ofdm_training_blocks==16,
            "short preset training count is outside its locally fixed geometry");
        require(occupied_bandwidth_hz(p)<=17500,"short acoustic preset escaped reference band");
        const auto in_band_snr=snr+10*std::log10(selection.reference_bandwidth_hz/occupied_bandwidth_hz(p));
        if(snr==-10||snr==-13||snr==-16) {
            require(!p.acoustic_ofdm&&p.constellation==4&&compact_acoustic_framing(p)&&in_band_snr>=5.99,
                "weak clean acoustic-short preset lost its locally supported QPSK marker budget");
        }
        const auto rate=symbol_rate_option_id(p);
        require(profile_id(apply_symbol_rate_option(p,rate))==profile_id(p),"short rate roundtrip changed identity");
        const auto automatic=apply_symbol_rate_option(p,"auto");validate(automatic);
        require(automatic.code_rate==p.code_rate&&!automatic.compact_convolutional&&
            automatic.interleave_depth==p.interleave_depth,"short Auto rate discarded fixed coding choices");
        require(estimate_transmission(p,false,2800).seconds>=6,"short estimate omitted physical absence");
        require(estimate_transmission(p,true,0).seconds>=10.0,
            "short preset does not preserve the 10-second minimum transmit time");
        if(snr>=-6)require(estimate_transmission(p,true,60).seconds>=10.,
            "short keyed transfer lost its minimum-duration guard");
        if(compact_acoustic_framing(p)&&!p.acoustic_ofdm)require(p.symbol_rate<=1000,
            "short acoustic single carrier exceeds its qualified echo span");
        std::cout<<"acoustic-short "<<snr<<"dB "<<p.constellation<<"QAM "
            <<(p.acoustic_ofdm?double(p.sample_rate)/p.ofdm_fft_size:p.symbol_rate)
            <<"baud reference="<<selection.reference_bandwidth_hz<<"Hz occupied="
            <<occupied_bandwidth_hz(p)<<"Hz predicted_inband="<<in_band_snr<<"dB\n";
    }
    const auto weak_short=resolve_snr_preset(Channel::acoustic_short,-6).profile;
    require(source_bootstrap_framing(weak_short)&&!weak_short.compact_convolutional&&
        weak_short.ldpc_frame_bits==1944&&!weak_short.acoustic_ofdm&&weak_short.constellation==4&&
        weak_short.code_rate==CodeRate::two_thirds&&weak_short.interleave_depth==1&&
        cycle_intervals(weak_short)==1,
        "clean -6 dB short preset lost its fixed single-carrier source-bootstrap format");
    const auto weak_estimate=estimate_transmission(weak_short,false,60);
    const auto private_estimate=estimate_transmission(weak_short,true,60);
    check_preamble_duration(weak_short);
    require(weak_short.pilot_spacing_symbols==32&&
        weak_short.symbol_rate>=900.&&weak_estimate.intervals==1&&
        private_estimate.intervals==2&&private_estimate.seconds>weak_estimate.seconds&&
        end_silence_samples(weak_short)>=6ULL*weak_short.sample_rate,
        "clean short preset lost its source/tag airtime accounting or scored quiet tail");
    require(source_bytes_per_group(weak_short,false)==94&&capacity_source_bytes_per_cycle(weak_short,false)==93&&
            source_bytes_per_group(weak_short,true)==112&&capacity_source_bytes_per_cycle(weak_short,true)==111,
        "short public and private source widths disagree with their bootstrap layouts");
    auto weak_previous=weak_short;weak_previous.code_rate=CodeRate::three_quarters;
    require(estimate_transmission(weak_short,false,60).samples==
            estimate_transmission(weak_previous,false,60).samples&&
            profile_id(weak_short)!=profile_id(weak_previous),
        "stronger short coding lost minimum airtime or integrity binding");
    const auto lower=resolve_snr_preset(Channel::acoustic_short,-10).profile;
    require(!lower.acoustic_ofdm&&lower.constellation==4&&lower.code_rate==CodeRate::two_thirds&&
            lower.symbol_rate<weak_short.symbol_rate&&lower.symbol_rate>=350.&&
            estimate_transmission(lower,false,0).seconds>=weak_estimate.seconds&&
            profile_id(lower)!=profile_id(weak_short),
        "lower clean short preset failed to narrow its supported waveform while retaining the minimum");
    auto weak_altered=weak_short;weak_altered.ldpc_frame_bits=1296;
    require(profile_id(weak_short)!=profile_id(weak_altered),"small LDPC size missing from profile identity");
    for(const auto channel:{Channel::wire,Channel::ssb,Channel::fm,Channel::acoustic}) {
        weak_altered=weak_short;weak_altered.channel=channel;
        rejects([&]{validate(weak_altered);});
    }
    weak_altered=weak_short;weak_altered.constellation=16;
    rejects([&]{validate(weak_altered);});
    weak_altered=weak_short;weak_altered.interleave_depth=17;
    rejects([&]{validate(weak_altered);});
    weak_altered=apply_symbol_rate_option(weak_short,"sc:100");
    weak_altered.code_rate=CodeRate::two_thirds;
    const auto weak_restored=apply_symbol_rate_option(weak_altered,"auto");
    require(weak_restored.symbol_rate==weak_short.symbol_rate&&weak_restored.ldpc_frame_bits==1944&&
        weak_restored.code_rate==CodeRate::two_thirds,"compact Auto timing discarded manual coding");
    const auto short_default=resolve_snr_preset(Channel::acoustic_short,3).profile;
    require(short_default.acoustic_ofdm&&short_default.constellation==4&&
            short_default.code_rate==CodeRate::half,
        "Short acoustic 3 dB Auto lost its qualified four-point half-rate OFDM geometry");
    for(const double snr:{6.,10.}) {
        const auto selected=resolve_snr_preset(Channel::acoustic_short,snr).profile;
        require(selected.acoustic_ofdm&&selected.constellation==4&&selected.code_rate==CodeRate::half,
            "Short acoustic Auto lost its tested 6/10 dB four-point half-rate OFDM geometry");
    }
    ChannelAssumptions clean;
    clean.baseband_ppm=100.;
    const auto clear_short=resolve_snr_preset(Channel::acoustic_short,-6,clean).profile;
    const auto clean_bounds=receiver_assumption_bounds(clear_short,clean);
    require(clear_short.symbol_rate>900.&&clear_short.constellation==4&&
            clear_short.code_rate==CodeRate::two_thirds&&
            !clean_bounds.sparse_search&&clear_short.symbol_rate>=64.&&clean_bounds.requested.clock_ppm>99.9&&
            clean_bounds.requested.clock_ppm<100.1,
        "Clean short declaration discarded its qualified faster waveform");
    require(profile_id(resolve_snr_preset(Channel::acoustic_short,3,clean).profile)==profile_id(short_default)&&
            profile_id(resolve_snr_preset(Channel::ssb,20,clean).profile)==profile_id(capacity_profile(Channel::ssb)),
        "Clean oscillator declarations changed acoustic or nominal SSB geometry");
    clean.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
    const auto clean_wire=resolve_snr_preset(Channel::wire,36.,clean).profile;
    auto matching_acoustic=resolve_snr_preset(Channel::acoustic,20.,clean).profile;
    require(clean_wire.channel==Channel::wire&&clean_wire.acoustic_ofdm&&
            clean_wire.constellation==64&&clean_wire.code_rate==CodeRate::eight_ninths&&
            clean_wire.interleave_depth==8&&clean_wire.ofdm_fft_size==32768&&
            clean_wire.ofdm_receiver_memory_samples==4096&&
            clean_wire.ofdm_low_hz==350.&&clean_wire.ofdm_high_hz==17800.,
        "Clean cable 36 dB Auto lost its tested OFDM geometry or common passband");
    require(profile_id(clean_wire)!=profile_id(matching_acoustic),
        "Cable OFDM did not bind its channel identity");
    matching_acoustic.channel=Channel::wire;matching_acoustic.constellation=64;
    matching_acoustic.ofdm_low_hz=clean_wire.ofdm_low_hz;
    matching_acoustic.ofdm_high_hz=clean_wire.ofdm_high_hz;
    require(profile_id(clean_wire)==profile_id(matching_acoustic),
        "Cable OFDM geometry differs from the measured acoustic waveform beyond the channel settings");
    validate_receiver_assumptions(clean_wire,clean);
    rejects([&]{resolve_snr_preset(Channel::wire,36.,clean,OfdmPolicy::disabled);});
    const auto wire_single_options=expected_snr_options(Channel::wire,OfdmPolicy::disabled);
    require(std::ranges::find(wire_single_options,36.)==wire_single_options.end(),
        "Unqualified cable single-carrier 36 dB remains an Auto option");
    constexpr unsigned tested_wire_order=cable_apsk_order;
    for(const auto snr:expected_snr_options(Channel::wire)) {
        const auto selected=resolve_snr_preset(Channel::wire,snr,clean).profile;
        const auto dense_order=snr>=70.?tested_wire_order:snr>=65.?1048576U:262144U;
        require(snr>=62.?(!selected.acoustic_ofdm&&selected.constellation==dense_order):
                          (selected.acoustic_ofdm&&selected.constellation==64),
            "Clean cable SNR choice lost its qualified constellation");
    }
    for(const auto snr:expected_snr_options(Channel::wire,OfdmPolicy::disabled)) {
        const auto selected=resolve_snr_preset(Channel::wire,snr,clean,OfdmPolicy::disabled).profile;
        require(!selected.acoustic_ofdm&&selected.constellation<=(snr>=62.?tested_wire_order:4096U)&&
                code_rate_value(selected.code_rate)<=code_rate_value(CodeRate::eight_ninths),
            "Cable Force Disable escaped the qualified single-carrier range");
    }
    const auto calibrated_wire=resolve_snr_preset(Channel::wire,62.,clean).profile;
    require(!calibrated_wire.acoustic_ofdm&&calibrated_wire.constellation==262144&&
            calibrated_wire.amplitude==.126,
        "Explicit 62 dB cable operation lost its calibrated waveform");
    auto wire_wider_clock=clean;wire_wider_clock.baseband_ppm=101.;
    rejects([&]{resolve_snr_preset(Channel::wire,36.,wire_wider_clock);});
    auto wire_rf=clean;wire_rf.shift_hz=1.;
    rejects([&]{resolve_snr_preset(Channel::wire,36.,wire_rf);});
    const auto new_wire=resolve_snr_preset(Channel::wire,default_expected_snr(Channel::wire),clean);
    require(!new_wire.profile.acoustic_ofdm&&uses_cable_apsk(new_wire.profile)&&
            new_wire.profile.constellation==tested_wire_order&&new_wire.profile.code_rate==CodeRate::six_sevenths&&
            new_wire.profile.interleave_depth==16&&new_wire.profile.amplitude==.263729087&&new_wire.profile.burst_parity_cycles==8&&
            new_wire.profile.marker_spacing_intervals==dense_cable_marker_spacing&&
            std::abs(occupied_lower_hz(new_wire.profile)-350.)<1e-6&&
            std::abs(occupied_upper_hz(new_wire.profile)-17800.)<1e-6,
        "Tested cable lost its common single-carrier geometry or 17.45 kHz passband");
    check_wire_sample_rates(new_wire.profile);
    require(estimate_transmission(new_wire.profile,true,50'000'000).source_bps>307'000.,
        "Tested cable dropped below its qualified bulk transfer rate");
    auto manual_wide_wire=cable_tested_qam_profile();
    manual_wide_wire.carrier_hz=9950.;
    manual_wide_wire.symbol_rate=19300./(1.+manual_wide_wire.rolloff);
    validate(manual_wide_wire);
    check_wire_sample_rates(manual_wide_wire);
    auto ordinary_wire=profile(Channel::wire);
    ordinary_wire.sample_rate=44100;
    ordinary_wire.carrier_hz=manual_wide_wire.carrier_hz;
    ordinary_wire.symbol_rate=manual_wide_wire.symbol_rate;
    rejects([&]{validate(ordinary_wire);});
    auto wire_fade=clean;wire_fade.delay_ms=.5;
    auto wire_doppler=clean;wire_doppler.doppler_hz=.5;
    auto wire_fsk=profile(Channel::wire);
    apply_fsk_mode(wire_fsk,"4-31.25spacing_31.25rate-FSK");
    for(const auto& spread:{wire_fade,wire_doppler}) {
        rejects([&]{resolve_snr_preset(Channel::wire,62.,spread);});
        rejects([&]{resolve_generous_snr_preset(new_wire,20.,0,spread);});
        rejects([&]{validate_receiver_assumptions(new_wire.profile,spread);});
        rejects([&]{validate_receiver_assumptions(wire_fsk,spread);});
    }
    for(const auto snr:{3.,6.,10.,20.}) {
        const auto fm=resolve_snr_preset(Channel::fm,snr,clean).profile;
        require(fm.channel==Channel::fm&&fm.modulation==ModulationFamily::qam&&
            profile_id(fm)!=profile_id(clean_wire),
            "FM lost a previously usable flat-noise QAM point or its channel identity");
        validate_receiver_assumptions(fm,clean);
        validate_fast_expected_snr(fm,snr,clean);
    }
    const auto standard_ssb=profile(Channel::ssb);
    const auto strong_ssb=resolve_snr_preset(Channel::ssb,30.,clean).profile;
    require(profile_id(resolve_snr_preset(Channel::ssb,29.999,clean).profile)==profile_id(standard_ssb),
        "Unqualified SSB SNR selected the strong flat waveform");
    require(!strong_ssb.acoustic_ofdm&&strong_ssb.constellation==64&&strong_ssb.symbol_rate==750.&&
            strong_ssb.rolloff==.5&&strong_ssb.code_rate==CodeRate::three_quarters&&
            strong_ssb.ldpc_frame_bits==64800&&strong_ssb.pilot_spacing_symbols==16&&
            strong_ssb.marker_spacing_intervals==1&&strong_ssb.interleave_depth==1&&
            estimate_transmission(strong_ssb,false,50'000'000).source_bps>
                estimate_transmission(standard_ssb,false,50'000'000).source_bps*1.4,
        "Strong flat SSB profile lost its qualified timing or material bit-rate gain");
    require(profile_id(resolve_snr_preset(Channel::ssb,40.,clean,OfdmPolicy::disabled).profile)==
            profile_id(strong_ssb),"Force Disable changed the qualified flat SSB waveform");
    validate_receiver_assumptions(strong_ssb,clean);
    auto wider_clock=clean;
    wider_clock.baseband_ppm=101.;
    require(profile_id(resolve_snr_preset(Channel::ssb,40.,wider_clock).profile)==profile_id(standard_ssb),
        "Wider clock declaration selected an unqualified strong SSB waveform");
    auto shifted_phase=clean;
    shifted_phase.shift_hz=30e6;
    shifted_phase.shift_phase_rad_sqrt_s=.01*std::numbers::pi/180.;
    require(profile_id(resolve_snr_preset(Channel::ssb,40.,shifted_phase).profile)==profile_id(standard_ssb),
        "Differential RF phase selected an unqualified strong SSB waveform");
    const auto standard_acoustic=profile(Channel::acoustic);
    const auto strong_acoustic=resolve_snr_preset(Channel::acoustic,20.,clean).profile;
    require(profile_id(resolve_snr_preset(Channel::acoustic,19.999,clean).profile)==profile_id(standard_acoustic),
        "Acoustic Auto selected rate 8/9 below its tested SNR");
    require(strong_acoustic.code_rate==CodeRate::eight_ninths&&
            estimate_transmission(strong_acoustic,true,525000).source_bps>
                1.07*estimate_transmission(standard_acoustic,true,525000).source_bps,
        "Strong acoustic Auto lost its measured payload-rate improvement");
    auto standard_rate=strong_acoustic;
    standard_rate.code_rate=standard_acoustic.code_rate;
    require(profile_id(standard_rate)==profile_id(standard_acoustic),
        "Strong acoustic Auto changed OFDM timing, constellation or framing");
    validate_receiver_assumptions(strong_acoustic,clean);
    auto wider_phase=clean;
    wider_phase.baseband_phase_rad_sqrt_s=.501*std::numbers::pi/180.;
    require(profile_id(resolve_snr_preset(Channel::acoustic,30.,wider_phase).profile)==profile_id(standard_acoustic)&&
            profile_id(resolve_snr_preset(Channel::acoustic,30.,wider_clock).profile)==profile_id(standard_acoustic)&&
            profile_id(resolve_snr_preset(Channel::acoustic,30.,shifted_phase).profile)==profile_id(standard_acoustic),
        "Acoustic Auto selected rate 8/9 outside the exercised oscillator envelope");
    auto common=clean;
    common.delay_ms=2.;common.doppler_hz=1.;
    const auto tracked=spread_qpsk_profile(Channel::ssb,common);
    require(tracked&&tracked->symbol_rate==175.&&tracked->constellation==4&&
        tracked->ldpc_frame_bits==16200&&minimum_preamble_seconds(*tracked)==40,
        "The HF Common declaration did not resolve to bounded SSB QPSK timing");
    validate_receiver_assumptions(*tracked,common);
    validate_fast_expected_snr(*tracked,20.);
    rejects([&]{validate_fast_expected_snr(*tracked,19.);});
    require(profile_id(resolve_snr_preset(Channel::ssb,20.,common).profile)==profile_id(*tracked),
        "Auto selected slower FSK despite qualified HF Common QPSK");
    const auto high_common=resolve_snr_preset(Channel::ssb,40.,common,OfdmPolicy::disabled);
    require(high_common.expected_snr_db==40.&&high_common.reference_bandwidth_hz==2400.&&
            !high_common.profile.acoustic_ofdm&&high_common.profile.modulation==ModulationFamily::qam&&
            high_common.profile.constellation==16&&high_common.profile.symbol_rate==125.,
        "Strong SSB assumption lost tracked 16-QAM or its original reference band");
    validate_receiver_assumptions(high_common.profile,common);
    auto wider=common;wider.delay_ms=2.01;
    rejects([&]{validate_receiver_assumptions(*tracked,wider);});
    auto unqualified_order=high_common.profile;unqualified_order.symbol_rate=tracked->symbol_rate;
    rejects([&]{validate_receiver_assumptions(unqualified_order,common);});
    auto prior=*tracked;prior.symbol_rate=125.;
    require(estimate_transmission(*tracked,true,50000000).source_bps>
            1.35*estimate_transmission(prior,true,50000000).source_bps,
        "Revised Common QPSK missed its qualified payload-rate gain");
    rejects([&]{resolve_snr_preset(Channel::ssb,62.1,common);});
    rejects([&]{validate_fast_expected_snr(high_common.profile,25.);});
    require(profile_id(resolve_snr_preset(Channel::ssb,23.,common).profile)==profile_id(*tracked),
        "Auto promoted tracked 16-QAM below its service floor");
    const auto fallback=resolve_snr_preset(Channel::ssb,19.,common).profile;
    require(fallback.modulation==ModulationFamily::fsk&&fallback.fsk_tones==4&&
            fallback.fsk_spacing_hz==31.25,
        "Auto did not select normal four-tone FSK below qualified QPSK support");
    auto typical=common;typical.delay_ms=1.;typical.doppler_hz=.5;
    for(const auto channel:{Channel::acoustic,Channel::acoustic_short}) {
        auto corner=common;
        corner.baseband_ppm=450.;
        const auto selected=resolve_snr_preset(channel,0.,corner).profile;
        require(selected.modulation==ModulationFamily::fsk&&selected.fsk_tones==4&&
                selected.fsk_spacing_hz==31.25&&
                profile_id(selected)==profile_id(resolve_snr_preset(channel,0.,corner,OfdmPolicy::disabled).profile),
            "The supported 0 dB diffuse acoustic point did not resolve to four-tone FSK");
        validate_receiver_assumptions(selected,corner);
        validate_fast_expected_snr(selected,0.);
        rejects([&]{resolve_snr_preset(channel,-3.,corner);});
        auto excessive_delay=corner;excessive_delay.delay_ms=2.01;
        rejects([&]{resolve_snr_preset(channel,0.,excessive_delay);});
        auto excessive_doppler=corner;excessive_doppler.doppler_hz=1.01;
        rejects([&]{resolve_snr_preset(channel,0.,excessive_doppler);});
        auto excessive_frequency=corner;
        excessive_frequency.shift_ppm=1.;excessive_frequency.shift_hz=3e6;
        rejects([&]{resolve_snr_preset(channel,0.,excessive_frequency);});
        auto excessive_phase=corner;
        excessive_phase.baseband_phase_rad_sqrt_s=1.*std::numbers::pi/180.;
        rejects([&]{resolve_snr_preset(channel,0.,excessive_phase);});
    }
    const auto faster=spread_qpsk_profile(Channel::ssb,typical);
    require(faster&&faster->symbol_rate==250.,"HF Typical did not retain the faster admitted timing");
    require(profile_id(resolve_snr_preset(Channel::ssb,20.,typical).profile)==profile_id(*faster),
        "Auto did not select the fastest qualified HF Typical QPSK timing");
    for(const auto c:{Channel::acoustic,Channel::acoustic_short}) {
        const auto acoustic_floor_adjustment=10.*std::log10(2400./17500.);
        const auto qpsk_floor=20.+acoustic_floor_adjustment;
        const auto qam16_floor=26.+acoustic_floor_adjustment;
        const auto qpsk=resolve_snr_preset(c,qpsk_floor,typical);
        const auto qam16=resolve_snr_preset(c,qam16_floor+.01,typical,OfdmPolicy::disabled);
        require(qpsk.reference_bandwidth_hz==17500.&&qam16.reference_bandwidth_hz==17500.&&
            qpsk.profile.constellation==4&&qam16.profile.constellation==16&&
            qpsk.profile.symbol_rate==250.&&qam16.profile.symbol_rate==250.&&
            qpsk.profile.carrier_hz==4000.&&qam16.profile.carrier_hz==4000.&&
            !qpsk.profile.acoustic_ofdm&&!qam16.profile.acoustic_ofdm,
            "Acoustic spread did not resolve to the reference-band-adjusted tracked QAM geometry");
        for(const auto& p:{qpsk.profile,qam16.profile}) {
            require(p.ldpc_frame_bits==16200&&p.pilot_spacing_symbols==16&&
                minimum_preamble_seconds(p)==40&&profile_id(p)==profile_id(apply_symbol_rate_option(p,"auto")),
                "Tracked acoustic QAM did not retain its public training and timing");
            check_preamble_duration(p);
            validate_receiver_assumptions(p,typical);
            rejects([&]{validate_receiver_assumptions(p,common);});
            auto fast=p;fast.symbol_rate=500.;
            rejects([&]{validate_receiver_assumptions(fast,typical);});
        }
        require(interval_symbols(qam16.profile)==sync_symbols+1024&&
            estimate_transmission(qam16.profile,false,50000000).source_bps>
                1.7*estimate_transmission(qpsk.profile,false,50000000).source_bps,
            "Tracked acoustic QAM lost its positive marker or throughput");
        validate_fast_expected_snr(qam16.profile,qam16_floor+.01);
        rejects([&]{validate_fast_expected_snr(qam16.profile,qam16_floor-.01);});
        rejects([&]{validate_fast_expected_snr(qpsk.profile,qpsk_floor-.01);});
        const auto common_qam=spread_qpsk_profile(c,common);
        if(c==Channel::acoustic_short) {
            require(common_qam&&!common_qam->acoustic_ofdm&&common_qam->symbol_rate==125.&&
                common_qam->carrier_hz==1500.&&common_qam->ldpc_frame_bits==1944,
                "HF Common did not qualify the compact lower-band Short tracker");
            const auto selected=resolve_snr_preset(c,22.,common,OfdmPolicy::disabled).profile;
            require(profile_id(selected)==profile_id(*common_qam),
                "Short HF Common lost the compact tracker with OFDM disabled");
            auto reserve=common;
            reserve.delay_ms=2.4;reserve.doppler_hz=1.2;
            validate_receiver_assumptions(selected,reserve);
            auto over=reserve;over.delay_ms=2.401;
            rejects([&]{validate_receiver_assumptions(selected,over);});
            over=reserve;over.doppler_hz=1.201;
            rejects([&]{validate_receiver_assumptions(selected,over);});
            const auto admitted=generous_budget(selected,10.,20).design_snr_db;
            validate_fast_expected_snr(selected,admitted,common);
            rejects([&]{validate_fast_expected_snr(selected,generous_budget(selected,0.,40).design_snr_db,common);});
        } else {
            require(!common_qam,"Bulk acoustic QAM exceeded its exercised diffuse support");
        }
        for(const auto policy:{OfdmPolicy::automatic,OfdmPolicy::disabled}) {
            const auto options=expected_snr_options(c,policy);
            for(const double expected:{16.,20.,23.,26.,30.})
                require(std::ranges::find(options,expected)!=options.end(),"Acoustic SNR menu omitted a strong-signal choice");
            const auto upper=resolve_snr_preset(c,30.,policy).profile;
            const auto expected_upper=resolve_snr_preset(c,
                policy==OfdmPolicy::automatic?default_expected_snr(c):13.,policy).profile;
            require(profile_id(upper)==profile_id(expected_upper),"Acoustic Auto selected the wrong upper waveform");
        }
    }
    for(const auto& assumptions:{common,typical}) {
        const auto qpsk=resolve_snr_preset(Channel::ssb,20.,assumptions).profile;
        const auto qam=resolve_snr_preset(Channel::ssb,26.,assumptions).profile;
        const bool common_geometry=assumptions.delay_ms==common.delay_ms;
        require(qam.constellation==16&&qam.ldpc_frame_bits==16200&&qam.code_rate==CodeRate::half&&
                qam.symbol_rate==(common_geometry?125.:qpsk.symbol_rate)&&minimum_preamble_seconds(qam)==40&&
                estimate_transmission(qam,false,50000000).source_bps>
                    (common_geometry?1.2:1.7)*estimate_transmission(qpsk,false,50000000).source_bps,
            "Tracked 16-QAM did not improve the exact coded SSB payload rate at its service floor");
        validate_receiver_assumptions(qam,assumptions);
    }
    rejects([&]{validate_receiver_assumptions(*faster,common);});
    auto aurora=common;
    aurora.delay_ms=3.;aurora.doppler_hz=10.;
    // Four-tone retains the previously qualified envelope.
    rejects([&]{validate_receiver_assumptions(fallback,wider);});
    auto faster_fading=common;faster_fading.doppler_hz=1.01;
    rejects([&]{validate_receiver_assumptions(fallback,faster_fading);});
    require(resolve_snr_preset(Channel::ssb,20.,aurora).profile.fsk_tones==2,
        "Auto did not select its binary radio fallback for the 3 ms/10 Hz model");
    auto worst=common;worst.delay_ms=7.;worst.doppler_hz=30.;
    require(!spread_qpsk_profile(Channel::ssb,worst)&&!spread_qpsk_profile(Channel::fm,typical),
        "An unqualified channel selected tracked SSB QPSK");
    for(const auto channel:{Channel::wire,Channel::ssb,Channel::fm,Channel::acoustic,Channel::acoustic_short}) {
        auto qam=resolve_snr_preset(channel,channel==Channel::acoustic_short?-6.:default_expected_snr(channel)).profile;
        const auto manual=capacity_profile(channel);
        for(const auto effect:{0,1,2,3,4}) {
            ChannelAssumptions diffuse;
            if(effect==0)diffuse.delay_ms=channel==Channel::fm?.51:.5;
            if(effect==1)diffuse.doppler_hz=.5;
            if(effect==2){diffuse.delay_ms=1.;diffuse.doppler_hz=.5;} // HF Typical point.
            if(effect==3)diffuse.selective_slow_depth=.1;
            if(effect==4)diffuse.selective_fast_depth=.1;
            if(channel!=Channel::acoustic||effect!=0) {
                rejects([&]{validate_waveform_assumptions(qam,diffuse);});
                rejects([&]{validate_receiver_assumptions(qam,diffuse);});
            }
            rejects([&]{validate_waveform_assumptions(manual,diffuse);});
            rejects([&]{validate_receiver_assumptions(manual,diffuse);});
            // Delay/Doppler Auto may resolve to a compatible FSK profile once
            // the shared diffuse detector certificate is available. Percentage
            // selective-AM controls remain unsupported for automatic selection.
            if(effect>=3)
                rejects([&]{resolve_snr_preset(channel,channel==Channel::acoustic_short?-6.:default_expected_snr(channel),diffuse);});
        }
    }
    ChannelAssumptions room_echo;
    room_echo.delay_ms=20.;room_echo.margin=2.;room_echo.baseband_ppm=50.;
    const auto room_bulk=resolve_snr_preset(Channel::acoustic,25.,room_echo).profile;
    require(room_bulk.acoustic_ofdm&&room_bulk.ofdm_long_delay&&room_bulk.constellation==4&&
        room_bulk.ofdm_receiver_memory_samples==4096&&room_bulk.ofdm_fft_size==8192&&
        room_bulk.interleave_depth==1&&room_bulk.code_rate==CodeRate::half&&room_bulk.ofdm_low_hz==500.&&
        room_bulk.ofdm_high_hz==18000.&&minimum_preamble_seconds(room_bulk)==40,
        "stationary room echo did not select the qualified bulk OFDM geometry and training");
    require(receiver_assumption_bounds(room_bulk,room_echo).admitted.delay_ms==42.,
        "stationary room echo admission omitted its effective delay bound");
    require(profile_id(room_bulk)!=profile_id(resolve_snr_preset(Channel::acoustic,25.).profile),
        "Different addressed preamble durations share the same OFDM waveform identity");
    room_echo.delay_ms=21.01;
    rejects([&]{validate_receiver_assumptions(room_bulk,room_echo);});
    room_echo.delay_ms=20.;room_echo.doppler_hz=.3;
    validate_receiver_assumptions(room_bulk,room_echo);
    room_echo.doppler_hz=.31;
    rejects([&]{validate_receiver_assumptions(room_bulk,room_echo);});

    ChannelAssumptions compact_echo;
    compact_echo.delay_ms=6.;compact_echo.margin=2.;compact_echo.baseband_ppm=50.;
    const auto compact_bulk=resolve_snr_preset(Channel::acoustic,25.,compact_echo);
    const auto& compact_profile=compact_bulk.profile;
    require(compact_bulk.expected_snr_db==25.&&compact_bulk.reference_bandwidth_hz==17500.&&
        compact_profile.acoustic_ofdm&&compact_profile.constellation==4&&
        compact_profile.code_rate==CodeRate::two_thirds&&compact_profile.interleave_depth==2&&
        compact_profile.ofdm_fft_size==8192&&compact_profile.ofdm_receiver_memory_samples==2048&&
        compact_profile.ofdm_low_hz==500.&&compact_profile.ofdm_high_hz==18000.&&
        symbol_rate_option_id(compact_profile)=="ofdm:8192"&&minimum_preamble_seconds(compact_profile)==40,
        "Bulk OFDM did not resolve the smaller stationary delay declaration at the selected SNR");
    const auto compact_bounds=receiver_assumption_bounds(compact_profile,compact_echo);
    require(compact_bounds.requested.delay_ms==12.&&compact_bounds.admitted.delay_ms==12.,
        "Bulk OFDM did not apply the declared delay margin");
    check_preamble_duration(compact_profile);
    compact_echo.delay_ms=6.01;
    rejects([&]{validate_receiver_assumptions(compact_profile,compact_echo);});
    require(profile_id(resolve_snr_preset(Channel::acoustic,25.,compact_echo).profile)==profile_id(room_bulk),
        "Bulk OFDM did not switch to long room geometry at the smaller delay limit");

    ChannelAssumptions acoustic_worst;
    acoustic_worst.delay_ms=35.;acoustic_worst.doppler_hz=.5;
    acoustic_worst.baseband_ppm=100.;
    acoustic_worst.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
    acoustic_worst.spread_evolution=SpreadEvolution::gaussian;
    for(const auto channel:{Channel::acoustic_short,Channel::acoustic}) {
        const auto short_profile=channel==Channel::acoustic_short;
        const auto expected=default_expected_snr(channel);
        const auto long_delay=resolve_snr_preset(channel,expected,acoustic_worst).profile;
        require(long_delay.ofdm_long_delay&&supports_ofdm_long_delay(long_delay)&&
            long_delay.ldpc_frame_bits==(short_profile?1944U:64800U)&&
            long_delay.interleave_depth==(short_profile?2U:1U)&&long_delay.code_rate==CodeRate::half&&
            long_delay.extended_training,
            "Acoustic worst did not select its long-delay acoustic OFDM geometry");
        require(uses_fast_acoustic_opening(long_delay)==short_profile&&
            minimum_preamble_seconds(long_delay)==(short_profile?3U:40U)&&
            long_delay.ofdm_training_blocks==(short_profile?12U:16U)&&
            preamble_symbols(long_delay)==(short_profile?18U:241U),
            "Acoustic worst changed the Short or Bulk opening schedule");
        auto wider=acoustic_worst;wider.margin=1.2;
        const auto bounds=receiver_assumption_bounds(long_delay,wider);
        require(bounds.requested.delay_ms==42.&&bounds.admitted.delay_ms==42.&&
            profile_id(resolve_snr_preset(channel,expected,wider).profile)==profile_id(long_delay),
            "The margin changed or exceeded the long-delay waveform at 1.2x");
        wider.margin=2.;
        rejects([&]{resolve_snr_preset(channel,expected,wider);});
        auto beyond_delay=acoustic_worst;beyond_delay.delay_ms=42.01;
        rejects([&]{validate_receiver_assumptions(long_delay,beyond_delay);});
        auto beyond_doppler=acoustic_worst;beyond_doppler.doppler_hz=.61;
        rejects([&]{validate_receiver_assumptions(long_delay,beyond_doppler);});
        rejects([&]{resolve_snr_preset(channel,expected,acoustic_worst,OfdmPolicy::disabled);});
        rejects([&]{resolve_snr_preset(channel,short_profile?0.5:expected-1.,acoustic_worst);});
        require(apply_symbol_rate_option(long_delay,"auto").ofdm_long_delay&&
            apply_symbol_rate_option(long_delay,"ofdm:8192").ofdm_long_delay,
            "Open or exact manual OFDM timing lost the long-delay waveform");
        rejects([&]{apply_symbol_rate_option(long_delay,"ofdm:4096");});
        auto ordinary=long_delay;ordinary.ofdm_long_delay=false;
        require(profile_id(ordinary)!=profile_id(long_delay),
            "Long-delay pilots shared a wire identity with ordinary interleaved OFDM");
        rejects([&]{validate_receiver_assumptions(ordinary,acoustic_worst);});
        auto invalid=long_delay;invalid.ofdm_pilot_stride=4;
        rejects([&]{validate(invalid);});
        apply_fsk_mode(invalid,fsk_modes().front().id);
        require(!invalid.ofdm_long_delay,"Switching to FSK retained long-delay OFDM tracking");
    }

    ChannelAssumptions short_echo;
    short_echo.margin=2.;short_echo.baseband_ppm=50.;
    for(const auto delay:{1.,2.,6.}) {
        short_echo.delay_ms=delay;
        const auto selected=resolve_snr_preset(Channel::acoustic_short,20.,short_echo);
        const auto& p=selected.profile;
        const auto support=receiver_assumption_bounds(p,short_echo);
        const auto memory=delay==1.?256U:delay==2.?512U:2048U;
        require(selected.expected_snr_db==20.&&selected.reference_bandwidth_hz==17500.&&
            p.acoustic_ofdm&&p.constellation==4&&p.code_rate==CodeRate::half&&p.ldpc_frame_bits==1944&&
            p.ofdm_fft_size==(delay<=2.?2048U:8192U)&&p.ofdm_receiver_memory_samples==memory&&
            p.ofdm_low_hz==500.&&p.ofdm_high_hz==18000.&&
            support.requested.delay_ms==2.*delay&&support.admitted.delay_ms==2.*delay&&
            minimum_preamble_seconds(p)==40,
            "Short OFDM did not resolve receiver memory from the margin-adjusted stationary delay");
        check_preamble_duration(p);
        auto excessive_echo=short_echo;excessive_echo.delay_ms+=.01;
        rejects([&]{validate_receiver_assumptions(p,excessive_echo);});
    }
    short_echo.delay_ms=.5;
    const auto forced=resolve_snr_preset(Channel::acoustic_short,20.,short_echo,OfdmPolicy::disabled);
    require(!forced.profile.acoustic_ofdm&&forced.expected_snr_db==20.&&
        minimum_preamble_seconds(forced.profile)==40,
        "Force Disable lost the retained SNR or selected OFDM for the declared spread");
    {
        constexpr auto channel=Channel::acoustic_short;
        constexpr auto expected=20.;
        ChannelAssumptions moving;
        moving.delay_ms=.5;moving.doppler_hz=.25;moving.margin=2.;moving.baseband_ppm=50.;
        const auto slow=resolve_snr_preset(channel,expected,moving);
        moving.delay_ms=1.;moving.doppler_hz=.5;
        const auto fast=resolve_snr_preset(channel,expected,moving);
        require(slow.expected_snr_db==expected&&fast.expected_snr_db==expected&&
            slow.profile.acoustic_ofdm&&fast.profile.acoustic_ofdm&&
            slow.profile.ofdm_fft_size==4096&&fast.profile.ofdm_fft_size==2048,
            "Moving acoustic spread did not widen OFDM spacing at the retained SNR");
        for(const auto* p:{&slow.profile,&fast.profile}) {
            require(p->constellation==4&&p->code_rate==CodeRate::half&&p->interleave_depth==2&&
                p->ofdm_receiver_memory_samples==256&&minimum_preamble_seconds(*p)==40,
                "Moving acoustic OFDM lost its tested receiver or preamble settings");
            check_preamble_duration(*p);
        }
        require(receiver_assumption_bounds(fast.profile,moving).requested.delay_ms==2.,
            "Moving acoustic OFDM omitted the margin-adjusted delay");
        rejects([&]{validate_receiver_assumptions(slow.profile,moving);});
    }
    ChannelAssumptions wider_ssb;
    wider_ssb.delay_ms=3.;wider_ssb.doppler_hz=1.5;wider_ssb.baseband_ppm=100.;
    const auto short_dense=resolve_snr_preset(Channel::acoustic_short,20.,wider_ssb);
    require(short_dense.expected_snr_db==20.&&short_dense.profile.acoustic_ofdm&&
        short_dense.profile.ofdm_fft_size==4096&&short_dense.profile.ofdm_receiver_memory_samples==512&&
        short_dense.profile.ofdm_pilot_stride==2&&short_dense.profile.interleave_depth==8&&
        short_dense.profile.ofdm_low_hz==500.&&short_dense.profile.ofdm_high_hz==18000.,
        "Auto failed to use denser pilots and deeper interleaving on the wider Short acoustic path");
    require(resolve_snr_preset(Channel::acoustic_short,22.,wider_ssb).profile.acoustic_ofdm,
        "Auto chose FSK where wider Short acoustic OFDM was qualified");
    auto short_typical_assumptions=wider_ssb;
    short_typical_assumptions.delay_ms=1.;short_typical_assumptions.doppler_hz=.5;
    const auto typical_short=resolve_snr_preset(Channel::acoustic_short,22.,short_typical_assumptions);
    require(typical_short.profile.ofdm_long_delay&&typical_short.profile.constellation==4&&
        typical_short.profile.ofdm_fft_size==8192&&typical_short.expected_snr_db==22.,
        "Short HF Typical Auto did not reserve the larger 4-QAM room aperture");
    const auto typical_single=resolve_snr_preset(Channel::acoustic_short,22.,short_typical_assumptions,
                                                  OfdmPolicy::disabled);
    require(!typical_single.profile.acoustic_ofdm&&typical_single.profile.constellation==4&&
        typical_single.profile.symbol_rate==125.&&typical_single.profile.carrier_hz==1500.&&
        typical_single.expected_snr_db==22.,
        "Short HF Typical lost the demonstrated lower-band 4-QAM waveform with OFDM disabled");
    const auto bulk_moving=spread_acoustic_ofdm_profile(Channel::acoustic,25.,wider_ssb);
    require(bulk_moving&&bulk_moving->ofdm_fft_size==768&&bulk_moving->constellation==4,
        "Bulk lost its explicit moving OFDM geometry");
    auto eme=wider_ssb;
    eme.delay_ms=.5;eme.doppler_hz=6.;
    const auto eme_short=resolve_snr_preset(Channel::acoustic_short,22.,eme);
    require(eme_short.profile.modulation==ModulationFamily::fsk&&
        eme_short.profile.symbol_rate==15.625&&eme_short.profile.fsk_spacing_hz==125.,
        "Short EME Focused Auto did not reserve room delay");
    auto eme_reserve=eme;
    eme_reserve.margin=1.2;
    require(profile_id(resolve_snr_preset(Channel::acoustic_short,22.,eme_reserve).profile)==
            profile_id(eme_short.profile),
        "Short EME Focused lost its parallel bank at 1.2x spread margin");
    const auto eme_ofdm=spread_acoustic_ofdm_profile(Channel::acoustic_short,22.,eme);
    require(eme_ofdm&&eme_ofdm->ofdm_fft_size==768&&eme_ofdm->constellation==4,
        "The explicit Short EME Focused QAM profile disappeared");
    auto bulk_bank_reference=eme_short.profile;
    bulk_bank_reference.channel=Channel::acoustic;
    bulk_bank_reference.short_acoustic_waveform=true;
    bulk_bank_reference.interleave_depth=4;
    const auto bulk_eme=resolve_snr_preset(Channel::acoustic,25.,eme).profile;
    require(bulk_eme.channel==Channel::acoustic&&profile_id(bulk_eme)==profile_id(bulk_bank_reference),
        "Bulk EME Focused did not use the shared room-qualified bank with longer interleaving");
    for(const auto channel:{Channel::acoustic_short,Channel::acoustic}) {
        const auto expected=default_expected_snr(channel);
        const auto& bank_reference=channel==Channel::acoustic?bulk_bank_reference:eme_short.profile;
        auto aurora=wider_ssb;
        aurora.doppler_hz=10.;
        const auto best=resolve_snr_preset(channel,expected,aurora).profile;
        const auto best_qam=spread_acoustic_ofdm_profile(channel,expected,aurora);
        require(best_qam&&best_qam->acoustic_ofdm&&best_qam->constellation==4&&
            best_qam->ofdm_low_hz==500.&&best_qam->ofdm_high_hz==18000.&&
            static_cast<double>(best_qam->sample_rate)/best_qam->ofdm_fft_size==62.5,
            "Aurora Best lost the explicit 62.5 Hz 4-QAM geometry");
        require(best.channel==channel&&profile_id(best)==profile_id(bank_reference),
            "Aurora Best Auto did not apply the common acoustic room qualification");
        const auto disabled=resolve_snr_preset(channel,expected,aurora,OfdmPolicy::disabled).profile;
        require(!disabled.acoustic_ofdm&&disabled.modulation==ModulationFamily::fsk&&disabled.fsk_tones==2,
            "Force Disable did not select the admitted Aurora Best non-OFDM fallback");
        aurora.delay_ms=11.;aurora.doppler_hz=55.;
        rejects([&]{validate_receiver_assumptions(*best_qam,aurora);});
        const auto worst=resolve_snr_preset(channel,expected,aurora);
        require(worst.profile.modulation==ModulationFamily::fsk&&worst.profile.symbol_rate==15.625&&
            worst.profile.fsk_spacing_hz==125.&&worst.note.find("at least 275")!=std::string::npos&&
            worst.note.find("at most 45.45")!=std::string::npos,
            "Aurora Worst Auto did not choose the parallel bank or explain the QAM timing conflict");
        if(channel==Channel::acoustic_short) {
            const auto forced=resolve_snr_preset(channel,expected,aurora,OfdmPolicy::disabled).profile;
            require(forced.modulation==ModulationFamily::fsk&&forced.symbol_rate==31.25,
                "Force Disable used a parallel Aurora Worst waveform");
        }
        auto moderate=wider_ssb;
        moderate.delay_ms=6.;moderate.doppler_hz=10.;moderate.margin=1.2;
        moderate.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
        const auto preset=resolve_snr_preset(channel,expected,moderate);
        const auto moderate_qam=spread_acoustic_ofdm_profile(channel,expected,moderate);
        require(moderate_qam&&moderate_qam->ofdm_fft_size==768&&moderate_qam->ofdm_receiver_memory_samples==360&&
            moderate_qam->ofdm_low_hz==500.&&moderate_qam->ofdm_high_hz==18000.,
            "Acoustic HF Moderate lost the explicit OFDM receiver support at 1.20x spread margin");
        require(preset.expected_snr_db==expected&&
            profile_id(preset.profile)==profile_id(bank_reference),
            "Acoustic HF Moderate Auto did not apply the common room delay reserve at the declared SNR");
        moderate.margin=1.21;
        rejects([&]{validate_receiver_assumptions(*moderate_qam,moderate);});
    }
    auto excessive_echo=wider_ssb;excessive_echo.delay_ms=3.01;
    rejects([&]{validate_receiver_assumptions(short_dense.profile,excessive_echo);});
    const auto coherent=resolve_snr_preset(Channel::ssb,20.,wider_ssb);
    require(coherent.expected_snr_db==20.&&coherent.profile.modulation==ModulationFamily::qam&&
        coherent.profile.constellation==4&&coherent.profile.symbol_rate==125.,
        "Auto did not prefer tracked 4-QAM to binary FSK in the wider SSB envelope");
    ChannelAssumptions moderate=wider_ssb;
    moderate.delay_ms=6.;moderate.doppler_hz=10.;
    const auto ssb_fallback=resolve_snr_preset(Channel::ssb,20.,moderate);
    require(ssb_fallback.expected_snr_db==20.&&ssb_fallback.profile.modulation==ModulationFamily::fsk&&
        ssb_fallback.profile.fsk_tones==2&&ssb_fallback.profile.fsk_spacing_hz==62.5&&
        ssb_fallback.profile.symbol_rate==31.25,
        "SSB HF Moderate did not select the qualified binary fallback");
    rejects([&]{validate_fast_expected_snr(ssb_fallback.profile,19.,moderate);});
    auto ssb_worst=moderate;
    ssb_worst.delay_ms=7.;
    ssb_worst.doppler_hz=30.;
    const auto wide=resolve_snr_preset(Channel::ssb,default_expected_snr(Channel::ssb),ssb_worst).profile;
    require(wide.modulation==ModulationFamily::fsk&&wide.fsk_spacing_hz==125.&&wide.fsk_groups==4,
        "SSB HF Worst lost the four adjacent-pair waveform");
    const auto single=resolve_snr_preset(Channel::ssb,default_expected_snr(Channel::ssb),ssb_worst,OfdmPolicy::disabled);
    require(single.profile.fsk_groups==1&&single.profile.fsk_spacing_hz==125.,
        "SSB HF Worst lost the selectable single wide pair");
    ssb_worst.margin=2.;
    ssb_worst.baseband_ppm=0.;
    rejects([&]{validate_receiver_assumptions(ssb_fallback.profile,ssb_worst);});
    auto fixed_ssb_excess=clean;
    fixed_ssb_excess.shift_ppm=1.;
    // This offset remains inside the audio band but exceeds the fixed SSB
    // synchronous receiver's supported envelope; no search fallback is allowed.
    fixed_ssb_excess.shift_hz=280e6;
    bool fixed_rejected=false;
    try {validate_receiver_assumptions(capacity_profile(Channel::ssb),fixed_ssb_excess);}
    catch(const Error& error) {fixed_rejected=std::string_view(error.what()).find("coherent receiver")!=std::string_view::npos;}
    require(fixed_rejected,"Coherent receiver admitted an unqualified SSB oscillator expansion");
    auto excessive=clean;excessive.shift_ppm=1.;excessive.shift_hz=5.8e9;
    rejects([&]{validate_receiver_assumptions(weak_short,excessive);});

    for(const auto& mode:fsk_modes()) {
        auto fsk=capacity_profile(Channel::wire);apply_fsk_mode(fsk,mode.id);validate(fsk);
        check_preamble_duration(fsk);
        const auto identity=profile_id(fsk);
        const auto options=symbol_rate_options(fsk);
        require(symbol_rate_option_id(fsk)=="fsk:31.25"&&options.size()==2&&
                options[0].id=="auto"&&options[1].id=="fsk:31.25",
                "Fixed FSK rate helper offered non-FSK timing choices");
        for(const auto id:{std::string_view("auto"),std::string_view("fsk:31.25")}) {
            const auto selected=apply_symbol_rate_option(fsk,id);
            require(selected.modulation==ModulationFamily::fsk&&selected.fsk_tones==mode.tones&&
                    selected.fsk_spacing_hz==mode.spacing_hz&&selected.symbol_rate==31.25&&
                    profile_id(selected)==identity,
                    "FSK timing helper changed the selected family, constellation or identity");
        }
        rejects([&]{apply_symbol_rate_option(fsk,"sc:6.25");});
    }
    for(const auto channel:{Channel::acoustic_short,Channel::acoustic}) {
        const auto minimum_snr=channel==Channel::acoustic_short?
            14.+10.*std::log10(32.*312.5/17500.):22.;
        const auto modes=fsk_modes(channel);
        require(modes.size()==3&&modes.back().groups==1&&
            modes.back().id=="2-125spacing_15.625rate-FSK",
            "The acoustic catalog did not expose the 125 Hz constellation independently of grouping");
        constexpr std::string_view bank_mode="2-125spacing_15.625rate-32bank-FSK";
        auto bank=capacity_profile(channel);
        apply_fsk_mode(bank,bank_mode);
        validate(bank);
        require(bank.fsk_groups==32&&bank.symbol_rate==15.625&&bank.fsk_spacing_hz==125.&&bank.carrier_hz==7250.&&
            bank.ldpc_frame_bits==1944&&bank.code_rate==CodeRate::half&&bank.interleave_depth==1&&
            modulation_bits_per_symbol(bank)==1&&gross_bitrate(bank)==500.&&
            occupied_lower_hz(bank)==1875.&&occupied_upper_hz(bank)==12656.25&&
            symbol_rate_option_id(bank)=="fsk:15.625",
            "The parallel bank lost its fixed timing, codec geometry, or occupied span");
        const auto bank_identity=profile_id(bank);
        apply_fsk_mode(bank,fsk_modes().back().id);
        require(bank.carrier_hz==4000.&&profile_id(bank)!=bank_identity,
            "Switching back to single-group FSK retained parallel geometry or identity");
        apply_fsk_mode(bank,bank_mode);
        validate_fast_expected_snr(bank,minimum_snr);
        rejects([&]{validate_fast_expected_snr(bank,minimum_snr-.01);});
        const auto bank_cn0=minimum_snr+10.*std::log10(17500.);
        validate_fast_cn0(bank,std::nextafter(bank_cn0,0.));
        rejects([&]{validate_fast_cn0(bank,bank_cn0-.01);});
        bank.sample_rate=44100;
        rejects([&]{validate(bank);});
    }
    for(const auto channel:{Channel::wire,Channel::fm}) {
        require(fsk_modes(channel).size()==fsk_modes().size(),"Wire or FM unexpectedly offered the wide FSK pair");
        auto bank=capacity_profile(channel);
        const auto bank_id=fsk_modes(Channel::acoustic_short).back().id;
        rejects([&]{apply_fsk_mode(bank,bank_id);});
    }
    auto radio_pair=capacity_profile(Channel::ssb);
    const auto ssb_modes=fsk_modes(Channel::ssb);
    require(ssb_modes.size()==fsk_modes().size()+1&&ssb_modes.back().spacing_hz==125.,
        "SSB did not offer the shared 125 Hz FSK constellation");
    apply_fsk_mode(radio_pair,ssb_modes.back().id);
    validate(radio_pair);
    require(radio_pair.carrier_hz==1500.&&radio_pair.fsk_groups==1,"SSB wide pair escaped the radio passband");

    const auto long_default=resolve_snr_preset(Channel::acoustic,3).profile;
    require(short_default.acoustic_ofdm&&short_default.ofdm_training_blocks>=6&&
            short_default.ofdm_training_blocks<=16,
        "default 3 dB short profile lost its locally fixed OFDM waveform");
    require(preamble_symbols(short_default)>=short_default.ofdm_training_blocks&&
            preamble_symbols(long_default)>=16&&estimate_transmission(short_default,true,0).seconds>=10.,
        "OFDM training did not satisfy fixed-geometry minimum airtime");
    check_preamble_duration(short_default);
    check_preamble_duration(long_default);
    require(estimate_transmission(short_default,false,2800).seconds<
        estimate_transmission(long_default,false,2800).seconds,"short profile did not reduce complete airtime");
    auto short_altered=short_default;short_altered.ofdm_training_blocks=8;
    require(profile_id(short_default)!=profile_id(short_altered),"short training is not bound to integrity context");
    short_altered=short_default;short_altered.ldpc_frame_bits=64800;
    require(profile_id(short_default)!=profile_id(short_altered),"short LDPC geometry is not bound to integrity context");
    short_altered=short_default;short_altered.compact_convolutional=true;
    rejects([&]{validate(short_altered);});
    short_altered=short_default;short_altered.ofdm_training_blocks=5;
    rejects([&]{validate(short_altered);});
    short_altered=short_default;short_altered.code_rate=CodeRate::eight_ninths;
    rejects([&]{validate(short_altered);});
    const auto acoustic=expected_snr_options(Channel::acoustic);
    for(const double value:{13,10,6,3,0,-3,-6,-10})
        require(std::find(acoustic.begin(),acoustic.end(),value)!=acoustic.end(),"notable acoustic SNR missing");
    for(const double unsupported:{-13,-16,-20,-27})
        require(std::find(acoustic.begin(),acoustic.end(),unsupported)==acoustic.end(),
            "acoustic menu retained a waveform below its marker or baud admission floor");
    const auto nominal_acoustic=profile(Channel::acoustic);
    const auto nominal_refresh=total_interval_symbols(nominal_acoustic,cycle_intervals(nominal_acoustic))+1;
    const auto disabled=OfdmPolicy::disabled;
    const auto fixed_acoustic=resolve_snr_preset(Channel::acoustic,13.,disabled).profile;
    require(!fixed_acoustic.acoustic_ofdm&&fixed_acoustic.channel==Channel::acoustic,
        "Force Disable used the default acoustic OFDM profile");
    for(auto channel:{Channel::acoustic,Channel::acoustic_short}) {
        const auto single_options=expected_snr_options(channel,disabled);
        require(std::find(single_options.begin(),single_options.end(),default_expected_snr(channel))!=single_options.end(),
            "Force Disable omitted the admitted default SNR");
        for(const auto snr:single_options) {
            const auto p=resolve_snr_preset(channel,snr,ChannelAssumptions{},disabled).profile;
            require(!p.acoustic_ofdm&&p.channel==channel,"Force Disable offered an OFDM waveform");
            validate_fast_expected_snr(p,snr);
        }
    }
    for(const auto snr:acoustic) {
        const auto p=resolve_snr_preset(Channel::acoustic,snr).profile;
        if(snr>=25.) {
            const auto cycle=total_interval_symbols(p,cycle_intervals(p))+1;
            require(p.acoustic_ofdm&&p.ofdm_fft_size==32768&&p.interleave_depth==16&&
                p.code_rate==CodeRate::half&&p.ofdm_interleaved&&cycle*p.ofdm_fft_size<=80ULL*p.sample_rate,
                "Clean Bulk did not retain its diverse coding cycle and refresh spacing");
        } else if(p.acoustic_ofdm)
            require(p.interleave_depth==1||total_interval_symbols(p,cycle_intervals(p))+1<=nominal_refresh,
                "narrow OFDM interleave depth leaves excessively stale channel estimation");
    }
    require(resolve_snr_preset(Channel::acoustic,3).profile.interleave_depth==1&&
        resolve_snr_preset(Channel::acoustic,0).profile.interleave_depth==1,
        "3/0 dB acoustic presets lost their fixed short-cycle geometry");
    auto wire=profile(Channel::wire);
    for(const auto bad:{"", "sc:nan", "sc:0", "sc:-10", "sc:1000000", "sc:12x", "ofdm:32768"})
        rejects([&]{apply_symbol_rate_option(wire,bad);});
    auto ofdm=profile(Channel::acoustic);
    for(const auto bad:{"sc:100", "ofdm:1", "ofdm:65536", "ofdm:4000", "ofdm:8192.5"})
        rejects([&]{apply_symbol_rate_option(ofdm,bad);});
    auto altered=apply_symbol_rate_option(wire,"sc:1000");
    altered.constellation=16;altered.code_rate=CodeRate::half;
    const auto restored=apply_symbol_rate_option(altered,"auto");
    require(restored.symbol_rate==wire.symbol_rate&&restored.constellation==16&&restored.code_rate==CodeRate::half,
        "Auto timing discarded manual coding");
    require(profile_id(wire)!=profile_id(altered),"manual baud missing from integrity context");
    std::cout<<"Fast SNR presets passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
