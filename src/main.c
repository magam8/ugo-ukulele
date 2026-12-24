/* 小四弦 UGO V0.9 主程序（原生 SDL2 / aarch64 掌机版）
 * 由 V0.7 网页版功能移植，输入层沿用 v2.5 真机验证的单通道方案：
 *   只用 joystick 原始编号 + keymap.txt 可配置映射，不启用 GameController 双通道。
 *
 * 【V0.9.3 键位（R36H / GO-Super Gamepad 真机诊断+run.log 实测，默认即正确）】
 *   btn0=B(4弦) btn1=A(3弦) btn2=X(2弦) btn3=Y(1弦)
 *   btn4=L1 点按切换 A/B 和弦组（切换后保持，不再按住临时切）
 *   btn5=R1 节拍器开/关（仅演奏页/节拍器页）
 *   btn6=L2 上一个选项卡  btn7=R2 下一个选项卡
 *   十字键：btn8=上 btn9=下 btn10=左 btn11=右（R36H 实测连续编号）
 *   btn12=Select 全局切换白天/黑夜主题（跟弹演奏中=返回选曲）；Select+Start 同时按住 = 退出软件（V1.0.1 起严格同时，不接受先后点按）
 *   btn13=Start 版权说明弹窗（全局，版权页按 A 退出）
 *   注：R36S 等标准布局机器若编号不同，说明页按 L1 进「按键诊断/校准」6 步自动改写 keymap.txt。
 *   十字键：演奏页 左/右=变调夹-/+；设置页 上下选行/左右调值；说明页 上下滚动；跟弹页 导航
 *   左摇杆=八方向和弦（回中=空弦）；右摇杆上推=下扫4321，下推=上扫123
 */
#include "ukulele.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#ifdef _WIN32
  #include <direct.h>    /* _chdir：切到 exe 目录。不 include <windows.h>，
                            避免 wingdi.h 的 GDI 函数 Chord 与本工程 Chord 结构体重名冲突 */
#else
  #include <unistd.h>    /* chdir */
  #include <sys/stat.h>  /* mkdir */
  #include <sys/types.h>
#endif

/* V1.0.1-Win：把工作目录切到可执行文件所在目录。
   资源（assets 字体、songs 曲谱、keymap.txt、run.log）全部用相对路径，
   双击 exe / 从快捷方式或别的目录启动时，CWD 可能不是 exe 目录，必须先切过去。
   SDL_GetBasePath 跨平台返回 exe 所在目录（Windows 内部 GetModuleFileNameW，
   Linux 读 /proc/self/exe），且不要求先 SDL_Init；路径带尾部分隔符，chdir 可直接用。
   掌机 Linux 上 UGO.sh 已 cd 到 UGO/，这里再切一次结果相同，无副作用。 */
static void chdir_to_exe(void){
    const char *base=SDL_GetBasePath();
    if(!base || !*base) return;
#ifdef _WIN32
    /* SDL_GetBasePath 返回 UTF-8。转成 UTF-16LE 后用 _wchdir 切目录，
       保证 exe 放在中文/空格路径（如“桌面\小四弦UGO”）下也能正确定位资源；
       若用 ANSI 的 _chdir，中文路径会因代码页不符而乱码、找不到字体和歌曲。
       Windows 的 wchar_t 即 UTF-16LE，转换结果可直接强转。 */
    char *w=SDL_iconv_string("UTF-16LE","UTF-8",base,(size_t)strlen(base)+1);
    if(w){ _wchdir((const wchar_t*)w); SDL_free(w); }
    else { _chdir(base); }   /* 极端情况下转换失败的兜底 */
#else
    {
        /* Gizlet 启动时 cwd 已是包根目录；若注入了 GIZLET_APP_DIR 则显式对齐。
           旧 ArkOS 绿色包没有该变量，仍回到可执行文件所在目录。 */
        const char *appdir=getenv("GIZLET_APP_DIR");
        if(appdir&&*appdir){ chdir(appdir); return; }
        chdir(base);
    }
#endif
}

/* Gizlet/质子OS：包目录只读，只有 GIZLET_SAVE_DIR 可写；
   未注入该变量时（旧 ArkOS 绿色包/桌面调试）回退当前工作目录。 */
static const char *ugo_save_dir(void){
    const char *d=getenv("GIZLET_SAVE_DIR");
    return (d&&*d)?d:NULL;
}
static void ugo_prepare_dirs(void){
#ifndef _WIN32
    const char *d=ugo_save_dir();
    if(d&&*d) mkdir(d,0755);
#endif
}
static void ugo_save_path(char *out,size_t n,const char *name){
    const char *d=ugo_save_dir();
    if(d&&*d) snprintf(out,n,"%s/%s",d,name);
    else snprintf(out,n,"%s",name);
}

AppState g;

void logmsg(const char *fmt, ...){
    char buf[512];
    va_list ap; va_start(ap,fmt);
    vsnprintf(buf,sizeof(buf),fmt,ap);
    va_end(ap);
    fprintf(stderr,"[UGo] %s\n",buf);
    char logpath[512];
    ugo_save_path(logpath,sizeof(logpath),"run.log");
    FILE *fp=fopen(logpath,"a");
    if(fp){ fprintf(fp,"%s\n",buf); fclose(fp); }
}

static SDL_Joystick *joy = NULL;
static SDL_GameController *g_gc = NULL;
static int g_gc_prev[SDL_CONTROLLER_BUTTON_MAX];
static int g_lx=0, g_ly=1, g_ry=3;
static int last_dir=-1, last_ry=0;
static uint32_t last_strum_ms=0;
static uint32_t metro_ms=0;
static uint32_t last_frame_ms=0;
static Mode prev_mode = MODE_PLAY;

enum { LK_A=0,LK_B,LK_X,LK_Y,LK_L1,LK_R1,LK_L2,LK_R2,
       LK_HOME,LK_UP,LK_DOWN,LK_LEFT,LK_RIGHT,LK_SEL,LK_START,LK_N };
static int lk_state[LK_N]={0};
static int joy_btn_prev[32]={0};
static uint32_t last_raw_log_ms=0;

