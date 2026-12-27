/* The questions about the game's settings in a new game, Build 152 by @simplysanatori. They come right after
 * the character is confirmed. new_game.py draws the pages and puts them in water/new_game. Each part of such
 * a file is an address, a size and what goes there.
 *
 * All pages go into picture memory that the character creator leaves free, so a page only needs its map.
 * On the Message Speed page, the description appears as fast as the game's messages do at that speed. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
#define B(p,i) (*(volatile u8*)((u32)(p)+(i)))
#define H(p,i) (*(volatile u16*)((u32)(p)+(i)))
#define W(p,i) (*(volatile u32*)((u32)(p)+(i)))
#define FN(n,...) ((u32(*)(__VA_ARGS__))(n))
#define PRESSED(keys) FN(0x02012454,u32,u32)(0x02114e30,keys)
#define SOUND() FN(0x0205eab0,u32,u32,u32)(0x02108760,1,0)
#define USED __attribute__((used))

enum {PAGES=4,MAP=0x600,ROW=72,PALETTE=512};
enum {MAIN=0x06000000,SUB=0x06200000,SCREEN=0x04000000,SCREEN2=0x04001000};
/* The maps of all pages, the rows of the list, and the creator's own colours while the pages are open */
enum {STORE=SUB+0x18c00,STORED_LETTERS=STORE+16*MAP,STORED_COLOURS=STORED_LETTERS+32*ROW};
/* The two lines of the description. Everything is left of the edge, so there it can hide nothing. */
enum {TALK=2,LINE1=84,LINE2=97,LEFT=16,EDGE=238,ALL=999};
enum {STATE=0xc58,STEP=0xc59,OWN_STEP=0x10,WINGS=10};    /* Of the creator */

static const u8 choices[PAGES]={5,5,3,3},first[PAGES]={0,5,10,13};
static struct {u32 screen,screen2;u16 back,letters,shown;u8 page,flip,at[PAGES];} now;

static void copy(u32 from,u32 to,u32 size){
    for(u32 i=0;i<size;i+=4)W(to,i)=W(from,i);
}
/* Two windows without a picture cover the rest of each line. */
static void uncover(void){
    int x=LEFT+now.shown,x2=x-(EDGE-LEFT);
    H(SCREEN2,0x40)=(x<EDGE?x:EDGE)<<8|(EDGE+1);
    H(SCREEN2,0x42)=(x2<LEFT?LEFT:x2<EDGE?x2:EDGE)<<8|(EDGE+1);
}
static void show(void){
    u32 page=now.page,flip=now.flip^=1;
    copy(STORE+(first[page]+now.at[page])*MAP,SUB+0x6000+flip*0x800,MAP);
    for(u32 row=0;row<PAGES;row++)for(u32 i=0;i<ROW;i+=2)
        H(MAIN+0xd800+flip*0x800+(6+2*row+i/(ROW/2))*64+26,i%(ROW/2))=
            H(STORED_LETTERS+((first[row]+now.at[row])*2+(row==page))*ROW,i);
    H(SCREEN,0xc)=1<<2|(27+flip)<<8;
    H(SCREEN2,8)=2|(page==PAGES-1?4:2)<<2|(12+flip)<<8;
    now.shown=page==TALK?0:ALL;
    uncover();
}
USED void start(u8 *creator){
    u32 size,data=FN(0x0207569c,const char*,const char*,u32*)
        (FN(0x0200fb10,u32)(FN(0x0200f398,void)())==2?"water/new_game/fr.gp2":"water/new_game/en.gp2","pages.pac",&size);
    if(!data){FN(0x021855dc,u8*,u32)(creator,WINGS);return;}
    now.screen=W(SCREEN,0),now.back=H(SCREEN,0xa),now.letters=H(SCREEN,0xc);
    copy(0x05000000,STORED_COLOURS,PALETTE);
    for(u32 to;(to=W(data,0));data+=size+8){
        size=W(data,4);
        copy(data+8,to,size);
    }
    for(u32 i=0;i<PAGES;i++)now.at[i]=i==PAGES-1;    /* Rebalanced, the others stay as they are */
    now.page=0;
    show();
    H(SCREEN,0xa)=3|1<<2|26<<8;
    /* No small pictures, none of the creator's letters, and only one layer on the lower screen. The game
     * keeps writing to the layers it uses, so the letters are on the one it doesn't. */
    W(SCREEN,0)&=~0x1800;
    W(SCREEN2,0)=(W(SCREEN2,0)&~0x1e00)|0x6000;
    W(SCREEN2,0x44)=(LINE1<<8|LINE2)|(LINE2<<8|(LINE2+13))<<16;
    W(SCREEN2,0x48)=0x3f<<16;
    B(creator,STEP)=OWN_STEP;
}
static void finish(u8 *creator){
    extern u8 choice[];
    for(u32 i=0;i<PAGES;i++)choice[i]=now.at[i];
    choice[PAGES-1]=(1|3<<2|0<<4)>>now.at[PAGES-1]*2&3;    /* The way modifiers147.c keeps it */
    copy(STORED_COLOURS,0x05000000,PALETTE);
    H(SCREEN,0xa)=now.back,H(SCREEN,0xc)=now.letters;
    W(SCREEN,0)=now.screen;
    W(SCREEN2,0)&=~0x6000;
    FN(0x021855dc,u8*,u32)(creator,WINGS);
}
USED void step(u8 *creator){
    u32 page=now.page,value=now.at[page],to=page;
    if(now.shown<ALL){now.shown+=value?value==1?30:ALL:10;uncover();}
    if(B(0x02114e54,0x55)){
        int x,y;
        FN(0x02012a94,u32,int*,int*)(0x02114e54,&x,&y);
        if(y>=54&&y<82){
            int wide=choices[page]==5?42:70;
            for(u32 n=0;n<choices[page];n++)if(x>=23+wide*(int)n&&x<23+wide*(int)(n+1))value=n;
        }else if(y>=166&&y<188)to+=x>=140&&x<198?1:x>=198&&x<240&&page?-1:0;
        else if(y>=6&&y<26&&x>=184&&(u32)(x-184)>>4<page)to=(x-184)>>4;
    }else if(PRESSED(0x401))to++;
    else if(PRESSED(2))to-=page!=0;
    else if(PRESSED(0x20))value-=value!=0;
    else if(PRESSED(0x10))value+=value+1<choices[page];
    if(to==page&&value==now.at[page])return;
    SOUND();
    now.at[page]=value;
    if(to==PAGES){finish(creator);return;}
    now.page=to;
    show();
}
USED __attribute__((section(".start"))) const u32 api[]={(u32)start,(u32)step};
