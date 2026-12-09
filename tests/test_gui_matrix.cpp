#include "../src/gui/application.hpp"
#include "../src/gui/matrix/controller.hpp"
#include "../src/gui/matrix/message_history.hpp"
#include "../src/gui/matrix/tone_scope.hpp"
#include "../src/gui/matrix/waterfall.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <thread>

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
    const Bytes text{'A',' ','e'};
    const auto words=encode_message(MessageKind::text,text);
    Receipt receipt;
    const auto receive=[&](Decision decision,std::optional<std::uint16_t> word={}) {
        receipt.decision=decision;
        receipt.payload=word;
        receipt.first_sample=receipt.ordinal*cell_samples;
        history.accept(receipt,signals,detail);
        ++receipt.ordinal;
    };
    std::string exact_text_bits;
    for (const auto word:words) {
        receive(Decision::data,word);
        for (int bit=9;bit>=0;--bit) exact_text_bits+=((word>>bit)&1u)?'1':'0';
        check(signals.records.size()==1,"Matrix history did not show an incoming row after the first word");
    }
    check(detail.text.find(exact_text_bits)!=std::string::npos && detail.text.find("A e")==std::string::npos,
          "Matrix history decoded text before a scored quiet or lost the exact wire bits");
    const auto incoming_id=signals.records.front().id;
    receive(Decision::quiet);
    check(detail.text.find("Text · A e")!=std::string::npos &&
          detail.text.find(exact_text_bits)!=std::string::npos && signals.records.front().id==incoming_id,
          "Matrix history did not show checksum-validated text on the first quiet slot");
    receive(Decision::complete);
    check(signals.records.size()==1 && signals.records.front().id==incoming_id &&
          detail.text.find(exact_text_bits)!=std::string::npos,
          "Confirming Matrix quiet duplicated the provisional message");

    receive(Decision::data,0x2a5);
    check(signals.records.size()==2&&detail.text.find("1010100101")!=std::string::npos,
          "Matrix history did not show the exact first raw word");
    history.erase_selected(signals,detail);
    receive(Decision::data,0x2a5);
    receive(Decision::complete);
    check(signals.records.size()==1&&signals.records.front().id==incoming_id,
          "Deleting an incoming Matrix episode did not suppress its remaining words");

    auto corrupted=words;
    corrupted.front()^=0x200;
    for (const auto word:corrupted) receive(Decision::data,word);
    receive(Decision::complete);
    check(signals.records.size()==2 && detail.text.starts_with("Raw bits · 40\nBits: "),
          "Matrix history did not retain raw bits when the text checksum failed");

    const auto filtered=encode_message(MessageKind::text,Bytes{'<','A','>'});
    for (const auto word:filtered) receive(Decision::data,word);
    receive(Decision::complete);
    check(signals.records.size()==3 && detail.text.starts_with("Text · _A_\nBits: "),
          "Matrix one-slot text display bypassed the received-text filter");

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
    receive(Decision::data,5);
    receive(Decision::complete);
    check(signals.records.size()==1 && detail.text.starts_with("Raw bits · 10\nBits: 0000000101"),
          "Matrix history did not display the next episode after clearing the prior one");

    receive(Decision::data,0x155);
    history.gap(signals,detail);
    receive(Decision::data,0x2a5);
    receive(Decision::complete);
    check(detail.text.find("incomplete · input gap")!=std::string::npos &&
          detail.text.find("01010101011010100101")!=std::string::npos,
          "Matrix history lost observed bits around a gap or reported the incomplete episode as decoded");
}

