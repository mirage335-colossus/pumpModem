#pragma once
#include "ft_slots.hpp"
#include "datapump/received_text.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <stdexcept>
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
            const auto sender=sender_call(e.text);
            return now>=e.expires||now<e.boundary||own_sender(sender,own_call);
        });
        if(snapshot.segment!=snapshot.capture_segment)return;
        for(const auto& detection:snapshot.detections) {
            const auto& config=detection.config;
            if(config.mode!=*mode||config.historical_search||detection.observation||
               !detection.sample_end||!detection.ft_start_utc||!std::isfinite(config.carrier_hz))continue;
            try {legacy::validate(config);}catch(const std::invalid_argument&){continue;}
            const auto sender=sender_call(detection.text);
            if(sender.empty()||own_sender(sender,own_call))continue;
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
            const auto id=old==entries_.end()?"reply-"+std::to_string(++serial_):old->id;
            const auto label="Tune / reply "+ft_slot_label(*mode,boundary,"")+" / "+
                std::to_string(std::lround(config.carrier_hz))+" Hz / "+received_row_text(detection.text);
            Entry entry{id,label,config,parity,boundary,expires,detection.text,detection.ft_corrected};
            if(old!=entries_.end())*old=std::move(entry);
            else {entries_.push_front(std::move(entry));if(entries_.size()>16)entries_.pop_back();}
        }
    }
    const auto& entries() const {return entries_;}
    std::optional<Entry> select(std::string_view id,std::chrono::system_clock::time_point now,
                                std::string_view own_call={}) const {
        const auto e=std::ranges::find(entries_,id,&Entry::id);
        if(e==entries_.end()||now<e->boundary||now>=e->expires||own_sender(sender_call(e->text),own_call))return {};
        return *e;
    }
private:
    static bool own_sender(std::string_view sender,std::string_view own_call) {
        return !own_call.empty()&&sender.size()==own_call.size()&&
            std::equal(sender.begin(),sender.end(),own_call.begin(),
                [](char a,char b){return a==(b>='a'&&b<='z'?b-'a'+'A':b);});
    }
    // Standard CQ and addressed exchanges identify the sender in their
    // second field. Keep unsupported/free-form text out of this shortcut.
    static std::string_view sender_call(std::string_view text) {
        if(text.empty()||text.size()>64)return {};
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
        if(words.size()==2&&(words[0]=="CQ"||words[0]=="QRZ"||words[0]=="DE")&&call(words[1]))
            return words[1];
        if(words.size()<3)return {};
        std::size_t sender=1;
        if(words[0]=="CQ"||words[0]=="QRZ"||words[0]=="DE") {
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
        if(end.starts_with('R'))end.remove_prefix(1);
        const bool report=end.size()==3&&(end[0]=='+'||end[0]=='-')&&
            end[1]>='0'&&end[1]<='9'&&end[2]>='0'&&end[2]<='9';
        return grid||completion||report?words[sender]:std::string_view{};
    }
    std::deque<Entry> entries_;
    std::uint64_t serial_=0,capture_=0;
    std::optional<legacy::Mode> mode_;
};
}
