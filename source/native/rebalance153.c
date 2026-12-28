/* Build 153: what the Rebalanced difficulty does. Everything here asks the Modifiers menu for the choice
 * when it's needed, so switching works right away and the other two difficulties stay as they were.
 *
 * Bosses with four to six members have more HP and a bit more Defence, but the Attack and spells of the
 * original. They sometimes act once more in a round, more often with a bigger party and with every member
 * who has a second vocation. The Minstrel learns six buff
 * spells, their buffs for one ally reach a second one, and higher Attack also helps spells and skills
 * with their own damage. Paladins protect a bit more, and Persecutter uses the Thief's own stats. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef signed short s16;
typedef unsigned int u32;
#define B(p,i) (*(u8*)((u32)(p)+(i)))
#define H(p,i) (*(u16*)((u32)(p)+(i)))
#define W(p,i) (*(u32*)((u32)(p)+(i)))
#define FN(n,...) ((u32(*)(__VA_ARGS__))(n))
#define USED __attribute__((used))

extern u8 is_rebalanced[];    /* In the Modifiers menu */
/* Hidden from the compiler, which would call these directly and never leave the short form of instructions */
static inline u32 far(const void *p){__asm__("":"+l"(p));return (u32)p;}
#define rebalanced() FN(far(is_rebalanced),void)()
enum {THIEF=5,MINSTREL=6,PERSECUTTER=80};

/* The DS has its own function to divide. */
__attribute__((naked,used)) void __aeabi_uidiv(void){__asm__("swi #9\n bx lr");}
__attribute__((naked,used)) void __aeabi_idiv(void){__asm__("swi #9\n bx lr");}
static u32 game(void){return FN(0x200f398,void)();}
static u32 random(u32 n){return FN(0x2032380,u32)(n);}
static u32 min(u32 a,u32 b){return a<b?a:b;}
static u32 member(u32 id){return id<4||id-233<2;}
static u32 enemy(u32 id){return id-192<8;}
static u32 actor(u32 id){return FN(0x200fe78,u32,u32)(game(),id);}
static u32 live(u32 a){return a&&!W(a,0x1c4)?W(a,0x150):0;}
static u32 second(u32 p){return B(p,0x193)-0xd0;}
/* As one of the two vocations */
__attribute__((noinline)) static u32 has(u32 p,u32 vocation){return p&&(W(p,0x950)==vocation||second(p)==vocation);}
static u32 kind(u32 a){return W(a,24)>>5&127;}

/* Bosses: HP, MP, Attack, Defence and Agility in 1/400, for four, five and six members. MP and Agility
 * grow like in the table of Build 85, and so does everything of the other monsters. Only the strongest
 * ones in the grottoes get more HP, they'd be over too soon. */
USED const u16 *rates(const u16 *table,u32 row,const u8 *stats){
    static const u16 hp[3]={860,1120,1400},defence[3]={415,450,500};
    static u16 own[5]={1};
    const u16 *line=table+row;
    if(!rebalanced())return line;
    for(u32 i=0;i<5;i++)own[i]=line[i];
    if(stats[-5]&16){
        u32 n=row/5-3;
        own[0]=hp[n],own[2]=400,own[3]=defence[n];
    }else{
        u32 at=(H(stats,-0x2c)&1023)-226;    /* The ones of level 77 to 99 from this number on */
        if(at<26&&0x3f4fc3du>>at&1)own[0]=own[0]*7/5;
    }
    return own;
}
/* One more turn, this often in 12 rounds. Members with a second vocation are a lot stronger, so they count:
 * with four from 0 to 4, with five from 4 to 6 and with six from 6 to 9. */
USED u32 turns(u32 count,const u8 *monster){
    if(count>2||!(monster[0x27]&16)||!rebalanced()||!FN(0x23d2000,void)())return count;
    u32 size=FN(0x23d2004,void)(),both=0;    /* 1 is four members */
    for(u32 i=0;i<6;i++){
        u32 p=live(actor(i<4?i:229+i));
        both+=p&&second(p)-1<12;
    }
    return random(12)<(size>1?size*2+both/2:both)?count+1:count;
}
USED u32 protection(void){return rebalanced()?85:92;}

