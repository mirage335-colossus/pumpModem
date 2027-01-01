#include "datapump/tunnel/sonate_receiver.hpp"
#include "datapump/tunnel/sonate_projection.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "sonate_history.hpp"
#include "sonate_matched.hpp"
#include "search_tasks.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>

namespace datapump::tunnel::sonate {
namespace common {
Fit estimate(const Train& first) {
    std::vector<Decision> anchors;
    for(unsigned i=0;i<slots;++i) {
        const auto& d=first[i];
        if(d.slot==i&&d.weak()&&d.vote>38&&d.ratio>1.10&&std::isfinite(d.delay)
           &&std::abs(d.hz)<=100&&std::abs(d.delay)<=5)anchors.push_back(d);
    }
    std::stable_sort(anchors.begin(),anchors.end(),[](auto a,auto b){return a.vote>b.vote;});
    if(anchors.size()>20)anchors.resize(20);
    Fit fit;
    for(const auto& a:anchors){
        std::vector<double> times;
        double sum=0;
        for(const auto& d:anchors) {
            if(std::abs(d.delay-a.delay)>.050||std::abs(d.hz-a.hz)>.75)continue;
            times.push_back(d.delay);sum+=d.hz;
        }
        if(times.size()<5||times.size()<=fit.support)continue;
        std::sort(times.begin(),times.end());
        unsigned n=times.size(),trim=n/10;
        fit={.5*(times[trim]+times[n-1-trim]),sum/n,n};
    }
    return fit;
}

// The pilot number wraps within a pass. Fit in physical key time, with a
// nearby epoch to keep the regression independent of absolute UTC magnitude.
constexpr double clock_radius=.005;
struct ClockFit {
    Fit first;
    double epoch=0,slope=0;
    Fit at(double utc) const {
        return {first.delay+slope*(utc-epoch),first.hz,first.support};
    }
};
static ClockFit estimate_clock(const Train& first,const std::array<double,slots>& utc,
                               bool consensus=false) {
    constexpr double max_slope=.002;
    struct Marker {double utc,delay,hz;bool anchor;};
    std::vector<Marker> anchors;
    for(unsigned j=0;j<slots;++j) {
        // Only active keys have an initial decision. Its marker is shared
        // by all lanes and need not have delivered a strong data byte.
        const auto& d=first[j];
        const bool anchor=d.marker_ok()&&d.pilot_score>=50;
        if(d.slot==j&&d.paired&&(anchor||(consensus&&d.pilot_ratio>=1.&&d.pilot_score>=32))&&
           std::abs(d.hz)<=98&&std::abs(d.delay)<=5)
            anchors.push_back({utc[j],d.delay,d.hz,anchor});
    }
    if(anchors.size()<5)return {};
    std::ranges::sort(anchors,{},&Marker::utc);
    std::vector<Marker> best,group;
    for(const auto& a:anchors)for(const auto& b:anchors) {
        const auto dt=b.utc-a.utc;
        if(dt<32.)continue;
        const double slope=(b.delay-a.delay)/dt;
        if(std::abs(slope)>max_slope)continue;
        // Weaker peaks may propose timing only when the primary clock
        // failed. Require sub-ms agreement, a common tone and an original
        // anchor. Never admit data using these relaxed marker scores.
        if(consensus&&std::abs(b.hz-a.hz)>1.)continue;
        group.clear();
        for(const auto& c:anchors) {
            if(consensus&&std::abs(c.hz-.5*(a.hz+b.hz))>1.)continue;
            if(std::abs(c.delay-a.delay-slope*(c.utc-a.utc))<=(consensus?.00075:clock_radius))
                group.push_back(c);
        }
        if(group.size()>best.size()&&(!consensus||std::ranges::any_of(group,&Marker::anchor)))
            best=group;
    }
    if(best.size()<5)return {};
    const double epoch=best.front().utc,n=double(best.size());
    double x=0,y=0,xx=0,xy=0;
    for(const auto& a:best) {
        const double t=a.utc-epoch;
        x+=t;y+=a.delay;xx+=t*t;xy+=t*a.delay;
    }
    const double slope=(n*xy-x*y)/(n*xx-x*x);
    if(!(std::abs(slope)<=max_slope))return {};
    std::ranges::sort(best,{},&Marker::hz);
    return {{(y-slope*x)/n,best[best.size()/2].hz,unsigned(best.size())},epoch,slope};
}

// Reuse precisely the same timing grid, waveform and phase hypotheses for
// on-time and control windows. A partial window cannot serve as a control.
using Scores=std::array<Decision,4>;
static Scores score(Window w,unsigned pilot,const Fit& fit,unsigned lanes,double radius,
                    bool full_window=false,bool clock=false,bool marker_only=false) {
    Scores result{};
    for(auto& d:result)d.slot=pilot;
    const auto [x,origin]=w;
    if(!fit.support||x.size()<extent||!std::isfinite(origin)||std::abs(origin)>5)return result;
    const auto start=std::llround((fit.delay-radius-origin)*sample_rate);
    const auto end=std::llround((fit.delay+radius-origin)*sample_rate);
    const auto lo=std::max(0LL,start),hi=std::min((long long)x.size()-extent,end);
    if(hi<lo||(full_window&&(lo!=start||hi!=end)))return result;
    const auto before=std::chrono::steady_clock::now();
    Bank bank(pilot);
    std::array<Ranked,4> ranks{};
    const auto window=x.subspan(lo,hi-lo+extent);
    Hit pilot_peak;
    float competitor=0;
    if(lanes>1) {
        std::array<Ranked,2> pair{};
        // The 5 ms clock window permits a small frequency sweep at a
        // similar cost to the 34 ms single-frequency search. Compare the
        // winning pilot to competing markers across the entire sweep.
        const int steps=clock?4:0;
        for(int i=-steps;i<=steps;++i) {
            const float hz=float(fit.hz)+.5f*i;
            Hit peak;
            float other=0;
            if(lanes==4)bank.search_rapid(window,ranks,hz,1,&peak,&other,true);
            else bank.search_pair(window,pair,hz,1,&peak,&other,true);
            if(peak.vote>pilot_peak.vote)pilot_peak=peak;
            competitor=std::max(competitor,other);
        }
        if(!(pilot_peak.vote>0))return result;
        if(marker_only) {
            // Experimental payloads cannot use a standard byte hypothesis
            // to infer NRZI orientation or timing.
            auto& d=result[0];
            d.paired=true;
            d.pilot_score=pilot_peak.vote;
            d.pilot_ratio=pilot_peak.vote/std::max(1.e-12f,competitor);
            d.delay=origin+(lo+pilot_peak.start)/double(sample_rate);
            d.hz=pilot_peak.hz;
            d.polarity=int(pilot_peak.polarity);
            return result;
        }
        const auto aligned=window.subspan(pilot_peak.start,extent);
        if(lanes==4)bank.search_rapid(aligned,ranks,pilot_peak.hz,1);
        else {
            bank.search_pair(aligned,pair,pilot_peak.hz,1);
            ranks[0]=std::move(pair[0]);ranks[1]=std::move(pair[1]);
        }
    } else bank.search(window,ranks[0],float(fit.hz),1);
    for(unsigned lane=0;lane<lanes;++lane) {
        auto& d=result[lane];
        const auto& r=ranks[lane];
        const auto v=r.best();
        const auto hit=r.hits[v];
        if(hit.vote<=0)continue;
        d.value=v;d.vote=hit.vote;d.ratio=r.ratio();d.hz=hit.hz;
        d.paired=lanes>1;
        if(lanes>1) {
            d.separation=r.separation();
            d.pilot_score=pilot_peak.vote;
            d.pilot_ratio=pilot_peak.vote/std::max(1.e-12f,competitor);
        }
        d.delay=origin+(lo+pilot_peak.start+hit.start)/double(sample_rate);d.polarity=hit.polarity;d.tracked=1;
        d.seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-before).count();
    }
    return result;
}
Train rescore(const Windows& windows,const Train& first) {
    const auto fit=estimate(first);
    Train out{};
    const auto count=fit.support?std::ranges::count_if(windows,
        [](const auto& w){return w.audio.size()>=extent;}):0;
    detail::search_tasks<16>(count,[&](unsigned lane,unsigned stride) {
        for(unsigned i=lane;i<slots;i+=stride)
            out[i]=score(windows[i],i,fit,1,.034)[0];
    });
    return out;
}
} // namespace common

