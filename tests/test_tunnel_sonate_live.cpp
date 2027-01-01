#include "datapump/tunnel/sonate_receiver.hpp"
#include "datapump/tunnel/sonate_projection.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "gui/tunnel/session.hpp"
#include "gui/tunnel/packet_listen.hpp"
#include "tunnel/sonate_history.hpp"
#include "tunnel/sonate_matched.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace datapump;
using namespace datapump::tunnel;
namespace sonate = datapump::tunnel::sonate;
namespace ui = datapump::gui::tunnel_ui;

void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

sonate::Slot indexed(std::int64_t index) {
    return sonate::slot_at(sonate::phase + sonate::spacing * static_cast<double>(index));
}

sonate::Decision decision(const sonate::Slot& slot, std::uint8_t value,
                          double vote = 100.) {
    sonate::Decision d;
    d.slot = slot.pilot;
    d.value = value;
    d.vote = vote;
    d.ratio = 1.4;
    d.delay = 1.4;
    d.hz = -7.;
    return d;
}

std::optional<Message> complete_page(sonate::PageReceiver& receiver,
        std::int64_t first_index, unsigned count, std::span<const std::uint8_t> code,double vote=100.) {
    std::optional<Message> result;
    for (unsigned i = 0; i < count; ++i) {
        const auto slot = indexed(first_index + i);
        auto r = receiver.observe(slot.utc, decision(slot, code[slot.position],vote));
        if (r.message) result = std::move(r.message);
    }
    return result;
}

void all_protection_classes_and_dedup() {
    constexpr std::int64_t origin = 1798584738;
    const std::array<Bytes, 5> payloads{{
        Bytes{'a','b','3','p','i'}, Bytes{'a','b','3','p','i',' '},
        Bytes{'H','E','L'}, Bytes{'a','b','3','p','j','/','p'}, Bytes(16,'!')
    }};
    for (std::size_t test = 0; test < payloads.size(); ++test) {
        const auto required = sonate::dimensions[test];
        const auto record = seal_page({}, "0", payloads[test], origin + static_cast<std::int64_t>(test));
        const auto code = sonate::encode(record, required);
        sonate::PageReceiver receiver({}, "0");
        const auto first = indexed(0).index;
        auto got = complete_page(receiver, first, required, code);
        check(got && got->bytes == payloads[test] && got->utc == origin + static_cast<std::int64_t>(test),
              "live decision stream did not complete one of the five fixed page sizes");

        // The calendar advances its pilot independently of the FEC coordinate.
        // Replaying the same page with new pilots must not redeliver it.
        receiver.finish_pass();
        got = complete_page(receiver, first + 150, required, code);
        check(!got, "duplicate page was delivered under a different pilot sequence");
    }
}

void verified_position_review() {
    const auto record=seal_page({},"0",Bytes{'a','b','3','p','i'},1798584738);
    const auto code=sonate::encode(record,54);
    sonate::PageReceiver audit({},"0",{},true),ordinary({},"0");
    for(int i=0;i<56;++i) {
        const auto slot=indexed(i);
        const auto vote=decision(slot,static_cast<std::uint8_t>(code[slot.position]^(i==0?1:0)));
        const auto received=audit.observe(slot.utc,vote);
        const auto control=ordinary.observe(slot.utc,vote);
        check(control.message.has_value()==received.message.has_value()&&
              !control.review.required&&!control.review.candidates&&
              control.review.correct.none()&&control.review.wrong.none(),
              "Virtual review affected delivery or retained physical receiver metadata");
        const auto& review=received.review;
        if(!received.message) {
            check(review.correct.none()&&review.wrong.none()&&!review.required,
                  "Unverified decisions claimed position correctness");
            continue;
        }
        check(received.message->bytes==control.message->bytes&&review.required==54&&
              review.wrong.count()==1&&review.wrong[indexed(0).position]&&
              review.correct.count()==static_cast<unsigned>(i),
              "Position review missed a confident but erroneous decision");
        return;
    }
    check(false,"Position review did not recover the single incorrect symbol");
}

void paired_candidate_counts() {
    sonate::PageReceiver audit({},"0",{},true,{},sonate::Profile::balanced);
    const auto pair=[&](int index,double marker) {
        const auto slot=indexed(index);
        auto first=decision(slot,0),second=decision(slot,1,29.);
        first.paired=second.paired=true;
        first.pilot_ratio=second.pilot_ratio=marker;
        return audit.observe_pair(slot.utc,{first,second});
    };
    // A displayed ratio of 1.20 can fall on either side of the actual gate.
    const auto rejected=pair(0,1.1999);
    const auto accepted=pair(1,1.20);
    const auto quiet=pair(2,1.21);
    check(!rejected.quiet&&!rejected.strong&&!rejected.review.candidates&&
          accepted.strong==1&&accepted.review.candidates==2&&
          quiet.quiet&&quiet.strong==1&&quiet.review.candidates==2,
          "Paired counts included a rejected marker or quiet control, or omitted a weak lane");
    const auto next=pair(30,1.1999);
    check(!next.strong&&!next.review.candidates&&!next.message,
          "Current-segment counts inherited candidates across a long gap");
}

void split_passes_and_fresh_page_priority() {
    constexpr std::int64_t origin = 1798584738;
    const Bytes source{'a','b','3','p','i'};
    const auto record = seal_page({}, "0", source, origin);
    const auto code = sonate::encode(record, 54);
    sonate::PageReceiver receiver({}, "0");
    const auto first = indexed(0).index;
    check(!complete_page(receiver, first, 25, code), "partial first pass completed prematurely");
    receiver.finish_pass();
    const auto resumed = complete_page(receiver, first + 175, 29, code);
    check(resumed && resumed->bytes == source,
          "25 prior coordinates plus 29 fresh coordinates failed to complete a page");

    // A stronger but incomplete old page sits in history. A new full page
    // must be decoded from its own symbols before any mixed-history attempt.
    const Bytes stale{'H','E','L'};
    const auto stale_record = seal_page({}, "0", stale, origin + 1);
    const auto stale_code = sonate::encode(stale_record, 58);
    sonate::PageReceiver fresh({}, "0");
    check(!complete_page(fresh, first, 53, stale_code,300.), "53 old symbols unexpectedly verified");
    fresh.finish_pass();
    const Bytes current{'H','E','Y'};
    const auto current_record = seal_page({}, "0", current, origin + 2);
    const auto current_code = sonate::encode(current_record, 58);
    const auto delivered = complete_page(fresh, first + 150, 58, current_code);
    check(delivered && delivered->bytes == current,
          "stronger incomplete history prevented independent fresh-page decoding");
}

void wrong_channel_and_capture_gap() {
    constexpr std::int64_t origin = 1798584738;
    const Bytes source{'a','b','3','p','i'};
    const auto record = seal_page({}, "0", source, origin);
    const auto code = sonate::encode(record, 54);
    sonate::PageReceiver wrong({}, "1");
    check(!complete_page(wrong, indexed(0).index, 54, code),
          "page authenticated under the wrong local channel");

    sonate::PageReceiver interrupted({}, "0");
    std::vector<float> fragment(4800, 0.f);
    (void)interrupted.consume(indexed(0).utc + 1., fragment, false, sonate::Input::fm);
    interrupted.discontinuity();
    check(interrupted.strong() == 0, "capture discontinuity created an analog symbol");
    (void)interrupted.consume(indexed(0).utc + 1.1, fragment, false, sonate::Input::fm);
    interrupted.discontinuity();
    check(interrupted.strong() == 0, "incomplete capture survived a discontinuity");
}

void capture_loss_metadata() {
    using Loss=sonate::PageReceiver::CaptureLoss;
    struct Notice {sonate::Slot slot;Loss reason;unsigned samples;};
    std::vector<Notice> notices;
    const auto receive_notice=[&](sonate::Slot slot,Loss reason,unsigned samples) {
        notices.push_back({slot,reason,samples});
    };
    const auto slot=indexed(0);
    const std::vector<float> fragment(4800,0.f);
    sonate::PageReceiver physical({},"0",{},false,receive_notice);
    (void)physical.consume(slot.utc+1.,fragment,false,sonate::Input::fm);
    physical.discontinuity();
    check(notices.empty(),"Physical receiver retained virtual capture diagnostics");
    sonate::PageReceiver virtual_receiver({},"0",{},true,receive_notice);
    (void)virtual_receiver.consume(slot.utc+1.,fragment,false,sonate::Input::fm);
    virtual_receiver.discontinuity();
    virtual_receiver.discontinuity();
    check(notices.size()==1&&notices[0].slot.position==slot.position&&
          notices[0].slot.utc==slot.utc&&notices[0].reason==Loss::discontinuity&&
          notices[0].samples==fragment.size()&&!virtual_receiver.strong(),
          "Capture loss was duplicated or lost its public coordinate and sample count");
    (void)virtual_receiver.consume(slot.utc+1.1,fragment,false,sonate::Input::fm);
    (void)virtual_receiver.consume(slot.utc+1.2,fragment,false,sonate::Input::usb);
    check(notices.size()==2&&notices.back().reason==Loss::format_change,
          "Input format change did not identify the discarded capture");
    (void)virtual_receiver.finish_pass();
    (void)virtual_receiver.finish_pass();
    check(notices.size()==3&&notices.back().reason==Loss::short_capture&&
          notices.back().samples==fragment.size()&&!virtual_receiver.strong(),
          "Short pass capture was invented as a decision or reported repeatedly");
    for(auto reason:{Loss::timeline,Loss::format_change}) {
        const auto count=notices.size();
        (void)virtual_receiver.consume(slot.utc+1.,fragment,false,sonate::Input::fm);
        virtual_receiver.discontinuity(reason);
        check(notices.size()==count+1&&notices.back().reason==reason&&
              notices.back().samples==fragment.size(),"Explicit capture break lost its reason");
    }
    sonate::PageReceiver failed_report({},"0",{},true,[](auto,auto,auto) {
        throw std::runtime_error("test-only diagnostic failure");
    });
    (void)failed_report.consume(slot.utc+1.,fragment,false,sonate::Input::fm);
    failed_report.discontinuity();
    check(!failed_report.strong(),"Diagnostic callback altered receiver behavior");
}