/* Vocation, spell, level: the Minstrel's own, then the ones that are in the game's list already */
static const u8 spells[][4]={
    {MINSTREL,38,6},{MINSTREL,43,14},{MINSTREL,39,28},{MINSTREL,54,34},{MINSTREL,46,40},{MINSTREL,58,45},
    {3,0x47,10},{3,0x19,34},{3,0x44,66},{10,0x42,46},{10,0x45,72},{2,0x46,68},{0}};
enum {OWN=6};
USED const void *spell_list(void){return spells[rebalanced()?0:OWN];}
/* Also for the ones who got past those levels before, or have the Minstrel as their second vocation. This
 * is where the game works out someone's stats again, and where Build 97 does the same for Mages. */
USED void refresh(u32 p){
    if(has(p,MINSTREL)&&member(H(p,0x568))&&rebalanced())
        for(u32 i=0;i<OWN;i++)if(spells[i][2]<=H(p,0x16c+2*MINSTREL))B(p,0x910+(spells[i][1]>>3))|=1<<(spells[i][1]&7);
    FN(0x27c1400,u32)(p);
}

/* The place of a buff in the list of stages */
static u32 stage(u32 state,u32 i){return W(state,0x58)>>i*3&7;}
static u32 buff(u32 a){
    static const u8 kinds[8]={3,4,5,50,42,38,22,23};
    for(u32 i=0;i<8;i++)if(kind(a)==kinds[i]&&(s16)H(a,48)>0)return i;
    return 8;
}
/* Who an action is for: the game has the list, and this can add to it. The Minstrel's buffs for one ally,
 * or for themselves, are also for the ally with the lowest stage of the same buff. */
USED u32 targets(u32 count,u32 order,u16 *list){
    u32 id=H(W(order,16),32);
    if(count!=1||!member(id)||!member(list[0])||!has(live(actor(id)),MINSTREL)||!rebalanced())return count;
    u32 a=FN(0x2079e3c,u32,u32)(FN(0x20797ec,u32)(game()),H(order,0)),i=a?buff(a):8,best=8;
    if(i==8)return count;
    for(u32 k=0;k<6;k++){
        u32 other=k<4?k:229+k,who=actor(other);
        if(other==list[0]||!live(who)||!W(who,0x138)||!H(W(who,0x138),0))continue;
        u32 now=stage(W(who,0x138),i)+4&7;    /* Lowered ones come first */
        if(now<best)best=now,list[1]=other,count=2;
    }
    return count;
}
/* After everything else has changed the damage */
USED void damage(u32 ctx,u32 f,u32 a,u32 hits){
    FN(0x27c0a90,u32,u32,u32,u32)(ctx,f,a,hits);
    u32 n=W(f,0x54);
    if(!a||kind(a)!=1||!n||!member(H(f,0xd2))||!enemy(H(f,0xd0))||!rebalanced())return;
    u32 who=actor(H(f,0xd2)),target=actor(H(f,0xd0)),p=live(who),s=p?W(who,0x138):0;
    if(!s||!target||(W(target,0x144)&&H(W(target,0x144),10)&4096))return;    /* Metal monsters */
    u32 formula=W(a,24)>>18&511,up=stage(s,0);
    if((W(a,4)&4095)==PERSECUTTER&&has(p,THIEF)){
        u32 own=min(((W(p,4)&1023)+(H(s,12)&1023)/2)*5/8,700)*(95+random(11))/100;
        if(own>n)n=own;
    }
    /* Damage of its own, or only from the level */
    if(up-1<2&&(formula?formula>40&&formula!=45&&formula!=57:W(a,8)>>14&255))n=n*(10+up)/10;
    W(f,0x54)=min(n,32767);
}

USED __attribute__((section(".start"))) static const u32 header[]={
    (u32)rates,(u32)turns,(u32)protection,(u32)spell_list,(u32)refresh,(u32)targets,(u32)damage};
