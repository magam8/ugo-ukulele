/* UI 渲染：640x480，V0.7 视觉语言原生重绘
 * 五选项卡（演奏/调弦/节拍器/说明/跟弹）+ 版权弹窗 + 启动画面。
 * 演奏页：科幻八块扇形罗盘（当前块蓝底白字）+ 中央和弦圆 + 浅色四弦指板（拨响变蓝、弦振动）。
 * 白天白底 / 夜间反色双主题；强调蓝在两种主题下保持。
 */
#include "ukulele.h"
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static SDL_Window   *win=NULL;
static SDL_Renderer *ren=NULL;
static TTF_Font *f11=NULL,*f12=NULL,*f13=NULL,*f14=NULL,*f15=NULL,*f16=NULL,*f18=NULL,*f20=NULL,*f24=NULL,*f30=NULL,*f40=NULL;
static TTF_Font *fs_cn=NULL,*fs_en=NULL;
static TTF_Font *fc_sec=NULL,*fc_center=NULL; /* 罗盘专用：V0.9.2 全局字体加大时保持原样 */

#define FLASH_MS 260

/* ---------------- 调色板（白天/夜间） ---------------- */
static SDL_Color C_BG(void){ return g.dark?(SDL_Color){16,16,20,255}:(SDL_Color){255,255,255,255}; }
static SDL_Color C_CARD(void){ return g.dark?(SDL_Color){30,30,37,255}:(SDL_Color){248,249,251,255}; }
static SDL_Color C_CARD2(void){ return g.dark?(SDL_Color){38,38,47,255}:(SDL_Color){241,243,247,255}; }
static SDL_Color C_INK(void){ return g.dark?(SDL_Color){238,239,245,255}:(SDL_Color){26,27,32,255}; }
static SDL_Color C_MUTED(void){ return g.dark?(SDL_Color){158,160,172,255}:(SDL_Color){92,96,110,255}; }
static SDL_Color C_LINE(void){ return g.dark?(SDL_Color){56,57,68,255}:(SDL_Color){226,228,234,255}; }
static SDL_Color C_BLUE(void){ return (SDL_Color){0,122,255,255}; }
static SDL_Color C_BLUE2(void){ return (SDL_Color){64,150,255,255}; }
static SDL_Color C_BLUEBG(void){ return g.dark?(SDL_Color){26,50,92,255}:(SDL_Color){232,241,255,255}; }
static SDL_Color C_WHITE(void){ return (SDL_Color){255,255,255,255}; }
static SDL_Color C_RED(void){ return (SDL_Color){255,86,86,255}; }
static SDL_Color C_GREEN(void){ return (SDL_Color){46,196,120,255}; }
static SDL_Color C_AMBER(void){ return (SDL_Color){255,176,46,255}; }

static void rgb(SDL_Color c){ SDL_SetRenderDrawColor(ren,c.r,c.g,c.b,c.a); }

static const char *find_font(void){
    static char appfont[600];
    const char *app=getenv("GIZLET_APP_DIR");
    if(app&&*app){
        snprintf(appfont,sizeof(appfont),"%s/assets/wqy-microhei.ttc",app);
        FILE *af=fopen(appfont,"rb");
        if(af){ fclose(af); return appfont; }
    }
    static const char *paths[]={
        "assets/wqy-microhei.ttc","assets/NotoSansCJKsc-Regular.otf","assets/DejaVuSans.ttf",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc",
        "/usr/share/fonts/truetype/arphic/uming.ttc",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"};
    for(unsigned i=0;i<sizeof(paths)/sizeof(paths[0]);i++){
        FILE *f=fopen(paths[i],"rb"); if(f){ fclose(f); return paths[i]; }
    }
    return NULL;
}

int ui_init(void){
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"linear");
    /* Gizlet 真机为 640x480 屏时全屏即原生分辨率；其它分辨率由逻辑视口等比缩放。
       桌面调试（无 GIZLET_APP_DIR）保持 640x480 窗口，便于截图与冒烟。 */
    Uint32 win_flags=0;
    if(getenv("GIZLET_APP_DIR")) win_flags|=SDL_WINDOW_FULLSCREEN;
    win=SDL_CreateWindow("小四弦 UGO",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,SCREEN_W,SCREEN_H,win_flags);
    if(!win){ logmsg("window failed: %s",SDL_GetError()); return -1; }
    ren=SDL_CreateRenderer(win,-1,SDL_RENDERER_ACCELERATED);
    if(!ren){ logmsg("renderer accelerated failed: %s, try software",SDL_GetError());
        ren=SDL_CreateRenderer(win,-1,SDL_RENDERER_SOFTWARE);
        if(!ren){ logmsg("renderer failed: %s",SDL_GetError()); return -1; }
    }
    SDL_RenderSetLogicalSize(ren,SCREEN_W,SCREEN_H);
    if(TTF_Init()<0){ logmsg("ttf failed: %s",TTF_GetError()); return -1; }
    const char *fp=find_font();
    if(fp){
        /* V0.9.2：除罗盘内字体外，全局加大一号（小屏更清晰） */
        f11=TTF_OpenFont(fp,15); f12=TTF_OpenFont(fp,17); f13=TTF_OpenFont(fp,18);
        f14=TTF_OpenFont(fp,19); f15=TTF_OpenFont(fp,20); f16=TTF_OpenFont(fp,21);
        f18=TTF_OpenFont(fp,23); f20=TTF_OpenFont(fp,26); f24=TTF_OpenFont(fp,32);
        f30=TTF_OpenFont(fp,38); f40=TTF_OpenFont(fp,50);
        fc_sec=TTF_OpenFont(fp,16); fc_center=TTF_OpenFont(fp,23);
        fs_cn=TTF_OpenFont(fp,80); fs_en=TTF_OpenFont(fp,48);
        if(fs_cn) TTF_SetFontStyle(fs_cn,TTF_STYLE_BOLD);
        if(fs_en) TTF_SetFontStyle(fs_en,TTF_STYLE_BOLD);
    } else logmsg("警告：找不到字体，中文可能显示为方块");
    return 0;
}
void ui_close(void){
    TTF_CloseFont(f11);TTF_CloseFont(f12);TTF_CloseFont(f13);TTF_CloseFont(f14);
    TTF_CloseFont(f15);TTF_CloseFont(f16);TTF_CloseFont(f18);TTF_CloseFont(f20);
    TTF_CloseFont(f24);TTF_CloseFont(f30);TTF_CloseFont(f40);
    TTF_CloseFont(fc_sec);TTF_CloseFont(fc_center);
    TTF_CloseFont(fs_cn);TTF_CloseFont(fs_en);
    TTF_Quit();
    if(ren) SDL_DestroyRenderer(ren);
    if(win) SDL_DestroyWindow(win);
}