void Evidence::add(unsigned position,const Decision& d) {
    if(position>=coordinates||d.slot>=slots||d.value>=choices||
       !std::isfinite(d.vote)||!std::isfinite(d.ratio)||d.vote<0||d.ratio<0||
       !std::isfinite(d.separation)||d.separation<0)
        throw std::invalid_argument("Invalid scheduled analog decision");
    auto& best=decisions[position];
    if(d.weak()&&(!best.weak()||(d.strong()!=best.strong()?d.strong():d.merit()>best.merit())))best=d;
}
unsigned Evidence::strong() const {
    return unsigned(std::count_if(decisions.begin(),decisions.end(),[](const auto& d){return d.strong();}));
}
Observations Evidence::accepted() const {
    Observations out;
    for(unsigned i=0;i<coordinates;++i)if(decisions[i].strong())out.at[i]=decisions[i].value;
    return out;
}
// Every bank has the same bounded page hypotheses and prefix schedule.
// A direct IF score has its own units. Only its ordering reaches this step.
static std::optional<Recovery> decode_order(const std::array<Decision,coordinates>& decisions,
        std::span<const unsigned> order,const Keys& keys,std::string_view channel,
        bool ranked,unsigned required=0,bool alternate=false) {
    const unsigned n=unsigned(order.size());
    for(auto k:dimensions) {
        if(n<k||(required&&required!=k))continue;
        Observations set;
        for(unsigned j=0;j<n;++j) {
            const unsigned pos=order[j];
            set.at[pos]=decisions[pos].value;
            const int spare=int(j+1)-int(k);
            if(ranked) {
                // The best prefix, additional error repair and the deepest
                // prefixes. All five fixed hypotheses require page integrity.
                if(spare<0||spare%2||(spare>8&&j+3<n))continue;
                if(alternate&&j+1==n)continue; // same complete set
            } else if(j+1<n)continue;
            if(auto result=recover(set,keys,channel,k))return result;
        }
    }
    return {};
}

std::optional<Recovery> Evidence::decode(const Keys& keys,std::string_view channel,
                                         bool ranked,unsigned required) const {
    std::array<unsigned,coordinates> order{};
    unsigned n=0;
    for(unsigned i=0;i<coordinates;++i)
        if(ranked?decisions[i].weak():decisions[i].strong())order[n++]=i;
    if(n<source_count)return {};
    if(ranked)std::stable_sort(order.begin(),order.begin()+n,[&](unsigned a,unsigned b) {
        return decisions[a].merit()>decisions[b].merit();
    });
    const auto trial=[&](bool alternate) {
        return decode_order(decisions,std::span(order).first(n),keys,channel,ranked,required,alternate);
    };
    if(auto result=trial(false))return result;
    if(!ranked||n==source_count)return {};
    // Reorder the same gated choices only. Keep the legacy order on ties,
    // and avoid a second verifier pass on tracks without lane confidence.
    const auto separated=[&](unsigned a,unsigned b) {
        return decisions[a].separation>decisions[b].separation;
    };
    if(std::is_sorted(order.begin(),order.begin()+n,separated))return {};
    std::stable_sort(order.begin(),order.begin()+n,separated);
    return trial(true);
}

namespace {
constexpr double rate=48000,usb_scale=2300./6000.;
constexpr double history_seconds=48*3600.,segment_gap=90.;
struct Segment {
    double first=-1,end=-1;
    Evidence evidence;
    // Never replace an original strong choice with a competing fit.
    // Test the second branch independently when a later pass arrives.
    std::optional<Evidence> fitted;
};
struct Timing { Decision on,off; double center=0; };
struct Stored {
    enum class View { measured, nominal, alternate } view=View::measured;
    std::vector<float> samples;
    double origin=0;
    Slot slot{};
    Input input=Input::fm;
    std::vector<float> background;
    double background_origin=0;
    bool interrupted=false;
    bool alternate_ready=false;
    bool usb_scale=false;
    bool pilot_pending=false;
    double carrier_hz=0;
    // Only Rapid raw IF retains this extra, bounded, independent trial.
    std::vector<float> history_input,history_control;
    std::array<double,2> history_center{};
    struct PilotView {
        std::vector<float> pcm;
        Decision marker;
        common::Fit fit{};
        Timing scored{};
    };
    std::array<PilotView,2> pilots;
};
using Pair=std::array<Decision,4>;

std::vector<float> fm_audio(std::span<const float> samples) {
    std::vector<float> pcm(samples.size()/4);
    for(unsigned j=0;j<pcm.size();++j) {
        const auto p=samples.data()+4*j;
        pcm[j]=.25f*(p[0]+p[1]+p[2]+p[3]);
    }
    return pcm;
}

std::vector<float> control_audio(const Stored& w) {
    if(w.background.size()<30720)return {};
    if(w.usb_scale) {
        if(w.view==Stored::View::alternate&&!w.alternate_ready)return {};
        const auto method=w.view==Stored::View::measured?
            UsbProjection::carrier_referenced:UsbProjection::fixed;
        return project_usb(w.background,false,method,w.carrier_hz).pcm;
    }
    if(w.input==Input::fm)return fm_audio(w.background);
    return project_if(w.background,w.input==Input::if12_inverted,w.background_origin,
                      w.carrier_hz).pcm;
}
}

// Share projection and cold pilot work only within one consume call.
// A branch that started later or lost capture independently must not
// inherit a different window. Locks and page evidence remain private.
struct PageReceiver::ProjectionCache {
    const Pressure& pressure;
    bool shared=false;
    PilotWork pilots_when=PilotWork::immediate;
    std::array<PilotReuse,3> pilots;
    double first=-1;
    Input input=Input::fm;
    std::vector<float> raw;
    Projection projection;
    const Projection& prepare(double utc,double origin,Input kind,std::span<const float> samples) {
        if(utc!=first||input!=kind||!std::ranges::equal(raw,samples)) {
            first=utc;
            input=kind;
            raw.assign(samples.begin(),samples.end());
            projection=kind==Input::usb?project_usb(samples,true,UsbProjection::carrier_referenced):
                project_if(samples,kind==Input::if12_inverted,origin);
        }
        return projection;
    }
};

// Prefer a self-contained geometry. For a partial segment, changing
// views can strand the previous pass's coordinates. Count only prior
// positions which can enter the SAME ordering and clock strategy.
// The byte values themselves never participate in this choice.
std::pair<unsigned,std::size_t> clock_priority(const std::bitset<coordinates>& positions,
                                              const std::deque<MatchedSegment>& prior) {
    const auto n=positions.count();
    if(n>=source_count)return {2,n};
    if(!n)return {};
    for(unsigned k=0;k<3&&!prior.empty();++k) {
        auto combined=positions;
        for(const auto& pass:prior)
            for(unsigned j=0;j<coordinates;++j)
                if(pass.picks[k][j].separation>0)combined.set(j);
        if(combined.count()>=source_count)return {1,n};
    }
    return {0,n};
}

