/* 跟弹模式：选曲 → 准备 → 3-2-1 倒计时 → 演奏 → 结算（对齐 V0.7 网页版）
 * 三首内置曲目（小星星 / 生日快乐 / 小毛驴），均为 C 大调 A 组，数据驱动可扩展。
 * 判定：玩家推到目标 sector 后拨弦/扫弦，150ms 节流合并一次扫弦的多根弦。
 */
#include "ukulele.h"
#include <SDL2/SDL.h>
#include <string.h>
#include <stdio.h>

/* ---------------- 内置曲目原始数据 ---------------- */
typedef struct { int midi; int beats; } MN;
typedef struct { const char *chord; int sector; int beats; } MC;
typedef struct {
    const char *name, *en, *diff;
    int bpm, meter;
    const MN *notes; int n_notes;
    const MC *chords; int n_chords;
} SongDef;

static const MN TW_NOTES[] = {
    {60,1},{60,1},{67,1},{67,1},{69,1},{69,1},{67,2},
    {65,1},{65,1},{64,1},{64,1},{62,1},{62,1},{60,2},
    {67,1},{67,1},{65,1},{65,1},{64,1},{64,1},{62,2},
    {67,1},{67,1},{65,1},{65,1},{64,1},{64,1},{62,2},
    {60,1},{60,1},{67,1},{67,1},{69,1},{69,1},{67,2},
    {65,1},{65,1},{64,1},{64,1},{62,1},{62,1},{60,2}
};
static const MC TW_CHORDS[] = {
    {"C",0,8},{"F",7,8},{"G7",6,8},{"G7",6,8},{"C",0,8},{"C",0,8}
};
static const MN BD_NOTES[] = {
    {67,1},{67,1},{69,1},{67,1},{72,1},{71,2},
    {67,1},{67,1},{69,1},{67,1},{74,1},{72,2},
    {67,1},{67,1},{67,1},{64,1},{60,1},{71,1},{69,2},
    {65,1},{65,1},{64,1},{60,1},{62,1},{60,2}
};
static const MC BD_CHORDS[] = {
    {"C",0,7},{"G7",6,7},{"F",7,8},{"C",0,7}
};
static const MN DK_NOTES[] = {
    {60,1},{60,1},{60,1},{64,1},{67,1},{67,1},{67,2},
    {69,1},{69,1},{69,1},{72,1},{67,2},
    {65,1},{65,1},{65,1},{69,1},{64,1},{64,1},{64,2},
    {62,1},{62,1},{62,1},{62,1},{67,2},
    {60,1},{60,1},{60,1},{64,1},{67,1},{67,1},{67,2},
    {69,1},{69,1},{69,1},{72,1},{67,2},
    {65,1},{65,1},{65,1},{69,1},{64,1},{64,1},{64,1},{64,1},{64,2},
    {62,1},{62,1},{62,1},{64,1},{60,2}
};
static const MC DK_CHORDS[] = {
    {"C",0,8},{"C",0,6},{"F",7,8},{"G",1,6},
    {"C",0,8},{"C",0,6},{"F",7,10},{"C",0,6}
};

static const SongDef DEFS[3] = {
    {"小星星","Twinkle Twinkle Little Star","入门",92,4,
        TW_NOTES,(int)(sizeof(TW_NOTES)/sizeof(TW_NOTES[0])),
        TW_CHORDS,(int)(sizeof(TW_CHORDS)/sizeof(TW_CHORDS[0]))},
    {"生日快乐","Happy Birthday","简单",100,3,
        BD_NOTES,(int)(sizeof(BD_NOTES)/sizeof(BD_NOTES[0])),
        BD_CHORDS,(int)(sizeof(BD_CHORDS)/sizeof(BD_CHORDS[0]))},
    {"小毛驴","Little Donkey","进阶",112,2,
        DK_NOTES,(int)(sizeof(DK_NOTES)/sizeof(DK_NOTES[0])),
        DK_CHORDS,(int)(sizeof(DK_CHORDS)/sizeof(DK_CHORDS[0]))}
};

static FollowSong songs[3];
static int built = 0;

static void build_songs(void){
    if(built) return;
    for(int i=0;i<3;i++){
        FollowSong *s=&songs[i];
        const SongDef *d=&DEFS[i];
        strncpy(s->name,d->name,sizeof(s->name)-1);
        strncpy(s->en,d->en,sizeof(s->en)-1);
        strncpy(s->diff,d->diff,sizeof(s->diff)-1);
        s->bpm=d->bpm; s->meter=d->meter;
        int beat=0;
        for(int n=0;n<d->n_notes && n<160;n++){
            s->notes[n].midi=d->notes[n].midi;
            s->notes[n].beats=d->notes[n].beats;
            s->notes[n].start=beat;
            beat+=d->notes[n].beats;
        }
        s->n_notes=d->n_notes;
        s->total_beats=beat;
        int cb=0;
        for(int c=0;c<d->n_chords && c<40;c++){
            s->segs[c].group=0;
            s->segs[c].sector=d->chords[c].sector;
            s->segs[c].beats=d->chords[c].beats;
            s->segs[c].start=cb;
            strncpy(s->segs[c].chord,d->chords[c].chord,sizeof(s->segs[c].chord)-1);
            cb+=d->chords[c].beats;
        }
        s->n_segs=d->n_chords;
    }
    built=1;
}

