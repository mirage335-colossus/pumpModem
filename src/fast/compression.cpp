#include "datapump/fast/compression.hpp"
#include "datapump/speculation.h"
#include "datapump/fast/attachment.hpp"
#include <lzma.h>
#include <algorithm>
#include <array>
#include <limits>
#include <optional>

namespace datapump::fast {
namespace {
constexpr std::uint64_t maximum_content=256ULL*1024*1024;
constexpr std::uint64_t maximum_source=maximum_content+attachment::prefix_limit;
constexpr std::uint64_t decoder_memory=64ULL*1024*1024;
constexpr std::size_t small_source_limit=128;
constexpr std::size_t maximum_live_chunk=16*1024;
[[noreturn]] void fail(lzma_ret status) {
    if(status==LZMA_MEM_ERROR||status==LZMA_MEMLIMIT_ERROR)
        throw Error("Fast XZ compression memory limit exceeded");
    if(status==LZMA_BUF_ERROR)throw Error("Truncated Fast XZ source");
    throw Error("Invalid Fast XZ source or compression options");
}
struct Stream {
    lzma_stream value=LZMA_STREAM_INIT;
    ~Stream(){lzma_end(&value);}
};
void initialize_stream(lzma_stream& stream,bool low_context=false) {
    lzma_options_lzma options{};
    if(lzma_lzma_preset(&options,6))throw Error("Fast XZ compression profile unavailable");
    options.dict_size=4U*1024*1024;
    if(low_context)options.lc=options.lp=options.pb=0;
    lzma_filter filters[]={{LZMA_FILTER_LZMA2,&options},{LZMA_VLI_UNKNOWN,nullptr}};
    const auto status=lzma_stream_encoder(&stream,filters,LZMA_CHECK_CRC32);
    if(status!=LZMA_OK)fail(status);
}
Bytes encode_small_source(std::span<const std::uint8_t> source,bool low_context,std::stop_token stop) {
    if(stop.stop_requested())throw Error("Fast XZ compression cancelled");
    Stream stream;
    auto& state=stream.value;
    initialize_stream(state,low_context);
    Bytes result(static_cast<std::size_t>(xz_size_bound(source.size())));
    state.next_in=source.data();state.avail_in=source.size();
    state.next_out=result.data();state.avail_out=result.size();
    const auto status=lzma_code(&state,LZMA_FINISH);
    if(status!=LZMA_STREAM_END)fail(status);
    result.resize(result.size()-state.avail_out);
    return result;
}
struct Encoder {
    Stream stream;SourceReader reader;std::stop_token stop;
    std::array<std::uint8_t,16384> input{};
    std::optional<Bytes> small_output;
    std::size_t small_written=0;
    std::uint64_t quota,read_bytes=0;
    bool initialized=false,eof=false,done=false;
    Encoder(SourceReader source,std::uint64_t limit,std::stop_token token):reader(std::move(source)),
        stop(token),quota(std::min(limit,maximum_source)) {
        if(!reader)throw Error("Missing Fast XZ source reader");
    }
    std::size_t read_input(std::span<std::uint8_t> buffer) {
        if(stop.stop_requested())throw Error("Fast XZ compression cancelled");
        const auto count=reader(buffer);
        if(count>buffer.size())throw Error("Fast source reader exceeded its buffer");
        if(count>quota-read_bytes)throw Error("Fast source exceeds local storage quota");
        read_bytes+=count;eof=count==0;
        return count;
    }
    void initialize() {
        // Ordinary large reads start streaming immediately. Fragmented inputs
        // look ahead only far enough to distinguish a complete short source.
        auto count=read_input(input);
        const auto lookahead=std::span(input).first(small_source_limit+1);
        while(count<lookahead.size()&&!eof)count+=read_input(lookahead.subspan(count));
        if(eof) {
            const auto source=std::span(input).first(count);
            // Fewer contexts share statistics better over short inputs.
            // Keep the ordinary stream if the low-context variant does not win.
            auto standard=encode_small_source(source,false,stop);
            auto low_context=encode_small_source(source,true,stop);
            small_output=low_context.size()<standard.size()?std::move(low_context):std::move(standard);
        } else {
            auto& state=stream.value;
            initialize_stream(state);
            state.next_in=input.data();state.avail_in=count;
        }
        initialized=true;
    }
    std::size_t read(std::span<std::uint8_t> out) {
        if(done||out.empty())return 0;
        if(!initialized)initialize();
        if(small_output) {
            if(stop.stop_requested())throw Error("Fast XZ compression cancelled");
            const auto remaining=std::span(*small_output).subspan(small_written);
            const auto count=std::min(out.size(),remaining.size());
            std::copy_n(remaining.begin(),count,out.begin());
            small_written+=count;done=small_written==small_output->size();
            return count;
        }
        auto& state=stream.value;state.next_out=out.data();state.avail_out=out.size();
        while(state.avail_out&&!done) {
            if(stop.stop_requested())throw Error("Fast XZ compression cancelled");
            if(!state.avail_in&&!eof) {
                state.avail_in=read_input(input);state.next_in=input.data();
            }
            const auto old_in=state.avail_in,old_out=state.avail_out;
            const auto status=lzma_code(&state,eof?LZMA_FINISH:LZMA_RUN);
            if(status==LZMA_STREAM_END)done=true;
            else if(status!=LZMA_OK)fail(status);
            else if(old_in==state.avail_in&&old_out==state.avail_out)
                throw Error("Fast XZ encoder made no progress");
        }
        return out.size()-state.avail_out;
    }
};
struct LiveEncoder {
    Stream stream;
    SourceReader reader;
    std::stop_token stop;
    std::vector<std::uint8_t> input;
    Bytes pending;
    std::size_t pending_offset=0;
    std::uint64_t source_bytes=0;
    bool eof=false,finished=false;