/* ---------------- 基础绘制 ---------------- */
static void roundrect(SDL_Rect r,int rad,SDL_Color col){
    rgb(col); SDL_RenderFillRect(ren,&r);
    for(int y=0;y<rad;y++){
        int w=(int)(rad-sqrt((double)rad*rad-(double)(rad-y)*(rad-y)));
        SDL_Rect a={r.x+y,r.y,r.w-2*y,1}, b={r.x+y,r.y+r.h-1,r.w-2*y,1};
        SDL_RenderFillRect(ren,&a); SDL_RenderFillRect(ren,&b);
    }
}
static void text(const char *s,int x,int y,TTF_Font *font,SDL_Color col,int center){
    if(!font||!s||!*s) return;
    SDL_Surface *su=TTF_RenderUTF8_Blended(font,s,col);
    if(!su) return;
    SDL_Texture *tx=SDL_CreateTextureFromSurface(ren,su);
    SDL_Rect dst={x,y,su->w,su->h};
    if(center) dst.x=x-su->w/2;
    SDL_RenderCopy(ren,tx,NULL,&dst);
    SDL_DestroyTexture(tx); SDL_FreeSurface(su);
}
static void textf(const char *fmt,int x,int y,TTF_Font *font,SDL_Color col,int center,...){
    char buf[160]; va_list ap; va_start(ap,fmt);
    vsnprintf(buf,sizeof(buf),fmt,ap); va_end(ap);
    text(buf,x,y,font,col,center);
}
static void text_right(const char *s,int right,int y,TTF_Font *font,SDL_Color col){
    if(!font||!s) return;
    int w=0,h=0; TTF_SizeUTF8(font,s,&w,&h);
    text(s,right-w,y,font,col,0);
}
/* 以 (cx,cy) 为中心绘制：hcenter=1 水平居中，否则 cx 为左缘；垂直方向按字体实际高度居中 */
static void text_at(const char *s,int cx,int cy,TTF_Font *font,SDL_Color col,int hcenter){
    if(!font||!s||!*s) return;
    int w=0,h=0; TTF_SizeUTF8(font,s,&w,&h);
    text(s,hcenter?cx-w/2:cx,cy-h/2,font,col,0);
}
static void textf_at(int cx,int cy,TTF_Font *font,SDL_Color col,int hcenter,const char *fmt,...){
    char buf[160]; va_list ap; va_start(ap,fmt); vsnprintf(buf,sizeof(buf),fmt,ap); va_end(ap);
    text_at(buf,cx,cy,font,col,hcenter);
}
static void line(int x1,int y1,int x2,int y2,SDL_Color col){ rgb(col); SDL_RenderDrawLine(ren,x1,y1,x2,y2); }
static void fill_circle(int cx,int cy,int r,SDL_Color col){
    rgb(col);
    for(int y=-r;y<=r;y++){
        int w=(int)sqrt((double)r*r-(double)y*y);
        SDL_Rect q={cx-w,cy+y,2*w,1}; SDL_RenderFillRect(ren,&q);
    }
}
static void ring(int cx,int cy,int r,SDL_Color col){
    rgb(col);
    for(int a=0;a<360;a+=2){
        float rad=a*3.14159265f/180.f;
        int x=cx+(int)(r*cosf(rad)), y=cy+(int)(r*sinf(rad));
        SDL_Rect q={x-1,y-1,3,3}; SDL_RenderFillRect(ren,&q);
    }
}
/* 实心三角形（扫描线），用于拼环形扇形 */
static void fill_tri(int x0,int y0,int x1,int y1,int x2,int y2,SDL_Color c){
    rgb(c);
    int ys[3]={y0,y1,y2}, xs[3]={x0,x1,x2};
    int ymin=ys[0],ymax=ys[0];
    for(int i=1;i<3;i++){ if(ys[i]<ymin)ymin=ys[i]; if(ys[i]>ymax)ymax=ys[i]; }
    int edges[3][2]={{0,1},{1,2},{2,0}};
    for(int y=ymin;y<=ymax;y++){
        int hit[2],nh=0;
        for(int e=0;e<3;e++){
            int a=edges[e][0],b=edges[e][1];
            int ya=ys[a],yb=ys[b];
            if((y>=ya&&y<yb)||(y>=yb&&y<ya)){
                int x=xs[a]+(xs[b]-xs[a])*(y-ya)/(yb-ya);
                hit[nh++]=x;
            }
        }
        if(nh>=2){
            int xa=hit[0],xb=hit[1]; if(xa>xb){int t=xa;xa=xb;xb=t;}
            SDL_Rect r={xa,y,xb-xa+1,1}; SDL_RenderFillRect(ren,&r);
        }
    }
}
static void spoint(int cx,int cy,int r,float ang,int *x,int *y){
    *x=cx+(int)(r*sinf(ang));
    *y=cy-(int)(r*cosf(ang));
}
/* 环形扇形：角度 0=正上，顺时针；a0/a1 弧度 */
static void fill_annular(int cx,int cy,int rin,int rout,float a0,float a1,SDL_Color c){
    const int N=18;
    int pix,piy,pox,poy;
    spoint(cx,cy,rin,a0,&pix,&piy); spoint(cx,cy,rout,a0,&pox,&poy);
    for(int i=1;i<=N;i++){
        float a=a0+(a1-a0)*i/N;
        int ix,iy,ox,oy;
        spoint(cx,cy,rin,a,&ix,&iy); spoint(cx,cy,rout,a,&ox,&oy);
        fill_tri(pix,piy,ix,iy,ox,oy,c);
        fill_tri(pix,piy,ox,oy,pox,poy,c);
        pix=ix;piy=iy;pox=ox;poy=oy;
    }
}

/* ---------------- 顶部五选项卡 ---------------- */
static void draw_tabs(void){
    SDL_Color CARD=C_CARD(),LINE=C_LINE(),BLUE=C_BLUE(),MUTED=C_MUTED(),INK=C_INK();
    SDL_Rect bar={0,0,SCREEN_W,46}; rgb(CARD); SDL_RenderFillRect(ren,&bar);
    line(0,46,SCREEN_W,46,LINE);
    static const char *names[5]={"演奏","调弦","节拍器","说明","跟弹"};
    int active=0;
    switch(g.mode){
        case MODE_TUNE:active=1;break;
        case MODE_METRO:active=2;break;
        case MODE_HELP:active=3;break;
        case MODE_FOLLOW:active=4;break;
        default:active=0;
    }
    for(int i=0;i<5;i++){
        SDL_Rect t={8+i*88,7,82,32};
        if(i==active) roundrect(t,9,BLUE);
        else { roundrect(t,9,C_CARD2()); }
        text(names[i],t.x+t.w/2,t.y+6,f15,i==active?C_WHITE():MUTED,1);
    }
    /* 右侧品牌 + 版本号 + 实时原始按键编号（V0.9.2 按键诊断：按物理键即可看到 Bx/HAT） */
    text_right("小四弦 UGO",628,3,f13,INK);
    char tbuf[48];
    snprintf(tbuf,sizeof(tbuf),"%s  键:%s",APP_VERSION,g.last_raw);
    text_right(tbuf,628,26,f11,BLUE);
}

