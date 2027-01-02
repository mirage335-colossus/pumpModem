#include "datapump/virtual_radio/station.hpp"
#include "diagnostics.hpp"
#include "datapump/virtual_radio/scene.hpp"
#include "datapump/virtual_radio/speaker.hpp"
#include "datapump/virtual_radio/transport.hpp"
#include "datapump/satellite/rig.hpp"
#include "oscillator_access.hpp"
#include "spread_presets.hpp"
#include <openssl/rand.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <ctime>
#include <iomanip>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace datapump::virtual_radio {
namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
constexpr double interval = double(block_size) / sample_rate;
constexpr std::uint32_t version = 0x44505605;
constexpr int noise_levels[] = {0,3,6,10,20,30,-3,-10,-30,-60};
constexpr unsigned rates[] = {1,2,6,60,1440};
bool valid_rate(unsigned rate) { return std::ranges::find(rates,rate)!=std::end(rates); }
bool valid_noise(int db) { return std::ranges::find(noise_levels,db)!=std::end(noise_levels); }
double oscillator_fraction() {
    std::uint64_t bits{};
    if(RAND_bytes(reinterpret_cast<unsigned char*>(&bits),sizeof bits)!=1)
        throw std::runtime_error("Cannot initialize the virtual station oscillators.");
    return static_cast<double>(bits>>11)*0x1p-52-1.;
}
double system_utc() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// Same executable at both ends. No variable lengths, addresses, paths,
// decoded content, privileged commands or receiver decisions on this link.
struct Emission {
    std::uint32_t format=version, sequence=0;
    Input input{};
};
struct Reception {
    std::uint32_t format=version, sequence=0;
    std::uint64_t epoch=0;
    double utc=0;
    std::uint32_t rate=1;
    std::uint32_t shifted=0;
    Output output{};
};
static_assert(sizeof(Emission)<=4096 && sizeof(Reception)<=4096);
template<typename T>
bool send(Channel& link,const T& block,std::stop_token stop) {
    static_assert(std::is_trivially_copyable_v<T>);
    return link.write(std::as_bytes(std::span(&block,1)),stop);
}
template<typename T>
bool receive(Channel& link,T& block,std::stop_token stop) {
    static_assert(std::is_trivially_copyable_v<T>);
    return link.read(std::as_writable_bytes(std::span(&block,1)),stop);
}
bool valid_samples(const Samples& pcm) {
    return std::ranges::all_of(pcm,[](float x){return std::abs(x)<=32;});
}
bool valid(const Input& input) {
    const auto& r=input.radio;
    const auto& b=input.relay;
    if((r.tunnel_norad&&r.tunnel_norad!=59112&&r.tunnel_norad!=25544)||
       b.up_count>24||(b.up_tones>>b.up_count)!=0||
       b.count>24||(b.tones>>b.count)!=0||b.start>1||b.complete>1||
       ((b.start||b.count||b.up_count)&&(!input.transmitting||!r.tunnel_norad))||
       (b.complete&&input.transmitting))return false;
    return input.listening<=1 && input.transmitting<=1 && r.rx_hz>=1 && r.rx_hz<=1e11 &&
        r.tx_hz>=1 && r.tx_hz<=1e11 && r.rx_mode<=Mode::if12 && r.tx_mode<=Mode::fm &&
        r.practice<=Practice::morse && r.cn0_valid<=1 &&
        r.antenna_gain_dbi>=-12 && r.antenna_gain_dbi<=40 &&
        r.indoor_loss_db>=0 && r.indoor_loss_db<=23 && r.downlink_loss_db>=100 && r.downlink_loss_db<=200 &&
        r.power_w>=0 && r.power_w<=1e6 && std::abs(r.margin_db)<=300 &&
        std::abs(r.required_cn0_db)<=1000 && r.norad<=999999999 && r.site_valid<=1 &&
        std::abs(r.latitude)<=90 && std::abs(r.longitude)<=180 && r.altitude_m>=-1000 && r.altitude_m<=100000 &&
        r.tx_site_valid<=1 && std::abs(r.tx_latitude)<=90 && std::abs(r.tx_longitude)<=180 &&
        std::abs(r.tx_altitude_m)<=1e6 && valid_noise(r.noise_db) && r.tone_tenths_hz<=10000 &&
        r.spread<gui::fast_spread_presets().size() &&
        r.bandwidth_hz>=100 && r.bandwidth_hz<=sample_rate/2 && valid_samples(input.samples);
}

