#pragma once

#include "audio_rates.hpp"
#include "wasapi_timing.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmreg.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <stop_token>
#include <thread>

namespace datapump::audio::detail {
namespace wasapi {
using Clock=std::chrono::steady_clock;
using PreciseSystemTime=VOID (WINAPI*)(LPFILETIME);
inline PreciseSystemTime precise_system_time() noexcept {
    static const auto function=reinterpret_cast<PreciseSystemTime>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"GetSystemTimePreciseAsFileTime"));
    return function;
}

struct QpcUtcAnchor {
    std::uint64_t wall;
    std::int64_t before,after,frequency;
    std::optional<FrameTimestamp> timestamp(long double frame,std::uint64_t observation,double slew) const {
        return qpc_frame_timestamp(frame,wall,before,after,frequency,observation,slew);
    }
};

inline std::optional<QpcUtcAnchor> qpc_utc_anchor() noexcept {
    const auto precise=precise_system_time();
    if(!precise)return {};
    static const auto frequency=[] {
        LARGE_INTEGER value{};
        return QueryPerformanceFrequency(&value)?value.QuadPart:0;
    }();
    if(frequency<=0)return {};
    LARGE_INTEGER before{},after{};
    FILETIME wall{};
    if(!QueryPerformanceCounter(&before))return {};
    precise(&wall);
    if(!QueryPerformanceCounter(&after))return {};
    return QpcUtcAnchor{(static_cast<std::uint64_t>(wall.dwHighDateTime)<<32)|wall.dwLowDateTime,
        before.QuadPart,after.QuadPart,frequency};
}

constexpr std::size_t capture_gain_buffer_frames(std::size_t packet_frames) noexcept {
    // Two event-driven endpoint buffers and one packet copied before delivery.
    return 3*packet_frames;
}

inline void check_cancel(std::stop_token stop) {
    if(stop.stop_requested())throw Error("audio operation cancelled");
}
inline void check(HRESULT result,const char* action) {
    if(SUCCEEDED(result))return;
    std::ostringstream message;
    message << action;
    if(result==AUDCLNT_E_DEVICE_IN_USE)message << " (system default device is busy)";
    if(result==AUDCLNT_E_EXCLUSIVE_MODE_NOT_ALLOWED)message << " (exclusive access is disabled for this endpoint)";
    if(result==AUDCLNT_E_DEVICE_INVALIDATED)message << " (audio endpoint changed or disconnected)";
    message << " (WASAPI 0x" << std::hex << static_cast<std::uint32_t>(result) << ')';
    throw Error(message.str());
}

struct ComApartment {
    ComApartment() {
        const auto result=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        if(result==RPC_E_CHANGED_MODE)return; // The caller already owns a COM apartment.
        check(result,"cannot initialize Windows audio COM");
        initialized=true;
    }
    ~ComApartment(){if(initialized)CoUninitialize();}
    ComApartment(const ComApartment&)=delete;
    ComApartment& operator=(const ComApartment&)=delete;
private:
    bool initialized=false;
};
struct Release {
    template<class T> void operator()(T* value) const noexcept {value->Release();}
};
template<class T> using ComPtr=std::unique_ptr<T,Release>;
struct CloseEvent {
    void operator()(void* event) const noexcept {CloseHandle(event);}
};

struct PcmFormat {
    WAVEFORMATEXTENSIBLE value{};
    bool floating=false;
    unsigned bytes() const {return value.Format.wBitsPerSample/8;}
};

inline PcmFormat pcm_format(std::uint32_t rate,unsigned channels,WORD bits,WORD valid,bool floating,bool extended) {
    constexpr GUID pcm{WAVE_FORMAT_PCM,0,0x0010,{0x80,0x00,0x00,0xaa,0x00,0x38,0x9b,0x71}};
    constexpr GUID ieee_float{WAVE_FORMAT_IEEE_FLOAT,0,0x0010,{0x80,0x00,0x00,0xaa,0x00,0x38,0x9b,0x71}};
    PcmFormat result;
    result.floating=floating;
    auto& format=result.value.Format;
    format.wFormatTag=extended?WAVE_FORMAT_EXTENSIBLE:floating?WAVE_FORMAT_IEEE_FLOAT:WAVE_FORMAT_PCM;
    format.nChannels=static_cast<WORD>(channels);
    format.nSamplesPerSec=rate;
    format.nBlockAlign=static_cast<WORD>(channels*(bits/8));
    format.nAvgBytesPerSec=format.nBlockAlign*rate;
    format.wBitsPerSample=bits;
    format.cbSize=extended?22:0;
    result.value.Samples.wValidBitsPerSample=valid;
    result.value.dwChannelMask=channels==1?SPEAKER_FRONT_CENTER:SPEAKER_FRONT_LEFT|SPEAKER_FRONT_RIGHT;
    result.value.SubFormat=floating?ieee_float:pcm;
    return result;
}

