#pragma once

// alsa-lib uses the Linux UAPI layouts for these PCM and control objects.
// Keep the capability optional for SDKs without the UAPI and check the runtime
// ABI sizes before passing any storage to the library.
#if defined(__linux__) && __has_include(<sound/asound.h>)
#define DATAPUMP_ALSA_CAPTURE_GAIN_AVAILABLE

#include "datapump/audio.hpp"
#include <sound/asound.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <vector>

namespace datapump::audio::detail {
class AlsaCaptureGain final : public CaptureGain {
    using Values=std::array<long,2>;
    struct Api {
        int (*pcm_type)(void*)=nullptr;
        int (*pcm_info)(void*,snd_pcm_info*)=nullptr;
        int (*ctl_open)(void**,const char*,int)=nullptr;
        int (*ctl_close)(void*)=nullptr;
        int (*next_pcm)(void*,int*)=nullptr;
        int (*ctl_pcm_info)(void*,snd_pcm_info*)=nullptr;
        int (*list)(void*,snd_ctl_elem_list*)=nullptr;
        int (*info)(void*,snd_ctl_elem_info*)=nullptr;
        int (*read)(void*,snd_ctl_elem_value*)=nullptr;
        int (*write)(void*,snd_ctl_elem_value*)=nullptr;
        int (*lock)(void*,snd_ctl_elem_id*)=nullptr;
        int (*unlock)(void*,snd_ctl_elem_id*)=nullptr;
        int (*db_range)(void*,const snd_ctl_elem_id*,long*,long*)=nullptr;
        int (*to_db)(void*,const snd_ctl_elem_id*,long,long*)=nullptr;
        int (*from_db)(void*,const snd_ctl_elem_id*,long,long*,int)=nullptr;

        template<class T> static bool load(void* library,T& target,const char* name) {
            target=reinterpret_cast<T>(dlsym(library,name));
            return target!=nullptr;
        }
        template<class T> static bool matching_size(void* library,const char* name) {
            std::size_t (*size)()=nullptr;
            return load(library,size,name)&&size()==sizeof(T);
        }
        bool open(void* library) {
            return matching_size<snd_pcm_info>(library,"snd_pcm_info_sizeof")&&
                matching_size<snd_ctl_elem_id>(library,"snd_ctl_elem_id_sizeof")&&
                matching_size<snd_ctl_elem_list>(library,"snd_ctl_elem_list_sizeof")&&
                matching_size<snd_ctl_elem_info>(library,"snd_ctl_elem_info_sizeof")&&
                matching_size<snd_ctl_elem_value>(library,"snd_ctl_elem_value_sizeof")&&
                load(library,pcm_type,"snd_pcm_type")&&load(library,pcm_info,"snd_pcm_info")&&
                load(library,ctl_open,"snd_ctl_open")&&load(library,ctl_close,"snd_ctl_close")&&
                load(library,next_pcm,"snd_ctl_pcm_next_device")&&load(library,ctl_pcm_info,"snd_ctl_pcm_info")&&
                load(library,list,"snd_ctl_elem_list")&&load(library,info,"snd_ctl_elem_info")&&
                load(library,read,"snd_ctl_elem_read")&&load(library,write,"snd_ctl_elem_write")&&
                load(library,lock,"snd_ctl_elem_lock")&&load(library,unlock,"snd_ctl_elem_unlock")&&
                load(library,db_range,"snd_ctl_get_dB_range")&&load(library,to_db,"snd_ctl_convert_to_dB")&&
                load(library,from_db,"snd_ctl_convert_from_dB");
        }
    } api_;

    void* ctl_=nullptr;
    snd_ctl_elem_id id_{};
    std::mutex mutex_;
    unsigned channels_=0;
    long minimum_db_=0,maximum_db_=0,minimum_raw_=0,maximum_raw_=0,latest_db_=0;
    Values original_{},latest_{};
    bool tuning_=false,changed_=false;

    struct ElementLock {
        AlsaCaptureGain& gain;
        bool locked=gain.api_.lock(gain.ctl_,&gain.id_)>=0;
        ~ElementLock(){if(locked)gain.api_.unlock(gain.ctl_,&gain.id_);}
    };

