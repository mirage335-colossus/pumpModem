// Optional local-only replay of public Matrix satellite receptions. The
// receiver sees continuous recorded samples, UTC and the public profile.
// The expected word and address are checked only after DATA.
#include "matrix_field_capture.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/resampler.hpp"
#include "datapump/satellite/gp.hpp"
#include "gui/matrix/satellite_if_plan.hpp"
#include "gui/matrix/satellite_panel.hpp"
#include "gui/matrix/satellite_link.hpp"
#include "matrix/satellite_if.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <span>
#include <string>

#ifndef SATELLITE_ARCHIVE
#define SATELLITE_ARCHIVE "_ref/satellite/Astra-6.3/measurements"
#endif

namespace {
using namespace matrix_field;
using namespace datapump::matrix;

struct Excerpt {
    const char* station;
    const char* orbit;
    std::size_t packets, bytes;
    double epoch;
    unsigned seconds;
    std::size_t first; // A nonzero value pins the archived SO-131 prefix.
    double lag=.170;
    unsigned orbit_column=2;
};

struct Capture {
    std::vector<Complex> iq;
    double center;
};

#ifndef AO73_20261231_ARCHIVE
#define AO73_20261231_ARCHIVE "_ref/satellites/AO-73/20261231-1107"
#endif

Capture convert(const fs::path& root, const Excerpt& cut, std::optional<double> coarse_hz) {
    const auto stem = (root / "captures" / cut.station).string();
    auto samples = read_adpcm(stem + ".adpcm", cut.bytes);
    const auto dials = read_dials(stem + "-dial.tsv");
    const double t0 = origin_from_packets(stem + ".tsv",cut.lag,cut.packets,cut.first ? cut.epoch : 0.);
    const auto index = std::llround((cut.epoch - t0) * input_rate);
    if (index < 64 || std::size_t(index) + 128 >= samples.size() ||
        (cut.first && std::size_t(index) != cut.first))
        throw std::runtime_error("Changed satellite capture epoch");
    const auto count = std::min<std::size_t>(cut.seconds * input_rate, samples.size() - index - 128);
    std::ifstream input(root / "orbits" / cut.orbit);
    std::vector<OrbitPoint> orbit;
    double origin = 0;
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        double utc, hz;
        if (!(row >> utc >> hz) || (cut.orbit_column==3 && !(row >> hz)) || !std::isfinite(hz))
            throw std::runtime_error("Invalid orbit record");
        if (orbit.empty()) origin = utc;
        if (utc != origin + orbit.size()) throw std::runtime_error("Missing orbit sample");
        orbit.push_back({hz});
    }
    if (orbit.size() < 2) throw std::runtime_error("Missing orbital prediction");
    // With no archived correction, extract the same 475–4325 Hz USB
    // audio band about the first dial in each recording. The remaining
    // retunes and predicted orbital Doppler are applied continuously.
    auto dial = dials.front().hz;
    for (const auto& point : dials) if (point.utc <= cut.epoch) dial = point.hz;
    const double center = coarse_hz.value_or(dial + 2400. - interpolated_center(orbit,origin,cut.epoch));
    return {recenter_audio(samples,t0,dials,orbit,origin,index,count,center),center};
}

// Reconstruct the archived public waveform independent of subsequent Auto
// planner changes. Preserve the blind onset, interleave and frequency search.
LinkPlan field_plan(double up, double down, unsigned copies, unsigned looks, unsigned depth,
                    bool so131_narrow=false) {
    const double dial = up - (up < 300e6 ? 1650. : 1775.);
    LinkInputs in{.shift_hz=dial, .shift_oscillator="ic-7100", .spread="hf-best", .carrier_hz=up,
                  .nominal_rf_shift_hz=dial, .rf_reference_hz=std::max(up-grid_center_hz,.5*(up+down))};
    LinkPlan plan;
    auto& p = plan.profile;
    p = Profile{.copies=copies,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
                .coded_mfsk=true,.mfsk_looks=looks,.mfsk_blind_limit=depth};
    p.fec_channel = FecChannel::parse("0");
    if(so131_narrow) {
        p.so131_narrow=true;
        p.satellite_channel=SatelliteChannel::scheduled(101101);
    }
    in.apply_channel(p);
    p.validate();
    auto& s = plan.search;
    s = plan_search_for_profile(in,p);
    s.compute = Compute::cpu;
    s.workers = 2;
    s.keep_detector = false;
    s.quiet_slots = satellite_quiet_slots;
    s.satellite_carrier_tracking = true;
    s.track_helper = false;
    s.clock_sync = ClockSync{};
    // The recorded U/v profiles use the planner's local windows.
    // The directly repeated V/u recording used one full offset aperture.
    if (up > down) s.mfsk_offset_windows = true;
    s.reserve_satellite_calendars();
    if (std::abs(p.fsk_rate_hz()-62.5/looks) > .001 ||
        std::abs(p.tone_spacing_hz()-62.5) > .001 ||
        std::abs(p.mean_word_seconds()-32.*copies*looks/62.5) > .001)
        throw std::runtime_error("Changed field replay geometry");
    return plan;
}

