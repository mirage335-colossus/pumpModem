#include "wasapi_exclusive.hpp"
#include "fast/capture_gain.hpp"
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <objbase.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <cwchar>
#include <cstdio>
#include <stdexcept>
#include <future>

extern "C" HRESULT WINAPI test_create(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
#define CoCreateInstance test_create
#include "wasapi_capture_gain.hpp"
#undef CoCreateInstance

static_assert(datapump::audio::detail::wasapi::capture_gain_buffer_frames(2400)==7200);
static_assert(datapump::audio::detail::wasapi::capture_gain_buffer_frames(24000)==72000);

void check(bool ok,const char* what) {if(!ok)throw std::runtime_error(what);}
constexpr wchar_t endpoint_id[]=L"captured input endpoint";
struct Volume final:IAudioEndpointVolume {
    int writes=0,channel_writes=0,failed_channel=-1;
    UINT channel_count=2;
    float master=10.15f;
    std::array<float,2> channels{10.15f,7.25f};
    float minimum=-40.f,maximum=20.f,increment=.5f;
    std::optional<float> external_right_after_master,external_master_after_channel;
    bool hardware=true,muted=false,invalid_read=false,fail_read_after_write=false;
    bool preserve_balance=true,fail_read_after_channel_write=false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void**) override{return E_NOINTERFACE;}
    ULONG STDMETHODCALLTYPE AddRef() override{return 2;}
    ULONG STDMETHODCALLTYPE Release() override{return 1;}
    HRESULT STDMETHODCALLTYPE RegisterControlChangeNotify(IAudioEndpointVolumeCallback*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE UnregisterControlChangeNotify(IAudioEndpointVolumeCallback*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetChannelCount(UINT* n) override{*n=channel_count;return S_OK;}
    HRESULT STDMETHODCALLTYPE SetMasterVolumeLevel(float level,LPCGUID) override{
        if(level<minimum||level>maximum)return E_INVALIDARG;
        ++writes;
        for(UINT i=0;i<channel_count;++i) {
            auto& channel=channels[i];
            channel=preserve_balance&&channel!=master?std::clamp(level+(channel-master),minimum,maximum):level;
        }
        master=level;
        if(external_right_after_master)channels[1]=*external_right_after_master;
        invalid_read=fail_read_after_write;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetMasterVolumeLevelScalar(float,LPCGUID) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetMasterVolumeLevel(float* level) override{if(invalid_read)return E_FAIL;*level=master;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetMasterVolumeLevelScalar(float*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE SetChannelVolumeLevel(UINT n,float level,LPCGUID) override{
        if(n>=channel_count||level<minimum||level>maximum)return E_INVALIDARG;
        if(static_cast<int>(n)==failed_channel) {failed_channel=-1;return E_FAIL;}
        channels[n]=level;
        master=*std::max_element(channels.begin(),channels.begin()+channel_count);
        if(external_master_after_channel)master=*external_master_after_channel;
        ++writes;++channel_writes;
        invalid_read=fail_read_after_channel_write;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetChannelVolumeLevelScalar(UINT,float,LPCGUID) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetChannelVolumeLevel(UINT n,float* level) override{
        if(n>=channel_count)return E_INVALIDARG;
        *level=channels[n];return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetChannelVolumeLevelScalar(UINT,float*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE SetMute(BOOL,LPCGUID) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetMute(BOOL* out) override{*out=muted;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetVolumeStepInfo(UINT*,UINT*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE VolumeStepUp(LPCGUID) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE VolumeStepDown(LPCGUID) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD* out) override{
        *out=hardware?ENDPOINT_HARDWARE_SUPPORT_VOLUME:0;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetVolumeRange(float* low,float* high,float* step) override{
        *low=minimum;*high=maximum;*step=increment;return S_OK;
    }
} volume;
struct Endpoint final:IMMDevice {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void**) override{return E_NOINTERFACE;}
    ULONG STDMETHODCALLTYPE AddRef() override{return 2;}
    ULONG STDMETHODCALLTYPE Release() override{return 1;}
    HRESULT STDMETHODCALLTYPE Activate(REFIID id,DWORD,PROPVARIANT*,void** out) override{
        if(!IsEqualGUID(id,__uuidof(IAudioEndpointVolume)))return E_NOINTERFACE;
        *out=static_cast<IAudioEndpointVolume*>(&volume);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OpenPropertyStore(DWORD,IPropertyStore**) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetId(LPWSTR* out) override{
        *out=static_cast<wchar_t*>(CoTaskMemAlloc(sizeof(endpoint_id)));
        if(!*out)return E_OUTOFMEMORY;
        std::memcpy(*out,endpoint_id,sizeof(endpoint_id));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetState(DWORD*) override{return E_NOTIMPL;}
} endpoint;
struct Enumerator final:IMMDeviceEnumerator {
    int resolutions=0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void**) override{return E_NOINTERFACE;}
    ULONG STDMETHODCALLTYPE AddRef() override{return 2;}
    ULONG STDMETHODCALLTYPE Release() override{return 1;}
    HRESULT STDMETHODCALLTYPE EnumAudioEndpoints(EDataFlow,DWORD,IMMDeviceCollection**) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetDefaultAudioEndpoint(EDataFlow,ERole,IMMDevice**) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetDevice(LPCWSTR id,IMMDevice** out) override{
        if(!id||std::wcscmp(id,endpoint_id)!=0)return E_INVALIDARG;
        ++resolutions;*out=&endpoint;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE RegisterEndpointNotificationCallback(IMMNotificationClient*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE UnregisterEndpointNotificationCallback(IMMNotificationClient*) override{return E_NOTIMPL;}
} enumerator;
extern "C" HRESULT WINAPI test_create(REFCLSID clsid,LPUNKNOWN,DWORD,REFIID iid,LPVOID* out) {
    if(!IsEqualGUID(clsid,__uuidof(MMDeviceEnumerator))||!IsEqualGUID(iid,__uuidof(IMMDeviceEnumerator)))return E_NOINTERFACE;
    const auto initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(SUCCEEDED(initialized))CoUninitialize();
    if(initialized!=S_FALSE&&initialized!=RPC_E_CHANGED_MODE)return CO_E_NOTINITIALIZED;
    *out=static_cast<IMMDeviceEnumerator*>(&enumerator);return S_OK;
}
void check_pcm_and_clock() {
    using namespace datapump::audio::detail::wasapi;
    struct Layout { WORD bits,valid; bool floating,extended; };
    constexpr std::array<Layout,7> layouts{{
        {16,16,false,false},{16,16,false,true},{24,24,false,true},{32,24,false,true},
        {32,32,false,true},{32,32,true,true},{32,32,true,false}}};
    constexpr std::array<std::int16_t,8> input{-32768,-12001,-32,-1,0,1,16384,32767};
    for(const unsigned channels:{1u,2u})for(const auto layout:layouts) {
        const auto format=pcm_format(48000,channels,layout.bits,layout.valid,layout.floating,layout.extended);
        check(format.value.Format.nBlockAlign==channels*format.bytes(),"PCM channel stride");
        check(format.value.Format.nAvgBytesPerSec==48000*format.value.Format.nBlockAlign,"PCM byte rate");
        check(format.value.Samples.wValidBitsPerSample==layout.valid,"PCM valid bits");
        std::array<BYTE,4*input.size()> encoded{};
        pack(encoded.data(),input,format);
        for(std::size_t i=0;i<input.size();++i)
            check(unpack(encoded.data()+i*format.bytes(),format)==input[i]/32768.F,"exact PCM expansion");
    }
    constexpr std::array<BYTE,3> minimum24{0,0,128};
    check(unpack(minimum24.data(),pcm_format(48000,1,24,24,false,true))==-1.F,"native 24-bit sign extension");
    check(invalid_period(AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED)&&!invalid_period(AUDCLNT_E_DEVICE_IN_USE),
        "only period rejections advance to the next candidate");
    constexpr UINT64 frequency=10000000,submitted=4800;
    check(!render_complete(990000,frequency,48000,submitted)&&render_complete(1000000,frequency,48000,submitted),
        "drain waits for the submitted boundary in device clock units");
    check(!render_underrun(1000000,frequency,48000,submitted)&&render_underrun(1010000,frequency,48000,submitted),
        "clock detects exhaustion beyond the submitted PCM");
}

void check_capture_gain() {
    using datapump::audio::detail::WasapiCaptureGain;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    volume.hardware=false;
    check(!WasapiCaptureGain::acquire(&endpoint)&&volume.writes==0,"software volume refused");
    volume.hardware=true;volume.muted=true;
    check(!WasapiCaptureGain::acquire(&endpoint)&&volume.writes==0,"mute respected");
    volume.muted=false;
    volume.increment=0.f;
    check(!WasapiCaptureGain::acquire(&endpoint)&&volume.writes==0,"invalid calibration refused");
    volume.increment=.5f;
    auto gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain!=nullptr&&volume.writes==0,"capture lease opens without writes");
    std::async(std::launch::async,[&]{
        check(gain->gain_db()==10.,"requested dB is snapped to hardware step");
        check(gain->set_gain_db(8.31)==8.5&&volume.master==8.5f&&volume.channels==std::array{8.5f,8.5f}&&
            volume.channel_writes==1,"a master that preserves balance requires channel alignment");
        check(gain->set_gain_db(-100.)==-40.&&volume.channels==std::array{-40.f,-40.f},
            "both channels clamp to attainable gain");
    }).get();
    gain->close();
    check(volume.master==10.15f&&volume.channels==std::array{10.15f,7.25f}&&!gain->gain_db(),
        "close restores the original request and balance and revokes the lease");
    check(enumerator.resolutions==4,"each controller call uses the exact endpoint ID");
    gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain->set_gain_db(8)==8.,"second lease writes");
    volume.channels[1]=7.1f;
    const auto writes=volume.writes;
    gain->close();
    check(volume.writes==writes&&volume.channels[1]==7.1f,"external channel edit preserved");
    gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain->set_gain_db(8)==8.&&volume.channels==std::array{8.f,8.f},
        "a target equal to the left gain still aligns the right channel");
    gain->close();
    check(volume.channels==std::array{8.f,7.1f},"right-only alignment restores the original right gain");
    gain=WasapiCaptureGain::acquire(&endpoint);
    volume.preserve_balance=false;
    volume.fail_read_after_write=true;
    check(!gain->set_gain_db(7.),"temporarily lost read-back suspends software control");
    volume.invalid_read=volume.fail_read_after_write=false;
    gain->close();
    check(volume.master==8.f&&volume.channels==std::array{8.f,7.1f},"exact pending gain safely restores");
    gain=WasapiCaptureGain::acquire(&endpoint);
    volume.fail_read_after_channel_write=true;
    check(!gain->set_gain_db(8.)&&volume.channels==std::array{8.f,8.f},
        "temporarily lost channel read-back suspends software control");
    volume.invalid_read=volume.fail_read_after_channel_write=false;
    gain->close();
    check(volume.channels==std::array{8.f,7.1f},"exact pending per-channel gain safely restores");
    gain=WasapiCaptureGain::acquire(&endpoint);
    volume.fail_read_after_channel_write=true;
    check(!gain->set_gain_db(8.),"channel read-back is unavailable");
    volume.invalid_read=volume.fail_read_after_channel_write=false;
    volume.channels[1]=7.4f;
    const auto writes_after_override=volume.writes;
    gain->close();
    check(volume.writes==writes_after_override&&volume.channels[1]==7.4f,
        "an unrecognized pending state leaves the user's gain untouched");

    volume.master=10.f;
    volume.channels={10.f,7.f};
    volume.preserve_balance=true;
    gain=WasapiCaptureGain::acquire(&endpoint);
    volume.failed_channel=1;
    check(!gain->set_gain_db(8.)&&!gain->gain_db(),"failed second-channel alignment releases automatic control");
    check(volume.master==10.f&&volume.channels==std::array{10.f,7.f},"failed adjustment rolls back the master write");
    gain->close();

    volume.master=10.f;
    volume.channels={7.f,11.f};
    gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain->gain_db()==7.,"feedback uses the captured channel gain");
    check(gain->set_gain_db(6.)==6.&&volume.channels==std::array{6.f,6.f},
        "alignment tolerates the master following the louder channel between writes");
    gain->close();
    check(volume.channels==std::array{7.f,11.f}&&volume.master==11.f,
        "original channel gains are restored when the driver recomputes the master");

    volume.master=10.f;
    gain=WasapiCaptureGain::acquire(&endpoint);
    volume.failed_channel=1;
    check(!gain->set_gain_db(6.)&&!gain->gain_db(),"failed second setter ends a partial paired adjustment");
    check(volume.channels==std::array{7.f,11.f},"failure after the first channel write restores both starting gains");
    gain->close();

    volume.master=10.f;
    volume.channels={10.f,7.f};
    volume.channel_count=1;
    gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain&&gain->set_gain_db(6.)==6.&&volume.channels==std::array{6.f,7.f},"mono hardware adjusts its sole input");
    gain->close();
    check(volume.channels==std::array{10.f,7.f},"mono hardware restores its sole input");
}

void check_fine_capture_gain() {
    using datapump::audio::detail::WasapiCaptureGain;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    volume.channel_count=2;
    volume.master=10.f;
    volume.channels={7.f,5.5f};
    const auto writes=volume.writes;
    const auto channel_writes=volume.channel_writes;
    auto gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain&&gain->capture_unity_gain_db()==0.,"fine gain exposes calibrated unity");
    check(gain->step_fine_gain_db(1,.5)==7.&&volume.writes==writes,
        "fine gain refuses a step that would move the other channel beyond its cap");
    gain->close();

    volume.channels={7.f,7.f};
    gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain&&gain->step_fine_gain_db(1,.49)==7.&&volume.writes==writes,
        "fine gain refuses a hardware increment above the requested cap");
    check(gain->step_fine_gain_db(1,.5)==7.5&&volume.channels==std::array{7.5f,7.5f},
        "fine gain advances both channels by their adjacent calibrated step");
    check(gain->step_fine_gain_db(-1,.5)==7.&&volume.channels==std::array{7.f,7.f},
        "fine gain reverses a trial step on both channels");
    check(gain->step_fine_gain_db(-1,.5)==6.5&&volume.writes-writes==6&&
        volume.channel_writes-channel_writes==6,"fine gain writes only the two channel levels per step");
    gain->close();
    check(volume.channels==std::array{7.f,7.f}&&!gain->gain_db(),
        "close restores both input levels and revokes the fine gain lease");

    volume.master=10.f;
    gain=WasapiCaptureGain::acquire(&endpoint);
    const auto rollback_writes=volume.writes;
    const auto rollback_channel_writes=volume.channel_writes;
    volume.failed_channel=1;
    check(gain&&!gain->step_fine_gain_db(1,.5)&&!gain->gain_db(),
        "a failed second fine write relinquishes the gain lease");
    gain->close();
    check(volume.channels==std::array{7.f,7.f}&&volume.writes-rollback_writes==2&&
        volume.channel_writes-rollback_channel_writes==2,
        "fine rollback restores the first channel without a master write");
}

void check_maximum_capture_gain() {
    using datapump::audio::detail::WasapiCaptureGain;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    volume.channel_count=2;
    volume.master=20.f;
    volume.channels={20.f,7.f};
    auto gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain&&gain->gain_db()==20.,"high start fixture did not put the captured channel at its ceiling");
    const auto writes=volume.writes;
    const auto maximum=gain->capture_maximum_gain_db();
    check(maximum==20.&&volume.writes==writes,"maximum query reports the calibrated endpoint ceiling without a write");
    check(gain->set_gain_db(*maximum)==maximum&&volume.channels==std::array{20.f,20.f}&&volume.writes==writes+1,
        "maximum gain aligns both endpoint channels when one is already at the ceiling");
    gain->close();
    check(volume.master==20.f&&volume.channels==std::array{20.f,7.f}&&!gain->capture_maximum_gain_db(),
        "close restores the original input balance and revokes the maximum capability");

    gain=WasapiCaptureGain::acquire(&endpoint);
    volume.channels[1]=8.f;
    const auto external_writes=volume.writes;
    check(gain&&!gain->set_gain_db(*maximum)&&volume.writes==external_writes,
        "maximum gain respects an external change on the other input channel");
    gain->close();
    check(volume.channels==std::array{20.f,8.f},"close keeps the external gain");
}

void check_interrupted_fine_capture_gain() {
    using datapump::audio::detail::WasapiCaptureGain;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    volume=Volume{};
    volume.master=7.f;
    volume.channels={7.f,7.f};
    auto gain=WasapiCaptureGain::acquire(&endpoint);
    volume.fail_read_after_channel_write=true;
    check(gain&&!gain->step_fine_gain_db(1,.5)&&volume.master==7.5f&&volume.channels==std::array{7.5f,7.f},
        "a lost readback interrupts the paired fine adjustment after the first channel");
    volume.invalid_read=volume.fail_read_after_channel_write=false;
    gain->close();
    check(volume.master==7.f&&volume.channels==std::array{7.f,7.f},
        "close restores the interrupted fine write when the hardware recalculates its master");

    gain=WasapiCaptureGain::acquire(&endpoint);
    volume.fail_read_after_channel_write=true;
    check(gain&&!gain->step_fine_gain_db(1,.5),"a second interrupted fine trial loses control");
    volume.invalid_read=volume.fail_read_after_channel_write=false;
    volume.master=8.f;
    volume.channels[1]=8.f;
    const auto writes=volume.writes;
    gain->close();
    check(volume.writes==writes&&volume.master==8.f&&volume.channels==std::array{7.5f,8.f},
        "close preserves an unrelated channel edit after an interrupted fine write");
}

void check_interrupted_master_capture_gain() {
    using datapump::audio::detail::WasapiCaptureGain;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    volume=Volume{};
    volume.master=10.f;
    volume.channels={10.f,7.f};
    auto gain=WasapiCaptureGain::acquire(&endpoint);
    volume.fail_read_after_write=true;
    check(gain&&!gain->set_gain_db(8.)&&volume.master==8.f&&volume.channels==std::array{8.f,5.f},
        "a lost readback interrupts a balance-preserving master adjustment");
    volume.invalid_read=volume.fail_read_after_write=false;
    gain->close();
    check(volume.master==10.f&&volume.channels==std::array{10.f,7.f},
        "close restores both gains after an interrupted balance-preserving master write");
}

void check_capture_acquisition_limit() {
    using datapump::audio::detail::WasapiCaptureGain;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    volume=Volume{};
    volume.master=0.f;
    volume.channels={0.f,0.f};
    volume.increment=2.5f;
    auto gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain&&gain->raise_acquisition_gain_db(12.,12.)==10.&&volume.channels==std::array{10.f,10.f},
        "acquisition selects the available input step below its hard headroom limit");
    gain->close();
    check(volume.master==0.f&&volume.channels==std::array{0.f,0.f},
        "close restores gain after capped acquisition");
}

void check_coarse_capture_overload() {
    using datapump::audio::detail::WasapiCaptureGain;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    volume=Volume{};
    volume.maximum=16.f;
    volume.increment=8.f;
    volume.master=8.f;
    volume.channels={8.f,8.f};
    auto gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain&&gain->set_gain_db(5.)==8.&&gain->step_fine_gain_db(-1,.75)==8.&&volume.writes==0,
        "ordinary and fine gain hold at the coarse hardware step");
    check(gain->reduce_overload_db(5.)==0.&&volume.master==0.f&&volume.channels==std::array{0.f,0.f},
        "clipping protection can use the next lower coarse hardware step on both channels");
    gain->close();
    check(volume.master==8.f&&volume.channels==std::array{8.f,8.f},
        "close restores the original coarse setting");
}

void check_capture_mixer_takeover_during_write() {
    using datapump::audio::detail::WasapiCaptureGain;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    volume=Volume{};
    volume.master=10.f;
    volume.channels={10.f,7.f};
    auto gain=WasapiCaptureGain::acquire(&endpoint);
    volume.external_right_after_master=6.f;
    check(gain&&!gain->set_gain_db(8.)&&!gain->gain_db()&&volume.writes==1&&
        volume.channel_writes==0&&volume.channels==std::array{8.f,6.f},
        "An external channel change during a master write stops automatic alignment");
    gain->close();
    check(volume.writes==1&&volume.master==8.f&&volume.channels==std::array{8.f,6.f},
        "Close preserves a mixer edit that interrupted a master write");

    volume=Volume{};
    volume.master=7.f;
    volume.channels={7.f,7.f};
    gain=WasapiCaptureGain::acquire(&endpoint);
    volume.external_master_after_channel=8.f;
    check(gain&&!gain->step_fine_gain_db(1,.5)&&!gain->gain_db()&&volume.channel_writes==1&&
        volume.master==8.f&&volume.channels==std::array{7.5f,7.f},
        "An external master change during a channel write stops paired refinement");
    gain->close();
    check(volume.writes==1&&volume.master==8.f&&volume.channels==std::array{7.5f,7.f},
        "Close preserves the changed master after an interrupted channel write");
}

void check_nominal_dense_capture_step() {
    using datapump::audio::detail::WasapiCaptureGain;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    volume=Volume{};
    volume.minimum=-4.f;
    volume.maximum=0.f;
    volume.increment=.4f;
    volume.master=-2.4f;
    volume.channels={-2.4f,-2.4f};
    auto gain=WasapiCaptureGain::acquire(&endpoint);
    check(gain&&gain->step_fine_gain_db(1,.40)==-2.&&volume.channels==std::array{-2.f,-2.f},
        "A nominal .40 dB Windows hardware step fits the dense DATA cap");
    const auto restored=gain->step_fine_gain_db(-1,.40);
    check(restored&&std::abs(*restored+2.4)<1e-6&&volume.channels==std::array{-2.4f,-2.4f},
        "The nominal .40 dB Windows hardware step is reversible at the dense DATA cap");
    gain->close();
}

void check_fast_capture_startup() {
    using datapump::audio::detail::WasapiCaptureGain;
    using datapump::fast::detail::CaptureGainFeedback;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    constexpr std::array<float,8> quiet{1.f,1.f,1.f,-1.f,1.f,-1.f,-1.f,-1.f};
    std::array<float,4800> pcm{};
    for(const auto original:{std::array{-34.f,-18.f},std::array{20.f,8.f}}) {
        volume=Volume{};
        volume.master=std::max(original[0],original[1]);
        volume.channels=original;
        auto gain=WasapiCaptureGain::acquire(&endpoint);
        CaptureGainFeedback feedback(gain,48000,false,.75,-54.,.15);
        const auto feed_quiet=[&] {
            // -70 dBFS at unity with the actual captured channel's gain.
            const auto level=static_cast<float>(std::pow(10.,(-70.+volume.channels[0])/20.));
            for(std::size_t i=0;i<pcm.size();++i)pcm[i]=level*quiet[i%quiet.size()];
            feedback.record_input(pcm);
            feedback.record_queued(pcm.size());
            feedback.record_receiver(pcm.size(),{},{});
            return feedback.check();
        };
        check(feedback.check()==original[0]&&volume.writes==0,"Fast waits for Windows startup PCM before writing gain");
        check(feed_quiet()==20.&&volume.channels==std::array{20.f,20.f}&&
            feedback.startup_status()=="Started at maximum capture volume",
            "Fast startup links a split Windows mixer even when its capture channel is already at maximum");
        for(int i=0;i<20;++i)feed_quiet();
        check(volume.channels==std::array{16.f,16.f}&&feedback.startup_status()=="Lowered idle gain",
            "Fast applies the same Windows idle trim after low and high starting gain");
        gain->close();
        check(volume.channels==original&&volume.master==std::max(original[0],original[1]),
            "Windows restores the independent input levels after Fast startup and trim");
    }

    volume=Volume{};
    volume.maximum=16.f;
    volume.increment=8.f;
    volume.master=8.f;
    volume.channels={8.f,8.f};
    auto gain=WasapiCaptureGain::acquire(&endpoint);
    CaptureGainFeedback feedback(gain,48000,false);
    pcm.fill(.01F);
    std::fill_n(pcm.begin(),12,1.F);
    feedback.record_input(pcm);
    check(feedback.check()==0.&&volume.channels==std::array{0.f,0.f},
        "Moderate capture clipping takes the available Windows reduction without waiting for severe clipping");
    gain->close();
    check(volume.channels==std::array{8.f,8.f},"Windows restores the coarse setting after Fast clipping protection");
}

void check_fast_capture_refinement() {
    using datapump::audio::detail::WasapiCaptureGain;
    using namespace datapump::fast;
    const datapump::audio::detail::wasapi::ComApartment capture_apartment;
    constexpr std::uint32_t rate=48000;
    constexpr std::uint64_t deadline=4*rate;
    std::array<float,4800> pcm{};
    for(const auto step:{.375f,.5f}) {
        volume=Volume{};
        volume.increment=step;
        volume.master=8.f;
        volume.channels={8.f,8.f};
        auto gain=WasapiCaptureGain::acquire(&endpoint);
        detail::CaptureGainFeedback feedback(gain,rate,true,.40,{},.60,true);
        std::uint64_t processed=0;
        const auto feed=[&](bool data,double evm,float recorded_gain) {
            const auto level=static_cast<float>(.08*std::pow(10.,(recorded_gain-8.)/20.));
            for(std::size_t i=0;i<pcm.size();++i)pcm[i]=i%2?level:-level;
            ModemProgress progress;
            const ReceivedSignalRange support{processed,processed+pcm.size()};
            if(data) {
                progress.acquired=true;
                progress.data_gain=DataGainEvidence{support,evm};
            } else progress.preamble_gain=PreambleGainEvidence{support,deadline,evm};
            feedback.record_input(pcm);
            feedback.record_queued(pcm.size());
            feedback.record_receiver(pcm.size(),progress,{},pcm);
            processed=support.past_last;
            return feedback.check();
        };
        for(int i=0;i<3;++i)feed(false,.030,8.f);
        const auto preamble=8.f+step;
        check(volume.channels==std::array{preamble,preamble}&&volume.writes==2&&volume.channel_writes==2,
            "Verified Fast preamble takes an adjacent Windows hardware step on both channels");
        for(int i=0;i<6;++i)feed(false,.10,8.f);
        check(volume.channels==std::array{preamble,preamble}&&feedback.preamble_trial_status().empty(),
            "Windows PCM buffered before the hardware gain write does not decide the preamble trial");
        for(int i=0;i<3;++i)feed(false,.020,preamble);
        check(volume.channels==std::array{preamble,preamble}&&
            feedback.preamble_trial_status()=="Gain step reduced symbol error",
            "Settled Fast preamble evidence accepts the Windows paired refinement");

        for(int i=0;i<3;++i)feed(true,.020,preamble);
        if(step>.40f) {
            check(volume.channels==std::array{preamble,preamble}&&volume.writes==2&&
                feedback.trial_status()=="Gain held at hardware limit",
                "Dense Fast DATA applies the smaller hardware step cap on Windows");
        } else {
            const auto trial=preamble+step;
            check(volume.channels==std::array{trial,trial},"Verified Fast DATA takes an admissible Windows gain step");
            for(int i=0;i<6;++i)feed(true,.010,preamble);
            check(volume.channels==std::array{trial,trial}&&feedback.trial_status().empty(),
                "Buffered Windows DATA cannot make a gain trial look better");
            for(int i=0;i<3;++i)feed(true,.035,trial);
            check(volume.channels==std::array{preamble,preamble}&&volume.writes==volume.channel_writes&&
                feedback.trial_status()=="Previous gain restored (no clear symbol-error improvement)",
                "Fresh Fast DATA evidence rolls back the Windows trial on both channels");
        }
        gain->close();
        check(volume.channels==std::array{8.f,8.f}&&volume.master==8.f,
            "Windows restores capture gain when the Fast refinement lease closes");
    }
}

int main() {
    try {
        check_pcm_and_clock();
        check_capture_gain();
        check_fine_capture_gain();
        check_maximum_capture_gain();
        check_interrupted_fine_capture_gain();
        check_interrupted_master_capture_gain();
        check_capture_acquisition_limit();
        check_coarse_capture_overload();
        check_capture_mixer_takeover_during_write();
        check_nominal_dense_capture_step();
        check_fast_capture_startup();
        check_fast_capture_refinement();
        std::puts("Windows WASAPI format, clock and gain contracts passed");
        return 0;
    } catch(const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());return 1;
    }
}