    static bool same_id(const snd_ctl_elem_id& a,const snd_ctl_elem_id& b) {
        return a.numid==b.numid&&a.iface==b.iface&&a.device==b.device&&
            a.subdevice==b.subdevice&&a.index==b.index&&
            std::strncmp(reinterpret_cast<const char*>(a.name),reinterpret_cast<const char*>(b.name),sizeof(a.name))==0;
    }
    bool sole_capture_pcm(const snd_pcm_info& active) const {
        bool found=false;
        int device=-1;
        // A card-wide mixer control has no PCM identity. Use it only when
        // the card has one capture PCM with one substream.
        for(unsigned attempts=0;attempts<256;++attempts) {
            const auto previous=device;
            if(api_.next_pcm(ctl_,&device)<0)return false;
            if(device<0)return found;
            if(device<=previous)return false;
            snd_pcm_info info{};
            info.device=static_cast<unsigned>(device);
            info.stream=SNDRV_PCM_STREAM_CAPTURE;
            const int result=api_.ctl_pcm_info(ctl_,&info);
            if(result==-ENOENT||result==-ENXIO)continue;
            if(result<0||found||info.device!=active.device||info.card!=active.card||
               active.subdevice!=0||info.subdevices_count!=1)return false;
            found=true;
        }
        return false;
    }
    bool pick_element(const snd_pcm_info& active) {
        snd_ctl_elem_list list{};
        if(api_.list(ctl_,&list)<0||list.count==0||list.count>4096)return false;
        std::vector<snd_ctl_elem_id> elements(list.count);
        list.space=static_cast<unsigned>(elements.size());
        list.pids=elements.data();
        if(api_.list(ctl_,&list)<0||list.used!=elements.size()||list.count!=list.used)return false;
        std::optional<snd_ctl_elem_id> pcm,mixer;
        bool ambiguous_mixer=false;
        for(const auto& element:elements) {
            if(!element.numid||std::strncmp(reinterpret_cast<const char*>(element.name),
               "Capture Volume",sizeof(element.name))!=0)continue;
            if(element.iface==SNDRV_CTL_ELEM_IFACE_PCM&&element.device==active.device&&
               element.subdevice==active.subdevice) {
                if(pcm)return false;
                pcm=element;
            }
            if(element.iface==SNDRV_CTL_ELEM_IFACE_MIXER) {
                if(mixer||element.device||element.subdevice||element.index)ambiguous_mixer=true;
                mixer=element;
            }
        }
        if(pcm)id_=*pcm;
        else if(mixer&&!ambiguous_mixer&&sole_capture_pcm(active))id_=*mixer;
        else return false;
        return true;
    }
    bool open(void* library,void* pcm) {
        constexpr int hardware_pcm_type=0; // SND_PCM_TYPE_HW
        snd_pcm_info active{};
        if(!api_.open(library)||api_.pcm_type(pcm)!=hardware_pcm_type||api_.pcm_info(pcm,&active)<0||
           active.stream!=SNDRV_PCM_STREAM_CAPTURE||active.card<0)return false;
        const auto card="hw:"+std::to_string(active.card);
        if(api_.ctl_open(&ctl_,card.c_str(),1)<0||!pick_element(active))return false; // SND_CTL_NONBLOCK
        snd_ctl_elem_info info{};
        info.id=id_;
        constexpr unsigned required=SNDRV_CTL_ELEM_ACCESS_READWRITE|SNDRV_CTL_ELEM_ACCESS_TLV_READ;
        constexpr unsigned excluded=SNDRV_CTL_ELEM_ACCESS_INACTIVE|SNDRV_CTL_ELEM_ACCESS_VOLATILE|SNDRV_CTL_ELEM_ACCESS_USER;
        if(api_.info(ctl_,&info)<0||!same_id(info.id,id_)||info.type!=SNDRV_CTL_ELEM_TYPE_INTEGER||
           (info.access&required)!=required||(info.access&excluded)||info.count==0||info.count>original_.size())return false;
        channels_=info.count;
        minimum_raw_=info.value.integer.min;
        maximum_raw_=info.value.integer.max;
        const auto values=read();
        // Decline mute endpoints and nonphysical metadata. These limits are
        // also well inside the range of the centi-dB arithmetic below.
        if(!values||api_.db_range(ctl_,&id_,&minimum_db_,&maximum_db_)<0||
           minimum_db_<-15000||maximum_db_>15000||minimum_db_>=maximum_db_||
           api_.to_db(ctl_,&id_,(*values)[0],&latest_db_)<0||
           latest_db_<minimum_db_||latest_db_>maximum_db_)return false;
        original_=latest_=*values;
        tuning_=true;
        return true;
    }
    std::optional<Values> read() const {
        snd_ctl_elem_value value{};
        value.id=id_;
        if(api_.read(ctl_,&value)<0||!same_id(value.id,id_))return {};
        Values raw{};
        for(unsigned i=0;i<channels_;++i) {
            raw[i]=value.value.integer.value[i];
            if(raw[i]<minimum_raw_||raw[i]>maximum_raw_)return {};
        }
        return raw;
    }
    bool write(const Values& values) const {
        snd_ctl_elem_value value{};
        value.id=id_;
        std::copy_n(values.begin(),channels_,value.value.integer.value);
        return api_.write(ctl_,&value)>=0;
    }
    bool owns_current() {
        const auto raw=read();
        if(!raw){tuning_=false;return false;}
        if(*raw!=latest_){tuning_=changed_=false;return false;}
        return true;
    }

public:
    static std::shared_ptr<AlsaCaptureGain> acquire(void* library,void* pcm) {
        auto gain=std::make_shared<AlsaCaptureGain>();
        if(!gain->open(library,pcm))return {};
        return gain;
    }
    ~AlsaCaptureGain() override {close();}

