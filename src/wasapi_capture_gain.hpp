#pragma once

#include "datapump/audio.hpp"
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <objbase.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <mutex>

namespace datapump::audio::detail {

// A lease for the actual capture endpoint. Endpoint volume can be a Windows
// software control, which has no effect on an exclusive stream. Require the
// hardware volume bit before treating any settings as input gain.
class WasapiCaptureGain final : public CaptureGain {
    struct Release {
        template<class Interface> void operator()(Interface* pointer) const noexcept {
            pointer->Release();
        }
    };
    template<class Interface> using ComPtr=std::unique_ptr<Interface,Release>;
    struct FreeId {
        void operator()(wchar_t* id) const noexcept {CoTaskMemFree(id);}
    };
    struct Apartment {
        HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        ~Apartment() {if(SUCCEEDED(result))CoUninitialize();}
        explicit operator bool() const {return SUCCEEDED(result)||result==RPC_E_CHANGED_MODE;}
    };
    struct Levels {
        float master=0.f;
        std::array<float,2> channel{};
        bool muted=false;
        bool operator==(const Levels&) const = default;
    };

    std::unique_ptr<wchar_t,FreeId> endpoint_id_;
    std::mutex mutex_;
    UINT channels_=0;
    float minimum_=0.f,maximum_=0.f,increment_=0.f;
    Levels original_{},latest_{};
    std::optional<Levels> pending_;
    bool tuning_=false,changed_=false;

    static ComPtr<IAudioEndpointVolume> activate(IMMDevice& endpoint) {
        IAudioEndpointVolume* volume=nullptr;
        const auto status=endpoint.Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,nullptr,
            reinterpret_cast<void**>(&volume));
        ComPtr<IAudioEndpointVolume> result(volume);
        return SUCCEEDED(status)?std::move(result):nullptr;
    }

