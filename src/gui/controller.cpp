#include "controller.hpp"
#include "state.hpp"
#include "datapump/audio_entropy.hpp"
#include "datapump/execution.hpp"
#include <algorithm>
#include <filesystem>
#include <map>
#include <mutex>
#include <utility>

namespace datapump::gui {
namespace {
using ui::Command;
using ui::Field;
std::string path_text(const std::filesystem::path& path) {
    const auto text=path.u8string();
    return {text.begin(),text.end()};
}
std::filesystem::path path_from_text(std::string_view text) {
    return std::filesystem::path(std::u8string(text.begin(),text.end()));
}
}

struct Controller::Impl {
    enum class Origin { amateur, file };
    enum class Purpose { open_key, generate_names, generate_path, folder };
    struct Pending { Purpose purpose; std::vector<std::string> names; };
    struct Prepared {
        bool keys=false, generate=false, created=false, cancelled=false;
        std::uint64_t completion_id=0;
        std::filesystem::path path;
        std::vector<std::string> names;
        std::vector<KeyEntry> entries;
        std::vector<audio::Device> devices;
        std::string error, warning;
    };

    ui::FieldState key, key_path_field, status;
    std::vector<KeyEntry> entries{{"WARNING-Amateur",Crypto::amateur()}};
    Origin origin=Origin::amateur;
    std::filesystem::path key_path;
    std::string key_warning,key_error;
    std::vector<audio::Device> devices;
    bool started=false, closing=false, discover_devices=true, suspended=false;
    const bool allow_device_discovery;
    bool preparing=false, key_loading=false, key_failed=false;
    std::optional<Prepared> pending_key;
    execution::Task worker;
    execution::Mutex mutex;
    std::optional<Prepared> prepared;
    std::optional<std::string> progress;
    std::uint64_t revision=0, key_revision=0, next_service=0;
    std::map<std::uint64_t,Pending> pending_services;
    std::vector<ui::ServiceRequest> services;
    std::vector<ui::ServiceCompletion> completions;

