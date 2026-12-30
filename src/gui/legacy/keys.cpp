#include "keys.hpp"
#include "../text_policy.hpp"
#include "datapump/execution.hpp"
#include "datapump/received_text.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>

namespace datapump::gui::legacy_ui {
namespace {
using F=ui::Field;
using C=ui::Command;
using KeyInfo=legacy::auth::KeyInfo;
std::string path_text(const std::filesystem::path& path) {
    const auto utf8=path.u8string();return {utf8.begin(),utf8.end()};
}
std::filesystem::path path_from_text(std::string_view text) {
    return std::filesystem::path(std::u8string(text.begin(),text.end()));
}
std::filesystem::path default_directory() {
    const auto environment=[](const char* name) {
        const auto* value=std::getenv(name);
        if(!value)return std::filesystem::path{};
        const std::string_view text(value);
        if(!ui::edit_error(text,false,4096).empty())return std::filesystem::path{};
        auto path=path_from_text(text);
        return path.is_absolute()?path:std::filesystem::path{};
    };
#ifdef _WIN32
    if(auto path=environment("LOCALAPPDATA");!path.empty())return path/"DataPump"/"legacy-keys";
    if(auto path=environment("APPDATA");!path.empty())return path/"DataPump"/"legacy-keys";
#elif defined(__APPLE__)
    if(auto path=environment("HOME");!path.empty())return path/"Library"/"Application Support"/"DataPump"/"legacy-keys";
#else
    if(auto path=environment("XDG_DATA_HOME");!path.empty())return path/"datapump"/"legacy-keys";
    if(auto path=environment("HOME");!path.empty())return path/".local"/"share"/"datapump"/"legacy-keys";
#endif
    return std::filesystem::current_path()/"legacy-keys";
}
std::string folder_uri(const std::filesystem::path& directory) {
    auto text=path_text(std::filesystem::absolute(directory));
#ifdef _WIN32
    std::replace(text.begin(),text.end(),'\\','/');
    if(!text.starts_with('/'))text.insert(text.begin(),'/');
#endif
    constexpr char hex[]="0123456789ABCDEF";
    std::string out="file://";
    for(const unsigned char byte:text) {
        if((byte>='a'&&byte<='z')||(byte>='A'&&byte<='Z')||(byte>='0'&&byte<='9')||
           byte=='/'||byte==':'||byte=='-'||byte=='_'||byte=='.'||byte=='~')out+=static_cast<char>(byte);
        else {out+='%';out+=hex[byte>>4];out+=hex[byte&15];}
    }
    return out;
}
bool handles(C command) {
    switch(command) {
    case C::legacy_open_keys:case C::legacy_generate_keys:case C::legacy_check_all:
    case C::legacy_uncheck_all:case C::legacy_quarantine_all:case C::legacy_quarantine_key:
    case C::legacy_approve_key:case C::legacy_reject_key:return true;
    default:return false;
    }
}
}

struct Keys::Impl {
    Fields& fields;
    std::shared_ptr<legacy::auth::Keyring> ring=std::make_shared<legacy::auth::Keyring>();
    std::filesystem::path directory;
    std::vector<KeyInfo> keys;
    std::set<std::string> checked;
    std::deque<legacy::auth::KeyOffer> offers;
    std::string hovered,signature_issue;
    bool available=true,allow_mutation=true,can_sign=true,closing=false,working=false,dirty=false,verifying=false;
    bool refresh_identity=false,automatic_file_saving=false;
    bool scanning=false,inferred_station=false;
    std::chrono::steady_clock::time_point next_scan=std::chrono::steady_clock::now()+std::chrono::milliseconds(200);
    std::uint64_t mutation=0;
    struct Confirmation {C command;std::vector<std::string> ids;};
    std::optional<Confirmation> confirmation;
    struct Result {
        std::shared_ptr<legacy::auth::Keyring> ring;
        std::vector<KeyInfo> keys;
        std::filesystem::path directory;
        std::string inferred,selected,notice,error;
        bool reviewed_offer=false;
        bool infer_callsign=false;
        std::optional<std::filesystem::path> folder;
    };
    execution::Task worker;
    execution::Task scanner;
    mutable execution::Mutex mutex;
    std::optional<Result> result;
    struct ScanResult {Result result;std::uint64_t mutation=0;};
    std::optional<ScanResult> scanned;
    std::vector<ui::ServiceRequest> services;
    std::set<std::uint64_t> pending_services;
    std::uint64_t next_service=0;

