#include "wasapi_exclusive.hpp"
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

void check(bool ok,const char* what) {if(!ok)throw std::runtime_error(what);}
constexpr wchar_t endpoint_id[]=L"captured input endpoint";
struct Volume final:IAudioEndpointVolume {
    int writes=0;
    float master=10.15f;
    std::array<float,2> channels{10.15f,7.25f};
    float increment=.5f;
    bool hardware=true,muted=false,invalid_read=false, fail_read_after_write=false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void**) override{return E_NOINTERFACE;}
    ULONG STDMETHODCALLTYPE AddRef() override{return 2;}
    ULONG STDMETHODCALLTYPE Release() override{return 1;}
    HRESULT STDMETHODCALLTYPE RegisterControlChangeNotify(IAudioEndpointVolumeCallback*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE UnregisterControlChangeNotify(IAudioEndpointVolumeCallback*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetChannelCount(UINT* n) override{*n=2;return S_OK;}
    HRESULT STDMETHODCALLTYPE SetMasterVolumeLevel(float level,LPCGUID) override{
        if(level<-40.f||level>20.f)return E_INVALIDARG;
        ++writes;master=level;channels.fill(level);
        invalid_read=fail_read_after_write;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetMasterVolumeLevelScalar(float,LPCGUID) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetMasterVolumeLevel(float* level) override{if(invalid_read)return E_FAIL;*level=master;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetMasterVolumeLevelScalar(float*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE SetChannelVolumeLevel(UINT n,float level,LPCGUID) override{
        channels.at(n)=level;master=std::max(channels[0],channels[1]);++writes;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetChannelVolumeLevelScalar(UINT,float,LPCGUID) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetChannelVolumeLevel(UINT n,float* level) override{*level=channels.at(n);return S_OK;}
    HRESULT STDMETHODCALLTYPE GetChannelVolumeLevelScalar(UINT,float*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE SetMute(BOOL,LPCGUID) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetMute(BOOL* out) override{*out=muted;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetVolumeStepInfo(UINT*,UINT*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE VolumeStepUp(LPCGUID) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE VolumeStepDown(LPCGUID) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD* out) override{
        *out=hardware?ENDPOINT_HARDWARE_SUPPORT_VOLUME:0;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetVolumeRange(float* minimum,float* maximum,float* step) override{
        *minimum=-40.f;*maximum=20.f;*step=increment;return S_OK;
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
        check(gain->set_gain_db(8.31)==8.5&&volume.master==8.5f,"target dB is snapped before write");
        check(gain->set_gain_db(-100.)==-40.&&volume.master==-40.f,"target clamps to attainable gain");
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
    volume.fail_read_after_write=true;
    check(!gain->set_gain_db(7.),"temporarily lost read-back suspends software control");
    volume.invalid_read=volume.fail_read_after_write=false;
    gain->close();
    check(volume.master==8.f&&volume.channels==std::array{8.f,7.1f},"exact pending gain safely restores");
}

int main() {
    try {
        check_pcm_and_clock();
        check_capture_gain();
        std::puts("Windows WASAPI format, clock and gain contracts passed");
        return 0;
    } catch(const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());return 1;
    }
}
