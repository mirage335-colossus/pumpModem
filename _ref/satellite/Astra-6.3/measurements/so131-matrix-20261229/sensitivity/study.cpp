// Offline analysis of one archived Matrix pass. Run from the repository root.
// Reuse the native field conversion, UTC waveform, relay and receiver. The
// named cases only describe this experiment. No radio or device I/O.
#define main archived_recordings_test
#include "test_matrix_satellite_recordings.cpp"
#undef main
#include "matrix/fm_relay.hpp"

#include <iomanip>
#include <numeric>
#include <random>

namespace {
using IQ = std::vector<Sample>;
constexpr double rad = 2 * std::numbers::pi / 8000;
constexpr double gain = 1.25, relaxation = .555;
constexpr auto archive = SATELLITE_ARCHIVE "/so131-matrix-20261229";

enum class Grid { field, compact, dense };
struct Trial {
    LinkPlan plan = field_plan(145925000.,436888000.,4,10,7);
    const Profile& p = plan.profile;
    datapump::Crypto key = datapump::Crypto::amateur();
    UtcTime opening;
    uint64_t first;
    std::vector<uint16_t> words;
    std::vector<double> targets;
    IQ ideal;

    Trial(int count, int sequence, bool adverse, Grid grid=Grid::field) {
        // Offline SO-131 comparison only. Reuse the 16-position keyed
        // alphabet at the same clock. The relay path remains direct FSK.
        if (grid!=Grid::field) {
            plan.profile.fm_compact=true;
            if (grid==Grid::dense) {
                plan.profile.waveform=Waveform::mid_15_31;
                plan.profile.mfsk_looks=5;
            }
            p.validate();
            const double up=145925000., down=436888000., dial=up-1650.;
            LinkInputs in{.shift_hz=dial,.shift_oscillator="ic-7100",.spread="hf-best",.carrier_hz=up,
                .nominal_rf_shift_hz=dial,.rf_reference_hz=.5*(up+down)};
            in.allow_dense_mfsk=in.fm_compact=true;
            auto s=plan_search_for_profile(in,p);
            s.compute=Compute::cpu;
            s.keep_detector=false;
            s.quiet_slots=satellite_quiet_slots;
            s.satellite_carrier_tracking=true;
            s.track_helper=false;
            s.clock_sync=ClockSync{};
            s.mfsk_offset_windows=grid==Grid::dense;
            s.reserve_satellite_calendars();
            // The clock allowance at the outer audio tone shrinks on a
            // narrower grid. Preserve the full field search radius.
            s.carrier_radius_hz=std::max(s.carrier_radius_hz,plan.search.carrier_radius_hz);
            if (p.position_count()!=16 || p.tone_spacing_hz()!=(grid==Grid::dense?31.25:62.5) ||
                s.spread_bins*p.mfsk_frequency_bin_hz()<s.carrier_radius_hz)
                throw std::runtime_error("Unexpected narrow target grid");
            plan.search=std::move(s);
        }
        plan.search.so131_jump_recovery = true;
        plan.search.workers = 1;
        opening = utc_data_start_at_or_after(UtcTime(std::chrono::seconds(1798515950+sequence*360)),p);
        first = utc_transmit_word_address(p,opening,0);
        if (p.iq_rate()!=8000 || p.tone_samples()!=1280 || p.max_word_samples()!=163840 ||
            (!sequence && first!=878181617)) throw std::runtime_error("Changed field profile");
        std::mt19937 rng(19490+sequence);
        for (int k=0; k<count; ++k) {
            words.push_back(k||sequence ? rng()%1024 : 1004);
            if (!adverse || !k) continue;
            // Select legal 10-bit DATA values near the recorded mean, then
            // near the final quarter's mean. Preserve native interleaving.
            const auto schedule = detail::transmission_word_schedule(p,key,first,k,utc_opening_address(opening,p));
            const double goal = k<4 ? -111.328125 : -236.328125;
            double best = 1.e9;
            for (unsigned id=0; id<1024; ++id) {
                double sum=0.;
                for (const auto& t:schedule.tones) sum+=p.position_hz(t.position[id^schedule.word_mask]);
                const double error=std::abs(sum/schedule.tones.size()-goal);
                if (error<best) { best=error; words.back()=id; }
            }
        }
        detail::TransmissionWordContext train(p,key,first,utc_opening_address(opening,p),words);
        for (int k=0; k<count; ++k) {
            const auto w=train.prepare(k);
            for (const auto& tone:w.schedule.tones)
                targets.push_back(p.position_hz(tone.position[w.payload^w.schedule.word_mask]));
            const auto z=modulate(p,w.schedule,w.payload,1.f,w.adjacent);
            ideal.insert(ideal.end(),z.begin(),z.end());
        }
    }