void calendar_guards() {
    sonate::PageReceiver rx({},"0");
    const auto slot=indexed(0);
    auto valid=decision(slot,3);
    const auto rejects=[&](auto operation) {
        try {operation();} catch(const std::invalid_argument&) {return true;}
        return false;
    };
    auto wrong=valid;wrong.slot=(slot.pilot+1)%sonate::slots;
    check(rejects([&]{rx.observe(slot.utc,wrong);})&&rejects([&]{rx.observe(slot.utc+.04,valid);}),
          "receiver accepted mismatched or non-calendar positions");
    rx.observe(slot.utc,valid);
    check(rejects([&]{rx.observe(slot.utc,valid);})&&rx.strong()==1,
          "duplicate scheduled key counted as an independent observation");
    rx.rebase(slot.utc+120.);
    check(rx.strong()==1&&rejects([&]{rx.observe(slot.utc,valid);}),
          "forward time jump discarded earlier evidence or allowed a duplicate");
    rx.rebase(slot.utc-1.);
    check(!rx.strong()&&rx.observe(slot.utc,valid).strong==1,
          "rewinding the virtual clock retained future evidence or blocked the new pass");
    const auto record=seal_page({},"0",Bytes{'a','b','3','p','i'},1798584738);
    const auto code=sonate::encode(record,54);
    sonate::PageReceiver stale({},"0");
    check(!complete_page(stale,0,25,code),"insufficient initial positions delivered");
    stale.finish_pass();
    check(!complete_page(stale,150*300+25,29,code),"expired observations crossed the history limit");
    std::array<float,1> invalid{std::numeric_limits<float>::quiet_NaN()};
    check(rejects([&]{rx.consume(slot.utc+1.,invalid,false,sonate::Input::fm);}),
          "receiver admitted non-finite capture");
}

void separated_prefix_recovery() {
    sonate::Ranked bank;
    check(bank.separation()==0,"Silent lane received a confidence gap");
    bank.hits[7].vote=100;bank.hits[130].vote=80;
    const auto gap=bank.separation();
    for(auto& hit:bank.hits)hit.vote*=.125f;
    check(gap>0&&std::abs(bank.separation()-gap)<1.e-5f,
          "Normalized lane gap changed under uniform scaling");
    bank.hits[130].vote=bank.hits[7].vote;
    check(bank.separation()==0,"Identical leaders received a confidence gap");

    const Bytes text{'a','b','3','p','i'};
    const auto code=sonate::encode(seal_page({},"0",text,1798584738));
    sonate::Evidence ordinary,normalized;
    // Two high-energy wrong positions defeat the ordinary order and
    // exceed the full set's one-error budget. Only the alternate prefix
    // excludes both. Nothing changes their admission or strong status.
    for(unsigned j=0;j<56;++j) {
        auto d=decision(indexed(j),code[j]^(j<2),j<2?400.:100.);
        d.paired=true;d.pilot_ratio=2.;
        ordinary.add(j,d);
        d.separation=j<2?.5f:3.f;
        normalized.add(j,d);
    }
    check(!ordinary.decode({},"0",true,54)&&!normalized.decode({},"0",false,54),
          "Incorrect byte fixture decoded before normalized ordering");
    const auto page=normalized.decode({},"0",true,54);
    check(page&&page->message.bytes==text&&normalized.strong()==56&&
          !normalized.decode({},"1",true,54),
          "Lane separation failed to recover the valid prefix or bypassed channel checking");
}

void displaced_interferer() {
    // The stronger 677 Hz line is outside the nominal FM sideband and
    // belongs to no field. A strongest-carrier-only receiver loses the byte.
    constexpr unsigned value=0xa6;
    const auto slot=indexed(18);
    auto field=sonate::field(slot.pilot,value);
    const auto down=transmit("AB3PI","DP0SNX",field,{true,18,4});
    DownlinkConfig channel;
    channel.front_end=FrontEnd::usb;
    channel.spread=Spread::none;
    channel.add_noise=false;
    channel.reply_delay_seconds=.2;
    auto audio=simulate_downlink(down,channel).samples;
    audio.resize(76800);
    for(unsigned i=0;i<audio.size();++i)
        audio[i]+=float(3.*std::sin(2.*std::numbers::pi*677*i/48000.));
    unsigned capture_losses=0;
    sonate::PageReceiver receiver({}, "0",{},true,[&](auto,auto,auto){++capture_losses;});
    std::optional<sonate::Reception> result;
    for(unsigned start=0;start<audio.size();start+=960) {
        auto hit=receiver.consume(slot.utc+1.+start/48000.,std::span(audio).subspan(start,960),
                                  !start,sonate::Input::usb);
        if(hit)result=std::move(hit);
    }
    check(result&&result->decision.strong()&&result->decision.value==value&&
          result->strong==1&&!result->message,"nominal USB field lost to an unrelated carrier");
    receiver.finish_pass();
    check(!capture_losses,"A complete decoded field produced capture-loss metadata");
}

void carrier_projection() {
    using sonate::Input;
    constexpr auto phase=sonate::UsbProjection::carrier_referenced;
    const auto slot=indexed(18);
    constexpr unsigned value=0xa6;
    const auto field=synthesize_payload(sonate::field(slot.pilot,value),true,.7f);
    std::vector<float> raw,normal;
    for(auto mode:{Input::usb,Input::if12,Input::if12_inverted}) {
        const bool usb=mode==Input::usb,inverted=mode==Input::if12_inverted;
        if(!inverted) {
            DownlinkConfig channel;
            channel.spread=Spread::none;
            channel.loss_db=130;
            channel.front_end=usb?FrontEnd::usb:FrontEnd::if12;
            channel.rf_offset_hz=usb?620.:2100.;
            channel.rf_drift_hz_s=-32.;
            channel.reply_delay_seconds=.5;
            raw=simulate_downlink(field,channel).samples;
            raw.resize(74880); // UTC +1.00 through +2.56
            // A stronger, unrelated line spans the entire pre-reply guard.
            if(!usb)for(std::size_t i=0;i<raw.size();++i)
                raw[i]+=float(2.5*std::sin(2.*std::numbers::pi*9200*i/sample_rate));
        } else {
            // Mirror the real capture about 12 kHz without regenerating noise.
            for(std::size_t i=1;i<raw.size();i+=2)raw[i]=-raw[i];
        }
        const auto view=usb?sonate::project_usb(raw,true,phase):sonate::project_if(raw,inverted,1.);
        const double expected=usb?610.:inverted?9910.:14090.;
        check(view.pcm.size()==raw.size()/4&&std::abs(view.carrier_hz-expected)<50.,
              "Phase projection lost the drifting RF carrier or changed the capture duration");
        // Exercise the measured projection alone. A nominal fallback must
        // not conceal a broken phase reference or an origin shift.
        sonate::Detector detector;
        const auto d=detector.decide(slot.pilot,view.pcm,1.,1.59,.26,-14.,false,usb?2300./6000.:1.);
        check(d.strong()&&d.value==value&&std::abs(d.delay-1.5)<.012,
              "Measured phase projection did not recover the scheduled byte and delay");
        const auto control=usb?sonate::project_usb(raw,false,phase,view.carrier_hz):
            sonate::project_if(raw,inverted,2.60,view.carrier_hz);
        check(control.carrier_hz==view.carrier_hz&&control.pcm==view.pcm&&control.nominal.empty(),
              "Late control failed to reproduce the selected frequency geometry");
        if(mode==Input::if12)normal=view.pcm;
        if(inverted) {
            double energy=0,error=0;
            for(std::size_t i=0;i<normal.size();++i) {
                const auto delta=normal[i]-view.pcm[i];
                energy+=normal[i]*normal[i];
                error+=delta*delta;
            }
            check(error<.01*energy,"Inverted IF did not restore signed quadrature");
        }
        for(bool interrupt:{false,true}) {
            sonate::PageReceiver receiver({},"0");
            std::optional<sonate::Reception> result;
            // End the first fragment in the field. The remaining 600 ms
            // cannot form another valid field after an explicit break.
            constexpr std::size_t split=46080;
            for(std::size_t at=0;at<raw.size();) {
                const auto limit=at<split?split:raw.size();
                const auto count=std::min(limit-at,733+at%3001);
                auto hit=receiver.consume(slot.utc+1.+double(at)/sample_rate,
                    std::span(raw).subspan(at,count),interrupt&&at==split,mode);
                if(hit)result=std::move(hit);
                at+=count;
            }
            if(interrupt)check(!result&&!receiver.strong(),"Projection joined across a capture gap");
            else check(result&&result->decision.value==value&&receiver.pass_strong()==1,
                       "Fragmented carrier capture did not yield exactly one scheduled byte");
        }
    }
}

