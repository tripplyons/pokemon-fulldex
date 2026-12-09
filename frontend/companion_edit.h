// SAVE EDITOR (COMPANION): a party Pokemon's level, IVs, EVs, nature and whether it is shiny, a bag
// item's count and the money, changed where the game keeps them in memory (it saves them as it
// saves anything else). A Pokemon is changed only when its stats as the game has them come out of
// the games' own formula with its base stats (from the player's ROM, so a hack's own) and its level,
// IVs, EVs and nature: one that does not (a form or hack this does not know) is left alone. Its stats
// are worked out again after each change, its HP moved by as much as its most did, and its blocks
// given their new checksum and encrypted again.
#pragma once
#include "companion_data.h"
#include <array>
#include <cstdint>
#include <vector>

namespace Companion
{
// The experience a Pokemon has at the start of a level, by its growth rate (the personal record's).
inline int64_t ExpForLevel(int growth,int n)
{
    if(n<=1)return 0;
    const int64_t c=(int64_t)n*n*n;
    switch(growth)
    {
    case 1: if(n<=50)return c*(100-n)/50; if(n<=68)return c*(150-n)/100; if(n<=98)return c*((1911-10*n)/3)/500; return c*(160-n)/100; // (Erratic)
    case 2: if(n<=15)return c*((n+1)/3+24)/50; if(n<=36)return c*(n+14)/50; return c*(n/2+32)/50; // (Fluctuating)
    case 3: return 6*c/5-15*(int64_t)n*n+100*n-140; // (Medium Slow)
    case 4: return 4*c/5; // (Fast)
    case 5: return 5*c/4; // (Slow)
    default: return c; // (Medium Fast)
    }
}
// One stat (HP, Attack, Defence, Speed, Sp. Atk, Sp. Def), as the games work it out.
inline int StatFor(int i,int base,int iv,int ev,int level,int nature,bool shedinja)
{
    if(i==0)return shedinja?1:(2*base+iv+ev/4)*level/100+level+10;
    int v=(2*base+iv+ev/4)*level/100+5;
    const int up=nature/5+1,down=nature%5+1; // (natures by what they raise, then lower: Attack, Defence, Speed, Sp. Atk, Sp. Def)
    if(up!=down){if(i==up)v=v*110/100;else if(i==down)v=v*90/100;}
    return v;
}
inline bool MonShiny(uint32_t pid,uint32_t otId){return ((otId&0xFFFF)^(otId>>16)^(pid&0xFFFF)^(pid>>16))<8;}
struct MonEdit{int level=-1,iv=-1,ivValue=0,ev=-1,evValue=0,nature=-1,shiny=-1;bool maxIvs=false,zeroEvs=false;};
enum {EDIT_OK,EDIT_UNCHANGED,EDIT_BAD,EDIT_EGG,EDIT_STATS,EDIT_EVS,EDIT_PID};
// What a result says to the player.
inline const char* EditMessage(int r)
{
    switch(r)
    {
    case EDIT_OK: return "CHANGED";
    case EDIT_UNCHANGED: return "ALREADY SO";
    case EDIT_EGG: return "NOT AN EGG";
    case EDIT_STATS: return "THIS POKEMON'S STATS ARE NOT ONES FULLDEX CAN WORK OUT: LEFT AS IT IS";
    case EDIT_EVS: return "510 EVS AT MOST IN ALL";
    case EDIT_PID: return "THIS POKEMON CANNOT BE CHANGED THAT WAY";
    default: return "COULD NOT CHANGE IT";
    }
}
// One party Pokemon changed by e. bases: its species' base stats (HP, Attack, Defence, Speed, Sp. Atk,
// Sp. Def), then its forms' to try; the one its stats come out of is used. growth: its growth rate.
inline int EditMon(uint8_t* raw,size_t length,bool gen5,const std::vector<std::array<int,6>>& bases,int growth,const MonEdit& e)
{
    if(length<(gen5?0xDCu:0xECu))return EDIT_BAD;
    const uint32_t pid=U32(raw),flags=U16(raw+4),checksum=U16(raw+6);
    if(flags&3)return EDIT_BAD;
    auto sum=[](const uint8_t* b){uint16_t t=0;for(size_t i=0;i<128;i+=2)t+=U16(b+i);return t;};
    const Bytes blocks=Crypt(raw+8,128,checksum);
    if(sum(blocks.data())!=checksum)return EDIT_BAD;
    static const char* orders[]={"ABCD","ABDC","ACBD","ACDB","ADBC","ADCB","BACD","BADC","BCAD","BCDA","BDAC","BDCA",
        "CABD","CADB","CBAD","CBDA","CDAB","CDBA","DABC","DACB","DBAC","DBCA","DCAB","DCBA"};
    auto orderOf=[&](uint32_t p){return orders[((p>>13)&31)%24];};
    Bytes plain(128); // (the blocks A, B, C, D in that order)
    {const char* o=orderOf(pid);for(int i=0;i<4;i++)std::copy(blocks.begin()+i*32,blocks.begin()+i*32+32,plain.begin()+(o[i]-'A')*32);}
    uint8_t* A=plain.data();uint8_t* B=plain.data()+32;
    const int species=U16(A);
    uint32_t ivw=U32(B+16);
    if((ivw>>30)&1)return EDIT_EGG;
    Bytes stats=Crypt(raw+136,length-136,pid);
    const int level=stats[4],hp=U16(stats.data()+6);
    if(level<1||level>100)return EDIT_BAD;
    std::array<int,6> iv{},ev{},old{};
    for(int i=0;i<6;i++){iv[i]=(ivw>>(i*5))&31;ev[i]=A[16+i];old[i]=U16(stats.data()+8+i*2);}
    const int nature=gen5?B[25]%25:(int)(pid%25);
    const bool shedinja=species==292;
    const std::array<int,6>* base=nullptr;
    for(const auto& c:bases)
    {
        bool same=true;
        for(int i=0;i<6&&same;i++)same=StatFor(i,c[i],iv[i],ev[i],level,nature,shedinja)==old[i];
        if(same){base=&c;break;}
    }
    if(!base)return EDIT_STATS;
    int newLevel=level,newNature=nature;
    std::array<int,6> newIv=iv,newEv=ev;
    if(e.level>=1)newLevel=std::min(100,e.level);
    if(e.maxIvs)newIv.fill(31);
    if(e.zeroEvs)newEv.fill(0);
    if(e.iv>=0&&e.iv<6)newIv[e.iv]=std::clamp(e.ivValue,0,31);
    if(e.ev>=0&&e.ev<6)
    {
        newEv[e.ev]=std::clamp(e.evValue,0,252);
        int total=0;for(int v:newEv)total+=v;
        if(total>510)return EDIT_EVS;
    }
    if(e.nature>=0)newNature=e.nature%25;
    uint32_t newPid=pid;
    const bool shinyNow=MonShiny(pid,U32(A+4)),wantShiny=e.shiny<0?shinyNow:e.shiny!=0;
    if(wantShiny!=shinyNow||(!gen5&&newNature!=nature))
    {
        // (A new personality value: its low byte kept (its gender, and its ability in Gen 4), Gen 5's
        // ability bit too; shiny or not as asked, and in Gen 4 the nature it gives. Unown's letter
        // comes from it: not for Unown.)
        if(species==201)return EDIT_PID;
        const uint32_t otId=U32(A+4),tsv=(otId&0xFFFF)^(otId>>16);
        bool found=false;
        for(int t=0;t<256&&!found;t++)
        {
            const uint32_t lo=((((pid>>8)&0xFF)+t)&0xFF)<<8|(pid&0xFF);
            for(int x=0;x<(wantShiny?8:256)&&!found;x++)
            {
                const uint32_t hi=wantShiny?(tsv^lo^x)&0xFFFF:((pid>>16)^x)&0xFFFF;
                const uint32_t p=hi<<16|lo;
                if(MonShiny(p,otId)!=wantShiny)continue;
                if(gen5&&((p>>16)&1)!=((pid>>16)&1))continue;
                if(!gen5&&(int)(p%25)!=newNature)continue;
                newPid=p;found=true;
            }
        }
        if(!found)return EDIT_PID;
    }
    if(newLevel==level&&newIv==iv&&newEv==ev&&newNature==nature&&newPid==pid)return EDIT_UNCHANGED;
    // (The changes, then the stats again.)
    if(newLevel!=level)
    {
        const uint32_t exp=(uint32_t)ExpForLevel(growth,newLevel)|(U32(A+8)&0x80000000u);
        A[8]=(uint8_t)exp;A[9]=(uint8_t)(exp>>8);A[10]=(uint8_t)(exp>>16);A[11]=(uint8_t)(exp>>24);
    }
    ivw&=0xC0000000u;for(int i=0;i<6;i++)ivw|=(uint32_t)newIv[i]<<(i*5);
    B[16]=(uint8_t)ivw;B[17]=(uint8_t)(ivw>>8);B[18]=(uint8_t)(ivw>>16);B[19]=(uint8_t)(ivw>>24);
    for(int i=0;i<6;i++)A[16+i]=(uint8_t)newEv[i];
    if(gen5)B[25]=(uint8_t)newNature;
    std::array<int,6> now{};
    for(int i=0;i<6;i++)now[i]=StatFor(i,(*base)[i],newIv[i],newEv[i],newLevel,newNature,shedinja);
    const int newHp=hp<=0?0:std::clamp(hp+now[0]-old[0],1,now[0]);
    stats[4]=(uint8_t)newLevel;stats[6]=(uint8_t)newHp;stats[7]=(uint8_t)(newHp>>8);
    for(int i=0;i<6;i++){stats[8+i*2]=(uint8_t)now[i];stats[9+i*2]=(uint8_t)(now[i]>>8);}
    // (Back into the order the personality value gives, checked and encrypted.)
    const uint16_t fresh=sum(plain.data());
    Bytes ordered(128);
    {const char* o=orderOf(newPid);for(int i=0;i<4;i++)std::copy(plain.begin()+(o[i]-'A')*32,plain.begin()+(o[i]-'A')*32+32,ordered.begin()+i*32);}
    raw[0]=(uint8_t)newPid;raw[1]=(uint8_t)(newPid>>8);raw[2]=(uint8_t)(newPid>>16);raw[3]=(uint8_t)(newPid>>24);
    raw[6]=(uint8_t)fresh;raw[7]=(uint8_t)(fresh>>8);
    const Bytes enc=Crypt(ordered.data(),128,fresh),encStats=Crypt(stats.data(),stats.size(),newPid);
    std::copy(enc.begin(),enc.end(),raw+8);
    std::copy(encStats.begin(),encStats.end(),raw+136);
    return EDIT_OK;
}
// The base stats to try for a party Pokemon: its species' own, then (one with a form) its forms':
// Gen 5's from the species' record (the first form's record at 0x1C), Gen 4's those after the 493.
inline std::vector<std::array<int,6>> BasesFor(const std::vector<Bytes>& personal,bool gen5,int species,int form)
{
    std::vector<std::array<int,6>> out;
    auto add=[&](int i){if(i>0&&i<(int)personal.size()&&personal[i].size()>=6){std::array<int,6> a{};for(int k=0;k<6;k++)a[k]=personal[i][k];out.push_back(a);}};
    add(species);
    if(form>0&&species>0&&species<(int)personal.size())
    {
        if(gen5){const auto& p=personal[species];if(p.size()>0x20){const int start=U16(p.data()+0x1C);if(start>0)add(start+form-1);}}
        else for(int i=494;i<(int)personal.size();i++)add(i);
    }
    return out;
}
// A bag item's count (1 to 999): its first slot in the bag. False if it is not in the bag.
inline bool SetItemCount(Profile p,bool heartGoldSave,uint32_t base,const Reader& read,const Writer& write,int item,int count)
{
    if(heartGoldSave)p=WithoutEngineSave(p);
    if(!base||item<=0||count<1||count>999)return false;
    int slots=0;for(int n:p.pockets)slots+=n;
    Bytes bag((size_t)slots*4);
    if(!read(base+p.bag,bag.data(),bag.size()))return false;
    for(int i=0;i<slots;i++)
        if(U16(bag.data()+i*4)==item&&U16(bag.data()+i*4+2)>0)
        {
            const uint8_t q[2]={(uint8_t)count,(uint8_t)(count>>8)};
            return write(base+p.bag+i*4+2,q,2);
        }
    return false;
}
// The money (0 to 999,999).
inline bool SetMoney(Profile p,bool heartGoldSave,uint32_t base,const Writer& write,uint32_t money)
{
    if(heartGoldSave)p=WithoutEngineSave(p);
    if(!base||money>999999)return false;
    const uint8_t m[4]={(uint8_t)money,(uint8_t)(money>>8),(uint8_t)(money>>16),(uint8_t)(money>>24)};
    return write(base+(p.gen5?p.misc:p.trainer+0x14),m,4);
}
}