    ui::FieldState& f(F field) {return fields.at(static_cast<std::size_t>(field));}
    const ui::FieldState& f(F field) const {return fields.at(static_cast<std::size_t>(field));}
    explicit Impl(Fields& input):fields(input) {
        f(F::legacy_keys_directory).text=path_text(default_directory());
        f(F::legacy_filter_text).text="party-*";
        f(F::legacy_filter).checked=false;f(F::legacy_not_filter).checked=false;
        f(F::legacy_signature).checked=false;f(F::legacy_receive_keys).checked=false;
        notice("Open a Legacy keys directory or generate a key pair. Signatures require your amateur callsign.");
        rebuild();refresh();
    }
    ~Impl() {
        worker.request_stop();scanner.request_stop();
        if(worker.joinable())worker.join();if(scanner.joinable())scanner.join();
    }
    void apply_save_policy() {
        if(!available||!automatic_file_saving) {
            ring->set_automatic_file_saving(false);
            return;
        }
        try {
            const auto count=ring->set_automatic_file_saving(true,
                path_from_text(f(F::legacy_keys_directory).text));
            if(count&&offers.empty())
                notice("Saved "+std::to_string(count)+" previously accepted Legacy public "+
                       (count==1?"key.":"keys."));
        } catch(const std::exception& error) {
            notice("Automatic public key save failed. "+received_row_text(error.what())+
                   " Resolve the problem, return to Screensaver and choose a modem with saving checked to retry.");
        }
    }
    void notice(std::string text) {f(F::legacy_key_notice).text=std::move(text);}
    void cancel_confirmation() {
        if(!confirmation)return;
        confirmation.reset();notice("Quarantine confirmation cancelled because the selection or filter changed.");
    }
    bool matches(const KeyInfo& key) const {
        const bool match=legacy::auth::matches_filter(key.filename,f(F::legacy_filter_text).text);
        return f(F::legacy_not_filter).checked?!match:match;
    }
    bool visible(const KeyInfo& key) const {return !f(F::legacy_filter).checked||matches(key);}
    const KeyInfo* find(std::string_view id) const {
        const auto found=std::find_if(keys.begin(),keys.end(),[&](const auto& key){return key.id==id;});
        return found==keys.end()?nullptr:&*found;
    }
    const KeyInfo* find_file(std::string_view filename) const {
        const auto found=std::find_if(keys.begin(),keys.end(),[&](const auto& key){return key.filename==filename;});
        return found==keys.end()?nullptr:&*found;
    }
    bool same_inventory(const std::vector<KeyInfo>& other) const {
        return std::ranges::equal(keys,other,[](const auto& a,const auto& b) {
            return a.id==b.id&&a.filename==b.filename&&a.callsign==b.callsign&&
                a.has_private==b.has_private&&a.trusted==b.trusted;
        });
    }
    const KeyInfo* identity() const {
        const auto* key=find(f(F::legacy_identity).selected);return key&&key->has_private?key:nullptr;
    }
    // Only follow a change of local identity while the callsign is still
    // automatic. In particular, don't carry an inferred call to a new store.
    void infer_station(std::string_view call) {
        auto& current=f(F::legacy_callsign).text;
        if(!inferred_station&&!current.empty())return;
        if(!call.empty()) {
            for(const auto& key:keys)if(key.has_private&&key.callsign==call) {
                current=call;f(F::legacy_identity).selected=key.id;
                inferred_station=true;
                return;
            }
        }
        if(inferred_station) {
            current.clear();f(F::legacy_identity).selected.clear();inferred_station=false;
        }
    }
    bool signer_ready() const {
        const auto* selected=identity();if(!selected)return false;
        try {return legacy::auth::normalize_callsign(f(F::legacy_callsign).text)==selected->callsign;}
        catch(const std::exception&) {return false;}
    }
    void show_offer() {
        if(offers.empty())return;
        const auto& offer=offers.front();
        std::string text="Received public key "+received_row_text(offer.filename)+" from "+
            received_row_text(offer.signer_filename.empty()?offer.signer_id:offer.signer_filename)+". ";
        if(offer.protected_key)text+="This key is protected by a private key and cannot be replaced.";
        else if(offer.collision)text+="Another key uses this name. Quarantine any conflicting file before accepting.";
        else text+="Accept trusts this key for this session. Verify the fingerprint first.";
        text+=automatic_file_saving?" Automatic public key saving is on.":" Memory only.";
        text+=" Fingerprint "+received_row_text(offer.id)+".";
        if(offers.size()>1)text+=" "+std::to_string(offers.size()-1)+" more key offers await review.";
        notice(std::move(text));
    }
    void rebuild() {
        auto& identities=f(F::legacy_identity);identities.options.clear();
        std::set<std::string> private_ids;
        for(const auto& key:keys)if(key.has_private&&private_ids.insert(key.id).second)
            identities.options.push_back({key.id,key.callsign+" - "+key.filename});
        if(!identity())identities.selected.clear();
        auto& list=f(F::legacy_key_list);list.records.clear();
        for(const auto& key:keys)if(visible(key)) {
            ui::Record record;record.id=key.filename;record.activatable=false;
            const std::string label=(checked.contains(key.id)?"[x] ":"[ ] ")+key.filename+
                (key.has_private?"  private key protected":key.trusted?"  trusted":"  untrusted");
            record.cells.push_back({label,6,0,-12,28,13,key.trusted?ui::TextTone::normal:ui::TextTone::muted});
            list.records.push_back(std::move(record));
        }
        std::erase_if(checked,[&](const auto& id){return !find(id);});
        if(!find_file(list.selected))list.selected.clear();
        f(F::legacy_cipher).text=keys.empty()?"":std::string(legacy::auth::scheme);
        if(const auto* key=find(hovered);key&&key->trusted)f(F::legacy_hovered_key).text=key->filename;
        else if(!hovered.empty()) {hovered.clear();f(F::legacy_hovered_key).text.clear();}
    }
    void refresh() {
        const bool edit=available&&!closing&&!working&&allow_mutation;
        for(const auto field:{F::legacy_callsign,F::legacy_keys_directory,F::legacy_identity,
                              F::legacy_key_list,F::legacy_filter,F::legacy_not_filter})f(field).enabled=edit;
        f(F::legacy_keys_directory).enabled=edit&&!verifying;
        f(F::legacy_filter_text).enabled=edit&&f(F::legacy_filter).checked;
        f(F::legacy_receive_keys).enabled=available&&!closing&&!working&&!verifying;
        // An invalidated signing configuration must still let the operator
        // clear their explicit signing request. Enabling remains conditional.
        f(F::legacy_signature).enabled=!closing&&!working&&allow_mutation&&
            (f(F::legacy_signature).checked||(available&&can_sign&&signer_ready()));
        f(F::legacy_cipher).enabled=true;f(F::legacy_hovered_key).enabled=true;
        std::string issue;
        if(f(F::legacy_signature).checked) {
            if(!can_sign)issue="This mode cannot carry Legacy signatures. Clear Signature to transmit unsigned, or select PSK or Olivia.";
            else if(!signer_ready())issue="Signature requires a private key and its matching amateur callsign. Clear Signature to transmit unsigned.";
        }
        if(issue!=signature_issue) {
            const bool replacing=f(F::legacy_key_notice).text==signature_issue;
            signature_issue=std::move(issue);
            if(!working&&!confirmation&&offers.empty()) {
                if(!signature_issue.empty())notice(signature_issue);
                else if(replacing)notice("Legacy signatures are ready.");
            }
        }
    }
    void launch(std::string notice_text,std::function<void(Result&,std::stop_token)> action) {
        if(working||closing)return;
        ++mutation;
        confirmation.reset();working=true;notice(std::move(notice_text));refresh();
        if(worker.joinable())worker.join();
        try {
            worker=execution::Task([this,action=std::move(action)](std::stop_token stop) {
                Result out;
                try {if(!stop.stop_requested())action(out,stop);}
                catch(const std::exception& error) {out.error=error.what();}
                catch(...) {out.error="Legacy key operation failed.";}
                std::lock_guard lock(mutex);result=std::move(out);
            });
        }catch(...) {working=false;refresh();throw;}
    }
    static void snapshot(Result& out,const std::shared_ptr<legacy::auth::Keyring>& source) {
        out.ring=source;out.keys=source->keys();out.inferred=source->inferred_callsign();out.directory=source->directory();
    }
    void scan() {
        if(scanning||working||closing||verifying||!available)return;
        const auto now=std::chrono::steady_clock::now();
        if(now<next_scan)return;
        next_scan=now+std::chrono::seconds(1);
        const auto source=ring;const auto stamp=mutation;
        const auto candidate=directory.empty()?path_from_text(f(F::legacy_keys_directory).text):directory;
        const bool unopened=directory.empty();
        if(candidate.empty())return;
        if(scanner.joinable())scanner.join();
        scanning=true;
        try {
            scanner=execution::Task([this,source,stamp,candidate,unopened](std::stop_token stop) {
                ScanResult out;out.mutation=stamp;
                try {
                    if(!stop.stop_requested()) {
                        if(unopened) {
                            // Automatic startup discovers an existing store. It
                            // never creates a directory or opens a folder viewer.
                            if(auto opened=legacy::auth::Keyring::discover(candidate,source))snapshot(out.result,opened);
                        } else {
                            source->rescan();snapshot(out.result,source);
                        }
                    }
                } catch(const std::exception&) {
                    // Partially copied files and transient directory changes
                    // leave the last complete view intact and retry next time.
                }
                std::lock_guard lock(mutex);scanned=std::move(out);
            });
        } catch(...) {scanning=false;throw;}
    }
    std::vector<std::string> candidates() const {
        std::vector<std::string> out;
        for(const auto& key:keys)if(!key.has_private&&matches(key))
            if(std::find(out.begin(),out.end(),key.id)==out.end())out.push_back(key.id);
        return out;
    }
    void quarantine(C command,std::vector<std::string> ids) {
        if(!confirmation||confirmation->command!=command||confirmation->ids!=ids) {
            confirmation=Confirmation{command,std::move(ids)};
            notice("Confirm quarantine of "+std::to_string(confirmation->ids.size())+
                " public key identities and keys trusted exclusively through them. Private keys stay protected. Click the quarantine button again to confirm.");
            return;
        }
        auto source=ring;auto selected=confirmation->ids;
        launch("Quarantining public keys…",[source,selected=std::move(selected)](Result& out,std::stop_token stop) {
            if(stop.stop_requested())return;
            std::vector<std::string> moved;
            try {moved=source->quarantine_selected(selected);}
            catch(const std::exception& error) {out.error=error.what();}
            snapshot(out,source);
            out.notice="Quarantined "+std::to_string(moved.size())+" public keys. Only existing files move to .quarantine.";
        });
    }
};

Keys::Keys(Fields& fields):impl_(std::make_unique<Impl>(fields)) {}
Keys::~Keys()=default;
bool Keys::edit(F field,std::string value) {
    auto& p=*impl_;
    if(field!=F::legacy_callsign&&field!=F::legacy_keys_directory&&field!=F::legacy_filter_text)return false;
    if(!p.f(field).enabled||p.f(field).text==value)return true;
    const auto limit=field==F::legacy_callsign?32u:field==F::legacy_filter_text?180u:4096u;
    if(auto error=ui::edit_error(value,false,limit);!error.empty()) {p.notice(std::move(error));return true;}
    p.cancel_confirmation();p.f(field).text=std::move(value);
    if(field==F::legacy_callsign)p.inferred_station=false;
    if(field==F::legacy_keys_directory) {
        p.infer_station({});
        ++p.mutation;
        p.next_scan=std::chrono::steady_clock::now()+std::chrono::milliseconds(300);
        // Never display a new path while signing, receiving keys or reviewing
        // an offer under the previous directory's trust policy.
        p.ring=std::make_shared<legacy::auth::Keyring>();
        if(!p.directory.empty()||!p.keys.empty()||!p.offers.empty()) {
            p.directory.clear();p.keys.clear();
            p.checked.clear();p.hovered.clear();p.offers.clear();p.dirty=false;
            p.f(F::legacy_hovered_key).text.clear();p.f(F::legacy_receive_keys).checked=false;
            p.rebuild();
        }
        p.apply_save_policy();
        p.notice("Looking for Legacy keys. Use Open Keys Directory to create or check this folder.");
    }
    if(field==F::legacy_filter_text)p.rebuild();
    p.refresh();return true;
}
bool Keys::select(F field,std::string value) {
    auto& p=*impl_;
    if(field!=F::legacy_identity&&field!=F::legacy_key_list)return false;
    if(!p.f(field).enabled)return true;
    const auto* key=field==F::legacy_key_list?p.find_file(value):p.find(value);if(!key)return true;
    p.cancel_confirmation();
    if(field==F::legacy_identity) {
        if(!key->has_private)return true;
        p.inferred_station=false;
        p.f(field).selected=key->id;p.f(F::legacy_callsign).text=key->callsign;
    } else {
        if(!p.visible(*key))return true;
        p.f(field).selected=value;
        if(p.checked.contains(key->id))p.checked.erase(key->id);else p.checked.insert(key->id);
    }
    p.rebuild();p.refresh();return true;
}
bool Keys::toggle(F field,bool value) {
    auto& p=*impl_;
    if(field!=F::legacy_filter&&field!=F::legacy_not_filter&&field!=F::legacy_signature&&field!=F::legacy_receive_keys)return false;
    if(!p.f(field).enabled||p.f(field).checked==value)return true;
    if(field==F::legacy_signature&&value&&(!p.available||!p.can_sign||!p.signer_ready()))return true;
    p.cancel_confirmation();p.f(field).checked=value;
    if(field==F::legacy_filter||field==F::legacy_not_filter)p.rebuild();
    if(field==F::legacy_receive_keys) {
        if(!value) {p.offers.clear();p.notice("Receiving signed public keys is disabled.");}
        else p.notice(p.automatic_file_saving&&p.available?
            "Accepted public keys will be saved automatically.":
            "Accepted public keys will stay in memory.");
    }
    p.refresh();return true;
}
bool Keys::enabled(C command) const {
    const auto& p=*impl_;
    if(command==C::legacy_reject_key)return !p.closing&&!p.working&&!p.offers.empty();
    if(!p.available||p.closing||p.working||!p.allow_mutation||p.verifying)return false;
    switch(command) {
    case C::legacy_open_keys:return !p.f(F::legacy_keys_directory).text.empty();
    case C::legacy_generate_keys:
        try {return !p.f(F::legacy_keys_directory).text.empty()&&!legacy::auth::normalize_callsign(p.f(F::legacy_callsign).text).empty();}
        catch(const std::exception&) {return false;}
    case C::legacy_send_key:return p.can_sign&&p.signer_ready();
    case C::legacy_send_selected:return p.can_sign&&p.signer_ready()&&!p.checked.empty();
    case C::legacy_check_all:case C::legacy_uncheck_all:return !p.f(F::legacy_key_list).records.empty();
    case C::legacy_quarantine_all:return !p.candidates().empty();
    case C::legacy_quarantine_key: {const auto* key=p.hovered.empty()?nullptr:p.find(p.hovered);return key&&!key->has_private;}
    case C::legacy_approve_key:return !p.offers.empty()&&!p.offers.front().protected_key;
    default:return false;
    }
}
bool Keys::activate(C command) {
    if(!handles(command))return false;
    auto& p=*impl_;if(!enabled(command))return true;
    switch(command) {
    case C::legacy_open_keys: {
        auto directory=path_from_text(p.f(F::legacy_keys_directory).text);
        p.launch("Opening Legacy keys directory…",[source=p.ring,directory=std::move(directory)](Impl::Result& out,std::stop_token stop) {
            source->open(directory);
            if(stop.stop_requested())return;
            Impl::snapshot(out,source);out.folder=out.directory;out.infer_callsign=true;
            out.notice="Loaded "+std::to_string(out.keys.size())+" Legacy public keys.";
        });break;
    }
    case C::legacy_generate_keys: {
        auto directory=path_from_text(p.f(F::legacy_keys_directory).text);
        auto callsign=legacy::auth::normalize_callsign(p.f(F::legacy_callsign).text);
        p.launch("Generating SQIsign-I--v3.0_2026 Legacy key pair…",[source=p.ring,directory=std::move(directory),callsign=std::move(callsign)](Impl::Result& out,std::stop_token stop) {
            source->open(directory);
            if(stop.stop_requested())return;
            const auto key=source->generate(callsign);
            Impl::snapshot(out,source);out.selected=key.id;out.infer_callsign=true;
            out.notice="Generated "+key.filename+" and its private key. Keep the private key secure.";
        });break;
    }
    case C::legacy_check_all:case C::legacy_uncheck_all:
        p.cancel_confirmation();
        for(const auto& key:p.keys)if(p.visible(key)) {
            if(command==C::legacy_check_all)p.checked.insert(key.id);else p.checked.erase(key.id);
        }
        p.rebuild();break;
    case C::legacy_quarantine_all:p.quarantine(command,p.candidates());break;
    case C::legacy_quarantine_key:p.quarantine(command,{p.hovered});break;
    case C::legacy_reject_key:p.offers.pop_front();p.notice("Received key offer rejected.");p.show_offer();break;
    case C::legacy_approve_key: {
        const auto offer=p.offers.front();auto source=p.ring;
        p.launch("Accepting the reviewed Legacy public key…",[source,offer](Impl::Result& out,std::stop_token stop) {
            if(stop.stop_requested())return;
            source->approve(offer,offer.collision,true);Impl::snapshot(out,source);
            out.reviewed_offer=true;
            out.notice="Accepted public key "+received_row_text(offer.filename)+" as a trust root for this session.";
        });break;
    }
    default:break;
    }
    p.refresh();return true;
}
std::string Keys::label(C command) const {
    const auto& p=*impl_;
    if(p.confirmation&&p.confirmation->command==command)return "Confirm quarantine";
    if(command==C::legacy_approve_key&&!p.offers.empty()&&p.offers.front().collision)return "Replace public key";
    return {};
}
void Keys::refresh(bool allow_mutation,bool can_sign) {
    auto& p=*impl_;p.allow_mutation=allow_mutation;p.can_sign=can_sign;p.refresh();
}
void Keys::set_available(bool available) {
    auto& p=*impl_;p.available=available;
    p.apply_save_policy();
    if(!available)p.notice("Legacy keyfiles require a host with local filesystem access.");
    p.refresh();
}
void Keys::set_automatic_file_saving(bool enabled) {
    auto& p=*impl_;
    ++p.mutation; // A pending discovery may predate attachment of the first store.
    p.automatic_file_saving=enabled;
    p.show_offer();
    p.apply_save_policy();
}
bool Keys::poll(bool watch_directory) {
    auto& p=*impl_;std::optional<Impl::Result> completed;
    std::optional<Impl::ScanResult> scanned;
    {std::lock_guard lock(p.mutex);completed.swap(p.result);scanned.swap(p.scanned);}
    bool changed=false;
    if(completed) {
        if(p.worker.joinable())p.worker.join();
        p.working=false;changed=true;
        if(!p.closing) {
            if(completed->ring) {
                if(p.ring!=completed->ring) {
                    p.offers.clear();p.checked.clear();p.hovered.clear();p.f(F::legacy_identity).selected.clear();p.f(F::legacy_hovered_key).text.clear();
                    p.ring=std::move(completed->ring);
                    p.apply_save_policy();
                }
                p.keys=std::move(completed->keys);p.directory=std::move(completed->directory);
                if(!completed->selected.empty()) {
                    p.inferred_station=false;
                    p.f(F::legacy_identity).selected=completed->selected;
                    if(const auto* key=p.find(completed->selected))p.f(F::legacy_callsign).text=key->callsign;
                }
                if(completed->infer_callsign)p.infer_station(completed->inferred);
                p.rebuild();
            }
            // Only the front offer can be reviewed. While that job runs
            // edits and rejections are disabled and new offers append.
            if(completed->reviewed_offer&&!p.offers.empty())p.offers.pop_front();
            if(!completed->error.empty())p.notice("Legacy key operation failed. "+received_row_text(completed->error));
            else {p.notice(std::move(completed->notice));p.show_offer();}
            if(completed->folder&&completed->error.empty()) {
                const auto id=++p.next_service;p.pending_services.insert(id);
                p.services.push_back({id,ui::ServiceKind::open_folder,"Open Legacy keys directory",folder_uri(*completed->folder),32768,{}});
            }
        }
    }
    // A key announcement can be followed immediately by chat from the
    // newly endorsed signer. Let verification publish its current inventory
    // before a pending import refresh takes ownership of the key list.
    if(p.dirty&&!p.working&&!p.verifying&&!p.closing) {
        auto source=p.ring;p.dirty=false;
        p.launch("Refreshing Legacy public keys…",[source](Impl::Result& out,std::stop_token stop) {
            if(stop.stop_requested())return;
            Impl::snapshot(out,source);out.notice="Legacy public-key list refreshed.";
        });
        changed=true;
    }
    if(scanned) {
        if(p.scanner.joinable())p.scanner.join();p.scanning=false;
        auto& update=scanned->result;
        if(!p.closing&&p.available&&!p.working&&!p.verifying&&scanned->mutation==p.mutation&&update.ring&&
            (p.directory.empty()||update.ring==p.ring)) {
            const bool different=p.refresh_identity||p.directory!=update.directory||!p.same_inventory(update.keys);
            if(different) {
                p.refresh_identity=false;
                const bool initially_opened=p.directory.empty();
                p.cancel_confirmation();
                if(p.ring!=update.ring) {
                    p.ring=std::move(update.ring);
                    p.apply_save_policy();
                }
                p.keys=std::move(update.keys);
                p.directory=std::move(update.directory);p.rebuild();changed=true;
                p.infer_station(update.inferred);
                if(initially_opened&&p.offers.empty())p.notice("Loaded "+std::to_string(p.keys.size())+
                    " Legacy public keys. Directory changes are picked up automatically.");
            }
        }
    }
    if(watch_directory)p.scan();
    if(changed)p.refresh();
    return changed;
}
bool Keys::busy() const {return impl_->working;}
void Keys::set_verifying(bool value) {if(value)++impl_->mutation;impl_->verifying=value;impl_->refresh();}
void Keys::close() {auto& p=*impl_;p.closing=true;p.worker.request_stop();p.scanner.request_stop();p.services.clear();p.offers.clear();p.confirmation.reset();p.refresh();}
bool Keys::ready_to_close() const {
    const auto& p=*impl_;std::lock_guard lock(p.mutex);
    return (!p.working||p.result.has_value())&&(!p.scanning||p.scanned.has_value());
}
void Keys::clear_hover() {
    auto& p=*impl_;
    if(p.confirmation&&p.confirmation->command==C::legacy_quarantine_key)p.cancel_confirmation();
    p.hovered.clear();
    p.f(F::legacy_hovered_key).text.clear();
    p.refresh();
}
void Keys::hover(std::string_view id) {
    auto& p=*impl_;const auto* key=p.find(id);if(!key||!key->trusted)return;
    if(p.hovered==id)return;
    p.cancel_confirmation();p.hovered=key->id;p.f(F::legacy_hovered_key).text=key->filename;p.refresh();
}
void Keys::hover_sos() {
    // SOS is display text only. Revoke the previous target and any pending
    // single-key quarantine before showing it in the copyable field.
    auto& display=impl_->f(F::legacy_hovered_key).text;
    if(display=="SOS")return;
    clear_hover();
    display="SOS";
}
bool Keys::trusted(std::string_view id) const {const auto* key=impl_->find(id);return key&&key->trusted;}
std::string Keys::trusted_filename(std::string_view id) const {
    const auto* key=impl_->find(id);return key&&key->trusted?key->filename:std::string{};
}
bool Keys::update_inventory(std::vector<KeyInfo> current) {
    auto& p=*impl_;
    if(p.closing||p.working||p.same_inventory(current))return false;
    // The normal scan also infers the callsign from private files and
    // updates airtime estimates. Let it do that even if the list now agrees.
    p.refresh_identity=true;
    p.cancel_confirmation();p.keys=std::move(current);p.rebuild();p.refresh();
    return true;
}
void Keys::received(const legacy::auth::ReceiveResult& result) {
    auto& p=*impl_;if(p.closing)return;
    if(result.key_imported)p.dirty=true;
    if(result.offer&&p.f(F::legacy_receive_keys).checked) {
        const auto& offer=*result.offer;
        if(std::none_of(p.offers.begin(),p.offers.end(),[&](const auto& item){return item.id==offer.id&&item.signer_id==offer.signer_id&&item.filename==offer.filename;})) {
            constexpr std::size_t offer_limit=16;
            if(p.offers.size()==offer_limit) {
                if(!p.confirmation&&!p.working)p.notice("Legacy key review queue is full. Review or reject pending keys before receiving more.");
            }
            else {p.offers.push_back(offer);if(!p.confirmation)p.show_offer();}
        }
    } else if(!result.notice.empty()&&!p.confirmation&&!p.working&&p.offers.empty())p.notice(received_row_text(result.notice));
    p.refresh();
}
std::string Keys::signer() const {
    const auto& p=*impl_;
    if(!p.available||p.closing||p.working)throw std::runtime_error("Legacy signing keys are unavailable while a key operation is active.");
    if(!p.can_sign)throw std::runtime_error("The selected Legacy mode has no signature transport.");
    const auto callsign=legacy::auth::normalize_callsign(p.f(F::legacy_callsign).text);
    const auto* key=p.identity();if(!key)throw std::runtime_error("Select a Legacy private key before signing.");
    if(callsign!=key->callsign)throw std::runtime_error("The amateur callsign must match the selected Legacy private key.");
    return key->id;
}
std::vector<std::string_view> Keys::announcement_names(bool selected) const {
    const auto& p=*impl_;
    std::vector<std::string_view> names;
    if(!p.signer_ready())return names;
    if(!selected)names.push_back(p.identity()->filename);
    else for(const auto& key:p.keys)if(p.checked.contains(key.id))names.push_back(key.filename);
    return names;
}
std::vector<std::string> Keys::targets() const {return {impl_->checked.begin(),impl_->checked.end()};}
std::shared_ptr<legacy::auth::Keyring> Keys::ring() const {return impl_->ring;}
std::vector<ui::ServiceRequest> Keys::take_services() {std::vector<ui::ServiceRequest> out;out.swap(impl_->services);return out;}
void Keys::complete_service(ui::ServiceResult result) {
    auto& p=*impl_;if(!p.pending_services.erase(result.id)||p.closing)return;
    if(!result.error.empty())p.notice("Legacy keys loaded. The folder could not be opened. "+received_row_text(result.error));
}
}