struct Result { unsigned words=0, quiet=0, complete=0, jumps=0, tracks=0; };

Result evaluate(auto& rx, std::span<const Complex> samples, double epoch, unsigned expected,
                std::optional<double> capture_uncertainty_seconds, unsigned payload) {
    rx.set_capture_utc(UtcTime(std::chrono::nanoseconds(std::llround(epoch * 1e9))),capture_uncertainty_seconds);
    Result out;
    for (std::size_t i = 0; i < samples.size(); i += 16000) {
        const auto count = std::min<std::size_t>(16000,samples.size()-i);
        for (const auto& r : rx.push(samples.subspan(i,count))) {
            if (r.scored_through>i+count) throw std::runtime_error("Satellite replay scored unobserved input");
            if (r.decision == Decision::data) {
                std::cout << " DATA ordinal=" << r.ordinal << " sample=" << r.first_sample
                          << " score=" << r.score << " cutoff=" << r.cutoff;
                if (++out.words > 1 || r.payload != payload || r.ordinal != expected)
                    throw std::runtime_error("Incorrect satellite word or UTC address");
                if (r.so131_jumps) ++out.jumps;
                if (r.so131_tracks) ++out.tracks;
            }
            if (r.decision == Decision::quiet || r.decision == Decision::complete) {
                ++out.quiet;
                if (!out.words || out.complete || r.scored_through > samples.size())
                    throw std::runtime_error("Invalid satellite quiet observation");
                if (r.decision == Decision::complete) {
                    if (out.quiet != satellite_quiet_slots) throw std::runtime_error("Premature completion");
                    ++out.complete;
                }
            }
        }
    }
    std::cout << " seconds=" << samples.size()/double(modem_rate) << " words=" << out.words
              << " quiet=" << out.quiet << " complete=" << out.complete << std::endl;
    if (rx.processing().input_gaps) throw std::runtime_error("Satellite replay dropped samples");
    return out;
}

Result replay(const LinkPlan& plan, std::span<const Complex> samples, double epoch, unsigned expected,
              std::optional<double> capture_uncertainty_seconds = {}, unsigned payload=1004) {
    Receiver rx(plan.profile,datapump::Crypto::amateur(),plan.search);
    return evaluate(rx,samples,epoch,expected,capture_uncertainty_seconds,payload);
}

std::vector<float> resample(std::span<const float> samples, unsigned from, unsigned to) {
    datapump::audio::Resampler resampler(from,to);
    std::vector<float> out(samples.size()*to/from + 1);
    const auto n = resampler.process(samples,out,true);
    if (n.consumed != samples.size() || n.produced+1 != out.size() || !resampler.finished())
        throw std::runtime_error("Satellite IF resampling changed the recorded duration");
    out.resize(n.produced);
    return out;
}

// The SDR recorded only one USB passband. Restore its position in the
// 48 ksps IF coordinate system using the dial and prediction, not the
// measured signal center. This exercises acquisition on real distortions
// but cannot establish the noise or full RF bandwidth of an IC-7100.
std::vector<Complex> acquire(Capture capture, int norad, double thermal_hz=0.,
        detail::SatelliteIf::Tracking tracking=detail::SatelliteIf::Tracking::general) {
    const auto catalog=datapump::satellite::catalog();
    const auto mode=std::ranges::find(catalog,norad,&datapump::satellite::Mode::norad);
    if (mode==catalog.end()) throw std::runtime_error("Missing satellite IF profile");
    // Inject after the first mixer, which has removed the IF dial bias.
    const auto [search_shift,band]=datapump::gui::matrix_ui::matrix_if_plan(*mode,thermal_hz,0.,false);
    constexpr unsigned rate = 48000;
    std::vector<float> re, im;
    re.reserve(capture.iq.size());
    im.reserve(capture.iq.size());
    for (const auto x : capture.iq) { re.push_back(x.real()); im.push_back(x.imag()); }
    re = resample(re,modem_rate,rate);
    im = resample(im,modem_rate,rate);
    const double step = 2*pi*(capture.center-search_shift)/rate;
    for (std::size_t i=0; i<re.size(); ++i) {
        const auto x = Complex(re[i],im[i])*Complex(float(std::cos(step*i)),float(std::sin(step*i)));
        re[i]=x.real(); im[i]=x.imag();
    }
    auto scout = std::make_unique<detail::SatelliteIf>(1.,tracking);
    std::size_t count=0;
    for (std::size_t i=0; i<re.size(); i+=4096) {
        const auto frames=std::min<std::size_t>(4096,re.size()-i);
        const auto n=scout->process(std::span(re).subspan(i,frames),std::span(im).subspan(i,frames),band);
        if (n>frames) throw std::runtime_error("Satellite IF exceeded the input block");
        std::memmove(re.data()+count,re.data()+i,n*sizeof(float));
        std::memmove(im.data()+count,im.data()+i,n*sizeof(float));
        count+=n;
    }
    count+=scout->flush(std::span(re).subspan(count),std::span(im).subspan(count));
    if (count!=re.size()) throw std::runtime_error("Satellite IF lost recorded samples");
    re=resample(re,rate,modem_rate);
    im=resample(im,rate,modem_rate);
    for (std::size_t i=0; i<re.size(); ++i) capture.iq[i]={re[i],im[i]};
    return std::move(capture.iq);
}

