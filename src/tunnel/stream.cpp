#include "datapump/tunnel/stream.hpp"
#include "search_tasks.hpp"
#include "sideband.hpp"
#include "page_code.hpp"
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <limits>
#include <numeric>
#include <utility>

namespace datapump::tunnel {
namespace {
constexpr std::size_t history_limit=4*sample_rate;
constexpr std::size_t scan_hop=sample_rate/4;
constexpr std::size_t queue_limit=4;
constexpr unsigned record_slots=4;
std::size_t sweep_rotation(std::size_t stripes) noexcept {
    auto step=(stripes+1)/2;
    while(std::gcd(step,stripes)!=1)++step;
    return step;
}
std::size_t slow_sweep_ordinal(std::size_t position,std::size_t pass) noexcept {
    // Scatter periodic outages across whole RS symbols. Their two byte
    // stripes stay adjacent, avoiding needless doubling of erasure symbols.
    std::array<std::uint16_t,fixed_record_bytes/2> order{};
    std::iota(order.begin(),order.end(),std::uint16_t{0});
    const auto sweep=static_cast<std::uint64_t>(pass);
    std::uint32_t state=0x6d2b79f5u^static_cast<std::uint32_t>(sweep)*0x9e3779b9u^
        static_cast<std::uint32_t>(sweep>>32)*0x85ebca6bu;
    if(!state)state=1;
    for(std::size_t n=order.size();n>1;--n) {
        state^=state<<13;state^=state>>17;state^=state<<5;
        std::swap(order[n-1],order[state%n]);
    }
    return 2*order[position/2]+((position%2)^(pass%2));
}

// Keep each RS 16-bit symbol together whenever a stripe can carry two bytes.
// Transposing those symbols spreads a lost stripe across the independent
// opening and inner protection. At 100x a stripe is one byte, so adjacent
// ordinals remain adjacent halves of a symbol instead.
std::size_t record_offset(std::size_t stripe,std::size_t byte,
                          std::size_t stripes,std::size_t width,bool page) noexcept {
    if(page)return page_code::interleave(stripe*width+byte,width);
    if(width==1)return stripe;
    return 2*((byte/2)*stripes+stripe)+byte%2;
}
}

std::size_t stripes_per_record(unsigned divider,bool page) {
    const auto bytes=page?page_record_bytes:fixed_record_bytes;
    const auto width=stripe_bytes(divider,page);
    if(!width||bytes%width||
       (width!=1&&width%2))throw Error("Unsupported Satellite Tunnel stripe geometry");
    return bytes/width;
}
TransmissionStripe transmission_stripe(unsigned divider,std::size_t index,bool page) {
    const auto stripes=stripes_per_record(divider,page),pass=index/stripes;
    // The two 50x sweeps spend every exchange on a distinct equation
    // or encrypted repair symbol. The fixed ordinal alone identifies it.
    if(page&&divider==50)
        return {static_cast<unsigned>(index%(2*stripes)),false};
    if(page&&divider==100) {
        // Swap adjacent emission times, never the bytes belonging to an
        // ordinal. Receivers on the previous schedule can still use every
        // observation, even when the start or end of a pass is missing.
        // See _ref/algorithms-matrixModem/tunnel-page-order.cpp.
        constexpr auto order=[] {
            std::array<unsigned,page_record_bytes/2> result{};
            std::iota(result.begin(),result.end(),0u);
            for(unsigned i:{2,23,26,41,44,55,58,62,65,73,78})
                std::swap(result[i],result[i+1]);
            return result;
        }();
        const auto shift=((pass%stripes)*sweep_rotation(stripes))%stripes;
        return {order[(index%stripes+shift)%stripes],false};
    }
    const auto rotation=((pass%stripes)*sweep_rotation(stripes))%stripes;
    const auto ordinal=divider==100&&!page?slow_sweep_ordinal(index%stripes,pass):(index%stripes+rotation)%stripes;
    return {static_cast<unsigned>(ordinal),divider==5&&pass%2};
}
std::size_t record_byte_offset(unsigned divider,unsigned ordinal,std::size_t byte,bool page) {
    const auto width=stripe_bytes(divider,page),stripes=stripes_per_record(divider,page);
    if(ordinal>=identity_extent(divider,page)/width||byte>=width)throw Error("Satellite Tunnel stripe coordinate exceeds its fixed geometry");
    return record_offset(ordinal,byte,stripes,width,page);
}

Sender::Sender(Record record,unsigned divider,std::size_t repeats,unsigned record_slot,bool page)
    :record_(std::move(record)),divider_(divider),record_slot_(record_slot),page_(page),
     stripes_(stripes_per_record(divider,page)) {
    if((page&&record_slot)||record_slot>=record_slots||!repeats||
       repeats>std::numeric_limits<std::size_t>::max()/stripes_)
        throw Error("Invalid Satellite Tunnel sender repetition or record slot");
    total_=repeats*stripes_;
}
std::optional<Bytes> Sender::next_payload() {
    if(emitted_==total_)return {};
    auto payload=payload_at(emitted_);++emitted_;return payload;
}
Bytes Sender::payload_at(std::size_t index) const {
    if(index>=total_)throw Error("Satellite Tunnel payload index exceeds the configured transmission");
    const auto shape=transmission_stripe(divider_,index,page_);
    Bytes data(stripe_bytes(divider_,page_));
    for(std::size_t b=0;b<data.size();++b)
        data[b]=record_[record_offset(shape.ordinal,b,stripes_,data.size(),page_)];
    return encode_payload(divider_,shape.ordinal,data,record_slot_,shape.half_shift,page_);
}
Bytes noise_payload(unsigned divider,unsigned record_slot,bool page) {
    if((page&&record_slot)||record_slot>=record_slots)throw Error("Invalid Satellite Tunnel noise record slot");
    Bytes data(stripe_bytes(divider,page));
    if(RAND_bytes(data.data(),static_cast<int>(data.size()))!=1)
        throw Error("Satellite Tunnel noise generation failed");
    return encode_payload(divider,0,data,record_slot,false,page);
}

struct Receiver::Impl {
    using Presence=std::bitset<fixed_record_bytes>;
    struct Candidate {
        Record data{};
        Presence present{};
        Record attempted_data{};
        Presence attempted_present{};
        bool attempted=false;
        void clear() noexcept {*this={};}
    };
    struct Evidence {
        std::array<std::uint8_t,2> value{};
        std::array<float,2> weight{};
        void add(std::uint8_t byte,float support) noexcept {
            for(unsigned i=0;i<2;++i)if(weight[i]>0&&value[i]==byte) {
                weight[i]=std::min(8.f,weight[i]+support);return;
            }
            for(unsigned i=0;i<2;++i)if(weight[i]==0) {
                value[i]=byte;weight[i]=support;return;
            }
            // Two bounded heavy-hitter counters forget unsupported history.
            const auto discount=std::min({support,weight[0],weight[1]});
            weight[0]-=discount;weight[1]-=discount;support-=discount;
            if(support>0)for(unsigned i=0;i<2;++i)if(weight[i]==0) {
                value[i]=byte;weight[i]=support;break;
            }
        }
        bool winner(std::uint8_t& byte) const noexcept {
            const unsigned best=weight[1]>weight[0]?1:0,other=1-best;
            if(weight[best]<=0||weight[best]-weight[other]<=.1f*weight[best])return false;
            byte=value[best];return true;
        }
    };
    struct Collection {
        Candidate latest,fresh,voted;
        std::array<Evidence,fixed_record_bytes> evidence{};
        void clear() noexcept {*this={};}
    };
    static_assert(sizeof(Collection)*record_slots<64*1024);
    Assembler assembler;
    unsigned divider;
    Search search;
    std::size_t width,stripes,extent;
    std::array<Collection,record_slots> candidates{};
    std::vector<float> history;
    std::vector<Message> messages;
    std::size_t pending=0,received=0,dropped=0,attempts=0;