    IQ relay(IQ z, bool deployed, double g=gain, double t=relaxation) const {
        Simulation sim;
        auto& path=sim.fm_relay.emplace();
        path.path=FmPath::limiter;
        path.uplink_cn0_db_hz=155.;
        path.deviation_scale=g;
        path.discriminator_highpass_hz=1./(2*std::numbers::pi*t);
        path.so131_compensation=deployed;
        detail::render_fm_relay(z,p,key,first,utc_opening_address(opening,p),words,sim,{});
        return z;
    }

    // Parameterized inverse for the offline counterfactual only. Add the
    // common shift to the desired response, before the inverse and clamp.
    IQ candidate(double shift, double g=gain, double t=relaxation) const {
        auto z=ideal;
        const double a=std::exp(-1./(8000*t));
        double b=0., phase=0.;
        Sample previous{};
        for (auto& x:z) {
            if (x==Sample{}) { previous={}; phase=b=0.; continue; }
            if (previous!=Sample{}) {
                const double f=std::arg(std::complex<double>(x)*std::conj(std::complex<double>(previous)))/rad;
                const double u=std::clamp(b+(f+shift)/(a*g),-1000.,937.5);
                b+=(1.-a)*(u-b);
                phase+=rad*(u-f);
            }
            previous=x;
            x*=Sample(std::polar(1.,phase));
        }
        return z;
    }

    // Stress the fitted pole with a shorter relaxation time. No state reset.
    IQ faster(double end) const {
        auto z=ideal;
        auto inv=detail::so131_precompensation(p,false);
        Sample previous{};
        double b=0., phase=0.;
        for (size_t i=0; i<z.size(); ++i) {
            auto& x=z[i];
            x*=Sample(std::polar(1.,inv.correction(x)));
            if (x==Sample{}) { previous={}; b=phase=0.; continue; }
            if (previous!=Sample{}) {
                const double u=std::arg(std::complex<double>(x)*std::conj(std::complex<double>(previous)))/rad;
                const double t=std::lerp(relaxation,end,std::clamp((i/8000.-20.48)/(184.32-20.48),0.,1.));
                const double a=std::exp(-1./(8000*t));
                phase+=rad*(gain*a*(u-b));
                b+=(1.-a)*(u-b);
            } else phase=std::arg(x);
            previous=x;
            x=Sample(std::polar(1.,phase));
        }
        return z;
    }

    IQ signal(const std::string& model, double shift) const {
        if (model=="clean" || model=="control" || model=="flat") return ideal;
        if (model=="deployed" || model=="stress") return relay(ideal,true);
        if (model=="off") return relay(ideal,false);
        if (model=="faster") return faster(.35);
        if (model=="constant") return faster(relaxation);
        if (model=="adjusted") return relay(candidate(0.),false);
        if (model=="selected" || model=="rescue") return relay(candidate(shift),false);
        if (model=="shift_only") return relay(candidate(shift,1.38,.51),false);
        if (model=="deployed_alt") return relay(candidate(0.,1.38,.51),false,1.206,.545);
        if (model=="shifted_alt") return relay(candidate(shift),false,1.206,.545);
        throw std::invalid_argument("Unknown case");
    }

    // Post-IF experiment on the actual recentered recording. Apply only
    // the change of phase calculated from the two model trajectories.
    IQ field(const std::string& model, int start, double& reference) const {
        const Excerpt ar{"ARc-01","AR131.orbit",0,0,1798515946.,180,0,.170};
        auto iq=convert(archive,ar,-1290.).iq;
        size_t n=0;
        reference=0.;
        for (size_t i=0; i<iq.size(); ++i)
            if (i<4*8000 || i>=40*8000) { reference+=std::norm(iq[i]); ++n; }
        reference/=n;
        if (model=="recorded") return iq;
        const auto base=signal("deployed",0.), alt=signal(model,125.);
        for (size_t i=5*1280; i<base.size(); ++i) {
            const auto q=alt[i]*std::conj(base[i]);
            if (std::abs(q)>1.e-9f) iq.at(start+i)*=q/std::abs(q);
        }
        return iq;
    }