int follow_count(void){ build_songs(); return 3; }
const FollowSong *follow_song(int idx){ build_songs(); if(idx<0||idx>=3)return NULL; return &songs[idx]; }

void follow_init(void){
    build_songs();
    g.fscreen=FS_SELECT; g.fsel_idx=0; g.fsong_idx=-1;
    g.fseg_idx=-1; g.f_judged_seg=-1; g.fhits=g.fwrongs=g.fmissed=0;
    g.f_feedback[0]=0;
}

void follow_enter(void){
    /* 每次进入跟弹 tab 都从选曲屏开始（对齐 V0.7 enterFollowTab） */
    follow_init();
    g.mode=MODE_FOLLOW;
    g.group=0;
    g.cur_dir=-1;
    strcpy(g.current,"");
}

void follow_leave(void){
    /* 切离跟弹：停倒计时/演奏/旋律，复位选曲 */
    g.fscreen=FS_SELECT; g.fsong_idx=-1; g.fseg_idx=-1; g.f_judged_seg=-1;
    g.fhits=g.fwrongs=g.fmissed=0;
    g.f_feedback[0]=0;
    g.tw_playing=0;
}

void follow_select(int d){
    int n=follow_count();
    g.fsel_idx=(g.fsel_idx+d+n)%n;
}

void follow_go_prep(int idx){
    if(idx<0||idx>=follow_count()) return;
    g.fsong_idx=idx;
    g.fscreen=FS_PREP;
    g.fseg_idx=0; g.f_judged_seg=-1;
    g.fhits=g.fwrongs=g.fmissed=0;
    g.group=0;
    g.f_feedback[0]=0;
    /* 准备页不替玩家推方向；玩家在倒计时期间可自行预推第一个方向 */
    g.cur_dir=-1; g.current[0]=0;
}

void follow_start_countdown(void){
    if(g.fsong_idx<0) return;
    g.fscreen=FS_COUNT;
    g.f_count_start=SDL_GetTicks();
    g.f_count_num=0; /* 0=显示3 */
    g.fseg_idx=0; g.f_judged_seg=-1; g.fhits=g.fwrongs=g.fmissed=0;
    g.f_feedback[0]=0;
    g.group=0;
    /* 保留玩家在倒计时期间预推的方向，不强制复位（对齐 V0.7） */
}

void follow_begin_play(void){
    const FollowSong *s=follow_song(g.fsong_idx);
    if(!s) return;
    g.fscreen=FS_PLAY;
    g.f_start_ms=SDL_GetTicks()+220;
    g.f_last_note=-1;
    g.fseg_idx=0;
    g.f_judged_seg=-1;
    g.f_judge_ms=0;
    g.f_wrong_sector=-1;
    g.f_beat_flash=0;
    strcpy(g.current,s->segs[0].chord);
}

void follow_back_select(void){
    g.fscreen=FS_SELECT; g.fsong_idx=-1; g.fseg_idx=-1; g.f_judged_seg=-1;
    g.fhits=g.fwrongs=g.fmissed=0; g.f_feedback[0]=0;
    g.cur_dir=-1; strcpy(g.current,"");
}

static void finish_follow(void){
    const FollowSong *s=follow_song(g.fsong_idx);
    if(!s || g.fscreen!=FS_PLAY) return;
    /* 最后一段时间窗结束仍未判对 → 补一次漏弹 */
    int last=s->n_segs-1;
    if(last>=0 && g.f_judged_seg!=last) g.fmissed++;
    g.fscreen=FS_RESULT;
    g.f_feedback[0]=0;
}

