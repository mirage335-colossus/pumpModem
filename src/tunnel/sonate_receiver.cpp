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
        if(d.slot==i&&d.vote>38&&d.ratio>1.10&&std::isfinite(d.delay)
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

// One shared, continuously estimated tone. Keep a fixed timing uncertainty
// within each public slot. Insufficient recording or fit means erasure.
Train rescore(const Windows& windows,const Train& first) {
    const auto fit=estimate(first);
    Train out{};
    // Revisit independent stored fields only after the common fit is
    // fixed. Commit the resulting train in public slot order after join.
    const auto count=fit.support?std::ranges::count_if(windows,
        [](const auto& w){return w.audio.size()>=extent;}):0;
    detail::search_tasks<16>(count,[&](unsigned lane,unsigned stride) {
        for(unsigned i=lane;i<slots;i+=stride) {
            auto& d=out[i];d.slot=i;
            auto [x,origin]=windows[i];
            if(!fit.support||x.size()<extent||!std::isfinite(origin)||std::abs(origin)>5)continue;
            const auto lo=std::max(0LL,std::llround((fit.delay-.034-origin)*sample_rate));
            const auto hi=std::min((long long)x.size()-extent,std::llround((fit.delay+.034-origin)*sample_rate));
            if(hi<lo)continue;
            auto start=std::chrono::steady_clock::now();
            Bank bank(i);
            Ranked r;
            bank.search(x.subspan(lo,hi-lo+extent),r,float(fit.hz),1);
            auto v=r.best();auto hit=r.hits[v];
            if(hit.vote<=0)continue;
            d.value=v;d.vote=hit.vote;d.ratio=r.ratio();d.hz=hit.hz;
            d.delay=origin+(lo+hit.start)/double(sample_rate);d.polarity=hit.polarity;d.tracked=1;
            d.seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        }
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
constexpr double rate=48000, begin_audio=1., end_audio=2.56, usb_scale=2300./6000.;
constexpr double history_seconds=48*3600.,segment_gap=90.;
struct Segment { double first=-1,end=-1; Evidence evidence; };
struct Stored {
    std::vector<float> samples;
    double origin=0;
    unsigned position=0;
    Input input=Input::fm;
};
}

struct PageReceiver::Impl {
    Keys keys;
    std::string channel;
    Assembler deliveries;
    const bool review_positions;
    PageReceiver::CaptureNotice capture_notice;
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
    Impl(Keys k,std::string c,const Observations& prior,bool review,PageReceiver::CaptureNotice notice)
        :keys(std::move(k)),channel(std::move(c)),deliveries(keys,channel,25),review_positions(review),
         capture_notice(review?std::move(notice):PageReceiver::CaptureNotice{}) {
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
        }
        if(previous.size()>1)check(result,aggregate,true);
    }
    std::optional<Reception> refine() {
        if(buffered<5||current.end==last_fit)return {};
        last_fit=current.end;
        common::Windows windows{};
        for(unsigned j=0;j<slots;++j)windows[j]={saved[j].samples,saved[j].origin};
        const auto refined=common::rescore(windows,initial);
        Evidence extra;
        for(auto d:refined) {
            const auto& s=saved[d.slot];
            if(s.samples.empty())continue;
            if(s.input==Input::usb)d.vote*=usb_scale;
            extra.add(s.position,d);
        }
        Reception result{};
        result.slot=slot_at(current.end);
        result.refined=true;
        result.strong=extra.strong();
        search(result,extra);
        if(!result.message)for(unsigned j=0;j<coordinates;++j)
            current.evidence.add(j,extra.decisions[j]);
        return result.message?std::optional{std::move(result)}:std::nullopt;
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
    Reception accept(Slot slot,const Decision& d,std::optional<Reception> previous_result) {
        if(d.slot!=slot.pilot)throw std::invalid_argument("Unexpected scheduled pilot");
        current.evidence.add(slot.position,d);
        if(current.first<0)current.first=slot.utc;
        current.end=last_key=slot.utc;
        Reception result{};
        result.slot=slot;result.decision=d;result.strong=current.evidence.strong();
        if(previous_result) {
            result.message=std::move(previous_result->message);
            result.continuation=previous_result->continuation;
            result.ranked=previous_result->ranked;
            result.review=previous_result->review;
            result.refined=true;
        } else if(d.weak())search(result,current.evidence);
        return result;
    }
    std::optional<Reception> complete(Slot slot,const PageReceiver::AlternateProjection& alternate) {
        if(slot.utc==last_key)return {};
        if(samples.size()<30720) {loss(PageReceiver::CaptureLoss::short_capture);return {};}
        auto previous_result=new_slot(slot.utc);
        auto& out=saved[slot.pilot];
        out.position=slot.position;
        out.input=input;
        out.origin=origin-slot.utc;
        Projection usb;
        if(input==Input::usb) {
            usb=project_usb(samples,true);
            out.samples=std::move(usb.pcm);
        } else {
            out.samples.resize(samples.size()/4);
            for(unsigned j=0;j<out.samples.size();++j) {
                const auto p=samples.data()+4*j;
                out.samples[j]=.25f*(p[0]+p[1]+p[2]+p[3]);
            }
        }
        // The recorded starts were near 1.50 s. With 350 ms turnaround,
        // the longer model starts near 1.77 s. Retain its trailing flags
        // and timing guard before the next radio preparation at 2.63 s.
        // Searching to the end of capture admitted a false late maximum
        // in the recorded pass. Keep the fixed start gate at 1.33..1.85 s.
        auto d=detector.decide(slot.pilot,out.samples,out.origin,1.59,.26,-14.,true,
                               input==Input::usb?usb_scale:1.);
        std::vector<Decision> candidates{d};
        std::vector<std::vector<float>> projections;
        projections.push_back(std::move(out.samples));
        // A prominent unrelated line must not veto a correctly tracked
        // downlink. Keep each projection's tracking history independent.
        if(!usb.nominal.empty()) {
            candidates.push_back(nominal_detector.decide(slot.pilot,usb.nominal,out.origin,
                                                         1.59,.26,-14.,true,usb_scale));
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
                // The caller supplies a real 48 kHz USB interval with its
                // carrier recentered. Keep its detector state independent.
                auto view=project_usb(projected,false);
                candidates.push_back(alternate_detector.decide(slot.pilot,view.pcm,out.origin,
                                                               1.59,.26,-14.,true,usb_scale));
                projections.push_back(std::move(view.pcm));
            }
        }
        const auto best=static_cast<std::size_t>(std::distance(candidates.begin(),
            std::ranges::max_element(candidates,{},&Decision::vote)));
        d=candidates[best];
        out.samples=std::move(projections[best]);
        // Multiple views of one capture are competing estimates, never
        // extra evidence. Penalize a disagreement with the strongest other
        // view so a better vote cannot hide an inconsistent projection.
        double conflict=0.;
        for(std::size_t i=0;i<candidates.size();++i)
            if(i!=best&&candidates[i].value!=d.value)conflict=std::max(conflict,candidates[i].vote);
        if(conflict>0.)d.ratio=std::min(d.ratio,d.vote/conflict);
        if(d.slot!=slot.pilot) {
            throw std::logic_error("Alternate SONATE projection changed calendar position");
        }
        initial[d.slot]=d;
        ++buffered;
        gap();
        return accept(slot,d,std::move(previous_result));
    }
};

PageReceiver::PageReceiver(Keys keys,std::string channel,Observations history,bool review,CaptureNotice notice)
    :impl_(std::make_unique<Impl>(std::move(keys),std::move(channel),history,review,std::move(notice))){}
PageReceiver::~PageReceiver()=default;
void PageReceiver::discontinuity(){impl_->discard(CaptureLoss::discontinuity);}
void PageReceiver::rebase(double utc) {
    if(!std::isfinite(utc)||utc<0)throw std::invalid_argument("Invalid SONATE-2 receive time");
    discontinuity();
    if(utc<impl_->last_key) {
        impl_->archive();
        impl_->previous.clear();
        impl_->last_key=-1;
    }
}
unsigned PageReceiver::strong() const {return impl_->current.evidence.strong();}
std::optional<Reception> PageReceiver::finish_pass() {
    impl_->discard(CaptureLoss::short_capture);
    auto result=impl_->refine();
    impl_->archive();
    return result;
}
Reception PageReceiver::observe(double key,const Decision& d) {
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
    if(slot.utc<=state.last_key||end<=slot.utc+begin_audio)return {};
    if(state.gathering!=slot.utc)state.discard(CaptureLoss::short_capture);
    else if(std::abs(state.origin+state.samples.size()/rate-utc)>.05)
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
    if(end+1.e-6>=slot.utc+end_audio)return state.complete(slot,alternate);
    return {};
}
} // namespace datapump::tunnel::sonate