void projection_bounds() {
    using sonate::UsbProjection;
    const auto rejects=[](auto operation) {
        try {operation();} catch(const std::invalid_argument&) {return true;}
        return false;
    };
    std::vector<float> samples(84001);
    for(const auto size:{30720u,84000u}) {
        const auto x=std::span(samples).first(size);
        const bool lo=size==30720;
        const auto usb=sonate::project_usb(x,false,UsbProjection::carrier_referenced,lo?350.:750.);
        const auto raw=sonate::project_if(x,false,1.,lo?6000.:18000.);
        check(raw.pcm.size()==size/4&&raw.pcm==usb.pcm&&
              std::ranges::all_of(raw.pcm,[](float v){return v==0;}),
              "Boundary projection changed silence or its duration");
    }
    const auto invalid=[&](std::size_t size,double usb,double if12) {
        const auto x=std::span(samples).first(size);
        check(rejects([&]{sonate::project_usb(x,false,UsbProjection::carrier_referenced,usb);})&&
              rejects([&]{sonate::project_if(x,false,1.,if12);}),
              "Projection accepted invalid samples, length or carrier center");
    };
    invalid(30719,550.,12000.);
    invalid(84001,550.,12000.);
    invalid(30720,349.,5999.);
    invalid(84000,751.,18001.);
    const double nan=std::numeric_limits<double>::quiet_NaN();
    invalid(48000,nan,nan);
    check(rejects([&]{sonate::project_if(std::span(samples).first(48000),true,nan);}),
          "Projection accepted a nonfinite time origin");
    samples[12288]=std::numeric_limits<float>::infinity();
    invalid(48000,550.,12000.);
}

std::vector<float> shift_usb(std::span<const float> input,double hz) {
    constexpr int half=31,size=2*half+1;
    constexpr double rate=48000.;
    std::array<double,size> taps{};
    for(int k=0;k<size;++k) {
        const int lag=k-half;
        if(lag%2)taps[static_cast<std::size_t>(k)]=2./(std::numbers::pi*lag)*
            (.54-.46*std::cos(2.*std::numbers::pi*k/(size-1)));
    }
    std::vector<float> output(input.size());
    for(std::size_t n=0;n<input.size();++n) {
        double q=0.;
        for(int k=0;k<size;++k)if(n>=static_cast<std::size_t>(k))
            q+=taps[static_cast<std::size_t>(k)]*input[n-static_cast<std::size_t>(k)];
        const double phase=2.*std::numbers::pi*hz*n/rate;
        output[n]=static_cast<float>((n>=half?input[n-half]:0.f)*std::cos(phase)-q*std::sin(phase));
    }
    return output;
}

std::vector<float> one_usb_field(const sonate::Slot& slot,std::uint8_t value) {
    const auto field=sonate::field(slot.pilot,value);
    const auto down=transmit("AB3PI","DP0SNX",field,{true,18,4});
    DownlinkConfig channel;
    channel.front_end=FrontEnd::usb;
    channel.spread=Spread::none;
    channel.add_noise=false;
    channel.reply_delay_seconds=.2;
    auto audio=simulate_downlink(down,channel).samples;
    audio.resize(76800);
    return audio;
}

std::vector<float> pair_discriminator(std::span<const std::uint8_t> characters,
                                      double delay = 1.5) {
    auto input = synthesize_payload(characters, true, .7f);
    DownlinkConfig channel;
    channel.spread = Spread::none;
    channel.add_noise = false;
    channel.reply_delay_seconds = delay;
    auto rf = simulate_downlink(input, channel).samples;
    rf.resize(4 * sample_rate, 0.f);
    std::vector<float> out(rf.size() / 4);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = .25f * (rf[4*i] + rf[4*i+1] + rf[4*i+2] + rf[4*i+3]);
    return out;
}

void paired_field_native_decode() {
    const auto slot = indexed(23);
    constexpr unsigned first = 0xa6, second = 0x39;
    const auto chars = sonate::paired_field(slot.pilot, first, second);
    const auto old = sonate::field(slot.pilot, first);
    check(chars.size() == sonate::field_size &&
          std::equal(chars.begin(), chars.begin()+3, old.begin()) &&
          std::ranges::all_of(chars, [](auto c) {
              return c == '{' || c == '<' || c == 'D';
          }), "paired waveform changed its public length, pilot, or binary alphabet");

    const auto marker = [](const auto& field) {
        const auto alphabet = binary_alphabet();
        unsigned last = 0, code = 0;
        for (unsigned i = 0; i < 7; ++i) {
            const auto index = unsigned(std::find(alphabet.begin(), alphabet.end(),
                                                  field[3+i]) - alphabet.begin());
            const unsigned bit = index ^ last;
            code |= bit << i;
            last = bit;
        }
        return code;
    };
    const auto distance = [](unsigned a, unsigned b) {
        return std::popcount(a ^ b);
    };
    for (unsigned s = 0; s < sonate::slots; ++s) {
        const auto paired = marker(sonate::paired_field(s, 0, 0));
        const auto legacy = marker(sonate::field(s, 0));
        check(distance(paired, legacy) >= 4,
              "paired marker approached its same-slot legacy marker");
        check(distance(paired,
              marker(sonate::paired_field((s+1)%sonate::slots, 0, 0))) >= 3,
              "adjacent paired slot markers were too similar");
        for (int delta : {-2, -1, 1, 2}) {
            const auto neighbor = (s + sonate::slots + delta) % sonate::slots;
            check(distance(paired, marker(sonate::field(neighbor, 0))) >= 3,
                  "paired marker approached a neighboring legacy marker");
        }
    }

    const auto audio = pair_discriminator(chars);
    sonate::Detector detector;
    const auto decoded = detector.decide_pair(slot.pilot, audio, 0., 1.59, .26, 0., false);
    check(decoded[0].value == first && decoded[1].value == second &&
          decoded[0].strong() && decoded[1].strong() &&
          decoded[0].pilot_ratio >= 1.35 && decoded[1].pilot_ratio >= 1.35 &&
          decoded[0].paired && decoded[1].paired &&
          std::abs(decoded[0].delay-decoded[1].delay) < 1e-12 &&
          std::abs(decoded[0].hz-decoded[1].hz) < 1e-12,
          "native paired detector failed to recover two bytes on one timing/tone");

    const auto other = sonate::paired_field((slot.pilot+1)%sonate::slots, 0xff, 0);
    const auto alternate = pair_discriminator(other);
    sonate::Detector second_detector;
    const auto other_decoded = second_detector.decide_pair((slot.pilot+1)%sonate::slots,
        alternate, 0., 1.59, .26, 0., false);
    check(other_decoded[0].value == 0xff && other_decoded[1].value == 0 &&
          other_decoded[0].strong() && other_decoded[1].strong(),
          "paired detector lost edge byte values or pilot-dependent whitening");

    auto damaged = audio;
    const double modem_rate = sonate::sample_rate;
    const auto begin = std::size_t(std::llround((1.5 + 10. * 80 / modem_rate)*modem_rate));
    const auto end = begin + 43 * 80;
    std::fill(damaged.begin()+begin, damaged.begin()+end, 0.f);
    sonate::Detector partial_detector;
    const auto partial = partial_detector.decide_pair(slot.pilot, damaged,
        0., 1.59, .26, 0., false);
    check(partial[1].strong() && partial[1].value == second,
          "damage to lane one erased the independent second-byte observation");

    auto loud_damage = audio;
    for (std::size_t k = begin; k < end; ++k)
        loud_damage[k] = 18.f * std::sin(2. * std::numbers::pi *
            1000. * static_cast<double>(k) / modem_rate);
    sonate::Detector loud_interferer;
    const auto isolated = loud_interferer.decide_pair(slot.pilot, loud_damage,
        0., 1.59, .26, 0., false);
    check(isolated[1].strong() && isolated[1].value == second,
          "high-energy corruption in the first lane disturbed the second lane");

    auto other_half_erased = audio;
    std::fill(other_half_erased.begin()+end,
              other_half_erased.begin()+end+43*80, 0.f);
    sonate::Detector half_control;
    const auto first_only = half_control.decide_pair(slot.pilot, other_half_erased,
        0., 1.59, .26, 0., false);
    check(first_only[0].strong() && first_only[0].value == first,
          "erasing the second lane also erased the independent first-byte observation");

    sonate::Detector wrong_pilot;
    const auto wrong = wrong_pilot.decide_pair((slot.pilot+1)%sonate::slots,
        audio, 0., 1.59, .26, 0., false);
    check(!wrong[0].strong() && !wrong[1].strong() &&
          !wrong[0].weak() && !wrong[1].weak(),
          "adjacent pilot produced paired evidence for another field");

    const auto legacy_audio = pair_discriminator(old);
    sonate::Detector legacy_control;
    const auto control = legacy_control.decide_pair(slot.pilot, legacy_audio,
        0., 1.59, .26, 0., false);
    check(!control[0].strong() && !control[1].strong() &&
          !control[0].weak() && !control[1].weak(),
          "legacy single-byte control produced paired evidence");
    sonate::Detector legacy_decode;
    const auto old_decode = legacy_decode.decide(slot.pilot, legacy_audio,
        0., 1.59, .26, 0., false);
    check(old_decode.strong() && old_decode.value == first,
          "paired DSP work changed the existing single-byte detector");
    sonate::Detector pair_control;
    const auto no_pair = pair_control.decide(slot.pilot, audio,
        0., 1.59, .26, 0., false);
    check(!(no_pair.strong() && no_pair.value == first),
          "single-byte detector reused a paired byte as a confident legacy byte");

    std::mt19937 generator(0x534f4e41u);
    std::normal_distribution<float> normal(0.f, .2f);
    std::vector<float> noise(audio.size());
    for (auto& sample : noise) sample = normal(generator);
    sonate::Detector noise_control;
    const auto nulls = noise_control.decide_pair(slot.pilot, noise,
        0., 1.59, .26, 0., false);
    check(!nulls[0].strong() && !nulls[1].strong(),
          "noise-only control produced a strong paired byte");
}

