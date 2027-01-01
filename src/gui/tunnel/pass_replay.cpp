#include "pass_replay.hpp"
#include "field_search.hpp"
#include "datapump/tunnel/tracking.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <string_view>
#include <vector>

namespace datapump::gui::tunnel_ui {
namespace {
namespace fs=std::filesystem;
namespace sn=tunnel::sonate;

constexpr std::string_view header="seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples";
constexpr std::string_view doppler_columns="\tstart_hz\tend_hz";
constexpr std::string_view view_columns="\tview_utc\tview_samples\tview_offset_hz\tview_start_hz\tview_end_hz";
constexpr unsigned rate=48000;
constexpr std::uint64_t max_samples=900ULL*rate;
constexpr unsigned max_rows=1'000'000;
constexpr unsigned row_bytes=384;
constexpr std::string_view cancelled="Pass replay cancelled";
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);

std::uintmax_t size_of(const fs::path& path,std::uintmax_t limit) {
    std::error_code ec;
    if(!fs::is_regular_file(fs::symlink_status(path,ec))||ec)
        throw Error("Pass replay requires regular capture.tsv and capture.f32le files without symlinks.");
    const auto size=fs::file_size(path,ec);
    if(ec||!size||size>limit)throw Error("Pass recording file is empty, inaccessible or too large.");
    return size;
}

template<class Number>
Number number(std::string_view s) {
    Number value{};
    const auto end=s.data()+s.size();
    const auto parsed=std::from_chars(s.data(),end,value);
    if(parsed.ec!=std::errc{}||parsed.ptr!=end)
        throw Error("Invalid number in the pass recording index.");
    return value;
}

using Mode=sn::Input;
struct Block {
    std::uint64_t seq;
    double utc,dial;
    Mode mode;
    bool gap;
    unsigned count;
    std::optional<std::pair<double,double>> correction;
    std::optional<FieldSearch::Projection> view;
};

Block parse(std::string_view line,std::uint64_t expected,unsigned columns) {
    std::array<std::string_view,14> fields{};
    for(unsigned i=0;i<columns;++i) {
        const auto sep=line.find('\t');
        if((sep==line.npos)!=(i+1==columns))
            throw Error("Invalid columns in the pass recording index.");
        fields[i]=line.substr(0,sep);
        if(sep!=line.npos)line.remove_prefix(sep+1);
    }
    Mode mode;
    if(fields[3]=="FM-D")mode=Mode::fm;
    else if(fields[3]=="USB-D")mode=Mode::usb;
    else if(fields[3]=="IF")mode=Mode::if12;
    else if(fields[3]=="IF-inverted")mode=Mode::if12_inverted;
    else throw Error("Unknown audio mode in the pass recording.");
    if(fields[4]!="0"&&fields[4]!="1")throw Error("Invalid pass discontinuity flag.");
    Block b{number<std::uint64_t>(fields[0]),number<double>(fields[1]),number<double>(fields[2]),
            mode,fields[4]=="1",number<unsigned>(fields[6]),{},{}};
    if(columns>=9&&(fields[7]!="-"||fields[8]!="-")) {
        const auto first=number<double>(fields[7]),last=number<double>(fields[8]);
        if(mode==Mode::fm||!valid_audio_ramp(mode==Mode::if12||mode==Mode::if12_inverted,first,last))
            throw Error("Invalid Doppler correction in the pass recording.");
        b.correction=std::pair{first,last};
    }
    // A manual station can leave the display-only dial unset at zero.
    if(!std::isfinite(b.utc)||b.utc<0||b.utc>253402300798.||
       !std::isfinite(b.dial)||b.dial<0||b.dial>1.e11)
        throw Error("Invalid UTC or dial frequency in the pass recording.");
    if(number<std::uint64_t>(fields[5])!=expected||!b.count||b.count>rate||
       expected+b.count>max_samples)
        throw Error("Invalid sample range in the pass recording.");
    if(columns==14&&std::any_of(fields.begin()+9,fields.end(),[](auto f){return f!="-";})) {
        const FieldSearch::Projection view{
            number<double>(fields[9]),number<std::size_t>(fields[10]),
            number<double>(fields[11]),number<double>(fields[12]),number<double>(fields[13])};
        // Live FieldSearch retains at most two seconds of raw IF. The
        // requested interval must end on the block carrying its projection.
        const double end=b.utc+double(b.count)/rate;
        const double view_end=view.utc+double(view.count)/rate;
        if(!b.correction||(mode!=Mode::if12&&mode!=Mode::if12_inverted)||
           !std::isfinite(view.utc)||view.utc<0||!view.count||view.count>84'000||
           !(std::abs(view.offset)<=4000.&&std::abs(view.first)<=500.&&std::abs(view.last)<=500.)||
           view.utc<end-2.-sn::capture_gap_seconds||view_end<b.utc-sn::capture_gap_seconds||
           view_end>end+sn::capture_gap_seconds)
            throw Error("Invalid alternate IF projection in the pass recording.");
        b.view=view;
    }
    return b;
}

void read_pcm(std::ifstream& audio,std::span<float> samples) {
    if(!audio.read(reinterpret_cast<char*>(samples.data()),std::streamsize(samples.size_bytes())))
        throw Error("Pass recording is missing audio samples.");
    for(auto& sample:samples) {
        if constexpr(std::endian::native!=std::endian::little) {
            const auto bytes=std::bit_cast<std::array<unsigned char,4>>(sample);
            std::uint32_t bits=0;
            for(unsigned i=0;i<4;++i)bits|=std::uint32_t(bytes[i])<<(8*i);
            sample=std::bit_cast<float>(bits);
        }
        if(!std::isfinite(sample)||std::abs(sample)>1.e6f)
            throw Error("Invalid audio samples in the pass recording.");
    }
}
} // namespace