void follow_judge_strum(void){
    if(g.fscreen!=FS_PLAY||g.fsong_idx<0) return;
    const FollowSong *s=follow_song(g.fsong_idx);
    if(!s||g.fseg_idx<0||g.fseg_idx>=s->n_segs) return;
    uint32_t now=SDL_GetTicks();
    /* 本段已判对：后续拨弦照常发声，但不再重复计数（每段只计一次正确） */
    if(g.f_judged_seg==g.fseg_idx) return;
    if(now-g.f_judge_ms<150) return;
    g.f_judge_ms=now;
    const FSeg *seg=&s->segs[g.fseg_idx];
    int pick=g.cur_dir;
    if(pick==seg->sector && g.group==seg->group){
        g.fhits++;
        g.f_judged_seg=g.fseg_idx;
        g.f_judge_ok=1; g.f_judge_ms=now;
        snprintf(g.f_feedback,sizeof(g.f_feedback),"正确！%s 和弦",seg->chord);
        g.f_fb_ms=now;
    }else{
        /* 拨错只累计错误次数，不锁定本段：玩家可在同一时间窗内纠正方向再拨 */
        g.fwrongs++;
        g.f_judge_ok=0; g.f_judge_ms=now;
        g.f_wrong_sector=pick; g.f_wrong_until=now+450;
        const char *want=seg->chord;
        const char *got = pick>=0 ? g.groups[g.group][pick] : "空弦";
        snprintf(g.f_feedback,sizeof(g.f_feedback),"现在是 %s，应推到对应方向选 %s",got,want);
        g.f_fb_ms=now;
    }
}

void follow_update(uint32_t now){
    if(g.mode!=MODE_FOLLOW) return;
    const FollowSong *s=follow_song(g.fsong_idx);

    if(g.fscreen==FS_COUNT){
        int step=(int)((now-g.f_count_start)/750);
        if(step!=g.f_count_num){
            g.f_count_num=step;
            if(step>=4) follow_begin_play();
        }
        return;
    }

    if(g.fscreen==FS_PLAY && s){
        float beatMs=60000.0f/s->bpm;
        /* 有符号差值：正式开始前有 220ms 提前量，now 可能小于 f_start，
           用 uint32 直接减会下溢成巨大值导致段判断/结束判断全错。 */
        int32_t delta=(int32_t)(now-g.f_start_ms);
        float curBeat=(float)delta/beatMs;
        if(curBeat<0) curBeat=0;

        /* 旋律音符按时间触发 */
        while(g.f_last_note+1<s->n_notes &&
              s->notes[g.f_last_note+1].start<=curBeat){
            g.f_last_note++;
            audio_melody_note(s->notes[g.f_last_note].midi,0.55f);
        }

        /* 当前和弦段 */
        int idx=-1;
        for(int i=0;i<s->n_segs;i++){
            const FSeg *seg=&s->segs[i];
            if(curBeat>=seg->start && curBeat<seg->start+seg->beats){ idx=i; break; }
        }
        if(idx<0) idx=s->n_segs-1;
        if(idx!=g.fseg_idx){
            /* 旧段时间窗结束仍未判对 → 计一次漏弹 */
            int old=g.fseg_idx;
            if(old>=0 && old<s->n_segs && g.f_judged_seg!=old) g.fmissed++;
            g.fseg_idx=idx;
            g.f_judged_seg=-1;   /* 新段尚未判定 */
            g.f_judge_ms=0;      /* 重置扫弦节流，保证新段第一次拨弦必判定 */
            strcpy(g.current,s->segs[idx].chord);
            g.f_beat_flash=1; g.f_beat_ms=now;
        }

        /* 结束 */
        uint32_t totalMs=(uint32_t)(s->total_beats*beatMs)+420;
        if((int32_t)(now-g.f_start_ms)>=(int32_t)totalMs) finish_follow();

        /* 错误方向高亮超时 */
        if(g.f_wrong_sector>=0 && now>g.f_wrong_until) g.f_wrong_sector=-1;
        return;
    }

    /* 说明页小星星示范（独立于跟弹屏） */
    if(g.tw_playing && g.mode==MODE_HELP){
        static const int TW_MIDI[]={
            60,60,67,67,69,69,67,65,65,64,64,62,62,60,
            67,67,65,65,64,64,62,67,67,65,65,64,64,62,
            60,60,67,67,69,69,67,65,65,64,64,62,62,60};
        static const int TW_BEATS[]={
            1,1,1,1,1,1,2,1,1,1,1,1,1,2,
            1,1,1,1,1,1,2,1,1,1,1,1,1,2,
            1,1,1,1,1,1,2,1,1,1,1,1,1,2};
        int n=sizeof(TW_MIDI)/sizeof(TW_MIDI[0]);
        if(g.tw_idx<n && now>=g.tw_next_ms){
            audio_melody_note(TW_MIDI[g.tw_idx],0.6f);
            g.tw_next_ms=now+ (uint32_t)(TW_BEATS[g.tw_idx]*60000.0f/92.0f);
            g.tw_idx++;
        }
        if(g.tw_idx>=n){ g.tw_playing=0; }
    }
}

void help_twinkle_toggle(void){
    if(g.tw_playing){ g.tw_playing=0; return; }
    g.tw_playing=1; g.tw_idx=0; g.tw_next_ms=SDL_GetTicks()+60;
}
