#include "pass_recording.hpp"

#include "datapump/satellite/storage.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <iomanip>
#include <limits>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace datapump::gui::tunnel_ui {
namespace {
using Clock=std::chrono::system_clock;
constexpr std::size_t max_samples=48'000;
// Retain the previous 64 one-second blocks' PCM budget. A 20 ms USB or
// virtual callback must not exhaust it after only 1.28 s. Cap metadata
// separately, including the case of one-sample blocks.
constexpr std::size_t queued_sample_limit=64*max_samples,queued_block_limit=1024;
constexpr std::uint64_t max_total_samples=48'000ULL*900;
constexpr std::size_t max_line=2048;
constexpr std::size_t queued_text_limit=2048*max_line;
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);

std::string clean(std::string_view s,std::size_t max) {
    std::string out;
    out.reserve(std::min(max,s.size()));
    for(unsigned char c:s) {
        if(out.size()>=max)break;
        out.push_back(c=='\n'||c=='\r'||c=='\t'? ' ':c<32?'?':char(c));
    }
    return out;
}

std::string event_field(std::string_view s) {
    std::string out;
    out.reserve(std::min<std::size_t>(s.size(),max_line));
    static constexpr char hex[]="0123456789abcdef";
    for(unsigned char c:s) {
        if(out.size()+4>max_line)break;
        if(c=='\\')out+="\\\\";
        else if(c=='\t')out+="\\t";
        else if(c=='\n')out+="\\n";
        else if(c=='\r')out+="\\r";
        else if(c<32||c==127) {out+="\\x";out+=hex[c>>4];out+=hex[c&15];}
        else out.push_back(char(c));
    }
    return out;
}

std::filesystem::path create_run_directory(std::filesystem::path requested) {
    if(!requested.empty()) {
        if(!std::filesystem::create_directory(requested))
            throw std::runtime_error("Pass recording path already exists or cannot be created: "+requested.string());
        return requested;
    }
    const auto root=datapump::satellite::prediction_directory().parent_path()/"tunnel-passes";
    std::filesystem::create_directories(root);
    const auto micros=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count();
    static std::atomic_uint serial{};
    for(unsigned tries=0;tries<100;++tries) {
        const auto path=root/("pass-"+std::to_string(micros)+"-"+std::to_string(serial.fetch_add(1)));
        if(std::filesystem::create_directory(path))return path;
    }
    throw std::runtime_error("Cannot reserve an exclusive pass recording directory");
}
}

struct PassRecording::Impl {
    struct Audio {
        std::uint64_t sequence{};
        double utc{},dial{};
        std::string mode;
        bool discontinuity{};
        std::vector<float> samples;
        Correction correction;
        std::optional<FieldSearch::Projection> view;
    };
    struct Event {std::uint64_t sequence{};double utc{};std::string text;};
    using Item=std::variant<Audio,Event>;

    const std::filesystem::path dir;
    mutable std::mutex mutex;
    std::condition_variable ready;
    std::deque<Item> queue;
    std::thread writer;
    std::uint64_t next_sequence=0,dropped_audio=0,dropped_events=0,samples_submitted=0,
                  events_submitted=0,queued_blocks=0,queued_samples=0,queued_text=0;
    std::atomic_uint64_t samples_written{0};
    std::uint64_t dropped_samples=0;
    double first_drop_utc=0,last_drop_utc=0;
    bool force_gap=false,closing=false,finished=false,failed=false,summary_written=false;
    std::string error;

    explicit Impl(std::filesystem::path path):dir(create_run_directory(std::move(path))) {
        std::ofstream events(dir/"events.log",std::ios::binary|std::ios::out);
        std::ofstream map(dir/"capture.tsv",std::ios::binary|std::ios::out);
        std::ofstream audio(dir/"capture.f32le",std::ios::binary|std::ios::out);
        if(!events||!map||!audio)throw std::runtime_error("Cannot create pass recording files in "+dir.string());
        events<<"seq\tutc\tdetail\n";
        map<<"seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples\tstart_hz\tend_hz"
              "\tview_utc\tview_samples\tview_offset_hz\tview_start_hz\tview_end_hz\n";
        if(!events||!map||!audio)throw std::runtime_error("Cannot initialize pass recording files in "+dir.string());
        writer=std::thread([this]{run();});
    }

    void fail(std::string message) noexcept {
        std::lock_guard lock(mutex);
        failed=true;
        try {error=std::move(message);}catch(...){}
        queue.clear();
        closing=true;
        ready.notify_all();
    }