std::string replay_pass(const fs::path& index,const Settings& s,const Events& events,std::stop_token stop) {
    if(stop.stop_requested())return std::string(cancelled);
    if(index.filename()!="capture.tsv")throw Error("Choose capture.tsv inside the recorded pass folder.");
    if(!tunnel::valid_channel(s.channel))throw Error("Choose a valid Tunnel channel for replay.");
    const auto raw=index.parent_path()/"capture.f32le";
    const auto index_size=size_of(index,64ULL*1024*1024);
    const auto bytes=size_of(raw,max_samples*sizeof(float));
    std::ifstream map(index,std::ios::binary),audio(raw,std::ios::binary);
    if(!map||!audio)throw Error("Cannot read the pass recording.");
    std::array<char,row_bytes> line{};
    if(!map.getline(line.data(),line.size())||map.eof())
        throw Error("Invalid pass recording index header.");
    const std::string_view signature(line.data(),std::size_t(map.gcount()-1));
    if(!signature.starts_with(header))
        throw Error("Invalid pass recording index header.");
    auto suffix=signature.substr(header.size());
    unsigned columns=7;
    if(suffix.starts_with(doppler_columns)) {
        suffix.remove_prefix(doppler_columns.size());
        columns=9;
        if(suffix==view_columns) {columns=14;suffix={};}
    }
    if(!suffix.empty())throw Error("Invalid pass recording index header.");

    sn::ProfileReceiver rx(s.keys,s.channel,false,s.sonate_profile,s.sonate_auto);
    IfAudioProjector projector;
    FieldSearch search;
    tunnel::SidebandTracker tracker;
    std::vector<float> pcm(rate);
    std::vector<tunnel::Message> messages;
    std::array<unsigned,std::tuple_size_v<sn::ProfileReceiver::Results>> verified{};
    // Defer all delivery until the final row and the exact audio length
    // agree. Running the detector on partial input never publishes a page.
    const auto collect=[&](sn::ProfileReceiver::Results results) {
        for(unsigned i=0;i<rx.size();++i) {
            if(!results[i]||!results[i]->message)continue;
            if(messages.size()>=64)throw Error("Pass recording exceeded the replay message limit.");
            ++verified[i];
            messages.push_back(std::move(*results[i]->message));
        }
    };
    std::optional<Block> previous;
    unsigned rows=0,gaps=0,next_progress=10;
    unsigned restored_views=0,unavailable_views=0;
    std::uint64_t offset=0;
    std::uintmax_t consumed=map.gcount();
    bool nominal_usb=false,tracked=false,has_if=false;
    while(consumed<index_size) {
        if(stop.stop_requested())return std::string(cancelled);
        if(++rows>max_rows||!map.getline(line.data(),line.size())||map.eof())
            throw Error("Invalid, oversized or incomplete pass recording index.");
        consumed+=map.gcount();
        const auto b=parse({line.data(),std::size_t(map.gcount()-1)},offset,columns);
        const bool wide=b.mode==Mode::if12||b.mode==Mode::if12_inverted;
        bool gap=b.gap;
        if(previous) {
            // Event records share this sequence. Missing sequence numbers
            // are normal and never infer a gap in an otherwise contiguous map.
            if(b.seq<=previous->seq)throw Error("Out-of-order pass recording sequence.");
            const auto end=previous->utc+double(previous->count)/rate;
            // Match the radio's same-mode Doppler steps. Every IF retune
            // invalidates filter state, while small FM/USB steps need not.
            gap|=std::abs(b.utc-end)>sn::capture_gap_seconds||previous->mode!=b.mode||
                 (!wide&&previous->correction.has_value()!=b.correction.has_value())||
                 (wide&&b.dial!=previous->dial)||std::abs(b.dial-previous->dial)>=1000.;
            if(gap)++gaps;
        }
        const auto captured=std::span(pcm).first(b.count);
        read_pcm(audio,captured);
        auto samples=captured;
        if(gap) {tracker.reset();search.reset();}
        std::vector<float> projected;
        const double mixer=wide&&b.correction?if_mixer_hz(b.correction->first,b.correction->second):0.;
        if(wide) {
            has_if=true;
            if(columns==14)search.capture(b.utc,b.dial,samples,{});
            projected=projector.process(samples,gap,b.mode==Mode::if12_inverted,mixer);
            if(projected.size()!=samples.size())throw Error("Invalid recorded IF input.");
            samples=projected;
        }
        // Restore the original block boundaries and continuous phase, even
        // for a recorded zero offset (the analytic FIR still adds delay).
        if(b.correction) {
            tracker.correct(samples,b.correction->first-mixer,b.correction->second-mixer);
            tracked=true;
        } else nominal_usb|=b.mode==Mode::usb;
        if(events.samples)events.samples(samples,b.mode!=Mode::fm);
        // Only the native receiver can request a window. Never pass it a
        // recorded decision or fill missing IF history with nominal audio.
        bool restored=false;
        sn::PageReceiver::AlternateProjection alternate;
        if(b.view)alternate=[&](double utc,std::size_t count) {
            auto view=search.reproject(utc,count,b.mode==Mode::if12_inverted,*b.view);
            restored|=!view.empty();
            return view;
        };
        // IF tracking uses the recorded samples directly. Applying the USB
        // display's recorded ramp to that carrier would correct it twice.
        collect(rx.consume(b.utc,wide?captured:samples,gap,b.mode,alternate));
        if(b.view) {
            if(restored)++restored_views;
            else ++unavailable_views;
        }
        previous=b;
        offset+=b.count;
        const auto percent=unsigned(100*offset*sizeof(float)/bytes);
        if(events.status&&percent>=next_progress&&percent<100) {
            events.status("Pass replay · "+std::to_string(percent)+"%");
            next_progress=percent+10;
        }
    }
    if(!rows||consumed!=index_size||offset*sizeof(float)!=bytes||
       map.peek()!=std::char_traits<char>::eof()||audio.peek()!=std::char_traits<char>::eof()||
       map.bad()||audio.bad())
        throw Error("Pass recording index and audio lengths disagree.");
    if(stop.stop_requested())return std::string(cancelled);
    collect(rx.finish_pass());
    if(stop.stop_requested())return std::string(cancelled);

    std::ostringstream summary;
    summary<<"Pass replay complete · "<<gaps<<" gaps";
    // Put verified delivery above the fold in the two-line GUI status.
    for(bool success:{true,false})for(unsigned i=0;i<rx.size();++i)
        if(bool(verified[i])==success)
            summary<<" · "<<sn::profile_name(rx.at(i).profile())<<' '<<rx.at(i).last_pass_strong()
                   <<" strong / "<<verified[i]<<" verified";
    if(has_if)summary<<" · IF carrier tracking";
    if(tracked)summary<<" · recorded Doppler on USB audio";
    if(nominal_usb)summary<<(tracked?" · some nominal USB-D":" · nominal USB-D");
    if(has_if&&columns==14)summary<<" · alternate IF views "<<restored_views<<" restored / "
                                   <<unavailable_views<<" unavailable";
    else if(has_if)summary<<" · alternate IF views not replayed";
    if(events.received)for(auto& message:messages) {
        if(stop.stop_requested())return std::string(cancelled);
        events.received(std::move(message));
    }
    return summary.str();
}
} // namespace datapump::gui::tunnel_ui
