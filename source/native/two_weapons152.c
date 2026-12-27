/* Two knives or two fans, Build 152 by @simplysanatori. The second one goes in the shield's place. With the
 * Rebalanced difficulty it hits too, for about half, and its own Attack counts for that hit only.
 *
 * The game already saves, loads and shows a weapon in that place. What's new: the Shield tab of the Equip
 * screen also lists the second weapons, and one goes back in the bag when the main weapon doesn't match. */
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
#define BATTLE __attribute__((used,section(".battle")))
#define SCREEN __attribute__((used,section(".screen")))

extern u8 rebalanced[],refresh[],damage[];    /* Of the other parts of Build 152 */
/* Hidden from the compiler, which would call these directly and never leave the short form of instructions */
static inline u32 far(const void *p){__asm__("":"+l"(p));return (u32)p;}
/* Someone's data: their weapon, the shield's place, and those two items */
enum {KNIVES=19050,FANS=20100,SHIELDS_START=20992,WEAPON=0x294,SHIELD=0x2b4,ID=0x18};
/* The Equip screen: which tab, its page, how many pages each tab has, and the 16 places of the list */
enum {TAB=0x3dbc,PAGE=0x3dbd,PAGES=0x3df4,LIST=0x2e70,SHIELDS=1};

#define knife(id) ((u32)(id)-KNIVES<22)
#define fan(id) ((u32)(id)-FANS<25)
#define small(id) (knife(id)||fan(id))
#define same(a,b) ((knife(a)&&knife(b))||(fan(a)&&fan(b)))
#define weapon(id) ((u32)(id)-KNIVES<SHIELDS_START-KNIVES)
RESIDENT static u32 on(void){return FN(far(rebalanced),void)();}
RESIDENT static u32 game(void){return FN(0x200f398,void)();}
RESIDENT static u32 actor(u32 id){return FN(0x200fe78,u32,u32)(game(),id);}
RESIDENT static u32 bag(void){return FN(0x2010838,u32)(game())+0x1d4;}
RESIDENT static u32 both(u32 p){u32 a=H(p,WEAPON+ID),b=H(p,SHIELD+ID);return same(a,b);}
static inline u32 divide(u32 a,u32 b){
    register u32 r0 __asm__("r0")=a,r1 __asm__("r1")=b;
    __asm__ volatile("swi #9":"+r"(r0),"+r"(r1)::"r3","cc");
    return r0;
}

/* Who attacks twice: the game only had the Falcon blade here. */
BATTLE u32 twice(u32 p){return (s16)H(p,WEAPON+ID)>0&&(W(p,0x2f4)&4||(both(p)&&on()));}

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
BATTLE void second(u32 ctx,u32 f,u32 a,u32 hits,u32 index){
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
RESIDENT void tidy(u32 p){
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

/* The list of the Shield tab: all shields, then the weapons. Returns 0 to leave it to the game. */
SCREEN u32 grid(u32 s){
    mixed[0]=0;
    if(B(s,TAB)!=SHIELDS||B(0x27c6d02,0))return 0;    /* Another tab, or Transmog */
    u32 who=actor(W(FN(0x21a193c,u32)(W(FN(0x218b5b0,void)(),0x3708)),0x4fc)),items=bag();
    u32 main=who&&W(who,0x150)?H(W(who,0x150),WEAPON+ID):0,mix=small(main)&&on(),total=0;
    for(u32 write=0;write<2;write++){
        u32 n=0,from=(u32)B(s,PAGE)*16;
        if(write){
            u32 pages=total?(total+15)>>4:1;
            B(s,PAGES+SHIELDS)=pages;
            if(B(s,PAGE)>=pages)B(s,PAGE)=0,from=0;
            if(!mix)return 0;
            for(u32 i=0;i<16;i++)H(s,LIST+28*i)=0xffff,B(s,LIST+28*i+2)=0;
        }
        for(u32 kind=SHIELDS;(int)kind>=(mix?0:SHIELDS);kind--){
            const u16 *ids=(u16*)FN(0x207c608,u32,u32)(items,kind);
            const s8 *counts=(s8*)FN(0x207c61c,u32,u32)(items,kind);
            for(u32 i=0,size=FN(0x207c630,u32,u32)(items,kind);i<size;i++){
                if(counts[i]<=0||(!kind&&!same(ids[i],main)))continue;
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
