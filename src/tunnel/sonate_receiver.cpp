#include "datapump/tunnel/sonate_receiver.hpp"
#include "datapump/tunnel/sonate_projection.hpp"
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

// Reuse precisely the same timing grid, waveform and phase hypotheses for
// on-time and control windows. A partial window cannot serve as a control.
using Scores=std::array<Decision,4>;
static Scores score(Window w,unsigned pilot,const Fit& fit,unsigned lanes,double radius,
                    bool full_window=false) {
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
    if(lanes==4) {
        bank.search_rapid(window,ranks,float(fit.hz),1,&pilot_peak,&competitor,true);
        if(!(pilot_peak.vote>0))return result;
        bank.search_rapid(window.subspan(pilot_peak.start,extent),ranks,float(fit.hz),1);
    } else if(lanes==2) {
        std::array<Ranked,2> pair{};
        bank.search_pair(window,pair,float(fit.hz),1,&pilot_peak,&competitor,true);
        if(!(pilot_peak.vote>0))return result;
        bank.search_pair(window.subspan(pilot_peak.start,extent),pair,float(fit.hz),1);
        ranks[0]=std::move(pair[0]);ranks[1]=std::move(pair[1]);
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
       !std::isfinite(d.vote)||!std::isfinite(d.ratio)||d.vote<0||d.ratio<0)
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
            } else if(j+1<n)continue;
            if(auto result=recover(set,keys,channel,k))return result;
        }
    }
    return {};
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
}