class Station final : public Endpoint {
    struct Peer {
        std::unique_ptr<Channel> pipe;
        std::uint32_t sequence=0;
    };
    const bool child;
    DiagnosticLog diagnostics;
    std::unique_ptr<Channel> upstream;
    std::array<Peer,max_stations> peers;
    std::mutex joining;
    std::array<std::unique_ptr<Channel>,max_stations> pending;
    std::atomic_size_t population=0;
    bool launched_user_guest=false;

    // Only the station worker moves the sample clock. One pending receive
    // block and one pending transmit block bound look-ahead at every rate.
    mutable std::mutex lock;
    std::condition_variable_any ready;
    bool capturing=false, ptt=false, writing=false, readable=false;
    bool playing=false, streaming=false;
    std::uint64_t capture_id=0, output_id=0;
    Radio dial,settings;
    std::vector<std::uint8_t> packet,uplink;
    std::size_t next_tone=0,next_up=0;
    bool packet_done=false;
    const double base_fraction=oscillator_fraction(), shift_fraction=oscillator_fraction();
    std::atomic<double> sample_error=0;
    double rf_error=0;
    bool planned_power=false;
    Samples tx{},rx{};
    double rx_time=0;
    std::uint64_t rx_epoch=0;
    std::atomic<double> time=system_utc();
    std::atomic<unsigned> rate=1, requested=1;
    std::atomic<std::uint64_t> generation=1;
    std::atomic<int> noise=-60;
    std::atomic<virtual_radio::Source> source=virtual_radio::Source::quiet;
    std::atomic_bool ended=false, reset=false;
    double jump_utc=0;
    bool shifted=false;
    std::unique_ptr<Speaker> speaker;
    std::string output_device="disabled";
    bool speaker_unavailable=false;
    std::jthread worker;

