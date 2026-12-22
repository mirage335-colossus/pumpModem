#include "ftx_search.hpp"

#ifdef DATAPUMP_LEGACY_VULKAN
#include "vulkan_shader.hpp"
#include <array>
#include <bit>
#include <cstring>
#include <stdexcept>
#endif

namespace datapump::legacy::detail {
#ifdef DATAPUMP_LEGACY_VULKAN
namespace vk=datapump::gpu::vulkan;
namespace {
// Mirror the integer Costas differences in ft8_lib's sync_scores. One lane
// scores one time/frequency hypothesis. No threshold, sorting or reduction
// on this side, so tied candidates reach the original heap in scan order.
const vk::Spirv& costas_binary() {
    static const auto binary=vk::compile_vulkan_shader(R"glsl(#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) readonly buffer Waterfall { uint words[]; };
layout(set=0,binding=1,std430) writeonly buffer OutputScores { int scores[]; };
layout(push_constant,std430) uniform Search {
    int bins,blocks,first,times,tones,len,groups,spacing;
    int pattern[16];
} p;
int mag(int i) { return int((words[i>>2] >> ((i&3)*8)) & 255u); }
void main() {
    int i=int(gl_GlobalInvocationID.x), freqs=p.bins-p.tones+1;
    if(i>=4*p.times*freqs)return;
    int row=i/freqs, shift=p.first+row%p.times, plane=row/p.times, base=i%freqs;
    int sum=0, weight=0;
    for(int g=0;g<p.groups;++g)for(int k=0;k<p.len;++k) {
        int at=shift+(p.tones==4?1:0)+g*p.spacing+k;
        if(at<0||at>=p.blocks)continue;
        int tone=p.pattern[p.tones==4?g*p.len+k:k];
        int index=(4*at+plane)*p.bins+base+tone;
        int v=mag(index);
        if(tone>0){sum+=v-mag(index-1);++weight;}
        if(tone+1<p.tones){sum+=v-mag(index+1);++weight;}
        if(k>0&&at>0){sum+=v-mag(index-4*p.bins);++weight;}
        if(k+1<p.len&&at+1<p.blocks){sum+=v-mag(index+4*p.bins);++weight;}
    }
    scores[i]=sum/max(weight,1);
}
)glsl");
    return binary;
}

struct Search {
    std::int32_t bins,blocks,first,times,tones,len,groups,spacing;
    std::int32_t pattern[16]{};
};
static_assert(sizeof(Search)==96 && sizeof(WF_ELEM_T)==1);
// Largest production waterfall (FT8 width, FT4 height) and start range.
// 2x2 oversampling makes every upload an integral number of packed words.
constexpr int max_bins=625,max_blocks=166,max_times=72;
}
struct FtxSearch::Device {
    // The CPU selects the winners from every normalized score. Include the
    // host-cached readback heap even on discrete devices with FP64 support.
    std::shared_ptr<vk::Shared> shared=std::make_shared<vk::Shared>(
        vk::DeviceOptions{.force_host_scoring=true},true);
    vk::Context context{shared,{1,2}};
    std::unique_ptr<vk::Pipeline> pipeline;
    std::unique_ptr<vk::Buffer> input,output;
    Device() {
        if(std::endian::native!=std::endian::little||!context.try_admit(2*vk::mib))
            throw std::runtime_error("FT waterfall packing or Vulkan workspace unavailable");
        pipeline=std::make_unique<vk::Pipeline>(context,costas_binary(),2,sizeof(Search));
        input=std::make_unique<vk::Buffer>(context,4*max_bins*max_blocks,false,vk::MappedAllocation::retry_compatible);
        output=std::make_unique<vk::Buffer>(context,4*max_bins*max_times*sizeof(std::int32_t),true,vk::MappedAllocation::retry_compatible);
        std::array buffers{input.get(),output.get()};
        context.bind(*pipeline,buffers);
    }
    ~Device(){context.settle();}
    const std::int32_t* score(const ftx_waterfall_t& wf,int first,int last) {
        const bool ft4=wf.protocol==FTX_PROTOCOL_FT4;
        const int tones=ft4?4:8;
        if(wf.time_osr!=2||wf.freq_osr!=2||wf.num_bins<tones||wf.num_bins>max_bins||
           wf.block_stride!=4*wf.num_bins||wf.num_blocks<1||wf.num_blocks>max_blocks||
           first < -max_blocks||last>max_blocks||first>=last||last-first>max_times)
            throw std::runtime_error("FT search exceeds Vulkan workspace geometry");
        Search params{wf.num_bins,wf.num_blocks,first,last-first,tones,
            ft4?FT4_LENGTH_SYNC:FT8_LENGTH_SYNC,ft4?FT4_NUM_SYNC:FT8_NUM_SYNC,ft4?FT4_SYNC_OFFSET:FT8_SYNC_OFFSET};
        if(ft4) {
            for(int g=0;g<FT4_NUM_SYNC;++g)for(int k=0;k<FT4_LENGTH_SYNC;++k)
                params.pattern[g*FT4_LENGTH_SYNC+k]=kFT4_Costas_pattern[g][k];
        } else std::copy_n(kFT8_Costas_pattern,FT8_LENGTH_SYNC,params.pattern);
        std::memcpy(input->mapped,wf.mag,static_cast<std::size_t>(wf.num_blocks*wf.block_stride));
        const auto cells=static_cast<std::size_t>(4*params.times*(wf.num_bins-tones+1));
        context.run({},[&](vk::Receipt& receipt){context.dispatch(*pipeline,params,vk::ceil_div(cells,64),receipt);});
        return static_cast<const std::int32_t*>(output->mapped);
    }
};
#else
struct FtxSearch::Device {};
#endif

FtxSearch::FtxSearch(bool gpu){gpu_enabled(gpu);}
FtxSearch::~FtxSearch()=default;
void FtxSearch::gpu_enabled(bool enabled) {
    if(enabled==enabled_)return;
    enabled_=enabled;
    failed_=false;
    device_.reset();
#ifdef DATAPUMP_LEGACY_VULKAN
    status=enabled?"GPU requested · waiting for FT data":"CPU";
#else
    status=enabled?"CPU fallback · Vulkan not built":"CPU";
#endif
}
int FtxSearch::find(const ftx_waterfall_t& wf,int limit,ftx_candidate_t* heap,int threshold,int first,int last) {
#ifdef DATAPUMP_LEGACY_VULKAN
    if(enabled_&&!failed_&&first<last) {
        try {
            if(!device_)device_=std::make_unique<Device>();
            const auto* scores=device_->score(wf,first,last);
            status="Vulkan · "+device_->shared->total.device_name;
            ++gpu_windows;
            return ftx_select_candidates_range(&wf,limit,heap,threshold,first,last,scores);
        } catch(const std::exception& error) {
            // Retry this exact interval on the CPU. Latch the failure until
            // re-enabled so driver initialization never stalls every window.
            device_.reset();
            failed_=true;
            status=std::string("CPU fallback · ")+error.what();
        }
    }
#endif
    return ftx_find_candidates_range(&wf,limit,heap,threshold,first,last);
}
}