// Fixed-center controls reproduce the post-pass SDR/clock adjustments from
// ao73-matrix-20261228/replay.md and cedar-park-matrix-20261228/README.md.
// The IF trials instead use the packet-clock epoch with 200 ms two-sided
// uncertainty. Median vs first-percentile arrival differs by ~65 ms in
// NY and ~169 ms in NM, with larger individual network latency outliers.
// These are SDR replay assumptions, not measured IC-7100 timestamp errors.
void ao73(const fs::path& archive, bool scout) {
    const Excerpt ny{"NYssb-02","NY.tsv",1222,465271,1798452604.,33,0};
    const auto root = archive / "ao73-matrix-20261228";
    // Use the minimum warm prior, with no beacon or observed frequency.
    const auto iq = scout ? acquire(convert(root,ny,{}),39444,1000.) : convert(root,ny,2447.).iq;
    if (iq.size() != 239530) throw std::runtime_error("Changed AO-73 NY recording extent");
    std::cout << "AO-73 NY " << (scout ? "bandlimited IF" : "archived center");
    if (!replay(field_plan(435142000.,145958000.,3,2,5),iq,ny.epoch+(scout?0.:.080),585433792,
                scout ? std::optional(.200) : std::nullopt).complete)
        throw std::runtime_error("AO-73 actual-NY missed complete reception");
}

void jo97(const fs::path& archive, bool scout) {
    const Excerpt nm{"NMjo-01","NM.orbit",6915,2614561,1798429676.,400,0};
    const auto root = archive / "cedar-park-matrix-20261228";
    auto iq = scout ? acquire(convert(root,nm,{}),43803) : convert(root,nm,-1711.).iq;
    if (iq.size() != 400 * modem_rate) throw std::runtime_error("Changed JO-97 NM recording extent");
    // Match the +43 Hz residual mix after filtering. No external whitening.
    if (!scout) for (std::size_t i=0; i<iq.size(); ++i) {
        const double phase = -2*pi*43.*i/modem_rate;
        iq[i] *= Complex(float(std::cos(phase)),float(std::sin(phase)));
    }
    std::cout << "JO-97 NM " << (scout ? "bandlimited IF" : "archived center");
    if (!replay(field_plan(435104000.,145871000.,6,20,7),iq,nm.epoch+(scout?0.:.155),878139493,
                scout ? std::optional(.200) : std::nullopt).complete)
        throw std::runtime_error("JO-97 NM missed complete reception");
}

void so131(const fs::path& archive, bool scout) {
    // Use the published AR2 packet-clock estimate, but continue reading
    // the same recording to test physical closure. Another weaker attempt
    // occurred in this interval. Scored quiet is not proof of RF silence.
    const Excerpt ar{"AR131-01","AR131.orbit",5979,0,1798430821.,208,4056038,.130};
    const auto root=archive / "cedar-park-matrix-20261228";
    const auto iq = scout ? acquire(convert(root,ar,{}),101101) : convert(root,ar,0.).iq;
    if (iq.size()!=208 * modem_rate) throw std::runtime_error("Changed SO-131 AR2 recording extent");
    auto plan = field_plan(145925000.,436888000.,4,10,7);
    for (bool jumps : {false,true}) {
        std::cout << "SO-131 AR2 " << (scout ? "bandlimited IF" : "nominal center") << " jumps=" << jumps;
        plan.search.so131_jump_recovery = jumps;
        // The AR2 packet clock has 118 ms between the first and 99th
        // percentiles of arrival residuals. Allow 150 ms either way
        // without applying the study's measured −100 ms alignment.
        const auto result = replay(plan,iq,ar.epoch,878140052,.150);
        if (!jumps && result.words) throw std::runtime_error("SO-131 control changed, review comparison");
        if (jumps && (!result.complete || result.jumps!=1))
            throw std::runtime_error("SO-131 AR2 jump recovery missed complete reception");
    }
}

