#include "application.hpp"
#include "bitmap_gesture.hpp"
#include "binding_state.hpp"
#include "presentation_palette.hpp"
#include "backend_fltk_document.hpp"
#include "bitmap_fltk.hpp"
#include "theme_fltk.hpp"
#include "text_policy.hpp"
#include "control_interactions.hpp"
#include "record_interactions.hpp"
#include "service_queue.hpp"
#include "chrome_layout.hpp"
#include "control_layout.hpp"
#include "record_scroll.hpp"
#include "record_reconciliation.hpp"
#include <stdexcept>
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Preferences.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Input_Choice.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Scrollbar.H>
#include <FL/Fl_Text_Editor.H>
#include <FL/Fl_Tooltip.H>
#include <FL/filename.H>
#include <FL/fl_draw.H>
#include <FL/fl_utf8.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {
using namespace datapump;
using namespace datapump::gui;
namespace ui=datapump::gui::ui;
using Clock=std::chrono::steady_clock;

std::string buffer_text(const Fl_Text_Buffer& buffer) {
    std::unique_ptr<char,decltype(&std::free)> value(buffer.text(),std::free);
    return value?std::string(value.get()):std::string{};
}
// Menu construction must never interpret a model label as FLTK syntax. Unique
// temporary labels avoid merging duplicate names; replacement is literal.
std::string menu_text(const std::string& text) {
    std::string result;for(char c:text) {if(c=='&')result+='&';result+=c;}return result;
}
// Native menu storage retains escaped ampersands to disable FLTK shortcuts;
// native drawing receives literal text and never interprets @ as a symbol.
std::string literal_menu_text(const char* value) {
    std::string result;for(std::size_t i=0;value&&value[i];++i) {
        result+=value[i];if(value[i]=='&'&&value[i+1]=='&')++i;
    }
    return result;
}
void draw_literal_label(const Fl_Label* label,int x,int y,int width,int height,Fl_Align align) {
    const auto shortcut=fl_draw_shortcut;fl_draw_shortcut=0;
    fl_font(label->font,label->size);fl_color(theme::label_foreground(label->color));
    fl_draw(label->value?label->value:"",x,y,width,height,align,nullptr,0);
    fl_draw_shortcut=shortcut;
}
void measure_literal_label(const Fl_Label* label,int& width,int& height) {
    const auto shortcut=fl_draw_shortcut;fl_draw_shortcut=0;
    fl_font(label->font,label->size);fl_measure(label->value?label->value:"",width,height,0);
    fl_draw_shortcut=shortcut;
}
void draw_literal_menu_label(const Fl_Label* label,int x,int y,int width,int height,Fl_Align align) {
    auto native=*label;const auto text=literal_menu_text(label->value);native.value=text.c_str();
    draw_literal_label(&native,x,y,width,height,align);
}
void draw_disabled_menu_label(const Fl_Label* label,int x,int y,int width,int height,Fl_Align align) {
    auto native=*label;native.color=theme::fltk_color(theme::WidgetRole::disabled_text);
    draw_literal_menu_label(&native,x,y,width,height,align);
}
void draw_discouraged_menu_label(const Fl_Label* label,int x,int y,int width,int height,Fl_Align align) {
    auto native=*label;native.color=theme::fltk_color(theme::discouraged_rgb(theme::color_enabled));
    draw_literal_menu_label(&native,x,y,width,height,align);
}
void measure_literal_menu_label(const Fl_Label* label,int& width,int& height) {
    auto native=*label;const auto text=literal_menu_text(label->value);native.value=text.c_str();
    measure_literal_label(&native,width,height);
}
Fl_Labeltype literal_label_type(bool menu=false,bool disabled=false,ui::TextTone tone=ui::TextTone::normal) {
    static const bool registered=[] {
        Fl::set_labeltype(FL_FREE_LABELTYPE,draw_literal_label,measure_literal_label);
        Fl::set_labeltype(static_cast<Fl_Labeltype>(FL_FREE_LABELTYPE+1),draw_literal_menu_label,measure_literal_menu_label);
        Fl::set_labeltype(static_cast<Fl_Labeltype>(FL_FREE_LABELTYPE+2),draw_disabled_menu_label,measure_literal_menu_label);
        Fl::set_labeltype(static_cast<Fl_Labeltype>(FL_FREE_LABELTYPE+3),draw_discouraged_menu_label,measure_literal_menu_label);return true;
    }();
    (void)registered;return static_cast<Fl_Labeltype>(FL_FREE_LABELTYPE+(menu?(disabled?2:tone==ui::TextTone::discouraged?3:1):0));
}
void populate(Fl_Menu_& menu,const std::vector<ui::Option>& options) {
    menu.clear();
    for(std::size_t i=0;i<options.size();++i)menu.add(std::to_string(i).c_str(),0,nullptr);
    for(std::size_t i=0;i<options.size();++i) {
        menu.replace(static_cast<int>(i),menu_text(options[i].label).c_str());
        menu.mode(static_cast<int>(i),options[i].enabled?0:FL_MENU_INACTIVE);
    }
    // add()/replace() above allocate mutable private menu storage.
    auto* items=const_cast<Fl_Menu_Item*>(menu.menu_end());
    for(std::size_t i=0;i<options.size();++i) {
        items[i].labeltype(literal_label_type(true,!options[i].enabled,options[i].text_tone));
        items[i].labelcolor(theme::fltk_color(theme::choice_text_rgb(options[i].text_tone,theme::color_enabled,options[i].enabled)));
    }
}
// FLTK owns its popup loop, monitor fitting and selected-row positioning; the
// shared layout supplies the application's width and horizontal anchor.
bool popup_activation(Fl_Widget& widget,int event) {
    return event==FL_PUSH ||
        (event==FL_KEYBOARD&&Fl::event_key()==' '&&!(Fl::event_state()&(FL_SHIFT|FL_CTRL|FL_ALT|FL_META))) ||
        (event==FL_SHORTCUT&&widget.Fl_Widget::test_shortcut());
}
const Fl_Menu_Item* native_popup(Fl_Menu_& widget,bool selected,bool prefer_upward) {
    widget.menu_end();if(!widget.menu()||!widget.menu()->text)return nullptr;
    const auto layout=ui::popup_layout({widget.x(),widget.y(),widget.w(),widget.h()},
        widget.window()?widget.window()->w():ui::default_width,prefer_upward);
    // pulldown has no direction argument: FLTK's selected-row positioning and
    // monitor fitting take precedence over the retained upward preference.
    Fl_Widget_Tracker tracker(&widget);
    const auto* item=widget.menu()->pulldown(widget.x()+layout.left,widget.y(),layout.width,widget.h(),selected?widget.mvalue():nullptr,&widget);
    if(tracker.exists()&&item&&!item->submenu()) {if(item!=widget.mvalue())widget.redraw();widget.picked(item);}
    return item;
}
class NativeMenuButton : public Fl_Menu_Button {
public:
    using Fl_Menu_Button::Fl_Menu_Button;
    bool popup_upward=false;
    const Fl_Menu_Item* popup() {
        if(type()||!box())return Fl_Menu_Button::popup();
        pressed_menu_button_=this;redraw();Fl_Widget_Tracker tracker(this);
        const auto* item=native_popup(*this,false,popup_upward);pressed_menu_button_=nullptr;
        if(tracker.exists())redraw();
        return item;
    }
    int handle(int event) override {
        if(!type()&&box()&&menu()&&menu()->text&&popup_activation(*this,event)) {
            if(Fl::visible_focus())Fl::focus(this);
            popup();return 1;
        }
        return Fl_Menu_Button::handle(event);
    }
};
class NativeChoice : public Fl_Choice {
public:
    NativeChoice():Fl_Choice(0,0,1,1) {}
    bool popup_upward=false;
    const std::string& display_text() const {return display_text_;}
    void apply_display(const std::string& value) {if(display_text_!=value){display_text_=value;redraw();}}
    const Fl_Menu_Item* popup() {return native_popup(*this,true,popup_upward);}
    int handle(int event) override {
        if(event==FL_ENTER||event==FL_LEAVE||event==FL_FOCUS||event==FL_UNFOCUS)redraw();
        if(menu()&&menu()->text&&popup_activation(*this,event)) {
            if(Fl::visible_focus())Fl::focus(this);
            popup();return 1;
        }
        return Fl_Choice::handle(event);
    }
private:
    std::string display_text_;
    void draw() override {
        theme::DrawStyle style(*this);
        Fl_Choice::draw();
        if(display_text_.empty()&&mvalue())return;
        const auto* text=display_text_.empty()?ui::choice_placeholder:display_text_.c_str();
        // Keep the native selector and its saved menu index intact. Only its
        // visible value is overridden; enabled choices remain interactive.
        const auto frame=Fl::scheme()?FL_UP_BOX:FL_DOWN_BOX;
        const int dx=Fl::box_dx(frame),dy=Fl::box_dy(frame);
        const int left=x()+dx,top=y()+dy+1,width=std::max(1,w()-20-2*dx),height=std::max(1,h()-2*dy-2);
        fl_push_clip(left,top,width,height);fl_color(color());fl_rectf(left,top,width,height);
        fl_color(active_r()?textcolor():theme::fltk_color(theme::WidgetRole::disabled_text));fl_font(textfont(),textsize());
        fl_draw(text,left+3,top,width-6,height,FL_ALIGN_LEFT|FL_ALIGN_INSIDE,nullptr,0);
        fl_pop_clip();
    }
};