    Impl(Keys keys,std::string channel,unsigned d,const Search& s)
        :assembler(std::move(keys),std::move(channel),d),divider(d),search(s),
         width(stripe_bytes(d,s.page)),stripes(stripes_per_record(d,s.page)),
         extent(payload_bytes(d,s.page)*samples_per_character) {
        if(extent>history_limit)throw Error("Satellite Tunnel payload exceeds receive history");
        history.reserve(history_limit);messages.reserve(queue_limit);
    }

    std::optional<Message> attempt(Candidate& candidate) {
        const auto bytes=search.page?page_coded_bytes:fixed_record_bytes;
        const auto minimum=search.page?page_minimum_observation_bytes:
            minimum_record_observation_bytes+2*(record_parity_symbols-parity_symbols(divider));
        if(candidate.present.count()<minimum)return {};
        if(candidate.attempted&&candidate.data==candidate.attempted_data&&
           candidate.present==candidate.attempted_present)return {};
        candidate.attempted_data=candidate.data;
        candidate.attempted_present=candidate.present;candidate.attempted=true;
        std::vector<std::size_t> erased;
        erased.reserve(bytes-candidate.present.count());
        for(std::size_t at=0;at<bytes;++at)
            if(!candidate.present[at])erased.push_back(at);
        ++attempts;
        if(search.page)return assembler.push_page(candidate.data,erased);
        return assembler.push(candidate.data,erased);
    }

