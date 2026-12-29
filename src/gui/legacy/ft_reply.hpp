#pragma once
#include "ft_slots.hpp"
#include "datapump/received_text.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace datapump::gui::legacy_ui {
// A bounded set of recent receive gestures. Selecting an entry changes tuning
// and parity only. A message is never copied into the transmit draft.
class FtReplies {
public:
    struct Entry {
        std::string id,label;
        legacy::Config config;
        legacy::FtParity parity;
        std::chrono::system_clock::time_point boundary,expires;
        std::string text;
        bool corrected;
        std::uint64_t sequence;
    };
    void clear() {entries_.clear();capture_=0;mode_.reset();}
    void update(const legacy::MonitorSnapshot& snapshot,std::optional<legacy::Mode> mode,
                std::string_view own_call,std::chrono::system_clock::time_point now) {
        if(!mode||!legacy::is_ft(*mode)||!snapshot.active||snapshot.loss||!snapshot.capture_segment) {
            clear();return;
        }
        if(capture_!=snapshot.capture_segment||mode_!=mode)clear();
        capture_=snapshot.capture_segment;mode_=mode;
        std::erase_if(entries_,[&](const auto& e){
            return now>=e.expires||now<e.boundary||is_own(parse(e.text).sender,own_call);
        });
        // A busy pass can fill the menu in one slot. Retain addressed exchanges
        // ahead of other calls, newest received period first in each group.
        // A corrected copy keeps the same selection ID and arrival order.
        const auto priority=[&](const Entry& e){
            const auto first=std::string_view(e.text).substr(0,e.text.find(' '));
            return std::tuple{!general_call(first)&&is_own(first,own_call),e.boundary,e.sequence};
        };
        if(own_call!=last_call_) {
            last_call_=own_call;
            std::ranges::sort(entries_,std::ranges::greater{},priority);
        }
        if(snapshot.segment!=snapshot.capture_segment)return;
        for(const auto& detection:snapshot.detections) {
            const auto& config=detection.config;
            if(config.mode!=*mode||config.historical_search||detection.observation||
               detection.if_offset_hz!=0||!detection.sample_end||!detection.ft_start_utc||
               !std::isfinite(config.carrier_hz))continue;
            try {legacy::validate(config);}catch(const std::invalid_argument&){continue;}
            const auto exchange=parse(detection.text);
            if(exchange.sender.empty()||is_own(exchange.sender,own_call))continue;
            using namespace std::chrono;
            const auto estimate=*detection.ft_start_utc-legacy::FtSlot::offset(*mode);
            const auto boundary=legacy::FtSlot::boundary_at(*mode,estimate+legacy::FtSlot::period(*mode)/2);
            const auto expires=boundary+2*legacy::FtSlot::period(*mode);
            if(abs(estimate-boundary)>seconds(1)||now<*detection.ft_start_utc||now>=expires)continue;
            const auto parity=legacy::FtSlot::parity(*mode,boundary)==legacy::FtParity::even?
                legacy::FtParity::odd:legacy::FtParity::even;
            auto old=std::ranges::find_if(entries_,[&](const auto& e){
                return e.text==detection.text&&e.boundary==boundary&&
                    std::abs(e.config.carrier_hz-config.carrier_hz)<31.25;
            });
            if(old!=entries_.end()&&(!detection.ft_corrected||old->corrected))continue;
            const auto sequence=old==entries_.end()?++serial_:old->sequence;
            auto label="Tune / reply "+ft_slot_label(*mode,boundary,"")+" / "+
                std::to_string(std::lround(config.carrier_hz))+" Hz / "+received_row_text(detection.text);
            // '+' is filtered in received rows. Render the parsed report with
            // application-owned words and numbers, keeping the row restricted.
            if(exchange.report) {
                const auto db=*exchange.report;
                label+=db<0?" / report minus ":" / report plus ";
                label+=std::to_string(std::abs(db))+" dB";
            }
            Entry entry{"reply-"+std::to_string(sequence),std::move(label),config,parity,boundary,
                        expires,detection.text,detection.ft_corrected,sequence};
            if(old!=entries_.end())*old=std::move(entry);
            else {
                const auto at=std::ranges::lower_bound(entries_,priority(entry),std::ranges::greater{},priority);
                entries_.insert(at,std::move(entry));
                if(entries_.size()>16)entries_.pop_back();
            }
        }
    }
    const auto& entries() const {return entries_;}
    std::optional<Entry> select(std::string_view id,std::chrono::system_clock::time_point now,
                                std::string_view own_call={}) const {
        const auto e=std::ranges::find(entries_,id,&Entry::id);
        if(e==entries_.end()||now<e->boundary||now>=e->expires||is_own(parse(e->text).sender,own_call))return {};
        return *e;
    }
private:
    static bool is_own(std::string_view call,std::string_view own_call) {
        return !own_call.empty()&&call.size()==own_call.size()&&
            std::equal(call.begin(),call.end(),own_call.begin(),
                [](char a,char b){return a==(b>='a'&&b<='z'?b-'a'+'A':b);});
    }
    static bool general_call(std::string_view first) {
        return first=="CQ"||first=="QRZ"||first=="DE";
    }
    struct Exchange {
        std::string_view sender;
        std::optional<int> report{};
    };
    // Standard CQ and addressed exchanges identify the sender in their
    // second field. Keep unsupported/free-form text out of this shortcut.
    static Exchange parse(std::string_view text) {
        if(text.empty()||text.size()>64||text.back()==' ')return {};
        std::vector<std::string_view> words;
        for(std::size_t p=0;p<text.size();) {
            const auto end=text.find(' ',p);
            if(end==p)return {};
            words.push_back(text.substr(p,end==text.npos?text.size()-p:end-p));
            if(words.size()>4)return {};
            if(end==text.npos)break;
            p=end+1;
        }
        const auto call=[](std::string_view word) {
            if(word.size()<3||word.size()>15||word.front()=='/'||word.back()=='/')return false;
            bool digit=false,suffix=false;char previous=0;
            for(char c:word) {
                if(c>='A'&&c<='Z') {if(digit)suffix=true;}
                else if(c>='0'&&c<='9')digit=true;
                else if(c!='/'||previous=='/')return false;
                else digit=false;
                previous=c;
            }
            return suffix;
        };
        if(words.size()==2&&general_call(words[0])&&call(words[1]))return {words[1]};
        if(words.size()<3)return {};
        std::size_t sender=1;
        if(general_call(words[0])) {
            if(!call(words[1])) {
                if(words[0]!="CQ"||words.size()!=4)return {};
                const auto modifier=words[1];
                const bool letters=modifier.size()<=4&&std::all_of(modifier.begin(),modifier.end(),
                    [](char c){return c>='A'&&c<='Z';});
                const bool numbers=modifier.size()==3&&std::all_of(modifier.begin(),modifier.end(),
                    [](char c){return c>='0'&&c<='9';});
                if(!letters&&!numbers)return {};
                sender=2;
            }
        } else if(!call(words[0]))return {};
        if(!call(words[sender]))return {};
        auto tail=sender+1;
        if(tail<words.size()&&words[tail]=="R")++tail;
        if(tail+1!=words.size())return {};
        auto end=words[tail];
        const bool grid=end.size()==4&&end[0]>='A'&&end[0]<='R'&&end[1]>='A'&&end[1]<='R'&&
            end[2]>='0'&&end[2]<='9'&&end[3]>='0'&&end[3]<='9';
        const bool completion=end=="RR73"||end=="RRR"||end=="73";
        if(grid||completion)return {words[sender]};
        if(tail!=sender+1)return {};
        if(end.starts_with('R'))end.remove_prefix(1);
        if(end.size()!=3||(end[0]!='+'&&end[0]!='-')||
           end[1]<'0'||end[1]>'9'||end[2]<'0'||end[2]>'9')return {};
        const int magnitude=10*(end[1]-'0')+(end[2]-'0');
        if(magnitude>50||(magnitude==0&&end[0]=='-'))return {};
        return {words[sender],end[0]=='-'?-magnitude:magnitude};
    }
    std::deque<Entry> entries_;
    std::string last_call_;
    std::uint64_t serial_=0,capture_=0;
    std::optional<legacy::Mode> mode_;
};
}