void guarded_waterfall_marks_received_tone() {
    matrix::Profile profile;
    profile.position_pool = matrix::PositionPool::hf_guarded_128;
    const auto begin = profile.position_begin();
    const auto width = static_cast<unsigned>(profile.position_count());
    constexpr unsigned tone = 32;
    auto receipt = std::make_shared<matrix::Receipt>();
    receipt->decision = matrix::Decision::data;
    receipt->detector.resize(1);
    receipt->detector.front().position = static_cast<int>(begin + tone);
    matrix_ui::Waterfall waterfall;
    waterfall.set_position_range(begin, width);
    waterfall.push(receipt);

    BitmapImage detector(width, 3);
    const auto paint = [&](BitmapImage& image) {
        waterfall.source().paint(full_bitmap_request(width, 3, false, true),
            [&](unsigned x, unsigned y, PixelBlock block) { image.blit(x, y, block); });
    };
    paint(detector);
    waterfall.set_view(matrix_ui::WaterfallView::fft_power);
    BitmapImage power(width, 3);
    paint(power);
    const auto marker = 3 * tone;
    check(!std::equal(detector.pixels().begin() + marker, detector.pixels().begin() + marker + 3,
                      power.pixels().begin() + marker),
          "Matrix waterfall lost the received tone marker in the guarded frequency pool");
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

const ui::Control& matrix_console_command(ui::Command command) {
    return matrix_page_action(command, ui::Page::console);
}

void tone_scope_shows_two_display_cycles() {
    using namespace datapump::matrix;
    ScopeTone tone;
    tone.end_sample=cell_samples;
    tone.position=176;
    tone.coherence=1;
    tone.iq.fill(Sample{1,0});
    constexpr unsigned width=160,height=60;
    const auto render=[](const ScopeTone& observed) {
        BitmapImage image(width,height);
        matrix_ui::transmit_tone_scope_source({observed},cell_samples,cell_samples)
            .paint(full_bitmap_request(width,height,false,true),
                   [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        return image;
    };
    const auto has_i=[](const BitmapImage& image,unsigned x,unsigned first,unsigned last) {
        for(auto y=first;y<last;++y) {
            const auto pixel=(y*width+x)*3;
            const auto& data=image.pixels();
            if(data[pixel]==144&&data[pixel+1]==200&&data[pixel+2]==152)return true;
        }
        return false;
    };
    const auto coherent=render(tone);
    check(has_i(coherent,2,25,28)&&has_i(coherent,41,56,60)&&
          has_i(coherent,82,25,28)&&has_i(coherent,121,56,60)&&!has_i(coherent,62,25,28),
          "Matrix tone display did not draw two cycles from a constant measured complex envelope");
    std::fill(tone.iq.begin()+3,tone.iq.end(),Sample{.25f,0});
    const auto faded=render(tone);
    check(has_i(faded,2,25,28)&&!has_i(faded,82,25,28)&&has_i(faded,82,35,42),
          "Matrix display cycles hid a fade in the measured tone envelope");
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
    tone.iq.fill(Sample{.5f,.25f});
    waterfall.push(std::move(receipt));
    check(waterfall.tone_caption(true).starts_with("Captured IQ"),"Auto scope used a tone past the selected time");
    CaptureRow later;
    later.first_sample=cell_samples;
    waterfall.push_live(later);
    check(waterfall.tone_caption(true).starts_with("Tone 1 · coherence 100%"),
          "Auto scope did not switch to a measured tone in view");

    later.first_sample=2*cell_samples+waterfall.scope_window_samples();
    later.gap_before=true;
    waterfall.push_live(later);
    check(waterfall.tone_caption(true).starts_with("Captured IQ"),"Auto scope held on to an expired tone");
    waterfall.select_row(1);
    check(waterfall.tone_caption(true).starts_with("Tone 1 · coherence 100%"),
          "Auto scope did not restore tones when scrolling back to their interval");
}

void live_is_the_default() {
    using F=ui::Field;
    using C=ui::Command;
    Application app({});
    app.select(F::fast_mode,"matrix");
    check(app.field(F::matrix_source).selected=="live" &&
          !app.control(matrix_console_command(C::matrix_start)).visible,
          "Matrix live reception still depends on the Start button");
    check(app.field(F::matrix_gpu).checked,"Matrix adaptive compute is disabled by default");
    app.toggle(F::matrix_gpu,false);
    check(!app.field(F::matrix_gpu).checked && !app.field(F::matrix_compute).enabled,
          "GPU off did not force CPU selection");
    app.toggle(F::matrix_gpu,true);
    check(app.field(F::matrix_compute).enabled,"GPU on did not restore the Compute filter");

    unsigned acquire_attempts=0;
    matrix_ui::Controller receiver([&] {++acquire_attempts;return false;},
        [] {return std::optional{Crypto::amateur()};});
    receiver.selected(true);
    receiver.poll();
    check(acquire_attempts==1&&receiver.field(F::matrix_status).text.find("Waiting for the audio device")!=std::string::npos,
          "Selecting Matrix did not try to acquire live audio automatically");
    receiver.selected(false);
    receiver.poll();
    check(acquire_attempts==1,"A deselected Matrix receiver retried the audio device");
    receiver.close();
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
    const auto& browser=matrix_console_field(ui::Field::matrix_signals);
    const auto& remove=matrix_console_command(ui::Command::matrix_delete_signal);
    const auto& clear=matrix_console_command(ui::Command::matrix_clear_received);
    check(std::ranges::none_of(ui::matrix_screen(),[](const auto& control) {
        return control.field==ui::Field::matrix_editor_mode;
    }),"Matrix still declares a message format dropdown");

    for (const auto [width, height] : {
             std::pair{app.window_sizing().min_width, app.window_sizing().min_height},
             std::pair{app.window_sizing().width, app.window_sizing().height},
             std::pair{900, 720}}) {
        const auto scope_frame = app.control_layout(scope, width, height, controls).frame;
        const auto scope_choice = app.control_layout(scope_view,width,height,controls);
        const auto waterfall_frame = app.control_layout(waterfall, width, height, controls).frame;
        const auto scroll_layout = app.control_layout(scrollbar,width,height,controls);
        const auto phase_frame = app.control_layout(phase, width, height, controls).frame;
        const auto decision_frame = app.control_layout(decision, width, height, controls).frame;

        check(scope_frame.w >= width - 2 * ui::margin - 32,
              "Matrix Console scope is not full width");
        check(scope_frame.y + scope_frame.h <= waterfall_frame.y,
              "Matrix Console scope is not above the waterfall");
        check(scope_choice.frame.x==scope_frame.x && scope_choice.frame.w<=160 && !scope_choice.has_label &&
              scope_choice.frame.y<=scope_frame.y && scope_choice.frame.y+scope_choice.frame.h>scope_frame.y &&
              scope_choice.frame.y+scope_choice.frame.h<scope_frame.y+scope_frame.h/3,
              "Matrix scope choice is not compact and aligned to the scope's upper-left edge");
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
              browser_frame.y+browser_frame.h<=scope_choice.frame.y,
              "Matrix transmit editors, received browser and scope are out of order");
        check(remove_frame.y==clear_frame.y && remove_frame.y+remove_frame.h<=browser_frame.y &&
              remove_frame.x+remove_frame.w<=clear_frame.x && clear_frame.x+clear_frame.w==browser_frame.x+browser_frame.w,
              "Matrix history actions are not in the upper-right browser header");
        check(decision_frame.x >= phase_frame.x &&
              decision_frame.y == waterfall_frame.y &&
              phase_frame.y >= decision_frame.y + decision_frame.h,
              "Matrix Console decision and phase inspector are out of order");
        check(phase_frame.x + phase_frame.w <= width - ui::margin &&
              decision_frame.x + decision_frame.w <= width - ui::margin,
              "Matrix Console inspector extends beyond the application window");
    }
}

void simulation_through_application() {
    using F = ui::Field;
    using C = ui::Command;
    Application app({.simulation_only = true});

    app.select(F::fast_mode, "matrix");
    check(app.field(F::fast_mode).selected == "matrix" &&
          app.field(F::fast_mode).options.size() >= 4,
          "Matrix Modem is missing from the modem dropdown");
    check(app.page() == ui::Page::console,
          "Selecting Matrix Modem did not open its Console");
    app.start();
    check(app.simulation_startup().ready,
          "Matrix simulation should start in simulation-only mode");
    const auto tabs = app.tab_layout(900, 720);
    check(std::ranges::any_of(tabs, [](const auto& tab) {
        return tab.page == ui::Page::matrix_simulation && tab.visible && tab.frame.x + tab.frame.w < 900;
    }), "Matrix simulation tab is outside the normal window");

    const auto& operation = matrix_console_field(F::matrix_source);
    const auto operation_view = app.control(operation);
    check(operation_view.visible && operation_view.state.selected == "simulation",
          "Matrix operation is not available on Console");
    check(app.control(matrix_console_field(F::matrix_results)).visible &&
          app.control(matrix_console_field(F::matrix_status)).visible,
          "Matrix receiver results and status are not visible on Console");
    check(app.control(matrix_console_command(C::matrix_play)).visible &&
          app.control(matrix_console_command(C::matrix_pause)).visible &&
          app.control(matrix_console_command(C::matrix_replay)).visible &&
          app.control(matrix_console_command(C::matrix_follow)).visible,
          "Matrix replay controls are not visible on Console");
    check(std::ranges::none_of(operation_view.state.options, [](const auto& option) {
        return option.id == "live" && option.enabled;
    }), "Simulation-only frontend offered Matrix live audio on Console");

    const auto& setup = matrix_control(F::matrix_source);
    const auto setup_view = app.control(setup);
    check(setup_view.visible && setup_view.state.selected == "simulation",
          "Matrix setup operation is not selected and visible");
    check(app.field(F::matrix_profile).selected == "hf" &&
          app.field(F::matrix_key).selected == "key:WARNING-Amateur" &&
          app.field(F::matrix_payload).text == "173" &&
          app.field(F::matrix_compute).selected == "automatic",
          "Matrix declared defaults changed unexpectedly");

    // Keep the GUI regression small with one word, one copy and a flat channel.
    app.select_page(ui::Page::matrix_setup);
    app.select(F::matrix_compute, "cpu");
    app.select(F::matrix_copies, "1");

    app.select_page(ui::Page::matrix_simulation);
    app.select(F::matrix_channel, "flat");
    app.edit(F::matrix_words, "173");
    app.edit(F::matrix_arrival, "0");
    app.edit(F::matrix_carrier, "0");
    app.edit(F::matrix_drift, "0");
    app.edit(F::matrix_spread, "0");
    const auto& tx_preview_control = matrix_page_action(C::matrix_preview, ui::Page::matrix_simulation);
    check(app.control(tx_preview_control).visible,
          "Matrix emitted TX preview is not available on the simulation page");
    app.select_page(ui::Page::console);
    const auto& text_editor=matrix_console_field(F::matrix_message_text);
    const auto& bits_editor=matrix_console_field(F::matrix_message_bits);
    check(app.control(bits_editor).visible && app.field(F::matrix_quiet_slots).selected=="1",
          "Matrix Console should show the editable transmit bits and default to one quiet slot");
    app.edit(text_editor,"A");
    check(app.field(F::matrix_message_bits).text.starts_with("1111101000 ")&&
          app.control(text_editor).label.ends_with(" →")&&!app.control(bits_editor).label.ends_with(" →"),
          "Matrix did not show the proposed wire bits or select the text draft");
    app.edit(bits_editor,"00101011x");
    check(app.control(bits_editor).label.ends_with("Use 0 or 1 →"),
          "Matrix did not identify a non-binary transmit edit");
    app.edit(bits_editor,"00101011 0");
    check(app.field(F::matrix_editor_mode).selected=="bits" && app.control(bits_editor).label.ends_with("incl. 1 pad →"),
          "Editing Matrix transmit bits did not switch the draft to Raw and show the wire padding");
    app.activate(matrix_console_command(C::matrix_use_text_draft));
    check(app.field(F::matrix_message_bits).text.starts_with("1111101000 ")&&app.control(text_editor).label.ends_with(" →"),
          "Matrix lost the text draft when returning to it");
    app.activate(matrix_console_command(C::matrix_use_bits_draft));
    check(app.field(F::matrix_message_bits).text=="00101011 0"&&app.control(bits_editor).label.ends_with(" →"),
          "Matrix lost the raw draft when returning to it");
    check(app.control(matrix_console_command(C::matrix_start)).visible,
          "Matrix receiver action is not visible on Console");
    app.select(F::matrix_playback, "fit3");
    console_detector_layout(app);
    const auto& scope_view=matrix_console_field(F::matrix_scope_view);
    check(app.field(F::matrix_scope_view).selected=="auto","Matrix scope does not default to Auto");
    app.select(scope_view,"transmit");
    app.activate(matrix_console_command(C::matrix_start));
    check(app.field(F::matrix_status).text == "Matrix simulation running",
          "Matrix simulation did not start through Application");

    const auto& waterfall = matrix_bitmap(ui::Bitmap::matrix_waterfall);
    const auto& scope = matrix_bitmap(ui::Bitmap::matrix_scope);
    check(app.control(waterfall).visible,
          "Matrix waterfall is not visible on Console");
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
    while (std::chrono::steady_clock::now() < deadline && app.field(F::matrix_status).text != completed) {
        app.tick();
        if (!observed_decision &&
            app.field(F::matrix_decision).text.find("DATA accepted · word 172\nOrdinal 0") != std::string::npos) {
            observed_decision = true;
            auto current = app.bitmap(waterfall, 256);
            if (current.caption.find("Position ") != std::string::npos)
                observed_data = std::move(current);
            const auto& phase = matrix_bitmap(ui::Bitmap::matrix_detector_phase);
            observed_phase = app.bitmap(phase, 256);
            check(app.field(F::matrix_scope_view).selected=="auto"&&app.control(scope_view).enabled&&
                  app.control(scope).label=="Observed IQ trace"&&app.control(waterfall).label=="Detector waterfall",
                  "Matrix did not restore receive streaming after simulated transmission ended");
            check(app.bitmap(scope,640).caption.find("coherence ")!=std::string::npos,
                  "Matrix Auto scope did not show decoded tones from the received word");
            app.select(scope_view,"tones");
            observed_tones=app.bitmap(scope,640);
            app.select(scope_view,"input");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.field(F::matrix_status).text == completed &&
          app.field(F::matrix_results).text.find("word 172") != std::string::npos &&
          app.field(F::matrix_results).text.find("1 scored quiet slot") != std::string::npos,
          "Matrix simulation did not complete its receiver stream and quiet-slot closure");
    check(app.field(F::matrix_signals).records.size()==1 &&
          app.field(F::matrix_signal_detail).text.find("0010101100")!=std::string::npos,
          "Matrix Console did not receive the edited raw message and its final zero padding");
    check(app.field(F::matrix_decision).text.starts_with("Message complete\nOrdinal "),
          "Matrix Console did not show the latest completion receipt after one quiet slot");
    check(app.field(F::matrix_processing).text.find("CPU assignments") != std::string::npos &&
          app.field(F::matrix_processing).text.find("workers") != std::string::npos &&
          app.field(F::matrix_processing).text.find("samples") != std::string::npos,
          "Matrix processing summary did not publish CPU assignment work");

    check(observed_decision && observed_data && observed_data->revision > 0,
          "Matrix simulation did not publish detector rows to the waterfall");
    check(observed_phase && observed_phase->revision > 0 &&
          observed_phase->caption.find("Phase") != std::string::npos,
          "Matrix phase plot did not render the admitted DATA receipt during replay");
    check(observed_tones && observed_tones->caption.find("coherence ")!=std::string::npos &&
          observed_tones->caption.find("I/Q around fitted tones")!=std::string::npos,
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
    check(app.bitmap(scope, 256).caption.find("6.14 s window · 5.12 s recorded · full configured word") != std::string::npos,
          "Matrix IQ scope did not retain a complete received word in replay");
    const auto& scrollbar=matrix_console_field(F::matrix_history_scroll);
    const auto newest=app.field(F::matrix_history_scroll).scroll.maximum;
    check(newest>0 && app.field(F::matrix_history_scroll).scroll.position==newest,
          "Matrix waterfall was not following the latest observation");
    app.scroll(scrollbar,0,true);
    check(app.field(F::matrix_history_scroll).scroll.position==0 &&
          app.field(F::matrix_decision).text.starts_with("DATA accepted · word 172"),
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
    check(quiet_phase.caption == "Scored absence",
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

    app.select(scope_view,"transmit");
    const auto tx_scope=app.bitmap(scope,640);
    const auto tx_waterfall=app.bitmap(waterfall,256);
    check(tx_scope.title=="TX tone trace"&&tx_scope.caption.starts_with("Simulated TX source")&&
          tx_scope.caption.find("coherence 100%")!=std::string::npos&&
          tx_scope.caption.find("ending at sample 16384")!=std::string::npos&&
          tx_waterfall.title=="TX waterfall"&&tx_waterfall.caption.starts_with("Simulated TX source"),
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
          !app.control(clear).enabled,"Matrix Clear received did not clear all records and detail");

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
    check(app.bitmap(scope,640).caption==tx_scope.caption,
          "The standalone TX preview replaced the retained transmitted-message scope");
    app.select(scope_view,"input");
    app.activate(matrix_console_command(C::matrix_replay));
    check(app.field(F::matrix_results).text.find("MESSAGE COMPLETE") == std::string::npos &&
          app.bitmap(phase, 256).caption == "Waiting for receipt",
          "Matrix replay inherited an earlier completion decision");

    app.select(scope_view,"tones");
    app.select(scope_view,"transmit");
    const auto& start=matrix_console_command(C::matrix_start);
    app.activate(start);
    app.activate(matrix_console_command(C::matrix_cancel));
    const auto cancel_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(std::chrono::steady_clock::now()<cancel_deadline&&!app.control(scope_view).enabled) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.control(start).enabled&&app.control(scope_view).enabled&&
          app.field(F::matrix_scope_view).selected=="tones"&&app.control(scope).label=="Observed IQ trace"&&
          app.control(waterfall).label=="Detector waterfall",
          "Matrix cancellation left the transmitted plots active or lost the receive tone preference");

    app.select(F::fast_mode, "robust");
    check(app.field(F::fast_mode).selected == "robust" &&
          !app.control(waterfall).visible &&
          app.field(F::matrix_payload).text == "173",
          "Switching away from Matrix did not hide its surface or retain its draft");
    app.close();
}
}

int main() {
    try {
        provisional_message_history();
        guarded_waterfall_marks_received_tone();
        live_capture_timeline();
        long_live_iq_history();
        iq_scope_keeps_its_time_scale();
        tone_scope_shows_two_display_cycles();
        automatic_scope_tracks_visible_tones();
        live_is_the_default();
        simulation_through_application();
        std::cout << "Matrix GUI Application checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
