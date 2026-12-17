#include "datapump/compression.hpp"
#include "datapump/speculation.h"
#include <lzma.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <new>
#include <utility>

namespace datapump::compression {
namespace {
constexpr std::size_t allocator_allowance=64U*1024U;

struct Profile {
    lzma_options_lzma options{};
    lzma_filter filters[2]{};
    Profile() {
        if(lzma_lzma_preset(&options,9U|LZMA_PRESET_EXTREME))
            throw Error("The bundled LZMA2 encoder does not support its fixed profile");
        // Fixed local profile; no received length determines dictionary size.
        options.dict_size=static_cast<std::uint32_t>(lzma2_dictionary_bytes);
        filters[0]={LZMA_FILTER_LZMA2,&options};
        filters[1]={LZMA_VLI_UNKNOWN,nullptr};
    }
    Profile(const Profile&)=delete;
    Profile& operator=(const Profile&)=delete;
};

std::size_t workspace(bool encoding) {
    Profile profile;
    const auto bytes=encoding?lzma_raw_encoder_memusage(profile.filters):
                              lzma_raw_decoder_memusage(profile.filters);
    if(bytes>std::numeric_limits<std::size_t>::max()-allocator_allowance)
        throw Error("Invalid LZMA2 workspace requirement");
    return static_cast<std::size_t>(bytes)+allocator_allowance;
}

// liblzma's estimates are checked before initialization, while this allocator
// enforces the supplied limit on actual simultaneously allocated scratch,
// including the bookkeeping below. No C callback can throw across the C API.
struct Budget {
    struct alignas(std::max_align_t) Allocation { std::size_t size; };
    std::size_t limit;
    std::size_t used=0;
    static void* allocate(void* opaque,std::size_t count,std::size_t size) noexcept {
        auto& budget=*static_cast<Budget*>(opaque);
        if(size&&count>std::numeric_limits<std::size_t>::max()/size)return nullptr;
        const auto bytes=count*size;
        if(bytes>std::numeric_limits<std::size_t>::max()-sizeof(Allocation))return nullptr;
        const auto total=bytes+sizeof(Allocation);
        if(total>budget.limit-budget.used)return nullptr;
        auto* allocation=static_cast<Allocation*>(std::malloc(total));
        if(!allocation)return nullptr;
        allocation->size=total;budget.used+=total;
        return allocation+1;
    }
    static void release(void* opaque,void* pointer) noexcept {
        if(!pointer)return;
        auto& budget=*static_cast<Budget*>(opaque);
        auto* allocation=static_cast<Allocation*>(pointer)-1;
        budget.used-=allocation->size;
        std::free(allocation);
    }
};

[[noreturn]] void fail(lzma_ret status) {
    if(status==LZMA_MEM_ERROR||status==LZMA_MEMLIMIT_ERROR)
        throw Error("LZMA2 compression workspace limit or available memory exhausted");
    if(status==LZMA_DATA_ERROR||status==LZMA_FORMAT_ERROR||status==LZMA_OPTIONS_ERROR)
        throw Error("Invalid raw LZMA2 stream or options");
    if(status==LZMA_BUF_ERROR)throw Error("Truncated raw LZMA2 stream");
    throw Error("LZMA2 codec failed");
}

struct Stream {
    Budget budget;
    lzma_allocator allocator;
    lzma_stream value=LZMA_STREAM_INIT;
    explicit Stream(std::size_t limit):budget{limit},
        allocator{Budget::allocate,Budget::release,&budget} { value.allocator=&allocator; }
    ~Stream() { lzma_end(&value); }
    Stream(const Stream&)=delete;
    Stream& operator=(const Stream&)=delete;
};

void check_workspace(std::size_t limit,bool encoding) {
    if(workspace(encoding)>limit)throw Error("LZMA2 compression workspace limit exceeded");
}

Lzma2Decoded process(std::span<const std::uint8_t> input,std::size_t output_limit,
                     std::size_t workspace_limit,bool encoding) {
    output_limit=std::min(output_limit,Bytes{}.max_size());
    const auto scratch=std::min(workspace_limit,encoding?long_encoder_limit:long_decoder_limit);
    check_workspace(scratch,encoding);
    datapump_speculation_barrier();
    Profile profile;Stream stream(scratch);
    const auto initialized=encoding?lzma_raw_encoder(&stream.value,profile.filters):
                                    lzma_raw_decoder(&stream.value,profile.filters);
    if(initialized!=LZMA_OK)fail(initialized);
    stream.value.next_in=input.data();stream.value.avail_in=input.size();
    Lzma2Decoded result;std::array<std::uint8_t,16384> chunk{};
    for(;;) {
        const auto remaining=output_limit-result.data.size();
        // One spare output byte detects expansion beyond an exactly full quota.
        const auto capacity=remaining<chunk.size()?remaining+1:chunk.size();
        stream.value.next_out=chunk.data();stream.value.avail_out=capacity;
        const auto old_in=stream.value.avail_in;
        const auto status=lzma_code(&stream.value,LZMA_FINISH);
        const auto produced=capacity-stream.value.avail_out;
        if(produced>remaining)throw Error("LZMA2 output limit exceeded");
        datapump_speculation_barrier();
        result.data.insert(result.data.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(produced));
        if(status==LZMA_STREAM_END) {
            if(encoding && stream.value.avail_in)throw Error("LZMA2 encoder did not consume its input");
            result.consumed_bytes=input.size()-stream.value.avail_in;return result;
        }
        if(status!=LZMA_OK && status!=LZMA_BUF_ERROR)fail(status);
        if(status==LZMA_BUF_ERROR || (old_in==stream.value.avail_in && !produced))
            throw Error(encoding?"LZMA2 encoder made no progress":"Truncated raw LZMA2 stream");
    }
}
}

struct XzCheck::Impl {
    static constexpr std::size_t memory_limit=16U*1024U*1024U;
    Stream stream{memory_limit};
    XzStatus status=XzStatus::checking;
    std::size_t position=0, input_size=0, expanded=0, output_limit;
    bool started=false;

