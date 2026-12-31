#include <alsa/asoundlib.h>
#include <alsa/pcm_external.h>
#include <errno.h>
#include <stdint.h>
#include <poll.h>

typedef struct {
    snd_pcm_ioplug_t io;
    snd_pcm_t *source;
    unsigned long count,cut;
    int fired;
} Fixture;

static int startstop(snd_pcm_ioplug_t *io){(void)io;return 0;}
static int prepare(snd_pcm_ioplug_t *io){
    Fixture *f=io->private_data;
    if(f->fired)fprintf(stderr,"AO73CUT prepared after overrun, frames=%lu\n",f->count);
    return 0;
}
static int delay(snd_pcm_ioplug_t *io,snd_pcm_sframes_t *d){
    Fixture *f=io->private_data;
    return snd_pcm_delay(f->source,d);
}
static snd_pcm_sframes_t position(snd_pcm_ioplug_t *io){
    return (io->appl_ptr + (io->buffer_size>2400?2400:io->buffer_size/2))%io->buffer_size;
}
static snd_pcm_sframes_t transfer(snd_pcm_ioplug_t *io,const snd_pcm_channel_area_t *a,
                                 snd_pcm_uframes_t off,snd_pcm_uframes_t n){
    Fixture *f=io->private_data;
    if(!f->fired && f->count==f->cut){
        f->fired=1;
        fprintf(stderr,"AO73CUT -EPIPE after %lu source frames\n",f->count);
        snd_pcm_ioplug_set_state(io,SND_PCM_STATE_XRUN);
        return -EPIPE;
    }
    if(!f->fired && n>f->cut-f->count)n=f->cut-f->count;
    if(a->step!=16 || a->first%8)return -EINVAL;
    snd_pcm_sframes_t done=snd_pcm_readi(f->source,(char*)a->addr+a->first/8+off*2,n);
    if(done>0)f->count+=done;
    return done;
}
static int release(snd_pcm_ioplug_t *io){
    Fixture *f=io->private_data;
    snd_pcm_close(f->source);free(f);return 0;
}
static const snd_pcm_ioplug_callback_t ops={
    .start=startstop,.stop=startstop,.pointer=position,.transfer=transfer,
    .close=release,.prepare=prepare,.delay=delay
};
SND_PCM_PLUGIN_DEFINE_FUNC(ao73cut){
    (void)conf;
    if(stream!=SND_PCM_STREAM_CAPTURE)return -EINVAL;
    Fixture *f=calloc(1,sizeof(*f));if(!f)return -ENOMEM;
    f->cut=290UL*48000;
    const char *override=getenv("AO73CUT_FRAMES");
    if(override)f->cut=strtoul(override,NULL,10);
    int rc=snd_pcm_open_lconf(&f->source,"rx73",stream,0,root);
    if(rc<0){free(f);return rc;}
    rc=snd_pcm_set_params(f->source,SND_PCM_FORMAT_S16_LE,SND_PCM_ACCESS_RW_INTERLEAVED,1,48000,0,100000);
    if(rc<0){snd_pcm_close(f->source);free(f);return rc;}
    f->io=(snd_pcm_ioplug_t){.version=SND_PCM_IOPLUG_VERSION,.name="Isolated AO73 capture cut",
        .callback=&ops,.private_data=f,.poll_fd=-1,.poll_events=POLLIN};
    rc=snd_pcm_ioplug_create(&f->io,name,stream,mode);
    if(rc<0){release(&f->io);return rc;}
    const unsigned params[]={SND_PCM_ACCESS_RW_INTERLEAVED,SND_PCM_FORMAT_S16_LE,1,48000};
    for(unsigned k=0;k<4;++k)if((rc=snd_pcm_ioplug_set_param_list(&f->io,k,1,params+k))<0)goto fail;
    if((rc=snd_pcm_ioplug_set_param_minmax(&f->io,SND_PCM_IOPLUG_HW_PERIOD_BYTES,128,32768))<0 ||
       (rc=snd_pcm_ioplug_set_param_minmax(&f->io,SND_PCM_IOPLUG_HW_BUFFER_BYTES,512,131072))<0 ||
       (rc=snd_pcm_ioplug_set_param_minmax(&f->io,SND_PCM_IOPLUG_HW_PERIODS,2,32))<0)goto fail;
    *pcmp=f->io.pcm;return 0;
fail: snd_pcm_ioplug_delete(&f->io);return rc;
}
SND_PCM_PLUGIN_SYMBOL(ao73cut)