/* ---------------- keymap.txt 可配置映射（真机自救关键，勿删） ---------------- */
#define KEYSRC_BTN_BASE 0
#define KEYSRC_HAT_U 32
#define KEYSRC_HAT_D 33
#define KEYSRC_HAT_L 34
#define KEYSRC_HAT_R 35
#define KEYSRC_N 36
static int keysrc_to_lk[KEYSRC_N];
static const char *const LK_NAME[LK_N] = {
    "A","B","X","Y","L1","R1","L2","R2","HOME","UP","DOWN","LEFT","RIGHT","SEL","START"
};
static const char *const HAT_NAME[4]={"HAT_U","HAT_D","HAT_L","HAT_R"};
static const char *keysrc_name(int s){
    static char buf[8];
    if(s>=0&&s<32){ snprintf(buf,sizeof(buf),"B%d",s); return buf; }
    if(s>=KEYSRC_HAT_U&&s<=KEYSRC_HAT_R) return HAT_NAME[s-KEYSRC_HAT_U];
    return "?";
}
static void keymap_default(void){
    for(int i=0;i<KEYSRC_N;i++) keysrc_to_lk[i]=-1;
    keysrc_to_lk[KEYSRC_HAT_U]=LK_UP; keysrc_to_lk[KEYSRC_HAT_D]=LK_DOWN;
    keysrc_to_lk[KEYSRC_HAT_L]=LK_LEFT; keysrc_to_lk[KEYSRC_HAT_R]=LK_RIGHT;
#ifdef _WIN32
    /* Windows / XInput（Xbox 360/One/Series、蓝牙 Xbox、北通等 XInput 模式）标准编号，
       与 SDL2 Windows XInput/HIDAPI 后端一致：
       B0=A B1=B B2=X B3=Y；B4=LB(L1) B5=RB(R1)；B6=Back(Select) B7=Start；
       B8=左摇杆按下 B9=右摇杆按下（备用切页 L2/R2）；B10=Guide(HOME)。
       十字键走 hat0（HAT_U/D/L/R，上面已映射）；左摇杆 a0/a1、右摇杆 a2/a3；
       扳机 LT=a4 / RT=a5 是模拟轴，在 poll_buttons 里转成 L2/R2。
       键名→弦：A=3弦 B=4弦 X=2弦 Y=1弦（与掌机说明一致）。 */
    keysrc_to_lk[0]=LK_A;  keysrc_to_lk[1]=LK_B;  keysrc_to_lk[2]=LK_X;  keysrc_to_lk[3]=LK_Y;
    keysrc_to_lk[4]=LK_L1; keysrc_to_lk[5]=LK_R1;
    keysrc_to_lk[6]=LK_SEL; keysrc_to_lk[7]=LK_START;
    keysrc_to_lk[8]=LK_L2; keysrc_to_lk[9]=LK_R2;   /* 左右摇杆按下：备用切页 */
    keysrc_to_lk[10]=LK_HOME;
#else
    keysrc_to_lk[0]=LK_B;  keysrc_to_lk[1]=LK_A;  keysrc_to_lk[2]=LK_X;  keysrc_to_lk[3]=LK_Y;
    keysrc_to_lk[4]=LK_L1; keysrc_to_lk[5]=LK_R1; keysrc_to_lk[6]=LK_L2; keysrc_to_lk[7]=LK_R2;
    keysrc_to_lk[16]=LK_HOME;
    /* V0.9.3：R36H（GO-Super Gamepad）真机诊断+run.log 实测编号——
       十字键四方向连续占用 B8/B9/B10/B11（上/下/左/右），Select/Start 为 B12/B13。
       旧默认按标准布局 B8/B9=Select/Start、B12/B13=上/下，正好把上下与 Select/Start 对调。
       左右 B10/B11 两台机器一致；hat 通道保留，兼容走 hat 的机器。 */
    keysrc_to_lk[8]=LK_UP;    keysrc_to_lk[9]=LK_DOWN;
    keysrc_to_lk[10]=LK_LEFT; keysrc_to_lk[11]=LK_RIGHT;
    keysrc_to_lk[12]=LK_SEL;  keysrc_to_lk[13]=LK_START;
#endif
    /* Gizlet 系统设置里的 A/B 键位互换：仅在系统注入 GIZLET_SWAP_AB 时交换
       物理 B0/B1 对应的逻辑 A/B（即 3/4 弦与确认/返回）。用户机内校准文件优先。 */
    {
        const char *sw=getenv("GIZLET_SWAP_AB");
        if(sw&&(sw[0]=='1'||sw[0]=='t'||sw[0]=='T'||sw[0]=='y'||sw[0]=='Y')){
            int b0=keysrc_to_lk[0], b1=keysrc_to_lk[1];
            keysrc_to_lk[0]=b1; keysrc_to_lk[1]=b0;
        }
    }
}
static int parse_keysrc(const char *s){
    if(!s||!*s) return -1;
    char t[32]; int n=0;
    for(const char *p=s;*p&&n<31;p++) t[n++]=(*p>='a'&&*p<='z')?(*p-'a'+'A'):*p;
    t[n]=0;
    if(t[0]=='B'){ int v=atoi(t+1); if(t[1]&&v>=0&&v<32&&t[1]>='0'&&t[1]<='9') return v; }
    if(!strcmp(t,"BUTTON0")) return 0;
    if(!strcmp(t,"HAT_U")||!strcmp(t,"UP")) return KEYSRC_HAT_U;
    if(!strcmp(t,"HAT_D")||!strcmp(t,"DOWN")) return KEYSRC_HAT_D;
    if(!strcmp(t,"HAT_L")||!strcmp(t,"LEFT")) return KEYSRC_HAT_L;
    if(!strcmp(t,"HAT_R")||!strcmp(t,"RIGHT")) return KEYSRC_HAT_R;
    return -1;
}
static int parse_lk(const char *s){
    if(!s||!*s) return -2;
    char t[32]; int n=0;
    for(const char *p=s;*p&&n<31;p++) t[n++]=(*p>='a'&&*p<='z')?(*p-'a'+'A'):*p;
    t[n]=0;
    if(!strcmp(t,"NONE")||!strcmp(t,"OFF")||!strcmp(t,"-")||!strcmp(t,"-1")) return -1;
    for(int i=0;i<LK_N;i++) if(!strcmp(t,LK_NAME[i])) return i;
    return -2;
}
static int keymap_load(const char *path){
    FILE *f=fopen(path,"r");
    if(!f){ logmsg("未找到 %s → 使用内置默认映射",path); return 0; }
    char line[256]; int ok=0,bad=0;
    while(fgets(line,sizeof(line),f)){
        char *hash=strchr(line,'#'); if(hash)*hash=0;
        char *eq=strchr(line,'='); if(!eq) continue;
        *eq=0;
        char *src=line,*fn=eq+1;
        while(*src==' '||*src=='\t') src++;
        while(*fn==' '||*fn=='\t') fn++;
        char *e=src+strlen(src); while(e>src&&(e[-1]==' '||e[-1]=='\t'||e[-1]=='\r'||e[-1]=='\n')) *--e=0;
        e=fn+strlen(fn); while(e>fn&&(e[-1]==' '||e[-1]=='\t'||e[-1]=='\r'||e[-1]=='\n')) *--e=0;
        if(!*src||!*fn) continue;
        int s=parse_keysrc(src),k=parse_lk(fn);
        if(s>=0&&k>=-1){ keysrc_to_lk[s]=k; ok++; }
        else { logmsg("配置行无法识别，已跳过: %s=%s",src,fn); bad++; }
    }
    fclose(f);
    logmsg("按键配置 %s：生效 %d 条，跳过 %d 条",path,ok,bad);
    return ok;
}
static void keymap_dump(void){
    logmsg("----- 当前按键映射（物理来源 → 功能）-----");
    for(int i=0;i<KEYSRC_N;i++){ int k=keysrc_to_lk[i]; if(k>=0) logmsg("  %-6s -> %s",keysrc_name(i),LK_NAME[k]); }
    logmsg("-------------------------------------------");
}
static int joy_to_lk(int b){ if(b<0||b>=32)return -1; return keysrc_to_lk[b]; }