    explicit Impl(std::size_t limit):output_limit(std::min(limit,default_memory_limit)) {
        const auto result=lzma_stream_decoder(&stream.value,memory_limit,
            LZMA_TELL_ANY_CHECK);
        if(result!=LZMA_OK)
            status=result==LZMA_MEM_ERROR||result==LZMA_MEMLIMIT_ERROR
                ?XzStatus::limited:XzStatus::unsupported;
    }
    XzStatus finish(XzStatus result) {
        status=result;
        lzma_end(&stream.value);
        return status;
    }
    XzStatus advance(std::span<const std::uint8_t> input,Bytes* collected=nullptr) {
        if(status!=XzStatus::checking)return status;
        if(!started) { input_size=input.size(); started=true; }
        if(input.size()!=input_size)return finish(XzStatus::corrupted);

        // The decoder must never retain caller-owned pointers between calls.
        auto& s=stream.value;
        struct ClearPointers {
            lzma_stream& s;
            ~ClearPointers() { s.next_in=nullptr; s.avail_in=0; s.next_out=nullptr; s.avail_out=0; }
        } clear{s};
        constexpr std::size_t input_step=64U*1024U, output_step=256U*1024U;
        const auto supplied=std::min(input_step,input.size()-position);
        s.next_in=supplied?input.data()+position:nullptr;
        s.avail_in=supplied;
        const auto action=position+supplied==input.size()?LZMA_FINISH:LZMA_RUN;
        std::array<std::uint8_t,16384> scratch{};
        std::size_t produced_step=0;
        bool stalled=false;
        while(produced_step<output_step) {
            const auto remaining=output_limit-expanded;
            // One extra byte detects expansion beyond an exactly full limit.
            const auto capacity=std::min({scratch.size(),output_step-produced_step,
                remaining<scratch.size()?remaining+1:scratch.size()});
            s.next_out=scratch.data(); s.avail_out=capacity;
            const auto before=s.avail_in;
            const auto result=lzma_code(&s,action);
            const auto produced=capacity-s.avail_out;
            position+=before-s.avail_in;
            if(produced>remaining)return finish(XzStatus::limited);
            expanded+=produced; produced_step+=produced;
            if(collected) {
                datapump_speculation_barrier();
                collected->insert(collected->end(),scratch.begin(),
                                  scratch.begin()+static_cast<std::ptrdiff_t>(produced));
            }
            switch(result) {
            case LZMA_GET_CHECK: {
                const auto check=lzma_get_check(&s);
                if(check!=LZMA_CHECK_CRC64)return finish(XzStatus::corrupted);
                if(!lzma_check_is_supported(check))return finish(XzStatus::unsupported);
                stalled=false;
                continue;
            }
            case LZMA_STREAM_END:
                if(position!=input.size())return finish(XzStatus::corrupted);
                return finish(XzStatus::passed);
            case LZMA_MEM_ERROR: case LZMA_MEMLIMIT_ERROR:
                return finish(XzStatus::limited);
            case LZMA_OPTIONS_ERROR: case LZMA_UNSUPPORTED_CHECK:
                return finish(XzStatus::unsupported);
            case LZMA_OK: break;
            default: return finish(XzStatus::corrupted);
            }
            if(!s.avail_in && action==LZMA_RUN)return XzStatus::checking;
            if(before==s.avail_in && !produced) {
                if(stalled)return finish(XzStatus::corrupted);
                stalled=true;
            } else stalled=false;
        }
        return XzStatus::checking;
    }
};

XzCheck::XzCheck(std::size_t output_limit):impl_(std::make_unique<Impl>(output_limit)) {}
XzCheck::~XzCheck()=default;
XzStatus XzCheck::advance(std::span<const std::uint8_t> input) { return impl_->advance(input); }
std::size_t XzCheck::decoded_size() const { return impl_->expanded; }

struct XzEncoder::Impl {
    static constexpr std::size_t encoder_memory_limit=128U*1024U*1024U;
    Stream stream{encoder_memory_limit};
    std::size_t input_size, output_limit, position=0;
    Bytes result;
    bool finished=false, stalled=false;

