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
    std::optional<float> pending_;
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
            if(FAILED(volume.GetChannelVolumeLevel(i,&levels.channel[i]))||!std::isfinite(levels.channel[i]))return {};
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
            // After a successful write with no readback, an endpoint showing
            // our exact request on all channels can still be restored.
            if(pending_&&!actual->muted&&actual->master==*pending_&&
                std::all_of(actual->channel.begin(),actual->channel.begin()+channels_,
                    [&](float level){return level==*pending_;}))latest_=*actual;
            else {tuning_=changed_=false;return false;}
        }
        pending_.reset();
        return true;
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
        auto volume=apartment?activate():nullptr;
        if(!volume){tuning_=false;return {};}
        if(!owns_current(*volume))return {};
        return step(latest_.master);
    }

    std::optional<double> set_gain_db(double target) override {
        const std::lock_guard lock(mutex_);
        if(!tuning_||!std::isfinite(target))return {};
        const Apartment apartment;
        auto volume=apartment?activate():nullptr;
        if(!volume){tuning_=false;return {};}
        if(!owns_current(*volume))return {};
        const auto current=step(latest_.master);
        const auto clamped=std::clamp(target,static_cast<double>(minimum_),static_cast<double>(maximum_));
        const auto requested=step(clamped);
        if(requested==current||requested>clamped+1.5||
           (clamped>=current&&requested<current)||(clamped<=current&&requested>current))return current;
        // Windows can echo the request instead of the actual hardware step.
        // Submit a calibrated step explicitly and preserve the initial raw
        // setting for restoration.
        if(FAILED(volume->SetMasterVolumeLevel(requested,nullptr))){tuning_=false;return {};}
        changed_=true;
        pending_=requested;
        const auto actual=read(*volume);
        if(!actual){tuning_=false;return {};}
        if(actual->muted||std::abs(actual->master-requested)>.001f) {
            tuning_=changed_=false;
            pending_.reset();
            return {};
        }
        latest_=*actual;
        pending_.reset();
        changed_=latest_!=original_;
        return step(latest_.master);
    }

    void close() noexcept {
        const std::lock_guard lock(mutex_);
        if(changed_) {
            const Apartment apartment;
            auto volume=apartment?activate():nullptr;
            if(volume&&owns_current(*volume)&&SUCCEEDED(volume->SetMasterVolumeLevel(original_.master,nullptr))) {
                // Some endpoints couple their channel levels to the master.
                // If a master restoration changed the original balance,
                // restore the individually reported levels too.
                if(const auto restored=read(*volume);restored&&!restored->muted&&restored->master==original_.master)
                    for(UINT i=0;i<channels_;++i)
                        if(restored->channel[i]!=original_.channel[i])
                            (void)volume->SetChannelVolumeLevel(i,original_.channel[i],nullptr);
            }
        }
        tuning_=changed_=false;
        endpoint_id_.reset();
        pending_.reset();
    }
};

} // namespace datapump::audio::detail
