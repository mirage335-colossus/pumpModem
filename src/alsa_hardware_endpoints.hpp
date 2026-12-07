#pragma once

#include "datapump/types.hpp"
#include <optional>
#include <stop_token>
#include <string>

#if defined(__linux__) && __has_include(<sound/asound.h>)
#include <cerrno>
#include <dlfcn.h>
#include <sound/asound.h>
#endif

namespace datapump::audio::detail {

// Use a raw endpoint only if the requested direction is unique among the
// enumerated cards. Read the hardware control devices without opening a PCM.
inline std::optional<std::string> sole_alsa_hardware([[maybe_unused]] void* library,
    [[maybe_unused]] bool recording,std::stop_token stop) {
    const auto check_cancelled=[&] {
        if(stop.stop_requested())throw Error("audio operation cancelled");
    };
    check_cancelled();
#if defined(__linux__) && __has_include(<sound/asound.h>)
    if(!library)return {};
    const auto next_card=reinterpret_cast<int(*)(int*)>(dlsym(library,"snd_card_next"));
    const auto open=reinterpret_cast<int(*)(void**,const char*,int)>(dlsym(library,"snd_ctl_open"));
    const auto close=reinterpret_cast<int(*)(void*)>(dlsym(library,"snd_ctl_close"));
    const auto next_device=reinterpret_cast<int(*)(void*,int*)>(dlsym(library,"snd_ctl_pcm_next_device"));
    const auto pcm_info=reinterpret_cast<int(*)(void*,snd_pcm_info*)>(dlsym(library,"snd_ctl_pcm_info"));
    const auto info_size=reinterpret_cast<std::size_t(*)()>(dlsym(library,"snd_pcm_info_sizeof"));
    if(!next_card||!open||!close||!next_device||!pcm_info||!info_size||info_size()!=sizeof(snd_pcm_info))return {};

    std::optional<std::string> chosen;
    int card=-1;
    constexpr int readonly_nonblocking=4|1; // SND_CTL_READONLY | SND_CTL_NONBLOCK
    constexpr unsigned limit=256;
    for(unsigned card_count=0;card_count<limit;++card_count) {
        const auto previous=card;
        const auto card_status=next_card(&card);
        check_cancelled();
        if(card_status<0)return {};
        if(card==-1)return chosen;
        if(card<=previous)return {};

        struct Control {
            int (*close)(void*);
            void* handle=nullptr;
            ~Control(){if(handle)close(handle);}
        } control{close};
        const auto card_name="hw:"+std::to_string(card);
        const auto open_status=open(&control.handle,card_name.c_str(),readonly_nonblocking);
        check_cancelled();
        if(open_status<0||!control.handle)return {};

        int device=-1;
        unsigned device_count=0;
        for(;device_count<limit;++device_count) {
            const auto previous_device=device;
            const auto device_status=next_device(control.handle,&device);
            check_cancelled();
            if(device_status<0)return {};
            if(device==-1)break;
            if(device<=previous_device)return {};

            snd_pcm_info info{};
            info.device=static_cast<unsigned>(device);
            const int direction=recording?SNDRV_PCM_STREAM_CAPTURE:SNDRV_PCM_STREAM_PLAYBACK;
            info.stream=direction;
            const auto result=pcm_info(control.handle,&info);
            check_cancelled();
            if(result==-ENOENT||result==-ENXIO)continue;
            if(result<0||info.card!=card||info.device!=static_cast<unsigned>(device)||
               info.stream!=direction||!info.subdevices_count)return {};
            if(chosen)return {};
            chosen=card_name+","+std::to_string(device);
        }
        if(device_count==limit)return {};
    }
#endif
    return {};
}

} // namespace datapump::audio::detail
