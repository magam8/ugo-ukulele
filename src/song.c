/* 旧版 JSON 看谱解析（保留，兼容 songs/*.json 自动伴奏）。
 * V0.9 跟弹模式的三首内置曲目在 follow.c，不依赖 JSON。
 * 解析器用括号深度匹配，正确处理 tags 嵌套数组与字符串内括号。
 */
#include "ukulele.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static char *read_file(const char *path, long *len_out){
    FILE *f=fopen(path,"rb"); if(!f) return NULL;
    fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET);
    if(n<=0||n>200000){ fclose(f); return NULL; }
    char *b=(char*)malloc((size_t)n+1);
    if(fread(b,1,(size_t)n,f)!=(size_t)n){ free(b); fclose(f); return NULL; }
    b[n]=0; fclose(f); if(len_out)*len_out=n; return b;
}

static const char *find_value(const char *s,const char *key){
    char pat[64]; snprintf(pat,sizeof(pat),"\"%s\"",key);
    const char *p=strstr(s,pat); if(!p) return NULL;
    p=strchr(p+strlen(pat),':'); if(!p) return NULL;
    return p+1;
}
static int get_str(const char *s,const char *key,char *out,int outn){
    const char *p=find_value(s,key); if(!p) return -1;
    while(*p && isspace((unsigned char)*p)) p++;
    if(*p!='"') return -1; p++;
    int i=0; while(*p && *p!='"' && i<outn-1) out[i++]=*p++;
    out[i]=0; return 0;
}
static int get_num(const char *s,const char *key,int def){
    const char *p=find_value(s,key); if(!p) return def;
    while(*p && isspace((unsigned char)*p)) p++;
    if(*p=='-'||isdigit((unsigned char)*p)) return atoi(p);
    return def;
}

/* 从 p 指向的 '{' 或 '[' 起，返回匹配闭合括号之后的位置；失败返回 NULL。
 * 正确跳过字符串内容与转义，避免被字符串里的括号干扰。 */
static const char *match_bracket(const char *p){
    if(!p || (*p!='{' && *p!='[')) return NULL;
    char open=*p, close=(open=='{')?'}':']';
    int depth=0, in_str=0;
    for(const char *q=p; *q; q++){
        char c=*q;
        if(in_str){
            if(c=='\\'){ q++; continue; }
            if(c=='"') in_str=0;
            continue;
        }
        if(c=='"'){ in_str=1; continue; }
        if(c==open) depth++;
        else if(c==close){ depth--; if(depth==0) return q+1; }
    }
    return NULL;
}

int song_parse(const char *json, Song *out){
    memset(out,0,sizeof(*out));
    get_str(json,"title",out->title,sizeof(out->title));
    out->bpm=get_num(json,"bpm",90);
    out->meter=get_num(json,"meter",4);
    out->meter_den=get_num(json,"meter_den",4);
    out->capo=get_num(json,"capo",0);
    get_str(json,"audio",out->audio,sizeof(out->audio));
    get_str(json,"keys",out->keys,sizeof(out->keys));

    const char *lp=strstr(json,"\"lines\"");
    if(!lp) return 0;
    lp=strchr(lp,'[');
    if(!lp) return 0;
    const char *lines_end=match_bracket(lp);
    if(!lines_end) lines_end=lp+strlen(lp);

    const char *p=lp+1;
    while(p<lines_end && out->n_lines<MAX_LINES){
        const char *obj=strchr(p,'{');
        if(!obj || obj>=lines_end) break;
        const char *obj_end=match_bracket(obj);
        if(!obj_end || obj_end>lines_end) break;
        size_t len=(size_t)(obj_end-obj);
        char *tmp=(char*)malloc(len+1);
        memcpy(tmp,obj,len); tmp[len]=0;
        SongLine *ln=&out->lines[out->n_lines];
        get_str(tmp,"lyric",ln->lyric,sizeof(ln->lyric));
        const char *tp=strstr(tmp,"\"tags\"");
        if(tp){
            tp=strchr(tp,'[');
            if(tp){
                const char *te=match_bracket(tp);
                if(!te) te=tp+strlen(tp);
                const char *q=tp+1;
                while(q<te && ln->n_tags<MAX_CHORD_TAGS){
                    const char *t0=strchr(q,'{');
                    if(!t0 || t0>=te) break;
                    const char *t1=match_bracket(t0);
                    if(!t1 || t1>te) break;
                    size_t tl=(size_t)(t1-t0);
                    char *tb=(char*)malloc(tl+1);
                    memcpy(tb,t0,tl); tb[tl]=0;
                    ChordTag *tg=&ln->tags[ln->n_tags];
                    tg->pos=get_num(tb,"pos",0);
                    get_str(tb,"chord",tg->name,sizeof(tg->name));
                    ln->n_tags++;
                    free(tb);
                    q=t1;
                }
            }
        }
        out->n_lines++;
        free(tmp);
        p=obj_end;
    }
    return out->n_lines;
}

int song_load_all(const char *dir){
    char path[512];
    const char *names[]={"twinkle.json","birthday.json","donkey.json","song1.json","song2.json",
                         "小星星.json","生日快乐.json","小毛驴.json","两只老虎.json","童年.json","小蜜蜂.json"};
    int loaded=0;
    for(int i=0;i<(int)(sizeof(names)/sizeof(names[0])) && g.n_songs<MAX_SONGS;i++){
        snprintf(path,sizeof(path),"%s/%s",dir,names[i]);
        long len=0; char *b=read_file(path,&len);
        if(!b) continue;
        Song *s=&g.songs[g.n_songs];
        if(song_parse(b,s)>0){ g.n_songs++; loaded++; logmsg("song loaded: %s (%d lines)",s->title,s->n_lines); }
        free(b);
    }
    return loaded;
}