/* ---------------- Gizlet 标准手柄通道 ----------------
   Gizlet Launcher 会按系统按键设置和 GIZLET_SWAP_AB 生成
   SDL_GAMECONTROLLERCONFIG。此时不能再用旧 ArkOS 的 B8..B13 原始键号表，
   也不能二次交换 A/B；SDL 标准按钮名已经是系统确认后的逻辑位置。 */
static int gizlet_standard_pad_env(void){
    const char *app=getenv("GIZLET_APP_DIR");
    const char *rt=getenv("GIZLET_RUNTIME_1");
    const char *sdlcfg=getenv("SDL_GAMECONTROLLERCONFIG");
    const char *inputcfg=getenv("GIZLET_INPUT_CONFIG");
    const char *swap=getenv("GIZLET_SWAP_AB");
    return (app&&*app) &&
           ((rt&&*rt) || (sdlcfg&&*sdlcfg) || (inputcfg&&*inputcfg) || swap);
}
int ugo_system_gamepad(void){ return g_gc != NULL; }

static int gc_button_to_lk(SDL_GameControllerButton b){
    switch(b){
        case SDL_CONTROLLER_BUTTON_A:             return LK_A;
        case SDL_CONTROLLER_BUTTON_B:             return LK_B;
        case SDL_CONTROLLER_BUTTON_X:             return LK_X;
        case SDL_CONTROLLER_BUTTON_Y:             return LK_Y;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return LK_L1;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return LK_R1;
        case SDL_CONTROLLER_BUTTON_BACK:          return LK_SEL;
        case SDL_CONTROLLER_BUTTON_START:         return LK_START;
        case SDL_CONTROLLER_BUTTON_DPAD_UP:       return LK_UP;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     return LK_DOWN;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     return LK_LEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    return LK_RIGHT;
        default: return -1;
    }
}

