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
#include <string_view>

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
std::vector<Stripe> fixture(const Record& record,unsigned divider,unsigned slot=0,bool page=false) {
    const auto n=stripes_per_record(divider,page),width=stripe_bytes(divider,page);
    std::vector<Stripe> out(n);
    for(std::size_t i=0;i<n;++i) {
        out[i].ordinal=static_cast<unsigned>(i);out[i].record_slot=slot;
        out[i].data.resize(width);
    }
    for(std::size_t ordinal=0;ordinal<n;++ordinal)
        for(std::size_t byte=0;byte<width;++byte)
            out[ordinal].data[byte]=record[record_byte_offset(divider,
                static_cast<unsigned>(ordinal),byte,page)];
    return out;
}

void fixed_geometry_and_sender() {
    Record record{};
    for(std::size_t i=0;i<record.size();++i)record[i]=static_cast<std::uint8_t>(i*37+19);
    constexpr std::array<unsigned,8> dividers={1,2,3,5,10,25,50,100};
    constexpr std::array<std::size_t,8> counts={4,10,15,25,50,75,150,600};
    constexpr std::array<std::size_t,8> rotations={3,7,8,13,27,38,77,301};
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

    for(unsigned divider:{1U,2U,3U,5U,10U,25U,50U,100U}) {
        const auto one=seal_message(keys,"0",Bytes{1,2,3,4},false,1766700000,divider).front();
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
    const auto edge_record=seal_message(keys,"0",Bytes{1,2,3,4},false,1766700000,100).front();
    Receiver edge(keys,"0",100);std::optional<Message> edge_message;
    for(const auto& stripe:fixture(edge_record,100)) {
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
    const auto record=seal_message(keys,"0",source,false,1766700000,1).front();
    Search search;search.workers=1;search.frequency_radius_hz=0;
    Receiver receiver(keys,"0",1,search);Sender sender(record,1,2);
    const auto expected=fixture(record,1);
    std::size_t packet=0;std::vector<Message> delivered;
    while(auto payload=sender.next_payload()) {
        const auto index=packet++;
        // Neither pass contains a whole recoverable record. Rotating the
        // second pass lets independent retransmission losses cover the gaps.
        if(index==0||index==1||index==4||index==7)continue;
        auto pcm=transmit("N0CALL","ARISS",*payload);
        const auto decoded=detect(pcm,1,search);
        const auto ordinal=(index%4+(index/4)*3)%4;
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
        if(index<6)check(delivered.empty(),"incomplete retransmission coverage delivered a message");
        if(index==6)check(delivered.size()==1,"cross-pass fast stripe coverage did not complete");
        check(receiver.buffered_samples()<=4*sample_rate,"bounded raw PCM history");
    }
    if(delivered.size()!=1||delivered.front().bytes!=source)
        throw std::runtime_error("raw analog payload recovery: "+std::to_string(delivered.size())+
            " messages, "+std::to_string(receiver.stripes_received())+" stripes");
    check(receiver.stripes_received()==4,"raw payload DSP executed without header or tail detections");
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

void page_soft_erasures() {
    const Bytes source={'r','e','p','a','i','r'};
    const auto record=seal_page(Keys{},"0",source,1766700000);
    auto stripes=fixture(record,100,0,true);
    Receiver receiver(Keys{},"0",100,Search{.page=true});
    std::size_t damaged=0,flips=0;std::optional<Message> result;
    for(auto& stripe:stripes) {
        const auto at=record_byte_offset(100,stripe.ordinal,0,true);
        if(at<page_initialization_bytes&&flips<7) {
            stripe.data[0]^=1;stripe.byte_confidence={.03f,1.f};++flips;
        }
        if(at>=page_initialization_bytes&&damaged<22) {
            stripe.data[0]^=0x6a;stripe.byte_confidence={.02f,.9f};++damaged;
        }
        if(auto m=receiver.push_stripe(stripe))result=std::move(m);
    }
    check(damaged==22&&flips==7&&result&&result->bytes==source&&!result->save_allowed()&&
          receiver.assembly_attempts()<=6*stripes.size(),"weak page symbols were not recovered as bounded erasures");
}
void compact_soft_budget() {
    struct Fixture {std::string_view text;std::size_t bits;unsigned errors;};
    constexpr Fixture cases[]{
        {"ab3pi",nano_page_bits,11},{"ab3pj",micro_page_bits,10},
        {"ab3pi 1 go",tiny_page_bits,9},{"ab3pj 1 go",short_page_bits,8}};
    for(const auto& [text,bits,errors]:cases) {
        const Bytes source(text.begin(),text.end());
        check(text_layout(source).dictionary_bits==bits,
              "compact erasure fixture changed");
        auto stripes=fixture(seal_page(Keys{},"0",source,1766700000),100,0,true);
        Receiver rx(Keys{},"0",100,Search{.page=true});
        unsigned seen=0;std::optional<Message> result;
        for(auto stripe:stripes) {
            const auto offset=record_byte_offset(100,stripe.ordinal,0,true);
            if(offset>=page_initialization_bytes) {
                if(seen>=30)continue;
                // Leave exactly the required 19, 20, 21 or 22 correct symbols
                // and additional weak but correct alternatives.
                stripe.byte_confidence={1.f,.7f};
                if(seen++<errors){stripe.data[1]^=37;stripe.byte_confidence[1]=.02f;}
            }
            if(auto m=rx.push_stripe(stripe))result=std::move(m);
        }
        check(result&&result->bytes==source&&rx.assembly_attempts()<=6*rx.stripes_received(),
              "shorter page lost its extra erasure budget to a longer hypothesis");
    }
}

void shortest_page_join_late() {
    const Bytes text{'a','b','3','p','i'};
    const auto stripes=fixture(seal_page(Keys{},"0",text,1766700000),100,0,true);
    Receiver rx(Keys{},"0",100,Search{.page=true}),wrong(Keys{},"1",100,Search{.page=true});
    // The latest eight initialization rows and 19 encrypted symbols are
    // sufficient. No earlier stripe or hint about the text is available.
    for(const auto& stripe:stripes) {
        const auto offset=record_byte_offset(100,stripe.ordinal,0,true);
        if(offset<page_initialization_bytes?offset<page_initialization_bytes-16:offset<page_record_bytes-38)continue;
        check(!wrong.push_stripe(stripe),"known short token was guessed on the wrong channel");
        const auto got=rx.push_stripe(stripe);
        if(rx.stripes_received()<27)check(!got,"insufficient short-page evidence was accepted");
        else check(got&&got->bytes==text&&got->utc==1766700000&&!got->save_allowed(),
                   "late join missed the shortest page at its exact erasure bound");
    }
    check(rx.stripes_received()==27&&rx.assembly_attempts()<=6*rx.stripes_received(),
          "shortest page evidence or assembly limit changed");
}

void periodic_page_horizons() {
    for(std::string_view text:{"ab3pi","ab3pi 1","ab3pj","ab3pj 1","ab3pj 1 go"}) {
        const Bytes source(text.begin(),text.end());
        const auto stripes=fixture(seal_page(Keys{},"0",source,1766700000),100,0,true);
        for(unsigned phase=0;phase<4;++phase) {
            Receiver rx(Keys{},"0",100,Search{.page=true}),wrong(Keys{},"1",100,Search{.page=true});
            unsigned delivered=0;
            for(unsigned i=6;i<54;++i) {
                if(i%4==phase)continue;
                const auto& stripe=stripes[transmission_stripe(100,i,true).ordinal];
                check(!wrong.push_stripe(stripe),"interrupted page accepted on the wrong channel");
                if(const auto message=rx.push_stripe(stripe)) {
                    ++delivered;
                    check(message->bytes==source&&message->utc==1766700000&&!message->save_allowed(),
                          "interrupted page contents or reporting rights changed");
                }
            }
            check(rx.stripes_received()==36&&delivered==1,"60-exchange page lost to one-in-four interruption");
        }
    }
}

void borderline_initialization(bool damaged_body) {
    const Bytes text{'a','b','3','p','i'};
    auto stripes=fixture(seal_page(Keys{},"0",text,1766700000),100,0,true);
    Receiver rx(Keys{},"0",100,Search{.page=true});
    std::optional<Message> page;
    unsigned seen=0;
    for(auto stripe:stripes) {
        const auto at=record_byte_offset(100,stripe.ordinal,0,true);
        // Ten opening rows. The two bad ones rank last and third last.
        // A hard decode can repair only one, and simply erasing the
        // weakest two would still leave a bad row.
        if(at<page_initialization_bytes) {
            if(at>=20)continue;
            float q=at==0?.1f:at==2?.2f:at==4?.3f:.8f;
            stripe.byte_confidence={q,q};
            if(at==0||at==4)for(auto& b:stripe.data)b^=23;
        } else if(damaged_body) {
            // Even the correct alternate opening needs the final
            // 19-symbol body projection before its tag will verify.
            if(seen>=30)continue;
            stripe.byte_confidence={1.f,.7f};
            if(seen++<11){stripe.data[1]^=37;stripe.byte_confidence[1]=.02f;}
        }
        const auto before=rx.assembly_attempts();
        if(auto msg=rx.push_stripe(stripe))page=std::move(msg);
        check(rx.assembly_attempts()-before<=6,"combined repair exceeded per-stripe attempt budget");
    }
    check(page&&page->bytes==text&&!page->save_allowed()&&rx.assembly_attempts()<=6*rx.stripes_received(),
          damaged_body?"misranked opening prevented encrypted-symbol repair":
                       "one misranked opening row cost an otherwise complete page");
}

void preserve_correctable_opening() {
    const Bytes source={'r','e','p','a','i','r'};
    const auto stripes=fixture(seal_page(Keys{},"0",source,1766700000),100,0,true);
    Receiver rx(Keys{},"0",100,Search{.page=true});
    std::optional<Message> result;
    unsigned damaged=0;
    for(auto stripe:stripes) {
        const auto at=record_byte_offset(100,stripe.ordinal,0,true);
        if(at<page_initialization_bytes) {
            stripe.byte_confidence={.4f,.4f};
            if(!at) {stripe.data[0]^=7;stripe.byte_confidence[0]=.6f;}
        } else if(damaged++<22) {
            stripe.data[0]^=37;stripe.byte_confidence={.02f,.9f};
        }
        if(auto message=rx.push_stripe(stripe))result=std::move(message);
    }
    check(result&&result->bytes==source&&rx.assembly_attempts()<=6*rx.stripes_received(),
          "a confident opening error displaced correctable observations during body recovery");
}

void interrupted_initialization() {
    const Bytes source={'C','Q'};
    const auto record=seal_page(Keys{},"0",source,1766700000);
    const auto stripes=fixture(record,100,0,true);
    // The old four-copy scheme could lose an entire coordinate even
    // with a nearly complete page. The new system uses surviving rows.
    Receiver lost(Keys{},"0",100,Search{.page=true});
    std::optional<Message> repaired;
    for(const auto& stripe:stripes) {
        const auto at=record_byte_offset(100,stripe.ordinal,0,true);
        if(at==0||at==16||at==32||at==48)continue;
        if(auto m=lost.push_stripe(stripe))repaired=std::move(m);
    }
    check(repaired&&repaired->bytes==source,"four lost coordinates still destroyed a page");
    // With 20 observations, six unknown errors can be repaired, but
    // seven require additional erasure information. Offer the body last.
    for(float weak:{.1f,1.f}) {
        Receiver rx(Keys{},"0",100,Search{.page=true});
        std::optional<Message> got;
        unsigned flips=0;
        for(bool body:{false,true})for(auto stripe:stripes) {
            const auto at=record_byte_offset(100,stripe.ordinal,0,true);
            if((at>=page_initialization_bytes)!=body)continue;
            if(!body&&flips<7) {
                stripe.data[0]^=1;
                stripe.byte_confidence={weak,1.f};
                ++flips;
            }
            if(auto m=rx.push_stripe(stripe))got=std::move(m);
        }
        check(flips==7,"initialization error fixture changed");
        if(weak<1)check(got&&got->bytes==source&&!got->save_allowed(),"weak initialization conflict lost a page");
        else check(!got,"equally supported initialization conflict was guessed");
        check(rx.assembly_attempts()<=6*rx.stripes_received(),"exceeded bounded page attempts");
    }
    Receiver singular(Keys{},"0",100,Search{.page=true});
    for(const auto& stripe:stripes) {
        const auto at=record_byte_offset(100,stripe.ordinal,0,true);
        if(at<page_initialization_bytes&&at>=14)continue;
        check(!singular.push_stripe(stripe),"rank-deficient initialization was guessed");
    }
}

void incremental_page_repair() {
    const Bytes source(16,'X');
    const auto record=seal_page(Keys{},"0",source,1766700000);
    Sender sender(record,50,2,0,true);
    Search search{.frequency_radius_hz=0,.workers=1,.page=true};
    Receiver late(Keys{},"0",50,search),split(Keys{},"0",50,search);
    unsigned late_count=0,split_count=0;
    std::set<std::size_t> positions;
    for(unsigned i=0;i<sender.payloads_total();++i) {
        const auto ordinal=transmission_stripe(50,i,true).ordinal;
        check(ordinal==i,"second 50x sweep reused an identity");
        Stripe stripe;stripe.ordinal=ordinal;
        for(unsigned b=0;b<4;++b) {
            const auto at=record_byte_offset(50,ordinal,b,true);
            check(at<page_coded_bytes&&positions.insert(at).second,"repeated 50x repair byte");
            stripe.data.push_back(record[at]);
        }
        if(i==40||i==79) {
            const auto actual=detect(synthesize_payload(sender.payload_at(i)),50,search);
            check(actual&&actual->ordinal==i&&actual->data==stripe.data,"repair stripe failed on audio");
        }
        if(i>=40)if(auto m=late.push_stripe(stripe)) {
            check(m->bytes==source&&!m->save_allowed(),"late-only page changed");++late_count;
        }
        // A 34-exchange blackout cuts across the sweep boundary in
        // a partially transmitted, 60-exchange page.
        if(i<10||(i>=44&&i<60))if(auto m=split.push_stripe(stripe)) {
            check(m->bytes==source,"split page changed");++split_count;
        }
    }
    check(positions.size()==page_coded_bytes&&late_count==1&&split_count==1,
          "incremental parity alone or across a burst did not deliver exactly once");
}
void short_page_interruption_and_replay() {
    Keys keys;
    const Bytes source={'C','Q',' ','A','B','3','P','I',' ','E','M','1','0'};
    const auto record=seal_page(keys,"0",source,1766700000);
    for(auto rate:rate_dividers) {
        const auto page_stripes=fixture(record,rate,0,true);
        Receiver rate_receiver(keys,"0",rate,Search{.workers=1,.page=true});
        Sender rate_sender(record,rate,1,0,true);
        std::optional<Message> decoded;
        for(std::size_t i=0;i<rate_sender.payloads_total();++i) {
            const auto payload=rate_sender.payload_at(i);
            check(payload.size()<=maximum_payload_bytes,"page payload exceeded fixed APRS bound");
            const auto shape=transmission_stripe(rate,i,true);
            if(auto value=rate_receiver.push_stripe(page_stripes.at(shape.ordinal)))decoded=std::move(value);
        }
        check(decoded&&decoded->bytes==source,"compact page failed at a public rate divider");
    }
    constexpr unsigned divider=10;
    const auto stripes=fixture(record,divider,0,true);
    check(stripes.size()==stripes_per_record(divider,true),"page stripe geometry");
    Search search;search.workers=1;search.frequency_radius_hz=0;search.page=true;
    Receiver receiver(keys,"0",divider,search);
    Sender sender(record,divider,2,0,true);
    std::optional<Message> result;
    for(std::size_t i=0;i<sender.payloads_total();++i) {
        const auto pass=i/sender.stripes_per_pass();
        // A short contiguous fade in each sweep removes four different
        // stripes total. Each lost stripe is an identified RS erasure.
        if((pass==0&&i>=3&&i<5)||(pass==1&&i>=sender.stripes_per_pass()+3&&
                                 i<sender.stripes_per_pass()+5))continue;
        const auto shape=transmission_stripe(divider,i,true);
        if(auto value=receiver.push_stripe(stripes.at(shape.ordinal)))result=std::move(value);
    }
    check(result&&result->bytes==source&&!result->authenticated&&!result->save_allowed(),
          "short page failed after bounded contiguous interruption erasures");
    check(receiver.blocks_received()==0,"short page retained an assembler slot");
    for(const auto& stripe:stripes)
        check(!receiver.push_stripe(stripe),"replayed page was delivered twice");
    receiver.reset();
    std::optional<Message> after_reset;
    for(const auto& stripe:stripes)
        if(auto value=receiver.push_stripe(stripe))after_reset=std::move(value);
    check(after_reset&&after_reset->bytes==source,"receiver reset did not clear page replay state");
    rejects([&]{Sender invalid(record,divider,1,1,true);},"page accepted a nonzero record slot");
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
        short_page_interruption_and_replay();
        interrupted_initialization();
        incremental_page_repair();
        page_soft_erasures();
        compact_soft_budget();
        shortest_page_join_late();
        periodic_page_horizons();
        borderline_initialization(false);
        borderline_initialization(true);
        preserve_correctable_opening();
        std::cout<<"Satellite Tunnel stream checks passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"Satellite Tunnel stream: "<<error.what()<<'\n';return 1;
    }
}
