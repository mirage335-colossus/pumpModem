#include <alsa/asoundlib.h>
#include <errno.h>
#define TRY(x) do{int rc=(x);if(rc<0){fprintf(stderr,#x " failed: %s\n",snd_strerror(rc));return 1;}}while(0)
int main(void){
    snd_pcm_t *pcm;
    const char *limit=getenv("AO73CUT_FRAMES");
    unsigned long n=0,cut=limit?strtoul(limit,NULL,10):13920000UL;
    int fired=0;
    TRY(snd_pcm_open(&pcm,"ao73test",SND_PCM_STREAM_CAPTURE,SND_PCM_NONBLOCK));
    TRY(snd_pcm_set_params(pcm,SND_PCM_FORMAT_S16_LE,SND_PCM_ACCESS_RW_INTERLEAVED,1,48000,0,100000));
    while(n<cut+48000){
        short buf[2400];
        snd_pcm_sframes_t got=snd_pcm_readi(pcm,buf,2400);
        if(got==-EPIPE){
            if(n!=cut||++fired!=1)return 2;
            printf("readi: EPIPE at %lu, state %s\n",n,snd_pcm_state_name(snd_pcm_state(pcm)));
            TRY(snd_pcm_recover(pcm,got,1));
            continue;
        }
        if(got<=0){fprintf(stderr,"readi: %ld at %lu\n",got,n);return 3;}
        n+=got;
        snd_pcm_sframes_t d;TRY(snd_pcm_delay(pcm,&d));
    }
    TRY(snd_pcm_close(pcm));
    printf("read %lu frames with %d xruns, recovered and continued %lu frames\n",n,fired,n-cut);
    return fired==1?0:4;
}
