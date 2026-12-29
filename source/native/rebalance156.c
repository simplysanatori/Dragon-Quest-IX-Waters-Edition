/* Build 157: what the Rebalanced+ difficulty does on top of its tables. Everything here asks the Modifiers menu for
 * the choice when it's needed, so switching works right away and the others stay as they were.
 *
 * Bosses with four to six members have more HP and a bit more Defence, but the Attack and spells of the original.
 * They sometimes act once more in a round, more often with a bigger party and with every member who has a second
 * vocation.
 * They think a bit more too, see choose(), and difficulties.py puts most of them on the game's highest AI level.
 * So do allies on tactics, see finish() and raise().
 *
 * The passives start from Water's (combat79.inc), which still run for Rebalanced+, and change these:
 *   Warrior            also takes some hits for an ally in danger
 *   Priest             a third of a healing spell for a second ally, not half
 *   Mage               one spell in ten is stronger, not 15%
 *   Martial Artist     more critical hits instead of the counter
 *   Thief              ailments work more often, and Persecutter uses the Thief's own stats
 *   Minstrel           buffs for one ally reach a second one
 *   Gladiator          deals and takes 10% more instead of ignoring some Defence
 *   Paladin            protects a bit more
 *   Ranger             stronger against enemies with an ailment or a lowered stat
 * Water's counter and Defence passives are off in difficulties.py. Higher Attack also helps skills with their own
 * damage, and Victimiser, Hustle Dance and Magic Burst are worked out in damage(). The strongest spells do about as
 * much as in Dragon Quest XI, and Hand of God as much as in the original, see row(). */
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
enum {WARRIOR=1,MAGE=3,ARTIST,THIEF,MINSTREL,GLADIATOR,RANGER=12};
enum {MAGIC_BURST=28,VICTIMISER=77,PERSECUTTER=80,HUSTLE_DANCE=108};
/* In someone's state: the ailments an enemy can have (poison, paralysis, sleep, confusion, dazzle, fizzle, stun),
 * and the bit of each stat's stage that says it's lowered */
enum {POISON=1<<1,PARALYSIS=1<<3,AILMENTS=0x8017a,LOWERED=0x24924924};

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

static u8 loud,swung,other;    /* What bosses did, for choose() */

/* Bosses: HP, MP, Attack, Defence and Agility in 1/400, for four, five and six members. MP and Agility
 * grow like in the table of Build 85, and so does everything of the other monsters. Only the strongest
 * ones in the grottoes get more HP, they'd be over too soon. */
USED const u16 *rates(const u16 *table,u32 row,const u8 *stats){
    static const u16 hp[3]={800,1040,1280},defence[3]={400,420,440};
    static u16 own[5]={1};
    const u16 *line=table+row;
    if(!rebalanced())return line;
    loud=0;    /* A new battle */
    for(u32 i=0;i<5;i++)own[i]=line[i];
    if(stats[-5]&16){
        u32 n=row/5-3;
        own[0]=hp[n],own[2]=400,own[3]=defence[n];
    }else{
        u32 at=(H(stats,-0x2c)&1023)-226;    /* The ones of level 77 to 99 from this number on */
        if(at<26&&0x3f4fc3du>>at&1)own[0]=own[0]*(row/5+2)/5;
    }
    return own;
}
/* One more turn, this often in 12 rounds. Members with a second vocation are a lot stronger, so they count:
 * with four from 0 to 4, with five from 4 to 6 and with six from 6 to 9. */
USED u32 turns(u32 count,const u8 *monster){
    u32 id=H(monster,0)&1023;
    if(id-509<2||id-776<4)return count;    /* Mortamor's claws, he has turns of his own */
    if(count>2||!(monster[0x27]&16)||!rebalanced()||!FN(0x23d2000,void)())return count;
    u32 size=FN(0x23d2004,void)(),both=0;    /* 1 is four members */
    for(u32 i=0;i<6;i++){
        u32 p=live(actor(i<4?i:229+i));
        both+=p&&second(p)-1<12;
    }
    return random(12)<(size>1?size*2+both/2:both)?count+1:count;
}
/* Bosses, before the game's own rule for a move they'd like to use:
 * - Something that stops several members at once (sleep, stun, confusion, paralysis) only every other round.
 * - Below half of their HP they don't attack a second time in a round before they've done something else, and don't
 *   waste a turn laughing.
 * - On the highest AI level the game leaves out everyone an attack would hardly hurt, and doesn't attack while dazzled.
 *   Bosses still do, or nobody could draw them away from the others. For that they ask for SWIPE, the same attack
 *   without that rule.
 * The number is the move to ask the game about, and 0 is no. */
