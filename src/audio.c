/* Karplus-Strong 拨弦合成 + SDL 音频输出（沿用 V0.5 真机验证引擎）
 * 零音频素材，纯算法生成尤克里里音色；扫弦 30ms 逐根错开，上扫只到 1/2/3 弦。
 * 新增 audio_melody_note：说明页小星星示范 / 跟弹旋律伴奏用，按 MIDI 音高发声。
 */
#include "ukulele.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

typedef struct {
    float *ring; int n, idx; float damp, amp; int active, delay;
} Voice;

static Voice voices[MAX_VOICES];
static int voice_cursor = 0;
static float master_vol = 0.7f;
static float metro_vol  = 0.5f;

static int click_left=0, click_total=0;
static float click_phase=0.f, click_freq=1500.f, click_amp=0.f, click_vol=0.5f;

/* 男声"一二三四"共振峰合成（源-滤波器），与 V0.5 一致 */
typedef struct {
    float f[3], q[3], y1[3], y2[3];
    float f0, f0_start, f0_end, phase;
    int left, total; float amp;
} MaleVoice;
static MaleVoice mv = {0};
static int voice_vol = 0;

static void male_say(int digit){
    static const float fi[4][3] = {
        {270.f,2300.f,3000.f},{520.f,1600.f,2500.f},
        {730.f,1100.f,2500.f},{400.f,1900.f,2600.f}};
    static const float f0a[4]={128.f,112.f,125.f,140.f};
    static const float f0b[4]={128.f,155.f,122.f,96.f};
    int n=digit&3;
    for(int i=0;i<3;i++){ mv.f[i]=fi[n][i]; mv.q[i]=(i==0)?7.f:(i==1)?9.f:11.f; mv.y1[i]=mv.y2[i]=0.f; }
    mv.f0_start=f0a[n]; mv.f0_end=f0b[n]; mv.f0=mv.f0_start; mv.phase=0.f;
    mv.total=(int)(SAMPLE_RATE*0.22f); mv.left=mv.total; mv.amp=0.30f;
    voice_vol=1; click_left=0; click_amp=0.f;
}

static SDL_AudioDeviceID audio_dev = 0;

float string_freq(int idx, int fret, int low_g){
    static const float open_high[4]={392.00f,261.63f,329.63f,440.00f};
    static const float open_low[4] ={196.00f,261.63f,329.63f,440.00f};
    const float *open = low_g ? open_low : open_high;
    return open[idx] * powf(2.f,(fret+g.capo)/12.f);
}

static void excite(int vi, float freq, float amp, int delay_ms){
    Voice *v=&voices[vi];
    int n=(int)(SAMPLE_RATE/freq); if(n<2) n=2;
    if(v->n!=n || !v->ring){ free(v->ring); v->ring=(float*)malloc(sizeof(float)*n); v->n=n; }
    float last=0.f;
    for(int i=0;i<n;i++){
        float white=(rand()/(float)RAND_MAX)*2.f-1.f;
        last=0.5f*(last+white); v->ring[i]=last;
    }
    v->idx=0; v->damp=0.9965f; v->amp=amp; v->active=1;
    v->delay = delay_ms<=0?0:(int)((long)SAMPLE_RATE*delay_ms/1000L);
}

void audio_pluck_at(int string_idx, int fret, float amp, int delay_ms){
    if(string_idx<0||string_idx>=NUM_STRINGS) return;
    uint32_t t0 = SDL_GetTicks() + (delay_ms>0?(uint32_t)delay_ms:0);
    g.string_flash[string_idx] = t0;   /* 高亮与振动都在实际发声时刻开始，扫弦逐根点亮 */
    g.string_pluck_ms[string_idx] = t0;
    if(!audio_dev) return;
    float f=string_freq(string_idx,fret,g.tuning_low_g);
    int vi=voice_cursor++%MAX_VOICES;
    excite(vi,f,amp,delay_ms);
}
void audio_pluck(int s,int fret,float amp){ audio_pluck_at(s,fret,amp,0); }

void audio_chord(const char *name,float amp){
    const int *fr=chord_frets(name);
    for(int s=0;s<NUM_STRINGS;s++) audio_pluck(s, fr?fr[s]:0, amp);
}

void audio_strum(const char *name,int dir){
    const int *fr=chord_frets(name);
    static const int down[4]={0,1,2,3};
    static const int up[3]={3,2,1};
    int n=(dir==1)?4:3;
    const int *order=(dir==1)?down:up;
    /* V1.0：扫弦间隔由调弦页“扫弦间隔”控制（5~60ms），声画共用，调快调慢都直观 */
    int gap=g.strum_gap_ms;
    if(gap<STRUM_GAP_MIN) gap=STRUM_GAP_MIN;
    if(gap>STRUM_GAP_MAX) gap=STRUM_GAP_MAX;
    uint32_t tbase=SDL_GetTicks();
    for(int k=0;k<n;k++){
        int s=order[k];
        /* 音频：按设定间隔逐根发声，听感是连贯扫弦 */
        audio_pluck_at(s, fr?fr[s]:0, 0.9f, k*gap);
        /* 视觉：同一间隔覆盖该弦的点亮/振动起点，指板上能看清“挨个扫到” */
        uint32_t vt=tbase+(uint32_t)(k*gap);
        g.string_flash[s]=vt;
        g.string_pluck_ms[s]=vt;
    }
    g.strum_flash=dir; g.strum_flash_ms=tbase;
}

void audio_melody_note(int midi,float amp){
    if(!audio_dev) return;
    float f=440.f*powf(2.f,(midi-69)/12.f);
    int vi=voice_cursor++%MAX_VOICES;
    excite(vi,f,amp,0);
}

