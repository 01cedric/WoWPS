#include "game/local_rune_conversion.hpp"
#include <cassert>
#include <bit>
#include <iostream>
using namespace wowee::game;
using Type = LocalRuneType;

// Independent translation of pinned Spell::TakeRunePower's spend order.
// It marks a copied cooldown after each use, including partial failure;
// the production selector instead returns a read-only optional mask.
static std::optional<uint8_t> referenceSelection(LocalRuneCooldowns cd,
        const LocalRuneTypes& types, const LocalRuneCost& cost) {
    int32_t needed[4]{cost[0],cost[1],cost[2],0};
    uint8_t mask=0;
    const auto use=[&](uint8_t i){cd[i]=10000;mask|=uint8_t(1u<<i);};
    for(uint8_t i=0;i<6;++i) {
        const auto type=uint8_t(types[i]);
        if(!cd[i]&&needed[type]>0){use(i);--needed[type];}
    }
    for(uint8_t loop=0;loop<2;++loop) {
        needed[3]=needed[0]+needed[1]+needed[2];
        if(needed[3]>0)for(uint8_t i=0;i<6;++i) {
            if(!cd[i]&&types[i]==Type::Death&&(loop||needed[i/2]>0)) {
                use(i);--needed[3];if(!loop)--needed[i/2];
                if(!needed[3])break;
            }
        }
    }
    if(needed[3])return {};
    return mask;
}
// A separate brute-force affordability oracle knows nothing about priority.
static bool affordable(const LocalRuneCooldowns& cd,const LocalRuneTypes& types,
        const LocalRuneCost& cost) {
    const unsigned total=unsigned(cost[0])+cost[1]+cost[2];
    for(unsigned mask=0;mask<64;++mask) {
        if(unsigned(std::popcount(mask))!=total)continue;
        unsigned fixed[3]{},deaths=0;bool ready=true;
        for(unsigned i=0;i<6;++i)if(mask&(1u<<i)) {
            if(cd[i]){ready=false;break;}
            if(types[i]==Type::Death)++deaths;else ++fixed[uint8_t(types[i])];
        }
        if(ready&&fixed[0]<=cost[0]&&fixed[1]<=cost[1]&&fixed[2]<=cost[2]&&
                (cost[0]-fixed[0])+(cost[1]-fixed[1])+(cost[2]-fixed[2])==deaths)return true;
    }
    return false;
}
static void testSelection() {
    uint64_t cases=0;
    for(unsigned converted=0;converted<64;++converted) {
        auto types=kLocalBaseRuneTypes;
        for(unsigned i=0;i<6;++i)if(converted&(1u<<i))types[i]=Type::Death;
        for(unsigned cooling=0;cooling<64;++cooling) {
            LocalRuneCooldowns cd{};
            for(unsigned i=0;i<6;++i)if(cooling&(1u<<i))cd[i]=uint16_t(1+997*i);
            for(unsigned blood=0;blood<=6;++blood)for(unsigned unholy=0;unholy<=6-blood;++unholy)
                for(unsigned frost=0;frost<=6-blood-unholy;++frost) {
                    const LocalRuneCost cost{uint8_t(blood),uint8_t(unholy),uint8_t(frost)};
                    const auto before=cd;const auto beforeTypes=types;
                    const auto selected=selectLocalRunes(6,cd,cost,types);
                    assert(selected==referenceSelection(cd,types,cost));
                    assert(selected.has_value()==affordable(cd,types,cost));
                    assert(cd==before&&types==beforeTypes);++cases;
                }
        }
    }
    assert(cases==344064);
    auto types=kLocalBaseRuneTypes;types[0]=types[2]=Type::Death;
    LocalRuneCooldowns cd{};
    assert(selectLocalRunes(6,cd,{1,0,0},types)==uint8_t(2)); // native before Death
    cd[3]=1;
    assert(selectLocalRunes(6,cd,{0,1,0},types)==uint8_t(4)); // matching base before foreign Death
    cd[2]=1;
    assert(selectLocalRunes(6,cd,{0,1,0},types)==uint8_t(1)); // any Death as last resort
    types.fill(Type::Death);cd.fill(0);
    assert(selectLocalRunes(6,cd,{3,0,0},types)==uint8_t(7)); // type costs can exceed two with conversions
    assert(!selectLocalRunes(6,cd,{255,255,255},types));
    assert(!selectLocalRunes(1,cd,{1,0,0},types));
    assert(selectLocalRunes(1,cd,{0,0,0},types)==uint8_t(0));
    types[5]=Type(255);assert(!selectLocalRunes(6,cd,{0,0,0},types));
    types=kLocalBaseRuneTypes;cd[0]=10001;assert(!selectLocalRunes(6,cd,{0,0,0},types));
    // Generic current types (not just base/Death) still use CURRENT cost.
    types=kLocalBaseRuneTypes;types[0]=Type::Frost;cd.fill(0);cd[4]=cd[5]=1;
    assert(selectLocalRunes(6,cd,{0,0,1},types)==uint8_t(1));
    std::cout<<"PASS rune selection: 344064 exhaustive base/Death/readiness/cost states, independent affordability and pinned priority, atomic rejection\n";
}
static void testOwnership() {
    LocalRuneConversionState state;LocalRuneCooldowns cd{};LocalRuneGrace grace{};
    const LocalRuneConversionOwner temporary{0x100000001ull,false,true};
    const LocalRuneConversionOwner passive{0x200000001ull,true,true};
    cd[0]=2500;
    assert(applyLocalRuneConversion(6,cd,state,Type::Blood,Type::Death,99,temporary)==uint8_t(2));
    assert(state.types[0]==Type::Blood&&state.types[1]==Type::Death&&state.owners[1]==temporary);
    const auto untouched=state;
    assert(applyLocalRuneConversion(6,cd,state,Type::Unholy,Type::Death,0,passive)==uint8_t(0));
    assert(state==untouched);
    assert(!applyLocalRuneConversion(1,cd,state,Type::Unholy,Type::Death,1,passive));
    assert(!applyLocalRuneConversion(6,cd,state,Type(255),Type::Death,1,passive));
    assert(!applyLocalRuneConversion(6,cd,state,Type::Unholy,Type::Death,1,{}));
    assert(!applyLocalRuneConversion(6,cd,state,Type::Unholy,Type::Death,1,{temporary.effectToken,true,true}));
    assert(state==untouched);
    // Consumption cannot clear an active temporary aura; miss keeps type too.
    grace[1]=2500;
    auto spent=spendLocalConvertedRunes(cd,state,2,true,&grace);
    assert(spent&&!spent->exhaustedCount&&cd[1]==7750&&state==untouched&&grace[1]==2500);
    cd[1]=0;spent=spendLocalConvertedRunes(cd,state,2,false,&grace);
    assert(spent&&!spent->exhaustedCount&&cd[1]==1500&&state==untouched);
    const auto cooldownBefore=cd,graceBefore=grace;
    assert(removeLocalRuneConversion(state,temporary.effectToken)==2);
    assert(state==LocalRuneConversionState{}&&cd==cooldownBefore&&grace==graceBefore);
    assert(!removeLocalRuneConversion(state,temporary.effectToken));
    // Same spell ID, different application token: removing old must not undo new.
    cd.fill(0);
    assert(applyLocalRuneConversion(6,cd,state,Type::Blood,Type::Death,1,temporary)==1);
    assert(applyLocalRuneConversion(6,cd,state,Type::Death,Type::Death,1,passive)==1);
    assert(!removeLocalRuneConversion(state,temporary.effectToken)&&state.owners[0]==passive);
    assert(removeLocalRuneConversion(state,passive.effectToken)==1);
    // Passive CONVERT_RUNE expires after its last owned rune, not the first.
    assert(applyLocalRuneConversion(6,cd,state,Type::Blood,Type::Death,2,passive)==3);
    spent=spendLocalConvertedRunes(cd,state,1);
    assert(spent&&!spent->exhaustedCount&&state.types[0]==Type::Blood&&state.types[1]==Type::Death);
    spent=spendLocalConvertedRunes(cd,state,2);
    assert(spent&&spent->exhaustedCount==1&&spent->exhaustedEffects[0]==passive.effectToken);
    assert(state==LocalRuneConversionState{});
    // A proc talent is NOT a CONVERT_RUNE aura: do not request talent removal.
    cd.fill(0);const LocalRuneConversionOwner talent{3,true,false};
    assert(applyLocalRuneConversion(6,cd,state,Type::Frost,Type::Death,2,talent)==48);
    spent=spendLocalConvertedRunes(cd,state,48);
    assert(spent&&!spent->exhaustedCount&&state==LocalRuneConversionState{});
    // Ownerless Death rune is one-use; the reference only restores Death types.
    cd.fill(0);state.types[0]=Type::Death;
    spent=spendLocalConvertedRunes(cd,state,1,false);
    assert(spent&&state.types[0]==Type::Death&&cd[0]==1500);
    cd[0]=0;spent=spendLocalConvertedRunes(cd,state,1);
    assert(spent&&state.types[0]==Type::Blood);
    cd.fill(0);assert(applyLocalRuneConversion(6,cd,state,Type::Blood,Type::Frost,1,passive)==1);
    spent=spendLocalConvertedRunes(cd,state,1);
    assert(spent&&!spent->exhaustedCount&&state.types[0]==Type::Frost&&state.owners[0]==passive);
    assert(removeLocalRuneConversion(state,passive.effectToken)==1);
    // Invalid/obsolete selection is rejected BEFORE any mutation.
    const auto before=state;const auto beforeCd=cd;
    assert(!spendLocalConvertedRunes(cd,state,1)&&state==before&&cd==beforeCd);
    assert(!spendLocalConvertedRunes(cd,state,128)&&state==before&&cd==beforeCd);
    state.owners[0]={0,true,false};assert(!validLocalRuneConversions(state));
    assert(!spendLocalConvertedRunes(cd,state,0)&&cd==beforeCd);
    state={};state.owners[0]=passive;state.owners[1]={passive.effectToken,false,true};
    assert(!validLocalRuneConversions(state));
    std::cout<<"PASS rune conversion: ready/current types, bounded count, application identity, overlap removal, hit/miss, temporary retention and passive exhaustion\n";
}
static void testActivation() {
    LocalRuneCooldowns cd{9000,2000,8000,3000,7000,4000};LocalRuneGrace grace{100,200,300,400,500,600};
    auto types=kLocalBaseRuneTypes;types[0]=types[2]=Type::Death;
    assert(activateLocalRunesByType(6,cd,grace,types,Type::Death,0,true,Type::Blood)==1);
    assert(cd[0]==0&&cd[2]==8000&&grace[0]==1&&grace[2]==300);
    const auto before=cd,beforeGrace=grace;
    assert(!activateLocalRunesByType(1,cd,grace,types,Type::Death,1,true)&&cd==before&&grace==beforeGrace);
    assert(!activateLocalRunesByType(6,cd,grace,types,Type(4),1,true)&&cd==before&&grace==beforeGrace);
    assert(!activateLocalRunesByType(6,cd,grace,types,Type::Death,1,true,Type::Death)&&cd==before&&grace==beforeGrace);
    // Current Death on a foreign base is not eligible for Blood Tap.
    cd={9000,2000,8000,3000,7000,4000};types=kLocalBaseRuneTypes;types[2]=Type::Death;
    assert(activateLocalBloodTapRune(6,cd,grace,types,Type::Death,false)==2);
    assert(cd[0]==9000&&cd[1]==0&&cd[2]==8000&&grace[1]==0);
    // Fallback needs BOTH current Blood runes cooling, lowest CD, tie second.
    for(const auto pair:{LocalRuneCooldowns{100,9000},LocalRuneCooldowns{9000,100},LocalRuneCooldowns{4000,4000}}) {
        cd=pair;types=kLocalBaseRuneTypes;
        const uint8_t expected=pair[0]<pair[1]?1:2;
        assert(activateLocalBloodTapRune(6,cd,grace,types,Type::Death,true)==expected);
        assert(grace[expected==1?0:1]==1);
    }
    cd.fill(0);cd[1]=9000;
    assert(activateLocalBloodTapRune(6,cd,grace,types,Type::Death,true)==0&&cd[1]==9000);
    cd[0]=8000;types[0]=Type::Death;
    assert(activateLocalBloodTapRune(6,cd,grace,types,Type::Death,true)==1&&cd[1]==9000);
    // Conversion after activation uses first ready current Blood slot, NOT
    // necessarily the just-activated rune; another already-ready slot wins.
    cd.fill(0);cd[1]=9000;LocalRuneConversionState state;
    assert(activateLocalRunesByType(6,cd,grace,state.types,Type::Blood,1,true)==2);
    assert(applyLocalRuneConversion(6,cd,state,Type::Blood,Type::Death,1,{9,false,true})==1);
    // Empower: first current Blood + Unholy and ALL current Frost/Death.
    cd.fill(5000);types=kLocalBaseRuneTypes;types[1]=Type::Death;
    grace.fill(1000);cd[5]=0;
    assert(activateLocalEmpowerRunes(6,cd,grace,types,1,1,true)==23);
    assert((cd==LocalRuneCooldowns{0,0,0,5000,0,0}));
    assert((grace==LocalRuneGrace{1,1,1,1000,1,1000}));
    cd.fill(5000);types.fill(Type::Death);grace.fill(99);
    assert(activateLocalEmpowerRunes(6,cd,grace,types,1,1,false)==63);
    assert(cd==LocalRuneCooldowns{}&&grace==LocalRuneGrace{});
    const auto clean=cd,cleanGrace=grace;
    assert(!activateLocalEmpowerRunes(6,cd,grace,types,0,1,true)&&cd==clean&&grace==cleanGrace);
    cd[0]=10001;const auto invalid=cd;
    assert(!activateLocalEmpowerRunes(6,cd,grace,types,1,1,true)&&cd==invalid&&grace==cleanGrace);
    std::cout<<"PASS rune activation: current/base filter, zero count, Blood Tap fallback/tie/order and Empower Frost/Death/grace rules\n";
}
static void testProjection() {
    for(uint16_t packed=0;packed<4096;++packed) {
        const auto types=unpackLocalRuneTypes(packed);assert(types);
        assert(packLocalRuneTypes(*types)==packed);
        assert(validLocalPlayerRuneTypes(6,*types));
        assert(validLocalPlayerRuneTypes(1,*types)==(*types==kLocalBaseRuneTypes));
    }
    for(uint16_t high=1;high<16;++high)assert(!unpackLocalRuneTypes(uint16_t(high<<12)));
    auto types=kLocalBaseRuneTypes;types[0]=Type(255);assert(!packLocalRuneTypes(types));
    types=kLocalBaseRuneTypes;types[0]=types[1]=Type::Death;
    LocalRuneCooldowns cd{};LocalRuneGrace grace{};
    consumeLocalTypedRunes(cd,types,1,false);
    assert(cd[0]==1500&&types[0]==Type::Death);
    cd[0]=0;grace[0]=2500;consumeLocalTypedRunes(cd,types,1,true,&grace);
    assert(cd[0]==7750&&types[0]==Type::Blood&&types[1]==Type::Death);
    const auto before=cd;grace.fill(2500);resetLocalRuneSession(types,grace);
    assert(types==kLocalBaseRuneTypes&&grace==LocalRuneGrace{}&&cd==before);
    std::cout<<"PASS rune projection: all 4096 canonical type bitfields, reserved/class/type refusal, typed hit/miss and session reset without recharge refill\n";
}
int main(){testSelection();testOwnership();testActivation();testProjection();}