// 29 December 2026. Keep blind IF acquisition separate from the center
// measured after reception. Both must use the same public UTC search.
void so131_compensated(const fs::path& archive) {
    const auto root=archive / "so131-matrix-20261229";
    constexpr double epoch=1798515946.;
    const Excerpt ar{"ARc-01","AR131.orbit",3724,1407618,epoch,180,0};
    auto plan=field_plan(145925000.,436888000.,4,10,7);
    enum class Outcome { skip, missed, ordinary, via_jumps };
    using enum Outcome;
    const auto check=[&](const Excerpt& site, std::optional<double> fixed, Outcome without, Outcome with,
                         std::size_t samples=180*modem_rate) {
        auto capture=convert(root,site,fixed);
        const auto iq=fixed ? std::move(capture.iq) : acquire(std::move(capture),101101);
        if (iq.size()!=samples) throw std::runtime_error("Changed compensated SO-131 capture extent");
        for (bool jumps : {false,true}) {
            const auto expected=jumps ? with : without;
            if (expected==skip) continue;
            std::cout << "SO-131 " << site.station << (fixed ? " fixed " + std::to_string(*fixed) : " automatic IF")
                      << " jumps=" << jumps;
            plan.search.so131_jump_recovery=jumps;
            const auto result=replay(plan,iq,epoch,878181617,.150);
            if (expected!=missed) {
                if (result.complete!=1 || result.jumps!=unsigned(expected==via_jumps))
                    throw std::runtime_error("Changed compensated SO-131 acquisition or completion");
            } else if (result.words) {
                throw std::runtime_error("New SO-131 control reception, review archived comparison");
            }
        }
    };
    check(ar,{},missed,via_jumps);
    check(ar,0.,missed,missed);
    check(ar,-1290.,ordinary,ordinary);
    check({"NYc-01","NY131.orbit",3630,1378511,epoch,180,0},{},skip,missed);
    check({"WVc-01","WV131.orbit",3661,1383801,epoch,180,0},{},skip,missed,1439166);
}

// The first transmitted sixteen-position SO-131 word. Preserve its public
// calendar, raw USB capture, orbit and packet clock, independently of newer
// automatic choices. The exciter's payload is available only to replay().
void so131_narrow(const fs::path& archive) {
    const auto root=(archive/"../../../satellites/SO-131/20261229-1652/field").lexically_normal();
    const auto stem=(root/"captures/AR-02").string();
    const auto audio=read_adpcm(stem+".adpcm",1551629);
    const auto t0=origin_from_packets(stem+".tsv",.170,4105);
    constexpr double epoch=1798563455.024;
    constexpr std::size_t count=1642560;
    const auto first=std::llround((epoch-t0)*input_rate);
    if(first<64 || first+count+64>audio.size())throw std::runtime_error("Short SO-131 C capture");
    const auto dials=read_dials(stem+".dials");
    std::ifstream input(root/"AR.orbit.tsv");
    std::string line;std::getline(input,line);
    double origin=0,t,az,el,range,rate,sun;
    std::vector<OrbitPoint> orbit;
    while(input>>t>>az>>el>>range>>rate>>sun) {
        if(orbit.empty())origin=t;
        if(t!=origin+orbit.size())throw std::runtime_error("Missing narrow SO-131 orbit sample");
        orbit.push_back({436888000.*(1.-rate/299792.458)});
    }
    if(orbit.empty())throw std::runtime_error("Missing narrow SO-131 orbit");
    auto dial=dials.front().hz;
    for(const auto d:dials)if(d.utc<=epoch)dial=d.hz;
    const double center=dial+2400.-interpolated_center(orbit,origin,epoch);
    auto iq=recenter_audio(audio,t0,dials,orbit,origin,first,count,center);
    iq=acquire({std::move(iq),center},101101,0.,detail::SatelliteIf::Tracking::so131);
    const auto plan=field_plan(145925000.,436888000.,4,10,2,true);
    std::cout<<"SO-131 narrow C automatic IF";
    const auto result=replay(plan,iq,epoch,878204813,.150);
    if(result.words!=1 || result.complete!=1 || result.quiet!=satellite_quiet_slots || !result.tracks)
        throw std::runtime_error("SO-131 narrow field reception missed complete track recovery");
    std::cout<<"SO-131 narrow C shifted UTC";
    const auto shifted=replay(plan,iq,epoch+60.,878204813,.150);
    if(shifted.words || shifted.complete || shifted.quiet)
        throw std::runtime_error("SO-131 narrow field accepted the wrong UTC schedule");

    // Test the live Auto choice independently of the archived profile.
    // Both calendars compete for the same IQ until one admits DATA.
    using namespace datapump::gui::matrix_ui;
    const auto modes=datapump::satellite::catalog();
    const auto mode=std::ranges::find(modes,101101,&datapump::satellite::Mode::norad);
    if(mode==modes.end())throw std::runtime_error("Missing SO-131");
    SatelliteSettings settings;
    settings.fill_pass=true;
    auto plans=pass_receive_plans(*mode,mode->uplink_hz,settings);
    if(plans.size()!=2 || plans[0].word_seconds!=20.48 || plans[1].word_seconds!=6.144)
        throw std::runtime_error("SO-131 Auto recording fixture lost its competing calendars");
    for(auto& entry:plans) {
        entry.profile.fec_channel=FecChannel::parse("0");
        auto& search=entry.search;
        search.compute=Compute::cpu;
        search.workers=2;
        search.track_helper=false;
        search.satellite_carrier_tracking=true;
        search.so131_jump_recovery=entry.profile.so131_narrow;
        search.clock_sync=ClockSync{};
        search.quiet_slots=satellite_quiet_slots;
    }
    const std::array alternative{ReceiveAlternative{plans[1].profile,plans[1].search}};
    for(const int late:{0,60}) {
        const auto start=std::chrono::steady_clock::now();
        ReceiveBank bank(plans[0].profile,datapump::Crypto::amateur(),plans[0].search,alternative);
        std::cout<<"SO-131 C Auto bank, UTC displacement "<<late<<" s";
        const auto outcome=evaluate(bank,iq,epoch+late,878204813,.150,1004);
        const auto wall=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        std::cout<<"Auto post-IF bank including setup, wall seconds="<<wall<<std::endl;
        if(late ? outcome.words || outcome.quiet || outcome.complete :
           outcome.words!=1 || outcome.quiet!=satellite_quiet_slots || outcome.complete!=1)
            throw std::runtime_error("SO-131 Auto bank lost field recovery or accepted displaced UTC");
    }
}