    Impl(std::size_t size,std::size_t limit):input_size(size),
        output_limit(std::min({limit,default_memory_limit,Bytes{}.max_size()})) {
        lzma_options_lzma options{};
        if(lzma_lzma_preset(&options,9U|LZMA_PRESET_EXTREME) || !lzma_check_is_supported(LZMA_CHECK_CRC64))
            throw Error("XZ encoder profile is unavailable");
        options.dict_size=static_cast<std::uint32_t>(std::clamp<std::size_t>(input_size,4096U,4U*1024U*1024U));
        const lzma_filter filters[]={{LZMA_FILTER_LZMA2,&options},{LZMA_VLI_UNKNOWN,nullptr}};
        const auto workspace=lzma_raw_encoder_memusage(filters);
        if(workspace>encoder_memory_limit-allocator_allowance)
            throw Error("XZ encoder workspace limit exceeded");
        if(lzma_stream_encoder(&stream.value,filters,LZMA_CHECK_CRC64)!=LZMA_OK)
            throw Error("Cannot initialize XZ encoder");
    }
    std::optional<Bytes> advance(std::span<const std::uint8_t> input) {
        if(finished)throw Error("XZ encoder has already finished");
        if(input.size()!=input_size)throw Error("XZ encoder input size changed");
        auto& s=stream.value;
        struct ClearPointers {
            lzma_stream& s;
            ~ClearPointers() { s.next_in=nullptr; s.avail_in=0; s.next_out=nullptr; s.avail_out=0; }
        } clear{s};
        constexpr std::size_t input_step=8192;
        const auto supplied=std::min(input_step,input_size-position);
        s.next_in=supplied?input.data()+position:nullptr; s.avail_in=supplied;
        const auto action=position+supplied==input_size?LZMA_FINISH:LZMA_RUN;
        std::array<std::uint8_t,16384> scratch{};
        const auto remaining=output_limit-result.size();
        const auto capacity=remaining<scratch.size()?remaining+1:scratch.size();
        s.next_out=scratch.data(); s.avail_out=capacity;
        const auto before=s.avail_in;
        const auto status=lzma_code(&s,action);
        position+=before-s.avail_in;
        const auto produced=capacity-s.avail_out;
        if(produced>remaining)throw Error("XZ encoded output limit exceeded");
        result.insert(result.end(),scratch.begin(),scratch.begin()+static_cast<std::ptrdiff_t>(produced));
        if(status==LZMA_STREAM_END) {
            if(position!=input_size)throw Error("XZ encoder did not consume its input");
            finished=true;
            lzma_end(&s);
            return std::move(result);
        }
        if(status!=LZMA_OK)throw Error("XZ encoding failed");
        if(before==s.avail_in && !produced) {
            if(stalled)throw Error("XZ encoder made no progress");
            stalled=true;
        } else stalled=false;
        return std::nullopt;
    }
};

XzEncoder::XzEncoder(std::size_t input_size,std::size_t output_limit) try
    :impl_(std::make_unique<Impl>(input_size,output_limit)) {}
catch(const std::bad_alloc&) { throw Error("Not enough memory for XZ encoding"); }
XzEncoder::~XzEncoder()=default;
std::optional<Bytes> XzEncoder::advance(std::span<const std::uint8_t> input) try {
    return impl_->advance(input);
} catch(const std::bad_alloc&) { impl_->finished=true; throw Error("Not enough memory for XZ encoding"); }
  catch(const std::length_error&) { impl_->finished=true; throw Error("XZ encoded output is too large"); }
  catch(...) { impl_->finished=true; throw; }

Bytes encode_xz(std::span<const std::uint8_t> input,std::size_t output_limit) {
    XzEncoder encoder(input.size(),output_limit);
    for(;;)if(auto result=encoder.advance(input))return std::move(*result);
}

Bytes decode_xz(std::span<const std::uint8_t> input,std::size_t output_limit) try {
    XzCheck check(output_limit);
    Bytes result;
    XzStatus status;
    do { status=check.impl_->advance(input,&result); } while(status==XzStatus::checking);
    if(status==XzStatus::limited)throw Error("XZ decoding resource limit exceeded");
    if(status==XzStatus::unsupported)throw Error("XZ decoding is unsupported");
    if(status!=XzStatus::passed)throw Error("Invalid XZ attachment stream");
    return result;
} catch(const std::bad_alloc&) { throw Error("Not enough memory for XZ decoding"); }
  catch(const std::length_error&) { throw Error("XZ decoded output is too large"); }

std::size_t lzma2_encoder_workspace() { return workspace(true); }
std::size_t lzma2_decoder_workspace() { return workspace(false); }
Bytes encode_lzma2(std::span<const std::uint8_t> input,std::size_t output_limit,
                   std::size_t workspace_limit) try {
    return process(input,output_limit,workspace_limit,true).data;
} catch(const std::bad_alloc&) { throw Error("Not enough memory for LZMA2 encoding"); }
  catch(const std::length_error&) { throw Error("LZMA2 encoded output is too large"); }
Lzma2Decoded decode_lzma2(std::span<const std::uint8_t> encoded,std::size_t output_limit,
                        std::size_t workspace_limit) try {
    return process(encoded,output_limit,workspace_limit,false);
} catch(const std::bad_alloc&) { throw Error("Not enough memory for LZMA2 decoding"); }
  catch(const std::length_error&) { throw Error("LZMA2 decoded output is too large"); }
}
