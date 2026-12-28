/* Two swords, two knives or two fans, Build 153 by @simplysanatori. The second one goes in the shield's place.
 * With the Rebalanced difficulty it hits too, for about half, and its own Attack counts for that hit only.
 *
 * Who can: Thieves and Gladiators with swords and knives, Minstrels and Luminaries with fans and knives. It
 * can be either of someone's two vocations, and the other one can be what lets them use the weapon.
 *
 * The game already saves, loads and shows a weapon in that place. What's new: the Shield tab of the Equip
 * screen also lists the second weapons, the first two icons of the Equip and Attributes screens show the kind of
 * weapon in those places, and one goes back in the bag when the main weapon or the vocations don't match. */
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef signed short s16;
typedef unsigned int u32;
#define B(p,i) (*(u8*)((u32)(p)+(i)))
#define H(p,i) (*(u16*)((u32)(p)+(i)))
#define W(p,i) (*(u32*)((u32)(p)+(i)))
#define FN(n,...) ((u32(*)(__VA_ARGS__))(n))
#define RESIDENT __attribute__((noinline,used,section(".resident")))
#define OTHER __attribute__((noinline,used,section(".other")))      /* Behind the small steps */
#define SCREEN __attribute__((used,section(".screen")))
#define STATUS __attribute__((used,section(".status")))    /* The Attributes screen's overlay */
#define HERE __attribute__((section(".status.tables")))

extern u8 rebalanced[],refresh[],damage[];    /* Of the other parts of Build 153 */
/* Hidden from the compiler, which would call these directly and never leave the short form of instructions */
static inline u32 far(const void *p){__asm__("":"+l"(p));return (u32)p;}
/* Someone's data: their weapon, the shield's place, and those two items */
enum {THIEF=5,MINSTREL=6,GLADIATOR=7,LUMINARY=11};
enum {KNIVES=19050,SWORDS=20000,FANS=20100,SHIELDS_START=20992,WEAPON=0x294,SHIELD=0x2b4,ID=0x18};
/* The Equip screen: which tab, its page, how many pages each tab has, and the 16 places of the list */
enum {TAB=0x3dbc,PAGE=0x3dbd,PAGES=0x3df4,LIST=0x2e70,SHIELDS=1};

#define ACTORS (1<<MINSTREL|1<<LUMINARY)
#define FIGHTERS (1<<THIEF|1<<GLADIATOR)
#define weapon(id) ((u32)(id)-KNIVES<SHIELDS_START-KNIVES)
RESIDENT static u32 on(void){return FN(far(rebalanced),void)();}
RESIDENT static u32 game(void){return FN(0x200f398,void)();}
RESIDENT static u32 actor(u32 id){return FN(0x200fe78,u32,u32)(game(),id);}
RESIDENT static u32 bag(void){return FN(0x2010838,u32)(game())+0x1d4;}
/* What a weapon is here, as the vocations that can use two of them, and 0 for all others */
RESIDENT static u32 kind(u32 id){
    return id-KNIVES<22?FIGHTERS|ACTORS:id-SWORDS<30?FIGHTERS:id-FANS<25?ACTORS:0;
}
/* The number of the picture for their main weapon or the shield's place: 0 for a sword, 12 for a shield */
enum {SHIELD_ART=12};
OTHER static u32 look(u32 p,u32 place){
    u32 item=p+(place?SHIELD:WEAPON);
    return p&&weapon(H(item,ID))?W(item,8)>>4&15:place?SHIELD_ART:0;
}
RESIDENT static u32 pair(u32 p){    /* The kind of their main weapon, if they can use two */
    u32 first=W(p,0x950),second=B(p,0x193)-0xd0;
    u32 own=(first<13?1<<first:0)|(second<13?1<<second:0),main=kind(H(p,WEAPON+ID));
    return main&own?main:0;
}
RESIDENT static u32 both(u32 p){u32 main=pair(p);return main&&main==kind(H(p,SHIELD+ID));}
static inline u32 divide(u32 a,u32 b){
    register u32 r0 __asm__("r0")=a,r1 __asm__("r1")=b;
    __asm__ volatile("swi #9":"+r"(r0),"+r"(r1)::"r3","cc");
    return r0;
}

/* Who attacks twice: the game only had the Falcon blade here. */
OTHER u32 twice(u32 p){return (s16)H(p,WEAPON+ID)>0&&(W(p,0x2f4)&4||(both(p)&&on()));}

/* On the field and in battle a shield's model gets half the memory of a weapon's, so the second weapon's model
 * goes here instead, one place for each of the six. `made` starts at 0 whenever the game starts. */