struct PageReceiver::Impl {
    Keys keys;
    std::string channel;
    Assembler deliveries;
    const bool review_positions;
    PageReceiver::CaptureNotice capture_notice;
    Profile profile;
    IfTrials trials=IfTrials::automatic;
    IfComparison::Scorer regenerated;
    PassSummary pass,last_pass;
    PageReceiver::Trace trace;
    void report(Slot slot,std::string_view stage,unsigned lane,const Decision& d) const {
        if(trace)try {trace(slot,stage,lane,d);}catch(...) {}
    }
    bool loss_reported=false;
    Detector detector,nominal_detector;
    Detector alternate_detector;
    Segment current;
    std::deque<Segment> previous;
    std::array<Stored,slots> saved{};
    unsigned next_pilot=0;
    common::Train initial{};
    struct HistoryTrial {common::Train markers{}; Segment segment;};
    std::array<std::deque<Segment>,2> earlier;
    // Different clock estimates and likelihood models never share a page.
    enum class Match { standard,extended,adaptive };
    std::array<std::deque<MatchedSegment>,3> ranked_history;
    bool isolated_match() const {
        return trials==IfTrials::matched||trials==IfTrials::extended||trials==IfTrials::adaptive;
    }
    std::array<HistoryTrial,2> history{};
    bool enabled(unsigned i) const {
        return trials==IfTrials::automatic||trials==(i?IfTrials::coherent:IfTrials::history);
    }
    bool verified_segment=false;
    unsigned buffered=0;
    double last_fit=-1,last_key=-1;
    std::vector<float> samples;
    double origin=0,gathering=-1;
    Input input=Input::fm;
    Impl(Keys k,std::string c,const Observations& prior,bool review,PageReceiver::CaptureNotice notice,Profile p)
        :keys(std::move(k)),channel(std::move(c)),deliveries(keys,channel,25),review_positions(review),
         capture_notice(review?std::move(notice):PageReceiver::CaptureNotice{}),profile(p) {
        (void)field_plan(slot_at(phase),profile);
        if(prior.count()) {
            auto& p=previous.emplace_back();
            for(unsigned i=0;i<coordinates;++i)if(prior.at[i])
                p.evidence.add(i,Decision{0,*prior.at[i],1.e6,2.});
        }
    }
    void loss(PageReceiver::CaptureLoss reason) {
        if(capture_notice&&!loss_reported&&gathering>=0&&!samples.empty()) {
            loss_reported=true;
            // Diagnostics cannot alter acquisition or fail a radio session.
            try {capture_notice(slot_at(gathering),reason,unsigned(samples.size()));}
            catch(...) {}
        }
    }
    void gap() {samples.clear();gathering=-1;loss_reported=false;}
    void discard(PageReceiver::CaptureLoss reason) {loss(reason);gap();}
    void archive() {
        if(current.evidence.strong()||(buffered>=5&&common::estimate(initial).support)) {
            previous.push_front(current);
            if(previous.size()>3)previous.pop_back();
        }
        for(unsigned i=0;i<history.size();++i) {
            auto& h=history[i];
            auto& segment=h.segment;
            if(!segment.evidence.strong()&&!segment.fitted&&
               !(buffered>=5&&common::estimate(h.markers).support))continue;
            segment.first=current.first;
            segment.end=current.end;
            earlier[i].push_front(std::move(segment));
            if(earlier[i].size()>3)earlier[i].pop_back();
        }
        current={};detector.reset();nominal_detector.reset();alternate_detector.reset();
        saved={};next_pilot=0;initial={};history={};verified_segment=false;buffered=0;last_fit=-1;
    }
    void deliver(Reception& result,const Recovery& page,const std::array<Decision,coordinates>& choices,
                 bool ranked,bool combined,bool direct=false) {
        auto message=deliveries.push_page(page.record,page.erased);
        if(!message)return;
        verified_segment=true;
        result.message=std::move(message);
        result.continuation=combined;
        result.ranked=ranked;
        if(!review_positions)return;
        // Only a verified word supplies ground truth, never a search input.
        auto& review=result.review;
        review.required=static_cast<unsigned>(page_coded_bytes-page.erased.size());
        const auto code=encode(page.record,review.required);
        for(unsigned i=0;i<coordinates;++i) {
            const auto& d=choices[i];
            if(direct?d.separation>0:d.weak())(d.value==code[i]?review.correct:review.wrong).set(i);
        }
    }
    void check(Reception& result,const Evidence& evidence,bool combined) {
        for(bool ranked:{false,true}) {
            auto page=evidence.decode(keys,channel,ranked);
            if(!page)continue;
            deliver(result,*page,evidence.decisions,ranked,combined);
            return;
        }
    }
    // Always try a fresh pass before any prior. A separate trial with
    // each earlier segment prevents a bad intervening pass from vetoing it.
    void search(Reception& result,const Evidence& fresh,const std::deque<Segment>& priors) {
        check(result,fresh,false);
        if(result.message)return;
        auto aggregate=fresh;
        for(const auto& prior:priors) {
            auto pair=fresh;
            for(unsigned i=0;i<coordinates;++i) {
                pair.add(i,prior.evidence.decisions[i]);
                aggregate.add(i,prior.evidence.decisions[i]);
            }
            check(result,pair,true);
            if(result.message)return;
            if(prior.fitted) {
                auto alternative=fresh;
                for(unsigned i=0;i<coordinates;++i)
                    alternative.add(i,prior.fitted->decisions[i]);
                check(result,alternative,true);
                if(result.message)return;
            }
        }
        if(priors.size()>1)check(result,aggregate,true);
    }
    // Opportunity between the reply and next key. Collect only contiguous
    // post-reply PCM. A keyed interval, gap or format change is never quiet.
    static constexpr double late_shift=1.32;
    void background(double utc,std::span<const float> block,Input kind,
                    const AlternateProjection& alternate) {
        const auto slot=slot_at(utc);
        auto& w=saved[slot.pilot];
        if((w.samples.empty()&&w.history_input.empty())||w.slot.utc!=slot.utc||w.input!=kind||w.alternate_ready||
           !field_plan(slot,profile).active)return;
        const double start=slot.utc+2.60,end=slot.utc+end_background;
        const auto cursor=[&](double t) {
            return std::size_t(std::clamp(std::llround((t-utc)*rate),0LL,(long long)block.size()));
        };
        const auto a=cursor(start),b=cursor(end);
        if(a>=b)return;
        auto& x=w.background;
        const double first=utc+a/rate-slot.utc;
        if(w.interrupted||(!x.empty()&&std::abs(w.background_origin+x.size()/rate-first)>1.5/rate))
            x.clear();
        w.interrupted=false;
        if(x.empty())w.background_origin=first;
        if(x.size()+b-a<=std::size_t(1.37*rate))
            x.insert(x.end(),block.begin()+a,block.begin()+b);
        // A displaced IF carrier requires its own measured projection
        // while the corresponding radio blocks are still in FieldSearch.
        // Never substitute the main USB stream if that view is unavailable.
        if(w.view==Stored::View::alternate&&alternate&&x.size()>=30720&&
           utc+block.size()/rate>=end-1./rate) {
            auto view=alternate(slot.utc+w.background_origin,x.size());
            if(view.size()==x.size()&&std::ranges::all_of(view,[](float v) {
                return std::isfinite(v)&&std::abs(v)<=1.e6f;
            })) {
                if(!w.history_input.empty())w.history_control=std::move(x);
                x=std::move(view);w.alternate_ready=true;
            }
        }
    }
    using Timings=std::array<Timing,slots>;
    struct QueueBusy {};
    static void checkpoint(const Pressure& pressure) {
        if(pressure&&pressure())throw QueueBusy{};
    }
    void limited() {
        if(!pass.refinement_limited)report(slot_at(current.end),"refinement-limited",0,{});
        pass.refinement_limited=true;
    }
    std::optional<Reception> refine_reference(Timings& timing,const Pressure& pressure) {
        const auto fit=common::estimate(initial);
        const auto lanes=bytes_per_field(profile);
        common::ClockFit drift{};
        if(lanes>1) {
            std::array<double,slots> utc{};
            for(unsigned j=0;j<slots;++j)utc[j]=saved[j].slot.utc;
            drift=common::estimate_clock(initial,utc);
            if(!drift.first.support&&profile==Profile::rapid&&
               std::ranges::any_of(saved,[](const auto& w){return !w.history_input.empty();})) {
                drift=common::estimate_clock(initial,utc,true);
                if(drift.first.support) {
                    Decision marker{};
                    marker.delay=drift.first.delay;marker.hz=drift.first.hz;
                    marker.pilot_score=drift.first.support;
                    report(slot_at(current.end),"clock-consensus",0,marker);
                }
            }
        }
        if(!fit.support&&!drift.first.support)return {};
        // A compact timing cluster supports a second, narrower trial. Keep
        // the independent 34 ms search for real drift and reacquisition.
        unsigned tight=0;
        for(const auto& d:initial)
            if(d.strong()&&std::abs(d.delay-fit.delay)<=.012&&std::abs(d.hz-fit.hz)<=.75)++tight;
        struct Trial { Pair on{},control{}; };
        enum Search { wide,narrow,clock_fit,search_count };
        const std::array<bool,search_count> enabled{!regenerated&&fit.support>0,!regenerated&&tight>=5,drift.first.support>0};
        constexpr std::array<const char*,search_count> controls{
            "control-34ms","control-12ms","control-clock"};
        constexpr std::array<const char*,search_count> fitted{
            "fit-34ms","fit-12ms","fit-clock"};
        std::vector<std::array<Trial,search_count>> trials(slots);
        detail::search_tasks<16>(buffered,[&](unsigned lane,unsigned stride) {
            for(unsigned j=lane;j<slots;j+=stride) {
                checkpoint(pressure);
                const auto& w=saved[j];
                if(w.samples.empty())continue;
                const bool active=field_plan(w.slot,profile).active;
                const common::Window window{w.samples,w.origin};
                const auto score=[&](common::Window input,bool control) {
                    auto save=[&](Search s)->Pair& {
                        return control?trials[j][s].control:trials[j][s].on;
                    };
                    if(enabled[wide])save(wide)=common::score(input,j,fit,lanes,.034,control);
                    if(enabled[narrow])save(narrow)=common::score(input,j,fit,lanes,.012,control);
                    if(enabled[clock_fit])save(clock_fit)=common::score(
                        input,j,drift.at(w.slot.utc),lanes,common::clock_radius,control,true,bool(regenerated));
                };
                if(active)score(window,false);
                // Quiet keys use exactly the expected window. For active
                // keys the retained interval starts 1.32 s later.
                std::vector<float> pcm;
                auto reference=window;
                if(active) {
                    pcm=control_audio(w);
                    if(pcm.empty())continue;
                    reference={pcm,w.background_origin-late_shift};
                }
                score(reference,true);
            }
        });
        Reception result{};
        result.slot=slot_at(current.end);
        result.refined=true;
        result.paired=lanes>1;
        if(enabled[clock_fit])for(unsigned j=0;j<slots;++j) {
            const auto& trial=trials[j][clock_fit];
            if(!saved[j].usb_scale)timing[j]={trial.on[0],trial.control[0],saved[j].carrier_hz};
        }
        if(this->trials==IfTrials::matched)return {};
        for(auto s:{wide,narrow,clock_fit}) {
            checkpoint(pressure);
            if(!enabled[s])continue;
            std::vector<double> floor;
            for(unsigned j=0;j<slots;++j) {
                const auto& w=saved[j];
                if(w.samples.empty())continue;
                for(unsigned i=0;i<lanes;++i) {
                    auto& d=trials[j][s].control[i];
                    if(d.vote<=0)continue;
                    if(w.usb_scale)d.vote*=usb_scale;
                    floor.push_back(d.vote);
                    report(w.slot,controls[s],i,d);
                    if(s==wide){++pass.controls;if(d.strong())++pass.control_hits;}
                }
            }
            std::ranges::sort(floor);
            const double background_vote=floor.size()>=5?floor[(floor.size()-1)*9/10]:0.;
            Evidence extra;
            for(unsigned j=0;j<slots;++j) {
                const auto& w=saved[j];
                if(w.samples.empty())continue;
                const auto field=field_plan(w.slot,profile);
                const auto& trial=trials[j][s];
                for(unsigned i=0;i<field.count;++i) {
                    auto d=trial.on[i];
                    if(w.usb_scale)d.vote*=usb_scale;
                    if(s==clock_fit&&d.pilot_score<32.) {
                        report(w.slot,"marker-rejected",i,d);
                        continue;
                    }
                    report(w.slot,fitted[s],i,d);
                    if(!d.weak())continue;
                    const auto& control=trial.control[i];
                    if(d.vote<=std::max(background_vote,control.vote)) {
                        report(w.slot,"background-rejected",i,d);
                        ++pass.rejected;
                        continue;
                    }
                    extra.add(field.positions[i],d);
                    if(d.strong())pass.positions.set(field.positions[i]);
                }
            }
            result.strong=extra.strong();
            search(result,extra,previous);
            if(result.message)return result;
            // Keep both the independent original and fitted trials. A
            // conflicting fit must never evict the original from its branch.
            auto mixed=current.evidence;
            for(unsigned j=0;j<coordinates;++j)mixed.add(j,extra.decisions[j]);
            search(result,mixed,previous);
            if(result.message)return result;
            if(!current.fitted||(s!=clock_fit&&mixed.strong()>current.fitted->strong()))
                current.fitted=std::move(mixed);
        }
        return {};
    }
    static constexpr std::array views{Match::extended,Match::adaptive};
    bool use_view(Match mode) const {
        return trials==IfTrials::automatic||
               trials==(mode==Match::adaptive?IfTrials::adaptive:IfTrials::extended);
    }

