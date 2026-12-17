#pragma once

#include "datapump/types.hpp"
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>

namespace datapump::audio::detail {
namespace pulse_route {

// Public libpulse ABI through the last member read. Keep discovery optional
// for builds without PulseAudio development headers or a running server.
// https://github.com/pulseaudio/pulseaudio/blob/v17.0/src/pulse/introspect.h
struct SampleSpec { int format; std::uint32_t rate; std::uint8_t channels; };
struct ChannelMap { std::uint8_t channels; int positions[32]; };
struct Volume { std::uint8_t channels; std::uint32_t values[32]; };
struct Server {
    const char *user,*host,*version,*name;
    SampleSpec sample;
    const char *sink,*source;
};
// The source and sink use the same ABI layout through their properties. For
// a source, monitor holds the owning sink index or PA_INVALID_INDEX.
struct Device {
    const char* name;
    std::uint32_t index;
    const char* description;
    SampleSpec sample;
    ChannelMap channel_map;
    std::uint32_t owner_module;
    Volume volume;
    int mute;
    std::uint32_t monitor;
    const char* monitor_name;
    std::uint64_t latency;
    const char* driver;
    unsigned flags;
    const void* properties;
};
struct SourcePort { const char* name; };
struct SourceDevice {
    Device common;
    std::uint64_t configured_latency;
    std::uint32_t base_volume;
    int state;
    std::uint32_t volume_steps,card,port_count;
    const void* ports;
    const SourcePort* active_port;
};
// pa_sink_input_info through corked (libpulse 1.0 and later). We need
// only the sink index and whether the client has paused its stream.
struct SinkInput {
    std::uint32_t index;
    const char* name;
    std::uint32_t owner_module,client,sink;
    SampleSpec sample;
    ChannelMap channel_map;
    Volume volume;
    std::uint64_t buffer_usec,sink_usec;
    const char *resample_method,*driver;
    int mute;
    const void* properties;
    int corked;
};

inline std::string_view capture_boost_control(std::string_view port) {
    // Match the ACP path's own merged element. Keep unknown paths and their
    // mixer controls outside the gain lease.
    if(port=="analog-input-mic")return "Mic Boost Volume";
    if(port=="analog-input-internal-mic")return "Internal Mic Boost Volume";
    return {};
}

using GetProperty=const char*(*)(const void*,const char*);
using Clock=std::chrono::steady_clock;

inline std::optional<unsigned> decimal(const char* value) {
    if(!value)return {};
    const std::string_view text(value);
    unsigned result=0;
    const auto end=text.data()+text.size();
    const auto parsed=std::from_chars(text.data(),end,result);
    if(parsed.ec!=std::errc{}||parsed.ptr!=end)return {};
    return result;
}

struct Hardware {
    unsigned card,device;
    std::optional<unsigned> subdevice;
    std::string_view boost_control{};
    std::string endpoint() const {
        auto result="hw:"+std::to_string(card)+","+std::to_string(device);
        if(subdevice)result+=","+std::to_string(*subdevice);
        return result;
    }
};

inline std::optional<Hardware> hardware(const Device& info,bool recording,GetProperty property) {
    constexpr unsigned hardware_flag=0x0004,network_flag=0x0008;
    constexpr auto invalid_index=std::uint32_t(-1);
    if(!info.properties||!property||(info.flags&(hardware_flag|network_flag))!=hardware_flag||
       (recording&&info.monitor!=invalid_index))return {};
    const auto get=[&](const char* key){return property(info.properties,key);};
    const auto api=get("device.api");
    if(!api||std::string_view(api)!="alsa")return {};
    if(const auto type=get("device.class");type&&std::string_view(type)!="sound")return {};
    if(const auto direction=get("api.alsa.pcm.stream");direction&&
        std::string_view(direction)!=(recording?"capture":"playback"))return {};
    const auto card=decimal(get("alsa.card")),device=decimal(get("alsa.device"));
    const auto subdevice_text=get("alsa.subdevice");
    const auto subdevice=decimal(subdevice_text);
    if(!card||!device||(subdevice_text&&!subdevice))return {};
    return Hardware{*card,*device,subdevice};
}

class Connection {
    std::stop_token stop_;
    Clock::time_point deadline_;
    void* library_=nullptr;
    void* loop_=nullptr;
    void* context_=nullptr;
    int(*iterate_)(void*,int,int*)=nullptr;
    int(*state_)(const void*)=nullptr;
    void(*free_loop_)(void*)=nullptr;
    void(*disconnect_)(void*)=nullptr;
    void(*unref_context_)(void*)=nullptr;
    void(*unref_operation_)(void*)=nullptr;
    void(*cancel_operation_)(void*)=nullptr;

