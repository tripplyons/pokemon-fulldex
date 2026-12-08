#pragma once
#include "companion_rom.h"
#include "companion_types.h"

// A static matchup reference, not a battle simulator. Only explicit, tested exceptions
// are applied; contextual move types are marked unknown instead of guessed.
namespace CompanionBattle
{
struct Matchup {bool known=false;int percent=100;std::string note;};
inline std::string Upper(std::string text){for(char& c:text)c=(char)std::toupper((unsigned char)c);return text;}
inline bool ItemIs(const Companion::Metadata& data,int item,const char* name){return item>0&&Upper(data.ItemName(item))==name;}
inline Matchup Evaluate(int id,const Companion::Metadata& data,const Companion::Battler& attacker,const Companion::Battler& defender)
{
    auto move=data.MoveData(id);
    if(!move.ready||!CompanionTypes::Valid(defender.type1))return {false,100,"DATA UNAVAILABLE"};
    if(move.category==2)return {false,100,"STATUS MOVE"};
    switch(id)
    {
    case 165:return {false,100,"STRUGGLE: SPECIAL TYPE RULES"};
    case 237:return {false,100,"HIDDEN POWER: IV-DEPENDENT TYPE"};
    case 311:return {false,100,"WEATHER BALL: WEATHER-DEPENDENT"};
    case 363:return {false,100,"NATURAL GIFT: BERRY-DEPENDENT"};
    case 449:return {false,100,"JUDGMENT: PLATE-DEPENDENT TYPE"};
    case 546:return {false,100,"TECHNO BLAST: DRIVE-DEPENDENT TYPE"};
    case 49:case 69:case 82:case 101:case 162:case 283:case 68:case 243:case 368:case 117:
    case 12:case 32:case 90:case 329:return {false,100,"SPECIAL DAMAGE / CONDITIONS"};
    }
    int type=attacker.ability==96?0:move.type;
    bool bypass=attacker.ability==104||(data.gen5&&(attacker.ability==163||attacker.ability==164));
    bool iron=ItemIs(data,defender.item,"IRON BALL"),ring=data.gen5&&ItemIs(data,defender.item,"RING TARGET");
    auto single=[&](int defence)
    {
        int value=CompanionTypes::Single(type,defence);
        if(value==0&&(ring||(type==4&&defence==2&&iron)||((type==0||type==1)&&defence==7&&attacker.ability==113)))return 100;
        return value;
    };
    int percent=single(defender.type1);
    if(CompanionTypes::Valid(defender.type2)&&defender.type1!=defender.type2)percent=percent*single(defender.type2)/100;
    auto immune=[&](const char* why){return Matchup{true,0,why};};
    if(data.gen5&&type==4&&ItemIs(data,defender.item,"AIR BALLOON"))return immune("AIR BALLOON");
    if(!bypass)
    {
        int ability=defender.ability;
        if(type==4&&ability==26&&!iron)return immune("LEVITATE");
        if(type==13&&(ability==10||ability==78||(data.gen5&&ability==31)))return immune("ELECTRIC-ABSORBING ABILITY");
        if(type==11&&(ability==11||ability==87||(data.gen5&&ability==114)))return immune("WATER-ABSORBING ABILITY");
        if(data.gen5&&type==12&&ability==157)return immune("SAP SIPPER");
        if(type==10&&ability==18)
        {
            if(!defender.statusKnown)return {false,percent,"FLASH FIRE: STATUS NOT MAPPED"};
            if(!(defender.status&32))return immune("FLASH FIRE");
        }
        if(ability==25&&percent<=100&&move.power)return immune("WONDER GUARD");
    }
    return {true,percent,bypass?"ABILITY BYPASS":attacker.ability==96?"NORMALIZE":""};
}
// DAMAGE: the share of the target's HP a move takes, lowest and highest roll (the game's formula: level, power,
// attack over defence with their stat changes, +2, then the random 85 to 100%, same-type bonus and the matchup;
// a burn halves physical damage). Not counted: weather, held items, critical hits and most abilities.
struct Damage {bool known=false;int lo=0,hi=0;int rawLo=0,rawHi=0;}; // (lo / hi: percent of the target's max HP; raw: HP)
inline Damage DamageOf(int id,const Companion::Metadata& data,const Companion::Battler& a,const Companion::Battler& d)
{
    const auto move=data.MoveData(id);
    if(!move.ready||move.category==2||move.power<=1||d.maxHp<=0||a.level<=0)return {};
    const Matchup m=Evaluate(id,data,a,d);
    if(!m.known)return {};
    if(m.percent==0)return {true,0,0};
    const bool physical=move.category==0;
    auto staged=[](int v,int s){s=std::clamp(s,-6,6);return s>=0?v*(2+s)/2:v*2/(2-s);};
    const int A=staged(physical?a.stat[0]:a.stat[2],physical?a.stage[0]:a.stage[2]);
    const int Def=staged(physical?d.stat[1]:d.stat[3],physical?d.stage[1]:d.stage[3]);
    if(A<=0||Def<=0)return {};
    int base=(2*a.level/5+2)*move.power*A/Def/50;
    if(physical&&a.statusKnown&&(a.status&0x10)&&a.ability!=62)base/=2;   // (burned, without Guts)
    base+=2;
    const int type=a.ability==96?0:move.type;
    const bool stab=type==a.type1||type==a.type2;
    auto roll=[&](int r){int v=base*r/100;if(stab)v=a.ability==91?v*2:v*3/2;v=v*m.percent/100;return std::max(1,v);};
    Damage out;out.known=true;
    out.rawLo=roll(85);out.rawHi=roll(100);
    out.lo=out.rawLo*100/d.maxHp;out.hi=(out.rawHi*100+d.maxHp-1)/d.maxHp;
    return out;
}
// BATTLE NUMBERS (idea from PokeDaisy 1.7.1's Battle Numbers; worked out here from FullDex's own DamageOf):
// how many hits a move needs to faint the target from its HP now, at the highest roll (fewest) and the lowest
// (most). Not known: a status move, a move it is immune to, or stats not read.
struct Hits {bool known=false;int fewest=0,most=0;};
inline Hits HitsToFaint(const Damage& dmg,int targetHp)
{
    if(!dmg.known||dmg.rawLo<=0||dmg.rawHi<=0||targetHp<=0)return {};
    return {true,(targetHp+dmg.rawHi-1)/dmg.rawHi,(targetHp+dmg.rawLo-1)/dmg.rawLo};
}
// A Pokemon's Speed as the battle uses it: its stat at its stage, a quarter while paralysed (Gen 4 and 5).
// 0: not read. Moves with a priority of their own, items and abilities that change Speed are not counted.
inline int BattleSpeed(const Companion::Battler& m)
{
    if(m.stat[4]<=0)return 0;
    const int s=std::clamp(m.stage[4],-6,6);
    int v=s>=0?m.stat[4]*(2+s)/2:m.stat[4]*2/(2-s);
    if(m.statusKnown&&(m.status&0x40))v/=4;
    return std::max(1,v);
}
// Who moves first with two moves of the same priority: 1 you, -1 the foe, 0 a tie (the game's coin flip),
// -2 not known.
inline int TurnOrder(const Companion::Battler& own,const Companion::Battler& foe)
{
    const int a=BattleSpeed(own),b=BattleSpeed(foe);
    if(!a||!b)return -2;
    return a>b?1:a<b?-1:0;
}
// Which of [own]'s moves is the best hit on [foe]: the fewest hits at the lowest roll, then at the highest,
// then the surer move, then the bigger lowest roll. -1 unless at least two moves could be picked.
inline int BestMove(const Companion::Metadata& data,const Companion::Battler& own,const Companion::Battler& foe)
{
    int best=-1,count=0;Hits bh;int bacc=0,blo=0;
    for(int slot=0;slot<4;slot++)
    {
        if(!own.moves[slot]||own.pp[slot]<=0)continue;
        const auto mv=data.MoveData(own.moves[slot]);
        if(!mv.ready||mv.category==2)continue;
        const auto dmg=DamageOf(own.moves[slot],data,own,foe);
        const auto h=HitsToFaint(dmg,foe.hp);
        if(!h.known)continue;
        const int acc=mv.accuracy>0?mv.accuracy:101; // (0: never misses)
        count++;
        const bool better=best<0||h.most<bh.most||(h.most==bh.most&&(h.fewest<bh.fewest||(h.fewest==bh.fewest&&(acc>bacc||(acc==bacc&&dmg.rawLo>blo)))));
        if(better){best=slot;bh=h;bacc=acc;blo=dmg.rawLo;}
    }
    return count>=2?best:-1;
}
inline std::string DamageText(const Damage& dmg)
{
    if(!dmg.known)return "";
    if(dmg.lo==dmg.hi)return std::to_string(dmg.hi)+"%";
    return std::to_string(dmg.lo)+"-"+std::to_string(dmg.hi)+"%";
}
inline std::string Label(const Matchup& matchup)
{
    std::string text=matchup.known?CompanionTypes::Label(matchup.percent):"";
    if(!matchup.note.empty())text+=(text.empty()?"":" - ")+matchup.note;
    return text;
}
inline std::vector<std::string> PartyCoverage(const Companion::Snapshot& snapshot,const Companion::Metadata& data)
{
    std::vector<std::string> out;
    if(snapshot.battlers.size()<2||!snapshot.battlers[1].species)return out;
    const auto& foe=snapshot.battlers[1];
    for(const auto& mon:snapshot.party)
    {
        if(mon.egg||mon.hp<=0)continue;
        Companion::Battler candidate;candidate.species=mon.species;candidate.type1=data.Type(mon.species,0);candidate.type2=data.Type(mon.species,1);
        candidate.ability=mon.ability;candidate.item=mon.item;candidate.status=mon.status;candidate.statusKnown=true;
        int best=-1,worst=-1;
        for(int slot=0;slot<4;slot++)if(mon.moves[slot]&&mon.pp[slot]>0)
        {auto matchup=Evaluate(mon.moves[slot],data,candidate,foe);if(matchup.known)best=std::max(best,matchup.percent);}
        for(int move:foe.moves)if(move)
        {auto matchup=Evaluate(move,data,foe,candidate);if(matchup.known)worst=std::max(worst,matchup.percent);}
        out.push_back(data.Species(mon.species)+": OUT "+(best<0?std::string("?"):CompanionTypes::Label(best))+" / IN "+(worst<0?std::string("?"):CompanionTypes::Label(worst)));
    }
    return out;
}
inline std::vector<std::string> Lines(const Companion::Snapshot& snapshot,const Companion::Metadata& data)
{
    std::vector<std::string> out;
    if(snapshot.battlers.size()<2||!snapshot.battlers[1].species)return out;
    const auto& own=snapshot.battlers[0];const auto& foe=snapshot.battlers[1];
    out.push_back("ABILITY: "+Companion::Metadata::Name(data.abilities,foe.ability,"ABILITY"));
    out.push_back("ITEM: "+data.ItemName(foe.item));
    for(int slot=0;slot<4;slot++)if(own.moves[slot])
        out.push_back(data.Move(own.moves[slot])+" (PP "+std::to_string(own.pp[slot])+"): "+(own.pp[slot]?Label(Evaluate(own.moves[slot],data,own,foe)):"NO PP"));
    out.push_back("PARTY MATCHUPS: BEST OUT / WORST KNOWN IN");
    for(const auto& line:PartyCoverage(snapshot,data))out.push_back(line);
    out.push_back("STATIC MATCHUPS. WEATHER, VOLATILE EFFECTS, ABILITY SUPPRESSION AND DAMAGE ARE NOT SIMULATED.");
    return out;
}
}