/* ---------------- 科幻八块罗盘 ---------------- */
static const char *DIR_SHORT[8]={"上","右上","右","右下","下","左下","左","左上"};
static void draw_compass(int cx,int cy,int R,int rin,int target_sector,int player_sector,int show_target){
    SDL_Color LINE=C_LINE(),BLUE=C_BLUE(),INK=C_INK(),MUTED=C_MUTED(),CARD=C_CARD(),CARD2C=C_CARD2();
    float gap=0.035f; /* 块间缝隙（弧度） */
    for(int i=0;i<8;i++){
        float center=i*3.14159265f/4.f;
        float a0=center-3.14159265f/8.f+gap;
        float a1=center+3.14159265f/8.f-gap;
        int isTarget = show_target && i==target_sector;
        int isPlayer = i==player_sector;
        /* 演奏页(show_target=0)：玩家当前块实心蓝；跟弹页：目标块实心蓝 */
        int solid = show_target ? isTarget : isPlayer;
        SDL_Color fill;
        if(solid) fill=BLUE;
        else if(isPlayer) fill=C_BLUEBG();
        else fill=CARD2C;
        fill_annular(cx,cy,rin,R,a0,a1,fill);
        /* 跟弹页：玩家当前块与目标不同时，加橙色描边提示“你在这” */
        if(show_target && isPlayer && !isTarget){
            float a0b=center-3.14159265f/8.f+gap, a1b=center+3.14159265f/8.f-gap;
            /* 用细环描边：沿内外弧画点 */
            for(int k=0;k<=18;k++){
                float a=a0b+(a1b-a0b)*k/18;
                int x,y; spoint(cx,cy,R,a,&x,&y); SDL_Rect q={x-1,y-1,3,3}; rgb(C_AMBER()); SDL_RenderFillRect(ren,&q);
                spoint(cx,cy,rin,a,&x,&y); SDL_Rect q2={x-1,y-1,3,3}; SDL_RenderFillRect(ren,&q2);
            }
        }
        /* 和弦名：扇形中部 */
        int mx,my; spoint(cx,cy,(rin+R)/2,center,&mx,&my);
        SDL_Color tc = solid?C_WHITE():(isPlayer?BLUE:INK);
        const char *nm=g.groups[g.group][i];
        text(nm,mx,my-9,fc_sec,tc,1);
    }
    /* 外圈装饰环 + 刻度 */
    ring(cx,cy,R+3,LINE);
    for(int i=0;i<8;i++){
        float a=i*3.14159265f/4.f;
        int x1,y1,x2,y2;
        spoint(cx,cy,R+5,a,&x1,&y1); spoint(cx,cy,R+10,a,&x2,&y2);
        line(x1,y1,x2,y2,MUTED);
    }
    /* 中央大圈（当前和弦）：只显示蓝色和弦名，字号小一号并精确垂直居中，不再放小字 */
    fill_circle(cx,cy,rin-4,CARD);
    ring(cx,cy,rin-4,LINE);
    ring(cx,cy,rin-8,C_LINE());
    const char *cur=g.current[0]?g.current:"空弦";
    {
        int cw=0,ch=0; TTF_SizeUTF8(fc_center,cur,&cw,&ch);
        text(cur,cx,cy-ch/2-1,fc_center,BLUE,1);
    }
}

/* ---------------- 四弦指板（浅色、拨响变蓝、弦振动） ---------------- */
static void draw_vibrating_string(int x1,int x2,int y,int idx,int lit){
    uint32_t now=SDL_GetTicks();
    int32_t dt=(int32_t)(now-g.string_pluck_ms[idx]);
    float amp=0.f;
    if(dt>=0 && dt<340) amp=7.5f*expf(-(float)dt/115.f);
    SDL_Color sc = lit?C_WHITE():C_INK();
    rgb(sc);
    const int seg=26;
    int px=x1,py=y;
    for(int i=1;i<=seg;i++){
        int x=x1+(x2-x1)*i/seg;
        float phase=(float)i/seg*6.28318f*2.2f-(float)dt*0.055f;
        int yy=y+(int)(amp*sinf(phase));
        SDL_RenderDrawLine(ren,px,py,x,yy);
        px=x; py=yy;
    }
}
static void draw_fretboard(int x,int y,int w,int h){
    SDL_Color CARD=C_CARD(),LINE=C_LINE(),INK=C_INK(),MUTED=C_MUTED(),BLUE=C_BLUE(),WHITE=C_WHITE();
    roundrect((SDL_Rect){x,y,w,h},12,CARD);
    rgb(LINE); SDL_RenderDrawRect(ren,&(SDL_Rect){x,y,w,h});
    text("指板  G C E A",x+14,y+8,f13,INK,0);
    text_right("B/A/X/Y 拨弦",x+w-14,y+9,f11,MUTED);
    uint32_t now=SDL_GetTicks();
    /* 屏幕从上到下显示 1A(Y) 2E(X) 3C(A) 4G(B)，即从下到上 4321（按真机反馈反转显示）。
       sidx 是该行对应的真实弦索引，key 是该弦的拨弦键，绑定关系保持不变。 */
    static const int sidx[4]={3,2,1,0};
    static const char *num[4]={"1","2","3","4"};
    static const char *note[4]={"A","E","C","G"};
    static const char *key[4]={"Y","X","A","B"};
    int top=y+34, rowh=(h-44)/4;
    for(int r=0;r<4;r++){
        int idx=sidx[r];
        int ry=top+r*rowh;
        int cy=ry+rowh/2;
        uint32_t fl=g.string_flash[idx];
        int lit=(fl>0 && now>=fl && now-fl<FLASH_MS);
        SDL_Rect row={x+10,ry+3,w-20,rowh-6};
        roundrect(row,8,lit?BLUE:C_CARD2());
        if(!lit){ rgb(LINE); SDL_RenderDrawRect(ren,&row); }
        /* 弦头标注：4 G（去掉“弦”字），垂直居中于弦行 */
        textf_at(x+22,cy,f15,lit?WHITE:INK,0,"%s %s",num[r],note[r]);
        /* 弦线 */
        draw_vibrating_string(x+78,x+w-58,cy,idx,lit);
        /* 按键徽章 */
        SDL_Rect cap={x+w-48,cy-14,34,28};
        roundrect(cap,8,lit?C_WHITE():C_BLUEBG());
        text_at(key[r],cap.x+17,cy,f14,lit?BLUE:C_BLUE(),1);
    }
}

/* ---------------- 扫弦动画 ---------------- */
static void draw_strum_bar(int x,int y,int w,int h){
    uint32_t now=SDL_GetTicks();
    /* 按钮高亮持续到整段逐根扫弦结束（下扫 4 根 / 上扫 3 根）；V1.0 跟随可调扫弦间隔 */
    int gap=g.strum_gap_ms;
    if(gap<STRUM_GAP_MIN) gap=STRUM_GAP_MIN;
    if(gap>STRUM_GAP_MAX) gap=STRUM_GAP_MAX;
    int dur = (g.strum_flash==1) ? (3*gap+FLASH_MS)
                                 : (2*gap+FLASH_MS);
    int down=(g.strum_flash==1 && now-g.strum_flash_ms<(uint32_t)dur);
    int up=(g.strum_flash==-1 && now-g.strum_flash_ms<(uint32_t)dur);
    int hw=(w-12)/2;
    int cyy=y+h/2;
    roundrect((SDL_Rect){x,y,hw,h},10,down?C_BLUE():C_CARD2());
    text_at("下扫 4 3 2 1",x+hw/2,cyy,f15,down?C_WHITE():C_INK(),1);
    roundrect((SDL_Rect){x+hw+12,y,hw,h},10,up?C_BLUE():C_CARD2());
    text_at("上扫 1 2 3",x+hw+12+hw/2,cyy,f15,up?C_WHITE():C_INK(),1);
}