static void gc_poll(int raw[LK_N]){
    if(!g_gc) return;
    for(int b=0;b<SDL_CONTROLLER_BUTTON_MAX;b++){
        int down=SDL_GameControllerGetButton(g_gc,(SDL_GameControllerButton)b)?1:0;
        if(down!=g_gc_prev[b]){
            if(down){
                int k=gc_button_to_lk((SDL_GameControllerButton)b);
                const char *bn=SDL_GameControllerGetStringForButton((SDL_GameControllerButton)b);
                snprintf(g.last_raw,sizeof(g.last_raw),"GC:%s",bn?bn:"?");
                logmsg("【标准手柄】%s 按下 → %s",bn?bn:"?",k>=0?LK_NAME[k]:"未绑定");
            }
            g_gc_prev[b]=down;
        }
        if(down){
            int k=gc_button_to_lk((SDL_GameControllerButton)b);
            if(k>=0) raw[k]=1;
        }
    }

    /* 线性扳机：R36S/R36H 若把 L2/R2 暴露为模拟轴，则并入切页键。 */
    static int lt_prev=0, rt_prev=0;
    Sint16 lt=SDL_GameControllerGetAxis(g_gc,SDL_CONTROLLER_AXIS_TRIGGERLEFT);
    Sint16 rt=SDL_GameControllerGetAxis(g_gc,SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
    int lt_dn=(lt>12000), rt_dn=(rt>12000);
    if(lt_dn&&!lt_prev){ logmsg("标准手柄 LT=%d → L2",(int)lt); snprintf(g.last_raw,sizeof(g.last_raw),"GC_LT"); }
    if(rt_dn&&!rt_prev){ logmsg("标准手柄 RT=%d → R2",(int)rt); snprintf(g.last_raw,sizeof(g.last_raw),"GC_RT"); }
    lt_prev=lt_dn; rt_prev=rt_dn;
    if(lt_dn) raw[LK_L2]=1;
    if(rt_dn) raw[LK_R2]=1;
}

/* ---------------- V0.9.2 机内按键校准（旧 ArkOS 原始通道） ---------------- */
static const char *const CAL_NAME[6]={"十字键 上","十字键 下","十字键 左","十字键 右","Select 选择","Start 开始"};
static const int CAL_LK[6]={LK_UP,LK_DOWN,LK_LEFT,LK_RIGHT,LK_SEL,LK_START};
static int cal_save(void){
    /* 重复来源检测：两个功能不能共用同一个物理编号 */
    for(int i=0;i<6;i++){
        if(g.cal_src[i]<0) return -2;
        for(int j=i+1;j<6;j++)
            if(g.cal_src[j]>=0 && g.cal_src[i]==g.cal_src[j]) return -1;
    }
    for(int i=0;i<6;i++) keysrc_to_lk[g.cal_src[i]]=CAL_LK[i];
    /* 写完整 keymap.txt（与 keymap_load 兼容，下次启动自动加载）。
       Gizlet 包目录只读，必须写到 GIZLET_SAVE_DIR。 */
    char kp[512];
    ugo_save_path(kp,sizeof(kp),"keymap.txt");
    FILE *fp=fopen(kp,"w");
    if(!fp){ logmsg("校准保存失败：无法写入 %s（存档目录不可写？）",kp); return -3; }
    fprintf(fp,"# 小四弦 UGO 按键映射（V0.9.3 机内校准自动生成，可手工编辑）\n");
    fprintf(fp,"# 物理来源 = 功能；B0..B31=手柄按钮编号，HAT_U/D/L/R=十字键方向\n");
    fprintf(fp,"# 功能名：A B X Y L1 R1 L2 R2 HOME UP DOWN LEFT RIGHT SEL START NONE\n");
    for(int i=0;i<KEYSRC_N;i++){
        int k=keysrc_to_lk[i];
        if(k>=0) fprintf(fp,"%s=%s\n",keysrc_name(i),LK_NAME[k]);
    }
    fclose(fp);
    keymap_dump();
    logmsg("按键校准已保存到 keymap.txt 并立即生效");
    return 0;
}

/* ---------------- 基础工具 ---------------- */
static void quit_app(void){
    logmsg("退出小四弦 UGO（Select+Start / HOME / F5）");
    if(g_gc) SDL_GameControllerClose(g_gc);
    else if(joy) SDL_JoystickClose(joy);
    audio_close(); ui_close(); SDL_Quit();
    exit(0);
}
static int stick_dir(Sint16 x,Sint16 y){
    float nx=x/32768.f, ny=y/32768.f;
    if(nx*nx+ny*ny < 0.40f*0.40f) return -1;
    float ang=atan2f(nx,-ny);
    if(ang<0) ang+=2.f*(float)M_PI;
    return ((int)(ang/((float)M_PI/4.f)+0.5f))%8;
}
static void set_chord_by_dir(int d){
    if(d<0){ g.current[0]=0; g.cur_dir=-1; return; }
    g.cur_dir=d;
    strncpy(g.current,g.groups[g.group][d],sizeof(g.current)-1);
}
static void toggle_group(void){
    /* V0.7：L1 点按 toggle A/B 并保持 */
    g.group ^= 1;
    if(g.cur_dir>=0) set_chord_by_dir(g.cur_dir);
    logmsg("L1 切换和弦组 → %s 组", g.group?"B":"A");
}
/* V1.0.1：统一开启入口。开启瞬间立即播放第 1 拍重音“嘀”，并把当前拍置 0，
   使“声音”和“页面第 1 个圆点高亮”严格同帧；之后主循环每到一拍再推进。 */
static void metro_start(void){
    g.metro_on=1;
    g.metro_beat=0;
    metro_ms=SDL_GetTicks();
    audio_metro_beat(0,1);
    logmsg("节拍器 开（立即第1拍重音 嘀）");
}
static void metro_stop(void){
    g.metro_on=0;
    audio_stop_metro();
    logmsg("节拍器 关");
}
static void toggle_metro(void){
    if(g.metro_on) metro_stop();
    else metro_start();
}
static void stop_metro(void){
    if(g.metro_on) metro_stop();
}

static const Mode TAB_MODES[TAB_COUNT]={MODE_PLAY,MODE_TUNE,MODE_METRO,MODE_HELP,MODE_FOLLOW};
static const char *TAB_NAMES[TAB_COUNT]={"演奏","调弦","节拍器","说明","跟弹"};
static int tab_of(Mode m){
    switch(m){
        case MODE_TUNE: return 1;
        case MODE_METRO: return 2;
        case MODE_HELP: return 3;
        case MODE_FOLLOW: return 4;
        default: return 0;
    }
}
static void set_mode(Mode m){
    if(m==g.mode) return;
    /* 离开当前页的清理 */
    if(g.mode==MODE_FOLLOW) follow_leave();
    if(g.mode==MODE_PLAY || g.mode==MODE_METRO) stop_metro();
    audio_stop_metro();
    g.mode=m;
    if(m==MODE_TUNE) g.tune_focus=0;
    if(m==MODE_METRO) g.metro_focus=0;
    if(m==MODE_HELP) g.help_scroll=0;
    if(m==MODE_FOLLOW) follow_enter();
    logmsg("页面: %s", TAB_NAMES[tab_of(m)]);
}
static void switch_tab(int d){
    if(g.mode==MODE_ABOUT || g.mode==MODE_DIAG) return;
    int t=(tab_of(g.mode)+d+TAB_COUNT)%TAB_COUNT;
    set_mode(TAB_MODES[t]);
}

/* ---------------- 调弦页 / 节拍器页 导航 ---------------- */
static const int METER_NUMS[5]={2,3,4,6,8};
static const int METER_DENS[5]={4,4,4,8,8};
static int meter_idx(void){
    for(int i=0;i<5;i++) if(METER_NUMS[i]==g.meter && METER_DENS[i]==g.meter_den) return i;
    return 2;
}
static void cycle_meter(int d){
    int i=meter_idx();
    i=(i+d+5)%5;
    g.meter=METER_NUMS[i]; g.meter_den=METER_DENS[i];
}
static void tune_adjust(int d){
    switch(g.tune_focus){
        case 0: g.tuning_low_g = d>0?1:0; break;                 /* 调弦 高/低G */
        case 1: g.capo = (g.capo+d+13)%13; break;               /* 变调夹 0..12 */
        case 2: g.vol = (g.vol+d+11)%11; audio_set_volume(g.vol/10.f); break;
        case 3: g.dark = d>0?1:0; break;                        /* 主题 白天/黑夜 */
        case 4: {                                                /* V1.0 扫弦间隔 5..60ms，步进5，端点钳制 */
            int v=g.strum_gap_ms+d*STRUM_GAP_STEP;
            if(v<STRUM_GAP_MIN) v=STRUM_GAP_MIN;
            if(v>STRUM_GAP_MAX) v=STRUM_GAP_MAX;
            g.strum_gap_ms=v;
            break;
        }
    }
}
static void tune_confirm(void){
    if(g.tune_focus==0) g.tuning_low_g^=1;
    else if(g.tune_focus==3) g.dark^=1;
}
static void metro_adjust(int d){
    /* V0.9.2 去掉“声音方式”，固定滴声；焦点 0开关 1速度 2音量 3拍号 */
    switch(g.metro_focus){
        case 0: toggle_metro(); break;   /* V1.0.1 统一走 metro_start/stop，保证首拍立即重音 */
        case 1: g.bpm += d*5; if(g.bpm<40)g.bpm=40; if(g.bpm>200)g.bpm=200; break;
        case 2: g.metro_vol=(g.metro_vol+d+11)%11; audio_set_metro_volume(g.metro_vol/10.f); break;
        case 3: cycle_meter(d); break;
    }
}
static void metro_confirm(void){
    if(g.metro_focus==0) toggle_metro();
}

/* ---------------- 跟弹页按键 ---------------- */
static void follow_button(int k){
    switch(g.fscreen){
        case FS_SELECT:
            if(k==LK_UP) follow_select(-1);
            else if(k==LK_DOWN) follow_select(1);
            else if(k==LK_A) follow_go_prep(g.fsel_idx);
            else if(k==LK_B) set_mode(MODE_PLAY);
            break;
        case FS_PREP:
            if(k==LK_A) follow_start_countdown();
            else if(k==LK_B) follow_back_select();
            break;
        case FS_COUNT:
            if(k==LK_B) g.fscreen=FS_PREP;
            break;
        case FS_PLAY:
            /* ABXY 拨弦在 lk_press 统一处理并触发判定；返回选曲由 Select 键处理（见 lk_press） */
            break;
        case FS_RESULT:
            if(k==LK_A) follow_start_countdown();   /* 再来一次 */
            else if(k==LK_B) follow_back_select();
            break;
    }
}

/* ---------------- 拨弦 / 扫弦（含跟弹判定） ---------------- */
static void do_pluck(int s){
    const int *fr=chord_frets(g.current);
    audio_pluck(s, fr?fr[s]:0, 1.f);
    if(g.mode==MODE_FOLLOW && g.fscreen==FS_PLAY) follow_judge_strum();
}
static void do_strum(int dir){
    audio_strum(g.current[0]?g.current:"U", dir);
    if(g.mode==MODE_FOLLOW && g.fscreen==FS_PLAY) follow_judge_strum();
}

/* ---------------- 逻辑键按下（边沿触发，一次按下一次动作） ---------------- */
static void lk_press(int k){
    /* 按键诊断/校准覆盖层：A 开始/保存，B 返回；校准中其余键屏蔽（原始编号由 poll_buttons 捕获） */
    if(g.mode==MODE_DIAG){
        if(g.cal_active){
            if(g.cal_step>=6){
                if(k==LK_A){
                    int rc=cal_save();
                    if(rc==0){ g.cal_active=0; g.cal_err=0; }
                    else g.cal_err=rc;
                }
                else if(k==LK_B){ g.cal_active=0; g.cal_err=0; logmsg("校准已取消"); }
            } else if(k==LK_B){ g.cal_active=0; g.cal_err=0; logmsg("校准已取消"); }
        } else {
            if(k==LK_A){
                g.cal_active=1; g.cal_step=0; g.cal_armed=1; g.cal_err=0;
                for(int i=0;i<6;i++) g.cal_src[i]=-1;
                logmsg("开始按键校准：请依次按 上/下/左/右/Select/Start");
            }
            else if(k==LK_B){ g.mode=MODE_HELP; }
        }
        return;
    }

    /* 版权弹窗覆盖层：只认 Start / B / HOME，其余屏蔽 */
    if(g.mode==MODE_ABOUT){
        if(k==LK_START||k==LK_B){ g.mode=prev_mode; logmsg("版权页关闭"); }
        else if(k==LK_A){ logmsg("版权页 A 键 → 退出软件"); quit_app(); }
        else if(k==LK_HOME) quit_app();
        return;
    }

    /* 全局：Start 版权（任何 tab） */
    if(k==LK_START){ prev_mode=g.mode; g.mode=MODE_ABOUT; logmsg("打开版权说明"); return; }
    if(k==LK_HOME){ quit_app(); return; }

    /* 全局：L2/R2 切选项卡 */
    if(k==LK_L2){ switch_tab(-1); return; }
    if(k==LK_R2){ switch_tab(1); return; }

    /* 全局：R1 节拍器开关（仅演奏页/节拍器页，避免干扰跟弹） */
    if(k==LK_R1){
        if(g.mode==MODE_PLAY||g.mode==MODE_METRO) toggle_metro();
        return;
    }
    /* Select（V0.9.2）：全局切换白天/夜间主题；跟弹演奏中保留“返回选曲”逃生口 */
    if(k==LK_SEL){
        if(g.mode==MODE_FOLLOW && g.fscreen==FS_PLAY){ follow_back_select(); logmsg("跟弹演奏中 Select → 返回选曲"); }
        else { g.dark^=1; logmsg("Select 切换主题 → %s",g.dark?"黑夜（反色）":"白天（白底）"); }
        return;
    }

    /* 跟弹选项卡：独立导航 */
    if(g.mode==MODE_FOLLOW){
        /* 演奏屏 ABXY 拨弦 */
        if(g.fscreen==FS_PLAY){
            if(k==LK_B){ do_pluck(0); return; }
            if(k==LK_A){ do_pluck(1); return; }
            if(k==LK_X){ do_pluck(2); return; }
            if(k==LK_Y){ do_pluck(3); return; }
        }
        follow_button(k);
        return;
    }

    /* 说明页：上下滚动 / A 播放示范 / B 返回 */
    if(g.mode==MODE_HELP){
        if(k==LK_UP) g.help_scroll-=1;
        else if(k==LK_DOWN) g.help_scroll+=1;
        else if(k==LK_A) help_twinkle_toggle();
        else if(k==LK_L1){
            if(g_gc){
                logmsg("Gizlet 标准手柄通道由系统统一映射，已停用旧机内校准；如需改键请用系统控制器设置。");
            } else {
                g.mode=MODE_DIAG; g.cal_active=0; g.cal_err=0; logmsg("打开按键诊断/校准");
            }
        }
        else if(k==LK_B) set_mode(MODE_PLAY);
        return;
    }

    /* 调弦页（V1.0：5 项，新增“扫弦间隔”） */
    if(g.mode==MODE_TUNE){
        if(k==LK_UP) g.tune_focus=(g.tune_focus+4)%5;
        else if(k==LK_DOWN) g.tune_focus=(g.tune_focus+1)%5;
        else if(k==LK_LEFT) tune_adjust(-1);
        else if(k==LK_RIGHT) tune_adjust(1);
        else if(k==LK_A) tune_confirm();
        else if(k==LK_B) set_mode(MODE_PLAY);
        return;
    }
    /* 节拍器页 */
    if(g.mode==MODE_METRO){
        if(k==LK_UP) g.metro_focus=(g.metro_focus+3)%4;
        else if(k==LK_DOWN) g.metro_focus=(g.metro_focus+1)%4;
        else if(k==LK_LEFT) metro_adjust(-1);
        else if(k==LK_RIGHT) metro_adjust(1);
        else if(k==LK_A) metro_confirm();
        else if(k==LK_B) set_mode(MODE_PLAY);
        return;
    }

    /* 演奏页 */
    if(g.mode==MODE_PLAY){
        if(k==LK_L1){ toggle_group(); return; }
        if(k==LK_LEFT){ if(g.capo>0)g.capo--; logmsg("变调夹 %d",g.capo); return; }
        if(k==LK_RIGHT){ if(g.capo<12)g.capo++; logmsg("变调夹 %d",g.capo); return; }
        if(k==LK_B){ do_pluck(0); return; }
        if(k==LK_A){ do_pluck(1); return; }
        if(k==LK_X){ do_pluck(2); return; }
        if(k==LK_Y){ do_pluck(3); return; }
        /* 演奏页十字上下无功能 */
    }
}
static void lk_release(int k){ (void)k; /* V0.7 L1 点按 toggle，无需释放动作 */ }

/* ---------------- 键盘（开发调试用，真机走手柄） ---------------- */
static void key_action(SDL_Keycode k){
    if(k==SDLK_F5){ quit_app(); return; }
    if(k==SDLK_F6){ g.dark^=1; return; }
    if(k==SDLK_TAB){ switch_tab(SDL_GetModState()&KMOD_SHIFT?-1:1); return; }
    if(k==SDLK_ESCAPE){ if(g.mode!=MODE_PLAY) set_mode(MODE_PLAY); return; }
    if(g.mode==MODE_TUNE){
        if(k==SDLK_UP)g.tune_focus=(g.tune_focus+4)%5;
        else if(k==SDLK_DOWN)g.tune_focus=(g.tune_focus+1)%5;
        else if(k==SDLK_LEFT)tune_adjust(-1);
        else if(k==SDLK_RIGHT)tune_adjust(1);
        else if(k==SDLK_RETURN)tune_confirm();
        return;
    }
    if(g.mode==MODE_METRO){
        if(k==SDLK_UP)g.metro_focus=(g.metro_focus+3)%4;
        else if(k==SDLK_DOWN)g.metro_focus=(g.metro_focus+1)%4;
        else if(k==SDLK_LEFT)metro_adjust(-1);
        else if(k==SDLK_RIGHT)metro_adjust(1);
        else if(k==SDLK_RETURN)metro_confirm();
        return;
    }
    if(g.mode==MODE_HELP){
        if(k==SDLK_UP)g.help_scroll--;
        else if(k==SDLK_DOWN)g.help_scroll++;
        else if(k==SDLK_RETURN)help_twinkle_toggle();
        return;
    }
    if(g.mode==MODE_FOLLOW){
        if(k==SDLK_UP)follow_select(-1);
        else if(k==SDLK_DOWN)follow_select(1);
        else if(k==SDLK_RETURN){
            if(g.fscreen==FS_SELECT)follow_go_prep(g.fsel_idx);
            else if(g.fscreen==FS_PREP)follow_start_countdown();
            else if(g.fscreen==FS_RESULT)follow_start_countdown();
        }
        else if(k==SDLK_ESCAPE){
            if(g.fscreen==FS_SELECT)set_mode(MODE_PLAY);
            else if(g.fscreen==FS_PREP)follow_back_select();
            else if(g.fscreen==FS_COUNT)g.fscreen=FS_PREP;
            else if(g.fscreen==FS_PLAY||g.fscreen==FS_RESULT)follow_back_select();
        }
        return;
    }
    if(g.mode==MODE_PLAY){
        if(k==SDLK_g){ toggle_group(); return; }
        if(k==SDLK_m){ toggle_metro(); return; }
        if(k==SDLK_COMMA){ if(g.capo>0)g.capo--; return; }
        if(k==SDLK_PERIOD){ if(g.capo<12)g.capo++; return; }
        if(k==SDLK_q)set_chord_by_dir(0);
        else if(k==SDLK_e)set_chord_by_dir(1);
        else if(k==SDLK_d)set_chord_by_dir(2);
        else if(k==SDLK_c)set_chord_by_dir(3);
        else if(k==SDLK_x)set_chord_by_dir(4);
        else if(k==SDLK_z)set_chord_by_dir(5);
        else if(k==SDLK_a)set_chord_by_dir(6);
        else if(k==SDLK_w)set_chord_by_dir(7);
        else if(k==SDLK_s){ g.current[0]=0; g.cur_dir=-1; }
        else if(k==SDLK_SPACE)do_strum(1);
        else {
            int s=-1;
            if(k==SDLK_j)s=3; else if(k==SDLK_k)s=2; else if(k==SDLK_l)s=1; else if(k==SDLK_SEMICOLON)s=0;
            if(s>=0) do_pluck(s);
        }
    }
}

static void handle_event(SDL_Event *ev){
    if(ev->type==SDL_QUIT){ quit_app(); }
    if(ev->type==SDL_KEYDOWN && !ev->key.repeat) key_action(ev->key.keysym.sym);
    if(ev->type==SDL_JOYBUTTONDOWN || ev->type==SDL_JOYBUTTONUP){
        uint32_t tn=SDL_GetTicks();
        if(tn-last_raw_log_ms>40){
            last_raw_log_ms=tn;
            logmsg("原始键 JoyBtn btn%d %s",ev->jbutton.button,
                   ev->type==SDL_JOYBUTTONDOWN?"按下":"抬起");
        }
    }
}

/* 每帧读摇杆轴（不依赖事件队列，避免丢方向），处理八方向和弦与右摇杆扫弦 */
static void poll_stick(void){
    if(!joy) return;
    int d=stick_dir(SDL_JoystickGetAxis(joy,g_lx),SDL_JoystickGetAxis(joy,g_ly));
    /* 演奏页 / 跟弹演奏·倒计时：左摇杆八方向选和弦（仅方向变化时触发，回中=空弦） */
    if(d!=last_dir){
        last_dir=d;
        if(g.mode==MODE_PLAY) set_chord_by_dir(d);
        else if(g.mode==MODE_FOLLOW && (g.fscreen==FS_PLAY||g.fscreen==FS_COUNT)) set_chord_by_dir(d);
    }

    /* V1.0：非演奏页的左摇杆导航，每帧独立节流，支持“按住连续”调节/滚动/选择。
       - 调弦 / 节拍器：八方向转成 上/下/左/右 逻辑键（上下选行、左右调值）；
       - 说明页：上下滚动；跟弹选曲：上下选歌。
       用摇杆 8 方向 d（斜向也能触发），首次推立即响应，之后每 180ms 重复；回中重置。 */
    {
        static int    nav_dir=0;       /* 0=回中/非导航页；1..8=当前方向 d */
        static uint32_t nav_ms=0;
        int nav_page=(g.mode==MODE_TUNE||g.mode==MODE_METRO||g.mode==MODE_HELP||
                      (g.mode==MODE_FOLLOW&&g.fscreen==FS_SELECT));
        uint32_t nnow=SDL_GetTicks();
        if(nav_page && (d==0||d==2||d==4||d==6)){
            if(d!=nav_dir || nnow-nav_ms>180){
                nav_dir=d; nav_ms=nnow;
                if(g.mode==MODE_TUNE||g.mode==MODE_METRO){
                    if(d==0)lk_press(LK_UP);
                    else if(d==4)lk_press(LK_DOWN);
                    else if(d==2)lk_press(LK_RIGHT);
                    else if(d==6)lk_press(LK_LEFT);
                } else if(g.mode==MODE_HELP){
                    if(d==0) g.help_scroll-=1;
                    else if(d==4) g.help_scroll+=1;
                } else { /* 跟弹选曲 */
                    if(d==0) follow_select(-1);
                    else if(d==4) follow_select(1);
                }
            }
        } else {
            nav_dir=0;
        }
    }

    Sint16 ry=SDL_JoystickGetAxis(joy,g_ry);
    int zone=(ry>12000)?-1:(ry<-12000)?1:0;
    uint32_t now=SDL_GetTicks();
    if((g.mode==MODE_PLAY || (g.mode==MODE_FOLLOW&&g.fscreen==FS_PLAY))
       && zone!=0 && zone!=last_ry && now-last_strum_ms>160){
        logmsg("扫弦 ry=%d → zone=%d (%s)",ry,zone,zone>0?"下扫4321":"上扫123");
        do_strum(zone);
        last_strum_ms=now;
    }
    last_ry=zone;
}

/* 每帧只读物理按钮实时状态，按上升沿触发；Select+Start 同按退出（边沿） */
static void poll_buttons(void){
    int raw[LK_N]; memset(raw,0,sizeof(raw));
    if(g_gc){
        /* Gizlet：标准按钮/扳机 → 逻辑键；摇杆仍由 poll_stick 读取。 */
        gc_poll(raw);
    } else if(joy){
        int n=SDL_JoystickNumButtons(joy); if(n>32)n=32;
        for(int b=0;b<n;b++){
            int down=SDL_JoystickGetButton(joy,b)?1:0;
            if(b<16) g.diag_btn[b]=down;
            if(down!=joy_btn_prev[b]){
                if(down){
                    int k=joy_to_lk(b);
                    snprintf(g.last_raw,sizeof(g.last_raw),"B%d",b);
                    logmsg("【按键自检】按下 B%d → 当前=%s (页面=%d)",b,k>=0?LK_NAME[k]:"未绑定",g.mode);
                }
                joy_btn_prev[b]=down;
            }
            if(down){ int k=joy_to_lk(b); if(k>=0) raw[k]=1; }
        }
        for(int b=n;b<16;b++) g.diag_btn[b]=0;
        static int hat_prev=-1;
        Uint8 h=SDL_JoystickGetHat(joy,0);
        g.diag_hat=h;
        if((int)h!=hat_prev){
            const char *hn="HAT_C";
            if(h&SDL_HAT_UP)hn="HAT_U"; else if(h&SDL_HAT_DOWN)hn="HAT_D";
            else if(h&SDL_HAT_LEFT)hn="HAT_L"; else if(h&SDL_HAT_RIGHT)hn="HAT_R";
            if(h) snprintf(g.last_raw,sizeof(g.last_raw),"%s",hn);
            logmsg("十字键 hat=0x%02x (%s) (页面=%d)",h,hn,g.mode); hat_prev=h;
        }
        for(int ax=0;ax<4;ax++) g.diag_axis[ax]=SDL_JoystickGetAxis(joy,ax);
        struct { Uint8 bit; int src; } hd[4]={
            {SDL_HAT_UP,KEYSRC_HAT_U},{SDL_HAT_DOWN,KEYSRC_HAT_D},
            {SDL_HAT_LEFT,KEYSRC_HAT_L},{SDL_HAT_RIGHT,KEYSRC_HAT_R}};
        for(int i=0;i<4;i++) if(h&hd[i].bit){ int k=keysrc_to_lk[hd[i].src]; if(k>=0)raw[k]=1; }

#ifdef _WIN32
        /* Xbox/XInput 扳机是模拟轴：LT=a4、RT=a5，松开≈0、扣下→32767。
           超过阈值视为按住，并入 L2/R2，下面统一做上升沿分发（按一次切一页）。
           与 B8/B9（左右摇杆按下）的备用切页是 OR 关系，任一方式都能切页。
           边沿变化时写一条 run.log（含原始轴值），便于真机核对扳机编号/阈值。 */
        {
            Sint16 lt=SDL_JoystickGetAxis(joy,4);
            Sint16 rt=SDL_JoystickGetAxis(joy,5);
            int lt_dn=(lt>12000), rt_dn=(rt>12000);
            static int lt_prev=0, rt_prev=0;
            if(lt_dn && !lt_prev){ logmsg("扳机 LT(a4=%d) 扣下 → L2 上一页",(int)lt); snprintf(g.last_raw,sizeof(g.last_raw),"LT"); }
            if(rt_dn && !rt_prev){ logmsg("扳机 RT(a5=%d) 扣下 → R2 下一页",(int)rt); snprintf(g.last_raw,sizeof(g.last_raw),"RT"); }
            lt_prev=lt_dn; rt_prev=rt_dn;
            if(lt_dn) raw[LK_L2]=1;
            if(rt_dn) raw[LK_R2]=1;
        }
#endif
    }

    /* Select+Start 退出（V1.0.1 改为“严格同时按住”）：
       只有两键在同一帧都处于物理按下状态（按住区间重叠）才退出；
       不再接受“先点按 Select 松开、再点按 Start”的 800ms 先后窗口，避免误触。
       人手同时按两键必有短暂时间差，但只要两键按住区间重叠（通常 100ms 以上），
       每帧轮询就一定能在某一帧同时读到 1，可靠触发；先按后松、再按另一键则永不重叠。
       退出组合严格跟随当前 keymap 映射（机内校准后同样正确），不硬编码 B8/B9。
       可靠兜底：Start 打开版权页后按 A 退出（A=B1 不参与校准，始终可用）。
       注意：按键诊断/校准页（MODE_DIAG）下必须禁用本组合——校准第 5/6 步本来就要按
       物理 Select/Start，若仍检测会在连贯操作时误退出，导致校准无法保存。 */
    int phys_sel = raw[LK_SEL];
    int phys_start = raw[LK_START];
    if(exit_combo_active(phys_sel,phys_start,g.mode)){
        logmsg("检测到 Select+Start 同时按住 → 退出");
        quit_app();
    }

    for(int k=0;k<LK_N;k++){
        int edge=(raw[k]&&!lk_state[k]);
        if(edge) lk_press(k);
        else if(!raw[k]&&lk_state[k]) lk_release(k);
        lk_state[k]=raw[k];
    }

    /* V0.9.2 校准向导：在诊断页按提示逐键捕获“原始来源”，不经过映射，保证拿到真实编号 */
    if(!g_gc && g.mode==MODE_DIAG && g.cal_active && g.cal_step<6 && joy){
        int any_down=0;
        for(int b=0;b<16;b++) if(SDL_JoystickGetButton(joy,b)){ any_down=1; break; }
        Uint8 hh=SDL_JoystickGetHat(joy,0);
        if(hh) any_down=1;
        if(!any_down) g.cal_armed=1;
        if(g.cal_armed){
            int got=-1;
            for(int b=0;b<16;b++) if(SDL_JoystickGetButton(joy,b)){ got=b; break; }
            if(got<0 && hh){
                if(hh&SDL_HAT_UP) got=KEYSRC_HAT_U;
                else if(hh&SDL_HAT_DOWN) got=KEYSRC_HAT_D;
                else if(hh&SDL_HAT_LEFT) got=KEYSRC_HAT_L;
                else if(hh&SDL_HAT_RIGHT) got=KEYSRC_HAT_R;
            }
            if(got>=0){
                g.cal_src[g.cal_step]=got;
                g.cal_step++;
                g.cal_armed=0;   /* 等该键松开后才允许记录下一个，防止一次按键占两步 */
                logmsg("校准第 %d/6 步：%s → 原始来源 %s",g.cal_step,CAL_NAME[g.cal_step-1],keysrc_name(got));
            }
        }
    }
}

int main(int argc,char **argv){
    (void)argc;(void)argv;
    ugo_prepare_dirs();
    chdir_to_exe();   /* Gizlet 下对齐 GIZLET_APP_DIR；旧包/桌面回到可执行文件目录 */
    logmsg("========== 小四弦 UGO %s 启动 ==========",APP_VERSION);
    logmsg("构建标记: %s · 请确认 run.log 第一行版本与交付包一致",APP_BUILD);

    int gizlet_env=gizlet_standard_pad_env();
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMECONTROLLER)<0){
        logmsg("SDL 初始化失败: %s",SDL_GetError()); return 1;
    }
    SDL_GameControllerEventState(SDL_ENABLE);

    logmsg("Gizlet输入环境: app_dir=%d runtime1=%d sdl_config=%d input_config=%d swap_ab=%s",
           getenv("GIZLET_APP_DIR")!=NULL, getenv("GIZLET_RUNTIME_1")!=NULL,
           getenv("SDL_GAMECONTROLLERCONFIG")!=NULL, getenv("GIZLET_INPUT_CONFIG")!=NULL,
           getenv("GIZLET_SWAP_AB")?getenv("GIZLET_SWAP_AB"):"(未设置)");

    if(gizlet_env){
        for(int i=0;i<SDL_NumJoysticks();i++){
            if(SDL_IsGameController(i)){
                g_gc=SDL_GameControllerOpen(i);
                if(g_gc) break;
            }
        }
        if(g_gc){
            joy=SDL_GameControllerGetJoystick(g_gc);
            for(int b=0;b<SDL_CONTROLLER_BUTTON_MAX;b++) g_gc_prev[b]=
                SDL_GameControllerGetButton(g_gc,(SDL_GameControllerButton)b);
            const char *map=SDL_GameControllerMapping(g_gc);
            logmsg("输入方案: Gizlet SDL_GameController 标准映射：%s",SDL_GameControllerName(g_gc));
            logmsg("底层摇杆: 轴数=%d 按键数=%d hat数=%d",
                   SDL_JoystickNumAxes(joy),SDL_JoystickNumButtons(joy),SDL_JoystickNumHats(joy));
            logmsg("SDL mapping: %s",map?map:"(null)");
            if(map) SDL_free((void*)map);
        } else {
            logmsg("Gizlet 环境但未打开 GameController，回退原始 Joystick 映射");
        }
    }

    if(!g_gc && SDL_NumJoysticks()>0){
        joy=SDL_JoystickOpen(0);
        if(joy){
            logmsg("手柄已连接: %s",SDL_JoystickName(joy));
            logmsg("轴数=%d 按键数=%d hat数=%d",SDL_JoystickNumAxes(joy),SDL_JoystickNumButtons(joy),SDL_JoystickNumHats(joy));
        }
        logmsg("输入方案: joystick 原始编号单通道 + keymap.txt");
    }
    if(joy){
        int nax=SDL_JoystickNumAxes(joy);
        g_lx=0; g_ly=1; g_ry=(nax>=4)?3:1;
    } else if(!g_gc){
        logmsg("警告：未检测到手柄，仅键盘可用");
    }

    keymap_default();
    if(g_gc){
        /* Gizlet 的键位、玩家改键和 A/B 互换都由 Launcher/SDL mapping 处理。
           旧版本写入 GIZLET_SAVE_DIR 的 B8-B13 校准表不能再覆盖标准通道。 */
        logmsg("Gizlet 标准手柄通道生效：忽略旧 keymap.txt 原始键号，避免 B8-B13 旧映射再次错位。");
    } else {
        /* 优先读可写存档目录里的机内校准；没有再读包内/程序目录的默认 keymap.txt。 */
        char kp[512];
        FILE *kf=NULL;
        const char *sd=ugo_save_dir();
        if(sd&&*sd){
            ugo_save_path(kp,sizeof(kp),"keymap.txt");
            kf=fopen(kp,"r");
            if(kf){ fclose(kf); keymap_load(kp); }
            else keymap_load("keymap.txt");
        } else {
            keymap_load("keymap.txt");
        }
        keymap_dump();
    }

    memset(&g,0,sizeof(g));
    chords_init();
    follow_init();
    g.bpm=80; g.meter=4; g.meter_den=4; g.vol=7; g.metro_vol=5;
    g.tuning_low_g=0; g.capo=0; g.dark=0; g.metro_mode=1;   /* V0.9.2 去掉人声，默认滴声 */
    g.strum_gap_ms=STRUM_GAP_DEFAULT;                      /* V1.0 扫弦间隔默认 30ms */
    g.mode=MODE_PLAY; g.cur_dir=-1; g.group=0;
    g.cal_active=0; g.cal_step=0; g.cal_armed=1;
    for(int ci=0;ci<6;ci++) g.cal_src[ci]=-1;
    snprintf(g.last_raw,sizeof(g.last_raw),"--");
    g.current[0]=0;   /* 初始居中=空弦，推摇杆才选和弦（V0.4） */

    const char *songdir=(argc>1)?argv[1]:"songs";
    logmsg("已加载 %d 首旧版曲谱（跟弹三首为内置）",song_load_all(songdir));

    if(audio_init()<0) logmsg("警告：音频不可用，程序仍可显示界面");
    audio_set_volume(g.vol/10.f);
    audio_set_metro_volume(g.metro_vol/10.f);
    if(ui_init()<0){ logmsg("UI 初始化失败"); return 1; }

    /* 启动画面约 2 秒，任意键跳过 */
    {
        const uint32_t SPLASH_MS=2000;
        uint32_t t0=SDL_GetTicks(); int skip=0;
        logmsg("显示启动画面 %ums（任意键跳过）",SPLASH_MS);
        while(!skip && SDL_GetTicks()-t0<SPLASH_MS){
            SDL_Event se;
            while(SDL_PollEvent(&se)){
                if(se.type==SDL_QUIT) quit_app();
                if(se.type==SDL_KEYDOWN) skip=1;
                if(se.type==SDL_JOYBUTTONDOWN) skip=1;
                if(se.type==SDL_CONTROLLERBUTTONDOWN) skip=1;
                if(se.type==SDL_JOYHATMOTION && se.jhat.value) skip=1;
                if(se.type==SDL_JOYAXISMOTION && (se.jaxis.value>12000||se.jaxis.value<-12000)) skip=1;
                if(se.type==SDL_CONTROLLERAXISMOTION && (se.caxis.value>12000||se.caxis.value<-12000)) skip=1;
            }
            ui_splash();
            SDL_Delay(16);
        }
        logmsg("启动画面结束（%s）",skip?"按键跳过":"到时自动进入");
        SDL_FlushEvents(SDL_JOYAXISMOTION,SDL_JOYHATMOTION);
        SDL_FlushEvents(SDL_CONTROLLERAXISMOTION,SDL_CONTROLLERBUTTONUP);
        for(int k=0;k<LK_N;k++) lk_state[k]=0;
        if(g_gc){
            gc_poll(lk_state);
        } else if(joy){
            int n=SDL_JoystickNumButtons(joy); if(n>32)n=32;
            for(int b=0;b<n;b++){
                int down=SDL_JoystickGetButton(joy,b)?1:0;
                joy_btn_prev[b]=down;
                if(down){ int k=joy_to_lk(b); if(k>=0)lk_state[k]=1; }
            }
        }
        if(joy){
            last_dir=stick_dir(SDL_JoystickGetAxis(joy,g_lx),SDL_JoystickGetAxis(joy,g_ly));
            Sint16 ry=SDL_JoystickGetAxis(joy,g_ry);
            last_ry=(ry>12000)?-1:(ry<-12000)?1:0;
        }
    }

    last_frame_ms=SDL_GetTicks();
    while(1){
        SDL_Event ev;
        while(SDL_PollEvent(&ev)) handle_event(&ev);
        poll_buttons();
        poll_stick();

        uint32_t now=SDL_GetTicks();
        uint32_t dt=now-last_frame_ms; last_frame_ms=now;
        if(dt>100)dt=100;

        /* 节拍器时钟：仅演奏页/节拍器页发声。
           V1.0.1：开启时 metro_start() 已立即播放第 1 拍（beat=0 重音）；
           此后每到一个拍间隔，先把当前拍推进到下一拍，再播放该拍，
           使 audio_metro_beat 的 beat 与 g.metro_beat（UI 高亮圆点）严格一致。 */
        if(g.metro_on && (g.mode==MODE_PLAY||g.mode==MODE_METRO)){
            uint32_t iv=60000/(uint32_t)(g.bpm>0?g.bpm:80);
            if(now-metro_ms>=iv){
                int m=(g.meter>0&&g.meter<=12)?g.meter:4;
                g.metro_beat=(g.metro_beat+1)%m;
                audio_metro_beat(g.metro_beat,1);  /* beat=0 自动重音“嘀”，其余“哒” */
                /* 用累加推进，避免偶发卡顿后连响追赶；落后超过 2 拍则直接对齐当前时刻 */
                if(now-metro_ms>iv*2) metro_ms=now;
                else metro_ms+=iv;
            }
        } else if(g.metro_on){
            stop_metro();
        }

        follow_update(now);
        ui_render();
        SDL_Delay(16);
    }

    if(joy) SDL_JoystickClose(joy);
    audio_close(); ui_close(); SDL_Quit();
    return 0;
}
