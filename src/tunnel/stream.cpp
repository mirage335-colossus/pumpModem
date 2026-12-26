#include "datapump/tunnel/stream.hpp"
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
                          std::size_t stripes,std::size_t width) noexcept {
    if(width==1)return stripe;
    return 2*((byte/2)*stripes+stripe)+byte%2;
}
}

std::size_t stripes_per_record(unsigned divider) {
    const auto width=stripe_bytes(divider);
    if(!width||fixed_record_bytes%width||
       (width!=1&&width%2))throw Error("Unsupported Satellite Tunnel stripe geometry");
    return fixed_record_bytes/width;
}
TransmissionStripe transmission_stripe(unsigned divider,std::size_t index) {
    const auto stripes=stripes_per_record(divider),pass=index/stripes;
    const auto rotation=((pass%stripes)*sweep_rotation(stripes))%stripes;
    const auto ordinal=divider==100?slow_sweep_ordinal(index%stripes,pass):(index%stripes+rotation)%stripes;
    return {static_cast<unsigned>(ordinal),divider==5&&pass%2};
}
std::size_t record_byte_offset(unsigned divider,unsigned ordinal,std::size_t byte) {
    const auto width=stripe_bytes(divider),stripes=stripes_per_record(divider);
    if(ordinal>=stripes||byte>=width)throw Error("Satellite Tunnel stripe coordinate exceeds its fixed geometry");
    return record_offset(ordinal,byte,stripes,width);
}

Sender::Sender(Record record,unsigned divider,std::size_t repeats,unsigned record_slot)
    :record_(std::move(record)),divider_(divider),record_slot_(record_slot),
     stripes_(stripes_per_record(divider)) {
    if(record_slot>=record_slots||!repeats||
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
    const auto shape=transmission_stripe(divider_,index);
    Bytes data(stripe_bytes(divider_));
    for(std::size_t b=0;b<data.size();++b)
        data[b]=record_[record_offset(shape.ordinal,b,stripes_,data.size())];
    return encode_payload(divider_,shape.ordinal,data,record_slot_,shape.half_shift);
}
Bytes noise_payload(unsigned divider,unsigned record_slot) {
    if(record_slot>=record_slots)throw Error("Invalid Satellite Tunnel noise record slot");
    Bytes data(stripe_bytes(divider));
    if(RAND_bytes(data.data(),static_cast<int>(data.size()))!=1)
        throw Error("Satellite Tunnel noise generation failed");
    return encode_payload(divider,0,data,record_slot);
}

struct Receiver::Impl {
    struct Candidate {
        Record data{};
        std::bitset<fixed_record_bytes> present{};
        Record attempted_data{};
        std::bitset<fixed_record_bytes> attempted_present{};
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
        :assembler(std::move(keys),std::move(channel)),divider(d),search(s),
         width(stripe_bytes(d)),stripes(stripes_per_record(d)),
         extent(payload_bytes(d)*samples_per_character) {
        if(extent>history_limit)throw Error("Satellite Tunnel payload exceeds receive history");
        history.reserve(history_limit);messages.reserve(queue_limit);
    }

    std::optional<Message> attempt(Candidate& candidate) {
        if(candidate.present.count()<minimum_record_observation_bytes)return {};
        if(candidate.attempted&&candidate.data==candidate.attempted_data&&
           candidate.present==candidate.attempted_present)return {};
        candidate.attempted_data=candidate.data;
        candidate.attempted_present=candidate.present;candidate.attempted=true;
        std::vector<std::size_t> erased;
        erased.reserve(fixed_record_bytes-candidate.present.count());
        for(std::size_t at=0;at<fixed_record_bytes;++at)
            if(!candidate.present[at])erased.push_back(at);
        ++attempts;return assembler.push(candidate.data,erased);
    }

    std::optional<Message> accept(const Stripe& stripe) {
        if(stripe.record_slot>=record_slots||stripe.ordinal>=stripes||
           stripe.data.size()!=width)return {};
        if(!stripe.byte_confidence.empty()&&(stripe.byte_confidence.size()!=width||
           std::ranges::any_of(stripe.byte_confidence,[](float x){return !std::isfinite(x)||x<0||x>1;})))return {};
        ++received;
        auto& collection=candidates[stripe.record_slot];
        const auto support=[&](std::size_t b) {return stripe.byte_confidence.empty()?1.f:stripe.byte_confidence[b];};
        bool conflict=false;
        for(std::size_t b=0;b<width;++b) {
            const auto at=record_offset(stripe.ordinal,b,stripes,width);
            conflict|=support(b)>0&&collection.fresh.present[at]&&collection.fresh.data[at]!=stripe.data[b];
        }
        // A fresh replacement can restart without destroying either the
        // cross-sweep latest observations or their competing weighted votes.
        if(conflict)collection.fresh.clear();
        for(std::size_t b=0;b<width;++b) {
            const auto weight=support(b);
            if(weight==0)continue;
            const auto at=record_offset(stripe.ordinal,b,stripes,width);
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
        return {};
    }

    void scan() {
        while(history.size()>=extent) {
            auto stripe=detect(history,divider,search);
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

    void continuous(std::span<const float> input) {
        while(!input.empty()) {
            const auto count=std::min(scan_hop-pending,input.size());
            if(history.size()+count>history_limit) {
                const auto trim=history.size()+count-history_limit;
                history.erase(history.begin(),history.begin()+static_cast<std::ptrdiff_t>(trim));
            }
            history.insert(history.end(),input.begin(),input.begin()+static_cast<std::ptrdiff_t>(count));
            input=input.subspan(count);pending+=count;
            if(pending==scan_hop){pending=0;scan();}
        }
    }
};

Receiver::Receiver(Keys keys,std::string channel,unsigned divider,const Search& search)
    :impl_(std::make_unique<Impl>(std::move(keys),std::move(channel),divider,search)) {}
Receiver::~Receiver()=default;
Receiver::Receiver(Receiver&&) noexcept=default;
Receiver& Receiver::operator=(Receiver&&) noexcept=default;

void Receiver::consume(std::span<const float> input) {
    while(!input.empty()) {
        const auto invalid=std::find_if(input.begin(),input.end(),[](float sample){return !std::isfinite(sample);});
        const auto count=static_cast<std::size_t>(invalid-input.begin());
        impl_->continuous(input.first(count));
        input=input.subspan(count);
        if(!input.empty()){discontinuity();input=input.subspan(1);}
    }
}
std::vector<Message> Receiver::take_messages() {
    std::vector<Message> out;out.swap(impl_->messages);impl_->messages.reserve(queue_limit);return out;
}
std::optional<Message> Receiver::push_stripe(const Stripe& stripe) {return impl_->accept(stripe);}
void Receiver::discontinuity() noexcept {impl_->history.clear();impl_->pending=0;}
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