    std::optional<double> gain_db() override {
        const std::lock_guard lock(mutex_);
        if(!tuning_||!owns_current())return {};
        return latest_db_/100.;
    }
    std::optional<double> set_gain_db(double target) override {
        const std::lock_guard lock(mutex_);
        if(!tuning_||!std::isfinite(target))return {};
        ElementLock element{*this};
        if(!element.locked||!owns_current())return {};
        const auto centidb=std::lround(100.*std::clamp(target,minimum_db_/100.,maximum_db_/100.));
        long raw_gain=0;
        long planned_db=0;
        if(api_.from_db(ctl_,&id_,centidb,&raw_gain,0)<0||
           raw_gain<minimum_raw_||raw_gain>maximum_raw_||
           api_.to_db(ctl_,&id_,raw_gain,&planned_db)<0||planned_db<minimum_db_||planned_db>maximum_db_)return {};
        // The mixer control can be stereo even when the PCM stream is mono.
        // Submit the same attainable gain for all of its channels in one write.
        Values requested{};
        std::fill_n(requested.begin(),channels_,raw_gain);
        // A large hardware step cannot consume the controller's headroom.
        if(requested==latest_||planned_db>centidb+150||
           (centidb>=latest_db_&&planned_db<latest_db_)||(centidb<=latest_db_&&planned_db>latest_db_))return latest_db_/100.;
        const auto previous=latest_;
        const bool written=write(requested);
        const auto actual=read();
        if(!actual||!written||*actual!=requested) {
            // Undo an unverified or partial change while holding the lock.
            if(actual&&*actual==previous)latest_=previous;
            else {
                (void)write(previous);
                latest_=read().value_or(actual.value_or(requested));
            }
            changed_=latest_!=original_;
            tuning_=false;
            return {};
        }
        latest_=*actual;
        changed_=latest_!=original_;
        latest_db_=planned_db;
        return latest_db_/100.;
    }
    void close() noexcept {
        const std::lock_guard lock(mutex_);
        if(!ctl_)return;
        if(changed_) {
            ElementLock element{*this};
            if(element.locked&&owns_current())(void)write(original_);
        }
        tuning_=changed_=false;
        api_.ctl_close(ctl_);
        ctl_=nullptr;
    }
};

// The capture thread closes the lease before closing its PCM or unloading
// libasound even if a concurrent control call retained a temporary reference.
struct AlsaCaptureGainOwner {
    std::shared_ptr<AlsaCaptureGain> gain;
    ~AlsaCaptureGainOwner(){if(gain)gain->close();}
};
}
#endif