    // Called under lock by both the RF path and a requested diagnostic snapshot.
    Radio tuned_radio() const {
        Radio r=settings;
        // The same reference drives RX and TX. Recorded RF and the
        // spacecraft's own translation remain in their original frames.
        const double ratio=1.+rf_error*1e-6;
        // The rig already commanded its Doppler-adjusted shift. Leave the
        // same step/hold residual as hardware, plus this station's ppm.
        r.rx_hz=dial.rx_hz*ratio;
        r.tx_hz=dial.tx_hz*ratio;
        r.tunnel_norad=dial.tunnel_norad;
        if(r.tunnel_norad)r.norad=r.tunnel_norad;
        r.rx_mode=dial.rx_mode; r.tx_mode=dial.tx_mode;
        r.tone_tenths_hz=dial.tone_tenths_hz;
        r.bandwidth_hz=dial.bandwidth_hz;
        r.noise_db=noise;
        if(planned_power || !(r.power_w>0))r.power_w=dial.power_w;
        return r;
    }
    Emission prepare(std::stop_token token) {
        std::unique_lock guard(lock);
        ready.wait(guard,token,[&]{return ended || !readable || reset;});
        // Keying alone and a scheduled start can have intentional silence.
        // Once PCM begins, a slow producer must slow every simulated station.
        ready.wait(guard,token,[&]{return ended || !ptt || !streaming || writing || reset;});
        Emission e{};
        Input& in=e.input;
        in.radio=tuned_radio();
        auto& r=in.radio;
        // The speaker is a listener in its own right. A pass change can
        // close modem capture or leave it idle until a later rise. Never
        // require a modem reader just to hear this station's tuned RF.
        in.listening=capturing||(speaker&&!speaker->failed()&&rate<=6);
        in.transmitting=ptt;
        if(ptt && r.tx_site_valid) {
            r.latitude=r.tx_latitude; r.longitude=r.tx_longitude;
            r.altitude_m=r.tx_altitude_m; r.site_valid=1;
        }
        output_id=capture_id;
        if(!ptt&&packet_done) {
            in.relay.complete=1;
            packet_done=false;
        }
        if(writing) {
            in.samples=tx;
            if(next_up<uplink.size()) {
                auto& b=in.relay;
                b.start=next_up==0;
                while(b.up_count<24&&next_up<uplink.size())
                    b.up_tones|=std::uint32_t(uplink[next_up++])<<b.up_count++;
                while(b.count<24&&next_tone<packet.size())
                    b.tones|=std::uint32_t(packet[next_tone++])<<b.count++;
            }
            writing=false;
            ready.notify_all();
        }
        return e;
    }
    void deliver(const Input& in,const Reception& result) {
        std::lock_guard guard(lock);
        const bool discontinuity=result.epoch!=generation.load();
        if(discontinuity||result.rate!=rate)
            diagnostics.append({Modem::station,Outcome::clock},result.utc,result.epoch,result.rate);
        if(discontinuity) {
            readable=false;
            packet.clear();uplink.clear();
            packet_done=false;
        }
        if(speaker&&(discontinuity||result.rate!=rate))speaker->reset();
        // Publish the new UTC before advertising a rate change or a new epoch.
        time=result.utc+interval;
        rate=result.rate;
        shifted=result.shifted!=0;
        generation=result.epoch;
        if(discontinuity)ready.notify_all();
        if(in.listening&&!in.transmitting)source=result.output.source;
        if(speaker&&!speaker->failed()&&result.rate<=6) {
            if(in.transmitting) {
                if(!discontinuity)speaker->push_transmit(in.samples,result.rate);
            } else if(in.listening)speaker->push(result.output.samples,in.radio,result.rate);
        }
        // Only the modem's own capture session participates in backpressure.
        if(in.listening && capturing && output_id==capture_id) {
            rx=result.output.samples;
            rx_time=result.utc;
            rx_epoch=result.epoch;
            readable=true;
            ready.notify_all();
        }
    }
    void run_guest(std::stop_token token) {
        for(std::uint32_t seq=0;!token.stop_requested();++seq) {
            auto e=prepare(token);
            e.sequence=seq;
            Reception r{};
            if(!send(*upstream,e,token) || !receive(*upstream,r,token) ||
               r.format!=version || r.sequence!=seq || !r.epoch || !valid_rate(r.rate) || r.shifted>1 ||
               !(r.utc>0 && r.utc<1e12) || r.output.source>virtual_radio::Source::invalid ||
               !valid_samples(r.output.samples))break;
            deliver(e.input,r);
        }
        upstream.reset();
    }
    void leave(Peer& peer) {
        peer.pipe.reset();
        --population;
    }
    void run_host(std::stop_token token) {
        const auto translation=RelayTranslation::random();
        auto scene=std::make_unique<Scene>(translation);
        auto deadline=Clock::now();
        double origin=time.load();
        std::uint64_t frames=0, current_epoch=generation;
        unsigned previous=1;
        bool shifted_clock=false;
        {
            std::lock_guard guard(lock);
            shifted_clock=shifted;
        }
        std::array<Input,max_stations> inputs{};
        std::array<Output,max_stations> outputs{};
        while(!token.stop_requested()) {
            const auto started=Clock::now();
            {
                std::lock_guard guard(joining);
                for(auto& pipe:pending)if(pipe) {
                    auto free=std::ranges::find_if(peers.begin()+1,peers.end(),[](auto& p){return !p.pipe;});
                    if(free!=peers.end())*free={std::move(pipe)};
                }
            }
            inputs[0]=prepare(token).input;
            std::size_t count=1;
            for(unsigned i=1;i<max_stations && !token.stop_requested();++i) {
                auto& p=peers[i];
                if(!p.pipe)continue;
                Emission e{};
                if(!receive(*p.pipe,e,token) || e.format!=version ||
                   e.sequence!=p.sequence || !valid(e.input)) {
                    leave(p);
                    continue;
                }
                e.input.id=i;
                inputs[count++]=e.input;
            }
            if(token.stop_requested())break;
            if(reset.load()) {
                {
                    std::lock_guard guard(lock);
                    origin=jump_utc>0?jump_utc:system_utc();
                    shifted_clock=jump_utc>0;
                    jump_utc=0;
                    reset=false;
                }
                frames=0;
                ++current_epoch;
                deadline=Clock::now();
                for(auto& input:std::span(inputs).first(count)) {
                    input.transmitting=0;
                    input.samples={};
                    input.relay={};
                }
                // Drop delayed audio at the discontinuity without changing
                // the physical translators shared by the host and guests.
                scene=std::make_unique<Scene>(translation);
            }
            const unsigned speed=requested;
            if(previous!=speed) {
                deadline=Clock::now();
                previous=speed;
                if(speed>1)shifted_clock=true;
            }
            const double utc=origin+double(frames)/sample_rate;
            std::fill_n(outputs.begin(),count,Output{});
            if(std::any_of(inputs.begin(),inputs.begin()+count,
                           [](auto& i){return i.listening || i.transmitting || i.relay.complete;}))
                scene->mix({inputs.data(),count},{outputs.data(),count},utc);
            else scene->idle(utc);
            for(std::size_t j=0;j<count;++j) {
                const auto& in=inputs[j];
                Reception r{};
                r.utc=utc; r.epoch=current_epoch; r.rate=speed;
                r.shifted=shifted_clock?1u:0u; r.output=outputs[j];
                if(in.transmitting)r.output.samples={};
                // Overloading a simulated ADC clips instead of breaking a
                // guest connection at high receive power or added noise.
                for(auto& sample:r.output.samples)sample=std::clamp(sample,-1.f,1.f);
                if(!j)deliver(in,r);
                else {
                    auto& p=peers[in.id];
                    r.sequence=p.sequence++;
                    if(!send(*p.pipe,r,token))leave(p);
                }
            }
            frames+=block_size;
            const auto tick=std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(interval/speed));
            deadline+=tick;
            const auto now=Clock::now();
            // Short decoder stalls need not permanently slow the clock.
            // Repay at most half a tick per packet, never skipping samples.
            // Forget longer pauses and do not burst through high-rate keys.
            if(deadline+(speed<=6?250ms:tick)<now)deadline=now;
            const auto wake=speed<=6?std::max(deadline,started+tick/2):deadline;
            if(wake>now+50us || (wake>now && frames%(block_size*16)==0))
                std::this_thread::sleep_until(wake);
        }
    }
