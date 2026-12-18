#include "alsa_stub.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#if defined(__linux__) && __has_include(<sound/asound.h>)
#include <sound/asound.h>
#endif
namespace alsa_test {
// CLI subprocesses get one deterministic 48 kHz endpoint. Unit fixtures reset
// this state and configure their own devices before each contract scenario.
State state=[] {State value;value.available={"default"};value.supported_rates={48000};return value;}();
void reset(){state=State{};}
}
namespace {
struct HardwareParams {
    int access=0,format=0;unsigned channels=0,rate=0,resample=1;
    unsigned long buffer=0,period=0;
};
struct SoftwareParams {unsigned long avail_min=0,start_threshold=0;};
#if defined(__linux__) && __has_include(<sound/asound.h>)
struct Control {int card;bool gain;};
alsa_test::GainElement* gain_element(const snd_ctl_elem_id& id) {
    auto& items=alsa_test::state.gain_elements;
    const auto item=std::find_if(items.begin(),items.end(),[&](const auto& e){return e.id==id.numid;});
    return item==items.end()?nullptr:&*item;
}
void report_gain_id(snd_ctl_elem_id& id,const alsa_test::GainElement& entry) {
    id={};
    id.numid=entry.id;id.iface=entry.iface;id.device=entry.device;
    id.subdevice=entry.subdevice;id.index=entry.index;
    std::strncpy(reinterpret_cast<char*>(id.name),entry.name.c_str(),sizeof(id.name)-1);
}
#endif
}
extern "C" {
const char* datapump_test_pulse_default(int recording,const char** error,bool* configured_alsa) {
    const auto& state=alsa_test::state;
    *error=state.pulse_default_error.empty()?nullptr:state.pulse_default_error.c_str();
    *configured_alsa=state.configured_alsa;
    const auto& endpoint=recording?state.pulse_default_capture:state.pulse_default_playback;
    return endpoint?endpoint->c_str():nullptr;
}
const char* datapump_test_pulse_capture_port() {
    const auto& port=alsa_test::state.pulse_capture_port;
    return port?port->c_str():nullptr;
}
bool datapump_test_active_playback(const char* endpoint) {
    return alsa_test::state.active_playback==endpoint;
}
#if defined(__linux__) && __has_include(<sound/asound.h>)
std::size_t snd_pcm_info_sizeof(){return sizeof(snd_pcm_info);}
std::size_t snd_ctl_elem_id_sizeof(){return sizeof(snd_ctl_elem_id);}
std::size_t snd_ctl_elem_list_sizeof(){return sizeof(snd_ctl_elem_list);}
std::size_t snd_ctl_elem_info_sizeof(){return sizeof(snd_ctl_elem_info);}
std::size_t snd_ctl_elem_value_sizeof(){return sizeof(snd_ctl_elem_value);}
int snd_pcm_type(void*){return alsa_test::state.gain_hardware_pcm?0:2;}
int snd_pcm_info(void*,struct snd_pcm_info* out) {
    const auto& s=alsa_test::state;
    *out={};out->stream=s.direction;out->card=s.gain_card;
    out->device=s.gain_device;out->subdevice=s.gain_subdevice;
    return 0;
}
int snd_card_next(int* card) {
    int next=-1;
    for(const auto& endpoint:alsa_test::state.hardware_endpoints)
        if(endpoint.card>*card&&(next==-1||endpoint.card<next))next=endpoint.card;
    *card=next;
    return 0;
}
int snd_ctl_open(void** ctl,const char* name,int mode) {
    auto& s=alsa_test::state;
    if(mode==5) {
        for(const auto& endpoint:s.hardware_endpoints) {
            if(name!="hw:"+std::to_string(endpoint.card))continue;
            for(const auto& [card,error]:s.hardware_control_errors)
                if(card==endpoint.card)return error;
            *ctl=new Control{endpoint.card,false};
            return 0;
        }
        return -ENODEV;
    }
    if(mode!=1||s.gain_elements.empty()||name!="hw:"+std::to_string(s.gain_card))return -ENODEV;
    ++s.gain_opens;s.gain_card_opened=name;*ctl=new Control{s.gain_card,true};
    return 0;
}
int snd_ctl_close(void* ctl) {
    auto* control=static_cast<Control*>(ctl);
    if(control->gain)++alsa_test::state.gain_closes;
    delete control;
    return 0;
}
int snd_ctl_pcm_next_device(void* ctl,int* device) {
    const auto& control=*static_cast<Control*>(ctl);
    if(!control.gain) {
        int next=-1;
        for(const auto& endpoint:alsa_test::state.hardware_endpoints)
            if(endpoint.card==control.card&&endpoint.device>*device&&(next==-1||endpoint.device<next))next=endpoint.device;
        *device=next;
        return 0;
    }
    const auto& items=alsa_test::state.gain_capture_pcms;
    const auto next=std::find_if(items.begin(),items.end(),[&](const auto& e){return static_cast<int>(e.first)>*device;});
    *device=next==items.end()?-1:static_cast<int>(next->first);
    return 0;
}
int snd_ctl_pcm_info(void* ctl,struct snd_pcm_info* info) {
    const auto& s=alsa_test::state;
    const auto& control=*static_cast<Control*>(ctl);
    if(!control.gain) {
        const auto found=std::find_if(s.hardware_endpoints.begin(),s.hardware_endpoints.end(),[&](const auto& endpoint){
            return endpoint.card==control.card&&static_cast<unsigned>(endpoint.device)==info->device;
        });
        if(found==s.hardware_endpoints.end())return -ENXIO;
        const bool present=info->stream==SNDRV_PCM_STREAM_CAPTURE?found->capture:found->playback;
        if(!present)return -ENOENT;
        info->card=control.card;info->subdevices_count=1;
        return 0;
    }
    const auto found=std::find_if(s.gain_capture_pcms.begin(),s.gain_capture_pcms.end(),[&](const auto& e){return e.first==info->device;});
    if(found==s.gain_capture_pcms.end()||info->stream!=SNDRV_PCM_STREAM_CAPTURE)return -ENOENT;
    info->card=s.gain_card;info->subdevices_count=found->second;
    return 0;
}
int snd_ctl_elem_list(void*,struct snd_ctl_elem_list* list) {
    const auto& items=alsa_test::state.gain_elements;
    list->count=static_cast<unsigned>(items.size());
    list->used=std::min(list->space,list->count);
    for(unsigned i=0;i<list->used;++i)report_gain_id(list->pids[i],items[i]);
    return 0;
}
int snd_ctl_elem_info(void*,struct snd_ctl_elem_info* out) {
    const auto* item=gain_element(out->id);
    if(!item)return -ENOENT;
    report_gain_id(out->id,*item);
    out->type=SNDRV_CTL_ELEM_TYPE_INTEGER;out->count=item->channels;
    out->access=SNDRV_CTL_ELEM_ACCESS_READWRITE|(item->has_db?SNDRV_CTL_ELEM_ACCESS_TLV_READ:0);
    out->value.integer.min=0;out->value.integer.max=item->raw_max;out->value.integer.step=1;
    return 0;
}
int snd_ctl_elem_read(void*,snd_ctl_elem_value* out) {
    const auto* item=gain_element(out->id);
    if(!item)return -ENOENT;
    report_gain_id(out->id,*item);
    std::copy_n(item->value.begin(),item->channels,out->value.integer.value);
    return 0;
}
int snd_ctl_elem_write(void*,snd_ctl_elem_value* in) {
    auto& s=alsa_test::state;
    auto* item=gain_element(in->id);
    if(!item||std::ranges::find(s.gain_locked_ids,in->id.numid)==s.gain_locked_ids.end())return -EPERM;
    const auto channels=std::exchange(s.gain_partial_write_once,false)?1u:item->channels;
    std::copy_n(in->value.integer.value,channels,item->value.begin());
    s.gain_writes.push_back(item->id);
    return 1;
}
int snd_ctl_elem_lock(void*,snd_ctl_elem_id* id) {
    auto& s=alsa_test::state;
    if(!s.gain_allow_lock||std::ranges::find(s.gain_locked_ids,id->numid)!=s.gain_locked_ids.end())return -EBUSY;
    s.gain_locked_ids.push_back(id->numid);
    return 0;
}
int snd_ctl_elem_unlock(void*,snd_ctl_elem_id* id) {
    auto& s=alsa_test::state;
    if(!std::erase(s.gain_locked_ids,id->numid))return -EPERM;
    return 0;
}
int snd_ctl_get_dB_range(void*,const snd_ctl_elem_id* id,long* low,long* high) {
    const auto* item=gain_element(*id);
    if(!item||!item->has_db)return -ENOENT;
    *low=item->minimum_db;*high=item->minimum_db+item->raw_max*item->step_db;
    return 0;
}
int snd_ctl_convert_to_dB(void*,const snd_ctl_elem_id* id,long value,long* db) {
    const auto* item=gain_element(*id);
    if(!item||!item->has_db)return -ENOENT;
    *db=item->minimum_db+value*item->step_db;
    return 0;
}
int snd_ctl_convert_from_dB(void*,const snd_ctl_elem_id* id,long db,long* value,int round) {
    const auto* item=gain_element(*id);
    if(!item||!item->has_db)return -ENOENT;
    const auto offset=std::clamp(db-item->minimum_db,0L,item->raw_max*item->step_db);
    const auto rounding=round<0?0L:round>0?item->step_db-1:item->step_db/2;
    *value=(offset+rounding)/item->step_db;
    return 0;
}
#endif
int snd_pcm_open(void** pcm,const char* name,int direction,int mode) {
    auto& s=alsa_test::state;s.attempts.emplace_back(name);
    s.open_modes.push_back(mode);
    for(const auto& [device,error]:s.open_errors)if(device==name){if(s.after_open)s.after_open();return error;}
    if(std::find(s.available.begin(),s.available.end(),name)==s.available.end()){if(s.after_open)s.after_open();return -2;}
    *pcm=reinterpret_cast<void*>(1);s.selected=name;s.direction=direction;++s.opens;++s.live;
    if(s.after_open)s.after_open();return 0;
}
int snd_pcm_set_params(void*,int format,int access,unsigned channels,unsigned rate,int,unsigned buffer_us) {
    auto& s=alsa_test::state;s.rate=rate;s.configured.emplace_back(s.selected,rate);
    s.configured_channels.push_back(channels);
    s.requested_buffer_us.push_back(buffer_us);
    if(buffer_us<s.minimum_buffer_us)return -22;
    if(s.after_configure)s.after_configure();
    if(format!=2 || access!=3 || (channels!=1 && channels!=2))throw std::runtime_error("expected interleaved S16 ALSA PCM");
    if(std::find(s.supported_channels.begin(),s.supported_channels.end(),channels)==s.supported_channels.end())return -22;
    if(!s.supported_rates.empty() && std::find(s.supported_rates.begin(),s.supported_rates.end(),rate)==s.supported_rates.end())return -22;
    if(std::find(s.wrong_format.begin(),s.wrong_format.end(),s.selected)!=s.wrong_format.end())return -22;
    s.channels=channels;++s.configured_streams;
    if(s.direction && s.raw_capture_start) {
        s.pcm_state=2;
        s.start_threshold=(s.buffer_frames/s.period_frames)*s.period_frames;
    }
    return 0;
}
int snd_pcm_get_params(void*,unsigned long* buffer,unsigned long* period) {
    *buffer=alsa_test::state.buffer_frames;*period=alsa_test::state.period_frames;return 0;
}
int snd_pcm_hw_params_malloc(HardwareParams** params) {
    auto& s=alsa_test::state;if(!s.period_refinement)return -38;
    *params=new HardwareParams;++s.parameter_objects;return 0;
}
void snd_pcm_hw_params_free(HardwareParams* p){delete p;--alsa_test::state.parameter_objects;}
int snd_pcm_sw_params_malloc(SoftwareParams** params) {
    *params=new SoftwareParams;++alsa_test::state.parameter_objects;return 0;
}
void snd_pcm_sw_params_free(SoftwareParams* p){delete p;--alsa_test::state.parameter_objects;}
int snd_pcm_hw_params_current(void*,HardwareParams* p) {
    const auto& s=alsa_test::state;*p={3,2,s.channels,s.rate,0,s.buffer_frames,s.period_frames};return 0;
}
int snd_pcm_hw_free(void*) {
    auto& s=alsa_test::state;++s.hardware_releases;s.hardware_released=true;return s.hardware_release_result;
}
int snd_pcm_hw_params_any(void*,HardwareParams* p){
    if(!alsa_test::state.hardware_released)throw std::runtime_error("hardware still constrains period negotiation");
    *p={};return 0;
}
int snd_pcm_sw_params_current(void*,SoftwareParams* p) {
    const auto& s=alsa_test::state;*p={s.avail_min,s.start_threshold};return 0;
}
int snd_pcm_sw_params_set_start_threshold(void*,SoftwareParams* p,unsigned long threshold) {
    auto& s=alsa_test::state;++s.start_threshold_requests;
    if(s.start_threshold_result<0)return s.start_threshold_result;
    p->start_threshold=threshold;return 0;
}
int snd_pcm_hw_params_set_access(void*,HardwareParams* p,int access){p->access=access;return 0;}
int snd_pcm_hw_params_set_format(void*,HardwareParams* p,int format){p->format=format;return 0;}
int snd_pcm_hw_params_set_channels(void*,HardwareParams* p,unsigned channels){p->channels=channels;return 0;}
int snd_pcm_hw_params_set_rate(void*,HardwareParams* p,unsigned rate,int direction){
    if(direction)throw std::runtime_error("expected exact rate constraint");p->rate=rate;return 0;
}
int snd_pcm_hw_params_set_rate_resample(void*,HardwareParams* p,unsigned resample){p->resample=resample;return 0;}
int snd_pcm_hw_params_set_buffer_size(void*,HardwareParams* p,unsigned long buffer){p->buffer=buffer;return 0;}
int snd_pcm_hw_params_set_period_size_near(void*,HardwareParams* p,unsigned long* period,int*) {
    auto& s=alsa_test::state;++s.period_requests;s.requested_period=*period;
    if(s.after_period_request)s.after_period_request();
    // current() fixes all intervals and therefore cannot be modified this way.
    if(s.period_candidate_rejected || p->period)return -22;
    p->period=s.negotiated_period?s.negotiated_period:*period;*period=p->period;return 0;
}
int snd_pcm_hw_params(void*,HardwareParams* p) {
    auto& s=alsa_test::state;
    if(p->access!=3 || p->format!=2 || p->channels!=s.channels || p->rate!=s.rate ||
       p->resample!=0 || p->buffer!=s.buffer_frames || !p->period)
        throw std::runtime_error("period negotiation changed fixed hardware configuration");
    // Model a partial apply even when the driver reports failure.
    s.hardware_released=false;s.period_frames=p->period;s.avail_min=p->period;s.start_threshold=0;
    const auto n=s.hw_applies++;
    return n<s.hw_apply_results.size()?s.hw_apply_results[n]:0;
}
int snd_pcm_sw_params(void*,SoftwareParams* p) {
    auto& s=alsa_test::state;s.avail_min=p->avail_min;s.start_threshold=p->start_threshold;
    const auto n=s.sw_applies++;
    return n<s.sw_apply_results.size()?s.sw_apply_results[n]:0;
}
int snd_pcm_delay(void*,long* delay) {
    auto& s=alsa_test::state;++s.delay_calls;if(s.before_delay)s.before_delay();
    const auto result=s.delay_result<s.delay_results.size()?s.delay_results[s.delay_result++]:0;
    if(result<0)return result;
    *delay=s.delay_observation?s.delay_observation():s.delay_frames;return result;
}
int snd_pcm_state(void*) {
    auto& s=alsa_test::state;return s.observe_state?s.observe_state():s.pcm_state;
}
long snd_pcm_readi(void*,void* buffer,unsigned long count) {
    auto* pcm=static_cast<std::int16_t*>(buffer);
    auto& s=alsa_test::state;
    if(s.raw_capture_start && s.pcm_state==2) {
        ++s.prepared_capture_reads;
        if(count<s.start_threshold)return -11;
        s.pcm_state=3;++s.capture_starts;
    }
    if(s.read_result<s.read_results.size()) {
        const auto result=s.read_results[s.read_result++];
        if(result<=0)return result;
        count=std::min(count,static_cast<unsigned long>(result));
    }
    count=std::min(count,static_cast<unsigned long>(s.read_limit));
    for(std::size_t i=0;i<count;++i) {
        for(unsigned channel=0;channel<s.channels;++channel) {
            pcm[i*s.channels+channel]=s.channel_sample?s.channel_sample(s.captured,channel,s.rate):
                s.sample?s.sample(s.captured,s.rate):static_cast<std::int16_t>(s.captured%32768);
        }
        ++s.captured;
    }
    return static_cast<long>(count);
}
long snd_pcm_writei(void*,const void* buffer,unsigned long count) {
    auto& s=alsa_test::state;s.write_frames.push_back(count);if(s.before_write)s.before_write();
    if(s.write_result<s.write_results.size()) {
        const auto result=s.write_results[s.write_result++];
        if(result<=0)return result;
        count=std::min(count,static_cast<unsigned long>(result));
    }
    count=std::min(count,static_cast<unsigned long>(s.write_limit));
    const auto* pcm=static_cast<const std::int16_t*>(buffer);s.played.insert(s.played.end(),pcm,pcm+count*s.channels);if(s.after_write)s.after_write(count);
    return static_cast<long>(count);
}
int snd_pcm_recover(void*,int error,int){
    auto& s=alsa_test::state;s.recovered_errors.push_back(error);
    if(s.recover_result>=0 && s.after_recover)s.after_recover();
    return s.recover_result;
}
int snd_pcm_resume(void*) {
    auto& s=alsa_test::state;
    const auto attempt=s.resume_calls++;
    const auto result=attempt<s.resume_results.size()?s.resume_results[attempt]:-ENOSYS;
    if(s.after_resume)s.after_resume();
    return result;
}
int snd_pcm_drain(void*){
    auto& s=alsa_test::state;++s.drain_calls;
    const auto result=s.drain_result<s.drain_results.size()?s.drain_results[s.drain_result++]:0;
    if(s.after_drain)s.after_drain();
    return result;
}
int snd_pcm_drop(void*){
    auto& s=alsa_test::state;++s.drops;s.stopped=true;
    if(s.after_drop)s.after_drop();return 0;
}
int snd_pcm_prepare(void*){
    auto& s=alsa_test::state;++s.prepares;s.stopped=false;
    if(s.after_prepare)s.after_prepare();return 0;
}
int snd_pcm_close(void*){++alsa_test::state.closes;--alsa_test::state.live;return 0;}
int snd_pcm_wait(void*,int timeout){
    auto& s=alsa_test::state;if(s.before_wait)s.before_wait(timeout);
    return s.wait_result<s.wait_results.size()?s.wait_results[s.wait_result++]:1;
}
int snd_device_name_hint(int,const char*,void*** hints) {
    auto& s=alsa_test::state;auto& list=s.hints;++s.hint_calls;
    *hints=static_cast<void**>(std::calloc(list.size()+1,sizeof(void*)));
    for(std::size_t i=0;i<list.size();++i)(*hints)[i]=&list[i];
    if(s.after_hint)s.after_hint();return s.hint_error;
}
char* snd_device_name_get_hint(const void* hint,const char* id) {
    const auto& item=*static_cast<const alsa_test::Hint*>(hint);
    const auto& value=std::strcmp(id,"IOID")==0?item.io:item.name;
    if(value.empty())return nullptr;
    auto* result=static_cast<char*>(std::malloc(value.size()+1));std::memcpy(result,value.c_str(),value.size()+1);return result;
}
int snd_device_name_free_hint(void** hints){++alsa_test::state.hints_freed;std::free(hints);return 0;}
}
