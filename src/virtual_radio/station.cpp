#include "datapump/virtual_radio/station.hpp"
#include "datapump/virtual_radio/scene.hpp"
#include "datapump/virtual_radio/speaker.hpp"
#include "datapump/virtual_radio/transport.hpp"
#include "datapump/satellite/rig.hpp"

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

namespace datapump::virtual_radio {
namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
constexpr double interval = double(block_size) / sample_rate;
constexpr std::uint32_t version = 0x44505601;
constexpr int noise_levels[] = {0,3,6,10,20,30,-3,-10,-30,-60};
constexpr unsigned rates[] = {1,2,6,60,1440};
bool valid_rate(unsigned rate) { return std::ranges::find(rates,rate)!=std::end(rates); }
bool valid_noise(int db) { return std::ranges::find(noise_levels,db)!=std::end(noise_levels); }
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
    return input.listening<=1 && input.transmitting<=1 && r.rx_hz>=1 && r.rx_hz<=1e11 &&
        r.tx_hz>=1 && r.tx_hz<=1e11 && r.rx_mode<=Mode::if12 && r.tx_mode<=Mode::fm &&
        r.power_w>=0 && r.power_w<=1e6 && std::abs(r.margin_db)<=300 &&
        std::abs(r.required_cn0_db)<=1000 && r.norad<=999999999 && r.site_valid<=1 &&
        std::abs(r.latitude)<=90 && std::abs(r.longitude)<=180 && r.altitude_m>=-1000 && r.altitude_m<=100000 &&
        r.tx_site_valid<=1 && std::abs(r.tx_latitude)<=90 && std::abs(r.tx_longitude)<=180 &&
        std::abs(r.tx_altitude_m)<=1e6 && valid_noise(r.noise_db) && r.tone_tenths_hz<=10000 &&
        r.bandwidth_hz>=100 && r.bandwidth_hz<=sample_rate/2 && valid_samples(input.samples);
}

class Station final : public Endpoint {
    struct Peer {
        std::unique_ptr<Channel> pipe;
        std::uint32_t sequence=0;
    };
    const bool child;
    std::unique_ptr<Channel> upstream;
    std::array<Peer,max_stations> peers;
    std::mutex joining;
    std::array<std::unique_ptr<Channel>,max_stations> pending;
    std::atomic_size_t population=0;

    // Only the station worker moves the sample clock. One pending receive
    // block and one pending transmit block bound look-ahead at every rate.
    mutable std::mutex lock;
    std::condition_variable_any ready;
    bool capturing=false, ptt=false, writing=false, readable=false;
    bool playing=false, streaming=false;
    std::uint64_t capture_id=0, output_id=0;
    Radio dial,settings;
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
    std::unique_ptr<Speaker> speaker;
    bool speaker_unavailable=false;
    std::jthread worker;