    ComPtr<IAudioEndpointVolume> activate() const {
        IMMDeviceEnumerator* raw_enumerator=nullptr;
        const auto create=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,
            __uuidof(IMMDeviceEnumerator),reinterpret_cast<void**>(&raw_enumerator));
        ComPtr<IMMDeviceEnumerator> enumerator(raw_enumerator);
        if(FAILED(create)||!enumerator)return {};
        IMMDevice* raw_endpoint=nullptr;
        const auto found=enumerator->GetDevice(endpoint_id_.get(),&raw_endpoint);
        ComPtr<IMMDevice> endpoint(raw_endpoint);
        if(FAILED(found)||!endpoint)return {};
        return activate(*endpoint);
    }

    std::optional<Levels> read(IAudioEndpointVolume& volume) const {
        Levels levels;
        BOOL muted=FALSE;
        if(FAILED(volume.GetMasterVolumeLevel(&levels.master))||!std::isfinite(levels.master)||
           levels.master<minimum_||levels.master>maximum_||FAILED(volume.GetMute(&muted)))return {};
        levels.muted=muted!=FALSE;
        for(UINT i=0;i<channels_;++i)
            if(FAILED(volume.GetChannelVolumeLevel(i,&levels.channel[i]))||!std::isfinite(levels.channel[i])||
               levels.channel[i]<minimum_||levels.channel[i]>maximum_)return {};
        return levels;
    }

    float step(double level) const {
        const auto clamped=std::clamp(level,static_cast<double>(minimum_),static_cast<double>(maximum_));
        const auto quantized=minimum_+std::round((clamped-minimum_)/increment_)*increment_;
        return static_cast<float>(std::clamp(quantized,static_cast<double>(minimum_),static_cast<double>(maximum_)));
    }

    bool owns_current(IAudioEndpointVolume& volume) {
        const auto actual=read(volume);
        if(!actual){tuning_=false;return false;}
        if(*actual!=latest_) {
            // After a successful write with no readback, restore only when
            // the complete endpoint matches the expected result of our write.
            if(pending_&&*actual==*pending_)latest_=*actual;
            else {tuning_=changed_=false;return false;}
        }
        pending_.reset();
        return true;
    }

    ComPtr<IAudioEndpointVolume> activate_owned(const Apartment& apartment) {
        auto volume=apartment?activate():nullptr;
        if(!volume){tuning_=false;return {};}
        if(!owns_current(*volume))return {};
        return volume;
    }

    void restore(IAudioEndpointVolume& volume,const Levels& target,bool adjust_master=true) {
        if(!owns_current(volume)||latest_==target)return;
        if(adjust_master&&latest_.master!=target.master&&FAILED(volume.SetMasterVolumeLevel(target.master,nullptr)))return;
        // A master write can move the endpoint's individual levels as well.
        const auto levels=read(volume);
        if(!levels||levels->muted||(adjust_master&&levels->master!=target.master))return;
        for(UINT i=0;i<channels_;++i)
            if(levels->channel[i]!=target.channel[i])
                (void)volume.SetChannelVolumeLevel(i,target.channel[i],nullptr);
        if(const auto actual=read(volume);actual&&!actual->muted&&actual->channel==target.channel) {
            latest_=*actual;
            changed_=latest_.channel!=original_.channel;
        }
    }

    bool open(IMMDevice& endpoint) {
        auto volume=activate(endpoint);
        DWORD support=0;
        if(!volume||FAILED(volume->QueryHardwareSupport(&support))||
           !(support&ENDPOINT_HARDWARE_SUPPORT_VOLUME)||FAILED(volume->GetChannelCount(&channels_))||
           channels_==0||channels_>original_.channel.size()||
           FAILED(volume->GetVolumeRange(&minimum_,&maximum_,&increment_))||
           !std::isfinite(minimum_)||!std::isfinite(maximum_)||!std::isfinite(increment_)||
           minimum_<-150.f||maximum_>150.f||minimum_>=maximum_||increment_<.0001f||
           increment_>maximum_-minimum_)return false;
        const auto levels=read(*volume);
        if(!levels||levels->muted)return false;
        wchar_t* id=nullptr;
        const auto status=endpoint.GetId(&id);
        endpoint_id_.reset(id);
        if(FAILED(status)||!endpoint_id_||!*endpoint_id_)return false;
        original_=latest_=*levels;
        tuning_=true;
        return true;
    }

public:
    // The caller already owns a COM apartment for the opened capture stream.
    static std::shared_ptr<WasapiCaptureGain> acquire(IMMDevice* endpoint) {
        if(!endpoint)return {};
        auto result=std::make_shared<WasapiCaptureGain>();
        return result->open(*endpoint)?std::move(result):nullptr;
    }

    ~WasapiCaptureGain() override {close();}

    std::optional<double> gain_db() override {
        const std::lock_guard lock(mutex_);
        if(!tuning_)return {};
        // Resolve this exact, opaque endpoint ID in the control thread's
        // apartment. Do not share the stream's apartment-bound interfaces.
        const Apartment apartment;
        const auto volume=activate_owned(apartment);
        if(!volume)return {};
        return step(latest_.channel[0]);
    }

    std::optional<double> set_gain_db(double target) override {
        const std::lock_guard lock(mutex_);
        if(!tuning_||!std::isfinite(target))return {};
        const Apartment apartment;
        const auto volume=activate_owned(apartment);
        if(!volume)return {};
        const auto current=step(latest_.channel[0]);
        const auto clamped=std::clamp(target,static_cast<double>(minimum_),static_cast<double>(maximum_));
        const auto requested=step(clamped);
        if(requested>clamped+1.5||
           (clamped>=current&&requested<current)||(clamped<=current&&requested>current))return current;
        return write_linked(volume.get(),requested,true);
    }

    std::optional<double> capture_unity_gain_db() override {
        const std::lock_guard lock(mutex_);
        if(!tuning_)return {};
        return std::clamp(0.f,minimum_,maximum_);
    }
    std::optional<double> capture_maximum_gain_db() override {
        const std::lock_guard lock(mutex_);
        if(!tuning_)return {};
        return step(maximum_);
    }

    std::optional<double> step_fine_gain_db(int direction,double maximum_step_db) override {
        const std::lock_guard lock(mutex_);
        if(!tuning_||(direction!=1&&direction!=-1)||!std::isfinite(maximum_step_db)||maximum_step_db<=0)
            return {};
        const Apartment apartment;
        const auto volume=activate_owned(apartment);
        if(!volume)return {};
        const auto current=step(latest_.channel[0]);
        const auto requested=step(static_cast<double>(current)+direction*static_cast<double>(increment_));
        if((requested-current)*direction<=0)return current;
        for(UINT channel=0;channel<channels_;++channel) {
            const auto reported=latest_.channel[channel];
            const auto calibrated=step(reported);
            if(std::abs(static_cast<double>(requested)-calibrated)>maximum_step_db)return current;
            // Windows reports the original request. At a midpoint either
            // adjacent calibration is a possible previous hardware level.
            if(std::abs(reported-calibrated)>=increment_*.5f) {
                if(channel==0)return current;
                const auto alternative=step(calibrated+std::copysign(increment_,reported-calibrated));
                if(std::abs(static_cast<double>(requested)-alternative)>maximum_step_db)return current;
            }
        }
        // A separate endpoint master can be many dB away from its
        // channels. It must not apply a coarse change during a fine trial.
        return write_linked(volume.get(),requested,false);
    }