    explicit Impl(bool discover):discover_devices(discover),allow_device_discovery(discover) {
        publish_keys("key:WARNING-Amateur");
        controls();
    }
    ~Impl() {
        worker.request_stop();
        if(worker.joinable())worker.join();
    }
    const KeyEntry* selected() const {
        const auto found=std::find_if(entries.begin(),entries.end(),[&](const auto& entry) {
            return "key:"+entry.name==key.selected;
        });
        return found==entries.end()?nullptr:&*found;
    }
    bool ready() const {return selected()&&!key_loading&&!key_failed;}
    void notice(std::string text) {status.text=std::move(text);++revision;}
    std::string path_label() const {
        return origin==Origin::amateur?"WARNING - Amateur (public)":path_text(key_path.filename());
    }
    void publish_keys(std::string selection) {
        std::vector<std::string> names;
        for(const auto& entry:entries)names.push_back(entry.name);
        const auto labels=key_choice_labels(names);
        std::vector<ui::Option> options;
        options.reserve(entries.size());
        for(std::size_t i=0;i<entries.size();++i)
            options.push_back({"key:"+entries[i].name,origin==Origin::amateur?entries[i].name:labels[i]});
        key.options=std::move(options);
        key.selected=std::move(selection);
        key_path_field.text=path_label();
        if(!key_warning.empty())key_path_field.text="WARNING: OS-only entropy — "+key_path_field.text;
    }
    void controls() {key.enabled=!closing&&!key_loading&&!entries.empty();}
    bool enabled(Command command) const {
        if(closing||key_loading)return false;
        switch(command) {
        case Command::open_keyfile:case Command::generate_keyfile:case Command::load_amateur:return true;
        case Command::show_key_folder:return !key_path.empty();
        case Command::acknowledge_key_failure:return key_failed&&selected();
        default:return false;
        }
    }
    void request(Purpose purpose,ui::ServiceKind kind,std::string title,
                 std::string value={},std::vector<std::string> names={}) {
        const auto id=++next_service;
        pending_services.emplace(id,Pending{purpose,std::move(names)});
        services.push_back({id,kind,std::move(title),std::move(value)});
    }
    void begin_key(std::filesystem::path path,std::vector<std::string> names={},std::uint64_t completion_id=0) {
        if(key_loading)throw Error("Wait for the current keyfile operation");
        if(!names.empty()&&(std::filesystem::exists(path)||std::filesystem::is_symlink(path)))
            throw Error("Choose a new filename; existing keyfiles are never overwritten");
        Prepared next;
        next.keys=true;next.generate=!names.empty();next.path=std::move(path);
        next.names=std::move(names);next.completion_id=completion_id;
        pending_key=std::move(next);
        key_loading=true;key_failed=false;key_error.clear();++key_revision;
        notice(pending_key->generate?"Collecting microphone input and generating keyfile...":"Loading key entries...");
    }
    void dispatch(bool audio_idle,std::optional<std::string> radio_audio) {
        if(!started||preparing||closing||suspended)return;
        Prepared result;
        if(pending_key) {
            if(!audio_idle)return;
            result=std::move(*pending_key);pending_key.reset();
        } else if(discover_devices)discover_devices=false;
        else return;
        const auto completion_id=result.completion_id;
        const bool keys=result.keys;
        preparing=true;
        try {
            worker=execution::Task([this,result=std::move(result),radio_audio=std::move(radio_audio)](std::stop_token stop) mutable {
                try {
                    if(stop.stop_requested())throw Error("Operation cancelled");
                    if(result.keys) {
                        if(result.generate) {
                            KeyfileGenerationOptions generation;
                            if(radio_audio&&radio_audio->empty())
                                throw Error("IC-7100 USB audio unavailable. Reconnect the radio or leave direct control.");
                            generation.audio=audio::keyfile_audio_source(radio_audio.value_or("default"),radio_audio.has_value());
                            generation.stop=stop;
                            generation.allow_audio_fallback=true;
                            generation.progress=[this](std::string_view stage) {
                                std::lock_guard lock(mutex);progress=std::string(stage);
                            };
                            result.warning=create_keyring(result.path,result.names,std::nullopt,generation).warning;
                            result.created=true;
                        }
                        if(stop.stop_requested())throw Error("Operation cancelled");
                        result.entries=load_keyring(result.path);
                        if(result.entries.empty())throw Error("The keyfile has no key entries");
                    } else result.devices=audio::devices();
                    if(stop.stop_requested())throw Error("Operation cancelled");
                } catch(const std::exception& error) {result.error=error.what();}
                result.cancelled=stop.stop_requested();
                std::lock_guard lock(mutex);prepared=std::move(result);
            });
        } catch(...) {
            preparing=false;
            if(keys) {key_loading=false;key_failed=true;key_error="Could not start keyfile operation";}
            if(completion_id)completions.push_back({completion_id,"Could not start file operation"});
            throw;
        }
    }
    void accept(Prepared result) {
        if(worker.joinable())worker.join();
        preparing=false;
        if(result.keys)key_loading=false;
        if(closing||result.cancelled) {
            if(result.completion_id)completions.push_back({result.completion_id,"Operation cancelled"});
            return;
        }
        if(!result.error.empty()) {
            if(result.keys) {key_failed=true;key_error=result.error;}
            if(result.completion_id)completions.push_back({result.completion_id,result.error});
            notice(result.error);return;
        }
        if(!result.keys) {devices=std::move(result.devices);++revision;return;}
        // Parsing and validation finished in the worker. Keep the previous bank
        // available for explicit recovery if presentation of the new one fails.
        const auto old_key_field=key;
        const auto old_path_field=key_path_field;
        const auto old_origin=origin;
        auto old_entries=std::move(entries);
        auto old_path=std::move(key_path);
        auto old_warning=std::move(key_warning);
        try {
            entries=std::move(result.entries);origin=Origin::file;
            key_path=std::move(result.path);key_warning=std::move(result.warning);
            publish_keys("key:"+entries.front().name);
            key_failed=false;key_error.clear();++key_revision;
            if(result.completion_id)completions.push_back({result.completion_id,{}});
            notice(key_warning.empty()?"Keyfile loaded; one selected key is active.":"WARNING: "+key_warning);
        } catch(const std::exception& error) {
            entries=std::move(old_entries);origin=old_origin;key_path=std::move(old_path);
            key_warning=std::move(old_warning);key=old_key_field;key_path_field=old_path_field;
            key_failed=true;
            key_error=std::string(result.created?"Keyfile saved but not loaded: ":"Keyfile not loaded: ")+error.what();
            if(result.completion_id)completions.push_back({result.completion_id,key_error});
            notice(key_error);
        }
    }
    void action(Command command) {
        if(!enabled(command))return;
        switch(command) {
        case Command::open_keyfile:request(Purpose::open_key,ui::ServiceKind::open_file,"Choose encryption keyfile");break;
        case Command::generate_keyfile:request(Purpose::generate_names,ui::ServiceKind::prompt,"Key entry names, separated by commas","Default");break;
        case Command::load_amateur:
            entries={{"WARNING-Amateur",Crypto::amateur()}};origin=Origin::amateur;
            key_path.clear();key_failed=false;key_error.clear();key_warning.clear();
            publish_keys("key:WARNING-Amateur");++key_revision;
            notice("WARNING: Public amateur key loaded; it provides no confidentiality.");break;
        case Command::show_key_folder: {
            const auto folder=std::filesystem::absolute(key_path).parent_path();
            if(!std::filesystem::is_directory(folder))throw Error("The keyfile folder is no longer available");
            request(Purpose::folder,ui::ServiceKind::open_folder,"Show keyfile folder",folder_uri(folder));break;
        }
        case Command::acknowledge_key_failure:
            key_failed=false;key_error.clear();++key_revision;notice("Resuming with the current key.");break;
        default:break;
        }
    }
    void complete(ui::ServiceResult result) {
        const auto found=pending_services.find(result.id);
        if(found==pending_services.end())return;
        auto pending=std::move(found->second);pending_services.erase(found);
        if(closing||result.cancelled)return;
        try {
            if(!result.error.empty())throw Error(result.error);
            switch(pending.purpose) {
            case Purpose::open_key:begin_key(path_from_text(result.value));break;
            case Purpose::generate_names:
                request(Purpose::generate_path,ui::ServiceKind::save_file,"Save new encryption keyfile","shared.key",key_entry_names(result.value));break;
            case Purpose::generate_path:
                begin_key(path_from_text(result.value),std::move(pending.names),result.track_completion?result.id:0);break;
            case Purpose::folder:break;
            }
        } catch(const std::exception& error) {
            if(pending.purpose!=Purpose::folder)key_error=error.what();
            if(result.track_completion)completions.push_back({result.id,error.what()});
            throw;
        }
    }
};

Controller::Controller(bool discover_devices):impl_(std::make_unique<Impl>(discover_devices)) {}
Controller::~Controller()=default;
void Controller::start() {if(!impl_->closing)impl_->started=true;}
void Controller::suspend() {
    auto& p=*impl_;
    if(p.closing||p.suspended)return;
    p.suspended=true;
    p.discover_devices=false;
    p.worker.request_stop();
    if(p.pending_key) {
        if(p.pending_key->completion_id)
            p.completions.push_back({p.pending_key->completion_id,"Operation cancelled"});
        p.pending_key.reset();p.key_loading=false;
    }
    p.controls();++p.revision;
}
void Controller::resume() {
    auto& p=*impl_;
    if(p.closing||!p.suspended)return;
    p.suspended=false;
    p.discover_devices=p.allow_device_discovery&&p.devices.empty();
    ++p.revision;
}
bool Controller::suspending() const {return impl_->suspended&&impl_->preparing;}
void Controller::poll(bool keyfile_audio_idle,std::optional<std::string> radio_audio) {
    auto& p=*impl_;
    std::optional<Impl::Prepared> prepared;
    std::optional<std::string> progress;
    {std::lock_guard lock(p.mutex);prepared.swap(p.prepared);progress.swap(p.progress);}
    try {
        if(prepared)p.accept(std::move(*prepared));
        else if(progress&&!p.closing&&p.key_loading)p.notice(*progress+"...");
        p.dispatch(keyfile_audio_idle,std::move(radio_audio));
    } catch(const std::exception& error) {p.notice(error.what());}
    p.controls();
}
void Controller::close() {
    auto& p=*impl_;
    if(p.closing)return;
    p.closing=true;p.worker.request_stop();
    p.pending_services.clear();p.services.clear();
    if(p.pending_key&&p.pending_key->completion_id)p.completions.push_back({p.pending_key->completion_id,"Operation cancelled"});
    p.pending_key.reset();
    p.controls();++p.revision;
}
bool Controller::closing() const {return impl_->closing;}
bool Controller::ready_to_close() const {return impl_->closing&&!impl_->preparing;}
bool Controller::can_start_audio() const {return !impl_->closing&&!impl_->key_loading;}
void Controller::select(Field field,std::string id) {
    auto& p=*impl_;
    if(field!=Field::key||!p.key.enabled||p.key.selected==id)return;
    const auto found=std::find_if(p.key.options.begin(),p.key.options.end(),[&](const auto& option) {return option.id==id&&option.enabled;});
    if(found==p.key.options.end()) {p.notice("Select an available item");return;}
    p.key.selected=std::move(id);++p.key_revision;++p.revision;
}
void Controller::activate(Command command) {
    try {impl_->action(command);}catch(const std::exception& error) {impl_->notice(error.what());}
    impl_->controls();
}
void Controller::complete_service(ui::ServiceResult result) {
    try {impl_->complete(std::move(result));}catch(const std::exception& error) {impl_->notice(error.what());}
    impl_->controls();
}
std::vector<ui::ServiceRequest> Controller::take_services() {
    std::vector<ui::ServiceRequest> result;result.swap(impl_->services);return result;
}
std::vector<ui::ServiceCompletion> Controller::take_service_completions() {
    std::vector<ui::ServiceCompletion> result;result.swap(impl_->completions);return result;
}
const ui::FieldState& Controller::field(Field field) const {
    if(field==Field::key)return impl_->key;
    if(field==Field::key_path)return impl_->key_path_field;
    if(field==Field::status)return impl_->status;
    static const ui::FieldState unavailable{.enabled=false,.visible=false};
    return unavailable;
}
bool Controller::enabled(Command command) const {return impl_->enabled(command);}
std::string Controller::command_label(Command command) const {
    if(command!=Command::acknowledge_key_failure||!enabled(command))return {};
    auto label=std::string("Resume with current key - ")+(impl_->origin==Impl::Origin::amateur?"Amateur (public)":impl_->path_label());
    if(!impl_->key_warning.empty())label+=" (WARNING: OS-only entropy)";
    return label;
}
std::optional<Crypto> Controller::selected_matrix_key() const {
    if(!impl_->ready())return {};
    return impl_->selected()->key;
}
bool Controller::matrix_key_ready() const {return impl_->ready();}
std::uint64_t Controller::matrix_key_revision() const {return impl_->key_revision;}
std::string_view Controller::matrix_key_security() const {return impl_->origin==Impl::Origin::amateur?"amateur":"private";}
const std::string& Controller::matrix_key_status() const {
    if(impl_->key_loading)return impl_->status.text;
    if(!impl_->key_error.empty())return impl_->key_error;
    if(impl_->key_failed)return impl_->status.text;
    return impl_->key_path_field.text;
}
const std::vector<audio::Device>& Controller::audio_devices() const {return impl_->devices;}
std::uint64_t Controller::revision() const {return impl_->revision;}
void Controller::report_error(std::string message) {impl_->notice(std::move(message));}
}
