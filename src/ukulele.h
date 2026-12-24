/* 小四弦 UGO V0.9 — 原生 SDL2 掌机版（R36S / R36H 通用）
 * 运行在 ArkOS4Clone (aarch64 Linux)，仅依赖系统 libSDL2 / libSDL2_ttf。
 * 弦序统一 GCEA：索引 0=4弦G, 1=3弦C, 2=2弦E, 3=1弦A。
 * 按键为任天堂布局：btn0=B(4弦) btn1=A(3弦) btn2=Y(1弦) btn3=X(2弦)。
 * 本文件由 V0.7 网页版功能移植：五选项卡 / 科幻八块罗盘 / 跟弹五屏 / 说明页。
 */
#ifndef UKULELE_H
#define UKULELE_H

#include <stdint.h>

#define SCREEN_W 640
#define SCREEN_H 480
#define NUM_STRINGS 4
#define NUM_DIRS 8
#define MAX_VOICES 16
#define MAX_CHORDS 64
#define MAX_LINES 128
#define MAX_CHORD_TAGS 16
#define MAX_LYRIC 128
#define MAX_SONGS 64
#define MAX_TITLE 64
#define SAMPLE_RATE 44100
/* V1.0：扫弦间隔改为调弦页可调（5~60ms，步进 5），音频逐根发声与指板逐根点亮共用此值 */
#define STRUM_GAP_DEFAULT 30
#define STRUM_GAP_MIN 5
#define STRUM_GAP_MAX 60
#define STRUM_GAP_STEP 5
#define APP_VERSION "V1.1.0"
#define APP_BUILD   "2026-12-24-v1.1.0-gizlet-gamecontroller"

/* ---------- 和弦 / 曲谱（旧 JSON 看谱格式保留） ---------- */
typedef struct { char name[16]; int frets[NUM_STRINGS]; } Chord;
typedef struct { int pos; char name[16]; } ChordTag;
typedef struct { char lyric[MAX_LYRIC]; ChordTag tags[MAX_CHORD_TAGS]; int n_tags; } SongLine;
typedef struct {
    char title[MAX_TITLE]; int bpm; int meter; int meter_den; int capo;
    char audio[128]; char keys[32];
    SongLine lines[MAX_LINES]; int n_lines;
} Song;

/* ---------- 五选项卡 + 版权弹窗 ---------- */
typedef enum {
    MODE_PLAY = 0,   /* 演奏 */
    MODE_TUNE = 1,   /* 调弦 */
    MODE_METRO = 2,  /* 节拍器 */
    MODE_HELP = 3,   /* 说明 */
    MODE_FOLLOW = 4, /* 跟弹 */
    MODE_ABOUT = 5,  /* 版权弹窗（覆盖层，不切 tab） */
    MODE_DIAG = 6    /* 按键诊断 / 校准（覆盖层，不切 tab） */
} Mode;
#define TAB_COUNT 5

/* V1.0.1：退出组合判定（纯函数，便于单元测试）。
   必须 Select 与 Start 在同一帧都处于按下状态（按住区间重叠）才返回 1；
   “先点按一个、松开、再点按另一个”（两键状态不重叠）返回 0；
   按键诊断/校准页 MODE_DIAG 下禁用，避免校准按 Select/Start 时误退出。 */
static inline int exit_combo_active(int sel_down,int start_down,int mode){
    if(mode==MODE_DIAG) return 0;
    return (sel_down && start_down) ? 1 : 0;
}

/* ---------- 跟弹五屏 ---------- */
typedef enum {
    FS_SELECT = 0,  /* 选曲 */
    FS_PREP = 1,    /* 准备 */
    FS_COUNT = 2,   /* 3-2-1 倒计时 */
    FS_PLAY = 3,    /* 演奏 */
    FS_RESULT = 4   /* 结算 */
} FollowScreen;

typedef struct { char chord[16]; int group; int sector; int beats; int start; } FSeg;
typedef struct { int midi; int beats; int start; } FNote;
typedef struct {
    char name[32]; char en[48]; char diff[16];
    int bpm; int meter;
    FNote notes[160]; int n_notes;
    FSeg segs[40]; int n_segs;
    int total_beats;
} FollowSong;

