#define DATAPUMP_FLTK_ADAPTER_TEST
#include "../src/gui/backend_fltk.cpp"
#include "gui_extension_fixture.hpp"
#include "overlay_fixture.hpp"
#include "fixture_keyfile.hpp"
#include "../src/gui/legacy/plots.hpp"
#include "../src/gui/legacy/presentation.hpp"
#include "../src/gui/satellite_scale.hpp"
#include "fast/clock_command.hpp"
#include "fast/clock_control.hpp"
#include "local_access.hpp"
#include "fast/screen.hpp"
#include "datapump/fast/amateur_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/session.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/tuning.hpp"
#include <array>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <numbers>
#include <random>
#include <sstream>
#include <FL/Fl_Image_Surface.H>
#include <FL/Fl_Tooltip.H>
#ifdef __linux__
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#endif

namespace {
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
void NativeApp::verify_disabled_editor_presentation() {
    application.select(ui::Field::fast_mode,"matrix");
    const auto found=std::find_if(bindings.begin(),bindings.end(),[](const auto& b){return b->control->field==ui::Field::matrix_link_carrier;});
    require(found!=bindings.end()&&(*found)->input,"FLTK carrier editor missing");
    auto& b=**found;auto& state=const_cast<ui::FieldState&>(application.field(ui::Field::matrix_link_carrier));
    const auto saved=state;const auto revision=application.revision();
    const auto present=[&]{apply_binding(b,binding_presentation(application,*b.control,b.menu_items,window->w(),window->h(),b.declarations));};
    state.text="1500 Hz";state.display_text="choice label";state.disabled_text="201.5 kHz";state.enabled=false;present();
    require(std::string_view(b.input->value())=="201.5 kHz"&&!b.input->active_r(),
        "FLTK disabled editor did not display its effective value");
    b.input->do_callback();
    require(state.text=="1500 Hz"&&state.display_text=="choice label"&&application.revision()==revision,
        "FLTK disabled presentation generated an edit or changed configured values");
    b.input->value("stale native text");b.input->synchronize();
    require(std::string_view(b.input->value())=="201.5 kHz","FLTK synchronization discarded disabled presentation");
    state.disabled_text="301.5 kHz";present();
    require(std::string_view(b.input->value())=="301.5 kHz","FLTK ignored a subsequent disabled value");
    state.enabled=true;present();
    require(std::string_view(b.input->value())=="1500 Hz","FLTK enabled editor retained its presentation override");
    state.enabled=false;state.disabled_text.clear();present();
    require(std::string_view(b.input->value())=="1500 Hz"&&application.revision()==revision,
        "FLTK withdrawing presentation did not restore configured text silently");
    state.enabled=true;state.transient_text="14.02 MHz";present();
    const auto cursor=b.input->insert_position(),mark=b.input->mark();
    require(b.input->showing_transient()&&std::string_view(b.input->value())=="1500 Hz"&&
        b.input->insert_position()==cursor&&b.input->mark()==mark,
        "FLTK transient readout changed the configured editor");
    auto* previous_focus=Fl::focus();
    Fl::focus(b.input);
    require(!b.input->showing_transient()&&std::string_view(b.input->value())=="1500 Hz",
        "FLTK focused editor did not expose its configured value");
    Fl::focus(previous_focus);
    state.transient_text.clear();present();
    require(!b.input->showing_transient()&&std::string_view(b.input->value())=="1500 Hz"&&
        application.revision()==revision,"FLTK transient readout was retained or generated an edit");
    state=saved;present();
}
void disabled_editor_presentation() {
    Launch launch;launch.simulation=true;NativeApp app(launch);app.verify_disabled_editor_presentation();
}
void NativeApp::verify_transceiver_bar() {
    using F=ui::Field;
    const auto bar=std::ranges::find_if(bindings,[](const auto& b){
        return b->control->bitmap==ui::Bitmap::satellite_tuning_bar;
    });
    require(bar!=bindings.end()&&(*bar)->bitmap,"Missing native tuning bar");
    auto* plot=(*bar)->bitmap;
    const auto gain=std::ranges::find_if(bindings,[](const auto& b){return b->control->field==F::transceiver_gain;});
    require(gain!=bindings.end()&&(*gain)->choice,"Missing native antenna gain selector");
    auto* antenna=(*gain)->choice;
    const auto rig=std::ranges::find_if(bindings,[](const auto& b){return b->control->field==F::transceiver_radio;});
    require(rig!=bindings.end()&&(*rig)->choice,"Missing native radio selector");
    auto* radios=(*rig)->choice;
    require(!plot->visible_r()&&!antenna->visible_r(),"Satellite controls covered ordinary station controls");
    for(const bool developer:{false,true,false}) {
        application.toggle(F::developer_mode,developer);apply();
        require(radios->visible_r()&&radios->size()==static_cast<int>(application.field(F::transceiver_radio).options.size()+1)&&
                developer==(radios->size()>3&&radios->text(2)&&std::string_view(radios->text(2))=="ATS Mini V4 (unsupported)"),
                "Unsupported ATS radio menu entry should follow Developer mode");
        for(const auto field:{F::transceiver_fhss_lower,F::transceiver_fhss_upper}) {
            const auto entry=std::ranges::find_if(bindings,[&](const auto& b){return b->control->field==field;});
            require(entry!=bindings.end()&&(*entry)->input&&(*entry)->suggestions&&
                    bool((*entry)->input->visible_r())==developer&&
                    bool((*entry)->suggestions->visible_r())==developer,
                    "FHSS editable menus should follow Developer mode");
            if(developer)require((*entry)->suggestions->size()==(field==F::transceiver_fhss_lower?2:3)&&
                    (*entry)->input->w()>=40,"FHSS preset count or editable width is wrong");
        }
    }
    application.select_page(ui::Page::matrix_satellite);
    application.select(F::satellite_target,"mode-0");
    application.select(F::satellite_operation,"track");
    const auto verify=[&] {
        apply();window->wait_for_expose();window->redraw();Fl::flush();
        const auto tabs=application.tabs_bounds(window->w(),window->h());
        require(antenna->visible_r()&&antenna->active_r()&&(*gain)->label->visible_r()&&
                antenna->x()+antenna->w()<=plot->x()&&antenna->y()>=plot->y()&&
                antenna->y()+antenna->h()<=plot->y()+plot->h()&&antenna->text()&&
                std::string_view(antenna->text())=="Auto","Auto antenna gain missing or overlapping the tuning scale");
        const auto tuning=std::ranges::find_if(bindings,[](const auto& b){
            return b->control->field==F::transceiver_tuning;
        });
        const auto clear=ui::DesktopLayout(window->w(),window->h())[ui::Slot::clear];
        require(tuning!=bindings.end()&&(*tuning)->input&&(*tuning)->input->visible_r()&&
                (*tuning)->suggestions&&(*tuning)->suggestions->visible_r()&&
                (*tuning)->suggestions->x()+(*tuning)->suggestions->w()<clear.x&&
                (*tuning)->input->y()<clear.y+clear.h&&(*tuning)->label->visible_r()&&
                (*tuning)->label->y()>=0,"Tuning owner must appear on the top row before Clear");
        auto* editor=(*tuning)->input;
        auto* menu=(*tuning)->suggestions;
        require(editor->active_r()&&menu->size()==5&&!menu->menu()[3].active()&&
                std::string_view(menu->menu()[3].label()).starts_with("Offset frequency "),
                "Missing disabled satellite offset readout");
        const auto before=application.bitmap(*(*bar)->control).revision;
        editor->value("+1237 Hz");editor->do_callback();apply();
        require(application.bitmap(*(*bar)->control).revision==before&&
                std::string_view(editor->value())=="+1237 Hz","Partial offset retuned or lost the draft");
        const auto key=Fl::e_keysym,state=Fl::e_state;
        Fl::e_keysym=FL_Enter;Fl::e_state=0;
        require(editor->handle(FL_KEYDOWN),"Native tuning editor ignored Enter");
        Fl::e_keysym=key;Fl::e_state=state;
        apply();Fl::flush();
        require(std::string_view(menu->menu()[3].label())=="Offset frequency 1237 Hz"&&
                !menu->menu()[3].active()&&application.field(F::transceiver_tuning).selected=="matrix",
                "Native exact entry did not refresh the readout or changed tuning owner");
        const auto geometry=application.control_layout(*(*bar)->control,window->w(),window->h());
        if(!plot->visible_r()||!plot->active_r()||plot->w()<320||plot->h()<48||
           plot->y()+plot->h()>tabs.y||(*bar)->caption->visible_r())
            throw std::runtime_error("Tuning plot "+std::to_string(plot->w())+"x"+std::to_string(plot->h())+
                " at y="+std::to_string(plot->y())+", tabs="+std::to_string(tabs.y)+
                ", expected height="+std::to_string(geometry.widget.h)+", visible/active/caption "+
                std::to_string(plot->visible_r())+"/"+std::to_string(plot->active_r())+"/"+
                std::to_string((*bar)->caption->visible_r())+" · "+application.bitmap(*(*bar)->control).caption);
        const int x=Fl::e_x,y=Fl::e_y,dy=Fl::e_dy;
        Fl::e_x=plot->x()+plot->w()/2;Fl::e_y=plot->y()+plot->h()-3;
        require(plot->handle(FL_MOVE),"Native tuning bar ignored pointer motion after painting");
        apply();
        require(!(*bar)->caption->visible_r()&&application.bitmap(*(*bar)->control).caption.empty(),
                "Tuning advisory covered the plot during hover");
        plot->handle(FL_LEAVE);apply();
        require(!(*bar)->caption->visible_r(),"Tuning advisory appeared immediately on exit");
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
        application.tick();apply();
        const std::string hint=(*bar)->caption->label()?(*bar)->caption->label():"";
        require((*bar)->caption->visible_r()&&(*bar)->caption->y()>=plot->y()&&
                (*bar)->caption->y()+(*bar)->caption->h()==plot->y()+plot->h(),
                "The delayed readout must share the full-height plot without a footer");
        if(hint.find("435.")==hint.npos||hint.find("145.")==hint.npos)
            throw std::runtime_error("Native advisory did not show both RS-44 legs · "+hint);
        Fl::flush();
        // The tick and layout can move the plot. FL_MOVE supplies fresh
        // window coordinates on reentry, not the earlier departure point.
        Fl::e_x=plot->x()+plot->w()/2;Fl::e_y=plot->y()+plot->h()-3;
        require(Fl::event_inside(plot),"Synthetic reentry missed the repainted tuning bar");
        const auto reentry=plot->handle(FL_MOVE);
        apply();
        const auto current=application.bitmap(*(*bar)->control);
        if(!reentry||(*bar)->caption->visible_r()||!current.caption.empty())
            throw std::runtime_error("Stale tuning preview after pointer reentry · handled "+
                std::to_string(reentry)+" · inside "+std::to_string(Fl::event_inside(plot))+
                " · revision "+std::to_string(current.revision)+" · "+current.caption);
        Fl::flush();
        const auto revision=application.bitmap(*(*bar)->control).revision;
        Fl::e_x=plot->x()+plot->w()/2;Fl::e_y=plot->y()+3;
        Fl::e_dy=-1;
        require(plot->handle(FL_MOUSEWHEEL),"Native tuning plot did not accept a wheel step");
        apply();Fl::flush();
        require(application.field(F::transceiver_tuning).text=="1337",
                "Native wheel did not add 100 Hz to the exact 1237 Hz offset");
        if(application.bitmap(*(*bar)->control).revision==revision)
            throw std::runtime_error("Wheel did not tune the shared native scale on "+
                application.field(F::fast_mode).selected+" / "+application.field(F::transceiver_tuning).selected+
                " at "+std::to_string(revision)+" / "+application.field(F::satellite_operation).selected);
        std::this_thread::sleep_for(std::chrono::milliseconds(230));
        const auto before_uplink=application.bitmap(*(*bar)->control).revision;
        Fl::e_y=plot->y()+plot->h()-3;Fl::e_dy=1;
        require(plot->handle(FL_MOUSEWHEEL),"Native tuning plot ignored a new bottom wheel burst");
        apply();Fl::flush();
        require(application.field(F::transceiver_tuning).text=="1337"&&
                application.bitmap(*(*bar)->control).revision!=before_uplink,
                "Bottom wheel did not change the uplink independently");
        if(application.page()==ui::Page::matrix_satellite) {
            // A slower system double-click can arrive after the first click
            // recalled an FT survey. It should restore the original operation.
            const auto scale=Fl::screen_scale(window->screen_num());
            const auto width=widgets::bitmap_sample_extent(plot->x(),plot->w(),scale);
            const ScaleWindows windows{.wide_if=application.field(F::satellite_rig).selected=="auto"};
            int offset=0;
            for(;offset<plot->w();++offset) {
                const auto px=widgets::bitmap_sample_extent(plot->x(),offset,scale);
                const auto pick=satellite_scale_pick(satellite::catalog()[0],px,width,windows);
                if(pick&&pick->mark==ScaleMark::ft)break;
            }
            require(offset<plot->w()&&application.field(F::satellite_operation).selected=="track",
                    "No FT preset on the native RS-44 tracking scale");
            const auto clicks=Fl::event_clicks();
            Fl::e_x=plot->x()+offset;Fl::e_y=plot->y()+3;
            Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_state=FL_BUTTON1;Fl::event_clicks(0);
            plot->handle(FL_PUSH);Fl::e_state=0;plot->handle(FL_RELEASE);
            std::this_thread::sleep_for(std::chrono::milliseconds(350));
            application.tick();apply();Fl::flush();
            require(application.field(F::satellite_operation).selected=="listen",
                    "The native double-click probe did not first settle its FT survey");
            Fl::e_state=FL_BUTTON1;Fl::event_clicks(1);plot->handle(FL_PUSH);
            Fl::e_x=plot->x()+plot->w()/2;plot->handle(FL_DRAG);
            Fl::e_state=0;plot->handle(FL_RELEASE);
            Fl::event_clicks(clicks);Fl::e_keysym=key;Fl::e_state=state;
            apply();Fl::flush();
            require(application.field(F::satellite_operation).selected=="track"&&
                    application.field(F::satellite_offset).text=="Auto"&&
                    application.field(F::transceiver_tuning).text=="-4000",
                    "Native double-click did not restore Matrix tracking and paired Auto tuning");
        }
        Fl::e_x=x;Fl::e_y=y;Fl::e_dy=dy;
    };
    verify();
    application.select(F::fast_mode,"legacy");
    apply();
    const auto size=application.window_sizing();
    window->size(size.min_width,size.min_height);
    verify();
    application.select(F::fast_mode,"matrix");apply();
    require(!plot->visible_r()&&!antenna->visible_r(),"An idle observer retained satellite controls on Matrix Console");
}
void transceiver_bar() {
    Launch launch;launch.simulation=true;
    NativeApp app(launch);Fl::check();app.verify_transceiver_bar();
}
void NativeApp::verify_detached_monitor() {
    application.select(ui::Field::fast_mode,"legacy");
    application.edit(ui::Field::legacy_device,""); // No host capture during a presentation check.
    apply();
    const auto sizing=application.window_sizing();
    for(const auto size:{std::pair{sizing.width,sizing.height},std::pair{sizing.min_width,sizing.min_height}}) {
        window->size(size.first,size.second);layout();apply();
        const auto history=std::find_if(bindings.begin(),bindings.end(),[](const auto& b) {
            return b->control->field==ui::Field::legacy_history_scroll;
        });
        const auto waterfall=std::find_if(bindings.begin(),bindings.end(),[](const auto& b) {
            return b->control->bitmap==ui::Bitmap::legacy_waterfall;
        });
        const auto clear=std::find_if(bindings.begin(),bindings.end(),[](const auto& b) {
            return b->control->command==ui::Command::legacy_clear_received;
        });
        require(history!=bindings.end()&&(*history)->scrollbar&&(*history)->scrollbar->prominent()&&
            (*history)->scrollbar->visible_r()&&waterfall!=bindings.end()&&(*waterfall)->bitmap,
            "Legacy console needs a visible native history scrollbar and waterfall");
        auto* bar=(*history)->scrollbar;
        auto* plot=(*waterfall)->bitmap;
        require(bar->w()>=16&&bar->y()<=plot->y()&&bar->y()+bar->h()>=plot->y()+plot->h()&&
            bar->x()>=plot->x()+plot->w()&&bar->x()-plot->x()-plot->w()<12&&
            bar->x()+bar->w()<=window->w()&&bar->y()+bar->h()<=window->h(),
            "Legacy history scrollbar must remain beside the plot at every window size");
        require(clear!=bindings.end()&&(*clear)->button&&(*clear)->button->visible_r()&&
            (*clear)->button->active_r(),"Legacy Clear received button is unavailable");
        const auto editor_visible=[&](ui::Field field) {
            return std::ranges::any_of(bindings,[&](const auto& b) {
                return b->control->field==field&&b->editor&&b->editor->visible_r();
            });
        };
        const auto reader=std::find_if(bindings.begin(),bindings.end(),[](const auto& b) {
            return b->control->command==ui::Command::legacy_read_labels;
        });
        require(reader!=bindings.end()&&(*reader)->button&&(*reader)->button->visible_r()&&
                editor_visible(ui::Field::legacy_transcript)&&!editor_visible(ui::Field::legacy_labels),
                "Legacy label reader covered live chat at startup");
        application.activate(ui::Command::legacy_read_labels);apply();
        require(editor_visible(ui::Field::legacy_labels)&&!editor_visible(ui::Field::legacy_transcript)&&
                plot->visible_r()&&bar->visible_r(),"Read labels lost the plot or overlapped the live transcript");
        application.activate(ui::Command::legacy_clear_received);apply();
        require(editor_visible(ui::Field::legacy_transcript)&&!editor_visible(ui::Field::legacy_labels),
                "Clear received did not restore chat from the label snapshot");
        const auto saved_scroll=application.field(ui::Field::legacy_history_scroll).scroll;
        // Sample the interior of the track. A thin outer frame alone
        // must not satisfy the contrast test.
        const auto contrast=[&] {
            Fl_Image_Surface surface(window->w(),window->h());
            Fl_Surface_Device::push_current(&surface);
            surface.draw(window.get());
            Fl_Surface_Device::pop_current();
            std::unique_ptr<Fl_RGB_Image> image(surface.image());
            require(image&&image->data()&&image->d()>=3&&image->data_w()==window->w()&&image->data_h()==window->h(),
                    "Could not render desktop history");
            const auto* pixels=reinterpret_cast<const unsigned char*>(image->data()[0]);
            const int stride=image->ld()?image->ld():image->data_w()*image->d();
            int darkest=255,brightest=0;
            for(int y=bar->y()+1;y<bar->y()+bar->h()-1;++y) {
                const int value=pixels[y*stride+(bar->x()+bar->w()/2)*image->d()];
                darkest=std::min(darkest,value);brightest=std::max(brightest,value);
            }
            return brightest-darkest;
        };
        require(!bar->active_r()&&contrast()>=60,"Empty history lacks visible arrows and thumb");
        auto* group=(*history)->group;
        group->activate();
        bar->apply({480,960,96});
        require(bar->active_r()&&contrast()>=120,"Live history lacks contrast");
        const int old_key=Fl::e_keysym,old_state=Fl::e_state,old_x=Fl::e_x,old_y=Fl::e_y;
        const int old_dy=Fl::e_dy;
        const auto changed=bar->changed;
        int reported=-1;
        bar->changed=[&](int position,bool dragging){reported=position;changed(position,dragging);};
        Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_state=FL_BUTTON1;
        Fl::e_x=bar->x()+bar->w()/2;Fl::e_y=bar->y()+bar->h()/2;
        bar->handle(FL_PUSH);Fl::e_y+=bar->h()/5;bar->handle(FL_DRAG);
        Fl::e_state=0;bar->handle(FL_RELEASE);
        require(reported>480&&reported<=960&&!bar->dragging(),"Dragging the history thumb down did not seek older rows");
        const auto arrow=[&](int y) {
            Fl::e_y=y;Fl::e_state=FL_BUTTON1;bar->handle(FL_PUSH);
            Fl::e_state=0;bar->handle(FL_RELEASE);
        };
        bar->apply({0,960,96});
        arrow(bar->y()+bar->h()-bar->w()/2);
        require(reported==1,"Down arrow did not move one row into history from Live");
        arrow(bar->y()+bar->w()/2);
        require(reported==0,"Up arrow did not return to Live at the top");
        Fl::e_dy=1;bar->handle(FL_MOUSEWHEEL);
        require(reported==ui::legacy_waterfall_wheel_rows,"One wheel detent did not move a small number of rows");
        Fl::e_dy=-1;bar->handle(FL_MOUSEWHEEL);
        require(reported==0,"Upward wheel did not return to Live");
        Fl::e_dy=old_dy;
        Fl::e_keysym=old_key;Fl::e_state=old_state;Fl::e_x=old_x;Fl::e_y=old_y;
        bar->changed=changed;
        group->deactivate();
        bar->apply(saved_scroll);
    }
    application.activate(ui::Command::legacy_monitor);apply();
    require(monitor_window&&monitor_window->shown()&&monitor_bitmap&&monitor_bitmap->pointer,
        "Detached monitor did not open a native window with pointer events");
    require(monitor_scrollbar&&monitor_scrollbar->prominent()&&monitor_scrollbar->visible_r()&&monitor_scrollbar->changed&&
        monitor_bitmap->x()+monitor_bitmap->w()<=monitor_scrollbar->x()&&
        monitor_scrollbar->h()==monitor_bitmap->h(),
        "Detached history scrollbar must have its own full-height hit area");
    // A change between initial press and release must reach the controller,
    // including changes made with the keyboard when there is no drag.
    auto forward=monitor_scrollbar->changed;
    int reported=-1;
    monitor_scrollbar->changed=[&](int position,bool dragging) {
        reported=position;forward(position,dragging);
    };
    monitor_scrollbar->apply({5,10,96});
    monitor_scrollbar->do_callback();
    require(reported==5,"Detached scrollbar did not report a native change");
    monitor_scrollbar->changed=forward;
    apply();
    require(monitor_scrollbar->value()==monitor_presentation->history.position,
        "Detached scrollbar did not follow the shared history position");
    require(monitor_readout&&monitor_readout->readonly()&&!monitor_readout->paste("received key"),
        "Detached monitor key readout accepted edits");
    application.select(ui::Field::fast_mode,"fast");apply();
    require(monitor_window&&monitor_window->shown()&&application.detached_monitor(),
        "Switching modem closed the detached monitor");
    application.close_detached_monitor();apply();
    require(!monitor_window&&!application.detached_monitor(),"Detached monitor close retained native or application state");
}
void detached_monitor_lifecycle() {
    Launch launch;launch.simulation=true;NativeApp app(launch);app.verify_detached_monitor();
}
Fl_Group* record_widget(Fl_Group& group,const std::string& text);
void legacy_satellite_wheel_for(ui::Field list_field) {
    theme::apply_palette();
    const auto control=[](ui::Field field)->const ui::Control& {
        for(const auto& c:ui::console_screen())
            if(c.page==ui::Page::legacy_satellite&&c.field==field)return c;
        throw std::runtime_error("Missing Legacy Satellite control");
    };
    const auto& list=control(list_field);
    const auto& history=control(ui::Field::legacy_history_scroll);
    legacy_ui::Waterfall waterfall;
    waterfall.viewport(200);
    std::vector<float> pcm(320*legacy_ui::Waterfall::row_samples);
    for(std::size_t i=0;i<pcm.size();++i)pcm[i]=.25f*std::sin(2*std::numbers::pi*1500*i/8000);
    waterfall.update(pcm,1,true,false,{},1,pcm.size());
    waterfall.overlay(1500,{{{},"CQ TEST","",1}});
    require(waterfall.maximum()>0&&!waterfall.retained_labels().empty(),"Missing annotated waterfall history");
    Fl_Double_Window window(600,360);
    auto* page=new Fl_Scroll(0,0,600,360);
    page->type(Fl_Scroll::VERTICAL_ALWAYS);
    auto* content=new Fl_Group(0,0,570,540);
    auto* group=new NativeControlGroup(list);
    group->resize(50,10,500,280);
    auto* records=new NativeRecords(list);
    records->resize(50,10,500,280);
    group->end();
    auto* plot=new NativeBitmap;
    plot->resize(50,300,500,200);
    plot->set(waterfall.source(),waterfall.revision());
    auto* sibling=new NativeControlGroup(history);
    sibling->resize(10,300,24,200);
    auto* bar=new NativeScrollbar(true);
    bar->resize(10,300,24,200);
    bar->wheel_rows=history.wheel_step;
    bar->apply({waterfall.position(),waterfall.maximum(),waterfall.page_size()});
    bar->changed=[&](int position,bool dragging) {
        if(waterfall.seek(position,dragging))plot->set(waterfall.source(),waterfall.revision());
    };
    sibling->end();content->end();page->end();window.end();
    ui::FieldState state;
    for(int i=0;i<5;++i)state.records.push_back({std::to_string(i),
        {{"Relay",5,0,101,24,12},{"Start ±20s · Doppler ±4Hz",5,19,300,20,12}},true,true});
    window.show();window.wait_for_expose();Fl::check();
    records->apply(state);Fl::check();
    const int old_x=Fl::e_x,old_y=Fl::e_y,old_dx=Fl::e_dx,old_dy=Fl::e_dy;
    auto wheel=[&](int x,int y,int dy) {
        Fl::e_x=x;Fl::e_y=y;Fl::e_dx=0;Fl::e_dy=dy;
        page->handle(FL_MOUSEWHEEL);Fl::check();
    };
    require(!records->scrollbar.visible(),"Satellite list should fit in the tall view");
    wheel(125,75,1);
    require(!waterfall.position(),"Wheel over a fitting satellite list reached waterfall history");
    require(page->yposition()>0,"A fitting satellite list swallowed the page wheel event");
    page->scroll_to(0,0);
    group->resize(50,10,500,180);records->resize(50,10,500,180);Fl::check();
    require(records->scrollbar.visible(),"Compact satellite list should scroll");
    for(int dy:{1,1,1,1,-1,-1,-1,-1}) {
        wheel(125,75,dy);
        const int position=records->yposition();
        state.records.front().cells.front().text=std::to_string(position);
        records->apply(state);Fl::check();
        require(position==records->yposition()&&!waterfall.position()&&!page->yposition(),
                "Refreshing a scrolled satellite row moved another scroll region");
    }
    wheel(125,75,1);
    require(records->yposition()>0,"Satellite wheel did not scroll the rows");
    ui::FieldState extended;
    for(int i=0;i<36;++i)extended.records.push_back({"pass-"+std::to_string(i),
        {{"Pass "+std::to_string(i),5,0,101,24,12},{"Start ±20s · Doppler ±4Hz",5,19,300,20,12}},true,true});
    records->apply(extended);Fl::check();
    require(records->scrollbar.visible(),"Multi-page satellite forecast did not expose its list scrollbar");
    for(int attempt=0;attempt<200;++attempt) {
        const auto previous=records->yposition();
        wheel(125,75,1);
        if(records->yposition()==previous)break;
    }
    const auto visible_row=[&](const char* name) {
        const auto* row=record_widget(*records,name);
        const auto bottom=records->hscrollbar.visible()?records->hscrollbar.y():records->y()+records->h();
        return row&&row->y()>=records->y()&&row->y()+row->h()<=bottom;
    };
    require(visible_row("Pass 35"),
            "Scrolling the multi-page satellite forecast could not reveal its final pass row");
    ui::FieldState filtered;
    for(int i=0;i<4;++i)filtered.records.push_back({"pass-"+std::to_string(i),
        {{"Pass "+std::to_string(i),5,0,101,24,12},{"Filtered forecast",5,19,300,20,12}},true,true});
    records->apply(filtered);Fl::check();
    require(records->yposition()==0&&!records->scrollbar.visible()&&!page->yposition(),
            "Shrinking a filtered satellite forecast retained an invalid list scroll position");
    require(visible_row("Pass 3"),
            "Shrinking a filtered satellite forecast hid its final remaining row");
    wheel(20,320,1);
    require(waterfall.position()==history.wheel_step,"Waterfall history stopped accepting its own wheel events");
    Fl::e_x=old_x;Fl::e_y=old_y;Fl::e_dx=old_dx;Fl::e_dy=old_dy;
}
void legacy_satellite_wheel() {
    legacy_satellite_wheel_for(ui::Field::legacy_sat_list);
    legacy_satellite_wheel_for(ui::Field::legacy_sat_passes);
}
void momentary_actions() {
    Fl_Window window(320,170);
    window.begin();
    auto* key=new NativeMomentaryButton(10,10,120,40,"Key");
    auto* plot=new NativeBitmap;
    plot->resize(10,65,300,90);
    ui::Control declaration{ui::Kind::bitmap};
    declaration.wheel_up=ui::Command::matrix_previous_text_page;
    declaration.wheel_down=ui::Command::matrix_next_text_page;
    auto* group=new NativeControlGroup(declaration);
    group->resize(0,65,320,95);group->end();
    window.end();window.show();Fl::check();
    std::vector<bool> edges;
    std::vector<int> wheels;
    std::vector<ui::Command> commands;
    group->dispatch=[&](ui::Command command){commands.push_back(command);};
    key->edge=[&](bool down){edges.push_back(down);};
    plot->wheel=[&](int dy){wheels.push_back(dy);};
    const auto saved_key=Fl::e_keysym,saved_state=Fl::e_state,saved_x=Fl::e_x,
        saved_y=Fl::e_y,saved_dy=Fl::e_dy;
    auto pointer=[&](int event,int x,int y) {
        Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;
        Fl::e_state=event==FL_RELEASE?0:FL_BUTTON1;Fl::e_x=x;Fl::e_y=y;
        key->handle(event);
    };
    pointer(FL_PUSH,20,20);pointer(FL_DRAG,200,20);pointer(FL_RELEASE,200,20);
    require(edges==std::vector<bool>{true,false},"Momentary pointer failed to release outside");
    pointer(FL_RELEASE,20,20);
    require(edges.size()==2,"Momentary pointer repeated release");
    Fl::focus(key);Fl::e_keysym=' ';Fl::e_state=0;
    key->handle(FL_KEYDOWN);key->handle(FL_KEYDOWN);key->handle(FL_KEYDOWN);
    require(edges==std::vector<bool>{true,false,true},"Momentary key repeated on keydown");
    Fl::e_state=FL_SHIFT;key->handle(FL_KEYUP);Fl::e_state=0;
    require(edges==std::vector<bool>{true,false,true,false},"Momentary key failed to release");
    key->handle(FL_KEYDOWN);key->handle(FL_UNFOCUS);key->handle(FL_KEYUP);
    require(edges==std::vector<bool>{true,false,true,false,true,false},"Momentary key stuck after focus loss");
    pointer(FL_PUSH,20,20);key->deactivate();pointer(FL_RELEASE,20,20);
    require(edges==std::vector<bool>{true,false,true,false,true,false,true,false},
        "Momentary key stuck after deactivation");
    Fl::e_x=30;Fl::e_y=90;Fl::e_dy=-1;plot->handle(FL_MOUSEWHEEL);
    group->handle(FL_MOUSEWHEEL);
    Fl::e_dy=2;plot->handle(FL_MOUSEWHEEL);
    group->handle(FL_MOUSEWHEEL);
    require(wheels==std::vector<int>{-1,2},"Bitmap wheel direction was lost");
    require(commands==std::vector<ui::Command>{declaration.wheel_up,declaration.wheel_down,declaration.wheel_down},
        "Control group did not dispatch generic bitmap wheel bindings");
    Fl::e_keysym=saved_key;Fl::e_state=saved_state;Fl::e_x=saved_x;Fl::e_y=saved_y;Fl::e_dy=saved_dy;
    window.hide();
}
NativeWindow* application_window() {
    // first_window() is event ordered, not the application's main window. A
    // tooltip or other native surface can become first during Fl::check().
    NativeWindow* result=nullptr;
    for(auto* window=Fl::first_window();window;window=Fl::next_window(window)) {
        if(auto* native=dynamic_cast<NativeWindow*>(window)) {
            require(!result,"Adapter fixture retained more than one application window");result=native;
        }
    }
    return result;
}
void capture_fast_layout(Fl_Window& window,std::string_view name,bool high_resolution=false) {
    const auto* directory=std::getenv("DATAPUMP_FAST_LAYOUT_CAPTURE_DIR");
    if(!directory||!*directory)return;
    Fl_Image_Surface surface(window.w(),window.h(),high_resolution);Fl_Surface_Device::push_current(&surface);
    surface.draw(&window);Fl_Surface_Device::pop_current();std::unique_ptr<Fl_RGB_Image> image(surface.image());
    require(image&&image->array&&image->d()>=3,"Fast layout capture has no RGB image");
    const auto path=std::filesystem::u8path(directory);
    std::filesystem::create_directories(path);
    const auto filename=path/(std::string(name)+"-"+std::to_string(window.w())+"x"+std::to_string(window.h())+".ppm");
    std::ofstream output(filename,std::ios::binary);
    output<<"P6\n"<<image->data_w()<<' '<<image->data_h()<<"\n255\n";
    const auto stride=image->ld()?image->ld():image->data_w()*image->d();
    std::vector<char> row(static_cast<std::size_t>(image->data_w())*3);
    for(int y=0;y<image->data_h();++y) {
        const auto* pixels=image->array+y*stride;
        for(int x=0;x<image->data_w();++x)std::memcpy(row.data()+x*3,pixels+x*image->d(),3);
        output.write(row.data(),static_cast<std::streamsize>(row.size()));
    }
    output.close();require(static_cast<bool>(output),"Could not write Fast layout capture");
}
void palette_roles() {
    for(bool color:{false,true}) {
        theme::apply_palette(color);
        require(Fl::get_color(FL_BACKGROUND_COLOR)==theme::fltk_color(theme::WidgetRole::surface_fill),
            "Native desktop background ignored the shared surface role");
        Fl_Group parent(0,0,240,120);NativeInput input;theme::Widget<Fl_Button> button(0,40,200,30);
        parent.end();theme::apply_widgets(parent);
        require(input.selection_color()==theme::fltk_color(theme::text_selection_rgb(color)),"Native editor selection ignored the shared opacity");
        const auto background=input.color(),text=input.textcolor(),label=button.labelcolor();
        parent.deactivate();
        {
            theme::DrawStyle input_style(input);
            require(input.color()==theme::fltk_color(theme::WidgetRole::disabled_background)&&
                input.textcolor()==theme::fltk_color(theme::WidgetRole::disabled_text),"Disabled input did not consume shared palette roles");
            {
                theme::DrawStyle button_style(button);
                require(button.labelcolor()==theme::fltk_color(theme::WidgetRole::disabled_text)&&theme::drawing_widget==&button,
                    "Disabled child button did not consume inherited shared palette roles");
            }
            require(theme::drawing_widget==&input,"Nested native drawing lost its palette context");
        }
        require(input.color()==background&&input.textcolor()==text&&button.labelcolor()==label&&!theme::drawing_widget,
            "Native drawing retained transient disabled colors or widget pointers");
        parent.activate();auto* previous=Fl::belowmouse();Fl::belowmouse(&button);
        {theme::DrawStyle hover(button);require(button.color()==theme::fltk_color(theme::WidgetRole::hover),"Native hover ignored the shared palette");}
        Fl::belowmouse(previous);
        for(int height:{10,40}) {
            NativeCheckbox check(0,0,120,height);check.labelsize(30);check.value(1);theme::apply_widgets(check);
            Fl_Image_Surface surface(120,height);Fl_Surface_Device::push_current(&surface);
            fl_color(theme::fltk_color(theme::WidgetRole::canvas));fl_rectf(0,0,120,height);
            surface.draw(&check);Fl_Surface_Device::pop_current();std::unique_ptr<Fl_RGB_Image> image(surface.image());
            const auto geometry=ui::checkbox_layout(check.w(),check.h());
            const auto pixel=[&](int x,int y) {const auto* data=image->array+(y*image->data_w()+x)*image->d();return theme::Rgb{data[0],data[1],data[2]};};
            require(pixel(geometry.box.x,geometry.box.y)==theme::widget_rgb(theme::WidgetRole::border,color)&&
                pixel(geometry.box.x+geometry.box.w,geometry.box.y)==theme::widget_rgb(theme::WidgetRole::canvas,color),
                "Native checkbox decoration ignored shared geometry or palette roles");
        }
    }
    theme::apply_palette();
}
Fl_Group* record_widget(Fl_Group& group,const std::string& text) {
    for(int i=0;i<group.children();++i) {
        auto* child=group.child(i);
        if(auto* label=dynamic_cast<Fl_Box*>(child);label&&label->label()&&text==label->label())return label->parent();
        if(auto* nested=dynamic_cast<Fl_Group*>(child))if(auto* found=record_widget(*nested,text))return found;
    }
    return nullptr;
}
void menus() {
    Fl_Choice choice(0,0,200,30);
    const std::vector<ui::Option> options{{"id:1","@circle & literal",true},{"id:2","A&B",true},{"id:3","A/B\\C",false},{"id:4","@circle & literal",true}};
    populate(choice,options);
    require(choice.size()==5,"Menu interpreted literal labels as separators, paths or duplicate items");
    for(std::size_t i=0;i<options.size();++i)require(choice.text(static_cast<int>(i))==menu_text(options[i].label),"Menu lost a literal label");
    require(choice.mode(2)&FL_MENU_INACTIVE,"Disabled option remained selectable");
    require(choice.menu()[2].labeltype()==literal_label_type(true,true),"Disabled native menu text bypassed its shared palette role");
    require(choice.menu()[0].labeltype()==literal_label_type(true)&&literal_menu_text(choice.text(0))==options[0].label,"Native menu label did not retain literal symbols and ampersands");
    int literal_width=0,literal_height=0;fl_font(choice.textfont(),choice.textsize());fl_measure(options[0].label.c_str(),literal_width,literal_height,0);
    require(choice.menu()[0].measure(nullptr,&choice)==literal_width,"Native menu measurement still interprets literal @ text as an icon");
    std::string selected;choice.callback([](Fl_Widget* widget,void* context){auto& pair=*static_cast<std::pair<const std::vector<ui::Option>*,std::string*>*>(context);*pair.second=pair.first->at(static_cast<std::size_t>(static_cast<Fl_Choice*>(widget)->value())).id;});
    std::pair context{&options,&selected};choice.user_data(&context);
    choice.picked(choice.menu()+3);require(selected=="id:4","Duplicate display names lost stable option identity");
    const auto state=datapump::gui::test::effective_choice();NativeChoice effective;
    populate(effective,state.options);effective.value(0);effective.apply_display(state.display_text);
    require(effective.active_r()&&effective.value()==0&&effective.display_text()==state.display_text,"Effective display text disabled or changed its native choice");
    unsigned changes=0;effective.callback([](Fl_Widget*,void* value){++*static_cast<unsigned*>(value);},&changes);
    effective.picked(effective.menu()+1);
    require(effective.value()==1&&changes==1,"Enabled effective choice did not allow selecting another saved option");
    effective.apply_display("");require(effective.value()==1,"Clearing effective text changed the selected ID");
    for(bool color:{false,true}) {
        theme::apply_palette(color);
        Fl_Choice styled(0,0,220,30);
        const std::vector<ui::Option> rows{{"plain","Ordinary",true},{"experimental","Experimental",true,ui::TextTone::discouraged}};
        populate(styled,rows);
        require(!(styled.mode(1)&FL_MENU_INACTIVE)&&styled.menu()[1].labeltype()==literal_label_type(true,false,ui::TextTone::discouraged),
            "Discouraged native option lost its tone or became unselectable");
        styled.picked(styled.menu()+1);require(styled.value()==1,"Discouraged native option did not retain selection identity");
        styled.textcolor(theme::fltk_color(theme::discouraged_rgb(color)));
        require(styled.menu()[0].labelcolor()==theme::fltk_color(theme::widget_rgb(theme::WidgetRole::data,color)),
            "Ordinary popup option inherited the discouraged selected foreground");
        Fl_Image_Surface surface(220,30);Fl_Surface_Device::push_current(&surface);
        fl_color(FL_BLACK);fl_rectf(0,0,220,30);styled.menu()[1].draw(0,0,220,30,&styled,1);
        Fl_Surface_Device::pop_current();std::unique_ptr<Fl_RGB_Image> image(surface.image());
        const auto expected=theme::discouraged_rgb(color);bool found=false;
        for(int y=0;y<image->data_h();++y)for(int x=0;x<image->data_w();++x) {
            const auto* pixel=image->array+(y*image->data_w()+x)*image->d();
            found|=pixel[0]==expected.red&&pixel[1]==expected.green&&pixel[2]==expected.blue;
        }
        require(found,"Selected native popup row brightened or lost its shared discouraged foreground");
    }
    theme::apply_palette();
}
void generic_gestures_and_bitmaps() {
    auto declaration=datapump::gui::test::extension_controls().front();
    declaration.right_click=ui::Command::toggle_helper_waterfall_expanded;
    declaration.ctrl_wheel_up=ui::Command::toggle_waterfall_expanded;
    declaration.ctrl_wheel_down=ui::Command::reset_zoom;
    NativeControlGroup control(declaration);control.resize(0,0,160,40);control.end();
    std::vector<ui::Command> commands;control.dispatch=[&](ui::Command command){commands.push_back(command);};
    const auto button=Fl::e_keysym,x=Fl::e_x,y=Fl::e_y,dy=Fl::e_dy,state=Fl::e_state;
    Fl::e_state&=~FL_CTRL;
    Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_x=8;Fl::e_y=8;
    control.handle(FL_PUSH);control.handle(FL_PUSH);Fl::e_dy=-3;control.handle(FL_MOUSEWHEEL);Fl::e_dy=2;control.handle(FL_MOUSEWHEEL);
    Fl::e_keysym=FL_Button+FL_RIGHT_MOUSE;control.handle(FL_PUSH);
    Fl::e_state|=FL_CTRL;Fl::e_dy=-1;control.handle(FL_MOUSEWHEEL);Fl::e_dy=1;control.handle(FL_MOUSEWHEEL);
    const std::vector<ui::Command> expected{declaration.click,declaration.double_click,declaration.wheel_up,
        declaration.wheel_up,declaration.wheel_up,declaration.wheel_down,declaration.wheel_down,
        declaration.right_click,declaration.ctrl_wheel_up,declaration.ctrl_wheel_down};
    require(commands==expected,"Generic label gestures did not use the shared click/wheel commands and repetition");
    control.deactivate();control.handle(FL_PUSH);control.handle(FL_MOUSEWHEEL);require(commands==expected,"Disabled generic control still dispatched gestures");
    Fl::e_keysym=button;Fl::e_x=x;Fl::e_y=y;Fl::e_dy=dy;Fl::e_state=state;
    for(float scale:{1.0f,2.0f}) {
        Fl_Image_Surface surface(96,96);Fl_Surface_Device::push_current(&surface);
        const auto previous_scale=fl_graphics_driver->scale();fl_graphics_driver->scale(scale);
        auto probe=std::make_shared<datapump::gui::test::BitmapProbe>();
        widgets::draw_bitmap(datapump::gui::test::rectangle_bitmap(probe),3,4,40,36);
        fl_graphics_driver->scale(previous_scale);Fl_Surface_Device::pop_current();
        std::unique_ptr<Fl_RGB_Image> image(surface.image());
        require(!probe->requests.empty()&&probe->requests.back().width==static_cast<unsigned>(40*scale)&&probe->requests.back().height==static_cast<unsigned>(36*scale),"Native bitmap did not request physical backing dimensions");
        const auto pixel=[&](unsigned px,unsigned py,unsigned channel) {return image->array[(py*image->data_w()+px)*image->d()+channel];};
        const unsigned left=static_cast<unsigned>(3*scale),top=static_cast<unsigned>(4*scale),width=static_cast<unsigned>(40*scale),height=static_cast<unsigned>(36*scale);
        require(pixel(left+12,top+20,0)==42&&pixel(left,top,0)==255&&pixel(left+1,top,0)==0,"Native gray/Mono1 rectangle transfer lost pixels or padded stride");
        require(pixel(left+width-1,top+height-1,0)==12&&pixel(left+width-1,top+height-1,1)==34&&pixel(left+width-1,top+height-1,2)==56,"Native RGB rectangle transfer lost channels or padded stride");
        Fl_Surface_Device::push_current(&surface);fl_graphics_driver->scale(scale);widgets::draw_bitmap({},3,4,40,36);fl_graphics_driver->scale(previous_scale);Fl_Surface_Device::pop_current();
        image.reset(surface.image());require(pixel(left+12,top+20,0)==0,"Empty bitmap retained previous source pixels");
    }
}
void editor_cursor_requests() {
    Fl_Double_Window window(600,200,"FLTK explicit text cursor regression");
    auto* editor=new NativeEditor;editor->resize(10,10,560,100);
    auto* input=new NativeInput;input->resize(10,130,560,27);
    window.end();window.show();Fl::check();editor->take_focus();
    unsigned changes=0;editor->changed=[&](std::string){++changes;};
    const std::string greeting="CQ \xc3\xa9 ";
    editor->apply(greeting);editor->insert_position(1);editor->buffer()->select(0,1);
    editor->apply(greeting,1);
    require(editor->insert_position()==static_cast<int>(greeting.size())&&!editor->buffer()->selected()&&changes==0&&Fl::focus()==editor,
        "Explicit multiline cursor request did not silently select the text end");
    editor->insert_position(1);editor->buffer()->select(0,1);editor->apply(greeting,1);
    int start=0,end=0;editor->buffer()->selection_position(&start,&end);
    require(editor->insert_position()==1&&start==0&&end==1,"Repeated cursor revision reset a later multiline selection");
    editor->apply(greeting+"!",1);editor->buffer()->selection_position(&start,&end);
    require(editor->insert_position()==1&&start==0&&end==1&&changes==0,"Ordinary multiline update replayed a consumed cursor request");
    editor->apply(greeting+"!",2);
    require(editor->insert_position()==static_cast<int>(greeting.size()+1)&&!editor->buffer()->selected(),"New cursor revision ignored unchanged multiline text");
    editor->apply({},3);
    require(editor->insert_position()==0&&!editor->buffer()->selected()&&changes==0,"Empty multiline reset retained a cursor or emitted an edit");
    input->apply(greeting);input->insert_position(1,0);input->apply(greeting,1);
    require(input->insert_position()==static_cast<int>(greeting.size())&&input->mark()==input->insert_position(),"Single-line cursor request retained its selection");
    input->insert_position(1,0);input->apply(greeting,1);input->apply(greeting+"!",1);
    require(input->insert_position()==1&&input->mark()==0,"Consumed single-line cursor request changed a later selection");
    input->apply(greeting+"!",2);
    require(input->insert_position()==static_cast<int>(greeting.size()+1)&&input->mark()==input->insert_position()&&Fl::focus()==editor,
        "New single-line cursor request ignored unchanged text or changed focus");
}
void legacy_signed_copy_visibility() {
    // Exercise the same incremental presentation and native editor used by
    // Legacy Console. A long public wire record must not bury the subsequent
    // independently verified copy below the viewport.
    theme::apply_palette(true);
    for(const auto size:{std::pair{450,140},std::pair{330,110}}) {
        Fl_Double_Window window(size.first+20,size.second+20,"Legacy signed copy");
        auto* editor=new NativeEditor;
        editor->resize(10,10,size.first,size.second);
        editor->textsize(16);editor->read_only=true;
        window.end();theme::apply_widgets(window);window.show();Fl::check();
        legacy_ui::TextPresentation presentation;
        ui::FieldState transcript,draft;
        legacy::Snapshot snapshot;
        const std::string wire="DPF1.-signature-."+std::string(800,'A')+"\n";
        const std::string body="CQ K1TEST signed 73";
        const auto present=[&] {
            require(presentation.update(snapshot,transcript,draft),"Legacy transcript update was lost");
            editor->apply(transcript.text,transcript.text_cursor_end_revision,transcript.text_history_revision);
            editor->apply_styles(true,transcript.spans);
        };
        snapshot.events={{1,false,wire,{}}};present();
        snapshot.events={{2,false,body+"\n","test-signer"}};present();
        Fl_Image_Surface surface(window.w(),window.h());
        Fl_Surface_Device::push_current(&surface);
        surface.draw(&window);Fl_Surface_Device::pop_current();
        std::unique_ptr<Fl_RGB_Image> image(surface.image());
        require(image&&image->array&&image->d()>=3,"Legacy signed transcript did not render");
        require(buffer_text(*editor->buffer())==wire+body+"\n","Legacy signed transcript lost its wire or verified copy");
        int left=0,top=0;
        require(editor->position_to_xy(static_cast<int>(wire.size()),&left,&top),
            "Verified Legacy copy is outside the native transcript viewport");
        unsigned blue=0,white=0,orange=0;
        const int stride=image->ld()?image->ld():image->data_w()*image->d();
        for(int y=10;y<10+size.second;++y)for(int x=10;x<10+size.first;++x) {
            const auto* pixel=image->array+y*stride+x*image->d();
            const theme::Rgb color{pixel[0],pixel[1],pixel[2]};
            orange+=color==theme::unsigned_text;
            if(y>=top-2&&y<top+25&&x>=left-2) {
                blue+=color==theme::auth_text;white+=color==theme::auth_outline;
            }
        }
        require(blue&&white&&orange,"Verified Legacy copy lacks visible blue text, white outline, or preceding public wire");
        window.hide();
    }
    // Keep the four roles together in a compact, legible native capture.
    Fl_Double_Window window(480,180,"Legacy transcript colors");
    auto* editor=new NativeEditor;
    editor->resize(10,10,460,160);editor->textsize(18);editor->read_only=true;
    window.end();theme::apply_widgets(window);window.show();Fl::check();
    legacy_ui::TextPresentation presentation;
    ui::FieldState transcript,draft;
    legacy::Snapshot snapshot;
    snapshot.events={{1,false,"Received plain text\n",{}},
                     {2,true,"Transmitted plain text\n",{}},
                     {3,false,"Verified received text\n","test-signer"},
                     {4,true,"Verified transmitted text\n","local-signer"}};
    require(presentation.update(snapshot,transcript,draft),"Legacy color sample was not presented");
    editor->apply(transcript.text,transcript.text_cursor_end_revision,transcript.text_history_revision);
    editor->apply_styles(true,transcript.spans);
    require(buffer_text(*editor->buffer())==transcript.text&&transcript.spans.size()==4&&
        !transcript.spans[0].transmitted&&transcript.spans[1].transmitted&&
        !transcript.spans[2].transmitted&&transcript.spans[3].transmitted,
        "Legacy color sample lost the direction or signer");
    capture_fast_layout(window,"legacy-transcript-colors");
    window.hide();
}
void styled_transcript_and_pointer() {
    theme::apply_palette(true);
    Fl_Double_Window window(480,180,"Authentication presentation");
    auto* editor=new NativeEditor;editor->resize(10,10,450,140);editor->textsize(20);editor->read_only=true;
    window.end();theme::apply_widgets(window);editor->apply("AUTH\nUNSIGNED",12);
    editor->apply_styles(true,{{0,4,"signer",false},{5,13,"",false}});
    window.show();Fl::check();
    Fl_Image_Surface surface(window.w(),window.h());Fl_Surface_Device::push_current(&surface);
    surface.draw(&window);Fl_Surface_Device::pop_current();std::unique_ptr<Fl_RGB_Image> image(surface.image());
    unsigned blue=0,orange=0,outline=0,unsigned_outline=0;
    int unsigned_left=0,unsigned_top=0;editor->position_to_xy(5,&unsigned_left,&unsigned_top);
    for(int y=10;y<150;++y)for(int x=10;x<460;++x) {
        const auto* pixel=image->array+(y*image->data_w()+x)*image->d();
        const theme::Rgb color{pixel[0],pixel[1],pixel[2]};
        blue+=color==theme::auth_text;orange+=color==theme::unsigned_text;outline+=color==theme::auth_outline;
        if(y>=unsigned_top&&x>=unsigned_left)unsigned_outline+=color==theme::auth_outline;
    }
    require(blue&&orange&&outline&&!unsigned_outline,
        "Authenticated and unsigned transcript colors or white outline are incorrect");
    require(buffer_text(*editor->buffer())=="AUTH\nUNSIGNED"&&!editor->paste("bad"),
        "Styled read-only transcript altered its copy source or accepted an edit");
    std::size_t hovered=99;std::uint64_t revision=0;unsigned hover_calls=0;
    editor->hovered=[&](auto byte,auto value){hovered=byte;revision=value;++hover_calls;};
    const auto saved_x=Fl::e_x,saved_y=Fl::e_y,saved_key=Fl::e_keysym,saved_state=Fl::e_state;
    int left=0,top=0;editor->position_to_xy(1,&left,&top);
    Fl::e_x=left+1;Fl::e_y=top+2;editor->handle(FL_MOVE);
    require(hovered==1&&revision==12,"Transcript hover lost displayed byte or revision");
    Fl::e_x=400;editor->handle(FL_MOVE);
    require(hovered==1,"Blank transcript area changed the most recently hovered text");
    const auto paint_widget=[](Fl_Widget& widget,float scale=1) {
        Fl_Image_Surface frame(480,200);Fl_Surface_Device::push_current(&frame);
        const auto previous=fl_graphics_driver->scale();fl_graphics_driver->scale(scale);
        try {frame.draw(&widget);}
        catch(...) {fl_graphics_driver->scale(previous);Fl_Surface_Device::pop_current();throw;}
        fl_graphics_driver->scale(previous);
        Fl_Surface_Device::pop_current();
    };
    editor->apply("CHANGED\nUNSIGNED",13);editor->apply_styles(true,{{0,7,"signer",false},{8,16,"",false}});
    Fl::e_x=left+1;editor->handle(FL_MOVE);
    require(hover_calls==1&&revision==12,"Unpainted transcript exposed its new hover revision");
    paint_widget(*editor);editor->position_to_xy(1,&left,&top);Fl::e_x=left+1;Fl::e_y=top+2;editor->handle(FL_MOVE);
    require(hover_calls==2&&revision==13,"Painted transcript did not publish its hover revision");
    editor->resize(10,10,440,140);editor->handle(FL_MOVE);
    require(hover_calls==2,"Unpainted transcript resize dispatched hover input");
    paint_widget(*editor);editor->position_to_xy(1,&left,&top);Fl::e_x=left+1;Fl::e_y=top+2;editor->handle(FL_MOVE);
    require(hover_calls==3&&revision==13,"Painted transcript resize did not restore hover input");
    NativeBitmap bitmap;bitmap.resize(20,30,200,100);bitmap.set({},42);unsigned calls=0;
    unsigned expected_width=200,expected_height=100;std::uint64_t expected_revision=42;
    bool expected_click=true,expected_drag=false;
    bitmap.pointer=[&](unsigned x,unsigned y,unsigned width,unsigned height,bool click,std::uint64_t source_revision,
                       bool dragging,bool right,BitmapPhase phase) {
        require(x==70&&y==30&&width==expected_width&&height==expected_height&&click==expected_click&&
            dragging==expected_drag&&!right&&source_revision==expected_revision&&phase==BitmapPhase::sample,
            "Bitmap pointer lost coordinates or source revision");++calls;
    };
    Fl::e_x=90;Fl::e_y=60;Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;bitmap.handle(FL_PUSH);
    require(calls==0,"Unpainted bitmap dispatched pointer input");
    paint_widget(bitmap);bitmap.handle(FL_PUSH);
    expected_drag=true;Fl::e_state|=FL_BUTTON1;bitmap.handle(FL_DRAG);
    expected_click=false;expected_drag=false;bitmap.handle(FL_MOVE);
    expected_click=true;
    require(calls==3,"Bitmap click, drag or hover did not reach shared pointer handling");
    bitmap.set({},43);bitmap.handle(FL_PUSH);bitmap.handle(FL_MOVE);
    require(calls==3,"Pending bitmap source exposed its new revision before paint");
    expected_revision=43;paint_widget(bitmap);bitmap.handle(FL_PUSH);
    require(calls==4,"Completed bitmap paint did not publish its revision");
    bitmap.resize(20,30,220,110);bitmap.handle(FL_PUSH);
    require(calls==4,"Unpainted bitmap resize dispatched pointer input");
    expected_width=220;expected_height=110;paint_widget(bitmap);bitmap.handle(FL_PUSH);
    require(calls==5,"Painted bitmap resize did not publish displayed dimensions");
    bitmap.set(BitmapSource([](const BitmapRequest&,const BitmapSink&,bool) {
        throw std::runtime_error("Intentional bitmap paint failure");
    }),44);
    bool failed=false;try {paint_widget(bitmap);}catch(const std::runtime_error&) {failed=true;}
    require(failed,"Bitmap failure fixture did not execute");bitmap.handle(FL_PUSH);
    require(calls==5,"Failed bitmap paint enabled pointer input");
    bitmap.set({},45);expected_revision=45;paint_widget(bitmap);bitmap.handle(FL_PUSH);
    require(calls==6,"A successful replacement paint did not restore pointer input");
    bool expected_right=false;
    bitmap.resize(21,31,220,110);
    bitmap.pointer=[&](unsigned x,unsigned y,unsigned width,unsigned height,bool click,std::uint64_t source_revision,
                       bool dragging,bool right,BitmapPhase phase) {
        require(x==104&&y==44&&width==330&&height==165&&click&&!dragging&&right==expected_right&&source_revision==45&&
            phase==BitmapPhase::sample,
            "Scaled bitmap input did not use its displayed backing grid");++calls;
    };
    paint_widget(bitmap,1.5f);bitmap.handle(FL_PUSH);
    require(calls==7,"Scaled bitmap did not deliver a click");
    bitmap.secondary_pointer=true;expected_right=true;
    Fl::e_keysym=FL_Button+FL_RIGHT_MOUSE;bitmap.handle(FL_PUSH);
    require(calls==8,"Enabled map right click did not use displayed backing grid");
    const auto saved_dy=Fl::e_dy;
    std::vector<std::pair<int,std::uint64_t>> wheel;
    bitmap.revision_wheel=[&](int steps,std::uint64_t revision,unsigned width,unsigned y,unsigned height) {
        require(revision==45?(width==330&&height==165&&y==44):(width==220&&height==110&&y==90),
            "Wheel step used the wrong displayed grid coordinates");
        wheel.emplace_back(steps,revision);
    };
    Fl::e_dy=-1;bitmap.handle(FL_MOUSEWHEEL);
    Fl::e_dy=2;bitmap.handle(FL_MOUSEWHEEL);
    bitmap.set({},46);bitmap.handle(FL_MOUSEWHEEL);
    require(wheel==std::vector<std::pair<int,std::uint64_t>>{{1,45},{-2,45}},
        "Wheel did not follow the displayed bitmap revision and upward direction");
    paint_widget(bitmap);Fl::e_y=121;bitmap.handle(FL_MOUSEWHEEL);
    require(wheel.size()==3&&wheel.back()==std::pair<int,std::uint64_t>{-2,46},
        "Replacement bitmap did not publish its wheel target");
    std::vector<BitmapPhase> phases;
    bitmap.pointer=[&](unsigned x,unsigned y,unsigned width,unsigned height,bool click,std::uint64_t source_revision,
                       bool dragging,bool right,BitmapPhase phase) {
        require(width==220&&height==110&&source_revision==46&&!right&&
            click==dragging&&dragging==(phase==BitmapPhase::sample)&&
            (phase==BitmapPhase::press||phase==BitmapPhase::reset?y==29:dragging?y==90:x==width&&y==height),
            "Native sweep lost the pressed half, drag coordinates or outside release");
        phases.push_back(phase);
    };
    const auto saved_clicks=Fl::event_clicks();Fl::event_clicks(0);
    Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_state=FL_BUTTON1;
    Fl::e_y=60;bitmap.handle(FL_PUSH);Fl::e_y=121;bitmap.handle(FL_DRAG);
    Fl::e_state=0;Fl::e_x=500;bitmap.handle(FL_RELEASE);
    Fl::event_clicks(1);Fl::e_x=90;Fl::e_y=60;Fl::e_state=FL_BUTTON1;bitmap.handle(FL_PUSH);
    Fl::e_y=121;bitmap.handle(FL_DRAG);Fl::e_state=0;bitmap.handle(FL_RELEASE);
    Fl::event_clicks(0);
    Fl::e_x=90;Fl::e_y=60;bitmap.handle(FL_PUSH);bitmap.deactivate();
    bitmap.handle(FL_PUSH);bitmap.handle(FL_MOUSEWHEEL);
    require(phases==std::vector<BitmapPhase>{BitmapPhase::press,BitmapPhase::sample,BitmapPhase::release,
            BitmapPhase::reset,BitmapPhase::press,BitmapPhase::cancel}&&calls==8&&wheel.size()==3,
            "Native sweep edges, cancellation or disabled input suppression failed");
    Fl::event_clicks(saved_clicks);
    Fl::e_dy=saved_dy;
    Fl::e_x=saved_x;Fl::e_y=saved_y;Fl::e_keysym=saved_key;Fl::e_state=saved_state;
    editor->apply("RX",13);editor->apply_styles(true,{{0,2,"",false}});
    require(editor->style_buffer()&&editor->style_buffer()->length()==2,
        "Shorter transcript retained stale authentication style bytes");
    theme::apply_palette();
}
void editor_history_requests() {
    Fl_Double_Window window(600,200,"FLTK text history invalidation");
    auto* editor=new NativeEditor;editor->resize(10,10,560,100);
    auto* input=new NativeInput;input->resize(10,130,560,27);
    window.end();window.show();Fl::check();editor->take_focus();
    unsigned changes=0;editor->changed=[&](std::string){++changes;};
    editor->apply("received (;\\&)");editor->buffer()->remove(0,editor->buffer()->length());
    require(editor->buffer()->can_undo()&&buffer_text(*editor->buffer()).empty(),
        "Multiline history fixture did not retain its native clear for Undo");
    const auto before=changes;
    editor->apply({},0,1);
    require(!editor->buffer()->can_undo()&&!editor->buffer()->can_redo()&&!editor->buffer()->undo()&&
        buffer_text(*editor->buffer()).empty()&&changes==before&&Fl::focus()==editor,
        "Equal-value history invalidation retained multiline Undo or emitted an edit");
    require(editor->paste("new local text"),"Multiline history fixture could not resume typing");
    editor->apply("new local text",0,1);
    require(editor->buffer()->can_undo()&&editor->buffer()->undo()&&editor->buffer()->can_redo(),
        "Consumed history revision disabled future multiline Undo");
    editor->apply({},0,2);
    require(!editor->buffer()->can_redo()&&!editor->buffer()->redo()&&buffer_text(*editor->buffer()).empty(),
        "Equal-value history invalidation retained multiline Redo");
    editor->apply("local text");editor->insert_position(4);editor->buffer()->select(1,4);editor->apply("local text",0,3);
    int start=0,end=0;editor->buffer()->selection_position(&start,&end);
    require(editor->insert_position()==4&&start==1&&end==4&&Fl::focus()==editor,
        "History invalidation changed multiline selection or focus");

    input->apply("received (;\\&)");input->replace(0,input->size(),"");
    require(input->can_undo()&&std::string(input->value()).empty(),"Single-line fixture did not retain its clear for Undo");
    input->apply({},0,1);
    require(!input->can_undo()&&!input->can_redo()&&!input->undo()&&std::string(input->value()).empty(),
        "Equal-value history invalidation retained single-line Undo");
    require(input->paste("new local text"),"Single-line history fixture could not resume typing");
    input->apply("new local text",0,1);
    require(input->can_undo()&&input->undo()&&input->can_redo(),"Consumed history revision disabled future single-line Undo");
    input->apply({},0,2);
    require(!input->can_redo()&&!input->redo()&&std::string(input->value()).empty(),
        "Equal-value history invalidation retained single-line Redo");
    input->apply("local text");input->insert_position(4,1);input->apply("local text",0,3);
    require(input->insert_position()==4&&input->mark()==1&&Fl::focus()==editor,
        "History invalidation changed single-line selection or focus");

    // The next native input event must consume an invalidation even before a
    // normal presentation poll. Do not mutate FLTK's undo stack reentrantly
    // from a buffer modify callback while FLTK is still updating that stack.
    editor->apply("old received command");editor->buffer()->remove(0,editor->buffer()->length());
    editor->synchronize=[&] {editor->apply({},0,4);};
    input->apply("old received command");input->replace(0,input->size(),"");
    input->synchronize=[&] {input->apply({},0,4);};
    const auto key=Fl::e_keysym,state=Fl::e_state,length=Fl::e_length;auto* text=Fl::e_text;
    char undo_text[]{'z'&31,0};Fl::e_keysym='z';Fl::e_state=FL_CTRL;Fl::e_length=1;Fl::e_text=undo_text;
    editor->handle(FL_KEYDOWN);input->handle(FL_KEYDOWN);
    Fl::e_keysym=key;Fl::e_state=state;Fl::e_length=length;Fl::e_text=text;
    require(buffer_text(*editor->buffer()).empty()&&std::string(input->value()).empty()&&
        !editor->buffer()->can_undo()&&!input->can_undo(),"Immediate native Undo bypassed an unpolled history invalidation");
}
void editors_and_records() {
    Fl_Double_Window window(600,450,"FLTK generic adapter regression");
    auto* editor=new NativeEditor;editor->resize(10,10,560,100);
    ui::Control control{ui::Kind::list};control.follow_tail=true;control.activate_on_select=true;control.list_row_height=30;
    auto* records=new NativeRecords(control);records->resize(10,130,560,180);
    window.end();window.show();Fl::check();
    unsigned changes=0;editor->changed=[&](std::string){++changes;};
    editor->apply("A\xc3\xa9" "B\nsecond line");editor->insert_position(3);editor->buffer()->select(1,3);editor->take_focus();
    editor->apply("A\xc3\xa9" "BC\nsecond line");
    int start=0,end=0;editor->buffer()->selection_position(&start,&end);
    require(changes==0&&editor->insert_position()==3&&start==1&&end==3,"Silent text update reset UTF-8 selection or emitted a change");
    require(Fl::focus()==editor,"Silent text update reset native focus");
    editor->buffer()->insert(editor->buffer()->length(),"!");require(changes==1,"Native buffer edit did not emit one change");
    editor->apply("A\xc3\xa9" "B");editor->insert_position(3);editor->buffer()->select(1,3);
    editor->byte_limit=6;
    unsigned errors=0;editor->error=[&](std::string){++errors;};
    require(!editor->paste("too long"),"Oversized native paste was accepted");
    require(!editor->paste(std::string("\xc3",1)),"Invalid UTF-8 native paste was accepted");
    editor->buffer()->selection_position(&start,&end);
    require(buffer_text(*editor->buffer())=="A\xc3\xa9" "B"&&editor->insert_position()==3&&start==1&&end==3&&errors==2&&changes==1,
            "Rejected native paste changed UTF-8 buffer, cursor, selection or controller notification");
    require(editor->paste("\xf0\x9f\x8c\x8d")&&buffer_text(*editor->buffer())=="A\xf0\x9f\x8c\x8d" "B","UTF-8 byte-limit paste rejected a valid boundary value");
    editor->buffer()->select(1,5);const auto before_same=changes;
    require(!editor->paste("\xf0\x9f\x8c\x8d")&&changes==before_same&&editor->buffer()->selection_position(&start,&end)&&start==1&&end==5,
            "Identical multiline replacement changed selection or emitted an edit");
    NativeInput input;input.value("A\xc3\xa9" "B");input.insert_position(3,1);
    input.byte_limit=6;
    require(!input.paste("line\nbreak")&&!input.paste("12345"),"Single-line native paste accepted newline or byte overflow");
    require(std::string(input.value())=="A\xc3\xa9" "B"&&input.insert_position()==3&&input.mark()==1,"Rejected single-line paste lost native selection");
    require(!input.paste("\xc3\xa9")&&input.insert_position()==3&&input.mark()==1,"Identical single-line replacement changed native selection");
    input.value("abcd");input.insert_position(2,1);input.apply("\xf0\x9f\x8c\x8d");
    require(input.insert_position()==0&&input.mark()==0,"Silent single-line update retained offsets inside a replacement UTF-8 character");
    bool submitted=false;input.submit=[&](bool ctrl,bool shift){submitted=ctrl&&shift;return true;};
    const auto previous_key=Fl::e_keysym,previous_state=Fl::e_state;Fl::e_keysym=FL_Enter;Fl::e_state=FL_CTRL|FL_SHIFT;
    require(input.handle(FL_KEYDOWN)!=0&&submitted,"Single-line native editor ignored its declared submit action");
    Fl::e_keysym=previous_key;Fl::e_state=previous_state;
    ui::FieldState state;
    for(unsigned i=0;i<20;++i)state.records.push_back({std::to_string(i),{{"row "+std::to_string(i),8,3,-8,24,13}},true,true});
    state.selected="10";records->apply(state);Fl::check();
    auto* retained=record_widget(*records,"row 10");require(retained,"Structured record lost its native text cells");
    require(records->yposition()>0,"Tail-following list did not reveal new rows");
    const int initial_tail=records->yposition();records->scroll_to(0,initial_tail-2);
    state.records.push_back({"near-tail",{{"Tail tolerance",8,3,-8,24,13}},true,true});records->apply(state);
    require(records->yposition()==initial_tail+control.list_row_height,"Native list did not use the shared two-unit tail tolerance");
    const int tail=records->yposition();records->resize(10,130,560,140);
    require(records->yposition()==tail+40,"Shrinking a tail-following list hid the latest row");
    records->resize(10,130,560,180);
    records->scroll_to(0,40);const int before=records->yposition();
    state.records.push_back({"20",{{"row 20",8,3,-8,24,13}},true,true});records->apply(state);
    require(records->yposition()==before,"Incoming record pulled a history reader back to the tail");
    require(record_widget(*records,"row 10")==retained,"Appending records recreated stable native row widgets");
    records->take_focus();records->apply(state);require(Fl::focus()==records,"Unchanged list update lost keyboard focus");
    state.records.erase(state.records.begin());records->apply(state);
    require(record_widget(*records,"row 10")==retained,"Removing an older row changed stable record identity");
    state.records.front().cells.front().text=std::string(500,'W');records->apply(state);Fl::check();
    require(records->hscrollbar.visible(),"Long pending text has no native horizontal scrollbar");
    auto fixed=state;fixed.records.front().cells.front().text="Fixed extent";fixed.records.front().cells.front().w=900;
    records->apply(fixed);Fl::check();
    auto* fixed_row=record_widget(*records,"Fixed extent");
    require(fixed_row&&fixed_row->w()>=908&&records->hscrollbar.visible(),"Fixed-width record cell did not contribute to shared horizontal extent");
    fixed.records.front().cells.front().w=0;fixed.records.front().cells.front().text=std::string(500,'W');records->apply(fixed);Fl::check();
    require(records->hscrollbar.visible(),"Zero-inset remaining-width record cell clipped long text");
    records->apply(state);
    records->scroll_to(0,0);state.selected="5";records->apply(state);
    const auto navigation_key=Fl::e_keysym;Fl::e_keysym=FL_Down;records->handle(FL_KEYDOWN);Fl::e_keysym=navigation_key;
    auto* revealed=record_widget(*records,"row 6");require(revealed,"Keyboard reveal fixture lost its selected record");
    require(revealed->y()+revealed->h()<=records->y()+records->h()-Fl::scrollbar_size()-1,"Keyboard navigation left the selected row behind the horizontal scrollbar");
    records->scroll_to(120,records->yposition());require(records->xposition()==120,"Record horizontal scrolling did not retain full text access");
    auto extension=datapump::gui::test::extension_records();records->apply(extension);
    require(record_widget(*records,"Added field / &"),"Shared extension record cell did not render through the unchanged factory");
    std::string activated;records->activated=[&](std::string id){activated=std::move(id);};
    const auto old_key=Fl::e_keysym;Fl::e_keysym=FL_Enter;records->handle(FL_KEYDOWN);Fl::e_keysym=old_key;
    require(activated=="record-a","Enter did not activate an already-selected record");
    extension.selected="record-b";records->apply(extension);activated.clear();
    Fl::e_keysym=FL_Enter;records->handle(FL_KEYDOWN);Fl::e_keysym=old_key;
    require(activated.empty(),"Enter activated a record declared ineligible");
    extension.records.front().cells.back().text="@circle";records->apply(extension);
    auto* literal_row=record_widget(*records,"@circle");require(literal_row,"Literal record fixture disappeared");
    bool literal=false;for(int i=0;i<literal_row->children();++i) {
        auto* cell=literal_row->child(i);if(cell->label()&&std::string_view(cell->label())=="@circle")literal=dynamic_cast<NativeLiteralText*>(cell)!=nullptr;
    }
    require(literal,"Record text that resembles an FLTK symbol did not use literal native drawing");
    extension=datapump::gui::test::extension_records();
    extension.records.insert(extension.records.begin()+1,{"disabled",{{"Disabled",8,0,-8,24,13}},false,true});
    records->apply(extension);
    unsigned selections=0,activations=0;std::string selected;
    records->selected=[&](std::string id){++selections;selected=std::move(id);};
    records->activated=[&](std::string){++activations;};
    const auto key=Fl::e_keysym,x=Fl::e_x,y=Fl::e_y;
    Fl::e_keysym=' ';records->handle(FL_KEYDOWN);
    require(selected=="record-a"&&selections==1&&activations==1,"Space did not apply shared activate-on-select policy");
    Fl::e_keysym=FL_Enter;records->handle(FL_KEYDOWN);
    require(selections==2&&activations==2,"Enter duplicated activate-on-select activation");
    Fl::e_keysym=FL_Down;records->handle(FL_KEYDOWN);
    require(selected=="record-b"&&selections==3&&activations==2,"Down did not skip disabled records or respect activation eligibility");
    Fl::e_keysym=FL_Up;records->handle(FL_KEYDOWN);
    require(selected=="record-a"&&selections==4&&activations==3,"Up did not select and activate the previous eligible record");
    auto* active_row=record_widget(*records,"Original");require(active_row,"Shared record interaction fixture lost its row");
    Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_x=20;Fl::e_y=140;
    active_row->handle(FL_PUSH);active_row->handle(FL_PUSH);
    require(selections==6&&activations==5,"Double-click duplicated activate-on-select activation");
    extension.enabled=false;records->apply(extension);
    active_row->handle(FL_PUSH);Fl::e_keysym=FL_Enter;records->handle(FL_KEYDOWN);Fl::e_keysym=FL_Down;records->handle(FL_KEYDOWN);
    require(selections==6&&activations==5,"Disabled list permitted shared pointer or keyboard selection");
    ui::Control separate{ui::Kind::list};NativeRecords ordinary(separate);
    ordinary.resize(0,0,400,100);ordinary.apply(datapump::gui::test::extension_records());
    selections=activations=0;
    ordinary.selected=[&](std::string){++selections;};ordinary.activated=[&](std::string){++activations;};
    Fl::e_keysym=' ';ordinary.handle(FL_KEYDOWN);
    require(selections==1&&activations==0,"Space bypassed separate record activation policy");
    Fl::e_keysym=FL_Enter;ordinary.handle(FL_KEYDOWN);
    require(selections==2&&activations==1,"Enter did not activate a selected record");
    active_row=record_widget(ordinary,"Original");require(active_row,"Separate record interaction fixture lost its row");
    Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;active_row->handle(FL_PUSH);active_row->handle(FL_PUSH);
    require(selections==4&&activations==2,"Shared double-click did not activate a record");
    Fl::e_keysym=key;Fl::e_x=x;Fl::e_y=y;
    window.hide();
}
Fl_Widget* find_label(Fl_Group& parent,const std::string& text,bool visible_only=false) {
    for(int i=0;i<parent.children();++i) {
        auto* child=parent.child(i);
        if(visible_only&&!child->visible_r())continue;
        if(child->label()&&text==child->label())return child;
        if(auto* group=dynamic_cast<Fl_Group*>(child))if(auto* found=find_label(*group,text,visible_only))return found;
    }
    return nullptr;
}
Fl_Button* find_button(Fl_Group& parent,const std::string& text,bool visible_only=false) {
    for(int i=0;i<parent.children();++i) {
        auto* child=parent.child(i);
        if(visible_only&&!child->visible_r())continue;
        if(auto* button=dynamic_cast<Fl_Button*>(child);button&&button->label()&&text==button->label())return button;
        if(auto* group=dynamic_cast<Fl_Group*>(child))if(auto* found=find_button(*group,text,visible_only))return found;
    }
    return nullptr;
}
NativeBitmap* visible_bitmap_at(Fl_Group&,ui::Rect);
void practice_key_presentation() {
    Launch launch;launch.simulation=true;
    NativeApp app(launch);
    app.application.select(ui::Field::fast_mode,"legacy");
    app.application.edit(ui::Field::legacy_device,"");
    require(!app.application.page_visible(ui::Page::legacy_practice),"Practice exposed outside Developer mode");
    app.application.select_page(ui::Page::legacy_practice);
    require(app.application.page()!=ui::Page::legacy_practice,"Hidden practice page was accessible");
    app.application.toggle(ui::Field::developer_mode,true);
    app.application.select_page(ui::Page::legacy_practice);
    const auto refresh=[] {
        const auto end=Clock::now()+std::chrono::milliseconds(100);
        while(Clock::now()<end)Fl::wait(.005);
    };
    refresh();
    auto* window=application_window();require(window,"Practice fixture has no window");
    const auto& controls=ui::console_screen();
    const auto waterfall=std::ranges::find(controls,ui::Bitmap::legacy_practice_waterfall,&ui::Control::bitmap);
    require(waterfall!=controls.end(),"No practice waterfall declaration");
    const auto bounds=app.application.control_layout(*waterfall,window->w(),window->h()).widget;
    auto* plot=visible_bitmap_at(*window,bounds);
    require(plot,"No visible practice waterfall at the desktop geometry");
    const auto revision=app.application.bitmap(*waterfall,bounds.w).revision;
    auto* key=dynamic_cast<NativeMomentaryButton*>(find_button(*window,"Straight key · hold Space",true));
    require(key,"Practice page did not materialize a momentary key");
    const auto status=[&] {return app.application.field(ui::Field::legacy_practice_status).text;};
    const auto saved_key=Fl::e_keysym,saved_state=Fl::e_state,saved_x=Fl::e_x,saved_y=Fl::e_y;
    auto* clear=find_button(*window,"Clear practice",true);
    require(clear&&clear->take_focus()&&Fl::focus()!=key,"Could not focus a different practice control");
    const auto send=[&](int arrow,int event,int modifiers=0) {
        Fl::e_keysym=arrow;Fl::e_state=modifiers;
        require(Fl::handle(event,window)!=0,"Practice window did not consume arrow edge");
    };
    send(FL_Left,FL_KEYDOWN);send(FL_Left,FL_KEYDOWN);send(FL_Left,FL_KEYUP);
    send(FL_Right,FL_KEYDOWN);send(FL_Right,FL_KEYUP);
    require(app.application.field(ui::Field::legacy_practice_marks).text==".-"&&Fl::focus()==clear,
            "Arrow keys navigated controls or repeated an element");
    // The selector and guide must remain usable at the smallest Legacy size.
    window->resize(window->x(),window->y(),ui::legacy_min_width,ui::legacy_min_height);
    refresh();
    const auto widget_for_field=[&]<class Widget>(ui::Field field) -> Widget* {
        const auto declaration=std::ranges::find(controls,field,&ui::Control::field);
        if(declaration==controls.end())return nullptr;
        const auto rect=app.application.control_layout(*declaration,window->w(),window->h()).widget;
        const auto visit=[&](auto&& self,Fl_Group& group) -> Widget* {
            for(int i=0;i<group.children();++i) {
                auto* child=group.child(i);
                if(!child->visible_r())continue;
                if(auto* widget=dynamic_cast<Widget*>(child);
                   widget&&ui::Rect{widget->x(),widget->y(),widget->w(),widget->h()}==rect)return widget;
                if(auto* nested=dynamic_cast<Fl_Group*>(child))
                    if(auto* widget=self(self,*nested))return widget;
            }
            return nullptr;
        };
        return visit(visit,*window);
    };
    auto* keyer=widget_for_field.template operator()<NativeChoice>(ui::Field::legacy_practice_keyer);
    auto* reverse=widget_for_field.template operator()<NativeCheckbox>(ui::Field::legacy_practice_reverse);
    auto* guide=find_button(*window,"Keyer guide",true);
    require(keyer&&reverse&&guide&&keyer->active_r()&&reverse->active_r()&&guide->active_r(),
            "Keyer selection, paddle reversal or guide is unavailable at minimum size");
    const auto& keyer_state=app.application.field(ui::Field::legacy_practice_keyer);
    require(keyer_state.selected=="classic"&&!app.application.field(ui::Field::legacy_practice_reverse).checked,
            "Practice did not start with the current keying configuration");
    const std::array<std::string_view,7> keyer_ids={"classic","single","iambic-a","iambic-b","ultimatic","bug","sideswiper"};
    // Fl_Menu_ includes its terminating empty item in size().
    require(keyer_state.options.size()==keyer_ids.size()&&keyer->size()==static_cast<int>(keyer_ids.size())+1,
            "Native keyer dropdown did not materialize every keyer");
    for(std::size_t i=0;i<keyer_ids.size();++i) {
        require(keyer_state.options[i].id==keyer_ids[i],"Unexpected keyer order");
        keyer->picked(keyer->menu()+i);refresh();
        require(app.application.field(ui::Field::legacy_practice_keyer).selected==keyer_ids[i],
                "Native keyer selection did not reach the shared controller");
    }
    reverse->value(1);reverse->do_callback();refresh();
    require(app.application.field(ui::Field::legacy_practice_reverse).checked,"Swap paddles did not reach the controller");
    guide->do_callback();refresh();
    require(app.application.overlay()&&find_button(*window,"Close · Esc",true)&&
            find_label(*window,"Morse practice · Keyer guide",true)&&
            find_label(*window,"Right = dot, Left = dash. Swap paddles reverses the arrows and on-screen buttons.",true),
            "Keyer guide did not show the selected paddle mapping");
    capture_fast_layout(*window,"legacy-practice-keyer-guide");
    send(FL_Escape,FL_KEYDOWN);refresh();
    require(!app.application.overlay()&&guide->visible_r(),"Escape did not close the keyer guide");
    reverse->value(0);reverse->do_callback();
    keyer->picked(keyer->menu());refresh();
    require(app.application.field(ui::Field::legacy_practice_keyer).selected=="classic"&&
            !app.application.field(ui::Field::legacy_practice_reverse).checked,"Could not restore classic keying");
    capture_fast_layout(*window,"legacy-practice-keyer");
    // The native controls support preparing and starting a sending check
    // without exposing an editable prompt while the check is running.
    using PF=ui::Field;
    const auto select_speed=[&](std::string_view id) {
        app.application.select(PF::legacy_practice_wpm,std::string(id));refresh();
    };
    select_speed("40");
    app.application.edit(PF::legacy_practice_example,"CQ TEST");refresh();
    auto* fill=find_button(*window,"Fill 5 min",true);
    auto* start=find_button(*window,"Start check",true);
    require(fill&&start&&fill->active_r()&&!start->active_r(),
            "Short passage unexpectedly allowed a sending check");
    fill->do_callback();refresh();
    const auto passage=app.application.field(PF::legacy_practice_example).text;
    require(passage.starts_with("CQ TEST")&&passage.size()>512&&start->active_r(),
            "Fill 5 min did not preserve and extend the example");
    capture_fast_layout(*window,"legacy-practice-setup");
    start->do_callback();refresh();
    auto* prompt=widget_for_field.template operator()<NativeInput>(PF::legacy_practice_prompt);
    auto* end_check=find_button(*window,"End check",true);
    require(prompt&&prompt->readonly()&&end_check&&end_check->active_r()&&
            !app.application.field(PF::legacy_sending_status).text.empty(),
            "Sending check did not show a read-only prompt and live status");
    capture_fast_layout(*window,"legacy-practice-sending");
    // Key E instead of C. Even a wrong character advances the prompt
    // without moving focus to the text editor.
    send(FL_Left,FL_KEYDOWN);send(FL_Left,FL_KEYUP);refresh();refresh();
    require(app.application.field(PF::legacy_practice_prompt).text.starts_with("Q TEST")&&
            app.application.field(PF::legacy_sending_status).text.ends_with("1 error"),
            "Keying did not advance the cue and update the sending score");
    capture_fast_layout(*window,"legacy-practice-progress");
    end_check->do_callback();refresh();
    require(!app.application.field(PF::legacy_practice_prompt).visible,
            "Ending a sending check retained the prompt");
    select_speed("auto");
    app.application.activate(ui::Command::legacy_practice_clear);
    // Editing text must retain ordinary navigation even on a keying page.
    app.application.edit(PF::legacy_practice_example,"CQ TEST");
    require(app.application.field(PF::legacy_practice_example).text=="CQ TEST",
            "Ending the check did not restore editing");
    // Wait for the adapter to replace its cue with the editable draft.
    NativeInput* example=nullptr;
    const auto editor_deadline=Clock::now()+std::chrono::seconds(2);
    while(Clock::now()<editor_deadline) {
        Fl::wait(.005);
        example=widget_for_field.template operator()<NativeInput>(PF::legacy_practice_example);
        if(example&&!example->readonly()&&std::string_view(example->value())=="CQ TEST")break;
    }
    require(example&&!example->readonly()&&std::string_view(example->value())=="CQ TEST",
            "Practice example editor did not show the edited draft");
    window->resize(window->x(),window->y(),ui::legacy_min_width,ui::legacy_min_height);
    refresh();capture_fast_layout(*window,"legacy-practice-example");
    send(FL_Up,FL_KEYDOWN);send(FL_Up,FL_KEYUP);
    require(status().starts_with("Key down"),"Inverted key did not start before editor focus");
    require(example->take_focus(),"Could not focus practice example");
    require(status().starts_with("Key up")&&status().find("Inverted")==std::string::npos,
            "Focusing an editor left the inverted key active");
    example->insert_position(2,2);
    auto* saved_text=Fl::e_text;const auto saved_length=Fl::e_length;
    char space[]={' ',0};Fl::e_text=space+1;Fl::e_length=0;
    Fl::e_keysym=FL_Left;Fl::e_state=0;Fl::handle(FL_KEYDOWN,window);
    require(example->insert_position()==1,"Practice editor lost Left navigation");
    Fl::e_text=space;Fl::e_length=1;Fl::e_keysym=' ';Fl::handle(FL_KEYDOWN,window);
    require(std::string(example->value())=="C Q TEST","Practice editor lost a typed space");
    Fl::e_text=space+1;Fl::e_length=0;Fl::e_keysym=FL_Right;Fl::handle(FL_KEYDOWN,window);
    require(example->insert_position()==3,"Practice editor lost Right navigation");
    Fl::e_text=saved_text;Fl::e_length=saved_length;
    require(status().starts_with("Key up"),"Editing the example keyed the practice transmitter");
    require(Fl::focus()==example,"Example editor lost focus while typing");
    require(app.application.field(ui::Field::legacy_practice_preview).text=="-.-. / --.- / - . ... -",
            "Typing a word gap did not immediately update the Morse preview");
    app.application.activate(ui::Command::legacy_practice_clear);
    app.application.edit(ui::Field::legacy_practice_example,"CQ TEST");refresh();
    send(FL_Enter,FL_KEYDOWN);
    require(status().starts_with("Playing example"),"Enter did not start the local example");
    const auto deadline=Clock::now()+std::chrono::seconds(9);
    while(Clock::now()<deadline&&(status().starts_with("Playing example")||
          app.application.field(ui::Field::legacy_practice_decoded).text!="CQ TEST"))Fl::wait(.01);
    require(app.application.field(ui::Field::legacy_practice_decoded).text=="CQ TEST",
            "Desktop practice did not decode the entered phrase");
    refresh();capture_fast_layout(*window,"legacy-practice-received");
    require(Fl::focus()==example,"Playing the example stole focus from the editor");
    Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_state=FL_BUTTON1;
    Fl::e_x=plot->x()+plot->w()/2;Fl::e_y=plot->y()+plot->h()/2;
    Fl::handle(FL_PUSH,window);Fl::e_state=0;Fl::handle(FL_RELEASE,window);
    require(Fl::focus()==plot,"Clicking the waterfall did not restore practice keying");
    send(FL_Down,FL_KEYDOWN);
    require(status().starts_with("Key down"),"Down did not hold the straight key");
    send(FL_Down,FL_KEYUP,FL_SHIFT);
    send(FL_Up,FL_KEYDOWN);
    require(status().starts_with("Key up"),"Up did not mute");
    send(FL_Up,FL_KEYUP);
    require(status().starts_with("Key down"),"Inversion lost the Up release");
    window->resize(window->x(),window->y(),ui::legacy_min_width,ui::legacy_min_height);
    refresh();capture_fast_layout(*window,"legacy-practice-inverted");
    Fl::handle(FL_UNFOCUS,window);
    require(status().starts_with("Key up")&&status().find("Inverted")==std::string::npos,
            "Unfocused window left inverted keying active");
    Fl::handle(FL_FOCUS,window);
    app.application.activate(ui::Command::legacy_practice_clear);
    key->take_focus();Fl::e_keysym=' ';Fl::e_state=0;
    key->handle(FL_KEYDOWN);refresh();
    require(status().find("Key down")!=std::string::npos,"Practice keyboard press did not reach application");
    key->handle(FL_KEYDOWN);key->handle(FL_KEYUP);refresh();
    require(app.application.bitmap(*waterfall,bounds.w).revision>revision,"Silent practice never painted new audio");
    require(status().find("Key up")!=std::string::npos||status().find("Ready")!=std::string::npos,
        "Practice keyboard release did not reach application");
    Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_state=FL_BUTTON1;
    Fl::e_x=key->x()+key->w()/2;Fl::e_y=key->y()+key->h()/2;
    key->handle(FL_PUSH);refresh();
    require(status().find("Key down")!=std::string::npos,"Initial practice pointer press did not reach application");
    Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_state=0;Fl::e_x=key->x()+key->w()+10;key->handle(FL_RELEASE);refresh();
    require(status().find("Key up")!=std::string::npos||status().find("Ready")!=std::string::npos,
        "Practice pointer release outside did not reach application");
    Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_state=FL_BUTTON1;
    Fl::e_x=key->x()+key->w()/2;Fl::e_y=key->y()+key->h()/2;
    key->handle(FL_PUSH);refresh();
    require(status().find("Key down")!=std::string::npos,"Practice pointer press did not reach application");
    app.application.toggle(ui::Field::developer_mode,false);refresh();
    require(app.application.page()==ui::Page::console&&!app.application.page_visible(ui::Page::legacy_practice)&&
        !app.application.field(ui::Field::legacy_practice_audio).checked&&
        status().find("Key down")==std::string::npos,"Disabling Developer mode left practice active");
    app.application.select_page(ui::Page::legacy_practice);
    require(app.application.page()==ui::Page::console,"Hidden practice page was accessible");
    Fl::e_state=0;refresh();
    Fl::e_keysym=saved_key;Fl::e_state=saved_state;Fl::e_x=saved_x;Fl::e_y=saved_y;
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
template<class Widget>
Widget* visible_widget_at(Fl_Group& parent,ui::Rect bounds) {
    for(int i=0;i<parent.children();++i) {
        auto* child=parent.child(i);
        if(!child->visible_r())continue;
        if(auto* widget=dynamic_cast<Widget*>(child);widget&&
            ui::Rect{widget->x(),widget->y(),widget->w(),widget->h()}==bounds)return widget;
        if(auto* group=dynamic_cast<Fl_Group*>(child))if(auto* found=visible_widget_at<Widget>(*group,bounds))return found;
    }
    return nullptr;
}
NativeBitmap* visible_bitmap_at(Fl_Group& parent,ui::Rect bounds) {
    return visible_widget_at<NativeBitmap>(parent,bounds);
}
void prompts() {
    Fl_Double_Window host(400,160,"Native prompt regression");auto* previous=new Fl_Input(15,15,300,30);host.end();host.show();previous->take_focus();Fl::check();
    NativeServices services;std::optional<ui::ServiceResult> result;
    services.complete=[&](ui::ServiceResult value){result=std::move(value);};
    services.enqueue({{88,ui::ServiceKind::prompt,"Native Enter prompt","initial"}});services.poll();Fl::check();
    auto* dialog=Fl::modal();require(dialog&&dialog!=&host,"Native prompt did not isolate input in a modal window");
    require(dialog->label()&&std::string(dialog->label())=="Native Enter prompt","Native prompt retained a borrowed temporary title");
    auto* input=dynamic_cast<Fl_Input*>(Fl::focus());require(input&&input->window()==dialog,"Native prompt did not focus its editor");
    input->value("caf\xc3\xa9 \xf0\x9f\x8c\x8d");
    auto* accept=dynamic_cast<Fl_Return_Button*>(find_button(*dialog,"Continue"));require(accept,"Native prompt has no Enter default action");
    const auto presentation=ui::service_dialog({88,ui::ServiceKind::prompt,"Native Enter prompt","initial"});
    const auto geometry=ui::service_dialog_layout(presentation,host.w(),host.h(),[](const auto& text,int size,int width,ui::ServiceTextRole) {
        fl_font(theme::font,size);int height=0;fl_measure(text.c_str(),width,height,0);return height;
    });
    require(dialog->w()==geometry.frame.w&&dialog->h()==geometry.frame.h&&input->x()==geometry.input.x&&
        input->y()==geometry.input.y&&input->w()==geometry.input.w&&input->h()==geometry.input.h&&
        accept->x()==geometry.accept.x&&accept->y()==geometry.accept.y,
        "Native prompt did not consume the shared chrome layout");
    const auto old_key=Fl::e_keysym;Fl::e_keysym=FL_Enter;
    require(accept->handle(FL_SHORTCUT)!=0,"Native prompt default did not accept Enter");Fl::e_keysym=old_key;services.poll();Fl::check();
    require(result&&result->id==88&&!result->cancelled&&result->value=="caf\xc3\xa9 \xf0\x9f\x8c\x8d","Native prompt Enter changed UTF-8 text or did not complete");
    require(Fl::focus()==previous,"Native prompt completion did not restore prior focus");
    result.reset();services.enqueue({{89,ui::ServiceKind::prompt,"Native cancel prompt","retained"}});services.poll();Fl::check();
    dialog=Fl::modal();require(dialog,"Native cancel prompt did not open");auto* cancel=find_button(*dialog,"Cancel");require(cancel,"Native prompt lost Cancel action");
    cancel->do_callback();services.poll();Fl::check();
    require(result&&result->id==89&&result->cancelled&&Fl::focus()==previous,"Native prompt cancellation changed state or lost focus");
    result.reset();unsigned errors=0;services.error=[&](std::string){++errors;};
    services.enqueue({{92,ui::ServiceKind::prompt,"Declared prompt input limit","ab",3}});services.poll();Fl::check();
    dialog=Fl::modal();auto* limited=dynamic_cast<NativeInput*>(Fl::focus());
    require(limited&&limited->byte_limit==3,"Native prompt ignored its shared input limit");
    limited->insert_position(2);
    require(!limited->paste("cd")&&errors==1&&std::string(limited->value())=="ab"&&limited->insert_position()==2,
        "Native prompt rejected input after altering its text or selection");
    require(limited->paste("c")&&std::string(limited->value())=="abc","Native prompt rejected text within its shared input limit");
    // The shared completion path also protects against a native widget or
    // platform selector supplying a result without its ordinary edit callback.
    limited->value("abcd");find_button(*dialog,"Continue")->do_callback();services.poll();Fl::check();
    require(result&&result->id==92&&!result->error.empty()&&result->value.empty(),"Native prompt completion bypassed shared input validation");
    result.reset();services.enqueue({{90,ui::ServiceKind::prompt,"Shutdown prompt",""},
        {91,ui::ServiceKind::clipboard,"Queued copy","must not copy"}});
    services.poll();Fl::check();require(Fl::modal(),"Shutdown fixture did not open a prompt");
    services.queue.synchronize({},true);services.poll();Fl::check();
    require(!Fl::modal()&&!result&&!services.queue.next(),"Closing left a native prompt or dispatched a queued platform request");
    NativeServices file_services;
    file_services.enqueue({{93,ui::ServiceKind::open_file,"Native chooser retained title","/tmp"}});file_services.poll();Fl::check();
    auto* file_dialog=Fl::modal();
    require(file_dialog&&file_dialog->label()&&std::string(file_dialog->label())=="Native chooser retained title",
        "Native file chooser retained a borrowed temporary title");
    require(find_button(*file_dialog,ui::service_cancel_label)&&find_button(*file_dialog,ui::service_dialog({93,ui::ServiceKind::open_file}).accept_label),
        "Native chooser buttons did not consume shared service wording");
    file_services.cancel();Fl::check();require(!Fl::modal(),"Cancelling the title lifetime fixture retained its chooser");
}
void fast_receive_time_layout() {
    Launch launch;launch.simulation=true;launch.simulation_only=true;
    NativeApp app(launch);Fl::check();
    auto* window=application_window();require(window,"Receive time layout fixture has no native window");
#ifdef __linux__
    // Keep the requested client viewport independent of the window manager's work area.
    window->hide();window->set_override();window->show();Fl::check();
#endif
    const auto refresh=[] {
        const auto until=Clock::now()+std::chrono::milliseconds(130);
        while(Clock::now()<until)Fl::wait(.005);
        Fl::flush();
    };
    app.application.select(ui::Field::fast_mode,"fast");
    require(app.application.field(ui::Field::fast_mode).selected=="fast"&&
        app.application.field(ui::Field::fast_simulation).selected=="simulation",
        "Receive time layout fixture did not start in Fast simulation mode");
    app.application.select(ui::Field::fast_source,"text");
    app.application.select(ui::Field::fast_qr_brightness,"normal");
    app.application.edit(ui::Field::fast_text,"Receive time layout check");refresh();
    auto* receive_time=dynamic_cast<NativeCheckbox*>(find_button(*window,"Receive time"));
    require(receive_time&&!receive_time->visible_r(),"Ordinary Fast Console exposed Receive time");
    app.application.toggle(ui::Field::developer_mode,true);refresh();
    const auto& declarations=ui::console_screen();
    const auto qr_declaration=std::ranges::find(declarations,ui::Bitmap::fast_qr,&ui::Control::bitmap);
    auto* copy_signal=find_label(*window,"Copy selected",true);
    auto* paste_signal=find_label(*window,"Paste as message",true);
    auto* save_file=find_label(*window,"Save selected…",true);
    require(qr_declaration!=declarations.end()&&copy_signal&&paste_signal&&save_file,
        "Native Fast Console lacks the QR or result actions for the Receive time layout check");
    for(const auto dimensions:{std::array{ui::min_width,ui::fast_min_height},
            std::array{ui::default_width,ui::fast_default_height},std::array{1600,1000}}) {
        window->size(dimensions[0],dimensions[1]);refresh();
        require(window->w()==dimensions[0]&&window->h()==dimensions[1],
            "Native Fast Console did not reach the requested Receive time test size");
        const auto qr_bounds=app.application.control_layout(*qr_declaration,window->w(),window->h()).widget;
        const auto* qr=visible_bitmap_at(*window,qr_bounds);
        require(qr,"Fast Developer simulation lacks the visible QR");
        require(receive_time->visible_r()&&!receive_time->active_r(),
            "Fast Developer simulation must show Receive time disabled");
        require(qr->y()+qr->h()<=receive_time->y()&&
            copy_signal->x()+copy_signal->w()<=paste_signal->x()&&
            paste_signal->x()+paste_signal->w()+12<=receive_time->x()&&
            receive_time->x()+receive_time->w()<=save_file->x()&&
            receive_time->y()==paste_signal->y()&&receive_time->h()==paste_signal->h(),
            "Native Receive time does not fit alongside the signal actions below the QR");
        const auto geometry=ui::checkbox_layout(receive_time->w(),receive_time->h());
        fl_font(receive_time->labelfont(),receive_time->labelsize());
        require(ui::drawable(geometry.box)&&fl_width(receive_time->label())+8<=geometry.label.w&&
            fl_height()<=geometry.label.h,"Native Receive time checkbox clips its indicator or label");
        capture_fast_layout(*window,"console-receive-time",true);
    }
    app.application.toggle(ui::Field::developer_mode,false);refresh();
    require(!receive_time->visible_r(),"Leaving Developer mode retained the native Receive time checkbox");
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
void screensaver_presentation() {
    Launch launch;NativeApp app(launch);Fl::check();
    auto* window=application_window();require(window,"Screensaver has no native window");
    using F=ui::Field;
    require(app.application.field(F::fast_mode).selected=="screensaver"&&app.application.page()==ui::Page::screensaver,
        "Ordinary native launch did not start in Screensaver");
    const auto find_choice=[&](Fl_Group& parent,std::string_view label,auto&& self)->NativeChoice* {
        for(int i=0;i<parent.children();++i) {
            auto* child=parent.child(i);
            if(!child->visible_r())continue;
            if(auto* choice=dynamic_cast<NativeChoice*>(child);choice&&choice->size()>1&&
               literal_menu_text(choice->text(0))==label)return choice;
            if(auto* group=dynamic_cast<Fl_Group*>(child))if(auto* found=self(*group,label,self))return found;
        }
        return nullptr;
    };
    const auto find_widget=[&]<class Widget>(Fl_Group& parent,auto&& self)->Widget* {
        for(int i=0;i<parent.children();++i) {
            auto* child=parent.child(i);
            if(!child->visible_r())continue;
            if(auto* found=dynamic_cast<Widget*>(child))return found;
            if(auto* group=dynamic_cast<Fl_Group*>(child))if(auto* found=self.template operator()<Widget>(*group,self))return found;
        }
        return nullptr;
    };
    auto* selector=find_choice(*window,"Screensaver",find_choice);
    auto* orbit=find_choice(*window,"LEO",find_choice);
    auto* projection=find_choice(*window,"2D map",find_choice);
    auto* map=find_widget.template operator()<NativeBitmap>(*window,find_widget);
    auto* passes=find_widget.template operator()<NativeRecords>(*window,find_widget);
    require(selector&&orbit&&projection&&map&&passes&&map->pointer,"Screensaver omitted map, pass list or display choices");
    const auto rating_visible=[&] {
        const auto& rows=app.application.field(F::legacy_sat_passes).records;
        const auto pass=std::ranges::find_if(rows,[](const auto& row){return row.enabled;});
        require(pass!=rows.end(),"No forecast to check for a visible rating");
        const auto cell=std::ranges::find_if(pass->cells,[](const auto& c){return c.text.starts_with("FT ");});
        require(cell!=pass->cells.end(),"Missing self-labelled FT rating");
        const auto* row=record_widget(*passes,cell->text);
        require(row&&row->visible_r()&&row->y()>=passes->y()&&row->y()+row->h()<=passes->y()+passes->h(),
                "First rated pass is outside the view");
        for(int i=0;i<row->children();++i) {
            const auto* label=row->child(i);
            if(!label->label()||label->label()!=cell->text)continue;
            fl_font(label->labelfont(),label->labelsize());
            require(label->x()>=passes->x()&&label->x()+label->w()<=passes->x()+passes->w()-Fl::scrollbar_size()&&
                    fl_width(label->label())<=label->w(),"FT rating clipped in the native forecast");
            return;
        }
        throw std::runtime_error("No native FT label on the first pass");
    };
    auto* simple=dynamic_cast<NativeCheckbox*>(find_button(*window,"Simple mode",true));
    auto* developer=dynamic_cast<NativeCheckbox*>(find_button(*window,"Developer mode",true));
    require(simple&&developer&&simple->active_r()&&!simple->value()&&orbit->value()==0&&
            selector->x()+selector->w()<simple->x()&&simple->x()+simple->w()<orbit->x(),
            "Missing Screensaver defaults or overlapping controls");
    const auto settle=[&] {
        const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(170);
        while(std::chrono::steady_clock::now()<until)Fl::wait(.005);
    };
    simple->value(1);simple->do_callback();settle();
    require(!developer->visible_r()&&selector->size()==7&&literal_menu_text(selector->text(2))=="Matrix Modem",
            "Simple mode left advanced native choices visible");
    simple->value(0);simple->do_callback();settle();
    require(developer->visible_r()&&selector->size()==10&&literal_menu_text(selector->text(4))=="Satellite Matrix",
            "Leaving Simple mode failed to restore the native selector");
    require(orbit->size()==4&&literal_menu_text(orbit->text(2))=="LEO Tunnel","Tunnel orbit selector missing");
    orbit->picked(orbit->menu()+2);settle();
    require(app.application.field(F::satellite_orbit).selected=="leo-tunnel","Tunnel view failed");
    orbit->picked(orbit->menu()+1);settle();
    require(app.application.field(F::satellite_orbit).selected=="geo","Screensaver GEO selection failed");
    orbit->picked(orbit->menu());settle();
    projection->picked(projection->menu()+1);settle();
    require(app.application.field(F::legacy_sat_projection).selected=="globe","Screensaver globe selection did not reach the shared view");
    auto* terrain=find_choice(*window,"Terrain 1×",find_choice);
    require(terrain&&terrain->active_r(),"Terrain choice missing on Screensaver globe");
    require(projection->size()==12&&literal_menu_text(projection->text(2))=="Planetarium",
            "Missing Planetarium or compass projections");
    terrain->picked(terrain->menu()+2);settle();
    require(app.application.field(F::screensaver_terrain).selected=="25","Cannot choose terrain scale");
    projection->picked(projection->menu()+2);settle();
    require(!terrain->visible_r()&&app.application.field(F::legacy_sat_projection).selected=="sky"&&
            find_choice(*window,"Rotate",find_choice),"Planetarium lost rotation or retained terrain controls");
    rating_visible();
    projection->picked(projection->menu()+10);settle();
    require(app.application.field(F::legacy_sat_projection).selected=="NW","Northwest projection not selectable");
    projection->picked(projection->menu());settle();
    require(app.application.field(F::legacy_sat_projection).selected=="flat","Screensaver map selection did not reach the shared view");
    rating_visible();
    const auto& rows=app.application.field(F::legacy_sat_passes).records;
    const auto pass=std::ranges::find_if(rows,[](const auto& row){return row.enabled;});
    require(pass!=rows.end()&&passes->selected,"Screensaver has no selectable predicted passes");
    const auto pass_id=pass->id;
    passes->selected(pass_id);settle();
    require(app.application.field(F::legacy_sat_passes).selected==pass_id&&
        app.application.field(F::fast_mode).selected=="screensaver","Pass preview changed the modem selection");
}
void tunnel_planetarium_native_drag_reanchors() {
    using F=ui::Field;
    Launch launch;launch.simulation=true;launch.simulation_only=true;
    NativeApp app(launch);
    auto& model=app.application;
    auto* window=application_window();
    require(window,"Tunnel fixture has no native window");
    model.select(F::fast_mode,"tunnel");
    model.activate(ui::Command::tunnel_full_map);
    const auto overlay=model.overlay();
    require(bool(overlay),"Satellite Tunnel full map did not open");
    model.select(F::tunnel_map_projection,"sky");
    const auto map_control=std::ranges::find(overlay->controls,ui::Bitmap::tunnel_map,&ui::Control::bitmap);
    require(map_control!=overlay->controls.end(),"Tunnel map control missing");
    NativeBitmap* map=nullptr;
    const auto until=Clock::now()+std::chrono::seconds(5);
    while(Clock::now()<until) {
        Fl::wait(.005);
        const auto bounds=model.control_layout(*map_control,window->w(),window->h(),overlay->controls).widget;
        map=visible_bitmap_at(*window,bounds);
        if(map&&map->pannable)break;
    }
    require(map&&map->pannable&&map->w()>80&&map->h()>40,"Tunnel planetarium is not a pannable native bitmap");
    // Layout may be ready before the window's first expose. NativeBitmap
    // accepts coordinates only after drawing the current image and bounds.
    window->wait_for_expose();window->redraw();Fl::flush();
    const auto digest=[&] {
        const auto source=model.bitmap(*map_control).source;
        std::uint64_t value=1469598103934665603ULL;
        source.paint(full_bitmap_request(320,160,false,true),[&](unsigned,unsigned,PixelBlock block) {
            for(std::size_t i=0;i<block.stride_bytes*block.height;++i)
                value=(value^block.pixels[i])*1099511628211ULL;
        });
        return value;
    };
    const int saved_x=Fl::e_x,saved_y=Fl::e_y,saved_key=Fl::e_keysym,saved_state=Fl::e_state;
    const auto pointer=[&](int event,int x,int y) {
        Fl::e_x=map->x()+x;Fl::e_y=map->y()+y;
        Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;
        Fl::e_state=event==FL_RELEASE?0:FL_BUTTON1;
        require(map->handle(event),event==FL_PUSH?"Native Tunnel map ignored a press":
                event==FL_DRAG?"Native Tunnel map ignored a drag":"Native Tunnel map ignored a release");
    };
    const auto before=digest();
    const int cx=map->w()/2,cy=map->h()/2;
    pointer(FL_PUSH,cx,cy);
    require(digest()==before,"A stationary Tunnel planetarium press changed its view");
    pointer(FL_DRAG,cx+map->w()/8,cy+map->h()/12);
    const auto first_turn=digest();
    require(first_turn!=before,"First native Tunnel drag did not rotate the planetarium");
    pointer(FL_RELEASE,cx+map->w()/8,cy+map->h()/12);
    // Let the adapter present the rotated sky before grabbing it elsewhere.
    const auto refresh=Clock::now()+std::chrono::milliseconds(130);
    while(Clock::now()<refresh)Fl::wait(.005);
    Fl::flush();
    const auto resting=digest();
    const int second_x=map->w()*9/10,second_y=cy;
    pointer(FL_PUSH,second_x,second_y);
    require(digest()==resting,
            "A new off-center press reused the previous native Tunnel drag anchor");
    pointer(FL_DRAG,second_x-8,second_y+6);
    const auto second_turn=digest();
    require(second_turn!=resting,"Native Tunnel failed to rotate from the second press");
    pointer(FL_RELEASE,second_x-8,second_y+6);
    require(digest()==second_turn,"Tunnel planetarium release changed the completed rotation");
    pointer(FL_PUSH,cx/3,cy/2);
    pointer(FL_RELEASE,cx/3,cy/2);
    require(digest()==second_turn,"A click without dragging moved the Tunnel planetarium");
    Fl::e_x=saved_x;Fl::e_y=saved_y;Fl::e_keysym=saved_key;Fl::e_state=saved_state;
    model.dismiss_overlay();
}
void recovery_presentation() {
    using F=ui::Field;
    using P=ui::Page;
    Launch launch;launch.simulation=true;launch.simulation_only=true;
    NativeApp app(launch);
    auto& model=app.application;
    auto* window=application_window();require(window,"Recovery fixture has no native window");
    const auto refresh=[] {
        const auto end=Clock::now()+std::chrono::milliseconds(130);
        while(Clock::now()<end)Fl::wait(.005);
        Fl::flush();
    };
    const auto bounds=[&](F field,ui::Bitmap bitmap=ui::Bitmap::none) {
        const auto& screen=ui::console_screen();
        const auto entry=std::ranges::find_if(screen,[&](const auto& c) {
            return c.field==field&&c.bitmap==bitmap&&(field==F::fast_mode||c.page==P::recovery);
        });
        require(entry!=screen.end(),"Missing recovery declaration");
        return model.control_layout(*entry,window->w(),window->h()).widget;
    };
    const auto press=[&](const char* text) {
        auto* button=find_button(*window,text,true);
        if(!button||!button->active_r())throw std::runtime_error(std::string("Unavailable recovery button ")+text);
        button->do_callback();refresh();
    };
    model.select(F::fast_mode,"screensaver");refresh();
    auto* developer=dynamic_cast<NativeCheckbox*>(find_button(*window,"Developer mode",true));
    require(developer&&developer->active_r()&&!developer->value(),"Developer control missing on Screensaver");
    developer->value(1);developer->do_callback();refresh();
    auto* selector=visible_widget_at<NativeChoice>(*window,bounds(F::fast_mode));
    require(selector&&selector->size()>2&&literal_menu_text(selector->text(selector->size()-3))=="Satellite Predictions"&&
            literal_menu_text(selector->text(selector->size()-2))=="Satellite Recovery",
            "Satellite Predictions and Recovery are not the final native Developer options");
    selector->picked(selector->menu()+selector->size()-2);refresh();
    require(model.page()==P::recovery&&model.field(F::recovery_source).selected=="simulation"&&
            model.field(F::recovery_source).options.size()==2&&
            model.field(F::recovery_source).options.back().id=="discover_sim"&&!model.audio_allowed(),
            "Recovery opened outside the simulation-only station");
    window->size(ui::legacy_min_width,ui::legacy_min_height);refresh();
    const auto* warning=visible_widget_at<NativeEditor>(*window,bounds(F::recovery_warning));
    const auto* map=visible_bitmap_at(*window,bounds(F::count,ui::Bitmap::legacy_sat_map));
    auto* targets=visible_widget_at<NativeRecords>(*window,bounds(F::recovery_targets));
    require(warning&&warning->read_only&&map&&map->pointer&&targets&&targets->selected&&targets->active_r(),
            "Recovery warning, interactive map or target list missing at minimum size");
    auto* maintain=dynamic_cast<NativeCheckbox*>(find_button(*window,"Maintain after recovery",true));
    require(maintain&&maintain->active_r()&&!maintain->value(),"Missing optional recovery maintenance control");
    maintain->value(1);maintain->do_callback();refresh();
    require(model.field(F::recovery_maintain).checked&&!model.field(F::recovery_probe).checked,
            "Maintenance did not start in receive-only mode");
    const auto& rows=model.field(F::recovery_targets).records;
    const auto candidate=std::ranges::find_if(rows,[](const auto& row) {
        return row.enabled&&!row.cells.empty()&&row.cells.front().text.starts_with("[ ] ");
    });
    require(candidate!=rows.end(),"No unselected recovery target available");
    const auto id=candidate->id;
    targets->selected(id);refresh();
    const auto selected=std::ranges::find(rows,id,&ui::Record::id);
    require(selected!=rows.end()&&!selected->cells.empty()&&selected->cells.front().text.starts_with("[x] "),
            "Native record click did not select a target");
    press("Survey");
    require(!targets->visible_r()&&!map->visible_r()&&visible_bitmap_at(*window,bounds(F::count,ui::Bitmap::recovery_scan))&&
            visible_widget_at<NativeEditor>(*window,bounds(F::recovery_survey))&&warning->visible_r(),
            "Survey failed to replace the map with search coverage");
    press("Evidence");
    require(visible_widget_at<NativeEditor>(*window,bounds(F::recovery_results))&&
            !find_label(*window,"Target search ranges and forecasts",true)&&warning->visible_r(),
            "Evidence did not expand or obscured the warning");
    press("Predictions");
    auto* save=find_button(*window,"Save predictions",true);
    auto* discard=find_button(*window,"Discard unsaved",true);
    auto* view=visible_widget_at<NativeChoice>(*window,bounds(F::recovery_prediction_view));
    require(view&&literal_menu_text(view->text())=="Current search"&&
            visible_widget_at<NativeEditor>(*window,bounds(F::recovery_predictions))&&
            model.field(F::recovery_predictions).text.find("/simulation/")!=std::string::npos&&
            save&&discard&&!save->active_r()&&!discard->active_r()&&warning->visible_r(),
            "Unverified simulation should show its view and save folder with Save disabled");
    press("TLE export");
    auto* export_button=find_button(*window,"Save TLE",true);
    auto* preview=visible_widget_at<NativeEditor>(*window,bounds(F::recovery_tle_text));
    require(preview&&preview->read_only&&export_button&&!export_button->active_r()&&
            visible_widget_at<NativeEditor>(*window,bounds(F::recovery_tle_status))&&
            model.field(F::recovery_tle_status).text.find("/exports/")!=std::string::npos&&
            !save->visible_r()&&!view->visible_r()&&warning->visible_r(),"Missing native TLE preview or folder before recovery");
    press("Overview");
    require(targets->visible_r()&&map->visible_r(),"Overview did not restore recovery targets and map");
    model.select(F::recovery_source,"discover_sim");refresh();
    auto* center=visible_widget_at<NativeInput>(*window,bounds(F::recovery_center));
    auto* width=visible_widget_at<NativeInput>(*window,bounds(F::recovery_width));
    auto* tx_center=visible_widget_at<NativeInput>(*window,bounds(F::recovery_tx_center));
    auto* tx_width=visible_widget_at<NativeInput>(*window,bounds(F::recovery_tx_width));
    auto* no_hf=visible_widget_at<NativeCheckbox>(*window,bounds(F::recovery_no_hf));
    require(center&&width&&!center->readonly()&&!width->readonly()&&
            tx_center&&tx_width&&!tx_center->readonly()&&!tx_width->readonly()&&no_hf&&
            !find_button(*window,"Discard unsaved",true)&&targets->visible_r()&&map->visible_r()&&
            model.field(F::recovery_center).text=="145825000"&&
            model.field(F::recovery_width).text=="10000"&&
            model.field(F::recovery_no_hf).checked&&
            model.field(F::recovery_status).text.find("cannot identify a relay")!=std::string::npos,
            "Unknown-transponder discovery controls or limitations are not presented correctly");
    model.edit(F::recovery_center,"145825000x");refresh();
    require(!model.enabled(ui::Command::recovery_start),"Native discovery accepted malformed center frequency");
    model.edit(F::recovery_center,"145825000");refresh();
    require(model.enabled(ui::Command::recovery_start),"Native discovery did not recover from corrected frequency");
    model.select(F::recovery_source,"simulation");refresh();
    require(targets->visible_r()&&map->visible_r()&&!center->visible_r()&&!width->visible_r()&&
            !tx_center->visible_r()&&!tx_width->visible_r()&&!no_hf->visible_r(),
            "Returning from discovery did not restore catalog selection UI");
    maintain->value(1);maintain->do_callback();refresh();
    press("Start search");
    require(!maintain->active_r()&&model.field(F::recovery_maintain).checked,
            "Recovery maintenance setting changed during search");
    press("Survey");
    require(!targets->active_r()&&warning->visible_r(),"Running survey exposed target editing or hid the warning");
    press("Stop · disarm");press("Overview");
    require(targets->active_r()&&!model.field(F::recovery_probe).checked,"Stop did not release recovery settings");
    developer->value(0);developer->do_callback();refresh();
    require(model.page()==P::screensaver&&!targets->visible_r()&&!find_button(*window,"Start search",true),
            "Leaving Developer mode did not hide recovery");
}
void fast_mode_visibility() {
    Launch launch;launch.simulation=true;NativeApp app(launch);Fl::check();
    auto* window=application_window();require(window,"Fast fixture has no native window");
    const std::function<NativeChoice*(Fl_Group&)> mode_choice=[&](Fl_Group& group) -> NativeChoice* {
        for(int i=0;i<group.children();++i) {
            auto* child=group.child(i);
            if(auto* choice=dynamic_cast<NativeChoice*>(child);choice&&choice->size()==10&&
                literal_menu_text(choice->text(0))=="Screensaver"&&literal_menu_text(choice->text(1))=="Fast Modem"&&
                literal_menu_text(choice->text(2))=="Satellite Tunnel"&&
                literal_menu_text(choice->text(3))=="Matrix Modem"&&literal_menu_text(choice->text(4))=="Satellite Matrix"&&
                literal_menu_text(choice->text(5))=="Legacy Modem"&&literal_menu_text(choice->text(6))=="Satellite Radiotellegraphy"&&
                literal_menu_text(choice->text(7))=="Legacy Monitor"&&
                literal_menu_text(choice->text(8))=="Satellite Predictions")return choice;
            if(auto* nested=dynamic_cast<Fl_Group*>(child))if(auto* choice=mode_choice(*nested))return choice;
        }
        return nullptr;
    };
    require(!(Fl_Preferences::file_access()&Fl_Preferences::ALL_WRITE_OK),"File chooser preferences may write implicitly");
    auto* selector=mode_choice(*window);
    auto* choose=find_button(*window,"Attach file…");auto* transmit=find_button(*window,"Transmit text");
    auto* regular=find_button(*window,"Run simulation");
    require(!find_button(*window,"Listen")&&!find_button(*window,"Pause listening"),"Fast retained listening controls");
    const auto field_widget=[&]<class Widget>(const char* label,bool visible_only=false) -> Widget* {
        auto* heading=find_label(*window,label,visible_only);if(!heading)return nullptr;
        for(int i=0;i<heading->parent()->children();++i)if(auto* widget=dynamic_cast<Widget*>(heading->parent()->child(i)))return widget;
        return nullptr;
    };
    Fl_Button* fast_attach=nullptr;
    const std::function<void(Fl_Group&)> find_attach=[&](Fl_Group& group) {
        const auto expected=ui::DesktopLayout(window->w(),window->h())[ui::Slot::fast_source_action];
        for(int i=0;i<group.children();++i) {
            auto* child=group.child(i);
            if(auto* button=dynamic_cast<Fl_Button*>(child);button&&button->x()==expected.x&&button->y()==expected.y)fast_attach=button;
            if(auto* nested=dynamic_cast<Fl_Group*>(child))find_attach(*nested);
        }
    };
    find_attach(*window);choose=fast_attach;
    auto* expected_snr=field_widget.template operator()<NativeChoice>("Expected");
    auto* profile=field_widget.template operator()<NativeChoice>("Channel profile");
    auto* symbol_rate=field_widget.template operator()<NativeChoice>("Symbol rate");
    auto* security=field_widget.template operator()<NativeChoice>("Security");
    auto* text=field_widget.template operator()<NativeEditor>("Message");
    NativeChoice* brightness=nullptr;
    const std::function<void(Fl_Group&)> find_fast_editor=[&](Fl_Group& group) {
        const auto expected=ui::DesktopLayout(window->w(),window->h())[ui::Slot::fast_text];
        for(int i=0;i<group.children();++i) {
            auto* child=group.child(i);
            if(auto* editor=dynamic_cast<NativeEditor*>(child);editor&&editor->x()==expected.x&&editor->y()==expected.y)text=editor;
            const auto qr_choice=ui::DesktopLayout(window->w(),window->h())[ui::Slot::fast_qr_brightness];
            if(auto* choice=dynamic_cast<NativeChoice*>(child);choice&&choice->x()==qr_choice.x&&choice->y()==qr_choice.y)brightness=choice;
            if(auto* nested=dynamic_cast<Fl_Group*>(child))find_fast_editor(*nested);
        }
    };
    find_fast_editor(*window);
    auto* file=field_widget.template operator()<NativeInput>("Source file");
    auto* tape_time=field_widget.template operator()<NativeInput>("Tape time (UTC)");
    auto* mark_tape=find_button(*window,"Mark tape");
    auto* fast_margin=field_widget.template operator()<NativeInput>("Search margin (x)");
    auto* fast_shift=field_widget.template operator()<NativeInput>("RF shift (Hz)");
    require(selector&&security&&expected_snr&&profile&&symbol_rate&&text&&file&&choose&&transmit&&brightness&&regular,"Fast fixture lacks native controls");
    require(tape_time&&mark_tape&&fast_margin&&fast_shift,"Fast fixture lacks native tape or receiver controls");
    require(selector->value()==3&&app.application.field(ui::Field::fast_mode).selected=="matrix"&&!find_button(*window,"Fast"),
        "Modem selector did not default to Matrix Modem or retained the obsolete Fast toggle");
    app.application.toggle(ui::Field::fast_mode,true);
    app.application.select(ui::Field::fast_mode,"invalid-mode");
    require(app.application.field(ui::Field::fast_mode).selected=="matrix","Obsolete toggle or invalid selection changed the modem");
    const auto refresh=[] {
        const auto until=Clock::now()+std::chrono::milliseconds(130);
        while(Clock::now()<until)Fl::wait(.005);
        Fl::flush();
    };
    const auto select_security=[&](std::string_view id) {
        const auto& options=app.application.field(ui::Field::fast_encryption).options;
        const auto option=std::ranges::find(options,id,&ui::Option::id);
        require(option!=options.end()&&security->visible_r()&&security->active_r(),
            "Fast native Console omitted a security choice");
        security->picked(security->menu()+std::distance(options.begin(),option));refresh();
    };
    const auto verify_audio=[&](ui::Field volume_field,ui::Field exclusive_field,ui::Field device_field=ui::Field::count) {
        const auto native_field=[&]<class Widget>(ui::Field field) -> Widget* {
            const auto& declarations=ui::console_screen();
            const auto found=std::find_if(declarations.begin(),declarations.end(),[&](const auto& c){return c.field==field;});
            require(found!=declarations.end(),"Audio control lacks its shared declaration");
            const auto expected=app.application.control_layout(*found,window->w(),window->h()).widget;
            Widget* result=nullptr;
            const std::function<void(Fl_Group&)> locate=[&](Fl_Group& group) {
                for(int i=0;i<group.children();++i) {
                    auto* child=group.child(i);
                    if(auto* widget=dynamic_cast<Widget*>(child);widget&&widget->visible_r()&&
                       ui::Rect{widget->x(),widget->y(),widget->w(),widget->h()}==expected)result=widget;
                    if(auto* nested=dynamic_cast<Fl_Group*>(child))locate(*nested);
                }
            };
            locate(*window);return result;
        };
        auto* volume=native_field.template operator()<NativeChoice>(volume_field);
        auto* exclusive=native_field.template operator()<NativeCheckbox>(exclusive_field);
        require(volume&&volume->active_r()&&exclusive&&volume->size()==28&&
            app.application.field(volume_field).selected=="100"&&!exclusive->value(),
            "Native audio controls must start at unchanged 100% gain and shared audio");
        for(const auto* id:{"0.01","175","100"}) {
            const auto& options=app.application.field(volume_field).options;
            const auto option=std::find_if(options.begin(),options.end(),[&](const auto& value){return value.id==id;});
            require(option!=options.end(),"Native TX volume omitted a required endpoint or default");
            volume->picked(volume->menu()+std::distance(options.begin(),option));refresh();
            require(app.application.field(volume_field).selected==id,"Native TX volume callback did not reach its modem");
        }
        const bool supported=app.application.field(exclusive_field).enabled;
        require(static_cast<bool>(exclusive->active_r())==supported,"Native Exclusive availability differs from the backend capability");
        exclusive->value(1);exclusive->do_callback();refresh();
        require(app.application.field(exclusive_field).checked==supported,"Native Exclusive callback bypassed or missed its capability check");
        if(supported&&device_field==ui::Field::fast_device) {
            auto* device=native_field.template operator()<NativeChoice>(ui::Field::transceiver_device);
            const auto& choices=app.application.field(ui::Field::transceiver_device).options;
            const auto split=std::find_if(choices.begin(),choices.end(),[](const auto& option){
                return option.id=="default-shared-tx";
            });
            require(device&&device->active_r()&&split!=choices.end(),"Native Fast Exclusive hid the shared output choice");
            device->picked(device->menu()+std::distance(choices.begin(),split));refresh();
            require(app.application.field(device_field).selected=="default-shared-tx"&&exclusive->value()&&volume->active_r(),
                "Native shared Fast playback disabled Exclusive input or TX volume");
        }
        exclusive->value(0);exclusive->do_callback();refresh();
        require(!app.application.field(exclusive_field).checked,"Native Exclusive callback did not restore shared audio");
        if(device_field!=ui::Field::count) {
            auto* device=native_field.template operator()<NativeChoice>(ui::Field::transceiver_device);
            require(device&&device->active_r()&&!app.application.field(ui::Field::transceiver_device).options.empty(),
                "Native modem audio-device control is not a populated dropdown");
            const auto last=app.application.field(ui::Field::transceiver_device).options.back().id;
            const auto last_index=app.application.field(ui::Field::transceiver_device).options.size()-1;
            device->picked(device->menu()+last_index);refresh();
            require(app.application.field(device_field).selected==last,"Native device dropdown selected the wrong device identity");
            device->picked(device->menu());refresh();
            require(app.application.field(device_field).selected=="default"&&app.application.field(device_field).text=="default",
                "Native device dropdown did not restore the system default");
            if(device_field==ui::Field::legacy_device) {
                auto* mode=native_field.template operator()<NativeChoice>(ui::Field::legacy_profile);
                const auto& profiles=app.application.field(ui::Field::legacy_profile).options;
                // FLTK counts the terminating empty menu item in size().
                require(mode&&mode->active_r()&&profiles.size()==23&&mode->size()==int(profiles.size())+1&&
                        std::ranges::count(profiles,true,&ui::Option::enabled)==18,
                        "Native Legacy modulation menu is incomplete");
                auto* alerts=native_field.template operator()<NativeCheckbox>(ui::Field::legacy_sos_notifications);
                auto* history=native_field.template operator()<NativeCheckbox>(ui::Field::legacy_sos_search);
                require(alerts&&history&&alerts->active_r()&&history->active_r()&&alerts->value()&&!history->value(),
                        "Native SOS notifications must be visible and on independently of historical search");
                alerts->value(0);alerts->do_callback();refresh();
                require(!app.application.field(ui::Field::legacy_sos_notifications).checked&&!history->value(),
                        "Native SOS toggle changed historical search or failed to reach Legacy");
                alerts->value(1);alerts->do_callback();refresh();
                require(app.application.field(ui::Field::legacy_sos_notifications).checked&&!history->value(),
                        "Native SOS notifications could not be restored");
                const auto widest=std::ranges::find(profiles,"contestia64-2000",&ui::Option::id);
                require(widest!=profiles.end(),"Missing wide Contestia profile");
                mode->picked(mode->menu()+std::distance(profiles.begin(),widest));refresh();
                require(mode->mvalue()&&std::string(mode->mvalue()->label())=="Contestia 2000/64"&&
                    app.application.field(ui::Field::legacy_profile).selected=="contestia64-2000",
                    "Native modulation menu split or changed the slash-delimited label");
                auto* squelch=native_field.template operator()<NativeChoice>(ui::Field::legacy_squelch);
                auto* channels=native_field.template operator()<NativeChoice>(ui::Field::transceiver_channels);
                const auto waterfall=ui::DesktopLayout(window->w(),window->h())[ui::Slot::legacy_waterfall];
                const auto tabs=app.application.tabs_bounds(window->w(),window->h());
                const bool developer=app.application.field(ui::Field::developer_mode).checked;
                require(squelch&&squelch->active_r()&&bool(channels)==developer&&
                    (!channels||(channels->active_r()&&channels->y()==device->y()&&device->x()+device->w()<channels->x()))&&
                    selector->y()+selector->h()<=device->y()-ui::label_height&&
                    device->y()+device->h()<=tabs.y&&squelch->x()==ui::margin&&
                    squelch->x()+squelch->w()<waterfall.x&&
                    squelch->y()+squelch->h()<volume->y()-ui::label_height,
                    "Native device and channels must stay between modem and tabs with Legacy Squelch below the draft");
                const auto& declarations=ui::console_screen();
                const auto device_declaration=std::find_if(declarations.begin(),declarations.end(),[](const auto& c){return c.field==ui::Field::transceiver_device;});
                const auto squelch_declaration=std::find_if(declarations.begin(),declarations.end(),[](const auto& c){return c.field==ui::Field::legacy_squelch;});
                require(device_declaration<squelch_declaration,"Legacy keyboard traversal must reach Audio device before Squelch");
            }
        }
    };
    app.application.edit(ui::Field::matrix_message_bits,"001");
    for(const auto size:{std::pair{ui::default_width,ui::default_height},std::pair{ui::min_width,ui::min_height}}) {
        window->size(size.first,size.second);refresh();
        selector->picked(selector->menu()+1);refresh();
        app.application.select(ui::Field::fast_profile,"acoustic-short");refresh();
        require(app.application.field(ui::Field::fast_mode).selected=="fast"&&selector->visible_r()&&selector->active_r()&&choose->visible_r()&&text->visible_r()&&
            transmit->visible_r()&&brightness->visible_r()&&brightness->active_r()&&security->visible_r()&&
            app.application.field(ui::Field::fast_encryption).selected=="amateur_zeros"&&!regular->visible_r(),
            "Fast Modem selection did not show the default AMATEUR zeros interface");
        require(app.application.field(ui::Field::fast_sim_spread).selected=="acoustic-worst"&&
            app.application.field(ui::Field::fast_expected_snr).selected=="generous:10",
            "Fast Console did not select the default Short acoustic spread and SNR");
        int minimum_width=0,minimum_height=0;
        window->get_size_range(&minimum_width,&minimum_height);
        require(minimum_width==ui::min_width&&minimum_height==ui::fast_min_height,
            "FLTK did not expose the active Fast minimum-size hint");
        window->size(window->w(),ui::default_height);refresh();
        window->size(window->w(),ui::fast_min_height);refresh();
        require(window->h()==ui::fast_min_height,
            "FLTK could not resize a large Fast window down to the supported compact height");
        require(tape_time->visible_r()&&tape_time->active_r(),"Fast compact Console hid its tape-time editor");
        require(mark_tape->visible_r()&&!mark_tape->active_r()&&!mark_tape->value()&&
            !fast_margin->visible_r()&&fast_shift->visible_r()&&fast_shift->active_r(),
            "Fast ordinary Console exposed an advanced setting or hid the shared RF shift");
        tape_time->value("2024-02-29 86399");tape_time->do_callback();refresh();
        require(app.application.field(ui::Field::fast_epoch).text=="2024-02-29 86399",
            "Native tape-time edits did not reach Fast Console settings");
        tape_time->value("");tape_time->do_callback();refresh();
        selector->picked(selector->menu()+3);refresh();
        window->get_size_range(&minimum_width,&minimum_height);
        require(minimum_height==ui::matrix_min_height&&window->h()>=ui::matrix_min_height,
            "FLTK Matrix transition did not restore its minimum hint and enlarge the compact window");
        const auto matrix_size=app.application.window_sizing();
        const int below_minimum_height=matrix_size.min_height-24;
        window->resize(window->x(),window->y(),window->w(),below_minimum_height);
        for(int frame=0;frame<3;++frame) {
            refresh();
            require(window->h()==below_minimum_height,
                "FLTK Matrix mode repeatedly overrode a short native window after applying its minimum hint");
        }
        window->size(window->w(),matrix_size.height);refresh();
        selector->picked(selector->menu()+1);refresh();
        window->get_size_range(&minimum_width,&minimum_height);
        require(minimum_height==ui::fast_min_height,
            "FLTK transition back to Fast did not restore its compact minimum hint");
        window->size(window->w(),ui::fast_min_height);refresh();
        verify_audio(ui::Field::fast_volume,ui::Field::fast_exclusive,ui::Field::fast_device);
        for(int i=0;i<4;++i) {
            brightness->picked(brightness->menu()+i);refresh();
            require(app.application.field(ui::Field::fast_qr_brightness).selected==std::array{"normal","dim","dark","off"}[i],
                "Fast native QR choice did not update its independent brightness");
        }
        auto* console_tab=find_button(*window,"Console");
        auto* modem_tab=find_button(*window,"Modem details");
        auto* simulation_tab=find_button(*window,"Sim / live");
        require(console_tab&&console_tab->visible_r()&&modem_tab&&!modem_tab->visible_r()&&
                simulation_tab&&!simulation_tab->visible_r(),
            "Fast Console did not hide Modem details and Sim / live outside Developer mode");
        const auto verify_fast_page=[&](ui::Page page) {
            app.application.select_page(page);refresh();
            const auto viewport=app.application.page_bounds(window->w(),window->h());
            for(const auto& declaration:ui::console_screen()) {
                if(declaration.scope!=ui::ScreenScope::fast||declaration.page!=page||declaration.persistent||
                   !app.application.control(declaration).visible)continue;
                const auto frame=app.application.control_layout(declaration,window->w(),window->h()).frame;
                require(frame.x>=viewport.x&&frame.y>=viewport.y&&frame.x+frame.w<=viewport.x+viewport.w&&
                    frame.y+frame.h<=viewport.y+viewport.h,
                    "Visible Fast control escaped its actual page viewport at the compact height");
            }
        };
        verify_fast_page(ui::Page::console);
        auto* signals_browser=field_widget.template operator()<NativeRecords>("Signals",true);
        auto* fast_baseband=field_widget.template operator()<NativeChoice>("Baseband osc.",true);
        auto* fast_spread=field_widget.template operator()<NativeChoice>("Doppler / delay",true);
        require(signals_browser&&fast_baseband&&fast_spread,"Native Fast Console omitted Signals or receiver declarations");
        const auto widget_rect=[](const Fl_Widget& widget) {
            return ui::Rect{widget.x(),widget.y(),widget.w(),widget.h()};
        };
        const auto minimum_baseband=widget_rect(*fast_baseband);
        const auto initial_expected=widget_rect(*expected_snr);
        const auto initial_profile=widget_rect(*profile);
        const auto initial_size=std::array{window->w(),window->h()};
        const std::string preview="RECEIVED · authenticated · 150 bytes · Help is on the way. The first team will approach from the south road and meet us at the gate before sunset.";
        ui::FieldState preview_state;
        preview_state.records={{"preview",{{.text=preview,.x=5,.y=1,.w=-8,.h=ui::fast_signal_row_height-2,.font_size=12,.wrap=true}}}};
        for(const int height:{ui::fast_min_height,ui::fast_default_height}) {
            window->size(ui::min_width,height);refresh();
            fl_font(fast_spread->textfont(),fast_spread->textsize());
            require(fl_width(fast_spread->text(fast_spread->value()))<=fast_spread->w()-28,
                "The selected Acoustic worst declaration clips at minimum native width");
            signals_browser->apply(preview_state);Fl::flush();
            auto* row=record_widget(*signals_browser,preview);
            require(row&&row->children()==1&&!signals_browser->hscrollbar.visible()&&
                signals_browser->h()>=ui::fast_signal_row_height+2,
                "Fast Signals needs horizontal scrolling or clips a wrapped preview row");
            auto* label=row->child(0);
            fl_font(label->labelfont(),label->labelsize());
            int width=label->w(),text_height=0;fl_measure(label->label(),width,text_height,0);
            require((label->align()&FL_ALIGN_WRAP)&&text_height>fl_height()&&text_height<=label->h(),
                "A representative Fast message did not wrap within its native preview");
            capture_fast_layout(*window,"console-signal-preview");
            auto token_state=preview_state;
            auto& token=token_state.records.front().cells.front().text;
            token=std::string(160,'W');
            signals_browser->apply(token_state);Fl::flush();
            auto displayed=std::string(label->label());
            require(std::erase(displayed,'\n')>0&&displayed==token&&!signals_browser->hscrollbar.visible(),
                "An overlong signal token failed to wrap at a glyph boundary");
        }
        signals_browser->apply(app.application.field(ui::Field::fast_history));
        window->size(initial_size[0],initial_size[1]);refresh();
        capture_fast_layout(*window,"console-qr-off");
        fl_font(security->textfont(),security->textsize());
        for(const auto& option:app.application.field(ui::Field::fast_encryption).options) {
            int width=0,height=0;fl_measure(option.label.c_str(),width,height,0);
            require(width<=security->w()-28&&height<=security->h(),
                "Fast native security choice clips at the minimum window size");
        }
        app.application.select(ui::Field::fast_source,"file");select_security("private");
        auto* open_key=find_button(*window,"Open keyfile…");
        auto* generate_key=find_button(*window,"Generate keyfile…");
        const auto* signals=find_label(*window,"Signals",true);
        const auto* key_choice=field_widget.template operator()<NativeChoice>("Encryption key entry",true);
        require(open_key&&open_key->visible_r()&&open_key->active_r()&&
                generate_key&&generate_key->visible_r()&&generate_key->active_r()&&signals&&
                key_choice&&key_choice->visible_r()&&key_choice->y()+key_choice->h()<signals->y()&&
                open_key->y()+open_key->h()<signals->y()&&generate_key->y()+generate_key->h()<signals->y(),
            "Fast native key controls must stay above the signal browser on the ordinary Console");
        app.application.select(ui::Field::fast_qr_brightness,"off");refresh();verify_fast_page(ui::Page::console);
        capture_fast_layout(*window,"console-file-encrypted");
        app.application.select(ui::Field::fast_source,"text");select_security("amateur_zeros");
        app.application.select(ui::Field::fast_qr_brightness,"normal");refresh();verify_fast_page(ui::Page::console);
        capture_fast_layout(*window,"console-text");
        app.application.toggle(ui::Field::developer_mode,true);refresh();
        require(mark_tape->active_r()&&fast_margin->visible_r()&&fast_shift->visible_r(),
            "Fast Developer Console did not expose advanced settings");
        require(widget_rect(*fast_baseband)==minimum_baseband,
            "Native Fast baseband dropdown moved or resized on a Developer mode toggle");
        require(widget_rect(*expected_snr)==initial_expected&&widget_rect(*profile)==initial_profile,
            "Native Fast Expected or Channel profile moved or resized on a Developer mode toggle");
        mark_tape->value(1);mark_tape->do_callback();refresh();
        require(app.application.field(ui::Field::fast_mark_tape).checked,"Native Mark tape did not turn on");
        app.application.toggle(ui::Field::developer_mode,false);refresh();
        require(!mark_tape->active_r()&&!mark_tape->value()&&!app.application.field(ui::Field::fast_mark_tape).checked,
            "Leaving Developer mode retained native Mark tape");
        app.application.toggle(ui::Field::developer_mode,true);refresh();
        capture_fast_layout(*window,"console-text-developer");
        app.application.select(ui::Field::fast_sim_spread,"none");
        app.application.select(ui::Field::fast_expected_snr,"22");
        verify_fast_page(ui::Page::fast_modem);
        capture_fast_layout(*window,"modem-details-developer");
        auto* line_coding=field_widget.template operator()<NativeChoice>("Line coding",true);
        require(line_coding&&line_coding->active_r()&&line_coding->size()==4&&
                std::string_view(line_coding->text(0))=="Auto"&&
                std::string_view(line_coding->text(1))=="Arbitrary"&&
                std::string_view(line_coding->text(2))=="None"&&!line_coding->menu()[2].active(),
            "FLTK Line coding did not display Auto, Arbitrary, and disabled None");
        auto* differential=field_widget.template operator()<NativeChoice>("Differential encoding",true);
        require(differential&&differential->active_r()&&differential->size()==3&&
                differential->text(0)&&std::string_view(differential->text(0))=="Auto"&&
                differential->text(1)&&std::string_view(differential->text(1))=="Force Enabled",
            "FLTK Differential encoding did not display only Auto and Force Enabled");
        auto* ofdm=field_widget.template operator()<NativeChoice>("OFDM");
        const auto verify_ofdm=[&] {
            const auto& state=app.application.field(ui::Field::fast_ofdm);
            const auto selected=std::find_if(state.options.begin(),state.options.end(),[&](const auto& option) {
                return option.id==state.selected;
            });
            require(ofdm&&ofdm->visible_r()&&ofdm->active_r()&&selected!=state.options.end()&&
                    ofdm->value()==static_cast<int>(std::distance(state.options.begin(),selected))&&
                    ofdm->text(ofdm->value())&&selected->label==ofdm->text(ofdm->value()),
                "FLTK Modem details did not display the editable OFDM policy");
        };
        require(ofdm,"Fast Modem details did not materialize its OFDM dropdown");
        verify_ofdm();
        for(const auto index:{1,0}) {
            ofdm->picked(ofdm->menu()+index);refresh();
            verify_ofdm();
            require(app.application.field(ui::Field::fast_ofdm).selected==(index==0?"auto":"disabled"),
                "FLTK did not synchronize the changed OFDM policy");
        }
        auto* modulation=field_widget.template operator()<NativeChoice>("Modulation / QAM");
        const auto& modulation_state=app.application.field(ui::Field::fast_constellation);
        for(const auto& option:modulation_state.options)if(option.id.ends_with("-FSK")) {
            const bool native_contains=modulation&&std::any_of(modulation->menu(),modulation->menu()+modulation->size(),
                [&](const Fl_Menu_Item& item){return item.label()&&option.label==item.label();});
            require(native_contains,"FLTK Modulation / QAM dropdown omitted an explicit FSK catalog choice");
        }
        app.application.select(ui::Field::fast_sim_spread,"acoustic-worst");
        app.application.select(ui::Field::fast_expected_snr,"generous:10");
        const auto mode_declaration=std::find_if(ui::console_screen().begin(),ui::console_screen().end(),[](const auto& c){
            return c.scope==ui::ScreenScope::fast&&c.field==ui::Field::fast_simulation;
        });
        require(mode_declaration!=ui::console_screen().end(),"Fast Simulation has no shared Mode declaration");
        verify_fast_page(ui::Page::fast_simulation);
        const auto fast_draft=app.application.field(ui::Field::fast_text).text;
        app.application.edit(ui::Field::fast_text,"fox");refresh();
        capture_fast_layout(*window,"simulation-developer");
        const auto mode_frame=app.application.control_layout(*mode_declaration,window->w(),window->h()).frame;
        require(mode_frame.y==app.application.tabs_bounds(window->w(),window->h()).y+
                app.application.tabs_bounds(window->w(),window->h()).h+24,
            "Fast Simulation Mode must begin directly below its tabs");
        auto* link_budget=field_widget.template operator()<NativeChoice>("Link budget");
        const auto* noise_spectrum=field_widget.template operator()<NativeChoice>("Noise spectrum");
        require(link_budget&&link_budget->visible_r()&&noise_spectrum&&noise_spectrum->visible_r(),
            "Fast Sim / live omitted the link budget or noise spectrum dropdown");
        app.application.select(ui::Field::fast_simulation,"simulation");refresh();
        require(link_budget->active_r()&&noise_spectrum->active_r(),
            "Manual Simulation did not expose its link budget and noise spectrum");
        const auto* cable=std::find_if(link_budget->menu(),link_budget->menu()+link_budget->size(),
            [](const Fl_Menu_Item& item) {
                return item.label()&&std::string_view(item.label())=="Audio cable · Headphones 95%, Mic 19%";
            });
        require(cable!=link_budget->menu()+link_budget->size(),"FLTK omitted the measured audio cable choice");
        fl_font(link_budget->textfont(),link_budget->textsize());
        require(fl_width(cable->label())<=link_budget->w()-32,
            "The measured audio cable choice clips at the native minimum window size");
        link_budget->picked(cable);refresh();
        require(app.application.field(ui::Field::fast_sim_link_preset).selected=="audio-cable"&&
                app.application.field(ui::Field::fast_sim_noise_spectrum).selected=="audio-cable"&&
                !noise_spectrum->active_r(),"The native cable choice did not load and lock its noise spectrum");
        capture_fast_layout(*window,"simulation-cable-preset");
        const auto* room=std::find_if(link_budget->menu(),link_budget->menu()+link_budget->size(),
            [](const Fl_Menu_Item& item) {
                return item.label()&&std::string_view(item.label())=="Speakers / mic · 95% output, 32% input";
            });
        require(room!=link_budget->menu()+link_budget->size(),"FLTK omitted the measured speaker and microphone choice");
        fl_font(link_budget->textfont(),link_budget->textsize());
        require(fl_width(room->label())<=link_budget->w()-32,
            "The speaker and microphone choice clips at the native minimum window size");
        link_budget->picked(room);refresh();
        require(app.application.field(ui::Field::fast_sim_link_preset).selected=="speakers-mic"&&
                app.application.field(ui::Field::fast_sim_noise_spectrum).selected=="speakers-mic"&&
                !noise_spectrum->active_r(),"The native speaker and microphone choice did not load and lock its spectrum");
        fl_font(noise_spectrum->textfont(),noise_spectrum->textsize());
        require(noise_spectrum->text(noise_spectrum->value())&&
                fl_width(noise_spectrum->text(noise_spectrum->value()))<=noise_spectrum->w()-32,
            "The speaker and microphone noise spectrum clips at the native minimum window size");
        app.application.select(ui::Field::fast_sim_link_preset,"manual");refresh();
        require(noise_spectrum->active_r()&&app.application.field(ui::Field::fast_sim_noise_spectrum).selected=="flat",
            "Returning to Manual did not restore the editable flat spectrum");
        const auto* suite_log=field_widget.template operator()<NativeEditor>("Test log",true);
        require(suite_log&&suite_log->visible_r()&&suite_log->active_r(),
            "Fast Sim / live did not expose the editable suite log");
        for(const auto mode:{"simulation","loopback","live"}) {
            const bool mode_changed=app.application.field(ui::Field::fast_simulation).selected!=mode;
            app.application.select(ui::Field::fast_simulation,mode);
            if(mode_changed)
                require(app.application.command_label(ui::Command::fast_suite_spreads).ends_with(" · Estimating…"),
                    "Fast Sim / live did not return an immediate pending suite estimate");
            const auto estimates_ready=[&] {
                for(const auto command:{ui::Command::fast_suite_spreads,ui::Command::fast_suite_expected,
                                        ui::Command::fast_suite_channels}) {
                    const auto label=app.application.command_label(command);
                    if(label.find(" · ≈ ")==std::string::npos||!label.ends_with(" audio"))return false;
                    const auto* action=find_button(*window,label);
                    if(!action||!action->visible_r())return false;
                }
                return true;
            };
            const auto deadline=Clock::now()+std::chrono::seconds(10);
            while(!estimates_ready()&&Clock::now()<deadline)Fl::wait(.01);
            require(estimates_ready(),"Fast Sim / live did not finish its asynchronous suite estimates");
            for(const auto command:{ui::Command::fast_suite_spreads,ui::Command::fast_suite_expected,
                                    ui::Command::fast_suite_channels}) {
                const auto label=app.application.command_label(command);
                const auto estimate=label.find(" · ≈ ");
                require(estimate!=std::string::npos&&label.ends_with(" audio"),
                    "Fast Sim / live omitted a suite audio time estimate");
                const auto* action=find_button(*window,label);
                require(action&&action->visible_r(),"Fast Sim / live hid a suite action");
                fl_font(action->labelfont(),action->labelsize());
                require(fl_width(label.c_str())<=action->w()-12,
                    "Fast suite action label clips at the native minimum window size");
                const auto long_estimate=label.substr(0,estimate)+" · ≈ 9999d 23h audio";
                require(fl_width(long_estimate.c_str())<=action->w()-12,
                    "Fast suite action has insufficient space for a long time estimate");
            }
        }
        app.application.edit(ui::Field::fast_text,fast_draft);
        app.application.toggle(ui::Field::developer_mode,false);refresh();verify_fast_page(ui::Page::console);
        app.application.toggle(ui::Field::developer_mode,true);app.application.select_page(ui::Page::fast_modem);refresh();
        require(symbol_rate->visible_r()&&!text->visible_r(),"Fast modem page did not separate details from message controls");
        struct SnrDefault { const char* channel; const char* tested; const char* selected; const char* bandwidth; bool acoustic; };
        for(const auto& [channel, tested, selected, bandwidth, acoustic]:{
                SnrDefault{"fm","62","generous:30","2.4",false},
                SnrDefault{"ssb","62","generous:30","2.4",false},
                SnrDefault{"wire","70","generous:50","17.45",false},
                SnrDefault{"acoustic","25","generous:10","17.5",true},
                SnrDefault{"acoustic-short","22","generous:10","17.5",true}}) {
            app.application.select(ui::Field::fast_profile,channel);refresh();
            const auto channel_id=std::string_view(channel);
            const bool fm=channel_id=="fm";
            const bool ssb=channel_id=="ssb";
            const bool wire=channel_id=="wire";
            if(wire) {
                const bool supported=app.application.field(ui::Field::fast_exclusive).enabled;
                auto* exclusive=dynamic_cast<NativeCheckbox*>(find_label(*window,"Exclusive",true));
                require(app.application.field(ui::Field::fast_exclusive).checked==supported&&
                        exclusive&&static_cast<bool>(exclusive->value())==supported,
                    "Selecting Fast Audio cable did not check the native Exclusive control when supported");
            }
            require(app.application.field(ui::Field::fast_sim_spread).selected==
                    (acoustic?"acoustic-worst":wire?"none":"hf-best"),
                "FLTK did not select the channel's default spread");
            verify_ofdm();
            for(const auto item:{std::pair{profile,ui::Field::fast_profile},std::pair{expected_snr,ui::Field::fast_expected_snr},std::pair{symbol_rate,ui::Field::fast_symbol_rate}}) {
                auto* widget=item.first;
                const auto& state=app.application.field(item.second);
                require(widget->visible_r()&&bool(widget->active_r())==state.enabled&&
                    state.enabled==(item.second!=ui::Field::fast_symbol_rate),
                    "FLTK did not reflect the editability of the Generous channel profile, SNR and rate");
                fl_font(widget->textfont(),widget->textsize());
                for(const auto& option:state.options) {
                    int width=0,height=0;fl_measure(option.label.c_str(),width,height,0);
                    if(width>widget->w()-28||height>widget->h())
                        throw std::runtime_error("Fast profile/SNR/rate choice clips at the native minimum window size: "+
                            option.label+" needs "+std::to_string(width)+" x "+std::to_string(height)+
                            ", available "+std::to_string(widget->w()-28)+" x "+std::to_string(widget->h()));
                }
            }
            const auto verify_snr=[&](std::string_view selection) {
                const auto& state=app.application.field(ui::Field::fast_expected_snr);
                const std::string suffix=std::string("dB SNR ")+bandwidth+"kHz bw";
                std::vector<std::string> ids{"manual",tested,"generous-baseline"};
                std::vector<std::string> labels{"Manual",std::string("Auto: Tested ")+tested+suffix,
                    std::string("Auto: Baseline Generous ")+tested+suffix};
                const auto generous=[&](std::string_view snr,std::string_view loss) {
                    ids.push_back("generous:"+std::string(snr));
                    labels.push_back("Auto: Generous "+std::string(loss)+std::string(snr)+suffix);
                };
                if(wire||ssb)generous("60","-00%bw ");
                if(wire||ssb)generous("50","-00%bw ");
                if(wire||ssb||fm)generous("40","-00%bw ");
                if(ssb||fm)generous("30","-00%bw ");
                generous("20","-00%bw ");
                generous("10",acoustic?"-20%bw ":"-00%bw ");
                for(const auto snr:{"0","-10","-20","-30"})
                    generous(snr,ssb?"-05%bw ":acoustic?"-40%bw ":"-01%bw ");
                require(state.options.size()==ids.size()&&expected_snr->size()==static_cast<int>(ids.size()+1),
                    "FLTK Expected did not show all channel choices");
                for(std::size_t index=0;index<ids.size();++index) {
                    const auto& option=state.options[index];
                    const auto& native=expected_snr->menu()[index];
                    require(option.id==ids[index]&&option.label==labels[index]&&native.label()&&
                            option.label==native.label()&&option.enabled==bool(native.active()),
                        "FLTK Expected did not preserve the channel choice label, order or availability");
                }
                require(state.options[0].enabled&&state.options[1].enabled,
                    "FLTK Expected disabled Manual or Tested");
                const auto index=std::ranges::find(ids,selection)-ids.begin();
                require(state.selected==selection&&index<std::ssize(ids)&&state.options[index].enabled&&expected_snr->value()==index,
                    "FLTK Expected did not select the admitted SNR choice");
            };
            const auto verify_details=[&] {
                const auto& diagnostics=app.application.field(ui::Field::fast_diagnostics).text;
                auto* diagnostic_label=find_label(*window,diagnostics,true);
                require(diagnostic_label,"Fast modem rate and Shannon limit have no native label");
                fl_font(diagnostic_label->labelfont(),diagnostic_label->labelsize());
                int diagnostic_width=0,diagnostic_height=0;
                fl_measure(diagnostics.c_str(),diagnostic_width,diagnostic_height,0);
                require(diagnostic_width<=diagnostic_label->w()&&diagnostic_height<=diagnostic_label->h(),
                    "Fast modem rate or Shannon limit clips at the native minimum window size");
                for(const auto& [mode,source]:{std::pair{"live","text"},std::pair{"loopback","text"},std::pair{"loopback","file"}}) {
                    app.application.select(ui::Field::fast_simulation,mode);
                    app.application.select(ui::Field::fast_source,source);refresh();
                    const auto& value=app.application.field(ui::Field::fast_detail).text;
                    auto* detail=find_label(*window,value.c_str());
                    require(detail,"Fast detail did not materialize as a native label");
                    fl_font(detail->labelfont(),detail->labelsize());int width=0,height=0;
                    fl_measure(value.c_str(),width,height,0);
                    if(width>detail->w()||height>detail->h())
                        throw std::runtime_error("Fast profile detail clips at the native minimum window size: "+
                            std::to_string(width)+" x "+std::to_string(height)+", available "+
                            std::to_string(detail->w())+" x "+std::to_string(detail->h())+"; "+value);
                }
                app.application.select(ui::Field::fast_simulation,"live");
                app.application.select(ui::Field::fast_source,"text");refresh();
            };
            verify_snr(selected);
            if(fm) {
                app.application.select_page(ui::Page::console);refresh();
                auto* spread=field_widget.template operator()<NativeChoice>("Doppler / delay",true);
                require(spread&&spread->visible_r()&&spread->active_r()&&spread->size()==3&&spread->value()==1&&
                    spread->text(0)&&std::string_view(spread->text(0))=="None 0Hz 0ms"&&
                    spread->text(1)&&std::string_view(spread->text(1))=="HF best 0.1Hz 0.5ms"&&
                    spread->menu()[1].active(),"FLTK FM did not show exactly None and HF Best");
                spread->picked(spread->menu());refresh();
                require(app.application.field(ui::Field::fast_sim_spread).selected=="none"&&spread->value()==0,
                    "FLTK did not synchronize the changed FM spread");
                spread->picked(spread->menu()+1);refresh();
                app.application.select_page(ui::Page::fast_modem);refresh();
            }
            verify_details();
            if(channel_id=="acoustic-short") {
                expected_snr->picked(expected_snr->menu()+1);refresh();
                app.application.select(ui::Field::fast_symbol_rate,"ofdm:8192");refresh();
                require(app.application.field(ui::Field::fast_symbol_rate).selected=="ofdm:8192",
                    "FLTK Short acoustic fixture did not select manual timing");
                verify_snr(tested);verify_details();verify_ofdm();
                expected_snr->picked(expected_snr->menu()+1);refresh();
                require(app.application.field(ui::Field::fast_symbol_rate).selected=="auto",
                    "Picking the FLTK Tested choice did not restore Auto timing");
                verify_snr(tested);
            }
        }
        app.application.select(ui::Field::fast_profile,"wire");
        app.application.toggle(ui::Field::developer_mode,false);refresh();
        require(app.application.page()==ui::Page::console&&!symbol_rate->visible_r()&&text->visible_r(),"Hiding developer mode did not restore Fast Console");
        require(!find_label(*window,"Doppler / delay",true)&&fast_shift->visible_r()&&!fast_margin->visible_r(),
            "Ordinary cable Console lost RF shift or showed advanced receiver declarations");
        app.application.toggle(ui::Field::fast_mode,false);
        require(app.application.field(ui::Field::fast_mode).selected=="fast","Obsolete toggle changed the selected Fast Modem");
        std::vector<NativeBitmap*> plots;
        for(const auto& declaration:ui::console_screen())if(declaration.scope==ui::ScreenScope::fast&&declaration.kind==ui::Kind::bitmap&&declaration.bitmap!=ui::Bitmap::fast_qr) {
            const auto bounds=app.application.control_layout(declaration,window->w(),window->h()).widget;
            auto* plot=visible_bitmap_at(*window,bounds);
            require(plot,"Fast bitmap did not materialize at its shared native geometry");plots.push_back(plot);
            require(plot->w()>0&&plot->h()>0&&plot->x()>=0&&plot->y()>=0&&plot->x()+plot->w()<=window->w()&&
                plot->y()+plot->h()<=window->h(),"Fast native bitmap escaped the viewport");
            const auto presentation=app.application.bitmap(declaration,static_cast<unsigned>(plot->w()));
            require(!presentation.title.empty()&&!presentation.caption.empty(),"Fast bitmap lost its shared title or idle caption");
            std::size_t painted=0;
            presentation.source.paint(full_bitmap_request(128,48,false,true),[&](unsigned x,unsigned y,PixelBlock pixels) {
                validate_pixel_block(pixels);
                require(x+pixels.width<=128&&y+pixels.height<=48,"Fast bitmap painted outside requested native dimensions");
                painted+=static_cast<std::size_t>(pixels.width)*pixels.height;
            });
            require(painted==128*48,"Fast idle bitmap did not paint a complete native image");
        }
        require(plots.size()==3,"Fast interface did not materialize all three native signal plots");
        text->changed("Native fast café\nSecond line");refresh();
        require(transmit->active_r()&&buffer_text(*text->buffer())=="Native fast café\nSecond line","Fast native text composer did not preserve UTF-8/newline input");
        select_security("private");
        require(!app.application.enabled(ui::Command::fast_listen)&&!transmit->active_r(),"Fast encrypted native actions accepted a missing key");
        select_security("amateur_zeros");
        app.application.select(ui::Field::fast_source,"file");refresh();
        require(!text->visible_r()&&choose->visible_r()&&std::string(choose->label())=="Use text"&&file->visible_r()&&std::string(transmit->label())=="Transmit file",
            "Fast native source choice did not replace the text composer");
        for(const auto* plot:plots)require(plot->visible_r(),"Fast File view hid a live signal plot");
        file->value("/tmp/native-fast-source.bin");file->do_callback();refresh();
        choose->do_callback();refresh();
        require(text->visible_r()&&choose->visible_r()&&std::string(choose->label())=="Attach file…"&&
            buffer_text(*text->buffer())=="Native fast café\nSecond line"&&
            app.application.field(ui::Field::fast_file).text=="/tmp/native-fast-source.bin"&&std::string(transmit->label())=="Transmit text",
            "Fast native source switching changed independent drafts");
        for(const auto& page:ui::pages())require(find_button(*window,page.title)->visible_r()==
            (page.id==ui::Page::console),"Fast developer tabs appeared with Developer mode off");
        app.application.toggle(ui::Field::developer_mode,true);refresh();
        for(const auto& page:ui::pages())require(find_button(*window,page.title)->visible_r()==
            (page.id==ui::Page::console||page.id==ui::Page::fast_modem||page.id==ui::Page::fast_simulation),
            "Fast developer tabs did not appear when Developer mode was enabled");
        find_button(*window,"Sim / live")->do_callback();refresh();
        // The hidden Legacy console also declares a Mode selector.
        auto* simulation=field_widget.template operator()<NativeChoice>("Mode",true);
        auto* shift=field_widget.template operator()<NativeInput>("RF shift (Hz)");
        require(simulation&&shift==fast_shift&&simulation->visible_r()&&shift->visible_r()&&
            shift->active_r()&&app.application.field(ui::Field::transceiver_rf_shift).enabled,
            "Fast testing page lost the shared RF shift");
        simulation->picked(simulation->menu()+1);refresh();
        require(shift->visible_r()&&app.application.field(ui::Field::fast_simulation).selected=="simulation",
            "Native simulation selector hid the shared RF shift");
        // Isolate the oscillator declaration from the simulated link budget.
        app.application.select(ui::Field::fast_sim_noise,"off");refresh();
        find_button(*window,"Console")->do_callback();refresh();
        require(shift->visible_r()&&shift->active_r(),"Console receiver declaration is not editable in Simulation");
        require(!find_label(*window,"Doppler / delay",true),"Developer cable Console showed a Doppler control");
        app.application.select(ui::Field::fast_expected_snr,"70");refresh();
        auto* shift_oscillator=field_widget.template operator()<NativeChoice>("Shift osc.");
        const auto oscillator_options=app.application.field(ui::Field::transceiver_shift).options;
        const auto gpsdo=std::find_if(oscillator_options.begin(),oscillator_options.end(),[](const auto& option){return option.id=="gpsdo-ocxo";});
        require(shift_oscillator&&gpsdo!=oscillator_options.end(),"Native testing page omitted its GPSDO oscillator preset");
        shift_oscillator->picked(shift_oscillator->menu()+std::distance(oscillator_options.begin(),gpsdo));refresh();
        require(app.application.field(ui::Field::fast_sim_shift_oscillator).selected=="gpsdo-ocxo",
            "Native shared oscillator choice did not reach the Fast receiver");
        const auto crystal=std::ranges::find(oscillator_options,std::string_view("crystal"),&ui::Option::id);
        require(crystal!=oscillator_options.end(),"Native testing page omitted its crystal oscillator preset");
        shift_oscillator->picked(shift_oscillator->menu()+std::distance(oscillator_options.begin(),crystal));refresh();
        const auto before_shift=app.application.field(ui::Field::fast_detail).text;
        require(app.application.field(ui::Field::fast_expected_snr).selected=="70"&&
            app.application.field(ui::Field::fast_constellation).selected=="configured-cable-apsk"&&
            app.application.field(ui::Field::fast_coding).selected=="six-sevenths"&&
            before_shift.find("Single carrier · 24-bit APSK")!=std::string::npos&&
            app.application.enabled(ui::Command::fast_transmit),
            "The clean cable Tested simulation did not select 24-bit APSK before changing Shift");
        shift->value("5800000000");shift->do_callback();refresh();
        require(app.application.field(ui::Field::fast_sim_shift_hz).text=="5800000000"&&
            app.application.field(ui::Field::fast_expected_snr).selected=="70"&&
            !app.application.enabled(ui::Command::fast_transmit),
            "Native Shift frequency callback did not keep unsupported cable settings blocked at 70 dB");
        shift->value("0");shift->do_callback();refresh();
        require(app.application.field(ui::Field::fast_sim_shift_hz).text=="0"&&
            app.application.field(ui::Field::fast_detail).text==before_shift&&
            app.application.enabled(ui::Command::fast_transmit),
            "Clearing the native Shift did not restore the cable Auto waveform");
        find_button(*window,"Sim / live")->do_callback();refresh();
        simulation->picked(simulation->menu());refresh();
        find_button(*window,"Console")->do_callback();refresh();
        require(shift->visible_r()&&shift->active_r(),"Live receiver declaration is not editable on Console");
        require(text->x()+text->w()<=window->w()&&text->y()+text->h()<=window->h(),"Fast native composer escaped the viewport");
        const auto draft=app.application.field(ui::Field::matrix_message_bits).text;
        regular->do_callback();refresh();
        require(app.application.field(ui::Field::matrix_message_bits).text==draft,"Hidden regular native action changed its exact draft");
        Fl_Image_Surface surface(window->w(),window->h());Fl_Surface_Device::push_current(&surface);
        surface.draw(window);Fl_Surface_Device::pop_current();std::unique_ptr<Fl_RGB_Image> image(surface.image());
        require(image&&image->w()==window->w()&&image->h()==window->h(),"Fast native surface failed to render");
        app.application.toggle(ui::Field::developer_mode,false);refresh();
        require(app.application.page()==ui::Page::console&&console_tab->visible_r()&&
                !modem_tab->visible_r()&&!simulation_tab->visible_r(),
            "FLTK did not restore Console and hide both developer tabs after each viewport pass");
        app.application.toggle(ui::Field::fast_exclusive,false);refresh();
        selector->picked(selector->menu()+3);refresh();
        require(app.application.field(ui::Field::fast_mode).selected=="matrix"&&selector->visible_r()&&selector->active_r()&&
            !choose->visible_r()&&!text->visible_r()&&regular->visible_r()&&app.application.field(ui::Field::matrix_message_bits).text=="001",
            "Returning from Fast did not restore the native regular interface and source");
        for(const auto* plot:plots)require(!plot->visible_r(),"Fast signal plot remained visible in Matrix Modem");
        choose->do_callback();require(app.application.take_services().empty(),"Hidden fast native callback opened a file chooser");
    }
    selector->picked(selector->menu()+5);refresh();
    theme::apply_palette(true);
    const auto legacy_size=app.application.window_sizing();
    int legacy_min_width=0,legacy_min_height=0;
    window->get_size_range(&legacy_min_width,&legacy_min_height);
    require(legacy_min_width==legacy_size.min_width&&legacy_min_height==legacy_size.min_height&&
        legacy_size.min_height<ui::min_height,
        "FLTK Legacy mode retained the tall shared minimum window size");
    for(const auto size:{std::pair{legacy_size.width,legacy_size.height},
                         std::pair{legacy_size.min_width,legacy_size.min_height}}) {
        window->size(size.first,size.second);refresh();
        verify_audio(ui::Field::legacy_volume,ui::Field::legacy_exclusive,ui::Field::legacy_device);
        capture_fast_layout(*window,"legacy-console");
        auto* trust=find_button(*window,"Web of trust");
        require(trust&&trust->visible_r(),"Legacy Web of trust tab is missing");
        trust->do_callback();refresh();
        auto* generate=find_button(*window,"Generate Legacy Keyfiles");
        auto* quarantine=find_button(*window,"Quarantine All");
        require(app.application.page()==ui::Page::legacy_trust&&generate&&generate->visible_r()&&
            quarantine&&quarantine->visible_r(),"Legacy trust controls are unavailable");
        capture_fast_layout(*window,"legacy-trust");
        auto* map=find_button(*window,"World Map PNT");
        require(map&&map->visible_r(),"Legacy World Map PNT tab is missing");
        map->do_callback();refresh();
        auto* clear_map=find_button(*window,"Clear map");
        auto* contestia=find_button(*window,"Contestia");
        require(contestia&&contestia->visible_r()&&contestia->value(),"Native map lost the enabled Contestia filter");
        require(app.application.page()==ui::Page::legacy_map&&clear_map&&clear_map->visible_r(),
            "World map controls are unavailable");
        capture_fast_layout(*window,"legacy-map");
        const auto click_map=[&](ui::Rect rect) {
            auto* image=visible_bitmap_at(*window,rect);
            require(image&&image->active_r(),"Missing interactive map at the expected window bounds");
            Fl::flush();
            Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_state=FL_BUTTON1;
            Fl::e_x=image->x()+image->w()/2;Fl::e_y=image->y()+image->h()/2;
            Fl::handle(FL_PUSH,window);Fl::e_state=0;Fl::handle(FL_RELEASE,window);
            refresh();
        };
        const auto& controls=ui::console_screen();
        const auto plot=std::ranges::find(controls,ui::Bitmap::legacy_map,&ui::Control::bitmap);
        require(plot!=controls.end(),"World map declaration is missing");
        click_map(app.application.control_layout(*plot,window->w(),window->h()).widget);
        require(app.application.overlay()&&!clear_map->active_r(),"Clicking the world map did not expand it");
        capture_fast_layout(*window,"legacy-map-expanded");
        click_map({0,0,window->w(),window->h()});
        require(!app.application.overlay()&&clear_map->visible_r()&&contestia->value(),
            "Clicking the full-window map did not restore filters");
        app.application.select_page(ui::Page::console);refresh();
    }
    const int legacy_below_minimum_height=legacy_size.min_height-24;
    window->resize(window->x(),window->y(),window->w(),legacy_below_minimum_height);
    for(int frame=0;frame<3;++frame) {
        refresh();
        require(window->h()==legacy_below_minimum_height,
            "FLTK Legacy mode repeatedly overrode a short native window after applying its minimum hint");
    }
    window->size(window->w(),legacy_size.height);refresh();
    auto* transcript=field_widget.template operator()<NativeEditor>("Received and transmitted text");
    auto* legacy_draft=field_widget.template operator()<NativeEditor>("Text to transmit");
    auto* legacy_carrier=field_widget.template operator()<NativeInput>("Carrier (Hz)");
    require(app.application.field(ui::Field::fast_mode).selected=="legacy"&&transcript&&legacy_draft&&legacy_carrier&&
        transcript->visible_r()&&transcript->active_r()&&transcript->read_only&&legacy_draft->visible_r()&&!legacy_draft->read_only&&
        std::string(legacy_carrier->value())=="1500","Legacy native text terminal failed to materialize");
    require(!choose->visible_r()&&!text->visible_r()&&!regular->visible_r(),"Legacy retained Fast or Matrix native controls");
    require(legacy_draft->submit&&buffer_text(*legacy_draft->buffer()).empty()&&
        !legacy_draft->submit(false,false)&&!legacy_draft->submit(false,true)&&!legacy_draft->submit(true,true)&&
        legacy_draft->submit(true,false)&&app.application.field(ui::Field::legacy_text).text.empty(),
        "Legacy native draft did not reserve only Ctrl+Enter for transmission");
    // Opening the monitor is an action. It must leave the current page and
    // draft intact while the native selector briefly confirms the action.
    app.application.edit(ui::Field::legacy_device,"");
    app.application.edit(ui::Field::legacy_text,"CQ retained");
    app.application.select_page(ui::Page::legacy_map);refresh();
    selector->picked(selector->menu()+7);
    require(app.application.detached_monitor().has_value()&&
        app.application.page()==ui::Page::legacy_map&&
        app.application.field(ui::Field::legacy_text).text=="CQ retained",
        "Legacy Monitor changed the modem page or draft");
    const auto confirmation_end=Clock::now()+std::chrono::milliseconds(1600);
    while(Clock::now()<confirmation_end)Fl::wait(.005);
    require(selector->value()==5&&app.application.field(ui::Field::fast_mode).selected=="legacy"&&
        app.application.detached_monitor().has_value()&&app.application.page()==ui::Page::legacy_map,
        "Legacy Monitor did not restore the selector and retain the page");
    selector->picked(selector->menu()+7);refresh();
    require(app.application.detached_monitor().has_value(),"Repeated monitor selection closed the monitor");
    app.application.close_detached_monitor();
    transcript->apply("Received text\nSent text");
    require(!transcript->paste("unwanted")&&buffer_text(*transcript->buffer())=="Received text\nSent text",
        "Legacy transcript accepted a native edit");
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
void developer_mode_visibility() {
    Launch launch;launch.simulation=true;NativeApp app(launch);Fl::check();
    auto* window=application_window();require(window,"Developer mode fixture has no native window");
#ifdef __linux__
    window->hide();window->set_override();window->show();Fl::check();
#endif
    auto* toggle=dynamic_cast<NativeCheckbox*>(find_button(*window,"Developer mode"));
    auto* shellcode=dynamic_cast<NativeCheckbox*>(find_button(*window,"Shellcode mode"));
    auto* clear=find_button(*window,"Clear received");
    require(toggle&&shellcode&&clear&&toggle->visible_r()&&!toggle->value()&&!shellcode->visible_r()&&!shellcode->value(),
        "Developer and Shellcode mode did not start hidden/unchecked as appropriate");
    const auto refresh=[] {const auto until=Clock::now()+std::chrono::milliseconds(130);while(Clock::now()<until)Fl::wait(.005);};
    const auto frame=[](const Fl_Widget* w){return ui::Rect{w->x(),w->y(),w->w(),w->h()};};
    const auto set_mode=[&](bool checked){toggle->value(checked);toggle->do_callback();refresh();};
    for(const auto size:{std::pair{ui::default_width,ui::default_height},std::pair{ui::min_width,ui::matrix_min_height}})
    for(const auto* modem:{"fast","matrix","legacy"}) {
        app.application.select(ui::Field::fast_mode,modem);window->size(size.first,size.second);set_mode(false);
        const auto header=frame(clear);
        const auto& owner=*std::ranges::find(ui::console_screen(),ui::Field::transceiver_tuning,&ui::Control::field);
        const auto initial_tuning=app.application.control_layout(owner,window->w(),window->h()).widget;
        for(bool checked:{false,true,false,true,false}) {
            set_mode(checked);
            require(app.application.field(ui::Field::developer_mode).checked==checked&&toggle->visible_r(),
                "Native Developer callback failed or hid itself");
            require(static_cast<bool>(shellcode->visible_r())==checked&&
                (checked||(!shellcode->value()&&!app.application.field(ui::Field::shellcode_mode).checked)),
                "Developer mode did not show Shellcode or reset and hide its exception");
            if(checked) {
                shellcode->value(true);shellcode->do_callback();refresh();
                const bool allowed=std::string_view(modem)!="matrix";
                require(static_cast<bool>(shellcode->active_r())==allowed&&
                    static_cast<bool>(shellcode->value())==allowed&&app.application.field(ui::Field::shellcode_mode).checked==allowed,
                    "Native Shellcode callback did not obey the active modem's key policy");
            }
            require(frame(clear)==header&&toggle->x()+toggle->w()<initial_tuning.x&&
                    app.application.control_layout(owner,window->w(),window->h()).widget==initial_tuning&&
                    initial_tuning.x+initial_tuning.w<clear->x()&&initial_tuning.y<clear->y()+clear->h()&&
                    (!checked||(toggle->x()==shellcode->x()&&toggle->y()+toggle->h()<=shellcode->y()&&
                               shellcode->y()+shellcode->h()<=44)),
                    "Developer controls displaced Satellite Tuning or Clear received");
            for(const auto& tab:app.application.tab_layout(window->w(),window->h())) {
                const auto& definitions=ui::pages();const auto definition=std::ranges::find(definitions,tab.page,&ui::PageDefinition::id);
                require(definition!=definitions.end(),"Native tab has no shared definition");
                // Legacy and Matrix have separate tabs with the same Satellite caption.
                auto* button=app.tab_button(tab.page);
                require(button&&std::string_view(button->label())==definition->title&&static_cast<bool>(button->visible_r())==tab.visible,
                    "Native tab visibility differs from the active modem's declaration");
                if(tab.visible)require(frame(button)==tab.frame,"Modem/Developer transition retained stale native tab geometry");
                else {require(!button->take_focus(),"Hidden tab retained keyboard focus");button->do_callback();
                    require(app.application.page()==ui::Page::console,"Stale native callback selected a hidden advanced tab");}
            }
        }
        set_mode(true);
        for(const auto& tab:app.application.tab_layout(window->w(),window->h()))if(tab.visible&&tab.page!=ui::Page::console) {
            auto* button=app.tab_button(tab.page);button->do_callback();
            if(tab.page==ui::Page::legacy_satellite) {
                // Stop before the next poll so native layout tests never claim a radio.
                const auto tracking=ui::Command::legacy_sat_listen;
                if(app.application.command_label(tracking)=="Stop tracking")app.application.dispatch(tracking);
                require(app.application.command_label(tracking)=="Start tracking","Could not disable hardware tracking");
            }
            refresh();
            require(app.application.page()==tab.page,"Enabled native tab could not be selected");
            if(tab.page==ui::Page::legacy_suites) {
                require(find_label(*window,"TX power (W)",true)&&find_label(*window,"Audio device",true)&&
                        !find_label(*window,"Loopback output",true)&&
                        find_label(*window,"Decoded reception",true),"Morse simulation controls did not appear");
                const auto* heading=find_label(*window,"Doppler / delay",true);
                NativeChoice* spread=nullptr;
                if(heading)for(int i=0;i<heading->parent()->children();++i)
                    if(auto* choice=dynamic_cast<NativeChoice*>(heading->parent()->child(i)))spread=choice;
                const auto& options=app.application.field(ui::Field::legacy_suite_spread).options;
                require(spread&&spread->visible_r()&&spread->size()==static_cast<int>(options.size()+1),
                    "Morse Doppler / delay menu is incomplete");
                fl_font(spread->textfont(),spread->textsize());
                for(std::size_t i=0;i<options.size();++i)
                    require(literal_menu_text(spread->text(static_cast<int>(i)))==options[i].label&&
                            fl_width(options[i].label.c_str())<=spread->w()-32,
                        "Morse spread label is incorrect or clipped");
                app.application.select(ui::Field::legacy_suite_mode,"live");refresh();
                require(!find_label(*window,"TX power (W)",true)&&find_label(*window,"Audio device",true)&&
                        find_label(*window,"Loopback output",true),"Morse live loopback did not replace simulation controls");
                app.application.select(ui::Field::legacy_suite_mode,"simulation");refresh();
            }
            set_mode(false);
            const bool ordinary=tab.page==ui::Page::legacy_trust||tab.page==ui::Page::legacy_map||
                                tab.page==ui::Page::legacy_radio||tab.page==ui::Page::legacy_satellite||
                                tab.page==ui::Page::legacy_templates||tab.page==ui::Page::matrix_satellite;
            if(ordinary) {
                require(app.application.page()==tab.page&&button->visible_r()&&button->value(),
                    "Disabling Developer mode hid a regular tab");
                app.application.select_page(ui::Page::console);
            } else {
                require(app.application.page()==ui::Page::console&&!button->visible_r()&&!button->value(),
                    "Hiding a selected developer page did not return to Console");
            }
            set_mode(true);
        }
        set_mode(false);
    }
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}

void matrix_workspace_visibility() {
    Launch launch;launch.simulation=true;launch.page=ui::Page::matrix_setup;
    NativeApp app(launch);Fl::check();
    const auto refresh=[] {
        const auto until=Clock::now()+std::chrono::milliseconds(130);
        while(Clock::now()<until)Fl::wait(.005);
    };
    app.application.select_page(ui::Page::console);refresh();
    auto* window=application_window();require(window,"Matrix workspace fixture has no native window");
    auto* operation_label=find_label(*window,"Operation",true);
    NativeChoice* operation=nullptr;
    if(operation_label)for(int i=0;i<operation_label->parent()->children();++i)
        if(auto* choice=dynamic_cast<NativeChoice*>(operation_label->parent()->child(i)))operation=choice;
    require(operation&&operation->visible_r()&&operation->active_r()&&operation->size()==4&&
            literal_menu_text(operation->text(2))=="Live duplex audio"&&operation->menu()[2].active(),
            "The Matrix Console did not offer live duplex audio");
    auto* developer=dynamic_cast<NativeCheckbox*>(find_button(*window,"Developer mode"));
    require(developer&&app.application.page()==ui::Page::console&&developer->visible_r()&&
        !developer->value()&&!find_label(*window,"DSP workspace",true),
        "Matrix Console did not initially hide the DSP workspace choice");
    const std::array<const char*,5> advanced_tabs{
        "Matrix Modem","Matrix Simulation","Matrix Processing","Matrix Transmission","Test Suites"};
    for(const auto* title:advanced_tabs) {
        auto* tab=find_button(*window,title);
        require(tab&&!tab->visible_r(),"Matrix exposed an advanced tab outside Developer mode");
    }
    auto* fhss_tab=find_button(*window,"Matrix FHSS");
    require(fhss_tab&&!fhss_tab->visible_r(),"Matrix FHSS appeared with hopping off");
    auto* attach=find_button(*window,"Attach file…",true);
    require(attach&&!attach->active_r()&&attach->tooltip()&&
            std::string_view(attach->tooltip()).find("private")!=std::string_view::npos&&
            find_button(*window,"Use text  +",true)&&find_button(*window,"Use bits",true),
        "Matrix draft selectors or private-key attachment guidance were missing");
    app.application.edit(ui::Field::matrix_message_bits,"0010101101");refresh();
    require(find_button(*window,"Use text",true)&&find_button(*window,"Use bits  +",true),
        "Matrix did not mark the active bits draft");
    app.application.select(ui::Field::matrix_fhss,"fake-list");refresh();
    require(fhss_tab->visible_r(),"Matrix FHSS did not expose the list editor");
    app.application.select_page(ui::Page::matrix_fhss);refresh();
    require(app.application.page()==ui::Page::matrix_fhss,"Matrix FHSS list page was unreachable");
    app.application.select(ui::Field::matrix_fhss,"off");refresh();
    require(!fhss_tab->visible_r()&&app.application.page()==ui::Page::console,
        "Leaving Matrix FHSS list mode did not return to Console");

    developer->value(1);developer->do_callback();refresh();
    for(const auto* title:advanced_tabs)require(find_button(*window,title)->visible_r(),
        "Developer mode did not reveal a Matrix advanced tab");
    auto* workspace_label=find_label(*window,"DSP workspace",true);
    NativeChoice* workspace=nullptr;
    if(workspace_label)for(int i=0;i<workspace_label->parent()->children();++i)
        if(auto* choice=dynamic_cast<NativeChoice*>(workspace_label->parent()->child(i)))workspace=choice;
    require(workspace&&workspace->visible_r()&&workspace->active_r(),
        "Enabling Developer mode did not reveal the Matrix DSP workspace choice");
    const std::array<std::string_view,4> expected_options{
        "Auto · 75% available","25% available","50% available","75% available"};
    require(workspace->size()==static_cast<int>(expected_options.size()+1),
        "Developer DSP workspace choice does not contain Auto, 25%, 50%, and 75%");
    for(std::size_t i=0;i<expected_options.size();++i)
        require(literal_menu_text(workspace->text(static_cast<int>(i)))==expected_options[i],
            "Native DSP workspace menu diverges from its Auto/25/50/75 choices");

    constexpr int half_available=2;
    workspace->picked(workspace->menu()+half_available);refresh();
    require(app.application.field(ui::Field::matrix_workspace).selected=="ram-50",
        "The native DSP workspace menu did not apply the 50% selection");
    developer->value(0);developer->do_callback();refresh();
    require(!workspace->visible_r(),"Disabling Developer mode did not hide the DSP workspace choice");
    developer->value(1);developer->do_callback();refresh();
    require(workspace->visible_r()&&workspace->value()==half_available,
        "Re-enabling Developer mode did not restore the retained DSP workspace selection");
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
void matrix_suite_scrolling() {
    Launch launch;launch.simulation=true;launch.page=ui::Page::matrix_test_suite;
    NativeApp app(launch);Fl::check();
    const auto refresh=[] {
        const auto until=Clock::now()+std::chrono::milliseconds(140);
        while(Clock::now()<until)Fl::wait(.005);
    };
    app.application.toggle(ui::Field::developer_mode,true);
    app.application.select_page(ui::Page::matrix_test_suite);refresh();
    auto* window=application_window();require(window,"Suite scrolling fixture has no native window");
    auto* toggle=dynamic_cast<NativeCheckbox*>(find_button(*window,"Test to Fail"));
    auto* results=find_label(*window,"Test suite results");
    require(toggle&&results,"Suite scrolling fixture has no toggle or results label");
    Fl_Scroll* scroll=nullptr;
    for(auto* parent=results->parent();parent;parent=parent->parent())
        if(auto* candidate=dynamic_cast<Fl_Scroll*>(parent))scroll=candidate;
    require(scroll&&scroll->visible_r()&&scroll->scrollbar_size()==ui::page_scrollbar_width,
        "Suite controls do not have a visible native vertical scroll host");
    const auto show=[&](Fl_Widget& widget) {
        scroll->scroll_to(0,std::max(0,scroll->yposition()+widget.y()-scroll->y()-20));refresh();
    };
    const auto in_view=[&](const Fl_Widget& widget) {
        return widget.visible_r()&&widget.y()>=scroll->y()&&widget.y()<scroll->y()+scroll->h();
    };
    show(*toggle);
    require(scroll->yposition()>0&&in_view(*toggle)&&toggle->take_focus(),
        "Scrolling did not reveal the ordinary suite toggle for keyboard input");
    const bool previous=app.application.field(ui::Field::matrix_suite_test_to_fail).checked;
    toggle->value(!previous);toggle->do_callback();refresh();
    require(app.application.field(ui::Field::matrix_suite_test_to_fail).checked!=previous,
        "Scrolled suite toggle did not apply its native callback");
    show(*results);
    require(in_view(*results),"Suite results were unreachable by scrolling");
    const int position=scroll->yposition();
    require(position>0,"Suite results did not require scrolling");
    window->size(ui::min_width,ui::min_height);refresh();
    require(scroll->yposition()>0,"Resizing discarded the suite scroll position");
    show(*results);
    require(in_view(*results),"Suite results were unreachable after resizing");
    app.application.select_page(ui::Page::console);refresh();
    app.application.select_page(ui::Page::matrix_test_suite);refresh();
    require(scroll->yposition()>0&&in_view(*results),"Returning to the suite page lost its scroll position");
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
void tab_clicks_for_modem(bool matrix) {
    Launch launch;launch.simulation=true;NativeApp app(launch);Fl::check();
    app.application.select(ui::Field::fast_mode,matrix?"matrix":"fast");
    app.application.toggle(ui::Field::developer_mode,true);
    const auto in_modem=[matrix](const ui::PageDefinition& tab) {
        if(tab.id==ui::Page::console)return true;
        return matrix?std::string_view(tab.name).starts_with("matrix-")&&tab.id!=ui::Page::matrix_fhss:
            tab.id==ui::Page::fast_modem||tab.id==ui::Page::fast_simulation;
    };
    auto* window=application_window();require(window,"Tab fixture has no native window");
    struct CallbackProbe {
        Fl_Widget& widget;Fl_Callback* original;void* context;unsigned calls=0;
        explicit CallbackProbe(Fl_Widget& value):widget(value),original(value.callback()),context(value.user_data()) {
            widget.callback([](Fl_Widget* sender,void* data) {
                auto& probe=*static_cast<CallbackProbe*>(data);++probe.calls;probe.original(sender,probe.context);
            },this);
        }
        ~CallbackProbe(){widget.callback(original,context);}
    };
    const auto key=Fl::e_keysym,x=Fl::e_x,y=Fl::e_y,state=Fl::e_state;
    const auto refresh=[] {
        const auto until=Clock::now()+std::chrono::milliseconds(130);
        while(Clock::now()<until)Fl::wait(.005);
    };
    const auto pointer=[&](int event,int px,int py) {
        Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_x=px;Fl::e_y=py;
        Fl::e_state=event==FL_RELEASE?0:FL_BUTTON1;Fl::handle(event,window);
    };
    const auto selected=[&](ui::Page page) {
        require(app.application.page()==page,"Native tab click did not select its page");
        for(const auto& definition:ui::pages()) {
            auto* button=app.tab_button(definition.id);require(button,"Shared tab is missing");
            require((button->value()!=0)==(definition.id==page),"Native tab selection disagrees with the displayed page");
        }
    };
    for(const auto& size:{std::pair{ui::default_width,ui::default_height},std::pair{ui::min_width,ui::min_height}}) {
        window->size(size.first,size.second);
        for(const auto& initial:ui::pages())for(const auto& target:ui::pages()) {
            if(!in_modem(initial)||!in_modem(target))continue;
            app.application.select_page(initial.id);refresh();selected(initial.id);
            auto* button=app.tab_button(target.id);
            CallbackProbe probe(*button);
            const int px=button->x()+button->w()/2,py=button->y()+button->h()/2;
            pointer(FL_PUSH,px,py);
            require(Fl::pushed()==button,"Tab click missed its native target");
            // A stationary press spanning presentation ticks must still commit
            // on release, including when clicking the already selected tab.
            // Receiver updates can advance the aggregate application revision;
            // count this tab's callbacks to observe the gesture itself.
            refresh();
            require(app.application.page()==initial.id&&probe.calls==0,
                "Native tab changed pages before mouse release");
            require(Fl::pushed()==button,"Presentation ticks lost the held native tab");
            pointer(FL_RELEASE,px,py);selected(target.id);refresh();selected(target.id);
            require(probe.calls==1,"Native tab release did not dispatch exactly once");
        }
    }
    for(const auto& target:ui::pages()) {
        if(!in_modem(target))continue;
        auto* button=app.tab_button(target.id);
        const int px=button->x()+button->w()/2,py=button->y()+button->h()/2;
        for(bool return_inside:{false,true}) {
            CallbackProbe probe(*button);
            const auto before=app.application.page();
            pointer(FL_PUSH,px,py);refresh();
            pointer(FL_DRAG,px,button->y()+button->h()+10);refresh();
            if(return_inside) {pointer(FL_DRAG,px,py);refresh();}
            require(app.application.page()==before&&probe.calls==0,
                "Native tab drag committed before mouse release");
            pointer(FL_RELEASE,px,return_inside?py:button->y()+button->h()+10);
            selected(return_inside?target.id:before);refresh();selected(return_inside?target.id:before);
            require(probe.calls==(return_inside?1U:0U),"Native tab drag dispatched an incorrect callback count");
        }
    }
    Fl::e_keysym=key;Fl::e_x=x;Fl::e_y=y;Fl::e_state=state;
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
void tab_clicks() {
    tab_clicks_for_modem(false);
    tab_clicks_for_modem(true);
}
void repeatable_clicks() {
    Launch launch;launch.simulation=true;NativeApp app(launch);Fl::check();
    auto* window=application_window();require(window,"Toggle fixture has no native window");
    auto* toggle=dynamic_cast<NativeCheckbox*>(find_button(*window,"Developer mode"));
    require(toggle,"Toggle fixture has no native checkbox");
    unsigned calls=0;auto* original=toggle->callback();auto* context=toggle->user_data();
    struct Callback {unsigned& calls;Fl_Callback* original;void* context;} callback{calls,original,context};
    toggle->callback([](Fl_Widget* widget,void* value) {
        auto& c=*static_cast<Callback*>(value);++c.calls;c.original(widget,c.context);
    },&callback);
    const auto key=Fl::e_keysym,x=Fl::e_x,y=Fl::e_y,state=Fl::e_state;
    const auto refresh=[] {const auto until=Clock::now()+std::chrono::milliseconds(130);while(Clock::now()<until)Fl::wait(.005);};
    const auto pointer=[&](int event,int px,int py) {
        Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_x=px;Fl::e_y=py;
        Fl::e_state=event==FL_RELEASE?0:FL_BUTTON1;Fl::handle(event,window);
    };
    app.application.edit(ui::Field::matrix_message_text,"Click test body");refresh();
    // Enabling Developer mode moves its checkbox up to make room for
    // the second row. Start every gesture on the current box or label.
    const auto center=[&](bool label) {
        const auto geometry=ui::checkbox_layout(toggle->w(),toggle->h());
        const auto target=label?geometry.label:geometry.box;
        return std::pair{toggle->x()+target.x+target.w/2,toggle->y()+target.y+target.h/2};
    };
    for(bool label:{false,true})for(bool initial:{false,true}) {
        app.application.toggle(ui::Field::developer_mode,initial);refresh();
        const auto before=app.application.field(ui::Field::matrix_message_text).text;
        const auto [px,py]=center(label);
        const auto count=calls;pointer(FL_PUSH,px,py);refresh();
        require(Fl::pushed()==toggle&&app.application.field(ui::Field::developer_mode).checked==initial&&calls==count,
            "Held native toggle committed before mouse release");
        pointer(FL_RELEASE,px,py);refresh();
        require(app.application.field(ui::Field::developer_mode).checked!=initial&&calls==count+1&&
            app.application.field(ui::Field::matrix_message_text).text==before,
            "Presentation swallowed or duplicated the native toggle or changed the draft");
        for(bool return_inside:{false,true}) {
            const auto checked=app.application.field(ui::Field::developer_mode).checked;
            const auto [dx,dy]=center(label);
            const auto count=calls;pointer(FL_PUSH,dx,dy);refresh();
            require(Fl::pushed()==toggle,"Drag did not start on the Developer mode checkbox");
            pointer(FL_DRAG,toggle->x()+toggle->w()+10,dy);refresh();
            if(return_inside){pointer(FL_DRAG,dx,dy);refresh();}
            pointer(FL_RELEASE,return_inside?dx:toggle->x()+toggle->w()+10,dy);refresh();
            require(app.application.field(ui::Field::developer_mode).checked==(checked!=return_inside)&&
                calls==count+(return_inside?1:0)&&app.application.field(ui::Field::matrix_message_text).text==before,
                "Native toggle lost drag cancellation or dispatched more than once");
        }
    }
    for(bool initial:{false,true}) {
        app.application.toggle(ui::Field::developer_mode,initial);refresh();toggle->take_focus();
        Fl::e_keysym=' ';Fl::e_state=0;toggle->handle(FL_KEYDOWN);refresh();
        require(app.application.field(ui::Field::developer_mode).checked!=initial&&(toggle->value()!=0)==!initial,
            "Keyboard toggle did not survive presentation");
    }
    const auto geometry=ui::checkbox_layout(toggle->w(),toggle->h());
    pointer(FL_PUSH,toggle->x()+geometry.box.x+1,toggle->y()+geometry.box.y+1);
    auto& state_value=const_cast<ui::FieldState&>(app.application.field(ui::Field::developer_mode));
    const auto previous=state_value.checked;const auto count=calls;state_value.enabled=false;refresh();
    pointer(FL_RELEASE,toggle->x()+geometry.box.x+1,toggle->y()+geometry.box.y+1);refresh();
    require(!toggle->active_r()&&state_value.checked==previous&&calls==count,
        "Releasing a control disabled during a press dispatched a stale callback");
    state_value.enabled=true;toggle->callback(original,context);
    Fl::e_keysym=key;Fl::e_x=x;Fl::e_y=y;Fl::e_state=state;
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}

void expanded_bitmap_clicks() {
    Launch launch;launch.simulation=true;NativeApp app(launch);Fl::check();
    auto* window=application_window();require(window,"Expanded fixture has no native window");
    const auto controls=ui::console_screen();
    const auto declared=std::find_if(controls.begin(),controls.end(),[](const auto& control){return control.bitmap==ui::Bitmap::matrix_qr;});
    require(declared!=controls.end(),"Expanded fixture has no declared bitmap");
    const auto key=Fl::e_keysym,x=Fl::e_x,y=Fl::e_y,state=Fl::e_state;
    const auto refresh=[] {
        const auto until=Clock::now()+std::chrono::milliseconds(130);
        while(Clock::now()<until)Fl::wait(.005);
    };
    const auto await_ready=[](const auto& ready,const char* failure) {
        const auto deadline=Clock::now()+std::chrono::seconds(5);
        while(!ready()&&Clock::now()<deadline)Fl::wait(.005);
        require(ready(),failure);
    };
    const auto click=[&](int px,int py) {
        Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_x=px;Fl::e_y=py;Fl::e_state=FL_BUTTON1;
        Fl::handle(FL_PUSH,window);Fl::e_state=0;Fl::handle(FL_RELEASE,window);
    };
    const auto window_count=[] {
        unsigned count=0;for(auto* candidate=Fl::first_window();candidate;candidate=Fl::next_window(candidate))++count;
        return count;
    };
    const auto expanded=[&]() -> NativeOverlay* {
        for(int i=0;i<window->children();++i)
            if(auto* overlay=dynamic_cast<NativeOverlay*>(window->child(i)))return overlay;
        return nullptr;
    };
    const auto bitmap=[](NativeOverlay& overlay) -> NativeBitmap* {
        auto* group=dynamic_cast<Fl_Group*>(overlay.child(0));
        if(group)for(int i=0;i<group->children();++i)if(auto* view=dynamic_cast<NativeBitmap*>(group->child(i)))return view;
        return nullptr;
    };
    std::function<NativeBitmap*(Fl_Group&,ui::Rect)> preview=[&](Fl_Group& group,ui::Rect expected) -> NativeBitmap* {
        for(int i=0;i<group.children();++i) {
            auto* child=group.child(i);
            if(auto* view=dynamic_cast<NativeBitmap*>(child);view&&ui::Rect{view->x(),view->y(),view->w(),view->h()}==expected)return view;
            if(auto* nested=dynamic_cast<Fl_Group*>(child))if(auto* found=preview(*nested,expected))return found;
        }
        return nullptr;
    };
    std::function<NativeEditor*(Fl_Group&)> message_editor=[&](Fl_Group& group) -> NativeEditor* {
        const auto expected=ui::DesktopLayout(window->w(),window->h())[ui::Slot::matrix_message_editor];
        for(int i=0;i<group.children();++i) {
            auto* child=group.child(i);
            if(auto* editor=dynamic_cast<NativeEditor*>(child);editor&&editor->x()==expected.x&&editor->y()==expected.y)return editor;
            if(auto* nested=dynamic_cast<Fl_Group*>(child))if(auto* found=message_editor(*nested))return found;
        }
        return nullptr;
    };
    const auto fingerprint=[](NativeBitmap& view) {
        Fl_Image_Surface surface(view.w(),view.h());surface.draw(&view);
        std::unique_ptr<Fl_RGB_Image> pixels(surface.image());std::uint64_t hash=14695981039346656037ULL;
        const auto count=static_cast<std::size_t>(pixels->data_w())*pixels->data_h()*pixels->d();
        for(std::size_t i=0;i<count;++i)hash=(hash^pixels->array[i])*1099511628211ULL;
        return hash;
    };
    app.application.edit(ui::Field::matrix_message_text,"Native expanded bitmap");
    app.application.select(ui::Field::matrix_qr_brightness,"normal");refresh();
    for(const auto& size:{std::pair{ui::default_width,ui::default_height},std::pair{ui::min_width,ui::min_height}}) {
        window->resize(43,61,size.first,size.second);refresh();
        auto* previous_focus=message_editor(*window);require(previous_focus,"Expanded fixture has no message editor focus target");
        await_ready([&]{return app.application.field(ui::Field::matrix_message_text).enabled&&previous_focus->active_r();},
            "Expanded fixture message editor focus target did not become enabled before opening");
        require(previous_focus->take_focus()&&Fl::focus()==previous_focus,
            "Expanded fixture could not establish its original keyboard focus");
        const ui::Rect original{window->x(),window->y(),window->w(),window->h()};
        const auto original_windows=window_count();const auto original_border=window->border();const std::string original_title=window->label();
        const auto geometry=ui::control_layout(*declared,app.application.control(*declared).state,window->w(),window->h());
        auto* original_preview=preview(*window,geometry.widget);require(original_preview,"Expanded fixture has no original native preview");
        click(geometry.widget.x+geometry.widget.w/2,geometry.widget.y+geometry.widget.h/2);refresh();
        auto* overlay=expanded();require(overlay&&overlay->parent()==window,"Clicking the bitmap did not create an overlay inside the existing window");
        require(Fl::focus()==overlay,"Expanded bitmap did not retain keyboard focus for Escape");
        auto* view=bitmap(*overlay);require(view&&view->x()==0&&view->y()==0&&view->w()==window->w()&&view->h()==window->h()&&
            overlay->x()==0&&overlay->y()==0&&overlay->w()==window->w()&&overlay->h()==window->h(),
            "Expanded bitmap did not occupy the existing app client area");
        require(window_count()==original_windows&&window->border()==original_border&&original_title==window->label()&&
            ui::Rect{window->x(),window->y(),window->w(),window->h()}==original,
            "Expanding the bitmap changed the native window count, frame or geometry");
        const auto covered_pixels=[&] {
            window->make_current();const int width=previous_focus->w(),height=previous_focus->h();
            std::unique_ptr<unsigned char[]> pixels(fl_read_image(nullptr,previous_focus->x(),previous_focus->y(),width,height));
            require(pixels!=nullptr,"Expanded bitmap damage probe could not capture the native window");
            return std::vector<unsigned char>(pixels.get(),pixels.get()+static_cast<std::size_t>(width)*height*3);
        };
        Fl::flush();const auto covered=covered_pixels();previous_focus->redraw();
        require(window->damage()==FL_DAMAGE_CHILD,"Expanded bitmap damage probe did not isolate a covered child redraw");
        Fl::flush();require(covered_pixels()==covered,"A covered control repainted above the expanded bitmap between presentation ticks");
        const auto initial=fingerprint(*view);
        app.application.edit(ui::Field::matrix_message_text,"Updated native expanded bitmap");refresh();
        const auto updated=fingerprint(*view);require(updated!=initial,"Expanded bitmap retained the old source after a message edit");
        app.application.select(ui::Field::matrix_qr_brightness,"dark");refresh();
        require(fingerprint(*view)!=updated,"Expanded bitmap ignored a brightness update");
        window->size(original.w+77,original.h+59);refresh();
        const ui::Rect enlarged{window->x(),window->y(),window->w(),window->h()};
        require(enlarged.w!=original.w||enlarged.h!=original.h,"Expanded bitmap fixture did not resize its client area");
        require(overlay->w()==window->w()&&overlay->h()==window->h()&&view->w()==window->w()&&view->h()==window->h()&&
            window_count()==original_windows,"Expanded bitmap did not follow an app window resize");
        // The overlay intentionally deactivates the native background. Check
        // shared eligibility so dismissal has a ready target to restore.
        await_ready([&]{return app.application.field(ui::Field::matrix_message_text).enabled;},
            "Expanded fixture updated draft did not retain message editor eligibility before dismissal");
        click(window->w()/2,window->h()/2);refresh();
        require(!expanded()&&!app.application.overlay()&&window->shown()&&window_count()==original_windows,
            "Second bitmap click did not restore the existing app view");
        require(Fl::focus()==previous_focus,"Second bitmap click did not restore the original keyboard focus");
        const auto restored=ui::control_layout(*declared,app.application.control(*declared).state,window->w(),window->h()).widget;
        // The window manager can clamp or reposition the resize. Dismissing
        // the overlay must preserve the actual client rectangle it received.
        require(ui::Rect{window->x(),window->y(),window->w(),window->h()}==enlarged&&
            ui::Rect{original_preview->x(),original_preview->y(),original_preview->w(),original_preview->h()}==restored,
            "Second bitmap click did not restore the native preview layout at the current app size");
        window->size(original.w,original.h);refresh();
        const ui::Rect reopened{window->x(),window->y(),window->w(),window->h()};
        const auto reopened_preview=ui::control_layout(*declared,app.application.control(*declared).state,reopened.w,reopened.h).widget;
        require((reopened.w!=enlarged.w||reopened.h!=enlarged.h)&&
            ui::Rect{original_preview->x(),original_preview->y(),original_preview->w(),original_preview->h()}==reopened_preview,
            "Restoring the app size did not recover its shared preview geometry");
        app.application.edit(ui::Field::matrix_message_text,"Native expanded bitmap");
        app.application.select(ui::Field::matrix_qr_brightness,"normal");refresh();
        click(reopened_preview.x+reopened_preview.w/2,reopened_preview.y+reopened_preview.h/2);refresh();
        overlay=expanded();require(overlay,"Restored bitmap could not be expanded again");
        app.application.edit(ui::Field::matrix_message_text,std::string(4096,'x'));
        // Bitmap sources poll every 40 ms; native presentation polls every
        // 100 ms. Wait for both stages instead of racing their relative phase.
        const auto caption_ready=[&] {
            const auto error=app.application.bitmap(*declared);
            auto* caption=find_label(*overlay,error.caption);
            return !error.caption.empty()&&caption&&caption->visible_r()&&caption->labelcolor()==text_color(error.caption_tone);
        };
        const auto caption_deadline=Clock::now()+std::chrono::seconds(2);
        while(!caption_ready()&&Clock::now()<caption_deadline)Fl::wait(.005);
        require(caption_ready(),
            "Expanded bitmap lost its error caption or caption tone");
        Fl::e_keysym=FL_Escape;Fl::e_state=0;Fl::handle(FL_KEYDOWN,window);refresh();
        require(!expanded()&&!app.application.overlay()&&!app.application.closing()&&window_count()==original_windows&&
            ui::Rect{window->x(),window->y(),window->w(),window->h()}==reopened,
            "Escape did not dismiss only the expanded bitmap within the original app window");
        app.application.edit(ui::Field::matrix_message_text,"Native expanded bitmap");refresh();
    }
    Fl::e_keysym=key;Fl::e_x=x;Fl::e_y=y;Fl::e_state=state;
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
#ifdef __linux__
struct TooltipPointer {
    NativeWindow* window;
    std::unique_ptr<Display,decltype(&XCloseDisplay)> display{XOpenDisplay(nullptr),XCloseDisplay};
    float delay=Fl_Tooltip::delay(),hover=Fl_Tooltip::hoverdelay(),hide=Fl_Tooltip::hidedelay();
    int enabled=Fl_Tooltip::enabled();
    explicit TooltipPointer(NativeWindow* target):window(target) {
        require(display!=nullptr,"Hover fixture could not open a native pointer connection");
        Fl_Tooltip::delay(.02f);Fl_Tooltip::hoverdelay(.02f);Fl_Tooltip::hidedelay(5);Fl_Tooltip::enable();
    }
    ~TooltipPointer() {
        Fl_Tooltip::exit(nullptr);Fl_Tooltip::delay(delay);Fl_Tooltip::hoverdelay(hover);
        Fl_Tooltip::hidedelay(hide);Fl_Tooltip::enable(enabled);
    }
    void operator()(int x,int y) const {
        XWarpPointer(display.get(),None,DefaultRootWindow(display.get()),0,0,0,0,window->x()+x,window->y()+y);
        XSync(display.get(),False);
    }
};
#endif
void disabled_transmit_tooltip() {
#ifdef __linux__
    using F=ui::Field;
    Launch launch;launch.simulation=true;launch.simulation_only=true;NativeApp app(launch);Fl::check();
    auto* window=application_window();require(window,"Transmit tooltip fixture has no native window");
    const TooltipPointer move(window);
    const auto await=[](const auto& ready,const char* message) {
        const auto until=Clock::now()+std::chrono::seconds(2);
        while(!ready()&&Clock::now()<until)Fl::wait(.005);
        require(ready(),message);
    };
    window->wait_for_expose();move(5,5);
    app.application.select(F::fast_mode,"fast");
    app.application.edit(F::fast_text,"");
    const auto& controls=ui::console_screen();
    const auto action=std::ranges::find(controls,ui::Slot::fast_transmit,&ui::Control::slot);
    require(action!=controls.end(),"Missing Fast transmit declaration");
    const auto label=app.application.control(*action).label;
    await([&]{return find_button(*window,label,true);},"Fast transmit button did not appear");
    auto* button=find_button(*window,label,true);
    move(button->x()+button->w()/2,button->y()+button->h()/2);
    const auto expect_reason=[&](std::string_view reason) {
        const auto view=app.application.control(*action);
        const auto help=view.help(*action);
        require(!view.enabled&&help.find(reason)!=std::string_view::npos,"Missing shared transmit blocker");
        await([&] {
            auto* tip=Fl_Tooltip::current_window();
            return !button->active_r()&&button->tooltip()&&help==button->tooltip()&&
                Fl::belowmouse()==button&&Fl_Tooltip::current()==button&&tip&&tip->shown()&&
                tip->label()==button->tooltip();
        },"Native disabled transmit tooltip did not present the current reason");
    };
    expect_reason("message");
    // No further pointer events. Changing the model must refresh the open
    // tooltip and remove it once the action no longer has a blocker.
    app.application.select(F::fast_encryption,"private");
    expect_reason("private key");
    app.application.select(F::fast_encryption,"amateur_zeros");
    app.application.edit(F::fast_text,"CQ");
    await([&] {
        auto* tip=Fl_Tooltip::current_window();
        return button->active_r()&&Fl::belowmouse()==button&&(!button->tooltip()||!*button->tooltip())&&
            (!tip||!tip->shown());
    },"Enabled transmit action kept its disabled tooltip under a stationary pointer");
    app.application.close();while(!app.application.finished())Fl::wait(.005);
#endif
}
void expanded_bitmap_hover_repaint() {
#ifdef __linux__
    Launch launch;launch.simulation=true;NativeApp app(launch);Fl::check();
    auto* window=application_window();require(window,"QR hover fixture has no native window");
    const TooltipPointer move(window);
    const auto settle=[] {
        const auto until=Clock::now()+std::chrono::milliseconds(130);while(Clock::now()<until)Fl::wait(.002);
    };
    const auto pixels=[&] {
        // Deliver only damage already queued by native events. A Configure
        // event can discard the double buffer before the next normal flush.
        Fl::flush();
        window->make_current();std::unique_ptr<unsigned char[]> data(fl_read_image(nullptr,0,0,window->w(),window->h()));
        require(data!=nullptr,"QR hover fixture could not capture the visible client area");
        return std::vector<unsigned char>(data.get(),data.get()+static_cast<std::size_t>(window->w())*window->h()*3);
    };
    const auto surface=[&]() -> NativeOverlay* {
        for(int i=0;i<window->children();++i)if(auto* value=dynamic_cast<NativeOverlay*>(window->child(i)))return value;
        return nullptr;
    };
    window->position(80,80);move(window->w()+30,window->h()+30);
    app.application.edit(ui::Field::matrix_message_text,"Keep the complete expanded QR visible while the pointer moves");
    app.application.select(ui::Field::matrix_qr_brightness,"normal");app.application.activate(ui::Command::toggle_qr_expanded);
    const auto overlay_deadline=Clock::now()+std::chrono::seconds(2);
    while((!surface()||!surface()->visible_r())&&Clock::now()<overlay_deadline)Fl::wait(.002);
    require(surface()&&surface()->visible_r(),"Expanded QR was not presented before the hover baseline");
    settle();
    const int captured_width=window->w(),captured_height=window->h();
    const auto observe=[&](const std::vector<unsigned char>& expected,int milliseconds,bool* saw_tooltip=nullptr) {
        const auto until=Clock::now()+std::chrono::milliseconds(milliseconds);
        do {
            // Process genuine pointer, tooltip and expose events. Do not ask
            // the app or root window for a full repaint to repair the image;
            // pixels() merely completes damage already queued by these events.
            Fl::wait(.002);
            require(window->w()==captured_width&&window->h()==captured_height&&
                expected.size()==static_cast<std::size_t>(captured_width)*captured_height*3,
                "Hover capture dimensions changed after the baseline");
            require(surface()&&surface()->x()==0&&surface()->y()==0&&surface()->w()==window->w()&&surface()->h()==window->h(),
                "Hovering changed the expanded QR surface geometry");
            ui::Rect tip{};
            if(auto* tooltip=Fl_Tooltip::current_window();tooltip&&tooltip->shown()) {
                if(saw_tooltip)*saw_tooltip=true;
                tip={tooltip->x()-window->x()-1,tooltip->y()-window->y()-1,tooltip->w()+2,tooltip->h()+2};
            }
            const auto actual=pixels();
            for(int y=0;y<window->h();++y)for(int x=0;x<window->w();++x) {
                if(x>=tip.x&&x<tip.x+tip.w&&y>=tip.y&&y<tip.y+tip.h)continue;
                const auto offset=(static_cast<std::size_t>(y)*window->w()+x)*3;
                if(!std::equal(actual.begin()+offset,actual.begin()+offset+3,expected.begin()+offset))
                    throw std::runtime_error("Pointer/tooltip repaint lost expanded QR pixels outside the tooltip at "+std::to_string(x)+","+std::to_string(y)+
                        " expected "+std::to_string(expected[offset])+","+std::to_string(expected[offset+1])+","+std::to_string(expected[offset+2])+
                        " actual "+std::to_string(actual[offset])+","+std::to_string(actual[offset+1])+","+std::to_string(actual[offset+2]));
            }
        } while(Clock::now()<until);
    };
    // X11 maps asynchronously; a fixed event wait does not guarantee the first
    // double-buffer allocation. Establish the initial frame before observing
    // genuine pointer/tooltip damage without forced repaints below.
    window->wait_for_expose();
    const auto initial=pixels();
    for(const auto& point:{std::pair{32,32},std::pair{window->w()/2,window->h()/2},std::pair{window->w()-32,window->h()-32}}) {
        move(point.first,point.second);observe(initial,70);
    }
    // A native label provides an ordinary tooltip target over the same full
    // client QR; moving off it generates a real tooltip-uncover expose region.
    move(window->w()+30,window->h()+30);
    auto definition=*app.application.overlay();ui::Control hotspot{ui::Kind::label};
    hotspot.scope=ui::ScreenScope::matrix;hotspot.label="QR preview";hotspot.help="Move away to uncover the QR image beneath this native tooltip.";
    hotspot.placement={.left=24,.top=24,.width=180,.height=28};definition.controls.push_back(hotspot);
    app.application.show_overlay(std::move(definition));settle();const auto with_hotspot=pixels();
    bool saw_tooltip=false;move(40,40);observe(with_hotspot,160,&saw_tooltip);
    require(saw_tooltip,"Native pointer hover did not open the QR fixture tooltip");
    move(window->w()/2,window->h()/2);observe(with_hotspot,160);
    require(!Fl_Tooltip::current_window()||!Fl_Tooltip::current_window()->shown(),"Moving off the QR tooltip target did not dismiss its native window");
    move(window->w()-32,window->h()-32);observe(with_hotspot,70);
    app.application.close();while(!app.application.finished())Fl::wait(.005);
#endif
}

void shared_overlay_controls() {
    Launch launch;launch.simulation=true;NativeApp app(launch);Fl::check();
    auto* window=application_window();require(window,"Shared overlay fixture has no native window");
    const auto refresh=[] {
        const auto until=Clock::now()+std::chrono::milliseconds(130);while(Clock::now()<until)Fl::wait(.005);
    };
    const auto overlay=[&]() -> NativeOverlay* {
        for(int i=0;i<window->children();++i)if(auto* surface=dynamic_cast<NativeOverlay*>(window->child(i)))return surface;
        return nullptr;
    };
    const auto key=[&](int symbol,int modifiers=0,const char* text="") {
        const auto previous_key=Fl::e_keysym,previous_state=Fl::e_state,previous_length=Fl::e_length;
        auto* previous_text=Fl::e_text;Fl::e_keysym=symbol;Fl::e_state=modifiers;Fl::e_text=const_cast<char*>(text);Fl::e_length=static_cast<int>(std::strlen(text));
        Fl::handle(FL_KEYDOWN,window);
        Fl::e_keysym=previous_key;Fl::e_state=previous_state;Fl::e_text=previous_text;Fl::e_length=previous_length;
    };
    const auto field_widget=[]<class Widget>(NativeOverlay& surface,const char* label) -> Widget* {
        auto* heading=find_label(surface,label);if(!heading)return nullptr;
        for(int i=0;i<heading->parent()->children();++i)if(auto* widget=dynamic_cast<Widget*>(heading->parent()->child(i)))return widget;
        return nullptr;
    };
    auto* desktop_menu=find_button(*window,"Open keyfile…",true);
    require(desktop_menu,"Matrix surface fixture has no visible keyfile action");
    app.application.show_overlay(datapump::gui::test::overlay_fixture());refresh();
    auto* surface=overlay();require(surface,"Shared declaration did not create the generic native surface");
    auto* choice=field_widget.template operator()<NativeChoice>(*surface,"Brightness");
    auto* editor=field_widget.template operator()<NativeInput>(*surface,"Message in overlay");
    auto* close=find_button(*surface,"Close preview");
    auto* menu=dynamic_cast<NativeMenuButton*>(find_label(*surface,"Overlay actions"));
    require(choice&&editor&&close&&menu,"Ordinary factory did not create shared overlay choice, editor, action and scoped menu");
    const auto definition=app.application.overlay();
    require(menu->size()==3,"Overlay menu merged with the desktop's same named menu");
    require(desktop_menu&&!desktop_menu->visible_r()&&!desktop_menu->active_r(),"Shared overlay layers did not hide and block desktop controls");
    for(const auto& declaration:definition->controls) {
        const auto geometry=app.application.control_layout(declaration,window->w(),window->h(),definition->controls);
        const auto heading=declaration.menu==ui::Menu::none?declaration.label:declaration.menu_label;
        auto* widget=find_label(*surface,heading);require(widget,"Shared overlay declaration lost its label");
        const auto* group=widget->parent();require(ui::Rect{group->x(),group->y(),group->w(),group->h()}==geometry.frame,
            "Shared overlay control bypassed ordinary shared layout");
    }
    choice->picked(choice->menu()+0);refresh();
    require(app.application.field(ui::Field::matrix_quiet_slots).selected=="1","Native overlay choice did not apply its declared field binding");
    editor->value("W1ABC");editor->do_callback();editor->take_focus();editor->insert_position(5);key('Z',0,"Z");refresh();
    require(app.application.field(ui::Field::matrix_link_command).text=="W1ABCZ","Shared controls keyboard policy did not route editing through the ordinary native editor");
    close->do_callback();refresh();require(!overlay()&&!app.application.overlay(),"Shared overlay close action did not dismiss through its ordinary command binding");

    app.application.show_overlay(datapump::gui::test::overlay_fixture());refresh();
    menu=dynamic_cast<NativeMenuButton*>(find_label(*overlay(),"Overlay actions"));menu->picked(menu->menu()+1);refresh();
    require(!overlay()&&!app.application.overlay(),"Shared scoped menu did not dispatch its ordinary close action");
    app.application.show_overlay(datapump::gui::test::overlay_fixture());refresh();surface=overlay();
    menu=dynamic_cast<NativeMenuButton*>(find_label(*surface,"Overlay actions"));
    struct PopupProbe {NativeApp& app;NativeOverlay* surface;Fl_Window* window;NativeMenuButton* menu;Fl_Widget_Tracker tracker;bool retained=false,stale_ignored=false;};
    PopupProbe probe{app,surface,window,menu,Fl_Widget_Tracker(menu)};
    Fl::add_timeout(.03,[](void* context) {
        auto& value=*static_cast<PopupProbe*>(context);value.app.application.show_overlay(datapump::gui::test::overlay_fixture(1));
    },&probe);
    Fl::add_timeout(.18,[](void* context) {
        auto& value=*static_cast<PopupProbe*>(context);value.retained=value.tracker.exists()&&Fl::grab();
        if(value.retained) {
            value.menu->picked(value.menu->menu()+1);
            value.stale_ignored=bool(value.app.application.overlay());
        }
        if(auto* popup=Fl::grab()) {const auto previous=Fl::e_keysym;Fl::e_keysym=FL_Escape;popup->handle(FL_KEYDOWN);Fl::e_keysym=previous;}
    },&probe);
    menu->popup();require(probe.retained&&probe.stale_ignored,"Replacing an overlay during a native popup invalidated its callbacks or let a stale menu dismiss the replacement");
    refresh();surface=overlay();require(surface&&probe.tracker.deleted(),"Native overlay replacement did not finish after its popup unwound");
    choice=field_widget.template operator()<NativeChoice>(*surface,"Preview brightness");
    editor=field_widget.template operator()<NativeInput>(*surface,"Updated message");
    require(choice&&editor&&find_button(*surface,"Return to console"),"Shared overlay reorder or relabel required a native factory change");
    require(desktop_menu->visible_r()&&!desktop_menu->active_r(),"Updated shared overlay layers did not show and block the desktop");
    editor->take_focus();const auto before=app.application.field(ui::Field::matrix_link_command).text;key('Q',0,"Q");refresh();
    require(app.application.field(ui::Field::matrix_link_command).text==before,"Shared consume keyboard policy allowed a native editor to change");
    key(FL_Escape);refresh();require(app.application.overlay()&&overlay(),"Native adapter hardcoded Escape dismissal instead of the updated shared key binding");
    key(FL_Enter,FL_CTRL);refresh();require(!app.application.overlay()&&!overlay(),"Shared Ctrl+Enter dismissal was not routed before native editor handling");

    app.application.show_overlay(datapump::gui::test::overlay_fixture());refresh();
    app.application.activate(ui::Command::generate_keyfile);refresh();
    auto* dialog=Fl::modal();require(dialog&&overlay()&&!overlay()->active_r(),"Shared service-above policy did not present a native service over a disabled overlay");
    const auto generation=app.application.overlay()->generation;
    key(FL_Escape);refresh();require(app.application.overlay()&&app.application.overlay()->generation==generation,
        "An active service allowed the overlay's Escape binding to run");
    if((dialog=Fl::modal())) {
        auto* cancel=find_button(*dialog,ui::service_cancel_label);require(cancel,"Native service has no cancel action");cancel->do_callback();refresh();
    }
    require(!Fl::modal(),"Closing a native service retained its modal window");
    require(app.application.overlay()&&app.application.overlay()->generation==generation,
        "Closing a native service dismissed or replaced the shared overlay");
    require(overlay()->active_r(),"Closing a native service failed to restore the overlay's native eligibility");
    app.application.show_overlay(datapump::gui::test::overlay_fixture(1));refresh();
    app.application.activate(ui::Command::generate_keyfile);refresh();
    require(!Fl::modal()&&overlay(),"Shared deferred service policy started a dialog while its overlay was open");
    key(FL_Enter,FL_CTRL);refresh();dialog=Fl::modal();require(dialog&&!overlay(),"Deferred native service did not start after overlay dismissal");
    auto* cancel=find_button(*dialog,ui::service_cancel_label);require(cancel,"Deferred native service has no cancel action");cancel->do_callback();refresh();
    require(!Fl::modal(),"Deferred service fixture failed to cancel its native dialog");
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}

void extension_controls() {
    auto declarations=datapump::gui::test::extension_controls();
    Launch launch;launch.simulation=true;NativeApp app(launch,declarations);Fl::check();
    app.application.edit(ui::Field::matrix_message_text,"Extension fixture");
    const auto refresh_until=Clock::now()+std::chrono::milliseconds(140);while(Clock::now()<refresh_until)Fl::wait(.005);
    auto* window=application_window();require(window,"Extension fixture did not create a native window");
    for(const auto& page:ui::pages())require(find_button(*window,page.title),"Native tab label diverged from shared page title");
    require(find_label(*window,"Extension / literal & label"),"Shared extension label did not render through the unchanged control factory");
    auto* action=find_button(*window,datapump::gui::test::extension_controls()[1].label);require(action,"Shared extension action did not render");
    auto* toggle=find_label(*window,datapump::gui::test::extension_controls()[3].label);
    require(action->labeltype()==literal_label_type()&&toggle&&toggle->labeltype()==literal_label_type(),"Action/toggle labels still interpret native symbol or shortcut syntax");
    for(auto* widget:std::initializer_list<Fl_Widget*>{action,toggle}) {
        int expected_width=0,expected_height=0,actual_width=0,actual_height=0;
        fl_font(widget->labelfont(),widget->labelsize());fl_measure(widget->label(),expected_width,expected_height,0);widget->measure_label(actual_width,actual_height);
        require(actual_width==expected_width&&actual_height==expected_height,"Native control label measurement does not preserve literal symbols and ampersands");
    }
    require(action->labelsize()==datapump::gui::test::extension_controls()[1].font_size,"Native action lost its declared font size");
    auto* text_label=find_label(*window,"Multiline presets");require(text_label,"Multiline extension was not created");
    auto* group=text_label->parent();Fl_Menu_Button* presets=nullptr;NativeEditor* editor=nullptr;
    for(int i=0;i<group->children();++i){if(auto* menu=dynamic_cast<Fl_Menu_Button*>(group->child(i)))presets=menu;if(auto* text=dynamic_cast<NativeEditor*>(group->child(i)))editor=text;}
    require(editor&&presets&&presets->visible()&&presets->size()>2,"Multiline text lost its declared presets");
    require(editor->textsize()==17&&text_label->labelsize()==17&&presets->textsize()==17,"Multiline control lost its declared font sizes");
    const auto& text_control=datapump::gui::test::extension_controls()[2];const auto preset=app.application.field(text_control.field).options[1].id;
    presets->picked(presets->menu()+1);require(app.application.field(text_control.field).text==preset,"Multiline preset did not dispatch an ordinary shared edit");
    auto* limited_label=find_label(*window,"Limited presets");require(limited_label,"Limited preset extension is missing");
    Fl_Menu_Button* limited=nullptr;
    for(int i=0;i<limited_label->parent()->children();++i)if(auto* menu=dynamic_cast<Fl_Menu_Button*>(limited_label->parent()->child(i)))limited=menu;
    require(limited&&limited->size()>2,"Limited control has no native presets");
    const auto original=app.application.field(text_control.field).text;
    limited->picked(limited->menu()+1);
    require(app.application.field(text_control.field).text==original&&app.application.field(ui::Field::matrix_status).text.find("byte")!=std::string::npos,
            "Native preset bypassed shared control validation");
    auto* menu=dynamic_cast<Fl_Menu_Button*>(find_label(*window,"Scoped menu"));
    require(menu&&menu->visible_r()&&menu->active_r()&&menu->size()==2,"Hidden leading menu item hid or disabled the visible shared menu");
    require(find_label(*window,"Other page menu")&&find_label(*window,"Other instance menu"),"Menus from distinct shared scopes were merged");
    require(literal_menu_text(menu->menu()[0].label())=="Clear from shared menu","Filtered native menu lost its shared label");
    const auto menu_revision=app.application.revision();menu->picked(menu->menu());
    require(app.application.revision()>menu_revision,"Filtered native menu did not dispatch its shared entry");
    auto* empty_action=find_button(*window,"Empty action");
    require(empty_action&&empty_action->w()==0&&!empty_action->visible_r()&&!empty_action->take_focus(),
        "Zero-stretch action retained native width, visibility or keyboard focus");
    auto* narrow_label=find_label(*window,"Narrow presets");require(narrow_label,"Narrow preset fixture is missing");
    NativeInput* narrow_input=nullptr;Fl_Menu_Button* narrow_presets=nullptr;
    for(int i=0;i<narrow_label->parent()->children();++i) {
        if(auto* input=dynamic_cast<NativeInput*>(narrow_label->parent()->child(i)))narrow_input=input;
        if(auto* presets=dynamic_cast<Fl_Menu_Button*>(narrow_label->parent()->child(i)))narrow_presets=presets;
    }
    require(narrow_input&&narrow_input->w()==0&&!narrow_input->visible_r()&&!narrow_input->take_focus()&&
        narrow_presets&&narrow_presets->w()>0&&narrow_presets->visible_r(),
        "Empty editor retained native focus or hid its allocated preset button");
    NativeBitmap* empty_bitmap=nullptr;
    const std::function<void(Fl_Group&)> locate_bitmap=[&](Fl_Group& parent) {
        for(int i=0;i<parent.children();++i) {
            if(auto* bitmap=dynamic_cast<NativeBitmap*>(parent.child(i)))empty_bitmap=bitmap;
            if(auto* nested=dynamic_cast<Fl_Group*>(parent.child(i)))locate_bitmap(*nested);
        }
    };
    locate_bitmap(*window);require(empty_bitmap&&empty_bitmap->w()==0&&!empty_bitmap->visible_r(),"Empty bitmap retained a native drawable area");
    auto empty_probe=std::make_shared<datapump::gui::test::BitmapProbe>();empty_bitmap->set(datapump::gui::test::rectangle_bitmap(empty_probe));
    window->redraw();Fl::check();require(empty_probe->requests.empty(),"Empty native bitmap requested synthetic backing pixels");
    const auto action_revision=app.application.revision();action->do_callback();require(app.application.revision()>action_revision,"Shared extension action did not reach Matrix");
    datapump::gui::test::relabel_extension_controls(declarations);
    const auto until=Clock::now()+std::chrono::milliseconds(130);while(Clock::now()<until)Fl::wait(.005);
    for(std::size_t index=0;index<4;++index)
        require(find_label(*window,app.application.control(declarations[index]).label.c_str()),"Existing native control retained a stale shared label");
    require(std::string(toggle->label())==app.application.control(declarations[3]).label,"Native toggle retained a stale shared label");
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
void inline_document_editor() {
    // Matrix's Console provides the surviving editable preset and command input.
    // Generic retained-document lifetime/clip checks live in test_fltk_document.
    Launch launch;launch.simulation=true;NativeApp app(launch);Fl::check();
    app.application.toggle(ui::Field::developer_mode,true);
    auto* window=application_window();require(window,"Inline control fixture has no native window");
    const auto refresh=[] {const auto until=Clock::now()+std::chrono::milliseconds(140);while(Clock::now()<until)Fl::wait(.005);};
    refresh();
    const auto input_for=[&]<class Widget>(ui::Field field) -> Widget* {
        const auto& declarations=ui::console_screen();
        const auto control=std::ranges::find(declarations,field,&ui::Control::field);
        require(control!=declarations.end(),"Matrix inline fixture has no declaration");
        const auto expected=app.application.control_layout(*control,window->w(),window->h()).widget;
        Widget* result=nullptr;
        const std::function<void(Fl_Group&)> find=[&](Fl_Group& parent) {
            for(int i=0;i<parent.children();++i) {
                auto* child=parent.child(i);
                if(auto* widget=dynamic_cast<Widget*>(child);widget&&widget->visible_r()&&
                    ui::Rect{widget->x(),widget->y(),widget->w(),widget->h()}==expected)result=widget;
                if(auto* nested=dynamic_cast<Fl_Group*>(child))find(*nested);
            }
        };find(*window);return result;
    };
    auto* editor=input_for.template operator()<NativeInput>(ui::Field::matrix_link_loss);
    auto* command_editor=input_for.template operator()<NativeEditor>(ui::Field::matrix_link_command);
    require(editor&&command_editor&&editor->take_focus(),"Matrix settings did not construct editable native controls");
    auto* original=editor;editor->value("-");editor->do_callback();refresh();
    require(input_for.template operator()<NativeInput>(ui::Field::matrix_link_loss)==original&&Fl::focus()==editor&&
        std::string(editor->value())=="-"&&app.application.field(ui::Field::matrix_link_loss).text=="-",
        "Invalid numeric prefix replaced a native editor or lost its focus/text");
    editor->value("130");editor->insert_position(3,1);editor->do_callback();refresh();
    require(Fl::focus()==editor&&editor->insert_position()==3&&editor->mark()==1&&std::string(editor->value())=="130",
        "Ordinary inline typing lost cursor, selection or edit buffer");
    require(command_editor->visible_r()&&command_editor->tab_nav(),"Matrix command is not a visible native multiline editor");
    app.application.edit(ui::Field::matrix_message_text,"e");refresh();
    const auto original_loss=app.application.field(ui::Field::matrix_link_loss).text;
    const auto original_reserve=app.application.field(ui::Field::matrix_link_reserve).text;
    std::string lines="./datapump-gui --modem matrix --unsupported-setting 1";
    for(unsigned line=0;line<24;++line)lines+="\n--line "+std::to_string(line);
    command_editor->buffer()->select(0,command_editor->buffer()->length());
    require(command_editor->paste(lines),"Multiline Matrix command paste was rejected");refresh();
    require(buffer_text(*command_editor->buffer())==lines&&app.application.field(ui::Field::matrix_link_command).text==lines,
        "Native command paste changed wrapped/newline content or failed to retain the buffer");
    command_editor->take_focus();command_editor->insert_position(command_editor->buffer()->length());command_editor->show_insert_position();refresh();
    int px=0,py=0;
    require(command_editor->position_to_xy(command_editor->buffer()->length(),&px,&py)&&
        !command_editor->position_to_xy(0,&px,&py),"Matrix command editor did not scroll to its final line");
    command_editor->scroll(1,0);refresh();require(command_editor->position_to_xy(0,&px,&py),"Matrix command could not scroll to its first line");
    command_editor->insert_position(command_editor->buffer()->length());command_editor->show_insert_position();
    const auto old_key=Fl::e_keysym,old_state=Fl::e_state,old_length=Fl::e_length;auto* old_text=Fl::e_text;
    char newline[]={'\n',0};Fl::e_keysym=FL_Enter;Fl::e_state=0;Fl::e_text=newline;Fl::e_length=1;
    command_editor->handle(FL_KEYDOWN);Fl::e_keysym=old_key;Fl::e_state=old_state;Fl::e_text=old_text;Fl::e_length=old_length;refresh();
    require(buffer_text(*command_editor->buffer())==lines+"\n"&&
        app.application.field(ui::Field::matrix_message_text).text=="e"&&
        app.application.field(ui::Field::matrix_link_loss).text==original_loss&&
        app.application.field(ui::Field::matrix_link_reserve).text==original_reserve&&!app.application.enabled(ui::Command::matrix_cancel),
        "Enter in Matrix command applied settings, transmitted or failed to insert a newline");
    app.application.dispatch(ui::Command::matrix_load_link_command);refresh();
    require(app.application.field(ui::Field::matrix_link_command).text==lines+"\n"&&
        app.application.field(ui::Field::matrix_status).text.find("unsupported-setting")!=std::string::npos&&
        app.application.field(ui::Field::matrix_link_loss).text==original_loss&&!app.application.enabled(ui::Command::matrix_cancel),
        "Matrix Load failed to retain malformed command and existing settings");
    app.application.select(ui::Field::fast_mode,"fast");refresh();
    require(!editor->visible_r()&&Fl::focus()!=editor,"Hiding Matrix retained native editor focus");
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}

void policy_lifecycle() {
    auto declarations=datapump::gui::test::policy_lifecycle_controls();
    Launch launch;launch.simulation=true;NativeApp app(launch,declarations);Fl::check();
    auto* window=application_window();require(window,"Policy lifecycle fixture has no native window");
    const auto child=[&](std::size_t index,auto* type) {
        using Widget=std::remove_pointer_t<decltype(type)>;
        auto* heading=find_label(*window,declarations[index].label);require(heading,"Policy lifecycle heading is missing");
        for(int i=0;i<heading->parent()->children();++i)if(auto* widget=dynamic_cast<Widget*>(heading->parent()->child(i)))return widget;
        return static_cast<Widget*>(nullptr);
    };
    auto* input=child(0,static_cast<NativeInput*>(nullptr));auto* editor=child(1,static_cast<NativeEditor*>(nullptr));
    auto* records=child(2,static_cast<NativeRecords*>(nullptr));
    auto* gestures=dynamic_cast<NativeControlGroup*>(find_label(*window,declarations[3].label)->parent());
    require(input&&editor&&records&&gestures,"Policy lifecycle fixture lost a native primitive");
    std::vector<ui::Command> commands;gestures->dispatch=[&](ui::Command command){commands.push_back(command);};
    unsigned activated=0;records->activated=[&](const std::string&){++activated;};
    const auto button=Fl::e_keysym,x=Fl::e_x,y=Fl::e_y,dy=Fl::e_dy;
    for(unsigned stage=0;stage<3;++stage) {
        datapump::gui::test::policy_lifecycle_stage(declarations,stage);
        const auto until=Clock::now()+std::chrono::milliseconds(130);while(Clock::now()<until)Fl::wait(.005);
        const bool active=stage==1;
        require(input==child(0,static_cast<NativeInput*>(nullptr))&&editor==child(1,static_cast<NativeEditor*>(nullptr))&&
            records==child(2,static_cast<NativeRecords*>(nullptr)),"Policy update replaced an existing native control");
        input->apply("");editor->apply("");
        require(input->paste("12345")==active&&editor->paste("12345")==active,
            "Retained native text controls ignored updated shared byte limits");
        require(input->submit(false,false)==active&&editor->submit(false,false)==active,
            "Retained native editor ignored adding or removing shared submit policy");
        require(std::string_view(input->tooltip())==declarations[0].help&&std::string_view(gestures->child(0)->tooltip())==declarations[3].help,
            "Retained native control ignored changed shared help");
        records->apply(datapump::gui::test::extension_records());
        auto* row=record_widget(*records,"Original");require(row&&row->h()==declarations[2].list_row_height,
            "Retained native list ignored changed shared row height");
        if(active)require(records->yposition()>0,"Retained native list ignored newly enabled tail following");
        activated=0;Fl::e_keysym=' ';records->handle(FL_KEYDOWN);
        require(activated==static_cast<unsigned>(active),"Retained native list ignored updated activation-on-selection");
        commands.clear();Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;Fl::e_x=gestures->x()+8;Fl::e_y=gestures->y()+8;
        gestures->handle(FL_PUSH);Fl::e_dy=-1;gestures->handle(FL_MOUSEWHEEL);
        require(commands==(active?std::vector<ui::Command>{declarations[3].click,declarations[3].wheel_up}:std::vector<ui::Command>{}),
            "Retained native control ignored adding or removing shared gestures");
    }
    Fl::e_keysym=button;Fl::e_x=x;Fl::e_y=y;Fl::e_dy=dy;
    for(bool readonly:{true,false}) {
        datapump::gui::test::read_only_stage(declarations,readonly);
        const auto until=Clock::now()+std::chrono::milliseconds(130);while(Clock::now()<until)Fl::wait(.005);
        input->apply("");editor->apply("");
        require(input->active_r()&&editor->active_r()&&bool(input->readonly())==readonly&&editor->read_only==readonly,
            "Read-only editors must retain native selection/focus without disabling the widget");
        require(input->paste("a")==!readonly&&editor->paste("a")==!readonly,
            "Retained native text controls ignored adding/removing read-only policy");
    }
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
void layout_lifecycle() {
    auto declarations=datapump::gui::test::layout_lifecycle_controls();
    Launch launch;launch.simulation=true;NativeApp app(launch,declarations);Fl::check();
    // Exercise the same event-order hazard as a tooltip becoming first on
    // Windows. The retained controls still belong to the application's window.
    Fl_Double_Window unrelated(120,80,"Adapter window identity regression");unrelated.end();unrelated.show();Fl::check();
    Fl::first_window(&unrelated);
    require(Fl::first_window()==&unrelated,"Window identity fixture did not establish another first window");
    auto* window=application_window();require(window,"Layout lifecycle fixture has no native window");
    unrelated.hide();
    // Reproduce the constrained Windows runner client area on every host.
    // The fixture has only two custom controls, so it need not require the
    // production console's minimum height for its bottom plot row.
    window->size_range(1,1);window->size(1028,749);Fl::check();
    NativeInput* editor=nullptr;NativeBitmap* bitmap=nullptr;
    const std::function<void(Fl_Group&)> locate=[&](Fl_Group& parent) {
        for(int i=0;i<parent.children();++i) {
            if(auto* input=dynamic_cast<NativeInput*>(parent.child(i));input&&input->visible_r())editor=input;
            if(auto* image=dynamic_cast<NativeBitmap*>(parent.child(i));image&&image->visible_r())bitmap=image;
            if(auto* group=dynamic_cast<Fl_Group*>(parent.child(i)))locate(*group);
        }
    };
    locate(*window);
    if(!editor||!bitmap)throw std::runtime_error("Layout lifecycle fixture lost native controls: editor="+
        std::to_string(editor!=nullptr)+" bitmap="+std::to_string(bitmap!=nullptr)+
        " window_visible="+std::to_string(window->visible())+" page="+
        std::to_string(static_cast<int>(app.application.page()))+" width="+std::to_string(window->w())+
        " height="+std::to_string(window->h()));
    auto* heading=editor->parent()->child(0);auto* bitmap_heading=bitmap->parent()->child(0);
    const auto rect=[](Fl_Widget* widget){return ui::Rect{widget->x(),widget->y(),widget->w(),widget->h()};};
    for(unsigned stage=0;stage<3;++stage) {
        datapump::gui::test::layout_lifecycle_stage(declarations,stage);
        const auto until=Clock::now()+std::chrono::milliseconds(130);while(Clock::now()<until)Fl::wait(.005);
        const auto text=app.application.control_layout(declarations[0],window->w(),window->h(),declarations);
        const auto image=app.application.control_layout(declarations[1],window->w(),window->h(),declarations);
        require(heading->visible()==text.has_label&&bitmap_heading->visible()==image.has_label,
            "Native layout failed to add or remove a shared heading after construction");
        require(rect(editor->parent())==text.frame&&rect(editor)==text.widget&&rect(bitmap->parent())==image.frame&&rect(bitmap)==image.widget,
            "Native controls retained stale shared control geometry");
        require(editor->textsize()==declarations[0].font_size&&heading->labelsize()==declarations[0].font_size,
            "Native controls retained stale shared typography");
        require(bitmap->parent()->box()==(image.border?FL_DOWN_BOX:FL_NO_BOX),"Native bitmap retained a stale shared border");
    }
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
void document_geometry(Fl_Group& parent) {
    for(int i=0;i<parent.children();++i) {
        auto* child=parent.child(i);
        if(auto* document=dynamic_cast<FltkDocumentView*>(child)) {
            auto* frame=document->parent();auto* scroll=dynamic_cast<Fl_Scroll*>(frame->parent());require(scroll,"Document has no native scroll frame");
            require(frame->x()==scroll->x()-scroll->xposition()&&frame->y()==scroll->y()-scroll->yposition(),"Document frame lost its scroll origin");
            require(document->x()==frame->x()+ui::document_side_padding&&document->y()==frame->y()+ui::document_top_padding,
                    "Native scroll cache removed shared document margins");
            require(frame->h()==document->h()+ui::document_top_padding+ui::document_bottom_padding,"Document frame lost its bottom margin");
        } else if(auto* group=dynamic_cast<Fl_Group*>(child))document_geometry(*group);
    }
}
void popup_polling_and_document_layout() {
    Launch launch;launch.simulation=true;NativeApp app(launch);auto* window=application_window();require(window,"Popup polling fixture has no native window");
    app.application.toggle(ui::Field::developer_mode,true);
    for(const auto& size:{std::pair{ui::default_width,ui::default_height},std::pair{ui::min_width,ui::min_height}}) {
        window->size(size.first,size.second);
        for(const auto& page:ui::pages())if(page.document) {
            auto* button=find_button(*window,page.title);require(button,"Shared document tab is missing");button->do_callback();
            const auto until=Clock::now()+std::chrono::milliseconds(130);while(Clock::now()<until)Fl::wait(.005);
            document_geometry(*window);
        }
    }
    window->begin();auto* menu=new NativeMenuButton(20,20,100,27,"Polling menu");
    populate(*menu,{{"first","First"},{"second","Second"}});window->end();
    struct Probe {NativeApp& app;std::uint64_t before,after=0;bool grabbed=false;int width=0;};
    Probe probe{app,app.application.poll_count()};
    Fl::add_timeout(.6,[](void* context) {
        auto& value=*static_cast<Probe*>(context);value.after=value.app.application.poll_count();
        if(auto* popup=Fl::grab()) {
            value.grabbed=true;value.width=popup->w();const auto key=Fl::e_keysym;Fl::e_keysym=FL_Escape;popup->handle(FL_KEYDOWN);Fl::e_keysym=key;
        }
    },&probe);
    menu->popup();
    require(probe.grabbed&&probe.after>probe.before,"Opening a native popup paused the shared application poll loop");
    require(probe.width>=ui::popup_min_width,"Native menu did not consume the shared popup minimum width");
    window->begin();auto* choice=new NativeChoice;choice->resize(20,20,50,27);populate(*choice,{{"a","A"},{"b","B"}});choice->value(0);window->end();
    probe.grabbed=false;probe.width=0;
    Fl::add_timeout(.02,[](void* context) {
        auto& value=*static_cast<Probe*>(context);
        if(auto* popup=Fl::grab()) {
            value.grabbed=true;value.width=popup->w();const auto key=Fl::e_keysym;Fl::e_keysym=FL_Escape;popup->handle(FL_KEYDOWN);Fl::e_keysym=key;
        }
    },&probe);
    choice->popup();require(probe.grabbed&&probe.width>=ui::popup_min_width,"Native choice did not consume the shared popup minimum width");
    window->remove(choice);delete choice;window->remove(menu);delete menu;
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}
class PasteProbe : public Fl_Widget {
public:
    PasteProbe():Fl_Widget(0,0,1,1) {}
    std::optional<std::string> text;
    int handle(int event) override {
        if(event==FL_PASTE) {text=std::string(Fl::event_text(),static_cast<std::size_t>(Fl::event_length()));return 1;}
        return Fl_Widget::handle(event);
    }
    void draw() override {}
};
void matrix_bits_labels() {
    Launch launch;launch.simulation=true;NativeApp app(launch);Fl::check();
    auto* window=application_window();require(window,"Matrix label fixture has no native window");
    const auto& controls=ui::console_screen();
    for(const auto& size:{std::pair{ui::min_width,ui::matrix_min_height},std::pair{1536,1048}})
    for(const auto& draft:std::array<std::string,5>{"","010","0010","01010",std::string(207,'0')+"1"}) {
        window->size(size.first,size.second);app.application.edit(ui::Field::matrix_message_bits,draft);
        const auto until=Clock::now()+std::chrono::milliseconds(140);while(Clock::now()<until)Fl::wait(.005);
        for(const auto& c:controls)if(c.page==ui::Page::console&&c.field==ui::Field::matrix_message_bits) {
            const auto value=app.application.control(c).label;
            const auto geometry=app.application.control_layout(c,window->w(),window->h());
            auto* label=find_label(*window,value,true);require(label,"Matrix bits label did not update with its exact draft");
            fl_font(label->labelfont(),label->labelsize());int width=0,line_height=0;fl_measure(value.c_str(),width,line_height,0);
            int dx=0,dy=0,ink_width=0,ink_height=0;fl_text_extents(value.c_str(),dx,dy,ink_width,ink_height);
            // FLTK vertically centers the line advance, then draws glyphs at
            // baseline minus descent. Ink can fit even when line advance is
            // one pixel taller than the single-line label allocation.
            const int ink_top=(geometry.label.h-line_height)/2+line_height-fl_descent()+dy;
            if(width>geometry.label.w||dx<0||dx+ink_width>geometry.label.w||ink_top<0||ink_top+ink_height>geometry.label.h)
                throw std::runtime_error("Matrix bits label clips in the compact Console: "+value+
                    " ink "+std::to_string(ink_width)+"x"+std::to_string(ink_height)+" at "+std::to_string(dx)+","+std::to_string(ink_top)+
                    " in "+std::to_string(geometry.label.w)+"x"+std::to_string(geometry.label.h));
        }
    }
    app.application.close();while(!app.application.finished())Fl::wait(.005);
}

void clipboard_shortcut(Fl_Widget& receiver,int key,int state) {
    const auto previous_key=Fl::e_keysym,previous_state=Fl::e_state,previous_length=Fl::e_length;
    auto* previous_text=Fl::e_text;char text[]{static_cast<char>(key&31),0};
    Fl::e_keysym=key;Fl::e_state=state;Fl::e_text=text;Fl::e_length=1;
    auto* window=dynamic_cast<Fl_Window*>(&receiver);
    const auto handled=window?Fl::handle(FL_KEYDOWN,window):receiver.handle(FL_KEYDOWN);
    Fl::e_keysym=previous_key;Fl::e_state=previous_state;Fl::e_text=previous_text;Fl::e_length=previous_length;
    require(handled!=0,"Native editor ignored a clipboard shortcut");
}
void check_system_clipboard(const std::string& value) {
    Fl::check();
#ifdef __linux__
    auto* display=XOpenDisplay(nullptr);require(display,"Clipboard test requires an X11 display");
    const auto window=XCreateSimpleWindow(display,DefaultRootWindow(display),0,0,1,1,0,0,0);
    const auto selection=XInternAtom(display,"CLIPBOARD",False),utf8=XInternAtom(display,"UTF8_STRING",False);
    const auto property=XInternAtom(display,"DATAPUMP_FLTK_CLIPBOARD_TEST",False);
    XConvertSelection(display,selection,utf8,property,window,CurrentTime);XFlush(display);
    bool received=false;auto deadline=Clock::now()+std::chrono::seconds(3);
    while(!received&&Clock::now()<deadline) {
        Fl::wait(.005);
        while(XPending(display)) {
            XEvent event;XNextEvent(display,&event);if(event.type!=SelectionNotify)continue;
            require(event.xselection.property!=None,"FLTK refused an external UTF-8 clipboard reader");
            Atom actual;int format=0;unsigned long count=0,remaining=0;unsigned char* bytes=nullptr;
            XGetWindowProperty(display,window,property,0,65536,True,AnyPropertyType,&actual,&format,&count,&remaining,&bytes);
            const std::string result(reinterpret_cast<char*>(bytes),count);XFree(bytes);
            require(actual==utf8&&format==8&&remaining==0&&result==value,"External clipboard read changed UTF-8 bytes");received=true;
        }
    }
    require(received,"External clipboard read timed out");
    XDestroyWindow(display,window);XCloseDisplay(display);
#else
    PasteProbe probe;Fl::paste(probe,1);const auto deadline=Clock::now()+std::chrono::seconds(3);
    while(!probe.text&&Clock::now()<deadline)Fl::wait(.005);
    require(probe.text&&*probe.text==value,"Native clipboard round trip changed UTF-8 bytes");
#endif
}
void matrix_received_copy() {
    using F=ui::Field;
    using C=ui::Command;
    Launch launch;launch.simulation=true;launch.simulation_only=true;
    NativeApp app(launch);auto& model=app.application;
    auto* window=application_window();require(window,"Missing Matrix clipboard fixture window");
    window->wait_for_expose();
    model.select(F::fast_mode,"matrix");
    model.select_page(ui::Page::console);
    model.toggle(F::developer_mode,true);
    model.select(F::matrix_compute,"cpu");
    model.edit(F::matrix_link_command,
        "--tx-power 40W --path-loss-db 154 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator off --rf-oscillator baseband-clock --spread-preset none --waveform auto --shift 0");
    model.activate(C::matrix_load_link_command);
    model.edit(F::matrix_message_text,"t");
    model.activate(C::matrix_use_text_draft);
    model.activate(C::matrix_run_operation);
    Fl_Group* row=nullptr;
    const auto deadline=Clock::now()+std::chrono::seconds(20);
    while(!row&&Clock::now()<deadline) {
        Fl::wait(.01);
        const auto& records=model.field(F::matrix_signals).records;
        if(!records.empty()&&records.front().activatable)
            row=record_widget(*window,records.front().cells.back().text);
    }
    require(row&&row->visible_r(),"Missing native completed Matrix message row");
    Fl::copy("before",6,1);
    const auto key=Fl::e_keysym,state=Fl::e_state,x=Fl::e_x,y=Fl::e_y;
    for(int press=0;press<2;++press) {
        Fl::e_x=row->x()+row->w()/2;Fl::e_y=row->y()+row->h()/2;
        Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;
        Fl::e_state=FL_BUTTON1;Fl::handle(FL_PUSH,window);
        Fl::e_state=0;Fl::handle(FL_RELEASE,window);
        const auto until=Clock::now()+std::chrono::milliseconds(100);
        while(Clock::now()<until)Fl::wait(.005);
        check_system_clipboard(press?"t":"before");
    }
    Fl::e_keysym=key;Fl::e_state=state;Fl::e_x=x;Fl::e_y=y;
}
void legacy_correction_copy() {
    using F=ui::Field;
    Launch launch;launch.simulation=true;NativeApp app(launch);
    app.application.select(F::fast_mode,"legacy");
    app.application.edit(F::legacy_device,"");
    app.application.select_page(ui::Page::legacy_map);
    // Supply formatted records at the shared presentation boundary, without a radio.
    auto& times=const_cast<ui::FieldState&>(app.application.field(F::legacy_time_choices));
    auto& frequencies=const_cast<ui::FieldState&>(app.application.field(F::legacy_frequency_choices));
    times.records={{"1",{{"[x] WWV · 1 s  -40.309 ms · lag 125 ms"},{"00:47:44.123 · 2500000 Hz · nearest cycle"}}},
                   {"2",{{"[ ] WWV · +12.000 ms"},{"00:51:00 · 5000000 Hz"}}},
                   {"3",{{"[x] WWV · -39.900 ms"},{"00:53:00 · 10000000 Hz"}}},
                   {"4",{{"[x] WWV · -39.877 ms"},{"00:55:00 · 15000000 Hz"}}}};
    frequencies.records={{"1",{{"[ ] 60000 Hz · 60 s USB"},{"+0.0155 Hz · unverified"}}},
                         {"2",{{"[x] 2500000 Hz · 45 s USB"},{"+0.2050 Hz · 1307 km"}}},
                         {"3",{{"[x] 5000000 Hz · 30 s USB"},{"+0.4050 Hz · 1307 km"}}},
                         {"4",{{"[x] 10000000 Hz · 25 s USB"},{"+0.8050 Hz · 1307 km"}}}};
    // Match the two-line record format used by both live checklists.
    for(auto* list:{&times,&frequencies})for(auto& row:list->records) {
        auto& cells=row.cells;
        cells[0]={cells[0].text,5,0,-5,17,12,cells[0].text.starts_with("[x]")?ui::TextTone::positive:ui::TextTone::normal};
        cells[1]={cells[1].text,5,17,-5,16,11,ui::TextTone::muted};
    }
    auto* window=application_window();require(window,"Missing Legacy correction fixture window");
    window->wait_for_expose();
    const auto refresh=[] {
        const auto until=Clock::now()+std::chrono::milliseconds(150);
        while(Clock::now()<until)Fl::wait(.005);
    };
    refresh();
    const auto click_button=[&](const char* label) {
        auto* button=find_button(*window,label,true);
        require(button&&button->active_r(),"Missing or disabled correction action");
        const auto key=Fl::e_keysym,state=Fl::e_state,x=Fl::e_x,y=Fl::e_y;
        Fl::e_x=button->x()+button->w()/2;Fl::e_y=button->y()+button->h()/2;
        Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;
        Fl::e_state=FL_BUTTON1;Fl::handle(FL_PUSH,window);
        Fl::e_state=0;Fl::handle(FL_RELEASE,window);
        Fl::e_keysym=key;Fl::e_state=state;Fl::e_x=x;Fl::e_y=y;
        refresh();
    };
    const auto copy_list=[&](const char* label,const ui::FieldState& list) {
        std::string expected;
        for(const auto& row:list.records) {
            if(!expected.empty())expected+='\n';
            expected+=row.cells.at(0).text+"\n"+row.cells.at(1).text;
        }
        Fl::copy("before",6,1);
        click_button(label);
        check_system_clipboard(expected);
        require(!app.application.field(F::legacy_correction_text).checked&&list.visible&&
                expected.find("[ ]")!=std::string::npos&&expected.find("[x]")!=std::string::npos,
                "One-click copy must include unchecked and offscreen rows and leave the list live");
    };
    const auto capture_panel=[&](const char* name) {
        if(!std::getenv("DATAPUMP_FAST_LAYOUT_CAPTURE_DIR"))return;
        for(const auto& [width,height]:{std::pair{880,636},std::pair{1920,1080},std::pair{1040,796}}) {
            window->size(width,height);refresh();
            capture_fast_layout(*window,name);
        }
    };
    capture_panel("legacy-world-reports");
    const auto& controls=ui::console_screen();
    const auto world=std::ranges::find(controls,ui::Bitmap::legacy_map,&ui::Control::bitmap);
    require(world!=controls.end(),"Missing World map");
    const auto plain=app.application.bitmap(*world);
    click_button("Satellite FT4");
    const auto preview=app.application.bitmap(*world);
    require(preview.revision>plain.revision&&preview.caption.find("FT4")!=std::string::npos&&
            app.application.field(F::legacy_ft_satellites).checked&&
            app.application.field(F::legacy_rig).selected=="manual",
            "Satellite FT4 did not preview the scan from Manual control");
    capture_panel("legacy-world-satellites");
    click_button("Satellite FT4");
    const auto restored=app.application.bitmap(*world);
    require(restored.revision>preview.revision&&restored.caption==plain.caption&&
            !app.application.field(F::legacy_ft_satellites).checked,
            "Disabling Satellite FT4 did not restore the report map");
    click_button("GNSS");
    require(!app.application.field(F::legacy_gnss_write).checked&&
            !app.application.enabled(ui::Command::legacy_gnss_apply)&&
            app.application.field(F::legacy_gnss_status).text.find("No receiver position")!=std::string::npos,
            "Empty community GNSS panel acquired a position or enabled the file");
    capture_panel("legacy-world-gnss");
    click_button("Time");
    capture_panel("legacy-world-time");
    copy_list("Copy time list",times);
    click_button("Frequency");
    capture_panel("legacy-world-frequency");
    copy_list("Copy frequencies",frequencies);
    click_button("Time");
    click_button("Select text");
    require(app.application.field(F::legacy_correction_text).checked,"Select text did not switch to copyable rows");
    for(auto field:{F::legacy_time_snapshot,F::legacy_frequency_snapshot}) {
        if(field==F::legacy_frequency_snapshot)click_button("Frequency");
        const auto& controls=ui::console_screen();
        const auto other=field==F::legacy_time_snapshot?F::legacy_frequency_snapshot:F::legacy_time_snapshot;
        const auto inactive=std::ranges::find(controls,other,&ui::Control::field);
        require(inactive!=controls.end()&&!app.application.control(*inactive).visible,
                "Inactive correction snapshot must stay hidden");
        const auto control=std::ranges::find(controls,field,&ui::Control::field);
        require(control!=controls.end(),"Missing correction snapshot declaration");
        auto* heading=find_label(*window,app.application.control(*control).label,true);
        require(heading,"Snapshot heading did not replace the live checklist");
        auto* group=heading->parent();
        NativeEditor* editor=nullptr;
        for(int i=0;i<group->children();++i)
            if(auto* child=dynamic_cast<NativeEditor*>(group->child(i)))editor=child;
        const auto expected=app.application.field(field).text;
        require(editor&&editor->visible_r()&&editor->active_r()&&editor->read_only&&
                expected.find('\n')!=std::string::npos&&buffer_text(*editor->buffer())==expected,
                "Legacy correction list is not a selectable multiline display");
        const int end=static_cast<int>(expected.find('\n'))+6;
        const auto key=Fl::e_keysym,state=Fl::e_state,x=Fl::e_x,y=Fl::e_y;
        const auto clicks=Fl::event_clicks(),click=Fl::event_is_click();
        auto pointer=[&](int event,int pos) {
            int left=0,top=0;
            require(editor->position_to_xy(pos,&left,&top),"Expected correction text was not visible");
            Fl::e_x=left+1;Fl::e_y=top+2;Fl::e_keysym=FL_Button+FL_LEFT_MOUSE;
            Fl::e_state=event==FL_RELEASE?0:FL_BUTTON1;Fl::event_clicks(0);Fl::event_is_click(0);
            Fl::handle(event,window);
        };
        pointer(FL_PUSH,4);pointer(FL_DRAG,end);pointer(FL_RELEASE,end);
        Fl::e_keysym=key;Fl::e_state=state;Fl::e_x=x;Fl::e_y=y;
        Fl::event_clicks(clicks);Fl::event_is_click(click);
        refresh();
        require(Fl::focus()==editor,"Selecting correction text did not focus the read-only editor");
        clipboard_shortcut(*window,'c',FL_CTRL);check_system_clipboard(expected.substr(4,end-4));
        editor->scroll(4,0);
        clipboard_shortcut(*window,'a',FL_CTRL);clipboard_shortcut(*window,'c',FL_CTRL);check_system_clipboard(expected);
        require(!editor->paste("replace")&&buffer_text(*editor->buffer())==expected,
                "Read-only correction snapshot accepted a clipboard edit");
    }
    click_button("FT time");
    require(!app.application.field(F::legacy_correction_text).checked&&times.records.empty()&&
            frequencies.records.empty(),"FT review inherited a broadcast clock snapshot");
    capture_panel("legacy-world-ft-time");
    click_button("FT frequency");
    capture_panel("legacy-world-ft-frequency");
    require(find_button(*window,"Scan FT8/FT4",true)&&find_button(*window,"Satellite FT4",true),
            "FT scan controls were not visible on the world map");
}
void clipboard_shortcuts() {
    Fl_Double_Window host(600,220,"Native editor clipboard shortcuts");
    auto* source=new NativeEditor;source->resize(10,10,580,90);
    auto* target=new NativeEditor;target->resize(10,110,580,90);
    host.end();host.show();Fl::check();
    unsigned changes=0,errors=0;
    target->changed=[&](std::string){++changes;};target->error=[&](std::string){++errors;};
    source->apply("01000001 01000010");source->buffer()->select(0,8);source->insert_position(8);source->take_focus();
    source->read_only=true;
    clipboard_shortcut(*source,'c',FL_CTRL);
    target->apply("00000000 11111111");target->buffer()->select(9,17);target->insert_position(17);target->take_focus();
    clipboard_shortcut(*target,'v',FL_CTRL);
    auto deadline=Clock::now()+std::chrono::seconds(3);
    while(changes==0&&Clock::now()<deadline)Fl::wait(.005);
    require(buffer_text(*target->buffer())=="00000000 01000001"&&changes==1&&errors==0,
        "Ctrl+C / Ctrl+V did not replace selected binary text in one atomic edit");
    int start=0,end=0;
    require(buffer_text(*source->buffer())=="01000001 01000010"&&source->buffer()->selection_position(&start,&end)&&start==0&&end==8,
        "Ctrl+C changed source binary text or selection");
    source->apply("111111111");source->buffer()->select(0,9);source->insert_position(9);source->take_focus();clipboard_shortcut(*source,'c',FL_CTRL);
    target->byte_limit=17;target->buffer()->select(0,8);target->insert_position(8);target->take_focus();
    for(const auto [key,state]:std::array<std::pair<int,int>,2>{{{'v',FL_CTRL},{FL_Insert,FL_SHIFT}}}) {
        const auto previous_errors=errors;clipboard_shortcut(*target,key,state);deadline=Clock::now()+std::chrono::seconds(3);
        while(errors==previous_errors&&Clock::now()<deadline)Fl::wait(.005);
        require(buffer_text(*target->buffer())=="00000000 01000001"&&changes==1&&errors==previous_errors+1&&
            target->insert_position()==8&&target->buffer()->selection_position(&start,&end)&&start==0&&end==8,
            "Rejected keyboard paste deleted selected binary text or emitted an edit");
    }
    const std::string message="caf\xc3\xa9\n\xf0\x9f\x8c\x8d";
    source->apply(message);source->buffer()->select(0,static_cast<int>(message.size()));source->take_focus();clipboard_shortcut(*source,'c',FL_CTRL);
    target->byte_limit=64;target->buffer()->select(0,target->buffer()->length());target->take_focus();clipboard_shortcut(*target,'v',FL_CTRL);
    deadline=Clock::now()+std::chrono::seconds(3);while(changes==1&&Clock::now()<deadline)Fl::wait(.005);
    require(buffer_text(*target->buffer())==message&&changes==2,"Keyboard clipboard round trip changed multiline UTF-8 text or emitted multiple edits");
}
void clipboard() {
    Fl_Double_Window host(260,100,"Native clipboard regression");host.end();host.show();Fl::check();
    const std::string value="Native clipboard caf\xc3\xa9 \xf0\x9f\x8c\x8d\nsecond line";
    NativeServices services;bool completed=false;
    services.complete=[&](ui::ServiceResult result){require(result.id==77&&!result.cancelled&&result.error.empty(),"Native clipboard service failed");completed=true;};
    services.enqueue({{77,ui::ServiceKind::clipboard,"Copy",value}});services.poll();
    require(completed,"Clipboard service did not complete");
    check_system_clipboard(value);
#ifdef __linux__
    auto* display=XOpenDisplay(nullptr);require(display,"Clipboard test requires an X11 display");
    const auto window=XCreateSimpleWindow(display,DefaultRootWindow(display),0,0,1,1,0,0,0);
    const auto selection=XInternAtom(display,"CLIPBOARD",False),utf8=XInternAtom(display,"UTF8_STRING",False);
    const auto targets=XInternAtom(display,"TARGETS",False);
    // Reverse ownership: exercise FLTK's native paste against a separate X11
    // client rather than its fast path for a locally owned selection.
    XSetSelectionOwner(display,selection,window,CurrentTime);XSync(display,False);Fl::check();
    PasteProbe probe;Fl::paste(probe,1);const auto deadline=Clock::now()+std::chrono::seconds(3);
    while(!probe.text&&Clock::now()<deadline) {
        while(XPending(display)) {
            XEvent event;XNextEvent(display,&event);if(event.type!=SelectionRequest)continue;
            const auto& request=event.xselectionrequest;const Atom response_property=request.property==None?request.target:request.property;
            XEvent reply{};reply.xselection={SelectionNotify,0,True,display,request.requestor,request.selection,request.target,None,request.time};
            if(request.target==targets) {
                const std::array<Atom,2> available{targets,utf8};
                XChangeProperty(display,request.requestor,response_property,XA_ATOM,32,PropModeReplace,reinterpret_cast<const unsigned char*>(available.data()),static_cast<int>(available.size()));reply.xselection.property=response_property;
            } else if(request.target==utf8||request.target==XA_STRING) {
                XChangeProperty(display,request.requestor,response_property,request.target,8,PropModeReplace,reinterpret_cast<const unsigned char*>(value.data()),static_cast<int>(value.size()));reply.xselection.property=response_property;
            }
            XSendEvent(display,request.requestor,False,0,&reply);XFlush(display);
        }
        Fl::wait(.005);
    }
    require(probe.text&&*probe.text==value,"FLTK paste from external clipboard changed UTF-8 bytes or timed out");
    XDestroyWindow(display,window);XCloseDisplay(display);
#endif
}
}
void inspect_acoustic_expected(Application& application,fast::Channel channel,std::string_view spread_id) {
    using F=ui::Field;using C=ui::Command;
    const auto tested_snr=fast::default_expected_snr(channel);
    const auto tested_id=std::to_string(static_cast<int>(tested_snr));
    struct ExpectedRow {std::string_view id;double snr;unsigned extra_loss;};
    const std::array rows{
        ExpectedRow{"manual",0.,0},ExpectedRow{tested_id,tested_snr,0},
        ExpectedRow{"generous-baseline",tested_snr,0},
        ExpectedRow{"generous:20",20.,0},ExpectedRow{"generous:10",10.,20},ExpectedRow{"generous:0",0.,40},
        ExpectedRow{"generous:-10",-10.,40},ExpectedRow{"generous:-20",-20.,40},ExpectedRow{"generous:-30",-30.,40}};
    const auto& expected=application.field(F::fast_expected_snr);
    require(expected.options.size()==rows.size(),"Acoustic Expected menu has an unexpected number of entries");
    const auto spread=tuning::parse_fast_spread_preset(spread_id);
    const auto baseband=tuning::parse_oscillator_preset(application.field(F::fast_sim_baseband_oscillator).selected);
    const auto shift=tuning::parse_oscillator_preset(application.field(F::fast_sim_shift_oscillator).selected);
    fast::SimulationSettings effects;
    effects.baseband_ppm=baseband.clock_error_ppm;
    effects.baseband_phase_rad_sqrt_s=baseband.phase_noise_degrees_per_sqrt_second*std::numbers::pi/180.;
    effects.shift_ppm=shift.clock_error_ppm;
    effects.shift_phase_rad_sqrt_s=shift.phase_noise_degrees_per_sqrt_second*std::numbers::pi/180.;
    effects.delay_ms=spread.delay_ms;effects.doppler_hz=spread.doppler_hz;
    const auto assumptions=fast::channel_assumptions(effects);
    for(std::size_t i=0;i<rows.size();++i) {
        application.select(F::fast_expected_snr,tested_id);
        const bool tested_ready=expected.selected==tested_id&&application.enabled(C::fast_transmit);
        const auto& row=rows[i];
        const auto option=expected.options[i];
        require(option.id==row.id,"Unexpected acoustic Expected entry or order");
        const bool manual=row.id=="manual";
        if(!manual||tested_ready)application.select(F::fast_expected_snr,option.id);
        const bool admitted=(!manual||tested_ready)&&expected.selected==row.id&&application.enabled(C::fast_transmit);
        std::cout<<"expected_matrix spread="<<spread_id<<" id="<<row.id<<" label="<<std::quoted(option.label)
                 <<" admitted="<<admitted<<" selected="<<expected.selected;
        if(admitted) {
            const std::string_view detail=application.field(F::fast_detail).text;
            std::cout<<" waveform="<<std::quoted(detail.substr(0,detail.find('\n')))
                     <<" estimate="<<std::quoted(application.field(F::fast_diagnostics).text)<<'\n';
            require(option.enabled,"A disabled acoustic Expected option was admitted");
            if(manual)
                require(detail.find("Expected SNR unspecified")!=std::string_view::npos,
                    "Manual did not clear the Tested SNR assumption");
        } else {
            require(!option.enabled||((manual||row.id==tested_id)&&!tested_ready),
                "An enabled acoustic Expected option was not admitted");
            std::string reason;
            try {
                auto tested=fast::resolve_snr_preset(channel,tested_snr,assumptions);
                tested.profile.extended_training=fast::requires_extended_training(assumptions);
                if(!manual&&row.id!=tested_id)
                    (void)fast::resolve_generous_snr_preset(tested,row.snr,row.extra_loss,assumptions,
                        fast::OfdmPolicy::automatic,row.id=="generous-baseline");
            }
            catch(const Error& error) {reason=error.what();}
            std::cout<<" reason="<<std::quoted(reason)<<'\n';
            require(!reason.empty(),"Production resolver disagrees with the unavailable Expected entry");
        }
    }
}
void run_acoustic_live_suite(NativeApp& app,NativeWindow& window,unsigned timeout_seconds,bool first_only=false) {
    using F=ui::Field;using C=ui::Command;
    auto& application=app.application;
    const auto& profile_field=application.field(F::fast_profile);
    const auto profile=std::ranges::find(profile_field.options,profile_field.selected,&ui::Option::id);
    require(profile!=profile_field.options.end(),"Native acoustic suite has no selected channel profile");
    std::vector<std::string> case_titles;
    for(const auto& spread:application.field(F::fast_sim_spread).options)
        for(const auto& expected:application.field(F::fast_expected_snr).options)
            case_titles.push_back("Case "+std::to_string(case_titles.size()+1)+" · "+profile->label+
                " · "+spread.label+" · "+expected.label);
    application.select_page(ui::Page::fast_simulation);
    Fl_Button* button=nullptr;
    const auto startup_deadline=Clock::now()+std::chrono::seconds(8);
    while(!button&&!application.closing()&&Clock::now()<startup_deadline) {
        Fl::wait(.01);
        const auto command=first_only?C::fast_suite_spreads:C::fast_suite_expected;
        if(!application.enabled(command))continue;
        auto* candidate=find_button(window,application.command_label(command));
        if(candidate&&candidate->visible_r()&&candidate->active_r())button=candidate;
    }
    require(button,"Native acoustic all-spreads/all-Expected button did not become available");

    const auto log=[&]() -> const std::string& {return application.field(F::fast_suite_log).text;};
    const auto status=[&]() -> const std::string& {return application.field(F::fast_suite_status).text;};
    std::size_t printed=0;
    const auto flush_log=[&] {
        const std::string_view text=log();
        require(printed<=text.size(),"Native acoustic suite log was truncated during the run");
        if(printed<text.size()) {std::cout<<text.substr(printed)<<std::flush;printed=text.size();}
    };
    const auto ended=[&] {return status().starts_with("Suite finished")||status().starts_with("Suite cancelled")||
        status().starts_with("Suite stopped");};
    button->do_callback();
    require(log().find("Suite started")!=std::string::npos,"Native acoustic suite button did not start the run");
    const auto deadline=Clock::now()+std::chrono::seconds(timeout_seconds);
    const auto first_result=[&] {
        return log().find("\nCOMPLETE · ")!=std::string::npos||log().find("\nFAILED · ")!=std::string::npos;
    };
    while(!ended()&&!(first_only&&first_result())&&!application.closing()&&Clock::now()<deadline) {
        flush_log();
        Fl::wait(.02);
    }
    const bool completed=status().starts_with("Suite finished");
    const bool first_completed=first_result();
    const bool first_passed=log().find("\nCOMPLETE · ")!=std::string::npos;
    if(!ended()&&application.enabled(C::fast_cancel)) {
        application.activate(C::fast_cancel);
        const auto cancellation_deadline=Clock::now()+std::chrono::seconds(15);
        while(!ended()&&!application.closing()&&Clock::now()<cancellation_deadline) {
            flush_log();
            Fl::wait(.02);
        }
    }
    flush_log();
    application.close();
    const auto closing_deadline=Clock::now()+std::chrono::seconds(15);
    while(!application.finished()&&Clock::now()<closing_deadline)Fl::wait(.02);
    require(application.finished(),"Native acoustic suite did not release audio on close");
    require(app.run()==0,"Native acoustic suite application closed with an error");
    if(first_only) {
        require(first_completed,"Native acoustic first suite case did not finish within its wall limit");
        require(log().find(" · Waveform epoch: ")!=std::string::npos,
            "Native acoustic first suite case did not report its waveform epoch");
        require(first_passed,"Native acoustic first suite case did not pass; see retained capture and suite log");
        return;
    }
    require(completed,"Native acoustic suite did not finish within its wall limit or was cancelled");

    std::size_t cases=0,passed=0,failed=0,skipped=0;
    bool pending=false;
    std::istringstream lines(log());
    std::string line;
    while(std::getline(lines,line)) {
        if(line.starts_with("Case ")) {
            require(!pending&&cases<case_titles.size()&&line==case_titles[cases],
                "Native acoustic suite logged an unexpected channel, spread, or Expected case");
            ++cases;
            pending=true;
        } else if(line.starts_with("COMPLETE · ")||line.starts_with("FAILED · ")||line.starts_with("SKIPPED · ")) {
            require(pending,"Native acoustic suite logged an unexpected result");
            pending=false;
            if(line.starts_with("COMPLETE"))++passed;
            else if(line.starts_with("FAILED"))++failed;
            else ++skipped;
        }
    }
    require(!pending&&cases==case_titles.size()&&passed+failed+skipped==cases,
        "Native acoustic suite did not log an outcome for every spread and Expected combination");
    require(!failed&&passed>0,"Native acoustic suite did not pass every attempted case");
}
// Explicit opt-in physical cable check. Never part of unattended CTest: this
// exercises native callbacks, the shared Application and the real audio route.
enum class NoiseCheck { off, public_zero, authenticated, unkeyed };
void fast_live_loopback(std::string_view scenario="acoustic-short",std::string_view gain="30",
                        std::string_view requested_expected={},bool inspect_expected=false,
                        std::string_view requested_spread={},unsigned timeout_seconds=0,bool suite=false,
                        bool suite_first_only=false,std::size_t wire_file_size=0,NoiseCheck noise_check=NoiseCheck::off) {
    using F=ui::Field;using C=ui::Command;
    auto& report=suite?std::cerr:std::cout;
    const bool acoustic_worst=scenario=="acoustic-short-worst";
    const bool aurora_worst=scenario=="acoustic-short-aurora-worst";
    const bool worst_spread=acoustic_worst||aurora_worst;
    const bool matrix_case=!requested_spread.empty();
    const bool wire_scenario=scenario=="wire-clean";
    const bool wire_expected=wire_scenario&&!requested_expected.empty();
    const bool bulk_tape_time=scenario=="acoustic-bulk-tape-time";
    const bool bulk_scenario=scenario=="acoustic-bulk-auto"||bulk_tape_time;
    const bool auto_acoustic_scenario=scenario=="acoustic-short-auto"||bulk_scenario||worst_spread||matrix_case;
    require(requested_expected.empty()||worst_spread||matrix_case||wire_scenario,
        "An Expected choice requires an automatic channel scenario");
    require(!wire_file_size||wire_expected,"A generated wire attachment requires an explicit Expected choice");
    const auto temporary=std::filesystem::temp_directory_path()/
        ("datapump-fast-browser-"+std::to_string(Clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(temporary);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code e;std::filesystem::remove_all(path,e);}} cleanup{temporary};
    Launch launch;launch.simulation=inspect_expected;
    NativeApp app(launch);auto* window=application_window();
    require(window,"Physical Fast check has no native window");
    if(noise_check!=NoiseCheck::off) {
        window->size(ui::min_width,ui::fast_min_height);
        Fl::check();
    }
    auto& application=app.application;
    application.enable_service_completions(true);
    application.select(F::fast_mode,"fast");
    const auto wait=[&](auto predicate,std::chrono::seconds timeout,const char* failure) {
        const auto deadline=Clock::now()+timeout;
        while(!predicate()) {
            if(Clock::now()>=deadline)throw std::runtime_error(std::string(failure)+": "+application.field(F::fast_status).text);
            Fl::wait(.01);
        }
    };
    const auto& controls=fast_ui::screen();
    const auto& waterfall=*std::find_if(controls.begin(),controls.end(),[](const auto& c){return c.bitmap==ui::Bitmap::fast_waterfall;});
    const auto& signals=*std::find_if(controls.begin(),controls.end(),[](const auto& c){return c.field==F::fast_history;});
    const auto monitor=[&](const char* stage) {
        wait([&]{
            return application.bitmap(waterfall).title=="Live RX waterfall"&&
                (!auto_acoustic_scenario||application.field(F::fast_status).text.find("Listening for Fast modem training")!=std::string::npos);
        },std::chrono::seconds(8),"Capture did not become live");
        const auto revision=application.bitmap(waterfall).revision;
        const auto until=Clock::now()+std::chrono::milliseconds(700);
        while(Clock::now()<until)Fl::wait(.01);
        require(application.bitmap(waterfall).revision>=revision+3,"Live capture did not advance the waterfall");
        report<<"monitor "<<stage<<" revisions="<<application.bitmap(waterfall).revision-revision<<'\n';
    };
    const auto channel=wire_scenario?fast::Channel::wire:
        bulk_scenario?fast::Channel::acoustic:fast::Channel::acoustic_short;
    const auto scenario_gain=auto_acoustic_scenario?std::string_view("100"):gain;
    const auto expected_profile=fast::channel_name(channel);
    const auto tested_id=std::to_string(static_cast<int>(fast::default_expected_snr(channel)));
    const std::string_view expected_snr=requested_expected.empty()?std::string_view(tested_id):requested_expected;
    const std::string_view expected_baseband=wire_scenario?"off":"crystal";
    const std::string_view expected_shift_oscillator=bulk_tape_time?"crystal":auto_acoustic_scenario?"ic-7100":"off";
    const std::string_view expected_spread=matrix_case?requested_spread:
        acoustic_worst?"acoustic-worst":aurora_worst?"aurora-worst":"none";
    const std::string_view expected_selective="off";
    require(scenario=="acoustic-short"||auto_acoustic_scenario||wire_scenario,
            "Unknown physical Fast loopback scenario");
    require(gain=="10"||gain=="30"||gain=="50"||gain=="75"||gain=="100",
            "Physical Fast loopback gain must be 10, 30, 50, 75, or 100 percent");
    application.toggle(F::developer_mode,true);
    application.select(F::fast_simulation,"loopback");
    application.select(F::fast_profile,std::string(expected_profile));
    application.select(F::fast_volume,std::string(scenario_gain));
    application.select(F::fast_sim_baseband_oscillator,std::string(expected_baseband));
    application.select(F::fast_sim_shift_oscillator,std::string(expected_shift_oscillator));
    application.edit(F::fast_sim_shift_hz,"0");
    application.select(F::fast_sim_spread,std::string(expected_spread));
    application.select(F::fast_sim_selective,"off");
    application.select(F::fast_expected_snr,tested_id);
    if(wire_expected) {
        application.select(F::fast_expected_snr,std::string(requested_expected));
        report<<"wire_auto_profile="<<application.field(F::fast_detail).text<<'\n';
    }
    if(auto_acoustic_scenario) {
        application.select(F::fast_source,"text");
        application.select(F::fast_encryption,"amateur_zeros");
        application.select(F::fast_mono,"left");
        application.select(F::fast_device,"default");
        application.edit(F::fast_sim_margin,"1");
        application.select(F::fast_expected_snr,tested_id);
        const auto& snr=application.field(F::fast_expected_snr);
        const auto selected=std::ranges::find(snr.options,snr.selected,&ui::Option::id);
        require(selected!=snr.options.end()&&selected->id==tested_id&&selected->enabled&&
            selected->label=="Auto: Tested "+tested_id+"dB SNR 17.5kHz bw",
            "Acoustic Expected did not select the channel's Tested reference");
        require(application.field(F::developer_mode).checked&&!application.field(F::shellcode_mode).checked&&
                application.field(F::fast_encryption).selected=="amateur_zeros"&&
                application.field(F::fast_mono).selected=="left"&&
                application.field(F::fast_device).selected=="default"&&
                application.field(F::fast_sim_margin).text=="1"&&
                application.field(F::fast_symbol_rate).selected=="auto"&&
                application.field(F::fast_ofdm).selected=="auto"&&
                !application.field(F::fast_exclusive).checked,
            "Acoustic scenario did not retain its automatic waveform and public left-mono settings");
        if(!requested_expected.empty())application.select(F::fast_expected_snr,std::string(requested_expected));
        const auto actual=std::ranges::find(snr.options,snr.selected,&ui::Option::id);
        require(actual!=snr.options.end(),"Acoustic Expected has no current entry");
        const auto prefix=bulk_scenario?"bulk":"short";
        report<<prefix<<"_auto_snr="<<actual->label<<" device=default routing=left security=amateur_zeros margin=1\n"
              <<prefix<<"_auto_profile="<<application.field(F::fast_detail).text<<'\n';
    }
    application.edit(F::fast_text,"fox");
    constexpr auto tape_time="2026-12-05 26679";
    if(bulk_tape_time) {
        application.edit(F::fast_epoch,tape_time);
        require(application.field(F::fast_epoch).text==tape_time,"Tape time did not reach the Fast Console");
        report<<"tape_time="<<std::quoted(application.field(F::fast_epoch).text)<<'\n';
    }
    const auto& selected_profile=application.field(F::fast_profile).selected;
    const auto& selected_snr=application.field(F::fast_expected_snr).selected;
    const auto& selected_volume=application.field(F::fast_volume).selected;
    const auto& selected_baseband=application.field(F::fast_sim_baseband_oscillator).selected;
    const auto& selected_shift=application.field(F::fast_sim_shift_oscillator).selected;
    const auto& selected_spread=application.field(F::fast_sim_spread).selected;
    const auto& selected_selective=application.field(F::fast_sim_selective).selected;
    const auto& selected_shift_hz=application.field(F::fast_sim_shift_hz).text;
    require(application.field(F::fast_simulation).selected=="loopback","Scenario did not select live loopback mode");
    require(std::string_view(selected_profile)==expected_profile,"Scenario channel profile selection did not take effect");
    require(std::string_view(selected_snr)==expected_snr,"Scenario Expected SNR selection did not take effect");
    require(selected_volume==scenario_gain,"Selected loopback transmit gain did not take effect");
    require(std::string_view(selected_spread)==expected_spread,"Scenario Doppler/delay-spread selection did not take effect");
    require(std::string_view(selected_baseband)==expected_baseband,"Scenario baseband oscillator selection did not take effect");
    require(std::string_view(selected_shift)==expected_shift_oscillator,"Scenario shift oscillator selection did not take effect");
    require(std::string_view(selected_selective)==expected_selective,"Scenario selective-amplitude selection did not take effect");
    require(selected_shift_hz=="0","Scenario shift frequency selection did not take effect");
    if(inspect_expected) {
        const auto spreads=application.field(F::fast_sim_spread).options;
        for(const auto& option:spreads) {
            if((matrix_case||worst_spread)&&option.id!=expected_spread)continue;
            application.select(F::fast_expected_snr,tested_id);
            application.select(F::fast_sim_spread,option.id);
            require(application.field(F::fast_sim_spread).selected==option.id,"Acoustic spread option did not select");
            std::cout<<"spread_matrix id="<<option.id<<" label="<<std::quoted(option.label)<<'\n';
            inspect_acoustic_expected(application,channel,option.id);
        }
        application.close();
        return;
    }
    if(acoustic_worst&&expected_snr=="22") {
        require(application.field(F::fast_constellation).selected=="4"&&
                application.field(F::fast_detail).text.find(" · OFDM · 4-QAM · ")!=std::string::npos,
            "Acoustic worst Short loopback must use automatic 4-QAM OFDM");
    }
    report<<"scenario="<<scenario<<" selected_gain="<<selected_volume<<"% profile="
          <<selected_profile<<" expected_snr="<<selected_snr<<" baseband="
          <<selected_baseband<<" shift_oscillator="<<selected_shift<<" spread="
          <<selected_spread<<" selective_am="<<selected_selective<<" shift_hz="
          <<selected_shift_hz<<"\n";
    monitor("before");
    if(suite) {
        run_acoustic_live_suite(app,*window,timeout_seconds,suite_first_only);
        return;
    }
    if(noise_check!=NoiseCheck::off) {
        require(wire_scenario&&wire_expected,"Fast noise loopback requires an explicit Expected cable profile");
        application.select_page(ui::Page::console);
        const bool authenticate=noise_check==NoiseCheck::authenticated;
        if(authenticate) {
            const auto key=temporary/"noise-test.signer";
            fast::AmateurKey::generate().save_signing(key);
            application.select(F::fast_encryption,"amateur_auth");
            application.activate(C::fast_open_key);
            const auto requests=application.take_services();
            require(requests.size()==1,"Fast noise fixture could not open its signing key");
            application.complete_service({requests.front().id,false,key.string(),{}});
        } else if(noise_check==NoiseCheck::public_zero) {
            application.toggle(F::shellcode_mode,true);
            require(application.field(F::shellcode_mode).checked,"Public cable fixture requires ordinary Shellcode attachments");
        } else {
            application.select(F::fast_encryption,"amateur_zeros");
            require(application.field(F::fast_encryption).selected=="amateur_zeros"&&
                    !application.field(F::shellcode_mode).checked,
                    "Unkeyed noise must use AMATEUR zeros without Shellcode mode");
        }
        wait([&]{return application.enabled(C::fast_transmit_noise);},std::chrono::seconds(8),
            "Transmit noise action stayed disabled");
        Fl_Button* button=nullptr;
        const std::function<void(Fl_Group&)> find_noise=[&](Fl_Group& group) {
            for(int i=0;i<group.children();++i) {
                auto* widget=group.child(i);
                if(auto* candidate=dynamic_cast<Fl_Button*>(widget);candidate&&candidate->label()&&
                    candidate->visible_r()&&
                    (std::string_view(candidate->label())=="Transmit noise"||
                     std::string_view(candidate->label()).ends_with(" · Stop noise")||
                     std::string_view(candidate->label()).ends_with(" · Finishing")))button=candidate;
                if(auto* nested=dynamic_cast<Fl_Group*>(widget))find_noise(*nested);
            }
        };
        wait([&]{find_noise(*window);return button!=nullptr;},std::chrono::seconds(8),
            "Native Transmit noise button is unavailable");
        button->do_callback();
        if(application.command_label(C::fast_transmit_noise)!="0bit · Stop noise")
            throw std::runtime_error("Fast noise button did not start at zero bits");
        wait([&]{
            const auto& progress=application.field(F::fast_airtime).text;
            return application.enabled(C::fast_cancel)&&
                (progress.find("Sending")!=std::string::npos||
                 progress.find("Waiting for physical completion")!=std::string::npos);
        },std::chrono::seconds(15),"Fast noise never reached active loopback transmission");
        wait([&]{
            button=nullptr;find_noise(*window);
            const auto label=button?std::string_view(button->label()):std::string_view{};
            return label.ends_with(" · Stop noise")&&label!="0bit · Stop noise"&&
                label.front()=='0'&&label[1]!='b';
        },std::chrono::seconds(timeout_seconds),"Fast noise did not show a leading zero during its first source block");
        const auto first_partial_label=std::string(button->label());
        auto previous_label=first_partial_label;
        const auto first_partial=Clock::now();
        auto last_partial=first_partial;
        std::size_t partial_updates=0;
        wait([&]{
            button=nullptr;find_noise(*window);
            if(!button)return false;
            const auto label=std::string(button->label());
            if(label!=previous_label) {
                if(label.ends_with(" · Stop noise")&&label.front()=='0'&&label[1]!='b') {
                    last_partial=Clock::now();++partial_updates;
                }
                previous_label=label;
            }
            return label.ends_with(" · Stop noise")&&label.front()!='0';
        },std::chrono::seconds(20),"Fast noise did not clear its prefix after the first complete source block");
        if(!partial_updates)
            throw std::runtime_error("Fast noise did not refresh partial-block progress before the first block completed");
        const auto mean_update=std::chrono::duration<double>(last_partial-first_partial).count()/partial_updates;
        report<<"Fast noise displayed "<<first_partial_label<<", then "<<button->label()
              <<" after "<<partial_updates<<" partial updates averaging "<<mean_update<<" s\n";
        if(mean_update<.35||mean_update>.8)
            throw std::runtime_error("Fast noise display updates deviated from the half-second cadence");
        const auto transmitting_until=Clock::now()+
            std::chrono::seconds(noise_check==NoiseCheck::unkeyed?8:2);
        while(Clock::now()<transmitting_until)Fl::wait(.01);
        // Exercise the new button's toggle path. Cancel uses the same session
        // operation and is covered by the deterministic GUI regression.
        button=nullptr;
        wait([&]{find_noise(*window);return button!=nullptr&&
            std::string_view(button->label()).ends_with(" · Stop noise");},std::chrono::seconds(2),
            "Transmit noise did not expose its stop state");
        const auto stopped=Clock::now();
        button->do_callback();
        wait([&]{return application.enabled(C::fast_cancel)&&application.command_label(C::fast_cancel)=="Force Stop Noise";},
             std::chrono::seconds(2),"Native Fast noise did not offer Force Stop Noise while finishing");
        wait([&]{find_noise(*window);return button&&std::string_view(button->label()).ends_with(" · Finishing");},
             std::chrono::seconds(2),"Native Fast noise finishing label was not found");
        fl_font(button->labelfont(),button->labelsize());
        const auto label_width=fl_width(button->label());
        if(label_width>button->w()-12)
            throw std::runtime_error("Native Fast noise finishing label exceeds its button width");
        report<<"Fast noise displayed "<<button->label()<<" at "<<label_width
              <<" px in a "<<button->w()<<" px button\n";
        wait([&]{
            const auto& status=application.field(F::fast_sim_status).text;
            return !application.enabled(C::fast_cancel)&&application.enabled(C::fast_transmit_noise)&&
                (status.find("passed")!=std::string::npos||status.find("incomplete")!=std::string::npos);
        },std::chrono::seconds(timeout_seconds),"Stopped Fast noise did not finish receiver verification");
        const auto& rows=application.field(F::fast_history).records;
        require(rows.size()==1,"Fast noise loopback did not publish exactly one received Signals row");
        const auto row=rows.front();
        const auto save_entry=[&](const std::string& id,const std::filesystem::path& path) {
            application.select(F::fast_files,id);
            require(application.enabled(C::fast_save),"Fast random attachment row cannot be saved");
            application.activate(C::fast_save);
            const auto requests=application.take_services();
            require(requests.size()==1&&requests.front().kind==ui::ServiceKind::save_file&&
                    requests.front().value=="message.bin","Fast random attachment bypassed the normal Save service");
            application.complete_service({requests.front().id,false,path.string(),{},true});
            wait([&]{
                for(const auto& result:application.take_service_completions())if(result.id==requests.front().id) {
                    require(result.error.empty(),"Fast random attachment Save reported an error");
                    return true;
                }
                return false;
            },std::chrono::seconds(8),"Fast random attachment Save did not finish");
            std::ifstream input(path,std::ios::binary);
            require(static_cast<bool>(input),"Fast random attachment Save did not create the requested destination");
            return std::string(std::istreambuf_iterator<char>(input),{});
        };
        if(noise_check==NoiseCheck::unkeyed) {
            const auto& label=row.cells.front().text;
            require(label.starts_with("LOOPBACK TEST · INCOMPLETE")&&
                    label.find("Fast receive memory quota exceeded")!=std::string::npos&&
                    !row.activatable&&!application.enabled(C::fast_copy_signal),
                    "Oversize unkeyed noise was not kept as an incomplete, non-copyable receive");
            const auto files=application.field(F::fast_files).records;
            require(files.size()==1&&files.front().cells.front().text.starts_with("Sent · ")&&
                    files.front().cells.front().text.ends_with("Filename: message.bin"),
                    "Unkeyed noise did not retain only its local sent file after the bounded receiver rejected it");
            const auto sent_bytes=save_entry(files.front().id,temporary/"unkeyed-sent.bin");
            require(sent_bytes.size()>fast::text_byte_limit,
                    "Unkeyed noise fixture did not exceed the public receive file bound");
            require(application.field(F::fast_text).text=="fox",
                    "Unkeyed Fast noise loopback changed the Console message draft");
            report<<"Unkeyed Fast noise loopback completed in "
                  <<std::chrono::duration<double>(Clock::now()-stopped).count()
                  <<" s after stop: "<<label<<" · saved "<<sent_bytes.size()
                  <<" sent bytes\n";
            application.close();wait([&]{return application.finished();},std::chrono::seconds(8),
                "Native unkeyed Fast noise loopback did not release audio on close");
            return;
        }
        const auto expected_label=authenticate?"LOOPBACK TEST · authenticated":
            "LOOPBACK TEST · checksum verified, unauthenticated";
        const auto& label=row.cells.front().text;
        if(!label.starts_with(expected_label)||row.cells.size()!=2||row.cells[1].text!="Received file: message.bin"||
           label.find(" · 0 bytes")!=std::string::npos)
            throw std::runtime_error("Fast random source did not receive as an ordinary attachment: "+label);
        const auto files=application.field(F::fast_files).records;
        require(files.size()==2&&!row.activatable&&!application.enabled(C::fast_copy_signal),
                "Fast random attachment did not follow the ordinary receive/export path");
        const auto received=std::ranges::find_if(files,[](const auto& file){
            return file.cells.front().text.starts_with("Received · ")&&
                file.cells.front().text.ends_with("Filename: message.bin");
        });
        require(received!=files.end(),"Fast random attachment did not appear in Files");
        const auto received_bytes=save_entry(received->id,temporary/"received.bin");
        require(!received_bytes.empty(),"Fast random attachment was empty");
        const auto sent=std::ranges::find_if(files,[](const auto& file) {
            return file.cells.front().text.starts_with("Sent · ")&&
                file.cells.front().text.ends_with("Filename: message.bin");
        });
        require(sent!=files.end(),"Fast random attachment did not retain a sent file");
        const auto sent_bytes=save_entry(sent->id,temporary/"sent.bin");
        require(sent_bytes==received_bytes,
                "Sent and physically received Fast random attachment Save output differs");
        require(application.field(F::fast_text).text=="fox",
            "Fast noise loopback changed the Console message draft");
        std::cout<<"Fast noise loopback completed in "<<std::chrono::duration<double>(Clock::now()-stopped).count()
                 <<" s after stop: "<<row.cells.front().text<<"; saved "<<received_bytes.size()
                 <<" matching sent/received bytes; achieved\n";
        application.close();wait([&]{return application.finished();},std::chrono::seconds(8),
            "Native Fast noise loopback did not release audio on close");
        return;
    }
    std::string attachment_bytes("f\0x",3);
    if(wire_file_size) {
        std::mt19937 engine(1309);
        attachment_bytes.resize(wire_file_size);
        std::ranges::generate(attachment_bytes,[&]{return static_cast<char>(engine()&0xff);});
        const auto source=temporary/"cable-fixture.bin";
        std::ofstream output(source,std::ios::binary);
        output.write(attachment_bytes.data(),static_cast<std::streamsize>(attachment_bytes.size()));
        output.close();
        require(static_cast<bool>(output),"Cable fixture could not write its generated attachment");
        application.select(F::fast_source,"file");
        application.edit(F::fast_file,source.string());
        const auto key=temporary/"cable-test.signer";
        fast::AmateurKey::generate().save_signing(key);
        application.select(F::fast_encryption,"amateur_auth");
        application.activate(C::fast_open_key);
        const auto requests=application.take_services();
        require(requests.size()==1,"Cable fixture could not open its signing key");
        application.complete_service({requests.front().id,false,key.string(),{}});
        wait([&]{return application.enabled(C::fast_transmit);},std::chrono::seconds(15),
            "Cable test signing key did not load");
    }
    const auto run=[&](bool attachment,std::size_t expected_records) {
        application.select_page(ui::Page::console);
        wait([&]{return application.enabled(C::fast_transmit);},std::chrono::seconds(8),"Loopback action stayed disabled");
        // Use the native button callback, just as the user's Console does.
        Fl_Button* button=nullptr;
        const std::function<void(Fl_Group&)> find_visible=[&](Fl_Group& group) {
            for(int i=0;i<group.children();++i) {
                auto* widget=group.child(i);
                if(auto* candidate=dynamic_cast<Fl_Button*>(widget);candidate&&candidate->label()&&
                    std::string_view(candidate->label())=="Run loopback test"&&candidate->visible_r()&&candidate->active_r())button=candidate;
                if(auto* nested=dynamic_cast<Fl_Group*>(widget))find_visible(*nested);
            }
        };
        wait([&]{find_visible(*window);return button!=nullptr;},std::chrono::seconds(8),"Native loopback button is unavailable");
        const auto began=Clock::now();button->do_callback();
        std::size_t ticks=0;auto revision=application.bitmap(waterfall).revision;
        unsigned changes=0;
        bool saw_active=false,saw_lock=false,saw_clipping=false;
        auto next_progress=began;
        std::string active_snr,active_correction,active_tracking,active_progress,active_stage;
        const auto diagnostics=[&](std::ostream& output,std::string_view prefix) {
            output<<prefix<<"_fast_snr="<<(active_snr.empty()?"unavailable":active_snr)<<'\n'
                  <<prefix<<"_fast_correction="<<active_correction<<'\n'
                  <<prefix<<"_fast_tracking="<<active_tracking<<'\n';
            if(matrix_case||wire_expected)
                output<<prefix<<"_fast_lock_observed="<<saw_lock<<'\n'
                      <<prefix<<"_fast_capture_clipping_observed="<<saw_clipping<<'\n'
                      <<prefix<<"_fast_progress="<<active_progress<<'\n';
        };
        wait([&]{
            const auto next=application.bitmap(waterfall).revision;if(next!=revision){++changes;revision=next;}
            if(++ticks%100==0)application.select_page(application.page()==ui::Page::console?ui::Page::fast_simulation:ui::Page::console);
            const auto& rows=application.field(F::fast_history).records;
            saw_active|=application.enabled(C::fast_cancel);
            if(saw_active) {
                const auto& current_snr=application.field(F::fast_snr).text;
                if(current_snr.find("Last loopback signal SNR")!=std::string::npos)
                    active_snr=current_snr;
                if(application.enabled(C::fast_cancel)) {
                    active_correction=application.field(F::fast_correction).text;
                    const auto& tracking=application.field(F::fast_tracking).text;
                    if(!tracking.empty())active_tracking=tracking;
                    if(matrix_case||wire_expected) {
                        saw_lock|=tracking.starts_with("RX EVM")||tracking.find("Modem synchronized")!=std::string::npos;
                        saw_clipping|=tracking.find("CLIPPING")!=std::string::npos;
                        active_progress=application.field(F::fast_progress).text;
                        const auto stage=active_progress.substr(0,active_progress.find(" · "));
                        const auto now=Clock::now();
                        if(stage!=active_stage||now>=next_progress) {
                            std::cout<<"loopback_progress="<<std::quoted(active_progress)<<" elapsed="
                                     <<std::chrono::duration<double>(now-began).count()<<std::endl;
                            active_stage=stage;
                            next_progress=now+std::chrono::seconds(5);
                        }
                    }
                }
            }
            const auto& test_status=application.field(F::fast_sim_status).text;
            if(saw_active&&test_status.find("Loopback test incomplete")!=std::string::npos) {
                diagnostics(std::cerr,"failed");
                std::cerr<<"failed_elapsed="<<std::chrono::duration<double>(Clock::now()-began).count()<<'\n'
                         <<"failed_fast_detail="<<application.field(F::fast_detail).text<<'\n';
                throw std::runtime_error("Active physical loopback terminated: "+test_status);
            }
            return rows.size()==expected_records&&rows.back().cells.front().text.find("LOOPBACK TEST")!=std::string::npos;
        // The single-pair Aurora schedule takes about eight minutes. Allow
        // playback and the receiver fallback when the terminal is faded.
        },std::chrono::seconds(timeout_seconds?timeout_seconds:aurora_worst&&expected_snr.starts_with("generous")?600:
            worst_spread?180:auto_acoustic_scenario?40:115),
            "Physical loopback did not deliver a Signals row");
        const auto elapsed=std::chrono::duration<double>(Clock::now()-began).count();
        const auto row=application.field(F::fast_history).records.back();
        application.select_page(ui::Page::console);Fl::wait(.15);
        const auto expected_bytes=attachment?attachment_bytes.size():std::size_t{3};
        require(row.cells.front().text.find(std::to_string(expected_bytes)+" bytes")!=std::string::npos,
            "Signals row lost received byte count");
        require(application.field(F::fast_text).text=="fox","Loopback changed the Console text draft");
        require(changes>20,"Native waterfall failed to progress during loopback");
        if(!attachment) {
            require(row.activatable&&row.cells.size()==2&&row.cells[1].text=="Received text: fox",
                "Signals lacks exact received text");
            application.activate_record(signals,row.id);
            const auto requests=application.take_services();
            require(requests.size()==1&&requests.front().kind==ui::ServiceKind::clipboard&&requests.front().value=="fox",
                "Signals selection did not copy the exact received text");
            application.complete_service({requests.front().id,false,{},{}});
        } else {
            require(!row.activatable&&application.field(F::fast_files).records.size()==1,"Attachment did not enter Files in memory");
            application.activate(C::fast_save);const auto requests=application.take_services();
            require(requests.size()==1&&requests.front().kind==ui::ServiceKind::save_file,"Completed attachment cannot be saved");
            const auto saved=temporary/"saved.bin";
            application.complete_service({requests.front().id,false,saved.string(),{},true});
            wait([&]{
                const auto completed=application.take_service_completions();
                for(const auto& result:completed)if(result.id==requests.front().id) {
                    require(result.error.empty(),"Attachment save reported failure");return true;
                }
                return false;
            },std::chrono::seconds(8),"Attachment save did not finish");
            std::ifstream input(saved,std::ios::binary);const std::string bytes{std::istreambuf_iterator<char>(input),{}};
            require(bytes==attachment_bytes,"Saved attachment differs from original binary bytes");
            if(wire_file_size)
                require(row.cells.front().text.find("LOOPBACK TEST · authenticated")!=std::string::npos,
                    "Cable attachment loopback did not verify authentication");
        }
        std::cout<<"received "<<row.cells.front().text<<" elapsed="<<elapsed
                 <<" waterfall_changes="<<changes<<'\n';
        if(wire_file_size)std::cout<<"attachment_goodput_bps="<<8.*attachment_bytes.size()/elapsed<<'\n';
        if(!wire_scenario||wire_expected) {
            diagnostics(std::cout,"active");
            std::cout<<"fast_sim_status_after="<<application.field(F::fast_sim_status).text<<'\n';
        }
        monitor("after");
        application.select_page(ui::Page::fast_simulation);monitor("other-tab");
        require(application.field(F::fast_sim_status).text.find("Loopback test passed")!=std::string::npos,"Monitoring erased the last test result");
        require(application.field(F::fast_history).records.size()==expected_records,"Monitoring duplicated received history");
        application.select_page(ui::Page::console);
        wait([&]{auto* label=find_label(*window,row.cells.front().text);
            auto* payload=row.cells.size()>1?find_label(*window,row.cells[1].text):nullptr;
            return label&&label->visible_r()&&(row.cells.size()==1||(payload&&payload->visible_r()));},
            std::chrono::seconds(3),"Verified Signals row was not rendered in the native browser");
    };
    if(wire_scenario&&!wire_expected) {
        application.select_page(ui::Page::console);
        wait([&]{return application.enabled(C::fast_transmit);},std::chrono::seconds(8),
            "Cancelled-restart check could not start from the Console");
        Fl_Button* button=nullptr;
        const std::function<void(Fl_Group&)> find_visible=[&](Fl_Group& group) {
            for(int i=0;i<group.children();++i) {
                auto* widget=group.child(i);
                if(auto* candidate=dynamic_cast<Fl_Button*>(widget);candidate&&candidate->label()&&
                    std::string_view(candidate->label())=="Run loopback test"&&candidate->visible_r()&&candidate->active_r())button=candidate;
                if(auto* nested=dynamic_cast<Fl_Group*>(widget))find_visible(*nested);
            }
        };
        wait([&]{find_visible(*window);return button!=nullptr;},std::chrono::seconds(8),
            "Native loopback button is unavailable for cancellation check");
        button->do_callback();
        wait([&]{
            const auto& progress=application.field(F::fast_progress).text;
            return application.enabled(C::fast_cancel)&&
                (progress.find("Sending")!=std::string::npos||
                 progress.find("Waiting for physical completion")!=std::string::npos);
        },std::chrono::seconds(15),"Loopback never reached cancellable audio transmission");
        application.activate(C::fast_cancel);
        wait([&]{
            const auto& status=application.field(F::fast_sim_status).text;
            return !application.enabled(C::fast_cancel)&&application.enabled(C::fast_transmit)&&
                status.find("Loopback test cancelled")!=std::string::npos;
        },std::chrono::seconds(15),"Cancelled loopback did not finish and release the transmit controls");
        require(application.field(F::fast_history).records.empty()&&application.field(F::fast_files).records.empty(),
            "Cancelled loopback published an incomplete message or file");
        const auto& cancel_status=application.field(F::fast_sim_status).text;
        require(cancel_status.find("Loopback test cancelled")!=std::string::npos,
            "Cancelled loopback did not retain a cancellation result");
        std::cout<<"cancelled wire-clean loopback; restarting capture\n";
        monitor("after-cancel");
    }
    run(wire_file_size!=0,1);
    if(auto_acoustic_scenario) {
        if(!worst_spread&&!matrix_case) {
            const auto first_id=application.field(F::fast_history).records.front().id;
            run(false,2);
            require(application.field(F::fast_history).records.front().id==first_id&&
                    application.field(F::fast_history).records.back().id!=first_id,
                "Short acoustic loopbacks did not publish distinct results");
        }
        const auto& rows=application.field(F::fast_history).records;
        require(std::ranges::all_of(rows,[](const auto& row) {
                    return row.cells.front().text.starts_with("LOOPBACK TEST · checksum verified, unauthenticated");
                }),"Short acoustic loopback did not publish a verified public result");
        if(bulk_tape_time)
            require(application.field(F::fast_epoch).text==tape_time,"Loopback changed the Console tape time");
        application.close();wait([&]{return application.finished();},std::chrono::seconds(8),
            "Native Fast did not release audio on close");
        std::cout<<"Native Fast "<<(bulk_scenario?"Bulk":"Short")<<" Auto loopback checks passed\n";
        return;
    }
    if(wire_scenario) {
        application.close();wait([&]{return application.finished();},std::chrono::seconds(8),
            "Native Fast did not release audio on close");
        std::cout<<"Native Fast wire loopback check passed\n";
        return;
    }
    require(application.field(F::fast_history).records.back().cells.front().text.find("LOOPBACK TEST · checksum verified, unauthenticated")!=std::string::npos,
        "Public loopback claimed authentication");
    const auto key=temporary/"test-only.key";
    (void)create_keyring(key,{"Physical test fixture"},std::nullopt,fixture_keyfile::generation());
    application.toggle(F::fast_encryption,true);application.activate(C::fast_open_key);
    auto requests=application.take_services();require(requests.size()==1,"Encryption key selection unavailable");
    application.complete_service({requests.front().id,false,key.string(),{}});
    wait([&]{return application.enabled(C::fast_transmit);},std::chrono::seconds(15),"Encryption key did not load");
    run(false,2);
    require(application.field(F::fast_history).records.back().cells.front().text.find("LOOPBACK TEST · authenticated")!=std::string::npos,
        "Encrypted loopback lacks authentication result");
    const auto source=temporary/"source.bin";
    {std::ofstream output(source,std::ios::binary);output.write("f\0x",3);}
    application.select(F::fast_source,"file");application.edit(F::fast_file,source.string());
    run(true,3);
    capture_fast_layout(*window,"fast-live-loopback-received");
    application.close();wait([&]{return application.finished();},std::chrono::seconds(8),"Native Fast did not release audio on close");
    std::cout<<"Native Fast loopback browser checks passed\n";
}
// Explicit opt-in ordinary-Live acceptance: an independent native transmitter
// plays a clean public waveform while the GUI's ordinary microphone receiver
// remains open. No simulated channel or receiver feedback participates.
void fast_live_acoustic_peer() {
    using F=ui::Field;
    Launch launch;NativeApp app(launch);auto* window=application_window();
    require(window,"Ordinary Live Fast check has no native window");
    auto& application=app.application;application.enable_service_completions(true);
    application.select(F::fast_mode,"fast");
    application.toggle(F::developer_mode,true);
    application.select(F::fast_profile,"acoustic-short");
    application.select(F::fast_simulation,"live");
    application.select(F::fast_sim_baseband_oscillator,"crystal");
    application.select(F::fast_sim_shift_oscillator,"ic-7100");
    application.edit(F::fast_sim_shift_hz,"0");
    application.select(F::fast_sim_spread,"none");
    application.select(F::fast_expected_snr,"22");
    application.select(F::fast_sim_selective,"off");
    application.select(F::fast_sim_margin,"1");
    application.select(F::fast_volume,"100");
    require(application.field(F::fast_profile).selected=="acoustic-short"&&
            application.field(F::fast_expected_snr).selected=="22"&&
            application.field(F::fast_simulation).selected=="live"&&
            application.field(F::fast_sim_baseband_oscillator).selected=="crystal"&&
            application.field(F::fast_sim_shift_oscillator).selected=="ic-7100"&&
            application.field(F::fast_sim_shift_hz).text=="0"&&
            application.field(F::fast_sim_spread).selected=="none"&&
            application.field(F::fast_sim_selective).selected=="off"&&
            application.field(F::fast_sim_margin).text=="1"&&
            application.field(F::fast_volume).selected=="100",
            "Ordinary Live clean acoustic acceptance settings did not take effect");

    fast::SimulationSettings declarations;
    const auto baseband=tuning::parse_oscillator_preset("crystal");
    const auto shift=tuning::parse_oscillator_preset("ic-7100");
    const auto spread=tuning::parse_spread_preset("none");
    declarations.baseband_ppm=baseband.clock_error_ppm;
    declarations.baseband_phase_rad_sqrt_s=baseband.phase_noise_degrees_per_sqrt_second*std::numbers::pi/180.;
    declarations.shift_ppm=shift.clock_error_ppm;
    declarations.shift_phase_rad_sqrt_s=shift.phase_noise_degrees_per_sqrt_second*std::numbers::pi/180.;
    declarations.delay_ms=spread.delay_ms;
    declarations.doppler_hz=spread.doppler_hz;
    declarations.margin=1;
    fast::Settings peer_settings;
    constexpr auto channel=fast::Channel::acoustic_short;
    peer_settings.expected_snr_db=fast::default_expected_snr(channel);
    peer_settings.profile=fast::resolve_snr_preset(channel,*peer_settings.expected_snr_db,
        fast::channel_assumptions(declarations)).profile;
    peer_settings.device=application.field(F::fast_device).selected;
    peer_settings.transmit_gain=1.;peer_settings.mono=true;
    peer_settings.channel_mode=audio::ChannelMode::left_mono;
    fast::Session peer;peer.configure(peer_settings);
    struct Cleanup {fast::Session& peer;Application& app;~Cleanup(){peer.cancel();peer.close();app.close();}} cleanup{peer,application};

    const auto& controls=fast_ui::screen();
    const auto& waveform=*std::find_if(controls.begin(),controls.end(),[](const auto& c){return c.bitmap==ui::Bitmap::fast_waveform;});
    const auto& waterfall=*std::find_if(controls.begin(),controls.end(),[](const auto& c){return c.bitmap==ui::Bitmap::fast_waterfall;});
    const auto& signals=*std::find_if(controls.begin(),controls.end(),[](const auto& c){return c.field==F::fast_history;});
    const auto wait=[&](auto predicate,std::chrono::steady_clock::time_point deadline,const char* failure) {
        while(!predicate()) {
            if(Clock::now()>=deadline)throw std::runtime_error(std::string(failure)+": "+application.field(F::fast_status).text);
            Fl::wait(.01);
        }
    };
    const auto revisions=[&]{return std::pair{application.bitmap(waveform).revision,application.bitmap(waterfall).revision};};
    const auto started=Clock::now();
    application.select_page(ui::Page::console);
    wait([&]{return application.bitmap(waveform).title=="Live RX waveform"&&
                    application.bitmap(waterfall).title=="Live RX waterfall";},
        started+std::chrono::seconds(8),"Ordinary Live microphone capture did not become visible");
    const auto before=revisions();
    auto page=ui::Page::console;
    const auto before_deadline=Clock::now()+std::chrono::milliseconds(1200);
    while(Clock::now()<before_deadline) {
        Fl::wait(.01);
        if(Clock::now()+std::chrono::milliseconds(400)>=before_deadline) {
            page=page==ui::Page::console?ui::Page::fast_simulation:ui::Page::console;
            application.select_page(page);
        }
    }
    const auto before_after=revisions();
    require(before_after.first>before.first&&before_after.second>before.second,
        "Ordinary Live waveform or waterfall did not advance before peer playback");

    peer.transmit_text("fox");
    auto last_switch=Clock::now();page=ui::Page::console;
    std::size_t peak_waveform=application.bitmap(waveform).revision;
    std::size_t peak_waterfall=application.bitmap(waterfall).revision;
    const auto deadline=started+std::chrono::seconds(52);
    bool received=false;
    while(Clock::now()<deadline) {
        Fl::wait(.01);
        const auto current=revisions();peak_waveform=std::max(peak_waveform,static_cast<std::size_t>(current.first));
        peak_waterfall=std::max(peak_waterfall,static_cast<std::size_t>(current.second));
        if(Clock::now()-last_switch>=std::chrono::seconds(2)) {
            page=page==ui::Page::console?ui::Page::fast_simulation:ui::Page::console;
            application.select_page(page);last_switch=Clock::now();
        }
        const auto& rows=application.field(F::fast_history).records;
        if(!rows.empty()&&rows.back().cells.front().text.find("RECEIVED · checksum verified, unauthenticated")!=std::string::npos&&
            rows.back().cells.size()==2&&rows.back().cells[1].text=="Received text: fox") {
            received=true;break;
        }
    }
    if(!received) {
        peer.cancel();peer.close();application.close();
        const auto close_deadline=Clock::now()+std::chrono::seconds(4);
        while((peer.active()||!application.finished())&&Clock::now()<close_deadline)Fl::wait(.01);
        throw std::runtime_error("Ordinary Live receiver did not physically complete clean fox within 52 seconds: "+
            application.field(F::fast_status).text);
    }
    while(peer.active()&&Clock::now()<deadline) {
        Fl::wait(.01);
        if(Clock::now()-last_switch>=std::chrono::seconds(2)) {
            page=page==ui::Page::console?ui::Page::fast_simulation:ui::Page::console;
            application.select_page(page);last_switch=Clock::now();
        }
    }
    if(peer.active()) {
        peer.cancel();peer.close();
        const auto peer_close_deadline=Clock::now()+std::chrono::seconds(4);
        while(peer.active()&&Clock::now()<peer_close_deadline)Fl::wait(.01);
        throw std::runtime_error("Independent native acoustic peer did not finish before the 52-second deadline");
    }
    const auto row=application.field(F::fast_history).records.back();
    require(row.activatable&&row.cells.size()==2&&row.cells[1].text=="Received text: fox",
        "Ordinary Live Signals row did not expose the exact public fox text");
    application.select_page(ui::Page::console);page=ui::Page::console;
    wait([&]{const auto* native_row=find_label(*window,row.cells.front().text);
        return native_row&&native_row->visible_r();},Clock::now()+std::chrono::seconds(3),
        "Ordinary Live received Signals row was not rendered in the native browser");
    application.activate_record(signals,row.id);
    auto requests=application.take_services();
    require(requests.size()==1&&requests.front().kind==ui::ServiceKind::clipboard&&requests.front().value=="fox",
        "Ordinary Live Signals copy did not preserve exact received text");
    application.complete_service({requests.front().id,false,{},{}});
    const auto sent=peer.poll();
    require(!peer.active()&&sent.error.empty()&&sent.source_bytes==3&&sent.transmit_fraction==1,
        "Independent native acoustic peer did not finish its clean three-byte transmission");
    require(application.field(F::fast_simulation).selected=="live"&&
            application.field(F::fast_sim_status).text.find("Cable test")==std::string::npos,
        "Ordinary Live acceptance unexpectedly used cable loopback mode");
    require(row.cells.front().text.find("RECEIVED · checksum verified, unauthenticated")!=std::string::npos,
        "Ordinary Live Signals row did not prove physical completion and public integrity");
    const auto after=revisions();
    const auto after_deadline=Clock::now()+std::chrono::milliseconds(1200);
    while(Clock::now()<after_deadline) {
        Fl::wait(.01);
        if(Clock::now()+std::chrono::milliseconds(400)>=after_deadline) {
            page=page==ui::Page::console?ui::Page::fast_simulation:ui::Page::console;
            application.select_page(page);
        }
    }
    const auto after_after=revisions();
    require(after_after.first>after.first&&after_after.second>after.second&&
            after_after.first>peak_waveform&&after_after.second>peak_waterfall,
        "Ordinary Live waveform or waterfall did not advance after physical completion and tab changes");
    const auto elapsed=std::chrono::duration<double>(Clock::now()-started).count();
    require(elapsed<=55,"Ordinary Live acoustic acceptance exceeded its 55-second receive-and-monitor budget");
    std::cout<<"ordinary-live acoustic fox received, copied and physically completed in "<<elapsed
             <<" s; waveform="<<after_after.first<<" waterfall="<<after_after.second<<'\n';
    peer.close();application.close();
    wait([&]{return application.finished();},Clock::now()+std::chrono::seconds(4),
        "Ordinary Live Fast receiver did not close within four seconds");
}
void fast_live_receive_time(bool mark_tape,std::uint32_t hardware_rate,std::string_view device,bool keyless,
                            fast::Channel channel=fast::Channel::wire,bool exclusive=true,bool full_noise=false) {
    fast::Settings settings;
    const auto tested=fast::resolve_snr_preset(channel,fast::default_expected_snr(channel));
    const bool acoustic=channel!=fast::Channel::wire;
    const bool finite_source=channel==fast::Channel::acoustic&&!full_noise;
    settings.profile=acoustic?tested.profile:fast::resolve_generous_snr_preset(tested,50.,
        fast::generous_additional_loss(channel,50.),{},fast::OfdmPolicy::automatic).profile;
    settings.expected_snr_db=acoustic?fast::default_expected_snr(channel):50.;
    settings.exclusive=exclusive;
    settings.device=device;
    settings.maximum_hardware_rate=hardware_rate;
    settings.shellcode_mode=keyless;
    if(!keyless)settings.amateur_key=fast::AmateurKey::generate();
    settings.receive_time=true;
    settings.mark_tape=mark_tape;
    fast::Session session;
    session.configure(settings);
    const auto cycle=fast::cycle_intervals(settings.profile);
    auto intervals=4*cycle;
    if(acoustic&&!finite_source) {
        require(settings.profile.acoustic_ofdm,"The acoustic timing fixture requires the Tested OFDM profile");
        const auto preamble=fast::preamble_symbols(settings.profile)*settings.profile.ofdm_fft_size;
        const auto target=preamble+9ULL*settings.profile.sample_rate;
        intervals=cycle;
        while(fast::simulation_source_data_end_sample(settings.profile,intervals)<target)
            intervals+=cycle;
    }
    const auto data_end=fast::simulation_source_data_end_sample(settings.profile,intervals)+
        (mark_tape?fast::tape_mark_samples(settings.profile):0);
    const auto airtime=[&](std::uint64_t samples) {
        const auto rate=settings.profile.sample_rate;
        return std::chrono::seconds((samples+rate-1)/rate);
    };
    const auto source_cycle=fast::simulation_source_data_end_sample(settings.profile,2*cycle)-
        fast::simulation_source_data_end_sample(settings.profile,cycle);
    const auto transmit_timeout=acoustic?airtime(data_end)+std::chrono::seconds(45):std::chrono::seconds(100);
    // The waveform producer can already have one nonfinal cycle ready when
    // Stop is requested. Leave time to send it and the complete final cycle.
    const auto finish_timeout=acoustic?airtime((full_noise?2:1)*source_cycle)+std::chrono::seconds(60):
        std::chrono::seconds(45);
    std::cout<<"Fast Receive time "<<fast::channel_name(channel)<<" Expected "
             <<*settings.expected_snr_db<<" dB "<<(keyless?"AMATEUR zeros":"AMATEUR authentication")
             <<" "<<(mark_tape?"marked":"unmarked")<<" "<<(exclusive?"exclusive":"shared")
             <<" waveform "<<settings.profile.sample_rate<<" Hz";
    if(finite_source)std::cout<<" with a finite text source";
    else std::cout<<" with "<<intervals<<" intervals planned";
    std::cout<<std::endl;
    fast::SimulationSettings effects;
    effects.noise_dbm_hz.reset();
    if(finite_source)session.test_loopback_text(effects,"Fast acoustic Receive time");
    else session.test_loopback_noise(effects);
    const auto report=[](const fast::Snapshot& snapshot,std::ostream& stream) {
        stream<<"playback="<<snapshot.playback_hardware_sample_rate<<" Hz capture="
              <<snapshot.capture_hardware_sample_rate<<" Hz receiver="<<snapshot.capture_sample_rate
              <<" Hz backend="<<snapshot.receiver_backend<<" stage="<<snapshot.loopback_stage
              <<" acquired="<<snapshot.receiver_acquired<<" physical="<<snapshot.physical_complete
              <<" complete="<<snapshot.complete<<" authenticated="<<snapshot.authenticated
              <<" finishing_noise="<<snapshot.finishing_noise<<" capture_samples="<<snapshot.captured_samples
              <<" intervals="<<snapshot.intervals<<" failed_cycles="<<snapshot.failed_cycles
              <<" EVM="<<snapshot.evm<<" clock_error_ppm="<<snapshot.clock_error_ppm
              <<" status="<<snapshot.status;
        if(!snapshot.receive_time_status.empty())stream<<" timing="<<snapshot.receive_time_status;
        stream<<std::endl;
    };
    const auto wait=[&](auto predicate,std::chrono::seconds timeout,const char* failure) {
        const auto deadline=Clock::now()+timeout;
        auto next_report=Clock::now()+std::chrono::seconds(20);
        for(;;) {
            const auto snapshot=session.poll();
            if(predicate(snapshot))return;
            const auto now=Clock::now();
            if(now>=deadline||!snapshot.active) {
                report(snapshot,std::cerr);
                throw std::runtime_error(std::string(failure)+" · "+snapshot.status);
            }
            if(channel==fast::Channel::acoustic&&now>=next_report) {
                std::cout<<"Fast full progress "<<snapshot.loopback_stage<<" transmitted="
                         <<snapshot.transmitted_samples<<" samples received="<<snapshot.intervals
                         <<" intervals"<<std::endl;
                next_report=now+std::chrono::seconds(20);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    };
    if(!finite_source) {
        wait([&](const auto& snapshot){return snapshot.transmitted_samples>=data_end;},transmit_timeout,
            "Fast time loopback did not send enough DATA");
        session.cancel();
    }
    wait([](const auto& snapshot){return !snapshot.active;},finite_source?std::chrono::seconds(250):finish_timeout,
        "Fast time loopback did not complete");
    const auto result=session.poll();
    report(result,std::cout);
    const bool refused_attachment=keyless&&channel==fast::Channel::acoustic_short;
    require(result.physical_complete&&result.authenticated==!keyless,result.status.c_str());
    if(refused_attachment)
        require(!result.complete&&!result.file&&result.status.find("Fast refuses unauthenticated file transfers on this profile")!=std::string::npos,
            "Acoustic Short changed its unauthenticated attachment policy");
    else require(result.complete,result.status.c_str());
    if(hardware_rate) {
        require(result.playback_hardware_sample_rate==hardware_rate&&result.capture_hardware_sample_rate==hardware_rate,
            "Fast time loopback did not negotiate the requested hardware rate on both endpoints");
        require(settings.profile.sample_rate==48000&&result.capture_sample_rate==48000,
            "Fast time loopback did not retain 48 kHz waveform and receiver rates");
    }
    require(result.clock_correction.has_value(),result.receive_time_status.c_str());
    const auto& correction=*result.clock_correction;
    require(correction.authenticated==!keyless,"Fast time loopback reported the wrong authentication state");
    const auto wall=std::chrono::duration<long double>(std::chrono::system_clock::now().time_since_epoch()).count();
    const auto elapsed=std::chrono::duration<long double>(Clock::now()-correction.reference).count();
    const auto error=correction.utc_microseconds*.000001L+elapsed-wall;
    std::cout<<"Fast same-clock correction "<<error<<" s, timing radius "
             <<correction.uncertainty_seconds<<" s\n";
    require(std::abs(error)<=.75L,"Fast time loopback error exceeded 0.75 s");
}
int main(int argc,char** argv) {
    try {
        const std::string_view command=argc>1?argv[1]:"";
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        if(const auto status=fast_ui::handle_clock_command(argc,argv))return *status;
        if(argc==2&&command=="--fast-receive-time-permission-live") {
            datapump::gui::local_access::start();
            struct Cleanup { ~Cleanup(){datapump::gui::local_access::shutdown();} } cleanup;
            fast_ui::system_clock_control().check({});
            std::cout<<"Linux built-in Receive time clock check passed\n";
            return 0;
        }
#endif
        const bool keyless_time=command=="--fast-receive-time-live-keyless";
        if(command=="--fast-receive-time-live"||command=="--fast-receive-time-live-marked"||keyless_time) {
            require(argc<=4&&((argc==2&&!keyless_time)||(argc>=3&&std::string_view(argv[2])=="44100")),
                "Specify 44100 before an optional device name. The keyless case requires 44100.");
            fast_live_receive_time(command!="--fast-receive-time-live",argc>=3?44100U:0U,
                argc==4?argv[3]:"default",keyless_time);
            return 0;
        }
        if(command=="--fast-receive-time-acoustic") {
            require(argc>=6&&argc<=8,
                "Specify profile, security, tape mark and rate, with optional audio mode and full-profile noise");
            const std::string_view profile=argv[2],security=argv[3],mark=argv[4],rate=argv[5];
            const std::string_view mode=argc>=7?argv[6]:"exclusive";
            const bool full_noise=argc==8;
            require((profile=="short"||profile=="full")&&(security=="authenticated"||security=="keyless")&&
                    (mark=="marked"||mark=="unmarked")&&(rate=="44100"||rate=="48000")&&
                    (mode=="shared"||mode=="exclusive")&&
                    (!full_noise||(profile=="full"&&std::string_view(argv[7])=="noise")),
                "Invalid Fast acoustic Receive time configuration");
            fast_live_receive_time(mark=="marked",rate=="44100"?44100U:48000U,"default",security=="keyless",
                profile=="short"?fast::Channel::acoustic_short:fast::Channel::acoustic,mode=="exclusive",full_noise);
            return 0;
        }
        if((argc==2||argc==3)&&command=="--fast-bulk-tape-time-first-suite") {
            const auto timeout=argc==3?std::stoi(argv[2]):180;
            require(timeout>0,"Acoustic first suite case wall limit must be positive");
            theme::apply_palette();
            fast_live_loopback("acoustic-bulk-tape-time","100","25",false,"none",
                static_cast<unsigned>(timeout),true,true);
            return 0;
        }
        if((argc==2||argc==3)&&(command=="--fast-short-live-suite"||command=="--fast-bulk-live-suite")) {
            const bool bulk=command=="--fast-bulk-live-suite";
            const auto timeout=argc==3?std::stoi(argv[2]):bulk?10800:7200;
            require(timeout>0,"Acoustic suite wall limit must be positive");
            theme::apply_palette();
            fast_live_loopback(bulk?"acoustic-bulk-auto":"acoustic-short-auto","100",{},false,{},
                static_cast<unsigned>(timeout),true);
            return 0;
        }
        if((argc==2||argc==3)&&(command=="--fast-short-expected-matrix"||command=="--fast-bulk-expected-matrix")) {
            const auto scenario=command=="--fast-bulk-expected-matrix"?"acoustic-bulk-auto":"acoustic-short-auto";
            theme::apply_palette();
            fast_live_loopback(scenario,"100",{},true,argc==3?std::string_view(argv[2]):std::string_view{});
            return 0;
        }
        if((argc==4||argc==5)&&(command=="--fast-short-live"||command=="--fast-bulk-live")) {
            const auto scenario=command=="--fast-bulk-live"?"acoustic-bulk-auto":"acoustic-short-auto";
            const auto timeout=argc==5?std::stoi(argv[4]):1305;
            require(timeout>0,"Acoustic matrix wall limit must be positive");
            theme::apply_palette();
            fast_live_loopback(scenario,"100",argv[3],false,argv[2],static_cast<unsigned>(timeout));
            return 0;
        }
        if((argc==5||argc==6)&&command=="--fast-wire-live") {
            const auto timeout=std::stoul(argv[4]);
            const auto file_size=argc==6?std::stoull(argv[5]):0;
            require(timeout>0&&timeout<=1500,"Cable loopback wall limit must be within 1–1500 seconds");
            require(file_size<=8*1024*1024,"Cable test attachment exceeds 8 MiB");
            theme::apply_palette();
            fast_live_loopback("wire-clean",argv[3],argv[2],false,{},static_cast<unsigned>(timeout),
                false,false,static_cast<std::size_t>(file_size));
            return 0;
        }
        if((argc==2||argc==5)&&(command=="--fast-noise-live"||command=="--fast-noise-live-auth"||
                                command=="--fast-noise-live-unkeyed")) {
            const auto gain=argc==5?std::string_view(argv[2]):std::string_view("100");
            const auto expected=argc==5?std::string_view(argv[3]):std::string_view("generous:50");
            const auto timeout=argc==5?std::stoul(argv[4]):120UL;
            require(timeout>0&&timeout<=1500,"Noise loopback wall limit must be within 1–1500 seconds");
            theme::apply_palette();
            fast_live_loopback("wire-clean",gain,expected,false,{},static_cast<unsigned>(timeout),
                false,false,0,command=="--fast-noise-live-auth"?NoiseCheck::authenticated:
                    command=="--fast-noise-live-unkeyed"?NoiseCheck::unkeyed:NoiseCheck::public_zero);
            return 0;
        }
        if((argc==2||argc==3)&&command=="--fast-wire-live-suite") {
            const auto timeout=argc==3?std::stoul(argv[2]):1200;
            require(timeout>0&&timeout<=1500,"Cable suite wall limit must be within 1–1500 seconds");
            const auto tested=std::to_string(static_cast<int>(fast::default_expected_snr(fast::Channel::wire)));
            theme::apply_palette();
            fast_live_loopback("wire-clean","100",tested,false,{},static_cast<unsigned>(timeout),true);
            return 0;
        }
        if((argc==2||argc==3)&&command=="--fast-bulk-tape-time-loopback") {
            const auto timeout=argc==3?std::stoi(argv[2]):180;
            require(timeout>0,"Acoustic tape-time loopback wall limit must be positive");
            theme::apply_palette();
            fast_live_loopback("acoustic-bulk-tape-time","100","25",false,"none",static_cast<unsigned>(timeout));
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--fast-short-worst-expected") {
            theme::apply_palette();
            fast_live_loopback("acoustic-short-aurora-worst","100",{},true);
            fast_live_loopback("acoustic-short-worst","100",{},true);
            return 0;
        }
        if(argc>=2&&argc<=5&&std::string_view(argv[1])=="--fast-live-loopback") {
            theme::apply_palette();
            fast_live_loopback(argc>=3?std::string_view(argv[2]):std::string_view("acoustic-short"),
                argc>=4?std::string_view(argv[3]):std::string_view("30"),
                argc>=5?std::string_view(argv[4]):std::string_view{});return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--fast-live-acoustic-peer") {
            theme::apply_palette();fast_live_acoustic_peer();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--screensaver") {
            theme::apply_palette();screensaver_presentation();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--tunnel-pointer") {
            theme::apply_palette();tunnel_planetarium_native_drag_reanchors();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--recovery") {
            theme::apply_palette();recovery_presentation();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--transceiver") {
            theme::apply_palette();transceiver_bar();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--bitmap-pointer") {
            theme::apply_palette();styled_transcript_and_pointer();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--fast-mode") {
            theme::apply_palette();fast_mode_visibility();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--fast-receive-time-layout") {
            theme::apply_palette();fast_receive_time_layout();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--choice-presentation") {
            theme::apply_palette();menus();developer_mode_visibility();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--matrix-workspace-visibility") {
            theme::apply_palette();matrix_workspace_visibility();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--matrix-suite-scrolling") {
            theme::apply_palette();matrix_suite_scrolling();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--disabled-text") {
            theme::apply_palette();disabled_editor_presentation();return 0;
        }
        if(argc==2&&command=="--disabled-transmit-tooltip") {
            theme::apply_palette();disabled_transmit_tooltip();return 0;
        }
        if(argc==2&&command=="--legacy-corrections") {
            theme::apply_palette();legacy_correction_copy();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--legacy-presentation") {
            legacy_satellite_wheel();styled_transcript_and_pointer();legacy_signed_copy_visibility();detached_monitor_lifecycle();momentary_actions();practice_key_presentation();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--layout-lifecycle") {
            theme::apply_palette();layout_lifecycle();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--repeatable-clicks") {
            theme::apply_palette();repeatable_clicks();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--inline-document-editor") {
            theme::apply_palette();inline_document_editor();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--shared-overlay") {
            theme::apply_palette();shared_overlay_controls();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--extension-controls") {
            theme::apply_palette();extension_controls();policy_lifecycle();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--expanded-hover") {
            theme::apply_palette();expanded_bitmap_hover_repaint();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--expanded-clicks") {
            theme::apply_palette();expanded_bitmap_clicks();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--message-copy") {
            theme::apply_palette();matrix_received_copy();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--matrix-labels") {
            theme::apply_palette();matrix_bits_labels();return 0;
        }
        if(argc!=1)throw std::runtime_error("Unknown FLTK adapter probe");
        theme::apply_palette();
        using Probe=std::pair<const char*,void(*)()>;
        const std::array probes{
            Probe{"palette_roles",palette_roles},
            Probe{"menus",menus},Probe{"generic_gestures_and_bitmaps",generic_gestures_and_bitmaps},
            Probe{"editor_cursor_requests",editor_cursor_requests},Probe{"editor_history_requests",editor_history_requests},
            Probe{"disabled_editor_presentation",disabled_editor_presentation},
            Probe{"disabled_transmit_tooltip",disabled_transmit_tooltip},
            Probe{"screensaver_presentation",screensaver_presentation},
            Probe{"tunnel_planetarium_native_drag_reanchors",tunnel_planetarium_native_drag_reanchors},
            Probe{"recovery_presentation",recovery_presentation},
            Probe{"transceiver_bar",transceiver_bar},
            Probe{"styled_transcript_and_pointer",styled_transcript_and_pointer},
            Probe{"detached_monitor_lifecycle",detached_monitor_lifecycle},Probe{"legacy_satellite_wheel",legacy_satellite_wheel},
            Probe{"momentary_actions",momentary_actions},
            Probe{"practice_key_presentation",practice_key_presentation},
            Probe{"editors_and_records",editors_and_records},Probe{"clipboard",clipboard},
            Probe{"matrix_received_copy",matrix_received_copy},
            Probe{"clipboard_shortcuts",clipboard_shortcuts},Probe{"legacy_correction_copy",legacy_correction_copy},Probe{"prompts",prompts},
            Probe{"fast_mode_visibility",fast_mode_visibility},Probe{"fast_receive_time_layout",fast_receive_time_layout},
            Probe{"developer_mode_visibility",developer_mode_visibility},
            Probe{"matrix_workspace_visibility",matrix_workspace_visibility},Probe{"matrix_suite_scrolling",matrix_suite_scrolling},
            Probe{"tab_clicks",tab_clicks},Probe{"repeatable_clicks",repeatable_clicks},
            Probe{"expanded_bitmap_clicks",expanded_bitmap_clicks},Probe{"expanded_bitmap_hover_repaint",expanded_bitmap_hover_repaint},
            Probe{"shared_overlay_controls",shared_overlay_controls},Probe{"extension_controls",extension_controls},
            Probe{"inline_document_editor",inline_document_editor},Probe{"layout_lifecycle",layout_lifecycle},
            Probe{"policy_lifecycle",policy_lifecycle},Probe{"popup_polling_and_document_layout",popup_polling_and_document_layout},
            Probe{"matrix_bits_labels",matrix_bits_labels}};
        for(const auto& [name,probe]:probes){std::cout<<"FLTK adapter: "<<name<<std::endl;probe();}
        std::cout<<"FLTK generic adapter checks passed: menus, tab clicks, repeatable clicks, expanded bitmaps, atomic UTF-8 edits, records, native clipboard, modal prompts, popup polling, document margins, Matrix bits labels and shared extensions.\n";return 0;}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