    // One cold acquisition per public field, sharing the same translated
    // IF. Quiet keys supply only controls. Never rescan the complete pass
    // for a second marker family at a boundary.
    bool prepare_pilots(Stored& w,const Pressure& pressure) {
        if(w.history_input.empty()||w.usb_scale||!w.carrier_hz||verified_segment||
           (!use_view(Match::extended)&&!use_view(Match::adaptive)))return true;
        if(pressure&&pressure()){limited();return false;}
        const auto side=complex_if(w.history_input,w.input==Input::if12_inverted,w.carrier_hz);
        detail::search_tasks<2>(views.size(),[&](unsigned lane,unsigned stride) {
            for(unsigned k=lane;k<views.size();k+=stride) {
                if(!use_view(views[k]))continue;
                auto& v=w.pilots[k];
                v.pcm=k?pilot_reference(side):long_reference(side);
                if(field_plan(w.slot,profile).active)
                    v.marker=Detector{}.rapid_marker(w.slot.pilot,v.pcm,w.origin);
            }
        });
        return true;
    }

    // A pending bit belongs to the original slot, not a new copy of
    // the waveform. Never queue work across pass archival or rebase.
    void prepare_pending(const Pressure& pressure) {
        for(auto& w:saved)if(w.pilot_pending) {
            if(!prepare_pilots(w,pressure))return;
            w.pilot_pending=false;
        }
    }

    using Clocks=std::array<common::ClockFit,2>;
    Clocks clocks() const {
        std::array<double,slots> utc{};
        Clocks fits{};
        for(unsigned j=0;j<slots;++j)utc[j]=saved[j].slot.utc;
        for(unsigned k=0;k<views.size();++k)if(use_view(views[k])) {
            common::Train markers{};
            for(unsigned j=0;j<slots;++j)markers[j]=saved[j].pilots[k].marker;
            auto& fit=fits[k];
            fit=common::estimate_clock(markers,utc);
            if(!fit.first.support)fit=common::estimate_clock(markers,utc,true);
            if(!fit.first.support)fit=common::estimate_clock(initial,utc);
            if(!fit.first.support)fit=common::estimate_clock(initial,utc,true);
        }
        return fits;
    }

    // Once a key closes its raw and delayed inputs are immutable. A new
    // global clock can reuse its result only for exactly the same sample
    // limits and tone grid on BOTH windows. No approximate drift tolerance.
    static bool ready(const Stored& w,unsigned k,const common::ClockFit& clock) {
        const auto& v=w.pilots[k];
        if(!clock.first.support||v.pcm.empty())return true;
        const auto fit=clock.at(w.slot.utc);
        if(!v.fit.support||fit.hz!=v.fit.hz)return false;
        for(double origin:{w.origin,w.background_origin-late_shift})
            for(double edge:{-common::clock_radius,common::clock_radius})
                if(std::llround((fit.delay+edge-origin)*sample_rate)!=
                   std::llround((v.fit.delay+edge-origin)*sample_rate))return false;
        return true;
    }

    void score_pilots(unsigned j,const Clocks& fits) {
        auto& w=saved[j];
        std::vector<std::complex<float>> background;
        for(unsigned k=0;k<views.size();++k) {
            if(ready(w,k,fits[k]))continue;
            auto& v=w.pilots[k];
            const auto fit=fits[k].at(w.slot.utc);
            const auto score=[&](std::span<const float> x,double origin,bool control) {
                return common::score({x,origin},j,fit,4,common::clock_radius,control,true,true)[0];
            };
            Timing t{};
            t.center=w.carrier_hz;
            if(field_plan(w.slot,profile).active) {
                t.on=score(v.pcm,w.origin,false);
                if(w.background.size()>=30720) {
                    if(background.empty())background=complex_if(
                        w.background,w.input==Input::if12_inverted,t.center);
                    const auto bg=k?pilot_reference(background):long_reference(background);
                    t.off=score(bg,w.background_origin-late_shift,true);
                }
            } else t.off=score(v.pcm,w.origin,true);
            v.scored=t;
            v.fit=fit;
        }
    }

    // Service a small batch of closed keys while receiving. Keep only
    // the latest requested geometry, never a queue of prior clock fits.
    void advance_pilots(const Pressure& pressure) {
        if(profile!=Profile::rapid||verified_segment||buffered<5||
           (!use_view(Match::extended)&&!use_view(Match::adaptive)))return;
        if(pressure&&pressure())return;
        const auto fits=clocks();
        if(!fits[0].first.support&&!fits[1].first.support)return;
        std::array<unsigned,4> jobs{};
        unsigned count=0;
        for(unsigned n=0;n<slots&&count<jobs.size();++n) {
            const auto j=next_pilot;
            next_pilot=(next_pilot+1)%slots;
            const auto& w=saved[j];
            if(w.slot.utc>=current.end)continue;
            if(!ready(w,0,fits[0])||!ready(w,1,fits[1]))jobs[count++]=j;
        }
        if(count)detail::search_tasks<4>(count,[&](unsigned lane,unsigned stride) {
            for(unsigned n=lane;n<count;n+=stride)score_pilots(jobs[n],fits);
        });
    }

