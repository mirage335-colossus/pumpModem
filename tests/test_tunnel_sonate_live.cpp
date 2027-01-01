#include "datapump/tunnel/sonate_receiver.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "gui/tunnel/session.hpp"
#include "gui/tunnel/packet_listen.hpp"

#include <array>
#include <cmath>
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
              decoded[lane].paired&&decoded[lane].pilot_ratio>=1.35,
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
    const auto pair=pair_control.decide_pair(slot.pilot,audio,0.,1.59,.26,0.,false);
    check(!pair[0].strong()&&!pair[1].strong(),
          "Rapid waveform produced strong two-lane evidence");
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
    displaced_interferer();
    paired_field_native_decode();
    rapid_field_native_decode();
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