enum {ATTACK=1,SWIPE=244,LAUGH=577};
static u32 boss(u32 id){
    u32 a=enemy(id)&&rebalanced()?actor(id):0;
    return a&&B(W(a,0x148),0x27)&16?a:0;
}
static u32 stops(u32 a){return (W(a,20)>>28)-3<2&&(W(a,8)>>8&3)==1&&kind(a)<25&&0x1200500>>kind(a)&1;}
USED u32 choose(u32 ctx,u32 battle,u32 move,u32 id){
    u32 a=boss(id),half;
    (void)ctx;(void)battle;
    if(!a)return move;
    a=W(a,0x138);
    half=H(a,0)*2<=H(a,4);
    if(move==ATTACK)return half&&(swung&~other)>>(id&7)&1?0:SWIPE;
    if(move==LAUGH&&half)return 0;
    return loud&&stops(FN(0x2079e3c,u32,u32)(FN(0x20797ec,u32)(game()),move))?0:move;
}
/* This is what they do. */
USED void chosen(u32 a,u32 id){
    if(!boss(id))return;
    if((W(a,4)&4095)==ATTACK)swung|=1<<(id&7);
    else if(kind(a)!=34)other|=1<<(id&7);    /* 34 only goes on to other moves */
    if(stops(a))loud=2;
}
USED void next(void){swung=other=0;if(loud)loud--;}
/* Allies on tactics give every move points: for each enemy the share of its HP they expect to take, up to 100. Knocking
 * one out counts 30 more. */
USED u32 finish(u32 total,u32 share,u32 damage,u32 foe){
    if(rebalanced()&&damage>=FN(0x200c670,u32)(H(W(foe,0x138),0)))share=FN(0x200b9bc,u32,u32)(share,0x41f00000);
    return FN(0x200b9bc,u32,u32)(total,share);
}
/* In the original they only raise a stat that isn't raised yet. Against a boss they also go for the second and last
 * stage of Attack (17) and Defence (18). */
USED u32 raise(u32 wanted,u32 a,u32 effect){
    u32 i=192,state=W(a,0x138);
    if(!wanted&&effect-17<2&&(W(state,0x58)>>(effect-17)*3&7)==1&&H(state,effect==17?8:10)<999)
        for(;i<200;i++)if(boss(i))return 1;
    return wanted;
}
/* What a move's damage is worked out from. Water's has a list of rows, and the game's own numbers count for all others:
 * the move, how much of six stats counts (the fourth is Magical Might), from and to how much of them, the damage
 * there, and 0 for the game's numbers after all. */
typedef struct {u16 move;u8 stats[6];u16 from,to,least,most;u8 own[4];} Row;
USED const Row *row(u32 move){
    static const Row rows[]={
        {102,{0},0,0,0,0,{0}},                         /* Hand of God */
        {779,{0,0,0,1},480,999,292,780,{1}},           /* Kafrizzle */
        {780,{0,0,0,1},400,999,185,600,{1}},           /* Kacrackle */
        {781,{0,0,0,1},205,999,285,740,{1}},           /* Kazammle */
        {782,{0,0,0,1},400,999,200,600,{1}},           /* Kaswooshle */
        {783,{0,0,0,1},400,999,210,620,{1}},           /* Kaboomle */
        {953,{0,0,0,1},270,999,205,650,{1}},           /* Emerald Gale, in Water's also from Magical Mending */
    };
    if(rebalanced())for(u32 i=0;i<sizeof(rows)/sizeof(*rows);i++)if(rows[i].move==move)return rows+i;
    return (const Row*)0x23d4ca0;
}
USED u32 protection(void){return rebalanced()?85:92;}

/* Vocation, spell and level of what doesn't fit in the game's own table: one for Rebalanced+, and what Water's has
 * too. The other two have none of them. */
USED const void *spell_list(void){
    static const u8 spells[][4]={{2,65,55},{3,0x47,10},{3,0x19,34},{3,0x44,66},{10,0x42,46},{10,0x45,72},{2,0x46,68},{0}};
    u32 mode=B(0x27cffc7,0)-4;
    return spells[mode<2?7:mode!=2];
}
/* The game works out someone's stats again, and where Build 97 gave Mages their new spells: now in difficulty156.c */
USED void refresh(u32 p){FN(W(0x2700000,4),u32)(p);}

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
/* An enemy's physical attack on one member with less than a quarter of their HP: a Warrior with more HP who can act
 * takes the hit instead, 35 times out of 100. */
