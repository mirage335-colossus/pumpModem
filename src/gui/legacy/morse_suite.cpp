#include "morse_suite.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "../executable_checksum.hpp"
#include "../ui_contract.hpp"
#include "datapump/received_text.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace datapump::gui::legacy_ui {
namespace {
constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr std::int64_t rate=legacy::sample_rate;
constexpr std::size_t limit=ui::legacy_suite_log_byte_limit;
}
void MorseSuiteLog::start(unsigned pitch,bool repeat,std::string settings,
                          std::optional<std::uint64_t> prior_loss_segment,bool simulation) {
    const auto revision=revision_;
    *this=MorseSuiteLog{};
    revision_=revision+1;
    pitch_=pitch;repeat_=repeat;prior_loss_segment_=prior_loss_segment;simulation_=simulation;
    const auto checksum=executable_sha256();
    using namespace std::chrono;
    const auto now=floor<seconds>(virtual_radio::now());
    const auto day=floor<days>(now);
    const year_month_day date{day};
    const hh_mm_ss time{now-day};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"Data Pump " DATAPUMP_VERSION " | Morse "<<(simulation?"Simulation":"Live RX")<<" | "
       <<(repeat?"Test to Fail (failures only)":"Single run")
       <<"\nStarted "<<std::setfill('0')<<int(date.year())<<'-'<<std::setw(2)<<unsigned(date.month())
       <<'-'<<std::setw(2)<<unsigned(date.day())<<' '<<std::setw(2)<<time.hours().count()
       <<':'<<std::setw(2)<<time.minutes().count()<<':'<<std::setw(2)<<time.seconds().count()<<" UTC"
       <<"\nExecutable SHA-256  "<<(checksum.empty()?"Unavailable":checksum)
       <<"\n"<<settings.substr(0,1024)<<"\nSidetone "<<pitch<<" Hz | Morse RX within +/-30 Hz"
       <<"\nTimes in ms from first scheduled mark of each alphabet. RX text is untrusted, filtered radio data.\n";
    if(prior_loss_segment_)out<<"Live RX had a loss warning before this test in segment "<<*prior_loss_segment_<<".\n";
    header_=std::move(out).str();
}
void MorseSuiteLog::begin_round(std::span<const legacy::MorseAlphabetWindow> windows,
                                std::optional<std::uint64_t> seed) {
    cases_.clear();
    for(const auto& window:windows)cases_.push_back({window,{}});
    next_=0;segment_.reset();seed_=seed;++round_;++revision_;
}
void MorseSuiteLog::simulation_time(std::uint64_t samples,double seconds) {
    if(!simulation_||seconds<=0)return;
    const auto duration=static_cast<double>(samples)/rate;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<std::fixed<<std::setprecision(2)<<"Round "<<round_<<" | "<<duration
       <<" s simulated in "<<seconds<<" s ("<<duration/seconds<<"x real time)\n";
    timing_=std::move(out).str();++revision_;
}
std::string MorseSuiteLog::received() const {
    if(cases_.empty())return {};
    // During the two-second scoring delay the next speed may already be audible.
    auto i=cases_.size()-1;
    while(i>next_&&cases_[i].marks.empty())--i;
    const auto& c=cases_[i];
    std::string copy;
    for(const auto& mark:c.marks)copy+=mark.text;
    std::erase(copy,' ');
    if(copy.empty())return i<next_?"No Morse decoded":std::string{};
    return std::to_string(c.window.wpm)+" WPM · "+copy.substr(0,4000);
}
void MorseSuiteLog::observe(const legacy::MonitorSnapshot& snapshot,Clock::time_point playback) {
    if(complete()||error_||!ending_.empty())return;
    // The monitor keeps its warning across healthy blocks. Each new loss
    // advances the physical capture segment even if that warning was set.
    if(!snapshot.loss)prior_loss_segment_.reset();
    else if(prior_loss_segment_!=snapshot.capture_segment) {
        interrupt("Live RX loss or overrun. "+snapshot.status,false);return;
    }
    if(segment_&&(*segment_!=snapshot.capture_segment||*segment_!=snapshot.segment)) {
        interrupt("Live RX capture changed",false);return;
    }
    if(!snapshot.sample_origin||snapshot.capture_segment!=snapshot.segment)return;
    const auto delta=std::chrono::duration<double>(*snapshot.sample_origin-playback).count();
    const auto offset=static_cast<std::int64_t>(std::llround(delta*rate));
    if(offset+static_cast<std::int64_t>(snapshot.sample_end)<0)return;
    if(!segment_) {
        segment_=snapshot.segment;
        if(offset>static_cast<std::int64_t>(cases_.front().window.begin)) {
            interrupt("Live RX started after the first mark",false);return;
        }
    }
    for(const auto& d:snapshot.detections) {
        const double hz=d.config.carrier_hz;
        if(d.observation||d.sos||d.config.mode!=legacy::Mode::morse||!std::isfinite(hz)||
           std::abs(hz-pitch_)>30||!d.sample_end||d.text.empty())continue;
        const auto at=offset+static_cast<std::int64_t>(d.sample_end);
        // The shortest inter-rate gap is 1.48 s. Split it in the middle
        // so delayed publication cannot move a mark into the next rate.
        for(std::size_t i=next_;i<cases_.size();++i) {
            auto& c=cases_[i];
            const auto begin=static_cast<std::int64_t>(c.window.begin);
            const auto left=i?static_cast<std::int64_t>(cases_[i-1].window.end+c.window.begin)/2:begin;
            const auto right=i+1<cases_.size()?static_cast<std::int64_t>(c.window.end+cases_[i+1].window.begin)/2:
                static_cast<std::int64_t>(c.window.end)+rate;
            if(at<left)break;
            if(at>=right)continue;
            if(c.marks.size()>=512||d.text.size()>4096-c.bytes)c.overflow=true;
            else {
                c.marks.push_back({hz,at-begin,received_row_text(d.text)});
                c.bytes+=d.text.size();
                if(!repeat_)++revision_;
            }
            break;
        }
    }
    // PCM is published *after* the browser has consumed the block.
    // Do not substitute playback progress, GUI time or the speaker samples.
    const auto processed=offset+static_cast<std::int64_t>(snapshot.sample_end);
    while(next_<cases_.size()&&processed>=static_cast<std::int64_t>(cases_[next_].window.end)+2*rate)
        finish(cases_[next_++]);
    if(complete())++completed_;
}
void MorseSuiteLog::finish(const Case& c,std::string_view interrupted,bool stopped) {
    std::string received,wire;
    std::optional<double> first_hz;
    bool multiple=false;
    for(const auto& mark:c.marks) {
        wire+=mark.text;
        if(mark.text.find_first_not_of(' ')==mark.text.npos)continue;
        if(!first_hz)first_hz=mark.hz;
        if(mark.hz!=*first_hz)multiple=true;
    }
    received=wire;
    std::erase(received,' ');
    const bool pass=received==alphabet&&!multiple&&!c.overflow;
    ++revision_;
    if(interrupted.empty()) {
        if(pass)++passed_;else ++failed_;
        if(pass&&repeat_)return;
    } else if(stopped&&repeat_)return;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"\nRound "<<round_<<" | "<<c.window.wpm<<" WPM | "
       <<(interrupted.empty()?(pass?"PASS":"FAIL"):(stopped?"STOPPED":"ERROR"));
    if(seed_)out<<" | channel seed "<<*seed_;
    else if(segment_)out<<" | segment "<<*segment_;
    if(!pass&&interrupted.empty()) {
        if(c.overflow)out<<" | observation limit reached";
        else if(multiple)out<<" | multiple Morse tracks";
        else if(received.empty())out<<" | no Morse decoded";
        else out<<" | first difference at letter "<<1+(std::mismatch(alphabet.begin(),alphabet.end(),
                   received.begin(),received.end()).first-alphabet.begin());
    }
    out<<"\nExpected  "<<alphabet<<"\nReceived  "<<(received.empty()?"(none)":received)<<'\n';
    if(!wire.empty()) {
        out<<(simulation_?"Sim RX    [":"Live RX   [")<<wire<<"]";
        std::optional<double> last;
        unsigned column=0;
        for(const auto& mark:c.marks) {
            if(mark.hz!=last||column==6) {
                out<<"\n"<<std::fixed<<std::setprecision(2)<<mark.hz<<" Hz";
                last=mark.hz;column=0;
            }
            out<<"  "<<std::lround(mark.offset*1000./rate)<<" ["<<mark.text<<"]";
            ++column;
        }
        out<<'\n';
    }
    append(std::move(out).str());
}
void MorseSuiteLog::interrupt(std::string reason,bool stopped) {
    if(!ending_.empty())return;
    error_=!stopped;
    ending_=std::string(stopped?"Stopped":"ERROR")+" | "+received_row_text(reason.substr(0,512));
    if(!complete())finish(cases_[next_],ending_,stopped);
    ++revision_;
}
void MorseSuiteLog::append(std::string entry) {
    // Reserve space for the live 4096-byte preview, build, settings and
    // totals. Never crop a completed case.
    constexpr auto budget=limit-8192;
    if(entry.size()>budget) {++omitted_;return;}
    while(bytes_+entry.size()>budget) {
        bytes_-=entries_.front().size();entries_.pop_front();++omitted_;
    }
    bytes_+=entry.size();entries_.push_back(std::move(entry));
}
std::string MorseSuiteLog::totals() const {
    auto result=std::to_string(passed_)+" passed · "+std::to_string(failed_)+" failed";
    if(omitted_)result+=" · "+std::to_string(omitted_)+" omitted";
    return result;
}
std::string MorseSuiteLog::text() const {
    std::string log=header_;
    for(const auto& entry:entries_)log+=entry;
    if(!repeat_&&!complete()&&ending_.empty()) {
        const auto& c=cases_[next_];
        log+="\nCollecting "+std::to_string(c.window.wpm)+(simulation_?" WPM | Sim RX  [":" WPM | Live RX  [");
        for(const auto& mark:c.marks)log+=mark.text;
        log+="]\n";
    }
    log+="\n"+std::to_string(completed_)+(completed_==1?" round":" rounds")+" complete · "+totals()+"\n";
    log+=timing_;
    if(!ending_.empty())log+=ending_+"\n";
    return log;
}
}