void audio_metro_beat(int beat,int mode){
    int b=beat; if(b<0) b=0;
    if(mode==0){ male_say(b); return; }   /* 0=人声 1234（V0.9.2 起界面已固定传 1，保留兼容） */
    voice_vol=0; mv.left=0;
    /* V1.0：每小节第一拍重音“嘀”（高八度、更响、更长），其余拍轻音“哒”（低、轻、短）。
       4/4 即 嘀-哒-哒-哒；2/4 嘀-哒，3/4 嘀-哒-哒，6/8、8/8 同理第一拍重。 */
    int accent=(b==0);
    if(accent){
        click_freq=1760.f;          /* A6，清脆高音“嘀” */
        click_amp=0.42f;
        click_total=(int)(SAMPLE_RATE*0.060f);
    } else {
        click_freq=880.f;           /* A5，低八度“哒” */
        click_amp=0.18f;
        click_total=(int)(SAMPLE_RATE*0.040f);
    }
    click_left=click_total; click_phase=0.f; click_vol=metro_vol;
}

void audio_set_volume(float v){ if(v<0)v=0; if(v>1)v=1; master_vol=v; }
void audio_set_metro_volume(float v){ if(v<0)v=0; if(v>1)v=1; metro_vol=v; }

void audio_stop_all(void){
    for(int i=0;i<MAX_VOICES;i++){ voices[i].active=0; voices[i].delay=0; voices[i].amp=0.f; }
    click_left=0; click_amp=0.f; mv.left=0; voice_vol=0;
}
void audio_stop_metro(void){
    click_left=0; click_amp=0.f; mv.left=0; voice_vol=0;
}

static void audio_callback(void *userdata, Uint8 *stream, int len){
    (void)userdata;
    Sint16 *out=(Sint16*)stream;
    int samples=len/(int)sizeof(Sint16);
    for(int i=0;i<samples;i++){
        float plucks=0.f, click=0.f, human=0.f;
        for(int vi=0;vi<MAX_VOICES;vi++){
            Voice *v=&voices[vi];
            if(!v->active||!v->ring||v->n<=0) continue;
            if(v->delay>0){ v->delay--; continue; }
            float cur=v->ring[v->idx];
            float nxt=v->ring[(v->idx+1)%v->n];
            v->ring[v->idx]=v->damp*(cur+nxt)*0.5f;
            v->idx=(v->idx+1)%v->n;
            plucks+=cur*v->amp;
            v->amp*=0.99992f;
            if(v->amp<0.001f) v->active=0;
        }
        if(click_left>0&&click_total>0){
            float p=(float)click_left/(float)click_total;
            float env=p>0.88f?(1.f-p)/0.12f:p/0.88f;
            if(env<0)env=0;
            float wave=sinf(click_phase*2.f*3.14159f);
            click=wave*click_amp*env*click_vol;
            click_phase+=click_freq/SAMPLE_RATE;
            click_left--;
        }
        if(voice_vol&&mv.left>0&&mv.total>0){
            float p=(float)mv.left/(float)mv.total;
            float t=1.f-p;
            mv.f0=mv.f0_start+(mv.f0_end-mv.f0_start)*t;
            float glott=0.f;
            if(mv.phase<0.09f) glott=1.f-mv.phase/0.09f;
            else glott=-0.22f*sinf(mv.phase*2.f*3.14159f);
            float v=0.f;
            for(int k=0;k<3;k++){
                float bw=mv.f[k]/mv.q[k];
                float C=expf(-2.f*3.14159f*bw/SAMPLE_RATE);
                float B=2.f*expf(-3.14159f*bw/SAMPLE_RATE)*cosf(2.f*3.14159f*mv.f[k]/SAMPLE_RATE);
                float A=1.f-B+C;
                float y=A*glott+B*mv.y1[k]-C*mv.y2[k];
                mv.y2[k]=mv.y1[k]; mv.y1[k]=y;
                v+=y*(k==0?1.0f:(k==1?0.65f:0.35f));
            }
            float env=(p>0.9f)?(1.f-p)/0.1f:(p<0.15f?p/0.15f:1.f);
            human=(v*0.42f)*env*mv.amp*metro_vol;
            mv.phase+=mv.f0/SAMPLE_RATE;
            if(mv.phase>=1.f) mv.phase-=1.f;
            mv.left--;
            if(mv.left==0) voice_vol=0;
        }
        float sum=plucks*master_vol+click+human;
        if(sum>1.f)sum=1.f; if(sum<-1.f)sum=-1.f;
        out[i]=(Sint16)(sum*32767.f);
    }
}

int audio_init(void){
    if(SDL_InitSubSystem(SDL_INIT_AUDIO)<0){ logmsg("audio init failed: %s",SDL_GetError()); return -1; }
    SDL_AudioSpec want,have;
    SDL_memset(&want,0,sizeof(want));
    want.freq=SAMPLE_RATE; want.format=AUDIO_S16SYS; want.channels=1;
    want.samples=1024; want.callback=audio_callback;
    audio_dev=SDL_OpenAudioDevice(NULL,0,&want,&have,0);
    if(!audio_dev){ logmsg("open audio failed: %s",SDL_GetError()); return -1; }
    memset(voices,0,sizeof(voices));
    SDL_PauseAudioDevice(audio_dev,0);
    return 0;
}
void audio_close(void){
    if(audio_dev){ SDL_CloseAudioDevice(audio_dev); audio_dev=0; }
    for(int i=0;i<MAX_VOICES;i++) free(voices[i].ring);
}