    bool check(const std::string& model, int seed, double db, double shift, int start) {
        const bool actual=start!=0;
        double reference=0.;
        auto x=actual ? field(model,start,reference) : signal(model,shift);
        if (!actual) {
            double power=0.;
            for (auto z:x) power+=std::norm(z);
            const float scale=float(std::sqrt(x.size()/power));
            for (auto& z:x) z*=scale;
        }
        constexpr size_t pre=7504;
        const auto count=actual ? x.size() : pre+x.size()+13*p.max_word_samples()+12000;
        Receiver rx(p,key,plan.search);
        rx.set_capture_utc(actual ? UtcTime(std::chrono::seconds(1798515946)) :
            opening-std::chrono::microseconds(pre*125)+std::chrono::milliseconds(125),.150);
        std::mt19937 rng(seed+(actual ? 20261229 : 65431));
        std::normal_distribution<float> noise(0,actual ? 1.f : float(std::sqrt(4000*std::pow(10.,-.1*db))));
        const float sd=actual ? (db==-999 ? 0.f : float(std::sqrt(.5*reference*std::pow(10.,.1*db)))) : 1.f;
        size_t correct=0, bad=0, quiet=0, complete=0, jumps=0;
        double first_score=0.;
        IQ block(16000);
        for (size_t a=0; a<count && !bad && !complete; a+=block.size()) {
            auto b=std::span(block).first(std::min(count-a,block.size()));
            for (size_t j=0; j<b.size(); ++j) {
                const auto i=a+j-(actual ? 0 : pre);
                b[j]=Sample{sd*noise(rng),sd*noise(rng)}+(i<x.size() ? x[i] : Sample{});
            }
            for (const auto& v:rx.push(b)) {
                if (v.scored_through>a+b.size()) throw std::runtime_error("Unobserved samples");
                if (v.decision==Decision::data) {
                    if (correct>=words.size() || v.payload!=words[correct] ||
                        v.ordinal!=utc_transmit_word_address(p,opening,correct)) ++bad;
                    else ++correct;
                    jumps+=v.so131_jumps;
                    if (correct==1) first_score=v.score;
                }
                if (v.decision==Decision::quiet || v.decision==Decision::complete) ++quiet;
                if (v.decision==Decision::complete) ++complete;
            }
            if (!correct && a>(actual ? 28*8000 : pre+p.mfsk_group(words.size(),0).depth*p.max_word_samples()+16000)) break;
        }
        if (rx.processing().input_gaps) throw std::runtime_error("Dropped input");
        const bool ok=complete==1 && quiet==5 && !bad && correct==words.size();
        std::cout<<model<<'\t'<<seed<<'\t'<<db<<'\t'<<ok<<'\t'<<correct<<'\t'<<bad<<'\t'
                 <<jumps<<'\t'<<quiet<<'\t'<<first_score<<'\n';
        return ok;
    }
};
}

#include "reconstruct.hpp"

int main(int argc, char** argv) try {
    if (argc==2) {
        const std::string_view mode=argv[1];
        if (mode=="--references") return check_references();
        if (mode=="--span") return report_span();
        if (mode=="--narrow") return report_narrow();
        if (mode=="--narrow-decode") return check_narrow();
        if (mode=="--fit") return report_fits();
        if (mode=="--screen") return report_offsets();
        if (mode=="--tracks") return report_tracks();
        if (mode=="--blocks") return report_blocks();
    }
    if (argc!=8) throw std::invalid_argument("usage: study --references|--span|--narrow|--narrow-decode|--fit|--screen|--tracks|--blocks or study words sequence case seed dB shift_Hz field_start_or_0");
    const int count=std::stoi(argv[1]), sequence=std::stoi(argv[2]), start=std::stoi(argv[7]);
    const std::string model=argv[3];
    if ((count!=1 && count!=3 && count!=9) || sequence<0 || sequence>3 ||
        (start && (count!=1 || sequence || start<43848 || start>44008)))
        throw std::invalid_argument("Invalid study geometry");
    Trial trial(count,sequence,model=="control" || model=="stress" || model=="rescue");
    trial.check(model,std::stoi(argv[4]),std::stod(argv[5]),std::stod(argv[6]),start);
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
