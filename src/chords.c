/* 和弦库：标准 GCEA 指法，索引 0=G弦(4弦) 1=C弦(3弦) 2=E弦(2弦) 3=A弦(1弦)
 * 两组八方向绑定严格对齐 V0.7 网页版（sector 0上 1右上 2右 3右下 4下 5左下 6左 7左上）：
 *   A 组：C G Am Em Dm C7 G7 F
 *   B 组：A E D A7 D7 E7 Bm B7
 */
#include "ukulele.h"
#include <string.h>

typedef struct { const char *name; int f[4]; } Def;

static const Def DEFS[] = {
    {"C",     {0,0,0,3}}, {"Am",   {2,0,0,0}}, {"F",    {2,0,1,0}},
    {"G",     {0,2,3,2}}, {"Em",   {0,4,3,2}}, {"Dm",   {2,2,1,0}},
    {"G7",    {0,2,1,2}}, {"C7",   {0,0,0,1}}, {"A",    {2,1,0,0}},
    {"E",     {4,4,4,2}}, {"D",    {2,2,2,0}}, {"Bm",   {4,2,2,2}},
    {"Cm",    {0,3,3,3}}, {"D7",   {2,2,2,3}}, {"A7",   {0,1,0,0}},
    {"E7",    {1,2,0,2}}, {"Fmaj7",{0,0,1,0}}, {"Cmaj7",{0,0,0,2}},
    {"Gm",    {0,2,3,1}}, {"Bb",   {3,2,1,1}}, {"Em7",  {0,4,0,2}},
    {"Asus4", {2,2,0,0}}, {"Dsus4",{2,2,3,0}}, {"Gsus4",{0,2,3,3}},
    {"B7",    {4,3,2,0}}, {"F#m",  {2,1,2,0}}, {"C#m",  {4,1,1,1}},
    {"G#m",   {4,3,4,2}}, {"Dm7",  {2,2,1,0}}, {"U",    {0,0,0,0}}
};
#define NDEFS ((int)(sizeof(DEFS)/sizeof(DEFS[0])))

void chords_init(void){
    g.n_library = NDEFS < MAX_CHORDS ? NDEFS : MAX_CHORDS;
    for(int i=0;i<g.n_library;i++){
        strncpy(g.library[i].name, DEFS[i].name, sizeof(g.library[i].name)-1);
        for(int s=0;s<NUM_STRINGS;s++) g.library[i].frets[s] = DEFS[i].f[s];
    }
    /* 严格对齐 V0.7：sector 顺序 0上 1右上 2右 3右下 4下 5左下 6左 7左上 */
    static const char *A[8] = {"C","G","Am","Em","Dm","C7","G7","F"};
    static const char *B[8] = {"A","E","D","A7","D7","E7","Bm","B7"};
    for(int i=0;i<NUM_DIRS;i++){
        strncpy(g.groups[0][i], A[i], 15);
        strncpy(g.groups[1][i], B[i], 15);
    }
    g.group = 0;
    strcpy(g.current, "C");
}

const Chord *chord_find(const char *name){
    if(!name || !*name) return NULL;
    for(int i=0;i<g.n_library;i++)
        if(strcmp(g.library[i].name, name)==0) return &g.library[i];
    return NULL;
}

const int *chord_frets(const char *name){
    const Chord *c = chord_find(name);
    return c ? c->frets : NULL;
}