void rapid_field_native_decode() {
    const auto slot=indexed(23);
    const std::array<unsigned,4> values{0xa6,0x39,0x00,0xff};
    const auto chars=sonate::rapid_field(slot.pilot,values);
    check(chars.size()==sonate::field_size,
          "Rapid changed the fixed 96-character field length");
    check(std::ranges::all_of(chars,[](auto c){return c=='{'||c=='<'||c=='D';}),
          "Rapid left the AX.25 binary alphabet");
    const auto audio=pair_discriminator(chars);
    sonate::Detector detector;
    const auto decoded=detector.decide_rapid(slot.pilot,audio,0.,1.59,.26,0.,false);
    for(unsigned lane=0;lane<values.size();++lane)
        check(decoded[lane].value==values[lane]&&decoded[lane].strong()&&
              decoded[lane].paired&&decoded[lane].pilot_ratio>=1.35&&decoded[lane].separation>0,
              "Rapid detector did not recover all four bytes from one shared timing fit");
    for(unsigned lane=1;lane<values.size();++lane)
        check(std::abs(decoded[0].delay-decoded[lane].delay)<1e-12&&
              std::abs(decoded[0].hz-decoded[lane].hz)<1e-12,
              "Rapid lanes did not share a timing and tone estimate");

    // Erase only the second lane. The other three independently normalized
    // lanes must stay strong even when a whole lane is absent.
    auto damaged=audio;
    const auto start=std::size_t(1.5*sonate::sample_rate)+(10+22)*sonate::width;
    check(start+21*sonate::width<=damaged.size(),"Rapid erasure exceeds native PCM");
    std::fill(damaged.begin()+start,damaged.begin()+start+21*80,0.f);
    sonate::Detector lane_control;
    const auto partial=lane_control.decide_rapid(slot.pilot,damaged,0.,1.59,.26,0.,false);
    check(partial[0].strong()&&partial[0].value==values[0]&&
          !partial[1].strong()&&partial[2].strong()&&partial[2].value==values[2]&&
          partial[3].strong()&&partial[3].value==values[3],
          "Erasing one Rapid lane changed another lane's decision");

    sonate::Detector wrong_pilot;
    const auto wrong=wrong_pilot.decide_rapid((slot.pilot+1)%sonate::slots,
        audio,0.,1.59,.26,0.,false);
    check(std::ranges::none_of(wrong,[](const auto& d){return d.strong()||d.weak();}),
          "Adjacent pilot produced Rapid page evidence");

    const auto legacy=sonate::field(slot.pilot,values[0]);
    const auto legacy_audio=pair_discriminator(legacy);
    sonate::Detector cross_control;
    const auto cross=cross_control.decide_rapid(slot.pilot,legacy_audio,
        0.,1.59,.26,0.,false);
    check(std::ranges::none_of(cross,[](const auto& d){return d.strong()||d.weak();}),
          "Legacy single-byte waveform produced Rapid evidence");
    sonate::Detector pair_control;
    sonate::PilotReuse sweep;
    const auto pair=pair_control.decide_pair(slot.pilot,audio,0.,1.59,.26,0.,false,1.,&sweep);
    check(!pair[0].strong()&&!pair[1].strong(),
          "Rapid waveform produced strong two-lane evidence");
    sonate::Detector rapid;
    const auto same_decisions=[&](std::span<const float> input,const auto& expected) {
        const auto actual=rapid.decide_rapid(slot.pilot,input,0.,1.59,.26,0.,false,1.,&sweep);
        for(unsigned i=0;i<4;++i) {
            const auto& a=actual[i];
            const auto& e=expected[i];
            check(a.value==e.value&&a.vote==e.vote&&a.ratio==e.ratio&&a.delay==e.delay&&
                  a.hz==e.hz&&a.pilot_score==e.pilot_score&&a.pilot_ratio==e.pilot_ratio&&
                  a.polarity==e.polarity&&a.separation==e.separation,
                  "Shared coarse pilot sweep changed a Rapid decision");
        }
    };
    same_decisions(audio,decoded);
    // Same pilot, tuning and sample count. A different physical view
    // must acquire its own peak even when the earlier sweep is available.
    same_decisions(legacy_audio,cross);
}

// Compare the sliding letter cache against literal full-pilot correlations.
// Include a short window, a non-aligned tail and overlapping starts more
// than one character apart. Both adjacent calendars wrap at these keys.
void marker_correlation_parity() {
    using Complex=std::complex<double>;
    using Template=std::array<Complex,sonate::training>;
    constexpr double tau=2.*std::numbers::pi;
    for(unsigned slot:{0u,sonate::slots-1}) {
        const auto prev=(slot+sonate::slots-1)%sonate::slots,next=(slot+1)%sonate::slots;
        const std::array words{
            sonate::paired_field(slot,0,0),sonate::paired_field(prev,0,0),sonate::paired_field(next,0,0),
            sonate::rapid_field(slot,{}),sonate::rapid_field(prev,{}),sonate::rapid_field(next,{}),
            sonate::field(slot,0)};
        std::array<std::array<Template,7>,2> waveform{};
        for(unsigned state=0;state<2;++state)for(unsigned j=0;j<words.size();++j) {
            Complex phase=1.;
            unsigned n=0;
            for(unsigned i=0;i<10;++i) {
                const auto letter=character_baseband(words[j][i],state!=0);
                for(unsigned k=0;k<letter.size();k+=4,++n)
                    if(n>=sonate::skip)waveform[state][j][n-sonate::skip]=phase*Complex(letter[k]);
                phase*=Complex(letter.back())*Complex(letter.back())*std::conj(Complex(letter[letter.size()-2]));
            }
        }
        sonate::Bank bank(slot);
        for(unsigned stride:{1u,2u,4u})for(unsigned state:{0u,1u})for(unsigned target:{0u,3u}) {
            const unsigned extra=stride==2?37:127,start=extra/stride*stride;
            const float hz=state?3.5f:-14.f;
            const auto rotation=[&](unsigned n){return std::polar(1.,tau*hz*n/sonate::sample_rate);};
            std::vector<float> audio(sonate::extent+extra);
            const auto adjacent=target+(slot?2:1);
            for(unsigned n=0;n<sonate::training;++n) {
                const auto y=waveform[state][target][n]+.35*waveform[state][adjacent][n];
                audio[start+n]=float(std::real(y*std::polar(.6,.73)*rotation(start+n)));
            }
            sonate::Hit hit{};
            float competitor=0;
            if(target==0) {
                std::array<sonate::Ranked,2> ranks{};
                bank.search_pair(audio,ranks,hz,stride,&hit,&competitor,true);
            } else {
                std::array<sonate::Ranked,4> ranks{};
                bank.search_rapid(audio,ranks,hz,stride,&hit,&competitor,true);
            }
            double best=0,other=0;
            unsigned at=0,polarity=0;
            for(unsigned i=0;i<=extra;i+=stride) {
                Template samples{};
                double energy=0;
                for(unsigned n=0;n<samples.size();++n) {
                    samples[n]=double(audio[i+n])*std::conj(rotation(i+n));
                    energy+=std::norm(samples[n]);
                }
                for(unsigned s=0;s<2;++s)for(unsigned j=0;j<words.size();++j) {
                    if(target==0&&(j==4||j==5))continue;
                    Complex sum{};
                    for(unsigned n=0;n<samples.size();++n)
                        sum+=samples[n]*std::conj(waveform[s][j][n]);
                    const double score=2.*std::norm(sum)/energy;
                    if(j!=target)other=std::max(other,score);
                    else if(score>best){best=score;at=i;polarity=s;}
                }
            }
            check(at==start&&polarity==state&&hit.start==at&&hit.polarity==polarity&&hit.hz==hz&&
                  std::abs(hit.vote-best)<.01&&std::abs(competitor-other)<.01,
                  "Sliding marker search disagreed with literal pilot competition");
        }
    }
}

void shared_sideband_trials() {
    using Complex=std::complex<float>;
    constexpr unsigned pilot=67;
    const std::array<unsigned,4> data{39,81,147,204};
    // The two legal starts are exactly one character apart. Use continuous
    // analytic Bell 202 phase through all four lanes on each side.
    const auto capture=[&](unsigned start,bool mark,Complex phase) {
        std::vector<Complex> x(sonate::extent+sonate::width);
        unsigned n=0;
        for(auto c:sonate::rapid_field(pilot,data)) {
            const auto a=character_baseband(c,mark);
            for(unsigned k=0;k<a.size();k+=4,++n)
                if(n>=sonate::skip)x[start+n-sonate::skip]=phase*a[k];
            phase*=a.back()*a.back()*std::conj(a[a.size()-2]);
        }
        return x;
    };
    sonate::Bank bank(pilot);
    const auto search=[&](std::span<const Complex> upper,std::span<const Complex> lower) {
        struct Trial {std::array<sonate::Ranked,4> lanes{};sonate::Hit peak{};float other{};} t;
        bank.search_sidebands(upper,lower,t.lanes,0,sonate::width,&t.peak,&t.other);
        return t;
    };
    const auto upper=capture(0,false,1.f);
    auto lower=capture(0,false,std::polar(.3f,1.3f));
    const std::vector<Complex> zero(upper.size());
    const auto joint=search(upper,lower),single=search(upper,zero);
    check(joint.peak.vote>joint.other&&joint.peak.start==0&&joint.peak.polarity==0&&
          std::abs(joint.peak.vote-sonate::training*2300.f/6000.f)<1.,
          "Sideband pilot did not combine independently phased normalized powers");
    for(unsigned j=0;j<data.size();++j) {
        const auto& h=joint.lanes[j].hits[data[j]];
        check(joint.lanes[j].best()==data[j]&&h.start==0&&h.polarity==0&&
              std::abs(h.vote-2*single.lanes[j].hits[data[j]].vote)<.01f*h.vote,
              "Sideband byte lost its common trial or was weighted by branch amplitude");
    }
    // Each side still has its own perfect match. Adding independent maxima
    // would falsely reproduce the joint vote for a mismatched start or state.
    for(bool shifted:{true,false}) {
        const auto other=capture(shifted?sonate::width:0,!shifted,1.f);
        const auto mismatch=search(upper,other);
        check(mismatch.peak.vote<.98f*joint.peak.vote&&
              mismatch.lanes[0].hits[data[0]].vote<.98f*joint.lanes[0].hits[data[0]].vote,
              "Sideband search combined incompatible starts or NRZI states");
    }
    const auto silent=search(zero,zero);
    check(!silent.peak.vote&&!silent.other&&!silent.lanes[0].hits[data[0]].vote,
          "Silent sidebands contributed a pilot or byte vote");
    const auto rejects=[&](std::span<const Complex> x) {
        try {search(upper,x);} catch(const std::invalid_argument&) {return true;}
        return false;
    };
    check(rejects(std::span(lower).first(sonate::extent)),"Sidebands accepted unequal lengths");
    lower.back()={0,std::numeric_limits<float>::quiet_NaN()};
    check(rejects(lower),"Sidebands accepted nonfinite quadrature");
}