public:
    explicit Station(std::unique_ptr<Channel> parent,double initial_utc) : child(bool(parent)),upstream(std::move(parent)) {
        if(child)generation=0;
        else if(initial_utc) {
            if(!(initial_utc>0&&initial_utc<1e10))throw std::invalid_argument("Invalid virtual start time");
            time=initial_utc;
            shifted=true;
        }
        declare(gui::ic7100.baseband,gui::ic7100.shift);
    }
    ~Station() override { close(); }
    void start() {
        worker=std::jthread([this](std::stop_token token) {
            try {
                if(child)run_guest(token);
                else run_host(token);
            } catch(const std::exception&) {
                // A broken device is never redirected to the live station.
                source=virtual_radio::Source::invalid;
            }
            ended=true;
            ready.notify_all();
        });
        if(child) {
            // A guest can join after any number of skips or clock resets.
            // Do not let its first TX start against a guessed clock epoch.
            std::unique_lock guard(lock);
            if(!ready.wait_for(guard,std::chrono::seconds(10),[&]{return ended||generation!=0;})||ended)
                throw std::runtime_error("Virtual guest could not synchronize with its host.");
        }
    }
    void close() noexcept {
        ended=true;
        diagnostics.clear();
        worker.request_stop();
        ready.notify_all();
        if(worker.joinable())worker.join();
        speaker.reset();
        upstream.reset();
        for(auto& peer:peers)peer.pipe.reset();
        for(auto& pipe:pending)pipe.reset();
        population=0;
    }
    void monitor(std::string device,Speaker::Hooks hooks) {
        // Closing a sound device can block. Do not hold the station mutex
        // while the monitor worker drains or joins.
        std::unique_ptr<Speaker> previous;
        {
            std::lock_guard guard(lock);
            previous=std::move(speaker);
            output_device=device;
            speaker_unavailable=false;
        }
        previous.reset();
        if(device=="disabled")return;
        try {
            auto next=std::make_unique<Speaker>(device,std::move(hooks));
            std::lock_guard guard(lock);
            if(!ended&&output_device==device)speaker=std::move(next);
        } catch(const std::exception&){
            std::lock_guard guard(lock);
            speaker_unavailable=true;
        }
    }
    std::string monitor_device() const {
        std::lock_guard guard(lock);
        // A dead route must be selectable again even on frontends which
        // only send change events when the selection actually changes.
        return speaker_unavailable||(speaker&&speaker->failed())?"disabled":output_device;
    }
    bool monitor_failed() const {
        std::lock_guard guard(lock);
        return speaker_unavailable||(speaker&&speaker->failed());
    }
    void launch(bool user_started) {
        if(child || ended)throw std::runtime_error("Select a running virtual host first.");
        std::lock_guard guard(joining);
        if(population>=max_stations-1)throw std::runtime_error("Seven virtual guests are already connected.");
        for(auto& pipe:pending)if(!pipe) {
            pipe=Channel::launch(user_started&&!launched_user_guest);
            if(user_started)launched_user_guest=true;
            ++population;
            return;
        }
    }
    bool guest() const noexcept override {return child;}
    void log(const Diagnostic& event) noexcept override {
        std::lock_guard guard(lock);
        if(!ended)diagnostics.append(event,time,generation,rate);
    }
    std::string report() {
        Radio r;
        double utc,sample,rf;
        std::uint64_t epoch;
        unsigned speed;
        std::optional<Speaker::Stats> monitor;
        bool failed;
        {
            std::lock_guard guard(lock);
            r=tuned_radio();
            sample=sample_error;rf=rf_error;
            utc=time;epoch=generation;speed=rate;
            failed=speaker_unavailable||(speaker&&speaker->failed());
            if(speaker)monitor=speaker->stats();
        }
        return diagnostics.report(child,utc,epoch,speed,r,sample,rf,monitor,failed);
    }
    bool disconnected() const noexcept {return ended;}
    std::size_t guests() const noexcept {return population;}
    unsigned speed() const noexcept override {return rate;}
    double utc() const noexcept override {return time;}
    std::uint64_t epoch() const noexcept override {return generation;}
    double sample_clock_ppm() const noexcept override {return sample_error;}
    void declare(std::string_view base,std::string_view shift) {
        std::lock_guard guard(lock);
        const double sample=base_fraction*gui::OscillatorAccess::local_ppm(base);
        rf_error=shift=="baseband-clock"?sample:shift_fraction*gui::OscillatorAccess::local_ppm(shift);
        sample_error=sample;
    }
    OscillatorErrors oscillators() const {
        std::lock_guard guard(lock);
        return {sample_error,rf_error};
    }
    int noise_db() const noexcept override {return noise;}
    virtual_radio::Source origin() const noexcept {return source;}
    void set_noise(int db) {noise=db;}
    void change_speed(unsigned factor) {
        if(child)return;
        std::lock_guard guard(lock);
        requested=factor;
        ready.notify_all();
    }
    void reset_time() {
        if(child)return;
        std::lock_guard guard(lock);
        requested=1;
        jump_utc=0;
        readable=false;
        reset=true;
        ready.notify_all();
    }
    bool jump(double target) {
        std::lock_guard guard(lock);
        if(child||ended||!std::isfinite(target)||target<=time||target>=1e10||
           (reset&&target<=jump_utc))return false;
        jump_utc=target;
        readable=false;
        reset=true;
        ready.notify_all();
        return true;
    }
    bool time_shifted() const {std::lock_guard guard(lock);return shifted;}
    void configure(const Radio& values) {
        std::lock_guard guard(lock);
        settings=values;
    }
    void tune(const satellite::RigPlan& p) override {
        using P=satellite::RigProfile;
        std::lock_guard guard(lock);
        const auto profile=p.profile;
        dial.tunnel_norad=p.tunnel_norad;
        dial.rx_hz=p.legacy_if_hz>0?p.legacy_if_hz:p.rx_dial_hz;
        dial.tx_hz=p.tx_dial_hz>0?p.tx_dial_hz:p.rx_dial_hz;
        dial.rx_mode=p.legacy_if_hz>0 || profile==P::tunnel_if ||
            (profile==P::tunnel_fm_data&&p.tunnel_echo_if)?Mode::if12:
            profile==P::console_lsb?Mode::lsb:
            profile==P::console_am || profile==P::time_am?Mode::am:
            profile==P::console_fm || profile==P::quiet || profile==P::fm_voice ||
            (profile==P::tunnel_fm_data && !p.wide_rx)?Mode::fm:Mode::usb;
        dial.tx_mode=profile==P::matrix_fm_data || profile==P::tunnel_fm_data ||
            profile==P::fm_voice || profile==P::console_fm?Mode::fm:
            profile==P::console_am?Mode::am:
            profile==P::console_lsb || ((profile==P::data || profile==P::ssb_voice) && p.tx_lsb)?
                Mode::lsb:Mode::usb;
        dial.bandwidth_hz=dial.rx_mode==Mode::if12?20000:
            dial.rx_mode==Mode::fm?12000:p.wide_rx?3600:3000;
        dial.tone_tenths_hz=p.tone_tenths_hz;
        planned_power=p.tx_power_watts.has_value();
        dial.power_w=p.tx_power_watts.value_or(10.);
    }
    void key(bool on) override {
        std::lock_guard guard(lock);
        ptt=on;
        if(!on) {
            writing=streaming=false;
            packet.clear();uplink.clear();
        } else packet_done=false;
        ready.notify_all();
    }
    bool keyed() const override {std::lock_guard guard(lock);return ptt && !ended;}
    void packet_waveform(std::span<const std::uint8_t> up,std::span<const std::uint8_t> tones) override {
        std::lock_guard guard(lock);
        if(!ptt||playing||!dial.tunnel_norad||tones.empty()||tones.size()>up.size()||up.size()>3000||
           std::ranges::any_of(up,[](auto tone){return tone>1;})||
           std::ranges::any_of(tones,[](auto tone){return tone>1;}))
            throw std::runtime_error("Invalid virtual Tunnel waveform");
        packet.assign(tones.begin(),tones.end());
        uplink.assign(up.begin(),up.end());
        next_tone=next_up=0;
    }
    void packet_complete() override {
        std::lock_guard guard(lock);
        if(!ptt||playing||packet.empty()||next_up!=uplink.size()||next_tone!=packet.size()||reset)
            throw std::runtime_error("Virtual Tunnel playback interrupted");
        packet_done=true;
    }
    bool begin_playback() override {
        std::lock_guard guard(lock);
        if(!ptt || ended || playing)return false;
        playing=true;
        return true;
    }
    void end_playback() override {
        std::lock_guard guard(lock);
        playing=false;
        // Hold the last packet boundary until the rig releases PTT. A
        // scheduling delay between playback and release is not extra PCM.
        if(packet.empty())streaming=false;
        ready.notify_all();
    }
    bool begin_capture() override {
        std::lock_guard guard(lock);
        if(capturing || ended)return false;
        ++capture_id;
        capturing=true;
        return true;
    }
    void end_capture() override {
        std::lock_guard guard(lock);
        capturing=readable=false;
        ++capture_id;
        ready.notify_all();
    }
    bool read(Samples& data,double& at,std::uint64_t& epoch,std::stop_token token) override {
        std::unique_lock guard(lock);
        if(!ready.wait(guard,token,[&]{return ended || !capturing || readable;}) ||
           token.stop_requested() || ended || !capturing)return false;
        data=rx;
        at=rx_time;
        epoch=rx_epoch;
        readable=false;
        ready.notify_all();
        return true;
    }
    bool write(const Samples& data,std::stop_token token) override {
        std::unique_lock guard(lock);
        if(ended || !ptt || writing || token.stop_requested() || !valid_samples(data))return false;
        tx=data;
        streaming=playing;
        writing=true;
        ready.notify_all();
        if(!ready.wait(guard,token,[&]{return ended || !writing;}) || ended || token.stop_requested()) {
            writing=false;
            return false;
        }
        return true;
    }
};