    // Preserve a correctable opening even when the body still needs
    // repair. Otherwise try dropping the weakest bytes, independently
    // per lane. Every alternative still requires full page integrity.
    std::optional<Message> soft_initialization(const Collection& c,Candidate& copy,Presence& opening_swap) {
        copy=c.voted;
        std::array<std::size_t,2*page_code::rows> missing{};
        auto adjacent=copy.present;
        std::size_t count=0;
        for(unsigned lane=0;lane<2;++lane) {
            std::array<std::pair<float,unsigned>,page_code::rows> rank{};
            unsigned n=0,seen=0;
            for(unsigned i=0;i<page_code::rows;++i) {
                const auto at=page_code::offset(i)+lane;
                if(!copy.present[at]){missing[count++]=at;continue;}
                ++seen;
                const auto& e=c.evidence[at];
                const auto weight=std::abs(e.weight[0]-e.weight[1]);
                if(weight<.95f)rank[n++]={weight,i};
            }
            if(seen<page_code::required)return {};
            std::sort(rank.begin(),rank.begin()+n);
            const auto drop=std::min(n,seen-unsigned(page_code::required));
            for(unsigned i=0;i<drop;++i) {
                const auto at=page_code::offset(rank[i].second)+lane;
                copy.present.reset(at);
                adjacent.reset(at);
            }
            // The marginal row of a minimum subset is vulnerable to one
            // overconfident observation. Also test the adjacent ordering
            // across this boundary, using only received, graded rows.
            if(drop&&drop<n&&rank[drop-1].first<rank[drop].first) {
                adjacent.set(page_code::offset(rank[drop-1].second)+lane);
                adjacent.reset(page_code::offset(rank[drop].second)+lane);
            }
        }
        if(copy.present==c.voted.present)return {};
        std::array<std::uint8_t,16> nonce{};
        if(page_code::decode(copy.data,std::span(missing).first(count),nonce)) {
            copy=c.voted;return {};
        }
        copy.attempted=false;
        if(auto page=attempt(copy))return page;
        if(adjacent!=copy.present) {
            opening_swap=copy.present^adjacent;
            Candidate alternate=c.voted;
            alternate.present=adjacent;
            alternate.attempted=false;
            return attempt(alternate);
        }
        return {};
    }

