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
    struct PendingWrite {
        Levels expected;
        std::array<float,2> alternate_channels;
        bool master_follows_channels=false;
    };

    std::unique_ptr<wchar_t,FreeId> endpoint_id_;
    std::mutex mutex_;
    UINT channels_=0;
    float minimum_=0.f,maximum_=0.f,increment_=0.f;
    Levels original_{},latest_{};
    std::optional<PendingWrite> pending_;
    bool tuning_=false,changed_=false,master_written_=false;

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

    bool matches_pending(const Levels& actual) const {
        if(!pending_||actual.muted)return false;
        const auto& [expected,alternate,master_follows_channels]=*pending_;
        if(actual.channel!=expected.channel&&actual.channel!=alternate) {
            if(master_follows_channels)return false;
            // A balance-preserving master control can report either its
            // shifted requests or those levels quantized to the dB grid.
            auto calibrated=alternate;
            for(UINT i=0;i<channels_;++i)calibrated[i]=step(calibrated[i]);
            if(actual.channel!=calibrated)return false;
        }
        return actual.master==expected.master||(master_follows_channels&&
            actual.master==*std::max_element(actual.channel.begin(),actual.channel.begin()+channels_));
    }

    bool owns_current(IAudioEndpointVolume& volume) {
        const auto actual=read(volume);
        if(!actual){tuning_=false;return false;}
        if(*actual!=latest_) {
            // After a successful write with no readback, restore only when
            // the complete endpoint matches the expected result of our write.
            if(matches_pending(*actual))latest_=*actual;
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

    bool confirm_write(IAudioEndpointVolume& volume) {
        const auto actual=read(volume);
        if(!actual)return false;
        const bool confirmed=matches_pending(*actual);
        pending_.reset();
        // Leave an unexplained endpoint change to its owner, including
        // changes that left the just-written channel or master intact.
        if(confirmed)latest_=*actual;
        changed_=*actual==latest_&&latest_!=original_;
        return confirmed;
    }

    bool write_master(IAudioEndpointVolume& volume,float level) {
        auto expected=latest_;
        expected.master=level;
        std::fill_n(expected.channel.begin(),channels_,level);
        auto balanced=latest_.channel;
        for(UINT i=0;i<channels_;++i)
            balanced[i]=std::clamp(level+(balanced[i]-latest_.master),minimum_,maximum_);
        if(FAILED(volume.SetMasterVolumeLevel(level,nullptr)))return false;
        changed_=true;
        master_written_=true;
        pending_=PendingWrite{expected,balanced};
        return confirm_write(volume);
    }

    bool write_channel(IAudioEndpointVolume& volume,UINT channel,float level) {
        if(!owns_current(volume))return false;
        auto expected=latest_;
        expected.channel[channel]=level;
        auto joined=expected.channel;
        std::fill_n(joined.begin(),channels_,level);
        if(FAILED(volume.SetChannelVolumeLevel(channel,level,nullptr)))return false;
        changed_=true;
        pending_=PendingWrite{expected,joined,true};
        return confirm_write(volume);
    }

    void restore(IAudioEndpointVolume& volume,const Levels& target,bool adjust_master=true) {
        if(!owns_current(volume)||latest_==target)return;
        // A master write can move the endpoint's individual levels as well.
        if(adjust_master&&latest_.master!=target.master&&!write_master(volume,target.master))return;
        for(UINT i=0;i<channels_;++i)
            if(latest_.channel[i]!=target.channel[i]&&!write_channel(volume,i,target.channel[i]))return;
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
        return set_gain(target);
    }
    std::optional<double> reduce_overload_db(double target) override {
        return set_gain(target,true);
    }
    std::optional<double> raise_acquisition_gain_db(double target,double limit) override {
        if(!std::isfinite(target)||!std::isfinite(limit))return {};
        return set_gain(std::min(target,limit),false,limit);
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
        const auto exceeds_limit=[&](float calibrated) {
            // Compare calibrated intervals in the endpoint API's precision.
            // Subtracting two rounded dB coordinates can turn a nominal
            // 0.4 dB hardware step into an apparent step above that cap.
            const auto steps=std::round(std::abs(static_cast<double>(requested)-calibrated)/increment_);
            return static_cast<float>(steps*increment_)>static_cast<float>(maximum_step_db);
        };
        for(UINT channel=0;channel<channels_;++channel) {
            const auto reported=latest_.channel[channel];
            const auto calibrated=step(reported);
            if(exceeds_limit(calibrated))return current;
            // Windows reports the original request. At a midpoint either
            // adjacent calibration is a possible previous hardware level.
            if(std::abs(reported-calibrated)>=increment_*.5f) {
                if(channel==0)return current;
                const auto alternative=step(calibrated+std::copysign(increment_,reported-calibrated));
                if(exceeds_limit(alternative))return current;
            }
        }
        // A separate endpoint master can be many dB away from its
        // channels. It must not apply a coarse change during a fine trial.
        return write_linked(volume.get(),requested,false);
    }

private:
    std::optional<double> set_gain(double target,bool overload=false,std::optional<double> limit={}) {
        const std::lock_guard lock(mutex_);
        if(!tuning_||!std::isfinite(target))return {};
        const Apartment apartment;
        const auto volume=activate_owned(apartment);
        if(!volume)return {};
        const auto current=step(latest_.channel[0]);
        const auto clamped=std::clamp(target,static_cast<double>(minimum_),static_cast<double>(maximum_));
        auto requested=step(clamped);
        // A coarse control can round an overload correction back to the
        // current level or a weak-input adjustment above its headroom cap.
        if((limit&&(requested>*limit||requested>clamped+1.5))||
           (overload&&clamped<current&&(requested==current||requested>clamped+1.5)))
            requested=step(static_cast<double>(requested)-increment_);
        if(requested>clamped+1.5||(limit&&requested>*limit)||
           (clamped>=current&&requested<current)||(clamped<=current&&requested>current))return current;
        return write_linked(volume.get(),requested,true);
    }

    std::optional<double> write_linked(IAudioEndpointVolume* volume,float requested,bool adjust_master) {
        const auto previous=latest_;
        const auto synchronized=std::all_of(previous.channel.begin(),previous.channel.begin()+channels_,
            [&](float level){return level==requested;});
        if(synchronized)return step(previous.channel[0]);
        // Windows can echo the request instead of the actual hardware step.
        // Submit a calibrated step explicitly and preserve the initial raw
        // setting for restoration.
        if(adjust_master&&(previous.master!=requested||channels_==1)&&!write_master(*volume,requested)) {
            tuning_=false;
            return {};
        }

        // A master write is sufficient for joined inputs. Some endpoints
        // preserve balance, so verify and align the hardware channels too.
        for(UINT i=0;i<channels_;++i) {
            if(latest_.channel[i]==requested)continue;
            if(!write_channel(*volume,i,requested)) {
                restore(*volume,previous,adjust_master);
                tuning_=false;
                return {};
            }
        }
        return step(latest_.channel[0]);
    }

public:
    void close() noexcept {
        const std::lock_guard lock(mutex_);
        if(changed_) {
            const Apartment apartment;
            auto volume=apartment?activate():nullptr;
            // A channel-only trial can update the driver's derived master.
            // Restore the channels without introducing a master write.
            if(volume)restore(*volume,original_,master_written_);
        }
        tuning_=changed_=master_written_=false;
        endpoint_id_.reset();
        pending_.reset();
    }
};

} // namespace datapump::audio::detail