class NativeCheckbox : public theme::Widget<Fl_Check_Button> {
public:
    using theme::Widget<Fl_Check_Button>::Widget;
private:
    void draw() override {
        theme::DrawStyle style(*this);const auto geometry=ui::checkbox_layout(w(),h());
        const auto& box=geometry.box;const auto& label=geometry.label;
        fl_push_clip(x(),y(),w(),h());
        if(ui::drawable(box)) {
            const auto fill=Fl::pushed()==this?theme::WidgetRole::hover:value()?theme::WidgetRole::checked:theme::WidgetRole::canvas;
            draw_box(FL_DOWN_BOX,x()+box.x,y()+box.y,box.w,box.h,theme::fltk_color(fill));
            if(value()&&box.w>2&&box.h>2)
                fl_draw_check(Fl_Rect(x()+box.x+1,y()+box.y+1,box.w-2,box.h-2),
                    theme::fltk_color(active_r()?theme::WidgetRole::checked_text:theme::WidgetRole::disabled_text));
        }
        if(ui::drawable(label))draw_label(x()+label.x,y()+label.y,label.w,label.h,FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
        fl_pop_clip();
    }
};

// A momentary action follows the physical press, including a release outside
// the control. Keep keyboard and pointer ownership separate so key repeat or
// an unrelated mouse release cannot create extra edges.
class NativeMomentaryButton : public theme::Widget<Fl_Button> {
public:
    using theme::Widget<Fl_Button>::Widget;
    std::function<void(bool)> edge;
    void release_key() {
        if(!owner_)return;
        owner_=0;value(0);redraw();
        if(edge)edge(false);
    }
    int handle(int event) override {
        if(event==FL_UNFOCUS||event==FL_HIDE||event==FL_DEACTIVATE) {
            release_key();
            return theme::Widget<Fl_Button>::handle(event);
        }
        if(event==FL_PUSH&&Fl::event_button()==FL_LEFT_MOUSE&&active_r()&&Fl::event_inside(this)) {
            take_focus();press(1);return 1;
        }
        if(event==FL_RELEASE&&Fl::event_button()==FL_LEFT_MOUSE&&owner_==1) {
            release_key();return 1;
        }
        if((event==FL_KEYDOWN||event==FL_KEYUP)&&Fl::event_key()==' ') {
            if(event==FL_KEYUP&&owner_==2) {release_key();return 1;}
            if(!(Fl::event_state()&(FL_CTRL|FL_ALT|FL_META|FL_SHIFT))) {
                if(event==FL_KEYDOWN&&active_r()&&Fl::focus()==this)press(2);
                return 1;
            }
        }
        if(event==FL_DRAG&&owner_==1)return 1;
        return theme::Widget<Fl_Button>::handle(event);
    }
private:
    int owner_=0;
    void press(int owner) {
        if(owner_)return;
        owner_=owner;value(1);redraw();
        if(edge)edge(true);
    }
};

class NativeControlGroup : public Fl_Group {
public:
    explicit NativeControlGroup(const ui::Control& control):Fl_Group(0,0,1,1),control_(control) {}
    std::function<void(ui::Command)> dispatch;
    int handle(int event) override {
        // FLTK makes a second wheel pass over siblings outside the pointer.
        // A list that fits should yield to its page, never to an unrelated
        // editor or the Legacy waterfall's history scrollbar.
        if(event==FL_MOUSEWHEEL&&!Fl::event_inside(this))return 0;
        if(active_r()&&dispatch) {
            if(event==FL_PUSH&&Fl::event_button()==FL_RIGHT_MOUSE&&Fl::event_inside(this)&&
               interactions_.right_pointer(control_).dispatch(dispatch))return 1;
            if(event==FL_PUSH&&Fl::event_button()==FL_LEFT_MOUSE&&Fl::event_inside(this)&&
               control_.kind!=ui::Kind::scrollbar&&
               !control_.pointer_coordinates&&
               (control_.click!=ui::Command::none||control_.double_click!=ui::Command::none)) {
                if(interactions_.pointer(control_,static_cast<float>(Fl::event_x()),static_cast<float>(Fl::event_y())).dispatch(dispatch))return 1;
            }
            if(event==FL_MOUSEWHEEL&&
               ui::ControlInteractions::wheel(control_,-Fl::event_dy(),Fl::event_ctrl()).dispatch(dispatch))return 1;
        }
        return Fl_Group::handle(event);
    }
private:
    const ui::Control& control_;
    ui::ControlInteractions interactions_;
};
class NativeEditor : public Fl_Text_Editor {
public:
    NativeEditor():Fl_Text_Editor(0,0,1,1) {
        buffer(&buffer_);wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS,0);
        textfont(theme::font);
        // FLTK's default paste binding deletes the selection before the
        // clipboard arrives. Keep it intact until our atomic FL_PASTE edit
        // has validated the replacement and its byte limit.
        const auto request_paste=[](int,Fl_Text_Editor* editor){Fl::paste(*editor,1);return 1;};
        add_key_binding('v',FL_CTRL,request_paste);
        if(FL_COMMAND!=FL_CTRL)add_key_binding('v',FL_COMMAND,request_paste);
        add_key_binding(FL_Insert,FL_SHIFT,request_paste);
        buffer_.add_modify_callback([](int,int inserted,int deleted,int,const char*,void* context) {
            auto& self=*static_cast<NativeEditor*>(context);
            if(inserted||deleted)self.invalidate_hover();
            if(!self.applying_&&(inserted||deleted)&&self.changed)self.changed(buffer_text(self.buffer_));
        },this);
    }
    ~NativeEditor() override {highlight_data(nullptr,nullptr,0,0,nullptr,nullptr);buffer(nullptr);}
    std::function<void(std::string)> changed;
    std::function<void()> synchronize;
    std::function<void()> focus_received;
    std::function<bool(bool,bool)> submit;
    std::function<void(std::size_t,std::uint64_t)> hovered;
    std::size_t byte_limit=1024*1024;
    bool read_only=false;
    std::function<void(std::string)> error;
    bool paste(std::string_view text) {
        if(read_only)return false;
        int start=insert_position(),end=start;buffer_.selection_position(&start,&end);
        const auto edit=propose(text,start,end);if(!edit)return false;
        const std::string inserted(text);buffer_.replace(edit.start,edit.end,inserted.c_str(),static_cast<int>(inserted.size()));
        buffer_.unselect();insert_position(edit.cursor);show_insert_position();return true;
    }
    void resize(int left,int top,int width,int height) override {
        if(left!=x()||top!=y()||width!=w()||height!=h())invalidate_hover();
        Fl_Text_Editor::resize(left,top,width,height);
    }
    void apply(const std::string& text,std::uint64_t cursor_end_revision=0,std::uint64_t history_revision=0) {
        const bool clear_history=history_revision&&history_revision!=history_revision_;
        if(clear_history)history_revision_=history_revision;
        if(clear_history||buffer_text(buffer_)!=text) {
            invalidate_hover();
            const auto cursor=insert_position(),top=mTopLineNum,horizontal=mHorizOffset;
            int start=0,end=0;const bool selected=buffer_.selection_position(&start,&end)!=0;
            // Fl_Text_Buffer::text also clears its undo and redo stacks. An
            // explicit history request must run even after a native clear has
            // already installed the same empty string locally.
            applying_=true;buffer_.text(text.c_str());
            const auto clamp=[&](int position){return ui::text_boundary(text,position);};
            insert_position(clamp(cursor));if(selected)buffer_.select(clamp(start),clamp(end));
            scroll(top,horizontal);applying_=false;
        }
        if(cursor_end_revision&&cursor_end_revision!=cursor_end_revision_) {
            invalidate_hover();
            cursor_end_revision_=cursor_end_revision;
            buffer_.unselect();insert_position(static_cast<int>(text.size()));show_insert_position();
        }
    }
    void apply_styles(bool enabled,const std::vector<ui::TextSpan>& spans) {
        if(!enabled&&!styled_)return;
        const bool size_changed=style_size_!=textsize();
        if(styled_==enabled&&spans_==spans&&!size_changed&&style_buffer_.length()==buffer_.length())return;
        invalidate_hover();
        styled_=enabled;spans_=spans;style_size_=textsize();
        if(!styled_) {
            highlight_data(nullptr,nullptr,0,0,nullptr,nullptr);style_buffer_.text("");redraw();return;
        }
        std::string styles(static_cast<std::size_t>(buffer_.length()),'A');
        for(const auto& span:spans_) {
            const auto begin=std::min(span.begin,styles.size()),end=std::min(span.end,styles.size());
            if(begin>=end)continue;
            const char style=span.sos?'D':span.transmitted?(span.key.empty()?'E':'F'):span.key.empty()?'B':'C';
            std::fill(styles.begin()+static_cast<std::ptrdiff_t>(begin),styles.begin()+static_cast<std::ptrdiff_t>(end),style);
        }
        style_table_[0]={theme::fltk_color(theme::WidgetRole::data),textfont(),textsize(),0,theme::fltk_color(theme::auth_background)};
        style_table_[1]={theme::fltk_color(theme::unsigned_text),textfont(),textsize(),Fl_Text_Display::ATTR_BGCOLOR,theme::fltk_color(theme::auth_background)};
        style_table_[2]={theme::fltk_color(theme::auth_text),textfont(),textsize(),Fl_Text_Display::ATTR_BGCOLOR,theme::fltk_color(theme::auth_background)};
        style_table_[3]={theme::fltk_color(theme::sos_text),textfont(),textsize(),Fl_Text_Display::ATTR_BGCOLOR,theme::fltk_color(theme::auth_background)};
        style_table_[4]={theme::fltk_color(theme::transmitted_text),textfont(),textsize(),Fl_Text_Display::ATTR_BGCOLOR,theme::fltk_color(theme::auth_background)};
        style_table_[5]=style_table_[4];
        // Install matching lengths before FLTK measures wrapping or requests
        // style bytes while redisplaying the new transcript.
        style_buffer_.text(styles.c_str());
        highlight_data(&style_buffer_,style_table_.data(),static_cast<int>(style_table_.size()),0,nullptr,nullptr);
        redraw();
    }
    int handle(int event) override {
        if(event==FL_FOCUS&&focus_received)focus_received();
        if(synchronize&&(event==FL_KEYDOWN||event==FL_PASTE||event==FL_SHORTCUT||event==FL_PUSH))synchronize();
        if(hovered&&active_r()&&hover_painted_&&painted_text_revision_==cursor_end_revision_&&
           painted_text_bounds_==std::array{x(),y(),w(),h()}&&
           painted_text_font_==std::array<int,2>{textfont(),textsize()}&&
           painted_view_==std::array{mFirstChar,mLastChar,mHorizOffset,mTopLineNum,mHorizOffsetHint,mTopLineNumHint}&&
           (event==FL_MOVE||event==FL_ENTER)) {
            const int px=Fl::event_x(),py=Fl::event_y();
            if(px>=text_area.x&&py>=text_area.y&&px<text_area.x+text_area.w&&py<text_area.y+text_area.h) {
                const int position=xy_to_position(px,py,CHARACTER_POS);
                if(position>=0&&position<buffer_.length()&&buffer_.byte_at(position)!='\n') {
                    int left=0,top=0;
                    if(position_to_xy(position,&left,&top)) {
                        const int end=buffer_.next_char(position);
                        std::unique_ptr<char,decltype(&std::free)> glyph(buffer_.text_range(position,end),std::free);
                        fl_font(textfont(),textsize());
                        const int width=static_cast<int>(std::ceil(fl_width(glyph.get(),end-position)));
                        if(px>=left&&px<left+width&&py>=top&&py<top+mMaxsize)
                            hovered(static_cast<std::size_t>(position),painted_text_revision_);
                    }
                }
            }
        }
        if(read_only) {
            if(event==FL_PASTE)return 1;
            if(event==FL_KEYDOWN&&(Fl::event_state()&(FL_CTRL|FL_COMMAND))) {
                if(Fl::event_key()=='c')return kf_copy(0,this);
                if(Fl::event_key()=='a') {buffer_.select(0,buffer_.length());return 1;}
            }
            return Fl_Text_Display::handle(event);
        }
        if(event==FL_PASTE) {
            if(!Fl::event_text()) {if(error)error("Clipboard text is unavailable");return 1;}
            paste({Fl::event_text(),static_cast<std::size_t>(Fl::event_length())});return 1;
        }
        if(event==FL_KEYDOWN&&(Fl::event_key()==FL_Enter||Fl::event_key()==FL_KP_Enter)&&submit &&
           submit((Fl::event_state()&FL_CTRL)!=0,(Fl::event_state()&FL_SHIFT)!=0))return 1;
        if(event==FL_KEYDOWN&&!(Fl::event_state()&(FL_CTRL|FL_ALT|FL_META))) {
            std::string_view inserted;
            if(Fl::event_key()==FL_Enter||Fl::event_key()==FL_KP_Enter)inserted="\n";
            else if(Fl::event_key()==FL_Tab&&!tab_nav())inserted="\t";
            else if(Fl::event_length()>0&&static_cast<unsigned char>(Fl::event_text()[0])>=32)inserted={Fl::event_text(),static_cast<std::size_t>(Fl::event_length())};
            int start=insert_position(),end=start;buffer_.selection_position(&start,&end);
            if(!inserted.empty()&&!propose(inserted,start,end))return 1;
        }
        return Fl_Text_Editor::handle(event);
    }
private:
    void draw() override {
        hover_painted_=false;
        const auto generation=hover_generation_,revision=cursor_end_revision_;
        const std::array bounds{x(),y(),w(),h()};
        theme::DrawStyle style(*this);Fl_Text_Editor::draw();
        if(styled_&&active_r()) {
            fl_push_clip(text_area.x,text_area.y,text_area.w,text_area.h);
            fl_font(textfont(),textsize());
            for(const auto& span:spans_) {
                if(span.sos||span.key.empty())continue;
                const int begin=std::max(mFirstChar,static_cast<int>(std::min(span.begin,static_cast<std::size_t>(buffer_.length()))));
                const int end=std::min(mLastChar+1,static_cast<int>(std::min(span.end,static_cast<std::size_t>(buffer_.length()))));
                for(int position=begin;position<end;) {
                    const int next=buffer_.next_char(position);
                    if(next<=position)break;
                    int left=0,top=0;
                    if(buffer_.byte_at(position)!='\n'&&buffer_.byte_at(position)!='\t'&&position_to_xy(position,&left,&top)) {
                        std::unique_ptr<char,decltype(&std::free)> glyph(buffer_.text_range(position,next),std::free);
                        const int baseline=top+mMaxsize-fl_descent();
                        fl_color(theme::fltk_color(theme::auth_outline));
                        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)
                            if(dx||dy)fl_draw(glyph.get(),next-position,left+dx,baseline+dy);
                        fl_color(theme::fltk_color(span.transmitted?theme::transmitted_text:theme::auth_text));
                        fl_draw(glyph.get(),next-position,left,baseline);
                    }
                    position=next;
                }
            }
            fl_pop_clip();
        }
        if(generation==hover_generation_&&bounds==std::array{x(),y(),w(),h()}) {
            painted_text_revision_=revision;painted_text_bounds_=bounds;
            painted_text_font_={textfont(),textsize()};
            painted_view_={mFirstChar,mLastChar,mHorizOffset,mTopLineNum,mHorizOffsetHint,mTopLineNumHint};
            hover_painted_=true;
        }
    }
    Fl_Text_Buffer buffer_;
    Fl_Text_Buffer style_buffer_;
    std::array<Fl_Text_Display::Style_Table_Entry,6> style_table_{};
    std::vector<ui::TextSpan> spans_;
    bool styled_=false;
    int style_size_=0;
    bool hover_painted_=false;
    std::uint64_t hover_generation_=0,painted_text_revision_=0;
    std::array<int,4> painted_text_bounds_{};
    std::array<int,2> painted_text_font_{};
    std::array<int,6> painted_view_{};
    void invalidate_hover() {hover_painted_=false;++hover_generation_;}
    bool applying_=false;
    std::uint64_t cursor_end_revision_=0;
    std::uint64_t history_revision_=0;
    ui::TextEdit propose(std::string_view inserted,int start,int end) {
        auto edit=ui::text_edit(buffer_text(buffer_),{insert_position(),start,end},inserted,true,byte_limit);
        if(!edit.error.empty()&&error)error(edit.error);
        return edit;
    }
};