    template<class T> void write_item(std::ofstream& audio,std::ofstream& map,
                                       std::ofstream& events,T&& item) {
        if constexpr(std::is_same_v<std::remove_cvref_t<T>,Audio>) {
            if(samples_written.load()+item.samples.size()>max_total_samples)
                throw std::runtime_error("Pass recording reached the 900 second audio bound");
            const auto offset=samples_written.load();
            if constexpr(std::endian::native==std::endian::little) {
                audio.write(reinterpret_cast<const char*>(item.samples.data()),
                            std::streamsize(item.samples.size()*sizeof(float)));
            } else {
                std::vector<char> bytes(item.samples.size()*sizeof(float));
                for(std::size_t i=0;i<item.samples.size();++i) {
                    const auto bits=std::bit_cast<std::uint32_t>(item.samples[i]);
                    for(unsigned b=0;b<4;++b)bytes[i*4+b]=char((bits>>(8*b))&255);
                }
                audio.write(bytes.data(),std::streamsize(bytes.size()));
            }
            map<<item.sequence<<'\t'<<std::setprecision(17)<<item.utc<<'\t'<<item.dial<<'\t'
               <<item.mode<<'\t'<<(item.discontinuity?1:0)<<'\t'<<offset<<'\t'<<item.samples.size();
            if(item.correction)map<<'\t'<<item.correction->first<<'\t'<<item.correction->second;
            else map<<"\t-\t-";
            if(item.view) {
                const auto& v=*item.view;
                map<<'\t'<<v.utc<<'\t'<<v.count<<'\t'<<v.offset<<'\t'<<v.first<<'\t'<<v.last;
            } else map<<"\t-\t-\t-\t-\t-";
            map<<'\n';
            samples_written.fetch_add(item.samples.size());
        } else {
            events<<item.sequence<<'\t'<<std::setprecision(17)<<item.utc
                  <<'\t'<<event_field(item.text)<<'\n';
        }
        if(!audio||!map||!events)throw std::runtime_error("Pass recording disk write failed");
    }

    void run() noexcept {
        try {
            std::ofstream audio(dir/"capture.f32le",std::ios::binary|std::ios::app);
            std::ofstream map(dir/"capture.tsv",std::ios::binary|std::ios::app);
            std::ofstream events(dir/"events.log",std::ios::binary|std::ios::app);
            if(!audio||!map||!events)throw std::runtime_error("Pass recording files cannot be reopened");
            for(;;) {
                Item item;
                {
                    std::unique_lock lock(mutex);
                    ready.wait(lock,[&]{return closing||!queue.empty();});
                    if(queue.empty()&&closing) {
                        if(!summary_written&&(dropped_audio||dropped_events)) {
                            Event loss;
                            loss.sequence=next_sequence++;
                            loss.utc=std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
                            std::ostringstream detail;
                            detail<<"capture_summary dropped_audio_blocks="<<dropped_audio
                                  <<" dropped_audio_samples="<<dropped_samples
                                  <<" dropped_events="<<dropped_events;
                            if(dropped_audio&&dropped_samples)
                                detail<<" first_audio_utc="<<std::setprecision(17)<<first_drop_utc
                                      <<" last_audio_utc="<<last_drop_utc;
                            loss.text=detail.str();
                            summary_written=true;
                            lock.unlock();write_item(audio,map,events,std::move(loss));
                            continue;
                        }
                        break;
                    }
                    item=std::move(queue.front());queue.pop_front();
                    if(const auto* block=std::get_if<Audio>(&item)) {
                        --queued_blocks;
                        queued_samples-=block->samples.size();
                    } else queued_text-=std::get<Event>(item).text.size();
                }
                std::visit([&](auto&& x){write_item(audio,map,events,std::move(x));},std::move(item));
            }
            audio.flush();map.flush();events.flush();
            if(!audio||!map||!events)throw std::runtime_error("Pass recording flush failed");
        } catch(const std::exception& ex) {fail(ex.what());}
        catch(...) {fail("Unknown pass recording writer failure");}
    }