void to108(const fs::path& archive) {
    const auto root=archive / "cedar-park-matrix-20261228";
    // Reproduce the 57.344 s five-way blind profile in analysis/search.tsv.
    // Neither 75 s excerpt has five quiet slots. These are DATA checks only.
    const auto plan=field_plan(435275000.,145930000.,28,4,5);
    for (bool first : {true,false}) {
        // WV stayed on the Matrix track through both attempts. The third
        // orbit column describes TO-108, the second is for JO-97.
        const Excerpt wv{"WV-01","WV.orbit",15616,5902758,first?1798430065.:1798430170.,75,0,.130,3};
        auto capture=convert(root,wv,{});
        if (capture.iq.size()!=75 * modem_rate) throw std::runtime_error("Changed TO-108 WV extent");
        const unsigned address=first ? 878139683 : 878139734;
        std::cout << "TO-108 WV " << (first ? "rise" : "second") << " field";
        const auto field=replay(plan,acquire(capture,44881),wv.epoch,address,.150);
        if (field.words) throw std::runtime_error("New TO-108 candidate, verify against other sites");
        if (!first) continue;
        // Distinct payloads from the real attempts. Only the test exciter
        // knows the placement. Inject before the IF search, in memory only.
        // The nominal on-state C/N0 uses normalized recording power over
        // 3780 Hz, including interference, as in the Dec 27 TO-108 study.
        const auto schedule=make_schedule(plan.profile,datapump::Crypto::amateur(),address);
        // The first opening is 5.784 s into this excerpt. Add 96 ms lag.
        const auto start=std::size_t(std::llround((5.784+.096)*modem_rate));
        struct Trial { double offset_hz,cn0; unsigned payload; };
        for (const auto trial : {Trial{281.25,25.,619},Trial{800.,35.,233}}) {
            // The second challenge requires coarse acquisition. All 32
            // positions must still be inside the recorded USB aperture.
            const double offset=trial.offset_hz-capture.center;
            if (offset-1000.<-1925. || offset+937.5>1925.)
                throw std::runtime_error("TO-108 injection exceeds available bandwidth");
            auto mixed=capture;
            const auto iq=modulate(plan.profile,schedule,trial.payload);
            const double step=2*pi*offset/modem_rate;
            const float gain=float(std::sqrt(std::pow(10.,trial.cn0/10.)/3780.));
            for (std::size_t i=0; i<iq.size(); ++i)
                if (std::fmod(double(i)/modem_rate+.63,7.)<2.)
                    mixed.iq.at(start+i)+=iq[i]*gain*Complex(float(std::cos(step*i)),float(std::sin(step*i)));
            std::cout << "TO-108 WV synthetic +" << trial.offset_hz << " Hz " << trial.cn0 << " dB-Hz 2/7 gate";
            const auto control=replay(plan,acquire(std::move(mixed),44881),wv.epoch,address,.150,trial.payload);
            if (!control.words) throw std::runtime_error("TO-108 injected control missed");
        }
    }
}

// Replays the 31 December Fort Worth capture with the same compiled
// SatelliteIf, two production resamplers and ReceiveBank used by the GUI.
// The original recording and packet map stay separate from the expected
// payload checks performed after reception.
struct Ao73ProjectionStage {
    datapump::audio::Resampler real;
    datapump::audio::Resampler imag;
    explicit Ao73ProjectionStage(unsigned from, unsigned to) : real(from,to), imag(from,to) {}

    template<typename Consume>
    void process(std::span<const float> re, std::span<const float> im, Consume&& consume, bool end=false) {
        std::size_t consumed=0;
        while (consumed<re.size() || (end && !real.finished())) {
            std::array<float,2048> a{},b{};
            const auto ar=real.process(re.subspan(consumed),a,end);
            const auto ai=imag.process(im.subspan(consumed),b,end);
            if (ar.consumed!=ai.consumed || ar.produced!=ai.produced)
                throw std::runtime_error("AO-73 IQ resamplers lost alignment");
            consumed+=ar.consumed;
            if(ar.produced) consume(std::span<const float>(a).first(ar.produced),
                                    std::span<const float>(b).first(ar.produced));
            if(!ar.consumed&&!ar.produced)break;
        }
        if(consumed!=re.size())throw std::runtime_error("AO-73 IQ resampler did not consume its input");
    }
};

