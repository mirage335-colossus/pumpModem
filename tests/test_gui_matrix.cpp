#include "../src/gui/application.hpp"
#include "../src/gui/launch_command.hpp"
#include "../src/gui/matrix/activity_window.hpp"
#include "../src/gui/matrix/controller.hpp"
#include "../src/gui/matrix/message_history.hpp"
#include "../src/gui/matrix/pending_updates.hpp"
#include "../src/gui/matrix/satellite_panel.hpp"
#include "../src/gui/matrix/test_suite_batch.hpp"
#include "../src/gui/matrix/test_suite_failures.hpp"
#include "../src/gui/matrix/tone_scope.hpp"
#include "../src/gui/matrix/waterfall.hpp"
#include "../src/gui/record_interactions.hpp"
#include "../src/gui/theme.hpp"
#include "../src/matrix/observation.hpp"
#include "datapump/execution_resources.hpp"
#include "datapump/clock_sync.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/tuning.hpp"
#include "fixture_keyfile.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <mutex>
#include <numbers>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <vector>

using namespace datapump;
using namespace datapump::gui;

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void provisional_message_history() {
    using namespace matrix;
    matrix_ui::MessageHistory history;
    ui::FieldState signals, detail;
    Receipt receipt;
    const auto receive=[&](Decision decision,std::optional<std::uint16_t> word={}) {
        receipt.decision=decision;
        receipt.payload=word;
        receipt.first_sample=receipt.ordinal*cell_samples;
        history.accept(receipt,signals,detail);
        ++receipt.ordinal;
    };
    receive(Decision::data,0x30f); // Canonical ten-bit word for t.
    check(signals.records.size()==1&&detail.text=="Incoming · 10 bits\nReceived bits: 1100001111",
          "Matrix history did not preserve the first DATA word before a scored quiet slot");
    const auto incoming_id=signals.records.front().id;
    receive(Decision::quiet);
    check(signals.records.size()==1&&signals.records.front().id==incoming_id&&
          signals.records.front().cells.back().text=="Awaiting second quiet · possible text · t"&&
          !history.has_text()&&detail.text=="Awaiting second quiet\nReceived bits: 1100001111",
          "Matrix history did not preview a possible text interpretation after the first quiet slot");
    receive(Decision::complete);
    check(signals.records.size()==1&&signals.records.front().id==incoming_id&&
          signals.records.front().cells.back().text=="Possible text · t"&&
          history.has_text()&&detail.text.starts_with("Possible text\nBits: 1100001111\n"),
          "Confirming Matrix quiet did not close the provisional row with its exact bits");

    receive(Decision::data,0x2a5);
    check(signals.records.size()==2&&detail.text.find("1010100101")!=std::string::npos,
          "Matrix history did not show the exact first raw word");
    history.erase_selected(signals,detail);
    receive(Decision::data,0x2a5);
    receive(Decision::complete);
    check(signals.records.size()==1&&signals.records.front().id==incoming_id,
          "Deleting an incoming Matrix episode did not suppress its remaining words");

    receive(Decision::data,0x2ad); // The final 1101 is an incomplete six-bit token.
    receive(Decision::complete);
    check(signals.records.size()==2&&detail.text.starts_with("Raw bits · 10\nBits: 1010101101\n"),
          "Matrix history did not retain raw bits after malformed compact text");

    const auto filtered=encode_message(MessageKind::text,Bytes{'<','A','>',' '});
    for (const auto word:filtered) receive(Decision::data,word);
    receive(Decision::complete);
    check(signals.records.size()==3&&signals.records.back().cells.back().text=="Possible text · _A_ "&&
          detail.text.starts_with("Possible text\nBits: "),
          "Matrix one-slot text display lost a trailing space or bypassed the received-text filter");

    receive(Decision::data,0x155);
    history.clear(signals,detail);
    check(signals.records.empty() && signals.selected.empty() && detail.text.empty(),
          "Clearing Matrix history did not clear records, selection, and details");
    receive(Decision::data,0x2a5);
    receive(Decision::quiet);
    check(signals.records.empty() && detail.text.empty(),
          "Clearing Matrix history allowed an open episode to reappear before closure");
    receive(Decision::complete);
    check(signals.records.empty(),"Clearing Matrix history published the suppressed episode at closure");
    receive(Decision::data,0x30); // Arbitrary raw bits also decode as a space and t.
    receive(Decision::complete);
    check(signals.records.size()==1&&signals.records.back().cells.back().text=="Possible text ·  t"&&
          detail.text.starts_with("Possible text\nBits: 0000110000\n"),
          "Matrix history lost the exact raw bits or overstated an overlapping text interpretation");

    receive(Decision::data,0x155);
    history.gap(signals,detail);
    receive(Decision::data,0x2a5);
    receive(Decision::complete);
    check(detail.text.find("incomplete · input gap")!=std::string::npos &&
          detail.text.find("01010101011010100101")!=std::string::npos&&
          detail.text.find("Possible text")==std::string::npos,
          "Matrix history lost observed bits around a gap or reported the incomplete episode as decoded");

    receive(Decision::data,0x30f);
    ++receipt.ordinal;
    receive(Decision::complete);
    check(detail.text=="Matrix message not decoded: incomplete · missing ordinal\nReceived bits: 1100001111",
          "Matrix history interpreted compact text after a missing ordinal");

    const Bytes multiline{'@','A','\n','\n','B','i','t','s',':',' ','1','\r','\n',0,0x1b,0xff};
    const auto words=encode_message(MessageKind::text,multiline);
    for(const auto word:words)receive(Decision::data,word);
    receive(Decision::quiet);
    const auto row_id=signals.selected;
    const auto preview="possible text · @A  Bits_ 1_ ___";
    check(!history.has_text()&&detail.text.starts_with("Awaiting second quiet\nReceived bits: ")&&
          signals.records.back().cells.back().text==std::string("Awaiting second quiet · ")+preview&&
          detail.text.find("@A")==std::string::npos,"A provisional message could supply Matrix status lines");
    receive(Decision::complete);
    check(signals.selected==row_id&&signals.records.back().cells.back().text=="Possible text · @A  Bits_ 1_ ___"&&
          detail.text.find("@A")==std::string::npos,"Completed Matrix text leaked into signal details");
    const auto info=detail.text;
    history.toggle_text(signals,detail);
    check(detail.text=="@A\n\nBits_ 1_\n___"&&detail.display_text=="Possible text",
          "Matrix text view changed permitted LF or included trusted detail");
    history.select(signals.records.front().id,signals,detail);
    history.select(row_id,signals,detail);
    check(!history.showing_text()&&detail.display_text.empty()&&detail.text==info,
          "Matrix history selection mixed message bodies and receiver details");
    history.toggle_text(signals,detail);
    history.erase_selected(signals,detail);
    check(!history.has_text()&&detail.text.find("@A")==std::string::npos,"Deleted Matrix message stayed visible");
}

void utc_message_history_reacquires_after_a_gap() {
    using namespace matrix;
    matrix_ui::MessageHistory history;
    ui::FieldState signals, detail;
    Profile profile;
    profile.address_mode=AddressMode::utc;
    const auto step=profile.address_step();
    constexpr std::uint64_t first=1'400'000'000;
    const auto receive=[&](Decision decision,std::uint64_t ordinal,
                           std::optional<std::uint16_t> word={},bool acquired=false) {
        Receipt receipt;
        receipt.decision=decision;
        receipt.ordinal=ordinal;
        receipt.address_step=step;
        receipt.address_mode=AddressMode::utc;
        receipt.acquired=acquired;
        receipt.payload=word;
        receipt.first_sample=(ordinal-first)*profile.block_samples();
        history.accept(receipt,signals,detail);
    };
    receive(Decision::data,first,0x155,true);
    receive(Decision::data,first+step,0x2a5);
    check(signals.records.size()==1&&detail.text=="Incoming · 20 bits\nReceived bits: 01010101011010100101",
          "Matrix history interpreted the UTC word stride as missing DATA");
    const auto interrupted_id=signals.records.front().id;
    receive(Decision::uncertain,first+2*step);

    // The unrelated reception has a gap in UTC word addresses.
    const auto later=first+4*step+1;
    receive(Decision::data,later,0x30f,true);
    receive(Decision::complete,later+step);
    check(signals.records.size()==2&&signals.records.back().cells.back().text=="Possible text · t"&&
          detail.text.starts_with("Possible text\nBits: 1100001111\nUTC addresses "),
          "Matrix did not publish the independently acquired message and its physical closure");
    history.select(interrupted_id,signals,detail);
    check(detail.text=="Matrix message not decoded: incomplete · input gap\nReceived bits: 01010101011010100101",
          "Matrix discarded or misinterpreted the interrupted reception on reacquisition");
    const auto interrupted_anchor=history.latest_data(interrupted_id);
    check(interrupted_anchor&&interrupted_anchor->ordinal==first+step,
          "Matrix changed the interrupted message's scope anchor on reacquisition");

    history.follow_latest(signals,detail);
    const auto contiguous=later+3*step;
    receive(Decision::data,contiguous,0x155,true);
    receive(Decision::uncertain,contiguous+step);
    receive(Decision::data,contiguous+step,0x2a5,true);
    receive(Decision::complete,contiguous+2*step);
    check(signals.records.size()==3&&
          detail.text=="Matrix message not decoded: incomplete · input gap\nReceived bits: 01010101011010100101",
          "Matrix turned reacquisition at the next scheduled word into an independent message");

    receive(Decision::data,contiguous+4*step,0x30f,true);
    history.gap(signals,detail);
    history.reset_pending(signals,detail);
    check(signals.records.size()==4&&
          detail.text=="Matrix message not decoded: incomplete · input gap\nReceived bits: 1100001111",
          "Restarting Matrix capture discarded its already observed incomplete DATA");
}

void interrupted_satellite_history() {
    using namespace matrix;
    using History=matrix_ui::MessageHistory;
    History history;
    ui::FieldState signals,detail;
    history.set_capture_key(Crypto::amateur(),satellite_quiet_slots);
    std::uint64_t generation=1,ordinal=878279066;
    const auto receive=[&](Decision decision,std::optional<std::uint16_t> word={},
                           std::uint64_t missing=0,bool pass_end=false,bool no_room=false) {
        Receipt receipt;
        receipt.address_mode=AddressMode::utc;
        receipt.address_step=140;
        receipt.ordinal=ordinal;
        receipt.decision=decision;
        receipt.payload=word;
        receipt.acquired=decision==Decision::data;
        receipt.missing_suffix_samples=missing;
        receipt.satellite_pass_end=pass_end;
        receipt.satellite_pass_no_room=no_room;
        receipt.scored_through=receipt.word_end_sample=2'293'760-missing;
        // Exercise the lightweight record retained when the scope rolls off.
        history.accept(History::Observation(receipt),signals,detail,generation,8000);
        ordinal+=receipt.address_step;
    };
    const auto interrupted=[&] {
        check(signals.records.size()==1&&
              signals.records.back().cells.back().text=="Interrupted · possible text · ab3pi"&&
              history.showing_text()&&detail.display_text=="Interrupted · possibly partial text"&&
              detail.text=="ab3pi"&&!history.awaiting_completion()&&
              history.take_completion()==History::Completion::none&&
              !signals.records.back().activatable&&history.clipboard_text(signals.selected).empty()&&
              !history.selected_file()&&!history.advance_file_check(signals,detail),
              "Interrupted UTC satellite DATA was lost, hidden, exportable or treated as complete");
    };
    receive(Decision::data,1004,72000);
    interrupted();
    const auto id=signals.selected;
    history.toggle_text(signals,detail);
    check(detail.display_text.empty()&&detail.text.starts_with(
              "Interrupted · incomplete reception\nReceived bits: 1111101100\nMissing DATA tail · 72000 IQ samples")&&
          detail.text.find("ab3pi")==std::string::npos,
          "Interrupted satellite Info lost raw evidence or mixed it with the received text");
    receive(Decision::quiet);
    receive(Decision::data,0x30f);
    receive(Decision::complete);
    check(signals.records.size()==2&&signals.records.front().id==id&&
          signals.records.front().cells.back().text=="Interrupted · possible text · ab3pi"&&
          detail.text.starts_with("Matrix message not decoded: incomplete · input gap\nReceived bits: 1100001111\n")&&
          !history.has_text()&&history.take_completion()==History::Completion::incomplete&&
          history.end_replay(signals,detail,generation),
          "A post-cut fragment joined the interrupted word or became an independent verified message");

    history.reset_history(signals,detail);
    receive(Decision::data,1004);
    check(history.awaiting_completion()&&!history.has_text()&&detail.text.starts_with(
              "Incoming · 10 bits\nReceived bits: 1111101100\nKeep listening"),
          "Pending satellite DATA showed a text interpretation before interruption or quiet");
    check(history.end_replay(signals,detail,generation),"Recording EOF left DATA pending");
    interrupted();
    history.toggle_text(signals,detail);
    check(detail.text.find("Recording stopped before message completion.")!=std::string::npos&&
          !history.end_replay(signals,detail,generation+1),
          "Recording EOF lost its reason or qualified another capture");
    history.reset_history(signals,detail);
    receive(Decision::data,1004);
    history.gap(signals,detail);
    interrupted();
    history.reset_pending(signals,detail);
    interrupted();
    history.clear(signals,detail);
    receive(Decision::data,1004);
    history.reset_pending(signals,detail);
    interrupted();
    history.erase_selected(signals,detail);
    receive(Decision::data,1004);
    ++generation;
    receive(Decision::quiet);
    interrupted();
    receive(Decision::data,0x30f);
    receive(Decision::complete);
    check(signals.records.size()==2&&history.take_completion()==History::Completion::received&&
          history.clipboard_text(signals.selected)=="t"&&!history.showing_text(),
          "A previous satellite capture contaminated an independent normal receipt");

    history.reset_history(signals,detail);
    receive(Decision::data,1004);
    receive(Decision::complete,{},0,true);
    check(history.take_completion()==History::Completion::pass_end&&
          detail.display_text=="Pass ended · possibly partial text"&&detail.text=="ab3pi"&&
          !signals.records.back().activatable&&history.clipboard_text(signals.selected).empty(),
          "Satellite pass-end DATA did not open as qualified, noncopyable text");
    history.toggle_text(signals,detail);
    check(detail.text.starts_with("Possible text\nBits: 1111101100\nUTC addresses ")&&
          detail.text.find("Reception may be partial")!=std::string::npos,
          "Satellite pass-end text did not retain its exact bits and warning in Info");

    history.reset_history(signals,detail);
    receive(Decision::data,1004);
    receive(Decision::quiet);
    // Fail closed if a contradictory native boundary arrives after a
    // scored quiet interval, even if its no-room bit was set.
    receive(Decision::complete,{},0,true,true);
    check(history.take_completion()==History::Completion::pass_end&&
          detail.display_text=="Pass ended · possibly partial text"&&
          history.clipboard_text(signals.selected).empty(),
          "A quiet interval with room for another scheduled word closed a pass-end message");

    history.reset_history(signals,detail);
    receive(Decision::data,1004);
    receive(Decision::complete,{},0,true,true);
    check(history.take_completion()==History::Completion::pass_end_complete&&
          detail.display_text=="Pass ended · message complete"&&detail.text=="ab3pi"&&
          signals.records.back().activatable&&history.clipboard_text(signals.selected)=="ab3pi"&&
          !history.end_replay(signals,detail,generation)&&history.clipboard_text(signals.selected)=="ab3pi",
          "A boundary with no room for another full word did not close and release valid text");
    history.toggle_text(signals,detail);
    check(detail.text.starts_with("Possible text\nBits: 1111101100\nUTC addresses ")&&
          detail.text.find("No full 10-bit interval remained")!=std::string::npos,
          "Boundary-complete Info omitted its inferred completion reason");

    // Only the last visible episode of this recording determines the
    // terminal warning, even if a prior row is complete or incomplete.
    history.reset_history(signals,detail);
    receive(Decision::data,1004);
    receive(Decision::complete);
    receive(Decision::data,1004);
    receive(Decision::uncertain);
    check(history.end_replay(signals,detail,generation)&&signals.records.size()==2&&
          !signals.records.back().activatable&&history.clipboard_text(signals.selected).empty(),
          "Earlier quiet completion masked an uncertain final episode at file end");
    receive(Decision::data,1004);
    receive(Decision::complete);
    check(!history.end_replay(signals,detail,generation)&&signals.records.size()==3&&
          history.clipboard_text(signals.selected)=="ab3pi",
          "Earlier incomplete episode masked later confirmed DATA");

    // A known invalid DATA word retains the receiver integrity failure even
    // when the satellite boundary proves there was no room for continuation.
    history.reset_history(signals,detail);
    receive(Decision::data,0x1004);
    receive(Decision::complete,{},0,true,true);
    check(history.take_completion()==History::Completion::pass_end&&
          !signals.records.back().activatable&&history.clipboard_text(signals.selected).empty()&&
          detail.display_text=="",
          "A pass boundary released invalid DATA as a complete message");

    history.reset_history(signals,detail);
    const auto words=encode_message(MessageKind::text,Bytes{'<','A','>','\n','B'});
    for(std::size_t i=0;i<words.size();++i)receive(Decision::data,words[i],i+1==words.size()?8:0);
    check(detail.text=="_A_\nB"&&signals.records.back().cells.back().text=="Interrupted · possible text · _A_ B",
          "Interrupted satellite text bypassed the restricted body or one-line preview filter");
    history.reset_history(signals,detail);
    receive(Decision::data,0x2ad,8);
    check(!history.has_text()&&detail.text.starts_with("Interrupted · incomplete reception\nReceived bits: 1010101101"),
          "Malformed interrupted satellite text lost its raw evidence or gained a text view");
    for(bool erase:{false,true}) {
        history.reset_history(signals,detail);
        receive(Decision::data,1004);
        if(erase)history.erase_selected(signals,detail);
        else history.clear(signals,detail);
        receive(Decision::data,0x30f,8);
        history.gap(signals,detail);
        history.reset_pending(signals,detail);
        check(signals.records.empty()&&detail.text.empty()&&!history.has_text(),
              "An interruption resurrected a deliberately removed satellite episode");
    }
}

void received_data_duration() {
    using namespace matrix;
    matrix_ui::MessageHistory history;
    ui::FieldState signals, detail;
    constexpr std::uint64_t rate=8000, first=3120, word=68'485'120; // 0.39 s arrival, 8560.64 s word.
    Receipt receipt;
    receipt.address_mode=AddressMode::utc;
    receipt.ordinal=877662969;
    receipt.address_step=4180;
    receipt.payload=0x30f;
    receipt.detector.resize(1);
    const auto receive=[&](Decision decision,std::uint64_t begin,std::uint64_t end) {
        receipt.decision=decision;
        receipt.first_sample=begin;
        receipt.word_end_sample=end;
        receipt.score_first_sample=begin-16;
        receipt.scored_through=end+2*rate;
        receipt.scope_first_sample=begin;
        receipt.scope_sample_count=rate;
        history.accept(receipt,signals,detail,1,rate);
        receipt.ordinal+=receipt.address_step;
    };
    receive(Decision::data,first,first+word);
    check(signals.records.front().cells[1].text=="2.38 h",
          "Incoming Matrix duration used the arrival time, search support or scope excerpt");
    receive(Decision::data,first+word,first+2*word);
    receive(Decision::data,first+2*word,first+3*word);
    const auto id=signals.records.front().id;
    receive(Decision::quiet,first+3*word,first+4*word);
    receive(Decision::complete,first+4*word,first+5*word);
    check(signals.records.size()==1&&signals.records.front().cells[1].text=="7.13 h"&&
          detail.text.find("DATA duration ~25681.920 s · start 0.390 s")!=std::string::npos,
          "Matrix used UTC stride, capture offset or closing quiet in the received DATA duration");
    const auto later=first+6*word;
    receive(Decision::data,later,later+4000);
    receive(Decision::data,later+4200,later+8280);
    receive(Decision::complete,later+8280,later+12280);
    check(detail.text.find("DATA duration ~1.035 s")!=std::string::npos,
          "Matrix lost the interval between fitted variable-length DATA words");
    history.select(id,signals,detail);
    check(detail.text.find("25681.920 s")!=std::string::npos,
          "Matrix changed a completed duration while navigating history");
}

void fast_waveform_history_and_axes() {
    using namespace matrix;
    Profile profile;
    profile.copies=1;
    profile.waveform=Waveform::fast_62;
    profile.address_mode=AddressMode::utc;
    check(profile.address_step()==1,"Matrix fast history fixture did not use a single UTC tick per word");
    matrix_ui::MessageHistory history;
    ui::FieldState signals, detail;
    Receipt receipt;
    receipt.decision=Decision::data;
    receipt.payload=0x30f;
    receipt.ordinal=1;
    receipt.first_sample=3*profile.block_samples();
    receipt.word_end_sample=receipt.first_sample+profile.block_samples();
    receipt.address_step=profile.address_step();
    receipt.address_mode=AddressMode::utc;
    history.accept(receipt,signals,detail,1,profile.iq_rate());
    receipt.decision=Decision::complete;
    receipt.ordinal+=profile.address_step();
    history.accept(receipt,signals,detail,1,profile.iq_rate());
    check(detail.text.find("UTC addresses 1")!=std::string::npos,
          "Matrix treated a one-tick UTC episode as legacy ordinal reception");
    receipt.decision=Decision::data;
    history.accept(receipt,signals,detail,2);
    check(signals.records.size()==2&&signals.records.front().cells[1].text=="0.51 s"&&
          signals.records.back().cells[1].text=="5.12 s",
          "Matrix history converted earlier records with the later capture rate");

    profile.waveform=Waveform::wide_125;
    matrix_ui::Waterfall waterfall;
    waterfall.configure_profile(profile);
    check(waterfall.band_caption().find("550.0–2425.0 Hz")!=std::string::npos&&
          waterfall.scope_timebase().frequency_hz()==250.,
          "Matrix sparse 125 Hz profile did not use its physical audio band and scope downmix");
}

BitmapImage paint_waterfall(const matrix_ui::Waterfall& waterfall, unsigned width, unsigned height) {
    BitmapImage image(width,height);
    waterfall.source().paint(full_bitmap_request(width,height,false,true),
        [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
    return image;
}

std::array<unsigned char,3> waterfall_pixel(const BitmapImage& image, unsigned x, unsigned y) {
    const auto offset=3*(y*image.width()+x);
    const auto& pixels=image.pixels();
    return {pixels[offset],pixels[offset+1],pixels[offset+2]};
}

void wide_if_waterfall_shows_both_carrier_edges() {
    using namespace matrix;
    using namespace matrix_ui;
    Profile profile{.copies=1,.cells_per_tone=96,.nominal_shift_hz=wide_offset_nominal_shift_hz,
        .position_pool=PositionPool::hf_wide_offset,.waveform=Waveform::mid_15,.wide_if_capture=true};
    Waterfall waterfall;
    waterfall.configure_profile(profile);
    waterfall.set_view(WaterfallView::fft_power);
    CaptureRow row;
    row.power_db.fill(-80.f);
    row.wide_power_db.assign(cell_samples,-80.f);
    constexpr int edge=192;
    row.wide_power_db[cell_samples/2-edge]=-6.f;
    row.wide_power_db[cell_samples/2+edge]=-9.f;
    waterfall.push_live(std::move(row));

    constexpr unsigned radius=224,width=2*radius+1,height=128;
    const auto image=paint_waterfall(waterfall,width,height);
    for(const auto x:{radius-edge,radius+edge})
        check(waterfall_pixel(image,x,height-1)[0]>waterfall_pixel(image,x+1,height-1)[0],
              "Wide IF FFT did not plot a tone beyond the legacy keyed grid");
    check(waterfall.band_caption().starts_with("1000.0–8000.0 Hz audio · tune 4500 Hz")&&
          waterfall.scope_caption().find("I/Q baseband ±3500 Hz · audio tune 4500 Hz")!=std::string::npos&&
          waterfall.inspector_text().find("peak -6.0 dBFS")!=std::string::npos,
          "Wide IF capture captions did not describe the real receive band and measured peak");
    waterfall.set_view(WaterfallView::evidence);
    check(waterfall.band_caption().starts_with("4250.0–4734.4 Hz audio · corrected detector grid"),
          "Wide IF expanded the keyed detector grid when displaying raw FFT capture");
}

void matrix_waterfall_includes_measured_carriers() {
    using namespace matrix;
    using namespace matrix_ui;
    for (const auto waveform : {Waveform::standard, Waveform::mid_15_62}) {
        Profile profile;
        profile.waveform=waveform;
        profile.position_pool=PositionPool::hf_guarded_128;
        const auto carriers=carrier_frequencies(profile);
        const auto center=profile.transmit_audio_center_hz();
        CaptureRow row;
        for (std::size_t i=0;i<row.iq.size();++i) {
            std::complex<double> sample{};
            for (const auto frequency:{carriers.low_hz,carriers.high_hz,carriers.auxiliary_hz})
                sample+=std::polar(.1,2*std::numbers::pi*(frequency-center)*i/profile.iq_rate_hz());
            row.iq[i]=Sample(sample);
        }
        modem::detail::search_fft::FloatPlan plan(cell_samples);
        datapump::matrix::detail::measure_capture_row(row,plan);
        check(row.wide_power_db.size()==cell_samples&&
              std::equal(row.power_db.begin(),row.power_db.end(),
                         row.wide_power_db.begin()+cell_samples/2+first_bin),
              "Matrix capture lost its full FFT or changed the DATA-grid indexing");
        for (const auto view:{WaterfallView::fft_power,WaterfallView::receive_spectrum}) {
            Waterfall waterfall;
            waterfall.configure_profile(profile);
            waterfall.set_carrier_band_visible(true);
            waterfall.set_view(view);
            waterfall.push_live(row);
            const auto caption=waterfall.band_caption();
            const auto split=caption.find("–");
            check(split!=std::string::npos,"Matrix capture omitted frequency limits");
            const auto low=std::stod(caption.substr(0,split));
            const auto high=std::stod(caption.substr(split+std::string("–").size()));
            constexpr unsigned width=900,height=8;
            const auto image=paint_waterfall(waterfall,width,height);
            for (const auto frequency:{carriers.low_hz,carriers.high_hz,carriers.auxiliary_hz}) {
                check(low<frequency&&frequency<high,"Matrix waterfall clipped a carrier frequency");
                const auto x=static_cast<unsigned>((frequency-low)/(high-low)*width);
                const auto peak=waterfall_pixel(image,x,height-1)[0];
                check(peak>waterfall_pixel(image,(x+width/2)%width,height-1)[0],
                      "Matrix waterfall did not render a measured carrier at its frequency");
            }
        }
    }
}

void matrix_carriers_do_not_change_data_contrast() {
    using namespace matrix;
    using namespace matrix_ui;
    Profile profile;
    profile.waveform=Waveform::mid_15_62;
    profile.position_pool=PositionPool::hf_guarded_128;
    const auto carriers=carrier_frequencies(profile);
    const auto center=profile.transmit_audio_center_hz();
    const auto bin=[&](double hz) {
        return cell_samples/2+static_cast<int>(std::lround((hz-center)/profile.bin_spacing_hz()));
    };
    const auto data_hz=center+profile.position_hz(profile.position_begin()+3*profile.position_stride());
    constexpr unsigned width=900,height=4;
    const auto render=[&](bool bright, WaterfallView view, bool replay, bool averaged) {
        CaptureRow row;
        row.power_db.fill(-90.f);
        row.wide_power_db.assign(cell_samples,-90.f);
        row.wide_power_db[bin(data_hz)]=-80.f;
        row.power_db[bin(data_hz)-cell_samples/2-first_bin]=-80.f;
        if (bright) {
            row.wide_power_db[bin(carriers.low_hz)]=-10.f;
            row.wide_power_db[bin(carriers.high_hz)]=-10.f;
            const auto side=static_cast<int>(std::floor(125./profile.bin_spacing_hz()));
            for(int delta=-side;delta<=side;++delta)
                row.wide_power_db[bin(carriers.auxiliary_hz)+delta]=-10.f;
        }
        if (replay) row.noise_reference_db=-90.f;
        if (averaged) {
            auto summary=std::make_shared<AveragedCaptureSpectrum>();
            summary->fft_samples=cell_samples;
            summary->looks=1;
            summary->noise_reference_db=-90.f;
            summary->power_db=row.wide_power_db;
            row.averaged_spectrum=std::move(summary);
        }
        Waterfall waterfall;
        waterfall.configure_profile(profile,0.,averaged);
        waterfall.set_carrier_band_visible(true);
        waterfall.set_view(view);
        const auto capture=std::make_shared<const CaptureRow>(std::move(row));
        if(replay) {
            const std::array captures{capture};
            waterfall.begin_replay(captures);
        }
        waterfall.push_live(capture);
        if(replay)waterfall.set_replay_position(cell_samples);
        const auto caption=waterfall.band_caption();
        const auto split=caption.find("–");
        const auto low=std::stod(caption.substr(0,split));
        const auto high=std::stod(caption.substr(split+std::string("–").size()));
        const auto x=static_cast<unsigned>((data_hz-low)/(high-low)*width);
        const auto y=height-1;
        const auto image=paint_waterfall(waterfall,width,height);
        return std::tuple{waterfall_pixel(image,x,y),waterfall_pixel(image,x+12,y),caption};
    };
    for(const auto view:{WaterfallView::receive_spectrum,WaterfallView::fft_power}) {
        for(const bool replay:{false,true}) {
            for(const bool averaged:{false,true}) {
                if(averaged&&(view!=WaterfallView::receive_spectrum||!replay))continue;
                const auto [base_data,base_noise,base_caption]=render(false,view,replay,averaged);
                const auto [data,noise,caption]=render(true,view,replay,averaged);
                check(data==base_data&&noise==base_noise&&caption==base_caption,
                      "Matrix bright carriers changed DATA or background display contrast");
            }
        }
    }
}

void matrix_waterfall_carrier_band_visibility() {
    using namespace matrix;
    using namespace matrix_ui;
    Profile profile;
    profile.waveform=Waveform::mid_15_62;
    profile.position_pool=PositionPool::hf_guarded_128;
    for(const auto view:{WaterfallView::fft_power,WaterfallView::receive_spectrum}) {
        for(const bool replay:{false,true}) {
            Waterfall waterfall;
            waterfall.configure_profile(profile,0.,replay);
            waterfall.set_view(view);
            const auto narrow=waterfall.band_caption();
            const auto split=narrow.find("–");
            check(split!=std::string::npos,"Missing DATA band limits");
            const auto low=std::stod(narrow.substr(0,split));
            const auto high=std::stod(narrow.substr(split+std::string("–").size()));
            const auto expected_low=profile.transmit_audio_center_hz()+profile.position_hz(profile.position_begin());
            const auto expected_high=expected_low+(profile.position_extent()-1)*profile.bin_spacing_hz();
            check(std::abs(low-expected_low)<.1&&std::abs(high-expected_high)<.1,
                  "Disabled carrier expanded the DATA band");
            waterfall.set_carrier_band_visible(true);
            check(waterfall.band_caption()!=narrow,"Enabled carrier did not expand the display band");
            waterfall.set_carrier_band_visible(false);
            check(waterfall.band_caption()==narrow,"Disabling carrier did not restore the DATA band");
            waterfall.set_position_range(150,20);
            const auto explicit_range=waterfall.band_caption();
            waterfall.set_carrier_band_visible(true);
            check(waterfall.band_caption()==explicit_range,"Carrier expanded an explicit position range");
        }
    }
    {
        auto special=profile;
        // Wide IF has its own physical capture geometry.
        special.wide_if_capture=true;
        Waterfall waterfall;
        waterfall.configure_profile(special);
        waterfall.set_view(WaterfallView::fft_power);
        const auto caption=waterfall.band_caption();
        waterfall.set_carrier_band_visible(true);
        check(waterfall.band_caption()==caption,"Carrier changed the wide IF capture band");
    }
    auto sub9=profile;
    sub9.wide_if_capture=false;
    sub9.waveform=Waveform::sub9;
    Waterfall waterfall;
    waterfall.configure_profile(sub9);
    waterfall.set_view(WaterfallView::fft_power);
    const auto caption=waterfall.band_caption();
    waterfall.set_carrier_band_visible(true);
    check(waterfall.band_caption()==caption,"Carrier changed the Sub9 capture band");
}

void guarded_waterfall_marks_received_tone() {
    using namespace matrix;
    using namespace matrix_ui;
    Profile profile;
    profile.position_pool=PositionPool::hf_guarded_128;
    const auto begin=profile.position_begin();
    const auto width=static_cast<unsigned>(profile.position_count());
    constexpr unsigned tone=32,height=6;
    constexpr std::array<unsigned char,3> amber{216,191,112};
    auto plain=std::make_shared<Receipt>();
    plain->decision=Decision::data;
    plain->detector.resize(1);
    auto& power=plain->detector.front().power_db;
    power.fill(-12.f);
    power[begin+tone]=12.f;
    power[begin]=18.f;
    auto marked=std::make_shared<Receipt>(*plain);
    marked->detector.front().position=static_cast<int>(begin+tone);

    Waterfall unmarked, waterfall;
    for(auto* view:{&unmarked,&waterfall}) view->set_position_range(begin,width);
    unmarked.push(plain);
    waterfall.push(marked);
    const auto reference=paint_waterfall(unmarked,width,height);
    const auto bracket=paint_waterfall(waterfall,width,height);
    unsigned legs=0;
    for(unsigned y=0;y<height;++y) {
        for(unsigned x=0;x<width;++x) {
            const auto pixel=waterfall_pixel(bracket,x,y);
            if(pixel==waterfall_pixel(reference,x,y))continue;
            check((x==tone-1||x==tone+1)&&pixel==amber,
                  "Matrix waterfall marker filled a tone or painted beyond its adjacent pixels");
            ++legs;
        }
    }
    check(legs==6,"Matrix waterfall did not draw two short amber legs around the detected tone");

    waterfall.select_row(0);
    const auto selected=paint_waterfall(waterfall,width,height);
    for(unsigned y=0;y<height;++y)
        check(waterfall_pixel(selected,tone,y)==waterfall_pixel(reference,tone,y),
              "Selecting a historical Matrix tone hid its amplitude");

    auto skipped=std::make_shared<Receipt>(*marked);
    ++skipped->detector.front().position;
    Waterfall narrow;
    narrow.set_position_range(begin,width);
    narrow.push(skipped);
    check(paint_waterfall(narrow,width/2,height).pixels()==paint_waterfall(unmarked,width/2,height).pixels(),
          "Matrix waterfall marked a neighboring bin when the tone was not sampled");

    auto edge_tone=std::make_shared<Receipt>(*marked);
    edge_tone->detector.front().position=static_cast<int>(begin);
    Waterfall edge;
    edge.set_position_range(begin,width);
    edge.push(edge_tone);
    edge.select_row(0);
    const auto at_edge=paint_waterfall(edge,width,height);
    unsigned edge_leg=0;
    for(unsigned y=0;y<height;++y) {
        check(waterfall_pixel(at_edge,0,y)==std::array<unsigned char,3>{255,255,255},
              "Matrix waterfall hid a tone at the edge of its frequency grid");
        edge_leg+=waterfall_pixel(at_edge,1,y)==amber;
    }
    check(edge_leg==3,"Matrix waterfall did not preserve the visible bracket leg at the band edge");
}

void waterfall_palette_preserves_fixed_power_scales() {
    using namespace matrix;
    using namespace matrix_ui;
    constexpr unsigned width=grid_positions, sample_bin=21, height=128;
    const auto luminance=[](const auto& rgb) {return 77*rgb[0]+150*rgb[1]+29*rgb[2];};
    const auto check_ramp=[&](const BitmapImage& image,unsigned y) {
        const auto weak=waterfall_pixel(image,sample_bin,y);
        const auto middle=waterfall_pixel(image,sample_bin+1,y);
        const auto strong=waterfall_pixel(image,sample_bin+2,y);
        const auto saturated=waterfall_pixel(image,sample_bin+3,y);
        check(weak[2]>weak[0]&&luminance(weak)<luminance(middle)&&luminance(middle)<luminance(strong)&&
              strong==saturated&&strong==std::array<unsigned char,3>{255,255,255},
              "Matrix waterfall intensity did not progress from dim blue to saturated white");
    };

    auto receipt=std::make_shared<Receipt>();
    receipt->decision=Decision::data;
    receipt->detector.resize(1);
    auto& power=receipt->detector.front().power_db;
    power.fill(-12.f);
    power[sample_bin+1]=3.f;
    power[sample_bin+2]=18.f;
    power[sample_bin+3]=24.f;
    Waterfall replay;
    replay.push(receipt);
    check_ramp(paint_waterfall(replay,width,height),height-1);

    CaptureRow capture;
    capture.power_db.fill(-100.f);
    capture.power_db[sample_bin+1]=-60.f;
    capture.power_db[sample_bin+2]=-20.f;
    capture.power_db[sample_bin+3]=-14.f;
    Waterfall capture_view;
    capture_view.set_view(WaterfallView::fft_power);
    capture_view.push_live(capture);
    const auto fft=paint_waterfall(capture_view,width,height);
    check_ramp(fft,height-1);
    auto scored=std::make_shared<Receipt>(*receipt);
    scored->detector.front().position=sample_bin+2;
    capture_view.push(scored);
    const auto with_marker=paint_waterfall(capture_view,width,height);
    check(with_marker.pixels()!=fft.pixels()&&
          waterfall_pixel(fft,sample_bin+2,height-1)==waterfall_pixel(with_marker,sample_bin+2,height-1),
          "Matrix live scoring covered the captured FFT peak with its tone marker");
    capture_view.set_zoom(capture_view.maximum_zoom());
    capture_view.select_row(0);
    const auto zoomed=paint_waterfall(capture_view,width,height);
    check(waterfall_pixel(fft,sample_bin+2,height-1)==waterfall_pixel(zoomed,sample_bin+2,height-1),
          "Matrix zoom or selection hid the saturated received tone");
}

void long_waterfall_scale_keeps_weak_tone_visible() {
    using namespace matrix;
    using namespace matrix_ui;
    const Profile profile{.copies=1,.cells_per_tone=416,.nominal_shift_hz=wide_offset_nominal_shift_hz,
        .position_pool=PositionPool::hf_full_rolling,.waveform=Waveform::mid_15};
    constexpr unsigned quiet=21,tone=23,half_db=25,three_db=26,height=128;
    constexpr std::array<unsigned char,3> amber{216,191,112},white{255,255,255};
    const auto begin=profile.position_begin();
    const auto width=static_cast<unsigned>(profile.position_extent());
    auto plain=std::make_shared<Receipt>();
    plain->decision=Decision::data;
    plain->scored_through=profile.block_samples();
    plain->detector.resize(1);
    auto& power=plain->detector.front().power_db;
    power.fill(0.f);
    power[begin+tone]=.216f;
    power[begin+half_db]=.5f;
    power[begin+three_db]=3.f;
    auto marked=std::make_shared<Receipt>(*plain);
    marked->detector.front().position=static_cast<int>(begin+tone);

    Waterfall unmarked, waterfall;
    for(auto* view:{&unmarked,&waterfall}) {
        view->configure_profile(profile);
        CaptureRow snapshot;
        snapshot.first_sample=profile.block_samples()-cell_samples;
        snapshot.snapshot_step_samples=16*cell_samples;
        view->push_live(snapshot);
        view->set_replay_position(profile.block_samples());
    }
    check(waterfall.band_caption().find("no detector aperture in view")!=std::string::npos,
          "Matrix pending detector did not keep its corrected plane before scoring");
    unmarked.push(plain);
    waterfall.push(marked);
    const auto base=paint_waterfall(unmarked,width,height);
    const auto annotated=paint_waterfall(waterfall,width,height);
    const auto quiet_pixel=waterfall_pixel(annotated,quiet,height-1);
    const auto weak_pixel=waterfall_pixel(annotated,tone,height-1);
    const auto half_db_pixel=waterfall_pixel(annotated,half_db,height-1);
    check(weak_pixel[2]>weak_pixel[0]&&weak_pixel[2]>=quiet_pixel[2]+10&&half_db_pixel[0]<64&&
          waterfall_pixel(annotated,three_db,height-1)==white,
          "Matrix long detector did not retain visible weak-tone contrast below its new white point");
    unsigned legs=0;
    for(unsigned y=0;y<height;++y) {
        for(unsigned x=0;x<width;++x) {
            const auto pixel=waterfall_pixel(annotated,x,y);
            if(pixel==waterfall_pixel(base,x,y))continue;
            check((x==tone-1||x==tone+1)&&pixel==amber,
                  "Matrix long detector bracket changed a tone's displayed power");
            ++legs;
        }
    }
    check(legs==6,"Matrix long detector omitted the admitted tone's amber brackets");
    const auto caption=waterfall.band_caption();
    check(caption.find("tone-averaged power · -0.5 to +3.0 dB vs normalized background")!=std::string::npos&&
          caption.find("FFT snapshots every")==std::string::npos&&
          waterfall.inspector_text().find("0.22 dB vs normalized background")!=std::string::npos,
          "Matrix detector did not distinguish normalized time-averaged power from FFT snapshots");
}

void receive_spectrum_keeps_noise_scale_and_guarded_frequency_bins() {
    using namespace matrix;
    using namespace matrix_ui;
    const Profile profile{.position_pool=PositionPool::hf_guarded_128};
    constexpr unsigned width=131, height=8, tone=1, neighbor=2;
    constexpr auto cadence=cell_samples;
    constexpr std::array<unsigned char,3> blank{12,16,22};
    Waterfall waterfall;
    waterfall.configure_profile(profile, 12.5, true);
    // These pixel assertions use a fixed DATA crop and its configured guards.
    waterfall.set_position_range(profile.position_begin(),profile.position_extent());
    waterfall.set_view(WaterfallView::receive_spectrum);
    waterfall.set_replay_position(0);
    waterfall.set_zoom(4);

    CaptureRow pending;
    pending.power_db.fill(-20.f);
    waterfall.push_live(std::move(pending));
    waterfall.set_replay_position(cadence);
    check(waterfall_pixel(paint_waterfall(waterfall,width,height),tone,height-1)==blank,
          "Matrix averaged receive spectrum substituted the raw baseline while pending");

    const auto push_average = [&](unsigned first, bool has_tone) {
        CaptureRow capture;
        capture.first_sample = (first + 3) * cadence;
        auto summary = std::make_shared<AveragedCaptureSpectrum>();
        summary->first_sample = first * cadence;
        summary->fft_samples = 2 * cell_samples;
        summary->looks = 2;
        summary->noise_reference_db = -70.f;
        summary->power_db.assign(summary->fft_samples, -70.f);
        const auto first_guarded_bin = cell_samples + 2 * (first_bin + int(profile.position_begin()) - 2);
        // A fine bin between coarser FFT centers, outside the keyed tone span.
        if (has_tone) summary->power_db[first_guarded_bin + 3] += .5f;
        capture.averaged_spectrum = std::move(summary);
        waterfall.push_live(std::move(capture));
    };
    push_average(0,true);
    push_average(4,false);
    waterfall.set_replay_position(8 * cadence);
    const auto before = paint_waterfall(waterfall,width,height);
    check(waterfall_pixel(before,tone,1)[2]>waterfall_pixel(before,neighbor,1)[2]+12&&
          waterfall_pixel(before,neighbor,1)==waterfall_pixel(before,tone,5),
          "Matrix spectrum did not preserve the weak fine-bin tone and a common noise color across buckets");
    const auto caption = waterfall.band_caption();
    check(caption.starts_with("1462.5–2281.2 Hz audio")&&caption.find("3.12 Hz bins")!=std::string::npos&&
          caption.find("dB vs modeled noise")!=std::string::npos&&caption.find("2 × 0.32 s FFTs over 0.64 s")!=std::string::npos,
          "Matrix averaged receive spectrum misreported its guard, actual bin spacing or measured time");

    auto receipt = std::make_shared<Receipt>();
    receipt->decision = Decision::data;
    receipt->detector.resize(1);
    receipt->scored_through = 8 * cadence;
    receipt->detector.front().power_db.fill(18.f);
    waterfall.push(receipt);
    check(paint_waterfall(waterfall,width,height).pixels()==before.pixels()&&waterfall.band_caption()==caption,
          "Matrix score disclosure changed the received spectral baseline or frequency grid");
}

void replay_waterfall_extends_its_scale_for_strong_measured_bins() {
    using namespace matrix;
    using namespace matrix_ui;
    constexpr unsigned width=grid_positions, height=1;
    constexpr unsigned noise_bin=21, leakage_bin=22, strong_bin=23;
    constexpr float noise_db=-100.f;
    Profile profile;
    const auto make_capture=[&](std::uint64_t first_sample, bool leakage, bool strong) {
        auto capture=std::make_shared<CaptureRow>();
        capture->first_sample=first_sample;
        capture->noise_reference_db=noise_db;
        capture->power_db.fill(noise_db);
        if(leakage)capture->power_db[leakage_bin]=noise_db+8.f;
        if(strong)capture->power_db[strong_bin]=noise_db+83.f;
        return std::shared_ptr<const CaptureRow>(std::move(capture));
    };
    const auto quiet=make_capture(0,false,false);
    const auto leakage=make_capture(cell_samples,true,false);
    const auto strong=make_capture(2*cell_samples,false,true);
    const std::array<std::shared_ptr<const CaptureRow>,3> captures{quiet,leakage,strong};

    Waterfall baseline;
    baseline.configure_profile(profile);
    baseline.set_position_range(profile.position_begin(),profile.position_extent());
    baseline.set_view(WaterfallView::receive_spectrum);
    baseline.begin_replay(std::span{captures}.first(1));
    baseline.push_live(quiet);
    baseline.set_replay_position(cell_samples);
    const auto baseline_image=paint_waterfall(baseline,width,height);

    Waterfall replay;
    replay.configure_profile(profile);
    replay.set_position_range(profile.position_begin(),profile.position_extent());
    replay.set_view(WaterfallView::receive_spectrum);
    replay.begin_replay(captures);
    for(const auto& capture:captures)replay.push_live(capture);
    replay.set_replay_position(3*cell_samples);
    const auto receive_image=paint_waterfall(replay,width,height);
    const auto noise_pixel=waterfall_pixel(receive_image,noise_bin,0);
    const auto leakage_pixel=waterfall_pixel(receive_image,leakage_bin,0);
    const auto strong_pixel=waterfall_pixel(receive_image,strong_bin,0);
    const auto luminance=[](const auto& rgb) {return 77*rgb[0]+150*rgb[1]+29*rgb[2];};
    check(noise_pixel==waterfall_pixel(baseline_image,noise_bin,0)&&
          luminance(noise_pixel)<luminance(leakage_pixel)&&
          luminance(leakage_pixel)<luminance(strong_pixel),
          "Matrix replay scale changed its noise color or failed to separate leakage from strong bins");
    const auto receive_caption=replay.band_caption();
    check(receive_caption.find("6.25 Hz bins")!=std::string::npos&&
          receive_caption.find("-3 to +84 dB vs modeled noise")!=std::string::npos&&
          receive_caption.find("20.48 s window")!=std::string::npos,
          "Matrix strong replay caption omitted its measured bin spacing, fixed range, or physical duration");

    replay.select_row(1);
    check(replay.band_caption().find("-3 to +84 dB vs modeled noise")!=std::string::npos,
          "Matrix replay scroll selection changed the waterfall scale derived from the whole capture");
    replay.set_follow(true);
    replay.set_view(WaterfallView::fft_power);
    const auto fft_image=paint_waterfall(replay,width,height);
    check(waterfall_pixel(fft_image,strong_bin,0)[2]>waterfall_pixel(fft_image,noise_bin,0)[2]&&
          replay.band_caption().find("-12 to +84 dB vs modeled noise")!=std::string::npos,
          "Matrix captured FFT did not share the strong replay ceiling");

    replay.begin_replay(std::span{captures}.first(1));
    replay.set_follow(true);
    replay.set_view(WaterfallView::receive_spectrum);
    replay.push_live(quiet);
    replay.set_replay_position(cell_samples);
    check(replay.band_caption().find("-3 to +9 dB vs modeled noise")!=std::string::npos&&
          replay.band_caption().find("+84 dB") == std::string::npos,
          "Matrix weak replay retained the previous strong replay's waterfall ceiling");
}

void live_waterfall_adapts_high_contrast_without_recoloring_history() {
    using namespace matrix;
    using namespace matrix_ui;
    constexpr unsigned width=grid_positions, height=128;
    constexpr unsigned noise_bin=80, leakage_bin=20, strong_bin=60;
    constexpr float floor_db=-40.f;
    const auto make_capture=[&](std::uint64_t first_sample, bool many_leaks, bool strong,
                                bool gap=false) {
        CaptureRow capture;
        capture.first_sample=first_sample;
        capture.gap_before=gap;
        capture.power_db.fill(floor_db);
        if(many_leaks)for(unsigned bin=0;bin<50;++bin)capture.power_db[bin]=floor_db+12.f;
        if(strong)capture.power_db[strong_bin]=floor_db+30.f;
        return capture;
    };
    const auto luminance=[](const auto& rgb) {return 77*rgb[0]+150*rgb[1]+29*rgb[2];};

    Waterfall waterfall;
    waterfall.set_view(WaterfallView::receive_spectrum);
    waterfall.push_live(make_capture(0,false,false));
    waterfall.select_row(0);
    const auto old_row=paint_waterfall(waterfall,width,height);
    waterfall.push_live(make_capture(cell_samples,true,true));
    check(paint_waterfall(waterfall,width,height).pixels()==old_row.pixels(),
          "Matrix live contrast update recolored a historical row while it was selected");
    waterfall.set_follow(true);
    const auto live_caption=waterfall.band_caption();
    const auto live_image=paint_waterfall(waterfall,width,height);
    const auto noise=luminance(waterfall_pixel(live_image,noise_bin,height-1));
    const auto leakage=luminance(waterfall_pixel(live_image,leakage_bin,height-1));
    const auto strong=luminance(waterfall_pixel(live_image,strong_bin,height-1));
    check(live_caption.find("dB vs estimated noise")!=std::string::npos&&
          live_caption.find("adaptive highs")!=std::string::npos&&noise<leakage&&leakage<strong,
          "Matrix live adaptive scale did not expose broad leakage and strong bins above the unchanged floor");

    Waterfall isolated;
    isolated.set_view(WaterfallView::receive_spectrum);
    isolated.push_live(make_capture(0,false,false));
    isolated.push_live(make_capture(cell_samples,false,true));
    check(isolated.band_caption().find("-3 to +9 dB vs estimated noise")!=std::string::npos&&
          isolated.band_caption().find("adaptive highs")==std::string::npos,
          "Matrix live waterfall expanded its scale for one isolated strong line");

    for(unsigned row=2;row<12;++row)
        waterfall.push_live(make_capture(row*cell_samples,false,false));
    check(waterfall.band_caption().find("-3 to +9 dB vs estimated noise")!=std::string::npos&&
          waterfall.band_caption().find("adaptive highs")==std::string::npos,
          "Matrix live waterfall did not release its high-end expansion during sustained quiet input");

    Waterfall discontinuous;
    discontinuous.set_view(WaterfallView::receive_spectrum);
    discontinuous.push_live(make_capture(0,false,false));
    discontinuous.push_live(make_capture(cell_samples,true,true));
    check(discontinuous.band_caption().find("adaptive highs")!=std::string::npos,
          "Matrix live fixture did not first establish adaptive headroom");
    discontinuous.push_live(make_capture(2*cell_samples,false,false,true));
    check(discontinuous.band_caption().find("-3 to +9 dB vs estimated noise")!=std::string::npos&&
          discontinuous.band_caption().find("adaptive highs")==std::string::npos,
          "Matrix input gap did not reset its live adaptive waterfall scale");
}

void long_live_waterfall_averages_weak_tones_in_linear_power() {
    using namespace matrix;
    using namespace matrix_ui;
    constexpr unsigned width=grid_positions, height=1;
    constexpr unsigned noise_bin=80, tone_bin=21;
    constexpr float background_db=-100.f;
    Profile profile;
    profile.cells_per_tone=400;
    Waterfall waterfall;
    waterfall.configure_profile(profile);
    waterfall.set_position_range(profile.position_begin(),profile.position_extent());
    waterfall.set_view(WaterfallView::receive_spectrum);
    const auto capture=[&](std::uint64_t index, bool tone=false, bool broadband=false, bool gap=false) {
        CaptureRow row;
        row.first_sample=index*cell_samples;
        row.gap_before=gap;
        row.power_db.fill(background_db);
        if(tone)row.power_db[tone_bin]=background_db+6.f;
        if(broadband)row.power_db.fill(background_db+30.f);
        return row;
    };
    for(std::uint64_t index=0;index<100;++index)
        waterfall.push_live(capture(index,index%2==0));
    waterfall.set_zoom(waterfall.maximum_zoom());
    waterfall.select_row(0);
    const auto averaged_caption=waterfall.band_caption();
    const auto averaged=paint_waterfall(waterfall,width,height);
    check(averaged_caption.find("100 recent FFTs")!=std::string::npos&&
          waterfall_pixel(averaged,tone_bin,0)[2]>waterfall_pixel(averaged,noise_bin,0)[2],
          "Matrix long-tone live spectrum did not average alternating weak-bin evidence over 100 FFTs");

    waterfall.set_view(WaterfallView::fft_power);
    const auto raw=paint_waterfall(waterfall,width,height);
    check(waterfall_pixel(raw,tone_bin,0)==waterfall_pixel(raw,noise_bin,0),
          "Matrix captured FFT did not retain the latest quiet frame while receive spectrum averaged history");

    waterfall.set_view(WaterfallView::receive_spectrum);
    waterfall.set_follow(true);
    for(std::uint64_t index=100;index<200;++index)waterfall.push_live(capture(index));
    waterfall.select_row(0);
    const auto quiet_history=paint_waterfall(waterfall,width,height);
    check(waterfall.band_caption().find("100 recent FFTs")!=std::string::npos&&
          waterfall_pixel(quiet_history,tone_bin,0)==waterfall_pixel(quiet_history,noise_bin,0),
          "Matrix live average retained an old tone after a full 100-frame quiet eviction");

    waterfall.set_follow(true);
    waterfall.push_live(capture(200,false,true));
    check(waterfall.band_caption().find("recent FFTs")==std::string::npos,
          "Matrix strong broadband input did not reset the weak-tone spectrum average");
    waterfall.push_live(capture(201,false,false,true));
    check(waterfall.band_caption().find("recent FFTs")==std::string::npos&&
          waterfall.band_caption().find("-3 to +9 dB vs estimated noise")!=std::string::npos,
          "Matrix live input gap did not reset the recent FFT average and narrow single-frame scale");
}

void long_live_waterfall_rebuilds_recent_average_after_scrollback_replacement() {
    using namespace matrix;
    using namespace matrix_ui;
    constexpr unsigned width=grid_positions, height=1;
    constexpr unsigned tone_bin=21, noise_bin=80;
    constexpr float background_db=-100.f;
    Profile profile;
    profile.cells_per_tone=400;
    Waterfall waterfall;
    waterfall.configure_profile(profile);
    waterfall.set_position_range(profile.position_begin(),profile.position_extent());
    waterfall.set_view(WaterfallView::receive_spectrum);
    const auto capture=[&](std::uint64_t index) {
        CaptureRow row;
        row.first_sample=index*cell_samples;
        row.power_db.fill(background_db);
        if(index%2==0)row.power_db[tone_bin]=background_db+6.f;
        return row;
    };
    for(std::uint64_t index=0;index<514;++index)waterfall.push_live(capture(index));
    check(waterfall.history_size()==Waterfall::history_capacity&&
          waterfall.band_caption().find("100 recent FFTs")!=std::string::npos,
          "Matrix long live average did not mature after its raw history rolled");
    waterfall.set_zoom(waterfall.maximum_zoom());
    const auto before_caption=waterfall.band_caption();
    const auto before=paint_waterfall(waterfall,width,height);

    // Replace the second retained cell. Its predecessor still has a 100-look
    // accumulator that includes cells already discarded from raw history.
    waterfall.push_live(capture(3));
    const auto after_caption=waterfall.band_caption();
    const auto after=paint_waterfall(waterfall,width,height);
    check(after_caption==before_caption&&after.pixels()==before.pixels()&&
          waterfall_pixel(after,tone_bin,0)[2]>waterfall_pixel(after,noise_bin,0)[2],
          "Matrix long live average changed at the newest row after replacing an early retained cell");
}

void receive_spectrum_integrates_compressed_time_in_power() {
    using namespace matrix;
    using namespace matrix_ui;
    constexpr unsigned width=grid_positions, height=1, bin=21;
    const auto render = [&](float first, float second) {
        Waterfall waterfall;
        waterfall.set_view(WaterfallView::receive_spectrum);
        waterfall.set_replay_position(0);
        waterfall.set_zoom(6);
        const auto add = [&](unsigned cell, float tone_db) {
            CaptureRow capture;
            capture.first_sample = cell * cell_samples;
            capture.noise_reference_db = -30.f;
            capture.power_db.fill(-30.f);
            capture.power_db[bin] += tone_db;
            waterfall.push_live(std::move(capture));
        };
        add(0,first);
        add(1,second);
        waterfall.set_replay_position(2 * cell_samples);
        return waterfall_pixel(paint_waterfall(waterfall,width,height),bin,0);
    };
    const auto expected = 10.f * std::log10((1.f + std::pow(10.f,.6f)) / 2.f);
    check(render(0,6)==render(expected,expected)&&render(0,6)==render(6,0)&&render(0,6)!=render(3,3),
          "Matrix compressed receive spectrum chose a single FFT or averaged logarithmic amplitudes");
}

void receive_spectrum_maps_full_cell_fft_and_retains_live_floor() {
    using namespace matrix;
    using namespace matrix_ui;
    const Profile profile{.position_pool=PositionPool::hf_guarded_128};
    // Leave room to sample the reset spectrum below the five-pixel gap.
    constexpr unsigned width=128, height=64, tone=21;
    Waterfall replay;
    replay.configure_profile(profile, 0., true);
    replay.set_position_range(profile.position_begin(),profile.position_extent());
    replay.set_view(WaterfallView::receive_spectrum);
    replay.set_replay_position(0);
    replay.set_zoom(7);
    CaptureRow summary_row;
    auto summary = std::make_shared<AveragedCaptureSpectrum>();
    summary->looks = 1;
    summary->fft_samples = cell_samples;
    summary->noise_reference_db = -70.f;
    summary->power_db.assign(cell_samples,-70.f);
    summary->power_db[cell_samples / 2 + first_bin + profile.position_begin() + tone] += 2.f;
    summary_row.averaged_spectrum = std::move(summary);
    replay.push_live(std::move(summary_row));
    replay.set_replay_position(cell_samples);
    const auto raster = paint_waterfall(replay,width,height);
    check(waterfall_pixel(raster,tone,height-1)[2]>waterfall_pixel(raster,tone+1,height-1)[2]+30,
          "Matrix averaged 512-point FFT used a cropped grid as the full capture array");

    Waterfall live;
    live.configure_profile(profile);
    live.set_position_range(profile.position_begin(),profile.position_extent());
    live.set_view(WaterfallView::receive_spectrum);
    live.set_zoom(7);
    const auto add_live = [&](unsigned cell, float floor) {
        CaptureRow capture;
        capture.first_sample = cell * cell_samples;
        capture.gap_before = cell == 2;
        capture.power_db.fill(floor);
        capture.power_db[profile.position_begin() + tone] += 3.f;
        live.push_live(std::move(capture));
    };
    add_live(0,-75.f);
    live.select_row(0);
    const auto held = paint_waterfall(live,width,height);
    add_live(2,-40.f);
    check(paint_waterfall(live,width,height).pixels()==held.pixels()&&
          live.band_caption().find("dB vs estimated noise")!=std::string::npos&&
          live.inspector_text()=="Peak 1.4 dB vs noise",
          "Matrix live noise estimator recolored a retained row when capture level changed");
    live.select_row(0);
    check(waterfall_pixel(paint_waterfall(live,width,height),tone,height-1)==waterfall_pixel(held,tone,height-1),
          "Matrix live noise estimator carried the old floor through a capture discontinuity");
}

void sub9_waterfall_preserves_millihertz_and_physical_time() {
    using namespace matrix;
    using namespace matrix_ui;
    const Profile profile{.copies=1,.cells_per_tone=sub9_cells_per_tone,
        .waveform=Waveform::sub9,.audio_carrier_hz=8125.15};
    Waterfall waterfall;
    waterfall.configure_profile(profile,.0049,true);
    waterfall.set_view(WaterfallView::receive_spectrum);
    waterfall.set_replay_position(0);
    waterfall.set_zoom(7);
    CaptureRow row;
    row.snapshot_step_samples=cell_samples;
    row.noise_reference_db=-80.f;
    row.power_db.fill(-80.f);
    row.wide_power_db.assign(cell_samples,-80.f);
    row.wide_power_db[cell_samples/2+1]=-77.f;
    auto averaged=std::make_shared<AveragedCaptureSpectrum>();
    averaged->fft_samples=4 * cell_samples;
    averaged->aperture_samples=cell_samples;
    averaged->looks=1;
    averaged->noise_reference_db=-80.f;
    averaged->power_db.assign(averaged->fft_samples,-80.f);
    averaged->power_db[averaged->fft_samples/2+5]=-77.f;
    row.averaged_spectrum=std::move(averaged);
    waterfall.push_live(std::move(row));
    waterfall.set_replay_position(cell_samples);
    const auto caption=waterfall.band_caption();
    const auto raster=paint_waterfall(waterfall,250,2);
    const auto peak=waterfall_pixel(raster,174,1)[2];
    const auto shoulder=waterfall_pixel(raster,169,1)[2];
    const auto background=waterfall_pixel(raster,164,1)[2];
    check(caption.find("8125.13500–8125.16500 Hz audio")!=std::string::npos&&
          caption.find("1.25 mHz steps / 5.00 mHz resolution")!=std::string::npos&&
          caption.find("1 × 200 s looks")!=std::string::npos&&
          caption.find("-5 to +10 dB vs modeled noise")!=std::string::npos&&
          peak < 255 && peak > shoulder && shoulder > background,
          "Matrix Sub9 replay clipped or misrepresented the finer samples of the measured spectrum");
    waterfall.set_view(WaterfallView::fft_power);
    const auto raw=paint_waterfall(waterfall,7,2);
    check(waterfall.band_caption().find("200.00 s FFT snapshots every 200.00 s")!=std::string::npos&&
          waterfall_pixel(raw,4,1)[2]>waterfall_pixel(raw,3,1)[2],
          "Matrix Sub9 captured FFT discarded millihertz detail or the 2.56-sample/s clock");
}

void sub9_decoded_scope_shows_measured_tone_excerpts() {
    using namespace matrix;
    using namespace matrix_ui;
    const Profile profile{.copies=1,.cells_per_tone=sub9_cells_per_tone,
        .waveform=Waveform::sub9,.audio_carrier_hz=8125.15};
    Waterfall plots;
    plots.configure_profile(profile);
    auto data=std::make_shared<Receipt>();
    data->decision=Decision::data;
    data->payload=0x30f;
    data->scored_through=profile.block_samples();
    data->receive_audio_center_hz=profile.receive_audio_center_hz();
    data->detector.resize(profile.tone_count());
    for(auto slot=profile.tone_count()-3;slot<profile.tone_count();++slot) {
        auto& tone=data->scope_tones.emplace_back();
        tone.slot=static_cast<unsigned>(slot);
        tone.position=177;
        tone.first_sample=profile.tone_offset(slot);
        tone.end_sample=tone.first_sample+profile.tone_samples();
        tone.if_timebase=ScopeTimebase::from_profile(profile);
        tone.expected_phase=0;
        tone.if_sample_stride=32;
        tone.coherence=.75f;
        data->detector[slot].position=tone.position;
        const auto duration=tone.end_sample-tone.first_sample;
        for(std::size_t i=0;tone.if_sample_center(i)<duration;++i) {
            const auto offset=tone.if_sample_offset(i);
            const auto phase=2*std::numbers::pi*(tone.if_timebase.cycles_at(tone.first_sample)+
                offset/tone.if_timebase.period_samples());
            const auto excursion=offset>=duration-tone.if_timebase.spacing_samples?.65:0.;
            tone.if_samples.push_back(Sample(std::polar(.8,phase+excursion)));
        }
        tone.impulses.front()={123,8}; // Outside the measured tail presented at word scale.
    }
    plots.push(data);
    const auto end=plots.selected_capture_end();
    const auto caption=plots.tone_caption();
    check(end==data->scope_tones.back().end_sample&&caption.starts_with("Tone 32")&&
          caption.find("8125.15500 Hz")!=std::string::npos&&caption.find("42.67 h window")!=std::string::npos&&
          caption.find("10 mHz downmix")!=std::string::npos,
          "Matrix Sub9 measured scope lost its physical capture time or millihertz precision");

    constexpr unsigned width=640,height=30;
    const auto paint=[&] {
        BitmapImage image(width,height);
        plots.tone_source(width,height,true).paint(full_bitmap_request(width,height,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        return image;
    };
    const auto has_both_traces=[](const BitmapImage& image,unsigned first,unsigned last) {
        bool blue=false,red=false;
        for(unsigned y=15;y<height;++y)for(unsigned x=first;x<last;++x) {
            const auto color=waterfall_pixel(image,x,y);
            blue|=color==std::array<unsigned char,3>{108,174,255};
            red|=color==std::array<unsigned char,3>{255,78,82};
        }
        return blue&&red;
    };
    const auto overview=paint();
    check(has_both_traces(overview,0,80)&&has_both_traces(overview,86,166)&&
          has_both_traces(overview,172,252),
          "Matrix Sub9 overview did not display several measured two-cycle tails and their references");
    for(unsigned y=0;y<height;++y) {
        const auto gap=waterfall_pixel(overview,82,y);
        check(gap==std::array<unsigned char,3>{12,16,22}||gap==std::array<unsigned char,3>{45,54,64},
              "Matrix Sub9 overview projected off-excerpt samples across its distinct intervals");
    }
    plots.set_zoom(plots.maximum_zoom());
    check(plots.selected_capture_end()==end&&has_both_traces(paint(),0,width),
          "Matrix Sub9 scope detail lost measured excursions or changed the capture cursor");
}

void sparse_waterfall_preserves_elapsed_time_and_plane() {
    using namespace matrix;
    using namespace matrix_ui;
    constexpr unsigned width=grid_positions,height=80,bin=21;
    constexpr std::array<unsigned char,3> blank{12,16,22},gap{255,0,0},white{255,255,255};
    const auto pixel=[](const BitmapImage& image,unsigned x,unsigned row) {
        return waterfall_pixel(image,x,10*row+5);
    };
    Waterfall waterfall;
    waterfall.set_replay_position(0);
    waterfall.set_view(WaterfallView::fft_power);
    waterfall.set_zoom(6); // Two sparse cadence intervals fit in this window.
    const auto capture=[&](unsigned cell,float db,bool lost_input) {
        auto row=std::make_shared<CaptureRow>();
        row->first_sample=cell*cell_samples;
        row->snapshot_step_samples=4*cell_samples;
        row->noise_reference_db=-65.f;
        row->gap_before=lost_input;
        row->power_db.fill(db);
        waterfall.push_live(std::move(row));
    };
    capture(0,-47.f,false);
    capture(4,-65.f,true);
    capture(6,-65.f,false); // The last retained step is shorter.
    waterfall.set_replay_position(8*cell_samples);
    const auto raw=paint_waterfall(waterfall,width,height);
    check(pixel(raw,bin,0)==white&&pixel(raw,bin,1)==blank&&
          pixel(raw,bin,4)!=white&&pixel(raw,bin,4)!=blank&&
          pixel(raw,bin,4)==pixel(raw,bin,6)&&
          pixel(raw,bin,5)==blank&&pixel(raw,bin,7)==blank&&
          waterfall_pixel(raw,0,40)==gap&&waterfall_pixel(raw,bin,44)==gap&&
          waterfall_pixel(raw,width-1,44)==gap&&waterfall_pixel(raw,0,46)!=gap&&pixel(raw,0,6)!=gap,
          "Matrix sparse FFTs lost their clock spacing, common power scale, or true gap marker");
    check(waterfall.view_title()=="Captured FFT waterfall"&&
          waterfall.band_caption().find("0.16 s FFT snapshots every 0.64 s")!=std::string::npos&&
          waterfall.band_caption().find("1.28 s window")!=std::string::npos,
          "Matrix sampled FFT did not identify the aperture, cadence, and elapsed window");

    auto score=std::make_shared<Receipt>();
    score->decision=Decision::data;
    score->payload=173;
    score->scored_through=3*cell_samples;
    score->detector.resize(1);
    score->detector.front().power_db.fill(18.f);
    score->detector.front().evidence.fill(1.f);
    score->alternate.emplace();
    score->alternate->rows=score->detector;
    score->alternate->first_sample=6*cell_samples;
    score->alternate->coherent_window=1;
    waterfall.set_replay_position(2*cell_samples);
    waterfall.push(score);
    check(!waterfall.cursor().receipt,"Matrix replay disclosed DATA before the score frontier");
    waterfall.set_replay_position(8*cell_samples);
    const auto data_decision=waterfall.decision_text();
    check(waterfall.cursor().receipt==score && waterfall.cursor().end==8*cell_samples &&
          data_decision.starts_with("DATA accepted · word 173\nOrdinal ")&&
          data_decision.find(" · latest scored at 0.48 s")!=std::string::npos,
          "Matrix replay lost its latest disclosed DATA or moved the elapsed cursor to an older score");
    check(paint_waterfall(waterfall,width,height).pixels()==raw.pixels(),
          "Matrix captured FFT inherited unrelated detector power");
    for(const auto view:{WaterfallView::detector,WaterfallView::evidence}) {
        waterfall.set_view(view);
        const auto scored=paint_waterfall(waterfall,width,height);
        check(pixel(scored,bin,0)==white&&pixel(scored,bin,4)==blank&&
              waterfall.band_caption().find("corrected detector grid")!=std::string::npos,
              "Matrix mixed measured FFT power into the corrected detector frame");
    }
    waterfall.set_track(WaterfallTrack::coherent_maximum);
    const auto alternate=paint_waterfall(waterfall,width,height);
    check(pixel(alternate,bin,0)==blank&&pixel(alternate,bin,6)==white,
          "Matrix alternate detector branch used the primary branch's sample position");

    auto closure=std::make_shared<Receipt>();
    closure->decision=Decision::complete;
    closure->score_first_sample=5*cell_samples;
    closure->scored_through=9*cell_samples;
    closure->detector.resize(1);
    waterfall.push(closure);
    check(waterfall.cursor().receipt==score,"Matrix replay displaced DATA with undisclosed closure");
    waterfall.set_replay_position(10*cell_samples);
    const auto quiet_decision=waterfall.decision_text();
    check(waterfall.cursor().receipt==closure&&waterfall.cursor().end==10*cell_samples&&
          quiet_decision.starts_with("Message complete\nOrdinal ")&&
          quiet_decision.find(" · latest scored at 1.44 s")!=std::string::npos,
          "Matrix replay lost quiet completion after an elapsed-time jump past its frontier");
}

void waterfall_interruptions_are_visible() {
    using namespace matrix;
    using namespace matrix_ui;
    using namespace std::chrono_literals;
    constexpr unsigned width=64,height=80;
    constexpr std::array<unsigned char,3> red{255,0,0};
    const auto start=Waterfall::Clock::time_point{};
    auto now=start;
    Waterfall waterfall;
    waterfall.set_view(WaterfallView::fft_power);
    waterfall.set_zoom(4); // Show all eight cells, including the gap at cell four.
    const auto push=[&](unsigned cell,bool gap=false) {
        CaptureRow row;
        row.first_sample=cell*cell_samples;
        row.gap_before=gap;
        row.power_db.fill(-65.f);
        waterfall.push_live(std::move(row),now);
    };
    const auto count_red=[&](const BitmapImage& image) {
        unsigned rows=0;
        for(unsigned y=0;y<height;++y) {
            if(waterfall_pixel(image,0,y)!=red)continue;
            for(unsigned x=1;x<width;++x)
                check(waterfall_pixel(image,x,y)==red,"Matrix gap bar did not span the waterfall");
            ++rows;
        }
        return rows;
    };
    waterfall.interrupt(now); // No capture has started.
    for(unsigned i=0;i<4;++i)push(i);
    waterfall.set_replay_position(4*cell_samples);
    check(count_red(paint_waterfall(waterfall,width,height))==0,
          "Initial or continuous capture acquired a false interruption");
    waterfall.interrupt(now);
    check(count_red(paint_waterfall(waterfall,width,height))==theme::waterfall_break_height,
          "Stopped Matrix capture did not show a thick red boundary");
    waterfall.interrupt(now+500ms); // Duplicate stop notifications do not restart the clock.
    now+=999ms;
    for(unsigned i=4;i<8;++i)push(i);
    push(4); // A replacement summary must not erase the boundary.
    waterfall.set_replay_position(8*cell_samples);
    check(count_red(paint_waterfall(waterfall,width,height))==1,
          "A 999ms Matrix interruption lost its thin line or was repeated");
    waterfall.clear();
    for(unsigned i=0;i<8;++i)push(i,i==4);
    waterfall.set_replay_position(8*cell_samples);
    check(count_red(paint_waterfall(waterfall,width,height))==theme::waterfall_break_height,
          "A physical Matrix input gap did not appear in the waterfall");
    waterfall.interrupt(now);
    waterfall.clear(true); // Controller starts a new sample timeline.
    now+=1000ms;
    push(0);
    waterfall.set_replay_position(cell_samples);
    check(count_red(paint_waterfall(waterfall,width,height))==theme::waterfall_break_height,
          "A 1000ms Matrix interruption lost its thick bar across a timeline reset");
    waterfall.clear();
    push(0);
    waterfall.set_replay_position(cell_samples);
    check(count_red(paint_waterfall(waterfall,width,height))==0,
          "Explicit clear retained an interruption");

    // A physical input gap with a known sample duration uses the sample
    // timeline even if rows are delivered together during a replay.
    CaptureRow after_gap;
    after_gap.first_sample=cell_samples+static_cast<std::uint64_t>(waterfall.iq_rate()/2);
    after_gap.gap_before=true;
    waterfall.push_live(after_gap,now);
    waterfall.set_replay_position(after_gap.first_sample+after_gap.sample_count);
    check(count_red(paint_waterfall(waterfall,width,height))==1,
          "A known short sample gap was rendered as a long interruption");
    after_gap.first_sample=0;after_gap.gap_before=false;
    waterfall.clear();
    waterfall.push_live(after_gap,now);
    after_gap.first_sample=cell_samples;after_gap.gap_before=true;
    waterfall.push_live(after_gap,now);
    waterfall.set_replay_position(2*cell_samples);
    check(count_red(paint_waterfall(waterfall,width,height))==theme::waterfall_break_height,
          "An input gap with unknown duration should retain the thick bar");
}

void waterfall_newest_row_and_physical_marker() {
    using namespace matrix;
    using namespace matrix_ui;
    constexpr unsigned width=grid_positions,height=100,position=21;
    constexpr std::array<unsigned char,3> amber{216,191,112},white{255,255,255};
    Waterfall waterfall;
    waterfall.set_view(WaterfallView::fft_power);
    for(std::size_t cell=0;cell<Waterfall::live_viewport_rows;++cell) {
        CaptureRow capture;
        capture.first_sample=cell*cell_samples;
        capture.power_db.fill(-100.f);
        if(cell+1==Waterfall::live_viewport_rows)capture.power_db[position+2]=-20.f;
        waterfall.push_live(std::move(capture));
    }
    auto score=std::make_shared<Receipt>();
    score->decision=Decision::data;
    score->score_first_sample=(Waterfall::live_viewport_rows-1)*cell_samples;
    score->carrier_hz=2*spacing_hz;
    score->detector.resize(1);
    score->detector.front().position=position;
    score->detector.front().power_db[position]=18.f;
    waterfall.push(score);
    const auto last=paint_waterfall(waterfall,width,height);
    check(waterfall_pixel(last,position+2,height-1)==white&&waterfall_pixel(last,position+3,height-1)==amber&&
          waterfall_pixel(last,position-1,height-1)!=amber,
          "Matrix short raster lost the newest row or marked a corrected bin on the physical FFT");
    waterfall.set_view(WaterfallView::detector);
    const auto corrected=paint_waterfall(waterfall,width,height);
    check(waterfall_pixel(corrected,position,height-1)==white&&
          waterfall_pixel(corrected,position-1,height-1)==amber&&
          waterfall_pixel(corrected,position+3,height-1)!=amber,
          "Matrix detector marker was shifted from its corrected grid when the carrier fit was nonzero");
}

void waterfall_uses_each_detector_clock_fit() {
    using namespace matrix;
    using namespace matrix_ui;
    constexpr unsigned width=64,height=cell_samples,bin=21;
    constexpr std::uint64_t start=10*cell_samples;
    constexpr std::array<unsigned char,3> blank{12,16,22},white{255,255,255};
    Profile profile;
    profile.copies=1;
    profile.cells_per_tone=64;
    const auto offset=profile.tone_offset(profile.tone_count()-1);
    Waterfall waterfall;
    waterfall.configure_profile(profile);
    waterfall.set_zoom(7); // One captured FFT interval yields one sample per pixel.

    auto receipt=std::make_shared<Receipt>();
    receipt->decision=Decision::data;
    receipt->score_first_sample=start;
    receipt->clock_ppm=100;
    receipt->detector.resize(1);
    receipt->detector.front().power_db.fill(18.f);
    receipt->alternate.emplace();
    receipt->alternate->first_sample=start+32;
    receipt->alternate->clock_ppm=-100;
    receipt->alternate->coherent_window=1;
    receipt->alternate->rows=receipt->detector;
    waterfall.push(receipt);

    const auto capture=[&](std::uint64_t edge) {
        CaptureRow row;
        row.first_sample=edge-cell_samples/2;
        waterfall.push_live(std::move(row));
    };
    const auto check_edge=[&](WaterfallTrack track,unsigned y,bool beginning) {
        waterfall.set_track(track);
        const auto image=paint_waterfall(waterfall,width,height);
        check(waterfall_pixel(image,bin,y-1)==(beginning?blank:white)&&
              waterfall_pixel(image,bin,y)==(beginning?white:blank),
              "Matrix waterfall did not apply the branch's affine clock fit to a half-open detector edge");
    };
    // The last tone starts 1,015,808 nominal samples after the receipt's
    // origin. Positive clock fit moves the first physical sample 101 back;
    // negative fit moves it 102 forward before the alternate origin shift.
    capture(start+offset);
    check_edge(WaterfallTrack::automatic,256-101,true);
    check_edge(WaterfallTrack::coherent_maximum,256+32+102,true);
    capture(start+offset+profile.tone_samples());
    check_edge(WaterfallTrack::automatic,256-104,false);
    check_edge(WaterfallTrack::coherent_maximum,256+32+105,false);

    CaptureRow after;
    after.first_sample=start+offset+profile.tone_samples()-104;
    after.sample_count=1;
    waterfall.push_live(std::move(after));
    check(!waterfall.cursor().receipt,"Matrix raw capture inherited a receipt beyond its fitted exclusive end");
}

void interleaved_waterfall_uses_physical_tone_times() {
    using namespace matrix;
    using namespace matrix_ui;
    const Profile profile{.copies=7,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=1};
    constexpr std::uint64_t start=1024;
    const auto end=start+profile.mfsk_history_span();
    const auto make_lane=[&](unsigned lane) {
        auto receipt=std::make_shared<Receipt>();
        receipt->ordinal=lane;
        receipt->decision=Decision::data;
        receipt->first_sample=start+lane*profile.block_samples();
        receipt->score_first_sample=start;
        receipt->scored_through=end;
        receipt->mfsk_lane=lane;
        receipt->mfsk_depth=profile.mfsk_interleave_depth();
        receipt->detector.resize(profile.tone_count());
        for(unsigned slot=0;slot<profile.tone_count();++slot) {
            const auto first=start+profile.mfsk_interleaved_tone(lane,slot)*profile.tone_samples();
            receipt->detector[slot].position=profile.position_begin();
            receipt->scope_tones.push_back({.first_sample=first,.end_sample=first+profile.tone_samples(),
                .slot=slot,.position=int(profile.position_begin())});
        }
        return receipt;
    };
    // Find the last physical visit independently of lane commit order.
    unsigned owner=0;
    while(owner<profile.mfsk_interleave_depth()&&
          std::ranges::none_of(make_lane(owner)->scope_tones,[&](const auto& tone){return tone.end_sample==end;}))
        ++owner;
    check(owner+1<profile.mfsk_interleave_depth(),"Expected a later commit with an earlier visit");
    const auto earlier=make_lane(owner),later=make_lane(owner+1);
    const auto last=std::ranges::max_element(earlier->scope_tones,{},&ScopeTone::end_sample);
    check(last!=earlier->scope_tones.end()&&last->end_sample==end&&!later->scope_tones.empty()&&
          std::ranges::max_element(later->scope_tones,{},&ScopeTone::end_sample)->end_sample<end,
          "Waterfall fixture lost its last physical tone");
    earlier->detector.at(last->slot).power_db.fill(18.f);
    const auto tone_number=std::to_string(last->slot+1);
    Waterfall waterfall;
    waterfall.configure_profile(profile);
    waterfall.push(earlier);
    waterfall.push(later);
    check(waterfall.cursor().end==end&&waterfall.cursor().receipt==earlier&&
          waterfall.tone_caption().starts_with("Tone "+tone_number+" "),
          "Matrix interleaved waterfall followed logical word order instead of the last visit");
    Waterfall replay;
    replay.configure_profile(profile);
    replay.set_replay_position(0);
    CaptureRow raw;
    raw.first_sample=start;
    replay.push_live(std::move(raw));
    replay.push(earlier);
    replay.push(later);
    replay.set_replay_position(end-1);
    check(!replay.cursor().receipt&&replay.tone_caption().find("waiting for scored DATA")!=std::string::npos,
          "Matrix replay revealed interleaved tones before full group scoring");
    replay.set_replay_position(end);
    replay.set_view(WaterfallView::detector);
    replay.set_zoom(6);
    constexpr std::array<unsigned char,3> white{255,255,255};
    check(waterfall_pixel(paint_waterfall(replay,64,128),32,127)==white,
          "Matrix interleaved detector power was missing at the actual final aperture");
    check(!replay.seek_data(end-1,later->ordinal)&&replay.seek_data(end-1,earlier->ordinal)&&
          replay.cursor().receipt==earlier&&replay.cursor().end==end&&
          replay.decision_text().find("tone row "+tone_number+" of "+std::to_string(profile.tone_count()))!=std::string::npos,
          "Matrix replay could not seek an interleaved lane by physical time and logical ordinal");

    // Exercise the computed aperture without exact scope excerpts to
    // override it. A balanced tail has a shorter stride than the maximum.
    const auto group=profile.mfsk_group(8,7);
    check(group.depth>1&&group.depth<profile.mfsk_interleave_depth(),
          "Matrix waterfall test needs a short interleaved group");
    const auto epoch=start+group.first*profile.block_samples();
    const auto group_end=epoch+group.depth*profile.block_samples();
    Waterfall tail;
    tail.configure_profile(profile);
    Waterfall live;
    live.configure_profile(profile);
    // Find adjacent visits in reverse commit order. Keep the later
    // physical visit even when the earlier visit is committed last.
    std::vector<std::size_t> owners(group.depth*profile.tone_count());
    for(unsigned lane=0;lane<group.depth;++lane)
        for(std::size_t slot=0;slot<profile.tone_count();++slot)
            owners.at(profile.mfsk_interleaved_tone(lane,slot,group.depth))=group.first+lane;
    const auto reversed=std::ranges::adjacent_find(owners,std::ranges::greater{});
    check(reversed!=owners.end(),"Matrix crossing fixture needs two visits in reverse lane order");
    const auto boundary=std::size_t(reversed-owners.begin())+1;
    CaptureRow crossing;
    crossing.first_sample=epoch+(boundary-1)*profile.tone_samples();
    crossing.sample_count=2*profile.tone_samples();
    check(crossing.sample_count<=cell_samples,"Matrix crossing fixture exceeds the capture buffer");
    live.push_live(std::move(crossing));
    for(unsigned lane=0;lane<group.depth;++lane) {
        auto receipt=std::make_shared<Receipt>();
        receipt->ordinal=group.first+lane;
        receipt->decision=Decision::data;
        receipt->first_sample=epoch+lane*profile.block_samples();
        receipt->score_first_sample=epoch;
        receipt->scored_through=group_end;
        receipt->mfsk_lane=lane;
        receipt->mfsk_depth=group.depth;
        receipt->detector.resize(profile.tone_count());
        tail.push(receipt);
        live.push(receipt);
    }
    check(live.cursor().receipt&&live.cursor().receipt->ordinal==owners.at(boundary)&&
          owners.at(boundary)<owners.at(boundary-1),
          "Matrix live capture selected an earlier visit from a later committed lane");
    check(tail.history_size()==Waterfall::history_capacity,"Matrix shortened group lost retained visits");
    for(std::size_t age=0;age<tail.history_size();++age) {
        tail.select_row(age);
        const auto cursor=tail.cursor();
        const auto expected_end=group_end-age*profile.tone_samples();
        check(cursor.receipt&&cursor.receipt->ordinal==owners.at(owners.size()-1-age)&&
              cursor.first==expected_end-profile.tone_samples()&&cursor.end==expected_end,
              "Matrix waterfall placed a short group at full-depth times or evicted a later visit");
    }
    auto suffix=std::make_shared<Receipt>();
    suffix->decision=Decision::data;
    suffix->score_first_sample=epoch;
    suffix->mfsk_lane=1;
    suffix->mfsk_depth=group.depth;
    suffix->detector.resize(symbols+11);
    Waterfall sparse;
    sparse.configure_profile(profile);
    sparse.push(suffix);
    std::vector<std::size_t> visits;
    for(auto slot=profile.tone_count()-suffix->detector.size();slot<profile.tone_count();++slot)
        visits.push_back(profile.mfsk_interleaved_tone(*suffix->mfsk_lane,slot,group.depth));
    std::ranges::sort(visits);
    for(std::size_t age=0;age<visits.size();++age) {
        sparse.select_row(age);
        check(sparse.cursor().first==epoch+visits[visits.size()-1-age]*profile.tone_samples(),
              "Matrix truncated detector round lost the physical ordering of retained visits");
    }

    // A late capture starts partway through the shared interleaved group.
    // Detector rows still refer to the original group epoch, so the waterfall
    // must back out the unavailable prefix before mapping each physical tone.
    auto cropped=std::make_shared<Receipt>();
    cropped->decision=Decision::data;
    cropped->mfsk_lane=0;
    cropped->mfsk_depth=profile.mfsk_interleave_depth();
    cropped->score_first_sample=0;
    cropped->missing_prefix_samples=2*profile.block_samples();
    cropped->clock_ppm=100.;
    cropped->detector.resize(profile.tone_count());
    std::uint64_t last_offset=0;
    for(unsigned slot=0;slot<profile.tone_count();++slot)
        last_offset=std::max<std::uint64_t>(last_offset,
            profile.mfsk_interleaved_tone(0,slot)*profile.tone_samples());
    Waterfall late;
    late.configure_profile(profile);
    late.push(cropped);
    late.select_row(0);
    const auto scale=1.+cropped->clock_ppm*1.e-6;
    check(late.cursor().receipt==cropped&&
          late.cursor().first+cropped->missing_prefix_samples==std::uint64_t(std::ceil(last_offset/scale))&&
          late.cursor().end+cropped->missing_prefix_samples==std::uint64_t(std::ceil((last_offset+profile.tone_samples())/scale)),
          "Matrix waterfall shifted a late interleaved detector by its missing prefix");
    check(late.history_size() && late.history_size()<profile.tone_count() &&
          late.decision_text().find("late capture")!=std::string::npos,
          "Missing detector rows still visible or late capture unmarked");
    for(std::size_t age=0;age<late.history_size();++age) {
        late.select_row(age);
        const auto cursor=late.cursor();
        check(cursor.first>=cropped->score_first_sample&&cursor.end>cursor.first,
              "Matrix waterfall exposed detector time before the first captured sample");
    }
}

void sampled_replay_keeps_captures_for_message_seek() {
    using namespace matrix;
    using namespace matrix_ui;
    constexpr auto replay_samples=simulation_capture_row_limit*4*cell_samples;
    constexpr auto data_first=64*cell_samples;
    Waterfall waterfall;
    waterfall.set_replay_position(0);
    for(std::size_t i=0;i<simulation_capture_row_limit;++i) {
        auto row=std::make_shared<CaptureRow>();
        row->first_sample=i*4*cell_samples;
        row->snapshot_step_samples=4*cell_samples;
        waterfall.push_live(std::move(row));
    }
    auto receipt=std::make_shared<Receipt>();
    receipt->decision=Decision::data;
    receipt->score_first_sample=data_first;
    receipt->scored_through=data_first+cell_samples;
    receipt->detector.resize(1);
    waterfall.push(receipt);
    waterfall.set_replay_position(replay_samples);
    check(waterfall.history_size()==simulation_capture_row_limit&&waterfall.cursor().receipt==receipt,
          "Matrix replay lost the last scored decision after retaining the full capture");
    waterfall.select_row(0);
    check(!waterfall.cursor().receipt&&
          waterfall.seek_data(data_first+cell_samples-1,0)&&waterfall.cursor().receipt==receipt&&
          waterfall.cursor().end==data_first+cell_samples,
          "Matrix bounded replay discarded its early DATA when the operator selected a received message");
}

void messages_and_waterfall_share_event_coordinates() {
    using namespace matrix;
    matrix_ui::MessageHistory messages;
    matrix_ui::Waterfall plots;
    ui::FieldState signals,detail;
    Profile profile;
    profile.copies=1;
    plots.configure_profile(profile);
    const auto block=profile.block_samples();
    const auto publish=[&](std::uint64_t ordinal,Decision decision,std::uint64_t generation=1) {
        auto receipt=std::make_shared<Receipt>();
        receipt->decision=decision;
        receipt->ordinal=ordinal;
        receipt->first_sample=receipt->score_first_sample=ordinal*block;
        receipt->scored_through=receipt->first_sample+block;
        receipt->detector.resize(profile.tone_count());
        if(decision==Decision::data) {
            receipt->payload=static_cast<std::uint16_t>(ordinal+20);
            auto& tone=receipt->scope_tones.emplace_back();
            tone.slot=static_cast<unsigned>(profile.tone_count()-1);
            tone.first_sample=receipt->scored_through-cell_samples;
            tone.end_sample=receipt->scored_through;
        }
        plots.push(receipt);
        messages.accept(*receipt,signals,detail,generation);
    };
    publish(0,Decision::data);
    publish(1,Decision::data);
    publish(2,Decision::complete);
    publish(3,Decision::quiet);
    publish(4,Decision::data);
    publish(5,Decision::complete);
    check(signals.records.size()==2,"Matrix history did not retain two separately closed messages");
    const auto first=signals.records.front().id;
    const auto second=signals.records.back().id;
    const auto seek=[&](const std::string& id) {
        const auto anchor=messages.latest_data(id);
        check(anchor.has_value(),"Matrix message lacked a final DATA coordinate");
        check(plots.seek_data(anchor->sample,anchor->ordinal),
              "Matrix final DATA coordinate was outside its retained plot");
        return plots.cursor();
    };
    auto cursor=seek(first);
    check(cursor.receipt&&cursor.receipt->ordinal==1&&cursor.end==2*block,
          "Matrix first message did not seek its last DATA word");
    cursor=seek(second);
    check(cursor.receipt&&cursor.receipt->ordinal==4&&cursor.end==5*block,
          "Matrix second message did not seek its last DATA word");
    const auto scroll=[&](std::size_t ordinal) {
        plots.select_row((5-ordinal)*profile.tone_count());
        const auto selected=plots.cursor();
        messages.select_event(1,selected.receipt->ordinal,selected.receipt->first_sample,signals,detail);
    };
    scroll(2);
    check(signals.selected==first,"Matrix closure did not select the message it ended");
    scroll(3);
    check(signals.selected.empty(),"Matrix quiet between messages inherited a browser selection");
    scroll(4);
    check(signals.selected==second,"Matrix plotting the next message did not change the selection");
    messages.follow_latest(signals,detail);
    messages.select(second,signals,detail);
    plots.clear();
    publish(0,Decision::data,2);
    check(signals.selected==second,"A new capture changed an explicitly selected archived message");
    messages.follow_latest(signals,detail);
    check(signals.selected==signals.records.back().id&&signals.selected!=second,
          "Matrix Follow did not restore selection of the latest message");
    messages.select_event(2,0,0,signals,detail);
    check(!signals.selected.empty()&&signals.selected!=first&&messages.latest_data(first)->generation==1,
          "A new Matrix capture reused an older message's plot coordinates");
}

void message_seek_inside_live_capture_row() {
    using namespace matrix;
    matrix_ui::Waterfall plots;
    Profile profile;
    profile.copies=1;
    plots.configure_profile(profile);
    const auto block=profile.block_samples();
    const auto data_end=block+118;
    for(auto first=std::uint64_t{0};first<=block+cell_samples;first+=cell_samples) {
        CaptureRow capture;
        capture.first_sample=first;
        capture.iq.fill({1,0});
        plots.push_live(std::move(capture));
    }
    auto data=std::make_shared<Receipt>();
    data->decision=Decision::data;
    data->payload=173;
    data->first_sample=118;
    data->score_first_sample=0;
    data->detector.resize(profile.tone_count());
    auto& final=data->scope_tones.emplace_back();
    final.slot=static_cast<unsigned>(profile.tone_count()-1);
    final.first_sample=data_end-cell_samples;
    final.end_sample=data_end;
    final.position=177;
    final.coherence=1;
    data->detector.back().position=final.position;
    data->detector.back().corrected_phase=0;
    plots.push(data);
    auto quiet=std::make_shared<Receipt>();
    quiet->decision=Decision::complete;
    quiet->ordinal=1;
    quiet->first_sample=quiet->score_first_sample=data_end;
    quiet->detector.resize(profile.tone_count());
    plots.push(quiet);
    plots.select_row(1);
    check(plots.cursor().receipt==quiet,"Matrix fixture did not create an overlapping DATA/quiet capture row");
    check(plots.seek_data(data_end-1,0)&&plots.selected_row()==1&&plots.cursor().receipt==data&&
          plots.cursor().end==data_end&&plots.tone_caption().starts_with("Tone 32")&&
          plots.phase_caption().ends_with("32/32")&&
          plots.scope_caption().find("ending at sample "+std::to_string(data_end))!=std::string::npos,
          "Matrix message seek lost DATA or showed later samples when the capture row straddled quiet");
    plots.select_row(1);
    check(plots.cursor().receipt==quiet,"Matrix scrollbar did not release the exact message seek");
    check(plots.seek_data(data_end-1,0),"Matrix could not revisit the still-buffered DATA");
    for(std::size_t i=2;i<=matrix_ui::Waterfall::history_capacity;++i) {
        CaptureRow capture;
        capture.first_sample=block+i*cell_samples;
        plots.push_live(std::move(capture));
    }
    check(plots.cursor().end>data_end&&!plots.seek_data(data_end-1,0),
          "Matrix retained a pinned DATA cursor after the underlying capture row was evicted");
}

void decoded_excerpts_share_the_long_detector_timeline() {
    using namespace matrix;
    matrix_ui::Waterfall plots;
    matrix_ui::MessageHistory messages;
    ui::FieldState signals, detail;
    Profile profile;
    profile.copies=1;
    profile.cells_per_tone=long_tone_holds.front();
    plots.configure_profile(profile);

    auto data=std::make_shared<Receipt>();
    data->decision=Decision::data;
    data->payload=0x30f;
    data->scored_through=profile.block_samples();
    data->detector.resize(profile.tone_count());
    const auto last=profile.tone_count()-1;
    for(auto slot=last-5;slot<=last;++slot) {
        auto& tone=data->scope_tones.emplace_back();
        tone.slot=static_cast<unsigned>(slot);
        tone.position=176;
        tone.first_sample=profile.tone_offset(slot)+profile.tone_samples()/2;
        tone.if_timebase=ScopeTimebase::from_profile(profile);
        tone.end_sample=tone.first_sample+tone.if_timebase.spacing_samples;
        tone.coherence=.75f;
        tone.expected_phase=0;
        tone.if_sample_stride=16;
        tone.sampled_excerpt=true;
        tone.excerpt_carrier_hz=3.125;
        for(unsigned i=0;i<tone.if_timebase.spacing_samples/tone.if_sample_stride;++i) {
            const auto phase=2*std::numbers::pi*(tone.if_timebase.cycles_at(tone.first_sample)+
                tone.if_sample_offset(i)/tone.if_timebase.period_samples());
            tone.if_samples.push_back(Sample(std::polar(.8,phase+.5)));
        }
    }
    data->detector.back().position=176;
    plots.push(data);
    messages.accept(*data,signals,detail);
    const auto& final=data->scope_tones.back();
    check(!signals.records.empty(),"Matrix long DATA did not populate message history");
    const auto anchor=messages.latest_data(signals.records.front().id);
    check(anchor&&anchor->sample+1==final.end_sample&&plots.seek_data(anchor->sample,anchor->ordinal)&&
          plots.cursor().end==final.end_sample,
          "Matrix detector-only history did not seek to the actual measured excerpt");

    CaptureRow later;
    later.first_sample=final.end_sample+cell_samples;
    plots.push_live(later);
    plots.select_row(0);
    check(plots.cursor().receipt==data&&plots.tone_caption().starts_with("Tone 32"),
          "A sampled scope excerpt shrank the associated long detector interval");
    check(plots.seek_data(anchor->sample,anchor->ordinal)&&plots.cursor().receipt==data&&
          plots.cursor().first==profile.tone_offset(last)&&plots.cursor().end==final.end_sample,
          "Matrix lost the measured excerpt when only newer raw snapshots were retained");
    check(plots.tone_caption(true)==plots.tone_caption(false)&&
          plots.tone_caption().find("Phase alignment unverified")!=std::string::npos&&
          plots.tone_caption().find("0.16 s sampled I/Q")!=std::string::npos,
          "Matrix Auto did not show the measured scope or identify it as sampled and unaligned");

    constexpr unsigned width=640,height=60;
    const auto paint=[](const matrix_ui::Waterfall& view,bool auto_mode,unsigned plot_height) {
        BitmapImage image(width,plot_height);
        view.tone_source(width,plot_height,auto_mode).paint(full_bitmap_request(width,plot_height,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        return image;
    };
    const auto measured=paint(plots,false,height);
    check(measured.pixels()==paint(plots,true,height).pixels(),"Matrix Auto used a different scope raster at sampled DATA");
    const auto pixel=[](const BitmapImage& image,unsigned x,unsigned y) {
        const auto offset=3*(y*width+x);
        const auto& pixels=image.pixels();
        return std::array{pixels[offset],pixels[offset+1],pixels[offset+2]};
    };
    const auto has_traces=[&](const BitmapImage& image,unsigned left,unsigned right,unsigned top,unsigned bottom) {
        bool blue=false,red=false;
        for(unsigned y=top;y<bottom;++y)for(unsigned x=left;x<right;++x) {
            const auto rgb=pixel(image,x,y);
            blue|=rgb==std::array<unsigned char,3>{108,174,255};
            red|=rgb==std::array<unsigned char,3>{255,78,82};
        }
        return blue&&red;
    };
    constexpr unsigned compact_height=30;
    const auto compact=paint(plots,false,compact_height);
    for(unsigned first:{0u,172u,344u}) {
        check(has_traces(compact,first,first+80,15,compact_height)&&
              has_traces(measured,first,first+80,15,height),
              "Matrix long receive view failed to show several measured waveforms in its main trace");
    }
    const auto blank_gap=[&](const BitmapImage& raster,unsigned x,unsigned plot_height) {
        for(unsigned y=0;y<plot_height;++y) {
            const auto rgb=pixel(raster,x,y);
            if(rgb!=std::array<unsigned char,3>{12,16,22}&&rgb!=std::array<unsigned char,3>{45,54,64})return false;
        }
        return true;
    };
    check(blank_gap(compact,82,compact_height)&&blank_gap(measured,168,height),
          "Matrix long scope joined waveforms across unmeasured time");
    plots.set_zoom(1);
    const auto magnified=paint(plots,true,height);
    check(plots.cursor().end==final.end_sample&&has_traces(magnified,85,156,15,height)&&
          blank_gap(magnified,162,height),"Matrix first zoom step did not magnify measured excerpts at the same cursor");
    plots.set_zoom(plots.maximum_zoom());
    check(plots.cursor().end==final.end_sample&&has_traces(paint(plots,true,height),0,width,24,height),
          "Matrix zoom moved the sampled cursor or lost its resolved waveform");
    plots.set_zoom(0);

    plots.set_view(matrix_ui::WaterfallView::fft_power);
    check(plots.inspector_text()=="No captured FFT samples in view"&&
          plots.scope_caption().find("0.00 s history")!=std::string::npos,
          "Matrix exact tone seek exposed newer raw samples or underflowed its captured span");
    plots.set_follow(true);
    check(plots.cursor().end==later.first_sample+later.sample_count,
          "Matrix Follow did not release the exact sampled tone cursor");

    auto quiet=std::make_shared<Receipt>();
    quiet->decision=Decision::complete;
    quiet->first_sample=quiet->score_first_sample=profile.block_samples();
    quiet->scored_through=2*profile.block_samples();
    quiet->detector.resize(profile.tone_count());
    plots.push(quiet);
    CaptureRow quiet_capture;
    quiet_capture.first_sample=quiet->first_sample+cell_samples;
    plots.push_live(quiet_capture);
    plots.select_row(0);
    const auto timing=plots.tone_caption();
    check(plots.cursor().receipt==quiet&&timing.find("excerpt through 2016.16 s")!=std::string::npos&&
          timing.find("cursor 2048.32 s")!=std::string::npos,
          "Matrix scope confused an earlier excerpt time with the quiet row's capture time");

    matrix_ui::Waterfall partial;
    partial.configure_profile(profile);
    partial.push(data);
    CaptureRow partial_capture;
    partial_capture.first_sample=final.first_sample;
    partial_capture.sample_count=final.if_timebase.spacing_samples/2;
    const auto partial_end=partial_capture.first_sample+partial_capture.sample_count;
    partial.push_live(partial_capture);
    partial.select_row(0);
    partial.set_zoom(1);
    const auto cropped=paint(partial,true,height);
    check(partial.cursor().end==partial_end&&partial.tone_caption().starts_with("Tone 32")&&
          has_traces(cropped,332,412,15,height)&&blank_gap(cropped,413,height),
          "Matrix scope omitted a partial excerpt named by its caption or drew it past the cursor");
}

void live_capture_timeline() {
    using namespace matrix;
    Profile profile;
    profile.nominal_shift_hz=10;
    profile.position_pool=PositionPool::hf_guarded_128;
    matrix_ui::Waterfall waterfall;
    waterfall.configure_profile(profile);
    check(waterfall.band_caption().find("1485.0–2278.8 Hz")!=std::string::npos,
          "Matrix live diagnostics do not identify the shifted guarded audio band");
    CaptureRow first;
    first.power_db.fill(-45.f);
    waterfall.push_live(first);
    check(waterfall.scope_caption().find("0.16 s history")!=std::string::npos &&
          waterfall.decision_text().find("pending")!=std::string::npos,
          "Matrix live IQ did not publish before a scored receipt");
    auto received=std::make_shared<Receipt>();
    received->decision=Decision::data;
    received->payload=173;
    received->detector.resize(profile.tone_count());
    waterfall.push(received);
    check(waterfall.decision_text().find("word 173")!=std::string::npos,
          "Matrix detector receipt did not backfill its capture row");
    waterfall.select_row(0);
    CaptureRow newer;
    newer.first_sample=cell_samples;
    waterfall.push_live(newer);
    check(waterfall.scope_caption().find("ending at sample 512")!=std::string::npos,
          "Appending Matrix capture rows moved the selected scrollback time");
    waterfall.set_follow(true);
    check(waterfall.scope_caption().find("ending at sample 1024")!=std::string::npos,
          "Following Matrix capture did not return to the newest row");
    for(std::uint64_t i=2;i<80;++i) {
        CaptureRow row;
        row.first_sample=i*cell_samples;
        row.gap_before=i==65;
        waterfall.push_live(std::move(row));
    }
    check(waterfall.scope_caption().find("12.29 s window")!=std::string::npos &&
          waterfall.scope_caption().find("1 input gaps marked")!=std::string::npos,
          "Matrix live IQ overview did not cover a word and mark a capture gap");

    profile.copies=32;
    profile.cells_per_tone=2;
    waterfall.clear();
    waterfall.configure_profile(profile);
    CaptureRow retained_tail;
    retained_tail.first_sample=profile.tone_offset(profile.tone_count()-1)+cell_samples;
    waterfall.push_live(retained_tail);
    auto tail_receipt=std::make_shared<Receipt>();
    tail_receipt->decision=Decision::data;
    tail_receipt->payload=174;
    tail_receipt->detector.resize(1);
    waterfall.push(tail_receipt);
    check(waterfall.decision_text().find("word 174")!=std::string::npos,
          "Matrix backfill missed the held cell of a retained tail detector row");
}

void long_live_iq_history() {
    using namespace matrix;
    Profile profile;
    profile.copies=2;
    profile.cells_per_tone=32;
    matrix_ui::Waterfall waterfall;
    waterfall.configure_profile(profile);
    constexpr std::size_t capture_cells=2501;
    constexpr std::size_t seam_peak=capture_cells-matrix_ui::Waterfall::history_capacity-1;
    const auto push_capture=[&](std::size_t i,float peak=0.f) {
        CaptureRow row;
        row.first_sample=i*cell_samples;
        row.gap_before=i==201;
        row.iq.front()=Sample(-peak,0.f);
        row.iq.back()=Sample(peak,0.f);
        waterfall.push_live(std::move(row));
    };
    const auto peak_visible=[&](std::size_t cell,std::uint64_t end) {
        constexpr unsigned width=512,height=64;
        BitmapImage image(width,height);
        waterfall.scope_source(width,height).paint(full_bitmap_request(width,height,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        const auto pixels=image.pixels();
        const auto word=profile.block_samples();
        const auto window=word+word/5;
        const auto center=static_cast<int>((window-(end-cell*cell_samples))*width/window);
        for(int x=std::max(0,center-1);x<=std::min(static_cast<int>(width)-1,center+1);++x) {
            const auto offset=3*(8*width+static_cast<unsigned>(x));
            if(pixels[offset]==144 && pixels[offset+1]==200 && pixels[offset+2]==152)return true;
        }
        return false;
    };
    for(std::size_t i=0;i<capture_cells;++i) {
        if(i==200)continue;
        push_capture(i,i==700||i==seam_peak?1.f:0.f);
    }
    const auto caption=waterfall.scope_caption();
    check(waterfall.history_size()==matrix_ui::Waterfall::history_capacity &&
          caption.find("393.22 s window · configured word 327.68 s")!=std::string::npos &&
          caption.find("1 input gaps marked")!=std::string::npos,
          "Matrix long-profile IQ overview ended at the raw capture history limit");
    const auto end=capture_cells*cell_samples;
    check(peak_visible(700,end),"Matrix IQ snapshot dropped an extrema peak older than the waterfall buffer");
    check(peak_visible(seam_peak,end),"Matrix IQ snapshot dropped an extrema peak where raw history begins");
    waterfall.select_row(200);
    check(waterfall.scope_caption().find("ending at sample 1178112")!=std::string::npos,
          "Matrix long-profile IQ overview did not stop at the selected capture row");
    waterfall.push_live(CaptureRow{});
    check(waterfall.history_size()==1 && waterfall.scope_caption().find("0.16 s history")!=std::string::npos &&
          waterfall.scope_caption().find("input gaps marked")==std::string::npos,
          "Matrix long-profile IQ overview reused capture history after a new sample origin");

    waterfall.clear();
    profile.copies=4;
    waterfall.configure_profile(profile);
    for(std::size_t i=0;i<capture_cells;++i) {
        if(i==seam_peak+2)push_capture(i,8.f);
        else push_capture(i,i==700||i==seam_peak?1.f:0.f);
    }
    waterfall.select_row(matrix_ui::Waterfall::history_capacity-1);
    const auto selected_end=(seam_peak+2)*cell_samples;
    check(peak_visible(700,selected_end) && peak_visible(seam_peak,selected_end),
          "Matrix IQ snapshot lost a peak or used samples after the selected cell at the history boundary");
}

void plot_zoom_keeps_the_inspected_capture_time() {
    using namespace matrix;
    Profile profile;
    profile.copies=1;
    matrix_ui::Waterfall waterfall;
    waterfall.configure_profile(profile);
    const auto normal_window=waterfall.scope_window_samples();

    CaptureRow capture;
    capture.power_db.fill(-25.f);
    capture.iq.fill(Sample{1,0});
    waterfall.push_live(capture);
    auto receipt=std::make_shared<Receipt>();
    receipt->decision=Decision::data;
    receipt->detector.resize(profile.tone_count());
    receipt->detector.front().position=176;
    receipt->detector.front().corrected_phase=.25f;
    auto& tone=receipt->scope_tones.emplace_back();
    tone.first_sample=cell_samples*3/4;
    tone.end_sample=tone.first_sample+cell_samples;
    tone.position=176;
    tone.expected_phase=0;
    tone.iq.fill(Sample{1,0});
    waterfall.push(receipt);
    waterfall.select_row(0);
    const auto end=waterfall.selected_capture_end();
    check(waterfall.tone_caption(true).starts_with("Captured IQ"),
          "Normal Matrix Auto scope showed a tone that straddled the cursor");

    waterfall.set_zoom(1);
    check(waterfall.scope_window_samples()==normal_window/2&&
          waterfall.history_viewport_rows()==64&&waterfall.selected_capture_end()==end&&
          waterfall.tone_caption(true).starts_with("Tone 1"),
          "Matrix zoom changed the selected time or skipped a visible part of the fitted tone");
    capture.first_sample=cell_samples;
    waterfall.push_live(capture);
    check(waterfall.selected_capture_end()==end&&waterfall.selected_row()==1,
          "New capture moved the zoomed Matrix inspection cursor");

    waterfall.set_zoom(waterfall.maximum_zoom()+1);
    check(waterfall.zoom()==waterfall.maximum_zoom()&&
          waterfall.scope_window_samples()>=profile.tone_samples()/2&&
          waterfall.scope_window_samples()<profile.tone_samples()&&
          waterfall.phase_caption().ends_with("0.10 s window"),
          "Matrix zoom did not limit the physical aperture to part of one original tone");
    const auto paint=[](const BitmapSource& source) {
        constexpr unsigned width=32,height=20;
        BitmapImage image(width,height);
        source.paint(full_bitmap_request(width,height,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        return image;
    };
    const auto phase_image=paint(waterfall.phase_source());
    bool selected_phase_at_cursor=false;
    for(unsigned row=0;row<20;++row) {
        const auto offset=3*(row*32+31);
        const auto& rgb=phase_image.pixels();
        selected_phase_at_cursor|=rgb[offset]==241&&rgb[offset+1]==187&&rgb[offset+2]==94;
    }
    check(selected_phase_at_cursor,"Matrix zoom phase plot did not mark its selected tone at the cursor");
    waterfall.set_view(matrix_ui::WaterfallView::fft_power);
    const auto waterfall_image=paint(waterfall.source());
    const auto& fft=waterfall_image.pixels();
    constexpr auto inspect=3*(14*32+8);
    check(fft[inspect]>75&&fft[inspect+2]>130&&fft[inspect]!=175,
          "Matrix zoom hid the FFT under the selected waterfall row outline");
    constexpr unsigned iq_width=640,iq_height=20;
    BitmapImage iq(iq_width,iq_height);
    waterfall.scope_source(iq_width,iq_height).paint(full_bitmap_request(iq_width,iq_height,false,true),
        [&](unsigned x,unsigned y,PixelBlock block){iq.blit(x,y,block);});
    const auto& samples=iq.pixels();
    for(unsigned column=0;column<iq_width;++column) {
        const auto offset=3*(2*iq_width+column);
        check(samples[offset]==144&&samples[offset+1]==200&&samples[offset+2]==152,
              "Matrix IQ zoom left gaps inside a captured sample interval");
    }

    waterfall.set_zoom(0);
    waterfall.set_follow(true);
    check(waterfall.scope_window_samples()==normal_window&&
          waterfall.history_viewport_rows()==matrix_ui::Waterfall::live_viewport_rows&&
          waterfall.selected_capture_end()==2*cell_samples,
          "Matrix zoom reset did not restore the normal moving viewport");

    matrix_ui::Waterfall replay;
    replay.configure_profile(profile);
    auto recorded=std::make_shared<Receipt>();
    recorded->detector.resize(profile.tone_count());
    recorded->scope_sample_count=2*cell_samples;
    recorded->scope_iq.push_back({-1.f,1.f,0.f,0.f});
    replay.push(recorded);
    replay.set_zoom(replay.maximum_zoom());
    replay.select_row(replay.history_size()-1);
    const auto before_bin_end=paint(replay.scope_source());
    replay.select_row(replay.history_size()-2);
    const auto after_bin_end=paint(replay.scope_source());
    constexpr auto sample_pixel=3*(2*32+16);
    check(before_bin_end.pixels()[sample_pixel]!=144&&after_bin_end.pixels()[sample_pixel]==144&&
          after_bin_end.pixels()[sample_pixel+1]==200,
          "Matrix replay zoom showed extrema from a bin that had not ended at the cursor");

    profile.copies=64;
    profile.cells_per_tone=32;
    waterfall.configure_profile(profile);
    waterfall.set_zoom(waterfall.maximum_zoom());
    check(waterfall.zoom()>12&&waterfall.scope_window_samples()>=cell_samples/2&&
          waterfall.scope_window_samples()<cell_samples,
          "Matrix long-word zoom could not reach an 80 ms scope cycle within a held tone");
}

void iq_scope_keeps_its_time_scale() {
    using namespace matrix;
    constexpr unsigned width=576,height=64;
    Profile profile;
    profile.copies=1;
    matrix_ui::Waterfall waterfall;
    waterfall.configure_profile(profile);
    const auto trace_columns=[&] {
        BitmapImage image(width,height);
        waterfall.scope_source(width,height).paint(full_bitmap_request(width,height,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        std::vector<bool> columns(width);
        const auto& pixels=image.pixels();
        for(unsigned x=0;x<width;++x) {
            const auto offset=3*(8*width+x);
            columns[x]=pixels[offset]==144&&pixels[offset+1]==200&&pixels[offset+2]==152;
        }
        return columns;
    };
    const auto word=profile.block_samples();
    const auto window=word+word/5;
    const auto pixel_from_right=[&](std::size_t samples_back){return (window-samples_back)*width/window;};
    const auto empty=trace_columns();
    check(std::ranges::none_of(empty,[](bool painted){return painted;}), "Matrix scope painted samples before capture");
    CaptureRow row;
    for(std::size_t i=0;i<row.iq.size();++i)row.iq[i]=Sample(i%2?1.f:-1.f,0.f);
    waterfall.push_live(row);
    const auto first=trace_columns();
    const auto first_column=pixel_from_right(cell_samples);
    check(!first[first_column-1]&&first[first_column+1]&&first.back(),
          "Matrix scope stretched the first capture across the fixed time window");
    row.first_sample=2*cell_samples;
    row.gap_before=true;
    waterfall.push_live(row);
    const auto later=trace_columns();
    check(later[pixel_from_right(5*cell_samples/2)]&&!later[pixel_from_right(3*cell_samples/2)]&&
          later[pixel_from_right(cell_samples/2)]&&!later[pixel_from_right(7*cell_samples/2)],
          "Matrix scope stretched history or filled an unobserved capture interval");
    waterfall.select_row(1);
    check(trace_columns()==first,"Matrix scope changed time scale when selecting retained history");

    waterfall.clear();
    auto receipt=std::make_shared<Receipt>();
    receipt->detector.resize(1);
    receipt->scope_first_sample=100*cell_samples;
    receipt->scope_sample_count=cell_samples;
    receipt->scope_iq.assign(16,Receipt::ScopeBin{-1.f,1.f,0.f,0.f});
    waterfall.push(receipt);
    const auto replay=trace_columns();
    // A recorded extrema bin can overlap the first partial pixel even when
    // that pixel contains only one raw sample.
    check(!replay[first_column-1]&&std::equal(replay.begin()+first_column+1,replay.end(),first.begin()+first_column+1),
          "Matrix replay stretched the available portion of a short received scope segment");
}

const ui::Control& matrix_control(ui::Field field) {
    for (const auto& control : ui::matrix_screen())
        if (control.field == field) return control;
    throw std::runtime_error("Missing Matrix control declaration");
}

const ui::Control& matrix_page_control(ui::Field field, ui::Page page) {
    for (const auto& control : ui::matrix_screen())
        if (control.field == field && control.page == page) return control;
    throw std::runtime_error("Missing Matrix page control declaration");
}

const ui::Control& matrix_page_action(ui::Command command, ui::Page page) {
    for (const auto& control : ui::matrix_screen())
        if (control.command == command && control.page == page) return control;
    throw std::runtime_error("Missing Matrix page action declaration");
}

const ui::Control& matrix_bitmap(ui::Bitmap bitmap) {
    for (const auto& control : ui::matrix_screen())
        if (control.page == ui::Page::console && control.kind == ui::Kind::bitmap &&
            control.bitmap == bitmap) return control;
    throw std::runtime_error("Missing Matrix Console bitmap declaration");
}

const ui::Control& matrix_page_bitmap(ui::Bitmap bitmap, ui::Page page) {
    for (const auto& control : ui::matrix_screen())
        if (control.page == page && control.kind == ui::Kind::bitmap && control.bitmap == bitmap)
            return control;
    throw std::runtime_error("Missing Matrix page bitmap declaration");
}

const ui::Control& matrix_console_field(ui::Field field) {
    return matrix_page_control(field, ui::Page::console);
}

std::vector<unsigned char> render_matrix_bitmap(Application& app, ui::Bitmap bitmap) {
    const auto& control=matrix_bitmap(bitmap);
    auto image=BitmapImage(128,128,PixelFormat::gray8);
    app.bitmap(control,128).source.paint(full_bitmap_request(128,128,false,true),
        [&](unsigned x,unsigned y,PixelBlock block) {image.blit(x,y,block);});
    return image.pixels();
}

const ui::Control& matrix_console_command(ui::Command command) {
    return matrix_page_action(command, ui::Page::console);
}

std::string matrix_fsk_prefix(const matrix::Profile& profile) {
    return "FSK "+launch_command::format_number(profile.fsk_rate_hz())+
        " Hz rate / "+launch_command::format_number(profile.tone_spacing_hz())+" Hz spacing";
}

void matrix_pass_use_controls() {
    using F=ui::Field;
    using C=ui::Command;
    using namespace matrix_ui;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    const auto& use=get(F::satellite_pass_use);
    const auto& control=matrix_page_control(F::satellite_pass_use,ui::Page::matrix_satellite);
    check(control.kind==ui::Kind::choice&&control.developer_only&&use.visible&&
          use.selected=="auto"&&use.options.size()==pass_word_floors.size()+2&&
          use.options[0].label=="Auto · 50%"&&use.options[1].id=="shortest"&&
          !panel.select(F::satellite_pass_use,"17"),"Invalid LEO Pass use declaration or defaults");
    for(std::size_t i=0;i<pass_word_floors.size();++i)
        check(use.options[i+2].id==std::to_string(pass_word_floors[i]),
              "A scheduled word floor is missing from the matching receiver choices");

    // Reserve the known RS-44 overhead geometry without opening hardware.
    get(F::matrix_source).selected="live";
    const auto elements=satellite::builtin_elements().at(44909);
    const satellite::Orbit orbit(elements.line1,elements.line2);
    const auto utc=orbit.epoch_utc();
    const auto poll=[&]{panel.poll(utc,true,false,false);};
    poll();
    const auto point=orbit.at(utc,{}).value();
    get(F::satellite_latitude).text=std::to_string(point.latitude_deg);
    get(F::satellite_longitude).text=std::to_string(point.longitude_deg);
    check(panel.activate(C::satellite_set_site)&&panel.select(F::satellite_target,"mode-0")&&
          panel.select(F::satellite_operation,"track"),"Pass use fixture could not track RS-44");
    poll();
    const auto calendars=panel.receive_plans();
    check(panel.automatic_pass_rx()&&calendars.size()>1&&calendars.size()<=7&&
          panel.tracking_interruption().minimum_word_seconds>0&&
          std::ranges::all_of(calendars,[&](const auto& plan){
              return plan.fits&&plan.profile.coded_mfsk&&plan.profile.address_mode==matrix::AddressMode::utc&&
                  plan.profile.absolute_carrier_hz==panel.channel()&&plan.search.quiet_slots==matrix::satellite_quiet_slots;
          }),"LEO Auto did not expose its public UTC calendars for live tracking");
    check(panel.queue_live(utc,1,0,true)&&panel.pending()->pass_target_seconds>0&&
          panel.pending()->link.inputs.reserve_db==3.&&panel.receive_plans().empty(),
          "Scheduling did not reserve a single Auto waveform");
    poll();
    const auto& scheduled=panel.pending()->link.plan.profile;
    check(panel.tracking_interruption()==panel.pending()->link.inputs.interruption&&
          std::ranges::any_of(calendars,[&](const auto& plan) {
              return plan.profile.waveform==scheduled.waveform&&plan.profile.copies==scheduled.copies&&
                     plan.profile.mfsk_looks==scheduled.mfsk_looks;
          })&&get(F::satellite_status).text.find("Peer RX · Auto or ")!=std::string::npos,
          "Scheduled LEO Auto is outside the listening set or omitted the matching peer instructions");
    panel.finish_transfer();
    poll();
    check(panel.receive_plans().size()==calendars.size(),"Auto RX did not resume after cancelling a scheduled pass");
    check(panel.select(F::satellite_pass_use,"30")&&panel.receive_plans().empty()&&
          panel.tracking_interruption().minimum_word_seconds==30&&
          panel.tracking_interruption().gap_seconds==10,"Manual word floor lost the relay gap or did not reach RX");
    check(panel.select(F::satellite_pass_use,"shortest")&&panel.receive_plans().empty()&&
          !panel.tracking_interruption().minimum_word_seconds&&
          panel.select(F::satellite_pass_use,"auto")&&panel.select(F::satellite_relay_gaps,"off"),
          "Could not restore shortest LEO tracking");
    poll();
    check(panel.receive_plans().empty()&&panel.queue_live(utc,1,0,true)&&!panel.pending()->pass_target_seconds&&
          !panel.pending()->link.inputs.interruption.minimum_word_seconds&&
          !panel.select(F::satellite_pass_use,"30"),"Relay gaps Off extended Auto or allowed a scheduled change");
    panel.finish_transfer();
    check(panel.select(F::satellite_relay_gaps,"auto")&&panel.select(F::satellite_pass_use,"30")&&
          panel.select(F::satellite_margin,"13"),
          "Could not restore a fixed LEO word duration");
    poll();
    // At 13 dB reserve the 30 s floor does not fit this overhead track
    // with two installed 0 dBi verticals. Retain the same floor and reserve.
    check(!panel.queue_live(utc,1,0,true)&&!panel.pending()&&
          panel.select(F::satellite_gain,"0"),"A weak Auto path was booked or numeric zero was lost");
    poll();
    check(!panel.queue_live(utc,1,0,true)&&!panel.pending()&&
          panel.select(F::satellite_gain,"5"),"Zero gain bypassed the installed vertical losses");
    poll();
    check(panel.queue_live(utc,1,0,true)&&panel.pending()->link.inputs.interruption.minimum_word_seconds==30&&
          panel.pending()->link.inputs.reserve_db==13.&&panel.pending()->min_margin_db>=13.&&
          panel.pending()->link.relay.uplink_station_loss_db>=3.&&
          panel.pending()->link.relay.downlink_station_loss_db>=3.,
          "The scheduled profile ignored the selected word floor");
    poll();
    check(panel.tracking_interruption()==panel.pending()->link.inputs.interruption&&
          get(F::satellite_status).text.find("Peer RX · 30 s/word · Auto C/N₀")!=std::string::npos&&
          !use.enabled,"Scheduled pass lost its RX floor, peer instructions or edit lock");
    panel.finish_transfer();
    check(panel.select(F::satellite_orbit,"geo")&&!use.visible&&
          !panel.select(F::satellite_pass_use,"shortest")&&!panel.tracking_interruption().minimum_word_seconds&&
          panel.select(F::satellite_orbit,"leo")&&use.visible&&use.selected=="30",
          "A LEO pass duration leaked into GEO or vanished on return");
}

void matrix_satellite_no_pass_diagnostics() {
    using F=ui::Field;
    using C=ui::Command;
    using namespace matrix_ui;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="live";
    panel.poll(1'800'000'000.,true,false,false);
    const auto draft=panel.prediction_draft();
    const auto elements=draft.current?draft.current->elements.at(39444):satellite::builtin_elements().at(39444);
    const satellite::Orbit orbit(elements.line1,elements.line2);
    const double utc=orbit.epoch_utc();
    const auto point=orbit.at(utc,{}).value();
    panel.poll(utc,true,false,false);
    get(F::satellite_latitude).text=std::to_string(point.latitude_deg);
    get(F::satellite_longitude).text=std::to_string(point.longitude_deg);
    const auto catalog=satellite::catalog();
    const auto found=std::ranges::find(catalog,39444,&satellite::Mode::norad);
    check(found!=catalog.end(),"AO-73 missing from satellite diagnostic fixture");
    const auto index=static_cast<std::size_t>(found-catalog.begin());
    check(panel.activate(C::satellite_set_site)&&
          panel.select(F::satellite_target,"mode-"+std::to_string(index))&&
          panel.select(F::satellite_operation,"track")&&
          panel.select(F::satellite_bands,"microwave"),
          "Could not configure the selected-target no-pass diagnostic");
    panel.poll(utc,true,false,false);
    const auto& status=get(F::satellite_status).text;
    // "Incl. microwave" still includes UHF. It cannot exclude AO-73.
    check(status.find("AO-73 U/v")!=std::string::npos&&
          status.find("outside the selected frequency range")==std::string::npos&&
          status.find("No eligible pass. Select a target")==std::string::npos,
          "An in-band AO-73 target was incorrectly excluded");
    check(panel.select(F::satellite_bands,"amateur"),"Could not enable AO-73's operating band");
    panel.poll(utc-8*86400.,true,false,false);
    check(get(F::satellite_status).text.find("elements are from the future")!=std::string::npos,
          "A future element epoch was not distinguished from stale predictions");
    panel.poll(utc+8*86400.,true,false,false);
    check(get(F::satellite_status).text.find("elements are over seven days old")!=std::string::npos,
          "Old elements were not reported with the stale prediction guidance");
}

void matrix_clock_sync_controls() {
    using F=ui::Field;
    using namespace std::chrono_literals;
    Application app({.simulation_only=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);
    app.toggle(F::developer_mode,true);
    const auto settle=[&] {
        const auto deadline=std::chrono::steady_clock::now()+2s;
        while(app.field(F::matrix_link_status).text=="Applying…"&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        return app.field(F::matrix_link_status).text;
    };
    const auto options=[&](F field,std::initializer_list<const char*> expected) {
        const auto& state=app.field(field);
        check(app.control(matrix_console_field(field)).visible&&state.text=="Default"&&state.options.size()==expected.size(),
              "Matrix timing controls did not start at Default with the expected presets");
        std::size_t i=0;
        for(const auto* value:expected) {
            check(state.options[i].id==value&&state.options[i].label==value,"Matrix timing presets were out of order");
            ++i;
        }
    };
    options(F::matrix_clock_accuracy,{"Default","0.1ms","1ms","10ms"});
    options(F::matrix_clock_region,{"Default","1ms","10ms","20ms","75ms","150ms","400ms"});
    options(F::matrix_clock_offset,{"Default","0ms","1ms","2ms","3ms","4ms","5ms","2564ms"});
    options(F::matrix_audio_error,{"Default","0ms","1ms","3ms","10ms","20ms","30ms","50ms","70ms","100ms","200ms","500ms"});
    const auto settings=[&] {return launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);};
    const auto oscillators=settings();
    const auto initial_command=app.field(F::matrix_link_command).text;
    app.preset(matrix_console_field(F::matrix_clock_accuracy),"0.1ms");
    check(settle().starts_with("Accepted"),"Matrix clock accuracy was not applied");
    app.edit(F::matrix_clock_region,"250us");
    app.edit(F::matrix_clock_offset,"2s");
    app.preset(matrix_console_field(F::matrix_audio_error),"0ms");
    check(settle().starts_with("Accepted"),"Matrix custom timing values were not applied");
    auto timing=settings();
    check(timing.clock_sync&&clock_sync::parse(*timing.clock_sync)==clock_sync::Policy{.accuracy_seconds=.0001,.region_seconds=.00025,.offset_seconds=2}&&
          timing.audio_error=="0ms"&&timing.baseband_oscillator==oscillators.baseband_oscillator&&
          timing.shift_oscillator==oscillators.shift_oscillator,"Matrix timing export lost units, zero, or changed oscillator references");
    app.edit(F::matrix_audio_error,"61s");
    check(settle().starts_with("Rejected")&&settings()==timing,"Invalid Matrix audio allowance replaced the accepted settings");
    app.edit(F::matrix_link_command,"--audio-error 12ns");
    app.activate(matrix_console_command(ui::Command::matrix_load_link_command));
    check(settle().starts_with("Accepted")&&settings().clock_sync==timing.clock_sync&&
          settings().audio_error==clock_sync::duration_text(clock_sync::duration("12ns")),
          "Partial Matrix timing import did not preserve the other clock settings");
    const auto all_defaults=[&] {
        return app.field(F::matrix_clock_accuracy).text=="Default"&&app.field(F::matrix_clock_region).text=="Default"&&
               app.field(F::matrix_clock_offset).text=="Default"&&app.field(F::matrix_audio_error).text=="Default";
    };
    const auto timing_command=app.field(F::matrix_link_command).text;
    app.edit(F::matrix_link_command,initial_command);
    app.activate(matrix_console_command(ui::Command::matrix_load_link_command));
    check(settle().starts_with("Accepted")&&all_defaults(),"Complete Matrix import kept stale timing guidance");
    for(const auto field:{F::matrix_clock_accuracy,F::matrix_clock_region,F::matrix_clock_offset,F::matrix_audio_error}) {
        app.edit(F::matrix_link_command,timing_command);
        app.activate(matrix_console_command(ui::Command::matrix_load_link_command));
        check(settle().starts_with("Accepted")&&!all_defaults(),"Complete Matrix import lost timing guidance");
        app.preset(matrix_console_field(field),"Default");
        check(settle().starts_with("Accepted")&&all_defaults()&&settings().audio_error=="default"&&
              settings().clock_sync=="default","Default did not reset all Matrix timing fields");
    }
}

void matrix_auxiliary_history() {
    using namespace matrix;
    matrix_ui::MessageHistory history;
    ui::FieldState signals,detail;
    Receipt receipt;
    receipt.decision=Decision::data;
    receipt.payload=0x155;
    history.accept(receipt,signals,detail,7,8000);
    check(signals.records.size()==1,"Matrix DATA history missing before Auxiliary observation");
    const auto data_id=signals.records.front().id;
    AuxiliaryObservation observation;
    observation.first_sample=1600;
    observation.frequency_hz=3050.25;
    observation.power_db=-32.5;
    observation.callsign="K1<TEST>\nRX";
    history.accept_auxiliary(observation,signals,detail,7,8000);
    check(signals.records.size()==2&&signals.records.front().id==data_id,
          "Auxiliary observation replaced the active Matrix DATA history");
    const auto& auxiliary=signals.records.back();
    check(auxiliary.cells[1].text=="@0.20 s"&&auxiliary.cells.back().text.ends_with("Callsign · K1_TEST_ RX")&&
          std::ranges::any_of(auxiliary.cells,[](const auto& cell) {
        return cell.text.find("Auxiliary")!=std::string::npos;
    }),"Auxiliary observation missing its signal-browser label");
    history.select(auxiliary.id,signals,detail);
    check(detail.text.find("unauthenticated")!=std::string::npos&&
          detail.text.find("Hz")!=std::string::npos&&
          detail.text.find("<")==std::string::npos&&detail.text.find(">")==std::string::npos,
          "Auxiliary observation omitted its measured frequency or bypassed received-text filtering");
    observation.callsign="K1TEST";
    history.accept_auxiliary(observation,signals,detail,7,8000);
    check(signals.records.size()==3,
          "Distinct received Auxiliary callsigns were merged");
    const auto decoded_beacon_id=signals.records.back().id;
    history.select(decoded_beacon_id,signals,detail);
    observation.callsign.clear();
    observation.integration_samples=819200;
    history.accept_auxiliary(observation,signals,detail,7,8000);
    check(signals.records.size()==3&&detail.text.find("Last decoded callsign K1TEST")!=std::string::npos,
          "An unresolved beacon erased or misidentified the previous Auxiliary callsign");
    check(detail.text.find("over 102.4 s")!=std::string::npos&&
          detail.text.find("Callsign unresolved")!=std::string::npos&&
          detail.text.find("Observation at 0.200 s")!=std::string::npos,
          "A multi-record Auxiliary measurement appeared to be instantaneous");
    observation.integration_samples=0;
    observation.callsign_decoded=true;
    history.accept_auxiliary(observation,signals,detail,7,8000);
    check(detail.text.find("Blank callsign")!=std::string::npos&&
          detail.text.find("Last decoded callsign K1TEST")!=std::string::npos,
          "Matrix did not distinguish a decoded blank callsign from an unresolved beacon");
    observation.callsign_decoded=false;
    const auto beacon_id=signals.records.back().id;
    receipt.ordinal=1;
    receipt.decision=Decision::complete;
    history.accept(receipt,signals,detail,7,8000);
    const auto message=encode_message(MessageKind::text,Bytes{'H','e','l','l','o'});
    for(const auto word:message) {
        receipt.decision=Decision::data;
        receipt.payload=word;
        ++receipt.ordinal;
        history.accept(receipt,signals,detail,7,8000);
    }
    receipt.decision=Decision::complete;
    ++receipt.ordinal;
    history.accept(receipt,signals,detail,7,8000);
    history.select(beacon_id,signals,detail);
    check(detail.text.find("K1TEST")!=std::string::npos,
          "Received DATA text erased the independent Auxiliary callsign");

    // A new capture generation with unresolved metadata must leave the
    // previous decoded beacon available without attributing it to the new one.
    observation.first_sample=3200;
    history.accept_auxiliary(observation,signals,detail,8,8000);
    const auto unresolved_id=signals.records.back().id;
    history.select(unresolved_id,signals,detail);
    check(detail.text.find("K1TEST")==std::string::npos,
          "An unresolved beacon inherited a different capture generation's callsign");
    for(std::size_t i=0;i<matrix_ui::MessageHistory::maximum_records+5;++i) {
        receipt.decision=Decision::data;
        receipt.payload=0x155;
        ++receipt.ordinal;
        history.accept(receipt,signals,detail,8,8000);
        receipt.decision=Decision::complete;
        ++receipt.ordinal;
        history.accept(receipt,signals,detail,8,8000);
    }
    check(signals.records.size()==matrix_ui::MessageHistory::maximum_records&&
          std::ranges::any_of(signals.records,[&](const auto& row){return row.id==beacon_id;}),
          "DATA rollover discarded the last decoded Auxiliary callsign");
    history.select(beacon_id,signals,detail);
    check(detail.text.find("K1TEST")!=std::string::npos,
          "The retained Auxiliary callsign cannot be selected after DATA rollover");
    history.erase_selected(signals,detail);
    check(std::ranges::none_of(signals.records,[&](const auto& row){return row.id==beacon_id;}),
          "Deleting the retained Auxiliary record did not remove it");
    history.clear(signals,detail);
    check(signals.records.empty()&&signals.selected.empty()&&detail.text.empty(),
          "Clearing Matrix history left an Auxiliary observation");
}

void matrix_carrier_console_controls() {
    using F=ui::Field;
    using C=ui::Command;
    Application app({.simulation_only=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);
    const auto& power=matrix_console_field(F::matrix_carrier_power);
    const auto& ratio=matrix_console_field(F::matrix_carrier_ratio);
    const auto& call=matrix_console_field(F::matrix_carrier_callsign);
    const auto& aux=matrix_console_field(F::matrix_aux_only);
    const auto& status=matrix_console_field(F::matrix_carrier_status);
    check(app.control(power).visible&&app.control(ratio).visible&&app.control(call).visible&&
          app.control(aux).visible&&app.control(status).visible&&call.kind==ui::Kind::text&&call.byte_limit==16,
          "Matrix Console omitted the Helper Carrier row");
    std::vector<std::string> aux_ids;
    for(const auto& option:app.field(F::matrix_aux_only).options)aux_ids.push_back(option.id);
    check(aux_ids==std::vector<std::string>{"Off","+3dB","-3dB","-20dB","40W","4W","100mW","2mW"},
          "Matrix Aux only choices changed");
    app.select(F::matrix_profile,"auto");
    app.select(F::matrix_fhss,"fake-fcc");
    app.edit(F::matrix_carrier_callsign,"K1TEST");
    check(app.field(F::matrix_carrier_status).text.find("Beacon off")!=std::string::npos,
          "Matrix callsign alone failed to explain that the beacon is off");
    app.select(F::matrix_carrier_power,"40");
    app.select(F::matrix_carrier_ratio,"20");
    check(app.field(F::matrix_carrier_power).enabled&&app.field(F::matrix_carrier_ratio).enabled&&
          app.field(F::matrix_carrier_callsign).enabled,
          "Matrix Helper controls were gated with Auto and FHSS");
    const auto command=[&] {return launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);};
    auto paired=command();
    check(paired.helper_power_w==40&&paired.helper_ratio_limit_db==20&&paired.helper_callsign=="K1TEST",
          "Matrix Helper settings were not saved in the link command");
    app.select(F::matrix_aux_only,"-20dB");
    check(!app.field(F::matrix_carrier_power).enabled&&!app.field(F::matrix_carrier_ratio).enabled&&
          app.field(F::matrix_carrier_callsign).enabled&&command().aux_only=="-20dB",
          "Matrix Aux only did not disable the pilot controls");
    app.select(F::matrix_aux_only,"Off");
    check(app.field(F::matrix_carrier_power).enabled&&app.field(F::matrix_carrier_ratio).enabled&&
          app.field(F::matrix_carrier_power).selected=="40"&&app.field(F::matrix_carrier_ratio).selected=="20",
          "Matrix Aux only discarded the saved pilot settings");
    app.edit(F::matrix_carrier_callsign,"");
    auto blank=command();
    check(blank.helper_callsign.has_value()&&blank.helper_callsign->empty(),
          "Matrix failed to save an explicitly blank callsign");
    app.toggle(F::developer_mode,true);
    app.select(F::matrix_carrier_power,"4");
    app.edit(F::matrix_carrier_callsign,"W1OTHER");
    app.select(F::matrix_aux_only,"4W");
    app.edit(F::matrix_link_command,launch_command::format_matrix_link(blank));
    app.activate(matrix_console_command(C::matrix_load_link_command));
    check(command()==blank&&app.field(F::matrix_carrier_power).selected=="40"&&
          app.field(F::matrix_carrier_ratio).selected=="20"&&
          app.field(F::matrix_carrier_callsign).text.empty()&&app.field(F::matrix_aux_only).selected=="Off",
          "Matrix Helper command import did not restore blank callsign and power settings");
    app.close();
}

bool tab_visible(const Application& app,ui::Page page) {
    const auto size=app.window_sizing();
    return std::ranges::any_of(app.tab_layout(size.min_width,size.min_height),
        [page](const auto& tab){return tab.page==page&&tab.visible;});
}

void matrix_fhss_controls_and_link_round_trip() {
    using F=ui::Field;
    using C=ui::Command;
    constexpr auto page=ui::Page::matrix_fhss;
    Application app({.simulation_only=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);
    const auto& hopping=matrix_console_field(F::matrix_fhss);
    const auto& dwell=matrix_console_field(F::matrix_fhss_dwell);
    const auto& list=matrix_page_control(F::matrix_fhss_list,page);
    const auto& status=matrix_page_control(F::matrix_fhss_status,page);
    const auto& apply=matrix_page_action(C::matrix_fhss_apply,page);
    const auto ids=[](const auto& options) {
        std::vector<std::string> result;
        for(const auto& option:options)result.push_back(option.id);
        return result;
    };
    check(app.control(hopping).visible&&app.control(dwell).visible&&
          app.field(F::matrix_fhss).selected=="off"&&app.field(F::matrix_fhss_dwell).selected=="auto"&&
          ids(app.field(F::matrix_fhss).options)==std::vector<std::string>{"off","fake-fcc","fake-eu","fake-list"}&&
          ids(app.field(F::matrix_fhss_dwell).options)==std::vector<std::string>{"auto","0.4","1","2","4","10","20","40"},
          "Matrix Console omitted FHSS choices or changed the defaults");
    const auto sizing=app.window_sizing();
    check(!tab_visible(app,page)&&!tab_visible(app,ui::Page::matrix_test_suite),
          "Matrix exposed unused FHSS or developer tabs");
    app.toggle(F::developer_mode,true);
    const auto tabs=app.tab_layout(sizing.min_width,sizing.min_height);
    const auto suite=std::find_if(tabs.begin(),tabs.end(),[](const auto& t){return t.visible&&t.page==ui::Page::matrix_test_suite;});
    check(!tab_visible(app,page)&&suite!=tabs.end(),
          "Matrix showed FHSS without a list or hid Test Suites in Developer mode");
    app.toggle(F::developer_mode,false);

    const auto command=[&] {return launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);};
    const auto initial=command();
    const auto initial_ratio=app.field(F::matrix_observer_ratio).text;
    app.select(F::matrix_fhss,"fake-list");
    check(app.field(F::matrix_fhss).selected=="fake-list"&&tab_visible(app,page)&&command()==initial&&
          app.field(F::matrix_observer_ratio).text==initial_ratio&&
          app.field(F::matrix_link_status).text=="Apply a list",
          "An empty Matrix FHSS list did not open the editor without replacing the accepted link");
    app.select_page(page);
    check(app.field(F::matrix_fhss_status).text.find("Apply list")!=std::string::npos,
          "Matrix FHSS did not explain how to apply an empty list");
    app.select(F::matrix_fhss,"fake-eu");
    check(!tab_visible(app,page)&&app.page()==ui::Page::console,
          "Matrix FHSS did not return to Console when the EU schedule hid its tab");
    app.select(F::matrix_fhss_dwell,"4");
    const auto named=command();
    const auto named_ratio=app.field(F::matrix_observer_ratio).text;
    app.select(F::matrix_fhss,"fake-list");
    check(named.fhss=="fake-eu"&&named.fhss_lower=="0"&&named.fhss_upper=="Auto"&&
          app.field(F::matrix_fhss).selected=="fake-list"&&tab_visible(app,page)&&command()==named&&
          named_ratio.starts_with("Observer/RX ≈")&&app.field(F::matrix_observer_ratio).text==named_ratio&&
          app.field(F::matrix_link_status).text=="Apply a list"&&
          app.field(F::matrix_console_status).text.find("200 RF channels")!=std::string::npos,
          "An empty FHSS list appeared to replace the selected EU schedule");
    app.select_page(page);
    check(app.control(list).visible&&app.control(status).visible&&app.control(apply).enabled&&
          list.multiline&&list.scrollable&&list.byte_limit==16384&&
          app.field(F::matrix_fhss_status).text.find("RF")!=std::string::npos&&
          (app.field(F::matrix_fhss_status).text.find("dwell")!=std::string::npos||
           app.field(F::matrix_fhss_status).text.find("Dwell")!=std::string::npos),
          "Matrix FHSS page omitted the list editor or RF schedule");
    app.edit(F::matrix_fhss_list,"14 MHz, 14.01 MHz\n14.02 MHz");
    app.activate(apply);
    const auto accepted=command();
    const auto accepted_ratio=app.field(F::matrix_observer_ratio).text;
    check(app.field(F::matrix_fhss).selected=="fake-list"&&accepted.fhss=="fake-list"&&
          accepted.fhss_dwell=="4"&&accepted.fhss_list.has_value()&&
          accepted_ratio.starts_with("Observer/RX ≈")&&accepted_ratio!=named_ratio&&
          app.field(F::matrix_console_status).text.find("3 RF channels")!=std::string::npos,
          "Matrix FHSS list did not activate with the selected dwell");
    app.edit(F::matrix_fhss_list,"14 MHz, 14000 kHz");
    app.activate(apply);
    check(command()==accepted&&app.field(F::matrix_fhss).selected=="fake-list"&&
          !app.field(F::matrix_fhss_status).text.empty(),
          "Invalid Matrix FHSS list replaced the active schedule");
    app.edit(F::matrix_fhss_list,"");
    app.activate(apply);
    check(command()==accepted&&app.field(F::matrix_fhss).selected=="fake-list"&&
          app.field(F::matrix_observer_ratio).text==accepted_ratio&&
          app.field(F::matrix_fhss_status).text.find("3 RF channels")!=std::string::npos,
          "Clearing a Matrix FHSS draft discarded the applied three-channel schedule");
    app.select_page(ui::Page::console);
    app.select(F::matrix_fhss,"fake-eu");
    app.select(F::matrix_fhss,"fake-list");
    check(command()==accepted&&app.field(F::matrix_fhss).selected=="fake-list"&&
          app.field(F::matrix_fhss_list).text.empty()&&app.field(F::matrix_observer_ratio).text==accepted_ratio&&
          app.field(F::matrix_fhss_status).text.find("Using the last applied list")!=std::string::npos,
          "Matrix FHSS could not reuse the applied list after switching modes");
    app.select(F::matrix_fhss_dwell,"1");
    app.select(F::matrix_fhss,"off");
    app.toggle(F::developer_mode,true);
    app.edit(F::matrix_link_command,launch_command::format_matrix_link(accepted));
    app.activate(matrix_console_command(C::matrix_load_link_command));
    check(command()==accepted&&app.field(F::matrix_fhss).selected=="fake-list"&&
          app.field(F::matrix_fhss_dwell).selected=="4"&&tab_visible(app,page),
          "Matrix FHSS link settings did not round-trip");
    app.edit(F::matrix_link_command,
        "--modem matrix --tx-power 50mW --path-loss-db 107 --noise-dbm-hz -100 "
        "--extra-margin-db 3 --oscillator crystal --rf-oscillator ic-7100 "
        "--spread-preset hf-best --waveform auto --shift 175000 --carrier auto --fhss off");
    app.activate(matrix_console_command(C::matrix_load_link_command));
    check(!tab_visible(app,page),"Loading an FHSS Off link left the list tab visible");
    app.select(F::matrix_fhss,"fake-list");
    check(tab_visible(app,page),"Reusing an applied list did not restore its editor");
    app.toggle(F::developer_mode,false);
    check(tab_visible(app,page),"Matrix FHSS list editor incorrectly required Developer mode");
    app.select_page(page);
    std::string grid;
    for(unsigned i=0;i<448;++i)grid+=launch_command::format_number(159512.5+62.5*i)+"\n";
    app.edit(F::matrix_fhss_list,grid);
    app.activate(apply);
    const auto applied=command();
    const auto& detail=app.field(F::matrix_fhss_status).text;
    check(applied.fhss=="fake-list"&&applied.shift_hz==175000.&&
          detail.find("448 RF channels")!=std::string::npos&&
          applied.fhss_lower=="0"&&applied.fhss_upper=="Auto"&&
          detail.find("Nominal RF tone centers 175550–205425 Hz")!=std::string::npos&&
          detail.find("1937.5 Hz span per hop")!=std::string::npos,
          "Matrix did not account for the fixed audio IF and occupied tone positions in a supplied list");
    app.select_page(ui::Page::console);
    app.select(F::matrix_fhss,"off");
    check(!tab_visible(app,page),"Matrix FHSS remained visible after selecting Off");
    app.toggle(F::developer_mode,true);
    app.edit(F::matrix_link_command,launch_command::format_matrix_link(applied));
    app.activate(matrix_console_command(C::matrix_load_link_command));
    grid.pop_back();
    check(command()==applied&&app.field(F::matrix_fhss_list).text==grid,
          "Matrix changed or truncated a dense RF shift list on reload");
    auto imported=applied;
    imported.fhss_lower.reset();imported.fhss_upper.reset();
    app.edit(F::matrix_link_command,launch_command::format_matrix_link(imported));
    app.activate(matrix_console_command(C::matrix_load_link_command));
    check(command()==imported&&app.field(F::transceiver_fhss_lower).text=="-15487.5"&&
          detail.find("Original dial placement")!=std::string::npos&&
          detail.find("Nominal RF tone centers 160062.5–189937.5 Hz")!=std::string::npos,
          "An older peer's absolute list was re-anchored or displayed as 0 / Auto");
    app.close();
}

matrix::LinkPlan default_matrix_link_plan() {
    const matrix::Profile profile{.address_mode=matrix::AddressMode::utc};
    return matrix::plan_link({.transmit_dbm=10.*std::log10(2.),.path_loss_db=130.,
        .noise_dbm_hz=-137.,.reserve_db=10.,.shift_hz=14'000'000.,.baseband_oscillator="crystal",
        .shift_oscillator="ic-7100",.spread="ft8-disturbed"},profile);
}

void tone_scope_displays_the_measured_fixed_if() {
    using namespace datapump::matrix;
    ScopeTone tone;
    tone.end_sample=cell_samples;
    tone.position=176;
    tone.coherence=1;
    tone.expected_phase=0;
    const auto fill_if=[](ScopeTone& measured,Sample amplitude,Sample tail,std::size_t change,
                          std::uint32_t stride=16) {
        measured.if_sample_stride=stride;
        const auto duration=measured.end_sample-measured.first_sample;
        measured.if_samples.resize((duration+measured.if_sample_stride-1)/measured.if_sample_stride);
        for(std::size_t i=0;i<measured.if_samples.size();++i) {
            const auto cycles=measured.if_timebase.cycles_at(measured.first_sample)+
                measured.if_sample_offset(i)/measured.if_timebase.period_samples();
            const auto angle=2*std::numbers::pi*cycles;
            measured.if_samples[i]=(i<change?amplitude:tail)*Sample(std::polar(1.,angle));
        }
    };
    const auto constant_if=[&](ScopeTone& measured,Sample amplitude,std::uint32_t stride=16) {
        fill_if(measured,amplitude,amplitude,0,stride);
    };
    constant_if(tone,{1,0});
    constexpr unsigned width=160,height=60;
    const auto paint=[](std::vector<ScopeTone> observed,std::uint64_t end,std::uint64_t span=0,
                        bool allow_partial=false) {
        BitmapImage image(width,height);
        std::vector<std::shared_ptr<const ScopeTone>> captures;
        for(auto& item:observed)captures.push_back(std::make_shared<const ScopeTone>(std::move(item)));
        matrix_ui::transmit_tone_scope_source(std::move(captures),end,span?span:end,width,height,allow_partial)
            .paint(full_bitmap_request(width,height,false,true),
                   [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        return image;
    };
    const auto render=[&](const ScopeTone& observed) {return paint({observed},cell_samples);};
    const auto has_color=[](const BitmapImage& image,unsigned x,unsigned first,unsigned last,
                            std::array<unsigned char,3> color) {
        for(auto y=first;y<last;++y) {
            const auto pixel=(y*width+x)*3;
            const auto& data=image.pixels();
            if(data[pixel]==color[0]&&data[pixel+1]==color[1]&&data[pixel+2]==color[2])return true;
        }
        return false;
    };
    constexpr std::array<unsigned char,3> blue{108,174,255};
    constexpr std::array<unsigned char,3> amber_fill{64,39,8}, red_fill{107,16,12};
    constexpr std::array<unsigned char,3> measured_red{255,78,82}, impulse_red{255,107,91};
    constexpr unsigned upper=28, upper_end=32, lower=53, lower_end=57;
    constexpr unsigned center_crest=29;
    const auto pixel_at=[](const BitmapImage& image,unsigned x,unsigned y) {
        const auto offset=(y*width+x)*3;
        const auto& data=image.pixels();
        return std::array{data[offset],data[offset+1],data[offset+2]};
    };
    const auto luminance=[](const std::array<unsigned char,3>& color) {
        return 77u*color[0]+150u*color[1]+29u*color[2];
    };
    const auto scope_background_luminance=luminance({12,16,22});
    const auto red_ratio=[](const std::array<unsigned char,3>& color) {
        return static_cast<float>(color[0])/std::max(1u,static_cast<unsigned>(color[1]));
    };
    const auto has_warm=[&](const BitmapImage& image,unsigned x,unsigned first,unsigned last,
                            bool is_edge) {
        for(auto y=first;y<last;++y) {
            const auto color=pixel_at(image,x,y);
            if(color[0]>color[1]*1.15f&&color[0]>color[2]*1.15f&&color[0]>24&&
               (color[0]>220)==is_edge)return true;
        }
        return false;
    };
    const auto coherent=render(tone);
    check(has_color(coherent,2,upper,upper_end,blue)&&has_color(coherent,41,lower,lower_end,blue)&&
          has_color(coherent,82,upper,upper_end,blue)&&has_color(coherent,121,lower,lower_end,blue)&&
          !has_color(coherent,62,upper,upper_end,blue),
          "Matrix tone display did not draw 12.5 Hz at the captured time scale");
    for(unsigned x=0;x<width;++x)
        check(!has_warm(coherent,x,25,height,false)&&!has_warm(coherent,x,25,height,true),
              "Close Matrix phase agreement produced a visible color excursion");
    auto phase_at_edge=tone;
    phase_at_edge.expected_phase=std::numbers::pi_v<float>/2;
    constant_if(phase_at_edge,{0,1});
    const auto clean_edges=render(phase_at_edge);
    check(!has_warm(clean_edges,0,25,height,true)&&!has_warm(clean_edges,width-1,25,height,true),
          "Matrix scope extrapolated a clean waveform into an excursion outside its measured points");
    auto quadrature_error=tone;
    quadrature_error.if_samples.front()+=Sample{-.25f,1.7f};
    const auto amplitude_error=render(quadrature_error);
    check(pixel_at(amplitude_error,2,30)==amber_fill&&
          has_warm(amplitude_error,2,31,32,false)&&pixel_at(amplitude_error,2,31)!=red_fill&&
          pixel_at(amplitude_error,2,32)==measured_red,
          "Matrix scope did not distinguish a modest amplitude band from its red measured edge");

    // Two opposed measured excursions fall in the same resolved display
    // column, where their contributions at its center almost cancel.
    auto noisy=tone;
    noisy.coherence=.12f;
    noisy.if_samples[10]+=Sample{1,0};
    noisy.if_samples[11]-=Sample{3,0};
    auto decoded=std::make_shared<Receipt>();
    decoded->decision=Decision::data;
    decoded->payload=173;
    decoded->scope_tones.push_back(std::move(noisy));
    BitmapImage noisy_symbol(width,height);
    matrix_ui::tone_scope_source({decoded},cell_samples,6400,width,height)
        .paint(full_bitmap_request(width,height,false,true),
               [&](unsigned x,unsigned y,PixelBlock block){noisy_symbol.blit(x,y,block);});
    check(has_color(noisy_symbol,151,47,51,blue)&&
          has_color(noisy_symbol,151,30,42,measured_red)&&has_color(noisy_symbol,151,55,height,measured_red)&&
          has_warm(noisy_symbol,151,40,46,false)&&has_warm(noisy_symbol,151,51,57,false)&&
          red_ratio(pixel_at(noisy_symbol,151,38))>red_ratio(pixel_at(noisy_symbol,151,44))&&
          red_ratio(pixel_at(noisy_symbol,151,57))>red_ratio(pixel_at(noisy_symbol,151,52)),
          "Matrix scope lost the red edges or outward gradients of opposed measured samples in one column");
    auto peak=tone;
    peak.if_samples[9]*=9;
    const auto peaked=render(peak);
    check(has_color(peaked,46,45,height,measured_red)&&
          pixel_at(peaked,82,center_crest)==pixel_at(coherent,82,center_crest)&&
          !has_warm(peaked,82,25,height,false),
          "A strong Matrix sample either clipped against the reference or changed the remote comparison");
    auto held=tone;
    held.end_sample=2*cell_samples;
    constant_if(held,{1,0});
    const auto held_plot=paint({held},held.end_sample);
    check(has_color(held_plot,40,upper,upper_end,blue)&&has_color(held_plot,60,lower,lower_end,blue)&&
          has_color(held_plot,80,upper,upper_end,blue),
          "Matrix scope forced a fixed number of cycles into a longer held tone");
    const auto held_inset=paint({held},held.end_sample,32*cell_samples);
    check(has_color(held_inset,110,2,6,blue)&&has_color(held_inset,121,15,19,blue)&&
          has_color(held_inset,133,2,6,blue)&&!has_color(held_inset,133,24,height,blue),
          "Matrix held-tone detail did not show two resolved physical IF periods");
    const auto count_troughs=[&](const BitmapImage& image) {
        unsigned troughs=0;
        bool inside=false;
        for(unsigned x=0;x<width;++x) {
            const bool near_trough=has_color(image,x,lower,lower_end,blue);
            if(near_trough&&!inside)++troughs;
            inside=near_trough;
        }
        return troughs;
    };
    auto retimed=tone;
    constexpr std::uint32_t spacing_samples=255;
    retimed.if_timebase=ScopeTimebase{spacing_samples};
    // Use an exact capture-clock phase even where double precision cannot
    // distinguish consecutive absolute sample indices.
    retimed.first_sample=(std::numeric_limits<std::uint64_t>::max()/spacing_samples-2)*spacing_samples;
    for(const auto intervals:{1u,2u}) {
        const auto duration=intervals*spacing_samples;
        retimed.end_sample=retimed.first_sample+duration;
        constant_if(retimed,{1,0},8);
        check(count_troughs(paint({retimed},retimed.end_sample,duration))==2*intervals,
              "Matrix scope did not follow alternate recorded spacing and held duration on the capture clock");
    }
    const auto retimed_inset=paint({retimed},retimed.end_sample,32*cell_samples);
    check(has_color(retimed_inset,110,2,6,blue)&&has_color(retimed_inset,121,15,19,blue)&&
          has_color(retimed_inset,133,2,6,blue)&&!has_color(retimed_inset,133,24,height,blue),
          "Matrix detail inset did not show two cycles at the recorded scope frequency");

    // At the same screen resolution the shorter IF period needs an
    // envelope, while the adjoining longer period remains resolvable.
    retimed.first_sample=0;
    retimed.end_sample=spacing_samples;
    constant_if(retimed,{1,0},8);
    auto slow=tone;
    slow.if_timebase=ScopeTimebase{1024};
    slow.first_sample=retimed.end_sample;
    slow.end_sample=slow.first_sample+1024;
    constant_if(slow,{1,0},32);
    const auto mixed=paint({retimed,slow},slow.end_sample,4096);
    for(unsigned x=111;x<119;++x)
        check(!has_color(mixed,x,24,height,blue),
              "Matrix used a neighboring tone's longer IF period to resolve a dense trace");
    bool slow_resolved=false;
    for(unsigned x=122;x<width;++x)
        slow_resolved|=has_color(mixed,x,24,height,blue);
    check(slow_resolved,"Matrix hid a resolvable tone with a longer recorded IF period");
    auto next=tone;
    next.first_sample=cell_samples;
    next.end_sample=2*cell_samples;
    const auto same_phase=paint({tone,next},next.end_sample);
    check(has_color(same_phase,79,upper,upper_end,blue)&&has_color(same_phase,80,upper,upper_end,blue),
          "Matrix blue reference did not join tones with the same keyed phase");
    next.expected_phase=std::numbers::pi_v<float>;
    constant_if(next,{-1,0});
    const auto shifted=paint({tone,next},next.end_sample);
    check(has_color(shifted,80,lower,lower_end,blue)&&!has_color(shifted,80,upper,upper_end,blue),
          "Matrix blue reference did not show the intended keyed phase shift");
    const auto subpixel_shift=paint({tone,next},next.end_sample,2*cell_samples+4);
    check(has_color(subpixel_shift,80,lower,lower_end,blue)&&!has_color(subpixel_shift,80,upper,upper_end,blue),
          "Matrix scope joined different keyed tones within a shared boundary pixel");
    fill_if(tone,{1,0},{.25f,0},12);
    const auto faded=render(tone);
    const auto faded_fill=luminance(pixel_at(faded,82,35));
    check(has_color(faded,82,upper,upper_end,blue)&&
          faded_fill>scope_background_luminance&&faded_fill<luminance(amber_fill)&&
          has_color(faded,82,38,41,measured_red),
          "Matrix tone scope did not preserve the coherent reference across a measured fade");
    constant_if(tone,std::polar(1.f,.45f));
    const auto mild=render(tone);
    check(pixel_at(mild,21,45)==amber_fill&&has_warm(mild,21,46,49,false)&&
          pixel_at(mild,21,48)!=red_fill&&pixel_at(mild,21,49)==measured_red,
          "Matrix small excursions did not shade toward amber and draw a measured edge");
    constant_if(tone,{0,1});
    tone.impulses[0]={cell_samples/2,16};
    const auto disturbed=render(tone);
    const auto middle_fill=pixel_at(disturbed,2,36);
    const auto outer_fill=pixel_at(disturbed,2,42);
    const auto measured_edge=pixel_at(disturbed,2,45);
    const auto near_fill=pixel_at(disturbed,2,30);
    check(has_color(disturbed,2,upper,upper_end,blue)&&has_warm(disturbed,2,30,31,false)&&
          red_ratio(near_fill)<red_ratio(middle_fill)&&red_ratio(middle_fill)<red_ratio(outer_fill)&&
          95u*luminance(near_fill)<=105u*luminance(outer_fill)&&
          95u*luminance(outer_fill)<=105u*luminance(near_fill)&&
          has_warm(disturbed,2,36,37,false)&&measured_edge==measured_red&&
          3u*luminance(outer_fill)<=luminance(measured_edge)&&
          has_color(disturbed,80,25,59,impulse_red),
          "Matrix large excursion did not shift hue outward, keep fill brightness tied to tone strength, or retain the distinct red edge and impulse marks");

    std::vector<ScopeTone> differing_levels(3,tone);
    constexpr std::array<float,3> amplitudes{.3f,.6f,1.f};
    for(std::size_t i=0;i<differing_levels.size();++i) {
        auto& sample=differing_levels[i];
        sample.first_sample=i*cell_samples;
        sample.end_sample=sample.first_sample+cell_samples;
        sample.slot=static_cast<unsigned>(i);
        sample.coherence=1;
        constant_if(sample,{amplitudes[i],0});
        sample.impulses={};
    }
    const auto strength_plot=paint(differing_levels,3*cell_samples);
    const auto weak_bracket=pixel_at(strength_plot,26,21);
    const auto middle_bracket=pixel_at(strength_plot,80,21);
    const auto strong_bracket=pixel_at(strength_plot,133,21);
    check(luminance(weak_bracket)<luminance(middle_bracket)&&
          luminance(middle_bracket)<luminance(strong_bracket)&&
          luminance(strong_bracket)<=luminance({135,152,167}),
          "Matrix clean-tone brackets did not preserve weak-to-strong amplitude");

    std::vector<ScopeTone> received_levels(3,tone);
    constexpr std::array<float,3> received_amplitudes{.10f,.03f,.06f};
    for(std::size_t i=0;i<received_levels.size();++i) {
        auto& sample=received_levels[i];
        sample.first_sample=i*cell_samples;
        sample.end_sample=sample.first_sample+cell_samples;
        sample.slot=static_cast<unsigned>(i);
        sample.coherence=1;
        constant_if(sample,{received_amplitudes[i],0});
        sample.impulses={};
    }
    const auto paint_received=[&](std::uint64_t end,std::uint64_t span) {
        auto receipt=std::make_shared<Receipt>();
        receipt->decision=Decision::data;
        receipt->payload=173;
        receipt->scope_tones=received_levels;
        BitmapImage image(width,height);
        matrix_ui::tone_scope_source({receipt},end,span,width,height)
            .paint(full_bitmap_request(width,height,false,true),
                   [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        return image;
    };
    const auto full_receipt=paint_received(3*cell_samples,3*cell_samples);
    const auto scrolled_receipt=paint_received(3*cell_samples,2*cell_samples);
    const auto received_weak=pixel_at(full_receipt,80,21);
    const auto received_middle=pixel_at(full_receipt,133,21);
    const auto received_strong=pixel_at(full_receipt,26,21);
    check(luminance(received_weak)<luminance(received_middle)&&
          luminance(received_middle)<luminance(received_strong)&&
          received_weak==pixel_at(scrolled_receipt,40,21)&&
          received_middle==pixel_at(scrolled_receipt,120,21),
          "Matrix received-tone brightness changed when zoom hid the strongest tone");
    const auto weak_excursion=luminance(pixel_at(full_receipt,54,30));
    const auto strong_excursion=luminance(pixel_at(full_receipt,108,31));
    check(weak_excursion>scope_background_luminance&&strong_excursion>weak_excursion&&
          3u*(weak_excursion-scope_background_luminance)<strong_excursion-scope_background_luminance,
          "Matrix received-tone strength did not change the brightness of matching inner excursions");
    received_levels[1].if_samples[17]*=20;
    const auto pulse_receipt=paint_received(3*cell_samples,3*cell_samples);
    check(pixel_at(pulse_receipt,80,21)==received_weak&&pixel_at(pulse_receipt,133,21)==received_middle,
          "A single high Matrix sample changed the receipt's tone brightness levels");

    const auto has_any_color=[&](const BitmapImage& image,unsigned first,unsigned last,
                                 std::array<unsigned char,3> color) {
        for(unsigned x=0;x<width;++x)
            if(has_color(image,x,first,last,color))return true;
        return false;
    };
    std::vector<ScopeTone> dense(16,tone);
    for(std::size_t i=0;i<dense.size();++i) {
        auto& sample=dense[i];
        sample.first_sample=i*cell_samples;
        sample.end_sample=sample.first_sample+cell_samples;
        sample.slot=static_cast<unsigned>(i);
        sample.expected_phase=(i%4)*std::numbers::pi_v<float>/2;
    }
    const auto overview=paint(dense,dense.back().end_sample);
    check(!has_any_color(overview,24,height,blue)&&has_any_color(overview,1,19,blue)&&
          has_any_color(overview,24,height,{108,122,139}),
          "Under-resolved Matrix tones drew a fake blue reference in the overview");
    for(auto& sample:dense)sample.expected_phase=std::numeric_limits<float>::quiet_NaN();
    const auto unreferenced=paint(dense,dense.back().end_sample);
    check(!has_any_color(unreferenced,0,height,blue)&&has_any_color(unreferenced,1,19,{177,191,207}),
          "Matrix tone scope drew a phase reference when no keyed phase was available");

    auto observed=tone;
    observed.expected_phase=std::numeric_limits<float>::quiet_NaN();
    observed.impulses={};
    std::ranges::fill(observed.if_samples,Sample{1,0});
    const auto measured=render(observed);
    check(has_color(measured,41,upper,upper_end,{177,191,207})&&
          !has_color(measured,41,lower,lower_end,{177,191,207}),
          "Matrix raster regenerated a sine wave instead of showing the measured IF");

    constant_if(tone,{1,0});
    tone.impulses={};
    const auto left_clipped=paint({tone},cell_samples,cell_samples/2);
    check(has_color(left_clipped,2,upper,upper_end,blue)&&has_color(left_clipped,80,lower,lower_end,blue)&&
          has_color(left_clipped,157,upper,upper_end,blue),
          "Zooming into the latter half of a Matrix tone changed its keyed phase or cycle count");
    tone.impulses[0]={cell_samples/4,16};
    tone.impulses[1]={7*cell_samples/8,16};
    const auto right_clipped=paint({tone},3*cell_samples/4,0,true);
    check(has_color(right_clipped,2,upper,upper_end,blue)&&has_color(right_clipped,157,lower,lower_end,blue)&&
          has_color(right_clipped,53,30,56,impulse_red)&&!has_color(right_clipped,139,30,56,impulse_red),
          "A clipped Matrix tone lost its original phase or showed an impulse past the cursor");
    tone.if_samples.back()=Sample{0,20};
    tone.if_samples[23]=Sample{0,20};
    check(paint({tone},3*cell_samples/4,0,true).pixels()==right_clipped.pixels(),
          "Matrix scope used the gain or trace of a later tone sample in a zoomed history view");
}

void automatic_scope_tracks_visible_tones() {
    using namespace datapump::matrix;
    using datapump::gui::matrix_ui::Waterfall;
    Waterfall waterfall;
    Profile profile;
    profile.copies=1;
    waterfall.configure_profile(profile);
    waterfall.push_live(CaptureRow{});
    check(waterfall.tone_caption(true).starts_with("Captured IQ"),"Auto scope did not show early I/Q");

    auto receipt=std::make_shared<Receipt>();
    receipt->decision=Decision::data;
    receipt->payload=173;
    receipt->detector.resize(profile.tone_count());
    auto& tone=receipt->scope_tones.emplace_back();
    tone.first_sample=cell_samples;
    tone.end_sample=2*cell_samples;
    tone.position=176;
    tone.coherence=1;
    tone.expected_phase=0;
    tone.if_timebase.spacing_samples=320;
    tone.iq.fill(Sample{.5f,.25f});
    waterfall.push(std::move(receipt));
    check(waterfall.tone_caption(true).starts_with("Captured IQ"),"Auto scope used a tone past the selected time");
    CaptureRow later;
    later.first_sample=cell_samples;
    waterfall.push_live(later);
    const auto caption=waterfall.tone_caption(true);
    check(caption.starts_with("Tone 1 · coherence 100%")&&
          caption.find("Phase alignment unverified")!=std::string::npos&&
          caption.find("Blue reference")!=std::string::npos&&
          caption.find("20.0 Hz downmix")!=std::string::npos,
          "Auto scope did not use the timing and keyed reference of the measured tone in view");

    later.first_sample=2*cell_samples+waterfall.scope_window_samples();
    later.gap_before=true;
    waterfall.push_live(later);
    check(waterfall.tone_caption(true).starts_with("Captured IQ"),"Auto scope held on to an expired tone");
    waterfall.select_row(1);
    check(waterfall.tone_caption(true).starts_with("Tone 1 · coherence 100%"),
          "Auto scope did not restore tones when scrolling back to their interval");
}

void replay_retains_scored_tones_beyond_detector_ring() {
    using namespace matrix;
    using namespace matrix_ui;
    const Profile p{.copies=70,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=80};
    Waterfall plot;
    plot.configure_profile(p);
    plot.begin_replay({});
    plot.set_view(WaterfallView::receive_spectrum);
    auto data=std::make_shared<Receipt>();
    data->decision=Decision::data;
    data->payload=173;
    data->detector.resize(p.tone_count());
    data->scored_through=p.block_samples();
    auto& tone=data->scope_tones.emplace_back();
    tone.if_timebase=ScopeTimebase::from_profile(p);
    tone.first_sample=p.tone_offset(0)+p.tone_samples()/2;
    tone.end_sample=tone.first_sample+tone.if_timebase.spacing_samples;
    tone.sampled_excerpt=true;
    tone.position=data->detector.front().position=176;
    tone.coherence=1;
    tone.iq.fill(Sample{.5f,.25f});
    // Sparse FFT snapshots miss the actual excerpt. The quiet word alone
    // also exceeds the bounded detector ring used during live reception.
    for (const auto first : {std::uint64_t{0},tone.end_sample+512,2*p.block_samples()-cell_samples}) {
        CaptureRow row;
        row.first_sample=first;
        row.noise_reference_db=-70.f;
        row.power_db.fill(-70.f);
        plot.push_live(std::move(row));
    }
    plot.set_replay_position(2*p.block_samples());
    plot.push(data);
    auto quiet=std::make_shared<Receipt>();
    quiet->decision=Decision::complete;
    quiet->first_sample=quiet->score_first_sample=p.block_samples();
    quiet->scored_through=2*p.block_samples();
    quiet->detector.resize(p.tone_count());
    plot.push(quiet);
    plot.select_row(1);
    check(plot.tone_caption(true).starts_with("Tone 1 · coherence 100%") &&
          plot.seek_data(tone.first_sample,data->ordinal) && plot.cursor().receipt==data,
          "Matrix scrollback lost an early decoded MFSK excerpt after the quiet word");
    plot.begin_replay({});
    check(!plot.seek_data(tone.first_sample,data->ordinal),
          "Matrix retained a stale decoded MFSK excerpt in the next simulation");
}

void matrix_console_preserves_planned_pulse() {
    using F=ui::Field;
    using namespace std::chrono_literals;
    matrix_ui::Controller controller([] {return false;}, [] {return std::optional{Crypto::amateur()};},true);
    controller.selected(true);
    controller.edit(F::matrix_message_text,"test");
    auto settings=launch_command::parse_matrix_link(
        "--tx-power 40W --path-loss-db 200 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-best --waveform auto "
        "--shift 144000000 --carrier auto");
    // The same seven-copy calendar is retained at either reserve. Adaptive
    // transitions are part of every coded waveform.
    for(double reserve:{3.15,3.,3.15}) {
        settings.reserve_db=reserve;
        controller.load_link_settings(settings);
        controller.activate(ui::Command::matrix_preview);
        const auto until=std::chrono::steady_clock::now()+5s;
        while(controller.active()&&std::chrono::steady_clock::now()<until) {
            controller.poll();
            std::this_thread::sleep_for(5ms);
        }
        controller.poll();
        const auto caption=controller.bitmap_caption(ui::Bitmap::matrix_tx_preview);
        if(!controller.field(F::matrix_status).text.starts_with("Expected TX preview generated")||
           caption.find("Adaptive transitions up to 6.0 ms")==std::string::npos)
            throw std::runtime_error("Console changed the planned pulse at "+std::to_string(reserve)+
                " dB · "+controller.field(F::matrix_status).text+" · "+caption+" · "+controller.field(F::matrix_link_plan).text);
    }
    controller.close();
}

void matrix_transmit_rejects_invalid_configuration() {
    using F=ui::Field;
    using C=ui::Command;
    using namespace std::chrono_literals;
    unsigned audio_attempts=0;
    matrix_ui::Controller controller([&] {++audio_attempts;return false;},
        [] {return std::optional{Crypto::amateur()};});
    controller.selected(true);
    check(controller.transmit_disabled_reason(C::matrix_run_operation).find("message")!=std::string::npos&&
          controller.transmit_disabled_reason(C::matrix_transmit_noise).empty()&&
          controller.transmit_disabled_reason(C::matrix_cancel).empty(),
          "An empty Matrix draft did not explain the message requirement only for data transmission");
    controller.edit(F::matrix_message_text,"test transmission");
    const auto blocked=[&] {
        return !controller.enabled(C::matrix_transmit)&&!controller.enabled(C::matrix_transmit_noise)&&
            !controller.enabled(C::matrix_run_operation)&&controller.field(F::matrix_link_status).text_tone==ui::TextTone::alert;
    };
    check(controller.enabled(C::matrix_transmit)&&controller.transmit_disabled_reason(C::matrix_run_operation).empty(),
          "Matrix valid transmission was disabled or retained a stale reason");
    controller.edit(F::matrix_fec_channel,"Team");
    check(blocked(),"Matrix accepted an uppercase channel for transmission");
    for(const auto command:{C::matrix_transmit,C::matrix_transmit_noise,C::matrix_run_operation})
        check(controller.transmit_disabled_reason(command).find("FEC channel")!=std::string::npos,
              "A blocked Matrix transmission did not explain the invalid FEC channel");
    controller.edit(F::matrix_fec_channel,"dog25");
    check(blocked(),"Matrix accepted a mixed channel for transmission");
    controller.activate(C::matrix_transmit);
    controller.activate(C::matrix_transmit_noise);
    controller.activate(C::matrix_run_operation);
    check(audio_attempts==0,"An invalid channel allowed direct Matrix transmission");
    controller.edit(F::matrix_fec_channel,"field");
    check(controller.enabled(C::matrix_transmit),"A corrected FEC name did not restore transmission");
    controller.select(F::matrix_fhss,"fake-list");
    check(controller.transmit_disabled_reason(C::matrix_transmit_noise).find("FHSS")!=std::string::npos,
          "Matrix noise transmission did not explain the missing FHSS list");
    check(blocked()&&controller.field(F::matrix_link_status).text=="Apply a list"&&
          controller.field(F::matrix_fhss_status).text_tone==ui::TextTone::alert,
          "An empty FHSS list did not block transmission with a visible warning");
    controller.activate(C::matrix_transmit);
    controller.activate(C::matrix_transmit_noise);
    controller.activate(C::matrix_run_operation);
    check(audio_attempts==0,"A direct Matrix command transmitted after empty-list rejection");
    controller.edit(F::matrix_link_loss,"129");
    std::this_thread::sleep_for(460ms);
    controller.poll();
    check(blocked()&&controller.field(F::matrix_link_status).text=="Apply a list",
          "An unrelated valid link edit hid the missing-list warning");
    controller.select(F::matrix_fhss,"off");
    check(controller.enabled(C::matrix_transmit)&&controller.field(F::matrix_link_status).text_tone!=ui::TextTone::alert,
          "Explicitly reselecting a valid FHSS mode did not recover transmission");
    controller.edit(F::matrix_fhss_list,"14 MHz, 14 MHz");
    controller.activate(C::matrix_fhss_apply);
    check(blocked(),"An invalid FHSS list application did not block transmission");
    controller.edit(F::matrix_fhss_list,"14 MHz, 14.01 MHz");
    controller.activate(C::matrix_fhss_apply);
    check(controller.enabled(C::matrix_transmit)&&controller.field(F::matrix_fhss).selected=="fake-list",
          "Applying a valid FHSS list did not recover transmission");
    controller.edit(F::matrix_link_loss,"128");
    controller.edit(F::matrix_link_command,"--tx-power 2mW --shift 4e9");
    controller.activate(C::matrix_load_link_command);
    // Let the earlier valid edit settle. It cannot clear a later rejected command.
    std::this_thread::sleep_for(450ms);
    controller.poll();
    const auto prior_attempts=audio_attempts; // Live reception may independently retry on poll.
    check(blocked()&&controller.field(F::matrix_link_status).text=="Rejected command",
          "A pending valid edit cleared a later rejected command");
    check(controller.transmit_disabled_reason(C::matrix_run_operation).find("command")!=std::string::npos,
          "Matrix did not explain the rejected link command");
    controller.activate(C::matrix_transmit);
    controller.activate(C::matrix_transmit_noise);
    check(audio_attempts==prior_attempts,"A rejected Matrix command reached live audio");
    controller.edit(F::matrix_link_command,"--fhss off");
    controller.activate(C::matrix_load_link_command);
    check(controller.enabled(C::matrix_transmit),"A valid Matrix link command did not recover transmission");
    controller.close();
}

void live_is_the_default() {
    using F=ui::Field;
    using C=ui::Command;
    Application app({});
    app.select(F::fast_mode,"matrix");
    const auto& action=matrix_console_command(C::matrix_run_operation);
    check(app.field(F::matrix_source).selected=="live"&&app.control(action).visible&&
          app.control(action).label=="Transmit"&&!app.control(action).enabled,
          "Matrix did not default to one live action requiring a message");
    check(app.control(action).contextual_help.find("message")!=std::string::npos,
          "Matrix Console did not expose the missing-message reason as help");
    check(std::ranges::none_of(ui::matrix_screen(),[](const auto& control) {
        return control.page==ui::Page::console&&
            (control.command==C::matrix_start||control.command==C::matrix_transmit);
    }),"Matrix Console still declares a separate simulation or transmit action");
    app.select(F::matrix_source,"duplex");
    check(app.field(F::matrix_source).selected=="duplex"&&
          app.control(action).label=="Transmit"&&!app.control(action).enabled,
          "Matrix duplex did not use the live Console action");
    app.select(F::matrix_source,"simulation");
    check(app.control(action).visible&&app.control(action).enabled&&app.control(action).label=="Run simulation",
          "Changing Matrix Operation did not update the action for Simulation");
    app.select(F::matrix_source,"live");
    check(app.control(action).visible&&!app.control(action).enabled&&app.control(action).label=="Transmit",
          "Returning to live audio did not restore the transmit action");
    check(app.field(F::matrix_gpu).checked,"Matrix adaptive compute is disabled by default");
    app.toggle(F::matrix_gpu,false);
    check(!app.field(F::matrix_gpu).checked && !app.field(F::matrix_compute).enabled,
          "GPU off did not force CPU selection");
    app.toggle(F::matrix_gpu,true);
    check(app.field(F::matrix_compute).enabled,"GPU on did not restore the Compute filter");

    unsigned noise_acquire_attempts=0;
    matrix_ui::Controller noise([&] {++noise_acquire_attempts;return false;},
        []() -> std::optional<Crypto> {throw std::runtime_error("Matrix noise requested the operator's key");});
    noise.selected(true);
    check(noise.enabled(C::matrix_transmit_noise)&&noise.command_label(C::matrix_transmit_noise)=="Transmit noise"&&
          !noise.enabled(C::matrix_run_operation),
          "Matrix live noise required a draft or was mislabeled");
    noise.edit(F::matrix_message_text,"keep this draft");
    const auto draft_bits=noise.field(F::matrix_message_bits).text;
    noise.activate(C::matrix_transmit_noise);
    check(noise_acquire_attempts==1&&noise.field(F::matrix_message_text).text=="keep this draft"&&
          noise.field(F::matrix_message_bits).text==draft_bits,
          "Starting Matrix noise replaced the operator's draft");
    noise.close();

    unsigned beacon_acquires=0;
    matrix_ui::Controller beacon([&] {++beacon_acquires;return false;},
        []() -> std::optional<Crypto> {throw std::runtime_error("Noise requested a private callsign key");});
    beacon.selected(true);
    beacon.select(F::matrix_carrier_power,"40");
    beacon.edit(F::matrix_carrier_callsign,"K1TEST");
    beacon.activate(C::matrix_transmit_noise);
    beacon.select(F::matrix_aux_only,"4W");
    beacon.activate(C::matrix_transmit_noise);
    check(beacon_acquires==2&&beacon.field(F::matrix_carrier_callsign).text=="K1TEST"&&
          beacon.field(F::matrix_message_bits).text.empty(),
          "Matrix beacon noise required a draft or changed the callsign");
    beacon.close();

    unsigned forbidden_noise_acquires=0;
    matrix_ui::Controller offline([&] {++forbidden_noise_acquires;return false;},
        [] {return std::optional{Crypto::amateur()};},true);
    offline.selected(true);
    offline.select(F::matrix_source,"duplex");
    check(offline.field(F::matrix_source).selected=="simulation"&&!offline.enabled(C::matrix_transmit_noise),
          "Simulation-only Matrix allowed duplex or noise playback");
    offline.activate(C::matrix_transmit_noise);
    check(forbidden_noise_acquires==0,"Simulation-only Matrix attempted noise playback");
    offline.close();

    unsigned acquire_attempts=0;
    matrix_ui::Controller receiver([&] {++acquire_attempts;return false;},
        [] {return std::optional{Crypto::amateur()};});
    receiver.selected(true);
    receiver.poll();
    check(acquire_attempts==1&&receiver.field(F::matrix_status).text.find("Waiting for the audio device")!=std::string::npos,
          "Selecting Matrix did not try to acquire live audio automatically");
    receiver.select(F::matrix_source,"simulation");
    check(!receiver.enabled(C::matrix_transmit_noise),"Matrix Simulation enabled noise playback");
    receiver.activate(C::matrix_transmit_noise);
    check(acquire_attempts==1,"Matrix Simulation attempted noise playback");
    receiver.select(F::matrix_source,"live");
    acquire_attempts=0;
    receiver.poll();
    check(acquire_attempts==1,"Returning to live did not acquire audio");
    receiver.select(F::matrix_search_kind,"fine");
    receiver.select(F::matrix_start_mode,"aligned");
    receiver.poll();
    check(acquire_attempts==1,"Changing Matrix simulation diagnostics restarted live reception");
    receiver.activate(C::matrix_run_operation);
    check(acquire_attempts==1,"Matrix attempted transmission without a message");
    receiver.edit(F::matrix_message_text,"t");
    receiver.poll();
    const auto& operation=receiver.field(F::matrix_operation_status).text;
    constexpr std::string_view quiet_separator=" · quiet ";
    const auto quiet_at=operation.find(quiet_separator);
    check(receiver.field(F::matrix_message_bits).text=="1100001111"&&
          receiver.field(F::matrix_message_bits).display_text=="10 bits"&&
          operation.starts_with("TX ~")&&quiet_at!=std::string::npos&&
          operation.substr(4,quiet_at-4)==operation.substr(quiet_at+quiet_separator.size()),
          "Matrix t did not fit one DATA word with its quiet slot timed separately");
    check(receiver.enabled(C::matrix_run_operation),"Matrix disabled a valid live transmission");
    receiver.activate(C::matrix_run_operation);
    check(acquire_attempts==2,"Matrix Console action did not try to transmit the live message");
    receiver.selected(false);
    receiver.poll();
    check(acquire_attempts==2,"A deselected Matrix receiver retried the audio device");
    receiver.close();
}

void matrix_console_key_workflow() {
    using F=ui::Field;
    using C=ui::Command;
    using S=ui::ServiceKind;
    struct KeyFixture {
        std::filesystem::path path;
        ~KeyFixture() { std::error_code ignored; std::filesystem::remove(path,ignored); }
    } fixture{std::filesystem::temp_directory_path()/
        ("datapump-matrix-key-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".key")};
    check(create_keyring(fixture.path,{"Matrix fixture"},std::nullopt,fixture_keyfile::generation()).audio_used,
          "Matrix private key fixture did not use synthetic audio");

    Application app({.simulation_only=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    const auto& security=matrix_console_field(F::matrix_security);
    const auto& key=matrix_console_field(F::matrix_key);
    const auto& key_status=matrix_console_field(F::matrix_key_status);
    const auto& ratio=matrix_console_field(F::matrix_observer_ratio);
    const auto& open=matrix_console_command(C::open_keyfile);
    const auto& generate=matrix_console_command(C::generate_keyfile);
    const auto& resume=matrix_console_command(C::acknowledge_key_failure);
    check(app.control(security).visible&&app.control(key).visible&&app.control(open).enabled&&app.control(generate).enabled&&
          app.field(F::matrix_security).selected=="amateur"&&app.field(F::matrix_key_status).text.find("public")!=std::string::npos,
          "Matrix Console key actions or public status were missing");
    const auto original_ratio=app.control(ratio).label;
    constexpr std::string_view ratio_prefix="Observer/RX ≈";
    check(ratio.kind==ui::Kind::label&&std::string_view(ratio.help).find("radiometer")!=std::string_view::npos&&
          original_ratio.starts_with(ratio_prefix)&&original_ratio.ends_with("×"),
          "Matrix Console did not show a modeled observer ratio for Public Amateur");
    // The Console rounds the native estimate to four significant figures.
    const auto plan=default_matrix_link_plan();
    const auto estimate=matrix::estimate_data_observer(plan);
    const auto displayed_ratio=std::stod(original_ratio.substr(ratio_prefix.size()));
    check(estimate&&std::abs(displayed_ratio/estimate->time_ratio-1.)<.0006&&
          app.field(F::matrix_link_plan).text.find("Observer · ")!=std::string::npos,
          "Matrix observer ratio did not reflect the applied native estimate");
    const auto sizing=app.window_sizing();
    const auto frame=[&](const ui::Control& control) {
        return app.control_layout(control,sizing.min_width,sizing.min_height).frame;
    };
    for(const bool developer_mode:{false,true}) {
        app.toggle(F::developer_mode,developer_mode);
        const auto placement=frame(ratio),status=frame(key_status),key_row=frame(security);
        check(app.control(ratio).visible&&placement.y>=key_row.y-8&&
              placement.x==status.x&&placement.y+placement.h==status.y&&
              app.control(key_status).label=="WARNING - Amateur (public)"&&
              placement.w>=176&&status.w>=190&&placement.x+placement.w<=sizing.min_width,
              "Matrix observer ratio and Amateur warning do not fit on separate security-row lines");
    }
    app.toggle(F::developer_mode,false);
    const auto service=[&](S kind) {
        auto requests=app.take_services();
        check(requests.size()==1&&requests.front().kind==kind,"Unexpected Matrix keyfile service");
        return requests.front();
    };
    const auto wait_for=[&](const auto& predicate) {
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);
        while(!predicate()&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        check(predicate(),"Matrix keyfile action did not settle");
    };

    app.select(security,"private");
    auto request=service(S::open_file);
    app.complete_service({request.id,true});
    check(app.field(F::matrix_security).selected=="amateur","Cancelling a Matrix key selector changed Security");

    app.activate(generate);
    request=service(S::prompt);
    check(request.title.find("Key entry names")!=std::string::npos,"Matrix Generate skipped the key entry name prompt");
    app.complete_service({request.id,false,"Another key"});
    request=service(S::save_file);
    app.complete_service({request.id,false,fixture.path.string()});
    check(app.field(F::matrix_key_status).text.find("never overwritten")!=std::string::npos&&
          app.field(F::matrix_security).selected=="amateur","Matrix Generate did not enforce the new-keyfile destination");

    app.activate(open);
    request=service(S::open_file);
    app.complete_service({request.id,false,fixture.path.string()});
    wait_for([&]{return app.field(F::matrix_security).selected=="private";});
    check(app.field(F::matrix_key).selected=="key:Matrix fixture"&&
          app.field(F::matrix_key_status).text==fixture.path.filename().string(),
          "Matrix did not publish the validated private keyfile and selected entry");
    check(app.control(ratio).label==original_ratio,
          "Switching to a private key changed the modeled observer ratio for the same link");
    app.edit(F::matrix_link_loss,"128");
    check(app.control(ratio).label==original_ratio,"Matrix applied an unaccepted link to the observer ratio");
    wait_for([&]{return app.field(F::matrix_link_status).text=="Accepted";});
    const auto revised_ratio=app.control(ratio).label;
    check(revised_ratio.starts_with(ratio_prefix)&&revised_ratio!=original_ratio,
          "Matrix did not refresh the observer ratio after accepting a changed link");
    app.edit(F::matrix_link_loss,"601");
    wait_for([&]{return app.field(F::matrix_link_status).text.starts_with("Rejected");});
    check(app.control(ratio).label==revised_ratio,"A rejected edit replaced the active observer ratio");
    app.edit(F::matrix_link_loss,"130");
    wait_for([&]{return app.field(F::matrix_link_status).text=="Accepted";});
    check(app.control(ratio).label==original_ratio,"Matrix did not restore the ratio for the original link");

    app.activate(open);
    request=service(S::open_file);
    app.complete_service({request.id,false,fixture.path.string()+".missing"});
    wait_for([&]{return app.control(resume).visible;});
    check(app.field(F::matrix_security).selected=="private"&&app.field(F::matrix_key).selected=="key:Matrix fixture",
          "A failed Matrix keyfile load changed the installed key");
    check(!app.control(ratio).visible,"Matrix observer ratio overlaps the keyfile recovery action");
    app.activate(resume);
    check(!app.control(resume).visible&&app.control(ratio).visible&&app.control(ratio).label==original_ratio,
          "Matrix did not restore the normal security row after keyfile recovery");
    app.select(security,"amateur");
    check(app.field(F::matrix_security).selected=="amateur"&&app.field(F::matrix_key).selected=="key:WARNING-Amateur"&&
          app.control(ratio).label==original_ratio,
          "Matrix did not restore Public Amateur with the modeled observer ratio");
    app.close();
}

void matrix_private_message_history() {
    using namespace matrix;
    {
        // Force both plot and progress retention to roll over while the
        // capture discontinuity itself has no scored receipts.
        matrix_ui::PendingUpdates pending;
        SessionUpdate first;
        first.receipts.resize(513);
        for(std::size_t i=0;i<first.receipts.size();++i)first.receipts[i].ordinal=i;
        pending.push(std::move(first));
        check(pending.receipts==512&&pending.older.size()==1,"Matrix plot backlog lost the oldest decision");
        SessionUpdate gap;
        gap.processing.input_gaps=1;
        pending.push(std::move(gap));
        SessionUpdate next;
        next.processing.input_gaps=1;
        next.receipts.push_back(Receipt{.ordinal=513});
        pending.push(std::move(next));
        for(int i=0;i<64;++i) {
            SessionUpdate progress;
            progress.processing.input_gaps=1;
            pending.push(std::move(progress));
        }
        check(pending.older.size()==514&&pending.receipts==0,"Matrix progress displaced DATA");
        for(std::size_t i=0;i<pending.older.size();++i)
            check(pending.older[i].decision.ordinal==i&&pending.older[i].input_gaps==(i==513),
                  "Matrix retired decisions moved a capture gap");
    }
    std::array<std::uint8_t,64> serpent{}, aes{};
    for(std::size_t i=0;i<serpent.size();++i) {
        serpent[i]=static_cast<std::uint8_t>(i+17);
        aes[i]=static_cast<std::uint8_t>(231-i);
    }
    const auto key=Crypto::from_independent_roots(serpent,aes);
    Bytes original(700);
    std::uint32_t state=0x8125U;
    for(auto& byte:original) {
        state=state*1664525U+1013904223U;
        byte=static_cast<std::uint8_t>(state>>24);
    }
    original.back()=0;
    const auto message=prepare_private_file("note.bin",original);
    const auto words=encode_private_message(message,key);
    check(words.size()>512,"Private Matrix history fixture did not exceed the old 512-word bound");

    const auto deliver=[](matrix_ui::MessageHistory& history,ui::FieldState& signals,ui::FieldState& detail,
                          std::span<const std::uint16_t> words,bool gap=false,bool close=true) {
        Receipt receipt;
        for(std::size_t i=0;i<words.size();++i) {
            if(gap&&i==words.size()/2)history.gap(signals,detail);
            receipt.decision=Decision::data;
            receipt.payload=words[i];
            receipt.first_sample=receipt.ordinal*cell_samples;
            history.accept(receipt,signals,detail,1);
            ++receipt.ordinal;
        }
        if(!close)return;
        receipt.payload.reset();
        receipt.decision=Decision::quiet;
        history.accept(receipt,signals,detail,1);
        ++receipt.ordinal;
        receipt.decision=Decision::complete;
        history.accept(receipt,signals,detail,1);
    };
    {
        matrix_ui::MessageHistory history;
        ui::FieldState signals,detail;
        Receipt receipt;
        receipt.decision=Decision::data;receipt.payload=17;
        history.accept(receipt,signals,detail,1);
        ++receipt.ordinal;receipt.payload.reset();receipt.decision=Decision::complete;
        history.accept(receipt,signals,detail,1);
        check(history.take_completion()==matrix_ui::MessageHistory::Completion::received,
              "Matrix did not expose native physical completion for raw bits");

        history.reset_history(signals,detail);
        receipt={};receipt.decision=Decision::data;receipt.payload=17;
        history.accept(receipt,signals,detail,2);
        ++receipt.ordinal;receipt.payload.reset();receipt.decision=Decision::uncertain;
        history.accept(receipt,signals,detail,2);
        ++receipt.ordinal;receipt.decision=Decision::complete;
        history.accept(receipt,signals,detail,2);
        check(history.take_completion()==matrix_ui::MessageHistory::Completion::incomplete,
              "Matrix classified an uncertain episode as a complete receive");

        history.reset_history(signals,detail);
        receipt={};receipt.decision=Decision::data;receipt.payload=17;
        history.accept(receipt,signals,detail,3);
        ++receipt.ordinal;receipt.payload.reset();receipt.decision=Decision::complete;
        receipt.satellite_pass_end=true;
        history.accept(receipt,signals,detail,3);
        check(history.take_completion()==matrix_ui::MessageHistory::Completion::pass_end,
              "Matrix pass-end closure was classified as a received message");
    }
    {
        matrix_ui::MessageHistory history;
        ui::FieldState signals,detail;
        history.set_capture_key(key);
        // The opening and the next ten bits of x.bin also happen to be a
        // complete dictionary string. Neither quiet slot may publish that text.
        auto interrupted=encode_private_message(prepare_private_file("x.bin",{}),key);
        // Even a syntactically complete file and a prefix that spells
        // dictionary text must remain inaccessible after an interrupted score.
        history.set_capture_key(key,satellite_quiet_slots);
        for(const auto count:{interrupted.size(),std::size_t{13}}) {
            Receipt cut;
            cut.address_mode=AddressMode::utc;
            cut.address_step=1;
            cut.decision=Decision::data;
            for(std::size_t i=0;i<count;++i) {
                cut.ordinal=i;
                cut.payload=interrupted.at(i);
                cut.missing_suffix_samples=i+1==count?1:0;
                history.accept(cut,signals,detail,1);
            }
            check(!history.awaiting_completion()&&!history.has_text()&&!history.selected_file()&&
                  !history.advance_file_check(signals,detail)&&history.clipboard_text(signals.selected).empty()&&
                  detail.text.starts_with("Matrix message not decoded: incomplete · missing DATA tail")&&
                  history.take_completion()==matrix_ui::MessageHistory::Completion::none,
                  "An interrupted private satellite file entered the text or attachment decoder");
            history.reset_history(signals,detail);
        }
        history.set_capture_key(key);
        interrupted.resize(13);
        check(!decode_message(MessageKind::text,interrupted).text.empty(),"Missing dictionary collision fixture");
        deliver(history,signals,detail,interrupted,false,false);
        Receipt end;
        end.ordinal=interrupted.size();
        end.decision=Decision::quiet;
        history.accept(end,signals,detail,1);
        check(detail.text.find("Awaiting second quiet")!=std::string::npos&&
              detail.text.find("Possible text")==std::string::npos&&!history.selected_file(),
              "A partial private attachment entered the pending text preview");
        ++end.ordinal;
        end.decision=Decision::complete;
        history.accept(end,signals,detail,1);
        check(detail.text.starts_with("Corrupted")&&!history.selected_file(),
              "A truncated private attachment exposed a file or text");
        check(history.take_completion()==matrix_ui::MessageHistory::Completion::incomplete,
              "A corrupt private attachment was counted as a received message");
        history.reset_history(signals,detail);
        deliver(history,signals,detail,words,false,false);
        check(!history.selected_file()&&detail.text.find("note.bin")==std::string::npos,
              "Matrix granted attachment access before physical completion");
        history.reset_history(signals,detail);
        // A fresh episode uses its own ordinal sequence.
        deliver(history,signals,detail,words);
        check(!history.selected_file()&&detail.text.starts_with("Checking XZ · note.bin"),
              "Matrix offered Save before the automatic XZ check");
        check(history.advance_file_check(signals,detail)&&history.selected_file()&&
              restore_private_file(*history.selected_file())==original&&
              !signals.records.back().activatable&&history.clipboard_text(signals.selected).empty()&&
              detail.text.starts_with("Attachment · note.bin · 700 bytes")&&
              signals.records.back().cells.back().text=="Attachment · note.bin",
              "Long private Matrix file did not pass its XZ check");
        history.select_event(1,words.size()-400,std::nullopt,signals,detail);
        check(history.selected_file()&&*history.selected_file()==message,
              "Scrolling back within retained waterfall rows lost the private message");
        history.follow_latest(signals,detail);
        history.set_shellcode(true,signals,detail);
        check(detail.text.starts_with("Attachment · note.bin · 700 bytes")&&history.selected_file()&&
              *history.selected_file()==message,"Shellcode toggle changed a checked attachment");
        history.set_shellcode(false,signals,detail);
        history.reset_history(signals,detail);
        check(!history.selected_file()&&signals.records.empty(),"Matrix reset retained an attachment");
        PrivateMessage long_text;
        long_text.text.assign(128*1024,'a');
        long_text.text[0]='@';long_text.text[1]='\n';long_text.text[2]='$';
        long_text.text.push_back('$');
        deliver(history,signals,detail,encode_private_message(long_text,key));
        check(!history.selected_file()&&detail.display_text=="Possible text 1/2"&&history.can_page(true)&&
              signals.records.back().cells.back().text.starts_with("Possible text · @ _a")&&
              !history.can_page(false),"Long private Matrix text was clipped or mistaken for a file");
        history.text_page(true,signals,detail);
        check(detail.display_text=="Possible text 2/2"&&detail.text=="_"&&!history.can_page(true)&&
              history.clipboard_text(signals.selected)=="@\n_"+std::string(128*1024-3,'a')+"_",
              "Last private text page was missing or unfiltered");
        history.set_shellcode(true,signals,detail);
        check(detail.text=="$"&&signals.records.back().cells.back().text.starts_with("Possible text · @ $a"),
              "Private opt-in did not apply on the last page or refresh the browser");
        history.toggle_text(signals,detail);
        check(!history.can_page(false)&&detail.display_text.empty()&&detail.text.starts_with("Possible text · 131073 bytes"),
              "Private text navigation remained active in the receiver details view");
        history.set_shellcode(false,signals,detail);
        history.toggle_text(signals,detail);
        check(detail.text=="_"&&detail.display_text=="Possible text 2/2","A hidden text page retained expanded content");
        history.text_page(false,signals,detail);
        check(detail.display_text=="Possible text 1/2"&&detail.text=="@\n_"+std::string(128*1024-3,'a')&&
              signals.records.back().cells.back().text.starts_with("Possible text · @ _a"),
              "Private text page or row cached expanded permission");
    }
    const auto rejected=[&](const Crypto& candidate,std::span<const std::uint16_t> data,bool gap,const char* reason) {
        matrix_ui::MessageHistory history;
        ui::FieldState signals,detail;
        history.set_capture_key(candidate);
        history.set_shellcode(true,signals,detail);
        deliver(history,signals,detail,data,gap);
        check(!history.selected_file()&&detail.text.find("note.bin")==std::string::npos,reason);
    };
    auto damaged=words;
    damaged.back()=0;
    rejected(key,damaged,false,"Matrix accepted a file with invalid terminal padding");
    rejected(key,words,true,"Matrix accepted an attachment across an input gap");
    rejected(Crypto::amateur(),words,false,"Public Matrix key granted attachment access");
    for(bool truncate:{false,true}) {
        auto bad=message;
        if(truncate)bad.xz_file.pop_back();
        else bad.xz_file[bad.xz_file.size()/2]^=1;
        matrix_ui::MessageHistory history;
        ui::FieldState signals,detail;
        history.set_capture_key(key);
        deliver(history,signals,detail,encode_private_message(bad,key));
        check(!history.selected_file()&&history.advance_file_check(signals,detail)&&
              !history.selected_file()&&detail.text.starts_with("Corrupted · note.bin"),
              "Invalid XZ attachment did not leave a Corrupted row");
        history.set_shellcode(true,signals,detail);
        check(!history.selected_file()&&!history.advance_file_check(signals,detail)&&
              signals.records.back().cells.back().text=="Corrupted · note.bin",
              "Reprojection resurrected discarded file bytes");
    }
    {
        // A small encoded file which needs several bounded output slices.
        const auto large=encode_private_message(prepare_private_file("zeros.xz",Bytes(600000)),key);
        matrix_ui::MessageHistory history;
        ui::FieldState signals,detail;
        history.set_capture_key(key);
        for(bool erase:{false,true}) {
            deliver(history,signals,detail,large);
            check(!history.advance_file_check(signals,detail)&&!history.selected_file(),
                  "XZ verifier did not yield or allowed early Save");
            if(erase)history.erase_selected(signals,detail);
            else history.clear(signals,detail);
            check(!history.advance_file_check(signals,detail)&&signals.records.empty()&&!history.selected_file(),
                  "Matrix retained a pending XZ decoder across deletion");
        }
        deliver(history,signals,detail,large);
        for(int n=0;n<5&&!history.selected_file();++n)history.advance_file_check(signals,detail);
        check(history.selected_file()&&restore_private_file(*history.selected_file())==Bytes(600000),
              "Matrix treated an original .xz filename as instructions to decompress twice");
        history.reset_history(signals,detail);
        deliver(history,signals,detail,encode_private_message(prepare_private_file("empty",{}),key));
        check(history.advance_file_check(signals,detail)&&history.selected_file()&&
              restore_private_file(*history.selected_file()).empty(),"Empty attachment could not be saved");
        const auto suggestion=[&](const std::string& name) {
            history.reset_history(signals,detail);
            history.set_shellcode(true,signals,detail);
            const Bytes payload{0,255,0,1};
            // Simulate a peer with arbitrary filename bytes. Local transmit
            // preparation rejects names outside the filename policy.
            const auto xz=prepare_private_file("safe.bin",payload).xz_file;
            const auto marker=std::string("#ATTACHMENT### ")+name+" ###ATTACHMENT# ";
            Bytes source(marker.begin(),marker.end());
            source.insert(source.end(),xz.begin(),xz.end());
            Bytes bits;
            for(auto byte:source)
                for(int shift=7;shift>=0;--shift)bits.push_back((byte>>shift)&1U);
            bits.push_back(1);
            while(bits.size()%10)bits.push_back(0);
            deliver(history,signals,detail,encode_message(MessageKind::raw_bits,bits,message_text_limit_max));
            check(history.suggested_filename().empty()&&history.advance_file_check(signals,detail),
                  "Matrix exposed the filename to Save before checking the file");
            check(history.selected_file()&&restore_private_file(*history.selected_file())==payload,
                  "Matrix basename policy changed a valid XZ attachment");
            return history.suggested_filename();
        };
        check(suggestion("Signal-3.wav")=="Signal-3.wav"&&suggestion("Signal 3.wav")=="received.bin"&&
              suggestion("a$%.xz")=="received.bin"&&
              suggestion("CoM1.txt")=="received.bin"&&suggestion("NUL")=="received.bin"&&
              suggestion("caf\xc3\xa9.bin")=="received.bin"&&
              suggestion(std::string(252,'a')+".xz")==std::string(237,'a')+".xz",
              "Matrix save suggestion lost a safe name or kept an unsafe one");
    }
    const auto small_file=encode_private_message(prepare_private_file("note.bin",{}),key);
    check(small_file.size()<message_word_limit(),"Public rejection fixture exceeded the compact word limit");
    rejected(Crypto::amateur(),small_file,false,"Public Matrix accepted a compact-sized attachment");
    {
        matrix_ui::MessageHistory history;
        ui::FieldState signals,detail;
        history.set_capture_key(key);
        history.set_shellcode(true,signals,detail);
        const auto compact=encode_message(MessageKind::text,Bytes{'t','e','s','t','$'});
        deliver(history,signals,detail,compact);
        history.toggle_text(signals,detail);
        check(!history.selected_file()&&detail.text=="test_"&&signals.records.back().cells.back().text=="Possible text · test_",
              "Shellcode widened unauthenticated compact text");
        history.set_shellcode(false,signals,detail);
        history.set_shellcode(true,signals,detail);
        check(detail.text.find("test_")!=std::string::npos&&detail.text.find("test$")==std::string::npos,
              "Shellcode refiltering widened a stored compact message");
        history.reset_history(signals,detail);
        const std::string collision="knwa3w3wwawnwcn3a3ngwknknknk $";
        const Bytes plain(collision.begin(),collision.end());
        const auto escaped=encode_private_message({plain,{},{}},key);
        check(private_message_prefix(encode_message(MessageKind::text,plain))&&!private_message_prefix(escaped),
              "Matrix short escaped text fixture no longer covers an attachment prefix");
        deliver(history,signals,detail,escaped);
        history.set_shellcode(false,signals,detail);
        history.set_shellcode(true,signals,detail);
        check(!history.selected_file()&&detail.text.starts_with("Possible text\nBits: ")&&
              signals.records.back().cells.back().text=="Possible text · "+received_text(plain),
              "Escaping a private marker collision changed compact text filtering");
        history.reset_history(signals,detail);
        // 320 raw zero bits are indistinguishable from 80 dictionary spaces.
        deliver(history,signals,detail,encode_message(MessageKind::raw_bits,Bytes(320)));
        check(detail.text==std::string(80,' '),"Long possible text included receiver diagnostics");
        history.toggle_text(signals,detail);
        check(!history.selected_file()&&detail.text.find("Bits: "+std::string(320,'0'))!=std::string::npos,
              "Private dictionary decoding hid a headerless binary message");
    }
}

void matrix_private_message_workflow(bool long_replay=false) {
    using F=ui::Field;
    using C=ui::Command;
    using S=ui::ServiceKind;
    using namespace std::chrono_literals;
    struct Fixtures {
        std::filesystem::path directory, key, input, output, cancelled, unsafe_input;
        ~Fixtures() {
            std::error_code ignored;
            for(const auto& path:{key,input,output,cancelled,unsafe_input})std::filesystem::remove(path,ignored);
            std::filesystem::remove(directory,ignored);
        }
    };
    const auto base=std::filesystem::temp_directory_path()/
        ("datapump-matrix-private-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(std::filesystem::create_directory(base),"Private Matrix fixture directory already exists");
    Fixtures files{base,base/"private.key",base/(long_replay?"note.bin":"note.xz"),base/"saved.bin",base/"cancelled.bin",
                   base/"unsafe name.bin"};
    check(create_keyring(files.key,{"Matrix private message fixture"},std::nullopt,
                         fixture_keyfile::generation()).audio_used,"Private Matrix key fixture failed");
    Bytes bytes{0,0xff,0x42,0x0a,0x80};
    if(long_replay) {
        std::uint32_t state=0x599919U;
        for(int i=0;i<640;++i) {
            state=state*1664525U+1013904223U;
            bytes.push_back(static_cast<std::uint8_t>(state>>24));
        }
        bytes.resize(256*1024,0);
    } else bytes=compression::encode_xz(bytes,4096); // An original archive must be restored intact.
    {
        std::ofstream output(files.input,std::ios::binary);
        output.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        check(bool(output),"Private Matrix attachment fixture failed");
    }
    Application app({.simulation=true});
    app.select(F::fast_mode,"fast");
    app.start();
    app.toggle(F::developer_mode,true);
    app.toggle(F::shellcode_mode,true);
    check(app.field(F::shellcode_mode).checked,"Fast Shellcode fixture did not enable");
    app.select(F::fast_mode,"matrix");
    app.select_page(ui::Page::console);
    const auto& attach=matrix_console_command(C::matrix_attach_file);
    const auto& file_draft=matrix_console_command(C::matrix_file_draft);
    const auto& switch_draft=matrix_console_command(C::matrix_use_text_draft);
    const auto& use_bits=matrix_console_command(C::matrix_use_bits_draft);
    const auto& save=matrix_console_command(C::matrix_save_file);
    const auto& text=matrix_console_field(F::matrix_message_text);
    const auto& security=matrix_console_field(F::matrix_security);
    check(!app.field(F::shellcode_mode).checked&&!app.field(F::shellcode_mode).enabled&&
          !app.control(attach).enabled&&!app.control(save).enabled,
          "Public Matrix inherited Shellcode or enabled private file controls");
    check(app.control(attach).visible&&!app.control(file_draft).visible&&
          std::string_view(attach.help).find("private encryption key")!=std::string_view::npos&&
          app.control(switch_draft).visible&&app.control(switch_draft).label=="Use text  +"&&
          app.control(use_bits).visible&&app.control(use_bits).label=="Use bits",
          "The public Matrix Console hid its draft controls, selection or attachment requirement");
    app.toggle(F::shellcode_mode,true);
    check(!app.field(F::shellcode_mode).checked&&!app.field(F::shellcode_mode).enabled,
          "Public Matrix accepted a direct Shellcode toggle");
    const std::string long_text(80,'a');
    app.edit(text,long_text);
    check(app.field(F::matrix_message_bits).text.empty(),
          "Public Matrix encoded text beyond the public limit");
    app.edit(text,"");
    const auto service=[&](S kind) {
        auto requests=app.take_services();
        check(requests.size()==1&&requests.front().kind==kind,"Unexpected private Matrix service");
        return requests.front();
    };
    const auto wait_for=[&](const auto& predicate, std::chrono::seconds timeout) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        while(!predicate()&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        return predicate();
    };
    app.activate(matrix_console_command(C::open_keyfile));
    auto request=service(S::open_file);
    app.complete_service({request.id,false,files.key.string()});
    check(wait_for([&]{return app.field(F::matrix_security).selected=="private";},8s),
          "Private Matrix key did not load");
    app.toggle(F::shellcode_mode,true);
    check(app.field(F::shellcode_mode).checked&&app.field(F::shellcode_mode).enabled&&app.control(attach).enabled,
          "Private Matrix Developer Shellcode opt-in or attachment was unavailable");
    app.toggle(F::shellcode_mode,false);
    app.edit(text,"t");
    check(app.field(F::matrix_message_bits).text=="1100001111","Private key added overhead to compact text");
    app.edit(text,long_text);
    check(app.field(F::matrix_message_text).text==long_text&&
          !app.field(F::matrix_message_bits).text.empty(),"Private Matrix rejected text longer than 64 bytes");
    const auto first_bits=app.field(F::matrix_message_bits).text;
    app.edit(F::matrix_fec_channel,"1");
    check(app.field(F::matrix_message_bits).text==first_bits&&first_bits.size()==32*11-1,
          "80 lowercase a bytes require exactly 32 DATA words, independent of radio channel");
    app.edit(F::matrix_fec_channel,"0");
    check(app.field(F::matrix_message_bits).text==first_bits,"Matrix logical DATA changed with the FEC channel");
    app.activate(attach);
    request=service(S::open_file);
    app.complete_service({request.id,true});
    check(app.control(attach).label.find("Attach file")!=std::string::npos,
          "Cancelling the attachment selector changed the draft");
    check(std::filesystem::copy_file(files.input,files.unsafe_input),"Unsafe basename fixture failed");
    app.activate(attach);
    request=service(S::open_file);
    app.complete_service({request.id,false,files.unsafe_input.string()});
    check(wait_for([&]{return app.control(text).label.find("received.bin")!=std::string::npos;},8s),
          "Matrix did not replace an unsafe selected basename");
    app.activate(file_draft);
    app.activate(attach);
    request=service(S::open_file);
    app.complete_service({request.id,false,files.input.string()});
    check(app.control(file_draft).visible&&app.control(file_draft).label=="Remove file"&&
          app.control(attach).visible&&app.control(attach).label=="Attach file…"&&!app.control(attach).enabled&&
          app.control(switch_draft).label=="Use text"&&app.control(use_bits).label=="Use bits"&&
          app.control(text).label.find(files.input.filename().string())!=std::string::npos&&
          app.field(F::matrix_message_text).text==long_text,
          "Private Matrix did not retain text and display the attached filename");
    const auto prepared=matrix::prepare_private_file(files.input.filename().string(),bytes);
    const auto file_bits=std::to_string(matrix::private_message_word_count({},prepared.filename,prepared.xz_file.size())*10)+" bits";
    if(long_replay) {
        check(app.field(F::matrix_message_bits).display_text=="Compressing…"&&
              !app.control(matrix_console_command(C::matrix_run_operation)).enabled,
              "Matrix allowed a partially compressed attachment to start");
        app.activate(file_draft);
        app.tick();
        check(app.field(F::matrix_message_bits).text==first_bits,
              "Removing a pending file did not cancel compression");
        app.activate(attach);
        request=service(S::open_file);
        app.complete_service({request.id,false,files.input.string()});
        check(wait_for([&]{return app.field(F::matrix_message_bits).display_text==file_bits;},8s),
              "Matrix failed to finish incremental XZ compression");
    }
    check(app.control(text).label.starts_with("File → ")&&
          app.field(F::matrix_message_bits).display_text==file_bits,"Matrix airtime did not use the XZ source size");
    app.activate(switch_draft);
    check(app.control(switch_draft).label=="Use text  +"&&app.control(file_draft).label=="Use file"&&
          app.field(F::matrix_message_bits).text==first_bits,
          "Matrix did not restore the independent text draft");
    app.activate(file_draft);
    check(app.control(text).label.starts_with("File → ")&&app.field(F::matrix_message_bits).display_text==file_bits,
          "Matrix failed to restore the file draft");
    app.activate(file_draft);
    check(app.control(attach).enabled&&!app.control(file_draft).visible&&
          app.field(F::matrix_message_text).text==long_text,"Removing a Matrix attachment lost the text draft");
    app.select(F::matrix_compute,"cpu");
    app.select(F::matrix_link_preset,"acoustic");
    check(wait_for([&]{return app.field(F::matrix_link_status).text!="Applying…";},8s)&&
          app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_console_status).text.starts_with("FSK 62.5 Hz rate / 62.5 Hz spacing"),
          "Private Matrix Acoustic Auto preset was not applied");
    if(long_replay) {
        std::string draft;
        for(int i=0;i<20;++i)draft+="the quick brown fox jumps over the lazy dog lorem ipsum ";
        app.edit(text,draft);
        check(app.field(F::matrix_message_text).text==draft,"Matrix shortened the private text draft");
        app.activate(matrix_console_command(C::matrix_run_operation));
        check(wait_for([&] {
            return app.field(F::matrix_status).text.starts_with("Simulation replay ended after scored")&&
                app.field(F::matrix_signal_detail).text.find(draft)!=std::string::npos;
        },180s)&&!app.control(save).enabled,"Long private text replay lost content or enabled attachment saving");
    }
    app.activate(attach);
    request=service(S::open_file);
    app.complete_service({request.id,false,files.input.string()});
    check(wait_for([&]{return app.field(F::matrix_message_bits).display_text==file_bits;},8s),
          "File draft remained unavailable after attachment");
    app.activate(matrix_console_command(C::matrix_run_operation));
    check(wait_for([&] {
        if(app.field(F::matrix_console_status).text.find("closed")==std::string::npos)return false;
        const auto& records=app.field(F::matrix_signals).records;
        if(records.empty())return false;
        app.select(F::matrix_signals,records.back().id);
        return app.control(save).enabled;
    },long_replay?180s:20s),"Private Matrix simulation did not publish an attachment after scored quiet");
    const auto detail=app.field(F::matrix_signal_detail).text;
    check(detail.starts_with("Attachment · "+files.input.filename().string()+" · "+std::to_string(bytes.size())+" bytes")&&
          detail.find(long_text)==std::string::npos,"Private Matrix showed the wrong file size or sent the text draft");
    app.activate(save);
    request=service(S::save_file);
    check(request.title=="Save Matrix attachment"&&request.value==files.input.filename().string(),
          "Matrix save dialog did not suggest the original filename");
    app.complete_service({request.id,true});
    check(!std::filesystem::exists(files.cancelled),"Cancelling Matrix save wrote a file");
    app.enable_service_completions(true);
    app.activate(save);
    request=service(S::save_file);
    app.complete_service({request.id,false,files.output.string(),{},true});
    std::vector<ui::ServiceCompletion> completions;
    check(wait_for([&] {
        auto incoming=app.take_service_completions();
        completions.insert(completions.end(),incoming.begin(),incoming.end());
        return !completions.empty();
    },8s)&&completions.front().id==request.id&&completions.front().error.empty(),
          "Private Matrix file save did not complete successfully");
    {
        std::ifstream input(files.output,std::ios::binary);
        Bytes actual(bytes.size());
        input.read(reinterpret_cast<char*>(actual.data()),actual.size());
        check(bool(input)&&actual==bytes&&input.peek()==std::char_traits<char>::eof(),
              "Saved Matrix attachment differs from the original bytes");
    }
    app.toggle(F::shellcode_mode,true);
    app.toggle(F::developer_mode,false);
    check(!app.field(F::shellcode_mode).checked,"Developer off did not revoke Matrix Shellcode");
    app.toggle(F::developer_mode,true);
    app.toggle(F::shellcode_mode,true);
    app.activate(save);
    const auto stale_save=service(S::save_file);
    app.select(security,"amateur");
    app.complete_service({stale_save.id,false,files.cancelled.string()});
    check(!app.field(F::shellcode_mode).checked&&!app.field(F::shellcode_mode).enabled&&
          !app.control(attach).enabled&&!app.control(save).enabled&&!std::filesystem::exists(files.cancelled)&&
          app.field(F::matrix_signals).records.empty()&&app.field(F::matrix_message_text).text.empty(),
          "Returning to public Matrix did not revoke private controls");
    app.close();
}

void console_detector_layout(Application& app) {
    const auto controls = ui::console_screen();
    const auto& scope = matrix_bitmap(ui::Bitmap::matrix_scope);
    const auto& waterfall = matrix_bitmap(ui::Bitmap::matrix_waterfall);
    const auto& scrollbar = matrix_console_field(ui::Field::matrix_history_scroll);
    const auto& phase = matrix_bitmap(ui::Bitmap::matrix_detector_phase);
    const auto& decision = matrix_console_field(ui::Field::matrix_decision);
    const auto& text_editor=matrix_console_field(ui::Field::matrix_message_text);
    const auto& bits_editor=matrix_console_field(ui::Field::matrix_message_bits);
    const auto& scope_view=matrix_console_field(ui::Field::matrix_scope_view);
    const auto& waterfall_view=matrix_console_field(ui::Field::matrix_view);
    const auto& replay_speed=matrix_console_field(ui::Field::matrix_playback);
    const auto& status=matrix_console_field(ui::Field::matrix_console_status);
    const auto& tx_volume=matrix_console_field(ui::Field::matrix_volume);
    const auto& cpu_activity=matrix_bitmap(ui::Bitmap::matrix_cpu_activity);
    const auto& gpu_activity=matrix_bitmap(ui::Bitmap::matrix_gpu_activity);
    const auto& results=matrix_console_field(ui::Field::matrix_results);
    const auto& browser=matrix_console_field(ui::Field::matrix_signals);
    const auto& remove=matrix_console_command(ui::Command::matrix_delete_signal);
    const auto& clear=matrix_console_command(ui::Command::matrix_clear_received);
    check(clear.slot==ui::Slot::clear&&clear.persistent&&std::ranges::count_if(controls,[&](const auto& control) {
        return control.kind==ui::Kind::action&&std::string_view(control.label)=="Clear received"&&app.control(control).visible;
    })==1,"Matrix does not show one standard Clear received action");
    check(std::ranges::none_of(ui::matrix_screen(),[](const auto& control) {
        return control.field==ui::Field::matrix_editor_mode;
    }),"Matrix still declares a message format dropdown");
    for(const auto* plot:{&scope,&waterfall,&phase})
        check(plot->wheel_up==ui::Command::matrix_previous && plot->wheel_down==ui::Command::matrix_next &&
              plot->ctrl_wheel_up==ui::Command::matrix_zoom_in && plot->ctrl_wheel_down==ui::Command::matrix_zoom_out,
              "Matrix plot does not expose both scroll and Ctrl+scroll");

    for (const auto [width, height] : {
             std::pair{app.window_sizing().min_width, app.window_sizing().min_height},
             std::pair{app.window_sizing().width, app.window_sizing().height},
             std::pair{900, 720}}) {
        const auto scope_frame = app.control_layout(scope, width, height, controls).frame;
        const auto scope_choice = app.control_layout(scope_view,width,height,controls);
        const auto waterfall_frame = app.control_layout(waterfall, width, height, controls).frame;
        const auto scroll_layout = app.control_layout(scrollbar,width,height,controls);
        const auto phase_frame = app.control_layout(phase, width, height, controls).frame;
        const auto decision_layout = app.control_layout(decision,width,height,controls);
        const auto decision_frame = decision_layout.frame;
        const auto results_frame = app.control_layout(results,width,height,controls).frame;
        const auto visualization = app.control_layout(waterfall_view,width,height,controls);
        const auto playback = app.control_layout(replay_speed,width,height,controls);
        const auto status_frame = app.control_layout(status,width,height,controls).frame;
        const auto volume_layout=app.control_layout(tx_volume,width,height,controls);
        check(volume_layout.has_label&&std::string_view(tx_volume.label)=="TX Volume"&&
              volume_layout.frame.w==96&&volume_layout.frame.x+volume_layout.frame.w==width-24&&
              volume_layout.frame.y==status_frame.y&&volume_layout.frame.h==status_frame.h&&
              volume_layout.popup_upward,
              "Matrix TX Volume is not a compact upward-opening control at the lower right of Console");
        for(const auto* activity:{&cpu_activity,&gpu_activity}) {
            const auto layout=app.control_layout(*activity,width,height,controls);
            check(layout.widget==layout.frame&&layout.widget.h==status_frame.h&&
                  layout.widget.y==status_frame.y&&layout.widget.x>status_frame.x+status_frame.w&&
                  !layout.has_label,"Matrix utilization plot lost its inline pixel area");
        }

        check(scope_frame.w >= width - 2 * ui::margin - 32,
              "Matrix Console scope is not full width");
        check(scope_frame.y + scope_frame.h <= waterfall_frame.y,
              "Matrix Console scope is not above the waterfall");
        check(scope_choice.frame.w<=124 && scope_choice.frame.h<=22 && scope_choice.has_label &&
              scope_choice.frame.x>=phase_frame.x &&
              scope_choice.frame.x+scope_choice.frame.w==phase_frame.x+phase_frame.w &&
              scope_choice.label.y>=scope_frame.y+scope_frame.h &&
              scope_choice.frame.y==waterfall_frame.y &&
              scope_choice.frame.y+scope_choice.frame.h<=decision_layout.label.y,
              "Matrix scope choice is not compact and at the top of the plot sidebar");
        check(waterfall_frame.y+waterfall_frame.h<=visualization.label.y &&
              visualization.frame.y+visualization.frame.h<=playback.label.y &&
              playback.frame.y==status_frame.y && status_frame.w>0 &&
              status_frame.y+status_frame.h==height-ui::margin,
              "Matrix visualization controls and replay diagnostics are not in separate rows below the plots");
        check(waterfall_frame.x + waterfall_frame.w <= phase_frame.x,
              "Matrix Console phase plot is not to the right of the waterfall");
        check(scroll_layout.widget.w>0 && scroll_layout.widget.h>0 && !scroll_layout.has_label &&
              waterfall_frame.x+waterfall_frame.w<=scroll_layout.widget.x &&
              scroll_layout.widget.x+scroll_layout.widget.w<=phase_frame.x,
              "Matrix Console waterfall scrollbar is missing or overlaps another control");
        const auto text_frame=app.control_layout(text_editor,width,height,controls).frame;
        const auto bits_frame=app.control_layout(bits_editor,width,height,controls).frame;
        check(text_frame.w>0 && text_frame.x+text_frame.w<=bits_frame.x && text_frame.y==bits_frame.y,
              "Matrix text and transmit-bit editors are not shown side by side");
        const auto browser_frame=app.control_layout(browser,width,height,controls).frame;
        const auto remove_frame=app.control_layout(remove,width,height,controls).frame;
        const auto clear_frame=app.control_layout(clear,width,height,controls).frame;
        check(text_frame.y+text_frame.h<=browser_frame.y && bits_frame.y+bits_frame.h<=browser_frame.y &&
              browser_frame.y+browser_frame.h<=scope_frame.y,
              "Matrix transmit editors, received browser and scope are out of order");
        check(remove_frame.y+remove_frame.h<=browser_frame.y && remove_frame.x+remove_frame.w==browser_frame.x+browser_frame.w,
              "Matrix Delete message is not in the upper-right browser header");
        check(clear_frame==ui::DesktopLayout(width,height)[ui::Slot::clear]&&clear_frame.y+clear_frame.h<=app.tabs_bounds(width,height).y,
              "Matrix Clear received is outside its shared application header slot");
        check(decision_frame.x >= phase_frame.x && decision_frame.h>0 && phase_frame.h>30 && results_frame.h>0 &&
              decision_frame.y > waterfall_frame.y &&
              phase_frame.y >= decision_frame.y + decision_frame.h,
              "Matrix Console decision and phase inspector are out of order");
        check(results_frame.y>=phase_frame.y+phase_frame.h &&
              results_frame.y+results_frame.h<=waterfall_frame.y+waterfall_frame.h,
              "Matrix received-word diagnostics exceed the plot sidebar");
        check(phase_frame.x + phase_frame.w <= width - ui::margin &&
              decision_frame.x + decision_frame.w <= width - ui::margin,
              "Matrix Console inspector extends beyond the application window");
    }
    for (const auto* plot : {&scope,&waterfall,&phase})
        check(plot->wheel_up==ui::Command::matrix_previous && plot->wheel_down==ui::Command::matrix_next,
              "A Matrix timeline plot does not use the common scroll commands");
}

void simulation_through_application() {
    using F = ui::Field;
    using C = ui::Command;
    {
        Application hidden_launch({.page=ui::Page::matrix_simulation,.simulation_only=true});
        check(hidden_launch.field(F::fast_mode).selected=="matrix"&&hidden_launch.page()==ui::Page::console&&
              !tab_visible(hidden_launch,ui::Page::matrix_simulation),
              "An explicit hidden Matrix launch page bypassed Developer mode");
    }
    Application app({.simulation_only = true});

    app.select(F::fast_mode, "matrix");
    check(app.field(F::fast_mode).selected == "matrix" &&
          app.field(F::fast_mode).options.size() == 9 &&
          app.field(F::fast_mode).options.at(4).label == "Satellite Matrix" &&
          app.field(F::fast_mode).options.back().id == "predictions" &&
          app.field(F::fast_mode).options.at(2).id == "tunnel" &&
          app.field(F::fast_mode).options.front().id == "screensaver",
          "Matrix Modem is missing from the modem dropdown");
    check(app.page() == ui::Page::console,
          "Selecting Matrix Modem did not open its Console");
    app.start();
    check(app.simulation_startup().ready,
          "Matrix simulation should start in simulation-only mode");
    check(!tab_visible(app,ui::Page::matrix_setup)&&!tab_visible(app,ui::Page::matrix_simulation)&&
          !tab_visible(app,ui::Page::matrix_processing)&&!tab_visible(app,ui::Page::matrix_transmission)&&
          !tab_visible(app,ui::Page::matrix_test_suite),
          "Matrix exposed developer tabs during routine operation");
    app.toggle(F::developer_mode,true);
    const auto tabs = app.tab_layout(900, 720);
    check(std::ranges::any_of(tabs, [](const auto& tab) {
        return tab.page == ui::Page::matrix_simulation && tab.visible && tab.frame.x + tab.frame.w < 900;
    }), "Matrix simulation tab is outside the normal window");
    app.toggle(F::developer_mode,false);

    const auto& operation = matrix_console_field(F::matrix_source);
    const auto operation_view = app.control(operation);
    check(operation_view.visible && operation_view.state.selected == "simulation",
          "Matrix operation is not available on Console");
    check(app.control(matrix_console_field(F::matrix_results)).visible &&
          app.control(matrix_console_field(F::matrix_console_status)).visible,
          "Matrix receiver results and status are not visible on Console");
    check(app.field(F::matrix_playback).selected=="fit3"&&
          app.control(matrix_console_command(C::matrix_replay)).visible &&
          app.control(matrix_console_command(C::matrix_follow)).visible,
          "Matrix replay controls are not visible on Console");
    check(std::ranges::none_of(operation_view.state.options, [](const auto& option) {
        return option.id == "live" && option.enabled;
    }), "Simulation-only frontend offered Matrix live audio on Console");

    // One shared operation selector, with one view on each operating page.
    const auto& satellite_operation=matrix_page_control(F::matrix_source,ui::Page::matrix_satellite);
    check(std::ranges::count(ui::matrix_screen(),F::matrix_source,&ui::Control::field)==2 &&
          &app.control(satellite_operation).state==&operation_view.state &&
          std::ranges::none_of(ui::matrix_screen(),[](const auto& control) {
              return std::string_view(control.label)=="Simulation words";
          }), "Console and Satellite must share one operation state without a second payload control");
    check(app.field(F::matrix_profile).selected == "auto" &&
          app.field(F::matrix_key).selected == "key:WARNING-Amateur" &&
          app.field(F::matrix_message_text).text.empty()&&app.field(F::matrix_message_bits).text.empty()&&
          app.field(F::matrix_compute).selected == "automatic",
          "Matrix declared defaults changed unexpectedly");
    const auto& volume=matrix_console_field(F::matrix_volume);
    const auto& volume_state=app.field(F::matrix_volume);
    check(volume_state.selected=="100"&&!volume_state.options.empty()&&volume_state.options.front().id=="0.01"&&
          volume_state.options.back().id=="175","Matrix TX Volume does not default to 100% with the shared gain range");
    app.select(volume,"50");
    check(app.field(F::matrix_volume).selected=="50","Matrix Console did not apply TX Volume");

    const auto& workspace=matrix_console_field(F::matrix_workspace);
    const auto& operation_status=matrix_console_field(F::matrix_operation_status);
    const auto sizing=app.window_sizing();
    const auto operation_layout=[&](const ui::Control& control) {
        return app.control_layout(control,sizing.min_width,sizing.min_height);
    };
    const auto ordinary_status=operation_layout(operation_status).frame;
    check(workspace.developer_only&&!app.control(workspace).visible&&
          app.field(F::matrix_workspace).selected=="auto",
          "Matrix DSP workspace did not use its hidden automatic default");
    app.toggle(F::developer_mode,true);
    const auto workspace_layout=operation_layout(workspace);
    const auto developer_status=operation_layout(operation_status).frame;
    check(app.page()==ui::Page::console&&app.control(workspace).visible&&app.control(workspace).enabled&&
          app.field(F::matrix_workspace).options.size()==4&&workspace_layout.has_label&&
          workspace_layout.frame.y==developer_status.y&&
          workspace_layout.frame.x>=developer_status.x+developer_status.w&&
          workspace_layout.frame.x+workspace_layout.frame.w==ordinary_status.x+ordinary_status.w,
          "Matrix Developer mode did not show the DSP workspace in the Console operation row");
    app.select(workspace,"ram-50");
    app.toggle(F::developer_mode,false);
    check(!app.control(workspace).visible&&app.field(F::matrix_workspace).selected=="ram-50"&&
          operation_layout(operation_status).frame==ordinary_status,
          "Hiding the Matrix workspace did not preserve its value and restore the Console status width");
    app.select(F::matrix_workspace,"auto");
    app.toggle(F::developer_mode,true);

    // Keep the GUI replay fixture strong and flat, with one word and one copy.
    app.select_page(ui::Page::matrix_setup);
    const auto setup_viewport=app.page_bounds(sizing.min_width,sizing.min_height);
    check(sizing.height==ui::matrix_default_height&&sizing.min_height==ui::matrix_min_height&&
          initial_window_sizing(Launch{.page=ui::Page::matrix_setup})==sizing,
          "Matrix launches must request the compact shared window size");
    for(const auto& control:ui::console_screen()) {
        if(control.page!=ui::Page::matrix_setup)continue;
        const auto frame=app.control_layout(control,sizing.min_width,sizing.min_height,ui::console_screen()).frame;
        check(frame.y>=setup_viewport.y&&frame.y+frame.h<=setup_viewport.y+setup_viewport.h,
              "Matrix Setup must fit in the compact window");
    }
    check(std::ranges::none_of(ui::matrix_screen(),[](const auto& control) {
        return control.field==F::matrix_ordinal;
    }),"Matrix still offers a manual first ordinal in the UTC interface");
    app.select(F::matrix_compute, "cpu");
    // This replay inspects the ordinary 5.12 s waveform. Give the
    // explicit lattice enough link budget to apply before manual edits.
    app.select_page(ui::Page::console);
    app.edit(matrix_console_field(F::matrix_link_command),"--path-loss-db 90 --waveform 6.25");
    app.activate(matrix_console_command(C::matrix_load_link_command));
    const auto apply_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(app.field(F::matrix_link_status).text=="Applying…"&&std::chrono::steady_clock::now()<apply_deadline) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    app.select_page(ui::Page::matrix_setup);
    check(app.page()==ui::Page::matrix_setup&&app.field(F::matrix_profile).selected=="6.25"&&
          app.field(F::matrix_link_status).text.starts_with("Accepted"),
          "Matrix did not apply the ordinary 6.25 Hz scope fixture");
    app.select(F::matrix_copies, "1");

    app.select_page(ui::Page::matrix_simulation);
    const auto& acquisition=matrix_page_control(F::matrix_search_kind,ui::Page::matrix_simulation);
    const auto& model=matrix_page_control(F::matrix_simulation_model,ui::Page::matrix_simulation);
    check(app.control(acquisition).visible&&app.control(model).visible,
          "Matrix Simulation lost its model or acquisition options");
    app.toggle(F::developer_mode,false);
    check(app.page()==ui::Page::console&&!tab_visible(app,ui::Page::matrix_simulation)&&
          !app.control(acquisition).visible&&!app.control(model).visible,
          "Disabling Developer mode did not return Matrix Simulation to Console");
    app.toggle(F::developer_mode,true);
    app.select_page(ui::Page::matrix_simulation);
    app.select(F::matrix_channel, "flat");
    app.edit(F::matrix_en0, "50");
    app.edit(F::matrix_arrival, "0");
    app.edit(F::matrix_carrier, "0");
    app.edit(F::matrix_drift, "0");
    app.edit(F::matrix_clock, "0");
    app.edit(F::matrix_clock_trial, "0");
    app.edit(F::matrix_carrier_radius, "0");
    app.edit(F::matrix_spread, "0");
    const auto& tx_preview_control = matrix_page_action(C::matrix_preview, ui::Page::matrix_simulation);
    check(app.control(tx_preview_control).visible,
          "Matrix emitted TX preview is not available on the simulation page");
    app.select_page(ui::Page::console);
    check(app.field(F::matrix_volume).selected=="50","Matrix setup changed the Console's TX Volume");
    app.select(volume,"100");
    const auto& text_editor=matrix_console_field(F::matrix_message_text);
    const auto& bits_editor=matrix_console_field(F::matrix_message_bits);
    check(app.control(bits_editor).visible && app.field(F::matrix_quiet_slots).selected=="1",
          "Matrix Console should show the editable transmit bits and default to one quiet slot");
    app.activate(matrix_console_command(C::matrix_run_operation));
    check(app.field(F::matrix_status).text=="Enter message text or transmit bits on Console"&&
          !app.enabled(C::matrix_cancel),"Matrix simulation started with an empty Console draft");
    app.edit(text_editor,"A");
    check(app.field(F::matrix_message_bits).text=="1111111101 0000011111"&&
          app.control(text_editor).label.ends_with(" →")&&!app.control(bits_editor).label.ends_with(" →"),
          "Matrix did not show the proposed wire bits or select the text draft");
    app.edit(bits_editor,"00101011x");
    check(app.control(bits_editor).label.ends_with("Use 0 or 1 →"),
          "Matrix did not identify a non-binary transmit edit");
    app.edit(bits_editor,"00101011 0");
    check(app.field(F::matrix_editor_mode).selected=="bits" && app.control(bits_editor).label.ends_with("incl. 1 pad →"),
          "Editing Matrix transmit bits did not switch the draft to Raw and show the wire padding");
    app.activate(matrix_console_command(C::matrix_use_text_draft));
    check(app.field(F::matrix_message_bits).text=="1111111101 0000011111"&&app.control(text_editor).label.ends_with(" →"),
          "Matrix lost the text draft when returning to it");
    app.activate(matrix_console_command(C::matrix_use_bits_draft));
    check(app.field(F::matrix_message_bits).text=="00101011 0"&&app.control(bits_editor).label.ends_with(" →"),
          "Matrix lost the raw draft when returning to it");
    const auto& action=matrix_console_command(C::matrix_run_operation);
    check(app.control(action).visible&&app.control(action).label=="Run simulation"&&app.control(action).enabled,
          "Matrix action is unavailable or mislabeled in Simulation");
    app.select(F::matrix_playback, "fit3");
    console_detector_layout(app);
    const auto& scope_view=matrix_console_field(F::matrix_scope_view);
    check(app.field(F::matrix_scope_view).selected=="auto","Matrix scope does not default to Auto");
    app.select(scope_view,"transmit");
    app.activate(action);
    check(app.field(F::matrix_status).text == "Matrix simulation running"&&!app.control(action).enabled,
          "Matrix simulation did not start through Application");
    app.select_page(ui::Page::matrix_setup);
    app.select(matrix_control(F::matrix_compute),"gpu");
    check(app.field(F::matrix_compute).selected=="gpu"&&
          app.field(F::matrix_processing).text.starts_with("CPU only · "),
          "Selecting GPU only mid-run changed the applied compute mode of the CPU simulation");
    app.select_page(ui::Page::console);

    const auto& waterfall = matrix_bitmap(ui::Bitmap::matrix_waterfall);
    const auto& scope = matrix_bitmap(ui::Bitmap::matrix_scope);
    check(app.control(waterfall).visible,
          "Matrix waterfall is not visible on Console");
    const auto interrupted=[&] {
        constexpr unsigned width=128,height=80;
        BitmapImage pixels(width,height);
        app.bitmap(waterfall,width,height).source.paint(full_bitmap_request(width,height,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){pixels.blit(x,y,block);});
        for(unsigned y=height-theme::waterfall_break_height;y<height;++y)
            for(unsigned x=0;x<width;++x)
                if(waterfall_pixel(pixels,x,y)!=std::array<unsigned char,3>{255,0,0})return false;
        return true;
    };
    check(app.control(scope).visible, "Matrix IQ scope is not visible on Console");
    check(app.control(scope).label=="TX tone trace" && app.control(waterfall).label=="TX waterfall" &&
          app.field(F::matrix_scope_view).selected=="tones"&&!app.control(scope_view).enabled,
          "Matrix did not select decoded tones and the transmit plots during simulation");
    check(app.control(matrix_bitmap(ui::Bitmap::matrix_detector_phase)).visible &&
          app.control(matrix_console_field(F::matrix_decision)).visible,
          "Matrix phase and receiver decision are not visible on Console");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    constexpr auto completed = "Simulation replay ended after scored Matrix message completion";
    std::optional<BitmapPresentation> observed_data;
    std::optional<BitmapPresentation> observed_phase;
    std::optional<BitmapPresentation> observed_tones;
    bool observed_decision = false;
    std::string early_scope;
    bool observed_continuous_replay=false;
    while (std::chrono::steady_clock::now() < deadline &&
           !app.field(F::matrix_status).text.starts_with("Simulation replay ended")) {
        app.tick();
        if(app.field(F::matrix_status).text=="Simulation replay playing"&&app.field(F::matrix_signals).records.empty()) {
            const auto caption=app.bitmap(scope,256).caption;
            if(caption.starts_with("Captured IQ")&&caption.find("ending at sample")!=std::string::npos) {
                if(!early_scope.empty()&&caption!=early_scope)observed_continuous_replay=true;
                early_scope=caption;
            }
        }
        if (!observed_decision &&
            app.field(F::matrix_decision).text.starts_with("DATA accepted · word 172\nUTC address ")) {
            observed_decision = true;
            const auto& plane=matrix_console_field(F::matrix_view);
            const auto spectrum=app.bitmap(waterfall,256);
            check(app.field(F::matrix_view).selected=="spectrum"&&
                  spectrum.caption.find("dB")!=std::string::npos&&spectrum.caption.find("noise")!=std::string::npos,
                  "Matrix simulation did not show a noise-relative receive spectrum by default");
            app.select(plane,"detector");
            auto current = app.bitmap(waterfall, 256);
            if (current.caption.find("Position ") != std::string::npos)
                observed_data = std::move(current);
            app.select(plane,"spectrum");
            const auto& phase = matrix_bitmap(ui::Bitmap::matrix_detector_phase);
            observed_phase = app.bitmap(phase, 256);
            check(app.field(F::matrix_scope_view).selected=="auto"&&app.control(scope_view).enabled&&
                  app.control(scope).label=="Observed IQ trace"&&app.control(waterfall).label=="Receive spectrum waterfall",
                  "Matrix did not restore receive streaming after simulated transmission ended");
            check(app.bitmap(scope,640).caption.find("coherence ")!=std::string::npos,
                  "Matrix Auto scope did not show decoded tones from the received word");
            app.select(scope_view,"tones");
            observed_tones=app.bitmap(scope,640);
            app.select(scope_view,"input");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if(app.field(F::matrix_status).text!=completed||
       app.field(F::matrix_results).text.find("word 172")==std::string::npos||
       app.field(F::matrix_results).text.find("1 scored quiet slot")==std::string::npos)
        throw std::runtime_error("Matrix replay fixture did not score DATA and closure: "+
            app.field(F::matrix_console_status).text+" · "+app.field(F::matrix_results).text);
    check(observed_continuous_replay,"Matrix replay did not advance measured capture before the first decoded word");
    check(app.field(F::matrix_signals).records.size()==1 &&
          app.field(F::matrix_signal_detail).text.find("DATA duration ~")!=std::string::npos &&
          app.field(F::matrix_signal_detail).text.find("0010101100")!=std::string::npos,
          "Matrix Console did not receive the edited raw message and its final zero padding");
    check(app.field(F::matrix_decision).text.starts_with("Message complete\nUTC address "),
          "Matrix Console did not show the latest completion receipt after one quiet slot");
    const auto& summary=app.field(F::matrix_processing).text;
    check(summary.starts_with("CPU only · ") && summary.find("workers") != std::string::npos &&
          summary.find("samples") != std::string::npos &&
          summary.find("Simulation rendered samples · CPU ") != std::string::npos &&
          summary.find("Energy scoring: ") != std::string::npos &&
          summary.find("Simulation wall time") != std::string::npos &&
          summary.find("channel and noise") != std::string::npos,
          "Matrix processing summary did not publish the applied CPU mode, scoped work and stage timings");
    app.select_page(ui::Page::matrix_setup);
    app.select(matrix_control(F::matrix_compute),"cpu");
    app.select_page(ui::Page::console);

    check(observed_decision && observed_data && observed_data->revision > 0,
          "Matrix simulation did not publish detector rows to the waterfall");
    check(observed_phase && observed_phase->revision > 0 &&
          observed_phase->caption.find("Phase") != std::string::npos,
          "Matrix phase plot did not render the admitted DATA receipt during replay");
    check(observed_tones && observed_tones->caption.find("coherence ")!=std::string::npos &&
          observed_tones->caption.find("12.5 Hz downmix")!=std::string::npos,
          "Matrix narrowband scope did not show the accepted tone's coherence");
    BitmapImage tone_image(640,50),pending_image(640,50);
    observed_tones->source.paint(full_bitmap_request(640,50,false,true),
        [&](unsigned x,unsigned y,PixelBlock block){tone_image.blit(x,y,block);});
    matrix_ui::Waterfall no_tones;
    no_tones.tone_source(640,50).paint(full_bitmap_request(640,50,false,true),
        [&](unsigned x,unsigned y,PixelBlock block){pending_image.blit(x,y,block);});
    check(tone_image.pixels()!=pending_image.pixels(),"Matrix tone scope did not paint the accepted signal");
    const auto has_label=[&](unsigned first,unsigned end) {
        const auto& pixels=tone_image.pixels();
        for(auto offset=3*640*first;offset<3*640*end;offset+=3)
            if(pixels[offset]==218&&pixels[offset+1]==226&&pixels[offset+2]==234)return true;
        return false;
    };
    check(has_label(0,10)&&has_label(10,20),"Matrix tone coherence labels did not populate both lanes");
    check(app.bitmap(scope, 256).caption.find("6.14 s window · configured word 5.12 s") != std::string::npos,
          "Matrix IQ scope did not retain a complete received word in replay");
    const auto& scrollbar=matrix_console_field(F::matrix_history_scroll);
    const auto newest=app.field(F::matrix_history_scroll).scroll.maximum;
    check(newest>0 && app.field(F::matrix_history_scroll).scroll.position==newest,
          "Matrix waterfall was not following the latest observation");
    const auto& browser=matrix_console_field(F::matrix_signals);
    const auto message=app.field(F::matrix_signals).records.front().id;
    app.select(browser,message);
    const auto message_position=app.field(F::matrix_history_scroll).scroll.position;
    check(message_position>0&&message_position<newest&&app.field(F::matrix_signals).selected==message&&
          app.field(F::matrix_decision).text.starts_with("DATA accepted · word 172")&&
          app.field(F::matrix_results).text.find("MESSAGE COMPLETE")==std::string::npos&&
          app.bitmap(matrix_bitmap(ui::Bitmap::matrix_detector_phase),256).caption.find("32/32")!=std::string::npos,
          "Selecting a received Matrix message did not seek all diagnostics to its final DATA tone");
    app.select(scope_view,"tones");
    check(app.field(F::matrix_history_scroll).scroll.position==message_position&&
          app.bitmap(scope,640).caption.starts_with("Tone 32"),
          "Changing the scope view moved away from the selected Matrix message");
    const auto normal_page=app.field(F::matrix_history_scroll).scroll.page;
    app.gesture(scope,scope.ctrl_wheel_up);
    check(app.field(F::matrix_history_scroll).scroll.position==message_position&&
          app.field(F::matrix_history_scroll).scroll.page<normal_page&&
          app.bitmap(scope,640).caption.find("3.07 s window")!=std::string::npos,
          "Matrix zoom did not narrow the plots around the selected message");
    app.gesture(waterfall,waterfall.ctrl_wheel_down);
    app.gesture(waterfall,waterfall.ctrl_wheel_down);
    check(app.field(F::matrix_history_scroll).scroll.position==message_position&&
          app.field(F::matrix_history_scroll).scroll.page==normal_page&&
          app.bitmap(scope,640).caption.find("6.14 s window")!=std::string::npos,
          "Matrix zoom out scrolled the message away or went wider than normal");
    app.select(browser,message);
    const auto click_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(app.field(F::matrix_history_scroll).scroll.position!=newest&&
          std::chrono::steady_clock::now()<click_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        app.tick();
    }
    check(app.field(F::matrix_history_scroll).scroll.position==newest&&
          app.field(F::matrix_decision).text.starts_with("Message complete"),
          "Matrix plots held the selected message after the idle period");
    app.select(scope_view,"input");
    app.scroll(scrollbar,0,true);
    check(app.field(F::matrix_history_scroll).scroll.position==0 &&
          app.field(F::matrix_decision).text.starts_with("DATA accepted · word 172")&&
          app.field(F::matrix_signals).selected==message&&
          app.bitmap(scope,640).caption.find("ending at sample 512")!=std::string::npos&&
          app.bitmap(scope,640).caption.find("0.16 s history")!=std::string::npos,
          "Matrix scrollbar did not select the oldest observation");
    app.scroll(scrollbar,newest,false);
    check(app.field(F::matrix_history_scroll).scroll.position==newest &&
          app.field(F::matrix_decision).text.starts_with("Message complete"),
          "Matrix waterfall did not follow immediately when scrolled to the bottom");
    app.scroll(scrollbar,0,false);
    check(scrollbar.click==C::matrix_follow && waterfall.click==C::none && waterfall.double_click==C::none,
          "Matrix Follow should be attached to the scrollbar's down arrow");
    app.gesture(scrollbar,scrollbar.click);
    check(app.field(F::matrix_history_scroll).scroll.position==newest &&
          app.field(F::matrix_decision).text.starts_with("Message complete"),
          "Matrix waterfall down arrow did not return to newest immediately");
    const auto& phase = matrix_bitmap(ui::Bitmap::matrix_detector_phase);
    const auto quiet_phase = app.bitmap(phase, 256);
    check(quiet_phase.caption.starts_with("Scored absence"),
          "Matrix Console phase plot did not follow the quiet completion receipt");
    BitmapImage data_phase_image(256, 96), quiet_phase_image(256, 96);
    observed_phase->source.paint(full_bitmap_request(256, 96, false, true),
        [&](unsigned x, unsigned y, PixelBlock block) { data_phase_image.blit(x, y, block); });
    quiet_phase.source.paint(full_bitmap_request(256, 96, false, true),
        [&](unsigned x, unsigned y, PixelBlock block) { quiet_phase_image.blit(x, y, block); });
    check(data_phase_image.pixels() != quiet_phase_image.pixels(),
          "The admitted Matrix receipt did not produce a phase trace");
    BitmapImage image(256, 96);
    observed_data->source.paint(full_bitmap_request(256, 96),
        [&](unsigned x, unsigned y, PixelBlock block) { image.blit(x, y, block); });
    check(!image.pixels().empty() &&
          std::any_of(image.pixels().begin(), image.pixels().end(),
                      [](unsigned char value) { return value != 0; }),
          "Matrix simulation waterfall rendered no detector data");
    check(!interrupted(),"A completed Matrix simulation acquired a spurious interruption");

    app.select(scope_view,"transmit");
    const auto tx_scope=app.bitmap(scope,640);
    const auto tx_waterfall=app.bitmap(waterfall,256);
    check(tx_scope.title=="TX tone trace"&&tx_scope.caption.starts_with("Simulated TX source · before channel")&&
          tx_scope.caption.find("coherence 100%")!=std::string::npos&&
          tx_scope.caption.find("ending at sample 16384")!=std::string::npos&&
          tx_waterfall.title=="TX waterfall"&&tx_waterfall.caption.starts_with("Simulated TX source · before channel"),
          "Matrix failed to retain the exact one-word simulated TX timeline on both plots");
    check(app.field(F::matrix_signals).records.size()==1 &&
          app.field(F::matrix_signal_detail).text.find("0010101100")!=std::string::npos,
          "Matrix TX plot selection changed the received message record");
    app.select(scope_view,"input");
    check(app.bitmap(scope,256).title=="Observed IQ trace","Matrix Console did not return from TX to receiver plots");
    const auto& clear=matrix_console_command(C::matrix_clear_received);
    check(app.control(clear).visible&&app.control(clear).enabled,"Matrix Clear received was unavailable for a received message");
    app.activate(clear);
    check(app.field(F::matrix_signals).records.empty()&&app.field(F::matrix_signal_detail).text.empty()&&
          app.field(F::matrix_history_scroll).scroll.maximum==0&&!app.enabled(C::matrix_replay)&&
          app.field(F::matrix_processing).text.find(" · 0 samples · ")!=std::string::npos&&
          app.field(F::matrix_processing).text.find("Energy scoring: 0 CPU / 0 GPU assignments")!=std::string::npos&&
          !app.control(clear).enabled,"Matrix Clear received left records, plot history or a replay");

    const auto received = app.field(F::matrix_results).text;
    app.select_page(ui::Page::matrix_simulation);
    app.activate(tx_preview_control);
    const auto& transmit_preview = matrix_page_bitmap(ui::Bitmap::matrix_tx_preview,
                                                       ui::Page::matrix_simulation);
    const auto preview_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < preview_deadline &&
           app.bitmap(transmit_preview, 256).caption.find("AWGN reference") == std::string::npos) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.bitmap(transmit_preview, 256).caption.find("AWGN reference") != std::string::npos &&
          app.field(F::matrix_results).text == received,
          "Matrix emitted preview did not render independently of receiver history");

    app.select_page(ui::Page::console);
    app.select(scope_view,"transmit");
    check(app.bitmap(scope,640).caption!=tx_scope.caption,
          "Clear left the previous simulation output on the transmit scope");
    app.select(scope_view,"input");
    app.activate(matrix_console_command(C::matrix_replay));
    check(app.field(F::matrix_results).text.find("MESSAGE COMPLETE") == std::string::npos &&
          app.bitmap(phase, 256).caption == "Waiting for receipt",
          "Matrix replay inherited an earlier completion decision");

    app.select(scope_view,"tones");
    app.select(scope_view,"transmit");
    const auto& start=matrix_console_command(C::matrix_run_operation);
    app.activate(start);
    app.activate(matrix_console_command(C::matrix_cancel));
    const auto cancel_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(std::chrono::steady_clock::now()<cancel_deadline&&!app.control(scope_view).enabled) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.control(start).enabled&&app.control(scope_view).enabled&&
          app.field(F::matrix_scope_view).selected=="tones"&&app.control(scope).label=="Observed IQ trace"&&
          app.control(waterfall).label=="Receive spectrum waterfall",
          "Matrix cancellation left the transmitted plots active or lost the receive tone preference");

    // Use a longer input so the first measured rows reach the GUI while
    // the simulation is still running. Switching modems stops that stream.
    app.edit(bits_editor,std::string(600,'1'));
    app.activate(start);
    const auto partial=[&] {
        return app.control(waterfall).label=="Receive spectrum waterfall"&&
            app.field(F::matrix_history_scroll).scroll.maximum>0&&app.enabled(C::matrix_cancel);
    };
    const auto partial_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(!partial()&&std::chrono::steady_clock::now()<partial_deadline) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(partial()&&!interrupted(),"Matrix simulation did not expose uninterrupted receive rows");
    app.select(F::fast_mode,"fast");
    app.select(F::fast_mode,"matrix");
    const auto stop_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(!app.control(start).enabled&&std::chrono::steady_clock::now()<stop_deadline) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.control(start).enabled&&app.field(F::matrix_status).text.starts_with("Simulation cancelled")&&
          interrupted(),"Switching modems lost the interrupted simulation boundary");
    app.edit(bits_editor,"00101011 0");
    app.select(F::fast_mode, "fast");
    check(app.field(F::fast_mode).selected == "fast" &&
          !app.control(waterfall).visible &&
          app.field(F::matrix_message_bits).text == "00101011 0",
          "Switching away from Matrix did not hide its surface or retain its draft");
    app.close();
}

void matrix_console_qr_preview_tracks_text_draft() {
    using F=ui::Field;
    using C=ui::Command;
    Application app({.simulation_only=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);

    const auto& qr=matrix_bitmap(ui::Bitmap::matrix_qr);
    const auto& brightness=matrix_console_field(F::matrix_qr_brightness);
    const auto& link_command=matrix_console_field(F::matrix_link_command);
    const auto& load=matrix_console_command(C::matrix_load_link_command);
    const auto& message=matrix_console_field(F::matrix_message_text);
    const auto& bits=matrix_console_field(F::matrix_message_bits);
    check(app.control(qr).visible&&app.control(brightness).visible&&
          !app.control(link_command).visible&&!app.control(load).visible&&
          app.field(F::matrix_qr_brightness).selected=="dark"&&
          app.field(F::matrix_qr_brightness).options.size()==4,
          "Matrix Console did not default to a dark message QR with Developer link controls hidden");
    const auto blank=render_matrix_bitmap(app,ui::Bitmap::matrix_qr);
    app.edit(message,"matrix text QR draft");
    const auto text_qr=render_matrix_bitmap(app,ui::Bitmap::matrix_qr);
    check(text_qr!=blank&&app.bitmap(qr,128).source.sampling()==BitmapSampling::discrete,
          "Matrix QR did not render the active text draft with discrete modules");
    app.select(F::matrix_qr_brightness,"normal");
    const auto normal=render_matrix_bitmap(app,ui::Bitmap::matrix_qr);
    app.select(F::matrix_qr_brightness,"dim");
    const auto dim=render_matrix_bitmap(app,ui::Bitmap::matrix_qr);
    app.select(F::matrix_qr_brightness,"off");
    const auto off=render_matrix_bitmap(app,ui::Bitmap::matrix_qr);
    check(normal!=text_qr&&dim!=normal&&off!=dim,
          "Matrix QR brightness choices did not produce distinct module renderings");

    app.select(F::matrix_qr_brightness,"dark");
    app.edit(bits,"0101101011");
    const auto& use_bits=matrix_console_command(C::matrix_use_bits_draft);
    const auto& use_text=matrix_console_command(C::matrix_use_text_draft);
    check(app.control(use_bits).visible&&app.control(use_bits).label=="Use bits  +"&&
          app.control(use_text).visible&&app.control(use_text).label=="Use text",
          "The Matrix draft marker did not follow raw edits");
    check(render_matrix_bitmap(app,ui::Bitmap::matrix_qr)==blank,
          "Raw-bit Matrix drafts leaked stale text into the QR preview");
    app.activate(C::matrix_use_text_draft);
    check(app.control(use_text).label=="Use text  +"&&app.control(use_bits).label=="Use bits",
          "The draft marker did not return to text");
    const auto restored=render_matrix_bitmap(app,ui::Bitmap::matrix_qr);
    const auto encoded_text_bits=app.field(F::matrix_message_bits).text;
    check(restored==text_qr&&app.field(F::matrix_message_text).text=="matrix text QR draft"&&
          !encoded_text_bits.empty(),
          "Switching Matrix draft modes lost the text draft or failed to restore its QR");
    app.activate(C::matrix_use_bits_draft);
    check(app.field(F::matrix_message_bits).text=="0101101011"&&
          app.field(F::matrix_message_text).text=="matrix text QR draft",
          "Switching back to the raw-bits draft lost its independently edited contents");
    app.activate(C::matrix_use_text_draft);

    app.toggle(F::developer_mode,true);
    check(app.control(link_command).visible&&app.control(load).visible&&
          !app.control(qr).visible&&!app.control(brightness).visible&&
          app.field(F::matrix_message_text).text=="matrix text QR draft"&&
          app.field(F::matrix_message_bits).text==encoded_text_bits,
          "Developer mode did not replace the QR with Link command while preserving both drafts");
    app.toggle(F::developer_mode,false);
    check(app.control(qr).visible&&app.control(brightness).visible&&!app.control(link_command).visible&&
          app.field(F::matrix_message_text).text=="matrix text QR draft"&&
          render_matrix_bitmap(app,ui::Bitmap::matrix_qr)==restored,
          "Returning from Developer mode changed the Matrix message QR or draft");

    app.gesture(qr,C::toggle_qr_expanded);
    const auto overlay=app.overlay();
    check(overlay&&!overlay->controls.empty()&&overlay->controls.front().bitmap==ui::Bitmap::matrix_qr,
          "Expanding the Matrix message QR did not display its own bitmap");
    check(app.overlay_key({ui::Key::escape})&&!app.overlay(),
          "Escape did not dismiss the expanded Matrix message QR");
    app.close();
}

void matrix_console_fec_channels() {
    using F = ui::Field;
    using C = ui::Command;
    using namespace std::chrono_literals;
    Application app({.simulation_only = true});
    app.select(F::fast_mode, "matrix");
    app.start();
    app.select_page(ui::Page::console);

    const auto& channel = matrix_console_field(F::matrix_fec_channel);
    const auto& command = matrix_console_field(F::matrix_link_command);
    const auto& load = matrix_console_command(C::matrix_load_link_command);
    const auto view = app.control(channel);
    const auto& state = app.field(F::matrix_fec_channel);
    const std::string_view help(channel.help);
    check(view.label == "FEC Channels" && help.find("Match the FEC channel at both stations.") != std::string_view::npos &&
          help.find("match the spacecraft and Console or scheduled operation") != std::string_view::npos &&
          help.find("On terrestrial links match the nominal frequency.") != std::string_view::npos &&
          help.ends_with("Beware this is not Spread-Spectrum, SNR will degrade far more rapidly with overlapping frequency use "
                         "due to competing FSK tones directly reducing quiet vs active tone energy and being indistinguishable "
                         "before error correction."),
          "Matrix FEC Channels lost its setup guidance or interference warning");
    check(channel.kind == ui::Kind::text && channel.byte_limit == 5 &&
          view.visible && view.enabled && state.text == "0" && state.options.size() == 12 &&
          state.options.back().id == "suggest" && state.options.back().label == "Suggest",
          "Matrix Console did not expose editable FEC presets and Suggest");
    for (unsigned n = 0; n <= 10; ++n) {
        const auto id = std::to_string(n);
        const auto label = n ? id : "0 (default)";
        check(std::ranges::any_of(state.options, [&](const auto& option) {
                  return option.id == id && option.label == label;
              }), "Matrix FEC channel options have incorrect values or labels");
    }
    const auto settle = [&] {
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while (app.field(F::matrix_link_status).text == "Applying…" &&
               std::chrono::steady_clock::now() < deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        check(app.field(F::matrix_link_status).text == "Accepted",
              "Matrix rejected a valid FEC channel configuration");
    };
    const auto exported_channel = [&] {
        return launch_command::parse_matrix_link(app.field(F::matrix_link_command).text).fec_channel.value_or("0");
    };

    app.preset(channel, "7");
    settle();
    check(state.text == "7" && exported_channel() == "7" &&
          app.field(F::matrix_link_plan).text.find("Active channel 14001550.000 Hz · 25.000 Hz grid · FEC channel 7") != std::string::npos,
          "Matrix did not apply and export the selected FEC channel");
    for (const auto* invalid : {"", "Team", "a-b", "a b", "é", "25dog", "1e0", "dog25"}) {
        app.edit(channel, invalid);
        check(!app.enabled(C::matrix_start) && !app.enabled(C::matrix_preview) &&
              app.field(F::matrix_link_status).text_tone == ui::TextTone::alert &&
              app.field(F::matrix_link_status).text == "1–5 letters (a–z)\nor 1–5 digits" &&
              exported_channel() == "7",
              "An invalid FEC edit changed the active channel or allowed simulation");
    }
    // Suggest can replace an invalid draft and repeat without leaving the action selected.
    for (unsigned i = 0; i < 3; ++i) {
        const auto previous = state.text;
        app.preset(channel, "suggest");
        check(state.text.size() == 5 && state.text != previous && state.text.front() != '0' &&
              state.text.find_first_not_of("0123456789") == std::string::npos &&
              exported_channel() == state.text && app.enabled(C::matrix_start) &&
              app.field(F::matrix_link_plan).text.find("FEC channel " + state.text) != std::string::npos,
              "Suggest did not apply a fresh five-digit FEC channel from 10000 to 99999");
    }
    app.edit(channel, "field");
    settle();
    check(state.text == "field" && exported_channel() == "field" &&
          app.field(F::matrix_link_plan).text.find("FEC channel field") != std::string::npos &&
          app.enabled(C::matrix_start), "Matrix did not apply a full-length channel name");
    app.edit(channel, "fields");
    check(state.text == "field" && exported_channel() == "field",
          "An overlength FEC channel replaced the accepted name");
    const auto saved = app.field(F::matrix_link_command).text;
    app.toggle(F::developer_mode, true); // Link command editing is a Developer control.
    app.edit(command, "--path-loss-db 129");
    app.activate(load);
    settle();
    check(state.text == "field" && exported_channel() == "field",
          "A partial Matrix link command lost the selected FEC channel");
    app.edit(command, "--fec-channel 4");
    app.activate(load);
    settle();
    check(state.text == "4" && exported_channel() == "4" &&
          app.field(F::matrix_link_command).text.find("--fec-channel 4") != std::string::npos,
          "Matrix did not load and export the selected FEC channel");
    app.edit(command, saved);
    app.activate(load);
    settle();
    check(state.text == "field" && exported_channel() == "field",
          "A saved Matrix link command did not restore its FEC channel");
    app.toggle(F::developer_mode, false);
    app.select(F::matrix_link_preset, "hf");
    settle();
    check(state.text == "field" && exported_channel() == "field",
          "A Matrix link preset unexpectedly changed the operating FEC channel");
    app.toggle(F::developer_mode, true);
    app.edit(command, "--tx-power 2mW --path-loss-db 130 --noise-dbm-hz -137 --extra-margin-db 10 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset ft8-disturbed "
        "--waveform auto --shift 14e6 --carrier auto --oscillator-environment auto");
    app.activate(load);
    settle();
    check(state.text == "0" && exported_channel() == "0",
          "A complete legacy Matrix link command did not restore the default FEC channel");
    app.edit(F::matrix_shift, "20");
    app.preset(channel, "10");
    check(app.field(F::matrix_link_plan).text.starts_with("Manual waveform settings") &&
          app.field(F::matrix_link_plan).text.find("Active channel 14001575.000 Hz · 25.000 Hz grid · FEC channel 10") != std::string::npos,
          "A Matrix channel change lost the manual shift or the accepted RF translation");
    app.edit(channel, "01");
    check(exported_channel() == "01" &&
          app.field(F::matrix_link_plan).text.find("14001575.000 Hz · 25.000 Hz grid · FEC channel 01") != std::string::npos,
          "An exact named channel lost its leading zero or reset the manual waveform");
    app.close();
}

void matrix_console_applies_only_supported_plans() {
    using F = ui::Field;
    using C = ui::Command;
    Application app({.simulation_only = true});
    app.select(F::fast_mode, "matrix");
    app.start();
    app.select_page(ui::Page::console);

    const auto has_option = [&](F field, std::string_view id) {
        const auto& options = app.field(field).options;
        return std::ranges::any_of(options, [&](const auto& option) { return option.id == id; });
    };
    check(has_option(F::transceiver_shift, "ic-7100") &&
          has_option(F::transceiver_baseband, "gpsdo-ocxo") &&
          has_option(F::matrix_link_spread, "ft8-disturbed"),
          "Matrix link setup does not expose the shared Fast oscillator and spread presets");
    for(const auto& spread:datapump::tuning::spread_presets())
        check(has_option(F::matrix_link_spread,spread.id),"Matrix omitted a shared Fast spread preset");
    check(has_option(F::matrix_link_spread,datapump::tuning::fast_acoustic_worst_spread.id)&&
          app.field(F::matrix_link_spread).options.size()==datapump::tuning::spread_presets().size()+2,
          "Matrix omitted a Fast spread declaration or offered a duplicate");
    const auto& waveform_options=app.field(F::matrix_profile).options;
    check(waveform_options.size()==matrix::supported_waveforms.size()+1&&
          waveform_options.front().id=="auto"&&waveform_options.front().label=="Auto",
          "Matrix did not put Auto ahead of the fixed waveform profiles");
    for(std::size_t i=0;i<matrix::supported_waveforms.size();++i) {
        const auto profile=matrix::supported_waveforms[i];
        check(waveform_options[i+1].id==matrix::waveform_id(profile)&&
              waveform_options[i+1].label==matrix::waveform_label(profile),
              "Matrix waveform menu did not preserve the catalog's rates and spacing");
    }
    for(const auto total:matrix::long_tone_holds) {
        for(const auto visits:{1U,2U,4U}) {
            const auto cells=total/visits;
            if(total%visits==0&&matrix::valid_long_tone_hold(visits,cells))
                check(has_option(F::matrix_hold,std::to_string(cells)),
                      "Matrix omitted a supported long-tone hold per visit from the setup choices");
        }
    }

    using namespace std::chrono_literals;
    const auto& power = matrix_console_field(F::matrix_radio_fsk);
    const auto& command = matrix_console_field(F::matrix_link_command);
    const auto& load = matrix_console_command(C::matrix_load_link_command);
    const auto settle=[&] {
        const auto deadline=std::chrono::steady_clock::now()+2s;
        while(app.field(F::matrix_link_status).text=="Applying…"&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
    };
    matrix::Profile geometry;
    geometry.address_mode=matrix::AddressMode::utc;
    const auto default_plan=default_matrix_link_plan();
    const auto& default_status=app.field(F::matrix_console_status).text;
    check(app.control(power).visible&&
          app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_profile).selected=="auto"&&default_plan.fits&&
          default_status.starts_with(matrix_fsk_prefix(default_plan.profile))&&
          default_status.find("dB est")!=std::string::npos,
          "Matrix Console did not show the geometry and margin of its default automatic plan");
    const auto& slew=matrix_page_control(F::matrix_link_carrier_slew,ui::Page::matrix_setup);
    check(slew.developer_only&&!app.control(slew).visible&&app.field(F::matrix_link_carrier_slew).text=="preset",
          "Matrix exposed the measured override in routine operation");
    app.toggle(F::developer_mode,true);
    app.select_page(ui::Page::matrix_setup);
    check(app.control(matrix_page_control(F::matrix_link_plan,ui::Page::matrix_setup)).visible,
          "Matrix Setup lost its detailed estimate");
    check(app.control(slew).visible&&app.control(slew).enabled,
          "Developer mode did not expose the Matrix carrier slew declaration");
    app.toggle(F::developer_mode,false);
    app.select_page(ui::Page::console);
    const auto& environment=matrix_console_field(F::matrix_link_environment);
    const auto& rf_environment=matrix_console_field(F::matrix_link_rf_environment);
    const auto& environment_state=app.field(F::matrix_link_environment);
    check(environment.developer_only&&rf_environment.developer_only&&
          !app.control(environment).visible&&!app.control(rf_environment).visible&&environment_state.selected=="auto"&&
          std::ranges::any_of(environment_state.options,[](const auto& option) {
              return option.id=="indoor-hvac"&&option.label.find("4%/100 ppm/5 min")!=std::string::npos;
          })&&app.field(F::matrix_link_plan).text.find("ppm change")!=std::string::npos,
          "Routine Matrix operation did not hide the environment overrides and retain Auto");
    app.select(environment,"rapid-thermal");
    check(environment_state.selected=="auto","Matrix accepted a hidden oscillator environment edit");
    app.toggle(F::developer_mode,true);
    check(app.control(rf_environment).visible&&app.control(rf_environment).enabled,
          "Developer mode did not expose the default independent RF environment");
    app.edit(command,"--tx-power 1mW --path-loss-db 154 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator baseband-clock --spread-preset hf-midlatitude-moderate "
        "--waveform auto --shift 0 --carrier auto --oscillator-environment auto");
    app.activate(load);
    settle();
    check(app.control(environment).visible&&app.control(environment).enabled&&
          app.control(rf_environment).visible&&!app.control(rf_environment).enabled,
          "Developer mode did not expose both environments and identify the shared reference");
    app.select(environment,"rapid-thermal");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_command).text.find("--oscillator-environment rapid-thermal")!=std::string::npos,
          "Selecting a Console oscillator environment did not automatically apply it");
    app.select(environment,"auto");
    settle();

    app.edit(command,"./datapump-gui --modem matrix --tx-power 1mW --path-loss-db 175 --noise-dbm-hz -174 "
        "--extra-margin-db 3 --oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-midlatitude-moderate "
        "--waveform auto --shift 3e+07 --oscillator-environment auto");
    app.activate(load);
    settle();
    const auto& ic7100_command=app.field(F::matrix_link_command).text;
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_loss).text=="175"&&app.field(F::matrix_link_rf_shift).text=="30,000 kHz"&&
          app.field(F::matrix_link_shift_oscillator).selected=="ic-7100"&&
          app.field(F::matrix_link_environment).selected=="auto"&&
          std::ranges::any_of(app.field(F::matrix_link_rf_environment).options,[](const auto& option) {
              return option.id=="indoor-hvac"&&option.label.find("24%/1 ppm/1 min")!=std::string::npos;
          })&&
          app.field(F::matrix_link_plan).text.find("RF oscillator · ")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("±30.0000 Hz at the RF shift")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("±0.2487 Hz at the audio-band edge")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("spectral detector")!=std::string::npos&&
          ic7100_command.find("--oscillator-environment auto")!=std::string::npos&&
          ic7100_command.find("--carrier-slew-hz-per-second")==std::string::npos,
          "Matrix did not keep the crystal and radio allowances separate in the 175 dB Auto plan");
    check(app.control(rf_environment).enabled,"Matrix disabled the RF environment for an independent oscillator");
    app.select(rf_environment,"steady-room");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&environment_state.selected=="auto"&&
          app.field(F::matrix_link_plan).text.find("Baseband clock · Auto (Indoor operation) · 4% of 100 ppm")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("RF oscillator · Steady room · 30% of 1 ppm")!=std::string::npos,
          "Matrix changed the baseband environment when only the RF environment was edited");
    app.select(environment,"rapid-thermal");
    settle();
    const auto split_command=app.field(F::matrix_link_command).text;
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_rf_environment).selected=="steady-room"&&
          split_command.find("--oscillator-environment rapid-thermal")!=std::string::npos&&
          split_command.find("--rf-oscillator-environment steady-room")!=std::string::npos,
          "Matrix did not preserve the independent RF override after a baseband environment edit");
    app.edit(command,"--oscillator-environment steady-room --baseband-oscillator-environment rapid-thermal");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&environment_state.selected=="rapid-thermal"&&
          app.field(F::matrix_link_rf_environment).selected=="steady-room"&&
          app.field(F::matrix_link_command).text==split_command,
          "Loading a baseband-only override did not preserve the common environment for RF");
    app.toggle(F::developer_mode,false);
    check(!app.control(environment).visible&&!app.control(rf_environment).visible&&
          app.field(F::matrix_link_command).text==split_command,
          "Hiding Developer mode changed the applied oscillator environments");

    app.toggle(F::developer_mode,true);
    app.edit(command,"--path-loss-db 154 --rf-oscillator baseband-clock --shift 0");
    app.activate(load);
    settle();
    check(app.control(rf_environment).visible&&!app.control(rf_environment).enabled&&
          app.field(F::matrix_link_rf_environment).selected=="steady-room",
          "Matrix applied or discarded a stored independent RF environment on a shared reference");
    app.edit(command,"--oscillator-environment auto");
    app.activate(load);
    settle();

    const auto dropdown_edit=std::chrono::steady_clock::now();
    app.select(F::transceiver_baseband,"off");
    check(app.field(F::matrix_link_status).text=="Applying…"&&
          std::stod(app.field(F::matrix_clock_trial).text)==0.,
          "Matrix did not acknowledge an already-applied dropdown change");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          std::chrono::steady_clock::now()-dropdown_edit>=400ms,
          "Matrix did not keep Applying visible briefly after dropdown changes");

    const auto first_en0=app.field(F::matrix_en0).text;
    app.edit(power,"");
    app.edit(power,"2");
    check(app.field(F::matrix_link_status).text=="Applying…"&&app.field(F::matrix_en0).text==first_en0,
          "Matrix committed an incomplete numeric link edit");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_command).text.find("--tx-power 2mW")!=std::string::npos,
          "Matrix did not automatically apply a complete numeric link edit");

    app.edit(command,"--tx-power 40W --path-loss-db 154 --oscillator off --rf-oscillator ic-7100 --spread-preset hf-best "
                     "--shift 0 --experimental-daily-carrier");
    app.activate(load);
    check(app.field(F::matrix_link_status).text=="Applying…"&&app.field(F::matrix_radio_fsk).text=="40",
          "Matrix did not acknowledge an accepted command while showing its settings");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&app.field(F::matrix_radio_fsk).text=="40"&&
          app.field(F::matrix_radio_fsk_unit).selected=="w"&&
          app.field(F::matrix_link_command).text.find("--tx-power 40W")!=std::string::npos,
          "Matrix failed to load and normalize a complete valid link command");
    const auto accepted_radius=app.field(F::matrix_carrier_radius).text;
    const auto accepted_command=app.field(F::matrix_link_command).text;
    // One ppm at 4 GHz is outside even the wide IF's carrier range.
    app.edit(F::transceiver_rf_shift,"4e9");
    settle();
    check(app.field(F::matrix_link_status).text=="Rejected"&&
          app.field(F::matrix_link_plan).text.find("wide receive IF")!=std::string::npos&&
          app.field(F::matrix_carrier_radius).text==accepted_radius&&
          app.field(F::matrix_link_command).text==accepted_command,
          "An out-of-range link edit replaced the last accepted receiver settings");
    app.edit(F::transceiver_rf_shift,"0");
    settle();
    app.edit(F::matrix_link_loss,"153");
    app.edit(command,"--tx-power 2mW --shift 4e9");
    app.activate(load);
    check(app.field(F::matrix_link_status).text=="Applying…","Matrix did not acknowledge a rejected command");
    settle();
    check(app.field(F::matrix_link_status).text=="Rejected command"&&
          app.field(F::matrix_link_plan).text.starts_with("Link settings accepted")&&
          app.field(F::matrix_link_loss).text=="153"&&app.field(F::matrix_radio_fsk).text=="40"&&
          app.field(F::matrix_link_rf_shift).text=="0 kHz",
          "Matrix lost the command rejection or the earlier valid link edit");

    app.edit(command,"--spread-preset aurora-worst --waveform auto");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_profile).selected=="auto"&&app.field(F::matrix_profile).options.front().label=="Auto"&&
          app.field(F::matrix_console_status).text.starts_with("FSK 15.625 Hz rate / 125 Hz spacing"),
          "Matrix did not choose and show the 125 Hz waveform for Aurora worst");
    const auto aurora_command=app.field(F::matrix_link_command).text;
    app.select(F::matrix_profile,"62.5");
    settle();
    check(app.field(F::matrix_link_status).text=="Rejected"&&
          app.field(F::matrix_link_command).text==aurora_command&&
          app.field(F::matrix_console_status).text.starts_with("FSK 15.625 Hz rate / 125 Hz spacing"),
          "Incompatible forced Matrix waveform replaced the accepted Aurora waveform");
    app.edit(command,"--spread-preset hf-best --waveform 15.625-31.25");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&app.field(F::matrix_profile).selected=="15.625-31.25"&&
          app.field(F::matrix_link_command).text.find("--waveform 15.625-31.25")!=std::string::npos&&
          app.field(F::matrix_console_status).text.starts_with("FSK 15.625 Hz rate / 31.25 Hz spacing"),
          "Matrix did not round-trip a compatible explicit waveform command");
    app.select(F::matrix_hold,"2");
    settle();
    constexpr auto held_waveform="FSK 7.8125 Hz rate / 31.25 Hz spacing";
    const auto& manual_status=app.field(F::matrix_console_status).text;
    check(app.field(F::matrix_link_status).text=="Manual waveform"&&
          manual_status.starts_with(held_waveform)&&manual_status.find("dB est")==std::string::npos,
          "Matrix did not show the manual held rate after resetting the link estimate");
    app.edit(F::transceiver_rf_shift,"4e9");
    settle();
    check(app.field(F::matrix_link_status).text=="Rejected"&&
          app.field(F::matrix_console_status).text.starts_with(held_waveform),
          "A rejected link draft obscured the active manual held rate");
    app.edit(F::transceiver_rf_shift,"0");
    settle();
    app.select(F::matrix_profile,"auto");
    settle();
    app.select(F::matrix_position_pool,"guarded");
    settle();
    check(app.field(F::matrix_link_status).text=="Manual waveform",
          "A manual Matrix waveform change was still labeled as an automatic plan");

    app.select(F::matrix_position_pool,"wide");
    app.edit(command,"--tx-power 1mW --path-loss-db 160 --noise-dbm-hz -174 --extra-margin-db 3 "
                     "--oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-midlatitude-moderate "
                     "--waveform auto --shift 3e+07 --experimental-daily-carrier");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_loss).text=="160",
          "Matrix did not accept the 160 dB HF link used to check weak-link feedback");
    app.edit(F::matrix_link_loss,"170");
    settle();
    const auto weak_plan=matrix::plan_link({.path_loss_db=170.,.shift_hz=30.e6,.shift_oscillator="ic-7100",
        .experimental_daily_carrier=true},geometry);
    const auto weak_status=weak_plan.search.long_carrier_wander_hz>0.f?"Daily model only":"Accepted";
    check(weak_plan.fits&&app.field(F::matrix_link_status).text==weak_status&&
          app.field(F::matrix_hold).selected==std::to_string(weak_plan.profile.cells_per_tone)&&
          app.field(F::matrix_copies).selected==std::to_string(weak_plan.profile.copies)&&
          app.field(F::matrix_console_status).text.starts_with(matrix_fsk_prefix(weak_plan.profile)),
          "Matrix did not apply and show the declared automatic plan at 170 dB");
    const auto& run=matrix_console_command(C::matrix_run_operation);
    app.edit(F::matrix_message_text,"t");
    app.select(F::matrix_hold,"2");
    app.select(F::matrix_search_kind,"trajectories");
    app.activate(run);
    check(!app.enabled(C::matrix_cancel)&&
          app.field(F::matrix_status).text.find("Carrier trajectories require an extended tone hold")!=std::string::npos,
          "Matrix carrier trajectories did not reject an ordinary held waveform");
    app.edit(F::matrix_link_loss,"180");
    settle();
    const auto long_plan=matrix::plan_link({.path_loss_db=180.,.shift_hz=30.e6,.shift_oscillator="ic-7100",
        .experimental_daily_carrier=true},geometry);
    check(long_plan.fits&&long_plan.profile.long_tone_energy()&&long_plan.search.long_carrier_wander_hz>0,
          "The declared 180 dB case has no automatic long-tone trajectory plan");
    const auto planned_hold=std::to_string(long_plan.profile.cells_per_tone);
    const auto planned_copies=std::to_string(long_plan.profile.copies);
    check(app.field(F::matrix_link_status).text=="Daily model only"&&
          app.field(F::matrix_hold).selected==planned_hold&&app.field(F::matrix_copies).selected==planned_copies&&
          app.field(F::matrix_console_status).text.starts_with(matrix_fsk_prefix(long_plan.profile))&&
          app.field(F::matrix_link_command).text.find("--path-loss-db 180")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("Automatic carrier trajectories")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("Oscillator motion adds")!=std::string::npos,
          "Matrix did not apply and show the long-tone plan at 180 dB");
    check(app.field(F::matrix_search_kind).selected=="automatic",
          "Matrix replaced automatic acquisition with a diagnostic override");
    const auto cancel_run=[&] {
        app.activate(matrix_console_command(C::matrix_cancel));
        const auto deadline=std::chrono::steady_clock::now()+5s;
        while(!app.enabled(C::matrix_run_operation)&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        check(app.enabled(C::matrix_run_operation),"Matrix simulation fixture did not cancel");
    };
    app.activate(run);
    check(app.field(F::matrix_status).text=="Matrix simulation running"&&
          app.field(F::matrix_simulation_applied).text.starts_with("Declared · Gaussian rays · 0.5 Hz / 1 ms")&&
          app.field(F::matrix_simulation_applied).text.find("Automatic carrier trajectories")!=std::string::npos,
          "Matrix automatic simulation did not run the declared trajectory plan");
    constexpr std::string_view accumulating="Sim · RX accumulating";
    const auto activity_deadline=std::chrono::steady_clock::now()+5s;
    while(app.field(F::matrix_console_status).text.find(accumulating)==std::string::npos&&
          std::chrono::steady_clock::now()<activity_deadline) {
        app.tick();
        std::this_thread::sleep_for(10ms);
    }
    const auto& processing=app.field(F::matrix_processing).text;
    check(app.field(F::matrix_console_status).text.find(accumulating)!=std::string::npos&&
          processing.find("Rolling cells · CPU ")!=std::string::npos&&
          processing.find("Rolling cells · CPU 0 /")==std::string::npos&&
          processing.find("Energy scoring: 0 CPU / 0 GPU assignments")!=std::string::npos&&
          processing.find("Scored 0.000 s")!=std::string::npos,
          "Matrix did not report rolling CPU cells separately from initial energy scoring");
    cancel_run();
    const auto total=long_plan.profile.cells_per_tone*long_plan.profile.copies;
    for(const auto visits:{1U,2U,4U}) {
        const auto cells=total/visits;
        check(matrix::valid_long_tone_hold(visits,cells),"The long link fixture must support all three visit shapes");
        app.select(F::matrix_copies,std::to_string(visits));
        check(app.field(F::matrix_copies).selected==std::to_string(visits)&&
              app.field(F::matrix_hold).selected==std::to_string(cells),
              "Changing extended Matrix copies did not keep the original energy and airtime");
    }
    app.select(F::matrix_copies,"8");
    check(app.field(F::matrix_copies).selected=="4"&&
          app.field(F::matrix_hold).selected==std::to_string(total/4),
          "Rejecting an unsupported Matrix visit count left one of the controls changed");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Daily model only"&&
          app.field(F::matrix_copies).selected==planned_copies&&app.field(F::matrix_hold).selected==planned_hold,
          "Matrix did not restore the automatic visit shape when reloading its link command");
    app.select(F::matrix_search_kind,"trajectories");
    check(app.field(F::matrix_search_kind).selected=="trajectories",
          "Matrix did not offer carrier trajectories for the extended plan");
    const auto planned_radius=app.field(F::matrix_carrier_radius).text;
    app.edit(F::matrix_carrier_radius,"0");
    app.activate(run);
    check(!app.enabled(C::matrix_cancel)&&
          app.field(F::matrix_status).text.find("carrier radius greater than 0 Hz")!=std::string::npos,
          "Matrix carrier trajectories did not reject a zero carrier radius");
    app.select(F::matrix_search_kind,"automatic");
    check(app.field(F::matrix_carrier_radius).text==planned_radius,
          "Selecting Matrix Automatic did not restore the planned carrier radius");
    app.edit(F::matrix_carrier_radius,"0");
    app.activate(run);
    check(!app.enabled(C::matrix_cancel)&&
          app.field(F::matrix_status).text.find("below the automatic trajectory allowance")!=std::string::npos,
          "Matrix silently weakened automatic acquisition when the radius was narrowed");
    app.edit(F::matrix_carrier_radius,planned_radius);
    app.select(F::matrix_search_kind,"coarse");
    app.activate(run);
    check(app.field(F::matrix_status).text=="Matrix simulation running"&&
          app.field(F::matrix_simulation_applied).text.find("carrier trajectories")==std::string::npos&&
          app.field(F::matrix_link_plan).text.find("Automatic carrier trajectories")!=std::string::npos,
          "Matrix coarse simulation changed the accepted automatic trajectory plan");
    cancel_run();
    const auto hf_command=app.field(F::matrix_link_command).text;
    const auto hf_status=app.field(F::matrix_console_status).text;
    app.edit(F::matrix_link_loss,"185");
    settle();
    check(app.field(F::matrix_link_status).text.starts_with("Rejected · ")&&
          app.field(F::matrix_link_command).text==hf_command&&
          app.field(F::matrix_console_status).text==hf_status&&
          app.field(F::matrix_copies).selected==planned_copies&&app.field(F::matrix_hold).selected==planned_hold,
          "Matrix omitted the modeled HF link shortfall or changed the active plan after rejection");
    app.activate(run);
    check(!app.enabled(C::matrix_cancel)&&app.field(F::matrix_status).text.find("dB short")!=std::string::npos,
          "A rejected Matrix draft simulated the previous accepted link or hid the rejection reason");
    app.select(F::matrix_search_kind,"automatic");
    app.select(F::matrix_hold,"2");
    app.activate(run);
    check(app.field(F::matrix_status).text=="Matrix simulation running"&&
          app.field(F::matrix_simulation_applied).text.find("carrier trajectories")==std::string::npos&&
          app.field(F::matrix_simulation_applied).text.find("Clock ±100 ppm")!=std::string::npos,
          "The manual waveform carried stale trajectory search or discarded the oscillator declaration");
    cancel_run();
    app.edit(F::matrix_en0,"");
    app.activate(run);
    check(app.field(F::matrix_status).text=="Simulation channel settings must be numeric",
          "A rejected Matrix link still blocked deliberately selected manual simulation settings");
    struct DiffuseLink {
        int loss;
        const char* oscillator;
        const char* spread;
        const char* channel;
        int iq_rate;
    };
    for(const auto& [loss,oscillator,spread,channel,iq_rate]:std::array{
        DiffuseLink{190,"gpsdo-ocxo","hf-midlatitude-moderate","Declared · Gaussian rays · 0.5 Hz / 1 ms",3200},
        DiffuseLink{191,"gpsdo-ocxo","hf-midlatitude-moderate","Declared · Gaussian rays · 0.5 Hz / 1 ms",3200},
        DiffuseLink{190,"gpsdo-xo","hf-best","Declared · Gaussian rays · 0.1 Hz / 0.5 ms",3200},
        DiffuseLink{170,"gpsdo-xo","hf-moderate","Declared · Gaussian rays · 10 Hz / 6 ms",8000},
        DiffuseLink{174,"gpsdo-xo","hf-moderate","Declared · Gaussian rays · 10 Hz / 6 ms",8000}}) {
        const auto plan=matrix::plan_link({.path_loss_db=double(loss),.shift_hz=30.e6,
            .baseband_oscillator=oscillator,.shift_oscillator="baseband-clock",.spread=spread,
            .oscillator_environment=matrix::OscillatorEnvironment::verified_lock},geometry);
        app.edit(command,"--tx-power 1mW --path-loss-db "+std::to_string(loss)+
            " --noise-dbm-hz -174 --extra-margin-db 3 --oscillator "+oscillator+
            " --rf-oscillator baseband-clock --spread-preset "+spread+" --waveform auto --shift 3e7 --oscillator-environment verified-lock");
        app.activate(load);
        settle();
        // Both 8 kHz cases fit a full page. The 3.2 kHz cases exercise
        // the rolling diffuse receiver with a disciplined reference.
        const bool coded=iq_rate==8000;
        const auto projection=coded?"CPU MFSK short-look power":"CPU rolling diffuse projection";
        check(plan.fits&&plan.profile.coded_mfsk==coded&&plan.search.long_diffuse_projection!=coded&&
              app.field(F::matrix_link_status).text=="Accepted"&&
              plan.profile.iq_rate()==iq_rate&&has_option(F::matrix_hold,std::to_string(plan.profile.cells_per_tone))&&
              app.field(F::matrix_hold).selected==std::to_string(plan.profile.cells_per_tone)&&
              app.field(F::matrix_copies).selected==std::to_string(plan.profile.copies)&&
              app.field(F::matrix_console_status).text.starts_with(matrix_fsk_prefix(plan.profile))&&
              app.field(F::matrix_link_plan).text.find(coded?(loss==170?"640 ms each":"5120 ms each"):
                  "3.0 mHz declared carrier envelope")!=std::string::npos&&
              app.field(F::matrix_link_plan).text.find("Verified GPSDO lock requires ±0.1 ppb pairwise offset")!=std::string::npos&&
              app.field(F::matrix_link_command).text.find("--oscillator-environment verified-lock")!=std::string::npos,
              "Matrix did not apply the loaded GPSDO long link plan");
        app.activate(run);
        check(app.field(F::matrix_status).text=="Matrix simulation running"&&
              app.field(F::matrix_simulation_applied).text.starts_with(channel)&&
              (app.field(F::matrix_simulation_applied).text.find("Doppler-weighted FFT")!=std::string::npos)!=coded,
              "Matrix lost the declared diffuse projection on simulation startup");
        const auto projection_deadline=std::chrono::steady_clock::now()+5s;
        while(app.field(F::matrix_processing).text.find(projection)==std::string::npos&&
              std::chrono::steady_clock::now()<projection_deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        if(app.field(F::matrix_processing).text.find(projection)==std::string::npos)
            throw std::runtime_error("Matrix did not run "+std::string(projection)+" at "+
                std::to_string(loss)+" dB · "+app.field(F::matrix_status).text+" · "+
                app.field(F::matrix_processing).text);
        cancel_run();
    }
    const std::string tcxo_link="--tx-power 1mW --path-loss-db 154 --oscillator gpsdo-tcxo "
        "--rf-oscillator baseband-clock --shift 30MHz --oscillator-environment ";
    app.edit(command,tcxo_link+"auto");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_plan).text.find("Verified GPSDO lock requires ±0.1 ppb pairwise offset")!=std::string::npos&&
          app.field(F::matrix_link_command).text.find("--oscillator-environment auto")!=std::string::npos,
          "Matrix did not disclose the resolved GPSDO lock while preserving the Auto command");
    app.edit(command,tcxo_link+"indoor-hvac");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_plan).text.find("60% of 0.2 ppm / 30 s")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("GPSDO limits apply to the usable output")!=std::string::npos,
          "Matrix did not report the explicit observed-output GPSDO envelope");
    const std::string broad_link="--tx-power 1mW --path-loss-db 154 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator cb-ssb --spread-preset hf-midlatitude-moderate --waveform auto --shift 3e7";
    app.edit(command,broad_link+" --carrier-slew-hz-per-second unknown");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Rejected command"&&
          app.field(F::matrix_status).text.find("slew")!=std::string::npos&&
          app.field(F::matrix_link_environment).selected=="indoor-hvac",
          "Matrix treated a wide-offset oscillator tolerance as a measured carrier slew bound");

    app.edit(command,broad_link+" --carrier-slew-hz-per-second 0.005");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&app.field(F::matrix_link_carrier_slew).text=="0.005"&&
          app.field(F::matrix_link_environment).selected=="custom"&&
          app.field(F::matrix_link_plan).text.find("Declared carrier slew ≤0.005 Hz/s")!=std::string::npos&&
          app.field(F::matrix_link_command).text.find("--carrier-slew-hz-per-second 0.005")!=std::string::npos,
          "Matrix did not apply, disclose and export the requested bound on carrier slew");
    app.select_page(ui::Page::matrix_setup);
    app.edit(slew,"0.006");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_command).text.find("--carrier-slew-hz-per-second 0.006")!=std::string::npos,
          "Editing the measured bound in Matrix Setup did not apply it to the current plan");
    app.select_page(ui::Page::console);
    app.edit(command,"--shift 0 --oscillator-environment indoor-hvac");
    app.activate(load);
    settle();
    const auto& environment_command=app.field(F::matrix_link_command).text;
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_environment).selected=="indoor-hvac"&&
          environment_command.find("--oscillator-environment indoor-hvac")!=std::string::npos&&
          environment_command.find("--carrier-slew-hz-per-second")==std::string::npos,
          "Loading an environment did not replace the prior measured override");

    const auto configured_audio_shift=app.field(F::matrix_shift).text;
    const auto configured_hold=app.field(F::matrix_hold).selected;
    const auto mediocre=matrix::plan_link({.path_loss_db=154.,.shift_hz=30.e6,.shift_oscillator="cb-ssb",
        .experimental_daily_carrier=true},geometry);
    app.edit(command,broad_link+" --experimental-daily-carrier");
    app.activate(load);
    settle();
    const auto& mediocre_text=app.field(F::matrix_link_plan).text;
    check(mediocre.fits&&mediocre.profile.wide_offset_pool()&&app.field(F::matrix_link_status).text=="Daily model only"&&
          app.field(F::matrix_link_carrier_slew).text=="daily"&&
          app.field(F::matrix_link_command).text.find("--experimental-daily-carrier")!=std::string::npos&&
          mediocre_text.find("1850 Hz audio center")!=std::string::npos&&
          mediocre_text.find("Required receive audio ")!=std::string::npos&&
          mediocre_text.find("receiver limit ±31.25 Hz")==std::string::npos&&
          app.field(F::matrix_shift).text==configured_audio_shift&&
          app.field(F::matrix_hold).selected==configured_hold&&
          app.field(F::matrix_hold).display_text==std::to_string(mediocre.profile.cells_per_tone)+" cells (Auto)"&&
          app.field(F::matrix_console_status).text.starts_with(matrix_fsk_prefix(mediocre.profile)),
          "Matrix Console did not distinguish the automatic wide-offset audio geometry from the manual setting");
    const auto wide_carrier=app.field(F::matrix_carrier_radius).text;
    app.edit(F::matrix_carrier_radius,"31.25");
    app.select(F::matrix_start_mode,"aligned");
    check(app.field(F::matrix_carrier_radius).text==wide_carrier&&
          app.field(F::matrix_start_mode).selected=="blind",
          "Wide-offset Matrix allowed a manual search to narrow the declared receiver coverage");
    app.activate(run);
    check(app.field(F::matrix_status).text=="Matrix simulation running"&&
          app.field(F::matrix_simulation_applied).text.starts_with("Declared · Gaussian rays · 0.5 Hz / 1 ms")&&
          app.bitmap(matrix_bitmap(ui::Bitmap::matrix_waterfall),256).caption.find("tune 1850 Hz")!=std::string::npos,
          "Matrix simulation and waterfall did not use the same wide-offset geometry and channel");
    cancel_run();
    app.edit(F::matrix_link_loss,"170");
    settle();
    check(app.field(F::matrix_link_status).text=="Daily model only"&&
          app.field(F::matrix_link_plan).text.starts_with("Link settings conditional on daily carrier motion"),
          "Matrix Console presented a daily-carrier estimate as an unconditional oscillator limit");
    app.edit(command,"--path-loss-db 154 --rf-oscillator crystal");
    app.activate(load);
    settle();
    const auto& crystal_text=app.field(F::matrix_link_plan).text;
    check(app.field(F::matrix_link_status).text=="Daily model only · Wide IF · USB RX -2650 Hz"&&
          crystal_text.find("1850 Hz TX audio center")!=std::string::npos&&
          crystal_text.find("4500 Hz receive mixer · wide IF required")!=std::string::npos&&
          crystal_text.find("2650 Hz below the transmit dial")!=std::string::npos&&
          crystal_text.find("Required receive audio ")!=std::string::npos&&
          crystal_text.find("Verify the radio passes the full receive band")!=std::string::npos,
          "Matrix Console did not show the wide IF receive tuning and unchanged transmit audio");
    app.activate(run);
    check(app.field(F::matrix_status).text=="Matrix simulation running"&&
          app.field(F::matrix_simulation_applied).text.starts_with("Declared · Gaussian rays · 0.5 Hz / 1 ms")&&
          app.bitmap(matrix_bitmap(ui::Bitmap::matrix_waterfall),256).caption.find("tune 1850 Hz")!=std::string::npos,
          "The wide IF simulation used the receive tune on the transmit waterfall or lost diffuse fading");
    cancel_run();
    app.edit(command,"--rf-oscillator ic-7100");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_plan).text.find("Required receive audio ")==std::string::npos&&
          app.field(F::matrix_shift).text==configured_audio_shift&&app.field(F::matrix_hold).display_text.empty(),
          "Switching back to a narrow carrier declaration retained the automatic wide-offset audio setting");
    const matrix::Profile deep_profile{.copies=4,.cells_per_tone=matrix::extended_centered_visit_cells,
        .address_mode=matrix::AddressMode::utc};
    if(deep_profile.long_waveform_samples_fit()) {
        app.edit(command,"--tx-power 1mW --path-loss-db 194 --oscillator gpsdo-xo "
            "--rf-oscillator baseband-clock --shift 3e+07 --spread-preset none --waveform auto --oscillator-environment verified-lock");
        app.activate(load);
        settle();
        check(app.field(F::matrix_link_status).text=="Accepted"&&app.field(F::matrix_copies).selected=="35"&&
              app.field(F::matrix_hold).display_text=="81.92 s MFSK tone (Auto)"&&
              app.field(F::matrix_link_plan).text.find("5-word interleaving")!=std::string::npos,
            "Matrix did not apply the full coherent HF page at the GPSDO flat-channel boundary");
        // Enter the fixed 6.25 Hz waveform at a loss its short hold
        // can meet. Then split a long hold and restore the deep loss.
        app.edit(command,"--path-loss-db 100 --waveform 6.25");
        app.activate(load);
        settle();
        app.select(F::matrix_copies,"1");
        app.select(F::matrix_hold,"409600");
        app.select(F::matrix_copies,"4");
        check(app.field(F::matrix_copies).selected=="4"&&app.field(F::matrix_hold).selected=="102400",
            "Matrix lost the manual four-visit schedule when leaving Auto");
        const auto visit=std::to_string(deep_profile.cells_per_tone);
        app.select(F::matrix_hold,visit);
        app.edit(F::matrix_link_loss,"195.5");
        settle();
        check(app.field(F::matrix_link_status).text=="Accepted"&&app.field(F::matrix_hold).selected==visit&&
              app.field(F::matrix_console_status).text.starts_with(matrix_fsk_prefix(deep_profile))&&
              app.field(F::matrix_console_status).text.find("Reduced HF interleaving (1/5 words)")!=std::string::npos&&
              app.field(F::matrix_link_plan).text.find("manual waveform")!=std::string::npos,
              "Matrix Console did not keep the explicit deep hold while applying its declared loss");
    }
    app.close();
}

void matrix_console_applies_sub9_carrier_presets() {
    using F = ui::Field;
    using C = ui::Command;
    using namespace std::chrono_literals;
    Application app({.simulation_only = true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);
    app.toggle(F::developer_mode,true);

    const auto& carrier=matrix_console_field(F::matrix_link_carrier);
    const auto& command=matrix_console_field(F::matrix_link_command);
    const auto& load=matrix_console_command(C::matrix_load_link_command);
    const auto& options=app.field(F::matrix_link_carrier).options;
    check(app.control(carrier).visible&&app.control(carrier).enabled&&carrier.kind==ui::Kind::text&&
          !carrier.read_only&&app.field(F::matrix_link_carrier).text=="Auto"&&
          options.size()==21&&options.front().id=="Auto"&&options.front().label=="Auto",
          "Matrix did not expose an editable automatic carrier and exactly twenty Sub9 presets");
    for(unsigned i=0;i<20;++i) {
        const auto decimal=std::to_string(100+5*i).substr(1);
        check(options[i+1].id=="8125."+decimal&&
              options[i+1].label=="Sub9kHz 8.125"+decimal+" kHz"&&options[i+1].enabled,
              "Matrix exposed an incorrect absolute frequency for a Sub9 carrier preset");
    }

    const auto settle=[&] {
        const auto deadline=std::chrono::steady_clock::now()+2s;
        while(app.field(F::matrix_link_status).text=="Applying…"&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
    };
    constexpr auto fast_sub9_fsk="FSK 0.0025 Hz rate / 0.005 Hz spacing";
    app.edit(command,"--tx-power 1mW --path-loss-db 154 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--carrier 8.12515kHz --shift 100 --oscillator off --rf-oscillator off "
        "--spread-preset sub9-moderate --waveform auto");
    app.activate(load);
    settle();
    const auto& quote=app.field(F::matrix_link_plan).text;
    const auto settings=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_profile).selected=="auto"&&settings.carrier&&settings.carrier->hz==8125.15&&
          settings.shift_hz==100.&&app.field(F::matrix_console_status).text.starts_with(fast_sub9_fsk)&&
          quote.find("Carrier 8125.15 Hz · 8025.15 Hz audio")!=std::string::npos&&
          quote.find("25 mHz nominal bandwidth · five tones · 400 s per tone")!=std::string::npos&&
          quote.find("2 copies · 2 cells per tone")!=std::string::npos&&
          quote.find("contrast modeled with 33.33% tone loss")!=std::string::npos,
          "Matrix did not apply the absolute Sub9 carrier, translated audio frequency and two-round Auto waveform");
    app.select_page(ui::Page::matrix_setup);
    check(!app.control(matrix_control(F::matrix_copies)).enabled&&
          !app.control(matrix_control(F::matrix_hold)).enabled&&
          app.field(F::matrix_copies).selected=="2"&&app.field(F::matrix_hold).selected=="2",
          "Matrix exposed editable Sub9 geometry that would change the wire profile");
    app.select(F::matrix_profile,"sub9");
    settle();
    check(app.field(F::matrix_console_status).text.starts_with("FSK 0.00025 Hz rate / 0.005 Hz spacing")&&
          app.field(F::matrix_copies).selected=="1"&&app.field(F::matrix_hold).selected=="20",
          "Matrix did not restore the original single-copy Sub9 hold after explicit selection");
    app.select(F::matrix_profile,"auto");
    settle();
    app.select_page(ui::Page::console);

    app.preset(carrier,"8125.95");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_plan).text.find("Carrier 8125.95 Hz · 8025.95 Hz audio")!=std::string::npos,
          "Matrix did not apply the last Sub9 preset at its full precision");
    app.select(F::matrix_link_spread,"sub9-worst");
    settle();
    check(app.field(F::matrix_link_status).text=="Rejected"&&
          app.field(F::matrix_link_plan).text.find("None, Sub9 best, or Sub9 moderate")!=std::string::npos&&
          app.field(F::matrix_console_status).text.starts_with(fast_sub9_fsk),
          "Matrix applied an unsupported spread to the active Sub9 waveform");
    app.select(F::matrix_link_spread,"none");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          launch_command::parse_matrix_link(app.field(F::matrix_link_command).text).spread=="none"&&
          app.field(F::matrix_console_status).text.starts_with(fast_sub9_fsk),
          "Matrix rejected the None declaration for the active Sub9 waveform");
    app.select(F::matrix_link_spread,"sub9-best");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted","Matrix rejected the Sub9 best declaration");

    app.edit(carrier,"8.125175kHz");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_plan).text.find("Carrier 8125.175 Hz · 8025.175 Hz audio")!=std::string::npos,
          "Matrix lost the fractional precision of an edited Sub9 carrier");
    app.preset(carrier,"Auto");
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_link_carrier).text=="Auto"&&
          app.field(F::matrix_console_status).text.find(" / 0.005 Hz spacing")==std::string::npos,
          "Matrix did not return to ordinary automatic operation after clearing the explicit carrier");

    app.edit(command,"--tx-power 50mW --path-loss-db 165 --noise-dbm-hz -127 --extra-margin-db 3 "
        "--carrier 8125 --shift 0 --oscillator gpsdo-ocxo --rf-oscillator baseband-clock "
        "--spread-preset sub9-best --waveform auto");
    app.activate(load);
    settle();
    check(app.field(F::matrix_link_status).text=="Accepted"&&
          app.field(F::matrix_console_status).text.starts_with("FSK 0.00025 Hz rate / 0.005 Hz spacing"),
          "Matrix did not keep the longest Sub9 hold near the noise limit");
    app.edit(matrix_console_field(F::matrix_link_noise),"-80");
    settle();
    check(app.field(F::matrix_link_status).text=="Rejected · 46.4 dB short"&&
          app.field(F::matrix_link_plan).text.find("-126.39 dBm/Hz")!=std::string::npos,
          "Matrix did not show the Sub9 energy shortfall and noise density limit");
    app.close();
}

void matrix_console_applies_sub9_link_budget_presets() {
    using F = ui::Field;
    using C = ui::Command;
    using namespace std::chrono_literals;
    Application app({.simulation_only = true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);
    app.toggle(F::developer_mode,true);

    const auto& power=matrix_console_field(F::matrix_radio_fsk);
    const auto& loss=matrix_console_field(F::matrix_link_loss);
    const auto& noise=matrix_console_field(F::matrix_link_noise);
    const auto& command=matrix_console_field(F::matrix_link_command);
    const auto& load=matrix_console_command(C::matrix_load_link_command);
    const auto has_preset=[&](const ui::Control& control,std::string_view id,std::string_view label) {
        const auto view=app.control(control);
        return view.visible&&view.enabled&&control.kind==ui::Kind::text&&!control.read_only&&
            std::ranges::any_of(view.state.options,[&](const auto& option) {
                return option.id==id&&option.label==label&&option.enabled;
            });
    };
    check(has_preset(power,"50","Sub9kHz 50mW")&&has_preset(loss,"109","Sub9kHz Night 109dB")&&
          has_preset(loss,"117","Sub9kHz Day 117dB")&&has_preset(noise,"-89","Sub9kHz Night -89dBm/Hz")&&
          has_preset(noise,"-94","Sub9kHz Day -94dBm/Hz"),
          "Matrix did not expose all five labeled Sub9 link presets on the editable Console fields");

    const auto settle=[&] {
        const auto deadline=std::chrono::steady_clock::now()+2s;
        while(app.field(F::matrix_link_status).text=="Applying…"&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        check(app.field(F::matrix_link_status).text=="Accepted","Matrix did not accept the Sub9 link settings");
    };
    const auto settings=[&] {return launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);};
    app.edit(command,"--tx-power 50W --path-loss-db 115 --noise-dbm-hz -91 --extra-margin-db 3 "
        "--carrier 8125 --shift 0 --oscillator gpsdo-ocxo --rf-oscillator baseband-clock "
        "--spread-preset sub9-best --waveform auto");
    app.activate(load);
    settle();

    auto expected=settings();
    const auto check_power_preset=[&](std::string_view previous_unit) {
        check(app.field(F::matrix_radio_fsk).text=="50"&&app.field(F::matrix_radio_fsk_unit).selected==previous_unit,
              "Matrix TX preset fixture did not start at 50 in another unit");
        app.preset(power,"50");
        check(app.field(F::matrix_radio_fsk).text=="50"&&app.field(F::matrix_radio_fsk_unit).selected=="mw"&&
              app.field(F::matrix_link_status).text=="Applying…",
              "Matrix did not set the value and unit together when selecting 50 mW");
        expected.transmit_power=launch_command::MatrixPower{50.,"mw"};
        settle();
        check(settings()==expected,"Matrix TX preset changed other declarations or exported the wrong power");
    };
    check_power_preset("w");

    app.edit(command,"--tx-power 50dBm");
    app.activate(load);
    settle();
    expected=settings();
    app.edit(loss,"115.5");
    expected.path_loss_db=115.5;
    check_power_preset("dbm");

    const auto check_budget_preset=[&](const ui::Control& control,const char* id,
                                       std::optional<double> launch_command::MatrixLinkPatch::* member,double value) {
        app.preset(control,id);
        check(app.field(control.field).text==id&&app.field(F::matrix_link_status).text=="Applying…",
              "Matrix did not apply a link budget preset as an editable number");
        expected.*member=value;
        settle();
        check(settings()==expected,"Matrix link budget preset changed another declaration or exported the wrong value");
    };
    using Patch=launch_command::MatrixLinkPatch;
    check_budget_preset(loss,"109",&Patch::path_loss_db,109.);
    check_budget_preset(noise,"-89",&Patch::noise_dbm_hz,-89.);
    check_budget_preset(loss,"117",&Patch::path_loss_db,117.);
    check_budget_preset(noise,"-94",&Patch::noise_dbm_hz,-94.);

    app.edit(power,"45.5");
    app.edit(loss,"114.5");
    app.edit(noise,"-91.5");
    expected.transmit_power=launch_command::MatrixPower{45.5,"mw"};
    expected.path_loss_db=114.5;
    expected.noise_dbm_hz=-91.5;
    settle();
    check(settings()==expected,"Matrix link budget fields did not accept manual values after preset selection");
    app.close();
}

void matrix_console_applies_rf_and_doppler_presets() {
    using F = ui::Field;
    using C = ui::Command;
    using namespace std::chrono_literals;
    using namespace std::string_view_literals;
    Application app({.simulation_only = true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);

    const auto& power=matrix_console_field(F::matrix_radio_fsk);
    const auto& loss=matrix_console_field(F::matrix_link_loss);
    const auto& noise=matrix_console_field(F::matrix_link_noise);
    const auto& controls=ui::console_screen();
    const auto shared_shift=std::ranges::find(controls,F::transceiver_rf_shift,&ui::Control::field);
    check(shared_shift!=controls.end()&&shared_shift->persistent,"No shared RF shift on Matrix Console");
    const auto& shift=*shared_shift;
    const auto& doppler=matrix_console_field(F::matrix_link_doppler);
    const auto& command=matrix_console_field(F::matrix_link_command);
    const auto& load=matrix_console_command(C::matrix_load_link_command);
    const auto check_presets=[&](const ui::Control& control,const auto& expected,const char* message) {
        const auto view=app.control(control);
        check(view.visible&&control.kind==ui::Kind::text&&!control.read_only&&view.state.options.size()>=expected.size()&&
              std::ranges::equal(view.state.options|std::views::take(expected.size()),expected,
                  [](const auto& option,const auto& pair) {
                      return option.id==pair.first&&option.label==pair.second&&option.enabled;
                  }),message);
    };
    constexpr std::array power_presets{std::pair{"100W","100 W"},std::pair{"4W","4 W"},std::pair{"1W","1 W"},
        std::pair{"100mW","100 mW"},std::pair{"2mW","2 mW"},std::pair{"1mW","1 mW"},std::pair{"30uW","30 uW"},
        std::pair{"1uW","1 uW"},std::pair{"50","Sub9kHz 50mW"},std::pair{"1500","EME 1.5 kW"}};
    constexpr std::array loss_presets{std::pair{"60","60 dB"},std::pair{"90","90 dB"},std::pair{"120","120 dB"},
        std::pair{"130","130 dB"},std::pair{"140","140 dB"},
        std::pair{"150","150 dB"},std::pair{"170","170 dB"},std::pair{"180","180 dB"},std::pair{"200","200 dB"},
        std::pair{"220","220 dB"},std::pair{"250","250 dB"},std::pair{"270","270 dB"},
        std::pair{"109","Sub9kHz Night 109dB"},std::pair{"117","Sub9kHz Day 117dB"},std::pair{"186","EME 186 dB"}};
    constexpr std::array noise_presets{
        std::pair{"-108","HF 1.8MHz -108 dBm/Hz"},std::pair{"-118","HF 3.5MHz -118 dBm/Hz"},
        std::pair{"-124","HF 5.3MHz -124 dBm/Hz"},std::pair{"-127","HF 7.0MHz -127 dBm/Hz"},
        std::pair{"-132","HF 10.1MHz -132 dBm/Hz"},std::pair{"-137","HF 14.0MHz -137 dBm/Hz"},
        std::pair{"-140","HF 18.0MHz -140 dBm/Hz"},std::pair{"-143","HF 21.0MHz -143 dBm/Hz"},
        std::pair{"-144","HF 24.0MHz -144 dBm/Hz"},std::pair{"-146","HF 28.0MHz -146 dBm/Hz"},
        std::pair{"-153","HF 50.0MHz -153 dBm/Hz"},std::pair{"-165","VHF 144.0MHz -165 dBm/Hz"},
        std::pair{"-173","UHF 420.0MHz -173 dBm/Hz"},std::pair{"-89","Sub9kHz Night -89dBm/Hz"},
        std::pair{"-94","Sub9kHz Day -94dBm/Hz"},std::pair{"-178","EME -178 dBm/Hz"}};
    constexpr std::array shift_presets{std::pair{"0","0 kHz"},std::pair{"1000000","1,000 kHz"},
        std::pair{"3500000","3,500 kHz"},std::pair{"7000000","7,000 kHz"},std::pair{"10000000","10,000 kHz"},
        std::pair{"14000000","14,000 kHz"},std::pair{"28000000","28,000 kHz"},
        std::pair{"164000","LowFER 164 kHz"},std::pair{"169000","LowFER 169 kHz"},std::pair{"172000","LowFER 172 kHz"},
        std::pair{"175000","LowFER 175 kHz"},std::pair{"177000","LowFER 177 kHz"},std::pair{"525000","MedFER 525 kHz"},
        std::pair{"13553500","HiFER ISM 13,553.5 kHz"},std::pair{"13563500","HiFER ISM 13,563.5 kHz"},
        std::pair{"32000","Limited ISM 32 kHz"},std::pair{"6766500","ISM 6,766.5 kHz"},std::pair{"6790500","ISM 6,790.5 kHz"},
        std::pair{"13560000","ISM 13,560 kHz"},std::pair{"26968500","ISM 26,968.5 kHz"},std::pair{"27268500","ISM 27,268.5 kHz"},
        std::pair{"40664500","ISM 40,664.5 kHz"},std::pair{"40692500","ISM 40,692.5 kHz"},
        std::pair{"169423500","EU ISM 169,423.5 kHz"},std::pair{"169448500","EU ISM 169,448.5 kHz"},
        std::pair{"30000000","HF 30 MHz"},
        std::pair{"144000000","VHF 144 MHz"},std::pair{"450000000","UHF 450 MHz"},std::pair{"5800000000","EME 5.8 GHz"}};
    constexpr std::array doppler_presets{std::pair{"0.000000c","0.000000c"},std::pair{"100 knots","100 knots"},
        std::pair{"-100 knots","-100 knots"},std::pair{"100 mph","100 mph"},std::pair{"-100 mph","-100 mph"},
        std::pair{"100 kph","100 kph"},std::pair{"-100 kph","-100 kph"}};
    check_presets(power,power_presets,"Matrix Console power presets are missing or out of order");
    check_presets(loss,loss_presets,"Matrix Console path loss presets are missing or out of order");
    check_presets(noise,noise_presets,"Matrix Console noise presets are missing or out of order");
    check_presets(shift,shift_presets,"Matrix Console RF shift presets are missing or out of order");
    check(app.control(doppler).visible&&app.control(doppler).enabled&&app.field(F::matrix_link_rf_shift).text=="14,000 kHz"&&
          app.field(F::matrix_link_doppler).text=="0.000000c",
          "Matrix did not show the default 14 MHz shift with zero Doppler adjustment");

    app.toggle(F::developer_mode,true);
    const auto settle=[&] {
        const auto deadline=std::chrono::steady_clock::now()+2s;
        while(app.field(F::matrix_link_status).text=="Applying…"&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        check(app.field(F::matrix_link_status).text.starts_with("Accepted"),"Matrix did not accept the RF preset fixture");
    };
    const auto load_command=[&](std::string_view declaration) {
        app.edit(command,std::string(declaration));
        app.activate(load);
        settle();
    };
    const auto settings=[&] {return launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);};
    app.preset(shift,"13553500");
    settle();
    check(app.field(F::matrix_link_rf_shift).text=="13,553.5 kHz"&&
          app.control(shift).state.text=="13,553.5 kHz"&&settings().shift_hz==13'553'500.,
          "Matrix rounded the HiFER preset's fractional kHz value");
    constexpr std::string_view direct_audio="--tx-power 1W --path-loss-db 60 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator off --rf-oscillator off --spread-preset none --waveform auto --shift 0 --carrier auto";
    load_command(direct_audio);
    app.preset(power,"30uW");
    settle();
    check(app.field(F::matrix_radio_fsk).text=="30"&&app.field(F::matrix_radio_fsk_unit).selected=="uw"&&
          settings().transmit_power==launch_command::MatrixPower{30,"uw"},
          "Matrix did not apply the microwatt value and unit together");
    app.edit(F::transceiver_rf_shift,"12345000");
    settle();
    check(settings().shift_hz==12345000.,"Matrix did not retain a custom RF shift");
    app.edit(F::transceiver_rf_shift,"0");
    settle();
    app.preset(loss,"90");
    settle();
    check(app.field(F::matrix_link_loss).text=="90"&&settings().path_loss_db==90.,
          "Matrix did not apply the path loss preset");
    app.preset(noise,"-165");
    settle();
    check(app.field(F::matrix_link_noise).text=="-165"&&settings().noise_dbm_hz==-165.,
          "Matrix did not apply the noise density preset");

    load_command("--tx-power 40W --path-loss-db 200 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-best --waveform auto "
        "--shift 144MHz --carrier auto --oscillator-environment auto");
    app.preset(shift,"450000000");
    settle();
    check(app.field(F::matrix_link_rf_shift).text=="450,000 kHz"&&settings().shift_hz==450e6&&
          app.control(doppler).enabled,"Matrix RF shift preset did not apply a nominal 450 MHz shift");
    check_presets(doppler,doppler_presets,"Matrix fixed Doppler presets are missing or out of order");
    const auto adjusted_shift=[&] {
        const std::string_view estimate=app.field(F::matrix_link_plan).text;
        constexpr auto label="Adjusted RF shift"sv;
        const auto at=estimate.find(label);
        check(at!=std::string_view::npos,"Matrix link estimate omitted the adjusted RF shift");
        const auto start=estimate.find_first_of("+-0123456789",at+label.size());
        const auto end=estimate.find("kHz",at+label.size());
        check(start!=std::string_view::npos&&end!=std::string_view::npos&&start<end,
              "Matrix link estimate did not show the adjusted RF shift in kHz");
        return launch_command::parse_matrix_rf_shift(estimate.substr(start,end+3-start));
    };
    const auto channel_id=[&] {
        const auto& estimate=app.field(F::matrix_link_plan).text;
        const auto from=estimate.find("Active channel ");
        check(from!=std::string::npos,"The active Matrix channel was missing");
        return estimate.substr(from,estimate.find('\n',from)-from);
    };
    const auto nominal_channel=channel_id();
    for(const auto velocity:{"100 knots","-100 knots"}) {
        app.preset(doppler,velocity);
        settle();
        const auto motion=tuning::parse_doppler(velocity);
        const auto adjusted=adjusted_shift();
        check(std::abs(adjusted-tuning::doppler_carrier_hz(450e6,motion))<.002&&
              settings().shift_hz==450e6&&settings().doppler==motion.canonical&&channel_id()==nominal_channel,
              "Matrix fixed Doppler shifted the wrong frequency or rewrote its nominal RF shift");
        const auto exported=app.field(F::matrix_link_command).text;
        load_command(exported);
        load_command(exported);
        check(adjusted_shift()==adjusted&&settings().shift_hz==450e6,
              "Reapplying the same Matrix command accumulated Doppler adjustment");
    }
    load_command("--carrier 450001850Hz --doppler '100 knots'");
    check(settings().carrier==launch_command::MatrixCarrier{450001850.}&&
          channel_id().starts_with("Active channel 450001850.000 Hz · 25.000 Hz grid")&&
          app.field(F::matrix_link_plan).text.find("Carrier "+launch_command::format_number(450001850.)+" Hz")!=std::string::npos,
          "Matrix fixed Doppler did not preserve the explicit absolute carrier");

    load_command(std::string(direct_audio)+" --doppler '100 knots'");
    check(!app.control(doppler).enabled&&app.field(F::matrix_link_plan).text.find("Adjusted RF shift")==std::string::npos,
          "Matrix applied fixed Doppler when RF shift was zero");
    load_command("--tx-power 50mW --path-loss-db 109 --noise-dbm-hz -89 --extra-margin-db 3 "
        "--oscillator gpsdo-xo --rf-oscillator baseband-clock --spread-preset sub9-best "
        "--waveform auto --shift 10Hz --carrier 8125 --doppler '100 knots' --oscillator-environment verified-lock");
    check(!app.control(doppler).enabled&&settings().shift_hz==10.&&
          settings().carrier==launch_command::MatrixCarrier{8125.}&&
          channel_id().starts_with("Active channel 8125.000 Hz · 0.010 Hz grid")&&
          app.field(F::matrix_link_plan).text.find("Adjusted RF shift")==std::string::npos,
          "Matrix fixed Doppler remained active for Sub9");
    app.close();
}

void matrix_console_applies_link_presets() {
    using F = ui::Field;
    using C = ui::Command;
    using namespace std::chrono_literals;
    Application app({.simulation_only = true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);

    const auto& command=matrix_console_field(F::matrix_link_command);
    const auto& load=matrix_console_command(C::matrix_load_link_command);
    const auto& lead_in=matrix_console_field(F::matrix_preamble_repeats);
    const auto& preset=matrix_console_field(F::matrix_link_preset);
    const auto& qr=matrix_bitmap(ui::Bitmap::matrix_qr);
    const auto& brightness=matrix_console_field(F::matrix_qr_brightness);
    const auto& console_controls=ui::console_screen();
    const auto header=std::ranges::find(console_controls,F::matrix_header_status,&ui::Control::field);
    check(header!=console_controls.end()&&header->scope==ui::ScreenScope::shared&&header->persistent,
          "The shared header must carry Matrix status across pages");
    const auto& header_status=*header;
    const auto sizing=app.window_sizing();
    constexpr std::array expected_presets{std::pair{"select","Select preset"},std::pair{"acoustic","Acoustic"},
        std::pair{"sub9","Sub9"},std::pair{"eme","EME"},std::pair{"hf","HF"},std::pair{"vhf","VHF"},std::pair{"uhf","UHF"}};
    const auto preset_view=app.control(preset);
    check(preset_view.visible&&preset_view.enabled&&preset_view.state.selected=="select"&&
          preset_view.state.options.size()==expected_presets.size()&&
          std::ranges::all_of(expected_presets,[&](const auto& expected) {
              return std::ranges::any_of(preset_view.state.options,[&](const auto& option) {
                  return option.id==expected.first&&option.label==expected.second;
              });
          }),"Matrix omitted a labeled link preset or its initial placeholder");
    app.select(brightness,"dim");
    app.toggle(F::developer_mode,true);
    for(const auto page:{ui::Page::matrix_setup,ui::Page::matrix_simulation,ui::Page::matrix_processing,
                        ui::Page::matrix_test_suite}) {
        app.select_page(page);
        check(app.page()==page&&!app.control(preset).visible&&!app.control(brightness).visible&&
              app.control(header_status).visible,
              "A non-Console Matrix tab showed Console controls or hid the session header");
        app.select(preset,"hf");
        app.select(brightness,"normal");
        check(app.field(F::matrix_link_preset).selected=="select"&&
              app.field(F::matrix_qr_brightness).selected=="dim",
              "Hidden Console controls accepted input on another Matrix tab");
    }
    app.toggle(F::developer_mode,false);
    check(app.control(preset).visible&&app.control(brightness).visible&&
          app.field(F::matrix_link_preset).selected=="select"&&app.field(F::matrix_qr_brightness).selected=="dim",
          "Returning to Console did not restore its controls and selections");
    app.select(brightness,"dark");
    Application live_app({});
    live_app.select(F::fast_mode,"matrix");
    live_app.toggle(F::developer_mode,true);
    live_app.select_page(ui::Page::matrix_transmission);
    check(live_app.page()==ui::Page::matrix_transmission&&!live_app.control(preset).visible&&
          !live_app.control(brightness).visible,
          "Matrix Transmission showed Console controls");
    const auto check_command_geometry=[&] {
        const auto command_layout=app.control_layout(command,sizing.min_width,sizing.min_height,console_controls);
        const auto load_layout=app.control_layout(load,sizing.min_width,sizing.min_height,console_controls);
        check(command_layout.has_label&&command_layout.widget.w>0&&command_layout.widget.h>0&&
              load_layout.widget.y==command_layout.label.y&&load_layout.widget.h==command_layout.label.h&&
              load_layout.widget.x+load_layout.widget.w==command_layout.widget.x+command_layout.widget.w,
              "Matrix Console Load must be a compact control on the Link command label row, aligned to the editor edge");
        const auto repeat=app.control_layout(lead_in,sizing.min_width,sizing.min_height,console_controls).frame;
        const auto workspace=app.control_layout(matrix_console_field(F::matrix_workspace),
            sizing.min_width,sizing.min_height,console_controls).frame;
        check(repeat.w>0&&repeat.y==workspace.y&&repeat.x+repeat.w<workspace.x,
              "Matrix Lead-in repeats did not sit immediately left of DSP workspace");
    };
    check(!app.control(command).visible&&!app.control(load).visible&&
          app.control(qr).visible&&app.control(brightness).visible&&!app.control(lead_in).visible&&
          app.field(F::matrix_qr_brightness).selected=="dark",
          "Matrix Console did not replace Link command with the default message QR outside Developer mode");
    const auto qr_layout=app.control_layout(qr,sizing.min_width,sizing.min_height,console_controls).widget;
    const auto brightness_layout=app.control_layout(brightness,sizing.min_width,sizing.min_height,console_controls).frame;
    const auto preset_layout=app.control_layout(preset,sizing.min_width,sizing.min_height,console_controls).frame;
    const auto tabs=app.tab_layout(sizing.min_width,sizing.min_height);
    check(qr_layout.w>=110&&qr_layout.w==qr_layout.h&&qr_layout.y>=preset_layout.y+preset_layout.h&&
          !tabs.empty()&&tabs.back().frame.x+tabs.back().frame.w<brightness_layout.x&&
          tabs.back().frame.y==brightness_layout.y&&brightness_layout.y==preset_layout.y&&
          brightness_layout.x+brightness_layout.w<preset_layout.x&&
          preset_layout.x+preset_layout.w>=sizing.min_width-24,
          "Matrix Console omitted the larger QR or the two controls at the right of the tab bar");
    app.toggle(F::developer_mode,true);
    check(app.control(command).visible&&app.control(load).visible&&
          !app.control(qr).visible&&!app.control(brightness).visible&&app.control(lead_in).visible,
          "Developer mode did not replace the QR area with Link command controls");
    app.select_page(ui::Page::matrix_setup);
    check(!app.control(preset).visible&&!app.control(brightness).visible,
          "Developer mode showed Console controls on another Matrix tab");
    app.select_page(ui::Page::console);
    check(app.control(preset).visible&&!app.control(brightness).visible,
          "Developer mode did not restore its Console controls");
    check_command_geometry();
    app.toggle(F::developer_mode,false);
    check(!app.control(command).visible&&!app.control(load).visible&&app.control(qr).visible&&
          app.control(brightness).visible,
          "Leaving Developer mode did not restore the Matrix message QR");
    app.toggle(F::developer_mode,true);

    const auto settle=[&](bool allow_wide_if=false) {
        const auto deadline=std::chrono::steady_clock::now()+2s;
        while(app.field(F::matrix_link_status).text=="Applying…"&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        const auto& status=app.field(F::matrix_link_status).text;
        check(status=="Accepted"||(allow_wide_if&&(status.starts_with("Accepted · Wide IF")||
                                                   status.starts_with("Accepted · Wide EME IF"))),
              "Matrix rejected the Console link preset");
    };
    const auto check_auto_command=[&](std::string_view input,double rate,unsigned copies,double tone_seconds,
                                      std::string_view label,std::string_view sections={}) {
        const auto requested=launch_command::parse_matrix_link(input);
        const auto inspect=[&] {
            const auto& status=app.field(F::matrix_console_status).text;
            const auto& plan=app.field(F::matrix_link_plan).text;
            const bool accepted=app.field(F::matrix_link_status).text.starts_with("Accepted")&&
                launch_command::parse_matrix_link(app.field(F::matrix_link_command).text)==requested&&
                app.field(F::matrix_profile).selected=="auto"&&
                status.starts_with("FSK "+launch_command::format_number(rate)+" Hz rate / ")&&
                app.field(F::matrix_hold).display_text==launch_command::format_number(tone_seconds)+
                    " s MFSK tone (Auto)"&&
                app.field(F::matrix_copies).display_text==std::to_string(copies)+" (Auto)"&&
                plan.find("symbols · ")!=std::string::npos&&plan.find(" ms each · ")!=std::string::npos&&
                (sections.empty()?(plan.find("coherent integration · ")!=std::string::npos||
                 plan.find("coherent looks combined by power · ")!=std::string::npos):
                 plan.find(sections)!=std::string::npos)&&
                plan.find("per 10-bit word · ")!=std::string::npos;
            if(!accepted)
                throw std::runtime_error(std::string("Matrix Console ")+std::string(label)+
                    " expected rate="+launch_command::format_number(rate)+" copies="+std::to_string(copies)+
                    " hold="+launch_command::format_number(tone_seconds)+" actual status="+
                    app.field(F::matrix_link_status).text+" profile="+app.field(F::matrix_profile).selected+
                    " console="+status+" hold="+app.field(F::matrix_hold).display_text+
                    " copies="+app.field(F::matrix_copies).display_text+" plan="+plan);
        };
        app.edit(command,std::string(input));
        app.activate(load);
        settle();
        inspect();
        const auto canonical=app.field(F::matrix_link_command).text;
        const auto plan=app.field(F::matrix_link_plan).text;
        const auto status=app.field(F::matrix_console_status).text;
        app.edit(command,canonical);
        app.activate(load);
        settle();
        inspect();
        check(app.field(F::matrix_link_plan).text==plan&&
              app.field(F::matrix_console_status).text==status,
              (std::string("Matrix Console ")+std::string(label)+" changed Auto MFSK after command reload").c_str());
    };
    app.edit(command,"--modem matrix --tx-power 2mW --path-loss-db 90 --noise-dbm-hz -137 --extra-margin-db 10 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset ft8-disturbed --waveform auto "
        "--shift 1.4e+07 --carrier auto --fhss fake-fcc --oscillator-environment auto");
    app.activate(load);
    settle();
    check(app.field(F::matrix_fhss_dwell).selected=="auto"&&
          app.field(F::matrix_link_plan).text.find("40 s dwell · ")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("DATA words per ")!=std::string::npos&&
          app.field(F::matrix_fhss_status).text.find("39.88 s active per 40 s dwell")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("0.51 s per 10-bit word")!=std::string::npos,
          "Matrix Console did not account for shared Auto FHSS dwells");
    app.select(F::matrix_fhss_dwell,"4");
    settle();
    check(app.field(F::matrix_link_plan).text.find("4 s dwell · 15 DATA words per 2 dwells")!=std::string::npos&&
          app.field(F::matrix_fhss_status).text.find("3.88 s active per 4 s dwell")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("0.53 s per 10-bit word")!=std::string::npos&&
          launch_command::parse_matrix_link(app.field(F::matrix_link_command).text).fhss_dwell=="4",
          "Matrix Console lost the manual dwell or its shared word timing");
    app.select(F::matrix_fhss_dwell,"0.4");
    settle();
    check(app.field(F::matrix_fhss_status).text.find("0.36 s active per 0.4 s dwell")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("0.4 s dwell · 5 DATA words per 8 dwells")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("0.64 s per 10-bit word")!=std::string::npos,
          "Matrix Console lost the multi-dwell word timing");
    app.edit(command,"--tx-power 1W --path-loss-db 4.21 --noise-dbm-hz -73.5 --extra-margin-db 20 "
        "--oscillator crystal --rf-oscillator crystal --spread-preset acoustic-worst --waveform auto "
        "--shift 0 --carrier auto --oscillator-environment verified-lock");
    app.activate(load);
    settle();
    check_auto_command("--modem matrix --tx-power 4W --path-loss-db 130 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-best --waveform auto "
        "--shift 1.44e+08 --carrier auto --fhss fake-fcc --oscillator-environment auto",62.5,2,.016,
        "strong VHF command");
    check_auto_command("--modem matrix --tx-power 2mW --path-loss-db 130 --noise-dbm-hz -137 --extra-margin-db 10 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset ft8-disturbed --waveform auto "
        "--shift 1.4e+07 --carrier auto --oscillator-environment auto",.390625,108,2.56,
        "weak HF command","8 × 320 ms coherent sections combined by power · ");

    const auto rolling=matrix::plan_link({.transmit_dbm=10.*std::log10(13.),.path_loss_db=120.,
        .noise_dbm_hz=-108.,.reserve_db=10.,.shift_hz=1.e6,.shift_oscillator="ic-7100",
        .spread="ft8-disturbed",.fhss={.mode=matrix::FhssMode::fcc}},{.address_mode=matrix::AddressMode::utc});
    const auto& visits=rolling.profile;
    check(rolling.fits&&rolling.margin_db>=10.&&visits.long_tone_energy()&&!visits.wide_offset_pool()&&
          visits.copies>4&&visits.copies*visits.cells_per_tone==51200,
          "The weak 1 MHz command did not shorten the rolling visits at constant airtime");
    std::string weak_command="./datapump-gui --modem matrix --tx-power 13mW --path-loss-db 120 "
        "--noise-dbm-hz -108 --extra-margin-db 10 --oscillator crystal --rf-oscillator ic-7100 "
        "--spread-preset ft8-disturbed --waveform auto --shift 1e+06 --carrier auto --fhss fake-fcc "
        "--oscillator-environment auto";
    const auto requested_rolling=launch_command::parse_matrix_link(weak_command);
    for(int load_count=0;load_count<2;++load_count) {
        app.edit(command,weak_command);
        app.activate(load);
        settle();
        weak_command=app.field(F::matrix_link_command).text;
        const auto shown=[&](F field,unsigned count,const char* suffix) {
            const auto& state=app.field(field);
            return state.selected==std::to_string(count)&&state.display_text==state.selected+suffix&&
                std::ranges::any_of(state.options,[&](const auto& option){return option.id==state.selected;});
        };
        check(launch_command::parse_matrix_link(weak_command)==requested_rolling&&
              app.field(F::matrix_profile).selected=="auto"&&app.field(F::matrix_fhss_dwell).selected=="auto"&&
              shown(F::matrix_copies,visits.copies," (Auto)")&&shown(F::matrix_hold,visits.cells_per_tone," cells (Auto)")&&
              app.field(F::matrix_console_status).text.starts_with(matrix_fsk_prefix(visits))&&
              app.field(F::matrix_link_plan).text.find(launch_command::format_number(
                  visits.tone_samples()/visits.iq_rate_hz())+" s per visit")!=std::string::npos,
              "Matrix Console lost the resolved Auto visit count, duration or RF settings on load");
    }
    app.edit(command,"--shift 1.9e6 --fhss off");
    app.activate(load);
    settle();
    if constexpr(sizeof(std::size_t)>=8) {
        const auto& state=app.field(F::matrix_copies);
        check(state.selected=="179"&&std::ranges::any_of(state.options,[&](const auto& option) {
                  return option.id==state.selected&&!option.enabled&&option.label==state.display_text;
              })&&app.field(F::matrix_hold).display_text=="163.84 s MFSK tone (Auto)"&&
              app.field(F::matrix_link_plan).text.find("5-word interleaving")!=std::string::npos,
              "Matrix lost the 160 m full-page hold or its Auto-only copy count");
    } else {
        for(const auto field:{F::matrix_copies,F::matrix_hold}) {
            const auto& state=app.field(field);
            check(std::ranges::any_of(state.options,[&](const auto& option) {
                      return option.id==state.selected&&!option.enabled&&option.label==state.display_text;
                  }),"Matrix lost the 32-bit rolling visit geometry outside the manual menus");
        }
    }

    app.toggle(F::developer_mode,false);
    const auto check_preset=[&](const char* id,std::string_view input,bool allow_wide_if=false) {
        check(app.control(preset).visible&&app.control(preset).enabled,
              "Matrix Console preset was unavailable outside Developer mode");
        app.select(preset,id);
        check(app.field(F::matrix_link_preset).selected==id&&app.field(F::matrix_link_status).text=="Applying…",
              "Matrix Console did not show its selected preset while applying it");
        settle(allow_wide_if);
        check(launch_command::parse_matrix_link(app.field(F::matrix_link_command).text)==
              launch_command::parse_matrix_link(input),
              "Matrix Console preset did not apply the exact declared link configuration");
    };
    const auto& observer=matrix_console_field(F::matrix_observer_ratio);
    const auto refreshed_airtime=[&](std::string_view previous) {
        const auto deadline=std::chrono::steady_clock::now()+500ms;
        const auto& value=app.field(F::matrix_operation_status).text;
        while(value==previous&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        return value;
    };
    const auto check_observer=[&](std::string_view method,std::string_view elapsed,double ratio,bool limited=false) {
        const auto label=app.control(observer).label;
        const auto& detail=app.field(F::matrix_link_plan).text;
        check(label.starts_with("Observer/RX ≈")&&label.ends_with("×")&&
              std::abs(std::stod(label.substr(std::string_view("Observer/RX ≈").size()))/ratio-1.)<.0006&&
              detail.find(method)!=std::string::npos&&detail.find(elapsed)!=std::string::npos&&
              detail.find("100 possible onset/grid alignments")!=std::string::npos&&
              detail.find("one mean 10-bit DATA word")!=std::string::npos&&
              (detail.find("assumes continued DATA")!=std::string::npos)==(ratio>1.)&&
              (detail.find("per-channel IQ interval limit")!=std::string::npos)==limited,
              (std::string("Matrix Console observer check failed for ")+std::string(method)+" at "+
               std::string(elapsed)+"; got "+label).c_str());
    };
    const auto check_automatic_mfsk=[&](std::string_view band,double rate,double tone_seconds) {
        check(app.field(F::matrix_link_status).text.starts_with("Accepted")&&
              app.field(F::matrix_profile).selected=="auto"&&
              app.field(F::matrix_hold).display_text==launch_command::format_number(tone_seconds)+
                  " s MFSK tone (Auto)"&&
              app.field(F::matrix_console_status).text.starts_with("FSK "+launch_command::format_number(rate)+
                  " Hz rate / 62.5 Hz spacing")&&
              app.field(F::matrix_link_plan).text.find("1850 Hz audio center")!=std::string::npos,
              (std::string("Matrix ")+std::string(band)+
               " Console Auto did not retain the expected MFSK plan and guarded IF").c_str());
    };
    check_preset("sub9","--tx-power 50mW --path-loss-db 109 --noise-dbm-hz -89 --extra-margin-db 3 "
        "--oscillator gpsdo-xo --rf-oscillator baseband-clock --spread-preset sub9-best --waveform auto "
        "--shift 0 --carrier 8125 --oscillator-environment verified-lock");
    check_observer("first-tone search","117.3 s from DATA start",.00916229061);
    app.select(F::matrix_fhss,"fake-fcc");
    const auto rejected_deadline=std::chrono::steady_clock::now()+2s;
    while(app.field(F::matrix_link_status).text=="Applying…"&&std::chrono::steady_clock::now()<rejected_deadline) {
        app.tick();
        std::this_thread::sleep_for(10ms);
    }
    check(app.field(F::matrix_link_status).text.starts_with("Rejected")&&
          app.control(observer).label=="Observer/RX —",
          "A rejected Sub9 hopping draft retained an observer estimate");
    app.select(F::matrix_fhss,"off");
    settle();
    check_observer("first-tone search","117.3 s from DATA start",.00916229061);
    check_preset("acoustic","--tx-power 1W --path-loss-db 4.21 --noise-dbm-hz -73.5 --extra-margin-db 60 "
        "--oscillator crystal --rf-oscillator crystal --spread-preset none --waveform auto "
        "--shift 0 --carrier auto --oscillator-environment auto");
    const auto& acoustic_estimate=app.field(F::matrix_link_plan).text;
    check(acoustic_estimate.find("32 symbols · 16 ms each · up to 5-word interleaving · ")!=std::string::npos&&
          acoustic_estimate.find("0.51 s per 10-bit word")!=std::string::npos&&
          acoustic_estimate.find("requested 60.00 dB")!=std::string::npos&&
          app.field(F::matrix_profile).selected=="auto"&&
          app.field(F::matrix_console_status).text.starts_with("FSK 62.5 Hz rate / 62.5 Hz spacing")&&
          app.field(F::matrix_copies).display_text=="1 (Auto)"&&
          app.field(F::matrix_hold).display_text=="0.016 s MFSK tone (Auto)",
          (std::string("Acoustic Auto preset changed its rate, one-copy geometry or reserve: ")+acoustic_estimate+
           " · "+app.field(F::matrix_console_status).text).c_str());
    check(app.field(F::matrix_link_carrier).text=="Auto",
          "Switching from Sub9 did not reset its absolute carrier for Acoustic");
    check_observer("first-tone search","0.375 ms from DATA start",.000732421875);
    app.select(F::matrix_fhss,"fake-fcc");
    settle();
    check_observer("first-tone search","60.88 ms from DATA start",.060875*1245./640.);
    check(app.field(F::matrix_link_plan).text.find("0.875 ms from RF onset")!=std::string::npos,
          "Acoustic hopping did not separate the quiet guard from RF onset");
    app.select(F::matrix_fhss,"off");
    settle();
    check_preset("hf","--tx-power 2mW --path-loss-db 140 --noise-dbm-hz -146 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-worst --waveform auto "
        "--shift 3e7 --carrier auto --oscillator-environment auto");
    check(app.field(F::matrix_link_carrier).text=="Auto",
          "The HF preset did not keep an automatic absolute carrier");
    check(app.field(F::matrix_hold).display_text=="0.64 s MFSK tone (Auto)"&&
          app.field(F::matrix_copies).display_text=="55 (Auto)"&&
          app.field(F::matrix_console_status).text.starts_with("FSK 1.5625 Hz rate / 62.5 Hz spacing"),
          "The HF preset lost independent MFSK or conflated rate and tone spacing");
    check_observer("wideband radiometer","850.6 s from DATA start",850.551177357/1126.4);
    app.select(F::matrix_fhss,"fake-fcc");
    settle();
    check(app.field(F::matrix_fhss_status).text.find("20 s dwell")!=std::string::npos&&
          app.field(F::matrix_console_status).text.starts_with("FSK 3.125 Hz rate / 62.5 Hz spacing")&&
          app.field(F::matrix_console_status).text.find("Reduced HF interleaving (1/5 words)")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("hopping enabled")!=std::string::npos&&
          app.field(F::matrix_copies).display_text=="113 (Auto)",
          "HF Fake FCC changed the MFSK symbol cadence or the resolved copy count");
    check_observer("wideband radiometer","1.708e+05 s from DATA start",170784.6024/1166.45);
    const auto before_draft=app.field(F::matrix_operation_status).text;
    app.edit(F::matrix_message_text,"t");
    const auto short_draft=refreshed_airtime(before_draft);
    check(short_draft.find("Observer bound exceeds mean draft DATA time")!=std::string::npos,
          "HF did not distinguish a short draft from continued DATA");
    app.select(F::matrix_fhss,"off");
    settle();
    check(refreshed_airtime(short_draft).find("Observer bound exceeds")==std::string::npos,
          "Console retained an obsolete draft duration warning");
    app.edit(F::matrix_message_text,"");
    check_preset("uhf","--tx-power 40W --path-loss-db 200 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-best --waveform auto "
        "--shift 4.5e+08 --carrier auto --oscillator-environment auto");
    check_automatic_mfsk("UHF",6.25,.16);
    // A public grid uses fewer noise dimensions per second on the
    // longer UHF tones, even at the same bandwidth and signal level.
    constexpr double seconds_per_copy=32.*.16;
    check(app.field(F::matrix_copies).display_text=="32 (Auto)",
          "UHF Auto lost the five-word 32-copy MFSK plan");
    check_observer("tone grid power","10.88 s from DATA start",10.88/(32*seconds_per_copy));
    app.select(F::matrix_fhss,"fake-fcc");
    settle();
    check_automatic_mfsk("UHF with FCC FHSS",6.25,.16);
    check_observer("tone grid power","16.48 s from DATA start",.1144955357);
    check(app.field(F::matrix_fhss_status).text.find("40 s dwell")!=std::string::npos,
          "UHF Auto hopping did not retain its expected 40-second dwell");
    app.select(F::matrix_fhss,"off");
    settle();
    auto uhf_command=app.field(F::matrix_link_command).text;
    app.edit(F::matrix_link_command,uhf_command);
    app.activate(load);
    settle();
    check_automatic_mfsk("UHF after command reload",6.25,.16);
    auto uhf_spread_command=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
    uhf_spread_command.spread="hf-moderate";
    app.edit(F::matrix_link_command,launch_command::format_matrix_link(uhf_spread_command));
    app.activate(load);
    settle();
    check_automatic_mfsk("UHF after spread edit",6.25,.16);
    check_preset("vhf","--tx-power 40W --path-loss-db 200 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-best --waveform auto "
        "--shift 1.44e+08 --carrier auto --oscillator-environment auto",true);
    // Adaptive transitions leave enough margin for the full seven-word
    // interleave at 15.625 Hz without dropping copies.
    check_automatic_mfsk("VHF",15.625,.064);
    check(app.field(F::matrix_copies).display_text=="20 (Auto)",
          "VHF Auto lost the twenty-copy MFSK plan");
    check_observer("tone grid power","16.51 s from DATA start",16.512/(20*32*.064));
    auto vhf_command=app.field(F::matrix_link_command).text;
    app.edit(F::matrix_link_command,vhf_command);
    app.activate(load);
    settle(true);
    check_automatic_mfsk("VHF after command reload",15.625,.064);
    app.select(F::matrix_fhss,"fake-eu");
    settle(true);
    check_automatic_mfsk("VHF with EU FHSS",15.625,.064);
    check_observer("tone grid power","35.46 s from DATA start",1.059525);
    const auto vhf_eu_ratio=app.control(observer).label;
    check(app.field(F::matrix_link_plan).text.find("200 RF channels")!=std::string::npos,
          "VHF EU hopping omitted its RF channel count");
    app.select(F::matrix_fhss,"fake-fcc");
    settle(true);
    check_automatic_mfsk("VHF with FCC FHSS",15.625,.064);
    check(app.control(observer).label==vhf_eu_ratio&&
          app.field(F::matrix_link_plan).text.find("200 RF channels")!=std::string::npos&&
          app.field(F::matrix_fhss_status).text.find("10 s dwell")!=std::string::npos,
          "VHF Auto hopping did not use the expected 10-second dwell");
    app.select(F::matrix_fhss,"off");
    settle(true);
    auto uhf_settings=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
    uhf_settings.shift_hz=450e6;
    app.edit(F::transceiver_rf_shift,"4.5e8");
    settle();
    const auto& uhf_estimate=app.field(F::matrix_link_plan).text;
    check(launch_command::parse_matrix_link(app.field(F::matrix_link_command).text)==uhf_settings&&
          app.field(F::matrix_profile).selected=="auto"&&app.field(F::matrix_link_capture).selected=="auto"&&
          !app.field(F::matrix_preamble_repeats).enabled&&
          uhf_estimate.find("±450.0000 Hz at the RF shift")!=std::string::npos&&
          uhf_estimate.find("Required receive audio")!=std::string::npos,
          "Matrix did not accept the full 450 MHz oscillator allowance in ordinary capture");
    check_automatic_mfsk("UHF configuration after frequency edit",6.25,.16);
    constexpr std::string_view verified_eme="--modem matrix --tx-power 1500W --path-loss-db 186 --noise-dbm-hz -178 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator gpsdo-xo --spread-preset eme-focused --waveform auto "
        "--shift 5.8e+09 --carrier auto --oscillator-environment verified-lock";
    check_preset("eme",verified_eme);
    const auto applied=app.field(F::matrix_link_command).text;
    const auto preset_reset_deadline=std::chrono::steady_clock::now()+2s;
    while(app.field(F::matrix_link_preset).selected!="select"&&std::chrono::steady_clock::now()<preset_reset_deadline) {
        app.tick();
        std::this_thread::sleep_for(10ms);
    }
    check(app.field(F::matrix_link_preset).selected=="select"&&app.field(F::matrix_link_command).text==applied&&
          app.field(F::matrix_link_status).text=="Accepted",
          "Returning to Select preset changed the accepted link");
    const auto& eme_estimate=app.field(F::matrix_link_plan).text;
    check(eme_estimate.find("62.5 Hz rate / 62.5 Hz spacing")!=std::string::npos&&
          eme_estimate.find("32 symbols · 16 ms each · up to 5-word interleaving · 16 ms coherent integration · 0.51 s per 10-bit word")!=std::string::npos&&
          eme_estimate.find("requested 3.00 dB")!=std::string::npos&&
          app.field(F::matrix_console_status).text.starts_with("FSK 62.5 Hz rate / 62.5 Hz spacing"),
          "EME Auto did not select the shorter rate while preserving its requested reserve");
    check(app.field(F::matrix_link_baseband).selected=="crystal"&&
          app.field(F::matrix_link_shift_oscillator).selected=="gpsdo-xo"&&
          app.field(F::matrix_profile).selected=="auto"&&app.field(F::matrix_link_carrier).text=="Auto",
          "EME did not use the declared baseband, independent GPSDO XO and Auto selections");
    check(app.control(observer).label=="Observer/RX ≈0.005419×"&&
          eme_estimate.find("first-tone search")!=std::string::npos,
          "EME did not show its first-tone observer estimate");
    app.edit(F::matrix_mfsk_message_words,"9");
    settle();
    check(app.field(F::matrix_link_plan).text.find("Agreed 9-word interleaving")!=std::string::npos&&
          launch_command::parse_matrix_link(app.field(F::matrix_link_command).text).mfsk_message_words==9,
          "Matrix Console did not apply the agreed full-message layout");
    app.toggle(F::developer_mode,true);
    check(app.control(load).visible && app.control(load).enabled, "Missing Matrix link reload");
    app.edit(F::matrix_link_command,applied);
    app.activate(load);
    settle();
    app.toggle(F::developer_mode,false);
    check(app.field(F::matrix_mfsk_message_words).text=="Auto"&&
          app.field(F::matrix_link_plan).text.find("up to 5-word interleaving")!=std::string::npos,
          "Ordinary link reload retained a previous agreement");
    app.select(F::matrix_fhss,"fake-eu");
    settle();
    check(app.control(observer).label=="Observer/RX ≈0.04637×"&&
          app.field(F::matrix_link_plan).text.find("20 RF channels")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("5 DATA words per 8 dwells")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("29.68 ms from DATA start")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("9.676 ms from RF onset · within the first dwell")!=std::string::npos,
          "EME EU hopping did not show the selected channels, dwells and observer timing");
    app.select(F::matrix_fhss,"fake-fcc");
    settle();
    check(app.control(observer).label=="Observer/RX ≈0.04675×"&&
          app.field(F::matrix_link_plan).text.find("75 RF channels")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("5 DATA words per 8 dwells")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("29.92 ms from DATA start")!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("9.921 ms from RF onset")!=std::string::npos,
          "EME hopping did not distinguish scheduled time from emitted signal time");
    app.select(F::matrix_fhss,"off");
    settle();
    check(app.control(observer).label=="Observer/RX ≈0.005419×",
          "Disabling EME hopping did not restore the fixed-band observer estimate");

    constexpr auto setup=ui::Page::matrix_setup;
    app.toggle(F::developer_mode,true);
    app.select_page(setup);
    const auto& radio_if=matrix_page_control(F::matrix_link_if_frequency,setup);
    const auto& if_reference=matrix_page_control(F::matrix_link_if_oscillator,setup);
    const auto& tuned_error=matrix_page_control(F::matrix_link_tuned_rf_error,setup);
    const auto& receive_if=matrix_page_control(F::matrix_link_capture,setup);
    check(app.control(radio_if).visible&&app.control(if_reference).visible&&app.control(tuned_error).visible&&
          app.control(receive_if).visible&&app.field(F::matrix_link_capture).selected=="auto"&&
          app.field(F::matrix_link_if_frequency).text=="Off"&&app.field(F::matrix_link_if_oscillator).selected=="ic-7100"&&
          app.field(F::matrix_link_tuned_rf_error).text=="Auto",
          "Matrix Setup hid the IF radio or tuning controls or applied them to a standard EME preset");
    check(std::ranges::any_of(app.field(F::matrix_link_capture).options,[](const auto& option) {
        return option.id=="wide-eme-coarse"&&option.enabled;
    }),"Matrix Setup did not offer the coarse-tuned EME capture choice");
    check(std::ranges::any_of(app.field(F::matrix_link_capture).options,[](const auto& option) {
        return option.id=="ordinary"&&option.enabled;
    }),"Matrix Setup cannot restrict automatic plans to ordinary capture hardware");
    app.select_page(ui::Page::console);
    const auto lead_in_state=app.control(lead_in);
    check(lead_in_state.visible&&!lead_in_state.enabled&&lead_in_state.label=="Lead-in repeats"&&
          lead_in_state.state.selected=="auto"&&lead_in_state.state.options.size()==10&&
          lead_in_state.state.options[0].id=="auto"&&lead_in_state.state.options[1].id=="0"&&
          lead_in_state.state.options[1].label=="Off",
          "Matrix Console did not default to automatic lead-in selection for the verified-lock EME plan");
    for(std::size_t i=1;i<lead_in_state.state.options.size();++i) {
        check(lead_in_state.state.options[i].id==std::to_string(i-1),"Matrix omitted a supported EME repeat count");
    }
    app.edit(command,"--rf-oscillator gpsdo-ocxo --if-frequency 144MHz --if-oscillator ic-7100");
    app.activate(load);
    settle(true);
    auto station=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
    check(station.shift_hz==5.8e9&&station.if_frequency_hz==144e6&&station.if_oscillator=="ic-7100"&&
          station.shift_oscillator=="gpsdo-ocxo"&&!station.receive_tuned_rf_error_hz&&
          app.field(F::matrix_link_plan).text.find("IF radio oscillator")!=std::string::npos,
          "Matrix did not plan the separate 144 MHz IF stage at the existing 5.8 GHz EME shift");

    app.select_page(setup);
    app.edit(tuned_error,"15");
    settle(true);
    station=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
    check(station.receive_tuned_rf_error_hz==15.&&station.if_frequency_hz==144e6&&station.shift_hz==5.8e9&&
          app.field(F::matrix_link_plan).text.find("External RX tuning · ±15")!=std::string::npos,
          "Matrix applied tuning to the transmitted shift or failed to report the residual assumption");

    app.select_page(ui::Page::console);
    app.edit(command,"--rf-oscillator ic-7100 --oscillator-environment auto --if-frequency off "
        "--rx-tuning-error-hz auto --receive-if wide-eme");
    app.activate(load);
    settle(true);
    station=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
    check(station.wide_eme_capture==true&&station.shift_hz==5.8e9&&station.shift_oscillator=="ic-7100"&&
          !station.if_frequency_hz&&!station.receive_tuned_rf_error_hz&&
          app.field(F::matrix_link_capture).selected=="wide-eme"&&
          app.field(F::matrix_link_plan).text.find("custom wide EME IF · 44.1 kHz audio with the stated passband")!=std::string::npos,
          "Matrix did not load or disclose the custom wide IF for the full 5.8 GHz IC-7100 class reference");

    const auto no_message=app.field(F::matrix_operation_status).text;
    app.edit(F::matrix_message_bits,"0101010101");
    check(app.control(lead_in).enabled,"Matrix did not enable lead-in configuration for Wide EME");
    check(app.field(F::matrix_preamble_repeats).display_text=="Auto · Off",
          "Matrix's explicit wide IF with an in-band IC-class reference unnecessarily added a preamble");
    const auto baseline_airtime=refreshed_airtime(no_message);
    app.select(lead_in,"1");
    const auto one_repeat_airtime=refreshed_airtime(baseline_airtime);
    app.select(lead_in,"2");
    const auto repeated_airtime=refreshed_airtime(one_repeat_airtime);
    check(baseline_airtime.starts_with("Sim ~")&&baseline_airtime.find(" · lead-in ")==std::string::npos&&
          one_repeat_airtime.find(" · lead-in ")!=std::string::npos&&
          repeated_airtime.find(" · lead-in ")!=std::string::npos&&repeated_airtime!=one_repeat_airtime&&
          app.field(F::matrix_message_bits).text=="0101010101"&&app.field(F::matrix_preamble_repeats).selected=="2",
          ("Matrix lead-in airtime or draft bits differ: Off ["+baseline_airtime+"], one ["+one_repeat_airtime+
          "], two ["+repeated_airtime+"], bits ["+app.field(F::matrix_message_bits).text+"], repeats "+
          app.field(F::matrix_preamble_repeats).selected).c_str());
    app.toggle(F::developer_mode,false);
    check(!app.control(lead_in).visible&&app.field(F::matrix_operation_status).text==repeated_airtime,
          "Hiding the Matrix lead-in control changed the active airtime");
    app.toggle(F::developer_mode,true);
    check(app.control(lead_in).visible&&app.field(F::matrix_preamble_repeats).selected=="2",
          "Restoring the Matrix lead-in control lost its configured repeats");

    app.edit(command,"--rf-oscillator cb-ssb --receive-if wide-eme-coarse");
    app.activate(load);
    settle(true);
    station=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
    check(station.wide_eme_capture==true&&station.wide_eme_coarse==true&&station.shift_hz==5.8e9&&
          station.shift_oscillator=="cb-ssb"&&!station.if_frequency_hz&&!station.receive_tuned_rf_error_hz&&
          app.field(F::matrix_link_capture).selected=="wide-eme-coarse"&&app.control(lead_in).enabled,
          "Matrix did not load a coarse-tuned Wide EME capture at the full microwave RF reference");

    const auto check_verified_eme_replaces_optional_receive_settings=[&] {
        app.edit(command,std::string(verified_eme));
        app.activate(load);
        settle();
        const auto settings=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
        check(settings.shift_hz==5.8e9&&settings.shift_oscillator=="gpsdo-xo"&&
              settings.waveform=="auto"&&!settings.if_frequency_hz&&!settings.if_oscillator&&
              !settings.receive_tuned_rf_error_hz&&!settings.wide_eme_capture&&!settings.wide_eme_coarse&&
              app.field(F::matrix_link_capture).selected=="auto"&&!app.control(lead_in).enabled&&
              app.field(F::matrix_link_plan).text.find("62.5 Hz rate / 62.5 Hz spacing")!=std::string::npos,
              "The complete verified-lock EME command inherited an optional radio IF, tuning bound or wide capture");
    };
    check_verified_eme_replaces_optional_receive_settings();
    app.edit(command,"--shift 10e+09 --if-frequency 6GHz --if-oscillator gpsdo-xo");
    app.activate(load);
    settle(true);
    check(launch_command::parse_matrix_link(app.field(F::matrix_link_command).text).if_frequency_hz==6e9,
          "Could not establish the accepted 6 GHz IF at a 10 GHz RF shift for the stale-input regression");
    check_verified_eme_replaces_optional_receive_settings();

    app.edit(command,"--rf-oscillator ic-7100 --oscillator-environment auto --receive-if auto");
    app.activate(load);
    settle(true);
    check(app.field(F::matrix_link_capture).selected=="auto"&&app.control(lead_in).enabled&&
          app.field(F::matrix_link_plan).text.find("custom wide EME IF · 44.1 kHz audio with the stated passband")!=std::string::npos,
          "Auto did not select the feasible full wide capture for the IC class microwave reference");
    app.select(lead_in,"auto");
    check(app.field(F::matrix_preamble_repeats).display_text=="Auto · Off",
          "Auto added an unnecessary lead-in to an already in-band IC class capture");
    app.edit(command,"--rf-oscillator cb-ssb");
    app.activate(load);
    settle(true);
    check(app.field(F::matrix_link_capture).selected=="auto"&&app.control(lead_in).enabled&&
          app.field(F::matrix_preamble_repeats).display_text=="Auto · 1",
          "Auto did not enable acquisition and a lead-in for the CB-class microwave offset envelope");
    app.edit(command,"--receive-if ordinary");
    app.activate(load);
    check(app.field(F::matrix_link_status).text=="Applying…",
          "Ordinary receive IF did not run through the automatic plan admission checks");
    const auto rejection_deadline=std::chrono::steady_clock::now()+2s;
    while(app.field(F::matrix_link_status).text=="Applying…"&&std::chrono::steady_clock::now()<rejection_deadline) {
        app.tick();
        std::this_thread::sleep_for(10ms);
    }
    check(app.field(F::matrix_link_status).text.starts_with("Rejected")&&app.field(F::matrix_link_capture).selected=="auto",
          "A forced ordinary IF silently chose wide hardware for the CB-class reference");

    app.edit(command,"--rf-oscillator ic-7100 --receive-if wide-eme");
    app.activate(load);
    settle(true);
    station=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
    check(station.wide_eme_capture==true&&!station.wide_eme_coarse&&
          app.field(F::matrix_link_capture).selected=="wide-eme",
          "Loading full Wide EME retained the former coarse-tuning mode");

    app.select_page(ui::Page::console);
    app.select(preset,"eme");
    settle();
    station=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
    check(!station.if_frequency_hz&&!station.if_oscillator&&!station.receive_tuned_rf_error_hz&&
          !station.wide_eme_capture&&!station.wide_eme_coarse&&!app.control(lead_in).enabled&&
          app.field(F::matrix_link_capture).selected=="auto"&&
          app.field(F::matrix_link_if_frequency).text=="Off"&&app.field(F::matrix_link_tuned_rf_error).text=="Auto",
          "Loading the standard EME preset retained custom capture, IF or tuned RX settings");
    app.close();
}

void matrix_eme_auto_capture_keeps_the_declared_reference() {
    using namespace matrix;
    Profile geometry;
    geometry.address_mode=AddressMode::utc;
    LinkInputs link{.transmit_dbm=30.+10.*std::log10(1500.),.path_loss_db=186.,.noise_dbm_hz=-178.,
        .reserve_db=3.,.shift_hz=5.8e9,.baseband_oscillator="crystal",.shift_oscillator="gpsdo-xo",
        .spread="eme-focused",.oscillator_environment=OscillatorEnvironment::verified_lock};
    const auto ordinary=plan_link(link,geometry);
    check(ordinary.fits&&!ordinary.profile.wide_audio_capture()&&ordinary.profile.coded_mfsk&&
          ordinary.profile.copies==1&&ordinary.profile.mfsk_looks==1&&ordinary.profile.tone_count()==32&&
          std::abs(ordinary.profile.tone_samples()/ordinary.profile.iq_rate_hz()-.016)<1.e-12&&
          !ordinary.requires_automatic_tuning&&!ordinary.recommended_lead_in_repeats&&
          std::abs(ordinary.uncompensated_rf_error_hz-.58)<1.e-6&&ordinary.margin_db>27.,
          "Verified-lock GPSDO EME did not keep the viable ordinary capture and short waveform");

    link.shift_oscillator="ic-7100";
    link.oscillator_environment=OscillatorEnvironment::automatic;
    const auto wide=plan_link(link,geometry);
    check(wide.fits&&wide.profile.wide_eme_capture&&wide.profile.cells_per_tone==short_wide_offset_hold&&
          !wide.requires_automatic_tuning&&!wide.recommended_lead_in_repeats&&wide.search.carrier_radius_hz>=5800.,
          "Auto did not cover the complete IC-class offset with Wide IF and no acquisition lead-in");

    link.shift_oscillator="cb-ssb";
    const auto coarse=plan_link(link,geometry);
    const auto repeats=coarse.recommended_lead_in_repeats;
    check(coarse.fits&&coarse.profile.wide_eme_capture&&coarse.profile.cells_per_tone==wide_eme_coarse_hold&&
          coarse.requires_automatic_tuning&&repeats==1&&coarse.estimated_tuning_seconds>0.&&
          coarse.estimated_tuning_seconds<=coarse.word_seconds*acquisition_words().size()*repeats&&
          std::abs(coarse.uncompensated_rf_error_hz-232000.)<1.&&
          coarse.declared_oscillators.carrier_slew_hz_per_second.value_or(0.)>77.,
          "Auto lost the full CB oscillator declaration, its tuning requirement or the scheduled acquisition time");
    const auto search=plan_search_for_profile(link,coarse.profile);
    check(search.carrier_radius_hz==coarse.search.carrier_radius_hz&&
          search.carrier_slew_hz_per_second==coarse.search.carrier_slew_hz_per_second,
          "Matrix could not rebuild the receiver search from an automatically selected coarse EME profile");

    link.allow_automatic_eme_capture=false;
    const auto restricted=plan_link(link,geometry);
    check(!restricted.fits&&!restricted.profile.wide_audio_capture(),
          "An explicit ordinary-front-end restriction was bypassed by EME Auto");
}

void matrix_receiver_assignments_expire_by_wall_time() {
    using namespace std::chrono_literals;
    using matrix_ui::ActivityWindow;
    ActivityWindow activity;
    const auto start=ActivityWindow::Clock::time_point{}+1s;
    activity.update({3,2},start);
    activity.update({5,2},start+50ms);
    check(activity.recent()==ActivityWindow::Counts{5,2},"Matrix recounted cumulative assignments");
    activity.begin_session();
    activity.update({1,1},start+3s);
    check(activity.recent()==ActivityWindow::Counts{6,3},"Matrix lost recent assignments on a session change");
    const auto revision=activity.revision();
    activity.update({1,1},start+10s);
    check(activity.recent()==ActivityWindow::Counts{1,1}&&activity.revision()>revision,
          "Matrix did not age old CPU and GPU assignments out of the footer");
    activity.update({1,1},start+13s);
    check(activity.recent()==ActivityWindow::Counts{},"Matrix counted assignments outside the last ten seconds");
    activity.update({4,2},start+14s);
    const auto before_reset=activity.revision();
    activity.reset();
    check(activity.recent()==ActivityWindow::Counts{}&&activity.revision()>before_reset,
          "Matrix kept recent work after changing the activity scope");
    activity.update({1,3},start+15s);
    check(activity.recent()==ActivityWindow::Counts{1,3},"Matrix reused the prior activity baseline after a scope change");

    datapump::matrix::Processing processing;
    processing.rolling_projection=true;
    processing.host_projection_assignments=4;
    processing.gpu.assignments=3;
    processing.projection.units=100;
    processing.projection_vulkan.units=30;
    processing.simulation_work.emplace();
    processing.simulation_work->render_cpu={2,8192};
    processing.simulation_work->render_vulkan={5,20480};
    check(matrix_ui::processing_job_counts(processing)==ActivityWindow::Counts{6,8},
          "Matrix mixed simulated render samples or rolling cells into job counts");
    processing.rolling_projection=false;
    check(matrix_ui::processing_job_counts(processing)==ActivityWindow::Counts{6,8},
          "Matrix omitted nonrolling simulation render jobs");
    processing.simulation_work.reset();
    check(matrix_ui::processing_job_counts(processing)==ActivityWindow::Counts{4,3},
          "Matrix counted render jobs after the simulation ended");
}

void matrix_test_suite_checks_data_and_scored_quiet() {
    using namespace std::chrono_literals;
    constexpr auto suite=matrix_ui::SpreadTestSuite::hf;
    const matrix::Profile geometry{.address_mode=matrix::AddressMode::utc};
    const auto inputs=matrix_ui::spread_test_suite_link_inputs(suite,"none",120.);
    auto plan=matrix::plan_link(inputs,geometry);
    check(plan.fits,"Conventional HF test suite success fixture did not fit the link");
    plan.search.workers=1;
    const matrix_ui::SuiteCase test{inputs.spread,"None",inputs.path_loss_db,std::move(plan),suite};
    auto capped=test;
    capped.plan.cn0_db_hz=110.;
    capped.plan.block_en0_db=120.;
    capped.attenuation_db=5.;
    check(capped.replay_block_en0_db()==100.&&capped.replay_cn0_db_hz()==90.,
          "Matrix suite observer estimate did not account for the replay energy cap");
    std::uint64_t cpu_assignments=0, gpu_assignments=0;
    std::uint64_t rendered_samples=0, received_samples=0, phase_increments=0;
    double receiver_seconds=0., receiver_setup_seconds=0.;
    unsigned last_progress=0;
    // Exercise the regular suite simulation boundary with the same seeded
    // interference configuration used by Runs 8 and 9. Reporting the setting
    // proves it reached the receiver-facing Simulation object.
    auto interference_test=test;
    interference_test.interference=matrix::SimulationInterference{
        .kind=matrix::InterferenceKind::carriers,.power_db=3.};
    const auto stressed=matrix_ui::simulate_suite_case(interference_test,matrix::Compute::cpu,0x65a733f24b180027ull,
        matrix::UtcTime{1'800'000'000s},[](double,const matrix::Processing&){},{});
    check(stressed.interference&&stressed.interference->kind==matrix::InterferenceKind::carriers&&
          stressed.interference->power_db==3.,
          "Regular Matrix suite simulation dropped its configured receiver interference");
    const auto result=matrix_ui::simulate_suite_case(test,matrix::Compute::cpu,0x65a733f24b180027ull,
        matrix::UtcTime{1'800'000'000s},[&](unsigned progress,const matrix::Processing& processing) {
            cpu_assignments=processing.cpu_assignments();
            gpu_assignments=processing.gpu_assignments();
            received_samples=processing.received;
            if(const auto& work=processing.simulation_work) {
                rendered_samples=work->render_cpu.units;
                phase_increments=work->phase_increments;
                receiver_seconds=work->receiver_seconds;
                receiver_setup_seconds=work->receiver_setup_seconds;
            }
            last_progress=progress;
        },{});
    check(result.passed&&result.detail.starts_with("Passed · DATA 1/1 · scored quiet"),
          result.detail.c_str());
    const auto start=matrix::utc_data_start_at_or_after(matrix::UtcTime{1'800'000'000s},test.plan.profile.utc_opening_period());
    check(result.scheduled_data_utc==start&&result.data&&
          result.data->address==matrix::utc_transmit_word_address(test.plan.profile,start,0)&&
          result.data->score>result.data->cutoff&&!result.data->carrier_restart_tone,
          "Matrix short suite replay lost its admitted score or reported a split carrier");
    check(last_progress==100&&cpu_assignments>0&&gpu_assignments==0&&
          rendered_samples==received_samples&&rendered_samples>test.plan.profile.block_samples(),
          "Completed CPU suite simulation did not publish its actual work totals");
    // Auto streams a 4096-sample coded word. The 0.37 s arrival offset
    // places the last delayed sample in the second 4096-sample block.
    // Preparation stops drawing phase at the next all-quiet block.
    check(test.plan.profile.coded_mfsk&&test.plan.profile.block_samples()==4096&&
          test.plan.declared_oscillators.phase_rad_sqrt_s>0.&&received_samples>8192&&
          phase_increments==8192-1,
          "Coded Auto replay did not account for both active phase blocks before trailing quiet");
    // Keep the non-streamed accounting check even though Auto now
    // protects this link with a five-word coded interleaver.
    auto ordinary=test;
    ordinary.plan=matrix::plan_link(inputs,geometry,matrix::Waveform::fast_62);
    ordinary.plan.search.workers=1;
    std::uint64_t ordinary_received=0, ordinary_increments=0;
    const auto short_result=matrix_ui::simulate_suite_case(ordinary,matrix::Compute::cpu,0x65a733f24b180027ull,
        matrix::UtcTime{1'800'000'000s},[&](unsigned,const matrix::Processing& processing) {
            ordinary_received=processing.received;
            if(processing.simulation_work)ordinary_increments=processing.simulation_work->phase_increments;
        },{});
    check(short_result.passed,short_result.detail.c_str());
    check(ordinary.plan.fits&&!ordinary.plan.profile.long_tone_energy()&&!ordinary.plan.profile.coded_mfsk&&
          ordinary.plan.declared_oscillators.phase_rad_sqrt_s>0.&&ordinary_received>ordinary.plan.profile.block_samples()&&
          ordinary_increments==ordinary_received-1,
          "A short replay with phase diffusion did not account for each increment after its initial sample");
    const auto& oscillator=result.oscillators;
    const auto within=[](double low,double high,double bound) {
        return low<=high&&low>=-bound&&high<=bound;
    };
    check(oscillator&&oscillator->observed_samples==received_samples&&
          within(oscillator->minimum_clock_ppm,oscillator->maximum_clock_ppm,oscillator->clock_bound_ppm)&&
          within(oscillator->minimum_rf_hz,oscillator->maximum_rf_hz,
                 oscillator->rf_bound_ppm*std::abs(oscillator->shift_hz)*1.e-6)&&
          oscillator->carrier_slew_hz_per_second&&
          within(oscillator->minimum_carrier_slew_hz_per_second,oscillator->maximum_carrier_slew_hz_per_second,
                 *oscillator->carrier_slew_hz_per_second),
          "Completed Matrix suite replay lost its oscillator measurements or exceeded the declared limits");
    check(result.receive_service&&result.receive_service->estimated_ceiling()&&
          receiver_seconds>0.&&result.receive_service->setup_seconds==receiver_setup_seconds&&
          result.receive_service->service_seconds==receiver_seconds+receiver_setup_seconds&&
          result.receive_service->capture_seconds==double(received_samples)/test.plan.profile.iq_rate_hz(),
          "Completed CPU replay did not use its physical capture duration and full receiver service for its ceiling");
    const matrix_ui::SuiteReceiverService service{.capture_seconds=12.,.service_seconds=3.,.setup_seconds=.5};
    auto gapped=service;
    gapped.input_gaps=1;
    auto exhausted=service;
    exhausted.acquisition_exhausted=true;
    auto tuning_gaps=service;
    tuning_gaps.input_gaps=tuning_gaps.tuning_gaps=2;
    auto early_false_admission=service;
    early_false_admission.partial=true;
    auto gapped_partial=early_false_admission;
    gapped_partial.input_gaps=1;
    check(service.estimated_ceiling()==4.&&!service.observed_partial_rate()&&
          !gapped_partial.estimated_ceiling()&&!gapped_partial.observed_partial_rate()&&
          !gapped.estimated_ceiling()&&!gapped.observed_partial_rate()&&
          !exhausted.estimated_ceiling()&&!exhausted.observed_partial_rate()&&
          !tuning_gaps.estimated_ceiling()&&!tuning_gaps.observed_partial_rate()&&
          !early_false_admission.estimated_ceiling()&&early_false_admission.observed_partial_rate()==4.&&
          !matrix_ui::SuiteReceiverService{}.estimated_ceiling()&&
          !matrix_ui::SuiteReceiverService{}.observed_partial_rate(),
          "Matrix suite lost an ungapped partial diagnostic rate or assigned it a capacity estimate");

    constexpr std::array<std::uint16_t,3> payloads{matrix_ui::suite_payload,0x2cd,0x121};
    constexpr std::uint64_t seed=0x65a733f24b180027ull;
    auto budget_plan=test.plan;
    budget_plan.profile.copies=1;
    struct BudgetCase { double margin_db, fraction; unsigned max_tones; };
    constexpr std::array budgets{
        BudgetCase{3.,.1662709221242426,5},
        BudgetCase{7.8,.2780137697520813,8},
        BudgetCase{11.13,.3076365510311857,9},
    };
    for(const auto& budget:budgets) {
        budget_plan.margin_db=budget.margin_db;
        check(std::abs(matrix_ui::suite_outage_energy_limit(budget_plan)-budget.fraction)<1.e-12,
              "Matrix suite did not convert the modeled dB margin to surplus TX energy");
        unsigned largest=0;
        for(std::uint64_t case_seed=1;case_seed<=32;++case_seed) {
            for(const auto& outage:matrix_ui::suite_data_outages(budget_plan,payloads.size(),case_seed))
                largest=std::max(largest,outage.tone_count);
        }
        check(largest==budget.max_tones,"Matrix suite drew the wrong whole-tone limit for its energy budget");
    }

    const auto& profile=test.plan.profile;
    const auto outages=matrix_ui::suite_data_outages(test.plan,payloads.size(),seed);
    const auto repeated=matrix_ui::suite_data_outages(test.plan,payloads.size(),seed);
    const auto same_interval=[](const auto& a,const auto& b) {
        return a.first_tone==b.first_tone&&a.tone_count==b.tone_count;
    };
    check(outages.size()==payloads.size()&&std::ranges::equal(outages,repeated,[&](const auto& a,const auto& b) {
              return same_interval(a,b)&&a.return_rf_fraction==b.return_rf_fraction;
          })&&!std::ranges::all_of(outages,[&](const auto& outage) {return same_interval(outage,outages.front());}),
          "Matrix suite did not draw a reproducible independent interruption for each word");
    for(std::size_t i=0;i<outages.size();++i) {
        const auto& outage=outages[i];
        const auto energy=matrix_ui::suite_outage_energy(test.plan,outage);
        check(outage.word_index==i&&outage.first_tone>0&&outage.tone_count>0&&
              energy.lost_fraction<=matrix_ui::suite_outage_energy_limit(test.plan)&&
              outage.first_tone+outage.tone_count<profile.tone_count()&&
              std::abs(energy.duration_seconds/test.plan.word_seconds-energy.lost_fraction)<1.e-12&&
              std::abs(energy.lost_joules-energy.duration_seconds*.001)<1.e-12&&
              std::abs(std::pow(10.,-energy.penalty_db/10.)-(1.-energy.lost_fraction))<1.e-12&&
              energy.penalty_db<=10.*std::log10(1.5)+1.e-12&&outage.return_rf_fraction&&
              std::abs(*outage.return_rf_fraction)<=1.,
              "A Matrix suite interruption exceeded the modeled TX energy budget or misreported its loss");
    }
    bool positive=false, negative=false;
    for(std::uint64_t case_seed=1;case_seed<=16;++case_seed) {
        for(const auto& outage:matrix_ui::suite_data_outages(test.plan,payloads.size(),case_seed)) {
            check(outage.return_rf_fraction&&std::abs(*outage.return_rf_fraction)<=1.,
                  "A Matrix independent RF restart escaped its pairwise oscillator allowance");
            positive|=*outage.return_rf_fraction>0.;
            negative|=*outage.return_rf_fraction<0.;
        }
    }
    check(positive&&negative,"Matrix suite return offsets did not explore both signs");
    auto shared_geometry=test.plan;
    shared_geometry.declared_oscillators.shared_reference=true;
    const auto shared_positions=matrix_ui::suite_data_outages(shared_geometry,payloads.size(),seed);
    check(std::ranges::equal(outages,shared_positions,same_interval)&&
          std::ranges::all_of(shared_positions,[](const auto& outage) {return outage.return_rf_fraction==0.;}),
          "A Matrix shared RF reference accidentally changed frequency or perturbed the outage draw");
    // The multiple-word calendar fixture isolates phase-only radio returns
    // from carrier jumps beyond the ordinary short-word receiver's reach.
    constexpr auto shared_suite=matrix_ui::SpreadTestSuite::hf_gpsdo;
    const auto shared_inputs=matrix_ui::spread_test_suite_link_inputs(shared_suite,"none",120.);
    auto shared_plan=matrix::plan_link(shared_inputs,geometry);
    check(shared_plan.fits&&shared_plan.declared_oscillators.shared_reference,
          "Matrix's shared RF suite fixture did not plan a shared reference");
    shared_plan.search.workers=1;
    const matrix_ui::SuiteCase shared{shared_inputs.spread,"None",shared_inputs.path_loss_db,
        std::move(shared_plan),shared_suite};
    const auto phase_resets=matrix_ui::suite_data_outages(shared.plan,payloads.size(),seed);
    const auto multi=matrix_ui::simulate_suite_case(shared,matrix::Compute::cpu,seed,start,
        [](unsigned,const matrix::Processing&) {},{},1,0,true,phase_resets,payloads);
    check(multi.passed&&multi.detail.starts_with("Passed · DATA 3/3 · scored quiet"),multi.detail.c_str());
    const auto& shared_oscillator=multi.oscillators;
    const auto hertz_per_ppm=shared.plan.declared_oscillators.shift_hz*1.e-6;
    check(shared_oscillator&&shared_oscillator->shared_reference&&
          std::abs(shared_oscillator->minimum_rf_hz-shared_oscillator->minimum_clock_ppm*hertz_per_ppm)<1.e-12&&
          std::abs(shared_oscillator->maximum_rf_hz-shared_oscillator->maximum_clock_ppm*hertz_per_ppm)<1.e-12,
          "Matrix suite replay drew an independent RF error for a shared reference");

}

void matrix_eme_suite_acquires_after_a_missed_sweep() {
    using namespace std::chrono_literals;
    using namespace matrix_ui;
    const auto cases=plan_spread_test_suite(SpreadTestSuite::eme_cb_lead_in);
    check(cases.size()==1&&cases.front().plan.fits,
          "Matrix did not plan the logged EME Mediocre replay");
    // These recorded missed sweeps predate the optional SSB receive filter.
    auto test=cases.front();
    test.ssb_filter=matrix::SsbFilter::off;
    const auto& profile=test.plan.profile;
    const auto suffix_words=eme_suite_late_entry_word_count(test);
    struct Replay {
        matrix::UtcTime opening, suffix_opening;
        std::uint64_t seed;
    };
    constexpr std::array replays{
        Replay{matrix::UtcTime{1'797'225'779'200'000'000ns},matrix::UtcTime{1'797'225'951'232'000'000ns},
            12392118959969779172ull},
        // The outages masked the carrier on both ascending sweeps. The
        // reversed sweep crosses it while DATA is on the air.
        Replay{matrix::UtcTime{1'797'236'987'904'000'000ns},matrix::UtcTime{1'797'237'159'936'000'000ns},
            9697306124153257753ull},
    };
    constexpr unsigned workers=2;
    const auto workspace=suite_case_memory(test,workers,execution::worker_stack_bytes(),0,0);
    for(const auto& replay:replays) {
        const auto result=simulate_suite_case(test,matrix::Compute::cpu,replay.seed,replay.opening,
            [](unsigned,const matrix::Processing&) {},{},workers,std::size_t(workspace));
        check(result.passed&&result.detail.find(" · 2 scored quiet slots")!=std::string::npos&&
              result.detail.find(" · opens during lead-in")!=std::string::npos&&
              result.detail.find(" · payload received")!=std::string::npos,result.detail.c_str());
        const auto payload_address=matrix::utc_transmit_word_address(profile,replay.suffix_opening,suffix_words+1);
        check(result.scheduled_data_utc==replay.suffix_opening&&result.data&&result.data->address==payload_address&&
              result.data->score>result.data->cutoff,
              "Matrix EME replay lost the scheduled UTC address or the final decoded payload");
        check(result.receive_service&&result.receive_service->tuning_gaps>0&&
              result.receive_service->input_gaps==result.receive_service->tuning_gaps&&
              !result.receive_service->estimated_ceiling(),
              "Matrix EME replay did not distinguish its tuning gaps from unexpected input loss");
    }
}

void matrix_test_suite_admits_long_cases_with_headroom() {
    using namespace matrix_ui;
    using namespace std::chrono_literals;
    constexpr std::uint64_t mib=1024*1024;
    std::array<SuiteCase,53> lane_cases{};
    for(std::size_t i=0;i<52;++i) {
        auto& plan=lane_cases[i].plan;
        plan.fits=true;
        plan.word_seconds=1.;
        plan.estimated_receiver_work=i<39?1.:100.;
    }
    const auto lane_targets=suite_lane_targets(lane_cases,244,52);
    check(std::accumulate(lane_targets.begin(),lane_targets.end(),0u)==244&&lane_targets.back()==0&&
          std::ranges::all_of(std::span(lane_targets).first(39),[](unsigned lanes){return lanes==4;})&&
          std::ranges::all_of(std::span(lane_targets).subspan(39,13),[](unsigned lanes){return lanes>=6&&lanes<=7;}),
          "Matrix suite did not distribute spare lanes across its highest-work accepted cases");
    const auto queued_targets=suite_lane_targets(lane_cases,10,5);
    check(std::ranges::all_of(std::span(queued_targets).first(52),[](unsigned lanes){return lanes==2;})&&
          suite_lane_targets(std::span(lane_cases).first(1),244,1).front()==244&&
          suite_lane_targets(std::span(lane_cases).first(1),4096,1).front()==suite_case_worker_limit,
          "Matrix suite did not preserve queued-case capacity or its solitary receiver worker limit");

    check(matrix::workspace_fraction(1000,50)==500&&matrix::workspace_fraction(1000)==750&&
          matrix::workspace_fraction(1000,101)==1000,
          "Matrix suite workspace percentage did not honor its configured and default limits");
    check(suite_workspace_headroom(1000,75,200,2000,0,0)==800&&
          suite_workspace_headroom(1000,75,200,600,0,0)==250,
          "Matrix suite workspace headroom did not honor both its fixed lease and fresh RAM reserve");
    check(suite_workspace_decision(70,100,70,false)==SuiteWorkspaceDecision::admit&&
          suite_workspace_decision(71,100,70,true)==SuiteWorkspaceDecision::queue&&
          suite_workspace_decision(71,100,70,false)==SuiteWorkspaceDecision::reject&&
          suite_workspace_decision(101,100,99,true)==SuiteWorkspaceDecision::reject,
          "Matrix suite admitted an oversized first case or failed to queue transient pressure");
    const auto now=std::chrono::steady_clock::now();
    const execution::PciAddress unrelated{0xabcd,0xfe,0x1f,7}, eligible{0,1,0,0};
    ResourceHistory gpu_history;
    auto& gpu_sample=gpu_history.samples.emplace_back();
    gpu_sample.observed_at=now;
    gpu_sample.gpus={
        {.index=0,.busy_percent=0,.vram=execution::MemoryUsage{32*mib,64*mib},
         .vendor=GpuVendor::amd,.pci_address=unrelated},
        {.index=1,.busy_percent=80,.vram=execution::MemoryUsage{512*mib,1024*mib},.pci_address=eligible},
    };
    const std::array<matrix::SimulationAdapter,1> gpu_only_adapters{{{.pci=eligible,.renders=true}}};
    const auto required=suite_headroom(&gpu_history,matrix::Compute::gpu,gpu_only_adapters,now);
    check(required.vram_available==512*mib&&required.gpu_busy==80.,
          "An unrelated adapter changed the required GPU work's device headroom");
    const auto automatic=suite_headroom(&gpu_history,matrix::Compute::automatic,gpu_only_adapters,now);
    check(!automatic.vram_available&&automatic.gpu_busy==80.,
          "Automatic CPU fallback was restricted by the eligible GPU's memory telemetry");
    check(suite_workspace_headroom(1024*mib,100,512*mib,900*mib,128*mib,384*mib)==512*mib&&
          suite_workspace_headroom(1024*mib,100,512*mib,900*mib,128*mib,std::nullopt)==388*mib&&
          suite_workspace_headroom(1024*mib,100,512*mib,900*mib,128*mib,900*mib)==512*mib,
          "HF suite double-charged resident RAM, credited an unknown working set or exceeded the lease");

    SuiteCase crystal;
    crystal.plan.profile={.copies=1,.cells_per_tone=78336,.nominal_shift_hz=matrix::wide_offset_nominal_shift_hz,
        .position_pool=matrix::PositionPool::hf_wide_offset,.address_mode=matrix::AddressMode::utc,
        .waveform=matrix::Waveform::mid_15,.wide_if_capture=true};
    crystal.plan.search.carrier_radius_hz=3000.f;
    crystal.plan.search.long_carrier_wander_hz=3000.f;
    crystal.plan.search.spread=true;
    crystal.plan.search.long_carrier_wander_hz=0;
    const auto uncharged=suite_case_memory(crystal,4,0,0,0);
    crystal.plan.search.long_carrier_wander_hz=3000.f;
    crystal.plan.estimated_carrier_paths=8000;
    crystal.plan.estimated_carrier_centers=4000000;
    crystal.plan.estimated_carrier_projection_rows=1024;
    const auto carrier_cpu=suite_case_memory(crystal,4,0,0,0);
    const auto carrier_gpu=suite_case_memory(crystal,4,0,0,2);
    const auto carrier_render=suite_case_memory(crystal,4,0,2,2);
    const auto path_offsets=8000ULL*1024*sizeof(int);
    const auto raw_sections=1024ULL*2*matrix::cell_samples*sizeof(float);
    const auto unbounded_scores=4000000ULL*matrix::max_long_utc_candidates*2*4*sizeof(std::uint32_t);
    check(carrier_cpu>=uncharged+path_offsets+raw_sections&&
          carrier_gpu>carrier_cpu&&carrier_gpu-carrier_cpu<unbounded_scores&&
          carrier_render==carrier_gpu+2*96*mib,
          "Free-Running Crystal suite lease dropped carrier storage or confused bounded scoring with renderer staging");

    const auto host=execution::host_resources();
    const auto available=host.available_memory_bytes.value_or(0);
    if(host.hardware_threads<3||available<4096*mib)return;

    auto planned=plan_spread_test_suite(SpreadTestSuite::hf);
    check(planned.size()>=3,"HF suite memory fixture needs three planned cases");
    // Pin the pressure fixture inside the five-word envelope. The suite
    // separately checks the last viable tenth, where depth can be lower.
    // A quick strong-signal case could finish before we observe the cap lift.
    const auto cases=std::span(planned).first(3);
    if constexpr(sizeof(std::size_t)>=8) {
        for(auto& test:cases) {
            test.path_loss_db=178.6;
            const auto inputs=spread_test_suite_link_inputs(test.suite,test.spread_id,test.path_loss_db);
            test.plan=matrix::plan_link(inputs,{.address_mode=matrix::AddressMode::utc});
            test.observer=matrix::estimate_data_observer(test.plan,test.replay_cn0_db_hz());
        }
    }
    check(std::ranges::all_of(cases,[](const auto& test) {
        const auto& p=test.plan.profile;
        return test.plan.fits&&test.plan.word_seconds>=3600.&&
            (sizeof(std::size_t)>=8 ? p.mfsk_group(5,0).depth==5&&p.mfsk_spectral_history() :
                                      p.long_tone_energy()||p.mfsk_spectral_history());
    }),"HF suite memory fixture did not select the long DATA profiles");
    const auto first_case_minimum=suite_case_memory(cases.front(),2,execution::worker_stack_bytes(),0,0);
    constexpr auto workspace_percent=matrix::default_workspace_percent;
    const auto first_case_threshold=first_case_minimum+1;
    const auto one_case_available=(first_case_threshold*100+workspace_percent-1)/workspace_percent;

    for(bool unrelated_gpu:{false,true}) {
        std::stop_source cancellation;
        std::jthread watchdog([&](std::stop_token stop) {
            std::mutex mutex;
            std::condition_variable_any wake;
            std::unique_lock lock(mutex);
            wake.wait_for(lock,stop,12s,[]{return false;});
            if(!stop.stop_requested())cancellation.request_stop();
        });
        std::optional<std::size_t> initial_case;
        bool saw_ram_wait=false, spared_workers=false, started_extra_under_pressure=false;
        bool overlapped=false, cancelled_all=false, invalid_worker_totals=false, invalid_workspace_totals=false;
        bool measured_overlap=false, cancelled_without_estimates=false;
        bool restored_headroom=false;
        std::optional<std::chrono::steady_clock::time_point> pressure_started;
        const SuiteResources resources=[&]() -> std::shared_ptr<const ResourceHistory> {
            auto history=std::make_shared<ResourceHistory>();
            auto& sample=history->samples.emplace_back();
            sample.cpu_busy_percent=25.;
            const auto free_ram=!unrelated_gpu&&!restored_headroom?
                (initial_case?64*mib:one_case_available):available;
            sample.ram=execution::MemoryUsage{0,free_ram,true};
            if(unrelated_gpu) {
                sample.gpus.push_back({.index=0,.busy_percent=0,.vram=execution::MemoryUsage{32*mib,64*mib},
                    .vendor=GpuVendor::amd,.pci_address=unrelated});
            }
            sample.observed_at=std::chrono::steady_clock::now();
            return history;
        };
        const auto compute=unrelated_gpu?matrix::Compute::automatic:matrix::Compute::cpu;
        run_suite_batch(cases,compute,resources,[&](std::span<const SuiteRow> rows,bool finished,
                                                    const SuiteBatchStatus& status) {
            const auto active=static_cast<unsigned>(std::ranges::count(rows,SuitePhase::running,&SuiteRow::phase));
            invalid_worker_totals|=status.workers_leased>status.worker_budget||status.workers_leased<active;
            invalid_workspace_totals|=status.workspace_leased_bytes>status.peak_workspace_leased_bytes||
                status.peak_workspace_leased_bytes>status.workspace_budget_bytes;
            if(finished) {
                cancelled_all=status.workers_leased==0&&status.workspace_leased_bytes==0&&
                    status.peak_workspace_leased_bytes>=first_case_minimum&&
                    std::ranges::all_of(rows,[](const auto& row) {return row.phase==SuitePhase::cancelled;});
                cancelled_without_estimates=std::ranges::none_of(rows,[](const auto& row) {
                    return row.receive_service.has_value();
                });
                return;
            }
            const auto making_progress=[](const auto& row) {
                return row.phase==SuitePhase::running&&
                    (row.receive_assignments[0]||row.receive_assignments[1]||
                     row.render_assignments[0]||row.render_assignments[1]);
            };
            if(!unrelated_gpu&&!restored_headroom) {
                if(active==1&&status.wait_reason==SuiteWaitReason::ram) {
                    saw_ram_wait=true;
                    if(!pressure_started)pressure_started=std::chrono::steady_clock::now();
                    spared_workers|=status.workers_leased<=status.worker_budget&&
                        status.worker_budget-status.workers_leased>=2;
                }
                started_extra_under_pressure|=active>1;
                const auto running=std::ranges::find_if(rows,making_progress);
                if(!initial_case&&running!=rows.end())initial_case=static_cast<std::size_t>(running-rows.begin());
            }
            // A large spectral bank can take longer than 500 ms to
            // initialize. Keep the simulated pressure until it has
            // actually started work, even on a loaded machine.
            if(!unrelated_gpu&&initial_case&&pressure_started&&
               std::chrono::steady_clock::now()-*pressure_started>=500ms)restored_headroom=true;
            if((unrelated_gpu||(initial_case&&making_progress(rows[*initial_case])))&&
               std::ranges::count_if(rows,making_progress)>1) {
                overlapped=true;
                measured_overlap=std::ranges::all_of(rows|std::views::filter(making_progress),[](const auto& row) {
                    return row.peak_concurrent_cases>=2;
                });
                cancellation.request_stop();
            }
        },cancellation.get_token());
        if(!unrelated_gpu)check(initial_case&&saw_ram_wait&&!started_extra_under_pressure,
                                "HF suite bypassed or failed to disclose the initial low-RAM admission limit");
        if(!unrelated_gpu)check(spared_workers,"The first HF case took all worker capacity while RAM pressure queued other cases");
        check(!invalid_worker_totals,"Concurrent HF worker leases exceeded their budget");
        check(!invalid_workspace_totals,"Concurrent HF workspace leases exceeded their fixed batch budget");
        check(overlapped,unrelated_gpu?"An unrelated low-VRAM adapter serialized the HF suite":
            "HF suite kept other cases queued after RAM returned while the first case was still running");
        check(cancelled_all,"Cancelling the overlapping long HF cases did not retire the whole queue");
        check(measured_overlap&&cancelled_without_estimates,
              "Matrix lost replay overlap context or counted cancelled work as complete receiver service");
    }
}

constexpr std::array matrix_suite_fhss_fields{
    ui::Field::matrix_suite_fhss_4,ui::Field::matrix_suite_fhss_5,ui::Field::matrix_suite_fhss_6,ui::Field::matrix_suite_fhss_7};
constexpr std::array matrix_suite_dwell_fields{
    ui::Field::matrix_suite_dwell_4,ui::Field::matrix_suite_dwell_5,ui::Field::matrix_suite_dwell_6,ui::Field::matrix_suite_dwell_7};
constexpr std::array matrix_suite_loss_fields{
    ui::Field::matrix_suite_loss_4,ui::Field::matrix_suite_loss_5,ui::Field::matrix_suite_loss_6,ui::Field::matrix_suite_loss_7};
constexpr std::array matrix_suite_carrier_fields{
    ui::Field::matrix_suite_carrier_1,ui::Field::matrix_suite_carrier_2,ui::Field::matrix_suite_carrier_3,
    ui::Field::matrix_suite_carrier_4,ui::Field::matrix_suite_carrier_5,ui::Field::matrix_suite_carrier_6,
    ui::Field::matrix_suite_carrier_7};

void matrix_suite_fhss_runs() {
    using namespace matrix_ui;
    using namespace std::chrono_literals;
    using Mode=matrix::FhssMode;
    const auto planned=plan_spread_test_suite(SpreadTestSuite::eme_ocxo);
    check(!planned.empty()&&planned.front().plan.fits,"EME FHSS baseline was not admitted");
    const std::array baseline{planned.front()};
    constexpr std::array<std::string_view,3> skip_overlaps{"skip","skip","skip"};
    auto runs=default_suite_fhss_runs();
    check(runs[0].channels.mode==Mode::fcc&&runs[0].channels.dwell_ms==400&&
          runs[1].channels.mode==Mode::fcc&&runs[1].channels.dwell_ms==20000&&
          runs[2].channels.mode==Mode::fcc&&runs[2].channels.dwell_ms==40000&&
          runs[3].channels.mode==Mode::fcc&&runs[3].channels.dwell_ms==400&&
          std::ranges::all_of(runs,[](const auto& run) {return run.loss_percent==30;}),
          "Matrix FHSS suite defaults changed");

    // The list uses two valid channels from the independently planned FCC run.
    runs[0].loss_percent=99;
    runs[1].channels.mode=Mode::eu;
    runs[1].loss_percent=1;
    const auto fcc=expand_suite_runs(baseline,skip_overlaps,runs);
    check(fcc.size()==4&&fcc[0].plan.fits,"EME FCC FHSS run was not admitted");
    const auto& shifts=fcc[0].plan.profile.fhss.shifts_hz;
    check(shifts.size()>=2,"FCC FHSS plan did not provide a channel list");
    runs[2].channels={.mode=Mode::list,.dwell_ms=400,.shifts_hz={shifts[0],shifts[1]}};
    runs[2].loss_percent=95;
    const auto expanded=expand_suite_runs(baseline,skip_overlaps,runs);
    check(expanded.size()==4,"Independent FHSS suite runs were not expanded");
    for(std::size_t i=0;i<expanded.size();++i) {
        const auto& test=expanded[i];
        const auto inputs=suite_case_link_inputs(test);
        const auto original=suite_case_link_inputs(baseline.front());
        check(test.run==4+i&&!test.overlap_db&&!test.admission_test&&
              test.path_loss_db==baseline.front().path_loss_db&&
              test.attenuation_db==baseline.front().attenuation_db&&
              inputs.transmit_dbm==original.transmit_dbm&&inputs.noise_dbm_hz==original.noise_dbm_hz&&
              inputs.reserve_db==original.reserve_db&&inputs.spread==original.spread&&
              inputs.baseband_oscillator==original.baseband_oscillator&&
              inputs.shift_oscillator==original.shift_oscillator&&inputs.fhss==runs[i].channels&&
              test.fhss.loss_percent==runs[i].loss_percent,
              "FHSS run changed fixed conditions or borrowed another run's settings");
        if(test.plan.fits)
            check(test.plan.profile.fhss.mode==runs[i].channels.mode&&
                  test.plan.profile.fhss.dwell_ms==runs[i].channels.dwell_ms,
                  "FHSS plan lost its requested mode or dwell");
    }
    check(expanded[2].plan.fits&&expanded[2].plan.profile.fhss.shifts_hz==runs[2].channels.shifts_hz,
          "Applied FHSS list was not retained");
    auto skipped=runs;
    skipped[1].channels={};
    skipped[2].channels.shifts_hz.clear();
    const auto partial=expand_suite_runs(baseline,skip_overlaps,skipped);
    check(partial.size()==3&&partial[0].run==4&&partial[1].run==6&&!partial[1].plan.fits&&
          partial[2].run==7&&partial[2].carrier&&
          partial[1].plan.limit.find("Apply a list")!=std::string::npos,
          "Skipped or unapplied FHSS runs were incorrectly admitted");
    const auto mixed=expand_suite_runs(baseline,std::array<std::string_view,3>{"skip","-3dB","skip"},runs);
    check(mixed.size()==5&&mixed[0].run==2&&mixed[0].overlap_db==-3.&&
          !mixed[0].fhss.channels.enabled()&&mixed[1].run==4&&!mixed[1].overlap_db,
          "FHSS runs inherited a legacy wrong-key overlap");
    const auto hf=plan_suite_case(SpreadTestSuite::hf_mediocre,"none","HF",{});
    check(hf&&hf->plan.fits,"HF baseline was not admitted");
    const auto hf_runs=expand_suite_runs(std::array{*hf},skip_overlaps,default_suite_fhss_runs());
    check(hf_runs.size()==4&&hf_runs[0].plan.fits&&hf_runs[0].path_loss_db<hf->path_loss_db&&
          hf_runs[0].plan.profile.fhss.dwell_ms==400,
          "Short-dwell FHSS run failed to search the supported HF loss grid");
    const auto sub9=plan_suite_case(SpreadTestSuite::sub9_tcxo,"none","Sub9",{});
    check(sub9&&sub9->plan.fits,"Sub9 baseline was not admitted");
    const std::array sub9_baseline{*sub9};
    const auto unsupported=expand_suite_runs(sub9_baseline,skip_overlaps,runs);
    check(unsupported.size()==4&&std::ranges::none_of(unsupported,[](const auto& test) {
        return test.plan.fits;
    }),"An unsupported Sub9 FHSS run was admitted");
    const auto admissions=plan_false_admission_suite(SpreadTestSuite::acoustic);
    auto carriers=default_suite_carriers;
    carriers.fill("Aux only -10dB");
    const auto unchanged=expand_suite_runs(admissions,skip_overlaps,runs,carriers);
    check(admissions.size()==2&&unchanged.size()==2,"FHSS changed the False Admissions case count");
    for(std::size_t i=0;i<unchanged.size();++i)
        check(unchanged[i].admission_test==admissions[i].admission_test&&unchanged[i].run==0&&
              !unchanged[i].fhss.channels.enabled()&&!unchanged[i].plan.profile.fhss.enabled()&&
              unchanged[i].path_loss_db==admissions[i].path_loss_db&&!unchanged[i].carrier&&
              !unchanged[i].plan.search.track_helper,
              "FHSS settings leaked into False Admissions");

    unsigned progress=0;
    const auto result=simulate_suite_case(expanded[0],matrix::Compute::cpu,0x15492,
        matrix::UtcTime{1'800'000'000s},[&](unsigned percent,const matrix::Processing&) {
            progress=percent;
        },{},2);
    check(progress==100&&result.receive_service&&result.receive_service->capture_seconds>0,
          "Obstructed FHSS suite simulation did not complete");
    const auto metric=[&](std::string_view suffix) {
        const auto end=result.detail.find(suffix);
        check(end!=std::string::npos,"Obstructed FHSS suite omitted loss metrics");
        const auto begin=result.detail.find_last_not_of("0123456789",end-1);
        check(begin!=std::string::npos&&begin+1<end,"Obstructed FHSS suite emitted an invalid metric");
        std::uint64_t value=0;
        const auto parsed=std::from_chars(result.detail.data()+begin+1,result.detail.data()+end,value);
        check(parsed.ec==std::errc{}&&parsed.ptr==result.detail.data()+end,"Invalid FHSS loss metric");
        return value;
    };
    const auto transmitted=metric(" transmitted dwells");
    const auto attenuated=metric(" fully attenuated");
    const auto noisy=metric(" with +90 dB noise");
    check(transmitted>0&&attenuated<=transmitted&&noisy<=transmitted-attenuated,
          "Obstructed FHSS suite reported inconsistent dwell counts");

    // The same relative Helper selection follows the DATA declaration of
    // each suite. Run 7 stays independent even when Run 4 has 99% loss.
    for(const auto* batch:{&expanded,&hf_runs}) {
        const auto& seventh=batch->back();
        const auto watts=batch==&expanded?1500.:.001;
        check(seventh.run==7&&seventh.plan.fits&&!seventh.overlap_db&&seventh.carrier&&
              seventh.fhss.loss_percent==30&&seventh.plan.profile.fhss.dwell_ms==400&&
              seventh.plan.search.track_helper&&seventh.carrier->data_watts==watts&&
              std::abs(seventh.carrier->helper_watts/watts-std::pow(10.,1.3))<1.e-10&&
              std::ranges::none_of(*batch|std::views::take(3),[](const auto& c){return c.carrier.has_value();}),
              "Matrix Run 7 did not use its independent relative Helper budget");
    }
    const auto& seventh=expanded.back();
    check(suite_case_memory(seventh,2,0,0,0)>suite_case_memory(expanded.front(),2,0,0,0),
          "Matrix suite admission omitted carrier source storage");
    const auto replay=simulate_suite_case(seventh,matrix::Compute::cpu,0x15493,
        matrix::UtcTime{1'800'000'000s},[](double,const matrix::Processing&){},{},2);
    check(replay.receive_service&&replay.receive_service->capture_seconds>0&&
          replay.detail.find(" transmitted dwells")!=std::string::npos,
          "Run 7 did not complete a real obstructed FHSS simulation");

    // Use the real transmitter to check how each choice divides power.
    constexpr std::array fixed_watts{.002,.1,4.,40.,1500.};
    constexpr std::array relative_db{3.,13.,16.,17.,26.,42.};
    constexpr std::array aux_db{3.,-3.,-10.};
    for(std::size_t i=1;i<suite_carrier_choices.size();++i) {
        auto test=*hf;
        apply_suite_carrier(test,suite_carrier_choices[i].name);
        check(test.plan.fits&&test.carrier&&test.carrier->data_watts==.001,
              "HF run changed DATA power or lost its carrier");
        const matrix::CarrierWaveform source(test.plan.profile,*test.carrier,0,test.plan.profile.block_samples());
        const auto aux_first=1+fixed_watts.size()+relative_db.size();
        const auto expected=i<aux_first ?
            (i<=fixed_watts.size()?fixed_watts.at(i-1):.001*std::pow(10.,relative_db.at(i-1-fixed_watts.size())/10.))-.001 :
            .001*std::pow(10.,aux_db.at(i-aux_first)/10.);
        check((source.pilot_watts()>0)==(i<aux_first)&&test.plan.search.track_helper==(i<aux_first)&&
              std::abs(source.auxiliary_watts()+source.pilot_watts()-expected)<expected*1.e-10,
              "Matrix run did not use the selected Helper budget or Aux-only power");
    }

    const std::array hf_baseline{*hf};
    carriers[0]="Helper Carrier 100mW";
    carriers[1]="None";
    carriers[6]="None";
    const auto custom=expand_suite_runs(hf_baseline,default_wrong_key_overlap_choices,runs,carriers);
    check(custom.size()==7&&custom[0].carrier&&custom[0].plan.search.track_helper&&
          custom[0].carrier->helper_watts==.1&&custom[0].overlap_db==-20.&&
          !custom[1].carrier&&custom[1].overlap_db==-3.&&!custom[6].carrier&&
          !custom[6].plan.search.track_helper&&custom[6].fhss.channels.enabled()&&
          custom[2].carrier&&custom[3].carrier&&!custom[3].plan.search.track_helper&&
          !hf->carrier&&!hf->plan.search.track_helper,
          "Suite carrier selection leaked between runs or changed the cached plan");
    const auto& aux=custom[2];
    const matrix::CarrierWaveform beacon(aux.plan.profile,*aux.carrier,0,aux.plan.profile.block_samples());
    check(beacon.pilot_watts()==0.&&std::abs(beacon.auxiliary_watts()-.0001)<1.e-12,
          "Suite Aux only -10dB did not retain DATA and suppress pilots");
    auto insufficient=planned.front();
    apply_suite_carrier(insufficient,"Helper Carrier 1.5kW");
    check(!insufficient.plan.fits&&!insufficient.carrier&&
          insufficient.plan.limit.find("must exceed")!=std::string::npos,
          "A Helper budget equal to DATA silently ran without pilots");
    auto unavailable=*sub9;
    apply_suite_carrier(unavailable,"Aux only +3dB");
    check(!unavailable.plan.fits&&!unavailable.carrier,"Sub9 admitted an unavailable Auxiliary waveform");
}

void matrix_suite_interference_runs() {
    using namespace matrix_ui;
    const auto planned=plan_suite_case(SpreadTestSuite::hf_mediocre,"none","HF",{});
    check(planned&&planned->plan.fits,"Interference suite baseline was not admitted");
    const std::array baseline{*planned};
    constexpr std::array<std::string_view,3> skip_overlaps{"skip","skip","skip"};
    const auto defaults=expand_suite_runs(baseline,skip_overlaps,{},
        default_suite_carriers,{},default_suite_interference);
    check(defaults.empty(),"Default interference suite unexpectedly added work");
    check(suite_interference_family_choices.front()=="mixed"&&
          suite_interference_from_choice("20dB",9)->kind==matrix::InterferenceKind::mixed,
          "Run 9 interference family must default to Mixed");
    constexpr std::array expected_kinds{matrix::InterferenceKind::mixed,matrix::InterferenceKind::whistle,
        matrix::InterferenceKind::am_harmonics,matrix::InterferenceKind::comb,
        matrix::InterferenceKind::lightning,matrix::InterferenceKind::ignition};
    for(std::size_t family_index=0;family_index<suite_interference_family_choices.size();++family_index) {
        const auto family=suite_interference_family_choices[family_index];
        for(const auto& choice:suite_interference_choices) {
            const SuiteInterferenceRuns configured{std::string(choice),std::string(choice)};
            const auto expanded=expand_suite_runs(baseline,skip_overlaps,{},
                default_suite_carriers,{},configured,family);
            if(choice=="skip") {
                check(expanded.empty(),"Skipped Matrix interference runs added work");
                continue;
            }
            check(expanded.size()==2,"Matrix carrier and selected interference runs were not both planned");
            for(std::size_t i=0;i<expanded.size();++i) {
                const auto& test=expanded[i];
                check(test.run==8+i&&test.interference.has_value()&&
                      test.interference->kind==(i?expected_kinds[family_index]:matrix::InterferenceKind::carriers)&&
                      test.interference->power_db==double(std::stoi(std::string(choice.substr(0,choice.size()-2))))&&
                      !test.fhss.channels.enabled()&&!test.carrier&&!test.overlap_db,
                      "Matrix interference run changed its strength, family, or unrelated run options");
            }
        }
    }
    auto malformed=default_suite_interference;
    malformed[0]="11dB";
    bool rejected=false;
    try {static_cast<void>(expand_suite_runs(baseline,skip_overlaps,{},
        default_suite_carriers,{},malformed));} catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"Unknown Matrix interference strength accepted");
    rejected=false;
    try {static_cast<void>(suite_interference_from_choice("20dB",9,"bogus"));}
    catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"Unknown Matrix interference family accepted");
    rejected=false;
    try {static_cast<void>(suite_interference_from_choice("20dB",10));}
    catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"Out-of-range Matrix interference run accepted");
}

void matrix_false_admission_suites() {
    using F=ui::Field;
    using C=ui::Command;
    using namespace matrix_ui;
    using namespace std::chrono_literals;
    constexpr auto page=ui::Page::matrix_test_suite;
    const auto cases=plan_false_admission_suite(SpreadTestSuite::all);
    check(cases.size()==34,"Matrix did not plan two false admission cases for all 17 presets");
    check(suite_ssb_filter_from_id("off")==matrix::SsbFilter::off&&
          suite_ssb_filter_from_id("wide-sharp-3000")==matrix::SsbFilter::wide_sharp_3000&&
          suite_ssb_filter_from_id("sharp-2400")==matrix::SsbFilter::sharp_2400&&
          suite_ssb_filter_from_id("wide-soft-3000")==matrix::SsbFilter::wide_soft_3000&&
          suite_ssb_filter_from_id("soft-2400")==matrix::SsbFilter::soft_2400,
          "Matrix suite SSB filter choices did not map to their radio shapes");
    for(const auto& test:cases) {
        const bool bypass=test.suite==SpreadTestSuite::acoustic||is_sub9_spread_test_suite(test.suite);
        check(test.ssb_filter==matrix::SsbFilter::soft_2400,
              "Matrix False Admissions did not inherit the IC-7100 Soft 2.4 kHz suite default");
        check(suite_uses_ssb_filter(test)==!bypass,
              "Matrix False Admissions applied the SSB filter to a non-radio path or bypassed a radio path");
    }
    check(suite_uses_ssb_filter(cases.front())&&is_hf_spread_test_suite(cases.front().suite),
          "Matrix False Admissions did not apply the SSB filter to HF");
    for(std::size_t i=0;i<spread_test_suites.size();++i) {
        const auto& background=cases[2*i];
        const auto& wrong_key=cases[2*i+1];
        check(background.suite==spread_test_suites[i]&&wrong_key.suite==background.suite&&
            background.admission_test==AdmissionTest::background&&wrong_key.admission_test==AdmissionTest::wrong_key&&
            background.spread_id=="none"&&wrong_key.spread_id=="none"&&background.plan.fits&&wrong_key.plan.fits&&
            background.plan.simulation_channel==matrix::Channel::flat&&wrong_key.path_loss_db==background.path_loss_db,
            "False Admissions selected an unsupported or unequal no-spread plan");
        const auto word_seconds=background.plan.word_seconds;
        const auto duration=false_admission_duration(background.plan.profile);
        check(std::abs(duration-std::max(1200.,5.*word_seconds))<1.e-6&&
            duration==false_admission_duration(wrong_key.plan.profile),
            "False Admissions must test each stimulus for 20 minutes or five DATA intervals, whichever is longer");
        check(!suite_restart_lanes(background,54),"Background work claimed a wrong-key restart lease");
        if (wrong_key.suite==SpreadTestSuite::eme_ic7100_if || wrong_key.suite==SpreadTestSuite::eme_ic_lead_in) {
            check(suite_restart_lanes(wrong_key,54)==6 && suite_restart_lanes(wrong_key,8)==4,
                  "Wide wrong-key search lost UTC parallelism or crowded out other cases");
        }
    }
    check(std::ranges::any_of(cases,[](const auto& test) {
            return test.suite==SpreadTestSuite::eme_cb_lead_in&&test.plan.requires_automatic_tuning;
        }),"False Admissions lost EME Mediocre automatic tuning");

    std::array<SuiteCase,2> ranking{};
    ranking[1].plan.profile={.copies=1,.waveform=matrix::Waveform::fast_62};
    for(auto& test:ranking) {
        auto& plan=test.plan;
        plan.fits=true;
        plan.word_seconds=plan.profile.mean_word_seconds();
        plan.estimated_receiver_work=plan.profile.waveform==matrix::Waveform::fast_62?2.:1.;
    }
    check(suite_lane_targets(ranking,5,2)==std::vector<unsigned>{3,2},
        "Single-word cases did not give the spare lane to the more expensive long word");
    for(auto& test:ranking)test.admission_test=AdmissionTest::background;
    check(suite_lane_targets(ranking,5,2)==std::vector<unsigned>{2,3},
        "False Admissions did not give the spare lane to the more expensive full capture");

    Application app({.simulation_only=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select(F::matrix_compute,"cpu");
    app.toggle(F::developer_mode,true);
    app.select_page(page);
    const auto& run_all=matrix_page_action(C::matrix_run_false_all_suites,page);
    const auto& run_acoustic=matrix_page_action(C::matrix_run_false_acoustic,page);
    const auto& cancel=matrix_page_action(C::matrix_cancel_suite,page);
    const auto& ssb_filter=matrix_page_control(F::matrix_suite_ssb_filter,page);
    const std::array<const ui::Control*,3> overlap_controls{
        &matrix_page_control(F::matrix_suite_overlap_1,page),
        &matrix_page_control(F::matrix_suite_overlap_2,page),
        &matrix_page_control(F::matrix_suite_overlap_3,page)};
    const auto& controls=ui::console_screen();
    const auto frame=std::ranges::find(controls,ui::Slot::matrix_false_suite_frame,&ui::Control::slot);
    check(frame!=controls.end(),"Matrix omitted the False Admissions box");
    const auto sizing=app.window_sizing();
    const auto box=app.control_layout(*frame,sizing.min_width,sizing.min_height,controls);
    check(box.border,"Matrix False Admissions panel has no border");
    for(const auto* control:overlap_controls) {
        const auto layout=app.control_layout(*control,sizing.min_width,sizing.min_height,controls);
        check(app.control(*control).visible&&app.control(*control).enabled&&layout.has_label&&
              layout.label.y>=box.frame.y+box.frame.h,
              "Matrix overlap selector is unavailable or obscures the False Admissions box");
    }
    app.select(F::matrix_suite_overlap_1,"+3dB");
    app.select(F::matrix_suite_overlap_2,"-10dB");
    app.select(F::matrix_suite_overlap_3,"-20dB");
    app.select(F::matrix_suite_carrier_1,"Aux only -10dB");
    app.select(F::matrix_suite_carrier_7,"Helper Carrier +42dB");
    check(app.control(ssb_filter).visible&&app.control(ssb_filter).enabled&&
          app.field(F::matrix_suite_ssb_filter).selected=="soft-2400",
          "Matrix Test Suites did not default to IC-7100 Soft 2.4 kHz");
    // Even with nondefault regular-run settings, False Admissions still
    // schedules exactly its background and wrong-key captures.
    for(std::size_t i=0;i<matrix_suite_fhss_fields.size();++i) {
        app.select(matrix_suite_fhss_fields[i],i==0?"skip":"fake-eu");
        app.select(matrix_suite_dwell_fields[i],"40");
        app.select(matrix_suite_loss_fields[i],"99");
    }
    for(auto command=static_cast<int>(C::matrix_run_false_hf);
        command<=static_cast<int>(C::matrix_run_false_all_suites);++command) {
        const auto& action=matrix_page_action(static_cast<C>(command),page);
        const auto bounds=app.control_layout(action,sizing.min_width,sizing.min_height,controls).frame;
        check(app.control(action).enabled&&bounds.w>0&&bounds.h>0&&
            bounds.x>box.frame.x&&bounds.y>box.frame.y&&
            bounds.x+bounds.w<box.frame.x+box.frame.w&&bounds.y+bounds.h<box.frame.y+box.frame.h,
            "Matrix False Admissions preset does not fit inside its panel");
    }
    const auto poll=[&](const auto& predicate) {
        const auto deadline=std::chrono::steady_clock::now()+15s;
        while(!predicate()&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        return predicate();
    };
    app.activate(run_acoustic);
    const auto started=poll([&] {
        const auto& log=app.field(F::matrix_suite_results).text;
        return log.starts_with("False Admissions")&&log.find("15 min compute limit after 2 intervals")!=std::string::npos&&
            log.find("Background noise · Target 1200 s")!=std::string::npos&&
            log.find("Wrong-key transmission · Target 1200 s")!=std::string::npos&&
            log.find(" · Running")!=std::string::npos&&log.find(" s searched")!=std::string::npos&&
            app.field(F::matrix_suite_status).text.find("% of round")!=std::string::npos;
    });
    if(!started)throw std::runtime_error("Matrix False Admissions did not show Acoustic search progress. "+
        app.field(F::matrix_suite_status).text+"\n"+app.field(F::matrix_suite_results).text);
    check(app.field(F::matrix_suite_results).text.find("Run 1 · wrong key")==std::string::npos&&
          app.field(F::matrix_suite_results).text.find("Run 2 · wrong key")==std::string::npos&&
          app.field(F::matrix_suite_results).text.find("Run 3 · wrong key")==std::string::npos,
          "False Admissions applied the regular-suite wrong-key overlap selectors");
    check(app.field(F::matrix_suite_results).text.find("FHSS loss")==std::string::npos&&
          app.field(F::matrix_suite_results).text.find("Run 4 ·")==std::string::npos&&
          app.field(F::matrix_suite_results).text.find("Run 5 ·")==std::string::npos&&
          app.field(F::matrix_suite_results).text.find("Run 6 ·")==std::string::npos&&
          app.field(F::matrix_suite_results).text.find("Run 7 ·")==std::string::npos&&
          app.field(F::matrix_suite_results).text.find("Helper Carrier")==std::string::npos&&
          app.field(F::matrix_suite_results).text.find("Aux only")==std::string::npos,
          "False Admissions applied the regular-suite FHSS or carrier settings");
    check(!app.control(run_all).enabled&&app.control(cancel).enabled,
        "Matrix False Admissions did not interlock suite actions");
    check(app.field(F::matrix_suite_results).text.find("SSB filter n/a")!=std::string::npos&&
          !app.control(ssb_filter).enabled,"Acoustic False Admissions applied or unlocked the SSB filter");
    app.select(F::matrix_suite_ssb_filter,"wide-sharp-3000");
    check(app.field(F::matrix_suite_ssb_filter).selected=="soft-2400",
          "Matrix False Admissions allowed changing the SSB filter");
    for(const auto field:matrix_suite_carrier_fields)
        check(!app.control(matrix_page_control(field,page)).enabled,"Active suite allowed carrier changes");
    for(std::size_t i=0;i<matrix_suite_fhss_fields.size();++i)
        check(!app.control(matrix_page_control(matrix_suite_fhss_fields[i],page)).enabled&&
              !app.control(matrix_page_control(matrix_suite_dwell_fields[i],page)).enabled&&
              !app.control(matrix_page_control(matrix_suite_loss_fields[i],page)).enabled,
              "Matrix False Admissions allowed changing active suite settings");
    app.activate(cancel);
    check(poll([&] {return app.control(run_all).enabled&&!app.control(cancel).enabled;}),
        "Matrix False Admissions did not cancel and restore its actions");
    check(app.control(ssb_filter).enabled&&app.field(F::matrix_suite_ssb_filter).selected=="soft-2400",
          "Matrix False Admissions cancellation lost the SSB selection");
    check(app.field(F::matrix_suite_results).text.find(" · Queued")==std::string::npos,
        "Matrix False Admissions cancellation left work queued");
}

void matrix_test_suite_runs_the_accepted_spread_plans() {
    using F=ui::Field;
    using C=ui::Command;
    using Suite=matrix_ui::SpreadTestSuite;
    using namespace std::chrono_literals;
    constexpr auto page=ui::Page::matrix_test_suite;
    const auto check_last_tab=[&](const Application& app, bool expect_transmission) {
        const auto sizing=app.window_sizing();
        const auto tabs=app.tab_layout(sizing.min_width,sizing.min_height);
        const auto last=std::find_if(tabs.rbegin(),tabs.rend(),[](const auto& tab){return tab.visible;});
        check(last!=tabs.rend()&&last->page==page&&last->frame.x+last->frame.w<=sizing.min_width,
              "Test Suites is not the last visible Matrix tab");
        check(std::ranges::all_of(tabs,[&](const auto& tab) {
                  return !tab.visible||tab.page==page||tab.frame.x+tab.frame.w<=last->frame.x;
              }),"Test Suites is not at the right end of the Matrix tab row");
        check(std::ranges::any_of(tabs,[](const auto& tab) {
                  return tab.page==ui::Page::matrix_transmission&&tab.visible;
              })==expect_transmission,"Matrix test fixture did not cover the intended transmission-tab layout");
    };
    {
        Application desktop({});
        desktop.select(F::fast_mode,"matrix");
        check(!tab_visible(desktop,page)&&!tab_visible(desktop,ui::Page::matrix_transmission),
              "Matrix advanced tabs were visible before enabling Developer mode");
        desktop.toggle(F::developer_mode,true);
        check_last_tab(desktop,true);
    }

    Application app({.simulation_only=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select(F::matrix_compute,"cpu");
    app.edit(F::matrix_message_bits,"1010100101");
    app.select(F::matrix_quiet_slots,"2");
    const std::array overlap_fields{F::matrix_suite_overlap_1,F::matrix_suite_overlap_2,F::matrix_suite_overlap_3};
    constexpr std::array<std::string_view,6> overlap_options{"skip","no overlap","+3dB","-3dB","-10dB","-20dB"};
    for(const auto field:overlap_fields) {
        const auto& state=app.field(field);
        check(state.options.size()==overlap_options.size()&&
              std::ranges::equal(state.options,overlap_options,{},&ui::Option::id),
              "Matrix wrong-key overlap dropdown has the wrong options or order");
    }
    check(app.field(overlap_fields[0]).selected=="-20dB"&&app.field(overlap_fields[1]).selected=="-3dB"&&
          app.field(overlap_fields[2]).selected=="no overlap",
          "Matrix wrong-key overlap defaults changed");
    const auto tab_is_visible=[&] {
        return std::ranges::any_of(app.tab_layout(1100,760),[](const auto& tab) {return tab.page==page&&tab.visible;});
    };
    check(!tab_is_visible(),"Matrix Test Suites was visible before enabling Developer mode");
    app.toggle(F::developer_mode,true);
    check_last_tab(app,false);
    app.select_page(page);
    const auto& run_hf=matrix_page_action(C::matrix_run_hf_suite,page);
    const auto& run_gpsdo=matrix_page_action(C::matrix_run_suite,page);
    const auto& run_mediocre=matrix_page_action(C::matrix_run_hf_mediocre_suite,page);
    const auto& run_clock=matrix_page_action(C::matrix_run_clock_suite,page);
    const auto& run_crystal=matrix_page_action(C::matrix_run_hf_crystal_suite,page);
    const auto& run_hf_all=matrix_page_action(C::matrix_run_hf_all_suites,page);
    const auto& run_sub9_all=matrix_page_action(C::matrix_run_sub9_all_suites,page);
    const auto& run_tcxo=matrix_page_action(C::matrix_run_sub9_tcxo_suite,page);
    const auto& run_ocxo=matrix_page_action(C::matrix_run_sub9_ocxo_suite,page);
    const auto& run_eme=matrix_page_action(C::matrix_run_eme_ocxo_suite,page);
    const auto& run_eme_xo=matrix_page_action(C::matrix_run_eme_xo_suite,page);
    const auto& run_eme_ic7100=matrix_page_action(C::matrix_run_eme_ic7100_if_suite,page);
    const auto& run_eme_cb=matrix_page_action(C::matrix_run_eme_cb_lead_in_suite,page);
    const auto& run_eme_ic_lead=matrix_page_action(C::matrix_run_eme_ic_lead_in_suite,page);
    const auto& run_eme_all=matrix_page_action(C::matrix_run_eme_all_suites,page);
    const auto& run_acoustic=matrix_page_action(C::matrix_run_acoustic_suite,page);
    const auto& run_acoustic_all=matrix_page_action(C::matrix_run_acoustic_all_suites,page);
    const auto& run_vhf_uhf_all=matrix_page_action(C::matrix_run_vhf_uhf_all_suites,page);
    const auto& run_all=matrix_page_action(C::matrix_run_all_suites,page);
    const auto& cancel=matrix_page_action(C::matrix_cancel_suite,page);
    const auto& status=matrix_page_control(F::matrix_suite_status,page);
    const auto& results=matrix_page_control(F::matrix_suite_results,page);
    const std::array<const ui::Control*,3> overlap_controls{
        &matrix_page_control(F::matrix_suite_overlap_1,page),
        &matrix_page_control(F::matrix_suite_overlap_2,page),
        &matrix_page_control(F::matrix_suite_overlap_3,page)};
    std::array<const ui::Control*,3*matrix_suite_fhss_fields.size()> fhss_controls{};
    for(std::size_t i=0;i<matrix_suite_fhss_fields.size();++i) {
        fhss_controls[3*i]=&matrix_page_control(matrix_suite_fhss_fields[i],page);
        fhss_controls[3*i+1]=&matrix_page_control(matrix_suite_dwell_fields[i],page);
        fhss_controls[3*i+2]=&matrix_page_control(matrix_suite_loss_fields[i],page);
    }
    const auto fhss_controls_enabled=[&](bool enabled) {
        return std::ranges::all_of(fhss_controls,[&](const auto* control) {
            return app.control(*control).enabled==enabled;
        });
    };
    const auto& cpu_activity=matrix_page_bitmap(ui::Bitmap::matrix_suite_cpu_activity,page);
    const auto& gpu_activity=matrix_page_bitmap(ui::Bitmap::matrix_suite_gpu_activity,page);
    const auto& console_cpu_activity=matrix_bitmap(ui::Bitmap::matrix_cpu_activity);
    struct SuiteFixture {
        Suite suite;
        std::string_view heading, button, baseband, rf;
        const ui::Control* action;
    };
    const std::array suites{
        SuiteFixture{Suite::hf,"HF IC-7100","HF IC-7100 All Spreads","crystal","ic-7100",&run_hf},
        SuiteFixture{Suite::hf_gpsdo,"HF GPSDO","HF GPSDO - All Spreads","gpsdo-xo","baseband-clock",&run_gpsdo},
        SuiteFixture{Suite::hf_mediocre,"HF Mediocre","HF Mediocre - All Spreads","crystal","cb-ssb",&run_mediocre},
        SuiteFixture{Suite::hf_crystal,"HF Free-Running Crystal","HF Free-Running Crystal - All Spreads","crystal","crystal",
                     &run_crystal},
    };
    struct VhfUhfFixture {
        Suite suite;
        C command;
        std::string_view button, baseband, rf;
        double shift_hz;
    };
    constexpr std::array vhf_uhf_suites{
        VhfUhfFixture{Suite::vhf_cb,C::matrix_run_vhf_cb_suite,"VHF Mediocre All-Spreads","crystal","cb-ssb",144e6},
        VhfUhfFixture{Suite::vhf_ic,C::matrix_run_vhf_ic_suite,"VHF IC-7100 All-Spreads","crystal","ic-7100",144e6},
        VhfUhfFixture{Suite::vhf_gpsdo,C::matrix_run_vhf_gpsdo_suite,"VHF GPSDO All-Spreads","gpsdo-xo","baseband-clock",144e6},
        VhfUhfFixture{Suite::uhf_ic,C::matrix_run_uhf_ic_suite,"UHF IC-7100 All-Spreads","crystal","ic-7100",450e6},
        VhfUhfFixture{Suite::uhf_gpsdo,C::matrix_run_uhf_gpsdo_suite,"UHF GPSDO All-Spreads","gpsdo-xo","baseband-clock",450e6},
    };
    const auto runs_enabled=[&](bool enabled) {
        return std::ranges::all_of(std::array{&run_all,&run_hf_all,&run_sub9_all,&run_tcxo,&run_ocxo,&run_eme,
                                               &run_eme_xo,&run_eme_ic7100,&run_eme_cb,&run_eme_ic_lead,
                                               &run_eme_all,&run_acoustic,&run_acoustic_all,&run_vhf_uhf_all},
            [&](const auto* action) {return app.control(*action).enabled==enabled;})&&
            std::ranges::all_of(suites,[&](const auto& suite) {
                return app.control(*suite.action).enabled==enabled;
            })&&app.control(run_clock).enabled==enabled&&std::ranges::all_of(vhf_uhf_suites,[&](const auto& suite) {
                return app.control(matrix_page_action(suite.command,page)).enabled==enabled;
            });
    };
    const auto overlap_controls_enabled=[&](bool enabled) {
        return std::ranges::all_of(overlap_controls,[&](const auto* control) {
            return app.control(*control).enabled==enabled;
        });
    };
    check(app.page()==page&&app.control(status).visible&&app.control(results).visible&&results.read_only&&
          results.multiline&&results.scrollable&&runs_enabled(true)&&!app.control(cancel).enabled&&
          app.field(F::matrix_suite_status).text.starts_with("Ready"),
          "Matrix Test Suites did not show idle run actions and scrollable results");
    for(unsigned i=0;i<overlap_controls.size();++i)
        check(overlap_controls[i]->kind==ui::Kind::choice&&app.control(*overlap_controls[i]).visible&&
              app.control(*overlap_controls[i]).enabled&&app.control(*overlap_controls[i]).label==
                  "Run "+std::to_string(i+1)+" wrong-key overlap",
              "Matrix omitted or mislabeled an editable run-specific overlap selector");
    for(std::size_t i=0;i<matrix_suite_carrier_fields.size();++i) {
        const auto field=matrix_suite_carrier_fields[i];
        const auto& item=matrix_page_control(field,page);
        const auto& state=app.field(field);
        check(item.kind==ui::Kind::choice&&app.control(item).enabled&&app.control(item).visible&&
              app.control(item).label=="Run "+std::to_string(i+1)+" carrier"&&
              state.selected==(i==6?"Helper Carrier +13dB":"None")&&state.options.size()==15&&
              std::ranges::equal(state.options,matrix_ui::suite_carrier_choices,{},
                  &ui::Option::id,&matrix_ui::SuiteCarrierChoice::name),
              "Matrix omitted a run-specific carrier choice or changed its default");
    }
    const std::array<std::string_view,4> default_dwells{"0.4","20","40","0.4"};
    const std::array<std::string_view,4> fhss_options{"skip","fake-fcc","fake-eu","fake-list"};
    const std::array<std::string_view,8> dwell_options{"auto","0.4","1","2","4","10","20","40"};
    const std::array<std::string_view,13> loss_options{"1","5","10","20","30","40","50","60","70","80","90","95","99"};
    for(std::size_t i=0;i<matrix_suite_fhss_fields.size();++i) {
        const auto prefix="Run "+std::to_string(i+4)+" FHSS";
        const auto& mode=app.field(matrix_suite_fhss_fields[i]);
        const auto& dwell=app.field(matrix_suite_dwell_fields[i]);
        const auto& loss=app.field(matrix_suite_loss_fields[i]);
        check(app.control(*fhss_controls[3*i]).label==prefix&&
              app.control(*fhss_controls[3*i+1]).label==prefix+" dwell"&&
              app.control(*fhss_controls[3*i+2]).label==prefix+" loss"&&
              mode.selected=="fake-fcc"&&dwell.selected==default_dwells[i]&&loss.selected=="30"&&
              std::ranges::equal(mode.options,fhss_options,{},&ui::Option::id)&&
              std::ranges::equal(dwell.options,dwell_options,{},&ui::Option::id)&&
              std::ranges::equal(loss.options,loss_options,{},&ui::Option::id),
              "Matrix omitted a run-specific FHSS choice or changed its defaults");
    }
    {
        // Exercise the default FHSS settings on the short Acoustic case,
        // then cancel before the rest of the suite tests.
        app.select(F::matrix_suite_carrier_2,"Aux only -10dB");
        app.activate(run_acoustic);
        const auto deadline=std::chrono::steady_clock::now()+15s;
        const auto& log=app.field(F::matrix_suite_results).text;
        while(log.find("Run 7 · Fake: FCC · 0.4 s dwell · 30% FHSS loss · Helper Carrier +13dB · ")==std::string::npos&&
              std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        check(log.find("Run 4 · Fake: FCC · 0.4 s dwell · 30% FHSS loss · ")!=std::string::npos&&
              log.find("Run 5 · Fake: FCC · 20 s dwell · 30% FHSS loss · ")!=std::string::npos&&
              log.find("Run 6 · Fake: FCC · 40 s dwell · 30% FHSS loss · ")!=std::string::npos&&
              log.find("Run 7 · Fake: FCC · 0.4 s dwell · 30% FHSS loss · Helper Carrier +13dB · ")!=std::string::npos&&
              log.find("Run 2 · wrong key -3dB · Aux only -10dB · ")!=std::string::npos&&
              fhss_controls_enabled(false)&&app.control(cancel).enabled,
              "Matrix did not queue and lock the four FHSS runs with independent carrier settings");
        app.select(matrix_suite_fhss_fields[0],"skip");
        app.select(matrix_suite_dwell_fields[1],"1");
        app.select(matrix_suite_loss_fields[2],"99");
        app.select(F::matrix_suite_carrier_7,"None");
        check(app.field(matrix_suite_fhss_fields[0]).selected=="fake-fcc"&&
              app.field(F::matrix_suite_carrier_7).selected=="Helper Carrier +13dB"&&
              app.field(matrix_suite_dwell_fields[1]).selected=="20"&&
              app.field(matrix_suite_loss_fields[2]).selected=="30",
              "An active Matrix suite accepted a change to its FHSS snapshot");
        app.activate(cancel);
        // Cancel disables itself when a stop is requested. The controls
        // unlock after the worker has finished and its report is published.
        const auto cancel_deadline=std::chrono::steady_clock::now()+15s;
        while(!fhss_controls_enabled(true)&&std::chrono::steady_clock::now()<cancel_deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        check(!app.control(cancel).enabled&&fhss_controls_enabled(true)&&
              app.field(F::matrix_suite_results).text.find("Cancelled")!=std::string::npos&&
              app.field(F::matrix_suite_results).text.find("Queued")==std::string::npos,
              "Cancelling Matrix FHSS runs left controls locked or work queued");
        for(const auto field:matrix_suite_fhss_fields)app.select(field,"skip");
        app.select(F::matrix_suite_carrier_2,"None");
    }
    app.select(overlap_fields[0],"skip");
    app.select(overlap_fields[1],"skip");
    app.select(overlap_fields[2],"no overlap");
    check(app.control(run_all).visible&&app.control(run_all).label=="All Test Suites"&&
          std::string_view(run_all.help).find("False Admissions runs separately")!=std::string_view::npos&&
          app.control(run_hf_all).visible&&app.control(run_hf_all).label=="HF - All Test Suites"&&
          app.control(run_clock).visible&&app.control(run_clock).label=="HF Mediocre - All Spreads (clock sync)"&&
          app.control(run_eme).visible&&app.control(run_eme).label=="EME GPSDO OCXO - Focused"&&
          app.control(run_eme_xo).visible&&app.control(run_eme_xo).label=="EME GPSDO hobbyist XO - Focused"&&
          app.control(run_eme_ic7100).visible&&app.control(run_eme_ic7100).label=="EME Wide IF"&&
          app.control(run_eme_cb).visible&&app.control(run_eme_cb).label=="EME Mediocre Lead-in"&&
          app.control(run_eme_ic_lead).visible&&app.control(run_eme_ic_lead).label=="EME IC-7100 Lead-in"&&
          app.control(run_eme_all).visible&&app.control(run_eme_all).label=="EME - All Test Suites"&&
          app.control(run_acoustic).visible&&app.control(run_acoustic).label=="Acoustic - All Spreads"&&
          app.control(run_acoustic_all).visible&&app.control(run_acoustic_all).label=="Acoustic - All Test Suites"&&
          std::ranges::all_of(suites,[&](const auto& suite) {
        const auto action=app.control(*suite.action);
        return action.visible&&action.label==suite.button&&matrix_ui::spread_test_suite_name(suite.suite)==suite.heading;
    }),"Matrix suite action labels did not identify the individual HF runs and aggregate runs");
    const auto sizing=app.window_sizing();
    const auto& controls=ui::console_screen();
    check(std::ranges::none_of(controls,[&](const ui::Control& item) {
        return item.page==page&&item.kind==ui::Kind::action&&app.control(item).label=="UHF Mediocre All-Spreads";
    }),"Matrix still exposes the unsupported UHF Mediocre action");
    const auto frame=std::ranges::find_if(controls,[&](const auto& item) {
        return item.page==page&&ui::panel_frame(item)&&item.slot==ui::Slot::matrix_hf_suite_frame;
    });
    check(frame!=controls.end()&&app.control(*frame).visible,"Matrix Test Suites did not expose the boxed HF group");
    const auto layout_of=[&](const ui::Control& item) {
        return app.control_layout(item,sizing.min_width,sizing.min_height,controls);
    };
    const auto overlap_layout0=layout_of(*overlap_controls[0]).frame;
    const auto overlap_layout1=layout_of(*overlap_controls[1]).frame;
    const auto overlap_layout2=layout_of(*overlap_controls[2]).frame;
    constexpr std::array<std::array<ui::Field,3>,4> fhss_fields{{
        {F::matrix_suite_fhss_4,F::matrix_suite_dwell_4,F::matrix_suite_loss_4},
        {F::matrix_suite_fhss_5,F::matrix_suite_dwell_5,F::matrix_suite_loss_5},
        {F::matrix_suite_fhss_6,F::matrix_suite_dwell_6,F::matrix_suite_loss_6},
        {F::matrix_suite_fhss_7,F::matrix_suite_dwell_7,F::matrix_suite_loss_7}}};
    constexpr std::array<std::string_view,3> fhss_labels{" FHSS"," FHSS dwell"," FHSS loss"};
    const auto viewport=ui::matrix_page_rect(sizing.min_width,sizing.min_height);
    int previous_row_bottom=overlap_layout2.y+overlap_layout2.h;
    for(std::size_t run=0;run<fhss_fields.size();++run) {
        int previous_right=viewport.x;
        int row_bottom=0;
        for(std::size_t column=0;column<fhss_fields[run].size();++column) {
            const auto& item=matrix_page_control(fhss_fields[run][column],page);
            const auto bounds=layout_of(item).frame;
            const auto label="Run "+std::to_string(run+4)+std::string(fhss_labels[column]);
            check(item.kind==ui::Kind::choice&&app.control(item).visible&&app.control(item).label==label&&
                  bounds.w>=200&&bounds.h>0&&bounds.x>=previous_right&&
                  bounds.x+bounds.w<=viewport.x+viewport.w-ui::page_scrollbar_width&&
                  bounds.y-ui::label_height>=previous_row_bottom,
                  "Matrix suite FHSS selectors lack visible labels or space in the scrollable page");
            previous_right=bounds.x+bounds.w;
            row_bottom=std::max(row_bottom,bounds.y+bounds.h);
        }
        previous_row_bottom=row_bottom;
    }
    check(layout_of(run_all).frame.y>=previous_row_bottom&&layout_of(results).frame.h>=160&&
          layout_of(results).frame.y+layout_of(results).frame.h>viewport.y+viewport.h,
          "Matrix suite toolbar or results did not extend into the scrollable content");
    check(overlap_layout0.w>0&&overlap_layout0.h>0&&overlap_layout1.w>0&&overlap_layout1.h>0&&
          overlap_layout2.w>0&&overlap_layout2.h>0&&overlap_layout0.y==overlap_layout1.y&&
          overlap_layout1.y==overlap_layout2.y&&overlap_layout0.x<overlap_layout1.x&&
          overlap_layout1.x<overlap_layout2.x&&overlap_layout2.x+overlap_layout2.w<=sizing.min_width&&
          layout_of(run_all).frame.y>=overlap_layout0.y+overlap_layout0.h,
          "Matrix overlap selectors do not fit together above the test-suite toolbar");
    const auto panel=layout_of(*frame);
    const auto in_panel=[&](const ui::Control& item) {
        const auto bounds=layout_of(item).frame;
        return panel.frame.x<bounds.x&&panel.frame.y<bounds.y&&
               bounds.x+bounds.w<panel.frame.x+panel.frame.w&&bounds.y+bounds.h<panel.frame.y+panel.frame.h;
    };
    for(const auto label:{"HF Test Suites","1 mW TX · −174 dBm/Hz noise · 3 dB reserve · 30 MHz shift · Auto waveform · Up to 210 dB path loss"}) {
        const auto item=std::ranges::find_if(controls,[&](const auto& entry) {
            return entry.page==page&&entry.kind==ui::Kind::label&&app.control(entry).label==label;
        });
        check(item!=controls.end()&&app.control(*item).visible&&in_panel(*item),
              "HF title or link configuration was missing from the boxed group");
    }
    const auto stress_frame=std::ranges::find_if(controls,[](const auto& item) {
        return item.page==page&&ui::panel_frame(item)&&item.slot==ui::Slot::matrix_clock_suite_frame;
    });
    check(stress_frame!=controls.end()&&app.control(*stress_frame).visible&&layout_of(*stress_frame).border&&
          !in_panel(run_clock)&&layout_of(run_clock).frame.y>layout_of(*stress_frame).frame.y,
          "The Clock sync stress run needs a separate boxed group");
    check(panel.border&&in_panel(run_hf_all)&&
          std::ranges::all_of(suites,[&](const auto& suite) {return in_panel(*suite.action);})&&
          layout_of(run_all).frame.y>=panel.frame.y+panel.frame.h&&
          layout_of(cancel).frame.y>=panel.frame.y+panel.frame.h&&
          layout_of(status).frame.y>=panel.frame.y+panel.frame.h,
          "HF suite controls did not fit in their own group at the minimum window size");
    const auto eme_frame_control=std::ranges::find_if(controls,[](const auto& item) {
        return item.page==page&&ui::panel_frame(item)&&item.slot==ui::Slot::matrix_eme_suite_frame;
    });
    const auto eme_title=std::ranges::find_if(controls,[](const auto& item) {
        return item.page==page&&item.slot==ui::Slot::matrix_eme_suite_title;
    });
    const auto eme_settings=std::ranges::find_if(controls,[](const auto& item) {
        return item.page==page&&item.slot==ui::Slot::matrix_eme_suite_settings;
    });
    check(eme_frame_control!=controls.end()&&eme_title!=controls.end()&&eme_settings!=controls.end()&&
          app.control(*eme_frame_control).visible&&app.control(*eme_title).label=="Earth–Moon–Earth Test Suites"&&
          app.control(*eme_settings).label.find("25 m TX dish · 3 m RX dish")!=std::string::npos&&
          app.control(*eme_settings).label.find("1.5 kW · 186 dB loss · −178 dBm/Hz noise")!=std::string::npos&&
          app.control(*eme_settings).label.find("5.8 GHz shift")!=std::string::npos,
          "Matrix did not box the EME suite with the stated antenna configuration");
    check(std::ranges::none_of(controls,[&](const auto& item) {
              return item.page==page&&item.label=="Load EME in Console";
          }),"The EME suite group retained its redundant Console loader");
    const auto eme_panel=layout_of(*eme_frame_control);
    const auto eme_button_layout=layout_of(run_eme);
    const auto in_eme_panel=[&](const ui::Control& item) {
        const auto bounds=layout_of(item).frame;
        return eme_panel.frame.x<bounds.x&&eme_panel.frame.y<bounds.y&&
            bounds.x+bounds.w<eme_panel.frame.x+eme_panel.frame.w&&
            bounds.y+bounds.h<eme_panel.frame.y+eme_panel.frame.h;
    };
    check(eme_panel.border&&in_eme_panel(run_eme)&&in_eme_panel(run_eme_xo)&&in_eme_panel(run_eme_ic7100)&&
          in_eme_panel(run_eme_cb)&&in_eme_panel(run_eme_ic_lead)&&in_eme_panel(run_eme_all)&&
          layout_of(run_eme_all).frame.y==layout_of(*eme_title).frame.y&&
          eme_button_layout.frame.y>=panel.frame.y+panel.frame.h&&
          layout_of(run_all).frame.y>=eme_panel.frame.y+eme_panel.frame.h,
          "The EME suite group overlaps the earlier groups or global actions");
    const auto acoustic_frame_control=std::ranges::find_if(controls,[](const auto& item) {
        return item.page==page&&ui::panel_frame(item)&&item.slot==ui::Slot::matrix_acoustic_suite_frame;
    });
    const auto acoustic_title=std::ranges::find_if(controls,[](const auto& item) {
        return item.page==page&&item.slot==ui::Slot::matrix_acoustic_suite_title;
    });
    const auto acoustic_settings=std::ranges::find_if(controls,[](const auto& item) {
        return item.page==page&&item.slot==ui::Slot::matrix_acoustic_suite_settings;
    });
    check(acoustic_frame_control!=controls.end()&&acoustic_title!=controls.end()&&
          acoustic_settings!=controls.end()&&app.control(*acoustic_frame_control).visible&&
          app.control(*acoustic_title).label=="Acoustic Test Suites"&&
          app.control(*acoustic_settings).label.find("1 W TX · 4.21 dB loss · −73.5 dBm/Hz noise")!=std::string::npos&&
          app.control(*acoustic_settings).label.find("96 dB sensitivity ceiling")!=std::string::npos,
          "Matrix did not box the acoustic suite with its link settings and 96 dB sensitivity ceiling");
    const auto acoustic_panel=layout_of(*acoustic_frame_control);
    const auto in_acoustic_panel=[&](const ui::Control& item) {
        const auto bounds=layout_of(item).frame;
        return acoustic_panel.frame.x<bounds.x&&acoustic_panel.frame.y<bounds.y&&
            bounds.x+bounds.w<acoustic_panel.frame.x+acoustic_panel.frame.w&&
            bounds.y+bounds.h<acoustic_panel.frame.y+acoustic_panel.frame.h;
    };
    check(acoustic_panel.border&&in_acoustic_panel(run_acoustic)&&in_acoustic_panel(run_acoustic_all)&&
          layout_of(run_acoustic_all).frame.y==layout_of(*acoustic_title).frame.y&&
          acoustic_panel.frame.y>=eme_panel.frame.y+eme_panel.frame.h&&
          layout_of(run_all).frame.y>=acoustic_panel.frame.y+acoustic_panel.frame.h,
          "The acoustic suites do not fit in a separate boxed area after EME");
    const auto vhf_uhf_frame=std::ranges::find_if(controls,[](const auto& item) {
        return item.page==page&&item.slot==ui::Slot::matrix_vhf_uhf_suite_frame&&ui::panel_frame(item);
    });
    const auto vhf_uhf_settings=std::ranges::find_if(controls,[](const auto& item) {
        return item.page==page&&item.slot==ui::Slot::matrix_vhf_uhf_suite_settings;
    });
    check(vhf_uhf_frame!=controls.end()&&app.control(*vhf_uhf_frame).visible&&
          vhf_uhf_settings!=controls.end()&&app.control(*vhf_uhf_settings).visible&&
          app.control(*vhf_uhf_settings).label.find("250 dB")!=std::string::npos,
          "Matrix did not show a boxed VHF and UHF group with its 250 dB ceiling");
    const auto vhf_uhf_panel=layout_of(*vhf_uhf_frame);
    const auto in_vhf_uhf_panel=[&](const ui::Control& item) {
        const auto bounds=layout_of(item).frame;
        const auto& box=vhf_uhf_panel.frame;
        return box.x<bounds.x&&box.y<bounds.y&&bounds.x+bounds.w<box.x+box.w&&bounds.y+bounds.h<box.y+box.h;
    };
    check(vhf_uhf_panel.border&&in_vhf_uhf_panel(*vhf_uhf_settings)&&in_vhf_uhf_panel(run_vhf_uhf_all)&&
          app.control(run_vhf_uhf_all).visible&&app.control(run_vhf_uhf_all).label=="VHF and UHF All Test Suites"&&
          std::ranges::all_of(vhf_uhf_suites,[&](const auto& suite) {
              const auto& action=matrix_page_action(suite.command,page);
              const auto control=app.control(action);
              return control.visible&&control.label==suite.button&&in_vhf_uhf_panel(action);
          })&&layout_of(run_all).frame.y>=vhf_uhf_panel.frame.y+vhf_uhf_panel.frame.h&&
          layout_of(results).frame.h>=80,
          "VHF and UHF actions did not fit in their box above the global toolbar and results");
    const auto cpu_layout=app.control_layout(cpu_activity,sizing.min_width,sizing.min_height,controls);
    const auto gpu_layout=app.control_layout(gpu_activity,sizing.min_width,sizing.min_height,controls);
    check(cpu_layout.widget.y==gpu_layout.widget.y&&cpu_layout.widget.h==gpu_layout.widget.h&&
          cpu_layout.widget.x+cpu_layout.widget.w<=gpu_layout.widget.x&&
          gpu_layout.widget.x+gpu_layout.widget.w<=sizing.min_width&&cpu_layout.frame.y>=panel.frame.y+panel.frame.h,
          "Test Suites compact activity graphs are misaligned or overlap");
    for(const auto [graph,layout]:{std::pair{&cpu_activity,cpu_layout},std::pair{&gpu_activity,gpu_layout}}) {
        check(app.control(*graph).visible&&layout.widget.h>0&&layout.widget.h<=32&&layout.widget.w>0&&
              !layout.has_label,"Test Suites is missing a compact activity graph");
        const auto width=static_cast<unsigned>(layout.widget.w);
        const auto height=static_cast<unsigned>(layout.widget.h);
        BitmapImage pixels(width,height);
        app.bitmap(*graph,width).source.paint(full_bitmap_request(width,height,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){pixels.blit(x,y,block);});
        check(std::ranges::any_of(pixels.pixels(),[](unsigned char pixel){return pixel>32;}),
              "Test Suites activity graph did not paint its indicator");
    }
    const auto cpu_label=[&](const ui::Control& graph) {
        // Compare the CPU label through its first digit, above the trace and
        // before the indication that utilization telemetry is unavailable.
        auto request=full_bitmap_request(120,28,false,true);
        request.damage.width=31;
        request.damage.height=8;
        BitmapImage pixels(request.damage.width,request.damage.height);
        app.bitmap(graph,request.width).source.paint(request,
            [&](unsigned x,unsigned y,PixelBlock block){pixels.blit(x,y,block);});
        return pixels.pixels();
    };
    const auto initial_cpu_label=cpu_label(console_cpu_activity);
    check(cpu_label(cpu_activity)==initial_cpu_label,
          "Fresh Test Suites and idle Console did not begin with equal CPU counts");

    std::stop_source cancelled_plan;
    cancelled_plan.request_stop();
    check(matrix_ui::plan_spread_test_suite(Suite::all,cancelled_plan.get_token()).empty(),
          "Matrix planned spread cases after suite preparation was cancelled");
    const auto all_cases=matrix_ui::plan_spread_test_suite(Suite::all);
    const auto eme_cases=matrix_ui::plan_spread_test_suite(Suite::eme_ocxo);
    const auto eme_xo_cases=matrix_ui::plan_spread_test_suite(Suite::eme_xo);
    const auto eme_all_cases=matrix_ui::plan_spread_test_suite(Suite::eme_all);
    const auto acoustic_cases=matrix_ui::plan_spread_test_suite(Suite::acoustic);
    const auto acoustic_all_cases=matrix_ui::plan_spread_test_suite(Suite::acoustic_all);
    const matrix::Profile geometry{.address_mode=matrix::AddressMode::utc};
    const auto& spreads=app.field(F::matrix_link_spread).options;
    const auto spread_count=spreads.size();
    const auto hf_count=suites.size()*spread_count;
    const auto vhf_uhf_count=vhf_uhf_suites.size()*spread_count;
    constexpr std::size_t fixed_count=13; // Sub9, EME and Acoustic cases.
    constexpr std::array eme_variants{Suite::eme_ocxo,Suite::eme_xo,Suite::eme_ic7100_if,
                                      Suite::eme_cb_lead_in,Suite::eme_ic_lead_in};
    check(spread_count==13&&all_cases.size()==hf_count+fixed_count+vhf_uhf_count&&
          eme_cases.size()==1&&eme_xo_cases.size()==1&&
          acoustic_cases.size()==2&&acoustic_cases[0].spread_id=="none"&&
          acoustic_cases[1].spread_id=="acoustic-worst"&&
          std::ranges::all_of(std::span(all_cases).subspan(hf_count,fixed_count),[](const auto& test) {
              return matrix_ui::is_eme_spread_test_suite(test.suite)||test.suite==Suite::acoustic||
                  (test.plan.profile.sub9()&&matrix_ui::includes_spread_test_suite(Suite::sub9_all,test.suite));
          })&&std::ranges::equal(std::span(all_cases).subspan(hf_count+6,eme_variants.size()),eme_variants,
                                {},&matrix_ui::SuiteCase::suite)&&
          all_cases[hf_count+fixed_count-2].suite==Suite::acoustic&&
          all_cases[hf_count+fixed_count-1].suite==Suite::acoustic,
          "Matrix All Test Suites did not include all EME and both acoustic spread cases in order");
    const auto vhf_uhf_cases=std::span(all_cases).last(vhf_uhf_count);
    const auto vhf_uhf_ceiling=matrix_ui::vhf_uhf_suite_loss_ceiling_db;
    check(vhf_uhf_ceiling==250.,"Matrix VHF and UHF suites did not set the requested 250 dB ceiling");
    for(std::size_t i=0;i<vhf_uhf_cases.size();++i) {
        const auto& test_case=vhf_uhf_cases[i];
        const auto& plan=test_case.plan;
        const auto& suite=vhf_uhf_suites[i/spread_count];
        const auto& spread=spreads[i%spread_count];
        const auto inputs=matrix_ui::spread_test_suite_link_inputs(test_case.suite,test_case.spread_id,test_case.path_loss_db);
        check(test_case.suite==suite.suite&&test_case.spread_id==spread.id&&test_case.label==spread.label&&
              matrix_ui::includes_spread_test_suite(Suite::vhf_uhf_all,test_case.suite)&&
              std::abs(inputs.transmit_dbm-10.*std::log10(40000.))<1.e-12&&
              inputs.noise_dbm_hz==-174.&&inputs.reserve_db==3.&&inputs.shift_hz==suite.shift_hz&&
              inputs.baseband_oscillator==suite.baseband&&inputs.shift_oscillator==suite.rf&&
              inputs.oscillator_environment==matrix::OscillatorEnvironment::automatic&&
              !inputs.carrier_hz&&!inputs.receive_tuned_rf_error_hz&&!inputs.if_radio&&test_case.attenuation_db==0.&&
              test_case.path_loss_db<=vhf_uhf_ceiling&&
              (plan.fits?plan.margin_db>=inputs.reserve_db:!plan.limit.empty()),
              "A VHF or UHF suite did not preserve its spread, declared reference, loss ceiling or link settings");
        if(suite.suite!=Suite::vhf_cb)continue;
        check(plan.fits&&test_case.path_loss_db>=190.,
              "The VHF Mediocre suite did not plan every spread at 190 dB loss or higher");
        if(spread.id=="aurora-worst")
            check(plan.profile.waveform==matrix::Waveform::fast_62_125&&plan.profile.tone_spacing_hz()==125.&&
                  plan.doppler_hz==55.&&plan.delay_ms==11.,
                  "The VHF Mediocre suite did not plan Aurora Worst with 125 Hz tone spacing and its declared spread");
        if(spread.id=="hf-midlatitude-moderate")
            check(plan.doppler_hz==.5&&plan.delay_ms==1.,
                  "The VHF Mediocre suite did not admit HF Typical with its declared spread");
        const auto center=plan.profile.receive_audio_center_hz();
        const auto& oscillators=plan.declared_oscillators;
        check(plan.profile.wide_eme_capture&&plan.profile.iq_rate()==32000&&
              matrix::spread_compatible(plan.profile,spread.id)&&
              plan.simulation_channel==(spread.id=="none"?matrix::Channel::flat:matrix::Channel::diffuse)&&
              !plan.requires_automatic_tuning&&!plan.recommended_lead_in_repeats&&
              !oscillators.shared_reference&&oscillators.rf_bound_ppm==40.&&!oscillators.tuned_rf_error_hz&&
              std::abs(plan.uncompensated_rf_error_hz-5'760.)<1.e-8&&plan.search.carrier_radius_hz>=5'760.f&&
              plan.minimum_capture_audio_hz>=plan.profile.capture_audio_low_hz()&&
              plan.minimum_capture_audio_hz<=center-5'760.&&plan.maximum_capture_audio_hz>=center+5'760.&&
              plan.maximum_capture_audio_hz<=19'845.,
              "The VHF Mediocre suite changed its diffuse spread or admitted only a tuned part of the RF envelope");
    }
    for(const auto& fixture:vhf_uhf_suites) {
        const auto accepted=std::ranges::find_if(vhf_uhf_cases,[&](const auto& test_case) {
            return test_case.suite==fixture.suite&&test_case.plan.fits;
        });
        if(accepted==vhf_uhf_cases.end()||accepted->path_loss_db==vhf_uhf_ceiling)continue;
        const auto next_loss=(std::lround(accepted->path_loss_db*10.)+1)/10.;
        const auto next=matrix_ui::spread_test_suite_link_inputs(fixture.suite,accepted->spread_id,next_loss);
        const auto next_plan=matrix::plan_link(next,geometry);
        check(!next_plan.fits||next_plan.requires_automatic_tuning,
              "A VHF or UHF suite skipped the next acceptable tenth of a dB");
    }
    check(std::ranges::equal(eme_all_cases,eme_variants,{},&matrix_ui::SuiteCase::suite)&&
          std::ranges::all_of(eme_all_cases,[](const auto& test_case) {
              return test_case.spread_id=="eme-focused"&&test_case.path_loss_db==186.&&test_case.attenuation_db==0.&&
                  test_case.plan.fits;
          }),"EME aggregate did not select each supported focused suite exactly once");
    check(acoustic_all_cases.size()==2&&acoustic_all_cases[0].spread_id=="none"&&
          acoustic_all_cases[1].spread_id=="acoustic-worst"&&
          std::ranges::all_of(acoustic_all_cases,[](const auto& test_case) {
              return test_case.suite==Suite::acoustic&&test_case.path_loss_db==4.21&&test_case.attenuation_db==96.;
          }),"Acoustic aggregate did not select both spreads exactly once at 96 dB attenuation");
    const auto eme_inputs=matrix_ui::spread_test_suite_link_inputs(Suite::eme_ocxo,"eme-focused",186.);
    const auto eme_direct=matrix::plan_link(eme_inputs,geometry);
    check(eme_cases.front().spread_id=="eme-focused"&&eme_cases.front().label=="EME focused 6Hz 0.5ms"&&
          eme_cases.front().path_loss_db==186.&&eme_cases.front().plan.fits&&eme_direct.fits&&
          std::abs(eme_inputs.transmit_dbm-10.*std::log10(1.5e6))<1.e-12&&
          eme_inputs.path_loss_db==186.&&eme_inputs.noise_dbm_hz==-178.&&eme_inputs.reserve_db==3.&&
          eme_inputs.shift_hz==5.8e9&&eme_inputs.baseband_oscillator=="gpsdo-ocxo"&&
          eme_inputs.shift_oscillator=="baseband-clock"&&eme_inputs.spread=="eme-focused"&&
          eme_inputs.oscillator_environment==matrix::OscillatorEnvironment::verified_lock&&
          eme_cases.front().plan.profile.waveform==eme_direct.profile.waveform&&
          eme_cases.front().plan.profile.fsk_rate_hz()==eme_direct.profile.fsk_rate_hz()&&
          eme_cases.front().plan.profile.tone_spacing_hz()==eme_direct.profile.tone_spacing_hz(),
          "Matrix EME suite did not preserve its requested power, link, verified GPSDO, spread, and Auto profile");
    const auto eme_xo_inputs=matrix_ui::spread_test_suite_link_inputs(Suite::eme_xo,"eme-focused",186.);
    const auto eme_xo_direct=matrix::plan_link(eme_xo_inputs,geometry);
    check(eme_xo_cases.front().spread_id=="eme-focused"&&eme_xo_cases.front().path_loss_db==186.&&
          eme_xo_cases.front().plan.fits&&eme_xo_direct.fits&&
          std::abs(eme_xo_inputs.transmit_dbm-10.*std::log10(1.5e6))<1.e-12&&
          eme_xo_inputs.path_loss_db==186.&&eme_xo_inputs.noise_dbm_hz==-178.&&eme_xo_inputs.reserve_db==3.&&
          eme_xo_inputs.shift_hz==5.8e9&&eme_xo_inputs.baseband_oscillator=="gpsdo-xo"&&
          eme_xo_inputs.shift_oscillator=="baseband-clock"&&eme_xo_inputs.spread=="eme-focused"&&
          eme_xo_inputs.oscillator_environment==matrix::OscillatorEnvironment::verified_lock&&
          eme_xo_cases.front().plan.profile.waveform==eme_xo_direct.profile.waveform&&
          eme_xo_cases.front().plan.profile.fsk_rate_hz()==eme_xo_direct.profile.fsk_rate_hz()&&
          eme_xo_cases.front().plan.profile.tone_spacing_hz()==eme_xo_direct.profile.tone_spacing_hz(),
          "EME hobbyist XO suite did not preserve its link or verified GPSDO XO declaration");
    const auto wide_eme=matrix_ui::spread_test_suite_link_inputs(Suite::eme_ic7100_if,"eme-focused",186.);
    check(wide_eme.shift_hz==5.8e9&&wide_eme.shift_oscillator=="ic-7100"&&wide_eme.wide_eme_capture&&
          wide_eme.oscillator_environment==matrix::OscillatorEnvironment::automatic&&
          !wide_eme.if_radio&&!wide_eme.receive_tuned_rf_error_hz&&
          eme_all_cases[2].plan.profile.wide_eme_capture&&eme_all_cases[2].plan.search.carrier_radius_hz>=5800.,
          "EME Wide IF did not cover the full microwave oscillator error without retuning");
    for(const auto index:{3u,4u}) {
        const auto& test_case=eme_all_cases[index];
        const auto inputs=matrix_ui::spread_test_suite_link_inputs(test_case.suite,"eme-focused",186.);
        const bool coarse=index==3;
        const auto& plan=test_case.plan;
        check(inputs.shift_hz==5.8e9&&inputs.shift_oscillator==(coarse?"cb-ssb":"ic-7100")&&
              inputs.oscillator_environment==matrix::OscillatorEnvironment::automatic&&
              !inputs.if_radio&&!inputs.receive_tuned_rf_error_hz&&inputs.wide_eme_capture&&
              inputs.wide_eme_coarse==coarse&&plan.profile.wide_eme_capture&&
              std::abs(plan.uncompensated_rf_error_hz-(coarse?232000.:5800.))<1.&&
              plan.search.carrier_radius_hz>=(coarse?matrix::wide_eme_coarse_residual_hz:5800.),
              "EME lead-in suite did not exercise the full 5.8 GHz oscillator declaration and capture choice");
        const auto slots=matrix_ui::suite_case_payloads(test_case);
        const auto suffix_size=matrix_ui::eme_suite_late_entry_word_count(test_case);
        check(suffix_size==(coarse?14u:3u)&&matrix::acquisition_words().size()==35&&slots.size()==suffix_size+2&&
              std::ranges::equal(slots.first(suffix_size),matrix::acquisition_words().last(suffix_size))&&
              slots[suffix_size]==matrix::quiet_transmit_slot&&slots.back()==matrix_ui::suite_payload,
              "EME suite did not use the actual lead-in suffix and a physically separated exact payload");
        if(coarse) {
            const auto tuning_budget=plan.estimated_tuning_seconds+plan.estimated_tuning_sweep_seconds;
            check(plan.estimated_tuning_sweep_seconds>0.&&suffix_size*plan.word_seconds>=tuning_budget&&
                  (suffix_size-1)*plan.word_seconds<tuning_budget,
                  "EME CB suite did not keep enough preamble for a missed sweep and reacquisition");
        }
        const auto outages=matrix_ui::suite_data_outages(test_case,slots,0x65a733f24b180027ull);
        check(outages.size()==suffix_size+1&&outages.back().word_index==suffix_size+1&&
              std::ranges::none_of(outages,[&](const auto& outage) {return outage.word_index==suffix_size;}),
              "EME lead-in suite counted the intermediate quiet slot as a DATA transmission or outage");
    }
    for(std::size_t i=0;i<acoustic_cases.size();++i) {
        const auto& test_case=acoustic_cases[i];
        const auto acoustic_inputs=matrix_ui::spread_test_suite_link_inputs(Suite::acoustic,test_case.spread_id,
                                                                              matrix_ui::acoustic_suite_loss_db);
        const auto direct=matrix::plan_link(acoustic_inputs,geometry);
        check(test_case.suite==Suite::acoustic&&test_case.path_loss_db==4.21&&test_case.plan.fits&&direct.fits&&
              test_case.attenuation_db==96.&&acoustic_inputs.transmit_dbm==30.&&
              acoustic_inputs.noise_dbm_hz==-73.5&&acoustic_inputs.reserve_db==96.&&
              acoustic_inputs.baseband_oscillator=="crystal"&&acoustic_inputs.shift_oscillator=="crystal"&&
              acoustic_inputs.spread==test_case.spread_id&&acoustic_inputs.shift_hz==0.&&
              !acoustic_inputs.carrier_hz&&
              acoustic_inputs.oscillator_environment==matrix::OscillatorEnvironment::verified_lock&&
              test_case.plan.margin_db>=96.&&
              test_case.plan.cn0_db_hz==direct.cn0_db_hz&&
              test_case.plan.profile.fsk_rate_hz()==direct.profile.fsk_rate_hz()&&
              test_case.plan.profile.tone_spacing_hz()==direct.profile.tone_spacing_hz(),
              "Acoustic suite did not hold the accepted 96 dB attenuation ceiling and requested link settings");
        const auto nominal_outage_limit=matrix_ui::suite_outage_energy_limit(test_case.plan);
        const auto attenuated_outage_limit=matrix_ui::suite_outage_energy_limit(test_case.plan,test_case.attenuation_db);
        const auto outage=matrix_ui::suite_data_outages(test_case.plan,1,0xacc0571cULL,test_case.attenuation_db);
        const auto lost=matrix_ui::suite_outage_energy(test_case.plan,outage.front()).lost_fraction;
        check(attenuated_outage_limit<nominal_outage_limit&&lost<=attenuated_outage_limit,
              "Acoustic sensitivity attenuation did not reduce its interruption budget or simulated C/N0");
    }
    check(matrix_ui::plan_spread_test_suite(Suite::hf_all).size()==hf_count&&
          matrix_ui::plan_spread_test_suite(Suite::sub9_all).size()==6&&
          matrix_ui::plan_spread_test_suite(Suite::eme_xo).size()==1,
          "EME XO or acoustic cases leaked into unrelated family suite actions");

    app.select_page(ui::Page::console);
    app.toggle(F::developer_mode,true);
    const auto& console_command_control=matrix_console_field(F::matrix_link_command);
    app.select(matrix_console_field(F::matrix_link_preset),"sub9");
    const auto wait_link_accepted=[&] {
        const auto deadline=std::chrono::steady_clock::now()+2s;
        while(app.field(F::matrix_link_status).text!="Accepted"&&
              app.field(F::matrix_link_status).text!="Rejected"&&
              std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        check(app.field(F::matrix_link_status).text=="Accepted","Matrix Sub9 Console preset was rejected");
    };
    wait_link_accepted();
    const auto loaded_sub9=launch_command::parse_matrix_link(app.field(F::matrix_link_command).text);
    check(loaded_sub9.transmit_power==launch_command::MatrixPower{50.,"mw"}&&loaded_sub9.path_loss_db==109.&&
          loaded_sub9.noise_dbm_hz==-89.&&loaded_sub9.reserve_db==3.&&loaded_sub9.shift_hz==0.&&
          loaded_sub9.baseband_oscillator=="gpsdo-xo"&&loaded_sub9.shift_oscillator=="baseband-clock"&&
          loaded_sub9.spread=="sub9-best"&&loaded_sub9.waveform=="auto"&&
          loaded_sub9.carrier==launch_command::MatrixCarrier{8125.}&&
          loaded_sub9.carrier_motion&&loaded_sub9.carrier_motion->environment=="verified-lock"&&
          std::stod(app.field(F::matrix_link_carrier).text)==8125.,
          "Sub9 Console preset did not retain its explicit carrier or requested link settings");
    app.select_page(page);
    const auto console_command=app.field(F::matrix_link_command).text;
    const auto console_spread=app.field(F::matrix_link_spread).selected;
    const auto console_loss=app.field(F::matrix_link_loss).text;
    const auto console_payload=app.field(F::matrix_message_bits).text;
    check(!console_payload.empty(),"Matrix test suite did not capture the Console preservation fixture");
    const auto cases=std::span(all_cases).first(hf_count);
    {
        const auto ordinary=cases.subspan(2*spread_count,spread_count);
        constexpr std::array<std::string_view,3> choices{"-20dB","skip","no overlap"};
        auto stress=matrix_ui::expand_suite_runs(ordinary,choices);
        matrix_ui::apply_suite_clock_sync(stress);
        check(stress.size()==2*ordinary.size()&&
              std::ranges::none_of(ordinary,[](const auto& test) {return test.plan.search.clock_sync.has_value();}),
              "Clock stress modified cached HF Mediocre plans or lost overlap cases");
        for(std::size_t i=0;i<stress.size();++i) {
            const auto& test=stress[i];
            const auto& original=ordinary[i/2];
            const auto& clock=test.plan.search.clock_sync;
            check(test.suite==Suite::hf_mediocre&&test.spread_id==original.spread_id&&
                  test.path_loss_db==original.path_loss_db&&test.plan.fits==original.plan.fits&&
                  test.plan.profile.waveform==original.plan.profile.waveform&&
                  test.plan.search.carrier_radius_hz==original.plan.search.carrier_radius_hz&&
                  test.run==(i%2?3u:1u)&&
                  test.overlap_db==(i%2?std::optional<double>{}:std::optional<double>{-20.})&&
                  clock&&clock->policy.accuracy_seconds==.010&&clock->policy.region_seconds==.010&&
                  clock->policy.offset_seconds==0.&&clock->audio_error_seconds==.070,
                  "Clock stress changed the Mediocre plan, overlap, or timing policy");
            const auto bias=clock->simulated_offset(12345);
            check(bias==clock->simulated_offset(12345),
                  "Clock stress bias changed for a fixed propagation seed");
        }
    }
    if(sizeof(std::size_t)>4) {
        auto gpsdo=cases[spread_count];
        auto precise=matrix_ui::spread_test_suite_link_inputs(Suite::hf_gpsdo,"none",194.);
        precise.oscillator_environment=matrix::OscillatorEnvironment::verified_lock;
        // Exercise the established >2^32-sample rolling workspace here.
        // The full-page Console plan uses a shorter coherent waveform.
        precise.allow_dense_mfsk=true;
        gpsdo.plan=matrix::plan_link(precise,geometry);
        const auto cpu_memory=matrix_ui::suite_case_memory(gpsdo,2,0,0,0);
        const auto scoring_memory=matrix_ui::suite_case_memory(gpsdo,2,0,0,2);
        const auto gpu_memory=matrix_ui::suite_case_memory(gpsdo,2,0,2,2);
        check(gpsdo.plan.fits&&gpsdo.plan.profile.block_samples()>std::numeric_limits<std::uint32_t>::max()&&
              scoring_memory==cpu_memory+2*96ULL*1024*1024&&
              gpu_memory==scoring_memory+2*96ULL*1024*1024,
              "Deep GPSDO suite admission omitted mapped GPU workspace or render staging");
    }
    check(matrix_ui::hf_suite_loss_ceiling_db==210.,"Matrix HF suites did not adopt the 210 dB ceiling");
    for(std::size_t i=0;i<cases.size();++i) {
        const auto& test_case=cases[i];
        const auto& spread=spreads[i%spread_count];
        const auto& suite=suites[i/spread_count];
        auto inputs=matrix_ui::spread_test_suite_link_inputs(suite.suite,test_case.spread_id,test_case.path_loss_db);
        check(test_case.suite==suite.suite&&test_case.spread_id==spread.id&&test_case.label==spread.label&&
              inputs.transmit_dbm==0.&&inputs.noise_dbm_hz==-174.&&inputs.reserve_db==3.&&
              inputs.baseband_oscillator==suite.baseband&&inputs.shift_oscillator==suite.rf&&
              inputs.shift_hz==30.e6&&inputs.drift_hz_per_second==0.&&inputs.spread==test_case.spread_id&&
              inputs.oscillator_environment==matrix::OscillatorEnvironment::automatic&&
              !inputs.experimental_daily_carrier&&!inputs.carrier_slew_hz_per_second,
              "A Matrix test suite lost a spread or changed the fixed link assumptions");
        const auto direct=matrix::plan_link(inputs,geometry);
        check(test_case.path_loss_db<=matrix_ui::hf_suite_loss_ceiling_db&&
              test_case.plan.fits==direct.fits,
              "A Matrix HF suite exceeded the ceiling or misreported planner acceptance");
        check(direct.declared_oscillators.carrier_slew_hz_per_second&&
              test_case.plan.declared_oscillators.carrier_slew_hz_per_second==direct.declared_oscillators.carrier_slew_hz_per_second,
              "A Matrix HF suite did not resolve the same oscillator environment as ordinary operation");
        if(suite.suite==Suite::hf_gpsdo)
            check(direct.declared_oscillators.rf_bound_ppm==.0001&&direct.declared_oscillators.clock_bound_ppm==.0001,
                  "The Matrix GPSDO suite did not use the Auto verified-lock envelope");
        if(!direct.fits) {
            // There is currently no wide-IF geometry for this combination
            // of maximum spread, slew and offset, even at high C/N₀.
            inputs.path_loss_db=0.;
            check(suite.suite==Suite::hf_crystal&&spread.id=="aurora-worst"&&direct.word_seconds==0.&&
                  !direct.limit.empty()&&test_case.plan.limit==direct.limit&&
                  !matrix::plan_link(inputs,geometry).fits,
                  "A Matrix HF suite skipped a case with a supported oscillator and spread geometry");
            continue;
        }
        check(test_case.plan.margin_db>=inputs.reserve_db&&
              direct.profile.waveform==test_case.plan.profile.waveform&&
              direct.profile.copies==test_case.plan.profile.copies&&
              direct.profile.cells_per_tone==test_case.plan.profile.cells_per_tone&&
              test_case.plan.cn0_db_hz==direct.cn0_db_hz,
              "A Matrix test suite selected a different or rejected native link configuration");
        if(suite.suite==Suite::hf_mediocre) {
            check(direct.profile.wide_offset_pool()&&!direct.profile.wide_if_capture&&direct.profile.iq_rate()==8000&&
                  direct.profile.nominal_shift_hz==matrix::wide_offset_nominal_shift_hz&&
                  direct.search.carrier_radius_hz>=1200.f&&
                  direct.minimum_capture_audio_hz>=matrix::wide_offset_audio_low_hz&&
                  direct.maximum_capture_audio_hz<=matrix::wide_offset_audio_high_hz&&
                  direct.simulation_channel==(spread.id=="none"?matrix::Channel::flat:matrix::Channel::diffuse),
                  "The Mediocre suite substituted a narrower carrier search, different oscillator, or non-diffuse spread");
        } else if(suite.suite==Suite::hf_crystal) {
            const auto center=direct.profile.receive_audio_center_hz();
            check(direct.profile.wide_offset_pool()&&direct.profile.wide_if_capture&&direct.profile.iq_rate()==8000&&
                  direct.profile.nominal_shift_hz==matrix::wide_offset_nominal_shift_hz&&
                  direct.search.carrier_radius_hz>=3000.f&&
                  direct.minimum_capture_audio_hz>=direct.profile.capture_audio_low_hz()&&
                  direct.minimum_capture_audio_hz<center-3000.&&
                  direct.maximum_capture_audio_hz<=direct.profile.capture_audio_high_hz()&&
                  direct.maximum_capture_audio_hz>center+3000.&&
                  direct.simulation_channel==(spread.id=="none"?matrix::Channel::flat:matrix::Channel::diffuse),
                  "The Free-Running Crystal suite narrowed the oscillator search or changed the diffuse declaration");
        }
        if(test_case.path_loss_db<matrix_ui::hf_suite_loss_ceiling_db) {
            inputs.path_loss_db=(std::lround(test_case.path_loss_db*10.)+1)/10.;
            check(!matrix::plan_link(inputs,geometry).fits,"A Matrix test suite skipped the next acceptable tenth of a dB");
        }
    }

    const auto host=execution::host_resources();
    constexpr std::uint64_t overlap_memory=4ULL*1024*1024*1024;
    const bool require_overlap=host.hardware_threads>=3&&host.available_memory_bytes.value_or(0)>=overlap_memory;
    const auto poll_until=[&](auto done,std::chrono::seconds budget=15s) {
        const auto deadline=std::chrono::steady_clock::now()+budget;
        while(!done()&&std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        return done();
    };
    const auto heading=[](Suite suite) {return "\n"+std::string(matrix_ui::spread_test_suite_name(suite))+"\n";};
    const auto check_processing_estimate=[](std::string_view details) {
        constexpr std::string_view estimate="\n  Estimated processing ceiling ";
        const auto ceiling_at=details.find(estimate);
        check(ceiling_at!=std::string_view::npos,"A completed Matrix replay omitted its processing ceiling");
        const auto value_at=ceiling_at+estimate.size();
        const auto ceiling_line=details.substr(value_at,details.find('\n',value_at)-value_at);
        const auto unit_at=ceiling_line.find("× real time");
        check(unit_at!=0&&unit_at!=std::string_view::npos,
              "A completed Matrix replay omitted its numeric real-time ceiling");
        const auto value=ceiling_line.substr(0,unit_at);
        double ceiling=0.;
        const auto parsed=std::from_chars(value.data(),value.data()+value.size(),ceiling);
        check(parsed.ec==std::errc{}&&parsed.ptr==value.data()+value.size()&&std::isfinite(ceiling)&&ceiling>0.,
              "Matrix reported an invalid processing ceiling for a completed replay");
        check(details.find("\n  Scoring contention")!=std::string_view::npos,
              "A completed Matrix replay omitted its scoring contention telemetry");
    };
    std::vector<std::uint64_t> seen_seeds;
    const auto check_report=[&](std::span<const matrix_ui::SuiteCase> expected,bool require_terminal=false) {
        const auto previous_seed_count=seen_seeds.size();
        const auto log="\n"+app.field(F::matrix_suite_results).text;
        check(log.find("Background noise · Target")==std::string::npos&&
              log.find("Wrong-key transmission · Target")==std::string::npos,
              "A spread suite queued False Admissions cases");
        check(log.find("\nUHF Mediocre\n")==std::string::npos,
              "Matrix reported a case from the removed UHF Mediocre suite");
        const bool includes_hf=std::ranges::any_of(expected,[](const auto& test_case) {
            return matrix_ui::is_hf_spread_test_suite(test_case.suite);
        });
        const bool includes_acoustic=std::ranges::any_of(expected,[](const auto& test_case) {
            return test_case.suite==Suite::acoustic;
        });
        const bool includes_vhf_uhf=std::ranges::any_of(expected,[](const auto& test_case) {
            return matrix_ui::is_vhf_uhf_spread_test_suite(test_case.suite);
        });
        check(log.find(includes_acoustic?"One replay per case · DATA 0101010101":
                                           "One replay per case at nominal link SNR")!=std::string::npos&&
              (log.find("Highest planned loss on a 0.1 dB grid up to 210 dB")!=std::string::npos)==includes_hf&&
              (log.find("Highest planned loss on a 0.1 dB grid up to 250 dB")!=std::string::npos)==includes_vhf_uhf&&
              log.find("launch offsets from start of simulation batch")!=std::string::npos&&
              (log.find("Oscillator environment · Auto (verified GPSDO lock, indoor operation otherwise)")!=
                  std::string::npos)==(includes_hf||includes_vhf_uhf)&&
              log.find("One scheduled RF interruption per DATA word")!=std::string::npos&&
              log.find("up to one third of modeled TX energy headroom")!=std::string::npos,
              "Matrix Test Suites did not distinguish simulation trials from the planner grid");
        for(const auto& suite:suites) {
            const bool expected_heading=std::ranges::any_of(expected,[&](const auto& test) {return test.suite==suite.suite;});
            check((log.find(heading(suite.suite))!=std::string::npos)==expected_heading,
                  "A Matrix Test Suites action included or omitted the wrong suite");
        }
        for(const auto variant:eme_variants)
            check((log.find(heading(variant))!=std::string::npos)==
                  std::ranges::any_of(expected,[&](const auto& test_case) {return test_case.suite==variant;}),
                  "A Matrix Test Suites action included or omitted an EME case");
        for(const auto& fixture:vhf_uhf_suites) {
            const auto label=heading(fixture.suite);
            const auto first=log.find(label);
            const bool requested=std::ranges::any_of(expected,[&](const auto& test_case) {
                return test_case.suite==fixture.suite;
            });
            check((first!=std::string::npos)==requested&&
                  (!requested||log.find(label,first+label.size())==std::string::npos),
                  "A Matrix Test Suites action included, omitted or duplicated the wrong VHF or UHF suite");
        }
        check((log.find(heading(Suite::acoustic))!=std::string::npos)==includes_acoustic,
              "A Matrix Test Suites action included or omitted the acoustic suite");
        for(const auto sub9:{Suite::sub9_tcxo,Suite::sub9_ocxo})
            check((log.find(heading(sub9))!=std::string::npos)==
                  std::ranges::any_of(expected,[&](const auto& row){return row.suite==sub9;}),
                  "A Matrix Test Suites action included or omitted the wrong Sub9 suite");
        const auto completed_replay=[](std::string_view line) {
            return line.find(" · Passed · DATA ")!=std::string_view::npos||
                line.find(" · Failed · DATA ")!=std::string_view::npos;
        };
        if(require_terminal)
            check(std::ranges::count_if(log|std::views::split('\n'),[&](auto line) {
                return completed_replay(std::string_view(line.begin(),line.end()));
            })==std::ssize(expected),"Matrix family suite replayed the wrong number of cases");
        std::size_t search_from=0;
        std::optional<Suite> suite;
        constexpr std::string_view observer_prefix=" · Modeled Observer/RX ≈";
        for(auto it=expected.begin();it!=expected.end();++it) {
            const auto& test_case=*it;
            if(suite!=test_case.suite) {
                suite=test_case.suite;
                search_from=log.find(heading(*suite),search_from);
                check(search_from!=std::string::npos,"Matrix Test Suites displayed suites out of order");
            }
            std::string run_label;
            if(test_case.run) {
                run_label="Run "+std::to_string(test_case.run)+" · ";
                if(test_case.overlap_db) {
                    const auto db=*test_case.overlap_db;
                    run_label+="wrong key "+std::string(db>0?"+":"")+
                        launch_command::format_number(db)+"dB";
                } else run_label+="no overlap";
                run_label+=" · ";
            } else run_label="Run 3 · no overlap · ";
            const auto label=log.find("\n"+run_label+std::string(test_case.label)+" · ",search_from);
            check(label!=std::string::npos,"Matrix Test Suites results omitted a planned spread");
            search_from=log.find('\n',label+1);
            const auto line=log.substr(label,search_from-label);
            if(require_terminal)
                check(completed_replay(line),
                      "Matrix family suite did not complete a replay for the expected case");
            if(test_case.plan.declared_oscillators.carrier_slew_hz_per_second)
                check(line.find(" · slew ≤")!=std::string::npos,
                      "Matrix Test Suites omitted its planned slew allowance");
            const auto observer_at=line.find(observer_prefix);
            if(!test_case.plan.fits) {
                check(line.find("Skipped · "+test_case.plan.limit)!=std::string::npos,
                      "Matrix Test Suites lost the explanation for an unsupported geometry");
                check(observer_at==std::string::npos,
                      "Matrix Test Suites estimated an observer ratio for a skipped case");
                continue;
            }
            const auto tenths=std::lround(test_case.path_loss_db*10.);
            const bool acoustic=test_case.suite==Suite::acoustic;
            const auto loss=acoustic?"planned 4.21 dB loss":
                "planned "+std::to_string(tenths/10)+"."+std::to_string(tenths%10)+" dB loss";
            check(line.find(loss)!=std::string::npos&&line.find("modeled margin")!=std::string::npos&&
                  line.find("requested reserve")!=std::string::npos,
                  "Matrix Test Suites displayed a different loss or omitted the modeled margin");
            if(acoustic)
                check(line.find(" · 96 dB simulated attenuation")!=std::string::npos&&
                      line.find(" · requested reserve 96 dB")!=std::string::npos,
                      "Acoustic suite did not display the sensitivity attenuation and 96 dB reserve");
            check(observer_at!=std::string::npos,"Matrix Test Suites omitted its modeled LPI observer ratio");
            const auto value_at=observer_at+observer_prefix.size();
            const auto unit_at=line.find("×",value_at);
            check(unit_at>value_at&&unit_at!=std::string::npos,
                  "Matrix Test Suites omitted a numeric observer ratio");
            double ratio=0.;
            const auto parsed=std::from_chars(line.data()+value_at,line.data()+unit_at,ratio);
            check(parsed.ec==std::errc{}&&parsed.ptr==line.data()+unit_at&&std::isfinite(ratio)&&ratio>0.,
                  "Matrix Test Suites displayed an invalid observer ratio");
            auto observer_plan=test_case.plan;
            if(acoustic)observer_plan.cn0_db_hz=3.29;
            const auto expected_ratio=matrix::radiometer_data_time_ratio(observer_plan);
            check(expected_ratio&&std::abs(ratio / *expected_ratio - 1.)<.0006,
                  "Matrix Test Suites observer ratio did not match the Console model at its replay C/N₀");
            const bool running=line.find(" · Running")!=std::string::npos;
            if(running)
                check(line.find(" worker lanes · launch +")!=std::string::npos,
                      "A running Matrix Test Suite case omitted its worker allocation or launch time");
            check(line.find(completed_replay(line)?" · RF setup used":" · RF setup planned")!=std::string::npos,
                  "Matrix Test Suites did not distinguish planned RF setup from executed setup");
            const auto& profile=test_case.plan.profile;
            check(line.find(" · RX plan ")!=std::string::npos&&
                  line.find(" · "+launch_command::format_number(profile.iq_rate_hz())+" Hz IQ · ±")!=std::string::npos&&
                  line.find(" Hz RX carrier · ±")!=std::string::npos&&
                  line.find(" Hz RF envelope · ±")!=std::string::npos&&line.find(" ppm clock")!=std::string::npos,
                  "Matrix Test Suites omitted the planned physical IQ rate or oscillator allowances");
            if(test_case.plan.search.carrier_slew_hz_per_second)
                check(line.find(" · RX plan bounded slew · ")!=std::string::npos,
                      "Matrix Test Suites did not identify its bounded slew search");
            if(test_case.plan.search.long_diffuse_projection)
                check(line.find(" · RX plan centered diffuse")!=std::string::npos,
                      "Matrix Test Suites did not identify its centered diffuse projection");
            if(profile.wide_audio_capture())
                check(line.find(" · Wide IF on (")!=std::string::npos&&
                      line.find(launch_command::format_number(profile.receive_audio_center_hz())+" Hz center")!=std::string::npos&&
                      line.find("Hz receive audio")!=std::string::npos,
                      "Matrix Test Suites omitted the wide IF center or required receive band");
            else check(line.find(" · Wide IF off")!=std::string::npos,
                       "Matrix Test Suites did not identify ordinary IF capture");
            const auto suffix_words=matrix_ui::eme_suite_late_entry_word_count(test_case);
            const auto preamble=suffix_words?
                " · Preamble "+std::to_string(suffix_words)+" of "+std::to_string(matrix::acquisition_words().size())+
                    " words (late-entry suffix)":
                " · Preamble off";
            check(line.find(preamble)!=std::string::npos,"Matrix Test Suites omitted the replayed preamble geometry");
            if(test_case.suite==Suite::eme_cb_lead_in)
                check(line.find(" · Shift tuning automatic RX sweep")!=std::string::npos,
                      "Matrix Test Suites did not identify the CB-class automatic tuning sweep");
            else {
                const auto dial_offset=profile.transmit_audio_center_hz()-profile.receive_audio_center_hz();
                const auto tuning=dial_offset!=0.?
                    std::string(" · Shift tuning fixed USB RX ")+(dial_offset>0.?"+":"")+
                        launch_command::format_number(dial_offset)+" Hz":
                    " · Shift tuning off";
                check(line.find(tuning)!=std::string::npos,
                      "Matrix Test Suites did not identify the planned receive-dial adjustment");
            }
            const auto detail_start=search_from==std::string::npos?log.size():search_from+1;
            const auto detail=log.substr(detail_start,log.find('\n',detail_start)-detail_start);
            if(require_terminal) {
                const auto next_at=it+1==expected.end()?log.size():log.find("\nRun ",detail_start);
                check(next_at!=std::string::npos,"Matrix report omitted the next completed replay");
                const auto details=std::string_view(log).substr(search_from,next_at-search_from);
                check_processing_estimate(details);
                check((details.find("\n  Wrong-key mixing on CPU")!=std::string_view::npos)==test_case.overlap_db.has_value(),
                      "The completed run did not apply the selected interference setting");
                check(details.find("\n  Simulated oscillators · Clock ")!=std::string_view::npos,
                      "A completed Matrix replay omitted its simulated oscillator ranges");
            }
            constexpr std::string_view seed_prefix=" · propagation seed ";
            const auto seed_at=line.find(seed_prefix);
            if(seed_at!=std::string::npos) {
                std::uint64_t seed=0;
                const auto end=line.data()+line.size();
                const auto drawn=std::from_chars(line.data()+seed_at+seed_prefix.size(),end,seed);
                check(drawn.ec==std::errc{}&&drawn.ptr==end&&std::ranges::find(seen_seeds,seed)==seen_seeds.end(),
                      "A Matrix suite case reported an invalid or reused propagation seed");
                seen_seeds.push_back(seed);
                const bool shared=test_case.plan.declared_oscillators.shared_reference;
                const bool eme=matrix_ui::is_eme_spread_test_suite(test_case.suite);
                const auto rf_detail=acoustic?" · no RF shift":
                    shared?" · shared reference":eme?" · RF reference stays on":" · RF return offset ";
                check(detail.starts_with("  Scheduled RF interruption · DATA word 1 · tones ")&&
                      detail.find(" · --data-outage ")!=std::string::npos&&
                      detail.find(" · starts at +")!=std::string::npos&&detail.find(" · duration ")!=std::string::npos&&
                      detail.find("% nominal TX energy lost (")!=std::string::npos&&
                      detail.find(" J) · energy penalty ")!=std::string::npos&&
                      detail.find(" dB · effective loss ")!=std::string::npos&&
                      detail.find(" dB · energy-only margin ")!=std::string::npos&&
                      detail.find(" · energy-loss limit ")!=std::string::npos&&
                      detail.find("% of nominal TX energy")!=std::string::npos&&
                      detail.find(" · phase reset")!=std::string::npos&&
                      detail.find(rf_detail)!=std::string::npos,
                      "A launched Matrix Test Suite case omitted its reproducible outage and energy budget");
            } else {
                check(!running&&!completed_replay(line)&&!detail.starts_with("  Scheduled RF interruption"),
                      "Matrix Test Suites omitted the seed for a launched case");
            }
        }
        check(seen_seeds.size()>previous_seed_count,"A Matrix suite run omitted its case seeds");
    };
    const auto run_and_cancel=[&](const ui::Control& run, std::span<const matrix_ui::SuiteCase> expected,
                                 bool check_parallelism=true) {
        const bool expect_overlap=check_parallelism&&require_overlap;
        app.activate(run);
        check(runs_enabled(false)&&overlap_controls_enabled(false)&&app.control(cancel).enabled&&
              !app.enabled(C::matrix_run_operation),
              "Matrix Test Suites did not interlock Console operations and allow cancellation");
        check(poll_until([&] {
            const auto& log=app.field(F::matrix_suite_results).text;
            constexpr std::string_view running=" · Running";
            const auto first=log.find(running);
            return log.find(heading(expected.back().suite))!=std::string::npos&&first!=std::string::npos&&
                (!expect_overlap||log.find(running,first+running.size())!=std::string::npos);
        }),expect_overlap?"Matrix Test Suites did not overlap native simulations with spare resources":
            "Matrix Test Suites did not resolve the plans and start a native simulation");
        check(app.field(F::matrix_suite_results).text.find("SSB filter 2.4 kHz Soft")!=std::string::npos,
              "Matrix radio suites did not apply the default IC-7100 Soft filter");
        check_report(expected);
        if(run.command==C::matrix_run_hf_suite&&require_overlap) {
            check(poll_until([&] {
                const auto& log=app.field(F::matrix_suite_results).text;
                return cpu_label(cpu_activity)!=initial_cpu_label&&
                       log.find("RX batches CPU")!=std::string::npos&&
                       log.find("Rendered IQ samples CPU")!=std::string::npos&&
                       log.find("Stage wall times in s")!=std::string::npos&&
                       log.find("RX projection ")!=std::string::npos&&
                       log.find("MiB peak host render buffers")!=std::string::npos;
            })&&
                  cpu_label(console_cpu_activity)==initial_cpu_label,
                  "Active suite work did not show separate receive and render assignments with independent activity");
        }
        if(run.command==C::matrix_run_vhf_ic_suite)
            check(poll_until([&] {
                return app.field(F::matrix_suite_results).text.find("Rendered IQ samples CPU")!=std::string::npos;
            }),"Matrix VHF IC-7100 suite did not render captures through the shared simulator");
        if(run.command==C::matrix_run_vhf_uhf_all_suites) {
            const auto cb_heading=heading(Suite::vhf_cb);
            const auto ic_heading=heading(Suite::vhf_ic);
            check(poll_until([&] {
                const std::string_view log=app.field(F::matrix_suite_results).text;
                const auto first=log.find(cb_heading);
                const auto end=log.find(ic_heading);
                if(first==std::string_view::npos||end==std::string_view::npos||first>=end)return false;
                const auto cb_report=log.substr(first,end-first);
                return cb_report.find("Rendered IQ samples CPU")!=std::string_view::npos&&
                       cb_report.find("RF return offset")!=std::string_view::npos;
            }),"The combined Matrix suite did not render a VHF Mediocre capture with an RF restart");
        }
        app.activate(cancel);
        check(poll_until([&] { return runs_enabled(true)&&overlap_controls_enabled(true)&&!app.control(cancel).enabled; }),
              "Matrix Test Suites did not stop after cancellation");
        const auto& cancelled=app.field(F::matrix_suite_results).text;
        check(app.field(F::matrix_suite_status).text.find("Cancelled")!=std::string::npos&&
              cancelled.find("Cancelled")!=std::string::npos&&cancelled.find("Queued")==std::string::npos&&
              cancelled.find(" worker lane budget")!=std::string::npos&&
              cancelled.find("  Scheduled RF interruption · DATA word 1")!=std::string::npos&&
              cancelled.find(expected.back().label)!=std::string::npos,
              "Matrix Test Suites lost the results or left work queued after cancellation");
    };
    for(std::size_t i=0;i<suites.size();++i)
        run_and_cancel(*suites[i].action,std::span(cases).subspan(i*spread_count,spread_count));
    run_and_cancel(run_hf_all,cases);
    run_and_cancel(matrix_page_action(C::matrix_run_vhf_ic_suite,page),vhf_uhf_cases.subspan(spread_count,spread_count),false);
    run_and_cancel(run_vhf_uhf_all,vhf_uhf_cases,false);
    run_and_cancel(run_all,all_cases,false);
    const auto run_family=[&](const ui::Control& action,std::span<const matrix_ui::SuiteCase> expected) {
        app.activate(action);
        check(runs_enabled(false)&&app.control(cancel).enabled&&!app.enabled(C::matrix_run_operation),
              "Matrix family suite did not interlock the Console and sibling suite actions");
        // Blind replays now process earlier openings throughout initial
        // fill. Keep the original watchdog for stalls. Only actual progress
        // through the cases earns more time, with a hard bound on the suite.
        const auto budget=std::max(15s,5s*static_cast<int>(expected.size()));
        const auto deadline=std::chrono::steady_clock::now()+budget*expected.size();
        auto last_change=std::chrono::steady_clock::now();
        std::string previous;
        while(!runs_enabled(true)||app.control(cancel).enabled) {
            app.tick();
            const auto now=std::chrono::steady_clock::now();
            const auto& log=app.field(F::matrix_suite_results).text;
            std::string progress=app.field(F::matrix_suite_status).text;
            constexpr std::string_view marker=" · Running · ";
            for(auto i=log.find(marker);i!=std::string::npos;i=log.find(marker,i+marker.size()))
                progress+=log.substr(i,log.find('%',i)-i);
            if(progress!=previous) {
                previous=std::move(progress);
                last_change=now;
            }
            if(now-last_change>=budget||now>=deadline)
                throw std::runtime_error("Matrix family suite stalled or exceeded the replay budget. Last status "+previous);
            std::this_thread::sleep_for(10ms);
        }
        check(app.field(F::matrix_suite_status).text.starts_with("Finished"),
              "Matrix family suite did not finish its replays");
        check_report(expected,true);
    };
    app.select(overlap_fields[0],"skip");
    app.select(overlap_fields[1],"skip");
    app.select(overlap_fields[2],"skip");
    app.activate(run_acoustic);
    check(poll_until([&] {return runs_enabled(true)&&!app.control(cancel).enabled&&
        app.field(F::matrix_suite_status).text=="No regular reception runs selected";}),
        "Matrix did not explain that all regular reception runs were skipped");
    check(app.field(F::matrix_suite_results).text.find("No regular reception runs selected")!=std::string::npos&&
          app.field(F::matrix_suite_results).text.find("propagation seed")==std::string::npos,
          "Matrix all-skipped selection unexpectedly started a simulation");
    app.activate(run_clock);
    check(poll_until([&] {return runs_enabled(true)&&!app.control(cancel).enabled&&
        app.field(F::matrix_suite_status).text=="No regular reception runs selected";}),
        "Matrix clock suite did not honor the regular overlap skip controls");
    app.select(overlap_fields[0],"-20dB");
    app.select(overlap_fields[1],"-3dB");
    app.select(overlap_fields[2],"no overlap");
    constexpr std::array<std::string_view,3> acoustic_overlap_choices{"-20dB","-3dB","no overlap"};
    const auto acoustic_overlap_cases=matrix_ui::expand_suite_runs(acoustic_all_cases,
                                                                            acoustic_overlap_choices);
    run_family(run_acoustic_all,acoustic_overlap_cases);
    app.select(overlap_fields[0],"skip");
    app.select(overlap_fields[1],"skip");
    app.select(F::matrix_suite_ssb_filter,"wide-soft-3000");
    app.activate(run_eme_all);
    check(runs_enabled(false)&&app.control(cancel).enabled&&!app.enabled(C::matrix_run_operation),
          "EME aggregate did not interlock other operations");
    check(poll_until([&] {
        const auto& log=app.field(F::matrix_suite_results).text;
        return log.find(heading(eme_variants.back()))!=std::string::npos&&
            (log.find(" · Running")!=std::string::npos||app.field(F::matrix_suite_status).text.starts_with("Finished"));
    }),"EME aggregate did not queue all focused variants and start the run");
    check(app.field(F::matrix_suite_results).text.find("SSB filter 3.0 kHz Wide Soft")!=std::string::npos,
          "EME Wide IF did not report the selected SSB filter");
    check_report(eme_all_cases);
    if(app.control(cancel).enabled)app.activate(cancel);
    check(poll_until([&] {return runs_enabled(true)&&!app.control(cancel).enabled;}),
          "EME aggregate did not stop and re-enable the suite controls");
    check(app.field(F::matrix_suite_ssb_filter).selected=="wide-soft-3000",
          "EME aggregate lost the selected SSB filter");
    app.select(F::matrix_suite_ssb_filter,"off");
    app.activate(run_eme);
    check(poll_until([&] {
        const auto& log=app.field(F::matrix_suite_results).text;
        return log.find("\nEME GPSDO OCXO\n")!=std::string::npos&&
            log.find("EME focused 6Hz 0.5ms · planned 186.0 dB loss")!=std::string::npos&&
            log.find("Passed · DATA 1/1 · scored quiet")!=std::string::npos;
    }),"EME GPSDO OCXO focused suite did not complete a DATA and physical-quiet replay");
    const auto& eme_report=app.field(F::matrix_suite_results).text;
    check(eme_report.find("186.0 dB loss")!=std::string::npos&&
          eme_report.find(" · RF setup used · Wide IF off · Preamble off · Shift tuning off")!=std::string::npos&&
          eme_report.find("Scheduled RF interruption · DATA word 1")!=std::string::npos&&
          eme_report.find(" · shared reference")!=std::string::npos,
          "Completed EME suite did not report the applied RF setup and its scheduled interruption");
    constexpr std::array<std::string_view,4> score_families{"(energy)","(coherent)","(statistical)","(keyed placement)"};
    check(eme_report.find(" · score ")!=std::string::npos&&
          std::ranges::any_of(score_families,[&](auto family) {return eme_report.find(family)!=std::string::npos;})&&
          eme_report.find(" · continuous carrier fit")!=std::string::npos&&
          eme_report.find(" Gaussian phase increments")!=std::string::npos,
          "Completed EME suite omitted its admitted score family, continuous carrier or phase work");
    check_processing_estimate(eme_report);
    app.activate(run_eme_xo);
    check(!runs_enabled(true)&&app.control(cancel).enabled,
          "The EME hobbyist XO action was not interlocked with the other test-suite controls");
    check(poll_until([&] {
        if(!runs_enabled(true)||app.control(cancel).enabled)return false;
        const auto& log=app.field(F::matrix_suite_results).text;
        const bool terminal=log.find("Passed · DATA 1/1 · scored quiet")!=std::string::npos||
            log.find(" · Failed · DATA ")!=std::string::npos;
        return log.find("\nEME GPSDO hobbyist XO\n")!=std::string::npos&&
            log.find("EME focused 6Hz 0.5ms · planned 186.0 dB loss")!=std::string::npos&&
            terminal;
    }),"EME GPSDO hobbyist XO focused suite did not report a replay result and restore suite controls");
    check(app.field(F::matrix_source).selected=="simulation"&&app.field(F::matrix_compute).selected=="cpu"&&
          app.field(F::matrix_link_command).text==console_command&&app.field(F::matrix_link_spread).selected==console_spread&&
          app.field(F::matrix_link_loss).text==console_loss&&app.field(F::matrix_message_bits).text==console_payload&&
          app.field(F::matrix_quiet_slots).selected=="2"&&app.field(F::matrix_signals).records.empty(),
          "Matrix Test Suite changed the Console settings, draft or received messages");
    app.select(F::fast_mode,"fast");
    check(!tab_is_visible()&&!app.control(run_all).visible,"Matrix Test Suites remained visible outside Matrix Modem");
    app.close();
}

void matrix_test_to_fail_keeps_only_distinct_failures() {
    using matrix_ui::SuitePhase;
    std::array rows{
        matrix_ui::SuiteRow{.phase=SuitePhase::passed},
        matrix_ui::SuiteRow{.phase=SuitePhase::failed},
        matrix_ui::SuiteRow{.phase=SuitePhase::skipped},
        matrix_ui::SuiteRow{.phase=SuitePhase::cancelled},
        matrix_ui::SuiteRow{.phase=SuitePhase::queued},
    };
    matrix_ui::SuiteFailureLog log;
    unsigned round=1;
    const auto format=[&](std::size_t i) {
        return "Round "+std::to_string(round)+" failed case "+std::to_string(i);
    };
    log.begin_round(rows.size());
    check(log.observe(rows,format)&&log.text()=="Round 1 failed case 1"&&log.failures()==1,
          "Matrix Test to Fail logged a successful, skipped, queued, or cancelled case");
    check(!log.observe(rows,format)&&log.failures()==1,
          "Matrix Test to Fail logged the same failure again on a progress update");
    rows.back().phase=SuitePhase::failed;
    check(log.observe(rows,format)&&log.text()=="Round 1 failed case 1\n\nRound 1 failed case 4"&&log.failures()==2,
          "Matrix Test to Fail lost a later failure in the same round");
    ++round;
    rows.back().phase=SuitePhase::passed;
    log.begin_round(rows.size());
    check(log.observe(rows,format)&&
          log.text()=="Round 1 failed case 1\n\nRound 1 failed case 4\n\nRound 2 failed case 1"&&log.failures()==3,
          "Matrix Test to Fail discarded earlier rounds or suppressed a new attempt's failure");

    const std::string first_large(140*1024,'a'), last_large(140*1024,'b');
    log.begin_round(rows.size());
    rows.back().phase=SuitePhase::failed;
    check(log.observe(rows,[&](std::size_t i) { return i==1 ? first_large : last_large; })&&
          log.text()==last_large&&log.failures()==5&&log.omitted()==4,
          "Matrix Test to Fail did not bound the log while retaining complete new records and totals");
}

void matrix_sub9_test_suites() {
    using F=ui::Field;
    using C=ui::Command;
    using Suite=matrix_ui::SpreadTestSuite;
    using namespace std::chrono_literals;
    constexpr auto page=ui::Page::matrix_test_suite;
    constexpr std::array<std::string_view,3> spread_ids{"none","sub9-best","sub9-moderate"};
    constexpr std::array sub_suites{Suite::sub9_tcxo,Suite::sub9_ocxo};
    constexpr std::array<std::string_view,2> oscillator_ids{"gpsdo-tcxo","gpsdo-ocxo"};
    constexpr std::array<std::string_view,2> headings{"Sub9kHz GPSDO TCXO","Sub9kHz GPSDO OCXO"};
    const auto cases=matrix_ui::plan_spread_test_suite(Suite::sub9_all);
    check(cases.size()==sub_suites.size()*spread_ids.size(),"Matrix Sub9 aggregate did not plan exactly six cases");
    for(std::size_t i=0;i<sub_suites.size();++i) {
        const auto single=matrix_ui::plan_spread_test_suite(sub_suites[i]);
        check(single.size()==spread_ids.size()&&matrix_ui::spread_test_suite_name(sub_suites[i])==headings[i],
              "A Matrix Sub9 oscillator action did not select exactly its own three spreads");
        for(std::size_t j=0;j<spread_ids.size();++j) {
            const auto& test=cases[i*spread_ids.size()+j];
            const auto inputs=matrix_ui::spread_test_suite_link_inputs(test.suite,test.spread_id,test.path_loss_db);
            check(test.suite==sub_suites[i]&&test.spread_id==spread_ids[j]&&
                  single[j].suite==test.suite&&single[j].spread_id==test.spread_id&&
                  single[j].path_loss_db==test.path_loss_db&&single[j].plan.fits==test.plan.fits&&
                  std::abs(inputs.transmit_dbm-10.*std::log10(50.))<1.e-12&&
                  test.path_loss_db==109.&&inputs.path_loss_db==109.&&inputs.noise_dbm_hz==-89.&&
                  inputs.carrier_hz==8125.&&inputs.shift_hz==0.&&inputs.reserve_db==3.&&
                  inputs.baseband_oscillator==oscillator_ids[i]&&inputs.shift_oscillator=="baseband-clock"&&
                  inputs.spread==spread_ids[j]&&inputs.oscillator_environment==matrix::OscillatorEnvironment::automatic,
                  "Matrix Sub9 suite changed a fixed Console declaration");
            const auto direct=matrix::plan_link(inputs,matrix::Profile{.address_mode=matrix::AddressMode::utc});
            check(test.plan.fits&&direct.fits&&test.plan.profile.sub9()&&test.plan.margin_db>=inputs.reserve_db&&
                  test.plan.declared_oscillators.clock_bound_ppm==.0001&&
                  test.plan.profile.address_mode==matrix::AddressMode::utc&&
                  test.plan.profile.transmit_audio_center_hz()==8125.&&
                  test.plan.profile.copies==direct.profile.copies&&
                  test.plan.profile.cells_per_tone==direct.profile.cells_per_tone&&
                  test.plan.cn0_db_hz==direct.cn0_db_hz&&test.plan.delay_ms==direct.delay_ms&&
                  test.plan.doppler_hz==direct.doppler_hz&&test.plan.margin_db==direct.margin_db&&
                  test.plan.declared_oscillators.phase_rad_sqrt_s==direct.declared_oscillators.phase_rad_sqrt_s&&
                  test.plan.simulation_channel==(j==0?matrix::Channel::flat:matrix::Channel::diffuse),
                  "Matrix Sub9 suite did not use the Console's Auto waveform and declared channel");
            if(test.spread_id=="sub9-moderate")
                check(test.plan.profile.tone_count()==64&&test.plan.uninterrupted_margin_db&&
                      *test.plan.uninterrupted_margin_db>=test.plan.margin_db&&
                      test.plan.modeled_outage_fraction>=matrix_ui::suite_outage_energy_limit(test.plan),
                      "Matrix Sub9 Moderate did not reserve enough contrast for the interruption limit");
            else
                check(test.plan.profile.tone_count()==32&&!test.plan.uninterrupted_margin_db,
                      "Matrix changed a single-copy Sub9 suite or gave it an interruption-aware margin");
            const auto outages=matrix_ui::suite_data_outages(test.plan,1,0x3025de34);
            check(outages.size()==1&&outages.front().return_rf_fraction==0.,
                  "Matrix Sub9 suite omitted the random outage or gave its shared clock an independent RF jump");
            const auto& outage=outages.front();
            const auto energy=matrix_ui::suite_outage_energy(test.plan,outage);
            const auto tone_seconds=test.plan.word_seconds/test.plan.profile.tone_count();
            check(energy.start_seconds==tone_seconds*outage.first_tone&&
                  energy.duration_seconds==tone_seconds*outage.tone_count&&
                  energy.lost_fraction<=matrix_ui::suite_outage_energy_limit(test.plan)&&
                  std::abs(energy.lost_joules-.05*energy.duration_seconds)<1.e-10,
                  "Matrix Sub9 suite logged an outage in logical samples instead of physical seconds and joules");
        }
    }

    auto missed_case=cases.front();
    missed_case.plan.block_en0_db=-40.;
    unsigned miss_progress=0;
    bool exhausted=false;
    std::uint64_t projection_cells=0;
    const auto miss=matrix_ui::simulate_suite_case(missed_case,matrix::Compute::cpu,0x3025de34,
        matrix::UtcTime{1'800'000'000s},[&](unsigned progress,const matrix::Processing& work) {
            miss_progress=progress;
            exhausted=work.acquisition_exhausted;
            projection_cells=work.projection.units;
        },{},2);
    const auto& missed_profile=missed_case.plan.profile;
    const auto starts=1+static_cast<unsigned>(20.*missed_profile.iq_rate_hz())/missed_profile.acquisition_step_samples();
    check(!miss.passed&&!miss.data&&miss.detail.starts_with("Failed · DATA 0/1 · closure missing")&&
          miss_progress==100&&exhausted&&projection_cells>0&&
          projection_cells<=starts*missed_profile.tone_count()*missed_profile.cells_per_tone,
          "Matrix Sub9 suite searched for new DATA through the quiet interval after a scheduled miss");
    check(miss.receive_service&&miss.receive_service->acquisition_exhausted&&
          !miss.receive_service->estimated_ceiling(),
          "An exhausted bounded Sub9 replay reported an unrestricted processing ceiling");
    const auto peak=miss.detail.find(" · peak RX energy score ");
    check(peak!=std::string::npos&&miss.detail.find(" / cutoff ",peak)!=std::string::npos,
          "Matrix Sub9 suite omitted the receiver's observed score or its cutoff on a DATA miss");

    Application app({.simulation_only=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select(F::matrix_compute,"cpu");
    const auto console_command=app.field(F::matrix_link_command).text;
    app.toggle(F::developer_mode,true);
    app.select_page(page);
    const auto& run=matrix_page_action(C::matrix_run_sub9_all_suites,page);
    const auto& run_all=matrix_page_action(C::matrix_run_all_suites,page);
    const auto& cancel=matrix_page_action(C::matrix_cancel_suite,page);
    const auto& ssb_filter=matrix_page_control(F::matrix_suite_ssb_filter,page);
    const auto& controls=ui::console_screen();
    const auto find_label=[&](std::string_view label) {
        return std::ranges::find_if(controls,[&](const auto& control) {
            return control.page==page&&app.control(control).label==label;
        });
    };
    const auto frame=std::ranges::find_if(controls,[](const auto& control) {
        return control.page==page&&control.slot==ui::Slot::matrix_sub9_suite_frame&&ui::panel_frame(control);
    });
    const auto sizing=app.window_sizing();
    const auto layout=[&](const auto& control) {
        return app.control_layout(control,sizing.min_width,sizing.min_height,controls);
    };
    check(frame!=controls.end()&&app.control(*frame).visible,"Matrix Test Suites has no visible Sub-9kHz panel");
    const auto group=layout(*frame);
    check(group.border,"Matrix Sub-9kHz suite area has no border");
    for(const auto label:{"Sub-9kHz · Directional electric + magnetic antenna",
        "Sub9kHz - All Test Suites",
        "Sub9kHz GPSDO TCXO - All Spreads","Sub9kHz GPSDO OCXO - All Spreads",
        "50 mW · 109 dB loss · −89 dBm/Hz · 8125 Hz · 3 dB reserve · 0 Hz shift · Shared baseband · Auto"}) {
        const auto item=find_label(label);
        check(item!=controls.end()&&app.control(*item).visible,"Matrix Sub-9kHz suite panel omitted a label or action");
        const auto bounds=layout(*item).frame;
        check(group.frame.x<bounds.x&&group.frame.y<bounds.y&&
              bounds.x+bounds.w<group.frame.x+group.frame.w&&bounds.y+bounds.h<group.frame.y+group.frame.h,
              "A Matrix Sub-9kHz suite item is outside its panel at minimum window size");
    }
    check(layout(run_all).frame.y>=group.frame.y+group.frame.h&&
          layout(cancel).frame.y>=group.frame.y+group.frame.h&&app.control(run).enabled,
          "Matrix Sub-9kHz suite panel displaced a global control");
    const auto repeat=find_label("Test to Fail");
    check(repeat!=controls.end()&&repeat->kind==ui::Kind::toggle&&repeat->field==F::matrix_suite_test_to_fail&&
          app.control(*repeat).visible&&app.control(*repeat).enabled&&!app.field(F::matrix_suite_test_to_fail).checked,
          "Matrix Test Suites omitted its unchecked Test to Fail control");

    app.select(F::matrix_suite_overlap_1,"skip");
    app.select(F::matrix_suite_overlap_2,"skip");
    app.select(F::matrix_suite_overlap_3,"no overlap");
    app.select(F::matrix_suite_ssb_filter,"sharp-2400");
    app.activate(run);
    check(!app.control(run).enabled&&!app.control(run_all).enabled&&app.control(cancel).enabled,
          "Matrix Sub-9kHz runs did not use the existing suite interlock and cancellation control");
    check(!app.control(ssb_filter).enabled,"Matrix Sub-9kHz run left the SSB selector unlocked");
    app.select(F::matrix_suite_ssb_filter,"off");
    check(app.field(F::matrix_suite_ssb_filter).selected=="sharp-2400",
          "Matrix Sub-9kHz run allowed changing the SSB filter");
    const auto deadline=std::chrono::steady_clock::now()+15s;
    while(!app.control(run).enabled&&std::chrono::steady_clock::now()<deadline) {
        app.tick();
        std::this_thread::sleep_for(10ms);
    }
    const auto& status=app.field(F::matrix_suite_status).text;
    const auto& log=app.field(F::matrix_suite_results).text;
    const auto count=[&](std::string_view marker) {
        unsigned found=0;
        for(auto at=log.find(marker);at!=std::string::npos;at=log.find(marker,at+marker.size()))++found;
        return found;
    };
    const auto passed=count(" · Passed · DATA ");
    const auto failed=count(" · Failed · DATA ");
    const auto planned=count("planned 109.0 dB loss");
    const auto interruptions=count("  Scheduled RF interruption · DATA word 1");
    const auto outcome="Matrix Sub-9kHz did not complete one pass/fail replay per case and record its interruption\n"+
        status+"\n"+std::to_string(passed)+" passed, "+std::to_string(failed)+" failed with a DATA verdict, "+
        std::to_string(planned)+" planned 109 dB losses, "+std::to_string(interruptions)+" interruptions\n"+log;
    const auto unsupported=matrix_suite_fhss_fields.size()*cases.size();
    check(app.control(run).enabled&&!app.control(cancel).enabled&&status.starts_with("Finished · ")&&
          status.ends_with(" · "+std::to_string(unsupported)+" skipped")&&
          count(" · Skipped · Matrix RF hopping is incompatible with Sub9")==unsupported&&
          passed+failed==cases.size()&&planned==cases.size()&&interruptions==cases.size()&&
          count(" · energy-loss limit ")==cases.size(),outcome.c_str());
    check(app.control(ssb_filter).enabled&&app.field(F::matrix_suite_ssb_filter).selected=="sharp-2400"&&
          count("SSB filter n/a")>=cases.size(),"Matrix Sub-9kHz applied or lost the SSB filter setting");
    check(log.find("Sub-9kHz · 50 mW TX · 109 dB loss · −89 dBm/Hz noise · 8125.00 Hz carrier · 0 Hz shift")!=std::string::npos&&
          log.find("Oscillator environment · Auto (verified GPSDO lock, indoor operation otherwise)")!=std::string::npos&&
          count("\nSub9kHz GPSDO TCXO\n")==1&&count("\nSub9kHz GPSDO OCXO\n")==1&&
          log.find("Highest planned loss")==std::string::npos&&log.find("\nHF ")==std::string::npos&&
          log.find("RX batches CPU")!=std::string::npos&&log.find("Rendered IQ samples CPU")!=std::string::npos,
          "Matrix Sub-9kHz report included HF cases, lost its fixed settings or missed shared processing activity");
    check(count("\n  Estimated processing ceiling ")==cases.size()&&count("\n  Scoring contention")==cases.size(),
          "Completed Sub9 replays did not report processing evidence alongside their DATA verdicts");
    check(count("\n  Simulated oscillators · Clock ")==cases.size(),
          "Completed Sub9 replays did not log their oscillator ranges");
    check(count(" · contrast modeled with 33.33% tone loss · uninterrupted margin ")==sub_suites.size()&&
          count(" of 32 · --data-outage ")==cases.size()-sub_suites.size()&&
          count(" of 64 · --data-outage ")==sub_suites.size(),
          "Matrix Sub9 suite log did not distinguish protected contrast and uninterrupted margin");
    check(app.field(F::matrix_link_command).text==console_command&&app.field(F::matrix_compute).selected=="cpu",
          "Matrix Sub-9kHz suite changed the Console declarations or Compute selection");

    app.toggle(F::matrix_suite_test_to_fail,true);
    check(app.field(F::matrix_suite_test_to_fail).checked,"Matrix Test to Fail did not accept the checkbox");
    app.activate(run);
    check(!app.control(run).enabled&&app.control(cancel).enabled&&!app.control(*repeat).enabled,
          "Matrix Test to Fail did not interlock the suite controls");
    app.toggle(F::matrix_suite_test_to_fail,false);
    check(app.field(F::matrix_suite_test_to_fail).checked,"Matrix allowed changing Test to Fail during an active run");
    const auto wait_until=[&](const auto& predicate) {
        const auto timeout=std::chrono::steady_clock::now()+15s;
        while(!predicate()&&std::chrono::steady_clock::now()<timeout) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
        return predicate();
    };
    const auto later_round=[&] {
        constexpr std::string_view prefix="Round ";
        const std::string_view progress=app.field(F::matrix_suite_status).text;
        if(!progress.starts_with(prefix))return false;
        unsigned number=0;
        const auto parsed=std::from_chars(progress.data()+prefix.size(),progress.data()+progress.size(),number);
        return parsed.ec==std::errc{}&&number>=2;
    };
    check(wait_until(later_round)&&app.control(cancel).enabled,
          "Matrix Test to Fail stopped after one Sub-9kHz pass");
    const auto failure_only=[](std::string_view text) {
        return (text.empty()||text.find("Failed")!=std::string_view::npos)&&
               text.find(" · Passed")==std::string_view::npos&&text.find(" · Skipped")==std::string_view::npos&&
               text.find(" · Cancelled")==std::string_view::npos&&text.find(" · Queued")==std::string_view::npos&&
               text.find(" · Running")==std::string_view::npos;
    };
    const auto before_cancel=app.field(F::matrix_suite_results).text;
    check(failure_only(before_cancel),"Matrix Test to Fail included a non-failure result");
    app.activate(cancel);
    check(wait_until([&] { return app.control(run).enabled; })&&!app.control(cancel).enabled&&
          app.control(*repeat).enabled&&app.field(F::matrix_suite_status).text.starts_with("Cancelled"),
          "Cancelling Matrix Test to Fail did not restore the suite controls");
    const auto& after_cancel=app.field(F::matrix_suite_results).text;
    check(after_cancel.starts_with(before_cancel)&&failure_only(after_cancel),
          "Cancelling Matrix Test to Fail lost failures or added a cancellation result");
    app.toggle(F::matrix_suite_test_to_fail,false);
    check(!app.field(F::matrix_suite_test_to_fail).checked,"Matrix Test to Fail could not be cleared after cancellation");
    app.close();
}

void matrix_console_simulates_eme_lead_in() {
    using F=ui::Field;
    using C=ui::Command;
    using namespace std::chrono_literals;
    Application app({.simulation_only=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);
    app.toggle(F::developer_mode,true);
    app.select(F::matrix_compute,"cpu");
    app.edit(matrix_console_field(F::matrix_link_command),
        "--modem matrix --tx-power 1500W --path-loss-db 186 --noise-dbm-hz -178 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset eme-focused --waveform auto "
        "--shift 5.8e9 --carrier auto --oscillator-environment auto --receive-if wide-eme");
    app.activate(matrix_console_command(C::matrix_load_link_command));
    const auto wait_for=[&](const auto& predicate,auto timeout) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        while(std::chrono::steady_clock::now()<deadline) {
            app.tick();
            if(predicate())return true;
            std::this_thread::sleep_for(10ms);
        }
        return false;
    };
    check(wait_for([&] {return app.field(F::matrix_link_status).text.starts_with("Accepted · Wide EME IF");},2s),
          "Matrix Console could not load the wide EME lead-in replay plan");
    app.select(F::matrix_preamble_repeats,"1");
    constexpr auto payload="1010000011";
    app.edit(F::matrix_message_bits,payload);
    app.activate(matrix_console_command(C::matrix_run_operation));
    check(wait_for([&] {
        return app.field(F::matrix_console_status).text.find("Sim 36/36 words · closed")!=std::string::npos;
    },60s),("Matrix wide EME lead-in replay outcome: "+app.field(F::matrix_status).text+
        " · "+app.field(F::matrix_console_status).text).c_str());
    check(wait_for([&] {
        const auto& records=app.field(F::matrix_signals).records;
        return records.size()==2&&records.back().cells.back().text.find("Incoming")==std::string::npos;
    },8s),"Matrix Console did not separate the lead-in and payload in replay history");
    const auto records=app.field(F::matrix_signals).records;
    check(records.front().cells.back().text.find("preamble the quick brown fox jumps over the lazy dog preamble -")!=
          std::string::npos,"Matrix Console did not display the whole lead-in phrase");
    app.select(F::matrix_signals,records.back().id);
    check(app.field(F::matrix_signal_detail).text.find(payload)!=std::string::npos&&
          app.field(F::matrix_message_bits).text==payload,"Matrix Console changed the payload after the lead-in");
    app.close();
}

void matrix_console_simulates_automatic_eme_tuning() {
    using F=ui::Field;
    using C=ui::Command;
    using namespace std::chrono_literals;
    Application app({.simulation_only=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);
    app.toggle(F::developer_mode,true);
    app.select(F::matrix_compute,"cpu");
    app.edit(matrix_console_field(F::matrix_link_command),
        "--modem matrix --tx-power 1500W --path-loss-db 186 --noise-dbm-hz -178 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator cb-ssb --spread-preset eme-focused --waveform auto "
        "--shift 5.8e+09 --carrier auto --oscillator-environment auto");
    app.activate(matrix_console_command(C::matrix_load_link_command));
    const auto wait_for=[&](const auto& predicate, auto timeout) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        while(std::chrono::steady_clock::now()<deadline) {
            app.tick();
            if(predicate())return true;
            std::this_thread::sleep_for(10ms);
        }
        return false;
    };
    check(wait_for([&] {return app.field(F::matrix_link_status).text.starts_with("Accepted");},2s)&&
          app.field(F::matrix_link_capture).selected=="auto"&&app.field(F::matrix_preamble_repeats).selected=="auto"&&
          app.field(F::matrix_preamble_repeats).display_text=="Auto · 1",
          "Matrix Console did not resolve the CB class microwave link to Auto tuning and an automatic lead-in");
    // At 5.8 GHz, seed 1 starts about 200 kHz above the nominal tune.
    // This offset lies outside the 48 kHz capture before any tuner command.
    app.edit(F::matrix_seed,"1");
    const std::string payload="1010000011";
    app.edit(F::matrix_message_bits,payload);
    app.activate(matrix_console_command(C::matrix_run_operation));
    check(wait_for([&] {
        const auto& status=app.field(F::matrix_status).text;
        return status.starts_with("Simulation replay ")||status.starts_with("Simulation failed");
    },90s),("Matrix EME tuning did not finish computation: "+app.field(F::matrix_status).text).c_str());
    const auto& outcome=app.field(F::matrix_console_status).text;
    check(outcome.find("Sim 1/1 words · closed")!=std::string::npos&&
          outcome.find("tuning unconfirmed")==std::string::npos,
          ("Matrix EME tuning did not acquire and close the exact payload: "+outcome).c_str());
    check(wait_for([&] {
        return app.field(F::matrix_status).text=="Simulation replay ended after scored Matrix message completion";
    },8s),"Matrix EME tuning replay did not end after scored message completion");
    const auto& operation=app.field(F::matrix_operation_status).text;
    constexpr std::string_view tuned_marker=" · tuned ";
    const auto tuned_start=operation.find(tuned_marker);
    check(tuned_start!=std::string::npos,("Matrix Console omitted the confirmed tuning result: "+operation).c_str());
    const auto offset_begin=tuned_start+tuned_marker.size();
    constexpr std::string_view steps_marker=" Hz · ";
    const auto steps_start=operation.find(steps_marker,offset_begin);
    check(steps_start!=std::string::npos&&operation.ends_with(" steps"),
          ("Matrix Console omitted the tuning command count: "+operation).c_str());
    const auto offset=std::stod(operation.substr(offset_begin,steps_start-offset_begin));
    const auto commands=std::stoul(operation.substr(steps_start+steps_marker.size()));
    check(offset>190000.&&offset<210000.&&commands>1,
          ("Matrix tuner did not acquire a signal well outside the original IF: "+operation).c_str());
    const auto& records=app.field(F::matrix_signals).records;
    check(!records.empty(),"Matrix EME tuning did not add the final message to replayed signal history");
    app.select(F::matrix_signals,records.back().id);
    check(app.field(F::matrix_signal_detail).text.find("Bits: "+payload)!=std::string::npos&&
          app.field(F::matrix_message_bits).text==payload,
          "Matrix EME tuning mixed the partial lead-in into the exact payload");
    app.close();
}

void matrix_received_text_double_click_copy(Application& app,std::string_view id) {
    using C=ui::Command;
    const auto double_click=[&](const ui::Control& list) {
        check(list.activate_record==C::copy_received_text&&!list.activate_on_select,
              "Matrix received-text list lost its explicit copy-on-activation contract");
        ui::RecordInteractions clicks(list.activate_on_select);
        clicks.apply(app.field(ui::Field::matrix_signals));
        const auto now=ui::RecordInteractions::Clock::now();
        auto first=clicks.pointer(id,40,12,now);
        check(first&&!first.activate,"A single Matrix list click requested a clipboard copy");
        first.dispatch([&](const auto& selected){app.select(list,selected);},
                       [&](const auto& selected){app.activate_record(list,selected);});
        check(app.take_services().empty(),"Selecting a Matrix text row copied it without activation");
        auto second=clicks.pointer(id,40,12,now+std::chrono::milliseconds(100));
        check(second&&second.activate,"Double-click did not explicitly activate the Matrix text row");
        second.dispatch([&](const auto& selected){app.select(list,selected);},
                        [&](const auto& selected){app.activate_record(list,selected);});
        auto requests=app.take_services();
        check(requests.size()==1&&requests.front().kind==ui::ServiceKind::clipboard&&
              requests.front().value=="t"&&requests.front().valid&&*requests.front().valid,
              "Matrix double-click did not queue one live copy of the exact decoded text");
        return std::move(requests.front());
    };
    auto console_copy=double_click(matrix_console_field(ui::Field::matrix_signals));
    app.select_page(ui::Page::matrix_satellite);
    const auto& satellite=matrix_page_control(ui::Field::matrix_signals,ui::Page::matrix_satellite);
    check(app.field(ui::Field::matrix_signals).selected==id&&
          std::ranges::any_of(app.field(ui::Field::matrix_signals).records,
              [&](const ui::Record& row){return row.id==id&&row.activatable;}),
          "Opening Matrix Satellite changed the completed copy-eligible Console history");
    auto satellite_copy=double_click(satellite);
    app.activate(C::matrix_clear_received);
    check(app.field(ui::Field::matrix_signals).records.empty()&&console_copy.valid&&satellite_copy.valid&&
          !*console_copy.valid&&!*satellite_copy.valid,
          "Clearing Matrix history left a queued copy request valid");
}

void matrix_applied_link_simulation_reports_scored_outcome() {
    using F=ui::Field;
    using C=ui::Command;
    using namespace std::chrono_literals;
    Application app({.simulation=true});
    app.select(F::fast_mode,"matrix");
    app.start();
    app.select_page(ui::Page::console);
    app.toggle(F::developer_mode,true);
    app.select(F::matrix_compute,"cpu");
    check(app.field(F::matrix_link_status).text=="Accepted",
          "Matrix did not apply the default link before the simulation fixture");
    // Exercise an automatically selected waveform through the same
    // simulation startup, physical completion, and replay as live settings.
    app.edit(matrix_console_field(F::matrix_link_command),
        "--tx-power 40W --path-loss-db 154 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator off --rf-oscillator baseband-clock --spread-preset none --waveform auto --shift 0");
    app.activate(matrix_console_command(C::matrix_load_link_command));
    app.edit(F::matrix_arrival,"0.037");
    matrix::Profile geometry;
    geometry.address_mode=matrix::AddressMode::utc;
    const auto automatic=matrix::plan_link({.transmit_dbm=10.*std::log10(40.)+30.,
        .baseband_oscillator="off",.spread="none"},geometry);
    check(automatic.fits,"Matrix GUI Auto fixture does not fit the modeled link");
    const auto waveform=matrix_fsk_prefix(automatic.profile);
    const auto starts="UTC start grid "+launch_command::format_number(
        std::chrono::duration<double>(automatic.profile.utc_opening_period()).count())+" s";

    const auto finish_computation=[&] {
        const auto deadline=std::chrono::steady_clock::now()+15s;
        while(app.field(F::matrix_status).text=="Matrix simulation running"&&
              std::chrono::steady_clock::now()<deadline) {
            app.tick();
            std::this_thread::sleep_for(10ms);
        }
    };
    app.edit(F::matrix_message_bits,"0010101101 0111100111");
    app.activate(matrix_console_command(C::matrix_run_operation));
    finish_computation();
    check(app.field(F::matrix_status).text=="Simulation replay playing"&&
          app.field(F::matrix_console_status).text.find("Sim 2/2 words · closed")!=std::string::npos&&
          app.field(F::matrix_console_status).text.starts_with(waveform)&&
          app.field(F::matrix_link_plan).text.find(starts)!=std::string::npos&&
          app.field(F::matrix_link_plan).text.find("Receive work ")!=std::string::npos,
          "Matrix hid or missed the declared-link decode and its physical closure during paced replay");
    const auto& model=app.field(F::matrix_simulation_applied).text;
    check(app.field(F::matrix_simulation_model).selected=="declared"&&
          std::ranges::any_of(app.field(F::matrix_simulation_model).options,[](const auto& item) {return item.id=="restart";})&&
          model.starts_with("Declared · flat · 0 Hz / 0 ms")&&
          model.find("Clock ±0 ppm")!=std::string::npos&&
          model.find("Observed carrier center 0 to 0 Hz")!=std::string::npos,
          "Matrix did not apply the declared Off oscillator and flat-channel controls");
    app.select_page(ui::Page::matrix_simulation);
    const auto& preview_action=matrix_page_action(C::matrix_preview,ui::Page::matrix_simulation);
    app.edit(F::matrix_message_bits,"");
    app.activate(preview_action);
    check(app.field(F::matrix_status).text=="Enter message text or transmit bits on Console",
          "Matrix preview substituted a hidden default word for the empty draft");
    app.edit(F::matrix_message_text,"t");
    app.activate(preview_action);
    const auto& preview_status=app.field(F::matrix_console_status).text;
    check(preview_status.starts_with(waveform)&&
          preview_status.find("Generating expected emitted TX")!=std::string::npos&&
          preview_status.find("Sim 2/2 words · closed")==std::string::npos,
          "Matrix hid the transmit preview behind a previous simulation outcome");
    const auto preview_deadline=std::chrono::steady_clock::now()+5s;
    while(app.field(F::matrix_status).text.starts_with("Generating expected emitted TX")&&
          std::chrono::steady_clock::now()<preview_deadline) {
        app.tick();
        std::this_thread::sleep_for(10ms);
    }
    check(app.field(F::matrix_status).text.starts_with("Expected TX preview generated"),
          "Matrix preview could not use the active Console text draft");
    app.edit(F::matrix_message_bits,"0010101101 0111100111");
    app.select_page(ui::Page::console);
    app.activate(matrix_console_command(C::matrix_replay));
    matrix::Profile replacement_profile;
    replacement_profile.waveform=automatic.profile.waveform==matrix::Waveform::mid_15_31
        ?matrix::Waveform::mid_15_62:matrix::Waveform::mid_15_31;
    app.select(F::matrix_profile,std::string(matrix::waveform_id(replacement_profile.waveform)));
    const auto& link_plan=app.field(F::matrix_link_plan).text;
    const auto& replay_status=app.field(F::matrix_console_status).text;
    check(link_plan.starts_with("Link settings accepted")&&
          link_plan.find(matrix::waveform_label(replacement_profile.waveform))!=std::string::npos&&
          replay_status.starts_with(waveform)&&
          replay_status.find("Sim 2/2 words · closed")!=std::string::npos&&
          replay_status.find("dB est")!=std::string::npos,
          "Matrix replay lost its geometry and estimate when a different link plan was accepted");
    app.select(F::matrix_hold,"2");
    check(app.field(F::matrix_hold).selected=="2"&&
          app.field(F::matrix_console_status).text.starts_with(waveform)&&
          app.field(F::matrix_console_status).text.find("dB est")!=std::string::npos,
          "Matrix replay lost its original link estimate when hold was edited");
    const auto& clear=matrix_console_command(C::matrix_clear_received);
    app.activate(clear);
    replacement_profile.cells_per_tone=2;
    check(!app.enabled(C::matrix_replay)&&
          app.field(F::matrix_console_status).text.starts_with(matrix_fsk_prefix(replacement_profile))&&
          app.field(F::matrix_console_status).text.find("dB est")==std::string::npos,
          "Matrix did not show the current manual waveform after clearing replay");
    // Retain the narrow receiver search when checking its rejection of 9 Hz.
    app.select(F::matrix_profile,"6.25");
    app.edit(F::matrix_carrier,"9");
    check(app.field(F::matrix_simulation_model).selected=="manual",
          "Editing simulation carrier did not select Manual");
    app.select_page(ui::Page::console);
    app.edit(F::matrix_link_loss,"153.5");
    app.activate(matrix_console_command(C::matrix_run_operation));
    check(app.field(F::matrix_carrier).text=="9","Automatic planning overwrote the explicit stress-test offset");
    finish_computation();
    const auto& rejected=app.field(F::matrix_console_status).text;
    if(rejected.find("Simulation failed: Carrier offset outside receiver search")==std::string::npos)
        throw std::runtime_error("Matrix did not diagnose the out-of-search offset: "+rejected);
    app.select_page(ui::Page::matrix_simulation);
    app.edit(F::matrix_carrier,"0.25");
    app.select_page(ui::Page::console);
    const auto& run=matrix_console_command(C::matrix_run_operation);
    app.activate(run);
    app.select_page(ui::Page::matrix_processing);
    check(app.control(clear).visible&&app.control(clear).enabled,
          "Matrix Clear was unavailable from Matrix Processing while DSP work was pending");
    app.activate(clear);
    app.select_page(ui::Page::console);
    const auto clear_deadline=std::chrono::steady_clock::now()+5s;
    do {
        app.tick();
        std::this_thread::sleep_for(10ms);
    } while(!app.enabled(C::matrix_run_operation)&&std::chrono::steady_clock::now()<clear_deadline);
    std::this_thread::sleep_for(50ms);
    app.tick();
    check(app.field(F::matrix_signals).records.empty()&&
          app.field(F::matrix_history_scroll).scroll.maximum==0&&!app.enabled(C::matrix_replay),
          "Discarded Matrix simulation work repopulated Clear received");
    app.edit(F::matrix_message_text,"t");
    app.activate(matrix_console_command(C::matrix_use_text_draft));
    check(app.field(F::matrix_message_bits).text=="1100001111",
          "Matrix did not restore the saved Console text draft for the next simulation");
    app.activate(run);
    finish_computation();
    const auto& outcome=app.field(F::matrix_console_status).text;
    if(outcome.find("Sim 1/1 words · closed")==std::string::npos)
        throw std::runtime_error("Matrix did not send and close one DATA word for t after Clear received: "+outcome);
    const auto replay_deadline=std::chrono::steady_clock::now()+6s;
    constexpr auto text_detail="Possible text\nBits: 1100001111\n";
    while(!app.field(F::matrix_signal_detail).text.starts_with(text_detail)&&
          std::chrono::steady_clock::now()<replay_deadline) {
        app.tick();
        std::this_thread::sleep_for(10ms);
    }
    check(app.field(F::matrix_signal_detail).text.starts_with(text_detail),
          "Matrix replay did not present t with its exact one-word capture after scored quiet");
    const auto& toggle=matrix_console_command(C::matrix_toggle_signal_text);
    const auto& readout=matrix_console_field(F::matrix_signal_detail);
    check(app.control(toggle).visible&&app.control(toggle).label=="Text","Completed Matrix text is unavailable");
    app.activate(toggle);
    check(app.field(F::matrix_signal_detail).text=="t"&&app.control(readout).label=="Possible text"&&
          app.control(toggle).label=="Info","Received Matrix content was mixed with trusted diagnostics");
    app.activate(toggle);
    check(app.control(readout).label=="Signal details"&&app.field(F::matrix_signal_detail).text.starts_with(text_detail),
          "Matrix did not restore the exact-bit view");
    const auto signal_id=app.field(F::matrix_signals).records.back().id;
    check(app.field(F::matrix_history_scroll).scroll.maximum>0,"Matrix mode-change fixture has no plot history");
    app.select(F::matrix_scope_view,"transmit");
    app.select(F::matrix_source,"live");
    app.select(F::matrix_source,"simulation");
    check(app.field(F::matrix_history_scroll).scroll.maximum==0&&!app.enabled(C::matrix_replay)&&
          app.field(F::matrix_scope_view).selected=="auto"&&
          app.bitmap(matrix_bitmap(ui::Bitmap::matrix_scope),256).caption.starts_with("Waiting for received IQ samples")&&
          app.bitmap(matrix_bitmap(ui::Bitmap::matrix_detector_phase),256).caption=="Waiting for receipt"&&
          app.field(F::matrix_signals).records.size()==1&&app.field(F::matrix_signals).records.back().id==signal_id,
          "Switching to Matrix Simulation left stale plots or removed closed message history");
    app.select(F::matrix_scope_view,"transmit");
    check(app.field(F::matrix_history_scroll).scroll.maximum==0&&
          app.bitmap(matrix_bitmap(ui::Bitmap::matrix_scope),256).caption.find("ending at sample 0")!=std::string::npos,
          "Switching to Matrix Simulation retained stale transmit plots");
    matrix_received_text_double_click_copy(app,signal_id);
    app.select_page(ui::Page::console);
    // Preserve this historical 6.25 Hz plan for the stationary control.
    // Its 30 MHz ppm envelope by itself is wider than the projection.
    app.edit(matrix_console_field(F::matrix_link_command),
        "--rf-oscillator ic-7100 --shift 30000000 --spread-preset hf-midlatitude-moderate --experimental-daily-carrier");
    app.activate(matrix_console_command(C::matrix_load_link_command));
    app.select(F::matrix_simulation_model,"stationary");
    app.activate(run);
    finish_computation();
    const auto& stationary=app.field(F::matrix_simulation_applied).text;
    check(stationary.starts_with("Stationary control · Gaussian rays · 0.5 Hz / 1 ms")&&
          stationary.find("±1 ppm independent")!=std::string::npos&&
          stationary.find("Observed carrier center ")!=std::string::npos&&
          app.field(F::matrix_console_status).text.find("Sim 1/1 words · closed")!=std::string::npos,
          "Matrix stationary simulation did not use and report the accepted RF oscillator and HF spread");
    app.close();
}
}

int main(int argc,char* argv[]) {
    try {
        if(argc==2&&std::string_view(argv[1])=="--message-history") {
            provisional_message_history();
            utc_message_history_reacquires_after_a_gap();
            interrupted_satellite_history();
            matrix_private_message_history();
            std::cout<<"Matrix signal history and interruption checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--message-copy") {
            matrix_applied_link_simulation_reports_scored_outcome();
            std::cout<<"Matrix received text double-click copy passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--glide") {
            matrix_console_preserves_planned_pulse();
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--console-plans") {
            matrix_console_applies_only_supported_plans();
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--pass-use") {
            matrix_pass_use_controls();
            matrix_satellite_no_pass_diagnostics();
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--station-fhss") {
            matrix_fhss_controls_and_link_round_trip();
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--waterfall") {
            interleaved_waterfall_uses_physical_tone_times();
            receive_spectrum_maps_full_cell_fft_and_retains_live_floor();
            waterfall_interruptions_are_visible();
            waterfall_newest_row_and_physical_marker();
            simulation_through_application();
            std::cout<<"Matrix waterfall history and interruption checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--private-long-replay") {
            matrix_private_message_workflow(true);
            std::cout<<"Long Matrix private message replay passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--private-message") {
            matrix_private_message_history();
            matrix_private_message_workflow();
            std::cout << "Matrix private message GUI workflow passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--fec-channel") {
            matrix_console_fec_channels();
            std::cout << "Matrix Console FEC channel checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--overlap") {
            matrix_test_suite_runs_the_accepted_spread_plans();
            std::cout << "Matrix Test Suites overlap selection and replay passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--suite-fhss") {
            matrix_suite_fhss_runs();
            matrix_suite_interference_runs();
            std::cout << "Matrix FHSS simulation and interference planning passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--false-admissions") {
            matrix_false_admission_suites();
            std::cout << "Matrix False Admissions panel, planning and cancellation passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--eme-controls") {
            matrix_transmit_rejects_invalid_configuration();
            matrix_eme_auto_capture_keeps_the_declared_reference();
            matrix_console_applies_link_presets();
            matrix_console_applies_rf_and_doppler_presets();
            std::cout << "Matrix EME Console checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--link-presets") {
            matrix_console_applies_link_presets();
            std::cout << "Matrix Console link preset checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--eme-lead-in") {
            matrix_console_simulates_eme_lead_in();
            std::cout << "Matrix EME Console lead-in replay passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--eme-auto-tuning") {
            matrix_console_simulates_automatic_eme_tuning();
            std::cout << "Matrix EME Console automatic tuning replay passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--eme-suite") {
            matrix_eme_suite_acquires_after_a_missed_sweep();
            std::cout << "Matrix EME Test Suite replay passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--sub9") {
            sub9_waterfall_preserves_millihertz_and_physical_time();
            sub9_decoded_scope_shows_measured_tone_excerpts();
            matrix_console_applies_sub9_carrier_presets();
            matrix_console_applies_sub9_link_budget_presets();
            std::cout << "Matrix Sub9 GUI checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--sub9-suites") {
            matrix_test_to_fail_keeps_only_distinct_failures();
            matrix_sub9_test_suites();
            std::cout << "Matrix Sub9 Test Suites checks passed\n";
            return 0;
        }
        provisional_message_history();
        received_data_duration();
        matrix_auxiliary_history();
        utc_message_history_reacquires_after_a_gap();
        interrupted_satellite_history();
        fast_waveform_history_and_axes();
        wide_if_waterfall_shows_both_carrier_edges();
        matrix_waterfall_includes_measured_carriers();
        matrix_carriers_do_not_change_data_contrast();
        matrix_waterfall_carrier_band_visibility();
        guarded_waterfall_marks_received_tone();
        waterfall_palette_preserves_fixed_power_scales();
        long_waterfall_scale_keeps_weak_tone_visible();
        receive_spectrum_keeps_noise_scale_and_guarded_frequency_bins();
        replay_waterfall_extends_its_scale_for_strong_measured_bins();
        live_waterfall_adapts_high_contrast_without_recoloring_history();
        long_live_waterfall_averages_weak_tones_in_linear_power();
        long_live_waterfall_rebuilds_recent_average_after_scrollback_replacement();
        receive_spectrum_integrates_compressed_time_in_power();
        receive_spectrum_maps_full_cell_fft_and_retains_live_floor();
        sub9_waterfall_preserves_millihertz_and_physical_time();
        sub9_decoded_scope_shows_measured_tone_excerpts();
        sparse_waterfall_preserves_elapsed_time_and_plane();
        waterfall_interruptions_are_visible();
        waterfall_newest_row_and_physical_marker();
        waterfall_uses_each_detector_clock_fit();
        interleaved_waterfall_uses_physical_tone_times();
        sampled_replay_keeps_captures_for_message_seek();
        messages_and_waterfall_share_event_coordinates();
        message_seek_inside_live_capture_row();
        decoded_excerpts_share_the_long_detector_timeline();
        live_capture_timeline();
        long_live_iq_history();
        plot_zoom_keeps_the_inspected_capture_time();
        iq_scope_keeps_its_time_scale();
        tone_scope_displays_the_measured_fixed_if();
        automatic_scope_tracks_visible_tones();
        replay_retains_scored_tones_beyond_detector_ring();
        live_is_the_default();
        matrix_console_preserves_planned_pulse();
        matrix_transmit_rejects_invalid_configuration();
        matrix_console_key_workflow();
        matrix_private_message_history();
        matrix_private_message_workflow();
        matrix_pass_use_controls();
        matrix_satellite_no_pass_diagnostics();
        matrix_clock_sync_controls();
        matrix_carrier_console_controls();
        matrix_fhss_controls_and_link_round_trip();
        matrix_console_fec_channels();
        matrix_console_qr_preview_tracks_text_draft();
        matrix_console_applies_only_supported_plans();
        matrix_console_applies_sub9_carrier_presets();
        matrix_console_applies_sub9_link_budget_presets();
        matrix_eme_auto_capture_keeps_the_declared_reference();
        matrix_console_applies_link_presets();
        matrix_console_applies_rf_and_doppler_presets();
        matrix_receiver_assignments_expire_by_wall_time();
        matrix_test_suite_checks_data_and_scored_quiet();
        matrix_eme_suite_acquires_after_a_missed_sweep();
        matrix_test_suite_admits_long_cases_with_headroom();
        matrix_false_admission_suites();
        matrix_suite_fhss_runs();
        matrix_suite_interference_runs();
        matrix_test_suite_runs_the_accepted_spread_plans();
        matrix_test_to_fail_keeps_only_distinct_failures();
        matrix_sub9_test_suites();
        matrix_applied_link_simulation_reports_scored_outcome();
        simulation_through_application();
        std::cout << "Matrix GUI Application checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