struct PageReceiver::Impl {
    Keys keys;
    std::string channel;
    Assembler deliveries;
    const bool review_positions;
    PageReceiver::CaptureNotice capture_notice;
    Profile profile;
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
    common::Train initial{};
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
        current={};detector.reset();nominal_detector.reset();alternate_detector.reset();
        saved={};initial={};buffered=0;last_fit=-1;
    }
    void check(Reception& result,const Evidence& evidence,bool combined) {
        for(bool ranked:{false,true}) {
            auto page=evidence.decode(keys,channel,ranked);
            if(!page)continue;
            auto message=deliveries.push_page(page->record,page->erased);
            if(message) {
                result.message=std::move(message);
                result.continuation=combined;
                result.ranked=ranked;
                if(review_positions) {
                    // Reconstruct only this verified word, locally. Include
                    // weak candidates that a ranked trial left out.
                    auto& review=result.review;
                    review.required=static_cast<unsigned>(page_coded_bytes-page->erased.size());
                    const auto code=encode(page->record,review.required);
                    for(unsigned i=0;i<coordinates;++i) {
                        const auto& d=evidence.decisions[i];
                        if(d.weak())(d.value==code[i]?review.correct:review.wrong).set(i);
                    }
                }
            }
            return;
        }
    }
    // Always try a fresh pass before any prior. A separate trial with
    // each earlier segment prevents a bad intervening pass from vetoing it.
    void search(Reception& result,const Evidence& fresh) {
        check(result,fresh,false);
        if(result.message)return;
        auto aggregate=fresh;
        for(const auto& prior:previous) {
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
        if(previous.size()>1)check(result,aggregate,true);
    }
    // Opportunity between the reply and next key. Collect only contiguous
    // post-reply PCM. A keyed interval, gap or format change is never quiet.
    static constexpr double late_shift=1.32;
    void background(double utc,std::span<const float> block,Input kind,
                    const AlternateProjection& alternate) {
        const auto slot=slot_at(utc);
        auto& w=saved[slot.pilot];
        if(w.samples.empty()||w.slot.utc!=slot.utc||w.input!=kind||w.alternate_ready||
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
            })) {x=std::move(view);w.alternate_ready=true;}
        }
    }
    std::optional<Reception> refine() {
        if(buffered<5||current.end==last_fit)return {};
        last_fit=current.end;
        const auto fit=common::estimate(initial);
        if(!fit.support)return {};
        const auto lanes=bytes_per_field(profile);
        // A compact timing cluster supports a second, narrower trial. Keep
        // the independent 34 ms search for real drift and reacquisition.
        unsigned tight=0;
        for(const auto& d:initial)
            if(d.strong()&&std::abs(d.delay-fit.delay)<=.012&&std::abs(d.hz-fit.hz)<=.75)++tight;
        struct Trial { Pair wide{},narrow{},control{},narrow_control{}; };
        std::array<Trial,slots> trials{};
        detail::search_tasks<16>(buffered,[&](unsigned lane,unsigned stride) {
            for(unsigned j=lane;j<slots;j+=stride) {
                const auto& w=saved[j];
                if(w.samples.empty())continue;
                auto& trial=trials[j];
                const bool active=field_plan(w.slot,profile).active;
                const common::Window window{w.samples,w.origin};
                if(active) {
                    trial.wide=common::score(window,j,fit,lanes,.034);
                    if(tight>=5)trial.narrow=common::score(window,j,fit,lanes,.012);
                }
                // Quiet keys use exactly the expected window. For active
                // keys the retained interval starts 1.32 s later.
                std::vector<float> pcm;
                auto reference=window;
                if(active) {
                    if(w.background.size()<30720)continue;
                    if(w.input==Input::usb) {
                        if(w.view==Stored::View::alternate&&!w.alternate_ready)continue;
                        const bool nominal=w.view==Stored::View::nominal;
                        auto projection=project_usb(w.background,nominal);
                        pcm=nominal&&!projection.nominal.empty()?
                            std::move(projection.nominal):std::move(projection.pcm);
                    } else pcm=fm_audio(w.background);
                    reference={pcm,w.background_origin-late_shift};
                }
                trial.control=common::score(reference,j,fit,lanes,.034,true);
                if(tight>=5)trial.narrow_control=common::score(reference,j,fit,lanes,.012,true);
            }
        });
        Reception result{};
        result.slot=slot_at(current.end);
        result.refined=true;
        result.paired=lanes>1;
        for(bool narrow:{false,true}) {
            if(narrow&&tight<5)break;
            std::vector<double> floor;
            for(unsigned j=0;j<slots;++j) {
                const auto& w=saved[j];
                if(w.samples.empty())continue;
                auto& t=trials[j];
                for(unsigned i=0;i<lanes;++i) {
                    auto& d=(narrow?t.narrow_control:t.control)[i];
                    if(d.vote<=0)continue;
                    if(w.input==Input::usb)d.vote*=usb_scale;
                    floor.push_back(d.vote);
                    report(w.slot,narrow?"control-12ms":"control-34ms",i,d);
                    if(!narrow){++pass.controls;if(d.strong())++pass.control_hits;}
                }
            }
            std::ranges::sort(floor);
            const double background_vote=floor.size()>=5?floor[(floor.size()-1)*9/10]:0.;
            Evidence extra;
            for(unsigned j=0;j<slots;++j) {
                const auto& w=saved[j];
                if(w.samples.empty())continue;
                const auto field=field_plan(w.slot,profile);
                const auto& trial=trials[j];
                for(unsigned i=0;i<field.count;++i) {
                    auto d=(narrow?trial.narrow:trial.wide)[i];
                    if(w.input==Input::usb)d.vote*=usb_scale;
                    report(w.slot,narrow?"fit-12ms":"fit-34ms",i,d);
                    if(!d.weak())continue;
                    const auto& control=(narrow?trial.narrow_control:trial.control)[i];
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
            search(result,extra);
            if(result.message)return result;
            // Keep both the independent original and fitted trials. A
            // conflicting fit must never evict the original from its branch.
            auto mixed=current.evidence;
            for(unsigned j=0;j<coordinates;++j)mixed.add(j,extra.decisions[j]);
            search(result,mixed);
            if(result.message)return result;
            if(!current.fitted||mixed.strong()>current.fitted->strong())
                current.fitted=std::move(mixed);
        }
        return {};
    }
    std::optional<Reception> new_slot(double key) {
        // Manual and untracked inputs can run without a forecast boundary.
        // Never fold a second visit to a pilot onto the preceding waveform.
        std::optional<Reception> completed;
        if(current.end>=0&&(key-current.end>segment_gap||key<current.end||
                            key-current.first>=spacing*slots)) {
            completed=refine();
            archive();
        }
        std::erase_if(previous,[&](const Segment& p){
            return p.end>=0&&(key<p.end||key-p.end>history_seconds);
        });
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
        } else if(any)search(result,current.evidence);
        if(review_positions)result.review.candidates=unsigned(std::ranges::count_if(
            current.evidence.decisions,[](const Decision& d){return d.weak();}));
        return result;
    }
    std::optional<Reception> complete(Slot slot,const PageReceiver::AlternateProjection& alternate) {
        if(slot.utc==last_key)return {};
        if(samples.size()<30720) {loss(PageReceiver::CaptureLoss::short_capture);return {};}
        auto previous_result=new_slot(slot.utc);
        auto& out=saved[slot.pilot];
        out.slot=slot;
        out.input=input;
        out.origin=origin-slot.utc;
        Projection usb;
        if(input==Input::usb) {
            usb=project_usb(samples,true);
            out.samples=std::move(usb.pcm);
        } else out.samples=fm_audio(samples);
        // The recorded starts were near 1.50 s. With 350 ms turnaround,
        // the longer model starts near 1.77 s. Retain its trailing flags
        // and timing guard before the next radio preparation at 2.63 s.
        // Searching to the end of capture admitted a false late maximum
        // in the recorded pass. Keep the fixed start gate at 1.33..1.85 s.
        const auto field=field_plan(slot,profile);
        const unsigned lanes=bytes_per_field(profile);
        const double scale=input==Input::usb?usb_scale:1.;
        const auto decide=[&](Detector& engine,std::span<const float> audio) {
            // Known quiet intervals must never steer future locks.
            if(lanes==4)return engine.decide_rapid(slot.pilot,audio,out.origin,1.59,.26,-14.,field.active,scale);
            if(lanes==2) {
                const auto pair=engine.decide_pair(slot.pilot,audio,out.origin,1.59,.26,-14.,field.active,scale);
                return Pair{pair[0],pair[1],{},{}};
            }
            return Pair{engine.decide(slot.pilot,audio,out.origin,1.59,.26,-14.,true,scale),{},{},{}};
        };
        std::vector<Pair> candidates{decide(detector,out.samples)};
        std::vector<std::vector<float>> projections;
        projections.push_back(std::move(out.samples));
        const bool has_nominal=!usb.nominal.empty();
        if(has_nominal) {
            candidates.push_back(decide(nominal_detector,usb.nominal));
            projections.push_back(std::move(usb.nominal));
        }
        if(input==Input::usb&&alternate) {
            auto projected=alternate(origin,samples.size());
            if(!projected.empty()) {
                if(projected.size()!=samples.size()||
                   std::ranges::any_of(projected,[](float x) {
                       return !std::isfinite(x)||std::abs(x)>1.e6f;
                   }))
                    throw std::invalid_argument("Invalid alternate SONATE projection interval");
                auto view=project_usb(projected,false);
                candidates.push_back(decide(alternate_detector,view.pcm));
                projections.push_back(std::move(view.pcm));
            }
        }
        // A view of one field shares a projection and tracking history.
        // A competing view cannot supply an extra equation for that field.
        const auto best=std::size_t(std::ranges::max_element(candidates,{},[&](const Pair& p){
            // A competing IF view with a rejected marker must not hide
            // a valid field or supply a different byte on any lane.
            bool supported=false; double total=0.;
            for(unsigned lane=0;lane<lanes;++lane){supported|=p[lane].weak();total+=p[lane].vote;}
            return std::pair{lanes>1&&supported,total};
        })-candidates.begin());
        auto decisions=candidates[best];
        out.view=best==0?Stored::View::measured:best==1&&has_nominal?
            Stored::View::nominal:Stored::View::alternate;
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
        return accept(slot,decisions,std::move(previous_result));
    }
};

