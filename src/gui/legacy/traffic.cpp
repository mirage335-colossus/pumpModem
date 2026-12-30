#include "traffic.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "ft_slots.hpp"
#include "time_display.hpp"
#include "datapump/legacy/fec.hpp"
#include "datapump/legacy/sos.hpp"
#include <cmath>
#include <numeric>
#include <utility>

namespace datapump::gui::legacy_ui {
using namespace legacy;
namespace {
constexpr std::string_view coded="DPF1.",canonical="DPL1.";
// Local labels pass through the same restricted character set as chat.
std::string if_label(int offset) {
    return std::string(offset>0?"IF up ":"IF down ")+std::to_string(std::abs(offset))+" Hz";
}
std::string heading(Config config) {
    return "\n"+std::string(mode_name(config.mode))+" "+std::to_string(std::lround(config.carrier_hz))+" Hz\n";
}
// The tuned path already echoes every byte. Avoid a second monitor echo
// within the same demodulation channel, including small tuning offsets.
bool same_channel(Config detected,Config tuned) {
    if(detected.mode!=tuned.mode)return false;
    const double spacing=is_mfsk(tuned.mode)?double(mfsk_bandwidth(tuned.mode))/mfsk_tones(tuned.mode):
        is_psk(tuned.mode)?psk_baud(tuned.mode):31.25;
    return std::abs(detected.carrier_hz-tuned.carrier_hz)<=spacing/4;
}
// MFSK discovery estimates can differ from a successfully tuned decoder by
// more than a quarter tone. This only admits a text comparison. It does
// not establish that the two decoders heard the same transmission.
bool comparable_channel(Config detected,Config tuned) {
    if(detected.mode!=tuned.mode)return false;
    if(!is_mfsk(tuned.mode))return same_channel(detected,tuned);
    const double spacing=double(mfsk_bandwidth(tuned.mode))/mfsk_tones(tuned.mode);
    return std::abs(detected.carrier_hz-tuned.carrier_hz)<=spacing/2;
}
bool possible_packet(std::string_view line) {
    // The readable key label is display-only. Even a forged label carrying
    // a locator must stay out of the plain-text station report parser.
    constexpr std::string_view key_label="-pubkey-";
    return coded.starts_with(line)||canonical.starts_with(line)||key_label.starts_with(line)||
           line.starts_with(coded)||line.starts_with(canonical)||line.starts_with(key_label);
}
std::string recent_wire(std::string_view preview,std::string_view bytes) {
    if(bytes.size()>=64)return std::string(bytes.substr(bytes.size()-64));
    preview=preview.substr(preview.size()-std::min(preview.size(),64-bytes.size()));
    return std::string(preview)+std::string(bytes);
}
std::chrono::sys_seconds capture_utc(const MonitorSnapshot& snapshot,std::uint64_t sample_end,
                                     bool historical) {
    using namespace std::chrono;
    const auto invalid=sys_seconds::min();
    if(historical||snapshot.loss||!snapshot.active||!snapshot.capture_segment||
       snapshot.segment!=snapshot.capture_segment)return invalid;
    if(!sample_end||!snapshot.sample_origin)return floor<seconds>(virtual_radio::now());
    const auto sample_tick=*snapshot.sample_origin+duration_cast<steady_clock::duration>(
        duration<double>(static_cast<double>(sample_end)/sample_rate));
    // The last sample cannot be later than this local observation. Buffered
    // sources can advance their sample count faster than the wall clock.
    const auto age=std::max(steady_clock::duration::zero(),steady_clock::now()-sample_tick);
    if(virtual_radio::active())return floor<seconds>(virtual_radio::now());
    return floor<seconds>(system_clock::now()-age);
}
}
Traffic::~Traffic() {close();if(worker_.joinable())worker_.join();}
void Traffic::reset_tuned() {
    // Capture gaps and direction changes discard the Morse timing context.
    // Keep an unfinished row separate without appending an empty last row.
    if(tuned_.config.mode==Mode::morse&&!tuned_.bytes.empty())separate_cw_=true;
    for(const auto& copy:pending_copies_) {
        if(duplicate_tuned(copy.config,copy.wire,copy.arrival)==Copy::matching)continue;
        const auto record=++record_serial_;label_tuned_=true;
        chat(heading(copy.config),false,{},record);chat(copy.wire,false,{},record);
    }
    pending_copies_.clear();
    tuned_={};tuned_record_=0;unpaired_.clear();tuned_wire_.clear();tuned_batches_.clear();
    tuned_offset_=tuned_minimum_=0;
}
void Traffic::reset_reports(std::optional<ui::Field> source) {
    const auto reset=[&](Line& line) {
        if(!source||Stations::source(line.config.mode)==*source)line.report.clear();
    };
    reset(tuned_);
    for(auto& [id,line]:tracks_)reset(line);
}
void Traffic::clear_map_spots(Monitor::Position through) {
    map_cleared_through_=through;
    ++map_generation_;
    reset_reports();
    stations_.clear();
    stations_.publish();
}
void Traffic::clear_received(ui::FieldState& transcript) {
    pending_.events.clear();
    pending_sos_=0;
    presentation.clear_received(transcript);
    tuned_={};tracks_.clear();if_records_.clear();tuned_record_=0;separate_cw_=false;label_tuned_=false;
    messages_.clear();unpaired_.clear();annotation_bytes_=0;tuned_wire_.clear();tuned_batches_.clear();
    tuned_offset_=tuned_minimum_=0;
    pending_copies_.clear();
    queue_.clear();notice_.clear();verification_.clear();verification_key_.clear();
    // A verification can already be running or waiting in result_. Let
    // admitted key handling finish, but keep its old text out of the view.
    if(busy_)hide_completion_=true;
}
void Traffic::chat(std::string_view text,bool tx,const std::string& key,std::uint64_t record) {
    if(text.empty())return;
    if(std::exchange(separate_cw_,false)&&text.front()!='\n')chat("\n");
    if(!pending_.events.empty()&&!pending_.events.back().sos&&pending_.events.back().transmitted==tx&&pending_.events.back().key==key&&
       pending_.events.back().record==record)
        pending_.events.back().text+=text;
    else pending_.events.push_back({++serial_,tx,std::string(text),key,record});
}
std::uint64_t Traffic::take_sos_replay() {
    if(!pending_sos_)return 0;
    const auto line=std::ranges::find(messages_,pending_sos_,&Message::serial);
    if(line!=messages_.end()&&!line->arrivals.empty())return 0;
    return std::exchange(pending_sos_,0);
}
void Traffic::sos(Config config,const SosMatch& match,bool notify) {
    if(config.mode!=Mode::morse||!(match.carrier_hz>0&&match.carrier_hz<sample_rate/2)||
       match.sample_begin>=match.sample_end)return;
    config.carrier_hz=match.carrier_hz;
    // Never pass the alert through the wire assembler, keyring or map.
    // The display event carries only the typed local observation.
    messages_.push_front({{config,"SOS",{},++annotation_serial_}});
    if(notify) {
        separate_cw_=false;
        pending_.events.push_back({++serial_,false,{},{},0,match.sample_end,match});
        // Coalesce a burst of historical discoveries to one visit. Each
        // observation still has its own transcript record and replay badge.
        if(monitor_origin_)pending_sos_=annotation_serial_;
    }
    auto& line=messages_.front();
    line.sos_snr_db=match.snr_db;
    if(monitor_origin_) {
        // Zero means undated. A call starting at capture sample zero
        // belongs on the first spectrum row of this segment.
        line.arrivals={{1,*monitor_origin_,match.sample_begin?match.sample_begin:1},
                       {2,*monitor_origin_,std::midpoint(match.sample_begin,match.sample_end)},
                       {3,*monitor_origin_,match.sample_end}};
        line.last=line.arrivals.back();
    }
    annotation_bytes_+=line.text.size();trim_annotations();
}
void Traffic::trim_annotations() {
    while(messages_.size()>Waterfall::annotation_capacity||annotation_bytes_>Waterfall::text_budget) {
        auto oldest=std::prev(messages_.end());
        if(oldest->sos_snr_db) {
            // Give calls priority over ordinary waterfall traffic. The
            // retained transcript outlives even the spectrum ring itself.
            const auto ordinary=std::find_if(messages_.rbegin(),messages_.rend(),
                [](const Message& m){return !m.sos_snr_db;});
            if(ordinary!=messages_.rend()&&ordinary.base()!=messages_.end())oldest=std::prev(ordinary.base());
        }
        annotation_bytes_-=oldest->text.size();
        messages_.erase(oldest);
    }
}
void Traffic::plot(Config config,std::string_view text,const std::string& key,std::uint64_t* active,
                   std::optional<Waterfall::Clock::time_point> received_at,Annotation::Arrival arrival,Source source) {
    if(text.empty())return;
    // Keep the entire filtered signed body. Wire bytes never gain trust.
    const auto preview=received_row_text(text.substr(0,Waterfall::message_limit),shellcode_);
    if(preview.find_first_not_of(' ')==std::string::npos)return;
    const auto stamp=[&](Message& message) {
        message.last=arrival;
        if(!arrival.sample_end)return;
        auto& arrivals=message.arrivals;
        if(!arrivals.empty()&&arrivals.back().sample_end==arrival.sample_end)arrivals.back().end=preview.size();
        else arrivals.push_back({preview.size(),arrival.segment,arrival.sample_end});
    };
    // A nearby estimate alone is insufficient. The browser can copy a
    // signal outside the tuned decoder's capture range. Pair matching
    // prefixes once, in order, so repeated lines stay distinct. Compare
    // sample dates where possible, allowing for browser acquisition delay.
    if(source!=Source::independent&&active&&!*active) {
        const auto now=Waterfall::Clock::now();
        for(auto it=unpaired_.begin();it!=unpaired_.end();++it) {
            if(it->source==source)continue;
            const auto& first=it->first;
            if(first.sample_end&&arrival.sample_end) {
                const auto [a,b]=std::minmax(first.sample_end,arrival.sample_end);
                if(first.segment!=arrival.segment||b-a>3*sample_rate)continue;
            } else if(now-it->seen>std::chrono::seconds(3))continue;
            const auto item=std::ranges::find(messages_,it->serial,&Annotation::serial);
            if(item==messages_.end()||!comparable_channel(item->config,config))continue;
            if(!item->text.starts_with(preview)&&!preview.starts_with(item->text))continue;
            *active=item->serial;
            unpaired_.erase(it);
            break;
        }
    }
    if(active&&*active) {
        const auto item=std::ranges::find(messages_,*active,&Annotation::serial);
        // The slower decoder must never shrink a shared prefix. If the
        // observations diverge, keep both without changing either's trust.
        if(item!=messages_.end()&&item->text.starts_with(preview))return;
        if(item!=messages_.end()&&preview.starts_with(item->text)) {
            annotation_bytes_-=item->text.size();
            item->text=preview;annotation_bytes_+=item->text.size();++item->updates;stamp(*item);
            std::rotate(messages_.begin(),item,std::next(item));
            trim_annotations();
            return;
        }
    }
    messages_.push_front({{config,preview,key,++annotation_serial_,true,0,false,received_at}});
    stamp(messages_.front());
    annotation_bytes_+=preview.size();
    if(active)*active=annotation_serial_;
    if(source!=Source::independent) {
        if(unpaired_.size()>=64)unpaired_.pop_front();
        unpaired_.push_back({annotation_serial_,source,arrival,Waterfall::Clock::now()});
    }
    trim_annotations();
}
void Traffic::queue(Config config,std::string wire,std::optional<Waterfall::Clock::time_point> unterminated_at,
                    const Preview* readable,std::uint64_t map_generation,
                    Receipt receipt) {
    if(queue_.size()>=8) {notice_="Legacy verification backlog full. Signed frame dropped.";return;}
    // Identical telegrams can have different local receipt times. Check
    // freshness for each reception, including two waiting in the same batch.
    queue_.push_back({config,std::move(wire),keys_.ring(),unterminated_at.value_or(Waterfall::Clock::now()),
                      receipt,
                      unterminated_at.has_value(),readable?*readable:Preview{},map_generation});
}
std::vector<Annotation::TimingSource> Traffic::timing_sources(const Preview& preview,std::string_view body) const {
    if(body.empty()||body.size()>auth::signed_text_limit||body.find('\0')!=body.npos||
       preview.wire.empty()||preview.wire!=auth::readable_text(body))return {};
    std::vector<Annotation::TimingSource> result;
    std::size_t raw=std::string_view("-signed- SQIsign\n").size(),first=0,part=0;
    while(first<body.size()) {
        auto end=body.find_first_of("\r\n",first);
        if(end==body.npos)end=body.size();
        const auto raw_end=preview.wire.find_first_of("\r\n",raw);
        if(raw_end==preview.wire.npos||raw_end-raw<end-first||raw_end-raw>end-first+1)return {};
        const auto skip=raw_end-raw-(end-first);
        if(std::string_view(preview.wire).substr(raw+skip,end-first)!=body.substr(first,end-first))return {};
        if(end>first) {
            while(part<preview.parts.size()&&preview.parts[part].first<raw)++part;
            if(part==preview.parts.size())return {};
            const auto& source=preview.parts[part];
            if(!source.serial||source.first!=raw||source.end!=raw_end)return {};
            const auto label=std::ranges::find(messages_,source.serial,&Annotation::serial);
            if(label==messages_.end()||!label->key.empty()||label->text!=received_row_text(
                    std::string_view(preview.wire).substr(raw,raw_end-raw),shellcode_))return {};
            result.push_back({source.serial,first,end,skip});
        }
        raw=raw_end+1;first=end+1;
    }
    return result;
}
void Traffic::remember_tuned(Config config,std::string_view bytes,Annotation::Arrival arrival) {
    if(bytes.empty())return;
    if(!comparable_channel(config,tuned_config_)||(!tuned_batches_.empty()&&
       arrival.segment!=tuned_batches_.back().arrival.segment)) {
        tuned_wire_.clear();tuned_batches_.clear();tuned_offset_=tuned_minimum_=0;
    }
    tuned_config_=config;tuned_seen_=Waterfall::Clock::now();
    tuned_wire_+=bytes;tuned_batches_.push_back({tuned_offset_+tuned_wire_.size(),arrival});
    constexpr std::size_t limit=65536;
    if(tuned_wire_.size()>limit) {
        // Drop a block at a time, preserving a useful suffix without
        // reindexing every timestamp on each incoming character.
        const auto remove=tuned_wire_.size()-limit/2;
        tuned_wire_.erase(0,remove);
        tuned_offset_+=remove;
        while(!tuned_batches_.empty()&&tuned_batches_.front().end<=tuned_offset_)tuned_batches_.pop_front();
    }
    while(tuned_batches_.size()>4096) {
        tuned_minimum_=tuned_batches_.front().end;
        tuned_batches_.pop_front();
    }
}
Traffic::Copy Traffic::duplicate_tuned(Config config,std::string_view bytes,Annotation::Arrival arrival,
                                       std::string_view preview) const {
    // Compare original received bytes. The display filter maps many wire
    // characters to underscores and cannot establish duplicate reception.
    constexpr std::size_t minimum=16;
    if(preview.size()+bytes.size()<minimum||!comparable_channel(config,tuned_config_))return Copy::different;
    // Locate the candidate with a short suffix, then compare the earlier
    // bytes still in the ring. A common tail must not erase a different
    // message. No allocation proportional to a growing key announcement.
    const auto suffix=recent_wire(preview,bytes);
    const std::string_view wire=suffix;
    const auto omitted=preview.size()+bytes.size()-wire.size();
    const auto begin=std::max(tuned_offset_,tuned_minimum_)-tuned_offset_;
    for(auto at=tuned_wire_.find(wire.substr(0,minimum),begin);at!=std::string::npos;
        at=tuned_wire_.find(wire.substr(0,minimum),at+1)) {
        const auto available=std::min(wire.size(),tuned_wire_.size()-at);
        if(std::string_view(tuned_wire_).substr(at,available)!=wire.substr(0,available))continue;
        const auto earlier=std::min(omitted,at);
        if(earlier<omitted&&!tuned_offset_)continue;
        const auto start=omitted-earlier;
        const auto preceding=std::string_view(tuned_wire_).substr(at-earlier,earlier);
        const auto head=start<preview.size()?preview.substr(start,earlier):std::string_view{};
        const auto body_start=start>preview.size()?start-preview.size():0;
        if(!preceding.starts_with(head)||preceding.substr(head.size())!=bytes.substr(body_start,earlier-head.size()))continue;
        const auto batch=std::ranges::lower_bound(tuned_batches_,tuned_offset_+at+available,{},&TunedBatch::end);
        if(batch==tuned_batches_.end())continue;
        const auto& observed=batch->arrival;
        if(arrival.sample_end&&observed.sample_end) {
            const auto [first,last]=std::minmax(arrival.sample_end,observed.sample_end);
            if(arrival.segment!=observed.segment||last-first>3*sample_rate)continue;
        } else if(Waterfall::Clock::now()-tuned_seen_>std::chrono::seconds(3))continue;
        if(available==wire.size())return Copy::matching;
        if(Waterfall::Clock::now()-tuned_seen_<std::chrono::seconds(3))return Copy::pending;
    }
    return Copy::different;
}
void Traffic::finish_copy(Line& line,Config config,Annotation::Arrival arrival,bool force) {
    line.copy_pending=false;
    if(line.relay||line.bytes.empty())return;
    auto wire=line.preview+line.bytes;
    const auto copy=duplicate_tuned(config,wire,arrival);
    if(copy==Copy::matching)return;
    if(copy==Copy::pending&&!force&&pending_copies_.size()<8) {
        pending_copies_.push_back({config,std::move(wire),arrival,Waterfall::Clock::now()});
        return;
    }
    line.relay=++record_serial_;label_tuned_=true;
    chat(heading(config),false,{},line.relay);chat(wire,false,{},line.relay);
}
void Traffic::push(Line& line,Config config,std::string_view bytes,bool tuned,bool off_channel,Annotation::Arrival arrival,
                   bool compare_tuned,bool map_allowed,std::chrono::sys_seconds auth_received_utc) {
    // Wire observations never inherit a verified identity. TextPresentation
    // applies the received-byte policy even to damaged or incomplete records.
    if(tuned&&!bytes.empty()) {
        if(carries_signed_text(config.mode))remember_tuned(config,bytes,arrival);
        if(!tuned_record_) {
            tuned_record_=++record_serial_;
            if(std::exchange(label_tuned_,false))chat(heading(config),false,{},tuned_record_);
        }
        chat(bytes,false,{},tuned_record_);
        if(bytes.back()=='\n'||bytes.back()=='\r')tuned_record_=0;
    }
    // Either PSK/Olivia decoder can make progress independently.
    // A packet may span multiple labels and isolated CR/LF recovery probes.
    const auto show=[&] {
        if(line.discard)return;
        if(tuned&&!carries_signed_text(config.mode))return;
        if(!tuned&&compare_tuned&&duplicate_tuned(config,line.bytes,arrival,line.preview)==Copy::matching) {
            // Discovery can join in the middle of a long attachment after
            // a replay or an input overrun. Retire only a provisional label
            // owned by this browser, never a shared or verified label.
            const auto pending=std::ranges::find(unpaired_,line.annotation,&Unpaired::serial);
            if(pending!=unpaired_.end()&&pending->source==Source::browser) {
                const auto message=std::ranges::find(messages_,line.annotation,&Annotation::serial);
                if(message!=messages_.end()) {annotation_bytes_-=message->text.size();messages_.erase(message);}
                unpaired_.erase(pending);line.annotation=0;
            }
            return;
        }
        const auto source=tuned?Source::tuned:compare_tuned?Source::browser:Source::independent;
        const auto part=std::string_view(line.bytes).substr(line.plotted_from);
        plot(config,part,{},&line.annotation,{},arrival,source);
    };
    for(const char c:bytes) {
        // Once a monitor record has been recognized, expose its characters
        // as they arrive. FEC retries and discontinuities cannot replay them.
        if(line.relay)chat(std::string_view(&c,1),false,{},line.relay);
        if(c=='\n'||c=='\r') {
            show();
            if(line.plain&&!line.report.empty())stations_.receive(config,line.report);
            line.report.clear();
            if(!line.discard) {
                if(!line.plain&&line.bytes.starts_with(coded)) {
                    // A single spurious CR/LF can be an erasure inside a
                    // correctable group. Try the current candidate off-thread
                    // and keep at most two isolated breaks for a later retry.
                    // Consecutive breaks finish or resynchronize the record.
                    if(line.breaks&&line.tail==line.bytes.size()) {
                        if(off_channel&&compare_tuned)finish_copy(line,config,arrival);
                        line={};continue;
                    }
                    if(line.probed_bytes!=line.bytes.size())queue(config,line.bytes,{},&line.readable,line.map_generation,
                                                                  line.receipt);
                    if(line.breaks<2&&line.bytes.size()<auth::protected_wire_limit) {
                        line.bytes+=c;line.tail=line.bytes.size();++line.breaks;
                        line.plotted_from=line.tail;line.annotation=0;continue;
                    }
                }
                else if(!line.plain&&line.bytes.starts_with(canonical)) {
                    if(off_channel&&compare_tuned)finish_copy(line,config,arrival);
                    queue(config,std::move(line.bytes),{},&line.readable,line.map_generation,line.receipt);
                } else {
                    auto readable=std::move(line.readable);
                    if(line.bytes=="-signed- SQIsign") {
                        readable={};readable.wire=line.bytes+c;
                    } else if(!readable.wire.empty()) {
                        if(line.plotted_from||readable.wire.size()+line.bytes.size()+1>2*auth::signed_text_limit+128||
                           readable.parts.size()>=Waterfall::annotation_capacity)readable={};
                        else {
                            const auto first=readable.wire.size();
                            readable.wire+=line.bytes+c;
                            readable.parts.push_back({line.annotation,first,first+line.bytes.size()});
                        }
                    }
                    if(off_channel&&carries_signed_text(config.mode)) {
                        if(line.bytes=="-signed- SQIsign"||line.bytes.starts_with("-pubkey- "))
                            line.preview=line.bytes+c;
                        else if(!line.preview.empty()) {
                            if(line.preview.size()+line.bytes.size()+1<=2*auth::signed_text_limit+128)
                                line.preview+=line.bytes+c;
                            else line.preview.clear();
                        }
                        auto prefix=std::move(line.preview);
                        const auto generation=line.map_generation;
                        line={};line.preview=std::move(prefix);line.readable=std::move(readable);
                        if(!line.preview.empty()||!line.readable.wire.empty())line.map_generation=generation;
                        continue;
                    }
                    const auto generation=line.map_generation;
                    line={};line.readable=std::move(readable);
                    if(!line.readable.wire.empty())line.map_generation=generation;
                    continue;
                }
            }
            line={};continue;
        }
        if(line.discard)continue;
        if(line.bytes.size()-line.plotted_from>=Waterfall::message_limit) {
            show();
            if(line.plain)line.bytes.clear();
            line.plotted_from=line.bytes.size();line.annotation=0;
        }
        if(line.bytes.size()>=auth::protected_wire_limit) {
            line.bytes.clear();line.discard=true;continue;
        }
        if(line.bytes.empty()&&line.preview.empty()&&line.readable.wire.empty())
            line.map_generation=map_allowed?map_generation_:0;
        // Date the last payload byte, even after a preview in the same callback.
        line.receipt={auth_received_utc,arrival,tuned?Source::tuned:Source::browser};
        line.bytes+=c;
        if(line.breaks) {
            const auto suffix=std::string_view(line.bytes).substr(line.tail);
            if(suffix==coded||suffix==canonical) {
                line.bytes.erase(0,line.tail);line.breaks=0;line.tail=0;line.plotted_from=0;
                line.readable={};
                line.probed_bytes=0;line.idle_probes=0;
            }
        }
        if(off_channel&&!line.plain&&!line.relay&&(line.bytes.starts_with(coded)||line.bytes.starts_with(canonical))&&
           (!compare_tuned||line.preview.size()+line.bytes.size()>=16)) {
            const auto copy=compare_tuned?duplicate_tuned(config,line.bytes,arrival,line.preview):Copy::different;
            line.copy_pending=copy==Copy::pending;
            if(copy==Copy::different) {
                line.relay=++record_serial_;label_tuned_=true;
                chat(heading(config),false,{},line.relay);
                chat(line.preview,false,{},line.relay);line.preview.clear();
                chat(line.bytes,false,{},line.relay);
            }
        }
        const bool first_plain=!line.plain&&(!carries_signed_text(config.mode)||!possible_packet(line.bytes));
        if(first_plain)line.plain=true;
        if(line.plain&&map_allowed) {
            // CW can stop without a newline. Parse a word at its following
            // space, or wait for idle before committing a final locator.
            if(first_plain)line.report=line.bytes;
            else line.report+=c;
            if(line.report.size()>256)line.report.erase(0,128);
            if(config.mode==Mode::morse&&c==' '&&parse_qth(config.mode,line.report)) {
                stations_.receive(config,line.report);line.report.clear();
            }
        }
    }
    if(!bytes.empty()) {
        line.config=config;line.last_byte=Waterfall::Clock::now();line.arrival=arrival;
    }
    line.last=++sequence_;
    show();
}
void Traffic::ft_played(Mode mode,const FtSlot& slot) {
    chat("Local "+std::string(mode_name(mode))+" playback · "+ft_slot_label(mode,slot.boundary(mode))+"\n",true);
}
void Traffic::consume(const Snapshot& snapshot,Config config) {
    if(snapshot.transmission!=pending_.transmission)loopback_record_=0;
    pending_.transmission=snapshot.transmission;pending_.sent_bytes=snapshot.sent_bytes;
    for(const auto& event:snapshot.events)if(event.serial>event_) {
        if(event.serial!=event_+1)reset_tuned();
        event_=event.serial;
        if(event.transmitted) {
            // A local echo must not reset a simultaneous RX line or its
            // signature assembler. Keep each direction readable across polls.
            if(!snapshot.live_loopback)reset_tuned();
            if(snapshot.live_loopback&&event.key.empty()) {
                if(!loopback_record_)loopback_record_=++record_serial_;
                chat(event.text,true,{},loopback_record_);
            } else {
                loopback_record_=0;
                chat(event.text,true,event.key);
            }
        }
        else push(tuned_,config,event.text,true,false,{0,snapshot.audio_segment,event.sample_end},false,true,
                  event.received_utc);
    }
}
void Traffic::consume(const MonitorSnapshot& snapshot,Config tuned,bool tuned_active,
                      std::optional<std::uint64_t> session_segment,bool notify_off_frequency,bool show_all_ft,
                      std::string_view scan_preset) {
    if(snapshot.segment!=segment_) {tracks_.clear();if_records_.clear();segment_=snapshot.segment;monitor_origin_.reset();}
    const AudioSegment segment=session_segment?AudioSegment{*session_segment}:AudioSegment{snapshot.segment,true};
    // Remember the original waterfall clock for delayed results drained
    // after a clean capture end. Never borrow the *next* session's clock.
    if(session_segment&&snapshot.loss)monitor_origin_.reset();
    else if(!snapshot.capture_segment||snapshot.segment==snapshot.capture_segment)monitor_origin_=segment;
    // A monitor can drain a completed observation after the radio has
    // moved. Never label those samples with the new preset.
    const auto scan_label=[&] {
        return snapshot.active&&!snapshot.loss&&snapshot.segment==snapshot.capture_segment?
            std::string(scan_preset)+" / ":std::string("Earlier RX / ");
    };
    // Time observations are presentation-only. They cannot enter chat,
    // station parsing, signing, or the text reception pipeline.
    for(const auto& notice:snapshot.time_log.entries()) {
        auto label=time_notice_text(notice);
        if(label.empty())continue;
        Config config;config.carrier_hz=notice.hz;
        annotation_bytes_+=label.size();
        messages_.push_front({{config,std::move(label),{},++annotation_serial_,true,0,true}});
        trim_annotations();
    }
    for(const auto& detection:snapshot.detections) {
        const auto config=detection.config;
        if(!std::isfinite(config.carrier_hz))continue;
        if(detection.sos) {
            // SOS annotations have no sideband coordinate field. Do not
            // reinterpret the local IF audio pitch as a main-channel RF hit.
            if(detection.if_offset_hz)continue;
            // The preference concerns frequency, even if the selected
            // decoder is currently listening for another mode.
            auto channel=tuned;channel.mode=Mode::morse;
            auto detected=config;detected.carrier_hz=detection.sos->carrier_hz;
            sos(config,*detection.sos,notify_off_frequency||same_channel(detected,channel));
            continue;
        }
        if(detection.if_offset_hz&&!is_ft(config.mode)) {
            // A side channel has no pixel on the primary waterfall. Keep
            // its text separate from the selected receiver and key handling.
            if(!detection.observation&&!detection.text.empty()) {
                const auto pitch=int(std::lround(config.carrier_hz));
                // Local pitch is positive on either sideband. Adding it to
                // signed RF would merge different LSB carriers.
                const auto key=std::tuple{config.mode,detection.if_offset_hz,pitch};
                if(if_records_.size()>=64&&!if_records_.contains(key))if_records_.clear();
                auto& record=if_records_[key];
                if(!record) {
                    record=++record_serial_;
                    chat("\n"+std::string(mode_name(config.mode))+" "+std::to_string(pitch)+
                         " Hz / "+if_label(detection.if_offset_hz)+"  ",false,{},record);
                }
                chat(received_text(detection.text),false,{},record);
                if(detection.text.ends_with('\n'))if_records_.erase(key);
            }
            continue;
        }
        if(detection.observation) {
            const auto label=received_row_text(std::string_view(detection.text).substr(0,256));
            if(!label.empty()) {
                // Frequencies has no waterfall. Keep WSPR reports (including
                // "sync only") separate from tone and clock diagnostics.
                if(!scan_preset.empty()&&(label.starts_with("WSPR-2 ")||label.starts_with("WSPR-15 ")))
                    chat(scan_label()+label+"\n");
                messages_.push_front({{config,label,{},++annotation_serial_,true,0,true}});
                annotation_bytes_+=label.size();trim_annotations();
            }
            continue;
        }
        // Poll can deliver several older segments and then historical FT
        // decodes from the current segment. Their text remains useful.
        const bool map_allowed=!map_cleared_through_.segment||snapshot.segment>map_cleared_through_.segment||
            (snapshot.segment==map_cleared_through_.segment&&detection.sample_end>map_cleared_through_.sample_end);
        if(is_ft(config.mode)) {
            // Standard messages carry an actual grid flag. A free-text
            // message resembling a CQ must not put a station on the map.
            if(map_allowed&&detection.standard_grid)stations_.receive(config,detection.text);
            const auto title=std::string(mode_name(config.mode))+
                (config.historical_search?" deep":"")+(detection.ft_corrected?" tracked ":" ");
            const auto end=session_segment&&snapshot.loss?0:detection.sample_end;
            if(!detection.if_offset_hz)plot(config,title+detection.text,{},nullptr,{},{0,segment,end});
            if(show_all_ft||!scan_preset.empty()||config.mode==tuned.mode) {
                if(!scan_preset.empty())chat(scan_label());
                else if(show_all_ft)chat(ft_rx_label(detection,!detection.if_offset_hz&&snapshot.active&&!snapshot.loss&&
                                               snapshot.segment==snapshot.capture_segment));
                chat(title+std::to_string(std::lround(config.carrier_hz))+" Hz"+
                     (detection.if_offset_hz?" / "+if_label(detection.if_offset_hz):"")+"  ");
                chat(detection.text);chat("\n");
            }
            continue;
        }
        const auto id=std::pair{config.mode,config.carrier_hz};
        if(tracks_.size()>=64&&!tracks_.contains(id)) {
            const auto oldest=std::ranges::min_element(tracks_,{},[](const auto& item){return item.second.last;});
            tracks_.erase(oldest);
        }
        const bool off_channel=!tuned_active||!same_channel(config,tuned);
        // The shared capture starts both decoders on the same sample.
        // After a monitor overrun their segment origins may differ.
        const auto end=session_segment&&snapshot.loss?0:detection.sample_end;
        push(tracks_[id],config,detection.text,false,off_channel,{0,segment,end},
             tuned_active&&comparable_channel(config,tuned),map_allowed,
             capture_utc(snapshot,detection.sample_end,config.historical_search));
    }
}
bool Traffic::paired_verification(const Result& result) {
    // Both decoders can verify the same captured waveform. Match only
    // opposite decoders on the shared PCM clock, once, after verification.
    // A new reception of identical bytes still gets its own display.
    const auto& here=result.receipt;
    if(!here.arrival.sample_end||here.arrival.segment.external)return false;
    const auto visible=received_row_text(result.received.text,shellcode_);
    for(auto& message:messages_) {
        if(message.decoder==Source::independent||message.decoder==here.source||
           !message.last.sample_end||message.last.segment!=here.arrival.segment||
           message.key!=result.received.key_id||message.text!=visible||
           !comparable_channel(message.config,result.config))continue;
        const auto [first,last]=std::minmax(message.last.sample_end,here.arrival.sample_end);
        if(last-first>3*sample_rate)continue; // Same acquisition allowance as duplicate_tuned.
        message.decoder=Source::independent;
        return true;
    }
    return false;
}
bool Traffic::present(ui::FieldState& transcript,ui::FieldState& draft,ui::FieldState& status,bool receive_keys,
                      Waterfall::Clock::time_point now) {
    bool changed=false;
    for(auto it=pending_copies_.begin();it!=pending_copies_.end();) {
        const auto copy=duplicate_tuned(it->config,it->wire,it->arrival);
        if(copy==Copy::pending&&now-it->seen<std::chrono::seconds(3)) {++it;continue;}
        if(copy!=Copy::matching) {
            const auto record=++record_serial_;label_tuned_=true;
            chat(heading(it->config),false,{},record);chat(it->wire,false,{},record);
        }
        it=pending_copies_.erase(it);
    }
    auto check_idle=[&](Line& line) {
        if(now-line.last_byte<std::chrono::seconds(3))return;
        if(line.copy_pending)finish_copy(line,line.config,line.arrival,true);
        if(!line.report.empty()) {
            stations_.receive(line.config,line.report);
            line.report.clear();
        }
        // A fade can erase all three trailing line feeds. A decoder stall
        // also looks idle, so only try recovery, never close or reset a line.
        // Keep both the normal delimiter path and its correction retries.
        if(!closing_&&!line.plain&&!line.discard&&line.bytes.starts_with(coded)&&
           line.bytes.size()>line.tail&&line.bytes.size()!=line.probed_bytes&&line.idle_probes<2&&
           queue_.size()<8) {
            queue(line.config,line.bytes,line.last_byte,&line.readable,line.map_generation,line.receipt);
            ++line.idle_probes;line.probed_bytes=line.bytes.size();
        }
    };
    check_idle(tuned_);
    for(auto& [id,line]:tracks_)check_idle(line);
    std::optional<Result> completed;
    if(busy_) {
        std::lock_guard lock(mutex_);completed.swap(result_);
    }
    if(completed) {
        worker_.join();busy_=false;keys_.set_verifying(false);changed=true;
        const bool hide=std::exchange(hide_completion_,false);
        const auto& result=completed->received;
        if(!closing_&&completed->ring==keys_.ring()) {
            // receive() can see a directory change before the next UI scan.
            // Publish that inventory before checking the signer's trust,
            // and revoke any older highlights that lost their trust path.
            if(completed->inventory&&keys_.update_inventory(std::move(*completed->inventory)))
                refresh_trust(transcript);
            keys_.received(result);changed=true;
            if(result.offer)notice_="Received public key. Open Web of trust to review.";
            else if(!result.notice.empty())notice_=received_row_text(result.notice);
            const auto key=result.authenticated&&keys_.trusted(result.key_id)?result.key_id:std::string{};
            if(!hide) {
                verification_key_.clear();
                verification_=std::string(mode_name(completed->config.mode))+" "+
                    std::to_string(std::lround(completed->config.carrier_hz))+" Hz · ";
                if(!key.empty()&&!result.text.empty()) {
                    verification_key_=key;
                    verification_+="Verified · "+received_row_text(result.key_filename);
                } else if(result.offer)verification_+="Public key · review in Web of trust";
                else if(!result.notice.empty())verification_+=received_row_text(result.notice);
                else verification_+="Signer no longer trusted";
            }
            if(!hide&&!result.text.empty()&&(key.empty()||!paired_verification(*completed))) {
                // Always retain the wire observation separately. Only this
                // independently recovered copy may carry the signer's key.
                if(completed->map_generation==map_generation_)
                    stations_.receive(completed->config,result.text,key,result.key_filename);
                if(completed->unterminated)chat("\n");
                chat(result.text,false,key);chat("\n",false,key);
                const auto prior=annotation_serial_;
                plot(completed->config,result.text,key,nullptr,completed->received_at);
                if(!key.empty()&&annotation_serial_!=prior&&!messages_.empty()) {
                    auto& message=messages_.front();
                    message.timing_sources=timing_sources(completed->readable,result.text);
                    message.last=completed->receipt.arrival;
                    message.decoder=completed->receipt.source;
                }
            }
        }
    }
    if(!closing_&&!busy_&&!queue_.empty()&&!keys_.busy()) {
        auto packet=std::move(queue_.front());queue_.pop_front();
        if(packet.ring==keys_.ring()) {
            worker_=execution::Task([this,packet=std::move(packet),receive_keys](std::stop_token stop) mutable {
                Result result{packet.config,packet.ring,packet.received_at,{},{},packet.unterminated,
                              std::move(packet.readable),packet.map_generation,packet.receipt};
                if(packet.wire.starts_with(coded)) {
                    try {
                        packet.wire=auth::recover(packet.wire,receive_keys);
                        if(packet.wire.empty())result.received.notice=auth::keys_disabled;
                    }
                    catch(const std::exception&) {result.received.notice="Signature or key data is incomplete or damaged.";}
                }
                try {
                    if(result.received.notice.empty()&&!stop.stop_requested()) {
                        const auto claimed=auth::completion_utc(packet.wire);
                        const auto local=auth::fresh(claimed,auth::utc_now())?
                            packet.receipt.utc:std::chrono::sys_seconds::min();
                        result.received=packet.ring->receive(packet.wire,receive_keys,local);
                        if(!result.received.text.empty())
                            result.inventory=packet.ring->keys();
                    }
                }catch(const std::exception& e) {result.received.notice=e.what();}
                std::lock_guard lock(mutex_);result_=std::move(result);
            });
            // Key admission and its session file-saving policy stay stable
            // while authentication finishes.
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
    if(!verification_key_.empty()&&!trusted(verification_key_)) {
        verification_key_.clear();verification_="Previous signer no longer trusted";
    }
    presentation.refresh_trust(trusted,transcript);
    stations_.refresh_trust(trusted);
    for(auto& message:messages_)if(!message.key.empty()&&!trusted(message.key)) {
        message.key.clear();message.timing_sources.clear();
    }
}
void Traffic::set_shellcode(bool value,ui::FieldState& transcript) {
    if(shellcode_==value)return;
    shellcode_=value;presentation.set_shellcode_mode(value,transcript);
    if(!value)for(auto& message:messages_)message.text=received_row_text(message.text);
}
void Traffic::block_unsigned(bool value,ui::FieldState& transcript) {
    blocked_=value;presentation.block_unsigned(value,transcript);stations_.block_unsigned(value);
}
std::string Traffic::receiving_status() const {
    if(!verification_.empty()||hide_completion_)return {};
    const auto progress=[](const Line& line) {
        const auto prefix=line.bytes.starts_with("DPF1.-signature-.")?"signature":
            line.bytes.starts_with("DPF1.-pubkey-.")?"public key":nullptr;
        if(!prefix||line.discard)return std::string{};
        const auto age=Waterfall::Clock::now()-line.last_byte;
        return std::string(age<std::chrono::seconds(3)?"Receiving ":"Incomplete ")+prefix+" · "+
            std::to_string(line.bytes.size())+" characters · unverified";
    };
    if(auto text=progress(tuned_);!text.empty())return text;
    for(const auto& [id,line]:tracks_) {
        auto text=progress(line);
        if(text.empty())continue;
        if(duplicate_tuned(line.config,line.bytes,line.arrival,line.preview)!=Copy::different)continue;
        return text;
    }
    return busy_||!queue_.empty()?"Checking received signature or key · unverified":std::string{};
}
std::vector<Annotation> Traffic::annotations(bool hidden,const Waterfall* plot) {
    std::vector<Annotation> result;
    result.reserve(messages_.size());
    for(auto& message:messages_) {
        // Session and monitor can publish in either order. Keep the first
        // set of SOS anchors until their capture reaches the final mark.
        // Earlier segments use whatever matching history is still retained.
        if(plot&&message.sos_snr_db&&!message.arrivals.empty()&&
           monitor_origin_==message.last.segment&&!plot->reached(message.last))continue;
        auto& displayed=result.emplace_back(message);
        message.arrivals.clear();
        displayed.visible=!hidden&&(!blocked_||!message.key.empty()||message.sos_snr_db);
        // Keep ordinary text unmodified. Hide only an exact, co-timed CW
        // duplicate. If that line grows into a longer report it reappears.
        if(displayed.visible&&!message.sos_snr_db&&message.key.empty()&&!message.observation&&
           message.config.mode==Mode::morse&&message.text=="SOS"&&message.last.sample_end) {
            displayed.visible=!std::ranges::any_of(messages_,[&](const Message& other){
                if(!other.sos_snr_db||!other.last.sample_end||other.last.segment!=message.last.segment||
                   !same_channel(other.config,message.config))return false;
                const auto [a,b]=std::minmax(other.last.sample_end,message.last.sample_end);
                return b-a<=2*Waterfall::row_samples;
            });
        }
    }
    return result;
}
void Traffic::close() {closing_=true;queue_.clear();worker_.request_stop();}
bool Traffic::ready_to_close() const {std::lock_guard lock(mutex_);return !busy_||result_.has_value();}
}