void coherent_history_field() {
    constexpr auto mode=sonate::HistoryMode::coherent;
    const auto pilot=indexed(23).pilot;
    const std::array<unsigned,4> bytes{0xa6,0x39,0x00,0xff};
    DownlinkConfig rf;
    rf.front_end=FrontEnd::if12;
    rf.spread=Spread::none;
    rf.add_noise=false;
    rf.rf_offset_hz=-1470.;
    rf.rf_drift_hz_s=14.;
    rf.reply_delay_seconds=.5;
    auto raw=simulate_downlink(synthesize_payload(sonate::rapid_field(pilot,bytes),true,.7f),rf).samples;
    raw.resize(74880);
    for(bool inverted:{false,true}) {
        if(inverted)for(std::size_t i=1;i<raw.size();i+=2)raw[i]=-raw[i];
        // No fit, RF scan or previous decisions supplied to this trial.
        const auto field=sonate::search_history(raw,inverted,1.,pilot,mode);
        const auto& first=field.lanes.front();
        check(std::abs(field.center_hz-(inverted?13470.:10530.))<100.&&
              std::abs(first.delay-1.5)<.012,
              "Coherent IF trial lost the drifting carrier or scheduled reply time");
        for(unsigned i=0;i<bytes.size();++i) {
            const auto& d=field.lanes[i];
            check(d.strong()&&d.value==bytes[i]&&d.slot==pilot&&d.paired&&
                  d.delay==first.delay&&d.hz==first.hz&&d.pilot_score==first.pilot_score,
                  "Coherent IF waveform failed to recover four bytes at one timing and tone");
        }
    }
    std::ranges::fill(raw,0.f);
    const auto quiet=sonate::search_history(raw,false,1.,pilot,mode);
    check(std::ranges::none_of(quiet.lanes,[](const auto& d){return d.vote||d.pilot_score;}),
          "Coherent IF trial invented evidence in silence");
    const auto rejects=[&](std::span<const float> x,unsigned slot) {
        try {sonate::search_history(x,false,1.,slot,mode);}
        catch(const std::invalid_argument&) {return true;}
        return false;
    };
    check(rejects(raw,sonate::slots)&&rejects(std::span(raw).first(30719),pilot),
          "Coherent IF trial accepted an invalid pilot or truncated field");
    raw[1234]=std::numeric_limits<float>::quiet_NaN();
    check(rejects(raw,pilot),"Coherent IF trial accepted nonfinite samples");
}

// Simulated 12 kHz IF with a narrow carrier notch. Each of two
// separate pass segments has enough public markers to refit its own clock,
// but fewer than 54 page coordinates. The disjoint halves can finish only
// when the same IF acquisition strategy retains its own page evidence.
void sideband_page_continuation() {
    constexpr auto center=12'000.+1'470.;
    constexpr std::array<std::int64_t,7> first_keys{0,3,6,9,12,15,18};
    constexpr std::array<std::int64_t,7> second_keys{30,33,36,39,42,45,48};
    const auto split_index=indexed(second_keys.front()).index;
    const auto record=seal_page({},"0",Bytes{'a','b','3','p','i'},1798584738);
    const auto code=sonate::encode(record,54);
    sonate::PageReceiver receiver({},"0",{},false,{},sonate::Profile::rapid);
    std::array<std::bitset<sonate::coordinates>,2> planned{};
    std::bitset<sonate::coordinates> scheduled_strong;
    unsigned verified_sideband=0;
    receiver.trace([&](sonate::Slot slot,std::string_view stage,unsigned lane,const sonate::Decision& d) {
        if(stage=="scheduled"&&d.strong()) {
            const auto field=sonate::field_plan(slot,sonate::Profile::rapid);
            if(lane<field.count)scheduled_strong.set(field.positions[lane]);
        }
        if(stage=="verified-history"||stage=="verified-coherent")++verified_sideband;
    });
    const auto suppress_carrier=[](std::span<float> x) {
        constexpr double q=15.,sample_rate=48000.,hz=center;
        const auto omega=2.*std::numbers::pi*hz/sample_rate;
        const auto alpha=std::sin(omega)/(2.*q);
        const auto a0=1.+alpha;
        const auto b0=1./a0,b1=-2.*std::cos(omega)/a0,b2=b0;
        const auto a1=b1,a2=(1.-alpha)/a0;
        double x1=0.,x2=0.,y1=0.,y2=0.;
        for(auto& sample:x) {
            const double input=sample;
            const double output=b0*input+b1*x1+b2*x2-a1*y1-a2*y2;
            x2=x1;x1=input;y2=y1;y1=output;sample=static_cast<float>(output);
        }
    };
    unsigned deliveries=0;
    bool continued=false;
    std::optional<Bytes> delivered;
    const auto feed_active=[&](std::int64_t slot_index) {
        const auto slot=indexed(slot_index);
        const auto field_plan=sonate::field_plan(slot,sonate::Profile::rapid);
        const auto half=slot.index<split_index?0u:1u;
        check(field_plan.active&&field_plan.count==4,"Split fixture selected a nonactive Rapid key");
        std::array<unsigned,4> values{};
        for(unsigned lane=0;lane<4;++lane) {
            values[lane]=code[field_plan.positions[lane]];
            planned[half].set(field_plan.positions[lane]);
        }
        DownlinkConfig rf;
        rf.front_end=FrontEnd::if12;rf.spread=Spread::none;rf.add_noise=false;
        rf.rf_offset_hz=1470.;rf.reply_delay_seconds=.5;
        // Capture starts one second after the key. The simulator already
        // includes the 0.5 s delay, placing the field at 1.5 s on air.
        auto capture=simulate_downlink(
            synthesize_payload(sonate::rapid_field(slot.pilot,values),true,.7f),rf).samples;
        check(capture.size()<=3*48000,"Carrier-faded split fixture exceeded its field window");
        capture.resize(3*48000);
        suppress_carrier(capture);
        for(std::size_t offset=0;offset<capture.size();offset+=960) {
            auto result=receiver.consume(slot.utc+1.+double(offset)/48000.,
                std::span(capture).subspan(offset,960),offset==0,sonate::Input::if12);
            if(result&&result->message) {
                ++deliveries;
                continued|=result->continuation;
                delivered=result->message->bytes;
            }
        }
    };
    for(auto key:first_keys)feed_active(key);
    check(!receiver.finish_pass(),"One sideband-only segment completed a 54-byte page");
    for(auto key:second_keys)feed_active(key);
    const auto final=receiver.finish_pass();
    if(final&&final->message) {
        ++deliveries;
        continued|=final->continuation;
        delivered=final->message->bytes;
    }
    check(planned[0].count()==28&&planned[1].count()==28&&
          !(planned[0]&planned[1]).any(),"Split sideband fixtures did not supply disjoint 28-position segments");
    check(scheduled_strong.count()<sonate::source_count,
          "Carrier-referenced decisions alone supplied enough positions for the page");
    check(verified_sideband>0&&continued&&deliveries==1&&delivered&&
          *delivered==Bytes{'a','b','3','p','i'},
          "Automatic IF receiver did not continue one sideband strategy across pass segments");
}

void partial_clock_selection() {
    using namespace sonate;
    const auto first=[](unsigned count) {
        std::bitset<coordinates> mask;
        for(unsigned j=0;j<count;++j)mask.set(j);
        return mask;
    };
    std::deque<MatchedSegment> prior(2);
    for(unsigned j=47;j<53;++j)prior[0].picks[0][j].separation=1;
    prior[1].picks[1][53].separation=1;
    const auto stranded=clock_priority(first(52),{});
    check(clock_priority(first(48),prior)<stranded,
          "different orderings or overlapping positions were counted together");
    prior[1].picks[0][53].separation=1;
    const auto complete=clock_priority(first(48),prior);
    check(complete>stranded&&complete<clock_priority(first(54),{}),
          "a compatible continuation must beat an insufficient fit and yield to a fresh page");
    check(clock_priority(first(48),{})<stranded&&clock_priority(first(0),prior).second==0,
          "another clock's history or stale evidence won without new coordinates");
}

