#include "datapump/tunnel/stream.hpp"
#include "datapump/tunnel/transmit.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>

using namespace datapump;
using namespace datapump::tunnel;
namespace {
void check(bool value,const char* why) {if(!value)throw std::runtime_error(why);}
template<class F> void rejects(F action,const char* why) {
    try{action();}catch(const Error&){return;}catch(const std::invalid_argument&){return;}
    throw std::runtime_error(why);
}

// Independent fixed-symbol fixture: distribute consecutive RS symbols to
// successive stripe columns. No decoded message fields select its geometry.
std::vector<Stripe> fixture(const Record& record,unsigned divider,unsigned slot=0) {
    const auto n=stripes_per_record(divider),width=stripe_bytes(divider);
    std::vector<Stripe> out(n);
    for(std::size_t i=0;i<n;++i) {
        out[i].ordinal=static_cast<unsigned>(i);out[i].record_slot=slot;
        out[i].data.resize(width);
    }
    if(width==1) {
        for(std::size_t i=0;i<record.size();++i)out[i].data[0]=record[i];
    } else {
        for(std::size_t symbol=0;symbol<record.size()/2;++symbol) {
            const auto column=symbol%n,row=symbol/n;
            out[column].data[2*row]=record[2*symbol];
            out[column].data[2*row+1]=record[2*symbol+1];
        }
    }
    return out;
}

void fixed_geometry_and_sender() {
    Record record{};
    for(std::size_t i=0;i<record.size();++i)record[i]=static_cast<std::uint8_t>(i*37+19);
    constexpr std::array<unsigned,6> dividers={1,2,3,5,10,100};
    constexpr std::array<std::size_t,6> counts={5,10,15,25,50,600};
    constexpr std::array<std::size_t,6> rotations={3,7,8,13,27,301};
    for(std::size_t d=0;d<dividers.size();++d) {
        const auto divider=dividers[d];const auto stripes=fixture(record,divider,3);
        std::set<Bytes> all_payloads;
        std::map<Bytes,std::size_t> identities;
        if(divider==100)for(const auto& stripe:stripes)
        {
            auto payload=encode_payload(divider,stripe.ordinal,stripe.data,3);
            identities.emplace(payload,stripe.ordinal);all_payloads.insert(std::move(payload));
        }
        std::array<std::set<Bytes>,2> seen;
        std::array<std::vector<std::size_t>,2> order;
        Sender sender(record,divider,2,3);
        const auto last=sender.payload_at(sender.payloads_total()-1);
        check(sender.payloads_emitted()==0&&!last.empty(),"random access advanced sender iteration");
        rejects([&]{sender.payload_at(sender.payloads_total());},"payload index outside configured transmission accepted");
        check(sender.stripes_per_pass()==counts[d]&&sender.payloads_total()==2*counts[d],"fixed stripe count");
        for(std::size_t i=0;i<sender.payloads_total();++i) {
            const auto pass=i/counts[d];
            const auto ordinal=(i%counts[d]+pass*rotations[d])%counts[d];
            auto payload=sender.next_payload();
            check(payload&&*payload==sender.payload_at(i),"random access differs from sequential emission");
            if(divider==100) {
                check(payload&&all_payloads.contains(*payload)&&seen[pass].insert(*payload).second,
                      "slow sweep omitted or duplicated a ciphertext stripe");
                order[pass].push_back(identities.at(*payload));
            } else check(payload&&*payload==encode_payload(divider,static_cast<unsigned>(ordinal),
                stripes[ordinal].data,3,divider==5&&pass%2),
                "sender preserves every interleaved ciphertext byte and rotated pass");
            check(payload->size()<=maximum_payload_bytes,"APRS payload bound");
        }
        check(!sender.next_payload()&&sender.payloads_emitted()==sender.payloads_total(),"sender finite exhaustion");
        if(divider==100) {
            check(seen[0]==all_payloads&&seen[1]==all_payloads,"slow sweeps lost fixed-record coverage");
            for(unsigned pass=0;pass<2;++pass)for(std::size_t i=0;i<counts[d];i+=2)
                check(order[pass][i]/2==order[pass][i+1]/2&&order[pass][i]%2==pass,
                      "slow sweep split RS symbols or failed alternate byte order");
            Sender third(record,divider,3,3);std::set<Bytes> third_seen;std::vector<std::size_t> third_order;
            for(std::size_t i=0;i<counts[d];++i) {
                auto payload=third.payload_at(2*counts[d]+i);
                third_order.push_back(identities.at(payload));third_seen.insert(std::move(payload));
            }
            check(third_seen==all_payloads&&third_order!=order[0]&&third_order!=order[1],
                  "slow sweeps repeated only two outage phases");
        }
        check(std::gcd(rotations[d],counts[d])==1,"repeated outage rotation visits every phase");
        const auto a=noise_payload(divider),b=noise_payload(divider);
        check(a.size()==payload_bytes(divider)&&b.size()==payload_bytes(divider),"explicit single random noise payload");
    }
    rejects([&]{Sender sender(record,4);},"unsupported divider accepted");
    rejects([&]{Sender sender(record,5,0);},"zero repeats accepted");
    rejects([&]{Sender sender(record,5,1,4);},"unbounded record slot accepted");
    rejects([&]{Sender sender(record,100,std::numeric_limits<std::size_t>::max());},"repetition overflow accepted");
}

void recovery_and_message_assembly() {
    Keys keys;
    Bytes source(1057);
    for(std::size_t i=0;i<source.size();++i)source[i]=static_cast<std::uint8_t>(i*71+3);
    const auto records=seal_message(keys,"7",source,true,1766700000);
    check(records.size()==4,"multi-record fixture");
    Receiver receiver(keys,"7",5);
    std::optional<Message> result;
    // Independent records arrive out of order; three whole missing stripes
    // per record affect both nonce protection and protected inner bytes.
    for(auto index:{2U,0U,3U,1U}) {
        auto stripes=fixture(records[index],5,index);
        std::reverse(stripes.begin(),stripes.end());
        for(const auto& stripe:stripes) {
            if(stripe.ordinal<3)continue;
            if(auto message=receiver.push_stripe(stripe))result=std::move(message);
        }
        receiver.discontinuity();
    }
    check(result&&result->bytes==source&&result->file&&!result->authenticated&&!result->save_allowed(),
          "whole-stripe erasure recovery and complete source assembly");
    check(receiver.blocks_received()==0,"completed assembly releases pending source records");
    for(const auto& stripe:fixture(records[0],5))check(!receiver.push_stripe(stripe),"received repeat redelivered message");

    Receiver wrong(keys,"8",5);
    for(const auto& stripe:fixture(records[0],5))check(!wrong.push_stripe(stripe),"wrong channel delivered");
    check(wrong.blocks_received()==0,"wrong channel admitted a record");

    const auto one=seal_message(keys,"0",Bytes{1,2,3,4},false,1766700000).front();
    for(unsigned divider:{1U,2U,3U,5U,10U,100U}) {
        Receiver rx(keys,"0",divider);std::optional<Message> message;
        auto stripes=fixture(one,divider);
        for(const auto& stripe:stripes)if(auto value=rx.push_stripe(stripe))message=std::move(value);
        check(message&&message->bytes==Bytes({1,2,3,4}),"all dividers reconstruct fixed record");
        auto invalid=stripes.front();invalid.ordinal=600;
        check(!rx.push_stripe(invalid),"invalid stripe ordinal");
        invalid=stripes.front();invalid.data.push_back(1);
        check(!rx.push_stripe(invalid),"received stripe length changed geometry");
    }
    // A surviving nonce copy and the inner RS bound admit 424 observed
    // bytes. A coarse global erasure gate must not discard that valid shape.
    Receiver edge(keys,"0",100);std::optional<Message> edge_message;
    for(const auto& stripe:fixture(one,100)) {
        if(stripe.ordinal>=16&&stripe.ordinal<64+2*record_parity_symbols)continue;
        if(auto message=edge.push_stripe(stripe))edge_message=std::move(message);
    }
    check(edge_message&&edge_message->bytes==Bytes({1,2,3,4}),"complete supported opening and RS erasure budget");
}

void conflicting_repeats_preserve_progress() {
    Keys keys;const Bytes source={'c','o','n','f','l','i','c','t'};
    const auto record=seal_message(keys,"0",source,false,1766700000).front();
    auto stripes=fixture(record,5);Receiver receiver(keys,"0",5);
    for(const auto& stripe:stripes)if(stripe.ordinal>=7)
        check(!receiver.push_stripe(stripe),"incomplete record delivered before retry");
    auto bad=stripes.back();bad.data[8]^=0x5a;
    check(!receiver.push_stripe(bad),"corrupted retry delivered");
    check(!receiver.push_stripe(stripes.back()),"still incomplete corrected retry delivered");
    const auto result=receiver.push_stripe(stripes[6]);
    check(result&&result->bytes==source,"conflicting stripe discarded unrelated cross-sweep progress");

    Receiver disputed(keys,"0",5);
    for(const auto& stripe:stripes)if(stripe.ordinal>=7)disputed.push_stripe(stripe);
    for(unsigned ordinal:{23U,24U}) {
        auto damaged=stripes[ordinal];
        for(auto& byte:damaged.data)byte^=0xff;
        check(!disputed.push_stripe(damaged),"conflicting ciphertext bypassed integrity");
    }
    std::optional<Message> voted;
    for(unsigned ordinal=0;ordinal<7;++ordinal)
        if(auto message=disputed.push_stripe(stripes[ordinal]))voted=std::move(message);
    check(voted&&voted->bytes==source,"competing repeat votes were not recovered as erasures");
    check(disputed.assembly_attempts()<=3*disputed.stripes_received(),"assembly hypothesis budget exceeded");

    Receiver soft(keys,"0",5);
    for(const auto& stripe:stripes)if(stripe.ordinal>=7)soft.push_stripe(stripe);
    auto blank=stripes[6];blank.data.assign(blank.data.size(),0xff);
    blank.byte_confidence.assign(blank.data.size(),0.f);
    check(!soft.push_stripe(blank),"zero-support bytes voted");
    auto invalid=blank;invalid.byte_confidence[0]=std::numeric_limits<float>::quiet_NaN();
    const auto count=soft.stripes_received();soft.push_stripe(invalid);
    check(soft.stripes_received()==count,"nonfinite byte evidence admitted");
    const auto recovered=soft.push_stripe(stripes[6]);
    check(recovered&&recovered->bytes==source,"blanked stripe prevented later recovery");

    // The same public slot can carry a genuinely new record after a long
    // old transfer. Bounded old votes cannot prevent its fresh replacement.
    Receiver replacement(keys,"0",5);
    for(unsigned pass=0;pass<12;++pass)for(const auto& stripe:stripes)replacement.push_stripe(stripe);
    const Bytes newer={'n','e','w',' ','r','e','c','o','r','d'};
    const auto next=seal_message(keys,"0",newer,false,1766700001).front();
    std::optional<Message> new_message;
    for(const auto& stripe:fixture(next,5))if(stripe.ordinal>=3)
        if(auto message=replacement.push_stripe(stripe))new_message=std::move(message);
    check(new_message&&new_message->bytes==newer,"old repeat votes locked a reused record slot");
}

void raw_pcm_repeated_drop_recovery() {
    Keys keys;const Bytes source={'r','a','w',' ','a','u','d','i','o'};
    const auto record=seal_message(keys,"0",source,false,1766700000).front();
    Search search;search.workers=1;search.frequency_radius_hz=0;
    Receiver receiver(keys,"0",1,search);Sender sender(record,1,2);
    const auto expected=fixture(record,1);
    std::size_t packet=0;std::vector<Message> delivered;
    while(auto payload=sender.next_payload()) {
        const auto index=packet++;
        // Neither pass contains a whole recoverable record. Rotating the
        // second pass lets independent retransmission losses cover the gaps.
        if(index==0||index==1||index==5||index==9)continue;
        auto pcm=transmit("N0CALL","ARISS",*payload);
        const auto decoded=detect(pcm,1,search);
        const auto ordinal=(index%5+(index/5)*3)%5;
        if(!decoded||decoded->ordinal!=ordinal||decoded->data!=expected[ordinal].data)
            throw std::runtime_error("raw payload exact stripe mismatch at packet "+std::to_string(index)+
                ", ordinal "+(decoded?std::to_string(decoded->ordinal):std::string("none")));
        receiver.discontinuity();
        pcm.insert(pcm.end(),sample_rate/3,0.f);
        constexpr std::array<std::size_t,3> chunks={513,1024,1447};
        for(std::size_t at=0,c=0;at<pcm.size();++c) {
            const auto n=std::min(chunks[c%chunks.size()],pcm.size()-at);
            receiver.consume(std::span(pcm).subspan(at,n));at+=n;
        }
        auto messages=receiver.take_messages();
        for(auto& message:messages)delivered.push_back(std::move(message));
        if(index<7)check(delivered.empty(),"incomplete retransmission coverage delivered a message");
        if(index==7)check(delivered.size()==1,"one missing fast stripe was not repaired");
        check(receiver.buffered_samples()<=4*sample_rate,"bounded raw PCM history");
    }
    if(delivered.size()!=1||delivered.front().bytes!=source)
        throw std::runtime_error("raw analog payload recovery: "+std::to_string(delivered.size())+
            " messages, "+std::to_string(receiver.stripes_received())+" stripes");
    check(receiver.stripes_received()==6,"raw payload DSP executed without header or tail detections");
    const auto observed=receiver.stripes_received();
    receiver.consume(std::array<float,1>{std::numeric_limits<float>::quiet_NaN()});
    check(receiver.buffered_samples()==0&&receiver.stripes_received()==observed,"nonfinite discontinuity preserves accepted observations");
    receiver.reset();
    check(receiver.blocks_received()==0&&receiver.stripes_received()==0,"explicit reset clears complete receiver state");
}

void raw_pcm_weak_interrupted_repeats() {
    Keys keys;const Bytes source={'w','e','a','k',' ','r','e','p','e','a','t'};
    const auto record=seal_message(keys,"0",source,false,1766700000).front();
    Sender sender(record,5,2);Search search;search.workers=1;search.frequency_radius_hz=0;
    Receiver receiver(keys,"0",5,search);std::mt19937 random(0x72ac51);
    std::normal_distribution<float> weak_noise(0.f,.9f);
    std::optional<Message> result;unsigned frames=0;
    for(std::size_t index=0;index<sender.payloads_total();++index) {
        const auto ordinal=(index%25+(index/25)*13)%25;
        // Eighteen first-sweep packets cannot complete this record. The
        // second sweep contributes only the seven disjoint missing packets.
        if((index<25&&ordinal<7)||(index>=25&&ordinal>=7))continue;
        auto pcm=transmit("N0CALL","ARISS",sender.payload_at(index));
        if(index<25&&ordinal==8) {
            const auto decoded=detect(pcm,5,search);
            check(decoded.has_value(),"clean outage fixture did not acquire");
            const auto first=decoded->start_sample+payload_header_characters(5)*samples_per_character+6000;
            std::fill(pcm.begin()+static_cast<std::ptrdiff_t>(first),
                      pcm.begin()+static_cast<std::ptrdiff_t>(first+1200),0.f);
        }
        if(index>=25)for(auto& sample:pcm)sample+=weak_noise(random);
        pcm.insert(pcm.end(),sample_rate/3,0.f);receiver.discontinuity();
        receiver.consume(pcm);++frames;
        for(auto& message:receiver.take_messages())result=std::move(message);
    }
    check(result&&result->bytes==source,"regenerated PCM outage and weak disjoint repeats did not complete");
    check(frames==25&&receiver.assembly_attempts()<=3*receiver.stripes_received(),"bounded interrupted receiver work");
    std::cout<<"Interrupted PCM: "<<frames<<" frames, "<<receiver.stripes_received()
             <<" stripes, "<<receiver.assembly_attempts()<<" integrity attempts\n";
}

void raw_pcm_periodic_body_blackout() {
    Keys keys;const Bytes source={'p','e','r','i','o','d','i','c',' ','f','a','d','e'};
    const auto record=seal_message(keys,"0",source,false,1766700000).front();
    const auto expected=fixture(record,5);Sender sender(record,5,2);
    Search search;search.workers=1;search.frequency_radius_hz=0;
    Receiver receiver(keys,"0",5,search);std::mt19937 random(0x51a79);
    const auto sigma=static_cast<float>(std::sqrt(.245*(sample_rate/2.)/std::pow(10.,34./10.)));
    std::normal_distribution<float> noise(0.f,sigma);
    std::optional<Message> result;unsigned found=0,wrong=0,weak=0;
    for(std::size_t index=0;index<sender.payloads_total();++index) {
        auto pcm=transmit("DP0SNX","DP0SNX",sender.payload_at(index),
            TransmitOptions{.path_repeated=true,.opening_flags=4});
        const auto clean=detect(pcm,5,search);check(bool(clean),"clean periodic fade fixture failed acquisition");
        const auto body=clean->start_sample+payload_header_characters(5)*samples_per_character;
        const auto first=body+(clean->end_sample-body)/3;
        std::fill(pcm.begin()+static_cast<std::ptrdiff_t>(first),
                  pcm.begin()+static_cast<std::ptrdiff_t>(first+120*sample_rate/1000),0.f);
        for(auto& sample:pcm)sample+=noise(random);
        if(auto stripe=detect(pcm,5,search)) {
            ++found;
            for(std::size_t b=0;b<stripe->data.size();++b) {
                wrong+=stripe->data[b]!=expected[stripe->ordinal].data[b];
                weak+=!stripe->byte_confidence.empty()&&stripe->byte_confidence[b]<.25f;
            }
            if(auto message=receiver.push_stripe(*stripe))result=std::move(message);
        }
    }
    std::cout<<"Periodic 120ms body blackout at 34dBHz: "<<found<<" stripes, "<<wrong
             <<" observed byte errors, "<<weak<<" weak byte observations, "
             <<receiver.assembly_attempts()<<" integrity attempts\n";
    check(result&&result->bytes==source,"periodic 120ms body blackout did not recover complete record");
    check(receiver.assembly_attempts()<=3*receiver.stripes_received(),"periodic fade assembly budget exceeded");
}
}

int main() {
    try {
        conflicting_repeats_preserve_progress();
        fixed_geometry_and_sender();
        recovery_and_message_assembly();
        raw_pcm_repeated_drop_recovery();
        raw_pcm_weak_interrupted_repeats();
        raw_pcm_periodic_body_blackout();
        std::cout<<"Satellite Tunnel stream checks passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"Satellite Tunnel stream: "<<error.what()<<'\n';return 1;
    }
}