class NativeInput : public Fl_Input {
public:
    NativeInput():Fl_Input(0,0,1,1) {}
    std::function<void()> synchronize;
    std::function<void()> focus_received;
    std::function<bool(bool,bool)> submit;
    std::size_t byte_limit=1024*1024;
    std::function<void(std::string)> error;
    void apply_transient(const std::string& text) {
        if(transient_!=text) {transient_=text;redraw();}
    }
    bool showing_transient() const {
        return !transient_.empty()&&Fl::focus()!=this&&active_r()&&input_type()!=FL_HIDDEN_INPUT;
    }
    void apply(const std::string& text,std::uint64_t cursor_end_revision=0,std::uint64_t history_revision=0) {
        const bool clear_history=history_revision&&history_revision!=history_revision_;
        if(clear_history)history_revision_=history_revision;
        if(clear_history||text!=value()) {
            const auto selection=ui::TextSelection{insert_position(),mark(),insert_position()}.clamped(text);
            // Fl_Input::value clears undo/redo even for an unchanged value.
            value(text.c_str());insert_position(selection.cursor,selection.anchor);
        }
        if(cursor_end_revision&&cursor_end_revision!=cursor_end_revision_) {
            cursor_end_revision_=cursor_end_revision;
            insert_position(static_cast<int>(text.size()),static_cast<int>(text.size()));
        }
    }
    bool paste(std::string_view text) {
        if(readonly())return false;
        const auto edit=propose(text);if(!edit)return false;
        const std::string inserted(text);replace(edit.start,edit.end,inserted.c_str(),static_cast<int>(inserted.size()));return true;
    }
    int handle(int event) override {
        if(event==FL_FOCUS&&focus_received)focus_received();
        if(event==FL_FOCUS||event==FL_UNFOCUS)redraw();
        if(synchronize&&(event==FL_KEYDOWN||event==FL_PASTE||event==FL_SHORTCUT||event==FL_PUSH))synchronize();
        if(event==FL_PASTE) {
            if(!Fl::event_text()) {if(error)error("Clipboard text is unavailable");return 1;}
            paste({Fl::event_text(),static_cast<std::size_t>(Fl::event_length())});return 1;
        }
        if(event==FL_KEYDOWN&&(Fl::event_key()==FL_Enter||Fl::event_key()==FL_KP_Enter)&&submit &&
           submit((Fl::event_state()&FL_CTRL)!=0,(Fl::event_state()&FL_SHIFT)!=0))return 1;
        if(event==FL_KEYDOWN&&!(Fl::event_state()&(FL_CTRL|FL_ALT|FL_META))&&Fl::event_length()>0&&
           static_cast<unsigned char>(Fl::event_text()[0])>=32&&!propose({Fl::event_text(),static_cast<std::size_t>(Fl::event_length())}))return 1;
        return Fl_Input::handle(event);
    }
private:
    std::string transient_;
    std::uint64_t cursor_end_revision_=0;
    std::uint64_t history_revision_=0;
    void draw() override {
        theme::DrawStyle style(*this);
        Fl_Input::draw();
        if(!showing_transient())return;
        const auto frame=box();
        const int dx=Fl::box_dx(frame),dy=Fl::box_dy(frame);
        const int left=x()+dx,top=y()+dy,width=std::max(0,w()-Fl::box_dw(frame)),
                  height=std::max(0,h()-Fl::box_dh(frame));
        // Keep the native value, selection and undo history untouched. Focus
        // reveals the configured value before any editing can take place.
        fl_push_clip(left,top,width,height);fl_color(color());fl_rectf(left,top,width,height);
        fl_color(textcolor());fl_font(textfont(),textsize());
        fl_draw(transient_.c_str(),left+3,top,std::max(0,width-6),height,FL_ALIGN_LEFT|FL_ALIGN_INSIDE,nullptr,0);
        fl_pop_clip();
    }
    ui::TextEdit propose(std::string_view inserted) {
        auto edit=ui::text_edit(value(),{insert_position(),mark(),insert_position()},inserted,false,byte_limit);
        if(!edit.error.empty()&&error)error(edit.error);
        return edit;
    }
};

class NativeBitmap : public Fl_Widget {
public:
    NativeBitmap():Fl_Widget(0,0,1,1) {}
    std::function<bool()> key_surface;
    std::function<void(unsigned,unsigned,unsigned,unsigned,bool,std::uint64_t,bool,bool,BitmapPhase)> pointer;
    bool pannable=false;
    bool secondary_pointer=false;
    std::function<void(int)> wheel;
    std::function<void(int,std::uint64_t,unsigned,unsigned,unsigned)> revision_wheel;
    void set(BitmapSource source,std::uint64_t revision=0) {
        display_ready_=false;++generation_;source_=std::move(source);revision_=revision;redraw();
    }
    void resize(int left,int top,int width,int height) override {
        if(left!=x()||top!=y()||width!=w()||height!=h()) {
            cancel_sweep();display_ready_=false;++generation_;pan_.cancel();
        }
        Fl_Widget::resize(left,top,width,height);
    }
    int handle(int event) override {
        const bool pan=pannable;
        if(!pan)pan_.cancel();
        if(event==FL_HIDE||event==FL_DEACTIVATE) {pan_.cancel();cancel_sweep();}
        // The shared gesture owner needs the same backing grid for pointer
        // edges, motion and the wheel, including fractional display scales.
        const auto sample=[&](int origin,int extent) {
            return static_cast<unsigned>(widgets::bitmap_sample_extent(origin,extent,displayed_scale_));
        };
        auto send=[this](auto... args){pointer(args...,BitmapPhase::sample);};
        if(pan&&event==FL_RELEASE&&Fl::event_button()==FL_LEFT_MOUSE) {
            if(pointer&&active_r()&&display_ready_&&displayed_bounds_==std::array{x(),y(),w(),h()}&&
               w()>0&&h()>0&&Fl::event_inside(this)) {
                pan_.release(sample(x(),Fl::event_x()-x()),sample(y(),Fl::event_y()-y()),
                    sample(x(),w()),sample(y(),h()),displayed_revision_,send);
            } else pan_.cancel();
            return 1;
        }
        // Leave the editor on a plot click, even before the first spectrum
        // has been painted. This is independent of coordinate interaction.
        if(event==FL_PUSH&&Fl::event_button()==FL_LEFT_MOUSE&&active_r()&&
           Fl::event_inside(this)&&key_surface&&key_surface()) {
            Fl::focus(this);
            if(!pointer)return 1;
        }
        // Finish a queued paint before targeting its coordinates or applying
        // a wheel step. Only the revision actually displayed may be used.
        const bool stepping=event==FL_MOUSEWHEEL&&revision_wheel&&Fl::event_dy();
        const bool pressing=event==FL_PUSH&&((secondary_pointer&&Fl::event_button()==FL_RIGHT_MOUSE)||
            (revision_wheel&&Fl::event_button()==FL_LEFT_MOUSE));
        const bool releasing=sweeping_&&event==FL_RELEASE&&Fl::event_button()==FL_LEFT_MOUSE;
        if((releasing||(event==FL_LEAVE&&revision_wheel)||((stepping||pressing)&&Fl::event_inside(this)))&&
           active_r()&&!display_ready_)Fl::flush();
        const bool ready=active_r()&&display_ready_&&displayed_bounds_==std::array{x(),y(),w(),h()}&&w()>0&&h()>0;
        if(releasing&&!ready) {cancel_sweep();return 1;}
        if(stepping&&active_r()&&Fl::event_inside(this)) {
            if(ready)revision_wheel(-Fl::event_dy(),displayed_revision_,
                sample(x(),w()),sample(y(),Fl::event_y()-y()),sample(y(),h()));
            return 1;
        }
        if(event==FL_MOUSEWHEEL&&wheel&&active_r()&&Fl::event_inside(this)&&Fl::event_dy()) {
            wheel(Fl::event_dy());return 1;
        }
        if(pointer&&ready) {
            const bool click=event==FL_PUSH&&Fl::event_button()==FL_LEFT_MOUSE;
            const bool right=event==FL_PUSH&&Fl::event_button()==FL_RIGHT_MOUSE&&secondary_pointer;
            const bool drag=event==FL_DRAG&&(Fl::event_state()&FL_BUTTON1);
            const auto width=sample(x(),w()),height=sample(y(),h());
            if(revision_wheel) {
                if(event==FL_LEAVE||(releasing&&!Fl::event_inside(this))) {
                    if(releasing)sweeping_=false;
                    pointer(width,height,width,height,false,displayed_revision_,false,false,
                            releasing?BitmapPhase::release:BitmapPhase::sample);
                    return 1;
                }
                if((click||releasing)&&Fl::event_inside(this)) {
                    // The system can recognize a second click even after
                    // the application's deferred single click has settled.
                    const auto phase=releasing?BitmapPhase::release:
                        Fl::event_clicks()==1?BitmapPhase::reset:BitmapPhase::press;
                    sweeping_=phase==BitmapPhase::press;
                    pointer(sample(x(),Fl::event_x()-x()),sample(y(),Fl::event_y()-y()),width,height,
                            false,displayed_revision_,false,false,phase);
                    return 1;
                }
                if(drag&&!sweeping_)return 1;
            }
            if(pan&&(click||drag)) {
                if(!Fl::event_inside(this)) {pan_.cancel();return 1;}
                const auto px=sample(x(),Fl::event_x()-x()),py=sample(y(),Fl::event_y()-y());
                if(click)pan_.press(px,py,width,height,displayed_revision_,send);
                else pan_.move(px,py,width,height,displayed_revision_,send);
                return 1;
            }
            if(event==FL_MOVE||event==FL_ENTER||click||right||drag) {
                if(Fl::event_inside(this)) {
                    send(sample(x(),Fl::event_x()-x()),sample(y(),Fl::event_y()-y()),
                        width,height,click||right||drag,displayed_revision_,drag,right);
                    return 1;
                }
            }
            if(event==FL_RELEASE&&(Fl::event_button()==FL_LEFT_MOUSE||
               (secondary_pointer&&Fl::event_button()==FL_RIGHT_MOUSE)))return 1;
        }
        return Fl_Widget::handle(event);
    }
    void cancel_sweep() {
        if(!sweeping_)return;
        sweeping_=false;
        const auto width=widgets::bitmap_sample_extent(x(),w(),displayed_scale_);
        const auto height=widgets::bitmap_sample_extent(y(),h(),displayed_scale_);
        if(pointer)pointer(width,height,width,height,false,displayed_revision_,false,false,BitmapPhase::cancel);
    }
private:
    bool sweeping_=false;
    BitmapGesture pan_;
    BitmapSource source_;
    std::uint64_t revision_=0,generation_=0,displayed_revision_=0;
    std::array<int,4> displayed_bounds_{};
    float displayed_scale_=1;
    bool display_ready_=false;
    void draw() override {
        display_ready_=false;
        const auto source=source_;const auto revision=revision_,generation=generation_;
        const std::array bounds{x(),y(),w(),h()};
        if(bounds[2]<=0||bounds[3]<=0)return;
        const float scale=fl_graphics_driver->scale();
        widgets::draw_bitmap(source,bounds[0],bounds[1],bounds[2],bounds[3]);
        // Native input must describe the completed paint. A newly queued
        // source or geometry change is unavailable until it has been drawn.
        if(generation==generation_&&bounds==std::array{x(),y(),w(),h()}) {
            displayed_revision_=revision;displayed_bounds_=bounds;displayed_scale_=scale;display_ready_=true;
        }
    }
};

class NativeScrollbar : public theme::Widget<Fl_Scrollbar> {
public:
    explicit NativeScrollbar(bool prominent=false,bool horizontal=false):theme::Widget<Fl_Scrollbar>(0,0,1,1),prominent_(prominent),horizontal_(horizontal) {
        if(horizontal)type(FL_HORIZONTAL);
        color(theme::fltk_color(theme::WidgetRole::canvas));
        if(prominent_)slider(theme::history_thumb);
        linesize(1);
        when(FL_WHEN_CHANGED);
    }
    std::function<void(int,bool)> changed;
    std::function<void()> end_clicked;
    int wheel_rows=1;
    void apply(const ui::ScrollPosition& scroll) {
        value(scroll.position,scroll.page,0,scroll.maximum+scroll.page);
    }
    bool dragging() const {return dragging_;}
    bool prominent() const {return prominent_;}
    int handle(int event) override {
        const int wheel=horizontal_?(Fl::event_dx()?Fl::event_dx():Fl::event_dy()):Fl::event_dy();
        if(event==FL_MOUSEWHEEL&&(wheel_rows>1||horizontal_)&&changed&&wheel) {
            if(dragging_)return 1;
            value(std::clamp(value()+wheel*wheel_rows,0,static_cast<int>(maximum())));
            changed(value(),false);
            return 1;
        }
        if(event==FL_SHORTCUT)return 0; // Arrow keys belong to the focused editor or scrollbar.
        if(event==FL_FOCUS||event==FL_UNFOCUS) {
            if(event==FL_UNFOCUS&&dragging_) {
                dragging_=false;
                if(changed)changed(value(),false);
            }
            redraw();
            return 1;
        }
        if(event==FL_PUSH) {
            if(Fl::event_button()!=FL_LEFT_MOUSE)return 0;
            take_focus();
            end_pressed_=false;
            const auto arrow=ui::scrollbar_end_arrow({x(),y(),w(),h()},bool(end_clicked));
            if(arrow.h&&Fl::event_inside(arrow.x,arrow.y,arrow.w,arrow.h)) {
                dragging_=false;
                end_pressed_=true;
                end_clicked();
                value(static_cast<int>(maximum()));
                return 1;
            }
            dragging_=true;
            if(changed)changed(value(),true);
        }
        if(end_pressed_&&(event==FL_DRAG||event==FL_RELEASE)) {
            if(event==FL_RELEASE)end_pressed_=false;
            return 1;
        }
        const int previous=value();
        const int handled=theme::Widget<Fl_Scrollbar>::handle(event);
        if(event==FL_RELEASE&&dragging_) {
            dragging_=false;
            if(changed)changed(value(),false);
        } else if(handled&&(event==FL_KEYBOARD||event==FL_MOUSEWHEEL)&&value()==previous) {
            if(changed)changed(value(),false);
        }
        return handled;
    }
private:
    void draw() override {
        if(!prominent_) {theme::Widget<Fl_Scrollbar>::draw();return;}
        // FLTK owns placement, track geometry, dragging and keyboard input.
        const auto arrows=labelcolor();
        labelcolor(theme::fltk_color(theme::WidgetRole::canvas));
        Fl_Scrollbar::draw();
        labelcolor(arrows);
        fl_color(theme::fltk_color(Fl::focus()==this?theme::WidgetRole::focus:theme::WidgetRole::border));
        fl_rect(x(),y(),w(),h());
    }
    bool prominent_=false,horizontal_=false;
    bool dragging_=false,end_pressed_=false;
};

