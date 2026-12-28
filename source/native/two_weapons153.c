/* Two swords, two knives or two fans, Build 153 by @simplysanatori. The second one goes in the shield's place.
 * With the Rebalanced difficulty it hits too, for about half, and its own Attack counts for that hit only.
 *
 * Who can: Thieves and Gladiators with swords and knives, Minstrels and Luminaries with fans and knives. It
 * can be either of someone's two vocations, and the other one can be what lets them use the weapon.
 *
 * The game already saves, loads and shows a weapon in that place. What's new: the Shield tab of the Equip
 * screen also lists the second weapons and shows a sword in place of the shield, and one goes back in the bag
 * when the main weapon or the vocations don't match. */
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

/* The Shield tab has the Weapon tab's sword on it while there's a weapon in that place. Both are in the video
 * memory already, once in grey and once for the open tab, and the edge of the open tab is part of the tiles
 * next to it. Only the picture inside changes, and the shield is kept here for later. */
#define TILES(n,row) W(0x6000000+32*(n),4*((row)&7))
enum {TOP=4,ROWS=12};
SCREEN static void icon(u32 sword){
    static const u16 parts[6][4]={    /* Shield, top and bottom, then the sword's */
        {0xc2,0xd1,0xc0,0xcf},{0xc3,0xd2,0xc1,0xd0},{0x106,0x124,0x102,0x120},{0x107,0x125,0x103,0x121},
        {0x104,0x122,0xc0,0xcf},{0x109,0x127,0xc1,0xd0}};
    __attribute__((section(".screen.data"))) static u32 shield[4][ROWS]={{0}};
    u32 now=!((TILES(0xd1,3)^TILES(0xcf,3))>>12);
    if(now==sword||(now&&!shield[0][0]))return;
    for(u32 i=0;i<6;i++){
        u32 mask=i&1?0xfffffff:~0xfffu;
        for(u32 n=0;n<ROWS;n++){
            u32 low=(n+TOP)>>3,to=(u32)&TILES(parts[i][low],n+TOP),*kept=&shield[i&3][n];
            if(sword&&i<4)*kept=W(to,0)&mask;
            W(to,0)=(W(to,0)&~mask)|(sword?TILES(parts[i][2+low],n+TOP)&mask:*kept);
        }
    }
}

/* The list of the Shield tab: all shields, then the weapons. Returns 0 to leave it to the game. */
SCREEN u32 grid(u32 s){
    mixed[0]=0;
    u32 who=actor(W(FN(0x21a193c,u32)(W(FN(0x218b5b0,void)(),0x3708)),0x4fc)),items=bag();
    icon(who&&W(who,0x150)&&weapon(H(W(who,0x150),SHIELD+ID)));
    if(B(s,TAB)!=SHIELDS||B(0x27c6d02,0))return 0;    /* Another tab, or Transmog */
    u32 main=who&&W(who,0x150)?pair(W(who,0x150)):0,mix=main&&on(),total=0;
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
