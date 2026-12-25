#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_talents.hpp"
#include "game/local_item_use_spells.hpp"
#include "game/local_arena_entry_cooldown.hpp"
namespace wowee::game {
inline uint32_t localSpellRecoveryDuration(const LocalRealmPlayer& p,const LocalWorldContent& c,
                                         const LocalSpellDefinition& d,bool category) {
    const auto base=category?d.categoryCooldownMs:d.cooldownMs;
    if(!base || (category&&d.noCategoryCooldownMods))return base;
    const auto flat=localTalentCastModifier(p,c,d,11,false);
    const auto percent=localTalentCastModifier(p,c,d,11,true);
    const int64_t reduced=std::max(int64_t(0),int64_t(base)+flat);
    // Glyph of Avenging Wrath: SPELLMOD_EFFECT3 -50 on Avenging Wrath's ADD_PCT_MODIFIER cooldown of Hammer of
    // Wrath (paladin flags[1] 0x80, base 0) - the hammer's cooldown halved while 31884 holds.
    int64_t wrath=0;
    if(!category&&d.spellFamily==10&&(d.spellFamilyFlags[1]&0x80u)&&localGlyphAuraActive(p,c,54938)&&
       std::any_of(p.statAuras.begin(),p.statAuras.end(),[&](const auto& a){return a.spellId==31884&&a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId;}))wrath=-50;
    return uint32_t(std::min(int64_t(3600000),reduced*(100+percent+wrath)/100));
}
// an item-applied spell category (the item half of the reference's
// sSpellsByCategoryStore) holds only the on-use spells of items: its record
// carries this flag, so no class spell of the same category number reads it.
inline constexpr uint32_t kLocalItemCategoryCooldownFlag=0x40000000u;
inline bool localCatalogItemCooldownSpell(uint32_t spellId) {
    return std::any_of(std::begin(kLocalItemUseSpells),std::end(kLocalItemUseSpells),
                       [&](const auto& use){return use.spell==spellId;});
}
inline bool localArenaCategoryCooldownCleared(const LocalCategoryCooldown& cd,const LocalSpellDefinition& spell) {
    return cd.arenaClearPolicy&&localArenaEntryCooldownRemoved(spell,cd.arenaClearPolicy==1?0u:600000u,cd.arenaClearPolicy==2);
}
inline uint32_t localCooldownTime(uint32_t remaining,bool infinite) {return infinite?3600000u:remaining;}
inline bool validLocalCategoryCooldowns(const LocalRealmPlayer& p) {
    if(p.categoryCooldowns.size()>kLocalMaxCategoryCooldowns ||
       (p.migrateLegacyCooldowns&&!p.categoryCooldowns.empty()))return false;
    for(size_t i=0;i<p.categoryCooldowns.size();++i) {
        const auto& a=p.categoryCooldowns[i];
        const auto category=a.category&~kLocalItemCategoryCooldownFlag;
        if(!category||category>100000||a.family>1000||a.remainingMs>kLocalMaxItemCooldownMs||a.originSpellId>100000||a.arenaClearPolicy>2)return false;
        for(size_t j=0;j<i;++j)if(p.categoryCooldowns[j].category==a.category&&p.categoryCooldowns[j].family==a.family)return false;
    }
    return true;
}
inline uint32_t localSpellCooldownRemaining(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& d) {
    uint32_t result=0;
    for(const auto& a:p.cooldowns) {
        if(a.spellId==d.id){
            // A materialized spell row is authoritative: category propagation
            // overwrites it, including when the spell belongs to other groups.
            if(!p.migrateLegacyCooldowns)return localCooldownTime(a.remainingMs,a.infinite);
            result=std::max(result,localCooldownTime(a.remainingMs,a.infinite));
        }
        if(p.migrateLegacyCooldowns&&d.cooldownCategory)if(const auto* old=c.spell(a.spellId))
            if(old->cooldownCategory==d.cooldownCategory&&old->spellFamily==d.spellFamily)
                result=std::max(result,a.remainingMs);
    }
    if(d.cooldownCategory)for(const auto& a:p.categoryCooldowns)
        if(a.category==d.cooldownCategory&&a.family==d.spellFamily&&a.originSpellId!=d.id&&!localArenaCategoryCooldownCleared(a,d))result=std::max(result,localCooldownTime(a.remainingMs,a.infinite));
    return result;
}
inline bool migrateLocalCategoryCooldowns(LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(!p.migrateLegacyCooldowns||!c.talentIndexReady)return false;
    std::vector<LocalCategoryCooldown> migrated;migrated.reserve(kLocalMaxCategoryCooldowns);
    for(const auto& a:p.cooldowns)if(a.remainingMs)if(const auto* d=c.spell(a.spellId);d&&d->cooldownCategory&&d->categoryCooldownMs) {
        auto found=std::find_if(migrated.begin(),migrated.end(),[&](const auto& x){return x.category==d->cooldownCategory&&x.family==d->spellFamily;});
        if(found!=migrated.end())found->remainingMs=std::max(found->remainingMs,a.remainingMs);
        else {if(migrated.size()>=kLocalMaxCategoryCooldowns)return false;migrated.push_back({d->cooldownCategory,d->spellFamily,a.remainingMs});}
    }
    // Old saves recorded max(spell,category) as one timer. Preserve that
    // remaining interval conservatively; never restart the full base duration.
    p.categoryCooldowns=std::move(migrated);p.migrateLegacyCooldowns=false;return true;
}
// Player::AddSpellAndCategoryCooldowns with a cast item: the item's
// SpellCategory, SpellCooldown and SpellCategoryCooldown, the spell's own when
// both cooldowns are negative; a negative one counts as none. No
// SPELLMOD_COOLDOWN or SPELL_AURA_MOD_COOLDOWN reaches these spells.
struct LocalItemSpellCooldown { uint32_t category=0,recMs=0,catrecMs=0; };
inline LocalItemSpellCooldown localItemSpellCooldown(const LocalItemUseSpell& use,const LocalSpellDefinition& d) {
    int64_t category=use.category,rec=use.cooldownMs,catrec=use.categoryCooldownMs;
    if(rec<0&&catrec<0){category=d.cooldownCategory;rec=d.cooldownMs;catrec=d.categoryCooldownMs;}
    return {uint32_t(category),uint32_t(std::clamp<int64_t>(rec,0,kLocalMaxItemCooldownMs)),uint32_t(std::clamp<int64_t>(catrec,0,kLocalMaxItemCooldownMs))}; // 4.1894 up to 24 h
}
/// Spell::CheckCast's HasSpellCooldown for an item cast: the spell's own
/// cooldown, or its item category's (another item spell of the category and
/// spell family started it).
inline uint32_t localItemSpellCooldownRemaining(const LocalRealmPlayer& p,const LocalItemUseSpell& use,const LocalSpellDefinition& d) {
    uint32_t result=0;
    for(const auto& a:p.cooldowns)if(a.spellId==d.id)return localCooldownTime(a.remainingMs,a.infinite);
    const auto cd=localItemSpellCooldown(use,d);
    if(cd.category)for(const auto& a:p.categoryCooldowns)
        if(a.category==(cd.category|kLocalItemCategoryCooldownFlag)&&a.family==d.spellFamily&&a.originSpellId!=d.id&&!localArenaCategoryCooldownCleared(a,d))result=std::max(result,localCooldownTime(a.remainingMs,a.infinite));
    return result;
}
/// Starts it: the spell recovers in its SpellCooldown, or the category's when
/// it has none; with a category and a category cooldown every item spell of
/// that category and family recovers in the category cooldown. False when
/// the bounded lists have no room (nothing changes then).
inline bool startLocalItemSpellCooldown(LocalRealmPlayer& p,const LocalItemUseSpell& use,const LocalSpellDefinition& d,size_t maxCooldowns,
                                      const LocalWorldContent* content=nullptr) {
    const auto cd=localItemSpellCooldown(use,d);
    const uint32_t recTime=cd.recMs?cd.recMs:cd.catrecMs;
    auto spell=std::find_if(p.cooldowns.begin(),p.cooldowns.end(),[&](const auto& a){return a.spellId==d.id;});
    if(spell==p.cooldowns.end())spell=std::find_if(p.cooldowns.begin(),p.cooldowns.end(),[](const auto& a){return !a.remainingMs&&!a.infinite;});
    const bool categorySet=cd.category&&cd.catrecMs;
    const uint32_t key=cd.category|kLocalItemCategoryCooldownFlag;
    auto category=std::find_if(p.categoryCooldowns.begin(),p.categoryCooldowns.end(),[&](const auto& a){return a.category==key&&a.family==d.spellFamily;});
    if(category==p.categoryCooldowns.end())category=std::find_if(p.categoryCooldowns.begin(),p.categoryCooldowns.end(),[](const auto& a){return !a.remainingMs&&!a.infinite;});
    if((recTime&&spell==p.cooldowns.end()&&p.cooldowns.size()>=maxCooldowns)||
       (categorySet&&category==p.categoryCooldowns.end()&&p.categoryCooldowns.size()>=kLocalMaxCategoryCooldowns))return false;
    if(categorySet)for(auto& old:p.cooldowns)if(old.spellId!=d.id) {
        bool member=old.sourceCategory==key&&old.sourceFamily==d.spellFamily;
        if(content)if(const auto* definition=content->spell(old.spellId);definition&&definition->spellFamily==d.spellFamily)
            for(const auto& itemUse:kLocalItemUseSpells)if(itemUse.spell==old.spellId&&localItemSpellCooldown(itemUse,*definition).category==cd.category){member=true;break;}
        if(member){old.remainingMs=cd.catrecMs;old.maxDurationMs=cd.catrecMs;old.sourceCategory=key;old.sourceFamily=d.spellFamily;old.infinite=false;}
    }
    if(recTime){const LocalCooldown own{d.id,recTime,key,d.spellFamily,recTime};if(spell!=p.cooldowns.end())*spell=own;else p.cooldowns.push_back(own);}
    if(categorySet){const LocalCategoryCooldown entry{key,d.spellFamily,cd.catrecMs,d.id};
        if(category!=p.categoryCooldowns.end())*category=entry;else p.categoryCooldowns.push_back(entry);}
    return true;
}
inline void localRemoveArenaEntryCooldowns(LocalRealmPlayer& player,const LocalWorldContent& content) {
    migrateLocalCategoryCooldowns(player,content);
    std::erase_if(player.cooldowns,[&](const auto& cd){
        const auto* spell=content.spell(cd.spellId);
        return spell&&localArenaEntryCooldownRemoved(*spell,cd.maxDurationMs,cd.infinite);
    });
    for(auto& cd:player.categoryCooldowns)
        cd.arenaClearPolicy=cd.maxDurationMs<600000u&&!cd.infinite?1:2;
}
}
