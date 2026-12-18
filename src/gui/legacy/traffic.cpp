#include "traffic.hpp"
#include "datapump/legacy/fec.hpp"
#include <cmath>
#include <utility>

namespace datapump::gui::legacy_ui {
using namespace legacy;
namespace {
constexpr std::string_view coded="DPF1.",canonical="DPL1.";
bool possible_packet(std::string_view line) {
    return coded.starts_with(line)||canonical.starts_with(line)||line.starts_with(coded)||line.starts_with(canonical);
}
}
Traffic::~Traffic() {close();if(worker_.joinable())worker_.join();}
void Traffic::reset_tuned() {tuned_={};tuned_tail_.clear();}
void Traffic::reset_reports(std::optional<ui::Field> source) {
    const auto reset=[&](Line& line) {
        if(!source||Stations::source(line.config.mode)==*source)line.report.clear();
    };
    reset(tuned_);
    for(auto& [id,line]:tracks_)reset(line);
}
void Traffic::chat(std::string_view text,bool tx,const std::string& key) {
    if(text.empty())return;
    if(!pending_.events.empty()&&pending_.events.back().transmitted==tx&&pending_.events.back().key==key)
        pending_.events.back().text+=text;
    else pending_.events.push_back({++serial_,tx,std::string(text),key});
}
void Traffic::tuned_chat(Config config,std::string_view text) {
    if(config.mode!=tail_config_.mode||config.carrier_hz!=tail_config_.carrier_hz)tuned_tail_.clear();
    tail_config_=config;
    // Only retain enough raw input for an exact, same-stream comparison.
    // Trim in chunks to avoid repeatedly shifting an entire long message.
    if(tuned_tail_.size()>16384)tuned_tail_.erase(0,4096);
    tuned_tail_+=text;chat(text);
}
bool Traffic::withdraw_preview(Config config,std::string_view text) {
    if(text.empty()||text.size()>auth::signed_text_limit||text.find('\0')!=text.npos||
       config.mode!=tail_config_.mode||std::abs(config.carrier_hz-tail_config_.carrier_hz)>=4)return false;
    auto expected=auth::readable_text(text);
    for(unsigned extra=0;extra<4;++extra,expected+='\n')
        if(tuned_tail_.ends_with(expected)&&presentation.withdraw_preview(expected)) {
            tuned_tail_.clear();return true;
        }
    return false;
}
void Traffic::plot(Config config,std::string_view text,const std::string& key,bool partial) {
    if(text.empty())return;
    // Retain only the permitted display preview, never the raw wire bytes.
    const auto preview=received_row_text(text.substr(0,256),shellcode_);
    if(preview.find_first_not_of(' ')==std::string::npos)return;
    if(partial||(!key.empty()&&text==preview)) {
        std::erase_if(messages_,[&](const auto& item) {
            // Replace a matching, fully displayed single-line preview.
            // A differing preview keeps its own unsigned annotation.
            return item.key.empty()&&(partial||item.text==text)&&item.config.mode==config.mode&&
                std::abs(item.config.carrier_hz-config.carrier_hz)<4;
        });
    }
    messages_.push_front({config,preview,key,++annotation_serial_});
    if(messages_.size()>64)messages_.pop_back();
}
void Traffic::queue(Config config,std::string wire) {
    if(queue_.size()>=8) {notice_="Legacy verification backlog full. Signed frame dropped.";return;}
    if(std::ranges::any_of(queue_,[&](const auto& packet){return packet.wire==wire;}))return;
    queue_.push_back({config,std::move(wire),keys_.ring()});
}
void Traffic::push(Line& line,Config config,std::string_view bytes,bool tuned) {
    line.last=++sequence_;
    for(const char c:bytes) {
        if(c=='\n'||c=='\r') {
            if(line.plain&&!line.report.empty())stations_.receive(config,line.report);
            line.report.clear();
            if(!line.discard) {
                if(!line.plain&&line.bytes.starts_with(coded)) {
                    // A single spurious CR/LF can be an erasure inside a
                    // correctable group. Try the current candidate off-thread
                    // and keep at most two isolated breaks for a later retry.
                    // Consecutive breaks finish or resynchronize the record.
                    if(line.breaks&&line.tail==line.bytes.size()) {line={};continue;}
                    queue(config,line.bytes);
                    if(line.breaks<2&&line.bytes.size()<auth::protected_wire_limit) {
                        line.bytes+=c;line.tail=line.bytes.size();++line.breaks;continue;
                    }
                }
                else if(!line.plain&&line.bytes.starts_with(canonical))queue(config,std::move(line.bytes));
                else {
                    if(tuned) {
                        if(!line.plain)tuned_chat(config,line.bytes);
                        tuned_chat(config,std::string_view(&c,1));
                    }
                    if(!tuned)plot(config,line.bytes,{},true);
                }
            }
            line={};continue;
        }
        if(line.discard)continue;
        if(line.bytes.size()>=auth::protected_wire_limit) {
            if(!line.plain) {line.bytes.clear();line.discard=true;continue;}
            line.bytes.erase(0,line.bytes.size()-128);
        }
        line.bytes+=c;
        if(line.breaks) {
            const auto suffix=std::string_view(line.bytes).substr(line.tail);
            if(suffix==coded||suffix==canonical) {
                line.bytes.erase(0,line.tail);line.breaks=0;line.tail=0;
            }
        }
        const bool first_plain=!line.plain&&(!carries_signed_text(config.mode)||!possible_packet(line.bytes));
        if(first_plain) {
            line.plain=true;
            if(tuned)tuned_chat(config,line.bytes);
        } else if(tuned&&line.plain)tuned_chat(config,std::string_view(&c,1));
        if(line.plain) {
            // CW has no newline. Parse a complete word at its following
            // space, or wait for idle before committing a final locator.
            line.config=config;line.last_byte=std::chrono::steady_clock::now();
            if(first_plain)line.report=line.bytes;
            else line.report+=c;
            if(line.report.size()>256)line.report.erase(0,128);
            if(config.mode==Mode::morse&&c==' '&&parse_qth(config.mode,line.report)) {
                stations_.receive(config,line.report);line.report.clear();
            }
            if(line.bytes.size()>256)line.bytes.erase(0,128);
        }
    }
    if(!tuned&&line.plain)plot(config,line.bytes,{},true);
}
void Traffic::consume(const Snapshot& snapshot,Config config) {
    pending_.transmission=snapshot.transmission;pending_.sent_bytes=snapshot.sent_bytes;
    for(const auto& event:snapshot.events)if(event.serial>event_) {
        if(event.serial!=event_+1)reset_tuned();
        event_=event.serial;
        if(event.transmitted) {tuned_tail_.clear();chat(event.text,true,event.key);}
        else push(tuned_,config,event.text,true);
    }
}
void Traffic::consume(const MonitorSnapshot& snapshot,Config tuned) {
    if(snapshot.segment!=segment_) {tracks_.clear();segment_=snapshot.segment;}
    for(const auto& detection:snapshot.detections) {
        const auto config=detection.config;
        if(!std::isfinite(config.carrier_hz))continue;
        if(is_ft(config.mode)) {
            stations_.receive(config,detection.text);
            const auto title=std::string(mode_name(config.mode))+(config.historical_search?" deep ":" ");
            plot(config,title+detection.text);
            if(config.mode==tuned.mode) {
                tuned_tail_.clear();
                chat(title+std::to_string(std::lround(config.carrier_hz))+" Hz  ");
                chat(detection.text);chat("\n");
            }
            continue;
        }
        const auto id=std::pair{config.mode,config.carrier_hz};
        if(tracks_.size()>=64&&!tracks_.contains(id)) {
            const auto oldest=std::ranges::min_element(tracks_,{},[](const auto& item){return item.second.last;});
            tracks_.erase(oldest);
        }
        push(tracks_[id],config,detection.text,false);
    }
}
bool Traffic::present(ui::FieldState& transcript,ui::FieldState& draft,ui::FieldState& status,bool receive_keys) {
    bool changed=false;
    const auto now=std::chrono::steady_clock::now();
    auto finish_report=[&](Line& line) {
        if(!line.report.empty()&&now-line.last_byte>=std::chrono::seconds(3)) {
            stations_.receive(line.config,line.report);
            line.report.clear();
        }
    };
    finish_report(tuned_);
    for(auto& [id,line]:tracks_)finish_report(line);
    std::optional<Result> completed;
    if(busy_) {
        std::lock_guard lock(mutex_);completed.swap(result_);
    }
    if(completed) {
        worker_.join();busy_=false;keys_.set_verifying(false);changed=true;
        const auto& result=completed->received;
        if(!closing_&&completed->ring==keys_.ring()&&!result.duplicate) {
            keys_.received(result);changed=true;
            if(result.offer)notice_="Received public key. Open Web of trust to review.";
            else if(!result.notice.empty())notice_=received_row_text(result.notice);
            if(!result.text.empty()) {
                const auto key=result.authenticated&&keys_.trusted(result.key_id)?result.key_id:std::string{};
                if(!pending_.events.empty()) {
                    presentation.update(pending_,transcript,draft);pending_.events.clear();
                }
                // Never transfer authentication to an earlier copy. If the
                // preview differed, both it and the recovered text remain.
                withdraw_preview(completed->config,result.text);
                tuned_tail_.clear();
                stations_.receive(completed->config,result.text,key,result.key_filename);
                chat(result.text,false,key);chat("\n",false,key);
                plot(completed->config,result.text,key);
            }
        }
    }
    if(!closing_&&!busy_&&!queue_.empty()&&!keys_.busy()) {
        auto packet=std::move(queue_.front());queue_.pop_front();
        if(packet.ring==keys_.ring()) {
            worker_=execution::Task([this,packet=std::move(packet),receive_keys](std::stop_token stop) {
                Result result{packet.config,packet.ring,{}};
                try {
                    const auto line=packet.wire.starts_with(coded)?auth::recover(packet.wire):packet.wire;
                    if(!stop.stop_requested())result.received=packet.ring->receive(line,receive_keys);
                }catch(const std::exception& e) {result.received.notice=e.what();}
                std::lock_guard lock(mutex_);result_=std::move(result);
            });
            // A received endorsement can commit to disk. Keep the admitted
            // receive setting and open directory stable through that commit.
            busy_=true;keys_.set_verifying(true);changed=true;
        }
    }
    if(!notice_.empty()) {status.text=std::exchange(notice_,{});changed=true;}
    changed=presentation.update(pending_,transcript,draft)||changed;
    pending_.events.clear();
    return changed;
}
void Traffic::refresh_trust(ui::FieldState& transcript) {
    const auto trusted=[&](const auto& id){return keys_.trusted(id);};
    presentation.refresh_trust(trusted,transcript);
    stations_.refresh_trust(trusted);
    for(auto& message:messages_)if(!message.key.empty()&&!trusted(message.key))message.key.clear();
}
void Traffic::set_shellcode(bool value,ui::FieldState& transcript) {
    if(shellcode_==value)return;
    shellcode_=value;presentation.set_shellcode_mode(value,transcript);
    if(!value)for(auto& message:messages_)message.text=received_row_text(message.text);
}
void Traffic::block_unsigned(bool value,ui::FieldState& transcript) {
    blocked_=value;presentation.block_unsigned(value,transcript);stations_.block_unsigned(value);
}
std::vector<Annotation> Traffic::annotations(bool hidden) const {
    std::vector<Annotation> result(messages_.begin(),messages_.end());
    for(auto& message:result)message.visible=!hidden&&(!blocked_||!message.key.empty());
    return result;
}
void Traffic::close() {closing_=true;queue_.clear();worker_.request_stop();}
bool Traffic::ready_to_close() const {std::lock_guard lock(mutex_);return !busy_||result_.has_value();}
}