void direct_if_waveform_match() {
    using Complex=std::complex<float>;
    constexpr unsigned pilot=42;
    constexpr float tone=.75f;
    const std::array<unsigned,4> values{0x17,0x82,0xc9,0x4e};

    // Synthesize the native 48 kHz Bell-202 characters, integrate the real
    // audio into outer FM at 1,500 Hz deviation, then retain the exact public
    // Rapid field extent after its ten-sample alignment skip. This exercises
    // the candidate-specific complex matcher without an RF front end.
    const auto capture=[&](bool mark,bool phase_jumps,unsigned first_mask=0,
                           float deviation=1500.f,float residual=0.f,
                           float bell_offset=0.f) {
        const float bell_tone=tone+bell_offset;
        auto bytes=values;
        bytes[0]^=first_mask;
        const auto characters=sonate::rapid_field(pilot,bytes);
        std::vector<Complex> out(sonate::extent);
        Complex audio_phase=std::polar(1.f,.73f);
        double rf_phase=.31;
        unsigned output=0;
        for(unsigned character=0;character<characters.size();++character) {
            const auto waveform=character_baseband(characters[character],mark);
            if(phase_jumps) {
                constexpr std::array<unsigned,5> boundary{10,32,53,75,96};
                for(unsigned lane=0;lane<4;++lane)
                    if(character==boundary[lane]+11)rf_phase+=std::numbers::pi;
            }
            for(unsigned k=0;k<waveform.size();++k) {
                const auto audio=std::real(audio_phase*waveform[k]*
                    std::polar(1.f,2.f*float(std::numbers::pi)*bell_tone*float(k)/48000.f));
                if(k%4==0) {
                    const unsigned whole=character*sonate::width+k/4;
                    if(whole>=sonate::skip) {
                        check(output<out.size(),"Matched IF synthesis exceeded fixed field geometry");
                        out[output++]=std::polar(1.f,float(rf_phase));
                    }
                }
                rf_phase+=2.*std::numbers::pi*(deviation*audio+residual)/48000.;
            }
            audio_phase*=waveform.back()*waveform.back()*std::conj(waveform[waveform.size()-2]);
            audio_phase*=std::polar(1.f,2.f*float(std::numbers::pi)*bell_tone*320.f/48000.f);
        }
        check(output==out.size(),"Matched IF synthesis changed Rapid field extent");
        return out;
    };

    // The public ten-character training interval contains no payload bytes.
    // Fit its full complex waveform for both Bell starting states and at the
    // modulation search limits, with a residual RF slope and ±2-sample lag.
    for(bool mark:{false,true})for(float deviation:{750.f,3000.f}) {
        constexpr float residual=12.f;
        const auto field=capture(mark,false,0,deviation,residual);
        auto pilot_samples=std::vector<Complex>(field.begin(),field.begin()+sonate::training);
        for(int lag:{-2,2}) {
            std::vector<Complex> shifted(pilot_samples.size());
            for(unsigned i=0;i<shifted.size();++i) {
                const int source=int(i)-lag;
                if(source>=0&&source<int(pilot_samples.size()))shifted[i]=pilot_samples[source];
            }
            const auto fit=sonate::fit_rapid_pilot(shifted,pilot,tone);
            check(fit.coherence>.90f&&std::abs(fit.deviation_hz-deviation)<=250.f&&
                  std::abs(fit.residual_hz-residual)<=3.f&&fit.lag==lag&&fit.state==unsigned(mark),
                  "Pilot-only Rapid fit missed a bounded modulation, RF or timing hypothesis");
        }
    }
    std::vector<Complex> silent(sonate::training);
    check(sonate::fit_rapid_pilot(silent,pilot,tone).coherence==0.f,
          "Silent pilot produced nonzero fit coherence");
    bool rejected=false;
    try { (void)sonate::fit_rapid_pilot(silent,pilot+sonate::slots,tone); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected,"Pilot fit accepted an invalid scheduled pilot index");
    rejected=false;
    try { (void)sonate::fit_rapid_pilot(std::span(silent).first(sonate::training-1),pilot,tone); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected,"Pilot fit accepted a truncated training interval");
    auto malformed=silent;
    malformed[sonate::training/2]={std::numeric_limits<float>::quiet_NaN(),0.f};
    rejected=false;
    try { (void)sonate::fit_rapid_pilot(malformed,pilot,tone); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected,"Pilot fit accepted non-finite training samples");

    for(bool mark:{false,true}) {
        const auto continuous=capture(mark,false);
        const auto matched=sonate::match_rapid_if(continuous,pilot,tone);
        for(unsigned lane=0;lane<values.size();++lane) {
            check(matched.lane[lane].best()==values[lane]&&
                  matched.half[lane].best()==values[lane]&&
                  matched.character[lane].best()==values[lane],
                  "Direct complex IF matching lost a known Rapid lane");
        }

        // The automatic narrow tone refinement covers a small offset around
        // the pilot fit. It must preserve all three established byte views.
        const auto displaced_tone=capture(mark,false,0,1500.f,0.f,2.f);
        const auto adaptive=sonate::match_rapid_if_adaptive(displaced_tone,pilot,tone);
        const auto central=sonate::match_rapid_if_fine(displaced_tone,pilot,tone);
        const auto exact=sonate::match_rapid_if(displaced_tone,pilot,tone+2.f);
        for(unsigned lane=0;lane<values.size();++lane) {
            check(adaptive.character[lane].best()==values[lane],
                  "Adaptive Rapid tone search lost a known lane near its marker offset");
            for(unsigned v=0;v<sonate::choices;++v) {
                const auto power=adaptive.character[lane].hits[v].vote;
                check(power>=central.character[lane].hits[v].vote&&
                      power>=exact.character[lane].hits[v].vote&&
                      adaptive.half[lane].hits[v].vote==central.half[lane].hits[v].vote&&
                      adaptive.lane[lane].hits[v].vote==central.lane[lane].hits[v].vote,
                      "Adaptive tone profiling changed coherent fits or dropped a hypothesis");
            }
        }

        // Halfway between coarse RF bins, all four lanes carry one
        // residual. A second valid byte, 8 Hz away and 25% stronger,
        // interferes only in lane zero. The three untouched lanes should
        // identify the common carrier without providing data for lane zero.
        const auto other=capture(mark,false,0xffu);
        for(float offset:{-2.f,2.f}) {
            const auto rotation=[](float hz,unsigned i) {
                return std::polar(1.f,float(2.*std::numbers::pi*hz*i/sonate::sample_rate));
            };
            auto shifted=continuous;
            for(unsigned i=0;i<shifted.size();++i)shifted[i]*=rotation(offset,i);
            const auto coarse=sonate::match_rapid_if(shifted,pilot,tone);
            const auto fine=sonate::match_rapid_if_fine(shifted,pilot,tone);
            for(unsigned lane=0;lane<values.size();++lane) {
                const auto v=values[lane];
                check(fine.lane[lane].best()==v&&
                      fine.lane[lane].hits[v].vote>1.2f*coarse.lane[lane].hits[v].vote,
                      "Fine Rapid IF fit lost coherent power at a grid midpoint");
            }
            constexpr unsigned end=sonate::training+22*sonate::width;
            for(unsigned i=sonate::training;i<end;++i)
                shifted[i]+=1.25f*other[i]*rotation(-3*offset,i);
            check(sonate::match_rapid_if(shifted,pilot,tone).lane[0].best()==(values[0]^0xffu)&&
                  sonate::match_rapid_if_fine(shifted,pilot,tone).lane[0].best()==values[0],
                  "Shared Rapid RF fit did not reject a stronger local byte on a second carrier");
            std::fill(shifted.begin()+sonate::training,shifted.begin()+end,Complex{});
            const auto muted=sonate::match_rapid_if_fine(shifted,pilot,tone);
            check(std::ranges::all_of(muted.lane[0].hits,[](auto hit){return hit.vote==0;}),
                  "Other Rapid lanes created evidence in a muted lane");
        }

        // Conjugating a symmetric capture swaps launch phases by pi and
        // reverses the residual grid. Even losing byte scores must survive.
        auto reversed=continuous;
        for(auto& z:reversed)z=std::conj(z);
        const auto mirror=sonate::match_rapid_if(reversed,pilot,tone);
        for(auto member:{&sonate::MatchedRanks::character,&sonate::MatchedRanks::half,
                         &sonate::MatchedRanks::lane})
            for(unsigned lane=0;lane<values.size();++lane)
                for(unsigned byte=0;byte<sonate::choices;++byte) {
                    const float a=(matched.*member)[lane].hits[byte].vote;
                    const float b=(mirror.*member)[lane].hits[byte].vote;
                    check(std::abs(a-b)<1.e-5f*(1.f+a),"Rapid IF mirror lost a phase or RF offset");
                }

        // A single pi phase change after character eleven in each lane removes
        // its full-lane phase relationship. Half-lane and character scoring
        // can still collect the two intervals independently.
        const auto jumped=capture(mark,true);
        const auto phase_free=sonate::match_rapid_if(jumped,pilot,tone);
        for(unsigned lane=0;lane<values.size();++lane)
            check(phase_free.character[lane].best()==values[lane],
                  "Character-wise IF matching lost data after the mid-lane phase jump");
    }

    struct NoiseStats {unsigned correct=0,total=0;double log_margin=0;};
    constexpr std::array<unsigned,3> seeds{17,29,43};
    // Sigma is the standard deviation of each added I or Q component, with
    // the native unit-amplitude complex waveform left unchanged.
    constexpr float easy_sigma=.30f;
    const auto compare_noisy=[&](float sigma,bool phase_jumps) {
        std::array<NoiseStats,3> stats{}; // character, half, whole lane
        for(const auto seed:seeds) {
            auto samples=capture(true,phase_jumps);
            std::mt19937 random(seed);
            std::normal_distribution<float> normal(0.f,sigma);
            for(auto& sample:samples) {
                const float real_noise=normal(random);
                const float imag_noise=normal(random);
                sample+=Complex(real_noise,imag_noise);
            }
            const auto result=sonate::match_rapid_if(samples,pilot,tone);
            const std::array<const std::array<sonate::Ranked,4>*,3> banks{
                &result.character,&result.half,&result.lane};
            for(unsigned method=0;method<banks.size();++method)
                for(unsigned lane=0;lane<values.size();++lane) {
                    const auto& ranked=(*banks[method])[lane];
                    const auto got=ranked.best();
                    const double correct_vote=ranked.hits[values[lane]].vote;
                    double other=0;
                    for(unsigned value=0;value<ranked.hits.size();++value)
                        if(value!=values[lane])other=std::max(other,double(ranked.hits[value].vote));
                    auto& total=stats[method];
                    ++total.total;
                    total.correct+=got==values[lane];
                    total.log_margin+=std::log((correct_vote+1.)/(other+1.));
                }
        }
        return stats;
    };

    // Three common random seeds compare each method on identical noisy input.
    // Both NRZI starts are covered above. This noise study uses mark start and
    // compares its easy setting with a fixed three-level harder bracket.
    const auto steady_easy=compare_noisy(easy_sigma,false);
    const auto jumped_easy=compare_noisy(easy_sigma,true);
    const auto steady_2=compare_noisy(2.f,false);
    const auto steady_4=compare_noisy(4.f,false);
    const auto steady_6=compare_noisy(6.f,false);
    const auto jumped_2=compare_noisy(2.f,true);
    const auto jumped_4=compare_noisy(4.f,true);
    const auto jumped_6=compare_noisy(6.f,true);
    for(const auto* condition:{&steady_easy,&jumped_easy})
        check(std::ranges::all_of(*condition,[](const NoiseStats& stats) {
                  return stats.correct*4>=stats.total*3;
              }),
              "Direct IF strategies lost too many first-choice lanes at the easy noise level");
    for(const auto* condition:{&steady_4,&jumped_4})
        check(std::ranges::all_of(*condition,[](const NoiseStats& stats) {
                  return stats.correct*2>=stats.total;
              }),
              "Direct IF strategies lost too many first-choice lanes at sigma four");
    const auto any_difference=[&](const auto& stats) {
        return stats[0].correct!=stats[1].correct||stats[0].correct!=stats[2].correct||
               std::abs(stats[0].log_margin-stats[1].log_margin)>.05||
               std::abs(stats[0].log_margin-stats[2].log_margin)>.05;
    };
    check(any_difference(steady_2)&&any_difference(steady_4)&&any_difference(steady_6)&&
          any_difference(jumped_2)&&any_difference(jumped_4)&&any_difference(jumped_6),
          "Matched IF strategies tied across a declared noise level");
    check(steady_4[2].log_margin-steady_4[0].log_margin>.5&&
          jumped_4[1].log_margin-jumped_4[2].log_margin>.5&&
          steady_6[2].log_margin-steady_6[0].log_margin>.5&&
          jumped_6[1].log_margin-jumped_6[2].log_margin>.5,
          "Coherent IF scores missed their steady and midpoint-jump geometries");

    const std::vector<Complex> silence(sonate::extent);
    const auto quiet=sonate::match_rapid_if(silence,pilot,tone);
    const auto empty=[](const auto& ranked) {
        return std::ranges::all_of(ranked,[](const auto& r) {
            return std::ranges::none_of(r.hits,[](const auto& hit){return hit.vote!=0;});
        });
    };
    check(empty(quiet.character)&&empty(quiet.half)&&empty(quiet.lane),
          "Direct complex IF matching invented a vote in silence");
    const auto rejects=[&](std::span<const Complex> input) {
        try {(void)sonate::match_rapid_if(input,pilot,tone);}
        catch(const std::invalid_argument&) {return true;}
        return false;
    };
    check(rejects(std::span(silence).first(sonate::extent-1)),
          "Direct complex IF matching accepted a truncated field");
    auto invalid=silence;
    invalid[91]={std::numeric_limits<float>::quiet_NaN(),0.f};
    check(rejects(invalid),"Direct complex IF matching accepted a nonfinite sample");
}

