#pragma once
// CATCH CHANCE in Battle Info (the DS games, wild battles): each ball in the bag and its chance to catch the foe
// now, from the game's own catch formula (Gen 4: pokeplatinum / pokeheartgold's CalcCatchChance and its four shake
// checks; Gen 5: b = 65536 x (a / 255) to the 1/4, three shake checks, and the critical capture's one). Idea from PokeDaisy 1.7.1's battle INFO
// catch line; worked out here from FullDex's own battle reading.
// Counted: the foe's HP, its catch rate (from the ROM), sleep / freeze and the other conditions, and balls whose
// bonus needs only what Battle Info reads (Net, Nest, Repeat; HeartGold / SoulSilver's Level and Fast Balls).
// Not counted, so those balls are left out: the turn (Timer, Quick), time of day and caves (Dusk), water (Dive),
// fishing (Lure), gender (Love), Moon and Heavy Balls, Gen 5's dark grass and Catching Charm.
#include "companion_rom.h"
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
namespace CompanionCatch
{
struct Chance {int item=0,count=0;double chance=0;};
// Floor square root (the game's).
inline uint32_t Isqrt(uint32_t v){uint32_t r=(uint32_t)std::sqrt((double)v);while(r*r>v)r--;while((r+1)*(r+1)<=v)r++;return r;}
// A ball's bonus in 4096ths for [foe] (wild), or -1: not counted (above), or not a ball.
inline int BallBonus(int item,const Companion::Metadata& data,const Companion::Battler& own,const Companion::Battler& foe,bool gen5,bool hgss,bool caughtBefore)
{
    constexpr int X1=4096;
    const int water=11,bug=6;
    switch(item)
    {
    case 1: return 255*X1;                                   // Master Ball (always)
    case 2: return 2*X1;                                     // Ultra Ball
    case 3: case 5: return 3*X1/2;                           // Great Ball, Safari Ball
    case 4: case 11: case 12: case 14: case 16: return X1;  // Poke, Luxury, Premier, Heal, Cherish Balls
    case 6: return (foe.type1==water||foe.type2==water||foe.type1==bug||foe.type2==bug)?3*X1:X1; // Net Ball
    case 8: {                                                // Nest Ball
        const int top=gen5?41:40;
        return foe.level<top-10?std::max(X1,(top-foe.level)*X1/10):X1;}
    case 9: return caughtBefore?3*X1:X1;                     // Repeat Ball
    }
    if(hgss&&!gen5)
    {
        if(item==497||item==499||item==500)return X1;         // Friend, Sport, Park Balls
        if(item==492)                                         // Fast Ball: base Speed 100 or more
        {const auto st=data.Stats(foe.species);if(!st.ok)return -1;return st.base[5]>=100?4*X1:X1;}
        if(item==493)                                         // Level Ball: your level against the foe's
        {if(own.level<=0)return -1;return own.level>=4*foe.level?8*X1:own.level>=2*foe.level?4*X1:own.level>foe.level?2*X1:X1;}
    }
    if(gen5&&item==576)return X1;                             // Dream Ball (outside the Dream World)
    return -1;
}
// The chance (0 to 1) of catching [foe] with a ball of [bonus] (4096ths); caught: Pokedex caught count (Gen 5's
// critical capture).
inline double ChanceOf(int bonus,int catchRate,const Companion::Battler& foe,bool gen5,int caught)
{
    if(bonus>=255*4096)return 1.0;
    if(foe.maxHp<=0||catchRate<=0)return -1;
    const int64_t M=foe.maxHp,H=std::clamp<int64_t>(foe.hp,1,M);
    const bool sleepFreeze=foe.statusKnown&&((foe.status&7)||(foe.status&0x20));
    const bool other=foe.statusKnown&&(foe.status&(0x08|0x10|0x40|0x80));
    if(!gen5)
    {
        int64_t a=(3*M-2*H)*catchRate*bonus/4096/(3*M);
        if(sleepFreeze)a*=2;else if(other)a=a*15/10;
        if(a>=255)return 1.0;
        if(a<1)a=1;
        const uint32_t b=1048560u/Isqrt(Isqrt((uint32_t)(16711680/a)));
        const double s=std::min(1.0,b/65536.0);
        return s*s*s*s;
    }
    double a=(double)(3*M-2*H)*catchRate*bonus/4096.0/(3.0*M);
    if(sleepFreeze)a*=2.5;else if(other)a*=1.5;
    if(a>=255)return 1.0;
    if(a<=0)return 0.0;
    const double s=std::min(1.0,std::floor(65536.0*std::pow(a/255.0,0.25))/65536.0);
    const double mult=caught>600?2.5:caught>450?2.0:caught>300?1.5:caught>150?1.0:caught>30?0.5:0.0;
    const double crit=std::min(1.0,std::floor(a*mult/6.0)/256.0);
    return crit*s+(1-crit)*s*s*s;
}
// Every ball in [items] with a chance worked out, in the bag's order.
inline std::vector<Chance> Balls(const Companion::Metadata& data,const Companion::Snapshot& snap)
{
    std::vector<Chance> out;
    if(snap.trainerBattle||snap.battlers.size()<2||!snap.battlers[1].species)return out;
    const auto& own=snap.battlers[0];const auto& foe=snap.battlers[1];
    const auto st=data.Stats(foe.species);
    if(!st.ok||st.catchRate<=0)return out;
    const bool caughtBefore=foe.species<(int)snap.caught.size()&&snap.caught[foe.species];
    int caught=0;for(bool c:snap.caught)caught+=c?1:0;
    for(const auto& it:snap.items)
    {
        if(it.quantity<=0)continue;
        bool dup=false;for(const auto& c:out)if(c.item==it.id)dup=true;
        if(dup)continue;
        const int bonus=BallBonus(it.id,data,own,foe,data.gen5,data.hgss,caughtBefore);
        if(bonus<0)continue;
        const double p=ChanceOf(bonus,st.catchRate,foe,data.gen5,caught);
        if(p<0)continue;
        out.push_back({it.id,it.quantity,p});
    }
    return out;
}
}