ui::KeyStroke native_key_stroke() {
    ui::Key key=ui::Key::other;
    switch(Fl::event_key()) {
    case FL_Escape:key=ui::Key::escape;break;
    case FL_Enter:case FL_KP_Enter:key=ui::Key::enter;break;
    case ' ':key=ui::Key::space;break;
    case FL_Tab:key=ui::Key::tab;break;
    case FL_Left:key=ui::Key::left;break;
    case FL_Right:key=ui::Key::right;break;
    case FL_Up:key=ui::Key::up;break;
    case FL_Down:key=ui::Key::down;break;
    case FL_BackSpace:key=ui::Key::backspace;break;
    case FL_Delete:key=ui::Key::del;break;
    }
    return {key,(Fl::event_state()&FL_CTRL)!=0,(Fl::event_state()&FL_SHIFT)!=0,(Fl::event_state()&FL_ALT)!=0};
}
class NativeWindow : public Fl_Double_Window {
public:
    NativeWindow(int width,int height):Fl_Double_Window(width,height,ui::window_title()) {
        if(instances_++==0) {previous_dispatch_=Fl::event_dispatch();Fl::event_dispatch(dispatch_event);}
    }
    ~NativeWindow() override {if(--instances_==0)Fl::event_dispatch(previous_dispatch_);}
    std::function<void()> resized;
    std::function<bool(ui::KeyStroke)> key;
    std::function<bool(ui::KeyStroke,bool)> key_edge;
    std::function<void()> release_keys;
    Fl_Widget* overlay=nullptr;
    bool show_background=true;
    void resize(int x,int y,int width,int height) override {
        Fl_Double_Window::resize(x,y,width,height);if(resized)resized();
    }
private:
    inline static unsigned instances_=0;
    inline static Fl_Event_Dispatch previous_dispatch_=nullptr;
    static int dispatch_event(int event,Fl_Window* window) {
        // Intercept policy keys before FLTK delivers them to a focused editor.
        if(auto* native=dynamic_cast<NativeWindow*>(window)) {
            if((event==FL_UNFOCUS||event==FL_HIDE||event==FL_DEACTIVATE)&&native->release_keys)
                native->release_keys();
            // FL_SHORTCUT is a fallback for an unhandled press, never a
            // second physical edge. Only the main window owns these keys.
            // A focused editor owns its navigation keys. Still deliver key-up
            // edges to the keyer so a key held before focus changed is released.
            const auto* input=dynamic_cast<NativeInput*>(Fl::focus());
            const auto* editor=dynamic_cast<NativeEditor*>(Fl::focus());
            const bool editing=(input&&!input->readonly())||(editor&&!editor->read_only);
            if((event==FL_KEYUP||(event==FL_KEYDOWN&&!editing))&&native->key_edge&&
               native->key_edge(native_key_stroke(),event==FL_KEYDOWN))return 1;
            if((event==FL_KEYDOWN||event==FL_SHORTCUT)&&native->key&&native->key(native_key_stroke()))return 1;
        }
        return previous_dispatch_?previous_dispatch_(event,window):Fl::handle_(event,window);
    }
    void draw() override {
        if(!overlay||!overlay->visible()) {Fl_Double_Window::draw();return;}
        if(show_background)Fl_Double_Window::draw();
        // Covered controls may damage their own rectangle between ticks.
        // Always repaint the overlay last, including damage-only native draws.
        draw_child(*overlay);
    }
};

Fl_Color text_color(ui::TextTone tone,bool enabled=true) {
    return theme::fltk_color(theme::text_rgb(tone,theme::color_enabled,enabled));
}
std::string split_wide_record_words(std::string_view label,int width) {
    // FLTK wraps between words. Split a single token that is wider than
    // the cell so it remains readable without widening the browser.
    std::string result;
    result.reserve(label.size());
    while(!label.empty()) {
        const auto word=label.substr(0,label.find_first_of(" \n"));
        if(fl_width(word.data(),static_cast<int>(word.size()))<=width)result+=word;
        else {
            double used=0;
            for(std::size_t i=0;i<word.size();) {
                const auto length=std::min(word.size()-i,static_cast<std::size_t>(fl_utf8len1(word[i])));
                const auto glyph=word.substr(i,length);
                const auto advance=fl_width(glyph.data(),static_cast<int>(glyph.size()));
                if(used>0&&used+advance>width) {result+='\n';used=0;}
                result+=glyph;used+=advance;i+=length;
            }
        }
        label.remove_prefix(word.size());
        if(!label.empty()) {result+=label.front();label.remove_prefix(1);}
    }
    return result;
}
class NativeLiteralText : public Fl_Box {
public:
    NativeLiteralText():Fl_Box(0,0,1,1) {}
private:
    void draw() override {
        theme::DrawStyle style(*this);
        draw_box();fl_color(active_r()?labelcolor():theme::fltk_color(theme::WidgetRole::disabled_text));fl_font(labelfont(),labelsize());
        fl_push_clip(x(),y(),w(),h());
        fl_draw(label()?label():"",x(),y(),w(),h(),align(),nullptr,0);
        fl_pop_clip();
    }
};
// A generic surface shell; controls, layout and key policy come from the same
// declarations and presentation path as the desktop controls.
class NativeOverlay : public Fl_Group {
public:
    NativeOverlay(int width,int height):Fl_Group(0,0,width,height) {end();}
    bool block_background=true;
    int handle(int event) override {
        if(Fl_Group::handle(event))return 1;
        if(event==FL_FOCUS)return 1;
        return block_background&&(event==FL_PUSH||event==FL_RELEASE||event==FL_MOUSEWHEEL||event==FL_DRAG||event==FL_MOVE||event==FL_ENTER);
    }
};

class NativeRecords : public Fl_Scroll {
    struct Row : Fl_Group {
        NativeRecords& owner;
        std::string id;
        std::vector<Fl_Box*> labels;
        Row(NativeRecords& owner_,std::string id_):Fl_Group(0,0,1,1),owner(owner_),id(std::move(id_)) {box(FL_FLAT_BOX);end();}
        void apply(const ui::Record& value,int x,int y,int width,int height) {
            auto* previous_group=Fl_Group::current();
            resize(x,y,width,height);color(theme::fltk_color(owner.records_.selected(id)?theme::WidgetRole::selection:theme::WidgetRole::canvas));
            if(owner.records_.enabled(id))activate();else deactivate();
            while(labels.size()>value.cells.size()) {auto* label=labels.back();labels.pop_back();delete label;}
            begin();while(labels.size()<value.cells.size())labels.push_back(new NativeLiteralText);end();
            for(std::size_t i=0;i<labels.size();++i) {
                const auto& cell=value.cells[i];auto* label=labels[i];
                const auto bounds=ui::record_cell_rect(cell,width);
                label->resize(x+bounds.x,y+bounds.y,bounds.w,bounds.h);
                label->labelfont(cell.bold?theme::bold_font:theme::font);label->labelsize(cell.font_size);label->labelcolor(text_color(cell.tone,value.enabled));
                auto alignment=FL_ALIGN_LEFT|FL_ALIGN_TOP|FL_ALIGN_INSIDE|FL_ALIGN_CLIP;
                if(cell.wrap) {
                    fl_font(label->labelfont(),label->labelsize());
                    label->copy_label(split_wide_record_words(cell.text,bounds.w).c_str());
                    alignment|=FL_ALIGN_WRAP;
                } else label->copy_label(cell.text.c_str());
                label->align(alignment);
            }
            redraw();Fl_Group::current(previous_group);
        }
        int handle(int event) override {
            if(event==FL_PUSH&&Fl::event_button()==FL_LEFT_MOUSE&&active_r()) {
                const auto action=owner.interactions_.pointer(id,static_cast<float>(Fl::event_x()),static_cast<float>(Fl::event_y()));
                if(action) {owner.take_focus();owner.dispatch(action);}
                return 1;
            }
            return Fl_Group::handle(event);
        }
    };
public:
    explicit NativeRecords(const ui::Control& control):Fl_Scroll(0,0,1,1),control_(control),interactions_(control.activate_on_select) {
        type(Fl_Scroll::BOTH);box(FL_DOWN_BOX);end();
    }
    std::function<void(std::string)> selected,activated;
    void configure(const ui::Control& control) {
        const bool geometry=control_.list_row_height!=control.list_row_height;
        const bool appearance=geometry||control_.font_size!=control.font_size||std::string_view(control_.empty_text)!=control.empty_text;
        if(geometry)scroll_.capture(yposition(),maximum_scroll());
        control_=control;interactions_.configure(control.activate_on_select);
        if(geometry) {
            layout_rows();scroll_to(xposition(),static_cast<int>(scroll_.target(maximum_scroll(),control_.follow_tail)));
        }
        if(appearance)redraw();
    }
    void apply(const ui::FieldState& state) {
        auto* previous_group=Fl_Group::current();
        scroll_.capture(yposition(),maximum_scroll());
        const auto changes=records_.apply(state);interactions_.apply(state);if(!changes)return;
        for(const auto& id:changes.removed) {delete rows_.at(id);rows_.erase(id);}
        begin();for(const auto& id:changes.added)rows_.emplace(id,new Row(*this,id));end();
        layout_rows();
        const int maximum=maximum_scroll();
        double target=scroll_.target(maximum,control_.follow_tail);
        if(control_.reveal_selection)target=scroll_.target_selection(state,target,control_.list_row_height,viewport_height(),maximum);
        scroll_to(std::min(xposition(),std::max(0,content_width_-viewport_width())),static_cast<int>(target));redraw();Fl_Group::current(previous_group);
    }
    void resize(int x,int y,int width,int height) override {
        scroll_.capture(yposition(),maximum_scroll());
        Fl_Scroll::resize(x,y,width,height);layout_rows();
        scroll_to(std::min(xposition(),std::max(0,content_width_-viewport_width())),
                  static_cast<int>(scroll_.target(maximum_scroll(),control_.follow_tail)));
    }
    int handle(int event) override {
        if(event==FL_FOCUS||event==FL_UNFOCUS) {redraw();return 1;}
        if(event==FL_KEYDOWN&&active_r()) {
            std::optional<ui::RecordKey> key;
            if(Fl::event_key()==FL_Enter||Fl::event_key()==FL_KP_Enter)key=ui::RecordKey::enter;
            else if(Fl::event_key()==' ')key=ui::RecordKey::space;
            else if(Fl::event_key()==FL_Up)key=ui::RecordKey::up;
            else if(Fl::event_key()==FL_Down)key=ui::RecordKey::down;
            if(key) {
                const auto action=interactions_.key(records_.selected_id(),*key);
                if(dispatch(action)) {
                    const int top=static_cast<int>(action.index)*control_.list_row_height;
                    scroll_to(xposition(),static_cast<int>(ui::RecordScroll::reveal(yposition(),top,control_.list_row_height,viewport_height(),maximum_scroll())));
                }
                return 1;
            }
        }
        return Fl_Scroll::handle(event);
    }
private:
    ui::Control control_;
    ui::RecordInteractions interactions_;
    ui::RecordScroll scroll_;
    ui::RecordReconciliation records_;
    std::map<std::string,Row*> rows_;
    int content_width_=0;
    int viewport_width() const {return std::max(1,w()-Fl::scrollbar_size()-2);}
    int viewport_height() const {return std::max(1,h()-2-(content_width_>viewport_width()?Fl::scrollbar_size():0));}
    int maximum_scroll() const {return std::max(0,static_cast<int>(records_.size())*control_.list_row_height-viewport_height());}
    bool dispatch(const ui::RecordInteraction& action) {
        return action.dispatch([this](const auto& id){records_.select(id);layout_rows();if(selected)selected(id);},
            [this](const auto& id){if(activated)activated(id);});
    }
    void layout_rows() {
        const int width=viewport_width();content_width_=width;
        for(const auto& id:records_.order())content_width_=ui::record_content_width(records_.record(id),content_width_,[](const auto& cell,std::size_t) {
            fl_font(cell.bold?theme::bold_font:theme::font,cell.font_size);
            int text_width=0,text_height=0;fl_measure(cell.text.c_str(),text_width,text_height,0);return text_width;
        });
        const auto& order=records_.order();
        for(std::size_t i=0;i<order.size();++i)
            rows_.at(order[i])->apply(records_.record(order[i]),x()+1-xposition(),y()+1+static_cast<int>(i)*control_.list_row_height-yposition(),content_width_,control_.list_row_height);
    }
    void draw() override {
        theme::DrawStyle style(*this);
        Fl_Scroll::draw();
        if(records_.empty()) {
            const auto area=ui::empty_record_rect(w(),h());
            fl_color(theme::fltk_color(active_r()?theme::WidgetRole::secondary_text:theme::WidgetRole::disabled_text));fl_font(theme::font,control_.font_size);
            fl_draw(control_.empty_text,x()+area.x,y()+area.y,area.w,area.h,FL_ALIGN_LEFT|FL_ALIGN_TOP|FL_ALIGN_INSIDE|FL_ALIGN_WRAP);
        }
    }
};

