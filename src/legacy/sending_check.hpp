#pragma once
#include "datapump/legacy/practice.hpp"
#include "morse_timing.hpp"
#include <algorithm>
#include <deque>
#include <limits>
#include <utility>

namespace datapump::legacy::detail {
// Score completed, rendered marks on the UI owner. The cue advances by
// one expected character per attempt, even after a substitution. Silence
// alone cannot earn time, and playback never supplies a scoring event.
class SendingCheck {
    static constexpr std::uint64_t rate=8000;
    MorsePassage source_;
    std::uint64_t first_=0,begin_=0,end_=0,credited_=0;
    struct Start {std::uint64_t at;std::int64_t balance;};
    std::deque<Start> recent_;
    std::int64_t best_start_=std::numeric_limits<std::int64_t>::max();
    std::string marks_;
    bool bad_=false,previous_ok_=false;
    // Pace surplus in scaled dot units. A window meets the selected pace
    // if its final balance is at least its starting balance.
    std::int64_t balance(std::uint64_t at) const {
        return static_cast<std::int64_t>(credited_*60*rate)-
            static_cast<std::int64_t>((at-first_)*50*result.target_wpm);
    }
    void count_correct(std::uint64_t units) {
        constexpr auto minute=60*rate;
        if(result.clean_samples>=minute) {credited_+=units;return;}
        // An error-free slow start must not hide a later qualifying minute.
        // Keep only one minute of candidate character starts. Older ones
        // are all eligible, so the smallest balance suffices.
        recent_.push_back({begin_,balance(begin_)});
        credited_+=units;
        const auto now=balance(end_);
        while(!recent_.empty()&&end_-recent_.front().at>=minute) {
            best_start_=std::min(best_start_,recent_.front().balance);
            recent_.pop_front();
        }
        if(now>=best_start_)result.clean_samples=minute;
        else for(const auto& start:recent_) {
            if(end_-start.at<=result.clean_samples)break;
            if(now>=start.balance) {result.clean_samples=end_-start.at;break;}
        }
    }
public:
    MorseSendingReport result;
    SendingCheck(MorsePassage passage,unsigned target):source_(std::move(passage)) {
        result.active=true;
        result.target_wpm=target;
    }
    void mark(std::uint64_t begin,std::uint64_t end) {
        if(!result.active)return;
        const auto dot=source_.dot_samples;
        if(marks_.empty()) {
            begin_=begin;
            if(!end_)first_=begin;
            else {
                const auto gap=begin-end_;
                const bool word=!result.next||source_.text[result.next-1]==' ';
                bad_=((gap>=5*dot)!=word)||gap>14*dot;
            }
        } else if((begin-end_)*3<dot)bad_=true;
        const auto length=end-begin;
        if(length*3<dot||length>5*dot||marks_.size()>=8)bad_=true;
        if(marks_.size()<8)marks_+=length<2*dot?'.':'-';
        end_=end;
    }
    void finish_letter() {
        if(!result.active||!end_)return;
        const auto i=result.next;
        const auto span=source_.spans[i];
        const bool correct=!bad_&&marks_==morse_code(source_.text[i]);
        if(correct) {
            // PARIS has 50 dot units per standard word. Only correct
            // symbols and the gaps between consecutive matches earn credit.
            if(previous_ok_)credited_+=i&&source_.text[i-1]!=' '?3u:7u;
            count_correct((span.end-span.begin)/source_.dot_samples);
        } else {
            ++result.errors;
            recent_.clear();
            best_start_=std::numeric_limits<std::int64_t>::max();
        }
        previous_ok_=correct;
        result.elapsed_samples=end_-first_;
        result.wpm=double(credited_)*60*rate/(50*result.elapsed_samples);
        result.passed=result.elapsed_samples>=300*rate&&result.clean_samples>=60*rate&&balance(end_)>=0;
        if(result.passed)result.active=false;
        // Faster senders can reach the end before the five-minute mark.
        result.next=(i+1)%source_.text.size();
        if(source_.text[result.next]==' ')++result.next;
        marks_.clear();bad_=false;
    }
};
}
