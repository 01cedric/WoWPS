#pragma once
#include "game/local_spell_difficulty.hpp"
#include "game/local_gameplay.hpp"
#include "game/local_npc_spell_profiles.hpp"
#include "game/local_creature_invisibility.hpp"
#include "game/local_spell_corrections.hpp"
#include "pipeline/dbc_loader.hpp"
#include <algorithm>
#include <cstring>
#include <optional>
#include <string_view>
#include <type_traits>
#include <vector>

namespace wowee::game {
template<class Tables>
bool decodeLocalNpcSpell(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    if(d.id!=5401&&d.id!=11985)return false;
    const auto fail=[&](){d.unsupportedReason="Unreviewed NPC spell source profile";return false;};
    if(!t.ready||!t.spells||!t.casts||!t.ranges||row>=t.spells->getRecordCount()||t.spells->getUInt32(row,0)!=d.id)return fail();
    struct Column {uint16_t column;uint32_t lightning,fireball;};
    static constexpr Column columns[]={
#include "game/local_npc_spell_columns_generated.inc"
    };
    for(const auto& col:columns)if(t.spells->getUInt32(row,col.column)!=(d.id==5401?col.lightning:col.fireball))return fail();
    const bool lightning=d.id==5401;
    const auto cast=Tables::lookup(t.castIndex,lightning?5:14);
    const auto range=Tables::lookup(t.rangeIndex,lightning?4:5);
    const uint32_t castMs=lightning?2000:3000;
    const float maxRange=lightning?30.f:40.f;
    if(cast<0||range<0||t.casts->getUInt32(cast,1)!=castMs||t.casts->getInt32(cast,2)||t.casts->getUInt32(cast,3)!=castMs||
       t.ranges->getFloat(range,1)!=0||t.ranges->getFloat(range,2)!=0||t.ranges->getFloat(range,3)!=maxRange||
       t.ranges->getFloat(range,4)!=maxRange||t.ranges->getUInt32(range,5))return fail();
    d.clientSpell=true;d.npcOnly=true;d.allowableClasses=0;d.triggeredOnly=false;
    d.name=t.spells->getString(row,136);if(d.name.empty()||d.name.size()>96)d.name=lightning?"Lightning Bolt":"Fireball";
    d.iconId=t.spells->getUInt32(row,133);d.visualId=t.spells->getUInt32(row,131);
    d.schoolMask=lightning?8:4;d.sourceDamageClass=1;d.sourceRawCastTimeMs=d.castTimeMs=castMs;
    d.sourceNotAProc=false;d.sourceCantCrit=false;d.sourceCantReflect=false;d.sourceAlwaysHit=false;
    d.sourceProjectileSpeed=t.spells->getFloat(row,47);
    d.resourceType=0;d.mana=0;d.manaPercent=0;d.range=maxRange;d.minRange=0;
    d.damage=lightning?8:64;d.damageMax=lightning?12:86;
    d.damagePerLevel=t.spells->getFloat(row,77);d.baseLevel=lightning?5:20;d.maxLevel=0;
    d.directEffectSlot=0;d.cooldownCategory=lightning?2:0;d.cooldownMs=0;d.categoryCooldownMs=0;
    d.globalCooldownMs=lightning?0:1500;d.interruptFlags=lightning?9:15;
    // SPELL_PREVENTION_TYPE belongs to the spell being prevented, so a silence
    // on the caster can only suppress this cast if the column travels with it
    // (Spell::CheckCasterAuras, Spell.cpp:7167). This is a separate decode path
    // from decodeClientSpell, which is why it needs its own read; the generated
    // column table already pins column 214 to 1 for both rows.
    d.preventionType=uint8_t(t.spells->getUInt32(row,214));
    d.npcScales=d.npcCostScales=(t.spells->getUInt32(row,4)&0x80000u)!=0&&t.spells->getUInt32(row,39)>0;
    d.npcTargetShape=0;d.npcPositive=false;
    d.unsupportedReason.clear();return true;
}

/// Generic NPC-only spells named by the generated SmartAI script family. The
/// ordinary client decoder reads every column and, for a creature caster,
/// decodeCreatureEffects admits the shapes the generator admits (one enemy,
/// the caster, areas, cones, chains; damage, weapon, leech, heal, interrupt,
/// knockback and the aura kinds listed there). A cost is admitted only in mana
/// (POWER_MANA), which the creature pays from its own pool.
template<class Tables>
bool decodeLocalNpcGenericSpell(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    d.clientSpell=true;
    if(!decodeClientSpell(t,row,d,true) || !d.unsupportedReason.empty())return false;
    // 2.51: the corrected row, as decodeClientSpell(creatureCaster) reads it.
    const uint32_t correctedId=t.spells->getUInt32(row,0);
    const auto u=[&](uint32_t c){return localCorrectedSpellColumn(correctedId,c,[&](uint32_t col){return t.spells->getUInt32(row,col);});};
    if((d.mana||d.manaPercent)&&((u(41)!=0&&!d.npcHealthCost&&!d.npcEmptyPoolCost)||(u(5)&0x2u))){d.unsupportedReason="Unsupported NPC spell power";return false;}
    if(d.sourceDamageClass>3||d.snarePercent||d.controlProfile||d.dispelProfile||d.buffArmor||d.buffHealth||d.buffAbsorb||d.formId||d.chainTargets>1){
        d.unsupportedReason="Unsupported NPC spell shape";return false;
    }
    // 2.39: the player-side Arcane Explosion profile (areaRadius) of a mage
    // creature's rank; the creature area lives in npcAreaRadius.
    d.areaRadius=0;
    d.npcOnly=true;d.allowableClasses=0;d.triggeredOnly=false;d.resourceType=0;
    // Player-side cost modifiers never apply to a creature caster; the flat and
    // percent columns are read raw and scaled by localNpcSpellManaCost.
    d.mana=u(42);d.manaPercent=u(204);
    d.preventionType=uint8_t(u(214));
    d.npcScales=d.npcCostScales=(u(4)&0x80000u)!=0&&u(39)>0;
    d.npcCastableWhileDead=(u(4)&0x100000u)!=0;
    d.npcNoRedirect=(u(4)&(0x10u|0x20000000u))||(u(5)&0x8u);
    return true;
}

/// 2.59: a spell whose flat rage / focus / energy cost (no percentage, no
/// USE_ALL_MANA, no SCALES_WITH_CREATURE_LEVEL) a creature's empty pool never
/// meets: every untriggered cast fails Spell::CheckPower before any effect, so
/// only the name, the range SmartScript measures and the silence prevention
/// type are carried. The generator admits it on untriggered flagless
/// SMART_ACTION_CAST rows alone (power_stub) and lists it when spell_blocker
/// refuses the spell (local_npc_power_stubs_generated.inc).
/// 2.59: the generator's power stubs (sorted spell ids).
inline bool localNpcPowerStubSpell(uint32_t spell) {
    static constexpr uint32_t stubs[]={
#include "game/local_npc_power_stubs_generated.inc"
    };
    return std::binary_search(std::begin(stubs),std::end(stubs),spell);
}

template<class Tables>
bool decodeLocalNpcPowerStub(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    const uint32_t correctedId=t.spells->getUInt32(row,0);
    const auto u=[&](uint32_t c){return localCorrectedSpellColumn(correctedId,c,[&](uint32_t col){return t.spells->getUInt32(row,col);});};
    // P14 or CasterAuraState AURA_STATE_HUNTER_PARRY (7), which a creature (no hunter class) never holds: every untriggered cast
    // fails Spell::CheckCast's SPELL_FAILED_CASTER_AURASTATE (the generator's power_stub; Cheap Shot 31819).
    if(u(20)!=7&&(!(u(41)==1||u(41)==2||u(41)==3||u(41)==6)||!u(42)||u(204)||(u(5)&0x2u)||(u(4)&0x80000u)))return false; // 3.19: runic power (6)
    const auto rangeRow=Tables::lookup(t.rangeIndex,u(46));
    if(rangeRow<0)return false;
    const float minRange=t.ranges->getFloat(rangeRow,1),range=t.ranges->getFloat(rangeRow,3);
    const uint32_t rangeFlags=t.ranges->getUInt32(rangeRow,5);
    if(rangeFlags>2||!std::isfinite(range)||!std::isfinite(minRange)||minRange<0||range<minRange||range>50000.f)return false;
    LocalSpellDefinition stub;stub.id=d.id;stub.clientSpell=true;stub.npcOnly=true;stub.allowableClasses=0;stub.triggeredOnly=false;
    const auto name=t.spells->getString(row,136);if(!name.empty()&&name.size()<=96)stub.name=name;
    stub.iconId=u(133);stub.resourceType=0;stub.mana=u(42);stub.manaPercent=0;
    stub.range=range;stub.minRange=minRange;stub.sourceRangeFlags=uint8_t(rangeFlags);
    stub.preventionType=uint8_t(u(214));stub.npcTargetShape=0;stub.npcPositive=false;
    stub.npcEmptyPoolCost=true;stub.npcPowerStub=true;
    d=std::move(stub);return true;
}

/// 2.64: the serverside spells (AzerothCore spell_dbc) the creature caster
/// reads, as a Spell.dbc-shaped table. The reference's sSpellStore gains
/// these rows from the database (DBCDatabaseLoader::Load) where the client
/// file has no record; unloaded format columns and strings other than the
/// enUS name are zero. Only the rows the generator's profiles reach are
/// carried (local_npc_serverside_spells_generated.inc).
inline constexpr uint32_t kLocalServersideSpellData[]={
#include "game/local_npc_serverside_spells_generated.inc"
};
struct LocalServersideSpellName {uint32_t id;const char* name;};
inline constexpr LocalServersideSpellName kLocalServersideSpellNames[]={
#include "game/local_npc_serverside_spell_names_generated.inc"
};
inline const pipeline::DBCFile& localServersideSpells() {
    static const pipeline::DBCFile table=[]{
        constexpr uint32_t kFields=234;
        std::vector<std::vector<uint32_t>> rows;
        std::string strings(1,'\0');
        for(size_t i=0;i<std::size(kLocalServersideSpellData)&&kLocalServersideSpellData[i]!=0xffffffffu;) {
            std::vector<uint32_t> row(kFields,0);row[0]=kLocalServersideSpellData[i];
            const uint32_t count=kLocalServersideSpellData[i+1];i+=2;
            for(uint32_t k=0;k<count;++k,i+=2)if(kLocalServersideSpellData[i]<kFields)row[kLocalServersideSpellData[i]]=kLocalServersideSpellData[i+1];
            for(const auto& n:kLocalServersideSpellNames)if(n.id==row[0]&&n.name[0]){row[136]=uint32_t(strings.size());strings.append(n.name);strings.push_back('\0');}
            rows.push_back(std::move(row));
        }
        pipeline::DBCFile out;
        std::vector<uint8_t> bytes(20+rows.size()*kFields*4+strings.size());
        const uint32_t header[4]={uint32_t(rows.size()),kFields,kFields*4,uint32_t(strings.size())};
        std::memcpy(bytes.data(),"WDBC",4);std::memcpy(bytes.data()+4,header,sizeof header);
        for(size_t r=0;r<rows.size();++r)std::memcpy(bytes.data()+20+r*kFields*4,rows[r].data(),kFields*4);
        std::memcpy(bytes.data()+20+rows.size()*kFields*4,strings.data(),strings.size());
        if(!out.load(bytes))return pipeline::DBCFile{};
        return out;
    }();
    return table;
}
/// P14 a serverside spell (spell_dbc) carried here whose Effect_1..3 columns (71-73) are all zero: the generator's
/// effectless_spell (the Summon Fire 42686 Burn 42685 force-casts).
inline bool localServersideSpellEffectless(uint32_t id) {
    for(size_t i=0;i<std::size(kLocalServersideSpellData)&&kLocalServersideSpellData[i]!=0xffffffffu;) {
        const uint32_t spell=kLocalServersideSpellData[i],count=kLocalServersideSpellData[i+1];i+=2;
        bool effect=false;
        for(uint32_t k=0;k<count;++k,i+=2)if(kLocalServersideSpellData[i]>=71&&kLocalServersideSpellData[i]<=73)effect=true;
        if(spell==id)return !effect;
    }
    return false;
}

/// 2.64: the tables to decode `id` from: the client's when Spell.dbc holds it,
/// otherwise a copy whose spell table is the serverside overlay (built once
/// into `overlay`). Returns null when neither has the spell.
template<class Tables>
const Tables* localNpcSpellSource(const Tables& t,std::optional<Tables>& overlay,uint32_t id,int32_t& row) {
    row=Tables::lookup(t.spellIndex,id);
    if(row>=0)return &t;
    // Only tables over DBCFile records carry the overlay (a test's own
    // table type reads its rows alone).
    if constexpr(!std::is_same_v<std::remove_cv_t<std::remove_pointer_t<decltype(t.spells)>>,pipeline::DBCFile>)return nullptr;
    else {
    const auto& server=localServersideSpells();
    if(!server.isLoaded()||!server.getRecordCount())return nullptr;
    if(!overlay) {
        overlay.emplace(t);overlay->spells=&server;overlay->spellIndex.clear();
        for(uint32_t r=0;r<server.getRecordCount();++r)overlay->spellIndex.emplace_back(server.getUInt32(r,0),r);
        std::sort(overlay->spellIndex.begin(),overlay->spellIndex.end());
    }
    row=Tables::lookup(overlay->spellIndex,id);
    return row>=0?&*overlay:nullptr;
    }
}

/// 2.65: the id of a spell's caster part.
inline constexpr uint32_t kLocalNpcCasterPartBit=0x40000000u;
/// 4.1128 the audit's sink for the creature spells the decoder refused (id, reason); unset in the game.
inline std::vector<std::pair<uint32_t,std::string>>* localNpcImportRefusals=nullptr;
// kLocalNpcClassVariantBit (local_gameplay.hpp): the creature reading of a class spell id (4.1123).

/// 2.65: the generator's caster_part_masks - the effects on the caster (a
/// SELF target pair, or APPLY_AREA_AURA_PARTY) against the rest; false
/// without both sides, for a channel, or when a correction edits an effect
/// type column.
template<class Tables>
bool localNpcCasterPartMasks(const Tables& t,uint32_t row,uint8_t& other,uint8_t& caster,bool* hostileTriggersOnly=nullptr) {
    const uint32_t id=t.spells->getUInt32(row,0);
    const auto u=[&](uint32_t c){return localCorrectedSpellColumn(id,c,[&](uint32_t col){return t.spells->getUInt32(row,col);});};
    other=caster=0;
    uint8_t hostileTriggers=0;
    for(uint32_t k=0;k<3;++k) {
        const uint32_t effect=u(71+k);if(!effect)continue;
        const uint32_t a=u(86+k),b=u(89+k);
        // the generator's hostile_self_trigger: a TRIGGER_SPELL at the caster whose triggered spell lands only
        // on the enemies around its caster (every effect at 22 / 15) is the hostile side (Balnazzar Transform 17288).
        bool hostileTrigger=false;
        if(effect==64&&a==1&&b==0) {
            const int32_t tr=Tables::lookup(t.spellIndex,u(116+k));
            if(tr>=0) {
                bool any=false,all=true;
                for(uint32_t q=0;q<3;++q) {
                    if(!t.spells->getUInt32(uint32_t(tr),71+q))continue;
                    any=true;
                    if(t.spells->getUInt32(uint32_t(tr),86+q)!=22||t.spells->getUInt32(uint32_t(tr),89+q)!=15)all=false;
                }
                hostileTrigger=any&&all;
            }
        }
        if(hostileTrigger)hostileTriggers|=uint8_t(1u<<k);
        const bool self=!hostileTrigger&&(effect==35||effect==65||effect==128/* 4.1485 */||(b==0&&(a==1||a==21||a==20||a==33||a==45)));
        (self?caster:other)|=uint8_t(1u<<k);
    }
    if(hostileTriggersOnly)*hostileTriggersOnly=other&&other==hostileTriggers;
    // 3.29: a channel splits too (its caster part leaves with the channel).
    if(!caster||!other)return false;
    // P14 a correction that only clears an effect (Effect = 0: Life Burst 57143's first) splits as the corrected row does.
    for(const auto& c:kLocalSpellCorrections)if(c.spell==id&&((c.column>=71&&c.column<=73&&!(c.op==0&&c.value==0))||(c.op==3&&c.value>=71&&c.value<=73)))return false;
    return true;
}

/// 4.1124 the generator's ally_area_part_masks - the effects at the allies around
/// the caster (TARGET_SRC_CASTER + TARGET_UNIT_SRC_AREA_ALLY, 22 / 30) against the rest.
template<class Tables>
bool localNpcAllyAreaPartMasks(const Tables& t,uint32_t row,uint8_t& other,uint8_t& ally) {
    const uint32_t id=t.spells->getUInt32(row,0);
    const auto u=[&](uint32_t c){return localCorrectedSpellColumn(id,c,[&](uint32_t col){return t.spells->getUInt32(row,col);});};
    other=ally=0;
    for(uint32_t k=0;k<3;++k) {
        if(!u(71+k))continue;
        (u(86+k)==22&&u(89+k)==30?ally:other)|=uint8_t(1u<<k);
    }
    if(!ally||!other)return false;
    for(const auto& c:kLocalSpellCorrections)if(c.spell==id&&((c.column>=71&&c.column<=73)||(c.op==3&&c.value>=71&&c.value<=73)))return false;
    return true;
}

/// 4.1125 the generator's chain_part_masks - the chained effects (EffectChainTarget
/// above one) against the effects at the primary target alone.
template<class Tables>
bool localNpcChainPartMasks(const Tables& t,uint32_t row,uint8_t& other,uint8_t& chained) {
    const uint32_t id=t.spells->getUInt32(row,0);
    const auto u=[&](uint32_t c){return localCorrectedSpellColumn(id,c,[&](uint32_t col){return t.spells->getUInt32(row,col);});};
    other=chained=0;
    for(uint32_t k=0;k<3;++k) {
        if(!u(71+k))continue;
        (u(104+k)>1?chained:other)|=uint8_t(1u<<k);
    }
    if(!chained||!other)return false;
    for(const auto& c:kLocalSpellCorrections)if(c.spell==id&&((c.column>=71&&c.column<=73)||(c.column>=104&&c.column<=106)||(c.op==3&&c.value>=71&&c.value<=73)))return false;
    return true;
}

/// 2.65: a one-row Spell.dbc image of `row` keeping only the effects of
/// `keep` (the enUS name carried; other strings empty).
template<class Tables>
pipeline::DBCFile localNpcMaskedSpellRow(const Tables& t,uint32_t row,uint8_t keep,bool unchain=false) {
    constexpr uint32_t kFields=234;
    std::vector<uint32_t> fields(kFields);
    for(uint32_t c=0;c<kFields;++c)fields[c]=t.spells->getUInt32(row,c);
    const std::string name=t.spells->getString(row,136);
    for(uint32_t c=136;c<=203;++c)fields[c]=0; // the string and locale columns
    for(uint32_t k=0;k<3;++k)if(!(keep>>k&1))fields[71+k]=0;
    if(unchain)for(uint32_t k=0;k<3;++k)fields[104+k]=0; // 4.1125 EffectChainTarget: the primary target alone
    std::string strings(1,'\0');
    if(!name.empty()){fields[136]=uint32_t(strings.size());strings+=name;strings.push_back('\0');}
    std::vector<uint8_t> bytes(20+kFields*4+strings.size());
    const uint32_t header[4]={1,kFields,kFields*4,uint32_t(strings.size())};
    std::memcpy(bytes.data(),"WDBC",4);std::memcpy(bytes.data()+4,header,sizeof header);
    std::memcpy(bytes.data()+20,fields.data(),kFields*4);std::memcpy(bytes.data()+20+kFields*4,strings.data(),strings.size());
    pipeline::DBCFile out;if(!out.load(bytes))return pipeline::DBCFile{};
    return out;
}

template<class Tables>
size_t importLocalNpcSpells(const Tables& t,std::vector<LocalSpellDefinition>& spells) {
    if(!t.ready)return 0;
    std::vector<uint32_t> ids;
    for(const auto& profile:kLocalNpcSpellProfiles)if(profile.spellId())ids.push_back(profile.spellId());
    for(const auto& profile:kLocalNpcSmartLists)if(profile.spellId())ids.push_back(profile.spellId());
    // P14 SMART_ACTION_CROSS_CAST's spell (action_param1): the casters the row selects cast it (the runtime's npcResolveSpell(a1)) -
    // Bailey's Knockback 15 54899 by Bellinger.
    for(const auto& profile:kLocalNpcSpellProfiles)if(profile.action==kLocalSmartActionCrossCast&&profile.a1)ids.push_back(profile.a1);
    for(const auto& profile:kLocalNpcSmartLists)if(profile.action==kLocalSmartActionCrossCast&&profile.a1)ids.push_back(profile.a1);
    // the object scripts' INVOKER_CAST spells.
    // and their own CAST spells.
    for(const auto& profile:kLocalGoSmartProfiles)if((profile.action==kLocalSmartActionInvokerCast||profile.action==kLocalSmartActionCast)&&profile.spellId())ids.push_back(profile.spellId());
    for(const auto& profile:kLocalGoSmartLists)if((profile.action==kLocalSmartActionInvokerCast||profile.action==kLocalSmartActionCast)&&profile.spellId())ids.push_back(profile.spellId());
    // 2.41: the trap spells of the summoned objects.
    for(const auto id:kLocalNpcObjectSpells)if(id&&id!=0xffffffffu)ids.push_back(id);
    // 3.03: the spells of the ported C++ creature scripts.
    for(const auto id:kLocalCreaturePortSpells)if(id&&id!=0xffffffffu)ids.push_back(id);
    for(const auto& row:kLocalCreatureAddonAuras)for(const auto id:row.spells)if(id)ids.push_back(id); // 4.1324 the addon auras
    // the spells a SPELL_LINK_HIT row makes the unit hit cast on itself (its own cast, not a trigger).
    for(size_t i=0,n=ids.size();i<n;++i)if(const auto* links=localNpcHitLinks(ids[i]))for(const auto e:*links)if(e>0)ids.push_back(uint32_t(e));
    ids.push_back(1604); // 4.988 Dazed, Unit::AttackerStateUpdate's hit from behind
    // the summon a SPELLCASTER object's use has the user cast (the Bloodstained Stone's Arthas 2 61622: Prince Arthas
    // Menethil and event 20723 - src/game/local_gameplay.cpp, generate_npc_spell_profiles.py SPELLCASTER_EVENT_SUMMONS).
    ids.push_back(61622);
    // spell_item_mind_control_cap's backfire - the struck creature casts Gnomish Mind Control Cap 13181 (MOD_CHARM)
    // at the cap's user (src/game/local_gameplay.cpp's item use).
    ids.push_back(13181);
    ids.push_back(26740); // P4 spell_item_mind_amplify_dish's backfire: the creature's AOE_CHARM 26740 at the dish's user
    // the SpellDifficulty.dbc variants a heroic or 25-player instance casts instead.
    for(size_t i=0,n=ids.size();i<n;++i)if(const auto* row=localSpellDifficulty(ids[i]))for(const auto v:row->variants)if(v)ids.push_back(v);
    std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
    size_t retained=0;
    // Spells triggered by an installed spell (SPELL_EFFECT_TRIGGER_SPELL,
    // SPELL_AURA_PERIODIC_TRIGGER_SPELL) are decoded after it; they may not
    // trigger further.
    std::vector<uint32_t> triggered,procs,nested; // 4.1785 nested: a triggered spell's own point trigger
    // P14 ticked: the spells a triggered hostile periodic trigger aura ticks (the character's own cast at its allies,
    // decoded last); holderTicks: those auras, kept only when their ticked spell is that harm-on-allies shape.
    std::vector<uint32_t> ticked;std::set<uint32_t> holderTicks;
    bool procTriggered=false;
    std::optional<Tables> overlay;
    bool nestedPass=false; // 4.1785
    const auto decodeOne=[&](uint32_t id,bool isTriggered) {
        // Never replace an ordinary class spell with an NPC-only definition: 4.1123 a creature's cast of one is
        // its own reading beside it, kLocalNpcClassVariantBit | id (npcVariantOf the class id) - the runtime's
        // npcResolveSpell takes it for the creature's rows, the views show the class id.
        bool variant=false;
        if(const auto existing=std::find_if(spells.begin(),spells.end(),[&](const auto& d){return d.id==id;});existing!=spells.end()) {
            if(existing->npcOnly||(id&kLocalNpcClassVariantBit)||
               std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==(kLocalNpcClassVariantBit|id);}))return;
            variant=true;
        }
        int32_t row=-1;
        // 2.64: a spell Spell.dbc lacks is read from the serverside overlay.
        const Tables* source=localNpcSpellSource(t,overlay,id,row);
        if(!source||row<0||spells.size()>=kLocalMaxSpellDefinitions)return;
        const Tables& s=*source;
        LocalSpellDefinition d;d.id=id;
        // The two originally reviewed rows keep their column-pinned decoder.
        bool ok=false;
        if(id==5401||id==11985)ok=decodeLocalNpcSpell(s,uint32_t(row),d);
        else if constexpr(requires{t.durations;t.durationIndex;}) {
            // 2.59: a generator power stub (a profiled spell, never a triggered
            // one) is carried as the stub alone; its effects are never read.
            if(!isTriggered&&localNpcPowerStubSpell(id))ok=decodeLocalNpcPowerStub(s,uint32_t(row),d);
            else ok=decodeLocalNpcGenericSpell(s,uint32_t(row),d);
        }
        // 2.65: a spell refused whole may split into its hostile part and the
        // part on the caster (the generator's spell_blocker): both decode on
        // their own, the caster part a positive self cast that triggers and
        // summons nothing (3.29: its own aura may tick a triggered spell), the
        // hostile part not positive.
        LocalSpellDefinition casterPart;
        if(!ok&&id!=5401&&id!=11985&&!(!isTriggered&&localNpcPowerStubSpell(id))) {
            if constexpr(requires{t.durations;t.durationIndex;}&&std::is_same_v<std::remove_cv_t<std::remove_pointer_t<decltype(t.spells)>>,pipeline::DBCFile>) {
                uint8_t other=0,caster=0;bool hostileTriggersOnly=false;
                if(localNpcCasterPartMasks(s,uint32_t(row),other,caster,&hostileTriggersOnly)) {
                    const auto partRow=localNpcMaskedSpellRow(s,uint32_t(row),caster),mainRow=localNpcMaskedSpellRow(s,uint32_t(row),other);
                    Tables partTables=s,mainTables=s;
                    partTables.spells=&partRow;partTables.spellIndex.assign(1,{id,0u});
                    mainTables.spells=&mainRow;mainTables.spellIndex.assign(1,{id,0u});
                    LocalSpellDefinition part;part.id=id;LocalSpellDefinition main;main.id=id;
                    // a hostile part of only self triggers of a spell on the enemies around the caster decodes as the
                    // self trigger it is (the creature casts the triggered spell, which keeps its own caster-centred area).
                    if(partRow.isLoaded()&&mainRow.isLoaded()&&decodeLocalNpcGenericSpell(partTables,0,part)&&decodeLocalNpcGenericSpell(mainTables,0,main)&&
                       part.npcPositive&&part.npcTargetShape==1&&(!main.npcPositive||(hostileTriggersOnly&&main.npcTriggerSpellId&&main.npcTargetShape==1)||main.npcTargetShape==5/* P14 the allies around the caster */)&&!part.npcTriggerSpellId&&
                       !part.npcProcSpellId&&!part.npcProcDamage.set&&!part.npcForceCastSpellId&&!part.npcSummonEntry&&!part.npcSummonObjectEntry&&!part.npcGroundAura) {
                        part.id=kLocalNpcCasterPartBit|id;part.npcCasterPartOf=id;
                        main.npcCasterPartSpellId=part.id;
                        main.npcAreaAuraRadius=part.npcAreaAuraRadius; // 4.1101
                        main.npcOwnerAreaAuraRadius=part.npcOwnerAreaAuraRadius; // 4.1443
                        d=std::move(main);casterPart=std::move(part);ok=true;
                    }
                } else if(localNpcAllyAreaPartMasks(s,uint32_t(row),other,caster)) {
                    // the heal of the allies around the caster beside the hostile part:
                    // the part lands on each of them with the hit (npcSpellEffects).
                    const auto partRow=localNpcMaskedSpellRow(s,uint32_t(row),caster),mainRow=localNpcMaskedSpellRow(s,uint32_t(row),other);
                    Tables partTables=s,mainTables=s;
                    partTables.spells=&partRow;partTables.spellIndex.assign(1,{id,0u});
                    mainTables.spells=&mainRow;mainTables.spellIndex.assign(1,{id,0u});
                    LocalSpellDefinition part;part.id=id;LocalSpellDefinition main;main.id=id;
                    if(partRow.isLoaded()&&mainRow.isLoaded()&&decodeLocalNpcGenericSpell(partTables,0,part)&&decodeLocalNpcGenericSpell(mainTables,0,main)&&
                       part.npcPositive&&part.npcTargetShape==5&&!main.npcPositive&&(part.npcHealAmount.set||part.npcHealPct.set)&&
                       !part.npcTriggerSpellId&&!part.npcPeriodicTriggerSpellId&&!part.npcSummonEntry&&!part.npcGroundAura) {
                        part.id=kLocalNpcCasterPartBit|id;part.npcCasterPartOf=id;
                        main.npcCasterPartSpellId=part.id;
                        d=std::move(main);casterPart=std::move(part);ok=true;
                    }
                } else if(localNpcChainPartMasks(s,uint32_t(row),other,caster)) {
                    // Spell::SelectImplicitChainTargets runs per effect: an effect
                    // without EffectChainTarget reaches the primary target alone (Wing Clip-like
                    // auras beside a chained strike, 33480). The spell unchained lands on the
                    // primary target, its chained effects alone on the following chain targets.
                    const auto partRow=localNpcMaskedSpellRow(s,uint32_t(row),caster),mainRow=localNpcMaskedSpellRow(s,uint32_t(row),7,true);
                    Tables partTables=s,mainTables=s;
                    partTables.spells=&partRow;partTables.spellIndex.assign(1,{id,0u});
                    mainTables.spells=&mainRow;mainTables.spellIndex.assign(1,{id,0u});
                    LocalSpellDefinition part;part.id=id;LocalSpellDefinition main;main.id=id;
                    if(partRow.isLoaded()&&mainRow.isLoaded()&&decodeLocalNpcGenericSpell(partTables,0,part)&&decodeLocalNpcGenericSpell(mainTables,0,main)&&
                       main.npcTargetShape==0&&!main.npcPositive&&!main.npcChainTargets&&part.npcTargetShape==0&&!part.npcPositive&&part.npcChainTargets>1&&
                       !part.npcTriggerSpellId&&!part.npcPeriodicTriggerSpellId&&!part.npcCasterPartSpellId) {
                        part.id=kLocalNpcChainPartBit|id;
                        main.npcChainPartSpellId=part.id;
                        main.npcChainTargets=part.npcChainTargets;main.npcChainMultiplier=part.npcChainMultiplier;
                        d=std::move(main);casterPart=std::move(part);ok=true;
                    }
                }
            }
        }
        // P14 a triggered spell (a creature proc's trigger) that is a hostile periodic trigger aura and nothing that triggers
        // besides: its ticks are the character's own cast at its allies (the runtime's npcSpellUsable depth-1 rule, the
        // generator's proc_periodic) - Brood Power: Bronze 22291 -> 22311. The ticked spell is decoded last (ticked) and the
        // aura dropped below unless it decodes as the harm-on-allies shape.
        // P14 f7 a SPELL_LINK_AURA self link (localNpcAuraLink) is the spell's linked aura, as aura 284's.
        if(ok&&!isTriggered&&!d.npcLinkedSpellId)d.npcLinkedSpellId=localNpcAuraLink(id);
        const bool holderTick=ok&&isTriggered&&d.npcPeriodicTriggerSpellId&&!d.npcPositive&&d.npcTargetShape==0&&!d.npcTriggerSpellId&&!d.npcTriggerSpellId2&&!d.npcTriggerSpellId3&&
            !d.npcCasterTriggerSpellId&&!d.npcPeriodicTriggerSpellId2&&!d.npcLinkedSpellId&&!casterPart.id;
        if(ok&&isTriggered&&!holderTick&&(d.npcTriggerSpellId||d.npcTriggerSpellId2||d.npcTriggerSpellId3||d.npcCasterTriggerSpellId/* 4.1721 */||d.npcPeriodicTriggerSpellId||d.npcPeriodicTriggerSpellId2||d.npcLinkedSpellId||casterPart.npcPeriodicTriggerSpellId)){d.unsupportedReason="A triggered creature spell may not trigger further";ok=false;}
        // 3.04: a triggered buff on its caster may carry a proc trigger
        // (Bloodthirst 30474 -> 30475 -> 30476); the proc's spell is decoded
        // last and may not trigger further (the generator's spell_blocker).
        const bool selfProc=isTriggered&&!procTriggered&&d.npcProcSpellId&&d.npcPositive&&d.npcTargetShape==1;
        if(ok&&isTriggered&&((d.npcProcSpellId&&!selfProc)||d.npcForceCastSpellId||(d.npcDestTriggerSpellId&&(!d.npcDestTriggerDest||nestedPass))/* 4.1785 one point trigger level */||d.npcPlayerProcTriggerSpellId||d.npcPlayerProcAllyHarmSpellId/* P14 */||d.npcSeedDetonationSpellId||(d.npcPlayerProcSelfCastSpellId&&d.npcPlayerProcSelfCastSpellId!=d.id)/* P14 the holder's plague recast at itself */||(d.npcRemovalSelfCastSpellId&&d.npcRemovalSelfCastSpellId!=d.id)/* P14 Blight 69604 again */||d.npcMaxStackSpellId||d.npcCleaveSpellId||d.npcDamageHealSpellId||d.npcStackCastSpellId||d.npcManaBelowCastSpellId||d.npcSelfCastCount||d.npcListCastMode/* 4.1583 */||d.npcPlayerDamageMirrorSpellId/* 4.1717 */)){d.unsupportedReason="A triggered creature spell may not trigger further";ok=false;}
        if(ok) {
            if(d.npcTriggerSpellId)triggered.push_back(d.npcTriggerSpellId);
            if(d.npcTriggerSpellId2)triggered.push_back(d.npcTriggerSpellId2); // 3.30
            if(d.npcTriggerSpellId3)triggered.push_back(d.npcTriggerSpellId3); // F4r3
            if(d.npcCasterTriggerSpellId)triggered.push_back(d.npcCasterTriggerSpellId); // 4.1721
            if(d.npcPlayerProcTriggerSpellId)triggered.push_back(d.npcPlayerProcTriggerSpellId); // 3.15: the character's melee proc (Shadow of Ebonroc)
            if(d.npcPlayerProcAllyHarmSpellId)triggered.push_back(d.npcPlayerProcAllyHarmSpellId); // P14 the character's proc at its allies (Mark of Darkness)
            if(d.npcDestTriggerSpellId)(isTriggered?nested:triggered).push_back(d.npcDestTriggerSpellId); // 2.92 (4.1785 a triggered spell's point trigger: nested)
            if(d.npcPeriodicTriggerSpellId){if(holderTick){ticked.push_back(d.npcPeriodicTriggerSpellId);holderTicks.insert(d.id);}else triggered.push_back(d.npcPeriodicTriggerSpellId);}
            if(d.npcPeriodicTriggerSpellId2)triggered.push_back(d.npcPeriodicTriggerSpellId2); // 4.1454
            if(d.npcAllyCountAuraId)(isTriggered?nested:triggered).push_back(d.npcAllyCountAuraId); // P14 the ally-count aura (Rally 75416)
            if(d.npcStackBlastSpellId)(isTriggered?nested:triggered).push_back(d.npcStackBlastSpellId); // P14 Overcharged Blast 64219
            for(const uint32_t more:d.npcSelfCastSpells)if(more)triggered.push_back(more); // 4.1454 the self-cast list
            for(const uint32_t more:d.npcListCastSpells)if(more)triggered.push_back(more); // 4.1583 the list cast picks
            if(d.npcLinkedSpellId)triggered.push_back(d.npcLinkedSpellId); // 3.05
            if(d.npcProcSpellId)(selfProc?procs:triggered).push_back(d.npcProcSpellId);
            if(d.npcForceCastSpellId)triggered.push_back(d.npcForceCastSpellId);
            if(d.npcSeedDetonationSpellId)triggered.push_back(d.npcSeedDetonationSpellId); // 3.27 the seed's detonation
            if(d.npcPlayerDamageMirrorSpellId)triggered.push_back(d.npcPlayerDamageMirrorSpellId); // 4.1717 Soul Deflection's damage
            // the mechanisms' spells (local_npc_spell_mechanisms.inc): the holder's self-cast proc, the removal and
            // full-stack casts at the holder, the cleave's extra attack.
            for(const uint32_t more:{d.npcPlayerProcSelfCastSpellId,d.npcRemovalSelfCastSpellId,d.npcMaxStackSpellId,d.npcCleaveSpellId,d.npcDamageHealSpellId/* 4.1454 */,d.npcStackCastSpellId/* 4.1470 */,d.npcRemovalCasterSpellId/* 4.1479 */,d.npcManaBelowCastSpellId/* 4.1482 */})if(more)triggered.push_back(more);
            if(casterPart.npcPeriodicTriggerSpellId)triggered.push_back(casterPart.npcPeriodicTriggerSpellId); // 3.29 the caster part's own aura tick (Landslide)
            if(variant){d.npcVariantOf=id;d.id=kLocalNpcClassVariantBit|id;if(casterPart.id)casterPart.npcVariantOf=id;} // 4.1123
            spells.push_back(std::move(d));++retained;
            if(casterPart.id&&spells.size()<kLocalMaxSpellDefinitions)spells.push_back(std::move(casterPart));
        } else if(localNpcImportRefusals)localNpcImportRefusals->push_back({id,d.unsupportedReason});
    };
    for(uint32_t id:ids)decodeOne(id,false);
    std::sort(triggered.begin(),triggered.end());triggered.erase(std::unique(triggered.begin(),triggered.end()),triggered.end());
    for(uint32_t id:triggered)decodeOne(id,true);
    // the areas a triggered spell's point trigger casts (a periodic tick's TRIGGER_MISSILE at a point beside the
    // caster): decoded as triggered spells that may not trigger further.
    std::sort(nested.begin(),nested.end());nested.erase(std::unique(nested.begin(),nested.end()),nested.end());
    nestedPass=true;
    for(uint32_t id:std::vector<uint32_t>(nested))decodeOne(id,true);
    std::sort(procs.begin(),procs.end());procs.erase(std::unique(procs.begin(),procs.end()),procs.end());
    procTriggered=true;
    for(uint32_t id:procs)decodeOne(id,true);
    // P14 the spells the triggered hostile periodic trigger auras tick; an aura whose ticked spell is not the harm-on-allies
    // shape (7) triggers further than the runtime carries and is dropped.
    std::sort(ticked.begin(),ticked.end());ticked.erase(std::unique(ticked.begin(),ticked.end()),ticked.end());
    for(uint32_t id:std::vector<uint32_t>(ticked))decodeOne(id,true);
    if(!holderTicks.empty()) {
        std::set<uint32_t> dropped;
        for(const auto& d:spells)if(holderTicks.count(d.id)) {
            const auto tick=std::find_if(spells.begin(),spells.end(),[&](const auto& o){return o.id==d.npcPeriodicTriggerSpellId;});
            if(tick==spells.end()||tick->npcTargetShape!=7)dropped.insert(d.id);
        }
        for(const uint32_t id:dropped)if(localNpcImportRefusals)localNpcImportRefusals->push_back({id,"A triggered creature spell may not trigger further"});
        retained-=size_t(std::erase_if(spells,[&](const LocalSpellDefinition& d){return dropped.count(d.id)!=0;}));
    }
    // a creature spell naming a class spell its creature reading exists for names that reading.
    const auto variantOf=[&](uint32_t id)->uint32_t{
        if(!id||(id&kLocalNpcClassVariantBit))return id;
        return std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==(kLocalNpcClassVariantBit|id);})?(kLocalNpcClassVariantBit|id):id;};
    for(auto& d:spells)if(d.npcOnly)for(auto& id:d.npcSelfCastSpells)id=variantOf(id); // 4.1454
    for(auto& d:spells)if(d.npcOnly)for(auto& id:d.npcListCastSpells)id=variantOf(id); // 4.1583
    for(auto& d:spells)if(d.npcOnly)for(auto* field:{&d.npcTriggerSpellId,&d.npcTriggerSpellId2,&d.npcTriggerSpellId3,&d.npcCasterTriggerSpellId/* 4.1721 */,&d.npcPeriodicTriggerSpellId,&d.npcPeriodicTriggerSpellId2,&d.npcDamageHealSpellId,/* 4.1454 */&d.npcPlayerProcTriggerSpellId,
            &d.npcDestTriggerSpellId,&d.npcLinkedSpellId,&d.npcProcSpellId,&d.npcForceCastSpellId,&d.npcSeedDetonationSpellId,&d.npcPlayerProcSpellId,&d.npcRemovalSpellId,
            &d.npcPlayerProcSelfCastSpellId,&d.npcRemovalSelfCastSpellId,&d.npcMaxStackSpellId,&d.npcCleaveSpellId,&d.npcStackCastSpellId,&d.npcRemovalCasterSpellId,&d.npcManaBelowCastSpellId,&d.npcPlayerDamageMirrorSpellId,&d.npcStackBlastSpellId/* P14 */}) // 4.1435, 4.1470, 4.1479
        *field=variantOf(*field);
    return retained;
}
}