    // Late anchors can improve early fields. Only stale or as-yet
    // unscored windows need work before the final coverage reduction.
    Match select_clock(Timings& timing,const Pressure& pressure) {
        const auto fits=clocks();
        if(!fits[0].first.support&&!fits[1].first.support)return Match::standard;
        std::array<Timings,2> candidates{};
        detail::search_tasks<8>(buffered,[&](unsigned lane,unsigned stride) {
            for(unsigned j=lane;j<slots;j+=stride) {
                checkpoint(pressure);
                score_pilots(j,fits);
                for(unsigned k=0;k<views.size();++k)
                    if(fits[k].first.support)candidates[k][j]=saved[j].pilots[k].scored;
            }
        });
        const auto priority=[&](const Timings& t,Match mode) {
            return clock_priority(admit(t).positions,ranked_history[unsigned(mode)]);
        };
        auto best=priority(timing,Match::standard);
        Match selected=Match::standard;
        for(unsigned k=0;k<views.size();++k) {
            const auto covered=priority(candidates[k],views[k]);
            if(covered.second&&covered>=best) {
                best=covered;
                selected=views[k];
                timing=std::move(candidates[k]);
            }
        }
        return selected;
    }

    std::optional<Reception> refine(const Pressure& pressure={}) try {
        if(buffered<5||current.end==last_fit)return {};
        last_fit=current.end;
        checkpoint(pressure);
        Timings timing{};
        if(trials!=IfTrials::extended&&trials!=IfTrials::adaptive) {
            if(auto result=refine_reference(timing,pressure))return result;
            if(profile!=Profile::rapid||trials==IfTrials::reference)return {};
            for(unsigned i=0;i<history.size();++i)if(enabled(i))
                if(auto result=refine_history(i,timing,pressure))return result;
        }
        // Original control and strong-position summaries still cover
        // verified segments. No direct waveform work remains for them.
        if(verified_segment||(!isolated_match()&&trials!=IfTrials::automatic))return {};
        checkpoint(pressure);
        prepare_pending(pressure);
        const auto mode=select_clock(timing,pressure);
        return refine_matched(timing,mode,pressure);
    } catch(const QueueBusy&) {
        // Worker results are private until the stage joins. A stopped
        // search cannot publish an incomplete control set or enqueue work.
        limited();
        return {};
    }

    struct Admitted {
        std::vector<unsigned> keys;
        std::bitset<coordinates> positions;
    };
    Admitted admit(const Timings& timing) const {
        std::vector<double> controls;
        for(unsigned j=0;j<slots;++j) {
            if(!saved[j].history_input.empty()&&timing[j].center&&timing[j].off.pilot_score>0)
                controls.push_back(timing[j].off.pilot_score);
        }
        if(controls.size()<5)return {};
        std::ranges::sort(controls);
        const double floor=controls[(controls.size()-1)*9/10];
        Admitted admitted;
        for(unsigned j=0;j<slots;++j) {
            const auto& d=timing[j].on;
            if(saved[j].history_input.empty()||!timing[j].center||!d.paired||!d.marker_ok()||
               d.pilot_score<32||d.pilot_score<=std::max(floor,timing[j].off.pilot_score))continue;
            const auto field=field_plan(saved[j].slot,profile);
            if(!field.active)continue;
            admitted.keys.push_back(j);
            for(auto pos:field.positions)admitted.positions.set(pos);
        }
        return admitted;
    }

    // Revisit original complex IF only after ordinary acquisition. The
    // chosen pilot train supplies time, tone and center, never data bytes.
    std::optional<Reception> refine_matched(const Timings& timing,Match mode,const Pressure& pressure) {
        auto& matched_history=ranked_history[unsigned(mode)];
        const bool isolated=isolated_match();
        const bool extended=mode==Match::extended,adaptive=mode==Match::adaptive;
        const auto eligible=admit(timing).keys;
        if(eligible.empty())return {};
        const auto label=adaptive?"adaptive-pilot":extended?"long-pilot":"match-pilot";
        for(auto j:eligible)report(saved[j].slot,label,0,timing[j].on);
        // Store only the three tentative winners per lane. All banks see
        // the entire 256-choice alphabet. They never share a page equation.
        using Winners=std::array<Pair,3>;
        const auto score=[&](unsigned j,std::span<const float> input,double origin,Winners& out) {
            const auto& w=saved[j];
            const auto& marker=timing[j].on;
            const auto start=std::llround((marker.delay-origin)*sample_rate);
            if(start<0||std::size_t(start)+extent>input.size()/4||input.size()<30720)return;
            auto base=complex_if(input,w.input==Input::if12_inverted,timing[j].center);
            auto data=std::span(base).subspan(std::size_t(start),extent);
            // Scale extreme finite inputs before accumulating squared powers
            // and their variance. This common gain preserves every ranking.
            float peak=0;
            for(auto z:data)peak=std::max({peak,std::abs(z.real()),std::abs(z.imag())});
            if(peak>1.f)for(auto& z:data)z/=peak;
            const auto confidence=adaptive?fit_rapid_pilot(data.first(training),j,float(marker.hz)).coherence:1.f;
            const auto banks=regenerated?regenerated(data,j,float(marker.hz),marker.polarity!=0):
                adaptive?match_rapid_if_adaptive(data,j,float(marker.hz)):
                extended?match_rapid_if_fine(data,j,float(marker.hz)):
                         match_rapid_if(data,j,float(marker.hz));
            for(unsigned k=0;k<3;++k)for(unsigned l=0;l<4;++l) {
                const auto& rank=k==0?banks.character[l]:k==1?banks.half[l]:banks.lane[l];
                auto& d=out[k][l];
                d.slot=j;d.paired=true;d.tracked=1;
                d.delay=marker.delay;d.hz=marker.hz;
                d.pilot_score=marker.pilot_score;d.pilot_ratio=marker.pilot_ratio;
                d.value=rank.best();d.ratio=rank.ratio();
                // The matched powers have a different noise distribution.
                // Keep vote zero. Never promote them to strong positions.
                // Poor pilot agreement reduces the priority of a large
                // gap found after profiling independent character fits.
                // Never transfer a fitted lag or RF rate into a data byte.
                d.separation=rank.separation()*(k==0?confidence:1.f);
            }
        };
        std::vector<Winners> results(slots);
        // The isolated comparison also challenges each bank with the
        // identically aligned off-time waveform, even without a valid pilot.
        // Its ordering and page test cannot feed back into reception.
        std::vector<Winners> off(isolated?slots:0);
        detail::search_tasks<8>(unsigned(eligible.size()),[&](unsigned worker,unsigned stride) {
            for(unsigned i=worker;i<eligible.size();i+=stride) {
                checkpoint(pressure);
                const auto j=eligible[i];
                const auto& w=saved[j];
                score(j,w.history_input,w.origin,results[j]);
                if(!off.empty())score(j,w.alternate_ready?w.history_control:w.background,
                                      w.background_origin-late_shift,off[j]);
            }
        });
        Reception result{};
        result.slot=slot_at(current.end);
        result.refined=result.paired=true;
        const auto stages=adaptive?std::array{"adaptive-character","adaptive-half","adaptive-lane"}:
                          extended?std::array{"long-character","long-half","long-lane"}:
                                   std::array{"match-character","match-half","match-lane"};
        const auto verified=adaptive?std::array{"verified-adaptive-character","verified-adaptive-half","verified-adaptive-lane"}:
                            extended?std::array{"verified-long-character","verified-long-half","verified-long-lane"}:
                                     std::array{"verified-character","verified-half","verified-lane"};
        constexpr std::array background{"off-character","off-half","off-lane"};
        MatchedSegment fresh{current.end,{}};
        for(unsigned k=0;k<3;++k) {
            auto& best=fresh.picks[k];
            for(auto j:eligible) {
                const auto slot=saved[j].slot;
                const auto field=field_plan(slot,profile);
                for(unsigned l=0;l<4;++l) {
                    if(!off.empty()&&off[j][k][l].paired)
                        report(slot,background[k],l,off[j][k][l]);
                    const auto& d=results[j][k][l];
                    if(!std::isfinite(d.separation)||d.separation<=0)continue;
                    report(slot,stages[k],l,d);
                    auto& previous=best[field.positions[l]];
                    if(d.separation>previous.separation)previous=d;
                }
            }
        }
        const auto merge=[](DirectPicks& dest,const DirectPicks& source) {
            for(unsigned i=0;i<coordinates;++i)
                if(source[i].separation>dest[i].separation)dest[i]=source[i];
        };
        // Try all fresh rankings before consulting earlier segments.
        // Every continuation uses only one integration length.
        const auto attempt=[&](unsigned k,const DirectPicks& best,bool combined) {
            checkpoint(pressure);
            std::vector<unsigned> order;
            for(unsigned i=0;i<coordinates;++i)if(best[i].separation>0)order.push_back(i);
            if(order.size()<source_count)return;
            std::stable_sort(order.begin(),order.end(),[&](unsigned a,unsigned b) {
                return best[a].separation>best[b].separation;
            });
            auto page=decode_order(best,order,keys,channel,true);
            if(page) {
                report(result.slot,verified[k],4,{});
                if(!result.message) {
                    if(review_positions)result.review.candidates=unsigned(order.size());
                    deliver(result,*page,best,true,combined,true);
                }
            }
        };
        for(unsigned k=0;k<3;++k) {
            attempt(k,fresh.picks[k],false);
            if(result.message&&!isolated)break;
        }
        for(unsigned k=0;k<3&&!matched_history.empty()&&!result.message;++k) {
            auto aggregate=fresh.picks[k];
            for(const auto& prior:matched_history) {
                auto pair=fresh.picks[k];
                merge(pair,prior.picks[k]);
                merge(aggregate,prior.picks[k]);
                attempt(k,pair,true);
                if(result.message)break;
            }
            if(!result.message&&matched_history.size()>1)attempt(k,aggregate,true);
        }
        if(!verified_segment) {
            matched_history.push_front(std::move(fresh));
            if(matched_history.size()>3)matched_history.pop_back();
        }
        if(result.message)return result;
        return {};
    }