    Emission prepare(std::stop_token token) {
        std::unique_lock guard(lock);
        ready.wait(guard,token,[&]{return ended || !readable || reset;});
        // Keying alone and a scheduled start can have intentional silence.
        // Once PCM begins, a slow producer must slow every simulated station.
        ready.wait(guard,token,[&]{return ended || !ptt || !streaming || writing || reset;});
        Emission e{};
        Input& in=e.input;
        in.radio=settings;
        auto& r=in.radio;
        r.rx_hz=dial.rx_hz; r.tx_hz=dial.tx_hz; r.rx_mode=dial.rx_mode; r.tx_mode=dial.tx_mode;
        r.tone_tenths_hz=dial.tone_tenths_hz;
        r.bandwidth_hz=dial.bandwidth_hz;
        r.noise_db=noise;
        if(planned_power || !(r.power_w>0))r.power_w=dial.power_w;
        in.listening=capturing;
        in.transmitting=ptt;
        if(ptt && r.tx_site_valid) {
            r.latitude=r.tx_latitude; r.longitude=r.tx_longitude;
            r.altitude_m=r.tx_altitude_m; r.site_valid=1;
        }
        output_id=capture_id;
        if(writing) {
            in.samples=tx;
            writing=false;
            ready.notify_all();
        }
        return e;
    }
    void deliver(const Input& in,const Reception& result) {
        std::lock_guard guard(lock);
        if(result.epoch!=generation)readable=false;
        generation=result.epoch;
        rate=result.rate;
        time=result.utc+interval;
        if(in.listening && capturing && output_id==capture_id) {
            if(!in.transmitting)source=result.output.source;
            rx=result.output.samples;
            if(speaker&&!in.transmitting&&!speaker->failed())speaker->push(rx,in.radio,result.rate);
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
               r.format!=version || r.sequence!=seq || !valid_rate(r.rate) ||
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
        auto scene=std::make_unique<Scene>();
        auto deadline=Clock::now();
        double origin=system_utc();
        std::uint64_t frames=0;
        unsigned previous=1;
        std::array<Input,max_stations> inputs{};
        std::array<Output,max_stations> outputs{};
        while(!token.stop_requested()) {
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
            if(reset.exchange(false)) {
                origin=system_utc();
                frames=0;
                ++generation;
                scene=std::make_unique<Scene>();
            }
            const unsigned speed=requested;
            if(previous!=speed) {
                deadline=Clock::now();
                previous=speed;
            }
            const double utc=origin+double(frames)/sample_rate;
            std::fill_n(outputs.begin(),count,Output{});
            if(std::any_of(inputs.begin(),inputs.begin()+count,
                           [](auto& i){return i.listening || i.transmitting;}))
                scene->mix({inputs.data(),count},{outputs.data(),count},utc);
            for(std::size_t j=0;j<count;++j) {
                const auto& in=inputs[j];
                Reception r{};
                r.utc=utc; r.epoch=generation; r.rate=speed; r.output=outputs[j];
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
            // No catch-up burst after a receiver has exerted backpressure.
            if(deadline+tick<now)deadline=now;
            if(deadline>now+50us || (deadline>now && frames%(block_size*16)==0))
                std::this_thread::sleep_until(deadline);
        }
    }
public:
    explicit Station(std::unique_ptr<Channel> parent) : child(bool(parent)),upstream(std::move(parent)) {}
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
    }
    void close() noexcept {
        ended=true;
        worker.request_stop();
        ready.notify_all();
        if(worker.joinable())worker.join();
        speaker.reset();
        upstream.reset();
        for(auto& peer:peers)peer.pipe.reset();
        for(auto& pipe:pending)pipe.reset();
        population=0;
    }
    void monitor(std::string device) {
        std::lock_guard guard(lock);
        try {speaker=std::make_unique<Speaker>(std::move(device));}
        catch(const std::exception&){speaker_unavailable=true;}
    }
    bool monitor_failed() const {
        std::lock_guard guard(lock);
        return speaker_unavailable||(speaker&&speaker->failed());
    }
    void launch() {
        if(child || ended)throw std::runtime_error("Select a running virtual host first.");
        std::lock_guard guard(joining);
        if(population>=max_stations-1)throw std::runtime_error("Seven virtual guests are already connected.");
        for(auto& pipe:pending)if(!pipe) {
            pipe=Channel::launch();
            ++population;
            return;
        }
    }
    bool guest() const noexcept override {return child;}
    bool disconnected() const noexcept {return ended;}
    std::size_t guests() const noexcept {return population;}
    unsigned speed() const noexcept override {return rate;}
    double utc() const noexcept override {return time;}
    std::uint64_t epoch() const noexcept override {return generation;}
    int noise_db() const noexcept {return noise;}
    virtual_radio::Source origin() const noexcept {return source;}
    void set_noise(int db) {noise=db;}
    void change_speed(unsigned factor) {
        if(child)return;
        if(requested.exchange(factor)!=1 && factor==1) {
            std::lock_guard guard(lock);
            readable=false;
            reset=true;
        }
        ready.notify_all();
    }
    void configure(const Radio& values) {
        std::lock_guard guard(lock);
        settings=values;
    }
    void tune(const satellite::RigPlan& p) override {
        using P=satellite::RigProfile;
        std::lock_guard guard(lock);
        const auto profile=p.profile;
        dial.rx_hz=p.legacy_if_hz>0?p.legacy_if_hz:p.rx_dial_hz;
        dial.tx_hz=p.tx_dial_hz>0?p.tx_dial_hz:p.rx_dial_hz;
        dial.rx_mode=p.legacy_if_hz>0 || profile==P::tunnel_if?Mode::if12:
            profile==P::console_lsb?Mode::lsb:
            profile==P::console_am || profile==P::time_am?Mode::am:
            profile==P::console_fm || profile==P::quiet || profile==P::fm_voice ||
            (profile==P::tunnel_fm_data && !p.wide_rx)?Mode::fm:Mode::usb;
        dial.tx_mode=profile==P::matrix_fm_data || profile==P::tunnel_fm_data ||
            profile==P::fm_voice || profile==P::console_fm?Mode::fm:
            profile==P::console_am?Mode::am:
            profile==P::console_lsb || (profile==P::data && p.tx_lsb)?Mode::lsb:Mode::usb;
        dial.bandwidth_hz=dial.rx_mode==Mode::if12?20000:
            dial.rx_mode==Mode::fm?12000:p.wide_rx?3600:3000;
        dial.tone_tenths_hz=p.tone_tenths_hz;
        planned_power=p.tx_power_watts.has_value();
        dial.power_w=p.tx_power_watts.value_or(10.);
    }
    void key(bool on) override {
        std::lock_guard guard(lock);
        ptt=on;
        if(!on)writing=streaming=false;
        ready.notify_all();
    }
    bool keyed() const override {std::lock_guard guard(lock);return ptt && !ended;}
    bool begin_playback() override {
        std::lock_guard guard(lock);
        if(!ptt || ended || playing)return false;
        playing=true;
        return true;
    }
    void end_playback() override {
        std::lock_guard guard(lock);
        playing=streaming=false;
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
void start(std::unique_ptr<Channel> channel) {
    if(active())throw std::runtime_error("A virtual station is already running.");
    auto s=std::make_shared<Station>(std::move(channel));
    s->start();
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
void start_host() {start({});}
void start_guest() {start(Channel::accept_guest());}
void launch_guest() {
    if(auto s=current())s->launch();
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
void set_noise_db(int db) {
    if(!valid_noise(db))throw std::invalid_argument("Invalid virtual added noise");
    if(auto s=current())s->set_noise(db);
}
void configure(const Radio& r) {
    if(auto s=current();s && valid(Input{.radio=r}))s->configure(r);
}
void monitor(std::string device) {
    if(auto s=current();s&&!device.empty())s->monitor(std::move(device));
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
