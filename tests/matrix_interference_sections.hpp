#pragma once

#include "matrix/mfsk_sections.hpp"
#include "matrix_interference_hf.hpp"
#include "datapump/matrix/link_plan.hpp"

#include <limits>
#include <numbers>

namespace hf_trials {

inline void section_limits() {
    using detail::MfskSections;
    Profile p{.copies=2, .waveform=Waveform::mid_15_31, .audio_carrier_hz=1550.,
              .coded_mfsk=true, .mfsk_looks=80, .fm_compact=true, .mfsk_blind_limit=1};
    Search s{.carrier_radius_hz=10.f, .spread=true};
    // Seven cycles is inside the last cell. The tie at 7.25 rounds
    // out to 31 offsets, so the receiver must choose a shorter divisor.
    for (const float edge : {10.9375f, 11.328125f}) {
        for (const float radius : {std::nextafter(edge, 0.f), edge, std::nextafter(edge, 20.f)}) {
            s.carrier_radius_hz = radius;
            const auto n = s.mfsk_section_looks(p);
            check(n == (radius < 11.328125f ? 20u : 16u) && p.mfsk_looks % n == 0,
                  "Section frequency budget rounded the wrong edge");
        }
    }
    s.spread_bins = 2;
    s.wide_offset_guard_hz = 80.f;
    s.carrier_radius_hz = 10.2f;
    s.mfsk_section_doppler_hz = .1f;
    s.carrier_slew_hz_per_second = .05f;
    check(s.mfsk_section_looks(p) == 20, "Small guarded slew lost sections");
    MfskSections guarded(p,s);
    std::array<float,16> row{};
    row[3] = 1.f;
    guarded.combine(row,0);
    check(row[3] > 0 && row[4] == 0, "Five-bin power vanished in a section null");
    auto deep = p;
    deep.mfsk_looks = 1280;
    deep.mfsk_page_search = true;
    check(s.mfsk_section_looks(deep) == 5, "Slew across the complete hold did not limit integration");
    s.carrier_slew_hz_per_second = std::nextafter(.05f, 1.f);
    check(!s.mfsk_section_looks(p) && !MfskSections::workspace(p,s) && !MfskSections::projection_work(p,s),
          "Unqualified slew retained a section bank");

    s = Search{.carrier_radius_hz=2.5f, .spread=false, .mfsk_section_doppler_hz=.1f};
    const auto bytes = MfskSections::workspace(p,s);
    const auto work = MfskSections::projection_work(p,s);
    check(s.mfsk_section_looks(p) == 20, "Undeclared phase stability extended integration");
    s.mfsk_section_phase_rad_sqrt_s = 0.f;
    check(s.mfsk_section_looks(p) == 80 && MfskSections::workspace(p,s) > bytes &&
          MfskSections::projection_work(p,s) > work, "Extended section history or work not charged");
    s.mfsk_section_phase_rad_sqrt_s = .15f;
    check(s.mfsk_section_looks(p) == 40, "Oscillator phase diffusion did not limit integration");
    s.mfsk_section_phase_rad_sqrt_s = 0.f;
    s.mfsk_section_slew_hz_per_second = .1f;
    check(s.mfsk_section_looks(p) == 40, "Environmental slew did not limit integration");
    for (auto bad : {-1.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        for (bool phase : {false,true}) {
            auto invalid = s;
            if (phase) invalid.mfsk_section_phase_rad_sqrt_s = bad;
            else invalid.mfsk_section_slew_hz_per_second = bad;
            bool rejected = false;
            try { invalid.validate(p.iq_rate()); }
            catch (const datapump::Error&) { rejected = true; }
            check(rejected, "Invalid MFSK oscillator bound accepted");
        }
    }
    // The long centre sum cancels exactly. Only the retained bank sees
    // power when the channel flips sign at every 640 ms boundary.
    s.mfsk_section_slew_hz_per_second = 0.f;
    s.carrier_radius_hz = 0.f;
    MfskSections stable(p,s);
    std::array<Sample,512> fft{};
    for (unsigned i=0; i<80; ++i) {
        fft[0] = i/20 % 2 ? -1.f : 1.f;
        stable.observe(fft,0,2,i);
    }
    row.fill(0.f);
    stable.combine(row,79);
    check(row[0] > 0 && row[1] == 0, "Short section evidence lost to a whole-tone phase null");
    stable.reset();
    row.fill(0.f);
    stable.combine(row,79);
    check(std::ranges::all_of(row, [](float v){return v==0.f;}), "Stale dual-bank evidence after reset");
}

inline void section_history() {
    using detail::MfskSections;
    const Search s{.carrier_radius_hz=0.f, .spread=false};
    // Directly compare a rolling, decimated bank with the disjoint sums
    // inside each complete aperture. No carrier preference at zero radius.
    for (unsigned looks : {20u, 80u, 320u, 640u, 10240u}) {
        const Profile p{.copies=1, .waveform=Waveform::mid_15_62, .coded_mfsk=true,
                        .mfsk_looks=looks, .mfsk_page_search=true};
        const auto n = s.mfsk_section_looks(p);
        const auto stride = p.mfsk_history_step() / p.mfsk_projection_step();
        check(n && looks % n == 0 && n <= 40, "Invalid coherent section duration");
        MfskSections bank(p, s);
        std::array<Sample,256> fft{};
        std::array<float,32> row{};
        const auto coefficient = [](unsigned t, unsigned i) {
            return Sample{1.f + float((3*i + 17*t) % 53) / 64.f,
                          float((t*t + 7*i) % 89) / 128.f};
        };
        // Start well beyond a 32-bit sample index and wrap both rings.
        constexpr std::uint64_t origin = 51200ULL * 100000;
        for (unsigned t = 0; t < looks + 3*stride; ++t) {
            for (unsigned i = 0; i < row.size(); ++i) fft[(2*i-32)&255] = coefficient(t,i);
            bank.observe(fft,32,2,origin+t);
            if (t+1 < looks || (t+1)%stride) continue;
            row.fill(0.f); // Isolate the section term from the short-look sum.
            bank.combine(row,origin+t);
            double ref = 0.;
            for (unsigned i = 0; i < row.size(); ++i) {
                double power = 0.;
                for (unsigned k = t+1-looks; k <= t; k += n) {
                    std::complex<double> sum{};
                    for (unsigned j = 0; j < n; ++j) sum += std::complex<double>(coefficient(k+j,i));
                    power += std::norm(sum);
                }
                if (!i) ref = power;
                check(std::abs(row[i]/row[0] - power/ref) < 2.e-5,
                      "Sliding sections crossed a hold boundary or lost a look");
            }
        }
        bank.reset();
        row.fill(0.f);
        bank.combine(row,0);
        check(std::ranges::all_of(row, [](float v) { return v == 0.f; }),
              "Stale coherent section after reset");
    }
}

inline float section_score(const Profile& p, const Search& s, unsigned word,
                           std::span<const Sample> samples, std::size_t chunk) {
    Receiver rx(p,datapump::Crypto::amateur(),s);
    unsigned data=0, closed=0;
    float score=0;
    for (std::size_t i=0; i<samples.size(); i+=chunk) {
        const auto part=samples.subspan(i,std::min(chunk,samples.size()-i));
        for (const auto& r:rx.push(part)) {
            if (r.decision==Decision::data) {
                check(!data && !closed && r.payload==word && r.ordinal==s.first_ordinal &&
                      r.score>=r.cutoff,"False or incorrect HF section decision");
                ++data;
                score=r.score;
            } else if (r.decision==Decision::complete) {
                check(data && !closed && i+part.size()>=2*p.block_samples(),
                      "HF section decision without physical quiet");
                ++closed;
            }
        }
    }
    check(data==closed && !rx.processing().input_gaps,
          "Incomplete HF receipt or input gap");
    return score;
}

inline void section_reception() {
    using detail::MfskSections;
    const Profile p{.copies=2, .waveform=Waveform::mid_15_31, .audio_carrier_hz=1550.,
                    .coded_mfsk=true, .mfsk_looks=80, .fm_compact=true, .mfsk_blind_limit=1};
    constexpr unsigned word=713, ordinal=17;
    const Search s{.first_ordinal=ordinal, .ordinal_count=1, .quiet_slots=1, .carrier_radius_hz=10.2f,
                   .workers=2, .compute=Compute::cpu, .keep_detector=false,
                   .acquisition_window_samples=32000};
    check(s.mfsk_section_looks(p)==20 && MfskSections::workspace(p,s)>sizeof(MfskSections),
          "Missing HF one-bin spread integration or workspace");
    auto hf=p;
    hf.rf_shift_hz=10'131'200.;
    hf.absolute_carrier_hz=hf.rf_shift_hz+hf.transmit_audio_center_hz();
    LinkInputs link{.transmit_dbm=40., .path_loss_db=170., .shift_hz=hf.rf_shift_hz,
                    .baseband_oscillator="crystal", .shift_oscillator="ic-7100", .spread="hf-best"};
    const auto narrow=plan_search_for_profile(link,hf);
    check(narrow.spread && narrow.mfsk_section_looks(hf)==20,
          "IC-7100 HF planner missed the coherent section route");
    link.spread="hf-moderate";
    const auto broad=plan_search_for_profile(link,hf);
    check(broad.mfsk_section_doppler_hz>=10.f && !broad.mfsk_section_looks(hf),
          "Broad HF propagation forced into long phase integration");
    auto varying=s;
    varying.mfsk_section_doppler_hz=1.5f;
    check(varying.mfsk_section_looks(p)==10,"Moderate phase variation needs shorter sections");
    for (unsigned route=0; route<5; ++route) {
        auto excluded=s;
        if (route==0) excluded.suppress_interference=false;
        if (route==1) excluded.satellite_carrier_tracking=true;
        if (route==2) excluded.spread_bins=2;
        if (route==3) excluded.wide_offset_guard_hz=200.f;
        if (route==4) excluded.helper_assistance=true;
        check(!MfskSections::workspace(p,excluded), "Specialized search gained HF section history");
    }

    const auto key=datapump::Crypto::amateur();
    const auto tx=modulate(p,make_schedule(p,key,ordinal),word);
    constexpr std::size_t onset=11773;
    std::vector<Sample> noise(2*tx.size()+onset+3*p.tone_samples()+32000);
    std::mt19937 rng(991732);
    std::normal_distribution<float> normal(0.f,1.f);
    for (auto& x : noise) x={normal(rng),normal(rng)};
    check(!section_score(p,s,word,noise,947),"False HF section acquisition on noise");
    for (double offset : {-9.75, 1.125}) {
        auto input=noise;
        // About 9 dB-Hz. Alternate polarity within each 2.56 s hold
        // and erase a whole quarter of the received page.
        for (std::size_t i=0; i<tx.size(); ++i) {
            if (i>=tx.size()/3 && i<tx.size()/3+tx.size()/4) continue;
            const float sign = (i/5120)%2 ? -1.f : 1.f;
            const double phase = 2*std::numbers::pi*offset*i/p.iq_rate();
            input[onset+i]+=tx[i]*(.045f*sign)*Sample(std::polar(1.,phase));
        }
        const auto score=section_score(p,s,word,input,1379);
        check(score>0,"HF phase reversals lost DATA");
        check(score==section_score(p,s,word,input,16384),"Ingress boundaries changed HF section score");
    }
}

// Matched comparison on the same IQ. Keep the line, impulse and long-tone
// guards in both branches. Only the coherent section length changes.
inline void section_sensitivity() {
    const Profile p{.copies=2, .waveform=Waveform::mid_15_31, .audio_carrier_hz=1550.,
                    .coded_mfsk=true, .mfsk_looks=80, .fm_compact=true, .mfsk_blind_limit=1};
    struct Case { float radius, cn0; bool spread, coherent, stable = false; };
    for (const Case c : {Case{10.2f,8.f,true,false}, Case{3.f,5.f,false,false},
                         Case{.09f,1.f,false,true}, Case{2.5f,3.f,false,false,true}}) {
        Search s{.first_ordinal=23, .ordinal_count=1, .quiet_slots=1, .carrier_radius_hz=c.radius,
                 .workers=2, .compute=Compute::cpu, .keep_detector=false, .spread=c.spread,
                 .acquisition_window_samples=32000, .mfsk_coherent_symbol=c.coherent};
        auto control=s;
        if (c.stable) {
            s.mfsk_section_doppler_hz=control.mfsk_section_doppler_hz=.1f;
            s.mfsk_section_phase_rad_sqrt_s=0.f;
        } else control.mfsk_section_doppler_hz=10.f;
        check(control.mfsk_section_looks(p)==(c.stable ? 20u : 0u) &&
              s.mfsk_section_looks(p)==(c.stable ? 80u : 20u),
              "Paired HF test must use two distinct integration routes");
        unsigned before=0, after=0;
        for (unsigned seed=1; seed<=8; ++seed) {
            const unsigned word=(648*seed+175)%1024;
            const auto tx=modulate(p,make_schedule(p,datapump::Crypto::amateur(),s.first_ordinal),word);
            double energy=0.;
            for (auto z:tx) energy+=std::norm(z);
            const double gain=std::sqrt(tx.size()/energy);
            std::mt19937 rng(908573+seed);
            std::normal_distribution<float> draw(0.f,float(std::sqrt(.5*p.iq_rate()*std::pow(10.,-c.cn0/10.))));
            std::vector<Sample> input(2*tx.size()+80000);
            for (auto& x:input) x={draw(rng),draw(rng)};
            const auto offset=c.coherent ? .018 : c.spread ? -10.+2.21*seed :
                c.stable ? -2.5+.54*seed : -3.+.62*seed;
            for (std::size_t j=0; j<tx.size(); ++j) {
                if (!c.coherent && j>tx.size()*.32 && j<tx.size()*.52) continue;
                const auto t=double(j)/p.iq_rate();
                const auto phase=2*std::numbers::pi*offset*t+
                    (c.coherent || c.stable ? 0. : 1.8*std::sin(.94*t)+12.*std::sin(.068*t));
                input[j+1254*seed]+=tx[j]*Sample(std::polar(gain,phase));
            }
            before+=section_score(p,control,word,input,2048)>0;
            after+=section_score(p,s,word,input,2048)>0;
        }
        std::cout<<"HF sections radius="<<c.radius<<" cn0_db_hz="<<c.cn0
                 <<" control="<<before<<"/8 sections="<<after<<"/8\n";
        check(after>=7 && after>=before,"Weak HF section sensitivity regression");
        if (c.stable) check(after>before,"Extended sections did not recover a weak stable signal");
    }
}

} // namespace hf_trials