    // On a partial fade, prefer known erasures over unknown errors.
    // Rank whole encrypted symbols, including incremental 50x repair.
    std::optional<Message> soft_page(const Collection& collection,const Candidate& voted,
                                     const Presence& opening_swap,std::size_t budget) {
        if(voted.present.count()<page_minimum_observation_bytes)return {};
        std::array<std::pair<float,std::size_t>,2*page_body_symbols> rank{};
        std::size_t missing=0,n=0;
        for(std::size_t i=0;i<page_coded_bytes;i+=2) {
            if(i%page_record_bytes<page_initialization_bytes)continue;
            if(!voted.present[i]||!voted.present[i+1]){++missing;continue;}
            const auto confidence=[&](std::size_t at) {
                const auto& w=collection.evidence[at].weight;
                return std::abs(w[0]-w[1]);
            };
            // Rank low support on both bytes ahead of one borderline
            // bit in an otherwise strong symbol. This is a relative score.
            const float a=confidence(i),b=confidence(i+1);
            if(std::min(a,b)<.95f)rank[n++]={a*b,i};
        }
        constexpr auto limit=page_body_symbols+nano_page_parity_symbols;
        if(!n||missing>=limit||!budget)return {};
        // The alternate opening may be right even when its first integrity
        // check failed on a damaged body. Reserve one trial with the same
        // maximum erasures as the primary opening, reusing the body ranking.
        const bool joint=opening_swap.any()&&budget>1;
        if(joint)--budget;
        std::sort(rank.begin(),rank.begin()+n);
        // Try distinct feasible erasure counts for all five locally
        // configured code sizes. Keep a smaller trial when the available
        // weak symbols fit entirely in the long page's erasure allowance.
        std::array<std::size_t,5> counts{};
        std::size_t used=0;
        for(auto parity:{page_parity_symbols,short_page_parity_symbols,tiny_page_parity_symbols,
                         micro_page_parity_symbols,nano_page_parity_symbols}) {
            if(missing>=page_body_symbols+parity)continue;
            const auto count=std::min(n,page_body_symbols+parity-missing);
            if(!used||count!=counts[used-1])counts[used++]=count;
        }
        if(used==1&&counts[0]>1&&budget>1) {
            counts[1]=counts[0];counts[0]=(counts[0]+1)/2;used=2;
        }
        // If distinct earlier projections consumed attempts, retain both
        // endpoints of the repair range without exceeding the stripe cap.
        if(used>budget) {
            counts[budget-1]=counts[used-1];
            used=budget;
        }
        Candidate alternate=voted;
        alternate.attempted=false;
        for(std::size_t i=0,k=0;k<used;++i) {
            alternate.present.reset(rank[i].second);
            alternate.present.reset(rank[i].second+1);
            if(i+1==counts[k]) {
                if(auto page=attempt(alternate))return page;
                ++k;
            }
        }
        if(joint) {
            alternate.present^=opening_swap;
            return attempt(alternate);
        }
        return {};
    }

    std::optional<Message> accept(const Stripe& stripe) {
        if((search.page&&stripe.record_slot)||stripe.record_slot>=record_slots||
           stripe.ordinal>=identity_extent(divider,search.page)/width||
           stripe.data.size()!=width)return {};
        if(!stripe.byte_confidence.empty()&&(stripe.byte_confidence.size()!=width||
           std::ranges::any_of(stripe.byte_confidence,[](float x){return !std::isfinite(x)||x<0||x>1;})))return {};
        ++received;
        const auto before=attempts;
        auto& collection=candidates[stripe.record_slot];
        const auto support=[&](std::size_t b) {return stripe.byte_confidence.empty()?1.f:stripe.byte_confidence[b];};
        bool conflict=false;
        for(std::size_t b=0;b<width;++b) {
            const auto at=record_offset(stripe.ordinal,b,stripes,width,search.page);
            conflict|=support(b)>0&&collection.fresh.present[at]&&collection.fresh.data[at]!=stripe.data[b];
        }
        // A fresh replacement can restart without destroying either the
        // cross-sweep latest observations or their competing weighted votes.
        if(conflict)collection.fresh.clear();
        for(std::size_t b=0;b<width;++b) {
            const auto weight=support(b);
            if(weight==0)continue;
            const auto at=record_offset(stripe.ordinal,b,stripes,width,search.page);
            for(auto* candidate:{&collection.latest,&collection.fresh}) {
                candidate->data[at]=stripe.data[b];candidate->present[at]=true;
            }
            collection.evidence[at].add(stripe.data[b],weight);
            auto& voted=collection.voted;
            voted.present[at]=collection.evidence[at].winner(voted.data[at]);
        }
        std::array<Candidate*,3> projections={&collection.latest,&collection.voted,&collection.fresh};
        for(std::size_t i=0;i<projections.size();++i) {
            bool duplicate=false;
            for(std::size_t j=0;j<i;++j)
                duplicate|=projections[i]->data==projections[j]->data&&projections[i]->present==projections[j]->present;
            if(!duplicate)if(auto message=attempt(*projections[i]))return message;
        }
        if(search.page&&collection.voted.present.count()>=page_minimum_observation_bytes) {
            // A fade may damage both roles. Keep rank-preserving opening
            // erasures when retrying the least reliable body symbols.
            Candidate filtered;
            Presence opening_swap;
            if(auto message=soft_initialization(collection,filtered,opening_swap))return message;
            return soft_page(collection,filtered,opening_swap,6-(attempts-before));
        }
        return {};
    }