/* ---------------- 演奏页 ---------------- */
static void draw_play(void){
    SDL_Color BG=C_BG(),INK=C_INK(),MUTED=C_MUTED(),LINE=C_LINE(),BLUE=C_BLUE(),BLUEBG=C_BLUEBG();
    rgb(BG); SDL_RenderClear(ren);
    draw_tabs();

    /* 顶部信息行：左侧醒目变调夹徽章（V0.9.2 大字体，加高并垂直居中） */
    roundrect((SDL_Rect){12,51,132,30},8,BLUE);
    textf_at(78,66,f14,C_WHITE(),1,"变调夹 %d 品",g.capo);
    roundrect((SDL_Rect){152,51,96,30},8,C_CARD2());
    textf_at(200,66,f14,INK,1,"%s 组",g.group?"B":"A");
    /* 节拍器状态 */
    if(g.metro_on){
        roundrect((SDL_Rect){256,51,120,30},8,BLUEBG);
        text_at("节拍器 开",316,66,f13,BLUE,1);
    } else {
        roundrect((SDL_Rect){256,51,120,30},8,C_CARD2());
        text_at("节拍器 关",316,66,f13,MUTED,1);
    }
    /* 顶部右侧不再放 L1/L2/R2 操作提示（按真机反馈精简） */

    /* 左：科幻罗盘 */
    draw_compass(140,218,108,46,-1,g.cur_dir,0);

    /* 右：指板 + 扫弦 */
    draw_fretboard(292,86,336,208);
    draw_strum_bar(292,300,336,48);

    /* 底部状态条（V0.9.2 字体加大后重新排布，避免横向重叠） */
    line(12,358,628,358,LINE);
    text("节拍",20,370,f12,MUTED,0);
    int beats=g.meter>8?8:g.meter;
    for(int i=0;i<beats;i++){
        SDL_Color c=(g.metro_on&&i==g.metro_beat)?BLUE:C_CARD2();
        rgb(c); SDL_Rect d={56+i*13,372,9,9}; SDL_RenderFillRect(ren,&d);
    }
    textf("♩%d",190,368,f16,INK,0,g.bpm);
    textf("%d/%d",252,368,f16,INK,0,g.meter,g.meter_den);
    text("音量",300,370,f12,MUTED,0);
    for(int i=0;i<10;i++){
        rgb(i<g.vol?BLUE:C_CARD2());
        SDL_Rect r={340+i*10,372+(9-i/2),8,10+i/2}; SDL_RenderFillRect(ren,&r);
    }
    text("十字←→ 变调夹",446,370,f12,MUTED,0);
    line(12,400,628,400,LINE);
    text("左摇杆选和弦（回中=空弦） · 右摇杆上推下扫4321 / 下推上扫123",20,410,f12,MUTED,0);
    text("Select 切昼夜 · Start 版权 · Select+Start 同时按住退出",20,432,f12,MUTED,0);
    text(ugo_system_gamepad()
         ? "Gizlet 按键由系统统一映射；如需改键请进系统设置 → 控制器"
         : "说明页按 L1 可校准按键（Select/Start 与十字键错位时）",
         20,454,f11,MUTED,0);
}

/* ---------------- 设置行 ---------------- */
static void draw_row(const char *label,const char *value,int idx,int focus,int y){
    SDL_Color INK=C_INK(),MUTED=C_MUTED(),BLUE=C_BLUE(),LINE=C_LINE();
    int on=(focus==idx);
    if(on){ roundrect((SDL_Rect){24,y-7,592,46},9,C_BLUEBG()); rgb(BLUE); SDL_Rect bar={24,y-7,4,46}; SDL_RenderFillRect(ren,&bar); }
    text(label,40,y+4,f16,on?BLUE:INK,0);
    text_right(value,600,y+4,f16,on?BLUE:MUTED);
    if(!on) line(24,y+43,616,y+43,LINE);
}

/* ---------------- 调弦页（V1.0：5 项，删和弦组速览，新增扫弦间隔滑块） ---------------- */
static void draw_tune(void){
    rgb(C_BG()); SDL_RenderClear(ren); draw_tabs();
    text("调弦设置",24,56,f20,C_INK(),0);
    char buf[96];
    snprintf(buf,sizeof(buf),"%s（G C E A）",g.tuning_low_g?"低音 G":"高音 G");
    draw_row("调弦  ←→ / A",buf,0,g.tune_focus,96);
    snprintf(buf,sizeof(buf),"%d 品",g.capo);
    draw_row("变调夹  ←减 →加",buf,1,g.tune_focus,146);
    snprintf(buf,sizeof(buf),"%d / 10",g.vol);
    draw_row("主音量  ←→",buf,2,g.tune_focus,196);
    draw_row("界面主题  ←→ / A（也可按 Select）",g.dark?"黑夜（反色）":"白天（白底）",3,g.tune_focus,246);
    snprintf(buf,sizeof(buf),"%d ms",g.strum_gap_ms);
    /* 方向：间隔小=扫得快（左键减小），间隔大=扫得慢（右键增大），故 ←快 →慢 */
    draw_row("扫弦间隔  ←快 →慢（5~60ms）",buf,4,g.tune_focus,296);

    /* 扫弦间隔滑块条：轨道 + 已选填充 + 滑块块；刻度与说明分两行，避免重叠 */
    int sx=44, sw=552, sy=344, sh=12;
    int on4=(g.tune_focus==4);
    int span=STRUM_GAP_MAX-STRUM_GAP_MIN;
    int ratio=(g.strum_gap_ms-STRUM_GAP_MIN)*100/span; if(ratio<0)ratio=0; if(ratio>100)ratio=100;
    roundrect((SDL_Rect){sx,sy,sw,sh},6,C_CARD2());
    int fw=sw*ratio/100; if(fw<sh)fw=sh;
    roundrect((SDL_Rect){sx,sy,fw,sh},6,on4?C_BLUE():C_BLUE2());
    int kx=sx+sw*ratio/100;
    fill_circle(kx,sy+sh/2,11,on4?C_BLUE():C_BLUE2());
    fill_circle(kx,sy+sh/2,5,C_WHITE());
    /* 第一行：两端刻度（左=5ms 快，右=60ms 慢） */
    text("5ms · 快",sx,362,f11,on4?C_BLUE():C_MUTED(),0);
    text_right("慢 · 60ms",sx+sw,362,f11,on4?C_BLUE():C_MUTED());
    /* 第二行：当前值与含义（独立一行，不与刻度重叠） */
    textf_at(sx+sw/2,392,f13,on4?C_BLUE():C_MUTED(),1,
             "当前 %d ms：越小扫得越快、越接近同时；越大越像逐根琶音",g.strum_gap_ms);

    text("上下选行 · 左右调值 · A确认 · B返回演奏",24,448,f12,C_MUTED(),0);
}

