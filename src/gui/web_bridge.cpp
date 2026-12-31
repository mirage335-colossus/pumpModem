#include "web_bridge.hpp"
#include "web_pixels.hpp"
#include "control_interactions.hpp"
#include "document_presentation.hpp"
#include "presentation_palette.hpp"
#include "service_queue.hpp"
#include "text_policy.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace datapump::gui::web {
namespace {
constexpr std::size_t maximum_text=1024*1024,maximum_snapshot=8*1024*1024;
bool bounded_json_text(std::string_view value,std::size_t limit=6*maximum_text) {
    // Keep the previous 1 MiB envelope's worst-case six-byte JSON expansion.
    // Invalid escaped drafts can remain editable, but cannot exhaust a snapshot.
    std::size_t bytes=0;
    for(const unsigned char c:value) {
        bytes+=c=='"'||c=='\\'?2:c<32||c=='<'||c=='>'||c=='&'?6:1;
        if(bytes>limit)return false;
    }
    return true;
}
std::string json_string(std::string_view value) {
    constexpr char hex[]="0123456789abcdef";
    std::string out;out.reserve(value.size()+2);out+='"';
    for(const unsigned char c:value) {
        if(c=='"'||c=='\\') {out+='\\';out+=static_cast<char>(c);}
        else if(c<32||c=='<'||c=='>'||c=='&') {out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
        else out+=static_cast<char>(c);
    }
    out+='"';return out;
}
std::string identifier(std::uint64_t id) {return json_string(std::to_string(id));}
std::string css_rgb(theme::Rgb rgb) {
    return "rgb("+std::to_string(rgb.red)+","+std::to_string(rgb.green)+","+std::to_string(rgb.blue)+")";
}
std::string base64(const std::vector<unsigned char>& bytes) {
    constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out((bytes.size()+2)/3*4,'\0');std::size_t at=0;
    for(std::size_t i=0;i<bytes.size();i+=3) {
        const auto n=static_cast<unsigned>(bytes[i])<<16|
            (i+1<bytes.size()?static_cast<unsigned>(bytes[i+1])<<8:0U)|
            (i+2<bytes.size()?static_cast<unsigned>(bytes[i+2]):0U);
        out[at++]=alphabet[n>>18];out[at++]=alphabet[(n>>12)&63];
        out[at++]=i+1<bytes.size()?alphabet[(n>>6)&63]:'=';out[at++]=i+2<bytes.size()?alphabet[n&63]:'=';
    }
    return out;
}
const char* kind_name(ui::Kind kind) {
    switch(kind) {
    case ui::Kind::label:return "label";case ui::Kind::action:return "action";
    case ui::Kind::toggle:return "toggle";case ui::Kind::choice:return "choice";
    case ui::Kind::text:return "text";case ui::Kind::list:return "list";case ui::Kind::bitmap:return "bitmap";
    case ui::Kind::scrollbar:return "scrollbar";
    }
    throw std::invalid_argument("unsupported presentation primitive");
}
const char* service_name(ui::ServiceKind kind) {
    switch(kind) {
    case ui::ServiceKind::open_file:return "open_file";case ui::ServiceKind::save_file:return "save_file";
    case ui::ServiceKind::prompt:return "prompt";case ui::ServiceKind::clipboard:return "clipboard";
    case ui::ServiceKind::open_folder:return "open_folder";
    }
    throw std::invalid_argument("unsupported service primitive");
}
std::string identity(const ui::Control& c) {
    return "control:"+std::to_string(c.surface)+":"+std::to_string(static_cast<int>(c.page))+":"+
        std::to_string(static_cast<int>(c.kind))+":"+std::to_string(static_cast<int>(c.field))+":"+
        std::to_string(static_cast<int>(c.command))+":"+std::to_string(static_cast<int>(c.bitmap))+":"+
        std::to_string(static_cast<int>(c.menu))+":"+std::to_string(c.instance);
}
void rectangle(std::ostream& out,ui::Rect r) {
    out<<"{\"x\":"<<r.x<<",\"y\":"<<r.y<<",\"w\":"<<r.w<<",\"h\":"<<r.h<<'}';
}
ui::Rect rectangle(ui::DocumentRect r) {return {r.x,r.y,r.width,r.height};}
void geometry(std::ostream& out,const ui::ControlLayout& layout) {
    out<<"{\"frame\":";rectangle(out,layout.frame);
    out<<",\"widget\":";rectangle(out,layout.widget);
    out<<",\"label\":";rectangle(out,layout.label);
    out<<",\"suggestions\":";rectangle(out,layout.suggestions);
    out<<",\"caption\":";rectangle(out,layout.caption);
    out<<",\"hasLabel\":"<<(layout.has_label?"true":"false")
       <<",\"hasSuggestions\":"<<(layout.has_suggestions?"true":"false")
       <<",\"hasCaption\":"<<(layout.has_caption?"true":"false")
       <<",\"border\":"<<(layout.border?"true":"false")
       <<",\"captionOverlay\":"<<(layout.caption_overlay?"true":"false")<<'}';
}
void bitmap(std::ostream& out,const BitmapSource& source,int width,int height,std::uint64_t revision,bool use_color,
            bool wide_bitmap) {
    const auto image=detail::render_bitmap(source,width,height,use_color,wide_bitmap);
    const auto runs=detail::rgb_runs(image.pixels());
    out<<"{\"revision\":"<<identifier(revision)<<",\"width\":"<<image.width()<<",\"height\":"<<image.height()<<",\"sampling\":"
       <<json_string(source.sampling()==BitmapSampling::discrete?"discrete":"continuous")
       // This generated alphabet has no JSON-significant characters. Source
       // text still always passes through json_string; pixel bytes never do.
       <<(runs.empty()?",\"rgb\":\"":",\"rgbRuns\":\"")<<base64(runs.empty()?image.pixels():runs)<<"\"}";
}
ui::Key key(int value) {
    if(value<static_cast<int>(ui::Key::other)||value>static_cast<int>(ui::Key::del))return ui::Key::other;
    return static_cast<ui::Key>(value);
}
struct Pointer {
    std::uint64_t revision=0;
    unsigned x=0,y=0,width=0,height=0;
};
// Pointer phases reserved for sweepable bitmaps in the renderer. Ordinary
// samples, drags and secondary presses continue to use 0, 1 and 2.
constexpr int sweep_leave=3,sweep_press=4,sweep_release=5,sweep_cancel=6,sweep_reset=7;
std::optional<Pointer> pointer(std::string_view value) {
    if(value.size()>100)return {};
    std::array<std::uint64_t,5> fields{};
    for(std::size_t i=0;i<fields.size();++i) {
        const auto parsed=std::from_chars(value.data(),value.data()+value.size(),fields[i]);
        if(parsed.ec!=std::errc{})return {};
        value.remove_prefix(static_cast<std::size_t>(parsed.ptr-value.data()));
        if(i+1<fields.size()) {
            if(value.empty()||value.front()!=' ')return {};
            value.remove_prefix(1);
        }
    }
    if(!value.empty()||!fields[3]||!fields[4]||fields[3]>16384||fields[4]>16384||
       fields[1]>=fields[3]||fields[2]>=fields[4])return {};
    return Pointer{fields[0],static_cast<unsigned>(fields[1]),static_cast<unsigned>(fields[2]),
        static_cast<unsigned>(fields[3]),static_cast<unsigned>(fields[4])};
}
}
struct Bridge::Impl {
    explicit Impl(Application& value):app(value) {}
    struct Target {
        enum class Type {control,page,action,detached};
        Type type=Type::control;
        ui::Control control{};
        ui::Page page=ui::Page::count;
        ui::Command action=ui::Command::none;
        bool enabled=true;
        std::uint64_t pointer_revision=0;
        unsigned pointer_width=0,pointer_height=0;
        std::string document_key;
        std::optional<ui::DocumentActionIdentity> document_action;
    };
    Application& app;
    std::uint64_t epoch=1,sequence=0,next_id=1,service_id=0;
    std::uint64_t copy_request=0,copy_sequence=0;
    std::map<std::string,std::uint64_t> identities;
    std::map<std::string,std::uint64_t> retained;
    std::map<std::uint64_t,Target> targets;
    // Only an admitted press can be released. Keep the declaration alive
    // across presentation changes so a withdrawn button cannot leave a key down.
    std::map<std::uint64_t,ui::Control> pressed;
    std::optional<std::chrono::steady_clock::time_point> key_activity;
    std::chrono::steady_clock::time_point pointer_activity{};
    void release_keyboard() {
        if(key_activity)app.release_keys();
        key_activity.reset();
    }
    void release_pressed() {
        for(const auto& [id,control]:pressed)app.press(control,false);
        pressed.clear();
        release_keyboard();
    }
    std::map<std::string,unsigned> occurrences;
    std::string signature;
    std::string previous_payload;
    std::uint64_t presentation_revision=0;
    struct CachedBitmap {std::uint64_t revision=0;int width=0,height=0;bool color=false;std::string json;};
    std::map<std::string,CachedBitmap> bitmaps;
    std::map<std::string,bool> used_bitmaps;
    std::uint64_t bitmap_serial=0,document_revision=0;
    std::shared_ptr<const ui::DocumentNode> document_source;
    struct TextMeasure {std::uint64_t id=0;int width=0,height=-1;bool used=false;};
    std::map<std::string,TextMeasure> text_measures;
    std::map<const ui::DocumentNode*,TextMeasure*> node_measures;
    ui::ServiceQueue services;
    int width=1000,height=760;
    bool initialized=false;
    void picture(std::ostream& out,const std::string& key,const BitmapSource& source,
                 std::uint64_t revision,int width,int height,bool wide_bitmap=false) {
        const auto [w,h]=detail::bounded_bitmap_extent(width,height,wide_bitmap);
        used_bitmaps[key]=true;
        auto& cached=bitmaps[key];
        if(cached.json.empty()||cached.revision!=revision||cached.width!=w||cached.height!=h||cached.color!=app.launch.color) {
            std::ostringstream encoded;bitmap(encoded,source,w,h,++bitmap_serial,app.launch.color,wide_bitmap);
            cached={revision,w,h,app.launch.color,encoded.str()};
        }
        // Every snapshot remains independently usable after queue coalescing.
        // Reuse the whole encoding, including JSON quoting, on unchanged polls.
        out<<cached.json;
    }
    std::uint64_t fresh() {
        if(next_id==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("web identifier space exhausted");
        return next_id++;
    }
    std::uint64_t target(std::string name,Target value) {
        name+=':'+std::to_string(occurrences[name]++);
        auto it=identities.find(name);
        const auto id=it==identities.end()?fresh():it->second;
        retained.emplace(std::move(name),id);targets.emplace(id,std::move(value));
        if(targets.size()>8192)throw std::length_error("too many web presentation elements");
        return id;
    }
    std::string current_signature() const {
        std::string out=std::to_string(static_cast<int>(app.page()))+":";
        const auto overlay=app.overlay();out+=std::to_string(overlay?overlay->generation:0);
        for(const auto& [id,item]:targets) {
            out+=':'+std::to_string(id);
            if(item.type==Target::Type::control) {
                const auto p=app.control(item.control);
                out+=':'+std::to_string(p.state.text_history_revision);
            }
        }
        return out;
    }
    void synchronize_services() {
        const auto old=services.current()?services.current()->id:0;
        services.synchronize(app.take_services(),app.closing());
        const auto* request=services.next();
        if(!request)service_id=0;
        else if(!service_id||request->id!=old)service_id=fresh();
        app.set_service_active(request!=nullptr);
    }
    std::string foreground(ui::TextTone tone,bool enabled) const {
        if(tone==ui::TextTone::normal)return {};
        return css_rgb(theme::text_rgb(tone,app.launch.color,enabled));
    }
    void options(std::ostream& out,const ui::FieldState& state,bool inherited_enabled) {
        out<<"[";bool first=true;
        for(const auto& option:state.options) {
            if(!first)out<<',';
            first=false;
            out<<"{\"id\":"<<json_string(option.id)<<",\"label\":"<<json_string(option.label)
               <<",\"enabled\":"<<(option.enabled?"true":"false")
               <<",\"tone\":"<<static_cast<int>(option.text_tone)
               <<",\"foreground\":"<<json_string(foreground(option.text_tone,
                    inherited_enabled&&state.enabled&&option.enabled))<<'}';
        }
        out<<']';
    }
    void control(std::ostream& out,const ui::Control& c,bool overlay=false,
                 std::string document_key={},bool inherited_enabled=true,
                 std::span<const ui::Control* const> menu_items={},const ui::ControlLayout* document_geometry=nullptr) {
        const auto p=app.control(c);const auto& s=p.state;
        const auto menu=menu_items.empty()?std::optional<MenuPresentation>{}:app.menu(menu_items);
        if(menu?!menu->visible:!p.visible)return;
        Target t;t.control=c;t.document_key=document_key;t.enabled=inherited_enabled;
        const auto id=target(document_key.empty()?identity(c):document_key,t);
        const auto layout=document_geometry?*document_geometry:app.control_layout(c,width,height);
        out<<"{\"id\":"<<identifier(id)<<",\"kind\":"<<json_string(menu?"menu":kind_name(c.kind))
           <<",\"label\":"<<json_string(menu?c.menu_label:p.label)<<",\"help\":"<<json_string(p.help(c))
           <<",\"enabled\":"<<((menu?menu->enabled:p.enabled)&&inherited_enabled?"true":"false")<<",\"persistent\":"<<(c.persistent?"true":"false")
           <<",\"overlay\":"<<(overlay?"true":"false")<<",\"row\":"<<c.row
           <<",\"stretch\":"<<c.stretch<<",\"multiline\":"<<(c.multiline?"true":"false")
           <<",\"readOnly\":"<<(c.read_only?"true":"false")<<",\"byteLimit\":"<<c.byte_limit
           <<",\"momentary\":"<<(c.release!=ui::Command::none?"true":"false")
           <<",\"styledText\":"<<(c.styled_text?"true":"false")
           <<",\"followTail\":"<<(c.follow_tail?"true":"false")<<",\"activateOnSelect\":"<<(c.activate_on_select?"true":"false")
           <<",\"copyOnActivate\":"<<(p.copy_on_activate?"true":"false")
           <<",\"submit\":"<<(app.submit_gesture(c,false,false)||app.submit_gesture(c,true,false)?"true":"false")
           <<",\"submitEnter\":"<<(app.submit_gesture(c,false,false)?"true":"false")
           <<",\"submitCtrlEnter\":"<<(app.submit_gesture(c,true,false)?"true":"false")
           <<",\"tabNavigation\":"<<(c.tab_navigation?"true":"false")
           <<",\"text\":"<<json_string(s.text)<<",\"displayText\":"<<json_string(s.display_text)
           <<",\"disabledText\":"<<json_string(s.disabled_text)
           <<",\"transientText\":"<<json_string(s.transient_text)
           <<",\"selected\":"<<json_string(s.selected)<<",\"checked\":"<<(s.checked?"true":"false")
           <<",\"tone\":"<<static_cast<int>(s.text_tone)<<",\"bold\":"<<(s.text_bold?"true":"false")<<",\"history\":"<<identifier(s.text_history_revision)
           <<",\"foreground\":"<<json_string(foreground(ui::choice_text_tone(s),p.enabled&&inherited_enabled))
           <<",\"labelForeground\":"<<json_string(foreground(s.text_tone,p.enabled&&inherited_enabled))
           <<",\"cursorEnd\":"<<identifier(s.text_cursor_end_revision)
           <<",\"fontSize\":"<<c.font_size<<",\"rowHeight\":"<<c.list_row_height
           <<",\"emptyText\":"<<json_string(c.empty_text)<<",\"geometry\":";
        geometry(out,layout);
        if(c.styled_text) {
            out<<",\"textPalette\":{\"authenticated\":"<<json_string(css_rgb(theme::auth_text))
               <<",\"unsigned\":"<<json_string(css_rgb(theme::unsigned_text))
               <<",\"transmitted\":"<<json_string(css_rgb(theme::transmitted_text))
               <<",\"sos\":"<<json_string(css_rgb(theme::sos_text))
               <<",\"background\":"<<json_string(css_rgb(theme::auth_background))
               <<",\"outline\":"<<json_string(css_rgb(theme::auth_outline))<<"},\"spans\":[";
            bool first_span=true;
            for(const auto& span:s.spans) {
                if(span.begin>span.end||span.end>s.text.size())continue;
                if(!first_span)out<<',';
                first_span=false;
                out<<"{\"begin\":"<<span.begin<<",\"end\":"<<span.end
                   <<",\"authenticated\":"<<(!span.sos&&!span.key.empty()?"true":"false")
                   <<",\"transmitted\":"<<(span.transmitted?"true":"false")
                   <<",\"sos\":"<<(span.sos?"true":"false")<<'}';
            }
            out<<']';
        }
        if(c.appends_text)out<<",\"appendOnlyText\":true";
        if(c.reveal_selection)out<<",\"revealSelection\":true";
        if(c.kind==ui::Kind::scrollbar)
            out<<",\"scroll\":{\"position\":"<<s.scroll.position<<",\"maximum\":"<<s.scroll.maximum
               <<",\"page\":"<<s.scroll.page<<'}'
               <<",\"horizontalScrollbar\":"<<(c.horizontal_scrollbar?"true":"false")
               <<",\"wheelStep\":"<<c.wheel_step
               <<",\"click\":"<<(c.click!=ui::Command::none?"true":"false");
        out<<",\"options\":";
        if(menu) {
            out<<'[';bool first=true;
            for(const auto* item:menu_items) {
                const auto presented=app.control(*item);if(!presented.visible)continue;
                auto item_id=id;
                if(item!=&c) {Target action;action.control=*item;action.enabled=inherited_enabled;item_id=target(identity(*item),action);}
                if(!first)out<<',';
                first=false;
                out<<"{\"id\":"<<identifier(item_id)<<",\"label\":"<<json_string(presented.label)
                   <<",\"enabled\":"<<(presented.enabled&&inherited_enabled?"true":"false")<<'}';
            }
            out<<']';
        } else options(out,s,p.enabled&&inherited_enabled);
        out<<",\"records\":[";bool first=true;
        for(const auto& record:s.records) {
            if(!first)out<<',';
            first=false;
            out<<"{\"id\":"<<json_string(record.id)<<",\"enabled\":"<<(record.enabled?"true":"false")
               <<",\"activatable\":"<<(record.activatable?"true":"false")<<",\"cells\":[";
            bool first_cell=true;
            for(const auto& cell:record.cells) {
                if(!first_cell)out<<',';
                first_cell=false;
                out<<"{\"text\":"<<json_string(cell.text)<<",\"tone\":"<<static_cast<int>(cell.tone)
                   <<",\"bold\":"<<(cell.bold?"true":"false")<<",\"fontSize\":"<<cell.font_size
                   <<",\"x\":"<<cell.x<<",\"y\":"<<cell.y<<",\"w\":"<<cell.w<<",\"h\":"<<cell.h;
                if(cell.wrap)out<<",\"wrap\":true";
                out<<'}';
            }
            out<<"]}";
        }
        out<<']';
        if(c.kind==ui::Kind::bitmap) {
            const auto [w,h]=detail::bounded_bitmap_extent(layout.widget.w,layout.widget.h,c.wide_bitmap);
            const auto picture=app.bitmap(c,static_cast<unsigned>(c.bitmap_wheel?w:std::clamp(layout.caption.w,1,640)),static_cast<unsigned>(h));
            if(c.wide_bitmap)out<<",\"wideBitmap\":true";
            out<<",\"caption\":"<<json_string(picture.caption)<<",\"bitmap\":";
            this->picture(out,"control:"+std::to_string(id),picture.source,picture.revision,
                layout.widget.w,layout.widget.h,c.wide_bitmap);
            if(c.pointer_coordinates) {
                auto& target=targets.at(id);target.pointer_revision=picture.revision;
                target.pointer_width=static_cast<unsigned>(w);target.pointer_height=static_cast<unsigned>(h);
                out<<",\"pointerCoordinates\":true,\"pointerRevision\":"<<identifier(picture.revision);
                if(c.secondary_pointer)out<<",\"secondaryPointer\":true";
                if(c.bitmap_wheel)out<<",\"bitmapWheel\":true";
                if(picture.pannable)
                    out<<",\"pannable\":true";
            }
            out<<",\"click\":"<<(c.click!=ui::Command::none?"true":"false")
               <<",\"doubleClick\":"<<(c.double_click!=ui::Command::none?"true":"false")
               <<",\"wheel\":"<<((c.bitmap_wheel||c.wheel_up!=ui::Command::none||c.wheel_down!=ui::Command::none)?"true":"false");
            if(c.ctrl_wheel_up!=ui::Command::none||c.ctrl_wheel_down!=ui::Command::none)
                out<<",\"ctrlWheel\":{\"up\":"<<(c.ctrl_wheel_up!=ui::Command::none&&app.enabled(c.ctrl_wheel_up)?"true":"false")
                   <<",\"down\":"<<(c.ctrl_wheel_down!=ui::Command::none&&app.enabled(c.ctrl_wheel_down)?"true":"false")<<'}';
        }
        out<<'}';
    }
    std::map<std::string,unsigned> document_occurrences;
    int document_width() const {return ui::document_content_width(app.page_bounds(width,height).w,16);}
    int measure_text(const ui::DocumentNode& node,int available) {
        const int font=std::max(1,ui::document_extent(node.font_size));
        const auto key=std::to_string(available)+":"+std::to_string(font)+":"+(node.bold?"1:":"0:")+node.text;
        auto [found,added]=text_measures.try_emplace(key);
        auto& value=found->second;
        if(added){value.id=fresh();value.width=available;}
        value.used=true;node_measures[&node]=&value;
        if(text_measures.size()>8192)throw std::length_error("too many web text measurements");
        if(value.height>=0)return value.height;
        // First paint only: the browser supplies its actual wrapped glyph height
        // next. All parent allocation, padding and clipping remain shared C++.
        const int columns=std::max(1,available/font),line=std::max(1,static_cast<int>(std::ceil(font*1.25)));
        std::size_t count=0,lines=1;
        for(const unsigned char c:node.text)if(c=='\n'){++lines;count=0;}else if((c&0xc0)!=0x80&&++count>static_cast<std::size_t>(columns)){++lines;count=1;}
        return static_cast<int>(std::min<std::size_t>(16384,lines*line));
    }
    ui::DocumentPresentation::Layout document_layout(const ui::DocumentPresentation& presentation) {
        return presentation.layout(document_width(),[this](const auto& node,int available){return measure_text(node,available);});
    }
    bool document_control_enabled(const ui::DocumentPresentation::Placement& item) const {
        const auto& node=*item.node->source;
        if(!item.enabled||!node.control)return false;
        const auto& r=item.absolute;
        const auto geometry=ui::document_control_layout(*node.control,app.control(*node.control).state,{r.x,r.y,r.width,r.height});
        const auto& w=geometry.widget;
        const auto visible=ui::document_intersection(item.clip,{w.x,w.y,w.w,w.h});
        return visible.width>0&&visible.height>0;
    }
    static std::string action_key(ui::DocumentActionIdentity identity) {
        return "document-action:"+std::to_string(static_cast<int>(identity.command))+":"+
            std::to_string(identity.instance)+":"+std::to_string(identity.occurrence);
    }
    std::optional<Target> current_document_target(const Target& wanted) {
        ui::DocumentPresentation current;current.reset(app.document(app.page(),document_width()));
        const auto layout=document_layout(current);
        const auto allocated=[&](const ui::DocumentNode* node) {
            return std::any_of(layout.nodes.begin(),layout.nodes.end(),[&](const auto& item){return item.node->source==node&&
                (node->kind==ui::DocumentKind::control?document_control_enabled(item):item.enabled);});
        };
        if(wanted.document_action) {
            const auto* action=current.actions().find(*wanted.document_action);
            if(!action)return {};
            auto result=wanted;result.enabled=action->enabled&&allocated(action->node);result.action=action->node->command;return result;
        }
        std::map<std::string,unsigned> occurrences;
        std::optional<Target> result;
        const auto visit=[&](auto&& self,const ui::DocumentPresentation::Node& presented,unsigned depth)->void {
            if(depth>64)throw std::length_error("web document nesting limit exceeded");
            const auto& node=*presented.source;
            if(node.kind==ui::DocumentKind::control&&node.control&&ui::document_control_supported(*node.control)&&app.control(*node.control).visible) {
                const auto base="document-control:"+identity(*node.control);
                const auto key=base+":"+std::to_string(occurrences[base]++);
                if(key==wanted.document_key) {result=wanted;result->control=*node.control;result->enabled=presented.enabled&&allocated(&node);}
            }
            for(const auto& child:presented.children)self(self,child,depth+1);
        };
        if(current.root())visit(visit,*current.root(),0);
        return result;
    }
    void document(std::ostream& out,const ui::DocumentPresentation::Layout& layout,std::size_t& cursor,unsigned depth=0,
                  std::string path="root") {
        if(depth>64)throw std::length_error("web document nesting limit exceeded");
        const auto& placement=layout.nodes.at(cursor++);const auto& presented=*placement.node;
        const auto& node=*presented.source;
        constexpr const char* kinds[]={"column","row","text","bitmap","action","control"};
        out<<"{\"kind\":"<<json_string(kinds[static_cast<unsigned>(node.kind)])<<",\"text\":"<<json_string(node.text)
           <<",\"tone\":"<<static_cast<int>(node.tone)<<",\"bold\":"<<(node.bold?"true":"false")
           <<",\"border\":"<<(node.border?"true":"false")<<",\"enabled\":"<<(placement.enabled?"true":"false")
           <<",\"width\":"<<node.width<<",\"height\":"<<node.height<<",\"padding\":"<<node.padding
           <<",\"top\":"<<node.top<<",\"bottom\":"<<node.bottom<<",\"right\":"<<node.right
           <<",\"fontSize\":"<<node.font_size<<",\"fill\":"<<static_cast<unsigned>(node.fill)
           <<",\"equalHeight\":"<<(node.equal_height?"true":"false");
        // Neutral labels inherit the host's system colors in both browser schemes.
        if((node.kind==ui::DocumentKind::text||node.kind==ui::DocumentKind::action)&&
           node.tone!=ui::DocumentTone::text&&node.tone!=ui::DocumentTone::muted)
            out<<",\"foreground\":"<<json_string(css_rgb(theme::text_rgb(node.tone,app.launch.color,placement.enabled)));
        out<<",\"geometry\":{\"frame\":";rectangle(out,rectangle(placement.relative));
        out<<",\"content\":";rectangle(out,rectangle(placement.content));
        out<<",\"allocated\":"<<(placement.allocated?"true":"false")<<'}';
        if(const auto found=node_measures.find(&node);found!=node_measures.end())
            out<<",\"measure\":{\"id\":"<<identifier(found->second->id)<<",\"width\":"<<found->second->width<<",\"height\":"<<found->second->height<<'}';
        if(node.kind==ui::DocumentKind::control&&node.control&&ui::document_control_supported(*node.control)) {
            out<<",\"control\":";
            if(app.control(*node.control).visible) {
                const auto base="document-control:"+identity(*node.control);
                const auto geometry=ui::document_control_layout(*node.control,app.control(*node.control).state,
                    {0,0,placement.absolute.width,placement.absolute.height});
                control(out,*node.control,false,base+":"+std::to_string(document_occurrences[base]++),document_control_enabled(placement),{},&geometry);
            } else out<<"null";
        }
        if(node.kind==ui::DocumentKind::action&&presented.action) {
            Target t;t.type=Target::Type::action;t.action=node.command;t.enabled=placement.enabled;
            t.document_action=presented.action;t.document_key=action_key(*presented.action);
            const auto id=target(t.document_key,t);
            out<<",\"id\":"<<identifier(id)<<",\"available\":"<<(placement.enabled&&app.enabled(node.command)?"true":"false");
        }
        if(node.kind==ui::DocumentKind::bitmap) {
            out<<",\"bitmap\":";picture(out,"document:"+path,node.plot,document_revision,
                placement.content.width,placement.content.height);
        }
        out<<",\"children\":[";bool first=true;
        std::size_t index=0;
        for(std::size_t child=0;child<presented.children.size();++child) {if(!first)out<<',';first=false;document(out,layout,cursor,depth+1,path+":"+std::to_string(index++));}
        out<<"]}";
    }
};
Bridge::Bridge(Application& application):impl_(std::make_unique<Impl>(application)) {
    application.enable_service_completions(true);application.set_local_key_files_available(false);
}
Bridge::~Bridge() {impl_->release_pressed();impl_->app.enable_service_completions(false);}
void Bridge::poll_keys(std::chrono::steady_clock::time_point now) {
    auto& s=*impl_;
    // A missing browser can leave a momentary paddle repeating forever.
    // Release pointer and keyboard sources together when their lease expires.
    constexpr auto timeout=std::chrono::seconds(3);
    if((s.key_activity&&now-*s.key_activity>timeout)||(!s.pressed.empty()&&now-s.pointer_activity>timeout))
        s.release_pressed();
}
std::uint64_t Bridge::generation() const {return impl_->epoch;}
std::uint64_t Bridge::last_sequence() const {return impl_->sequence;}
void Bridge::reconnect() {
    auto& s=*impl_;
    s.release_pressed();
    if(const auto* request=s.services.next()) {
        ui::ServiceResult result{request->id,true,{},{}};
        if(s.services.complete(result))s.app.complete_service(std::move(result));
    }
    s.copy_request=s.copy_sequence=0;
    s.service_id=0;s.app.set_service_active(false);++s.epoch;s.signature.clear();s.initialized=false;
    s.targets.clear();s.identities.clear();s.bitmaps.clear();s.document_source.reset();s.text_measures.clear();s.node_measures.clear();s.sequence=0;
}
std::optional<ui::ServiceRequest> Bridge::service(std::uint64_t id) const {
    const auto& s=*impl_;const auto* request=s.services.current();
    if(!id||id!=s.service_id||!request||(request->valid&&!*request->valid))return {};
    return *request;
}
std::string Bridge::snapshot(int width,int height) {
    // Shared desktop geometry assumes its declared minimum extent. A small
    // browser viewport scrolls this same surface, rather than rearranging the
    // application's controls according to a second backend-specific layout.
    auto& s=*impl_;const auto sizing=s.app.window_sizing();
    s.width=std::clamp(width,sizing.min_width,4096);s.height=std::clamp(height,sizing.min_height,4096);
    s.synchronize_services();
    if(s.initialized&&s.current_signature()!=s.signature) {
        s.release_pressed();++s.epoch;
    }
    if(s.service_id)s.release_pressed();
    s.retained.clear();s.targets.clear();s.occurrences.clear();s.document_occurrences.clear();s.used_bitmaps.clear();
    s.node_measures.clear();for(auto& [key,value]:s.text_measures)value.used=false;
    std::ostringstream body;
    if(s.app.launch.simulation_only) {
        const auto startup=s.app.simulation_startup();
        body<<",\"simulationStartup\":{\"state\":"<<json_string(!startup.error.empty()?"failed":startup.ready?"ready":"pending");
        if(!startup.error.empty())body<<",\"reason\":"<<json_string(startup.error);
        body<<'}';
    }
    body<<",\"title\":"<<json_string(ui::window_title())
        <<",\"ack\":"<<identifier(s.sequence)<<",\"closing\":"<<(s.app.closing()?"true":"false")
        <<",\"audioAllowed\":"<<(s.app.audio_allowed()?"true":"false")
        <<",\"layout\":{\"width\":"<<s.width<<",\"height\":"<<s.height<<",\"page\":";
    rectangle(body,s.app.page_bounds(s.width,s.height));
    const auto page=std::find_if(ui::pages().begin(),ui::pages().end(),[&](const auto& p){return p.id==s.app.page();});
    if(page!=ui::pages().end()&&page->scrollable)
        body<<",\"scrollPage\":"<<json_string(page->name);
    body<<",\"documentPadding\":{\"side\":"<<ui::document_side_padding<<",\"top\":"<<ui::document_top_padding
        <<",\"bottom\":"<<ui::document_bottom_padding<<"}},\"tabs\":[";
    bool first=true;
    for(const auto& tab:s.app.tab_layout(s.width,s.height)) {
        if(!tab.visible)continue;
        Impl::Target target;target.type=Impl::Target::Type::page;target.page=tab.page;
        const auto id=s.target("page:"+std::to_string(static_cast<int>(tab.page)),target);
        const auto& definition=*std::find_if(ui::pages().begin(),ui::pages().end(),[&](const auto& p){return p.id==tab.page;});
        if(!first)body<<',';
        first=false;
        body<<"{\"id\":"<<identifier(id)<<",\"label\":"<<json_string(definition.title)
            <<",\"selected\":"<<(s.app.page()==tab.page?"true":"false")<<",\"frame\":";
        rectangle(body,tab.frame);body<<'}';
    }
    body<<"],\"controls\":[";first=true;
    for(const auto& group:ui::control_groups(ui::console_screen())) {
        const auto& c=*group.control;
        if(c.document_only||(!c.persistent&&c.page!=s.app.page())||
            (group.menu_items.empty()?!s.app.control(c).visible:!s.app.menu(group.menu_items).visible))continue;
        if(!first)body<<',';
        first=false;s.control(body,c,false,{},true,group.menu_items);
    }
    body<<"],\"detachedMonitor\":";
    if(const auto monitor=s.app.detached_monitor()) {
        const auto picture=s.app.bitmap(monitor->plot,640,320,true);
        // If the main plot is inactive this bitmap establishes the page
        // height. Serialize the resulting range in this same snapshot.
        const auto history=s.app.detached_monitor()->history;
        Impl::Target target;target.type=Impl::Target::Type::detached;target.control=monitor->plot;
        target.pointer_revision=picture.revision;target.pointer_width=640;target.pointer_height=320;
        const auto id=s.target("detached-monitor:"+identity(monitor->plot),target);
        body<<"{\"id\":"<<identifier(id)<<",\"title\":"<<json_string(monitor->title)
            <<",\"openRequest\":"<<identifier(monitor->open_request)
            <<",\"readoutLabel\":"<<json_string(monitor->readout_label)
            <<",\"readout\":"<<json_string(monitor->readout==ui::Field::count?std::string{}:s.app.field(monitor->readout).text)
            <<",\"quarantineLabel\":"<<json_string(monitor->quarantine_label)
            <<",\"quarantineEnabled\":"<<(monitor->quarantine_enabled?"true":"false")
            <<",\"caption\":"<<json_string(picture.caption)
            <<",\"history\":{\"position\":"<<history.position
            <<",\"maximum\":"<<history.maximum<<",\"page\":"<<history.page<<'}'
            <<",\"wheelStep\":"<<ui::legacy_waterfall_wheel_rows
            <<",\"wheel\":{\"up\":"<<(monitor->plot.wheel_up!=ui::Command::none?"true":"false")
            <<",\"down\":"<<(monitor->plot.wheel_down!=ui::Command::none?"true":"false")<<'}'
            <<",\"pointerRevision\":"<<identifier(picture.revision)<<",\"bitmap\":";
        s.picture(body,"detached:"+std::to_string(id),picture.source,picture.revision,640,320);
        body<<'}';
    } else body<<"null";
    body<<",\"document\":";
    if(page!=ui::pages().end()&&page->document) {
        const auto document=s.app.document(s.app.page(),s.document_width());
        if(document!=s.document_source){s.document_source=document;++s.document_revision;}
        ui::DocumentPresentation presentation;presentation.reset(document);
        if(presentation.root()){const auto layout=s.document_layout(presentation);std::size_t cursor=0;s.document(body,layout,cursor);}else body<<"null";
    } else body<<"null";
    std::erase_if(s.text_measures,[](const auto& entry){return !entry.second.used;});
    const auto overlay=s.app.overlay();const auto layers=s.app.overlay_layers(s.service_id!=0);
    body<<",\"keyEdgesActive\":"<<(s.app.key_edges_active()&&!s.service_id?"true":"false")
        <<",\"layers\":{\"showBackground\":"<<(layers.show_background?"true":"false")
        <<",\"enableBackground\":"<<(layers.enable_background?"true":"false")
        <<",\"showOverlay\":"<<(layers.show_overlay?"true":"false")
        <<",\"enableOverlay\":"<<(layers.enable_overlay?"true":"false")<<"},\"overlay\":[";
    if(overlay) {first=true;for(const auto& group:ui::control_groups(overlay->controls)) {
        const auto& c=*group.control;
        if(group.menu_items.empty()?!s.app.control(c).visible:!s.app.menu(group.menu_items).visible)continue;
        if(!first)body<<',';
        first=false;s.control(body,c,true,{},true,group.menu_items);
    }}
    body<<"],\"service\":";
    if(const auto request=service(s.service_id);request&&layers.present_services) {
        // A full private message can be much larger than the visible page.
        // Reserve space for the envelope and IDs before escaping its body.
        const auto used=static_cast<std::size_t>(body.tellp())+512;
        if(request->kind==ui::ServiceKind::clipboard&&
           (used>=maximum_snapshot||!bounded_json_text(request->value,maximum_snapshot-used))) {
            ui::ServiceResult cancelled{request->id,true,{},{}};
            if(s.services.complete(cancelled))s.app.complete_service(std::move(cancelled));
            s.app.report_error("Copy cancelled. The full text and current view exceed the 8 MiB web limit.");
            s.service_id=0;s.app.set_service_active(false);body<<"null";
        } else {
            body<<"{\"id\":"<<identifier(s.service_id)<<",\"kind\":"<<json_string(service_name(request->kind))
                <<",\"title\":"<<json_string(request->title)<<",\"value\":"<<json_string(request->value)
                <<",\"byteLimit\":"<<request->byte_limit;
            if(s.copy_request==request->id)body<<",\"copySequence\":"<<identifier(s.copy_sequence);
            body<<'}';
        }
    } else body<<"null";
    body<<'}';
    for(auto it=s.pressed.begin();it!=s.pressed.end();) {
        const auto target=s.targets.find(it->first);
        const auto p=s.app.control(it->second);
        if(target==s.targets.end()||!p.enabled||!p.visible||
           (it->second.surface?!layers.enable_overlay:!layers.enable_background)) {
            s.app.press(it->second,false);it=s.pressed.erase(it);
        } else ++it;
    }
    s.identities=std::move(s.retained);s.signature=s.current_signature();s.initialized=true;
    for(auto i=s.bitmaps.begin();i!=s.bitmaps.end();) {
        if(!s.used_bitmaps.contains(i->first))i=s.bitmaps.erase(i);else ++i;
    }
    const std::string payload=",\"generation\":"+identifier(s.epoch)+body.str();
    if(payload!=s.previous_payload){s.previous_payload=payload;++s.presentation_revision;}
    std::string result="{\"version\":"+std::to_string(protocol_version)+",\"revision\":"+
        identifier(s.presentation_revision)+payload;
    if(result.size()>maximum_snapshot)throw std::length_error("web snapshot exceeds bounded message size");
    return result;
}
Result Bridge::accept(const Event& e) {
    auto& s=*impl_;
    const auto reject=[](const char* error){return Result{false,error};};
    if(e.version!=protocol_version)return reject("Web protocol version mismatch");
    const bool extended_edit=e.kind==EventKind::edit&&e.value.size()<=maximum_edit_value_bytes;
    if((e.value.size()>maximum_text&&!extended_edit)||e.error.size()>4096)return reject("Web event exceeds input limit");
    if(e.value.size()>maximum_text&&!bounded_json_text(e.value))return reject("Web edit exceeds JSON presentation limit");
    if(!s.initialized)return reject("A full snapshot is required before input");
    // Releases must also work when a page or modal has just been withdrawn.
    if(e.kind==EventKind::release_keys&&e.target==0&&e.generation==s.epoch&&e.sequence>s.sequence) {
        s.sequence=e.sequence;s.release_pressed();return {true,{}};
    }
    // A release may arrive after the page or the button has been withdrawn.
    // It can only undo a press already admitted for this generation and ID.
    if(e.kind==EventKind::press&&!e.checked&&e.generation==s.epoch&&e.sequence>s.sequence) {
        const auto down=s.pressed.find(e.target);
        if(down!=s.pressed.end()) {
            s.sequence=e.sequence;s.app.press(down->second,false);s.pressed.erase(down);return {true,{}};
        }
    }
    if(s.current_signature()!=s.signature) {
        s.release_pressed();++s.epoch;s.initialized=false;
        return reject("Presentation changed; obtain a fresh snapshot");
    }
    if(e.generation!=s.epoch)return reject("Stale web presentation generation");
    if(e.sequence==0||e.sequence<=s.sequence)return reject("Duplicate or out-of-order web event");
    // Consume every admitted envelope once, including invalid operations. A
    // rejected action cannot later become a valid replay under the same number.
    s.sequence=e.sequence;
    if(e.kind==EventKind::measure) {
        if(e.target!=0||e.value.size()>32768)return reject("Invalid web measurement batch");
        std::map<std::uint64_t,Impl::TextMeasure*> pending;
        for(auto& [key,value]:s.text_measures)pending.emplace(value.id,&value);
        std::map<std::uint64_t,int> values;std::string_view remaining=e.value;
        while(!remaining.empty()) {
            std::uint64_t id=0;int measured=0;
            auto parsed=std::from_chars(remaining.data(),remaining.data()+remaining.size(),id);
            if(parsed.ec!=std::errc{}||parsed.ptr==remaining.data()+remaining.size()||*parsed.ptr!=' ')return reject("Malformed web measurement");
            remaining.remove_prefix(static_cast<std::size_t>(parsed.ptr-remaining.data())+1);
            parsed=std::from_chars(remaining.data(),remaining.data()+remaining.size(),measured);
            if(parsed.ec!=std::errc{}||parsed.ptr==remaining.data()+remaining.size()||*parsed.ptr!='\n'||measured<0||measured>16384||!pending.contains(id)||values.contains(id))
                return reject("Unknown or out-of-range web measurement");
            remaining.remove_prefix(static_cast<std::size_t>(parsed.ptr-remaining.data())+1);values.emplace(id,measured);
            if(values.size()>512)return reject("Too many web measurements");
        }
        for(const auto& [id,value]:values)pending.at(id)->height=value;
        return {true,{}};
    }
    if(e.kind==EventKind::close) {s.app.close();return {true,{}};}
    if(e.kind==EventKind::key) {
        if(e.amount<0||e.amount>static_cast<int>(ui::Key::del))return reject("Unknown key primitive");
        return {s.app.overlay_key({key(e.amount),e.ctrl,e.shift,e.alt},s.service_id!=0),{}};
    }
    if(e.kind==EventKind::key_edge||e.kind==EventKind::key_heartbeat) {
        if(e.target!=0||s.service_id)return reject("Keyboard input is unavailable");
        if(e.kind==EventKind::key_heartbeat) {
            // A delayed heartbeat cannot re-arm a key after the lease expired.
            // Pointer-only holds end at mouse-up. Do not create a keyboard
            // lease that could later cancel an unrelated practice example.
            if(!s.pressed.empty())s.pointer_activity=std::chrono::steady_clock::now();
            if(!s.key_activity)return {true,{}};
            if(!s.app.key_edges_active()) {s.release_pressed();return {true,{}};}
        } else {
            if(e.amount<static_cast<int>(ui::Key::left)||e.amount>static_cast<int>(ui::Key::down))
                return reject("Unknown practice key");
            if(!s.app.key_edge({key(e.amount),e.ctrl,e.shift,e.alt},e.checked))
                return reject("Keyboard input is unavailable");
        }
        s.key_activity=std::chrono::steady_clock::now();
        return {true,{}};
    }
    if(e.kind==EventKind::service) {
        const auto request=service(e.target);
        if(!request)return reject("Unknown or revoked web service");
        ui::ServiceResult result{request->id,e.cancelled,e.value,e.error,e.track_completion};
        if(!s.services.complete(result))return reject("Web service is no longer active");
        s.service_id=0;s.app.set_service_active(false);s.app.complete_service(std::move(result));return {true,{}};
    }
    const auto found=s.targets.find(e.target);
    if(found==s.targets.end())return reject("Unknown web control identifier");
    auto target=found->second;
    if(!target.document_key.empty()) {
        const auto current=s.current_document_target(target);
        if(!current||!current->enabled)return reject("Document declaration was withdrawn or disabled");
        target=*current;
    }
    if(s.service_id)return reject("A platform service is active");
    if(target.type==Impl::Target::Type::detached) {
        const auto monitor=s.app.detached_monitor();
        if(!monitor||identity(monitor->plot)!=identity(target.control))return reject("Monitor is no longer open");
        if(e.kind==EventKind::monitor_close) {s.app.close_detached_monitor();return {true,{}};}
        if(e.kind==EventKind::monitor_quarantine) {
            if(!monitor->quarantine_enabled)return reject("Monitor key is unavailable");
            s.app.detached_monitor_quarantine();return {true,{}};
        }
        if(e.kind==EventKind::monitor_wheel) {
            if((e.amount!=1&&e.amount!=-1)||
               (e.amount>0?monitor->plot.wheel_up:monitor->plot.wheel_down)==ui::Command::none)
                return reject("Invalid monitor wheel amount");
            s.app.scroll_detached_monitor(e.amount);return {true,{}};
        }
        if(e.kind==EventKind::scroll) {
            if(e.amount<0||e.amount>monitor->history.maximum)return reject("Invalid monitor history position");
            s.app.seek_detached_monitor(e.amount,e.checked);return {true,{}};
        }
        if(e.kind!=EventKind::pointer)return reject("Input kind does not match monitor");
        const auto position=pointer(e.value);
        if(!position||position->revision!=target.pointer_revision||position->width!=target.pointer_width||
           position->height!=target.pointer_height)return reject("Stale or invalid monitor coordinates");
        s.app.bitmap_pointer(monitor->plot,position->x,position->y,position->width,position->height,
            e.checked,position->revision,true,e.amount==1);return {true,{}};
    }
    if(target.type==Impl::Target::Type::page) {
        if(e.kind!=EventKind::navigate)return reject("Input kind does not match navigation");
        if(!s.app.page_visible(target.page))return reject("Web page is no longer available");
        if(!s.app.overlay_layers().enable_background)return reject("Background navigation is blocked");
        s.app.navigate(target.page);return {true,{}};
    }
    if(target.type==Impl::Target::Type::action) {
        if(e.kind!=EventKind::activate||!target.enabled||!s.app.enabled(target.action)||!s.app.overlay_layers().enable_background)
            return reject("Document action is unavailable");
        s.app.dispatch(target.action);return {true,{}};
    }
    const auto& c=target.control;const auto p=s.app.control(c);const auto& state=p.state;
    if(e.value.size()>maximum_text&&e.value.size()>c.byte_limit)
        return reject("Web event exceeds this control's input limit");
    const auto layers=s.app.overlay_layers();
    if(!p.enabled||!p.visible||(c.surface?!layers.enable_overlay:!layers.enable_background))return reject("Web control is unavailable");
    const auto option=[&]{return std::any_of(state.options.begin(),state.options.end(),[&](const auto& v){return v.id==e.value&&v.enabled;});};
    const auto bitmap_position=[&]() -> std::optional<Pointer> {
        if(c.kind!=ui::Kind::bitmap||!c.pointer_coordinates)return {};
        const auto pos=pointer(e.value);
        if(!pos||pos->revision!=target.pointer_revision||pos->width!=target.pointer_width||
           pos->height!=target.pointer_height)return {};
        return pos;
    };
    switch(e.kind) {
    case EventKind::press:
        if(c.kind!=ui::Kind::action||c.release==ui::Command::none||!e.checked)
            return reject("Control does not accept a momentary press");
        if(s.pressed.contains(e.target))return reject("Control is already pressed");
        s.app.press(c,true);s.pressed.emplace(e.target,c);
        s.pointer_activity=std::chrono::steady_clock::now();break;
    case EventKind::pointer: {
        // Leave, cancellation and release outside the captured bitmap have
        // no in-bounds sample. They can never select a new frequency.
        if(c.kind==ui::Kind::bitmap&&c.pointer_coordinates&&c.bitmap_wheel&&!e.checked&&
           (e.amount==sweep_leave||e.amount==sweep_release||e.amount==sweep_cancel)&&
           e.value==std::to_string(target.pointer_revision)) {
            const auto phase=e.amount==sweep_release?BitmapPhase::release:
                e.amount==sweep_cancel?BitmapPhase::cancel:BitmapPhase::sample;
            s.app.bitmap_pointer(c,target.pointer_width,target.pointer_height,target.pointer_width,
                                 target.pointer_height,false,target.pointer_revision,false,false,false,phase);
            break;
        }
        const auto position=bitmap_position();
        if(!position)return reject("Stale or invalid bitmap coordinates");
        auto phase=BitmapPhase::sample;
        if(c.bitmap_wheel&&!e.checked&&(e.amount==sweep_press||e.amount==sweep_release||e.amount==sweep_reset))
            phase=e.amount==sweep_press?BitmapPhase::press:
                e.amount==sweep_release?BitmapPhase::release:BitmapPhase::reset;
        else if(e.amount<0||e.amount>2||(e.amount==2&&(!c.secondary_pointer||!e.checked))||
                (c.bitmap_wheel&&e.checked!=(e.amount==1)))
            return reject("Invalid bitmap pointer button");
        s.app.bitmap_pointer(c,position->x,position->y,position->width,position->height,
                             e.checked,position->revision,false,e.amount==1,e.amount==2,phase);break;
    }
    case EventKind::text_hover: {
        std::uint64_t revision=0;
        const auto parsed=std::from_chars(e.value.data(),e.value.data()+e.value.size(),revision);
        if(c.kind!=ui::Kind::text||!c.read_only||!c.styled_text||e.amount<0||
           static_cast<std::size_t>(e.amount)>=state.text.size()||parsed.ec!=std::errc{}||
           parsed.ptr!=e.value.data()+e.value.size()||revision!=state.text_cursor_end_revision)
            return reject("Stale or invalid text hover");
        s.app.text_hover(c,static_cast<std::size_t>(e.amount),revision);break;
    }
    case EventKind::edit: {
        if(c.kind!=ui::Kind::text||c.read_only)return reject("Control does not accept text edits");
        auto text=e.value;
        if(c.appends_text&&e.amount!=0) {
            // The browser edits its displayed buffer while the suite can add
            // rows in the worker. The unseen suffix is already ordered.
            if(e.amount<0)return reject("The test log changed. Obtain a fresh snapshot before editing it.");
            const int base=e.amount-1;
            if(static_cast<std::size_t>(base)>state.text.size()||ui::text_boundary(state.text,base)!=base)
                return reject("The test log changed. Obtain a fresh snapshot before editing it.");
            text.append(std::string_view(state.text).substr(static_cast<std::size_t>(base)));
        }
        if(const auto error=ui::edit_error(text,c.multiline,c.byte_limit);!error.empty())return {false,error};
        s.app.edit(c,std::move(text));break;
    }
    case EventKind::select:
        if(c.kind!=ui::Kind::choice&&c.kind!=ui::Kind::list)return reject("Control does not select");
        if(!option()&&!std::any_of(state.records.begin(),state.records.end(),[&](const auto& r){return r.id==e.value&&r.enabled;}))
            return reject("Unknown or disabled option");
        s.app.select(c,e.value);break;
    case EventKind::preset:
        if(c.kind!=ui::Kind::text||c.read_only||!option())return reject("Unknown or disabled preset");
        s.app.preset(c,e.value);break;
    case EventKind::toggle:
        if(c.kind!=ui::Kind::toggle)return reject("Control is not a toggle");
        s.app.toggle(c,e.checked);break;
    case EventKind::activate:
        if(c.kind!=ui::Kind::action||c.release!=ui::Command::none)return reject("Control is not an ordinary action");
        s.app.activate(c);break;
    case EventKind::submit:
        if(c.kind!=ui::Kind::text||!s.app.submit_gesture(c,e.ctrl,e.shift))return reject("Control does not submit this gesture");
        s.app.submit(c,e.ctrl,e.shift);break;
    case EventKind::record: {
        if(c.kind!=ui::Kind::list)return reject("Control is not a record list");
        const auto record=std::find_if(state.records.begin(),state.records.end(),[&](const auto& v){return v.id==e.value;});
        if(record==state.records.end()||!record->enabled||!record->activatable)return reject("Record is unavailable");
        s.app.select(c,e.value);
        if(const auto copy=s.app.activate_record(c,e.value)) {
            s.copy_request=copy;s.copy_sequence=e.sequence;
        }
        break;
    }
    case EventKind::scroll:
        if(c.kind!=ui::Kind::scrollbar)return reject("Control is not a scrollbar");
        if(e.amount<0||e.amount>state.scroll.maximum)return reject("Invalid scrollbar position");
        s.app.scroll(c,e.amount,e.checked);break;
    case EventKind::click:case EventKind::double_click:case EventKind::wheel: {
        if(c.kind!=ui::Kind::bitmap&&!(c.kind==ui::Kind::scrollbar&&e.kind==EventKind::click))
            return reject("Control does not accept this gesture");
        if(e.kind==EventKind::wheel) {
            if(e.amount==0||e.amount < -4||e.amount>4)return reject("Invalid wheel amount");
            if(c.bitmap_wheel) {
                const auto position=bitmap_position();
                if(!position)return reject("Stale or invalid bitmap wheel target");
                s.app.bitmap_wheel(c,e.amount,position->revision,position->width,position->y,position->height);
                break;
            }
            const auto commands=ui::ControlInteractions::wheel(c,e.amount,e.ctrl);
            if(!commands)return reject("Gesture is unavailable");
            commands.dispatch([&](auto command){s.app.gesture(c,command);});
        } else {
            const auto command=e.kind==EventKind::click?c.click:c.double_click;
            if(command==ui::Command::none)return reject("Gesture is unavailable");
            s.app.gesture(c,command);
        }
        break;
    }
    default:return reject("Unknown or mismatched web event kind");
    }
    return {true,{}};
}
}
