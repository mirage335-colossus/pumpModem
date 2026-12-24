#include "datapump/legacy/session.hpp"
#include "datapump/legacy/clock_pair.hpp"
#include "datapump/legacy/receive_calibration.hpp"
#include <complex>
#include <numbers>
#include "datapump/audio.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>
#include <stdexcept>
using namespace std::chrono_literals;
namespace fixture {
std::atomic<int> inputs=0,outputs=0;
std::atomic<bool> overlap=false,fail_after_generation=false,narrow_output=false;
std::atomic<std::size_t> samples=0;
std::atomic<double> last_gain=1.0;
std::atomic<bool> last_exclusive=false;
std::atomic<bool> signal_gap=false;
std::atomic<bool> anchored_capture=false;
std::atomic<double> anchor_ppm=0;
std::chrono::steady_clock::time_point anchor_origin;
int anchor_index=0;
std::mutex pcm_mutex;
std::vector<float> pcm;
void clear_pcm(){std::lock_guard lock(pcm_mutex);pcm.clear();}
std::vector<float> recorded(){std::lock_guard lock(pcm_mutex);return pcm;}
}
namespace datapump::audio {
void capture(std::uint32_t rate,const std::string&,const CaptureCallback& consume,std::stop_token stop,StreamFormatCallback format) {
    ++fixture::inputs;if(fixture::outputs)fixture::overlap=true;
    if(format)format({rate,rate,3900,4096});
    std::vector<float> silence(400);
    while(!stop.stop_requested()) {if(!consume(silence))break;std::this_thread::sleep_for(1ms);}
    --fixture::inputs;
}
void playback(std::uint32_t rate,const std::string&,const PlaybackCallback& source,std::stop_token stop,StreamFormatCallback format,ChannelMode) {
    ++fixture::outputs;if(fixture::inputs)fixture::overlap=true;
    struct Close {~Close(){--fixture::outputs;}} close;
    if(format)format({rate,rate,fixture::narrow_output?25.:3900.,4096});
    std::vector<float> block(137);
    while(!stop.stop_requested()) {
        const auto n=source(block);if(!n)break;fixture::samples+=n;
        {std::lock_guard lock(fixture::pcm_mutex);for(std::size_t i=0;i<n;++i)fixture::pcm.push_back(block[i]);}
        std::this_thread::sleep_for(1ms);
    }
    if(fixture::fail_after_generation)throw std::runtime_error("fixture drain failure");
}
void capture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,std::stop_token stop,StreamFormatCallback format,Options options) {
    fixture::last_gain=options.transmit_gain;fixture::last_exclusive=options.exclusive;
    if(fixture::signal_gap.exchange(false)&&options.capture_discontinuity)options.capture_discontinuity();
    if(fixture::anchored_capture&&options.request_capture_timing&&options.capture_timing) {
        ++fixture::inputs;
        struct Close {~Close(){--fixture::inputs;}} close;
        if(format)format({rate,rate,3900,4096});
        fixture::anchor_origin=std::chrono::steady_clock::now()-1s;
        const auto wall=std::chrono::duration<long double>(
            (std::chrono::system_clock::now()-1s).time_since_epoch()).count();
        const std::size_t sizes[]={400,701,211,903,503};
        std::size_t count=0;
        for(int i=0;i<5&&!stop.stop_requested();++i) {
            fixture::anchor_index=i;
            TimePrediction stamp;stamp.quality=TimingQuality::estimated;
            stamp.utc_seconds=wall+double(count)/(rate*(1+fixture::anchor_ppm.load()*1e-6))+(i>=2?.020:0.);
            options.capture_timing(stamp);
            std::vector<float> block(sizes[i]);
            if(!consume(block))return;
            count+=sizes[i];
        }
        while(!stop.stop_requested())std::this_thread::sleep_for(1ms);
        return;
    }
    if(options.request_capture_timing&&options.capture_timing) {
        capture(rate,device,[&](std::span<const float> pcm) {
            // This callback's first sample was captured 175 ms ago. A logical
            // 400-frame block at 8 kHz ends 125 ms before the callback.
            TimePrediction stamp;
            stamp.quality=TimingQuality::estimated;
            stamp.utc_seconds=std::chrono::duration<long double>(
                std::chrono::system_clock::now().time_since_epoch()).count()-.175L;
            options.capture_timing(stamp);
            return consume(pcm);
        },stop,std::move(format));
    } else capture(rate,device,consume,stop,std::move(format));
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,std::stop_token stop,StreamFormatCallback format,ChannelMode channels,Options options) {
    fixture::last_gain=options.transmit_gain;fixture::last_exclusive=options.exclusive;
    playback(rate,device,source,stop,std::move(format),channels);
}
}
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
template<class F> void wait(F f) {
    const auto end=std::chrono::steady_clock::now()+8s;
    while(!f()){if(std::chrono::steady_clock::now()>end)throw std::runtime_error("Legacy session timeout");std::this_thread::sleep_for(1ms);}
}
std::string transcript(const datapump::legacy::Snapshot& snapshot) {
    std::string result;
    for(const auto& event:snapshot.events)if(event.transmitted)result+=event.text;
    return result;
}
std::string decode(datapump::legacy::Config config,std::span<const float> pcm) {
    std::string result;
    datapump::legacy::Receiver receiver(config,[&](std::string_view text){result+=text;});
    for(std::size_t at=0;at<pcm.size();at+=191)
        receiver.push(pcm.subspan(at,std::min<std::size_t>(191,pcm.size()-at)));
    return result;
}
void line_breaks(datapump::legacy::Mode mode) {
    using namespace datapump::legacy;
    const Config config{mode,1500};
    Session session;session.configure({config,"fixture",true});
    fixture::clear_pcm();
    const std::string first="one\n",second="two";
    const std::string first_wire=is_contestia(mode)?"\n\n\nONE\n\n":"\n\n\n"+first+'\n';
    const std::string second_wire=is_contestia(mode)?"\n\n\nTWO\n":"\n\n\n"+second+'\n';
    session.transmit_text(first);wait([&]{return !session.active();});
    auto state=session.poll();
    check(state.error.empty()&&state.sent_bytes==first.size(),"First send counted line breaks as draft bytes");
    check(transcript(state)==first_wire,"Session TX echo omitted or duplicated encoded line breaks");
    check(decode(config,fixture::recorded())==first_wire,"Three leading and one trailing LF were not transmitted on air");
    const auto previous_transmission=state.transmission;
    session.transmit_text(second);
    check(session.poll().sent_bytes==0,"Consecutive send retained previous committed draft bytes");
    wait([&]{return !session.active();});state=session.poll();
    check(state.error.empty()&&state.sent_bytes==second.size()&&state.transmission==previous_transmission+1,
          "Consecutive send completion did not count only its original draft");
    check(transcript(state)==first_wire+second_wire,"Consecutive TX echo lost line break separation");
    check(decode(config,fixture::recorded())==first_wire+second_wire,
          "Consecutive sampled transmissions did not preserve exact LF-separated text");

    Session cancelled;cancelled.configure({config,"fixture",true});
    // The largest supported draft must still fit once four LF bytes are encoded.
    const std::string maximum(text_byte_limit,'x');
    cancelled.transmit_text(maximum);
    wait([&]{return !cancelled.poll().events.empty()||!cancelled.active();});
    const auto prefix=cancelled.poll();
    check(prefix.active&&prefix.error.empty()&&!transcript(prefix).empty()&&transcript(prefix).front()=='\n',
          "Maximum draft failed before its real on-air leading line breaks");
    check(prefix.sent_bytes==0,"Generated line break prefix removed draft bytes before playback completion");
    cancelled.cancel();wait([&]{return !cancelled.active();});
    check(cancelled.poll().sent_bytes==0,"Cancelled prefix committed any original draft bytes");
    bool too_long=false;
    try{cancelled.transmit_text(std::string(text_byte_limit+1,'x'));}catch(const std::invalid_argument&){too_long=true;}
    check(too_long,"Session draft allowance increased with codec separator allowance");
}
void direct_ft_slots() {
    using namespace datapump::legacy;
    using namespace std::chrono;
    const auto base=system_clock::time_point{120s};
    const auto tick=steady_clock::time_point{20s};
    for(auto mode:{Mode::ft4,Mode::ft8}) {
        const auto period=mode==Mode::ft4?7500ms:15000ms;
        const auto start=base+period+(mode==Mode::ft4?452ms:500ms);
        const auto cutoff=start-FtSlot::radio_lead-FtSlot::capture_release;
        const auto target=FtSlot::next(mode,cutoff,tick);
        check(target.utc==start&&target.start==tick+(start-cutoff),"Wrong direct FT waveform start");
        const auto manual_cutoff=start-FtSlot::audio_lead-FtSlot::capture_release;
        check(FtSlot::next(mode,manual_cutoff,tick,FtParity::odd,FtSlot::audio_lead).utc==start&&
              FtSlot::next(mode,manual_cutoff+1ms,tick,FtParity::odd,FtSlot::audio_lead).utc==start+2*period,
              "Manual audio did not honor the requested parity at the handoff cutoff");
        check(FtSlot::next(mode,cutoff+1ms,tick).utc==start+period,"Too little time for capture release");
        check(target.clock_valid(cutoff+2s,tick+2s)&&!target.clock_valid(cutoff+3s,tick+2s)&&
              !target.clock_valid(cutoff+1s,tick+2s),"FT slot ignored a UTC step");
        check(FtSlot::period(mode)==period&&FtSlot::offset(mode)==(mode==Mode::ft4?452ms:500ms),
              "FT slot period or waveform offset changed");
        check(target.boundary(mode)==base+period&&FtSlot::parity(mode,target.boundary(mode))==FtParity::odd,
              "FT slot boundary or parity incorrect");
        const auto even=FtSlot::next(mode,cutoff,tick,FtParity::even);
        check(even.utc==start+period&&even.start==tick+(start+period-cutoff)&&
              FtSlot::parity(mode,even.boundary(mode))==FtParity::even,"Even reply did not skip odd slot");
        const auto odd=FtSlot::next(mode,cutoff,tick,FtParity::odd);
        check(odd.utc==start&&odd.start==target.start,"Matching parity skipped a usable slot");
        const auto missed=FtSlot::next(mode,cutoff+1ms,tick,FtParity::odd);
        check(missed.utc==start+2*period&&missed.start==tick+(start+2*period-cutoff-1ms),
              "Missed cutoff did not preserve requested parity");
        check(!even.clock_valid(cutoff+period+1s,tick+period)&&
              even.clock_valid(cutoff+period,tick+period),"Extended wait ignored UTC step");
        const auto before_epoch=system_clock::time_point{}-1ns;
        check(FtSlot::parity(mode,before_epoch)==FtParity::odd&&
              FtSlot::audio_start(mode,before_epoch)==system_clock::time_point{}+FtSlot::offset(mode),
              "Negative UTC slot floor incorrect");
        check(FtSlot::audio_start(mode,system_clock::time_point{}-period+FtSlot::offset(mode))==
              system_clock::time_point{}-period+FtSlot::offset(mode),"Negative UTC exact offset skipped");
        for(bool direct:{false,true})for(bool jumped:{false,true}) {
            const auto now=system_clock::now();
            const auto mono=steady_clock::now();
            Settings settings{{mode,1500},"fixture",true};
            settings.ft_slot=jumped?FtSlot::next(mode,now,mono-1s):FtSlot::next(mode,now-1min,mono-1min);
            unsigned ready=0,finished=0;
            if(direct) {
                settings.playback_ready=[&](std::stop_token){++ready;return true;};
                settings.playback_heartbeat=[]{return true;};
                settings.playback_finish=[&]{++finished;};
            }
            Session session;
            session.configure(settings);
            session.transmit_text("CQ AB3PI EM10");
            wait([&]{return !session.active();});
            const auto result=session.poll();
            check(!ready&&finished==(direct?1u:0u)&&!result.sent_bytes&&!result.generated_samples&&
                  result.error.find(jumped?"clock moved":"handoff missed")!=std::string::npos,
                  "Missed FT slot rolled over, keyed or committed a draft");
        }
    }
}
void playback_interlock() {
    using namespace datapump::legacy;
    enum Case {success,bad_text,bad_format,refused,key_error,cancel,early_cancel,lease_lost,drain_error,unkey_error};
    for(const auto test:{success,bad_text,bad_format,refused,key_error,cancel,early_cancel,lease_lost,drain_error,unkey_error}) {
        Settings settings{{test==bad_text?Mode::ft4:Mode::morse,750},"fixture",true};
        std::atomic<unsigned> ready=0,beats=0,finished=0;
        std::atomic<bool> ordered=true;
        Session session;
        settings.playback_ready=[&](std::stop_token stop) {
            if(fixture::outputs!=1||fixture::samples||beats||finished)ordered=false;
            ++ready;
            if(test==key_error)throw key_error; // Even a non-standard exception must release PTT.
            if(test==cancel||test==early_cancel)while(!stop.stop_requested())std::this_thread::sleep_for(1ms);
            return test!=refused&&!stop.stop_requested();
        };
        bool rejected=false;
        try{session.configure(settings);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Incomplete Legacy interlock accepted");
        settings.playback_heartbeat=[&] {
            if(ready!=1||fixture::outputs!=1||finished)ordered=false;
            ++beats;
            return test!=lease_lost;
        };
        settings.playback_finish=[&] {
            if(fixture::outputs)ordered=false;
            ++finished;
            if(test==unkey_error)throw std::runtime_error("fixture unkey failure");
        };
        session.configure(settings);
        if(test==success) {
            session.listen();wait([]{return fixture::inputs==1;});
            session.cancel();wait([&]{return !session.active();});
            check(!ready&&!beats&&!finished,"Listening used the transmit interlock");
        }
        fixture::samples=0;
        fixture::narrow_output=test==bad_format;
        fixture::fail_after_generation=test==drain_error;
        session.transmit_text(test==bad_text?"this is much too long for free text":"E");
        if(test==cancel){wait([&]{return ready==1;});session.cancel();}
        if(test==early_cancel)session.cancel();
        wait([&]{return !session.active();});
        fixture::narrow_output=fixture::fail_after_generation=false;
        const auto state=session.poll();
        check(ordered&&finished==1&&!fixture::outputs,"Legacy interlock release or ordering failed");
        if(test!=early_cancel)
            check(ready==(test==bad_text||test==bad_format?0u:1u),"Legacy keyed before validating output or text");
        check(state.sent_bytes==(test==success?1u:0u),"Legacy interlock failure committed a draft or lost a valid send");
        check(state.error.empty()==(test==success||test==cancel||test==early_cancel),"Legacy interlock error was lost");
        if(test==success||test==drain_error||test==unkey_error)
            check(beats>1&&fixture::samples==state.tx_samples,"Incomplete playback or missing heartbeat");
        else
            check(!fixture::samples&&beats==(test==lease_lost?1u:0u),"Legacy delivered audio without a valid lease");
    }
}
void receive_calibration_checks() {
    using datapump::legacy::ReceiveCalibration;
    constexpr double rate=8000, pi=std::numbers::pi;
    std::vector<float> input(32000);
    for(std::size_t i=0;i<input.size();++i)
        input[i]=static_cast<float>(.7*std::cos(2*pi*1500*i/rate));
    auto run=[&](double ppm,double shift,bool chunks) {
        ReceiveCalibration c(ppm,shift);
        std::vector<float> output;
        const std::size_t sizes[]={1,37,400,19,1023,83,7};
        for(std::size_t i=0,j=0;i<input.size();++j) {
            auto n=std::min(chunks?sizes[j%7]:input.size(),input.size()-i);
            auto v=c.process(std::span<const float>(input).subspan(i,n));
            output.insert(output.end(),v.begin(),v.end());i+=n;
        }
        return output;
    };
    check(run(0,0,true)==input,"Zero receive calibration changed PCM");
    for(const auto [ppm,shift]:{std::pair{200.,400.},std::pair{-200.,-500.}}) {
        const auto a=run(ppm,shift,false),b=run(ppm,shift,true);
        check(a.size()==b.size()&&!a.empty(),"Calibration chunk size changed sample count");
        double difference=0;
        for(std::size_t i=0;i<a.size();++i)difference=std::max(difference,std::abs(double(a[i])-b[i]));
        check(difference<1e-5,"Calibration depends on capture chunk boundaries");
        // Measure phase progression between separated windows to test the
        // signed translation and the resampler's ppm direction together.
        const double expected=1500*(1+ppm*1e-6)+shift;
        auto measure=[&](std::size_t start) {
            std::complex<double> z{};
            for(std::size_t i=start;i<start+800;++i)
                z+=double(a[i])*std::polar(1.,-2*pi*expected*i/rate);
            return z;
        };
        const auto z1=measure(2000),z2=measure(10000);
        check(std::abs(z1)>100&&std::abs(z2)>100,"Translated tone lost");
        check(std::abs(std::arg(z2*std::conj(z1)))<.03,"Calibration frequency sign or rate wrong");
        const auto reset=run(ppm,shift,true);
        check(reset==b,"Fresh segment did not reset calibration state");
    }
    for(const auto [ppm,shift]:{std::pair{201.,0.},std::pair{0.,2001.}}) {
        bool rejected=false;
        try {ReceiveCalibration c(ppm,shift);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Out-of-range receive calibration accepted");
    }
}
void receive_calibration_timestamps() {
    using namespace datapump::legacy;
    for(const auto [ppm,shift]:{std::pair{200.,400.},std::pair{-200.,-500.},std::pair{0.,0.}}) {
        Settings settings{{Mode::bpsk31,1500},"fixture",true};
        settings.rx_sample_ppm=ppm;settings.rx_shift_hz=shift;
        std::atomic<int> seen=0;
        std::atomic<bool> bad=false;
        std::uint64_t total=0;
        settings.observer=[](std::span<const float>,std::uint32_t){};
        settings.timed_observer=[&](std::span<const float> block,std::uint32_t rate,auto end) {
            total+=block.size();
            const auto delay=shift==0?0:ReceiveCalibration::delay_samples;
            const auto expected=fixture::anchor_origin+
                std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                    std::chrono::duration<double>((double(total)-delay)/rate+
                        (fixture::anchor_index>=2?.020:0.)));
            if(std::chrono::abs(end-expected)>2ms)bad=true;
            ++seen;
        };
        fixture::anchor_ppm=ppm;fixture::anchored_capture=true;
        Session session;session.configure(settings);session.listen();
        wait([&]{return seen.load()==5;});
        session.cancel();wait([&]{return !session.active();});
        fixture::anchored_capture=false;
        check(!bad,"Calibrated receive timestamps drifted or ignored a capture anchor");
    }
}
void receive_calibration_calendar_checks() {
    using namespace datapump::legacy;
    using Calendar=ReceiveCalibrationCalendar;
    using Clock=Calendar::Clock;
    auto duration=[](double s){return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(s));};
    const auto origin=Clock::time_point{}+duration(1000);
    for(double ppm:{-200.,200.}) {
        const auto input_samples=[&](double seconds) {
            return static_cast<std::size_t>(std::llround(seconds*8000*(1+ppm*1e-6)));
        };
        const auto close=[&](Clock::time_point actual,Clock::time_point expected) {
            return std::chrono::abs(actual-expected)<=1us;
        };
        Calendar calendar(ppm);
        calendar.input(origin,input_samples(300),origin+duration(300));
        const auto at300=calendar.output(300*8000,64);
        check(close(at300,origin+duration(300-64./8000)),"300 s physical calendar drift");
        // No anchor: hold the established mapping, even when callback
        // arrival is late. A source-rate-scaled output clock would drift
        // by 60 ms at 300 s and 108 ms at 540 s for these cases.
        calendar.input({},input_samples(240),origin+duration(541));
        const auto at540=calendar.output(240*8000,64);
        check(close(at540,origin+duration(540-64./8000)),"540 s held calendar drift");
        calendar.reset();
        calendar.input(origin,input_samples(300),origin+duration(300));
        (void)calendar.output(300*8000,64);
        calendar.input(origin+duration(300.012),input_samples(240),origin+duration(540));
        check(close(calendar.output(240*8000,64),origin+duration(540.012-64./8000)),
              "Later physical anchor not applied");
        calendar.reset();
        calendar.input({},input_samples(300),origin+duration(300));
        check(close(calendar.output(300*8000,0),origin+duration(300)),"Arrival fallback calendar drift");
    }
}
void paired_clock_reads() {
    using namespace std::chrono;
    // A pause between steady and wall reads used to date a block 70 ms
    // early. Retry the pair without resampling or losing the audio block.
    const auto start=steady_clock::time_point{1s};
    const auto utc=system_clock::time_point{10s};
    const steady_clock::duration ticks[]={0ms,70ms,71ms,71020us};
    unsigned i=0,j=0;
    const auto pair=datapump::legacy::detail::clock_pair(
        [&]{return start+ticks[i++];},[&]{return utc+(j++?71010us:70ms);});
    check(i==4&&j==2&&pair.reliable&&pair.steady==start+71010us&&pair.wall==utc+71010us,
          "A descheduled clock read biased the audio timestamp");
    i=0;
    const auto slow=datapump::legacy::detail::clock_pair(
        [&]{return start+70ms*i++;},[&]{return utc;});
    check(!slow.reliable&&i==6,"Clock reads retried indefinitely or qualified an uncertain timestamp");
}
int main() {
    try {
        receive_calibration_checks();
        receive_calibration_timestamps();
        receive_calibration_calendar_checks();
        using namespace datapump::legacy;
        for(const auto config:{Config{Mode::bpsk31,0},Config{Mode::bpsk125,100},Config{Mode::olivia4_2000,900}}) {
            bool invalid=false;try{validate(config);}catch(const std::exception&){invalid=true;}
            check(invalid,"Legacy carrier validation accepted an unsupported passband");
        }
        for(const auto input:{std::string(),std::string("nul\0",4),std::string(encoded_text_byte_limit+1,'x')}) {
            bool invalid=false;try{Transmitter tx({},input);}catch(const std::exception&){invalid=true;}
            check(invalid,"Legacy accepted empty/binary/oversized draft");
        }
        bool reserved=false;try{Transmitter tx({Mode::olivia4_2000,1500},std::string(1,'\x7f'));}catch(const std::exception&){reserved=true;}
        check(reserved,"Olivia silently accepted a reserved control as text");
        for(const auto input:{"[","~","\t","Polish ść"}) {
            bool invalid=false;
            try {Transmitter tx({Mode::contestia8_250},input);}catch(const std::invalid_argument&){invalid=true;}
            check(invalid,"Contestia silently mapped an unrepresentable character");
        }
        for(auto mode:{Mode::contestia4_125,Mode::contestia8_250,Mode::contestia16_500,
                       Mode::contestia32_1000,Mode::contestia64_2000,Mode::olivia8_250,
                       Mode::olivia16_1000,Mode::olivia32_1000}) {
            const double margin=mfsk_bandwidth(mode)/2.;
            validate({mode,margin});validate({mode,3900-margin});
            for(auto hz:{margin-.1,3900-margin+.1}) {
                bool invalid=false;try{validate({mode,hz});}catch(const std::invalid_argument&){invalid=true;}
                check(invalid,"MFSK passband escaped carrier limits");
            }
            check(carries_signed_text(mode)==is_olivia(mode),"Signature transport lost alphabet fidelity");
        }
        paired_clock_reads();
        std::atomic<unsigned> starts=0;
        Settings monitored{{Mode::bpsk125,1500},"fixture",true};
        monitored.observer=[&](std::span<const float> pcm,std::uint32_t rate){
            if(pcm.empty()&&rate==sample_rate)++starts;
        };
        std::atomic<bool> timed=false;
        monitored.capture_observer=[&](std::span<const float> pcm,std::uint32_t rate,auto end,auto timing) {
            const auto lag=std::chrono::steady_clock::now()-end;
            if(pcm.size()==400&&rate==sample_rate&&lag>=120ms&&lag<=145ms&&
               timing.source==CaptureTiming::Source::provider&&timing.callback_lag_us>=120000&&
               timing.callback_lag_us<=145000)timed=true;
        };
        fixture::signal_gap=true;
        Session s;s.configure(monitored);s.listen();
        wait([&]{return fixture::inputs.load()==1&&starts==2&&timed;});
        check(fixture::last_gain==1.0&&!fixture::last_exclusive,"Legacy default changed volume or required exclusive audio");
        bool rejected=false;try{s.transmit_text("busy");}catch(const std::exception&){rejected=true;}
        check(rejected,"TX started while RX was open");
        s.cancel();wait([&]{return !s.active();});
        check(fixture::inputs==0,"RX closure was acknowledged before device closed");
        const std::string text="CQ de TEST 123\n";s.transmit_text(text);
        bool incremental=false;std::size_t last=0;
        while(s.active()) {
            const auto p=s.poll();check(!p.listening,"Reception enabled during TX");
            check(p.sent_bytes>=last&&p.sent_bytes<=text.size(),"Invalid incremental TX prefix");last=p.sent_bytes;
            incremental=incremental||(!p.events.empty()&&p.sent_bytes==0);
            check(p.recent_samples.size()<=4096,"Unbounded PCM snapshot");
            std::this_thread::sleep_for(1ms);
        }
        auto p=s.poll();std::string sent;std::uint64_t serial=0;
        for(const auto& e:p.events){check(e.serial>serial,"Unstable text event sequence");serial=e.serial;if(e.transmitted)sent+=e.text;}
        check(p.error.empty()&&p.sent_bytes==text.size()&&sent=="\n\n\n"+text+'\n',"Sent transcript differs from exact LF-wrapped text");
        check(p.tx_samples==fixture::samples&&p.generated_samples==p.tx_samples&&p.tx_part==1&&p.tx_parts==1,
              "Airtime progress did not follow the framed waveform through playback");
        check(incremental&&p.audio_revision>1&&fixture::samples>0,"No incremental sampled TX progress");
        const auto batch=s.take_snapshot(),again=s.take_snapshot();
        check(transcript(batch)==sent&&again.events.empty()&&again.sent_bytes==p.sent_bytes&&
              again.audio_revision==p.audio_revision&&again.recent_samples==p.recent_samples,
              "Consuming text duplicated events or removed playback state");
        check(!fixture::overlap,"Input and output devices overlapped");
        Settings audio_settings{{Mode::bpsk125,1500},"fixture",true};
        audio_settings.transmit_gain=1.75;audio_settings.exclusive=datapump::audio::exclusive_supported();
        s.configure(audio_settings);
        fixture::fail_after_generation=true;s.transmit_text("unsent draft");wait([&]{return !s.active();});
        check(fixture::last_gain==audio_settings.transmit_gain&&fixture::last_exclusive==audio_settings.exclusive,
              "Legacy playback lost selected gain or exclusive access");
        check(s.poll().sent_bytes==0&&!s.poll().error.empty(),"Playback failure committed generated text as sent");
        fixture::fail_after_generation=false;
        audio_settings.transmit_gain=.0001;audio_settings.exclusive=false;s.configure(audio_settings);
        s.listen();wait([]{return fixture::inputs.load()==1;});
        check(fixture::last_gain==audio_settings.transmit_gain&&!fixture::last_exclusive,"Legacy capture lost selected audio options");
        s.close();wait([&]{return s.ready_to_close();});
        check(fixture::inputs==0&&!fixture::outputs,"Close leaked an audio operation");
        for(const auto mode:{Mode::bpsk31,Mode::bpsk125,Mode::olivia4_2000,Mode::contestia8_250,Mode::olivia8_250})line_breaks(mode);
        check(!fixture::overlap,"LF-wrapped transmission violated simplex audio isolation");
        direct_ft_slots();
        playback_interlock();
        std::cout<<"Legacy session incremental text, simplex and close checks passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