    std::optional<Reception> refine_history(unsigned index,Timings& timing,const Pressure& pressure) {
        const auto mode=index?HistoryMode::coherent:HistoryMode::power;
        // A carrier fade may have kept the reference branch from acquiring
        // any pilot. Derive a second fit from sideband observations alone.
        std::array<double,slots> utc{};
        for(unsigned j=0;j<slots;++j)utc[j]=saved[j].slot.utc;
        const auto fit=common::estimate_clock(history[index].markers,utc);
        if(!fit.first.support)return {};
        struct Trial {Pair on{},off{};};
        std::vector<Trial> results(slots);
        detail::search_tasks<8>(buffered,[&](unsigned lane,unsigned stride) {
            for(unsigned j=lane;j<slots;j+=stride) {
                checkpoint(pressure);
                const auto& w=saved[j];
                if(w.history_input.empty()||!w.history_center[index])continue;
                const auto estimate=fit.at(w.slot.utc);
                const HistoryFit geometry{w.history_center[index],estimate.delay,estimate.hz};
                const auto score=[&](std::span<const float> x,double origin) {
                    return search_history(x,w.input==Input::if12_inverted,origin,j,mode,geometry).lanes;
                };
                const auto field=score(w.history_input,w.origin);
                if(field_plan(w.slot,profile).active) {
                    results[j].on=field;
                    const auto& background=w.alternate_ready?w.history_control:w.background;
                    if(background.size()>=30720)
                        results[j].off=score(background,w.background_origin-late_shift);
                } else results[j].off=field;
            }
        });
        std::vector<double> floor;
        for(unsigned j=0;j<slots;++j)for(unsigned lane=0;lane<4;++lane) {
            const auto& d=results[j].off[lane];
            if(d.vote<=0)continue;
            floor.push_back(d.vote);
            report(saved[j].slot,index?"control-coherent":"control-history",lane,d);
        }
        if(floor.size()<5)return {};
        std::ranges::sort(floor);
        const auto threshold=floor[(floor.size()-1)*9/10];
        Evidence fitted;
        for(unsigned j=0;j<slots;++j) {
            const auto& w=saved[j];
            if(w.history_input.empty())continue;
            const auto field=field_plan(w.slot,profile);
            for(unsigned lane=0;lane<field.count;++lane) {
                const auto& d=results[j].on[lane];
                if(d.pilot_score<32||!d.weak()||
                   d.vote<=std::max(threshold,results[j].off[lane].vote))continue;
                report(w.slot,index?"fit-coherent":"fit-history",lane,d);
                fitted.add(field.positions[lane],d);
                if(d.strong())pass.history_positions[index].set(field.positions[lane]);
            }
        }
        Reception result{};
        result.slot=slot_at(current.end);
        result.refined=result.paired=true;
        result.strong=fitted.strong();
        // Preserve a complete carrier-derived fit. When it cannot supply
        // a page, an independent sideband fit can qualify more coordinates.
        // Compare coverage before any direct ranking and keep one geometry.
        if(trials==IfTrials::automatic&&!verified_segment) {
            const auto count=admit(timing).positions.count();
            if(count<source_count) {
                Timings alternative{};
                for(unsigned j=0;j<slots;++j)alternative[j]={results[j].on[0],results[j].off[0],
                                                              saved[j].history_center[index]};
                if(admit(alternative).positions.count()>count)timing=std::move(alternative);
            }
        }
        const auto any=std::ranges::any_of(fitted.decisions,[](const Decision& d){return d.weak();});
        if(!any)return {};
        auto& track=history[index].segment;
        track.fitted=fitted;
        search(result,fitted,earlier[index]);
        if(result.message)report(result.slot,index?"verified-coherent":"verified-history",4,{});
        if(result.message)return result;
        return {};
    }
    std::optional<Reception> new_slot(double key,const Pressure& pressure={}) {
        // Manual and untracked inputs can run without a forecast boundary.
        // Never fold a second visit to a pilot onto the preceding waveform.
        std::optional<Reception> completed;
        if(current.end>=0&&(key-current.end>segment_gap||key<current.end||
                            key-current.first>=spacing*slots)) {
            completed=refine(pressure);
            archive();
        }
        const auto expired=[&](const auto& p) {
            return p.end>=0&&(key<p.end||key-p.end>history_seconds);
        };
        std::erase_if(previous,expired);
        for(auto& prior:earlier)std::erase_if(prior,expired);
        for(auto& prior:ranked_history)std::erase_if(prior,expired);
        return completed;
    }
    Reception accept(Slot slot,const Pair& values,std::optional<Reception> previous_result) {
        const auto field=field_plan(slot,profile);
        const auto lanes=bytes_per_field(profile);
        for(unsigned i=0;i<lanes;++i) {
            const auto& d=values[i];
            if(d.slot!=slot.pilot||d.value>=choices||!std::isfinite(d.vote)||d.vote<0||
               !std::isfinite(d.ratio)||d.ratio<0)
                throw std::invalid_argument("Invalid scheduled field decision");
        }
        if(current.first<0)current.first=slot.utc;
        current.end=last_key=slot.utc;
        bool any=false;
        if(field.active)++pass.fields;
        else ++pass.quiet;
        for(unsigned i=0;i<lanes;++i) {
            const auto& d=values[i];
            report(slot,field.active?"scheduled":"quiet",i,d);
            if(!field.active)continue;
            current.evidence.add(field.positions[i],d);
            if(d.strong())pass.positions.set(field.positions[i]);
            any|=d.weak();
        }
        Reception result{};
        result.slot=slot;result.decision=values[0];result.second=values[1];
        result.third=values[2];result.fourth=values[3];
        result.paired=lanes>1;result.quiet=!field.active;
        result.strong=current.evidence.strong();
        if(previous_result) {
            result.message=std::move(previous_result->message);
            result.continuation=previous_result->continuation;
            result.ranked=previous_result->ranked;
            result.review=previous_result->review;
            result.refined=true;
        } else if(any&&!isolated_match())search(result,current.evidence,previous);
        if(review_positions&&!previous_result)result.review.candidates=unsigned(std::ranges::count_if(
            current.evidence.decisions,[](const Decision& d){return d.weak();}));
        return result;
    }
    std::optional<Reception> complete(Slot slot,const PageReceiver::AlternateProjection& alternate,
                                      ProjectionCache& cache) {
        if(slot.utc==last_key)return {};
        if(samples.size()<30720) {loss(PageReceiver::CaptureLoss::short_capture);return {};}
        auto previous_result=new_slot(slot.utc,cache.pressure);
        auto& out=saved[slot.pilot];
        out.slot=slot;
        out.input=input;
        out.origin=origin-slot.utc;
        const auto field=field_plan(slot,profile);
        std::array<bool,2> new_history{};
        if(profile==Profile::rapid&&trials!=IfTrials::reference&&
           (input==Input::if12||input==Input::if12_inverted)) {
            out.history_input=samples;
            std::optional<Fold> scan;
            for(unsigned j=0;j<history.size();++j)if(enabled(j)) {
                const auto mode=j?HistoryMode::coherent:HistoryMode::power;
                const auto h=search_history(samples,input==Input::if12_inverted,out.origin,
                                             slot.pilot,mode,{},scan);
                scan=h.fold;
                out.history_center[j]=h.center_hz;
                if(field.active)history[j].markers[slot.pilot]=h.lanes[0];
                if(trials!=IfTrials::automatic) {
                    if(field.active)++buffered;
                    gap();
                    return accept(slot,h.lanes,std::move(previous_result));
                }
                for(unsigned i=0;i<4;++i) {
                    report(slot,field.active?(j?"coherent":"history"):
                                      (j?"quiet-coherent":"quiet-history"),i,h.lanes[i]);
                    if(field.active&&h.lanes[i].weak()) {
                        history[j].segment.evidence.add(field.positions[i],h.lanes[i]);
                        if(h.lanes[i].strong())pass.history_positions[j].set(field.positions[i]);
                        new_history[j]=true;
                    }
                }
            }
        }
        const auto* prepared=input==Input::fm?nullptr:&cache.prepare(origin,out.origin,input,samples);
        out.samples=prepared?prepared->pcm:fm_audio(samples);
        // The recorded starts were near 1.50 s. With 350 ms turnaround,
        // the longer model starts near 1.77 s. Retain its trailing flags
        // and timing guard before the next radio preparation at 2.63 s.
        // Searching to the end of capture admitted a false late maximum
        // in the recorded pass. Keep the fixed start gate at 1.33..1.85 s.
        const unsigned lanes=bytes_per_field(profile);
        const double scale=input==Input::usb?usb_scale:1.;
        const auto decide=[&](Detector& engine,std::span<const float> audio,double scale,unsigned view) {
            auto* reuse=cache.shared?&cache.pilots[view]:nullptr;
            // Known quiet intervals must never steer future locks.
            // A candidate alphabet is unknown to the ordinary byte bank.
            // Give every offline map the same cold pilot search. A byte
            // from a mismatched alphabet must never steer its next lock.
            if(lanes==4)return engine.decide_rapid(slot.pilot,audio,out.origin,1.59,.26,-14.,
                                                   field.active&&!regenerated,scale,reuse);
            if(lanes==2) {
                const auto pair=engine.decide_pair(slot.pilot,audio,out.origin,1.59,.26,-14.,field.active,scale,reuse);
                return Pair{pair[0],pair[1],{},{}};
            }
            return Pair{engine.decide(slot.pilot,audio,out.origin,1.59,.26,-14.,true,scale),{},{},{}};
        };
        std::vector<Pair> candidates{decide(detector,out.samples,scale,0)};
        std::vector<std::vector<float>> projections;
        projections.push_back(std::move(out.samples));
        const bool has_nominal=prepared&&!prepared->nominal.empty();
        if(has_nominal) {
            candidates.push_back(decide(nominal_detector,prepared->nominal,scale,1));
            projections.push_back(prepared->nominal);
        }
        double alternate_center=0.;
        if(prepared&&alternate) {
            auto projected=alternate(origin,samples.size());
            if(!projected.empty()) {
                if(projected.size()!=samples.size()||
                   std::ranges::any_of(projected,[](float x) {
                       return !std::isfinite(x)||std::abs(x)>1.e6f;
                   }))
                    throw std::invalid_argument("Invalid alternate SONATE projection interval");
                auto view=project_usb(projected,false);
                alternate_center=view.carrier_hz;
                candidates.push_back(decide(alternate_detector,view.pcm,usb_scale,2));
                projections.push_back(std::move(view.pcm));
            }
        }
        // A view of one field shares a projection and tracking history.
        // A competing view cannot supply an extra equation for that field.
        const auto best=std::size_t(std::ranges::max_element(candidates,{},[&](const Pair& p){
            // A competing IF view with a rejected marker must not hide
            // a valid field or supply a different byte on any lane.
            // A comparison waveform has no standard data lanes. Pick
            // its RF view using only the shared, measured marker.
            if(regenerated)return std::pair{p[0].paired&&p[0].marker_ok(),p[0].pilot_score};
            bool supported=false; double total=0.;
            for(unsigned lane=0;lane<lanes;++lane){supported|=p[lane].weak();total+=p[lane].vote;}
            return std::pair{lanes>1&&supported,total};
        })-candidates.begin());
        auto decisions=candidates[best];
        out.view=best==0?Stored::View::measured:best==1&&has_nominal?
            Stored::View::nominal:Stored::View::alternate;
        out.usb_scale=input==Input::usb||out.view==Stored::View::alternate;
        if(prepared)out.carrier_hz=out.view==Stored::View::alternate?alternate_center:
            out.view==Stored::View::nominal?(input==Input::usb?ssb_carrier_hz:12000.):prepared->carrier_hz;
        out.samples=std::move(projections[best]);
        for(unsigned j=0;j<lanes;++j) {
            auto& d=decisions[j];
            double conflict=0.;
            for(std::size_t i=0;i<candidates.size();++i) {
                if(i!=best&&(lanes==1||candidates[i][j].weak())&&candidates[i][j].value!=d.value)
                    conflict=std::max(conflict,candidates[i][j].vote);
            }
            if(conflict>0.)d.ratio=std::min(d.ratio,d.vote/conflict);
        }
        if(field.active) {
            unsigned anchor=0;
            for(unsigned lane=1;lane<lanes;++lane)
                if(decisions[lane].strong()!=decisions[anchor].strong()?
                   decisions[lane].strong():decisions[lane].merit()>decisions[anchor].merit())anchor=lane;
            initial[slot.pilot]=decisions[anchor];
            ++buffered;
        }
        gap();
        auto result=accept(slot,decisions,std::move(previous_result));
        if(field.active&&out.view==Stored::View::measured&&
           (input==Input::if12||input==Input::if12_inverted)&&
           std::any_of(decisions.begin(),decisions.begin()+lanes,[](const Decision& d){return d.strong();}))
            result.if_offset_hz=(out.carrier_hz-12000.)*(input==Input::if12_inverted?-1.:1.);
        if(!out.history_input.empty()) {
            if(cache.pilots_when==PilotWork::defer)out.pilot_pending=true;
            else {
                prepare_pending(cache.pressure);
                prepare_pilots(out,cache.pressure);
                advance_pilots(cache.pressure);
            }
        }
        for(unsigned i=0;i<history.size();++i)if(new_history[i]&&!result.message) {
            search(result,history[i].segment.evidence,earlier[i]);
            if(result.message)report(slot,i?"verified-coherent":"verified-history",4,{});
            if(result.message)result.strong=history[i].segment.evidence.strong();
        }
        return result;
    }
};