enum {MODEL=0xaac,HEAP=0x46524d48};
extern u8 models[];
__attribute__((used,section(".resident.data"))) u32 made=0;
RESIDENT void model(u32 memory,u32 p){
    u32 n=H(p,0x568);
    if(n>3)n-=229;
    if(n<6&&weapon(H(p,SHIELD+ID))&&W(memory,0)){
        u32 at=(u32)models+MODEL*n;
        if(made>>n&1&&W(at,0)==HEAP)W(memory,0)=W(memory,8)=at;
        else FN(0x2032500,u32,u32,u32)(memory,at,MODEL),made|=1<<n;
    }
    FN(0x2032698,u32)(memory);
}

/* The game goes through all targets, then through all of them again for the second hit. */
OTHER void second(u32 ctx,u32 f,u32 a,u32 hits,u32 index){
    FN(far(damage),u32,u32,u32,u32)(ctx,f,a,hits);
    u32 n=W(f,0x54),id=H(f,0xd2);
    if(!n||!a||hits<2||index*2<hits||!(W(a,16)>>20&1)||(id>3&&id-233>1))return;
    u32 who=actor(id),target=actor(H(f,0xd0)),p=who?W(who,0x150):0;
    if(!p||!target||!both(p)||W(p,0x2f4)&4||!on())return;
    if(W(target,0x144)&&H(W(target,0x144),10)&4096)return;    /* Metal monsters */
    u32 attack=H(p,0x70),own=attack-(W(W(p,WEAPON),8)&1023)+(W(W(p,SHIELD),8)&1023);
    if(own>attack)own=attack;    /* Never more than half of the main hand's */
    n=divide(n*own,2*attack+!attack);
    W(f,0x54)=n?n:1;
}

/* Someone's stats are worked out again after every change of equipment or vocation. */
OTHER void tidy(u32 p){
    u32 item=H(p,SHIELD+ID),id=H(p,0x568);
    if(weapon(item)&&!both(p)&&(id<4||id-233<2)){
        u32 who=actor(id);
        if(who&&W(who,0x150)==p&&!FN(0x202b7e8,u32)(FN(0x202ae28,void)())){    /* Not with others online */
            FN(0x2083748,u32,u32)(p,SHIELDS);
            FN(0x207c388,u32,u32,u32,u32)(bag(),item,1,0);
        }
    }
    FN(far(refresh),u32)(p);
}

/* 1 while the list has weapons too */
__attribute__((used,section(".screen.data"))) u8 mixed[4]={0};

/* The first two tabs show what's in those places: the kind of weapon, or the shield. Each tab's picture is in
 * the video memory in grey and once more for the open tab, and the edge of an open tab is part of the tiles next
 * to it. Only the picture inside changes, ten pixels wide and twelve high. The game's own sword and shield are
 * read from there the first time and the others are `art`, two bits a pixel. */
extern const u32 art[][12];
#define TILE(n,row) W(0x6000000+32*(n),4*((row)&7))
enum {TOP=4,ROWS=12};
SCREEN static void icon(u32 tab,u32 kind){
    static const u16 parts[2][6][2]={    /* Left and right half: grey, open, grey next to an open tab */
        {{0xc0,0xcf},{0xc1,0xd0},{0x102,0x120},{0x103,0x121},{0xc0,0xcf},{0x105,0x123}},
        {{0xc2,0xd1},{0xc3,0xd2},{0x106,0x124},{0x107,0x125},{0x104,0x122},{0x109,0x127}}};
    __attribute__((section(".screen.data"))) static u32 own[2][ROWS]={{0}},last[2]={99,99},seen[2]={0};
    u32 *middle=&TILE(parts[tab][0][1],8);    /* In every picture this row is different from the game's own */
    if(last[tab]==kind&&seen[tab]==*middle)return;
    if(!own[1][ROWS-1])for(u32 i=0;i<4;i++)for(u32 n=0;n<ROWS;n++)for(u32 x=i&1?4:0;x<(i&1?10:4);x++){
        u32 c=TILE(parts[i>>1][i&1][(n+TOP)>>3],n+TOP)>>(4*(x+4&7))&15;
        if(c>5&&c<9)own[i>>1][n]|=(c-5)<<2*x;
    }
    const u32 *rows=!kind?own[0]:kind==SHIELD_ART?own[1]:art[kind-1];
    for(u32 i=0;i<6;i++)for(u32 n=0;n<ROWS;n++){
        u32 *to=&TILE(parts[tab][i][(n+TOP)>>3],n+TOP),row=*to;
        for(u32 x=i&1?4:0;x<(i&1?10:4);x++){
            u32 c=rows[n]>>2*x&3,at=4*(x+4&7);
            row=(row&~(15<<at))|(i>>1==1?c+10:c?c+5:1)<<at;
        }
        *to=row;
    }
    last[tab]=kind,seen[tab]=*middle;
}
SCREEN static u32 shown(void){return actor(W(FN(0x21a193c,u32)(W(FN(0x218b5b0,void)(),0x3708)),0x4fc));}
/* Each time the screen sends its changes to the video memory: someone else, or something else equipped */
SCREEN void tabs(void){
    u32 who=shown(),p=who?W(who,0x150):0;
    icon(0,look(p,0)),icon(1,look(p,1));
}

