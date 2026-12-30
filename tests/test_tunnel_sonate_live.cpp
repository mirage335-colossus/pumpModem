#include "datapump/tunnel/sonate_receiver.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "gui/tunnel/session.hpp"

#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <iostream>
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
    sonate::PageReceiver receiver({}, "0");
    std::optional<sonate::Reception> result;
    for(unsigned start=0;start<audio.size();start+=960) {
        auto hit=receiver.consume(slot.utc+1.+start/48000.,std::span(audio).subspan(start,960),
                                  !start,sonate::Input::usb);
        if(hit)result=std::move(hit);
    }
    check(result&&result->decision.strong()&&result->decision.value==value&&
          result->strong==1&&!result->message,"nominal USB field lost to an unrelated carrier");
}

void complete_simulation_path(std::optional<double> rf={},unsigned seed=731,unsigned blocked=0) {
    ui::Settings settings;
    settings.target = "sonate-2";
    settings.callsign = "AB3PI";
    settings.simulation_seconds = 400;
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
    split_passes_and_fresh_page_priority();
    wrong_channel_and_capture_gap();
    calendar_guards();
    displaced_interferer();
    complete_simulation_path();
    std::cout << "SONATE-2 live receiver and simulation checks passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
