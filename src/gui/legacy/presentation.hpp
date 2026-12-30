#pragma once
#include "../ui_contract.hpp"
#include "../text_policy.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/legacy/sos.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/received_text.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
namespace datapump::gui::legacy_ui {
// Session event serials preserve RX/TX order and survive bounded history trims.
// Draft progress is local bookkeeping: it never feeds any receiver or codec.
class TextPresentation {
public:
    static constexpr std::size_t transcript_limit=65536;
    bool has_sos() const {
        return std::any_of(spans_.begin(),spans_.end(),[](const auto& span){return span.sos;});
    }
    void submitted(std::string text,std::uint64_t transmission) {
        submitted_=std::move(text);transmission_=transmission;sent_=0;clear_prefix_=true;
    }
    void edited(std::string_view draft) {
        if(!draft.starts_with(std::string_view(submitted_).substr(sent_)))clear_prefix_=false;
    }
    bool set_shellcode_mode(bool enabled,ui::FieldState& transcript) {
        if(shellcode_mode_==enabled)return false;
        shellcode_mode_=enabled;
        render(transcript);
        return true;
    }
    void block_unsigned(bool value,ui::FieldState& transcript) {
        block_unsigned_=value;render(transcript);
    }
    // Keep event and record counters and draft progress monotonic. A TX
    // character may straddle the clear, including bytes still queued by Traffic.
    void clear_received(ui::FieldState& transcript) {
        restricted_transcript_.clear();shellcode_transcript_.clear();spans_.clear();
        pending_.clear();pending_key_.clear();discard_continuations_=true;
        render(transcript);
    }
    template<class Trusted>void refresh_trust(Trusted trusted,ui::FieldState& transcript) {
        bool changed=false;
        for(auto& span:spans_)if(!span.key.empty()&&!trusted(span.key)) {
            span.key.clear();changed=true;
        }
        if(changed)render(transcript);
    }
    bool update(const legacy::Snapshot& snapshot,ui::FieldState& transcript,ui::FieldState& draft) {
        bool changed=false;
        for(const auto& event:snapshot.events)if(event.serial>event_) {
            event_=event.serial;
            if(!event.transmitted) {
                // Received bytes never enter the UTF-8 decoder or a native
                // editor. Keep only the two bounded ASCII presentations.
                if(!pending_.empty()&&!pending_record_) {append_transmitted("\xEF\xBF\xBD");pending_.clear();}
                if(event.sos) {
                    // Render only local measurements. The sign of the SNR
                    // belongs to the UI, never to an unfiltered wire string.
                    const auto& match=*event.sos;
                    const auto label="\nMorse "+std::to_string(std::lround(match.carrier_hz))+
                        " Hz  SOS "+legacy::sos_snr_label(match.snr_db)+" "+
                        sos_time(match.received_at.value_or(virtual_radio::now()))+"\n";
                    span(false,{},label.size(),0,true);
                    restricted_transcript_+=label;shellcode_transcript_+=label;
                    changed=true;continue;
                }
                if(event.record&&event.key.empty()&&continue_record(event.record,event.text)) {
                    changed=true;continue;
                }
                span(false,event.key,event.text.size(),event.record);
                restricted_transcript_+=received_text(event.text);
                shellcode_transcript_+=received_text(event.text,true);
                changed=true;
                continue;
            }
            // Locally typed TX text may arrive one UTF-8 byte at a time. Keep
            // incomplete sequences only for that trusted echo path.
            auto text=std::string_view(event.text);
            if(discard_continuations_) {
                while(!text.empty()&&(static_cast<unsigned char>(text.front())&0xc0)==0x80)text.remove_prefix(1);
                if(text.empty())continue;
                discard_continuations_=false;
            }
            if(!pending_.empty()&&pending_record_!=event.record) {
                append_transmitted("\xEF\xBF\xBD");pending_.clear();
            }
            pending_record_=event.record;pending_key_=event.key;pending_+=text;
            std::size_t consumed=0;
            while(consumed<pending_.size()) {
                const auto first=static_cast<unsigned char>(pending_[consumed]);
                const std::size_t length=first<0x80?1:first>=0xc2&&first<=0xdf?2:first>=0xe0&&first<=0xef?3:first>=0xf0&&first<=0xf4?4:0;
                bool malformed=length==0;
                for(std::size_t n=1;n<std::min(length,pending_.size()-consumed);++n) {
                    const auto byte=static_cast<unsigned char>(pending_[consumed+n]);
                    if((byte&0xc0)!=0x80||(n==1&&((first==0xe0&&byte<0xa0)||(first==0xed&&byte>=0xa0)||
                        (first==0xf0&&byte<0x90)||(first==0xf4&&byte>=0x90))))malformed=true;
                }
                if(malformed) {append_transmitted("\xEF\xBF\xBD");++consumed;changed=true;continue;}
                if(pending_.size()-consumed<length)break;
                const auto piece=std::string_view(pending_).substr(consumed,length);
                if(ui::edit_error(piece,true,4).empty())append_transmitted(piece);
                else if(first)append_transmitted("\xEF\xBF\xBD");
                consumed+=length;changed=true;
            }
            pending_.erase(0,consumed);
        }
        trim_transcript();
        if(changed)render(transcript);
        if(snapshot.transmission==transmission_) {
            auto next=std::min(snapshot.sent_bytes,submitted_.size());
            // A progress callback can split a UTF-8 sequence; never install an
            // invalid native draft while waiting for its final source byte.
            next=static_cast<std::size_t>(ui::text_boundary(submitted_,static_cast<int>(next)));
            if(next>sent_) {
                if(clear_prefix_&&draft.text.starts_with(std::string_view(submitted_).substr(sent_))) {
                    draft.text.erase(0,next-sent_);changed=true;
                } else clear_prefix_=false;
                sent_=next;
            }
        }
        return changed;
    }
private:
    std::uint64_t event_=0,transmission_=0,latest_record_=0,pending_record_=0;
    std::size_t sent_=0;
    bool clear_prefix_=true;
    bool discard_continuations_=false;
    bool shellcode_mode_=false;
    std::string submitted_,pending_;
    std::string restricted_transcript_,shellcode_transcript_;
    std::string pending_key_;
    struct Segment {
        std::size_t begin,end;
        std::string key;
        bool transmitted;
        std::uint64_t record;
        bool sos;
    };
    std::vector<Segment> spans_;
    bool block_unsigned_=false;
    static std::string sos_time(std::chrono::system_clock::time_point at) {
        using namespace std::chrono;
        const auto ms=floor<milliseconds>(at);
        const auto day=floor<days>(ms);
        const year_month_day date{day};
        const hh_mm_ss time{ms-day};
        char result[48]{};
        std::snprintf(result,sizeof(result),"%04d-%02u-%02u-%02lld_%02lld_%02lld_%03lldms",
            int(date.year()),unsigned(date.month()),unsigned(date.day()),
            static_cast<long long>(time.hours().count()),static_cast<long long>(time.minutes().count()),
            static_cast<long long>(time.seconds().count()),static_cast<long long>(time.subseconds().count()));
        return result;
    }
    void trim_transcript() {
        if(restricted_transcript_.size()<=transcript_limit)return;
        auto excess=restricted_transcript_.size()-transcript_limit;
        // Ordinary traffic is expendable. Retain distress records until Clear,
        // subject to the same bounded storage as the rest of the transcript.
        std::vector<std::size_t> cuts(spans_.size(),0);
        for(std::size_t i=0;i<spans_.size()&&excess;++i) {
            const auto& item=spans_[i];
            if(item.sos)continue;
            auto end=std::min(item.end,item.begin+excess);
            while(end<item.end&&(static_cast<unsigned char>(restricted_transcript_[end])&0xc0)==0x80)++end;
            cuts[i]=end-item.begin;
            excess-=std::min(excess,cuts[i]);
        }
        // If alerts alone exceed the budget, preserve the original call
        // that raised the alert and the newest complete records.
        bool first=true;
        for(std::size_t i=0;i<spans_.size()&&excess;++i) {
            const auto& item=spans_[i];
            if(!item.sos)continue;
            if(first) {first=false;continue;}
            cuts[i]=item.end-item.begin;
            excess-=std::min(excess,cuts[i]);
        }
        std::string restricted,shellcode;
        restricted.reserve(transcript_limit);shellcode.reserve(transcript_limit);
        std::vector<Segment> retained;
        retained.reserve(spans_.size());
        for(std::size_t i=0;i<spans_.size();++i) {
            auto item=std::move(spans_[i]);
            const auto begin=item.begin+cuts[i];
            if(begin==item.end)continue;
            const auto count=item.end-begin;
            item.begin=restricted.size();item.end=item.begin+count;
            restricted.append(restricted_transcript_,begin,count);
            shellcode.append(shellcode_transcript_,begin,count);
            retained.push_back(std::move(item));
        }
        restricted_transcript_=std::move(restricted);shellcode_transcript_=std::move(shellcode);
        spans_=std::move(retained);
    }
    bool continue_record(std::uint64_t record,std::string_view text,bool sent=false) {
        // Record numbers come from the local GUI in increasing order.
        // A new line never needs to search the retained transcript.
        if(record>latest_record_) {latest_record_=record;return false;}
        if(spans_.empty()||spans_.back().record==record)return false;
        // Keep a wire record contiguous across polls. Offsets in both safe
        // representations agree because filtering preserves byte counts.
        auto at=std::find_if(spans_.rbegin(),spans_.rend(),[&](const auto& s){return s.record==record;});
        if(at==spans_.rend()||at->transmitted!=sent||!at->key.empty())return false;
        if(sent) {
            restricted_transcript_.insert(at->end,text);
            shellcode_transcript_.insert(at->end,text);
        } else {
            restricted_transcript_.insert(at->end,received_text(text));
            shellcode_transcript_.insert(at->end,received_text(text,true));
        }
        at->end+=text.size();
        for(auto it=at.base();it!=spans_.end();++it) {it->begin+=text.size();it->end+=text.size();}
        return true;
    }
    void span(bool sent,const std::string& key,std::size_t count,std::uint64_t record=0,bool sos=false) {
        if(!count)return;
        const auto start=restricted_transcript_.size();
        if(!sos&&!spans_.empty()&&spans_.back().key==key&&spans_.back().transmitted==sent&&
           spans_.back().record==record&&spans_.back().sos==sos)
            spans_.back().end+=count;
        else spans_.push_back({start,start+count,key,sent,record,sos});
    }
    void render(ui::FieldState& transcript) {
        const auto& source=shellcode_mode_?shellcode_transcript_:restricted_transcript_;
        transcript.text.clear();transcript.spans.clear();
        for(const auto& item:spans_) {
            if(block_unsigned_&&!item.transmitted&&item.key.empty()&&!item.sos)continue;
            const auto begin=transcript.text.size();
            transcript.text.append(source,item.begin,item.end-item.begin);
            if(!transcript.spans.empty()&&transcript.spans.back().key==item.key&&
               transcript.spans.back().transmitted==item.transmitted&&transcript.spans.back().sos==item.sos)
                transcript.spans.back().end=transcript.text.size();
            else transcript.spans.push_back({begin,transcript.text.size(),item.key,item.transmitted,item.sos});
        }
        ++transcript.text_cursor_end_revision;
    }
    void append_transmitted(std::string_view text) {
        if(pending_record_&&continue_record(pending_record_,text,true))return;
        span(true,pending_key_,text.size(),pending_record_);
        restricted_transcript_+=text;shellcode_transcript_+=text;
    }
};
}