PageReceiver::PageReceiver(Keys keys,std::string channel,Observations history,bool review,CaptureNotice notice,Profile profile)
    :impl_(std::make_unique<Impl>(std::move(keys),std::move(channel),history,review,std::move(notice),profile)){}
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
        impl_->pass={};impl_->last_pass={};
        impl_->last_key=-1;
    }
}
unsigned PageReceiver::strong() const {return impl_->current.evidence.strong();}
Profile PageReceiver::profile() const {return impl_->profile;}
const PassSummary& PageReceiver::pass() const {return impl_->pass;}
const PassSummary& PageReceiver::last_pass() const {return impl_->last_pass;}
void PageReceiver::trace(Trace trace) {impl_->trace=std::move(trace);}
void PageReceiver::on_capture_loss(CaptureNotice notice) {
    if(impl_->review_positions)impl_->capture_notice=std::move(notice);
}
std::optional<Reception> PageReceiver::finish_pass() {
    impl_->discard(CaptureLoss::short_capture);
    auto result=impl_->refine();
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
                                                const AlternateProjection& alternate) {
    auto& state=*impl_;
    if(!std::isfinite(utc)||utc<0||block.size()>rate||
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
    if(utc>=slot.utc+end_audio)return state.complete(slot,alternate);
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
        auto result=state.complete(slot,alternate);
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
                                                Input input,const PageReceiver::AlternateProjection& alternate) {
    Results out;
    if(size()==1||!alternate||input!=Input::usb) {
        for(unsigned i=0;i<size();++i)out[i]=at(i).consume(utc,block,gap,input,alternate);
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
    for(unsigned i=0;i<size();++i)out[i]=at(i).consume(utc,block,gap,input,project);
    return out;
}
ProfileReceiver::Results ProfileReceiver::finish_pass() {
    Results out;
    for(unsigned i=0;i<size();++i)out[i]=at(i).finish_pass();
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