    template<class T> T symbol(const char* name) const {
        auto* address=dlsym(library_,name);
        if(!address)throw Error(std::string("Pulse route API missing ")+name);
        return reinterpret_cast<T>(address);
    }
    void check() const {
        if(stop_.stop_requested())throw Error("audio operation cancelled");
        if(Clock::now()>=deadline_)throw Error("audio route discovery timed out");
    }
    void pump() const {
        check();
        if(iterate_(loop_,0,nullptr)<0)throw Error("audio route discovery failed");
        check();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    void wait(void* operation,const bool& completed) const {
        struct Operation {
            const Connection& connection;
            void* handle;
            const bool& completed;
            ~Operation() {
                if(!completed)connection.cancel_operation_(handle);
                connection.unref_operation_(handle);
            }
        } alive{*this,operation,completed};
        while(!completed) {
            if(state_(context_)!=4)throw Error("audio server disconnected during route discovery");
            pump();
        }
    }

public:
    Connection(std::stop_token stop,std::chrono::milliseconds limit)
        :stop_(stop),deadline_(Clock::now()+limit) {}
    Connection(const Connection&)=delete;
    Connection& operator=(const Connection&)=delete;
    ~Connection() {
        if(context_) { disconnect_(context_); unref_context_(context_); }
        if(loop_)free_loop_(loop_);
        if(library_)dlclose(library_);
    }

    bool open() {
        check();
        library_=dlopen("libpulse.so.0",RTLD_NOW|RTLD_LOCAL);
        if(!library_)return false;
        const auto new_loop=symbol<void*(*)()>("pa_mainloop_new");
        const auto loop_api=symbol<void*(*)(void*)>("pa_mainloop_get_api");
        const auto new_context=symbol<void*(*)(void*,const char*)>("pa_context_new");
        const auto connect=symbol<int(*)(void*,const char*,int,const void*)>("pa_context_connect");
        const auto local=symbol<int(*)(const void*)>("pa_context_is_local");
        const auto error=symbol<int(*)(const void*)>("pa_context_errno");
        const auto error_string=symbol<const char*(*)(int)>("pa_strerror");
        iterate_=symbol<decltype(iterate_)>("pa_mainloop_iterate");
        state_=symbol<decltype(state_)>("pa_context_get_state");
        free_loop_=symbol<decltype(free_loop_)>("pa_mainloop_free");
        disconnect_=symbol<decltype(disconnect_)>("pa_context_disconnect");
        unref_context_=symbol<decltype(unref_context_)>("pa_context_unref");
        unref_operation_=symbol<decltype(unref_operation_)>("pa_operation_unref");
        cancel_operation_=symbol<decltype(cancel_operation_)>("pa_operation_cancel");
        loop_=new_loop();
        if(!loop_)throw Error("Pulse route loop unavailable");
        context_=new_context(loop_api(loop_),"Data Pump route discovery");
        if(!context_)throw Error("Pulse route context unavailable");
        const auto connection_error=[&] {
            if(error(context_)==6)return false; // PA_ERR_CONNECTIONREFUSED
            throw Error(std::string("cannot inspect selected audio server: ")+error_string(error(context_)));
        };
        constexpr int no_autospawn=1;
        if(connect(context_,nullptr,no_autospawn,nullptr)<0)return connection_error();
        while(state_(context_)!=4) {
            if(state_(context_)>=5)return connection_error();
            pump();
        }
        if(local(context_)!=1)throw Error("selected audio server is remote");
        return true;
    }

    struct DefaultRoute { std::string name,server; };
    DefaultRoute default_device(bool recording) const {
        struct Result { DefaultRoute route; bool recording,completed=false; } result{{},recording};
        const auto query=symbol<void*(*)(void*,void(*)(void*,const Server*,void*),void*)>(
            "pa_context_get_server_info");
        check();
        auto* operation=query(context_,[](void*,const Server* info,void* user) noexcept {
            auto& r=*static_cast<Result*>(user);
            r.completed=true;
            if(!info)return;
            try {
                if(const auto name=r.recording?info->source:info->sink)r.route.name=name;
                if(info->name)r.route.server=info->name;
            } catch(...) { r.route={}; }
        },&result);
        if(!operation)throw Error("selected audio server has no route information");
        wait(operation,result.completed);
        return result.route;
    }

    bool playing(std::uint32_t sink) const {
        struct Result {
            std::uint32_t sink;
            bool active=false,completed=false,failed=false;
        } result{sink};
        const auto query=symbol<void*(*)(void*,void(*)(void*,const SinkInput*,int,void*),void*)>(
            "pa_context_get_sink_input_info_list");
        check();
        auto* operation=query(context_,[](void*,const SinkInput* input,int eol,void* user) noexcept {
            auto& r=*static_cast<Result*>(user);
            if(eol) { r.completed=true; r.failed=eol<0; return; }
            if(input&&input->sink==r.sink&&!input->corked)r.active=true;
        },&result);
        if(!operation)return false;
        wait(operation,result.completed);
        return !result.failed&&result.active;
    }

    struct Route { std::string name; std::optional<Hardware> alsa; std::uint32_t index=0; };
    Route device(bool recording,const std::string& name,bool identify_hardware) const {
        struct Result {
            Route route;
            bool recording,completed=false,failed=false;
            GetProperty property;
        } result{{},recording,false,false,identify_hardware?symbol<GetProperty>("pa_proplist_gets"):nullptr};
        const auto query=symbol<void*(*)(void*,const char*,void(*)(void*,const void*,int,void*),void*)>(
            recording?"pa_context_get_source_info_by_name":"pa_context_get_sink_info_by_name");
        check();
        auto* operation=query(context_,name.c_str(),[](void*,const void* record,int eol,void* user) noexcept {
            auto& r=*static_cast<Result*>(user);
            if(eol) { r.completed=true; r.failed|=eol<0; return; }
            const auto* source=r.recording?static_cast<const SourceDevice*>(record):nullptr;
            const auto* info=source?&source->common:static_cast<const Device*>(record);
            if(info&&info->name) {
                try {
                    if(!r.route.name.empty()) { r.failed=true; return; }
                    r.route.name=info->name;
                    r.route.index=info->index;
                    if(r.property)r.route.alsa=hardware(*info,r.recording,r.property);
                    if(r.route.alsa&&source&&source->active_port&&source->active_port->name)
                        r.route.alsa->boost_control=capture_boost_control(source->active_port->name);
                } catch(...) { r.failed=true; }
            }
        },&result);
        if(!operation)throw Error("cannot query selected audio device '"+name+"'");
        wait(operation,result.completed);
        return result.failed?Route{}:result.route;
    }
};

inline bool valid_name(std::string_view name) {
    return !name.empty()&&name.front()!='@'&&name!="unknown";
}

} // namespace pulse_route

inline bool explicit_alsa_raw_defaults() {
    for(const auto* variable:{"ALSA_PCM_CARD","ALSA_CARD","ALSA_PCM_DEVICE","ALSA_PCM_SUBDEVICE"})
        if(std::getenv(variable))return true;
    return false;
}

inline bool custom_alsa_config() {
    const auto* home=std::getenv("HOME");
    return std::getenv("ALSA_CONFIG_PATH")||std::getenv("ALSA_CONFIG_DIR")||
        std::filesystem::exists("/etc/asound.conf")||
        (home&&*home&&std::filesystem::exists(std::filesystem::path(home)/".asoundrc"));
}

// This does not activate a sound-server stream or suspend other clients. An
// authoritative virtual/default route must never open unrelated hardware.
inline std::optional<pulse_route::Hardware> local_pulse_hardware(bool recording,std::stop_token stop,
                                                               bool* playing=nullptr) {
    if(stop.stop_requested())throw Error("audio operation cancelled");
    if(std::getenv("PIPEWIRE_REMOTE"))throw Error("cannot select exclusive hardware for a custom PipeWire server");
    const auto* variable=recording?"PULSE_SOURCE":"PULSE_SINK";
    const auto* selected=std::getenv(variable);
    const auto default_alias=recording?"@DEFAULT_SOURCE@":"@DEFAULT_SINK@";
    if(selected&&!pulse_route::valid_name(selected)&&std::string_view(selected)!=default_alias)
        throw Error(std::string("cannot resolve exclusive audio for ")+variable);
    const auto raw_defaults=explicit_alsa_raw_defaults();
    if(raw_defaults||custom_alsa_config()) {
        if(selected||std::getenv("PULSE_SERVER"))
            throw Error("cannot resolve exclusive System default with both custom ALSA and Pulse routing");
        if(raw_defaults)return {};
        throw Error("cannot resolve exclusive System default from custom ALSA configuration; select an explicit ALSA hardware device");
    }
    pulse_route::Connection connection(stop,std::chrono::seconds(1));
    if(!connection.open()) {
        if(selected||std::getenv("PULSE_SERVER"))throw Error("selected Pulse audio server is unavailable");
        return {};
    }
    const auto name=selected&&std::string_view(selected)!=default_alias?selected:connection.default_device(recording).name;
    const auto direction=recording?"input":"output";
    if(!pulse_route::valid_name(name))throw Error(std::string("selected audio server has no default ")+direction);
    auto route=connection.device(recording,name,true);
    if(route.name.empty())throw Error(std::string("selected audio server ")+direction+" '"+name+"' is unavailable");
    if(!route.alsa)throw Error(std::string("selected audio server ")+direction+" '"+name+
        "' has no exclusive ALSA hardware endpoint");
    if(selected&&std::string_view(selected)!=default_alias)route.alsa->boost_control={};
    if(!recording&&playing)*playing=connection.playing(route.index);
    return route.alsa;
}

// Resolve the selected public default route, never a different native default.
// Custom/remote server configurations remain on their explicit ALSA provider.
inline std::string local_pipewire_sink(std::stop_token stop) {
    if(custom_alsa_config())
        throw Error("custom ALSA configuration requires an explicit qualified timestamp provider");
    if(std::getenv("PIPEWIRE_REMOTE")||std::getenv("PULSE_SERVER"))
        throw Error("custom audio server/configuration requires an explicit qualified timestamp provider");
    pulse_route::Connection connection(stop,std::chrono::seconds(3));
    if(!connection.open())throw Error("Pulse route discovery unavailable");
    const auto route=connection.default_device(false);
    if(!std::string_view(route.server).starts_with("PulseAudio (on PipeWire ")||!pulse_route::valid_name(route.name))
        throw Error("selected Pulse server has no native PipeWire route");
    if(const auto* sink=std::getenv("PULSE_SINK")) {
        if(!pulse_route::valid_name(sink))throw Error("unresolved explicit Pulse sink");
        const auto requested=connection.device(false,sink,false);
        if(!pulse_route::valid_name(requested.name))throw Error("explicit Pulse sink unavailable");
        return requested.name;
    }
    return route.name;
}

} // namespace datapump::audio::detail