/* ---------------- 节拍器页 ---------------- */
static void draw_metro(void){
    rgb(C_BG()); SDL_RenderClear(ren); draw_tabs();
    text("节拍器设置",24,56,f20,C_INK(),0);
    char buf[96];
    draw_row("节拍器  ←→ / A",g.metro_on?"开":"关",0,g.metro_focus,100);
    snprintf(buf,sizeof(buf),"%d BPM",g.bpm);
    draw_row("速度  ←减5 →加5",buf,1,g.metro_focus,150);
    snprintf(buf,sizeof(buf),"%d / 10",g.metro_vol);
    draw_row("节拍器音量  ←→",buf,2,g.metro_focus,200);
    snprintf(buf,sizeof(buf),"%d/%d",g.meter,g.meter_den);
    draw_row("拍号  ←→（2/3/4/6/8 拍）",buf,3,g.metro_focus,250);
    /* 测试区：大圆点随拍闪烁 */
    roundrect((SDL_Rect){24,300,592,84},12,C_CARD());
    text("测试（离开本页自动停止 · 固定滴滴声）",40,310,f12,C_MUTED(),0);
    int beats=g.meter>8?8:g.meter;
    for(int i=0;i<beats;i++){
        int cx=70+i*58, cy=356;
        int active=(g.metro_on&&i==g.metro_beat);
        int accent=(i==0);   /* 第一拍重音“嘀”，其余轻拍“哒” */
        if(active){
            fill_circle(cx,cy,accent?18:15,C_BLUE());
            textf("%d",cx,cy-10,f14,C_WHITE(),1,i+1);
        } else if(accent){
            fill_circle(cx,cy,13,C_BLUEBG());
            ring(cx,cy,13,C_BLUE());
            textf("%d",cx,cy-10,f14,C_BLUE(),1,i+1);
        } else {
            fill_circle(cx,cy,11,C_CARD2());
            textf("%d",cx,cy-10,f14,C_MUTED(),1,i+1);
        }
    }
    text("上下选行 · 左右调值 · A确认 · B返回",24,398,f12,C_MUTED(),0);
    text("R1 可在演奏页快速开关节拍器",24,424,f11,C_MUTED(),0);
}

/* ---------------- 说明页（可滚动） ---------------- */
typedef struct { const char *t; int kind; } HLine;
static const HLine HELP[]={
    {"操作说明",1},
    {"一、演奏",2},
    {"· 左摇杆推到八个方向：选择对应和弦；摇杆回中 = 空弦。",0},
    {"· B / A / X / Y 分别拨 4 / 3 / 2 / 1 弦（G C E A）。",0},
    {"· 右摇杆上推 = 下扫 4321；下推 = 上扫 123（不含第4弦）。",0},
    {"· L1 点按：切换 A / B 两组和弦，切换后保持。",0},
    {"· 十字键 左 / 右：变调夹 - / +（0~12 品），当前档位显示在演奏页左上。",0},
    {"二、选项卡与系统",2},
    {"· L2 / R2：在 演奏 / 调弦 / 节拍器 / 说明 / 跟弹 之间循环切换。",0},
    {"· R1：演奏页快速开 / 关节拍器；速度、拍号请到「节拍器」页设置（固定滴滴声）。",0},
    {"· Select：切换白天 / 黑夜主题；跟弹演奏中为返回选曲。",0},
    {"· Start：打开版权说明；Select + Start 同时按住 = 退出软件（版权页按 A 也可退出）。",0},
    {"三、节拍器",2},
    {"· 支持 2/4、3/4、4/4、6/8、8/8 拍；默认 80 BPM、4/4，固定滴滴声（无人声）。",0},
    {"· 节拍器只在演奏页和节拍器页发声，离开即自动停止。",0},
    {"四、跟弹模式",2},
    {"· 选曲 → 准备 → 3-2-1 倒计时 → 演奏 → 结算，共三首：小星星 / 生日快乐 / 小毛驴。",0},
    {"· 演奏时罗盘蓝色块是当前目标和弦：把左摇杆推到该方向，再拨弦或扫弦即判定正确。",0},
    {"· 推错方向会提示应去的方向；演奏中按 Select 返回选曲，L2/R2 随时切走。",0},
    {"五、和弦方位表（sector：上/右上/右/右下/下/左下/左/左上）",2},
    {"A组：C  G  Am  Em  Dm  C7  G7  F",0},
    {"B组：A  E  D  A7  D7  E7  Bm  B7",0},
    {"六、演奏案例《小星星》（C 调，A 组和弦）",2},
    {"简谱：1 1 5 5 6 6 5 - | 4 4 3 3 2 2 1 - |",0},
    {"      5 5 4 4 3 3 2 - | 5 5 4 4 3 3 2 - |",0},
    {"      1 1 5 5 6 6 5 - | 4 4 3 3 2 2 1 - |",0},
    {"和弦：C(上) F(左上) G7(左) G7(左) C(上) C(上)",0},
    {"按 A 键播放 / 停止示范（Karplus-Strong 实时合成）。",0},
    {"七、按键映射 / 诊断",2},
    {"· Gizlet/质子 OS 版使用系统标准手柄映射；若按键错位，请先在系统设置的控制器选项中改键。",0},
    {"· 旧 ArkOS 绿色版可在本页按 L1 打开「按键诊断」，查看 B 编号并按向导校准。",0},
    {"· 校准时依次按 上/下/左/右/Select/Start，结果保存在 keymap.txt。",0},
};
#define HELP_N (int)(sizeof(HELP)/sizeof(HELP[0]))
/* ---- 说明页自动换行：把每条 HELP 按字体实际宽度拆成视觉行（V1.0 再加大两级） ---- */
#define HELP_MAXW 592
#define HELP_LH   34
/* V1.0：说明页字号整体加大两级——正文 f13(18)→f16(21)，小节 f16(21)→f18(23)，大标题 f20(26)→f24(32)。
   换行测量(help_build)与实际渲染(draw_help)必须共用此映射，否则断行与显示不一致。 */