// The service adapter displays host-native dialogs and returns opaque strings.
// Requests remain asynchronous so the application's 40 ms poll continues.
class NativeServices {
public:
    std::function<void(ui::ServiceResult)> complete;
    std::function<void(std::string)> error;
    ui::ServiceQueue queue;
    bool active() const {return chooser_||prompt_;}
    void enqueue(std::vector<ui::ServiceRequest> requests) {queue.enqueue(std::move(requests));}
    void poll() {
        if(queue.closed()) {cancel();return;}
        if(const auto* current=queue.current()) {
            if(chooser_&&!chooser_->shown()) {
                ui::ServiceResult result{current->id,false,{},{}};result.cancelled=!chooser_->value();
                if(chooser_->value())result.value=chooser_->value();
                finish(std::move(result));
            } else if(prompt_done_) {auto result=std::move(*prompt_done_);prompt_done_.reset();finish(std::move(result));}
            return;
        }
        const auto* next=queue.next();if(!next)return;
        const auto request=*next;dialog_presentation_=ui::service_dialog(request);
        previous_focus_=std::make_unique<Fl_Widget_Tracker>(Fl::focus());
        try {
            if(request.kind==ui::ServiceKind::clipboard) {
                Fl::copy(request.value.data(),static_cast<int>(request.value.size()),1);finish({request.id,false,{},{}});
            } else if(request.kind==ui::ServiceKind::open_folder) {
                std::array<char,512> failure{};
                if(!fl_open_uri(request.value.c_str(),failure.data(),static_cast<int>(failure.size())))throw std::runtime_error(failure[0]?failure.data():"Could not open folder");
                finish({request.id,false,{},{}});
            } else if(request.kind==ui::ServiceKind::prompt) {
                auto* host=Fl::focus()?Fl::focus()->window():Fl::first_window();
                const auto geometry=ui::service_dialog_layout(dialog_presentation_,host?host->w():ui::default_width,
                    host?host->h():ui::default_height,[](const std::string& text,int size,int width,ui::ServiceTextRole) {
                        fl_font(theme::font,size);int height=0;fl_measure(text.c_str(),width,height,0);return height;
                    });
                prompt_=std::make_unique<Fl_Double_Window>((host?host->x():0)+geometry.frame.x,(host?host->y():0)+geometry.frame.y,
                    geometry.frame.w,geometry.frame.h,dialog_presentation_.title.c_str());prompt_->begin();
                const auto text=[&](ui::Rect bounds,const std::string& value,int size) {
                    auto* label=new NativeLiteralText;label->resize(bounds.x,bounds.y,bounds.w,bounds.h);label->copy_label(value.c_str());
                    label->labelsize(size);label->align(FL_ALIGN_LEFT|FL_ALIGN_TOP|FL_ALIGN_INSIDE|FL_ALIGN_WRAP|FL_ALIGN_CLIP);
                };
                text(geometry.title,dialog_presentation_.title,ui::chrome_font_size);
                text(geometry.body,dialog_presentation_.body,ui::tooltip_font_size);
                input_=new NativeInput;input_->resize(geometry.input.x,geometry.input.y,geometry.input.w,geometry.input.h);input_->value(dialog_presentation_.value.c_str());
                input_->textsize(ui::chrome_font_size);input_->byte_limit=dialog_presentation_.input.byte_limit;input_->error=[this](std::string message){if(error)error(std::move(message));};
                auto* accept=new theme::Widget<Fl_Return_Button>(geometry.accept.x,geometry.accept.y,geometry.accept.w,geometry.accept.h,dialog_presentation_.accept_label.c_str());
                auto* cancel=new theme::Widget<Fl_Button>(geometry.cancel.x,geometry.cancel.y,geometry.cancel.w,geometry.cancel.h,dialog_presentation_.cancel_label.c_str());
                accept->labelsize(ui::chrome_font_size);cancel->labelsize(ui::chrome_font_size);prompt_->end();
                accept->callback([](Fl_Widget*,void* context){auto& self=*static_cast<NativeServices*>(context);if(const auto* active=self.queue.current())self.prompt_done_=ui::ServiceResult{active->id,false,self.input_->value(),{}};},this);
                cancel->callback([](Fl_Widget*,void* context){auto& self=*static_cast<NativeServices*>(context);if(const auto* active=self.queue.current())self.prompt_done_=ui::ServiceResult{active->id,true,{},{}};},this);
                prompt_->callback([](Fl_Widget*,void* context){auto& self=*static_cast<NativeServices*>(context);if(const auto* active=self.queue.current())self.prompt_done_=ui::ServiceResult{active->id,true,{},{}};},this);
                theme::apply_widgets(*prompt_);prompt_->box(theme::dialog_box);prompt_->color(theme::fltk_color(theme::WidgetRole::dialog));prompt_->set_modal();prompt_->show();input_->take_focus();
            } else {
                chooser_=std::make_unique<Fl_File_Chooser>(dialog_presentation_.value.c_str(),"*",request.kind==ui::ServiceKind::save_file?Fl_File_Chooser::CREATE:Fl_File_Chooser::SINGLE,dialog_presentation_.title.c_str());
                chooser_->ok_label(dialog_presentation_.accept_label.c_str());
                chooser_->preview(0);chooser_->textfont(theme::font);chooser_->textcolor(theme::text_color());chooser_->show();
                if(auto* dialog=Fl::modal()) {theme::apply_widgets(*dialog);dialog->box(theme::dialog_box);dialog->redraw();}
            }
        } catch(const std::exception& failure) {finish({request.id,false,{},failure.what()});}
    }
    void cancel() {
        queue.cancel();if(chooser_)chooser_->hide();if(prompt_)prompt_->hide();
        chooser_.reset();prompt_.reset();input_=nullptr;prompt_done_.reset();
        previous_focus_.reset();
    }
private:
    // FLTK borrows window and chooser titles. Retain this text until after
    // their destruction, including completion that releases the queued request.
    ui::ServiceDialogPresentation dialog_presentation_;
    std::unique_ptr<Fl_File_Chooser> chooser_;
    std::unique_ptr<Fl_Double_Window> prompt_;
    NativeInput* input_=nullptr;
    std::optional<ui::ServiceResult> prompt_done_;
    std::unique_ptr<Fl_Widget_Tracker> previous_focus_;
    void finish(ui::ServiceResult result) {
        if(!queue.complete(result))return;
        chooser_.reset();if(prompt_)prompt_->hide();prompt_.reset();input_=nullptr;
        if(previous_focus_&&previous_focus_->exists()) {
            auto* widget=previous_focus_->widget();if(widget&&widget->visible_r()&&widget->active_r())widget->take_focus();
        }
        previous_focus_.reset();
        if(complete)complete(std::move(result));
    }
};

struct Binding {
    const ui::Control* control=nullptr;
    std::span<const ui::Control> declarations;
    NativeControlGroup* group=nullptr;
    Fl_Box *label=nullptr,*caption=nullptr;
    NativeInput* input=nullptr;
    NativeEditor* editor=nullptr;
    NativeChoice* choice=nullptr;
    Fl_Check_Button* toggle=nullptr;
    Fl_Button* button=nullptr;
    NativeMenuButton *suggestions=nullptr,*menu=nullptr;
    NativeRecords* records=nullptr;
    NativeBitmap* bitmap=nullptr;
    NativeScrollbar* scrollbar=nullptr;
    std::vector<const ui::Control*> menu_items;
    BindingState presentation;
    std::vector<std::unique_ptr<std::function<void()>>> callbacks;
};

class NativeApp {
public:
    explicit NativeApp(Launch launch,std::span<const ui::Control> controls=ui::console_screen()):application(std::move(launch)),controls_(controls) {
        // File chooser preview/favorites otherwise flush preferences to disk.
        Fl_Preferences::file_access(Fl_Preferences::ALL_READ_OK);
        const auto sizing=application.window_sizing();
        window=std::make_unique<NativeWindow>(sizing.width,sizing.height);
        window->size_range(sizing.min_width,sizing.min_height);applied_window_sizing=sizing;window->begin();
        background=new Fl_Group(0,0,window->w(),window->h());background->begin();
        for(const auto& definition:ui::pages()) {
            auto* button=new theme::Widget<Fl_Button>(0,0,1,1,definition.title);
            bind(*button,[this,id=definition.id]{application.navigate(id);show_page();});tabs.push_back({definition.id,button});
            Page page;page.definition=&definition;
            if(definition.document) {
                page.scroll=new Fl_Scroll(0,0,1,1);page.scroll->type(Fl_Scroll::VERTICAL_ALWAYS);
                page.group=page.scroll;
                page.document_frame=new Fl_Group(0,0,1,1);
                page.document=new FltkDocumentView(0,0,1,1,[this](ui::Command command){application.dispatch(command);},
                    [this](Fl_Group& parent,const ui::Control& control){return document_control(parent,control);});
                page.document_frame->end();
                page.scroll->end();
            } else if(definition.scrollable) {
                page.scroll=new Fl_Scroll(0,0,1,1);page.scroll->type(Fl_Scroll::VERTICAL_ALWAYS);
                page.scroll->scrollbar_size(ui::page_scrollbar_width);
                page.group=page.scroll;
                page.scroll->begin();
                page.content=new Fl_Group(0,0,1,1);page.content->box(FL_NO_BOX);
                page.content->end();page.scroll->end();
            } else {page.group=new Fl_Group(0,0,1,1);page.group->end();}
            pages.emplace(definition.id,std::move(page));
        }
        create_controls(controls_,bindings);background->end();window->end();
        theme::apply_widgets(*window);
        window->callback([](Fl_Widget*,void* context){static_cast<NativeApp*>(context)->application.close();},this);
        window->resized=[this]{layout();};
        window->key=[this](ui::KeyStroke stroke){return application.overlay_key(stroke,services.active(),Fl::grab()!=nullptr);};
        window->key_edge=[this](ui::KeyStroke stroke,bool down) {
            if(down&&(Fl::grab()||services.active()||(Fl::event_state()&FL_META)))return false;
            return application.key_edge(stroke,down);
        };
        window->release_keys=[this] {
            for(auto& b:bindings)if(b->bitmap)b->bitmap->cancel_sweep();
            application.release_keys();
        };
        services.complete=[this](ui::ServiceResult result){application.complete_service(std::move(result));};
        services.error=[this](std::string message){application.report_error(std::move(message));};
        layout();show_page();application.start();apply();window->show();
        Fl::add_timeout(.004,timer_callback,this);
    }
    ~NativeApp() {Fl::remove_timeout(timer_callback,this);services.cancel();application.close();monitor_window.reset();window->overlay=nullptr;overlay_surface.reset();window.reset();}
    Application application;
#ifdef DATAPUMP_FLTK_ADAPTER_TEST
    void verify_disabled_editor_presentation();
    void verify_transceiver_bar();
    void verify_detached_monitor();
    Fl_Button* tab_button(ui::Page page) const {
        for(const auto& [id,button]:tabs)if(id==page)return button;
        return nullptr;
    }
#endif
    int run() {
        while(!application.finished()) {
            Fl::wait(application.idle_view()?.1:.004);
        }
        if(monitor_window)monitor_window->hide();
        window->hide();if(failure_)std::rethrow_exception(failure_);return application.result();
    }
private:
    struct Page {
        const ui::PageDefinition* definition=nullptr;
        Fl_Group* group=nullptr;
        Fl_Scroll* scroll=nullptr;
        Fl_Group* content=nullptr;
        Fl_Group* document_frame=nullptr;
        FltkDocumentView* document=nullptr;
        std::shared_ptr<const ui::DocumentNode> source;
        int document_scroll=0;
    };
    std::unique_ptr<NativeWindow> window;
    std::unique_ptr<NativeWindow> monitor_window;
    std::optional<DetachedMonitorPresentation> monitor_presentation;
    NativeBitmap* monitor_bitmap=nullptr;
    NativeScrollbar* monitor_scrollbar=nullptr;
    NativeLiteralText *monitor_heading=nullptr,*monitor_caption=nullptr,*monitor_readout_label=nullptr;
    NativeInput* monitor_readout=nullptr;
    Fl_Button* monitor_quarantine=nullptr;
    std::uint64_t monitor_bitmap_revision=0;
    Fl_Group* background=nullptr;
    std::unique_ptr<NativeOverlay> overlay_surface;
    std::shared_ptr<const ui::OverlayDefinition> overlay_definition;
    std::vector<std::unique_ptr<Binding>> overlay_bindings;
    std::unique_ptr<Fl_Widget_Tracker> overlay_focus;
    Fl_Widget* last_page_focus=nullptr;
    bool restore_overlay_focus=true;
    bool overlay_focus_pending=false,restore_focus_pending=false;
    unsigned callback_depth=0;
    std::map<ui::Page,Page> pages;
    std::vector<std::pair<ui::Page,Fl_Button*>> tabs;
    std::vector<std::unique_ptr<Binding>> bindings;
    std::span<const ui::Control> controls_;
    std::vector<std::unique_ptr<std::function<void()>>> callbacks;
    NativeServices services;
    DesktopLayoutState desktop_layout;
    std::optional<WindowSizing> applied_window_sizing;
    ui::Page shown_page=ui::Page::count;
    std::exception_ptr failure_;

