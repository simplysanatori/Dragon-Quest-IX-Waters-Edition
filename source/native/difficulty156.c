/* Build 158: the four difficulties, by @simplysanatori. See difficulties.py for their tables and for the places
 * that ask which one it is.
 *
 * Water's is the mod as it was. The other three have their own levels, skill bonuses, spell lists, moves and enemies
 * in water/o, water/r and water/p, and the game opens those instead. What Water's changed in the code itself asks the
 * same byte in the Modifiers menu, so a switch works right away. Nobody loses a spell or a second vocation: spells are
 * worked out from the levels again, and Rebalanced only hides the second vocation. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
#define B(p,i) (*(u8*)((u32)(p)+(i)))
#define H(p,i) (*(u16*)((u32)(p)+(i)))
#define W(p,i) (*(u32*)((u32)(p)+(i)))
#define FN(n,...) ((u32(*)(__VA_ARGS__))(n))
#define USED __attribute__((used))

/* The byte in the save. 0 to 3 are all Water's, because saves from before have 0, 1 or 2 there. */
enum {ORIGINAL=4,REBALANCED,PLUS};
enum {GROWTH=0x27bc000,TREES=0x20ee758,WEAPONS=0x20dd1e8,WATERS_SPELLS=0x27c1000};
enum {PARTY=0x23dbf00,COUNT=6,STORED=0x2c8c,NATIVE=0xf7c,FIELD=0x21b6c2c};    /* Everyone's ID in order, and how many */
enum {FIRST=0x950,SECOND=0x193,BEEN=0x954,LEVELS=0x16c,SPELLS=0x910,ID=0x568,WEAPON=0x294};
enum {VISIBLE=0xd0,HIDDEN=0xb0,SAVED=0x79d0,SAVED_HIDDEN=0x79b0};    /* The second vocation is one of these plus its number */

/* memory.bin: weapon trees, which weapons each vocation can use, every spell that comes with a level in any
 * difficulty, then vocation, spell and level up to a 0, and the numbers of the field's moves that aren't the same everywhere */
typedef struct {u8 trees[68]; u16 weapons[12]; u8 taught[12],spells[128*3]; struct {u16 move,word; u32 value;} moves[];} Memory;
extern Memory memory;
extern u8 opened[];         /* The game's own way to open a file */
extern const char texts[];  /* For the menu, see difficulties.py */
/* Whose tables are in memory, whose stats everyone has, and if both have to be looked at again */
static u8 applied,everyone,stale,again;
static u32 joined,arrived;  /* Whose gear has to be looked at, and who was just read from a save or from Patty's list */

static inline u32 far(const void *p){__asm__("":"+l"(p));return (u32)p;}
static u32 game(void){return FN(0x200f398,void)();}
static u32 actor(u32 id){return FN(0x200fe78,u32,u32)(game(),id);}
static u32 online(void){return FN(0x202b7e8,u32)(FN(0x202ae28,void)());}
static u32 which(void){u32 mode=*(volatile u8*)0x27cffc7;return mode-ORIGINAL<3?mode:0;}
static const char *starts(const char *s,const char *with){
    while(*with)if(*s++!=*with++)return 0;
    return s;
}
/* water/w/ and a name, with the letter of the difficulty */
static char *place(char *to,const char *name){
    static const char folder[]="water/w/";
    for(u32 i=0;i<8;i++)to[i]=folder[i];
    u32 mode=which();
    if(mode)to[6]="orp"[mode-ORIGINAL];
    for(u32 i=8;(to[i++]=*name++););
    return to;
}
static void copy(u32 to,const void *from,u32 size){while(size--)B(to,size)=B(from,size);}
/* What the difficulty changes in memory */
static void settle(void){
    char path[24];
    u32 mode=which();
    if(applied==mode)return;
    applied=mode;
    stale=1;
    FN(0x20750a8,const char*,u32,u32*)(place(path,"growth.bin"),GROWTH,0);
    if(!FN(0x20750a8,const char*,void*,u32*)(place(path,"memory.bin"),&memory,0))return;
    copy(TREES,memory.trees,65);
    copy(WEAPONS,memory.weapons,sizeof memory.weapons);
    u32 table=FN(0x20797ec,u32)(game());
    for(u32 i=0;memory.moves[i].move;i++){
        u32 move=FN(0x2079e3c,u32,u32)(table,memory.moves[i].move);
        if(move)W(move,4*memory.moves[i].word)=memory.moves[i].value;
    }
}
/* Every file goes through here. The tables, and the names of what skill points give, have a copy for each difficulty
 * except Water's. */