inline float unpack(const BYTE* sample,const PcmFormat& format) noexcept {
    if(format.floating) {
        float value=0;
        std::memcpy(&value,sample,sizeof(value));
        return value;
    }
    const auto bytes=format.bytes();
    std::uint32_t word=0;
    for(unsigned byte=0;byte<bytes;++byte)word|=std::uint32_t(sample[byte])<<(8*byte);
    const auto magnitude=std::uint64_t{1}<<(8*bytes-1);
    const auto signed_word=static_cast<std::int64_t>(word)-(word&magnitude?2*static_cast<std::int64_t>(magnitude):0);
    return static_cast<float>(static_cast<double>(signed_word)/static_cast<double>(magnitude));
}

inline void pack(BYTE* destination,std::span<const std::int16_t> source,const PcmFormat& format) noexcept {
    const auto bytes=format.bytes();
    if(bytes==2) {
        std::memcpy(destination,source.data(),source.size_bytes());
        return;
    }
    for(const auto sample:source) {
        if(format.floating) {
            const float value=sample/32768.F;
            std::memcpy(destination,&value,sizeof(value));
        } else {
            // The existing mixer produced full-scale S16. Extend its codes
            // exactly, including the negative endpoint, to the wider PCM.
            const auto word=std::uint32_t(static_cast<std::uint16_t>(sample))<<(8*(bytes-2));
            for(unsigned byte=0;byte<bytes;++byte)destination[byte]=static_cast<BYTE>(word>>(8*byte));
        }
        destination+=bytes;
    }
}

inline bool invalid_period(HRESULT value) noexcept {
    return value==AUDCLNT_E_INVALID_DEVICE_PERIOD||value==AUDCLNT_E_BUFFER_SIZE_ERROR||
        value==AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED;
}
inline long double playback_frames(UINT64 position,UINT64 frequency,std::uint32_t rate) noexcept {
    return static_cast<long double>(position)*rate/frequency;
}
inline bool render_underrun(UINT64 position,UINT64 frequency,std::uint32_t rate,UINT64 submitted) noexcept {
    return playback_frames(position,frequency,rate)>static_cast<long double>(submitted)+1;
}
inline bool render_complete(UINT64 position,UINT64 frequency,std::uint32_t rate,UINT64 submitted) noexcept {
    return playback_frames(position,frequency,rate)+1>=static_cast<long double>(submitted);
}
} // namespace wasapi

class WasapiExclusiveStream {
    using Clock=wasapi::Clock;
    wasapi::ComApartment apartment_;
    std::unique_ptr<void,wasapi::CloseEvent> event_;
    wasapi::ComPtr<IMMDevice> endpoint_;
    wasapi::ComPtr<IAudioClient> client_;
    wasapi::ComPtr<IAudioCaptureClient> capture_;
    wasapi::ComPtr<IAudioRenderClient> render_;
    wasapi::ComPtr<IAudioClock> clock_;
    wasapi::PcmFormat format_;
    std::optional<UINT64> next_capture_position_;
    bool started_=false,primed_=false,captured_=false,render_ready_=false;
    UINT64 clock_frequency_=0,rendered_frames_=0,last_playback_position_=0;

    void activate() {
        client_.reset();
        void* value=nullptr;
        wasapi::check(endpoint_->Activate(__uuidof(IAudioClient),CLSCTX_INPROC_SERVER,nullptr,&value),
            "cannot activate the Windows default audio endpoint");
        client_.reset(static_cast<IAudioClient*>(value));
    }