PageReceiver::PageReceiver(Keys keys,std::string channel,Observations history,bool review,CaptureNotice notice,Profile profile)
    :impl_(std::make_unique<Impl>(std::move(keys),std::move(channel),history,review,std::move(notice),profile)){}
std::unique_ptr<PageReceiver> IfComparison::make(IfTrials trial) {
    auto receiver=std::make_unique<PageReceiver>(Keys{},"0",Observations{},false,
                                                 PageReceiver::CaptureNotice{},Profile::rapid);
    receiver->impl_->trials=trial;
    return receiver;
}
std::unique_ptr<PageReceiver> IfComparison::regenerated(std::array<std::uint8_t,4> transitions) {
    return compare([transitions](auto data,unsigned j,float hz,bool) {
        return match_rapid_if(data,j,hz,transitions);
    });
}
std::unique_ptr<PageReceiver> IfComparison::compare(Scorer scorer,IfTrials trial) {
    if(!scorer)throw std::invalid_argument("Missing experimental IF scorer");
    if(trial!=IfTrials::matched&&trial!=IfTrials::extended)
        throw std::invalid_argument("Experimental IF scorer requires an isolated waveform trial");
    auto receiver=make(trial);
    receiver->impl_->regenerated=std::move(scorer);
    return receiver;
}
PageReceiver::~PageReceiver()=default;
void PageReceiver::discontinuity(CaptureLoss reason){
    impl_->discard(reason);
    if(impl_->last_key>=0)
        impl_->saved[slot_at(impl_->last_key).pilot].interrupted=true;
}
void PageReceiver::rebase(double utc) {
    if(!std::isfinite(utc)||utc<0)throw std::invalid_argument("Invalid SONATE-2 receive time");
    discontinuity();
    if(utc<impl_->last_key) {
        impl_->archive();
        impl_->previous.clear();
        for(auto& prior:impl_->earlier)prior.clear();
        for(auto& prior:impl_->ranked_history)prior.clear();
        impl_->pass={};impl_->last_pass={};
        impl_->last_key=-1;
    }
}
unsigned PageReceiver::strong() const {
    return std::max({impl_->current.evidence.strong(),impl_->history[0].segment.evidence.strong(),
                     impl_->history[1].segment.evidence.strong()});
}
Profile PageReceiver::profile() const {return impl_->profile;}
const PassSummary& PageReceiver::pass() const {return impl_->pass;}
const PassSummary& PageReceiver::last_pass() const {return impl_->last_pass;}
void PageReceiver::trace(Trace trace) {impl_->trace=std::move(trace);}
void PageReceiver::on_capture_loss(CaptureNotice notice) {
    if(impl_->review_positions)impl_->capture_notice=std::move(notice);
}
std::optional<Reception> PageReceiver::finish_pass(const Pressure& pressure) {
    impl_->discard(CaptureLoss::short_capture);
    auto result=impl_->refine(pressure);
    impl_->last_pass=impl_->pass;
    impl_->pass={};
    impl_->archive();
    return result;
}
Reception PageReceiver::observe(double key,const Decision& d) {
    if(impl_->profile!=Profile::sensitive)throw std::invalid_argument("Expected a paired field");
    const auto slot=slot_at(key);
    if(key!=slot.utc||key<=impl_->last_key)throw std::invalid_argument("Out of order scheduled decision");
    return impl_->accept(slot,{d,{},{},{}},impl_->new_slot(key));
}
Reception PageReceiver::observe_pair(double key,const std::array<Decision,2>& d) {
    if(impl_->profile==Profile::sensitive||impl_->profile==Profile::rapid)
        throw std::invalid_argument("Expected a two-lane field");
    const auto slot=slot_at(key);
    if(key!=slot.utc||key<=impl_->last_key)throw std::invalid_argument("Out of order scheduled decision");
    return impl_->accept(slot,{d[0],d[1],{},{}},impl_->new_slot(key));
}
Reception PageReceiver::observe_rapid(double key,const std::array<Decision,4>& d) {
    if(impl_->profile!=Profile::rapid)throw std::invalid_argument("Expected a rapid field");
    const auto slot=slot_at(key);
    if(key!=slot.utc||key<=impl_->last_key)throw std::invalid_argument("Out of order scheduled decision");
    return impl_->accept(slot,d,impl_->new_slot(key));
}