USED u32 open(u32 file,const char *path,u32 nothing){
    static const char names[]="level\0skillt\0spellt\0mon_b\0mon_mo\0mons_info2\0actdt\0sklname\0str_gskl\0sta_skl\0";
    char own[32];
    const char *from=path+(*path=='/'),*name=0;
    if(!nothing&&which()&&!(name=starts(from,"data/prm/")))name=starts(from,"data/bin/menu/");
    if(name)for(const char *s=names;*s;s++){
        if(starts(name,s)){path=place(own,name);break;}
        while(*s)s++;
    }
    return FN(far(opened),u32,const char*,u32)(file,path,nothing);
}
static u32 job(u32 v){return v-1<12;}
static void learn(u32 p,const u8 *list,u32 all){
    u32 first=W(p,FIRST),second=B(p,SECOND)-VISIBLE;
    for(const u8 *s=list;*s;s+=3){
        u32 level=H(p,LEVELS+2**s);
        if(s[2]<=level&&(*s==first||*s==second||(all&&(level>1||H(p,BEEN)>>*s&1))))B(p,SPELLS+(s[1]>>3))|=1<<(s[1]&7);
    }
}
static u32 data(void){return FN(0x2010838,u32)(game());}
/* What their vocations can't use any more goes in the bag, or stays on while the bag is full of it: 99 is all the game
 * keeps. two_weapons156.c looks after a second weapon or shield. */
static void drop(u32 id,u32 p){
    u32 bag=data()+0x1d4;
    for(u32 i=0,slots=0xa6571098;i<8;i++,slots>>=4){    /* Weapon, shield and the rest, in the game's order */
        u32 at=p+0x194+32*(slots&15),kind=B(at,8)&15;
        int item=(short)H(at,0x18),has;
        if(item<0||(i<2?kind!=i:kind<2)||!(FN(0x20dd4d4,u32,u32)(id,at)&3)||online())continue;
        has=FN(0x207cab4,u32,int,u32)(bag,item,i);
        if(has>=0&&B(W(bag,0xbf0+4*i),has)>98)continue;
        FN(0x2083748,u32,u32)(p,i);
        FN(0x207c388,u32,int,u32,u32)(bag,item,1,i);
    }
}
/* Someone's stats are worked out again: a second vocation that Rebalanced hides, and the spells they know. Like in the
 * original game, spells stay with their vocation. Only Water's lets someone keep them. */
USED void person(u32 p){
    if(H(p,ID)<4||H(p,ID)-233u<2){
        u32 mode=which(),v=B(p,SECOND);
        if(job(v-(mode==REBALANCED?VISIBLE:HIDDEN)))B(p,SECOND)=v=v^VISIBLE^HIDDEN;
        if(v-VISIBLE==W(p,FIRST))B(p,SECOND)=0;
        settle();
        if(p==joined)joined=0,drop(H(p,ID),p);
        if(applied&&(mode||again)){
            for(u32 i=0;i<9;i++)B(p,SPELLS+i)&=~memory.taught[i];
            learn(p,memory.spells,0);
        }else if(again){
            for(u32 i=0;i<9;i++)B(p,SPELLS+i)&=~memory.taught[i];
            learn(p,(u8*)WATERS_SPELLS,1);
        }
        if(mode)return;
    }
    FN(0x27c1400,u32)(p);
}
/* The game is about to read someone's gear from its file, and after that it makes their look and their stats. The
 * difficulty may have changed while they were at Patty's, so what they can't use goes in the bag here. The game then makes
 * its list again, with its plain clothes for someone without a torso. Without those they have no look at all, and a
 * battle waits forever for someone like that to cast a spell. */
