#pragma once
#include "../ui_contract.hpp"
#include "../text_policy.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/received_text.hpp"
#include <algorithm>
#include <string>
namespace datapump::gui::legacy_ui {
// Session event serials preserve RX/TX order and survive bounded history trims.
// Draft progress is local bookkeeping: it never feeds any receiver or codec.
class TextPresentation {
public:
    static constexpr std::size_t transcript_limit=65536;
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
    // Only remove an exact, contiguous unsigned preview. The caller appends
    // a new event made from the independently verified canonical bytes.
    bool withdraw_preview(std::string_view preview) {
        if(preview.empty()||spans_.empty())return false;
        auto& last=spans_.back();
        if(last.transmitted||!last.key.empty()||last.end-last.begin<preview.size()||
           !restricted_transcript_.ends_with(received_text(preview))||
           !shellcode_transcript_.ends_with(received_text(preview,true)))return false;
        last.end-=preview.size();
        restricted_transcript_.resize(last.end);shellcode_transcript_.resize(last.end);
        if(last.begin==last.end)spans_.pop_back();
        return true;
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
                if(!pending_.empty()) {append_transmitted("\xEF\xBF\xBD");pending_.clear();}
                span(false,event.key,event.text.size());
                restricted_transcript_+=received_text(event.text);
                shellcode_transcript_+=received_text(event.text,true);
                changed=true;
                continue;
            }
            // Locally typed TX text may arrive one UTF-8 byte at a time. Keep
            // incomplete sequences only for that trusted echo path.
            pending_key_=event.key;pending_+=event.text;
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
        if(restricted_transcript_.size()>transcript_limit) {
            auto remove=restricted_transcript_.size()-transcript_limit;
            while(remove<restricted_transcript_.size()&&(static_cast<unsigned char>(restricted_transcript_[remove])&0xc0)==0x80)++remove;
            restricted_transcript_.erase(0,remove);shellcode_transcript_.erase(0,remove);
            std::erase_if(spans_,[&](const auto& item){return item.end<=remove;});
            for(auto& item:spans_) {item.begin=std::max(item.begin,remove)-remove;item.end-=remove;}
        }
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
    std::uint64_t event_=0,transmission_=0;
    std::size_t sent_=0;
    bool clear_prefix_=true;
    bool shellcode_mode_=false;
    std::string submitted_,pending_;
    std::string restricted_transcript_,shellcode_transcript_;
    std::string pending_key_;
    std::vector<ui::TextSpan> spans_;
    bool block_unsigned_=false;
    void span(bool sent,const std::string& key,std::size_t count) {
        if(!count)return;
        const auto start=restricted_transcript_.size();
        if(!spans_.empty()&&spans_.back().key==key&&spans_.back().transmitted==sent)
            spans_.back().end+=count;
        else spans_.push_back({start,start+count,key,sent});
    }
    void render(ui::FieldState& transcript) {
        const auto& source=shellcode_mode_?shellcode_transcript_:restricted_transcript_;
        transcript.text.clear();transcript.spans.clear();
        for(const auto& item:spans_) {
            if(block_unsigned_&&!item.transmitted&&item.key.empty())continue;
            const auto begin=transcript.text.size();
            transcript.text.append(source,item.begin,item.end-item.begin);
            transcript.spans.push_back({begin,transcript.text.size(),item.key,item.transmitted});
        }
        ++transcript.text_cursor_end_revision;
    }
    void append_transmitted(std::string_view text) {
        span(true,pending_key_,text.size());
        restricted_transcript_+=text;shellcode_transcript_+=text;
    }
};
}
