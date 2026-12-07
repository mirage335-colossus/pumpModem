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
#include <string_view>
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

    struct Control {
        snd_ctl_elem_id id{};
        unsigned channels=0;
        long minimum_db=0,maximum_db=0,minimum_raw=0,maximum_raw=0,db=0;
        Values original{},latest{};
        bool changed() const {return latest!=original;}
    } volume_;
    std::optional<Control> boost_;
    void* ctl_=nullptr;
    std::mutex mutex_;
    bool tuning_=false,external_change_=false;

    struct ElementLock {
        ElementLock(AlsaCaptureGain& owner,snd_ctl_elem_id* element)
            :gain(owner),id(element),locked(!id||gain.api_.lock(gain.ctl_,id)>=0) {}
        ~ElementLock(){if(locked&&id)gain.api_.unlock(gain.ctl_,id);}
        AlsaCaptureGain& gain;
        snd_ctl_elem_id* id;
        bool locked;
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
    bool pick_elements(const snd_pcm_info& active,std::string_view boost_name) {
        snd_ctl_elem_list list{};
        if(api_.list(ctl_,&list)<0||list.count==0||list.count>4096)return false;
        std::vector<snd_ctl_elem_id> elements(list.count);
        list.space=static_cast<unsigned>(elements.size());
        list.pids=elements.data();
        if(api_.list(ctl_,&list)<0||list.used!=elements.size()||list.count!=list.used)return false;
        std::optional<snd_ctl_elem_id> pcm,mixer,preamp;
        bool ambiguous_mixer=false,ambiguous_boost=false;
        for(const auto& element:elements) {
            if(!element.numid)continue;
            const auto* name=reinterpret_cast<const char*>(element.name);
            const std::string_view label(name,strnlen(name,sizeof(element.name)));
            const bool card_mixer=element.iface==SNDRV_CTL_ELEM_IFACE_MIXER&&
                !element.device&&!element.subdevice&&!element.index;
            if(!boost_name.empty()&&label==boost_name&&element.iface==SNDRV_CTL_ELEM_IFACE_MIXER) {
                if(preamp||!card_mixer)ambiguous_boost=true;
                preamp=element;
            }
            if(label!="Capture Volume")continue;
            if(element.iface==SNDRV_CTL_ELEM_IFACE_PCM&&element.device==active.device&&
               element.subdevice==active.subdevice) {
                if(pcm)return false;
                pcm=element;
            }
            if(element.iface==SNDRV_CTL_ELEM_IFACE_MIXER) {
                if(mixer||!card_mixer)ambiguous_mixer=true;
                mixer=element;
            }
        }
        const bool sole=(!pcm||(preamp&&!ambiguous_boost))&&sole_capture_pcm(active);
        if(pcm)volume_.id=*pcm;
        else if(mixer&&!ambiguous_mixer&&sole)volume_.id=*mixer;
        else return false;
        if(sole&&preamp&&!ambiguous_boost) {
            Control control;
            control.id=*preamp;
            if(read_control(control)&&control.minimum_db>=0)boost_=control;
        }
        return true;
    }
    bool open(void* library,void* pcm,std::string_view boost_name) {
        constexpr int hardware_pcm_type=0; // SND_PCM_TYPE_HW
        snd_pcm_info active{};
        if(!api_.open(library)||api_.pcm_type(pcm)!=hardware_pcm_type||api_.pcm_info(pcm,&active)<0||
           active.stream!=SNDRV_PCM_STREAM_CAPTURE||active.card<0)return false;
        const auto card="hw:"+std::to_string(active.card);
        if(api_.ctl_open(&ctl_,card.c_str(),1)<0||!pick_elements(active,boost_name)||!read_control(volume_))
            return false; // SND_CTL_NONBLOCK
        tuning_=true;
        return true;
    }
    bool read_control(Control& control) const {
        snd_ctl_elem_info info{};
        info.id=control.id;
        constexpr unsigned required=SNDRV_CTL_ELEM_ACCESS_READWRITE|SNDRV_CTL_ELEM_ACCESS_TLV_READ;
        constexpr unsigned excluded=SNDRV_CTL_ELEM_ACCESS_INACTIVE|SNDRV_CTL_ELEM_ACCESS_VOLATILE|SNDRV_CTL_ELEM_ACCESS_USER;
        if(api_.info(ctl_,&info)<0||!same_id(info.id,control.id)||info.type!=SNDRV_CTL_ELEM_TYPE_INTEGER||
           (info.access&required)!=required||(info.access&excluded)||info.count==0||info.count>control.original.size())return false;
        control.channels=info.count;
        control.minimum_raw=info.value.integer.min;
        control.maximum_raw=info.value.integer.max;
        const auto values=read(control);
        // Decline mute endpoints and nonphysical metadata. These limits are
        // also well inside the range of the centi-dB arithmetic below.
        if(!values||api_.db_range(ctl_,&control.id,&control.minimum_db,&control.maximum_db)<0||
           control.minimum_db<-15000||control.maximum_db>15000||control.minimum_db>=control.maximum_db||
           api_.to_db(ctl_,&control.id,(*values)[0],&control.db)<0||
           control.db<control.minimum_db||control.db>control.maximum_db)return false;
        control.original=control.latest=*values;
        return true;
    }
    std::optional<Values> read(const Control& control) const {
        snd_ctl_elem_value value{};
        value.id=control.id;
        if(api_.read(ctl_,&value)<0||!same_id(value.id,control.id))return {};
        Values raw{};
        for(unsigned i=0;i<control.channels;++i) {
            raw[i]=value.value.integer.value[i];
            if(raw[i]<control.minimum_raw||raw[i]>control.maximum_raw)return {};
        }
        return raw;
    }
    bool write(const Control& control,const Values& values) const {
        snd_ctl_elem_value value{};
        value.id=control.id;
        std::copy_n(values.begin(),control.channels,value.value.integer.value);
        return api_.write(ctl_,&value)>=0;
    }
    bool owns(const Control& control) {
        const auto raw=read(control);
        if(!raw){tuning_=false;return false;}
        if(*raw!=control.latest){tuning_=false;external_change_=true;return false;}
        return true;
    }
    bool owns_current() {return !external_change_&&owns(volume_)&&(!boost_||owns(*boost_));}
    double total_db() const {return (volume_.db+(boost_?boost_->db:0))/100.;}
    bool adjust(Control& control,double target,int rounding,std::optional<double> maximum_step={}) {
        const auto centidb=std::lround(100.*std::clamp(target,control.minimum_db/100.,control.maximum_db/100.));
        long raw_gain=0,planned_db=0;
        if(api_.from_db(ctl_,&control.id,centidb,&raw_gain,rounding)<0||
           raw_gain<control.minimum_raw||raw_gain>control.maximum_raw||
           api_.to_db(ctl_,&control.id,raw_gain,&planned_db)<0||
           planned_db<control.minimum_db||planned_db>control.maximum_db)return false;
        Values requested{};
        // The mixer control can be stereo even when the PCM stream is mono.
        std::fill_n(requested.begin(),control.channels,raw_gain);
        if(requested==control.latest||(!maximum_step&&planned_db>centidb+150)||
           (centidb>=control.db&&planned_db<control.db)||(centidb<=control.db&&planned_db>control.db))return true;
        if(maximum_step) {
            if((planned_db-control.db)*rounding<=0)return true;
            for(unsigned channel=0;channel<control.channels;++channel) {
                long channel_db=0;
                if(api_.to_db(ctl_,&control.id,control.latest[channel],&channel_db)<0||
                   channel_db<control.minimum_db||channel_db>control.maximum_db||
                   std::abs(planned_db-channel_db)/100.>*maximum_step)return true;
            }
        }
        const auto previous=control.latest;
        const bool written=write(control,requested);
        const auto actual=read(control);
        if(!actual||!written||*actual!=requested) {
            if(!actual||*actual!=previous) {
                (void)write(control,previous);
                control.latest=read(control).value_or(actual.value_or(requested));
            }
            tuning_=false;
            return false;
        }
        control.latest=*actual;
        control.db=planned_db;
        return true;
    }
    std::optional<double> set_gain(double target,bool clipping,std::optional<double> acquisition_limit={}) {
        const std::lock_guard lock(mutex_);
        if(!tuning_||!std::isfinite(target)||(acquisition_limit&&!std::isfinite(*acquisition_limit)))return {};
        const ElementLock volume_lock{*this,&volume_.id};
        if(!volume_lock.locked)return {};
        const ElementLock boost_lock{*this,boost_?&boost_->id:nullptr};
        if(!boost_lock.locked||!owns_current())return {};
        if(clipping&&boost_&&boost_->db>boost_->minimum_db&&target<total_db()) {
            // Attenuation at Capture Volume may only scale an already-clipped
            // signal. Round toward less gain at the verified upstream stage.
            const auto before=boost_->db;
            if(!adjust(*boost_,target-volume_.db/100.,-1))return {};
            if(boost_->db!=before)return total_db();
        }
        if(!adjust(volume_,target-(boost_?boost_->db/100.:0.),0))return {};
        if(acquisition_limit&&boost_&&volume_.db==volume_.maximum_db&&
           boost_->db<boost_->maximum_db&&*acquisition_limit>total_db()) {
            // Keep preamp increases discrete and below the PCM headroom
            // bound. Do not increase this stage in quiet startup or DATA.
            if(!adjust(*boost_,(boost_->db+1)/100.,1,*acquisition_limit-total_db()))return {};
        }
        return total_db();
    }

public:
    static std::shared_ptr<AlsaCaptureGain> acquire(void* library,void* pcm,std::string_view boost_name={}) {
        auto gain=std::make_shared<AlsaCaptureGain>();
        if(!gain->open(library,pcm,boost_name))return {};
        return gain;
    }
    ~AlsaCaptureGain() override {close();}

    std::optional<double> gain_db() override {
        const std::lock_guard lock(mutex_);
        if(!tuning_||!owns_current())return {};
        return total_db();
    }
    std::optional<double> set_gain_db(double target) override {return set_gain(target,false);}
    std::optional<double> reduce_overload_db(double target) override {return set_gain(target,true);}
    std::optional<double> raise_acquisition_gain_db(double target,double limit) override {
        return set_gain(target,false,limit);
    }
    std::optional<double> capture_unity_gain_db() override {
        const std::lock_guard lock(mutex_);
        if(!tuning_)return {};
        const auto unity=std::clamp(0L,volume_.minimum_db,volume_.maximum_db);
        return (unity+(boost_?boost_->db:0))/100.;
    }
    std::optional<double> capture_maximum_gain_db() override {
        const std::lock_guard lock(mutex_);
        if(!tuning_)return {};
        return (volume_.maximum_db+(boost_?boost_->db:0))/100.;
    }
    std::optional<double> step_fine_gain_db(int direction,double maximum_step_db) override {
        const std::lock_guard lock(mutex_);
        if(!tuning_||(direction!=1&&direction!=-1)||!std::isfinite(maximum_step_db)||maximum_step_db<=0)
            return {};
        const ElementLock volume_lock{*this,&volume_.id};
        if(!volume_lock.locked)return {};
        const ElementLock boost_lock{*this,boost_?&boost_->id:nullptr};
        if(!boost_lock.locked||!owns_current())return {};
        // ALSA's TLV dB conversion can round one centi-dB beyond the
        // current value to the next distinguishable setting on this control.
        if(!adjust(volume_,(volume_.db+direction)/100.,direction,maximum_step_db))return {};
        return total_db();
    }
    std::optional<double> attenuated_clip_level() override {
        const std::lock_guard lock(mutex_);
        if(!tuning_||!boost_||boost_->db<=boost_->minimum_db||volume_.db>=0)return {};
        const auto level=std::pow(10.,volume_.db/2000.);
        if(level<1./16.)return {};
        return level;
    }
    void close() noexcept {
        const std::lock_guard lock(mutex_);
        if(!ctl_)return;
        if(!external_change_&&(volume_.changed()||(boost_&&boost_->changed()))) {
            const ElementLock volume_lock{*this,&volume_.id};
            const ElementLock boost_lock{*this,boost_?&boost_->id:nullptr};
            if(volume_lock.locked&&boost_lock.locked&&owns_current()) {
                if(volume_.changed())(void)write(volume_,volume_.original);
                if(boost_&&boost_->changed())(void)write(*boost_,boost_->original);
            }
        }
        tuning_=false;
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