    void audio_block(double utc,double dial,std::string_view mode,bool gap,
                     std::span<const float> pcm,Correction correction,
                     std::optional<FieldSearch::Projection> view) noexcept {
        const bool invalid_correction=correction&&(mode=="FM-D"||
            !valid_audio_ramp(mode=="IF"||mode=="IF-inverted",correction->first,correction->second));
        const bool invalid_view=view&&(!correction||(mode!="IF"&&mode!="IF-inverted")||
            !std::isfinite(view->utc)||!view->count||view->count>84'000||
            !(std::abs(view->offset)<=4000.&&std::abs(view->first)<=500.&&std::abs(view->last)<=500.));
        if(!std::isfinite(utc)||!std::isfinite(dial)||mode.empty()||pcm.empty()||
           invalid_correction||invalid_view||pcm.size()>max_samples) {std::lock_guard lock(mutex);++dropped_audio;force_gap=true;
            if(!dropped_samples&&std::isfinite(utc))first_drop_utc=utc;
            last_drop_utc=utc;dropped_samples+=pcm.size();return;}
        for(float x:pcm)if(!std::isfinite(x)||std::abs(x)>1.e6f) {
            std::lock_guard lock(mutex);++dropped_audio;force_gap=true;
            if(!dropped_samples)first_drop_utc=utc;
            last_drop_utc=utc;dropped_samples+=pcm.size();return;
        }
        try {
            Audio block;block.utc=utc;block.dial=dial;block.mode=clean(mode,32);
            block.correction=correction;block.view=view;
            block.samples.assign(pcm.begin(),pcm.end());
            std::unique_lock lock(mutex);
            if(closing||failed||queued_blocks>=queued_block_limit||
               queued_samples+pcm.size()>queued_sample_limit||
               samples_submitted+pcm.size()>max_total_samples) {
                ++dropped_audio;force_gap=true;
                if(!dropped_samples)first_drop_utc=utc;
                last_drop_utc=utc;dropped_samples+=pcm.size();return;
            }
            block.sequence=next_sequence++;
            const bool prior_loss=std::exchange(force_gap,false);
            block.discontinuity=gap||prior_loss;
            queue.emplace_back(std::move(block));
            samples_submitted+=pcm.size();
            queued_samples+=pcm.size();
            ++queued_blocks;
            lock.unlock();ready.notify_one();
        } catch(...) {std::lock_guard lock(mutex);++dropped_audio;force_gap=true;
            if(!dropped_samples)first_drop_utc=utc;
            last_drop_utc=utc;dropped_samples+=pcm.size();}
    }
    void event_text(double utc,std::string_view s) noexcept {
        try {
            Event e;e.utc=utc;e.text.assign(s.substr(0,max_line));
            std::unique_lock lock(mutex);
            if(closing||failed||events_submitted>=event_limit||!std::isfinite(utc)||
               e.text.size()>queued_text_limit-queued_text) {
                ++dropped_events;return;
            }
            e.sequence=next_sequence++;queue.emplace_back(std::move(e));
            queued_text+=std::get<Event>(queue.back()).text.size();
            ++events_submitted;
            lock.unlock();ready.notify_one();
        } catch(...) {std::lock_guard lock(mutex);++dropped_events;}
    }
    std::string summary() const {
        std::lock_guard lock(mutex);
        std::ostringstream out;
        out<<"Pass recording "<<(failed?"failed":finished?"saved":"active")<<" · "<<dir.string()
           <<" · "<<samples_written.load()<<" samples ("<<std::fixed<<std::setprecision(1)
           <<double(samples_written.load())/48000<<" s)";
        if(dropped_audio)out<<" · "<<dropped_audio<<" audio blocks missing";
        if(dropped_events)out<<" · "<<dropped_events<<" event rows missing";
        if(failed)out<<" · "<<error;
        return out.str();
    }
    std::string close() {
        {
            std::lock_guard lock(mutex);
            if(!closing)closing=true;
        }
        ready.notify_all();
        if(writer.joinable())writer.join();
        std::lock_guard lock(mutex);finished=true;
        return summary_unlocked();
    }
    std::string summary_unlocked() const {
        std::ostringstream out;
        out<<"Pass recording "<<(failed?"failed":"saved")<<" · "<<dir.string()
           <<" · "<<samples_written.load()<<" samples ("<<std::fixed<<std::setprecision(1)
           <<double(samples_written.load())/48000<<" s)";
        if(dropped_audio)out<<" · "<<dropped_audio<<" audio blocks missing";
        if(dropped_events)out<<" · "<<dropped_events<<" event rows missing";
        if(failed)out<<" · "<<error;
        return out.str();
    }
};

PassRecording::PassRecording(std::filesystem::path path):impl_(std::make_unique<Impl>(std::move(path))){}
PassRecording::~PassRecording(){if(impl_)try{(void)impl_->close();}catch(...){}}
void PassRecording::audio(double utc,double dial,std::string_view mode,bool gap,
                          std::span<const float> pcm,Correction correction,
                          std::optional<FieldSearch::Projection> view) noexcept {
    impl_->audio_block(utc,dial,mode,gap,pcm,correction,view);
}
void PassRecording::event(std::string_view line) noexcept {
    impl_->event_text(std::chrono::duration<double>(Clock::now().time_since_epoch()).count(),line);
}
void PassRecording::event(double utc,std::string_view line) noexcept {impl_->event_text(utc,line);}
std::string PassRecording::status() const {return impl_->summary();}
std::string PassRecording::finish(){return impl_->close();}
const std::filesystem::path& PassRecording::directory() const noexcept{return impl_->dir;}

} // namespace datapump::gui::tunnel_ui