void drifting_rapid_clock() {
    // Ten sparse active keys, including the wrap from pilot 92 to 5.
    // At -800 ppm no five anchors fall within 50 ms of a common delay.
    // Allow enough fields for the short-term tracker to lose and regain
    // lock, leaving a consensus on both sides of the interruption.
    sonate::PageReceiver rx({},"0",{},false,{},sonate::Profile::rapid);
    const std::array<unsigned,4> values{0xa6,0x39,0x00,0xff};
    const double epoch=indexed(36).utc;
    const auto expected=[&](double utc){return 1.70-.0008*(utc-epoch);};
    unsigned correct=0,constant=0;
    bool outlier_seen=false;
    rx.trace([&](sonate::Slot slot,std::string_view stage,unsigned lane,const sonate::Decision& d) {
        if(stage=="scheduled"&&d.strong()&&d.value==values[lane]&&
           std::abs(d.delay-expected(slot.utc)-.145)<.003)outlier_seen=true;
        if(stage=="fit-34ms")++constant;
        if(stage=="fit-clock"&&d.strong()&&d.value==values[lane]&&d.separation>0&&
           std::abs(d.delay-expected(slot.utc))<.003)++correct;
    });
    for(int i=0;i<10;++i) {
        const auto slot=indexed(36+9*i);
        const auto chars=sonate::rapid_field(slot.pilot,values);
        DownlinkConfig channel;
        channel.spread=Spread::none;
        channel.add_noise=false;
        // One real marker lies off the common line.
        channel.reply_delay_seconds=expected(slot.utc)+(i==9?.145:0.);
        auto audio=simulate_downlink(synthesize_payload(chars,true,.7f),channel).samples;
        audio.resize(4*sample_rate);
        for(unsigned sec=1;sec<4;++sec) {
            auto block=std::span(audio).subspan(sec*sample_rate,sample_rate);
            const auto result=rx.consume(slot.utc+sec,block,sec==1,sonate::Input::fm);
            check(!result||!result->message,"Short drift fixture delivered a page");
        }
    }
    check(!rx.finish_pass()&&outlier_seen&&!constant&&correct==36,
          "Clock fit lost consensus across pilot wrap, followed the outlier or required a constant fit");
}

template<class Projection>
std::optional<sonate::Reception> feed_usb(sonate::PageReceiver& receiver,
        const sonate::Slot& slot,std::span<const float> audio,Projection&& projection) {
    std::optional<sonate::Reception> result;
    for(std::size_t start=0;start<audio.size();start+=960) {
        auto hit=receiver.consume(slot.utc+1.+start/48000.,audio.subspan(start,960),
                                  !start,sonate::Input::usb,projection);
        if(hit)result=std::move(hit);
    }
    return result;
}

void alternate_projection() {
    constexpr auto value=0xa6;
    const auto slot=indexed(32);
    const auto aligned=one_usb_field(slot,value);
    const auto displaced=shift_usb(aligned,500.);

    sonate::PageReceiver baseline({},"0");
    auto plain=feed_usb(baseline,slot,displaced,sonate::PageReceiver::AlternateProjection{});
    check(!plain||!plain->decision.strong(),
          "USB detector accepted a carrier outside the nominal projection range");

    sonate::PageReceiver recovered({},"0");
    unsigned calls=0;
    double captured_utc=0.;
    std::size_t captured_samples=0;
    const sonate::PageReceiver::AlternateProjection recenter=
        [&](double first_utc,std::size_t count) {
            ++calls;
            captured_utc=first_utc;
            captured_samples=count;
            std::vector<float> audio(displaced.begin(),displaced.begin()+
                static_cast<std::ptrdiff_t>(count));
            return shift_usb(audio,-500.);
        };
    auto result=feed_usb(recovered,slot,displaced,recenter);
    check(calls==1&&std::abs(captured_utc-(slot.utc+1.))<1e-4&&
          captured_samples==displaced.size()-1920&&result&&result->decision.strong()&&
          result->decision.value==value&&recovered.strong()==1,
          "alternate recentered USB view did not recover exactly one field");
    (void)feed_usb(recovered,slot,displaced,recenter);
    check(calls==1&&recovered.strong()==1,
          "alternate and nominal views counted one calendar coordinate twice");

    sonate::PageReceiver invalid({},"0");
    const sonate::PageReceiver::AlternateProjection wrong_size=[](double,std::size_t) {
        return std::vector<float>(32,0.f);
    };
    bool rejected=false;
    try {(void)feed_usb(invalid,slot,displaced,wrong_size);}
    catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"alternate projection accepted a mismatched capture interval");
    sonate::PageReceiver nonfinite({},"0");
    const sonate::PageReceiver::AlternateProjection invalid_samples=[](double,std::size_t count) {
        std::vector<float> samples(count,0.f);
        samples[count/2]=std::numeric_limits<float>::quiet_NaN();
        return samples;
    };
    rejected=false;
    try {(void)feed_usb(nonfinite,slot,displaced,invalid_samples);}
    catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"alternate projection accepted non-finite samples");

    sonate::PageReceiver fm({},"0");
    unsigned fm_calls=0;
    const sonate::PageReceiver::AlternateProjection forbidden=
        [&](double,std::size_t) {++fm_calls;return aligned;};
    for(std::size_t start=0;start<displaced.size();start+=960)
        (void)fm.consume(slot.utc+1.+start/48000.,
            std::span(displaced).subspan(start,960),!start,sonate::Input::fm,forbidden);
    check(fm_calls==0,"alternate projection ran on the FM capture path");

    sonate::PageReceiver interrupted({},"0");
    unsigned gap_calls=0;
    const sonate::PageReceiver::AlternateProjection after_gap=
        [&](double,std::size_t) {++gap_calls;return aligned;};
    (void)interrupted.consume(slot.utc+1.,std::span(displaced).first(960),true,
                              sonate::Input::usb,after_gap);
    interrupted.discontinuity();
    check(gap_calls==0&&interrupted.strong()==0,
          "alternate projection ran on an incomplete discontinuous capture");
}