std::optional<Reception> PageReceiver::consume(double utc,std::span<const float> block,bool gap,Input input,
                                                const AlternateProjection& alternate,const Pressure& pressure,
                                                PilotWork pilots_when) {
    ProjectionCache cache{pressure};
    cache.pilots_when=pilots_when;
    return consume_block(utc,block,gap,input,alternate,cache);
}
std::optional<Reception> PageReceiver::consume_block(double utc,std::span<const float> block,bool gap,
                    Input input,const AlternateProjection& alternate,ProjectionCache& cache) {
    auto& state=*impl_;
    if((input!=Input::fm&&input!=Input::usb&&input!=Input::if12&&input!=Input::if12_inverted)||
       !std::isfinite(utc)||utc<0||block.size()>rate||
       std::ranges::any_of(block,[](float v){return !std::isfinite(v)||std::abs(v)>1.e6f;}))
        throw std::invalid_argument("Invalid SONATE-2 receive interval");
    if(gap)rebase(utc);
    else if(state.input!=input)state.discard(CaptureLoss::format_change);
    if(block.empty())return {};
    const double end=utc+block.size()/rate;
    // One block can overlap at most one public acquisition window.
    auto slot=slot_at(utc);
    if(slot.utc==state.last_key) {
        if(gap||state.input!=input)state.saved[slot.pilot].background.clear();
        state.background(utc,block,input,alternate);
        return {};
    }
    if(slot.utc<state.last_key||end<=slot.utc+begin_audio)return {};
    if(state.gathering!=slot.utc)state.discard(CaptureLoss::short_capture);
    else if(std::abs(state.origin+state.samples.size()/rate-utc)>capture_gap_seconds)
        state.discard(CaptureLoss::discontinuity);
    if(utc>=slot.utc+end_audio)return state.complete(slot,alternate,cache);
    const auto first=std::size_t(std::max(0LL,std::llround((slot.utc+begin_audio-utc)*rate)));
    const auto limit=std::min(block.size(),std::size_t(std::llround((slot.utc+end_audio-utc)*rate)));
    if(limit<=first)return {};
    if(state.gathering<0) {
        state.origin=utc+first/rate;
        state.input=input;state.gathering=slot.utc;
    }
    if(state.samples.size()+limit-first>std::size_t(rate*1.75)) {
        state.discard(CaptureLoss::short_capture);return {};
    }
    state.samples.insert(state.samples.end(),block.begin()+first,block.begin()+limit);
    if(end+1.e-6>=slot.utc+end_audio) {
        auto result=state.complete(slot,alternate,cache);
        state.background(utc,block,input,alternate);
        return result;
    }
    return {};
}

ProfileReceiver::ProfileReceiver(Keys keys,std::string channel,bool review,Profile profile,bool automatic) {
    if(automatic)
        receivers_[1].emplace(keys,channel,Observations{},review,
                              PageReceiver::CaptureNotice{},Profile::balanced);
    if(automatic)
        receivers_[2].emplace(keys,channel,Observations{},review,
                              PageReceiver::CaptureNotice{},Profile::rapid);
    receivers_[0].emplace(std::move(keys),std::move(channel),Observations{},review,
                          PageReceiver::CaptureNotice{},automatic?Profile::sensitive:profile);
}
void ProfileReceiver::report_losses_on(unsigned index,PageReceiver::CaptureNotice notice) {
    at(index).on_capture_loss(std::move(notice));
    for(unsigned i=0;i<size();++i)if(i!=index)at(i).on_capture_loss({});
}

PageReceiver& ProfileReceiver::at(unsigned i) {
    if(i>=size())throw std::out_of_range("SONATE receive profile index");
    return *receivers_[i];
}
const PageReceiver& ProfileReceiver::at(unsigned i) const {
    if(i>=size())throw std::out_of_range("SONATE receive profile index");
    return *receivers_[i];
}
bool ProfileReceiver::matches(Profile profile,bool automatic) const {
    return automatic?size()==3:size()==1&&at(0).profile()==profile;
}
ProfileReceiver::Results ProfileReceiver::consume(double utc,std::span<const float> block,bool gap,
                                                Input input,const PageReceiver::AlternateProjection& alternate,
                                                const PageReceiver::Pressure& pressure) {
    Results out;
    PageReceiver::ProjectionCache cache{pressure};
    cache.shared=size()>1;
    if(size()==1||!alternate||input==Input::fm) {
        for(unsigned i=0;i<size();++i)out[i]=at(i).consume_block(utc,block,gap,input,alternate,cache);
        return out;
    }
    // FieldSearch can be stateful. A block spans at most one requested
    // interval. Cache even a failed projection, but only for this call.
    struct View {
        double first=-1.;
        std::size_t count=0;
        std::vector<float> samples;
    } view;
    const PageReceiver::AlternateProjection project=[&](double first,std::size_t count) {
        if(first!=view.first||count!=view.count)
            view={first,count,alternate(first,count)};
        return view.samples;
    };
    for(unsigned i=0;i<size();++i)out[i]=at(i).consume_block(utc,block,gap,input,project,cache);
    return out;
}
ProfileReceiver::Results ProfileReceiver::finish_pass(const PageReceiver::Pressure& pressure) {
    Results out;
    for(unsigned i=0;i<size();++i)out[i]=at(i).finish_pass(pressure);
    return out;
}
void ProfileReceiver::discontinuity(PageReceiver::CaptureLoss reason) {
    for(unsigned i=0;i<size();++i)at(i).discontinuity(reason);
}
void ProfileReceiver::rebase(double utc) {
    for(unsigned i=0;i<size();++i)at(i).rebase(utc);
}
unsigned ProfileReceiver::strong() const {
    unsigned best=0;
    for(unsigned i=0;i<size();++i)best=std::max(best,at(i).strong());
    return best;
}
} // namespace datapump::tunnel::sonate