static TTF_Font *help_font(int kind){
    if(kind==1) return f24;   /* 大标题 */
    if(kind==2) return f18;    /* 小节标题 */
    return f16;                /* 正文 */
}
typedef struct { char t[200]; int kind; } VLine;
static VLine vlines[360];
static int nvlines=0;
static int utf8_step(const char *p){
    unsigned char c=(unsigned char)*p;
    if(c<0x80) return 1;
    if((c>>5)==0x6) return 2;
    if((c>>4)==0xE) return 3;
    if((c>>3)==0x1E) return 4;
    return 1;
}
static void help_build(void){
    nvlines=0;
    for(int i=0;i<HELP_N && nvlines<359;i++){
        const char *src=HELP[i].t; int kind=HELP[i].kind;
        TTF_Font *f = help_font(kind);
        int len=(int)strlen(src), start=0;
        while(start<len && nvlines<359){
            int p=start, last_space=-1;
            while(p<len){
                int step=utf8_step(src+p);
                int n=p+step-start;
                char tmp[220]; if(n>= (int)sizeof(tmp)) n=sizeof(tmp)-1;
                memcpy(tmp,src+start,n); tmp[n]=0;
                int tw=0,th=0; TTF_SizeUTF8(f,tmp,&tw,&th);
                if(tw>HELP_MAXW && p>start){
                    if(last_space>start) p=last_space;  /* 优先在空格处断，避免拆英文词 */
                    break;
                }
                if(src[p]==' ') last_space=p;
                p+=step;
            }
            int end=p;
            while(end>start && src[end-1]==' ') end--;
            int cl=end-start;
            if(cl>0){
                if(cl>=(int)sizeof(vlines[nvlines].t)) cl=sizeof(vlines[nvlines].t)-1;
                memcpy(vlines[nvlines].t,src+start,cl);
                vlines[nvlines].t[cl]=0;
                vlines[nvlines].kind=kind;
                nvlines++;
            }
            start=p;
            while(start<len && src[start]==' ') start++;
        }
    }
}
static void draw_help(void){
    static int built=0;
    if(!built){ help_build(); built=1; }
    rgb(C_BG()); SDL_RenderClear(ren); draw_tabs();
    /* 裁剪滚动区 */
    const int TOP=56, BOT=438, VH=BOT-TOP;
    SDL_Rect clip={0,TOP,SCREEN_W,VH};
    SDL_RenderSetClipRect(ren,&clip);
    int visible=VH/HELP_LH;
    int maxscroll=nvlines-visible; if(maxscroll<0)maxscroll=0;
    if(g.help_scroll>maxscroll) g.help_scroll=maxscroll;
    if(g.help_scroll<0) g.help_scroll=0;
    int y=TOP+3-g.help_scroll*HELP_LH;
    for(int i=0;i<nvlines;i++){
        if(y>TOP-HELP_LH && y<BOT){
            TTF_Font *hf=help_font(vlines[i].kind);
            SDL_Color hc=(vlines[i].kind==1)?C_BLUE():(vlines[i].kind==2?C_INK():C_MUTED());
            text(vlines[i].t,24,y,hf,hc,0);
        }
        y+=HELP_LH;
    }
    SDL_RenderSetClipRect(ren,NULL);
    /* 滚动条 */
    if(maxscroll>0){
        int bh=VH*visible/nvlines; if(bh<30)bh=30;
        int by=TOP+(VH-bh)*g.help_scroll/maxscroll;
        roundrect((SDL_Rect){628,by,5,bh},2,C_LINE());
    }
    line(12,442,628,442,C_LINE());
    text("上下滚动（十字键 / 左摇杆）· A 小星星示范 · L1 按键诊断 · B 返回",24,449,f13,C_MUTED(),0);
    if(g.tw_playing) text("♪ 示范播放中…",628,449,f13,C_BLUE(),0);
}

/* ---------------- 跟弹：选曲 ---------------- */
static void draw_follow_select(void){
    /* 坐标按 TTF 实际字高预留：f20 约 33px、f12 约 24px，避免副标题压到首张卡片 */
    text("跟弹模式 · 选择歌曲",24,50,f20,C_INK(),0);
    text("选曲后先看准备页，确认后再 3-2-1 倒计时开始",24,86,f12,C_MUTED(),0);
    int n=follow_count();
    for(int i=0;i<n;i++){
        const FollowSong *s=follow_song(i);
        int y=120+i*106;
        int sel=(i==g.fsel_idx);
        roundrect((SDL_Rect){24,y,592,100},12,sel?C_BLUEBG():C_CARD());
        if(sel){ rgb(C_BLUE()); SDL_Rect bar={24,y,4,100}; SDL_RenderFillRect(ren,&bar); }
        /* 歌名 + 难度（难度位置随歌名宽度动态右移，避免重叠） */
        text(s->name,44,y+7,f20,sel?C_BLUE():C_INK(),0);
        int nw=0,nh=0; TTF_SizeUTF8(f20,s->name,&nw,&nh);
        text(s->diff,44+nw+14,y+15,f12,sel?C_BLUE():C_MUTED(),0);
        /* 英文名 + 统计信息分两行，宽松排布不重叠（和弦序列在准备页完整展示） */
        text(s->en,44,y+41,f12,C_MUTED(),0);
        int secs=(int)(s->total_beats*60.0f/s->bpm);
        textf("C调 · %d BPM · %d/%d拍 · %d 个和弦段 · 约 %d 秒",44,y+69,f12,C_MUTED(),0,
              s->bpm,s->meter,4,s->n_segs,secs);
    }
    text("上下选择（十字键 / 左摇杆）· A 进入准备 · B 返回演奏",24,450,f12,C_MUTED(),0);
}

/* ---------------- 跟弹：准备 ---------------- */
static void draw_follow_prep(void){
    const FollowSong *s=follow_song(g.fsong_idx);
    if(!s){ draw_follow_select(); return; }
    textf("%s · 准备",24,60,f20,C_INK(),0,s->name);
    textf("%s · C调 · %d BPM · %d/%d拍 · 难度：%s",24,90,f13,C_MUTED(),0,s->en,s->bpm,s->meter,4,s->diff);
    roundrect((SDL_Rect){24,114,592,130},12,C_CARD());
    text("玩法：",40,124,f15,C_BLUE(),0);
    text("1. 看下方和弦序列，蓝色块是当前要弹的和弦与方向。",40,150,f13,C_INK(),0);
    text("2. 左摇杆推到对应方向（罗盘亮块），再按 B/A/X/Y 或右摇杆扫弦。",40,172,f13,C_INK(),0);
    text("3. 推对方向并拨弦即判定正确；推错会提示，可继续尝试。",40,194,f13,C_INK(),0);
    text("4. 倒计时 3-2-1 后正式开始，期间可先推好第一个方向。",40,216,f13,C_INK(),0);
    /* 和弦序列（自动换行，每行高 48） */
    text("和弦序列：",24,252,f14,C_BLUE(),0);
    int x=24, rowy=278;
    for(int i=0;i<s->n_segs;i++){
        const FSeg *seg=&s->segs[i];
        int w=0,h=0; TTF_SizeUTF8(f14,seg->chord,&w,&h);
        int bw=w+34;
        if(x+bw>616){ x=24; rowy+=48; }
        roundrect((SDL_Rect){x,rowy,bw,40},9,C_BLUEBG());
        text(seg->chord,x+bw/2,rowy+5,f15,C_BLUE(),1);
        text(DIR_SHORT[seg->sector],x+bw/2,rowy+24,f11,C_MUTED(),1);
        x+=bw+8;
    }
    text("A 开始倒计时 · B 返回选曲",24,448,f14,C_BLUE(),0);
}

/* ---------------- 跟弹：倒计时 ---------------- */
static void draw_follow_count(void){
    const FollowSong *s=follow_song(g.fsong_idx);
    if(!s) return;
    text(s->name,SCREEN_W/2,88,f24,C_INK(),1);
    int step=g.f_count_num;
    const char *big;
    if(step<=0) big="3"; else if(step==1) big="2"; else if(step==2) big="1"; else big="开始!";
    SDL_Color bc = step>=3?C_GREEN():C_BLUE();
    text(big,SCREEN_W/2,166,f40,bc,1);
    const FSeg *seg=&s->segs[0];
    textf("准备：左摇杆推到【%s】选中 %s",SCREEN_W/2,296,f18,C_INK(),1,DIR_SHORT[seg->sector],seg->chord);
    text("倒计时期间可以先推好方向",SCREEN_W/2,338,f13,C_MUTED(),1);
    text("B 取消返回准备",SCREEN_W/2,440,f12,C_MUTED(),1);
}