private:
    std::optional<double> write_linked(IAudioEndpointVolume* volume,float requested,bool adjust_master) {
        const auto previous=latest_;
        const auto synchronized=std::all_of(previous.channel.begin(),previous.channel.begin()+channels_,
            [&](float level){return level==requested;});
        if(synchronized)return step(previous.channel[0]);
        // Windows can echo the request instead of the actual hardware step.
        // Submit a calibrated step explicitly and preserve the initial raw
        // setting for restoration.
        if(adjust_master&&(previous.master!=requested||channels_==1)) {
            if(FAILED(volume->SetMasterVolumeLevel(requested,nullptr))){tuning_=false;return {};}
            changed_=true;
            pending_=previous;
            pending_->master=requested;
            std::fill_n(pending_->channel.begin(),channels_,requested);
            const auto actual=read(*volume);
            if(!actual){tuning_=false;return {};}
            if(actual->muted||actual->master!=requested) {
                tuning_=changed_=false;
                pending_.reset();
                return {};
            }
            latest_=*actual;
            pending_.reset();
        }

        // A master write is sufficient for joined inputs. Some endpoints
        // preserve balance, so verify and align the hardware channels too.
        for(UINT i=0;i<channels_;++i) {
            if(latest_.channel[i]==requested)continue;
            if(!owns_current(*volume))return {};
            auto expected=latest_;
            expected.channel[i]=requested;
            if(FAILED(volume->SetChannelVolumeLevel(i,requested,nullptr))) {
                restore(*volume,previous,adjust_master);
                tuning_=false;
                return {};
            }
            changed_=true;
            pending_=expected;
            const auto actual=read(*volume);
            if(!actual){tuning_=false;return {};}
            pending_.reset();
            auto linked=expected.channel;
            std::fill_n(linked.begin(),channels_,requested);
            // Individual writes can recalculate the reported master. Own
            // the new reading only when the channel response fits our write.
            if(actual->muted||(actual->channel!=expected.channel&&actual->channel!=linked)) {
                if(*actual==latest_)restore(*volume,previous,adjust_master);
                else changed_=false;
                tuning_=false;
                return {};
            }
            latest_=*actual;
        }
        changed_=latest_!=original_;
        return step(latest_.channel[0]);
    }

public:
    void close() noexcept {
        const std::lock_guard lock(mutex_);
        if(changed_) {
            const Apartment apartment;
            auto volume=apartment?activate():nullptr;
            if(volume)restore(*volume,original_);
        }
        tuning_=changed_=false;
        endpoint_id_.reset();
        pending_.reset();
    }
};

} // namespace datapump::audio::detail