    HRESULT initialize(const wasapi::PcmFormat& format,REFERENCE_TIME duration,
        const Clock::time_point handoff_deadline,std::stop_token stop) {
        bool realigned=false;
        for(;;) {
            wasapi::check_cancel(stop);
            const auto result=client_->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE,AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
                duration,duration,&format.value.Format,nullptr);
            wasapi::check_cancel(stop);
            if(result==AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED&&!realigned) {
                UINT32 aligned=0;
                wasapi::check(client_->GetBufferSize(&aligned),"cannot query the aligned Windows audio buffer");
                if(!aligned)throw Error("Windows exclusive audio negotiated an empty buffer");
                const auto rate=format.value.Format.nSamplesPerSec;
                duration=static_cast<REFERENCE_TIME>((std::uint64_t(aligned)*10000000+rate/2)/rate);
                realigned=true;
            } else if(result==AUDCLNT_E_DEVICE_IN_USE&&Clock::now()<handoff_deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            } else {
                return result;
            }
            // A failed Initialize leaves this client unsuitable for another request.
            activate();
        }
    }

    void negotiate(bool recording,std::uint32_t logical,std::uint32_t minimum,std::uint32_t maximum,std::stop_token stop,
        bool right_input) {
        const auto rates=rate_candidates(logical,minimum,maximum);
        const auto channel_order=recording&&!right_input?std::array{1u,2u}:std::array{2u,1u};
        struct Layout {WORD bits,valid;bool floating,extended;};
        constexpr std::array<Layout,7> layouts{{
            {16,16,false,false},{16,16,false,true},{24,24,false,true},{32,24,false,true},
            {32,32,false,true},{32,32,true,true},{32,32,true,false}}};
        REFERENCE_TIME default_period=0,minimum_period=0;
        wasapi::check(client_->GetDevicePeriod(&default_period,&minimum_period),"cannot query the Windows audio device period");
        if(default_period<=0||minimum_period<=0)throw Error("Windows exclusive audio returned an invalid device period");
        constexpr REFERENCE_TIME preferred_period=500000; // 50 ms
        const std::array periods{std::max(minimum_period,preferred_period),std::max(minimum_period,default_period),minimum_period};
        const auto handoff_deadline=Clock::now()+std::chrono::seconds(4);
        std::optional<HRESULT> rejected_period;
        for(const auto rate:rates)for(const auto count:channel_order)for(const auto layout:layouts) {
            wasapi::check_cancel(stop);
            const auto format=wasapi::pcm_format(rate,count,layout.bits,layout.valid,layout.floating,layout.extended);
            const auto support=client_->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,&format.value.Format,nullptr);
            if(support==AUDCLNT_E_UNSUPPORTED_FORMAT||support==S_FALSE)continue;
            wasapi::check(support,"cannot negotiate a Windows exclusive audio format");
            HRESULT result=AUDCLNT_E_INVALID_DEVICE_PERIOD;
            for(auto period=periods.begin();period!=periods.end();++period) {
                if(std::find(periods.begin(),period,*period)!=period)continue;
                result=initialize(format,*period,handoff_deadline,stop);
                if(!wasapi::invalid_period(result))break;
                rejected_period=result;
                activate();
            }
            if(result==AUDCLNT_E_UNSUPPORTED_FORMAT) {activate();continue;}
            if(wasapi::invalid_period(result))continue;
            wasapi::check(result,"cannot open the Windows default device in exclusive mode");
            UINT32 count_frames=0;
            wasapi::check(client_->GetBufferSize(&count_frames),"cannot query the Windows exclusive audio buffer");
            if(!count_frames||count_frames>rate/2)throw Error("Windows exclusive audio negotiated an invalid buffer size");
            frames=count_frames;
            channels=count;
            hardware_rate=rate;
            format_=format;
            return;
        }
        if(rejected_period)wasapi::check(*rejected_period,"Windows default device rejected the exclusive audio periods");
        throw Error("Windows default device has no supported mono or stereo exclusive PCM format");
    }

    std::optional<UINT64> playback_position(UINT64* qpc=nullptr) {
        for(unsigned attempt=0;attempt<3;++attempt) {
            UINT64 position=0;
            const auto result=clock_->GetPosition(&position,qpc);
            wasapi::check(result,"cannot read the Windows exclusive playback position");
            // S_FALSE reports an imprecise snapshot. It cannot prove that
            // playback reached a boundary or stayed within the queued PCM.
            if(result!=S_OK)continue;
            if(position<last_playback_position_)throw Error("Windows exclusive playback position moved backwards");
            last_playback_position_=position;
            return position;
        }
        return {};
    }

    void wait(Clock::time_point deadline,std::stop_token stop) const {
        for(;;) {
            wasapi::check_cancel(stop);
            if(Clock::now()>=deadline)throw Error("Windows exclusive audio buffer timed out");
            const auto result=WaitForSingleObject(event_.get(),20);
            wasapi::check_cancel(stop);
            if(result==WAIT_OBJECT_0)return;
            if(result!=WAIT_TIMEOUT)throw Error("Windows exclusive audio event wait failed");
        }
    }