typedef struct {
    Chord library[MAX_CHORDS];
    int  n_library;
    char groups[2][NUM_DIRS][16];
    int  group;              /* 当前生效组 0=A 1=B */
    int  cur_dir;            /* 八方向 0..7，-1=居中空弦 */
    char current[16];

    int  capo;
    int  bpm;
    int  vol;                /* 0..10 */
    int  strum_gap_ms;       /* V1.0 扫弦逐根间隔 5..60ms（调弦页可调） */
    int  tuning_low_g;       /* 0=高音G 1=低音G */
    int  metro_on;
    int  metro_mode;         /* 0=人声1234 1=滴声 */
    int  metro_vol;          /* 0..10 */
    int  metro_beat;         /* 当前拍点 0..meter-1（UI 圆点用） */
    int  meter;              /* 2/3/4/6/8 */
    int  meter_den;          /* 2/4/8 */
    int  dark;               /* 1=夜间反色 */

    Mode mode;
    int  tune_focus;
    int  metro_focus;
    int  help_scroll;        /* 说明页滚动偏移（行） */

    /* 动画时间戳 */
    uint32_t strum_flash_ms;
    int      strum_flash;    /* 1=下扫 -1=上扫 */
    uint32_t string_flash[4];   /* 拨弦高亮（绝对时间） */
    uint32_t string_pluck_ms[4];/* 弦振动动画起点 */

    /* 跟弹状态 */
    FollowScreen fscreen;
    int  fsel_idx;
    int  fsong_idx;
    int  fseg_idx;
    int  f_judged_seg;   /* 本段已正确判定的段索引，-1=当前段尚未判对（每段只计一次正确） */
    int  fhits, fwrongs, fmissed;
    int  ftotal;
    uint32_t f_start_ms;
    uint32_t f_count_start;
    int  f_count_num;
    int  f_last_note;
    int  f_judge_ok;
    uint32_t f_judge_ms;
    int  f_wrong_sector;
    uint32_t f_wrong_until;
    char f_feedback[96];
    uint32_t f_fb_ms;
    int  f_beat_flash;
    uint32_t f_beat_ms;

    /* 说明页小星星示范 */
    int  tw_playing;
    uint32_t tw_next_ms;
    int  tw_idx;

    /* 按键诊断 / 校准（V0.9.2 根治 Select/Start 与十字键错位） */
    char last_raw[24];       /* 最近一次原始来源，如 "B12" / "HAT_U" */
    int  diag_btn[16];       /* 16 个按钮实时状态（供诊断页渲染） */
    int  diag_hat;           /* hat 实时值 0..15 */
    int  diag_axis[4];       /* 4 个摇杆轴实时值 */
    int  cal_active;         /* 校准向导进行中 */
    int  cal_step;           /* 0..5 正在测的目标键，6=全部测完 */
    int  cal_src[6];         /* 每个目标键记录到的原始来源 0..35，-1=未测 */
    int  cal_armed;          /* 记录一个键后，等全部松开再允许下一个 */
    int  cal_err;            /* 校准保存错误码：0正常 -1重复 -2未完成 -3写文件失败 */

    Song songs[MAX_SONGS];
    int  n_songs;
} AppState;

extern AppState g;

/* ---------- 和弦 ---------- */
void chords_init(void);
const Chord *chord_find(const char *name);
const int *chord_frets(const char *name);

/* ---------- 音频 ---------- */
int  audio_init(void);
void audio_close(void);
void audio_set_volume(float v);
void audio_set_metro_volume(float v);
void audio_pluck(int string_idx, int fret, float amp);
void audio_pluck_at(int string_idx, int fret, float amp, int delay_ms);
void audio_chord(const char *name, float amp);
void audio_strum(const char *name, int dir);   /* dir=1 下扫4321 / -1 上扫123 */
void audio_metro_beat(int beat, int mode);
void audio_melody_note(int midi, float amp);   /* 旋律单音（示范/跟弹伴奏） */
void audio_stop_all(void);
void audio_stop_metro(void);                  /* 只停节拍器，不影响拨弦 */

/* ---------- 旧 JSON 曲谱 ---------- */
int  song_load_all(const char *dir);
int  song_parse(const char *json, Song *out);

/* ---------- 跟弹 ---------- */
void follow_init(void);
void follow_enter(void);
void follow_leave(void);
void follow_select(int d);
void follow_go_prep(int idx);
void follow_start_countdown(void);
void follow_begin_play(void);
void follow_back_select(void);
void follow_judge_strum(void);
void follow_update(uint32_t now);
const FollowSong *follow_song(int idx);
int  follow_count(void);
void help_twinkle_toggle(void);   /* 说明页小星星示范播放/停止 */

/* ---------- UI ---------- */
int  ui_init(void);
void ui_close(void);
void ui_render(void);
void ui_splash(void);

/* ---------- 工具 ---------- */
float string_freq(int idx, int fret, int low_g);
void  logmsg(const char *fmt, ...);
int   ugo_system_gamepad(void);   /* Gizlet 标准 SDL_GameController 通道是否生效 */

#endif