    // FLTK menus run a nested event loop. A toolkit timer keeps the shared
    // application polling and presenting while any native popup is open.
    // Schedule only after this callback finishes, so nested events cannot
    // reenter this instance; report callback errors from the outer run loop.
    static void timer_callback(void* context) {
        auto& self=*static_cast<NativeApp*>(context);
        try {
            const bool service_was_active=self.services.active();
            if(Fl::grab())self.application.release_keys();
            self.application.set_service_active(self.services.active());
            const bool changed=self.application.tick();
            if(changed||(!Fl::grab()&&!self.callback_depth&&self.application.overlay()!=self.overlay_definition)) {self.apply();if(self.application.launch.smoke)self.verify_layout();}
            self.services.queue.synchronize(self.application.take_services(),self.application.closing());
            const auto layers=self.application.overlay_layers(self.services.active());
            if(self.services.queue.closed()||(!Fl::grab()&&layers.present_services))self.services.poll();
            self.application.set_service_active(self.services.active());
            if(service_was_active!=self.services.active())self.apply();else self.apply_layers();
            if(self.application.page()!=self.shown_page)self.show_page();
            self.reveal_page_focus();
            if(self.application.smoke_passed())self.scroll_to(self.application.launch.scroll);
        } catch(...) {self.failure_=std::current_exception();self.application.close();}
        if(!self.application.finished()) {
            // Native input still wakes FLTK immediately. Keep the short
            // interval while dragging a map or servicing a modem.
            const bool idle=self.application.idle_view()&&!Fl::pushed()&&!Fl::grab();
            Fl::repeat_timeout(idle?.1:.004,timer_callback,&self);
        }
    }