struct Ao73Data {
    std::vector<Sample> samples;
    datapump::satellite::Orbit orbit;
    std::vector<std::pair<double,double>> range_rate;
};

std::vector<std::int16_t> read_fw_pcm(const fs::path& path) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in)throw std::runtime_error("cannot open archived Fort Worth audio");
    const auto size=in.tellg();
    if(size<=0 || size%2)throw std::runtime_error("Fort Worth PCM byte count is invalid");
    std::vector<std::int16_t> pcm(static_cast<std::size_t>(size)/2);
    in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(pcm.data()),size))
        throw std::runtime_error("short Fort Worth PCM read");
    return pcm;
}

double fw_capture_origin(const fs::path& path) {
    std::ifstream in(path);
    if(!in)throw std::runtime_error("cannot open Fort Worth packet timing map");
    std::vector<double> origins;
    double ms{},hz{};
    std::uint64_t bytes{};
    while(in>>ms>>bytes>>hz) {
        if(hz!=145947000. || bytes%2)
            throw std::runtime_error("unexpected Fort Worth packet map");
        origins.push_back(ms*.001-static_cast<double>(bytes)/96000.);
    }
    if(origins.size()!=9622)throw std::runtime_error("Fort Worth packet map row count changed");
    std::ranges::sort(origins);
    // Match the documented first-percentile source clock estimate and
    // preserve its 100 ms nominal transport lag as an assumption.
    return origins[origins.size()/100]-.100;
}

Ao73Data project_ao73_fw(const fs::path& archive, double first_utc, unsigned seconds) {
    constexpr unsigned adc_rate=48000, if_rate=4000, iq_rate=8000;
    constexpr double nominal_downlink=145958000., dial=145947000.;
    const auto pcm=read_fw_pcm(archive/"remote"/"AO73FW-01.s16");
    const double origin=fw_capture_origin(archive/"remote"/"AO73FW-01.tsv");
    const auto begin_signed=std::llround((first_utc-origin)*adc_rate);
    if(begin_signed<0)throw std::runtime_error("AO-73 start precedes recorded PCM");
    const auto begin=static_cast<std::size_t>(begin_signed);
    if(begin>=pcm.size())
        throw std::runtime_error("AO-73 requested replay exceeds Fort Worth PCM");
    const auto wanted=seconds ? std::size_t(seconds)*adc_rate : pcm.size()-begin;
    if(wanted>pcm.size()-begin)
        throw std::runtime_error("AO-73 requested replay exceeds Fort Worth PCM");

    std::ifstream elements(archive/"pass"/"station-gui"/"2026-12-31-11_07-OMM.kvn");
    const std::string raw{std::istreambuf_iterator<char>(elements),{}};
    const auto parsed=datapump::satellite::parse_gp_kvn(raw);
    const auto found=parsed.find(39444);
    if(found==parsed.end())throw std::runtime_error("AO-73 OMM is missing NORAD 39444");
    datapump::satellite::Orbit orbit(found->second);
    const datapump::satellite::Site fort_worth{32.821796,-97.319701,200};
    const auto mode=std::ranges::find(datapump::satellite::catalog(),39444,
                                      &datapump::satellite::Mode::norad);
    if(mode==datapump::satellite::catalog().end())throw std::runtime_error("AO-73 missing from catalog");
    const auto ifplan=datapump::gui::matrix_ui::matrix_if_plan(*mode,1000.,0.,false);
    const double end_utc=first_utc+static_cast<double>(wanted)/adc_rate;
    std::vector<std::pair<double,double>> range_rate;
    for(double utc=std::floor(first_utc);utc<=std::ceil(end_utc);utc+=1.) {
        const auto position=orbit.at(utc,fort_worth);
        if(!position)throw std::runtime_error("AO-73 orbit does not cover capture interval");
        range_rate.emplace_back(utc,position->range_rate_km_s);
    }
    auto scout=std::make_unique<datapump::matrix::detail::SatelliteIf>();
    Ao73ProjectionStage input(adc_rate,if_rate),interpolation(if_rate,iq_rate);
    std::vector<Sample> output;
    output.reserve((wanted*iq_rate/adc_rate)+64);
    const auto append=[&](std::span<const float> re,std::span<const float> im) {
        if(re.size()!=im.size())throw std::runtime_error("AO-73 IQ components changed length");
        for(std::size_t i=0;i<re.size();++i)output.emplace_back(re[i],im[i]);
    };
    const auto resample_if=[&](std::span<const float> re,std::span<const float> im,bool end=false) {
        interpolation.process(re,im,append,end);
    };
    double phase=0.;
    std::size_t ephemeris=0;
    for(std::size_t offset=0;offset<wanted;offset+=4096) {
        const auto count=std::min<std::size_t>(4096,wanted-offset);
        std::vector<float> re(count),im(count);
        for(std::size_t j=0;j<count;++j) {
            const double utc=first_utc+static_cast<double>(offset+j)/adc_rate;
            while(ephemeris+1<range_rate.size()&&range_rate[ephemeris+1].first<=utc)++ephemeris;
            if(ephemeris+1>=range_rate.size())throw std::runtime_error("AO-73 orbit table ended");
            const double fraction=utc-range_rate[ephemeris].first;
            const double radial_rate=std::lerp(range_rate[ephemeris].second,
                                                range_rate[ephemeris+1].second,fraction);
            const double frequency=nominal_downlink*
                (1.-radial_rate/299792.458)-dial+ifplan.shift_hz;
            const float value=pcm[begin+offset+j]/32768.f;
            re[j]=2.f*value*static_cast<float>(std::cos(phase));
            im[j]=-2.f*value*static_cast<float>(std::sin(phase));
            phase=std::remainder(phase+2.*matrix_field::pi*frequency/adc_rate,2.*matrix_field::pi);
        }
        const auto ready=scout->process(re,im,ifplan.band);
        input.process(std::span<const float>(re).first(ready),
                      std::span<const float>(im).first(ready),resample_if,false);
    }
    std::array<float,4096> tail_re{},tail_im{};
    for(;;) {
        const auto count=scout->flush(tail_re,tail_im);
        if(!count)break;
        input.process(std::span<const float>(tail_re).first(count),
                      std::span<const float>(tail_im).first(count),resample_if,false);
    }
    input.process({}, {}, resample_if, true);
    interpolation.process({}, {}, append, true);
    const double expected=static_cast<double>(wanted)*iq_rate/adc_rate;
    if(std::abs(static_cast<double>(output.size())-expected)>16.)
        throw std::runtime_error("AO-73 projected IQ extent changed");
    return {std::move(output),std::move(orbit),std::move(range_rate)};
}