    LiveEncoder(SourceReader source,std::size_t chunk_bytes,std::stop_token token)
        :reader(std::move(source)),stop(token),input(chunk_bytes) {
        if(!reader)throw Error("Missing Fast XZ source reader");
        initialize_stream(stream.value);
    }
    void encode(lzma_action action,std::size_t input_size,std::uint64_t output_limit) {
        auto& state=stream.value;
        state.next_in=input_size?input.data():nullptr;
        state.avail_in=input_size;
        pending.clear();pending_offset=0;
        std::array<std::uint8_t,4096> output{};
        for(;;) {
            const auto remaining=output_limit-pending.size();
            // Keep one probe byte available at the limit so the encoder can
            // report flush/stream completion without producing more output.
            const auto capacity=static_cast<std::size_t>(std::min<std::uint64_t>(
                output.size(),std::max<std::uint64_t>(1,remaining)));
            state.next_out=output.data();state.avail_out=capacity;
            const auto old_in=state.avail_in;
            const auto status=lzma_code(&state,action);
            const auto produced=capacity-state.avail_out;
            if(produced>output_limit-pending.size())throw Error("Fast live XZ output exceeded its checked bound");
            pending.insert(pending.end(),output.begin(),output.begin()+static_cast<std::ptrdiff_t>(produced));
            if(status==LZMA_STREAM_END) {
                if(state.avail_in)throw Error("Fast live XZ encoder ended with input remaining");
                if(action==LZMA_FINISH)finished=true;
                return;
            }
            if(status!=LZMA_OK)fail(status);
            if(stop.stop_requested())throw Error("Fast XZ compression cancelled");
            if(old_in==state.avail_in&&!produced)throw Error("Fast live XZ encoder made no progress");
        }
    }
    void prepare_next() {
        if(finished)return;
        std::size_t count=0;
        while(count<input.size()&&!eof) {
            if(stop.stop_requested())throw Error("Fast XZ compression cancelled");
            const auto n=reader(std::span(input).subspan(count));
            if(n>input.size()-count)throw Error("Fast source reader exceeded its buffer");
            if(n>std::numeric_limits<std::uint64_t>::max()-source_bytes)
                throw Error("Fast live XZ source size overflow");
            source_bytes+=n;count+=n;eof=n==0;
        }
        if(stop.stop_requested())throw Error("Fast XZ compression cancelled");
        const auto bound=live_xz_size_bound(count,input.size());
        if(count)encode(LZMA_SYNC_FLUSH,count,bound);
        else encode(LZMA_FINISH,0,bound);
    }
    std::size_t read(std::span<std::uint8_t> out) {
        if(stop.stop_requested())throw Error("Fast XZ compression cancelled");
        if(out.empty()||(finished&&pending_offset==pending.size()))return 0;
        if(pending_offset==pending.size())prepare_next();
        const auto count=std::min(out.size(),pending.size()-pending_offset);
        std::copy_n(pending.begin()+static_cast<std::ptrdiff_t>(pending_offset),count,out.begin());
        pending_offset+=count;
        return count;
    }
};
}
SourceReader xz_source(SourceReader reader,std::uint64_t quota,std::stop_token stop) {
    auto encoder=std::make_shared<Encoder>(std::move(reader),quota,stop);
    return [encoder](std::span<std::uint8_t> out){return encoder->read(out);};
}
SourceReader live_xz_source(SourceReader reader,std::size_t chunk_bytes,std::stop_token stop) {
    if(!chunk_bytes||chunk_bytes>maximum_live_chunk)
        throw Error("Fast live XZ chunk must be between 1 and 16 KiB");
    auto encoder=std::make_shared<LiveEncoder>(std::move(reader),chunk_bytes,stop);
    return [encoder](std::span<std::uint8_t> out){return encoder->read(out);};
}
PreparedXzSource prepare_xz_source(SourceReader source,std::uint64_t quota,std::stop_token stop) {
    quota=std::min(quota,maximum_source);
    const auto bound=xz_size_bound(quota);
    PreparedXzSource result;
    auto reader=xz_source([&](std::span<std::uint8_t> out) {
        const auto n=source(out);
        if(n>out.size()||n>quota-result.source_bytes)throw Error("Fast source exceeds local storage quota");
        result.source_bytes+=n;return n;
    },quota,stop);
    std::array<std::uint8_t,16384> chunk{};
    while(const auto n=reader(chunk)) {
        if(n>bound-result.encoded.size())throw Error("Fast XZ source exceeds bounded encoding storage");
        const auto required=result.encoded.size()+n;
        if(required>result.encoded.capacity())
            result.encoded.reserve(static_cast<std::size_t>(std::min<std::uint64_t>(bound,
                std::max<std::uint64_t>(required,result.encoded.capacity()*2))));
        result.encoded.insert(result.encoded.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(n));
    }
    return result;
}
PreparedXzSource prepare_xz_text(std::string_view text,std::uint64_t quota,std::stop_token stop) {
    const auto bytes=std::span(reinterpret_cast<const std::uint8_t*>(text.data()),text.size());
    const auto description=attachment::inspect(bytes);
    const auto prefix_bytes=description.prefix_bytes;
    // A complete leading envelope in a Console draft is a file too. Never
    // silently rewrite a literal draft or send a rejected name as metadata.
    if(prefix_bytes&&!text.starts_with(attachment::prefix(description.filename)))
        throw Error("Fast attachment text requires a safe ASCII filename");
    auto result=prepare_xz_source(byte_source(Bytes(bytes.begin(),bytes.end())),quota,stop);
    result.source_bytes-=prefix_bytes;
    result.attachment=prefix_bytes!=0;
    return result;
}
PreparedXzSource prepare_xz_attachment(SourceReader source,std::string_view filename,std::uint64_t quota,std::stop_token stop) {
    quota=std::min(quota,maximum_content);
    const auto prefix_bytes=attachment::prefix(filename).size();
    auto result=prepare_xz_source(attachment::source(std::move(source),filename,quota),attachment::source_limit(quota),stop);
    result.source_bytes-=prefix_bytes;
    result.attachment=true;
    return result;
}
Bytes decode_xz(std::span<const std::uint8_t> source,std::uint64_t quota) {
    const auto limit=std::min<std::uint64_t>(quota,maximum_source);
    datapump_speculation_barrier();
    Stream stream;auto& state=stream.value;
    const auto initialized=lzma_stream_decoder(&state,decoder_memory,LZMA_TELL_UNSUPPORTED_CHECK);
    if(initialized!=LZMA_OK)fail(initialized);
    state.next_in=source.data();state.avail_in=source.size();
    Bytes result;std::array<std::uint8_t,16384> chunk{};
    for(;;) {
        const auto remaining=limit-result.size();
        const auto capacity=static_cast<std::size_t>(std::min<std::uint64_t>(chunk.size(),remaining+1));
        state.next_out=chunk.data();state.avail_out=capacity;
        const auto old_in=state.avail_in;
        const auto status=lzma_code(&state,LZMA_FINISH);
        const auto produced=capacity-state.avail_out;
        if(produced>remaining)throw Error("Fast XZ output exceeds local source quota");
        datapump_speculation_barrier();
        if(result.size()+produced>result.capacity())
            result.reserve(static_cast<std::size_t>(std::min<std::uint64_t>(limit,
                std::max<std::uint64_t>(result.size()+produced,result.capacity()*2))));
        result.insert(result.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(produced));
        if(status==LZMA_STREAM_END) {
            if(state.avail_in)throw Error("Trailing bytes after the Fast XZ source");
            if(lzma_get_check(&state)!=LZMA_CHECK_CRC32)throw Error("Fast XZ source requires CRC32");
            return result;
        }
        if(status!=LZMA_OK)fail(status);
        if(old_in==state.avail_in&&!produced)throw Error("Truncated Fast XZ source");
    }
}
std::uint64_t xz_size_bound(std::uint64_t bytes) {
    if(bytes>maximum_source)throw Error("Fast source exceeds 256 MiB memory budget");
    // The liblzma single-call bound is not valid for our streaming encoder.
    // This pinned LZMA2 encoder emits <= input bytes + 6 bytes per chunk.
    // Without SYNC/FULL_FLUSH every nonfinal chunk consumes >= 1024 bytes:
    // its 65536-(OPTS+1)=61439 output threshold exceeds 53*1024+5
    // (RC_SYMBOLS_MAX per consumed byte, plus range flush); its other
    // threshold is almost 2 MiB of input. One final chunk may be shorter.
    // 128 bytes cover our one-block XZ header/check/index/footer, padding
    // and LZMA2 end marker. See docs/fast-xz.md for the pinned-source proof.
    return bytes+6*(bytes/1024+1)+128;
}
std::uint64_t live_xz_size_bound(std::uint64_t bytes,std::size_t chunk_bytes) {
    if(!chunk_bytes||chunk_bytes>maximum_live_chunk)
        throw Error("Fast live XZ chunk must be between 1 and 16 KiB");
    const auto chunk=static_cast<std::uint64_t>(chunk_bytes);
    const auto source_chunks=bytes/chunk+(bytes%chunk!=0);
    // live_xz_source fills each bounded raw chunk before flushing, so each
    // nonempty source chunk contributes exactly one synchronization flush.
    const auto flushes=source_chunks;
    if(flushes>std::numeric_limits<std::uint64_t>::max()/128)
        throw Error("Fast live XZ size bound overflow");
    const auto flush_overhead=flushes*128;
    const auto lzma_overhead=6*(bytes/1024+1)+128;
    if(bytes>std::numeric_limits<std::uint64_t>::max()-lzma_overhead||
       bytes+lzma_overhead>std::numeric_limits<std::uint64_t>::max()-flush_overhead)
        throw Error("Fast live XZ size bound overflow");
    return bytes+lzma_overhead+flush_overhead;
}
TransmitEstimate estimate_xz_transmission(const Profile& profile,bool encrypted,SourceReader source,
                                         std::uint64_t quota,std::stop_token stop,bool amateur_signed,bool mark_tape,
                                         std::size_t attachment_prefix_bytes) {
    if(attachment_prefix_bytes>attachment::prefix_limit)throw Error("Fast attachment prefix exceeds its local bound");
    std::uint64_t source_bytes=0,encoded_bytes=0;
    auto reader=xz_source([&](std::span<std::uint8_t> out) {
        const auto n=source(out);source_bytes+=n;return n;
    },quota,stop);
    std::array<std::uint8_t,16384> chunk{};
    while(const auto n=reader(chunk))encoded_bytes+=n;
    if(source_bytes<attachment_prefix_bytes)throw Error("Fast attachment source is shorter than its prefix");
    source_bytes-=attachment_prefix_bytes;
    const SourceDescription description{source_bytes,attachment_prefix_bytes!=0};
    auto result=estimate_transmission(profile,encrypted,encoded_bytes,amateur_signed,mark_tape,description);
    result.source_bps=8.*static_cast<double>(source_bytes)/result.seconds;
    return result;
}
}