/* ---------------- 跟弹：演奏 ---------------- */
static void draw_follow_play(void){
    const FollowSong *s=follow_song(g.fsong_idx);
    if(!s) return;
    const FSeg *seg=(g.fseg_idx>=0&&g.fseg_idx<s->n_segs)?&s->segs[g.fseg_idx]:&s->segs[0];
    /* 顶部信息 + 进度 */
    textf("%s",24,56,f18,C_INK(),0,s->name);
    textf("命中 %d/%d",470,58,f14,C_GREEN(),0,g.fhits,s->n_segs);
    /* 进度条 */
    uint32_t now=SDL_GetTicks();
    float beatMs=60000.0f/s->bpm;
    int32_t dms=(int32_t)(now-g.f_start_ms);
    float curBeat=(float)dms/beatMs; if(curBeat<0)curBeat=0;
    float pct=curBeat/s->total_beats; if(pct>1)pct=1;
    roundrect((SDL_Rect){24,84,592,10},5,C_CARD2());
    if(pct>0){ roundrect((SDL_Rect){24,84,(int)(592*pct),10},5,C_BLUE()); }

    /* 左：目标罗盘（目标蓝块 + 玩家当前橙边） */
    draw_compass(150,238,96,42,seg->sector,g.cur_dir,1);

    /* 右：目标和弦 + 引导 */
    roundrect((SDL_Rect){286,112,330,120},14,C_BLUEBG());
    text("当前目标和弦",451,124,f12,C_MUTED(),1);
    text(seg->chord,451,146,f40,C_BLUE(),1);
    textf("推到【%s】方向后扫弦",451,204,f15,C_INK(),1,DIR_SHORT[seg->sector]);

    /* 和弦段序列（当前高亮） */
    text("和弦段",286,246,f12,C_MUTED(),0);
    int x=286;
    for(int i=0;i<s->n_segs;i++){
        const FSeg *q=&s->segs[i];
        int w=0,h=0; TTF_SizeUTF8(f12,q->chord,&w,&h);
        int bw=w+22;
        if(x+bw>616) break;
        int cur=(i==g.fseg_idx);
        roundrect((SDL_Rect){x,266,bw,30},7,cur?C_BLUE():C_CARD2());
        text(q->chord,x+bw/2,272,f12,cur?C_WHITE():C_MUTED(),1);
        x+=bw+6;
    }

    /* 反馈（下移到罗盘底部以下，避免与罗盘重叠） */
    if(g.f_feedback[0] && now-g.f_fb_ms<1600){
        SDL_Color fc = g.f_judge_ok?C_GREEN():C_RED();
        text(g.f_feedback,320,342,f15,fc,1);
    } else {
        text("推对方向后按 B/A/X/Y 或右摇杆扫弦",320,342,f13,C_MUTED(),1);
    }

    /* 底部操作 */
    line(12,370,628,370,C_LINE());
    text("B/A/X/Y 拨弦 · 右摇杆扫弦 · Select 返回选曲 · L2/R2 切页",24,380,f12,C_MUTED(),0);
    textf("和弦 %d/%d · 错误 %d · 漏弹 %d",24,404,f13,C_INK(),0,g.fseg_idx+1,s->n_segs,g.fwrongs,g.fmissed);
    text("目标蓝块 = 该去的方向；橙边 = 你当前摇杆方向",24,428,f11,C_MUTED(),0);
}

/* ---------------- 跟弹：结算 ---------------- */
static void draw_follow_result(void){
    const FollowSong *s=follow_song(g.fsong_idx);
    if(!s) return;
    int total=s->n_segs;
    float rate=total?(float)g.fhits/total:0;
    const char *title,*comment;
    if(rate>=0.9f){title="完美演奏！";comment="和弦切换又准又稳，你已经能弹完整首歌了！";}
    else if(rate>=0.7f){title="很不错！";comment="大部分和弦都跟上了，再练几遍就更熟。";}
    else if(rate>=0.5f){title="继续加油";comment="盯住罗盘上的亮块，推对方向再扫弦。";}
    else {title="再练几次";comment="先看右侧目标和弦提示，推到对应方向后扫弦。";}
    text(title,SCREEN_W/2,92,f30,C_BLUE(),1);
    text(s->name,SCREEN_W/2,144,f16,C_MUTED(),1);
    roundrect((SDL_Rect){120,178,400,122},14,C_CARD());
    textf("正确 %d / %d",SCREEN_W/2,198,f24,C_GREEN(),1,g.fhits,total);
    textf("错误 %d    漏弹 %d",SCREEN_W/2,242,f16,C_RED(),1,g.fwrongs,g.fmissed);
    textf("正确率 %d%%",SCREEN_W/2,272,f16,C_INK(),1,(int)(rate*100));
    text(comment,SCREEN_W/2,322,f14,C_INK(),1);
    text("A 再来一次（重新倒计时） · B 返回选曲",SCREEN_W/2,402,f14,C_BLUE(),1);
}

static void draw_follow(void){
    /* 统一清屏 + 顶栏：选曲/准备子屏自身不清屏，避免残留上一 tab 画面造成重影 */
    rgb(C_BG()); SDL_RenderClear(ren); draw_tabs();
    switch(g.fscreen){
        case FS_SELECT: draw_follow_select(); break;
        case FS_PREP:    draw_follow_prep(); break;
        case FS_COUNT:   draw_follow_count(); break;
        case FS_PLAY:    draw_follow_play(); break;
        case FS_RESULT:  draw_follow_result(); break;
    }
}

/* ---------------- 版权说明（Start） ---------------- */
static void text_bold(const char *s,int cx,int y,TTF_Font *font,SDL_Color col){
    text(s,cx-1,y,font,col,1); text(s,cx+1,y,font,col,1);
    text(s,cx,y-1,font,col,1); text(s,cx,y+1,font,col,1); text(s,cx,y,font,col,1);
}
static void draw_about(void){
    rgb(C_BG()); SDL_RenderClear(ren);
    SDL_Rect bar={0,0,SCREEN_W,46}; rgb(C_CARD()); SDL_RenderFillRect(ren,&bar);
    line(0,46,SCREEN_W,46,C_LINE());
    text("版权说明",SCREEN_W/2,11,f18,C_INK(),1);
    roundrect((SDL_Rect){28,58,584,352},14,C_CARD());
    rgb(C_LINE()); SDL_RenderDrawRect(ren,&(SDL_Rect){28,58,584,352});
    text_bold("小四弦",SCREEN_W/2,66,fs_cn?fs_cn:f40,C_INK());
    text("UGO · 掌上尤克里里模拟器",SCREEN_W/2,156,f18,C_BLUE(),1);
    line(70,194,570,194,C_LINE());
    text("作者：影像大舌头",52,208,f18,C_BLUE(),0);
    text("© 2026 影像大舌头　保留所有权利",52,240,f16,C_INK(),0);
    text("本软件由个人开发，仅供学习与娱乐使用。",52,270,f14,C_MUTED(),0);
    text("音频由 Karplus-Strong 物理建模实时合成，",52,298,f12,C_MUTED(),0);
    text("未使用任何第三方音源或版权音乐；",52,320,f12,C_MUTED(),0);
    text("《小星星》为公有领域传统民歌。",52,342,f12,C_MUTED(),0);
    textf("%s Gizlet 版 · R36S / R36H",52,368,f12,C_MUTED(),0,APP_VERSION);
    roundrect((SDL_Rect){28,416,584,40},10,C_BLUEBG());
    textf("当前版本 %s",52,426,f16,C_BLUE(),0,APP_VERSION);
    text_right("START/B 返回 · A 退出软件",600,428,f13,C_MUTED());
}