void stale_catalog_listen_edges() {
    constexpr double day=86400.;
    ui::PacketListenExtension extension;
    tunnel::Mission mission;
    const auto* relay=tunnel::relay("sonate-2");
    check(relay,"missing SONATE-2 relay for listen-edge test");
    const double epoch=mission.orbit(relay->norad)->epoch_utc();
    const double utc=epoch+6*day;
    const auto forecast=mission.forecast(relay->id,utc,5,day);
    check(forecast.valid_until_utc<utc&&forecast.probe_until_utc>utc,
          "listen-edge fixture did not fall between the catalog and probe references");
    check(!extension.update(mission,forecast,*relay,utc,false),
          "disabled listen extension was active");
    auto blocked=extension.update(mission,forecast,*relay,utc,true);
    check(!blocked,"an aged catalog forecast alone created an edge window");

    const double older=epoch+21*day;
    const auto old_forecast=mission.forecast(relay->id,older,5,day);
    check(old_forecast.probe_until_utc<older&&old_forecast.valid_until_utc<older,
          "longer edge fixture did not pass the existing probe reference");
    const auto old_pass=old_forecast.next;
    check(old_pass.has_value(),"longer edge fixture has no forecast pass");
    const double old_guard=mission.page_guard_seconds(relay->norad,old_pass->end_utc);
    const double old_edge=old_pass->start_utc-old_guard*.5;
    const auto long_edge=extension.update(mission,old_forecast,*relay,old_edge,true);
    check(old_guard>0&&old_guard<=180&&long_edge&&!long_edge->late,
          "passive listen edge stopped at the separate probe horizon");

    const double pass_utc=forecast.next?forecast.next->start_utc+30.:
        forecast.passes.front().start_utc+30.;
    const auto active=mission.forecast(relay->id,pass_utc,5,day);
    check(active.current.has_value(),"listen-edge fixture has no current nominal pass");
    const auto* pass=&*active.current;
    check(!extension.in_pass(nullptr,pass_utc,.5)&&
          !extension.in_pass(pass,pass->start_utc-.25,.5)&&
          !extension.in_pass(pass,pass->end_utc-.25,.5)&&
          extension.in_pass(pass,pass_utc,.5),
          "queued audio crossing a pass edge was eligible for learning");
    const double guard=mission.page_guard_seconds(relay->norad,active.current->end_utc);
    check(guard>0&&guard<=180.,"edge guard was outside its expected cap");
    check(!extension.update(mission,active,*relay,pass_utc,true),
          "normal in-pass reception was reported as an extension");
    const double after=active.current->end_utc+guard*.5;
    const auto ended=mission.forecast(relay->id,after,5,day);
    const auto late=extension.update(mission,ended,*relay,after,true);
    check(late&&late->late&&late->begin_utc==active.current->end_utc&&
          late->end_utc<=active.current->end_utc+180.,
          "stale catalog pass did not retain its bounded late listening edge");
    const double outside=active.current->end_utc+guard+1.;
    check(!extension.update(mission,mission.forecast(relay->id,outside,5,day),
                            *relay,outside,true),
          "late listening edge exceeded its displacement-derived allowance");

    const double early=pass->start_utc-guard*.5;
    const auto upcoming=mission.forecast(relay->id,early,5,day);
    check(extension.update(mission,upcoming,*relay,early,true).has_value(),
          "rejection control has no early window");
    auto rejected=upcoming;
    rejected.corrected=true;
    check(!extension.update(mission,rejected,*relay,early,true),
          "a checked orbit enabled the catalog-only extension");
    rejected=upcoming;rejected.observed=true;
    check(!extension.update(mission,rejected,*relay,early,true),
          "an observed orbit enabled the catalog-only extension");
    rejected=upcoming;rejected.receive_hint=true;
    check(!extension.update(mission,rejected,*relay,early,true),
          "a receive hint enabled the catalog-only extension");
    rejected=upcoming;rejected.probe_until_utc=rejected.valid_until_utc;
    check(!extension.update(mission,rejected,*relay,early,true),
          "a retired or contradicted prediction enabled the catalog-only extension");
}

void packet_edge_service_and_mode_guards() {
    const auto* vhf=tunnel::relay("iss-vhf");
    const auto* uhf=tunnel::relay("iss-uhf");
    const auto* sonate=tunnel::relay("sonate-2");
    check(vhf&&uhf&&sonate&&vhf->norad==uhf->norad,
          "ISS packet services do not share one published orbit");
    check(ui::packet_edge_mode(*vhf,1,false,false,false)&&
          ui::packet_edge_mode(*uhf,3,false,false,false)&&
          ui::packet_edge_mode(*vhf,5,true,true,false)&&
          ui::packet_edge_mode(*vhf,100,true,true,false)&&
          ui::packet_edge_mode(*uhf,10,true,true,false),
          "ISS FM or wide IF receive modes lost passive edge support");
    check(ui::packet_edge_mode(*vhf,1,false,true,false)&&
          !ui::packet_edge_mode(*uhf,4,true,true,false)&&
          !ui::packet_edge_mode(*sonate,1,false,true,true)&&
          ui::packet_edge_mode(*sonate,5,true,true,true)&&
          !ui::packet_edge_mode(*sonate,5,true,false,true),
          "passive edge mode widened a fixed-rate or SONATE-only mode");

    tunnel::Mission mission;
    ui::PacketListenExtension extension;
    const double epoch=mission.orbit(vhf->norad)->epoch_utc();
    const double utc=epoch+9.*86400.;
    const auto forecast=mission.forecast(vhf->id,utc,5.,86400.);
    check(forecast.valid_until_utc<utc&&forecast.probe_until_utc>utc,
          "ISS edge fixture did not separate receive and probe horizons");
    check(!extension.update(mission,forecast,*vhf,utc,false),
          "disabled ISS edge listener was active");
    const auto next=forecast.next;
    check(next.has_value(),"ISS packet edge fixture has no upcoming pass");
    const double edge=next->start_utc-10.;
    const auto window=extension.update(mission,forecast,*vhf,edge,true);
    check(window&&!window->late&&edge>=window->begin_utc&&edge<window->end_utc,
          "published ISS orbit did not provide a bounded receive edge");

    // Switching between ISS bands retains the same prediction lineage but
    // clears the previous service's late-pass state.
    const auto pass_utc=next->start_utc+30.;
    const auto active=mission.forecast(vhf->id,pass_utc,5.,86400.);
    check(active.current.has_value(),"ISS service-switch fixture has no current pass");
    check(!extension.update(mission,active,*vhf,pass_utc,true),
          "nominal ISS pass appeared as a passive edge");
    const double after=active.current->end_utc+10.;
    const auto ended=mission.forecast(uhf->id,after,5.,86400.);
    check(!extension.update(mission,ended,*uhf,after,true),
          "ISS service switch carried an old VHF late-pass window into UHF");
    tunnel::Relay unregistered=*vhf;
    unregistered.id="not-a-packet-service";
    check(!ui::packet_edge_mode(unregistered,100,true,true,false)&&
          !extension.update(mission,forecast,unregistered,edge,true),
          "unregistered relay received a packet edge allowance");
}

void complete_simulation_path(std::optional<double> rf={},unsigned seed=731,unsigned blocked=0,
                              sonate::Profile profile=sonate::Profile::sensitive) {
    ui::Settings settings;
    settings.target = "sonate-2";
    settings.callsign = "AB3PI";
    settings.simulation_seconds = 400;
    settings.sonate_profile = profile;
    settings.sweep_policy = ui::SweepPolicy::automatic;
    settings.downlink.spread = Spread::none;
    settings.downlink.add_noise = false;
    settings.downlink.reply_delay_seconds = .35;
    settings.downlink.seed = seed;
    if(rf) {
        settings.downlink.add_noise=true;
        settings.downlink.loss_db=sonate_output_dbm-settings.downlink.noise_density_dbm_hz-*rf;
        settings.blocked_percent=blocked;
    }
    const Bytes text{'a','b','3','p','i'};
    std::vector<Message> messages;
    std::size_t sample_blocks = 0;
    std::string error;
    ui::Events events;
    events.status = [&](std::string status) { error = std::move(status); };
    events.samples = [&](std::span<const float>, bool) { ++sample_blocks; };
    events.received = [&](Message message) { messages.push_back(std::move(message)); };
    ui::Memory memory;
    ui::run({settings, ui::Action::send, text, false}, memory, {}, events, {});
    std::cout << error << std::endl;
    check(sample_blocks > 0, "SONATE simulation did not publish its received audio");
    check(messages.size()<=1&&(messages.empty()||(messages.front().bytes==text&&
          !messages.front().file&&!messages.front().save_allowed())),"unexpected simulated delivery");
    if(rf)return;
    check(messages.size() == 1 && messages.front().bytes == text,
          "clean SONATE simulation did not deliver the scheduled page from receive audio");
}
} // namespace

int main(int argc,char** argv) try {
    if(argc==5&&std::string_view(argv[1])=="--rf") {
        complete_simulation_path(std::stod(argv[2]),std::stoul(argv[3]),std::stoul(argv[4]));
        return 0;
    }
    check(argc==1,"usage: test_tunnel_sonate_live [--rf CN0 SEED BLOCKED_PERCENT]");
    all_protection_classes_and_dedup();
    verified_position_review();
    paired_candidate_counts();
    split_passes_and_fresh_page_priority();
    wrong_channel_and_capture_gap();
    capture_loss_metadata();
    calendar_guards();
    separated_prefix_recovery();
    displaced_interferer();
    projection_bounds();
    carrier_projection();
    paired_field_native_decode();
    rapid_field_native_decode();
    marker_correlation_parity();
    shared_sideband_trials();
    coherent_history_field();
    sideband_page_continuation();
    partial_clock_selection();
    direct_if_waveform_match();
    drifting_rapid_clock();
    alternate_projection();
    stale_catalog_listen_edges();
    packet_edge_service_and_mode_guards();
    complete_simulation_path();
    complete_simulation_path({},731,0,sonate::Profile::rapid);
    std::cout << "SONATE-2 live receiver and simulation checks passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