struct Ao73Outcome {
    std::vector<Receipt> data;
    unsigned quiet{}, complete{};
    std::optional<Receipt> pass_end;
    std::optional<InterruptedSearch> terminal;
};

Ao73Outcome receive_ao73(const LinkPlan& plan, std::span<const Sample> iq, double start_utc,
                         std::optional<double> utc_shift, bool interrupted,
                         const std::optional<datapump::satellite::Orbit>& orbit) {
    Search search=plan.search;
    search.compute=Compute::cpu;
    search.workers=2;
    search.workspace_bytes=1100ULL*1024*1024;
    search.keep_detector=false;
    search.quiet_slots=satellite_quiet_slots;
    search.track_helper=false;
    search.satellite_carrier_tracking=true;
    ReceiveBank receiver(plan.profile,datapump::Crypto::amateur(),search);
    const double dated_start=start_utc+utc_shift.value_or(0.);
    receiver.set_capture_utc(UtcTime{std::chrono::nanoseconds{
        std::llround(dated_start*1.e9)}},.35);
    Ao73Outcome out;
    const auto record=[&](const Receipt& receipt) {
        if(receipt.decision==Decision::data)out.data.push_back(receipt);
        else if(receipt.decision==Decision::quiet)++out.quiet;
        else if(receipt.decision==Decision::complete)++out.complete;
    };
    const auto emit=[&](std::vector<Receipt> receipts) {
        for(const auto& receipt:receipts)record(receipt);
    };
    for(std::size_t at=0;at<iq.size();at+=4096) {
        const auto count=std::min<std::size_t>(4096,iq.size()-at);
        receiver.push_stream_batches(iq.subspan(at,count),false,{},0,emit);
    }
    receiver.push_stream_batches({},true,{},0,emit);
    if(interrupted) {
        if(const auto receipt=receiver.interrupted_data())record(*receipt);
        out.terminal=receiver.processing().interrupted_search;
    } else if(orbit) {
        const datapump::satellite::Site fort_worth{32.821796,-97.319701,200};
        const auto end=datapump::gui::matrix_ui::matrix_receive_pass_end(
            *orbit,fort_worth,start_utc,5);
        const double observed_end=start_utc+static_cast<double>(iq.size())/plan.profile.iq_rate();
        if(end && observed_end>=*end)out.pass_end=receiver.finish_satellite_pass(end);
    }
    return out;
}