/* ---------------- 按键诊断 / 校准（V0.9.2 根治键位错位） ---------------- */
static const char *const CAL_UI_NAME[6]={"十字键 上","十字键 下","十字键 左","十字键 右","Select 选择","Start 开始"};
static void draw_diag(void){
    rgb(C_BG()); SDL_RenderClear(ren); draw_tabs();
    SDL_Color INK=C_INK(),MUTED=C_MUTED(),BLUE=C_BLUE(),WHITE=C_WHITE(),GREEN=C_GREEN(),RED=C_RED(),CARD2=C_CARD2();

    if(!g.cal_active){
        /* ===== 实时诊断模式 ===== */
        text("按键诊断",24,54,f20,BLUE,0);
        textf("最近按下：%s",24,88,f24,BLUE,0,g.last_raw);
        /* 16 个按钮实时网格 8 列 × 2 行 */
        const int gx=24,gy=132,cw=66,ch=42,gapx=6,gapy=8;
        for(int b=0;b<16;b++){
            int col=b%8,row=b/8;
            int x=gx+col*(cw+gapx), y=gy+row*(ch+gapy);
            int down=g.diag_btn[b];
            roundrect((SDL_Rect){x,y,cw,ch},8,down?BLUE:CARD2);
            textf("B%d",x+cw/2,y+10,f15,down?WHITE:INK,1,b);
        }
        /* 十字键 hat 四块 */
        struct { Uint8 bit; const char *nm; } hd[4]={
            {SDL_HAT_UP,"十字上"},{SDL_HAT_DOWN,"十字下"},
            {SDL_HAT_LEFT,"十字左"},{SDL_HAT_RIGHT,"十字右"}};
        const int hy=238,hw=132,hh=40,hgap=8;
        for(int i=0;i<4;i++){
            int x=24+i*(hw+hgap);
            int on=(g.diag_hat&hd[i].bit)!=0;
            roundrect((SDL_Rect){x,hy,hw,hh},8,on?BLUE:CARD2);
            text(hd[i].nm,x+hw/2,hy+10,f14,on?WHITE:INK,1);
        }
        /* 四个摇杆轴 */
        const char *axn[4]={"LX","LY","RX","RY"};
        for(int i=0;i<4;i++){
            int x=24+i*144;
            textf("%s %+d",x,292,f12,MUTED,0,axn[i],g.diag_axis[i]);
        }
        text("按 A 开始校准（依次按 上 / 下 / 左 / 右 / Select / Start）",24,344,f14,INK,0);
        text("按 B 返回说明页",24,372,f14,INK,0);
        text("按键不对时，直接看上方“最近按下”的编号，拍照发给作者即可",24,404,f12,MUTED,0);
        text("也可手工编辑 UGO/keymap.txt：B0-B31=按钮，HAT_U/D/L/R=十字键",24,430,f12,MUTED,0);
    } else {
        /* ===== 校准向导 ===== */
        text("按键校准",24,54,f20,BLUE,0);
        if(g.cal_step<6){
            textf("请按：%s",SCREEN_W/2,104,f30,BLUE,1,CAL_UI_NAME[g.cal_step]);
            for(int i=0;i<6;i++){
                int y=172+i*36;
                char sb[24];
                if(g.cal_src[i]>=0){
                    if(g.cal_src[i]<32) snprintf(sb,sizeof(sb),"B%d",g.cal_src[i]);
                    else { const char *hn[4]={"HAT_U","HAT_D","HAT_L","HAT_R"}; snprintf(sb,sizeof(sb),"%s",hn[g.cal_src[i]-32]); }
                } else snprintf(sb,sizeof(sb),"（等待按下）");
                textf("%s  →  %s",40,y,f16, i==g.cal_step?BLUE:INK, 0, CAL_UI_NAME[i], sb);
            }
            text("按 B 取消校准",SCREEN_W/2,432,f14,MUTED,1);
        } else {
            text("校准完成，请核对以下映射",SCREEN_W/2,96,f18,GREEN,1);
            for(int i=0;i<6;i++){
                int y=140+i*34;
                char sb[24];
                if(g.cal_src[i]<32) snprintf(sb,sizeof(sb),"B%d",g.cal_src[i]);
                else { const char *hn[4]={"HAT_U","HAT_D","HAT_L","HAT_R"}; snprintf(sb,sizeof(sb),"%s",hn[g.cal_src[i]-32]); }
                textf("%s  →  %s",SCREEN_W/2,y,f16,INK,1,CAL_UI_NAME[i],sb);
            }
            if(g.cal_err==-1) text("有两个键识别成同一个编号，请按 B 取消后重试",SCREEN_W/2,350,f14,RED,1);
            else if(g.cal_err==-3) text("无法写入 keymap.txt，请检查 SD 卡是否可写",SCREEN_W/2,350,f14,RED,1);
            else if(g.cal_err==-2) text("尚未测完，请按 B 取消后重新开始",SCREEN_W/2,350,f14,RED,1);
            text("A 保存并立即生效 · B 取消",SCREEN_W/2,414,f18,BLUE,1);
        }
    }
}

/* ---------------- 启动画面 ---------------- */
void ui_splash(void){
    if(!ren) return;
    rgb((SDL_Color){12,12,16,255}); SDL_RenderClear(ren);
    SDL_Color white={245,246,250,255}, blue={77,159,255,255};
    text_bold("小四弦",SCREEN_W/2,128,fs_cn?fs_cn:f40,white);
    text_bold("UGO",SCREEN_W/2,232,fs_en?fs_en:f24,blue);
    text("掌上尤克里里模拟器 · 原生掌机版",SCREEN_W/2,300,f15,(SDL_Color){150,152,165,255},1);
    text_right(APP_VERSION,SCREEN_W-20,SCREEN_H-32,f13,(SDL_Color){122,122,131,255});
    SDL_RenderPresent(ren);
}

void ui_render(void){
    if(!ren) return;
    switch(g.mode){
        case MODE_PLAY:  draw_play(); break;
        case MODE_TUNE:  draw_tune(); break;
        case MODE_METRO: draw_metro(); break;
        case MODE_HELP:  draw_help(); break;
        case MODE_FOLLOW:draw_follow(); break;
        case MODE_ABOUT: draw_about(); break;
        case MODE_DIAG:  draw_diag(); break;
    }
    SDL_RenderPresent(ren);
}