public:
    std::uint32_t hardware_rate=0;
    unsigned channels=0;
    unsigned capture_channel=0;
    std::size_t frames=0;

    WasapiExclusiveStream(bool recording,std::uint32_t logical_rate,std::uint32_t minimum_rate,
        std::uint32_t maximum_rate,std::stop_token stop,bool right_input=false) {
        wasapi::check_cancel(stop);
        void* object=nullptr;
        wasapi::check(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,
            __uuidof(IMMDeviceEnumerator),&object),"cannot enumerate Windows audio endpoints");
        wasapi::ComPtr<IMMDeviceEnumerator> enumerator(static_cast<IMMDeviceEnumerator*>(object));
        IMMDevice* endpoint=nullptr;
        wasapi::check(enumerator->GetDefaultAudioEndpoint(recording?eCapture:eRender,eConsole,&endpoint),
            recording?"cannot find the Windows system default audio input":"cannot find the Windows system default audio output");
        endpoint_.reset(endpoint);
        wasapi::check_cancel(stop);
        activate();
        negotiate(recording,logical_rate,minimum_rate,maximum_rate,stop,right_input);
        capture_channel=recording&&right_input&&channels>1?1u:0u;

        event_.reset(CreateEventW(nullptr,FALSE,FALSE,nullptr));
        if(!event_)throw Error("cannot create the Windows exclusive audio event");
        wasapi::check(client_->SetEventHandle(event_.get()),"cannot register the Windows exclusive audio event");
        object=nullptr;
        if(recording) {
            wasapi::check(client_->GetService(__uuidof(IAudioCaptureClient),&object),"cannot access Windows exclusive capture");
            capture_.reset(static_cast<IAudioCaptureClient*>(object));
        } else {
            wasapi::check(client_->GetService(__uuidof(IAudioRenderClient),&object),"cannot access Windows exclusive playback");
            render_.reset(static_cast<IAudioRenderClient*>(object));
            object=nullptr;
            wasapi::check(client_->GetService(__uuidof(IAudioClock),&object),"cannot access Windows exclusive playback clock");
            clock_.reset(static_cast<IAudioClock*>(object));
            wasapi::check(clock_->GetFrequency(&clock_frequency_),"cannot query Windows exclusive playback clock frequency");
            if(!clock_frequency_)throw Error("Windows exclusive playback clock has no usable frequency");
        }
        wasapi::check_cancel(stop);
    }

    ~WasapiExclusiveStream(){if(started_)client_->Stop();}
    IMMDevice* endpoint() const {return endpoint_.get();}

    void start() {
        if(render_&&!primed_)throw Error("Windows exclusive playback was not primed");
        wasapi::check(client_->Start(),"cannot start Windows exclusive audio");
        started_=true;
    }

    void reset_render() {
        wasapi::check(client_->Stop(),"cannot stop Windows exclusive playback preparation");
        started_=false;
        wasapi::check(client_->Reset(),"cannot reset Windows exclusive playback position");
        if(!ResetEvent(event_.get()))throw Error("cannot reset the Windows exclusive playback event");
        rendered_frames_=last_playback_position_=0;
        primed_=render_ready_=false;
    }

    void wait_render(std::stop_token stop) {
        if(started_&&!render_ready_) {
            wait(Clock::now()+std::chrono::seconds(3),stop);
            render_ready_=true;
        }
    }

    std::uint64_t rendered_frames() const noexcept { return rendered_frames_; }

    double render_timing_allowance() const {
        REFERENCE_TIME latency=0;
        wasapi::check(client_->GetStreamLatency(&latency),"cannot query the Windows exclusive playback latency");
        if(latency<0)throw Error("invalid Windows exclusive playback latency");
        // IAudioClock dates the sample playing now. Retain the larger of
        // one complete period and the provider's maximum stream latency as
        // an allowance for endpoint timing. Neither is a phase correction.
        return std::max(static_cast<double>(frames)/hardware_rate,
            static_cast<double>(latency)/wasapi::ticks_per_second);
    }

    std::optional<FrameTimestamp> render_timestamp(double system_clock_slew) {
        const auto anchor=wasapi::qpc_utc_anchor();
        if(!anchor)return {};
        UINT64 qpc=0;
        const auto position=playback_position(&qpc);
        // The initial zero can mean the DAC has not started playing yet.
        if(!position||!*position)return {};
        return anchor->timestamp(wasapi::playback_frames(*position,clock_frequency_,hardware_rate),
            qpc,system_clock_slew);
    }

    struct Packet {
        std::size_t frames;
        bool discontinuity;
        std::optional<FrameTimestamp> timestamp;
    };
    Packet capture(std::span<float> mono,std::stop_token stop,bool timestamp_requested=false,
        double system_clock_slew=.001) {
        if(!started_||!capture_||mono.size()<frames)throw Error("invalid Windows exclusive capture buffer");
        const auto deadline=Clock::now()+std::chrono::seconds(3);
        for(;;) {
            wasapi::check_cancel(stop);
            BYTE* data=nullptr;
            UINT32 count=0;
            DWORD flags=0;
            UINT64 position=0,qpc_position=0;
            const auto anchor=timestamp_requested?wasapi::qpc_utc_anchor():std::nullopt;
            const auto result=capture_->GetBuffer(&data,&count,&flags,&position,
                anchor?&qpc_position:nullptr);
            if(result==AUDCLNT_S_BUFFER_EMPTY||result==AUDCLNT_E_BUFFER_ERROR) {wait(deadline,stop);continue;}
            wasapi::check(result,"cannot read Windows exclusive audio input");
            if(!count) {wait(deadline,stop);continue;}
            if(count>frames||(!(flags&AUDCLNT_BUFFERFLAGS_SILENT)&&!data)) {
                capture_->ReleaseBuffer(count);
                throw Error("Windows exclusive capture returned an invalid packet");
            }
            const bool position_valid=!(flags&AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR);
            const bool qpc_valid=anchor&&position_valid&&position<=UINT64_MAX-count;
            const bool gap=captured_&&((flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)||
                (position_valid&&next_capture_position_&&*next_capture_position_!=position));
            if(flags&AUDCLNT_BUFFERFLAGS_SILENT)std::fill_n(mono.begin(),count,0.F);
            else {
                const auto stride=format_.value.Format.nBlockAlign;
                const auto offset=capture_channel*(stride/channels);
                for(std::size_t i=0;i<count;++i)mono[i]=wasapi::unpack(data+i*stride+offset,format_);
            }
            wasapi::check(capture_->ReleaseBuffer(count),"cannot release a Windows exclusive capture packet");
            if(format_.floating&&!std::all_of(mono.begin(),mono.begin()+count,[](float value){return std::isfinite(value);}))
                throw Error("Windows exclusive capture returned nonfinite PCM");
            captured_=true;
            if(position_valid&&position<=UINT64_MAX-count)next_capture_position_=position+count;
            else next_capture_position_.reset();
            wasapi::check_cancel(stop);
            return {count,gap,qpc_valid?anchor->timestamp(static_cast<long double>(position),
                qpc_position,system_clock_slew):std::nullopt};
        }
    }

    void render(std::span<const std::int16_t> interleaved,std::stop_token stop) {
        if(!render_||interleaved.size()!=frames*channels||(!started_&&primed_))
            throw Error("invalid Windows exclusive playback packet");
        wasapi::check_cancel(stop);
        if(frames>UINT64_MAX-rendered_frames_)throw Error("Windows exclusive playback position overflow");
        if(started_) {
            wait_render(stop);
            const auto position=playback_position();
            if(!position)throw Error("cannot verify Windows exclusive playback continuity");
            if(wasapi::render_underrun(*position,clock_frequency_,hardware_rate,rendered_frames_))
                throw Error("Windows exclusive audio playback underrun");
        }
        BYTE* data=nullptr;
        wasapi::check(render_->GetBuffer(static_cast<UINT32>(frames),&data),"cannot obtain a Windows exclusive playback packet");
        if(!data) {
            render_->ReleaseBuffer(static_cast<UINT32>(frames),AUDCLNT_BUFFERFLAGS_SILENT);
            throw Error("Windows exclusive playback returned an empty packet");
        }
        wasapi::pack(data,interleaved,format_);
        wasapi::check(render_->ReleaseBuffer(static_cast<UINT32>(frames),0),"cannot queue Windows exclusive audio playback");
        rendered_frames_+=frames;
        primed_=true;
        render_ready_=false;
    }

    void drain(std::stop_token stop) {
        if(!started_||!render_)return;
        // An event can mean that the other buffer is available before the
        // final packet finishes. The device clock identifies the submitted tail.
        const auto deadline=Clock::now()+std::chrono::seconds(3);
        for(;;) {
            wasapi::check_cancel(stop);
            const auto position=playback_position();
            if(position&&wasapi::render_complete(*position,clock_frequency_,hardware_rate,rendered_frames_))break;
            if(Clock::now()>=deadline)throw Error("Windows exclusive playback tail did not drain");
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        // The rendering position can name the sample currently playing.
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        wasapi::check_cancel(stop);
        wasapi::check(client_->Stop(),"cannot stop drained Windows exclusive playback");
        started_=false;
    }
};
} // namespace datapump::audio::detail