    void bind(Fl_Widget& widget,std::function<void()> callback,Binding* owner=nullptr) {
        auto value=std::make_unique<std::function<void()>>([this,callback=std::move(callback)] {
            struct Guard {unsigned& depth;Guard(unsigned& value):depth(value){++depth;}~Guard(){--depth;}} guard(callback_depth);
            callback();
        });
        widget.callback([](Fl_Widget*,void* context){(*static_cast<std::function<void()>*>(context))();},value.get());(owner?owner->callbacks:callbacks).push_back(std::move(value));
    }
    void bind_control(Binding& owner,Fl_Widget& widget,std::function<void()> callback) {
        bind(widget,[&widget,callback=std::move(callback)] {if(widget.visible_r()&&widget.active_r())callback();},&owner);
    }
    static void place(Fl_Widget* widget,ui::Rect bounds) {if(widget)widget->resize(bounds.x,bounds.y,std::max(0,bounds.w),std::max(0,bounds.h));}
    static void label(Fl_Widget* widget,const std::string& value) {if(widget&&(!widget->label()||value!=widget->label()))widget->copy_label(value.c_str());}
    static void enabled(Fl_Widget* widget,bool value) {if(widget) {if(value&&!widget->active())widget->activate();else if(!value&&widget->active())widget->deactivate();}}
    static void visible(Fl_Widget* widget,bool value) {if(widget) {if(value&&!widget->visible())widget->show();else if(!value&&widget->visible())widget->hide();}}
    void create_controls(std::span<const ui::Control> controls,std::vector<std::unique_ptr<Binding>>& destination,Fl_Group* surface=nullptr) {
        for(const auto& declaration:ui::control_groups(controls)) {
            const auto& control=*declaration.control;
            if(control.document_only&&!surface)continue;
            auto binding=std::make_unique<Binding>();auto& b=*binding;b.control=&control;b.declarations=controls;
            auto& page=pages.at(control.page);
            auto* parent=surface?surface:control.persistent?background:page.content?page.content:page.group;parent->begin();
            b.group=new NativeControlGroup(control);b.group->dispatch=[this,c=&control](ui::Command command){application.gesture(*c,command);};b.group->begin();
            if(control.menu==ui::Menu::none) {
                b.label=new NativeLiteralText;b.label->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE|FL_ALIGN_CLIP);b.label->labelsize(control.font_size);
            }
            if(control.menu!=ui::Menu::none) {
                b.menu=new theme::Widget<NativeMenuButton>(0,0,1,1,control.menu_label);b.menu_items=declaration.menu_items;
                bind_control(b,*b.menu,[this,p=&b]{if(const auto id=p->presentation.option_id(p->menu->value()))application.select_menu(p->menu_items,*id);});
            } else switch(control.kind) {
            case ui::Kind::label:break;
            case ui::Kind::text:
                if(control.multiline) {
                    b.editor=new NativeEditor;b.editor->textsize(control.font_size);b.editor->tab_nav(control.tab_navigation);
                    if(!control.read_only)b.editor->focus_received=[this]{application.release_keys();};
                    b.editor->changed=[this,c=&control,widget=b.editor](std::string text){if(widget->visible_r()&&widget->active_r())application.edit(*c,std::move(text));};
                    b.editor->synchronize=[this,c=&control,widget=b.editor] {
                        const auto view=application.control(*c);const auto& state=view.state;
                        widget->apply(ui::editor_text(state,view.enabled),state.text_cursor_end_revision,state.text_history_revision);
                        widget->apply_styles(c->styled_text,state.spans);
                    };
                    if(control.styled_text)b.editor->hovered=[this,c=&control](std::size_t byte,std::uint64_t revision) {
                        application.text_hover(*c,byte,revision);
                    };
                    b.editor->submit=[this,c=&control,widget=b.editor](bool ctrl,bool shift){return widget->visible_r()&&widget->active_r()&&application.submit(*c,ctrl,shift);};
                    b.editor->byte_limit=control.byte_limit;
                    b.editor->error=[this](std::string error){application.report_error(std::move(error));};
                } else {
                    b.input=new NativeInput;b.input->textsize(control.font_size);b.input->when(FL_WHEN_CHANGED);
                    if(!control.read_only)b.input->focus_received=[this]{application.release_keys();};
                    b.input->synchronize=[this,c=&control,widget=b.input] {
                        const auto view=application.control(*c);const auto& state=view.state;
                        widget->apply(ui::editor_text(state,view.enabled),state.text_cursor_end_revision,state.text_history_revision);
                    };
                    b.input->submit=[this,c=&control,widget=b.input](bool ctrl,bool shift){return widget->visible_r()&&widget->active_r()&&application.submit(*c,ctrl,shift);};
                    b.input->byte_limit=control.byte_limit;
                    b.input->error=[this](std::string error){application.report_error(std::move(error));};
                    bind_control(b,*b.input,[this,p=&b]{application.edit(*p->control,p->input->value());});
                }
                b.suggestions=new theme::Widget<NativeMenuButton>(0,0,1,1,ui::preset_indicator);
                bind_control(b,*b.suggestions,[this,p=&b]{if(const auto id=p->presentation.option_id(p->suggestions->value()))application.preset(*p->control,*id);});
                break;
            case ui::Kind::choice:
                b.choice=new NativeChoice;b.choice->textsize(control.font_size);b.choice->when(FL_WHEN_RELEASE_ALWAYS);
                bind_control(b,*b.choice,[this,p=&b]{if(const auto id=p->presentation.option_id(p->choice->value()))application.select(*p->control,*id);});break;
            case ui::Kind::toggle:
                b.toggle=new NativeCheckbox(0,0,1,1,control.label);
                bind_control(b,*b.toggle,[this,p=&b]{application.toggle(*p->control,p->toggle->value()!=0);});break;
            case ui::Kind::action:
                if(control.release!=ui::Command::none) {
                    auto* button=new NativeMomentaryButton(0,0,1,1,control.label);
                    b.button=button;
                    button->edge=[this,c=&control](bool down){application.press(*c,down);};
                } else {
                    b.button=new theme::Widget<Fl_Button>(0,0,1,1,control.label);
                    bind_control(b,*b.button,[this,c=&control]{application.activate(*c);});
                }
                break;
            case ui::Kind::list:
                b.records=new NativeRecords(control);
                b.records->selected=[this,c=&control](std::string id){application.select(*c,id);};
                b.records->activated=[this,c=&control](std::string id){application.activate_record(*c,id);};break;
            case ui::Kind::bitmap:
                b.bitmap=new NativeBitmap;b.caption=new NativeLiteralText;b.caption->labelsize(ui::bitmap_caption_font_size);b.caption->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE|FL_ALIGN_CLIP);
                if(control.bitmap_caption==ui::BitmapCaption::compact) {
                    b.caption->box(FL_FLAT_BOX);
                    b.caption->color(theme::fltk_color(theme::WidgetRole::surface_fill));
                }
                b.bitmap->key_surface=[this]{return application.key_edges_active();};
                b.bitmap->secondary_pointer=control.secondary_pointer;
                if(control.bitmap_wheel)b.bitmap->revision_wheel=[this,c=&control](int steps,std::uint64_t revision,unsigned width,unsigned y,unsigned height) {
                    application.bitmap_wheel(*c,ui::ControlInteractions::wheel_steps(steps),revision,width,y,height);
                };
                if(control.pointer_coordinates)b.bitmap->pointer=[this,c=&control](unsigned x,unsigned y,unsigned width,unsigned height,bool click,std::uint64_t revision,bool dragging,bool right,BitmapPhase phase) {
                    application.bitmap_pointer(*c,x,y,width,height,click,revision,false,dragging,right,phase);
                };
                break;
            case ui::Kind::scrollbar:
                b.scrollbar=new NativeScrollbar(control.prominent_scrollbar,control.horizontal_scrollbar);
                b.scrollbar->wheel_rows=control.wheel_step;
                if(control.click!=ui::Command::none)
                    b.scrollbar->end_clicked=[this,c=&control]{application.gesture(*c,c->click);};
                b.scrollbar->changed=[this,c=&control,widget=b.scrollbar](int position,bool dragging) {
                    if(widget->visible_r()&&widget->active_r())application.scroll(*c,position,dragging);
                };
                bind_control(b,*b.scrollbar,[widget=b.scrollbar]{widget->changed(widget->value(),widget->dragging());});
                break;
            }
            for(int i=0;i<b.group->children();++i) {
                auto* child=b.group->child(i);child->copy_tooltip(control.help);
                child->labeltype(literal_label_type());
                if(child!=b.caption)child->labelsize(control.font_size);
                if(auto* menu=dynamic_cast<Fl_Menu_*>(child))menu->textsize(control.font_size);
            }
            b.group->end();parent->end();destination.push_back(std::move(binding));
        }
    }
    std::vector<Binding*> current_bindings() const {
        std::vector<Binding*> result;result.reserve(bindings.size()+overlay_bindings.size());
        for(const auto& binding:bindings)result.push_back(binding.get());
        for(const auto& binding:overlay_bindings)result.push_back(binding.get());
        return result;
    }
    std::unique_ptr<FltkDocumentView::ControlHost> document_control(Fl_Group& parent,const ui::Control& control) {
        struct Clip : Fl_Group {
            Clip():Fl_Group(0,0,1,1) {box(FL_NO_BOX);end();}
            void draw() override {fl_push_clip(x(),y(),w(),h());draw_children();fl_pop_clip();}
            int handle(int event) override {
                if((event==FL_PUSH||event==FL_MOUSEWHEEL)&&!Fl::event_inside(this))return 0;
                return Fl_Group::handle(event);
            }
        };
        struct Host : FltkDocumentView::ControlHost {
            ui::Control declaration;
            std::unique_ptr<Clip> clip;
            std::vector<std::unique_ptr<Binding>> bindings;
            std::function<void(Host&,ui::DocumentRect,ui::DocumentRect,bool)> update;
            std::function<bool()> occupied;
            ~Host() override {clip.reset();}
            void present(const ui::Control& control,ui::DocumentRect bounds,ui::DocumentRect crop,bool enabled) override {
                declaration=control;update(*this,bounds,crop,enabled);
            }
            void hide() override {clip->hide();clip->deactivate();}
            Fl_Widget& widget() override {return *clip;}
            bool busy() const override {return occupied();}
        };
        auto host=std::make_unique<Host>();host->declaration=control;
        auto* previous=Fl_Group::current();parent.begin();host->clip=std::make_unique<Clip>();parent.end();
        create_controls(std::span<const ui::Control>(&host->declaration,1),host->bindings,host->clip.get());
        theme::apply_widgets(*host->clip);Fl_Group::current(previous);
        host->occupied=[this]{return Fl::grab()!=nullptr||callback_depth!=0;};
        host->update=[this](Host& owner,ui::DocumentRect bounds,ui::DocumentRect clip,bool allowed) {
            auto& b=*owner.bindings.front();auto presentation=application.control(owner.declaration);
            presentation.enabled=presentation.enabled&&allowed;presentation.visible=presentation.visible&&clip.width>0&&clip.height>0;
            auto geometry=ui::document_control_layout(owner.declaration,presentation.state,{bounds.x,bounds.y,bounds.width,bounds.height});
            auto view=resolve_binding(owner.declaration,std::move(presentation),geometry);
            const auto intersects=[&](ui::Rect rect) {
                const auto visible=ui::document_intersection({rect.x,rect.y,rect.w,rect.h},clip);
                return visible.width>0&&visible.height>0;
            };
            view.widget_visible=view.widget_visible&&intersects(geometry.widget);
            view.label_visible=view.label_visible&&intersects(geometry.label);
            view.suggestions_visible=view.suggestions_visible&&intersects(geometry.suggestions);
            // Resize only the clipping group: moving its children implicitly
            // would disturb editor geometry before the shared layout applies.
            owner.clip->Fl_Widget::resize(clip.x,clip.y,clip.width,clip.height);
            visible(owner.clip.get(),view.visible);enabled(owner.clip.get(),view.enabled);
            apply_binding(b,view);layout_binding(b,view);owner.clip->init_sizes();
        };
        return host;
    }
    void layout_binding(Binding& b,const BindingPresentation& view,int scroll_y=0) {
        const auto& c=*b.control;
        auto geometry=view.geometry;
        b.presentation.applied_layout(view.geometry,c.font_size);
        for(auto* rect:{&geometry.frame,&geometry.widget,&geometry.label,&geometry.suggestions,&geometry.caption})
            rect->y-=scroll_y;
        if(b.choice)b.choice->popup_upward=geometry.popup_upward;
        for(auto* menu:{b.menu,b.suggestions})if(menu)menu->popup_upward=geometry.popup_upward;
        visible(b.group,view.visible);
        for(auto* widget:std::initializer_list<Fl_Widget*>{b.label,b.input,b.editor,b.choice,b.toggle,b.button,b.menu,b.suggestions})
            if(widget&&widget->labelsize()!=c.font_size)widget->labelsize(c.font_size);
        if(b.input&&b.input->textsize()!=c.font_size)b.input->textsize(c.font_size);
        if(b.editor&&b.editor->textsize()!=c.font_size)b.editor->textsize(c.font_size);
        for(auto* menu:std::initializer_list<Fl_Menu_*>{b.choice,b.menu,b.suggestions})
            if(menu&&menu->textsize()!=c.font_size)menu->textsize(c.font_size);
        place(b.group,geometry.frame);place(b.label,geometry.label);
        for(auto* widget:std::initializer_list<Fl_Widget*>{b.input,b.editor,b.choice,b.toggle,b.button,b.menu,b.records,b.bitmap,b.scrollbar}) {
            place(widget,geometry.widget);visible(widget,view.widget_visible);
        }
        visible(b.label,view.label_visible);
        place(b.suggestions,geometry.suggestions);visible(b.suggestions,view.suggestions_visible);
        place(b.caption,geometry.caption);
        // A resize can run between presentation updates. It must not reveal
        // an empty overlay across a newly painted plot.
        visible(b.caption,geometry.has_caption&&ui::drawable(geometry.caption)&&
                b.caption&&b.caption->label()&&*b.caption->label());
        b.group->box(geometry.border?FL_DOWN_BOX:FL_NO_BOX);
    }
    void apply_binding(Binding& b,const BindingPresentation& view) {
        const auto& c=*b.control;
        const auto& state=view.control.state;
        visible(b.group,view.visible);enabled(b.group,view.enabled);
        const auto help=view.control.help(c);
        for(int i=0;i<b.group->children();++i) {
            auto* child=b.group->child(i);
            if(child->tooltip()&&std::string_view(child->tooltip())==help)continue;
            // A pending or visible tooltip borrows the widget's text. Release
            // that pointer before replacing it, even on a disabled button.
            if(child->contains(Fl_Tooltip::current()))Fl_Tooltip::exit(child);
            child->copy_tooltip(help.data());
            auto* hovered=Fl::belowmouse();
            if(child->contains(hovered)&&hovered->visible_r()&&!Fl::pushed()&&!Fl::grab())
                Fl_Tooltip::enter(hovered);
        }
        if(b.label) {
            label(b.label,view.control.label);
            if(c.kind==ui::Kind::label) {
                b.label->labelcolor(text_color(state.text_tone,view.enabled));
                b.label->labelfont(state.text_bold?theme::bold_font:theme::font);
            }
        }
        if(b.input){b.input->byte_limit=c.byte_limit;b.input->readonly(c.read_only);b.input->apply(ui::editor_text(state,view.enabled),state.text_cursor_end_revision,state.text_history_revision);
            b.input->apply_transient(view.enabled&&!c.read_only?state.transient_text:std::string{});}
        if(b.editor) {
            b.editor->byte_limit=c.byte_limit;b.editor->read_only=c.read_only;
            if(c.read_only&&!c.styled_text)
                b.editor->textcolor(text_color(state.text_tone==ui::TextTone::normal?ui::TextTone::data:state.text_tone));
            if(b.editor->tab_nav()!=c.tab_navigation)b.editor->tab_nav(c.tab_navigation);
            b.editor->apply(ui::editor_text(state,view.enabled),state.text_cursor_end_revision,state.text_history_revision);
            b.editor->apply_styles(c.styled_text,state.spans);
        }
        if(b.presentation.update_options(view.options,Fl::grab()!=nullptr)) {
            for(auto* menu:std::initializer_list<Fl_Menu_*>{b.choice,b.suggestions,b.menu})
                if(menu)populate(*menu,b.presentation.options());
        }
        if(b.choice&&!Fl::grab()) {const auto index=b.presentation.option_index(state.selected);if(b.choice->value()!=index)b.choice->value(index);}
        if(b.choice) {
            const auto tone=ui::choice_text_tone(state);
            b.choice->textcolor(theme::fltk_color(theme::choice_text_rgb(tone,theme::color_enabled,view.enabled)));
            b.choice->apply_display(state.display_text);
        }
        if(b.toggle) {
            // value() also resets FLTK's press baseline. Preserve its
            // pending toggle until release, including drag cancellation.
            if(Fl::pushed()!=b.toggle||!view.enabled)b.toggle->value(state.checked);
            label(b.toggle,view.control.label);
        }
        if(b.records){b.records->configure(c);b.records->apply(state);}
        if(b.scrollbar)b.scrollbar->apply(state.scroll);
        if(b.button) {
            if(!view.enabled||!view.visible)if(auto* button=dynamic_cast<NativeMomentaryButton*>(b.button))button->release_key();
            enabled(b.button,view.enabled);label(b.button,view.control.label);
        }
        if(b.menu)label(b.menu,view.control.label);
    }
    void layout() {
        background->resize(0,0,window->w(),window->h());
        if(overlay_surface)overlay_surface->resize(0,0,window->w(),window->h());
        const auto page_bounds=application.page_bounds(window->w(),window->h());
        const auto tabs_bounds=application.tabs_bounds(window->w(),window->h());
        const auto tab_layout=application.tab_layout(window->w(),window->h());
        for(const auto& tab:tab_layout) {
            const auto found=std::find_if(tabs.begin(),tabs.end(),[&](const auto& item){return item.first==tab.page;});
            place(found->second,tab.frame);
        }
        for(auto& [id,page]:pages) {
            if(!page.content) {place(page.group,page_bounds);continue;}
            const int height=ui::page_scroll_content_height(id,page_bounds,controls_,[&](const ui::Control& c) {
                return application.control_layout(c,window->w(),window->h(),controls_);
            });
            // Resizing the viewport must not scale the retained controls.
            page.scroll->Fl_Widget::resize(page_bounds.x,page_bounds.y,page_bounds.w,page_bounds.h);
            const int scroll=std::clamp(page.scroll->yposition(),0,std::max(0,height-page_bounds.h));
            page.scroll->scroll_to(0,scroll);
            page.content->Fl_Widget::resize(page_bounds.x,page_bounds.y-scroll,
                std::max(0,page_bounds.w-ui::page_scrollbar_width),height);
            page.content->init_sizes();
        }
        for(auto* item:current_bindings()) {
            auto& b=*item;const auto& c=*b.control;
            const auto view=binding_presentation(application,c,b.menu_items,window->w(),window->h(),b.declarations);
            const auto& page=pages.at(c.page);
            layout_binding(b,view,!c.surface&&!c.persistent&&page.content?page.scroll->yposition():0);
        }
        update_documents();desktop_layout.applied_layout(page_bounds,tabs_bounds,tab_layout);
        apply_layers();window->redraw();
    }
    void update_documents() {
        const auto bounds=application.page_bounds(window->w(),window->h());
        for(auto& [id,page]:pages)if(page.document) {
            const int width=ui::document_content_width(bounds.w,Fl::scrollbar_size());
            page.document->viewport({bounds.x,bounds.y,bounds.w,bounds.h});
            const auto source=application.document(id,width);
            if(source!=page.source) {
                page.source=source;
                FltkDocumentView::ScrollAnchor anchor;
                if(id==application.page()&&page.scroll->yposition()==page.document_scroll)
                    anchor=[&](int displacement,int height) {
                        const int maximum=std::max(0,height+ui::document_top_padding+ui::document_bottom_padding-bounds.h);
                        page.scroll->scroll_to(0,std::clamp(page.scroll->yposition()+displacement,0,maximum));
                    };
                page.document->update(*source,std::move(anchor));
            }
            const auto scroll=std::max(0,page.scroll->yposition());
            page.document->resize(bounds.x+ui::document_side_padding,bounds.y+ui::document_top_padding-scroll,width,page.document->content_height());
            const int height=page.document->layout(width);
            // Fl_Scroll derives its origin from direct children. Retaining a
            // full frame makes the document margins part of the scroll area.
            page.document_frame->Fl_Widget::resize(bounds.x,bounds.y-scroll,width+2*ui::document_side_padding,
                height+ui::document_top_padding+ui::document_bottom_padding);
            page.document_frame->init_sizes();
            page.scroll->scroll_to(0,std::min(scroll,std::max(0,height+ui::document_top_padding+ui::document_bottom_padding-bounds.h)));
            page.document_scroll=page.scroll->yposition();
        }
    }
    void show_page() {
        shown_page=application.page();for(auto& [id,page]:pages)visible(page.group,id==shown_page);
        for(const auto& tab:application.tab_layout(window->w(),window->h())) {
            const auto found=std::find_if(tabs.begin(),tabs.end(),[&](const auto& item){return item.first==tab.page;});
            visible(found->second,tab.visible);
        }
        // value() resets FLTK's press baseline and can swallow the release.
        // Keep a held tab's native state until the click or drag completes.
        for(auto& [id,button]:tabs)if(Fl::pushed()!=button)button->value(id==shown_page);
        window->redraw();
    }
    void reveal_page_focus() {
        auto* focus=Fl::focus();
        if(focus==last_page_focus)return;
        last_page_focus=focus;
        auto& page=pages.at(shown_page);
        if(!page.content||!focus)return;
        auto* control=focus;
        while(control&&control->parent()!=page.content)control=control->parent();
        if(!control)return;
        const int top=control->y()-ui::label_height;
        const int bottom=control->y()+control->h();
        int scroll=page.scroll->yposition();
        if(top<page.scroll->y())scroll+=top-page.scroll->y();
        else if(bottom>page.scroll->y()+page.scroll->h())scroll+=bottom-page.scroll->y()-page.scroll->h();
        page.scroll->scroll_to(0,std::clamp(scroll,0,std::max(0,page.content->h()-page.scroll->h())));
    }
    void apply() {
        apply_window_sizing();
        auto* previous_group=Fl_Group::current();
        bool relayout=update_overlay();
        relayout=desktop_layout.needs_layout(application.page_bounds(window->w(),window->h()),
            application.tabs_bounds(window->w(),window->h()),
            application.tab_layout(window->w(),window->h()))||relayout;
        for(auto* item:current_bindings()) {
            auto& b=*item;const auto& c=*b.control;
            const auto view=binding_presentation(application,c,b.menu_items,window->w(),window->h(),b.declarations);
            relayout=relayout||b.presentation.needs_layout(view.geometry,c.font_size);
            apply_binding(b,view);
        }
        if(relayout)layout();else update_documents();
        update_bitmaps();update_monitor();show_page();apply_layers();apply_focus();Fl_Group::current(previous_group);
    }
    void apply_window_sizing() {
        const auto sizing=application.window_sizing();
        if(applied_window_sizing==sizing)return;
        window->size_range(sizing.min_width,sizing.min_height);
        applied_window_sizing=sizing;
        // Fit the restored window once when switching modes. The window
        // manager owns the maximized size, even below our requested minimum.
        if(window->maximize_active()||window->fullscreen_active())return;
        const ui::Rect current{window->x(),window->y(),window->w(),window->h()};
        ui::Rect restored{current.x,current.y,std::max(current.w,sizing.min_width),
            std::max(current.h,sizing.min_height)};
        if(sizing.fit_display_height) {
            ui::Rect work;
            Fl::screen_work_area(work.x,work.y,work.w,work.h,window->screen_num());
            const int decorations=std::max(0,window->decorated_h()-current.h);
            work.y+=decorations;
            work.h-=decorations;
            restored=ui::fit_window_height(restored,work,sizing.min_height);
        }
        if(restored!=current)window->resize(restored.x,restored.y,restored.w,restored.h);
    }
    bool update_overlay() {
        const auto definition=application.overlay();
        if(definition==overlay_definition||Fl::grab()||callback_depth)return false;
        const bool opening=!overlay_definition&&definition;
        if(opening&&Fl::focus())overlay_focus=std::make_unique<Fl_Widget_Tracker>(Fl::focus());
        // Widget-owned handlers and binding-owned callbacks die before their
        // immutable declarations; active callbacks and popup loops defer this.
        window->overlay=nullptr;overlay_surface.reset();overlay_bindings.clear();
        const bool closing=!definition&&overlay_definition;
        if(closing)restore_focus_pending=true;
        overlay_definition=definition;
        if(definition) {
            restore_overlay_focus=definition->policy.restore_focus;
            auto* previous_group=Fl_Group::current();window->begin();
            overlay_surface=std::make_unique<NativeOverlay>(window->w(),window->h());
            create_controls(definition->controls,overlay_bindings,overlay_surface.get());
            theme::apply_widgets(*overlay_surface);Fl_Group::current(previous_group);
            window->overlay=overlay_surface.get();
            overlay_focus_pending=true;
        }
        apply_layers();
        window->redraw();return true;
    }
    void apply_focus() {
        if(services.active())return;
        if(overlay_focus_pending&&overlay_surface&&overlay_surface->active_r()) {
            overlay_surface->take_focus();overlay_focus_pending=false;
        }
        if(restore_focus_pending&&!overlay_surface) {
            if(restore_overlay_focus&&overlay_focus&&overlay_focus->exists()) {
                auto* widget=overlay_focus->widget();if(widget&&widget->visible_r()&&widget->active_r())widget->take_focus();
            }
            overlay_focus.reset();restore_focus_pending=false;overlay_focus_pending=false;
        }
    }
    void apply_layers() {
        const auto layers=application.overlay_layers(services.active());
        visible(background,layers.show_background);enabled(background,layers.enable_background);
        if(monitor_window)enabled(monitor_window.get(),layers.enable_background);
        window->show_background=layers.show_background;
        if(overlay_surface) {
            visible(overlay_surface.get(),layers.show_overlay);enabled(overlay_surface.get(),layers.enable_overlay);
            overlay_surface->block_background=!layers.enable_background;
            overlay_surface->box(layers.show_background?FL_NO_BOX:FL_FLAT_BOX);
        }
    }
    void update_bitmaps() {
        for(auto* item:current_bindings()) {
            auto& b=*item;const auto& c=*b.control;
            if(b.bitmap&&b.bitmap->w()>0&&b.bitmap->h()>0) {
                const auto scale=Fl::screen_scale(window->screen_num());
                const auto presentation=application.bitmap(c,
                    static_cast<unsigned>(std::max(1,widgets::bitmap_sample_extent(b.bitmap->x(),b.bitmap->w(),scale))),
                    static_cast<unsigned>(std::max(1,widgets::bitmap_sample_extent(b.bitmap->y(),b.bitmap->h(),scale))));
                b.bitmap->pannable=presentation.pannable;
                if(b.presentation.update_bitmap(c.bitmap,presentation.revision))b.bitmap->set(presentation.source,presentation.revision);
                label(b.label,presentation.title);label(b.caption,presentation.caption);b.caption->labelcolor(text_color(presentation.caption_tone,b.group->active_r()));
                visible(b.caption,!presentation.caption.empty()&&b.caption->w()>0&&b.caption->h()>0);
            }
        }
    }
    void layout_monitor() {
        if(!monitor_window)return;
        const int margin=ui::margin,width=monitor_window->w(),height=monitor_window->h();
        const int footer=height-margin-ui::field_height;
        const int button_width=std::min(248,std::max(160,(width-3*margin)/3));
        place(monitor_heading,{margin,margin,width-2*margin,ui::label_height});
        const int plot_y=margin+ui::label_height+8;
        const int plot_h=std::max(1,footer-ui::label_height-32-plot_y);
        place(monitor_bitmap,{margin,plot_y,std::max(1,width-2*margin-ui::page_scrollbar_width-4),plot_h});
        place(monitor_scrollbar,{width-margin-ui::page_scrollbar_width,plot_y,ui::page_scrollbar_width,plot_h});
        place(monitor_caption,{margin,footer-ui::label_height-25,width-2*margin,ui::label_height});
        place(monitor_readout_label,{margin,footer-ui::label_height,width-button_width-3*margin,ui::label_height});
        place(monitor_readout,{margin,footer,width-button_width-3*margin,ui::field_height});
        place(monitor_quarantine,{width-margin-button_width,footer,button_width,ui::field_height});
        monitor_window->redraw();
    }
    void update_monitor() {
        const auto next=application.closing()?std::optional<DetachedMonitorPresentation>{}:application.detached_monitor();
        if(!next) {
            if(monitor_window)monitor_window->hide();
            // Destruction happens on presentation, outside native callbacks.
            monitor_window.reset();monitor_presentation.reset();
            monitor_bitmap=nullptr;monitor_scrollbar=nullptr;monitor_bitmap_revision=0;return;
        }
        const bool opening=!monitor_window;
        const bool raise=opening||next->open_request!=monitor_presentation->open_request;
        monitor_presentation=next;
        if(opening) {
            auto* previous_group=Fl_Group::current();Fl_Group::current(nullptr);
            monitor_window=std::make_unique<NativeWindow>(760,520);monitor_window->size_range(520,320);
            monitor_window->begin();
            monitor_heading=new NativeLiteralText;
            monitor_bitmap=new NativeBitmap;
            monitor_scrollbar=new NativeScrollbar(true);
            monitor_scrollbar->wheel_rows=ui::legacy_waterfall_wheel_rows;
            monitor_scrollbar->changed=[this](int position,bool dragging) {
                if(monitor_presentation&&!application.closing())application.seek_detached_monitor(position,dragging);
            };
            monitor_scrollbar->callback([](Fl_Widget* widget,void*) {
                auto& bar=*static_cast<NativeScrollbar*>(widget);
                bar.changed(bar.value(),bar.dragging());
            });
            monitor_caption=new NativeLiteralText;
            monitor_readout_label=new NativeLiteralText;
            monitor_readout=new NativeInput;monitor_readout->readonly(true);
            monitor_quarantine=new theme::Widget<Fl_Button>(0,0,1,1);
            monitor_window->end();
            for(auto* label_widget:{monitor_heading,monitor_caption,monitor_readout_label}) {
                label_widget->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE|FL_ALIGN_CLIP);
                label_widget->labeltype(literal_label_type());label_widget->labelsize(ui::chrome_font_size);
            }
            monitor_quarantine->labeltype(literal_label_type());
            monitor_quarantine->labelsize(ui::chrome_font_size);
            monitor_readout->textsize(ui::chrome_font_size);
            monitor_window->callback([](Fl_Widget*,void* context) {
                auto& self=*static_cast<NativeApp*>(context);self.application.close_detached_monitor();
                if(self.monitor_window)self.monitor_window->hide();
            },this);
            monitor_window->resized=[this] {layout_monitor();};
            monitor_bitmap->pointer=[this](unsigned x,unsigned y,unsigned width,unsigned height,bool click,std::uint64_t revision,bool dragging,bool right,BitmapPhase phase) {
                if(monitor_presentation)application.bitmap_pointer(monitor_presentation->plot,x,y,width,height,click,revision,true,dragging,right,phase);
            };
            monitor_bitmap->wheel=[this](int dy) {application.scroll_detached_monitor(-dy);};
            monitor_quarantine->callback([](Fl_Widget*,void* context) {
                auto& self=*static_cast<NativeApp*>(context);
                if(self.monitor_presentation&&self.monitor_presentation->quarantine_enabled)
                    self.application.detached_monitor_quarantine();
            },this);
            theme::apply_widgets(*monitor_window);
            layout_monitor();Fl_Group::current(previous_group);
        }
        monitor_window->copy_label(next->title.c_str());
        monitor_scrollbar->apply(next->history);
        const auto scale=Fl::screen_scale(monitor_window->screen_num());
        const auto view=application.bitmap(next->plot,
            static_cast<unsigned>(std::max(1,widgets::bitmap_sample_extent(monitor_bitmap->x(),monitor_bitmap->w(),scale))),
            static_cast<unsigned>(std::max(1,widgets::bitmap_sample_extent(monitor_bitmap->y(),monitor_bitmap->h(),scale))),true);
        if(opening||monitor_bitmap_revision!=view.revision) {
            monitor_bitmap_revision=view.revision;monitor_bitmap->set(view.source,view.revision);
        }
        label(monitor_heading,view.title);label(monitor_caption,view.caption);
        monitor_caption->labelcolor(text_color(view.caption_tone));
        label(monitor_readout_label,next->readout_label);label(monitor_quarantine,next->quarantine_label);
        enabled(monitor_quarantine,next->quarantine_enabled);
        if(next->readout!=ui::Field::count) {
            const auto& field=application.field(next->readout);
            monitor_readout->apply(field.text,0,field.text_history_revision);
        }
        if(raise)monitor_window->show();
    }
    void scroll_to(double fraction) {
        auto& page=pages.at(shown_page);
        if(page.content) {
            const int maximum=std::max(0,page.content->h()-page.scroll->h());
            page.scroll->scroll_to(0,static_cast<int>(fraction*maximum));return;
        }
        if(!page.scroll||!page.document)return;
        const int maximum=std::max(0,page.document->content_height()+ui::document_top_padding+ui::document_bottom_padding-page.scroll->h());
        page.scroll->scroll_to(0,static_cast<int>(fraction*maximum));
    }
    void verify_layout() const {
        for(auto* item:current_bindings()) {
            const auto& b=*item;const auto& c=*b.control;
            if(!c.surface&&!c.persistent&&c.page!=shown_page)continue;
            const ui::FieldState empty;const auto& state=c.field==ui::Field::count?empty:application.field(c.field);
            if(!state.visible)continue;
            const auto expected=application.control_layout(c,window->w(),window->h(),b.declarations).frame;
            const auto& page=pages.at(c.page);
            const int scroll=!c.surface&&!c.persistent&&page.content?page.scroll->yposition():0;
            if(b.group->x()!=expected.x||b.group->y()!=expected.y-scroll||b.group->w()!=expected.w||b.group->h()!=expected.h)
                throw std::runtime_error("FLTK control diverged from shared layout: "+std::string(c.label));
        }
        for(const auto& [id,page]:pages)if(page.document) {
            (void)id;
            if(page.document_frame->x()!=page.scroll->x()-page.scroll->xposition() ||
               page.document_frame->y()!=page.scroll->y()-page.scroll->yposition() ||
               page.document->x()!=page.document_frame->x()+ui::document_side_padding ||
               page.document->y()!=page.document_frame->y()+ui::document_top_padding ||
               page.document_frame->h()!=page.document->h()+ui::document_top_padding+ui::document_bottom_padding)
                throw std::runtime_error("FLTK document margins diverged from shared layout");
        }
    }
};
}

#ifndef DATAPUMP_FLTK_ADAPTER_TEST
int main(int argc,char** argv) {
    return gui_main(argc,argv,"fltk",[](Launch launch){
        theme::apply_palette(launch.color&&Fl::visual(FL_RGB));
        NativeApp app(std::move(launch));return app.run();
    });
}
#endif