USED void dress(u32 p,u32 list,u32 file,u32 size){
    FN(0x2083518,u32)(p);                                             /* What was there before */
    if(p!=arrived)return;
    arrived=0;
    FN(0x20def04,u32,u32,u32,u32,u32)(p+0x194,file,size,list,11);
    joined=p;
    person(p);
    FN(0x2083518,u32)(p);
    FN(0x2072b0c,u32,u32,u32)(H(p,ID),list+0x18,list);
}
/* How many members are too many. Rebalanced has the party size of the original game. */
static u32 others(void){
    u32 n=B(PARTY,COUNT);
    return which()==REBALANCED&&!online()&&n-5<2?n-4:0;
}
/* Patty's list and the save have room for 13, with everyone in the first four places. */
static u32 room(void){return B(data(),STORED)+B(data(),NATIVE)+others()<14;}
/* What the Modifiers menu says about the choice while it would send someone away */
USED const char *notice(void){
    if(!others())return 0;
    const char *s=texts;
    for(u32 i=(FN(0x200fb10,u32)(game())==2)*2+!room();i--;)while(*s++);
    return s;
}
/* Closed with B: nobody is sent away without Confirm, so the difficulty stays what it was */
USED void stay(void){if(others())B(0x27cffc7,0)=everyone;}
/* The members in the last places go to Patty in Stornway, the way the game itself does it when a multiplayer game
 * starts. What they carry goes in the bag, like when Patty asks them to leave. */
static void leave(void){
    u32 gone=0;
    while(others()&&W(FIELD,0)==0xe92d4018){    /* Only the field has that code */
        u32 last=PARTY+B(PARTY,COUNT)-1;
        if(B(last,0)==FN(0x20100b8,u32)(game()))last--;
        u32 id=B(last,0);
        FN(0x21b6bb8,u32)(id);
        if((int)FN(FIELD,u32,u32)(id,0)<0)break;
        gone=1;
    }
    if(gone){    /* What the game does after it, and the cards on the top screen are drawn again */
        u32 leader=FN(0x200fddc,u32)(game()),cards=W(W(W(0x200f3a0,0),0),0x36d0);
        if(leader)FN(0x20397dc,u32,u32)(leader,1);
        if(cards)B(cards,0x55e)=15;
    }
}
/* The Modifiers menu closes, a new game starts, or a save has been read */
USED void changed(void){
    if(others()&&!room())B(0x27cffc7,0)=everyone;
    u32 mode=which();
    settle();
    if(everyone==mode&&!stale)return;
    everyone=mode;
    FN(0x201134c,u32)(game());    /* Skills */
    again=1;
    for(u32 i=0;i<6;i++){
        u32 id=i<4?i:229+i,who=actor(id),p=who?W(who,0x150):0;
        if(!p)continue;
        FN(0x2082fd4,u32,u32)(p,0);    /* From the table of their vocation */
        drop(id,p);                    /* Only now a second vocation is hidden or back */
        for(u32 n=0;n<4;n+=2)if(H(p,0x1c+n)>H(p,0x6c+n))H(p,0x1c+n)=H(p,0x6c+n);
    }
    again=stale=0;
    leave();
}
/* A save is about to be read. Its members come before the choices, and need the right tables already. */
USED void early(u32 data){
    u32 bank=data-0x88;
    B(0x27cffc7,0)=W(bank,0x7000)==0x57395144&&W(bank,0x7004)==0x31565336?B(bank,0x74b8+7):0;
}
/* The save has two bytes for the second vocation. */
USED void save(u32 p,u32 out){
    if(!p){H(out,0x56)=0;return;}
    u32 v=B(p,SECOND),hidden=job(v-HIDDEN);
    if(hidden)v+=VISIBLE-HIDDEN;
    H(out,0x56)=job(v-VISIBLE)&&v-VISIBLE!=W(p,FIRST)?v-VISIBLE+(hidden?SAVED_HIDDEN:SAVED):0;
}
USED void load(u32 p,u32 in){
    if(!p)return;
    arrived=p;
    u32 v=H(in,0x56),hidden=job(v-SAVED_HIDDEN);
    v-=hidden?SAVED_HIDDEN:SAVED;
    B(p,SECOND)=job(v)&&job(W(p,FIRST))&&v!=W(p,FIRST)?v+(hidden?HIDDEN:VISIBLE):0;
}
/* Another main vocation: when it was the second one, the two trade places, also while it's hidden. */
USED void vocation(u32 p,u32 v){
    if(p&&job(v)&&job(W(p,FIRST))){
        u32 second=B(p,SECOND);
        if(second==VISIBLE+v||second==HIDDEN+v)B(p,SECOND)=second-v+W(p,FIRST);
    }
    FN(0x2083cb0,u32,u32)(p,v);
}

USED __attribute__((section(".start"))) static const u32 header[]={
    (u32)open,(u32)person,(u32)changed,(u32)save,(u32)load,(u32)vocation,(u32)early,(u32)notice,(u32)stay,
    (u32)dress};