std::shared_ptr<Station> current() noexcept {
    return std::dynamic_pointer_cast<Station>(endpoint());
}
void start(std::unique_ptr<Channel> channel,double initial_utc=0) {
    if(active())throw std::runtime_error("A virtual station is already running.");
    auto s=std::make_shared<Station>(std::move(channel),initial_utc);
    s->start();
    if(!s->guest())s->log({Modem::station,Outcome::clock});
    station.store(std::move(s));
}
}

bool supported() noexcept {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    return true;
#else
    return false;
#endif
}
void start_host(double initial_utc) {start({},initial_utc);}
void start_guest() {start(Channel::accept_guest());}
std::string bug_report() {
    if(auto s=current())return s->report();
    return {};
}
void launch_guest(bool user_started) {
    if(auto s=current())s->launch(user_started);
    else throw std::runtime_error("Select Virtual (host) first.");
}
void stop() noexcept {
    if(auto s=current())s->close();
    station.store(nullptr);
}
bool disconnected() noexcept {auto s=current();return s && s->disconnected();}
std::size_t guests() noexcept {auto s=current();return s?s->guests():0;}
unsigned speed() noexcept {auto s=endpoint();return s?s->speed():1;}
int noise_db() noexcept {auto s=current();return s?s->noise_db():-60;}
void set_speed(unsigned rate) {
    if(!valid_rate(rate))throw std::invalid_argument("Invalid virtual time acceleration");
    if(auto s=current())s->change_speed(rate);
}
void reset_time() {if(auto s=current())s->reset_time();}
bool skip_to(double utc) {auto s=current();return s&&s->jump(utc);}
bool time_shifted() noexcept {auto s=current();return s&&s->time_shifted();}
void declare_oscillators(std::string_view baseband,std::string_view shift) {
    if(auto s=current())s->declare(baseband,shift);
}
OscillatorErrors oscillator_errors() noexcept {
    auto s=current();return s?s->oscillators():OscillatorErrors{};
}
void set_noise_db(int db) {
    if(!valid_noise(db))throw std::invalid_argument("Invalid virtual added noise");
    if(auto s=current())s->set_noise(db);
}
void configure(const Radio& r) {
    if(auto s=current();s && valid(Input{.radio=r}))s->configure(r);
}
void monitor(std::string device,Speaker::Hooks hooks) {
    if(auto s=current();s&&!device.empty())s->monitor(std::move(device),std::move(hooks));
}
std::string monitor_device() {
    auto s=current();return s?s->monitor_device():"disabled";
}
std::string status() {
    const auto s=current();
    if(!s)return {};
    if(s->disconnected())return "Virtual radio disconnected";
    const auto stamp=static_cast<std::time_t>(s->utc());
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc,&stamp);
#else
    gmtime_r(&stamp,&utc);
#endif
    std::ostringstream out;
    out<<"Simulated "<<std::put_time(&utc,"%F %T")<<" UTC · ";
    switch(s->origin()) {
        case virtual_radio::Source::generated: out<<"generated practice";break;
        case virtual_radio::Source::recording: out<<"recorded RF (repeats)";break;
        case virtual_radio::Source::noise: out<<"recorded band noise (repeats)";break;
        case virtual_radio::Source::invalid: out<<"invalid datapump.dpvtr · no replay";break;
        case virtual_radio::Source::quiet: out<<"flat noise";break;
    }
    if(s->monitor_failed())out<<" · local speaker unavailable";
    return out.str();
}
}