/* The same two pictures next to the names on the Attributes screen, each time it shows someone. The Equip screen's
 * code isn't there then, so nothing here may go through it, also not the jumps the linker adds to far calls. */
extern const u32 status_art[][12];
STATUS void names(void){
    HERE static const u8 parts[2][2][2]={{{0x33,0x42},{0x34,0x43}},{{0x57,0x62},{0x58,0x63}}};    /* Left and right half */
    HERE static const u8 light[4]={7,8,10,14};    /* The background and the three greys of the game's own sword */
    __attribute__((section(".status.data"))) static u32 own[2][2][ROWS]={{{0}}},have=0;
    FN(0x215ef14,void)();
    u32 who=FN(0x200ff2c,u32,u32)(FN(0x200f398,void)(),W(0x21707e8,0x1c)),p=who?W(who,0x150):0;
    for(u32 all=have;all<2;all++)for(u32 i=0;i<4;i++)for(u32 n=0;n<ROWS;n++){
        u32 place=i>>1,right=i&1,at=n+(place?0:TOP),inside=right?0xfffff:0xfffff000,kind=FN(far(look),u32,u32)(p,place),row=0;
        u32 *to=&W(0x6008000+32*parts[place][right][at>>3],4*(at&7));
        if(!all){own[place][right][n]=*to&inside;continue;}
        if(!kind||kind==SHIELD_ART)row=own[!!kind][right][n];
        else for(u32 x=0;x<5;x++)row|=light[status_art[kind-1][n]>>2*(x+5*right)&3]<<4*(x+3-3*right);
        *to=(*to&~inside)|row;
    }
    have=1;
}

/* The list of the Shield tab: all shields, then the weapons. Returns 0 to leave it to the game. */
SCREEN u32 grid(u32 s){
    mixed[0]=0;
    u32 who=shown(),p=who?W(who,0x150):0,items=bag();
    if(B(s,TAB)!=SHIELDS||B(0x27c6d02,0))return 0;    /* Another tab, or Transmog */
    u32 main=p?pair(p):0,mix=main&&on(),total=0;
    for(u32 write=0;write<2;write++){
        u32 n=0,from=(u32)B(s,PAGE)*16;
        if(write){
            u32 pages=total?(total+15)>>4:1;
            B(s,PAGES+SHIELDS)=pages;
            if(B(s,PAGE)>=pages)B(s,PAGE)=0,from=0;
            if(!mix)return 0;
            for(u32 i=0;i<16;i++)H(s,LIST+28*i)=0xffff,B(s,LIST+28*i+2)=0;
        }
        for(u32 tab=SHIELDS;(int)tab>=(mix?0:SHIELDS);tab--){
            const u16 *ids=(u16*)FN(0x207c608,u32,u32)(items,tab);
            const s8 *counts=(s8*)FN(0x207c61c,u32,u32)(items,tab);
            for(u32 i=0,size=FN(0x207c630,u32,u32)(items,tab);i<size;i++){
                if(counts[i]<=0||(!tab&&kind(ids[i])!=main))continue;
                if(write&&n-from<16){
                    u32 to=s+LIST+28*(n-from);
                    H(to,0)=ids[i],B(to,2)=counts[i];
                }
                n++;
            }
        }
        total=n;
    }
    for(u32 i=0;i<16;i++)B(s,LIST+28*i+3)=H(s,LIST+28*i)==H(s,LIST+28*i+ID);
    return mixed[0]=1;
}
/* The game picks the place from the kind of item, so a weapon passes for a shield on that tab. */
SCREEN void equip(u32 p,u32 item,u32 other,u32 s){
    u32 side=B(s,TAB)==SHIELDS&&!(W(item,8)&15);
    W(item,8)|=side;
    FN(0x208359c,u32,u32,u32)(p,item,other);
    W(item,8)&=~side;
    if(side)W(p,SHIELD+8)&=~15u;
}