USED u32 cover(u32 target,u32 from,u32 a,u32 battle){
    u32 reach=W(a,20)>>28,who=member(target)&&enemy(from)?actor(target):0,hurt=who?W(who,0x138):0;
    if(!hurt||kind(a)!=1||!(W(a,16)&8)||(reach!=2&&reach!=5)||!H(hurt,0)||H(hurt,0)*4u>=H(hurt,4)||!rebalanced())return target;
    for(u32 k=0;k<6;k++){
        u32 id=k<4?k:229+k;
        who=actor(id);
        if(id==target||!has(live(who),WARRIOR)||H(W(who,0x138),0)<=H(hurt,0)||FN(0x2155f9c,u32,u32,u32)(battle,id,0))continue;
        return random(100)<35?id:target;
    }
    return target;
}
/* The chance of a critical hit in percent, for a physical attack that can have one at all */
enum {FIVE=0x40a00000,MORE=0x3f933333};    /* 5 and 1.15, as the game has them */
USED u32 critical(u32 chance,u32 who,u32 a){
    return chance&&W(a,16)&8&&has(live(who),ARTIST)&&rebalanced()?FN(0x200b9bc,u32,u32)(chance,FIVE):chance;
}
/* How often an ailment or a lowered stat works */
USED u32 ailment(u32 chance,u32 id,u32 target){
    return enemy(target)&&member(id)&&has(live(actor(id)),THIEF)&&rebalanced()?FN(0x200c7d4,u32,u32)(chance,MORE):chance;
}
/* After everything else has changed the damage. Healing comes through here too. */
USED void damage(u32 ctx,u32 f,u32 a,u32 hits){
    u32 plus=rebalanced(),*echo=&W(0x27cc040,0);    /* If this spell is one of the Mage's stronger ones: 0 is not known yet */
    if(plus&&!*echo)*echo=1+(random(100)<10);
    if(B(0x27cffc7,0)-4u>1)FN(0x27c0a90,u32,u32,u32,u32)(ctx,f,a,hits);    /* Water's passives */
    u32 n=W(f,0x54),from=H(f,0xd2),to=H(f,0xd0);
    if(!plus||!a||!n)return;
    u32 who=actor(from),target=actor(to),p=member(from)?live(who):0,move=W(a,4)&4095;
    if(!who||!target)return;
    u32 own=W(who,0x138),state=W(target,0x138);
    if(!own||!state)return;
    if(kind(a)==2&&p&&move==HUSTLE_DANCE)n=min(70+(W(own,16)&1023)*35/100,300)*(95+random(11))/100;
    if(kind(a)!=1)goto end;
    if(member(to)){
        if(enemy(from)&&has(live(target),GLADIATOR))n=n*11/10;
        goto end;
    }
    if(!p||!enemy(to)||(W(target,0x144)&&H(W(target,0x144),10)&4096))return;    /* Metal monsters */
    u32 formula=W(a,24)>>18&511,up=stage(own,0),bad=W(state,0x14);
    if(move==MAGIC_BURST)n=min(n*5/3,9999);    /* 2.5 times the MP, 1.5 in the game */
    if(move==VICTIMISER&&bad&(POISON|PARALYSIS))n=min(n*7/3,1499);    /* 3.5 times the damage, also 1.5 in the game */
    if(move==PERSECUTTER&&has(p,THIEF)){
        u32 thief=min(((W(p,4)&1023)+(H(own,12)&1023)/2)*5/8,700)*(95+random(11))/100;
        if(thief>n)n=thief;
    }
    /* Damage of its own, or only from the level, but no spells */
    if(up-1<2&&!(W(a,16)&1)&&(formula?formula>40&&formula!=45&&formula!=57:W(a,8)>>14&255))n=n*(10+up)/10;
    if(has(p,GLADIATOR))n=n*11/10;
    if(has(p,RANGER)&&(bad&AILMENTS||W(state,0x58)&LOWERED))n=n*6/5;
    if(move==VICTIMISER)n=min(n,1499);
end:
    W(f,0x54)=min(n,32767);
}

USED __attribute__((section(".start"))) static const u32 header[]={
    (u32)rates,(u32)turns,(u32)protection,(u32)spell_list,(u32)refresh,(u32)targets,(u32)damage,
    (u32)cover,(u32)critical,(u32)ailment,(u32)row,(u32)choose,(u32)chosen,(u32)next,(u32)finish,(u32)raise};