void ao73_20261231(const fs::path& archive) {
    const auto mode=std::ranges::find(datapump::satellite::catalog(),39444,
                                      &datapump::satellite::Mode::norad);
    if(mode==datapump::satellite::catalog().end())throw std::runtime_error("AO-73 missing from catalog");
    datapump::gui::matrix_ui::SatelliteSettings settings;
    settings.fill_pass=true;
    const auto plans=datapump::gui::matrix_ui::pass_receive_plans(*mode,435142000.,settings);
    const auto plan=std::ranges::find_if(plans,[](const LinkPlan& value) {
        return std::abs(value.word_seconds-286.72)<.01;
    });
    if(plan==plans.end() || plan->profile.iq_rate()!=8000)
        throw std::runtime_error("AO-73 286.72 s public plan unavailable");
    constexpr double first_utc=1798715515.;
    const auto full=project_ao73_fw(archive,first_utc,0);
    const auto completed=receive_ao73(*plan,full.samples,first_utc,{},false,full.orbit);
    if(completed.data.size()!=1 || completed.data.front().payload!=1004 ||
       completed.data.front().ordinal!=878279066 || completed.data.front().missing_suffix_samples ||
       completed.quiet || completed.complete || !completed.pass_end ||
       completed.pass_end->decision!=Decision::complete || !completed.pass_end->satellite_pass_no_room)
        throw std::runtime_error("Full AO-73 native capture did not close one verified word at the local pass end");
    const std::array<std::uint16_t,1> word{completed.data.front().payload.value()};
    const auto decoded=decode_message(MessageKind::text,word);
    if(std::string(decoded.text.begin(),decoded.text.end())!="ab3pi")
        throw std::runtime_error("AO-73 post-reception text differs from the archived payload");

    const auto cut=project_ao73_fw(archive,first_utc,290);
    const auto partial=receive_ao73(*plan,cut.samples,first_utc,{},true,{});
    if(partial.data.size()!=1 || partial.data.front().payload!=1004 ||
       partial.data.front().ordinal!=878279066 ||
       partial.data.front().missing_suffix_samples!=71064 ||
       partial.quiet || partial.complete || partial.pass_end ||
       !partial.terminal || !partial.terminal->admitted ||
       partial.terminal->score!=partial.data.front().score)
        throw std::runtime_error("AO-73 290-second cutoff did not recover only an interrupted word");
    const auto mistimed=receive_ao73(*plan,cut.samples,first_utc,31.,true,{});
    if(!mistimed.data.empty() || mistimed.quiet || mistimed.complete || !mistimed.terminal ||
       mistimed.terminal->admitted || !(mistimed.terminal->score<=mistimed.terminal->cutoff))
        throw std::runtime_error("AO-73 mistimed terminal search did not reject the same 290-second cut");
    std::cout<<"AO-73 terminal score/cutoff "<<partial.terminal->score<<'/'<<partial.terminal->cutoff
             <<", +31 s control "<<mistimed.terminal->score<<'/'<<mistimed.terminal->cutoff<<std::endl;
    const auto wrong_utc=receive_ao73(*plan,
        std::span<const Sample>(full.samples).first(315*8000),first_utc,31.,true,{});
    if(!wrong_utc.data.empty() || wrong_utc.quiet || wrong_utc.complete)
        throw std::runtime_error("AO-73 wrong-UTC control was accepted");
    const auto short_cut=project_ao73_fw(archive,first_utc,180);
    const auto short_result=receive_ao73(*plan,short_cut.samples,first_utc,{},true,{});
    if(!short_result.data.empty() || short_result.quiet || short_result.complete || short_result.terminal)
        throw std::runtime_error("AO-73 180-second cutoff was accepted");
    std::cout<<"AO-73 31 December native archival replay passed: full="<<decoded.text.size()
             <<" text bytes, cut=8.883 s, wrong-UTC and short-cut controls rejected.\n";
}
} // namespace

int main(int argc,char** argv) try {
    const std::string_view mode = argc > 1 ? argv[1] : "--all";
    if (argc > 2 || (mode != "--so131" && mode != "--ao73" && mode != "--ao73-20261231" && mode != "--jo97" &&
                     mode != "--ao73-if" && mode != "--jo97-if" && mode != "--so131-if" &&
                     mode != "--so131-compensated" && mode != "--so131-narrow" && mode != "--to108" && mode != "--all"))
        throw std::runtime_error("Usage: test_matrix_satellite_recordings [--so131|--ao73|--ao73-20261231|--jo97|--so131-if|--so131-compensated|--so131-narrow|--ao73-if|--jo97-if|--to108|--all]");
    if (mode == "--ao73-20261231") ao73_20261231(AO73_20261231_ARCHIVE);
    if (mode == "--all" || mode == "--ao73") ao73(SATELLITE_ARCHIVE,false);
    if (mode == "--all" || mode == "--jo97") jo97(SATELLITE_ARCHIVE,false);
    if (mode == "--all" || mode == "--ao73-if") ao73(SATELLITE_ARCHIVE,true);
    if (mode == "--all" || mode == "--jo97-if") jo97(SATELLITE_ARCHIVE,true);
    if (mode == "--all" || mode == "--so131") so131(SATELLITE_ARCHIVE,false);
    if (mode == "--all" || mode == "--so131-if") so131(SATELLITE_ARCHIVE,true);
    if (mode == "--all" || mode == "--so131-compensated") so131_compensated(SATELLITE_ARCHIVE);
    if (mode == "--all" || mode == "--so131-narrow") so131_narrow(SATELLITE_ARCHIVE);
    if (mode == "--all" || mode == "--to108") to108(SATELLITE_ARCHIVE);
    return 0;
} catch(const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
