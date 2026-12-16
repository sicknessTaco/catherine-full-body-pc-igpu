// SPDX-License-Identifier: GPL-2.0-or-later
// Reference mixer and queue tests. No game data or physical audio device.
#include "../src/runtime_audio.c"

static int checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %d %s\n",__LINE__,#x); } } while (0)

uintptr_t runtime_lookup(const RuntimeExport *table,size_t count,const char *nid) {
    (void)table; (void)count; (void)nid; return 0;
}
#ifdef _WIN32
void compat_sleep_ns(uint64_t ns) { SDL_DelayNS(ns); }
#endif

static size_t reference(const Port *p,const unsigned char *data,unsigned char *out) {
    static const int remap[8]={0,1,2,3,6,7,4,5};
    for(int f=0;f<p->frames;f++) for(int c=0;c<p->channels;c++) {
        int t=p->channels==8 && !p->std_layout ? remap[c] : c;
        int i=f*p->channels;
        float gain=(float)p->volume[c]/VOLUME_0DB;
        if(p->is_float) {
            float v; memcpy(&v,data+4*(i+c),4); v*=gain; memcpy(out+4*(i+t),&v,4);
        } else {
            int16_t v; memcpy(&v,data+2*(i+c),2); v=(int16_t)((float)v*gain); memcpy(out+2*(i+t),&v,2);
        }
    }
    if(p->downmix) return downmix_stereo(out,(size_t)p->frames,p->is_float);
    return (size_t)(p->frames*p->channels*p->sample_bytes);
}

static unsigned char source[65537],actual[65538],expected[65537];
static void mixes(void) {
    unsigned seed=17;
    for(int format=0;format<8;format++) for(int down=0;down<2;down++)
    for(int gain=0;gain<3;gain++) for(int n=256;n<=2048;n*=2) {
        const int channels[]={1,2,8,1,2,8,8,8};
        Port p={.frames=n,.channels=channels[format],.std_layout=format>=6,
                .is_float=format>=3 && format!=6,.downmix=down && channels[format]==8};
        p.sample_bytes=p.is_float?4:2;
        for(int i=0;i<p.channels;i++) p.volume[i]=gain==0?32768:gain==1?0:(32768-i*3077);
        for(int i=0;i<n*p.channels;i++) {
            seed=seed*1664525u+1013904223u;
            int16_t v=(int16_t)(seed>>16);
            float s=(float)v/30673.0f;
            if(p.is_float) memcpy(source+1+4*i,&s,4);
            else memcpy(source+1+2*i,&v,2);
        }
        memset(actual,0x5a,sizeof(actual));
        size_t size=reference(&p,source+1,expected+1);
        size_t got=convert_audio(&p,source+1,actual+1);
        CHECK(size==got);
        CHECK(!memcmp(expected+1,actual+1,size));
        p.reference_mix=1;
        CHECK(convert_audio(&p,source+1,actual+1)==size && !memcmp(expected+1,actual+1,size));
        // The 16-bit fallback downmix uses the full 7.1 scratch buffer in place.
        CHECK(actual[0]==0x5a && actual[1+p.frames*p.channels*p.sample_bytes]==0x5a);
    }
}
static void audio_queue(void) {
    CHECK(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER,"dummy",SDL_HINT_OVERRIDE));
    CHECK(audio_init()==0);
    int id=audio_open(0,0,0,256,48000,4);
    CHECK(id>0);
    if(id<0) return;
    Port *p=&ports[id&255];
    CHECK(p->stream && p->reserve==(SDL_GetNumLogicalCPUCores()<=4?8:2));
    if(!p->stream) return;
    CHECK(SDL_PauseAudioStreamDevice(p->stream));
    float pcm[512]={0.25f};
    CHECK(audio_output(id,pcm)==512);
    CHECK(SDL_GetAudioStreamQueued(p->stream)==(int)sizeof(pcm)*(p->reserve+1));
    CHECK(SDL_ClearAudioStream(p->stream));
    CHECK(SDL_PutAudioStreamData(p->stream,pcm,sizeof(pcm)/2));
    CHECK(audio_output(id,pcm)==512);
    CHECK(SDL_GetAudioStreamQueued(p->stream)==(int)sizeof(pcm)*3/2);
    p->next_deadline_ns=now_ns()-30000000;
    CHECK(audio_output(id,pcm)==512);
    CHECK(p->next_deadline_ns>p->last_output_us*1000);
    CHECK(SDL_ClearAudioStream(p->stream));
    CHECK(audio_output(id,pcm)==512);
    CHECK(SDL_GetAudioStreamQueued(p->stream)==(int)sizeof(pcm)*(p->reserve+1));
    CHECK(audio_close(id)==0);
}
int main(void) {
    mixes();
    audio_queue();
    printf("Audio %d checks, %d failures\n",checks,failures);
    return failures!=0;
}