    void scan(detail::SidebandHistory& work) {
        while(history.size()>=extent) {
            auto stripe=detail::detect_history(history,divider,search,work);
            if(!stripe)return;
            if(stripe->end_sample>history.size()||stripe->start_sample>=stripe->end_sample||
               stripe->end_sample<=samples_per_character)return;
            if(auto message=accept(*stripe)) {
                if(messages.size()<queue_limit)messages.push_back(std::move(*message));
                else ++dropped;
            }
            // Keep one character of timing overlap, without retaining enough
            // samples to detect this same complete stripe a second time.
            history.erase(history.begin(),history.begin()+
                static_cast<std::ptrdiff_t>(stripe->end_sample-samples_per_character));
        }
    }

    void continuous(std::span<const float> input,detail::SidebandHistory& work) {
        while(!input.empty()) {
            const auto count=std::min(scan_hop-pending,input.size());
            if(history.size()+count>history_limit) {
                const auto trim=history.size()+count-history_limit;
                history.erase(history.begin(),history.begin()+static_cast<std::ptrdiff_t>(trim));
            }
            history.insert(history.end(),input.begin(),input.begin()+static_cast<std::ptrdiff_t>(count));
            input=input.subspan(count);pending+=count;
            if(pending==scan_hop){pending=0;scan(work);}
        }
    }
};

Receiver::Receiver(Keys keys,std::string channel,unsigned divider,const Search& search)
    :impl_(std::make_unique<Impl>(std::move(keys),std::move(channel),divider,search)) {}
Receiver::~Receiver()=default;
Receiver::Receiver(Receiver&&) noexcept=default;
Receiver& Receiver::operator=(Receiver&&) noexcept=default;

void Receiver::consume(std::span<const float> input) {
    Receiver* self=this;
    consume_group({&self,1},input);
}
void Receiver::consume_group(std::span<Receiver* const> receivers,std::span<const float> input) {
    detail::SidebandHistory work;
    while(!input.empty()) {
        const auto block=input.first(std::min(scan_hop,input.size()));
        const auto invalid=std::find_if(block.begin(),block.end(),[](float sample){return !std::isfinite(sample);});
        const auto n=static_cast<std::size_t>(invalid-block.begin());
        if(n) {
            // Auto listens to page and bulk at both slow rates. Only fan
            // out when several independent USB searches actually fall due.
            // FM already has its own candidate workers. Retain the shared
            // history for serial calls, repeated receiver pointers and
            // explicit worker settings.
            std::array<Impl*,4> active{};
            unsigned count=0,due=0;
            for(auto* rx:receivers)if(rx) {
                auto* r=rx->impl_.get();
                if(!r->search.ssb||r->search.workers||count==active.size()||
                   std::ranges::find(active,r)!=active.end()) {due=0;break;}
                active[count++]=r;
                due+=r->pending+n>=scan_hop&&r->history.size()+n>=r->extent;
            }
            if(due<2) {
                for(auto* rx:receivers)if(rx)rx->impl_->continuous(input.first(n),work);
            } else detail::search_tasks<4>(count,[&](unsigned i,unsigned stride) {
                detail::SidebandHistory private_work;
                for(;i<count;i+=stride)
                    active[i]->continuous(input.first(n),stride==1?work:private_work);
            });
            input=input.subspan(n);
        } else {
            for(auto* rx:receivers)if(rx)rx->discontinuity();
            input=input.subspan(1);
        }
    }
}
std::vector<Message> Receiver::take_messages() {
    std::vector<Message> out;out.swap(impl_->messages);impl_->messages.reserve(queue_limit);return out;
}
std::optional<Message> Receiver::push_stripe(const Stripe& stripe) {return impl_->accept(stripe);}
void Receiver::discontinuity() noexcept {impl_->history.clear();impl_->pending=0;}
void Receiver::finish_capture() {
    detail::SidebandHistory work;
    if(impl_->pending)impl_->scan(work);
    discontinuity();
}
void Receiver::reset() {
    discontinuity();impl_->assembler.reset();
    for(auto& candidate:impl_->candidates)candidate.clear();
    impl_->messages.clear();impl_->received=0;impl_->dropped=0;impl_->attempts=0;
}
std::size_t Receiver::buffered_samples() const noexcept {return impl_->history.size();}
std::size_t Receiver::stripes_received() const noexcept {return impl_->received;}
std::size_t Receiver::blocks_received() const noexcept {return impl_->assembler.blocks_received();}
std::size_t Receiver::dropped_messages() const noexcept {return impl_->dropped;}
std::size_t Receiver::assembly_attempts() const noexcept {return impl_->attempts;}

} // namespace datapump::tunnel
