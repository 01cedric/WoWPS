#include "game/local_weapon_skill.hpp"
#include "game/local_heirloom.hpp" // 4.985
#include "game/local_pet_talents.hpp"
#include "game/local_melee.hpp"
#include "game/local_npc_auras.hpp" // 4.1896 npcAvoidanceSuppressed
#include "game/local_aura_presentation.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_regeneration_rates.hpp"
#include "game/local_forms.hpp"
#include "game/local_form_boosts.hpp"
#include "game/local_talents.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_item_enchant.hpp"
#include "game/local_proc_talents.hpp"
#include "game/local_reactive_talents.hpp"
#include "game/local_feral_talents.hpp"
#include "game/local_proc_lifecycle.hpp"
#include "game/local_pet.hpp"
#include "game/local_weapon_imbue.hpp"
#include "game/local_runeforging.hpp"
#include "game/local_player_skills.hpp"
#include <cmath>
#include <iterator>
#include <limits>
namespace wowee::game {
namespace {
constexpr LocalMeleeItem items[]={
#include "game/local_melee_items_generated.inc"
};
struct EquipmentBonusArmor {uint32_t id;float amount;};
constexpr EquipmentBonusArmor equipmentBonusArmor[]={
#include "game/local_equipment_bonus_armor_generated.inc"
};
struct ClassPool {uint8_t clazz,level;uint32_t health,mana;};
constexpr ClassPool classPools[]={
#include "game/local_class_pools_generated.inc"
};
struct ItemPool {uint32_t id;int32_t health,mana;};
constexpr ItemPool itemPools[]={
#include "game/local_resource_items_generated.inc"
};
struct RegenRatio {uint8_t clazz,level;float healthBase,healthMore,mana;};
constexpr RegenRatio regenRatios[]={
#include "game/local_regeneration_ratios_generated.inc"
};
struct RegenItem {uint32_t id;int32_t manaPer5,healthPer5;};
constexpr RegenItem regenItems[]={
#include "game/local_regeneration_items_generated.inc"
};
const ClassPool* classPool(unsigned clazz,unsigned level){
    const auto key=clazz*100+level;
    const auto it=std::lower_bound(std::begin(classPools),std::end(classPools),key,[](const auto& a,unsigned b){return unsigned(a.clazz)*100+a.level<b;});
    return it!=std::end(classPools)&&unsigned(it->clazz)*100+it->level==key?it:nullptr;
}
const ClassPool* classPool(const LocalRealmPlayer& p){return classPool(p.classId,p.level);}
struct Level {uint8_t clazz,level;std::array<int32_t,5> stats;};
constexpr Level levels[]={
#include "game/local_melee_levels_generated.inc"
};
struct Race {uint8_t race;std::array<int32_t,5> stats;};
constexpr Race races[]={
#include "game/local_melee_races_generated.inc"
};
struct Ratio {uint8_t clazz,level;std::array<float,10> values;};
constexpr Ratio ratios[]={
#include "game/local_melee_ratios_generated.inc"
};
struct SpellCritRatio {uint8_t clazz,level;float base,intellect,ratingToPercent,rangedRatingToPercent;};
constexpr SpellCritRatio spellCritRatios[]={
#include "game/local_spell_crit_ratios_generated.inc"
};
struct SpellCritItem {uint32_t id;int32_t rating,rangedRating;};
constexpr SpellCritItem spellCritItems[]={
#include "game/local_spell_crit_items_generated.inc"
};
// CR_HASTE_SPELL (tools/local_realm/import_spell_haste_catalog.py).
struct SpellHasteRatio {uint8_t clazz,level;float ratingToPercent;};
constexpr SpellHasteRatio spellHasteRatios[]={
#include "game/local_spell_haste_ratios_generated.inc"
};
struct SpellHasteItem {uint32_t id;int32_t rating;};
constexpr SpellHasteItem spellHasteItems[]={
#include "game/local_spell_haste_items_generated.inc"
};
// CR_ARMOR_PENETRATION (tools/local_realm/import_armor_penetration_catalog.py).
constexpr SpellHasteRatio armorPenetrationRatios[]={
#include "game/local_armor_penetration_ratios_generated.inc"
};
constexpr SpellHasteItem armorPenetrationItems[]={
#include "game/local_armor_penetration_items_generated.inc"
};
struct Npc {uint32_t id,flags,type,rank;uint8_t worldBoss;};constexpr Npc npcs[]={
#include "game/local_melee_npcs_generated.inc"
};
const LocalMeleeItem* worn(const LocalRealmPlayer& p,const LocalWorldContent& c,size_t slot){
    const auto id=p.equipment[slot];if(!id)return nullptr;const auto* item=c.item(id);
    if(!item||!localEquipmentFits(item->inventoryType,item->slot,slot))return nullptr;
    uint64_t copies=0;for(const auto& stack:p.inventory)if(stack.itemId==id)copies+=stack.count;
    if(uint64_t(std::count(p.equipment.begin(),p.equipment.begin()+slot+1,id))>copies)return nullptr;
    if(localWornBroken(p,slot))return nullptr; // 4.872 a broken item's mods are off
    return localMeleeItem(id);
}
// Molten Armor's COMBAT_RATING_FROM_STAT amount (EFFECT3): 35 % of spirit plus
// the caster's SPELLMOD_EFFECT3 (Glyph of Molten Armor, +20).
int32_t moltenArmorSpiritPct(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& armor){
    return std::clamp<int32_t>(int32_t(armor.spiritCritRatingPct)+localTalentCastModifier(p,c,armor,23,false),0,1000);
}
const LocalSpellDefinition* activeMoltenArmor(const LocalRealmPlayer& p,const LocalWorldContent& c){
    if(!p.guid||p.dead||!p.health||p.classId!=8||p.statAuras.size()>kLocalMaxStatAuras)return nullptr;
    const LocalSpellDefinition* active=nullptr;
    for(const auto& aura:p.statAuras){
        const auto* d=c.spell(aura.spellId);
        if(!d||(d->id!=30482&&d->id!=43045&&d->id!=43046)||!d->unsupportedReason.empty()||
           d->passive||d->triggeredOnly||!d->mageArmorGroup||d->spiritCritRatingPct!=35||
           d->incomingCritReductionPct!=5||!localHasTimedAura(*d)||!validLocalProc(*d)||
           !aura.remainingMs||aura.remainingMs>d->durationMs||aura.mapId!=p.mapId||
           aura.instanceId!=p.instanceId||aura.casterGuid!=p.guid||aura.stacks!=1||
           aura.procCharges>d->proc.charges||(d->proc.charges&&!aura.procCharges)||
           aura.absorbRemaining>1000000||aura.procCooldownMs>60000||aura.manaRegenRemainder>=5000||
           aura.procAmountSnapshot>1000000||(aura.hasProcAmountSnapshot!=(aura.procAmountSnapshot!=0)))continue;
        const auto* child=c.spell(d->proc.spellId);
        if(!child||!child->triggeredOnly||!child->unsupportedReason.empty()||child->sourceDamageClass!=1||
           child->sourceCantCrit||child->damage!=d->proc.amount||child->schoolMask!=4||
           child->spellFamily!=3||child->spellFamilyFlags!=std::array<uint32_t,3>{0,8,0})continue;
        // Armor ranks share one group. Never add stale or duplicated ranks.
        if(active)return nullptr;
        active=d;
    }
    return active;
}
bool front(float x,float y,float orientation,float tx,float ty){return (tx-x)*std::cos(orientation)+(ty-y)*std::sin(orientation)>=0;}
float diminish(float value,float cap,float k){return value>0?value*cap/(value+cap*k):0;}
constexpr float dodgeBase[]={.036640f,.034943f,-.040873f,.020957f,.034178f,.036640f,.021080f,.036587f,.024211f,0,.056097f};
constexpr float dodgeScale[]={.85f,1,1.11f,2,1,.85f,1.6f,1,.97f,0,2};
constexpr float dodgeCap[]={88.129021f,88.129021f,145.560408f,145.560408f,150.375940f,88.129021f,145.560408f,150.375940f,150.375940f,0,116.890707f};
constexpr float parryCap[]={47.003525f,47.003525f,145.560408f,145.560408f,0,47.003525f,145.560408f,0,0,0,0};
constexpr float k[]={.956f,.956f,.988f,.988f,.983f,.956f,.988f,.983f,.983f,0,.972f};
}
const LocalMeleeItem* localMeleeItem(uint32_t id){auto it=std::lower_bound(std::begin(items),std::end(items),id,[](const auto& a,uint32_t b){return a.id<b;});return it!=std::end(items)&&it->id==id?it:nullptr;}
// Player::CanDualWield: a known spell with SPELL_EFFECT_DUAL_WIELD - the
// trainer's Dual Wield (674), the one a rogue or death knight knows from its
// created Dual Wield skill, or the active talent group's Dual Wield talent.
// It replaces the old class/level baseline (warriors, hunters and rogues
// from 20, every death knight).
bool localPlayerCanDualWield(const LocalRealmPlayer& p,const LocalWorldContent& c){
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&
        p.classId>=1&&p.classId<=11&&(d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d)&&d->passiveCanDualWield)
        return true;
    return localPlayerKnowsPassive(p,c,[](const LocalSpellDefinition& d){return d.passiveCanDualWield;});
}
// Player::AutoUnequipOffhandIfNeed after a specialization switch: an
// off-hand weapon the character can no longer wield (the Dual Wield talent is
// in the other group) comes off.
bool localOffhandWeaponUnusable(const LocalRealmPlayer& p,const LocalWorldContent& c){
    const auto* oh=worn(p,c,16);
    if(!oh)return false;
    // Player::AutoUnequipOffhandIfNeed: without Titan's Grip a two-hander in either hand frees the off hand.
    const auto* mh=worn(p,c,15);
    if((oh->inventoryType==17||(mh&&mh->inventoryType==17))&&
       (!localPlayerCanTitanGrip(p,c)||!localTitansGripWeapon(p.equipment[16])||(mh&&mh->inventoryType==17&&!localTitansGripWeapon(p.equipment[15]))))return true;
    if(oh->itemClass!=2)return false;
    return !localPlayerCanDualWield(p,c);
}
// Titan's Grip (46917, SPELL_EFFECT_TITAN_GRIP): Player::SetCanTitanGrip while the talent is learned.
bool localPlayerCanTitanGrip(const LocalRealmPlayer& p,const LocalWorldContent& c){
    if(p.classId<1||p.classId>11||!validLocalTalents(p))return false;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&
        (d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d)&&d->passiveTitansGripPenaltyPct)return true;
    return false;
}
// 46917's EquippedItemSubClassMask: two-handed axes, maces and swords - no polearm, staff or fishing pole.
bool localTitansGripWeapon(uint32_t itemId){
    const auto* item=localMeleeItem(itemId);
    return item&&item->itemClass==2&&item->subclass!=6&&item->subclass!=10&&item->subclass!=20;
}
uint32_t localNpcMeleeFlags(uint32_t id){auto it=std::lower_bound(std::begin(npcs),std::end(npcs),id,[](const auto& a,uint32_t b){return a.id<b;});return it!=std::end(npcs)&&it->id==id?it->flags:0;}
uint32_t localNpcRank(uint32_t id){auto it=std::lower_bound(std::begin(npcs),std::end(npcs),id,[](const auto& a,uint32_t b){return a.id<b;});return it!=std::end(npcs)&&it->id==id?it->rank:0;}
/// 3.13 Creature::isWorldBoss: creature_template.type_flags & CREATURE_TYPE_FLAG_BOSS_MOB (a pet never).
bool localNpcWorldBoss(uint32_t entry){
    const auto it=std::lower_bound(std::begin(npcs),std::end(npcs),entry,[](const auto& a,uint32_t b){return a.id<b;});
    return it!=std::end(npcs)&&it->id==entry&&it->worldBoss!=0;
}
/// 3.13 Creature::getLevelForTarget: a world boss is three levels above its
/// target (CONFIG_WORLD_BOSS_LEVEL_DIFF) in every level-based roll - the hit
/// and miss chances, the melee table's skill terms (GetMaxSkillValueForLevel,
/// GetUnitMeleeSkill), the aggro radius; any other creature is its own level
/// (Unit::getLevelForTarget). Armor and resistance read the plain level.
uint8_t localNpcLevelForTarget(const LocalRealmNpc& n,uint8_t targetLevel){
    if(!localNpcWorldBoss(n.entry))return n.level;
    return uint8_t(std::clamp<int>(int(targetLevel)+kLocalWorldBossLevelDiff,1,255));
}
uint32_t localNpcCreatureType(uint32_t id){auto it=std::lower_bound(std::begin(npcs),std::end(npcs),id,[](const auto& a,uint32_t b){return a.id<b;});return it!=std::end(npcs)&&it->id==id?it->type:0;}
bool localNpcIsDemonOrUndead(uint32_t id){const auto type=localNpcCreatureType(id);return type==3||type==6;}
bool localNpcExperienceTargetEligible(uint32_t id,uint8_t actorLevel,uint8_t targetLevel) {
    if(!actorLevel||!targetLevel||targetLevel<=localProcGrayLevel(actorLevel))return false;
    const auto it=std::lower_bound(std::begin(npcs),std::end(npcs),id,[](const auto& a,uint32_t b){return a.id<b;});
    // Every current LocalRealmNpc is an ordinary creature, never a player pet.
    // Reject unknown templates because their NO_XP and creature-type metadata
    // cannot be proven. Totem11, Critter8, flags_extra NO_XP0x40 are upstream.
    return it!=std::end(npcs)&&it->id==id&&it->type!=8&&it->type!=11&&!(it->flags&0x40u);
}
// Armor is derived from already-computed attributes, so Armor -> AP never
// re-enters localMeleeStats through the public armor accessor.
static uint32_t armorFromAttributes(const LocalRealmPlayer& p,const LocalWorldContent& c,int32_t agility,const std::array<int32_t,5>& attributes){
    uint64_t baseArmor=0;float flatArmor=0;
    for(size_t slot=0;slot<p.equipment.size();++slot){const auto id=p.equipment[slot];const auto* item=id?c.item(id):nullptr;
        if(!item||!localEquipmentFits(item->inventoryType,item->slot,slot))continue;
        uint64_t copies=0;for(const auto& stack:p.inventory)if(stack.itemId==id)copies+=stack.count;
        if(uint64_t(std::count(p.equipment.begin(),p.equipment.begin()+slot+1,id))>copies||localWornBroken(p,slot))continue; // 4.872
        const auto* metadata=localMeleeItem(id);
        const bool base=metadata&&metadata->itemClass==4&&
            ((metadata->subclass>=1&&metadata->subclass<=4)||metadata->subclass==6);
        const auto it=std::lower_bound(std::begin(equipmentBonusArmor),std::end(equipmentBonusArmor),id,
            [](const auto& a,uint32_t b){return a.id<b;});
        const float extra=it!=std::end(equipmentBonusArmor)&&it->id==id?it->amount:0.f;
        // a heirloom's armour is ScalingStatValues' getArmorMod at the wearer's level.
        const uint32_t itemArmor=metadata&&metadata->scaling&&localHeirloomBonus(id,p.level).armor?localHeirloomBonus(id,p.level).armor:item->armor;
        const auto adjusted=itemArmor?uint64_t(std::max(int64_t(0),int64_t(itemArmor)-int32_t(extra))):0;
        if(base)baseArmor+=adjusted;else flatArmor+=adjusted;
        flatArmor+=std::max(0.f,extra);
    }
    // Player::_ApplyItemBonuses keeps bonus/miscellaneous armor in TOTAL_VALUE.
    // Bear form and Thick Hide multiply only the equipment BASE_VALUE, before
    // agility, flat equipment armor and Mark of the Wild are added.
    const auto* form=localActiveForm(p);
    // Enrage: spell_dru_bear_form_passive's CalculateAmount lowers the
    // passive's MOD_BASE_RESISTANCE_PCT by 48 (Bear) or 59 (Dire Bear).
    int32_t enrageArmor=0;
    if(form&&(form->form==5||form->form==8)&&!p.dead)
        for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
            if(const auto* d=c.spell(a.spellId);d&&d->buffBearEnrageArmor&&d->unsupportedReason.empty()){enrageArmor=form->form==5?-48:-59;break;}
    const float formMultiplier=form?float(std::max<int32_t>(0,int32_t(form->armorPercent)+enrageArmor))/100.f:1.f;
    float timedBaseArmorMultiplier=1.f;
    if(!p.dead)for(const auto& aura:p.statAuras)if(aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId)
        if(const auto* d=c.spell(aura.spellId);d&&d->unsupportedReason.empty()&&!d->passive&&d->buffBaseArmorPct) {
            const auto pct=localStatAuraEffectAmount(aura,*d,d->buffBaseArmorPct,false);
            if(pct>-100)timedBaseArmorMultiplier*=float(100+pct)/100.f;
        }
    // Frost Presence's MOD_BASE_RESISTANCE_PCT is BASE_PCT on armor,
    // composed with form and talent base-armor multipliers before agility and
    // TOTAL_VALUE armor are added.
    const float armorMultiplier=formMultiplier*localTalentEquipmentArmorMultiplier(p,c)*timedBaseArmorMultiplier;
    // Keep fractional positive weapon modifiers in TOTAL_VALUE too. Source
    // Player::UpdateArmor truncates only after summing the complete float value.
    float totalValue=flatArmor;
    totalValue+=localTalentBonus(p,c,true);
    totalValue+=localStatAuraBonus(p,c,true);
    // an enchantment's ITEM_ENCHANTMENT_TYPE_RESISTANCE on armor (an armor kit): TOTAL_VALUE.
    totalValue+=float(localItemEnchantTotals(p,c).armor);
    // Devotion Aura: an area aura's MOD_RESISTANCE on armor, TOTAL_VALUE.
    totalValue+=float(localAreaAuraArmor(p,c));
    // Creature MOD_RESISTANCE on armor (HandleAuraModResistance): TOTAL_VALUE,
    // one resolved amount per aura as the authority applied it.
    for(const auto& view:p.harmfulAuras)totalValue+=float(view.armorModifier);
    float armor=float(baseArmor)*armorMultiplier;
    // Preserve source float addition order: agility precedes TOTAL_VALUE.
    // Reordering fractional equipment bonuses can change integer armor by one.
    armor+=float(std::max(0,agility))*2;
    armor+=totalValue;
    // Player::UpdateArmor's MOD_RESISTANCE_OF_STAT_PERCENT on armor: CalculatePct(GetStat(MiscValueB), amount) before TOTAL_PCT (Arcane Fortitude).
    if(!p.dead&&p.classId>=1&&p.classId<=11&&validLocalTalents(p))
        for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveArmorStatPct&&
            (d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d))
            armor+=float(std::max(0,attributes[std::min<uint8_t>(d->passiveArmorStat,4)]))*float(d->passiveArmorStatPct)/100.f;
    // Creature MOD_RESISTANCE_PCT on armor: TOTAL_PCT, one multiplier per aura.
    // a view of an EXCLUSIVE_SAME_EFFECT group counts as its group's largest |amount| alone
    // (Unit::GetTotalAuraMultiplier with GetHighestExclusiveSameEffectSpellGroupValue - Curse of Weakness 702).
    {
        std::pair<uint32_t,int32_t> grouped[16];size_t groupedCount=0;
        for(const auto& view:p.harmfulAuras)if(view.armorPercent) {
            const uint32_t group=localSameEffectGroup(view.spellId,kLocalSameEffectArmorPct);
            if(!group){armor*=float(100+view.armorPercent)/100.f;continue;}
            size_t k=0;while(k<groupedCount&&grouped[k].first!=group)++k;
            if(k==groupedCount){if(groupedCount<std::size(grouped))grouped[groupedCount++]={group,view.armorPercent};}
            else if(std::abs(int32_t(view.armorPercent))>std::abs(grouped[k].second))grouped[k].second=view.armorPercent;
        }
        for(size_t k=0;k<groupedCount;++k)armor*=float(100+grouped[k].second)/100.f;
    }
    // a timed item buff's MOD_RESISTANCE_PCT on armor (Berserking): TOTAL_PCT too.
    if(!p.dead)for(const auto& aura:p.statAuras)if(aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId)
        if(const auto* d=c.spell(aura.spellId);d&&d->unsupportedReason.empty()&&d->buffArmorTotalPct)armor*=float(100+d->buffArmorTotalPct)/100.f;
    return uint32_t(std::clamp(armor,0.f,1000000.f));
}
static bool activeStatTalent(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition* d){
    return d&&d->passive&&d->unsupportedReason.empty()&&!p.dead&&p.classId>=1&&p.classId<=11&&
        validLocalTalents(p)&&(d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d);
}
static float offhandTalentMultiplier(const LocalRealmPlayer& p,const LocalWorldContent& c){
    float factor=1;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveOffhandDamagePct&&localSpellEquipmentReady(p,c,*d)) // 4.512 Nerves of Cold Steel: with a one-hand weapon
        factor*=1+float(d->passiveOffhandDamagePct)/100;
    return factor;
}
static float weaponHitTalentBonus(const LocalRealmPlayer& p,const LocalWorldContent& c,bool offhandUsable,bool feral){
    if(feral)return 0;
    float amount=0;
    for(auto [id,rank]:p.talents){
        const auto* d=localTalentSpell(c,id,rank);
        if(!activeStatTalent(p,c,d)||!d->passiveWeaponHitPct)continue;
        bool matches=d->requiredItemClass<0;
        for(size_t slot:{size_t(15),size_t(16),size_t(17)}){
            if(slot==16&&!offhandUsable)continue;
            const auto* item=worn(p,c,slot);
            if(!item||item->itemClass!=2)continue;
            if(d->requiredItemClass>=0&&item->itemClass!=uint32_t(d->requiredItemClass))continue;
            if(d->requiredItemSubclasses&&(item->subclass>=32||!(d->requiredItemSubclasses&(1u<<item->subclass))))continue;
            if(d->requiredInventoryTypes&&(item->inventoryType>=32||!(d->requiredInventoryTypes&(1u<<item->inventoryType))))continue;
            matches=true;
        }
        if(matches)amount+=d->passiveWeaponHitPct;
    }
    return std::min(100.f,amount);
}
float localTimedCritTakenReduction(const LocalRealmPlayer& p,const LocalWorldContent& c); // 4.407
LocalMeleeStats localMeleeStats(const LocalRealmPlayer& p,const LocalWorldContent& c){
    LocalMeleeStats s;if(p.classId<1||p.classId>11||p.classId==10)return s;
    const auto level=std::clamp(unsigned(p.level),1u,80u);const auto key=unsigned(p.classId)*100+level;
    auto base=std::lower_bound(std::begin(levels),std::end(levels),key,[](const auto& a,unsigned b){return unsigned(a.clazz)*100+a.level<b;});
    if(base==std::end(levels)||unsigned(base->clazz)*100+base->level!=key)return s;
    s.base=base->stats;s.sourceStats=true;
    for(const auto& r:races)if(r.race==p.race)for(size_t i=0;i<5;++i)s.base[i]+=r.stats[i];
    s.attributes=s.base;int64_t ap=0,blockValue=0;
    for(size_t slot=0;slot<19;++slot)if(const auto* item=worn(p,c,slot)){
        // a heirloom's ScalingStatDistribution at the wearer's level (Player::_ApplyItemBonuses).
        if(item->scaling) {
            const auto heirloom=localHeirloomBonus(item->id,p.level);
            if(!heirloom.active)continue;
            const auto stat=[&](int32_t type){return localHeirloomStat(heirloom,type);};
            const int32_t attr[5]={stat(4),stat(3),stat(7),stat(5),stat(6)};
            for(size_t i=0;i<5;++i)s.attributes[i]=std::clamp(s.attributes[i]+attr[i],0,1000000);
            ap+=stat(38);blockValue+=stat(48);
            const int32_t rating[8]={stat(12),stat(13),stat(14),stat(15),stat(16)+stat(31),stat(19)+stat(32),stat(28)+stat(36),stat(37)};
            for(size_t i=0;i<8;++i)s.ratings[i]=std::clamp(s.ratings[i]+rating[i],0,1000000);
            continue;
        }
        for(size_t i=0;i<5;++i)s.attributes[i]=std::clamp(s.attributes[i]+item->stats[i],0,1000000);
        ap+=item->stats[5];blockValue+=item->stats[14];
        for(size_t i=0;i<8;++i)s.ratings[i]=std::clamp(s.ratings[i]+item->stats[6+i],0,1000000);
    }
    // the worn items' enchantments (Player::ApplyEnchantment): ratings
    // and block value as an item's; their attributes are TOTAL_VALUE below.
    const auto enchants=localItemEnchantTotals(p,c);
    for(size_t i=0;i<8;++i)s.ratings[i]=std::clamp(s.ratings[i]+enchants.ratings[i],0,1000000);
    // a timed MOD_RATING on CR_DEFENSE_SKILL, DODGE, PARRY, BLOCK, HIT_MELEE, CRIT_MELEE, HASTE_MELEE, EXPERTISE.
    {constexpr unsigned crs[]={1,2,3,4,5,8,17,23};for(size_t i=0;i<8;++i)s.ratings[i]=std::clamp(s.ratings[i]+localTimedRating(p,c,crs[i]),0,1000000);}
    blockValue+=enchants.blockValue;ap+=enchants.attackPower;
    // the timed buffs (MOD_STAT is TOTAL_VALUE, MOD_TOTAL_STAT_PERCENTAGE
    // TOTAL_PCT): Unit::GetTotalStatValue's (BASE_VALUE x BASE_PCT +
    // TOTAL_VALUE) x TOTAL_PCT, the items and the base being BASE_VALUE.
    const auto buffs=localTimedBuffTotals(p,c);
    // The active form's boost spells multiply total stats exactly as a talent
    // does (aura 137; SpellAuraEffects.cpp:1350-1445 casts them on entry), so
    // the two multipliers compose in one truncation, the way the source's
    // single UNIT_FIELD_STAT write does.
    for(size_t i=0;i<s.attributes.size();++i) {
        const float basePct=localPlayerViewSpellEffects(p,c).baseStatMultiplier[i]*buffs.baseStatMultiplierEach[i]; // P14 the own buffs' BASE_PCT
        float value=float(s.attributes[i]);
        const int64_t totalValue=buffs.stats[i]+enchants.stats[i];
        if(totalValue)value=value*basePct+float(totalValue);
        s.attributes[i]=int32_t(std::clamp(value*localTalentTotalStatMultiplier(p,c,i)*localFormBoostStatMultiplier(p,c,i)*
                                           localPlayerViewStatMultiplier(p,i)*(totalValue?1.f:basePct)*buffs.statMultiplier*buffs.statMultiplierEach[i],0.f,1000000.f));
    }
    const auto str=s.attributes[0],agi=s.attributes[1];
    const auto* form=localActiveForm(p);const bool druidFeral=form&&(form->form==1||form->form==5||form->form==8);
    const bool feral=druidFeral||(form&&form->form==16);
    switch(p.classId){case 1:case 2:case 6:ap+=3*level+2*str-20;break;case 3:case 4:case 7:ap+=2*level+str+agi-20;break;case 11:ap+=2*str-20+(feral&&form->form==1?agi:0);break;default:ap+=str-10;}
    // The flat aura-99 term the form's boost spells carry. Three of the ten
    // boosts serving the nine modelled forms have one - Cat 3025, Bear 1178 and
    // Dire Bear 9635 - and previously all three were simply absent, which cost
    // a level-80 naked druid 160 / 120 / 240 attack power. Bear's 1178 has
    // MaxLevel 40, so its term plateaus at 120 from level 40 up.
    ap+=int64_t(localFormBoostAttackPower(p,c));
    const auto* mh=worn(p,c,15);const auto* oh=worn(p,c,16);
    if(druidFeral&&mh&&mh->itemClass==2&&mh->delay&&!mh->scaling){const auto dps=(mh->damage[0]+mh->damage[1]+mh->damage[2]+mh->damage[3])*500/mh->delay;ap+=std::max(0,int(dps*14)-767);}
    // Predatory Strikes (SpellIconID 1563 DUMMYs) in Cat, Bear or Dire Bear Form: the level x EFFECT0 %, and EFFECT1 % of
    // the main hand's feral attack power and its attack power stat (Player::UpdateAttackPowerAndDamage).
    if(druidFeral&&p.classId==11)for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passivePredatoryLevelPct) {
        ap+=int64_t(float(level)*float(d->passivePredatoryLevelPct)/100.f);
        if(mh&&!mh->scaling) {
            int64_t weaponAp=mh->stats[5];
            if(mh->itemClass==2&&mh->delay){const auto dps=(mh->damage[0]+mh->damage[1]+mh->damage[2]+mh->damage[3])*500/mh->delay;weaponAp+=std::max(0,int(dps*14)-767);}
            ap+=int64_t(float(weaponAp)*float(d->passivePredatoryWeaponPct)/100.f);
        }
        break;
    }
    const auto armor=armorFromAttributes(p,c,agi,s.attributes);
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveArmorAttackPowerDivisor)
        ap+=armor/d->passiveArmorAttackPowerDivisor;
    float intellectAttackPower=0;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveIntellectAttackPowerPct)
        intellectAttackPower+=float(std::max(0,s.attributes[3]))*d->passiveIntellectAttackPowerPct/100.f;
    // Player::UpdateAttackPowerAndDamage: MOD_ATTACK_POWER_OF_STAT_PERCENT of any stat (Hunter vs. Wild: stamina).
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveMeleeApStatPct)
        intellectAttackPower+=float(std::max(0,s.attributes[std::min<uint8_t>(d->passiveMeleeApStat,4)]))*d->passiveMeleeApStatPct/100.f;
    // a timed buff's MOD_ATTACK_POWER_OF_STAT_PERCENT (Expose Weakness: agility).
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive&&d->buffMeleeApStatPct)
            intellectAttackPower+=float(std::max(0,s.attributes[std::min<uint8_t>(d->buffApStat,4)]))*d->buffMeleeApStatPct/100.f;
    // Source accumulates fractional stat-based AP in float, then truncates the
    // TOTAL_VALUE field once. Ranged AP has its own independent source formula.
    // MOD_ATTACK_POWER from creature views (a demoralizing debuff) enters the
    // same TOTAL_VALUE (HandleAuraModAttackPower).
    // a timed buff's MOD_ATTACK_POWER (Blessing of Might) too.
    s.attackPower=float(std::clamp(ap+int64_t(intellectAttackPower)+int64_t(localPlayerViewModifiers(p,1).attackPower)+buffs.attackPower,int64_t(0),int64_t(1000000)));
    // Unit::GetTotalAttackPowerValue: MOD_ATTACK_POWER_PCT is UNIT_MOD_ATTACK_POWER's TOTAL_PCT.
    // a learned talent's MOD_ATTACK_POWER_PCT is the same TOTAL_PCT of UNIT_MOD_ATTACK_POWER (Deadliness).
    float apMultiplier=buffs.attackPowerMultiplier*localPlayerViewSpellEffects(p,c).attackPowerMultiplier; // 4.1390 a creature view's MOD_ATTACK_POWER_PCT
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveAttackPowerPct) {
        // a Stances-bound rank only in its form (Protector of the Pack: Bear Forms).
        if(d->passiveRequiredForms){const auto* f=localActiveForm(p);if(!f||f->form<1||f->form>32||!(d->passiveRequiredForms&(1u<<(f->form-1))))continue;}
        apMultiplier*=1.f+float(d->passiveAttackPowerPct)/100.f;
    }
    // Heart of the Wild's Cat Form arm: 24900 (MOD_ATTACK_POWER_PCT) at half the intellect value.
    if(const auto* f=localActiveForm(p);f&&f->form==1)
        for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveWildFormPct){apMultiplier*=1.f+float(d->passiveWildFormPct)/100.f;break;}
    if(apMultiplier!=1.f)s.attackPower=std::clamp(std::trunc(s.attackPower*apMultiplier),0.f,1000000.f);
    // Dual Wield and Parry are known spells (Player::CanDualWield,
    // Player::CanParry): learned from the trainer, taught by a created skill
    // (a rogue's Dual Wield, a death knight's Parry), or a talent.
    bool talentDual=false,talentParry=false;
    uint32_t dualHit=0;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)) {
        talentDual=talentDual||d->passiveCanDualWield;talentParry=talentParry||d->passiveCanParry;
        dualHit+=d->passiveDualWieldHitPct;
    }
    const bool dual=talentDual||localPlayerKnowsPassive(p,c,[](const LocalSpellDefinition& d){return d.passiveCanDualWield;});
    // P4 Unit::haveOffhandWeapon: GetWeaponForAttack(OFF_ATTACK, useable) - none under MOD_DISARM_OFFHAND (Dismantle).
    s.offHand=!feral&&dual&&oh&&oh->itemClass==2&&(!mh||mh->inventoryType!=17)&&!localPlayerDisarmedOffHand(p);
    const bool canParry=talentParry||localPlayerKnowsPassive(p,c,[](const LocalSpellDefinition& d){return d.passiveCanParry;});
    // Ghost Wolf hides usable weapons, not armor: the source block check uses
    // GetUseableItemByPos/GetShield and retains a valid equipped shield.
    const bool shield=oh&&oh->itemClass==4&&oh->subclass==6&&oh->block&&!druidFeral&&(p.classId==1||p.classId==2||p.classId==7);
    const auto idx=p.classId-1;const auto& ratio=ratios[(p.classId==11?9:idx)*80+level-1].values;
    if(const auto* armor=activeMoltenArmor(p,c)){
        const auto rating=int32_t(int64_t(std::max(0,s.attributes[4]))*moltenArmorSpiritPct(p,c,*armor)/100);
        s.ratings[5]=std::clamp(s.ratings[5]+rating,0,1000000);
        s.incomingCritReductionPct=armor->incomingCritReductionPct;
    }
    s.incomingCritReductionPct+=localTimedCritTakenReduction(p,c); // 4.407
    // the learned talents' negative MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE (Survival of the Fittest, which
    // the melee roll had missed) and MOD_ATTACKER_MELEE_CRIT_CHANCE (Demonic Resilience).
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&(d->passiveCritTakenReductionPct||d->passiveMeleeCritTakenPct))
        s.incomingCritReductionPct+=float(d->passiveCritTakenReductionPct)+float(d->passiveMeleeCritTakenPct);
    auto& bonus=s.ratingBonus;for(size_t i=0;i<8;++i)bonus[i]=s.ratings[i]*ratio[2+i];
    s.talentWeaponHitPct=weaponHitTalentBonus(p,c,s.offHand,feral);
    // Aura54 from Dual Wield Specialization is conditional on an actually
    // usable owned offhand weapon; merely learning the talent is insufficient.
    if(s.offHand)s.talentWeaponHitPct+=std::min(100u,dualHit);
    // a worn rune's MOD_SKILL defense (Stoneskin Gargoyle, Nerubian
    // Carapace) and MOD_PARRY_PERCENT (Sword-breaking / -shattering).
    const auto runes=localRuneEquipTotals(p,c);
    s.defense=std::floor(bonus[0])+float(runes.defense);s.hit=bonus[4]+s.talentWeaponHitPct;s.crit=std::max(0.f,(ratio[0]+agi*ratio[1])*100+bonus[5]);s.haste=bonus[6];
    // Player::UpdateExpertise: the rating's whole points plus MOD_EXPERTISE - an active seal's
    // zero amount raised by the paladin's EFFECT2 modifier (Glyph of Seal of Vengeance +10).
    int32_t auraExpertise=0;
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* seal=c.spell(a.spellId);seal&&seal->sealZeroExpertise&&seal->unsupportedReason.empty())auraExpertise+=localTalentCastModifier(p,c,*seal,12,false);
    // a learned talent's MOD_EXPERTISE (Weapon Expertise), no weapon requirement.
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveExpertise)auraExpertise+=d->passiveExpertise;
    s.expertise=std::max(0.f,std::floor(bonus[7])+float(auraExpertise))*.25f;
    // Unit::RollMeleeOutcomeAgainst / MeleeSpellHitResult: the attacker's MOD_COMBAT_RESULT_CHANCE
    // (VICTIMSTATE_DODGE) is added to the victim's dodge (Weapon Mastery -1/-2).
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveTargetDodgePct)s.targetDodge+=float(d->passiveTargetDodgePct);
    s.offHandCrit=s.crit;
    s.crit+=!feral && mh && mh->itemClass==2?
        localTalentWeaponCritPct(p,c,mh->itemClass,mh->subclass,mh->inventoryType):
        localTalentWeaponCritPct(p,c,UINT32_MAX,UINT32_MAX,UINT32_MAX);
    s.offHandCrit+=s.offHand?localTalentWeaponCritPct(p,c,oh->itemClass,oh->subclass,oh->inventoryType):
        localTalentWeaponCritPct(p,c,UINT32_MAX,UINT32_MAX,UINT32_MAX);
    s.crit+=localFeralCritPct(p,c);s.offHandCrit+=localFeralCritPct(p,c);
    // Aura 52 on a form boost has EquippedItemClass -1, so it applies to both
    // hands and to an unarmed form attack. Berserker Stance's 7381 is the only
    // producer among the nine modelled forms: +3%.
    {const auto formCrit=float(localFormBoostCritPct(p,c));s.crit+=formCrit;s.offHandCrit+=formCrit;}
    // 2.91: an any-weapon MOD_WEAPON_CRIT_PERCENT from a creature view (both hands and ranged).
    {const auto viewCrit=float(localPlayerViewSpellEffects(p,c).critPct);s.crit+=viewCrit;s.offHandCrit+=viewCrit;}
    // a raid aura's MOD_CRIT_PERCENT (Rampage): every weapon attack's crit.
    {const auto areaCrit=localAreaAuraWeaponCritPct(p,c);s.crit+=areaCrit;s.offHandCrit+=areaCrit;}
    s.armorPenetrationPct=localFormArmorPenetrationPct(p,c);
    const auto dodgeAgility=100*ratio[1]*dodgeScale[idx]/1.15f;
    // creature views on the character: MOD_HIT_CHANCE (aura 54; melee
    // and ranged, m_modMeleeHitChance), MOD_DODGE/PARRY/BLOCK_PERCENT (49/47/51;
    // Player::UpdateDodgePercentage adds them before the floor at zero) and a
    // disarm (aura 67: no useable main hand, so no parry - RollMeleeOutcomeAgainst).
    const auto views=localPlayerViewModifiers(p,1);
    const bool disarmed=views.disarmed;
    s.hit+=float(views.hitChancePct);
    // the character's own timed MOD_HIT_CHANCE (a weapon proc's: Felstriker).
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->buffMeleeHitPct&&d->unsupportedReason.empty())s.hit+=float(d->buffMeleeHitPct);
    // and the character's own MOD_DODGE_PERCENT buffs (the aspects of the
    // Monkey and the Dragonhawk), GetTotalAuraModifier beside the views'.
    // the learned talents' MOD_DODGE_PERCENT / MOD_PARRY_PERCENT: the non-diminishing part.
    float passiveDodge=0,passiveParry=0,passiveBlock=0;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)){passiveDodge+=d->passiveDodgePct;passiveParry+=d->passiveParryPct;passiveBlock+=d->passiveBlockPct;} // 4.544 MOD_BLOCK_PERCENT
    s.dodge=std::max(0.f,100*dodgeBase[idx]+s.base[1]*dodgeAgility+localFeralDodgePct(p,c)+diminish((agi-s.base[1])*dodgeAgility+bonus[1]+s.defense*.04f,dodgeCap[idx],k[idx])+float(views.dodgePct)+float(buffs.dodgePct)+passiveDodge);
    s.parry=canParry&&mh&&mh->itemClass==2&&!disarmed?std::max(0.f,5+diminish(bonus[2]+s.defense*.04f,parryCap[idx],k[idx])+float(views.parryPct)+float(buffs.parryPct)+float(runes.parryPct)+passiveParry):0; // 4.54 + Deterrence, 4.114 + the rune
    // and the character's own MOD_BLOCK_PERCENT buffs (Holy Shield).
    // Player::GetShieldBlockValue: (FLAT_MOD + strength / 2 - 10) * PCT_MOD (Shield Block).
    s.block=shield?std::max(0.f,5+bonus[3]+s.defense*.04f+float(views.blockPct)+float(buffs.blockPct)+passiveBlock):0;
    // a talent's MOD_SHIELD_BLOCKVALUE_PCT multiplies the same PCT_MOD (Shield Mastery).
    float blockValueMultiplier=buffs.blockValueMultiplier;
    blockValue+=buffs.blockValueFlat; // 4.896 the timed MOD_SHIELD_BLOCKVALUE auras: FLAT_MOD beside the items'
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveBlockValuePct)
        blockValueMultiplier*=1.f+float(d->passiveBlockValuePct)/100.f;
    forEachLocalItemEnchantAmount(p,150,0u,[&](int32_t pct){blockValueMultiplier*=1.f+float(pct)/100.f;}); // 4.972 Eternal Earthsiege
    s.blockValue=shield?uint32_t(float(std::max(int64_t(0),blockValue+oh->block+str/2-10))*blockValueMultiplier):0;
    s.shieldBlockValue=uint32_t(float(std::max(int64_t(0),blockValue+(shield?int64_t(oh->block):0)+str/2-10))*blockValueMultiplier);
    s.missBonus=diminish(s.defense*.04f,16,k[idx]);
    s.rangedMissBonus=-float(buffs.attackerRangedHitPct); // 4.31
    s.meleeMissBonus-=float(buffs.attackerMeleeHitPct); // 4.686 Improved Blink
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveAttackerMeleeMissPct)
        s.meleeMissBonus+=float(d->passiveAttackerMeleeMissPct); // 4.650 Frigid Dreadplate
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveAttackerRangedMissPct)
        s.rangedMissBonus+=float(d->passiveAttackerRangedMissPct); // 4.651 Arctic Winds
    s.deflect=float(std::clamp<int64_t>(buffs.deflectPct,0,100)); // 4.54
    return s;
}
LocalSpellCritStats localSpellCritStats(const LocalRealmPlayer& p,const LocalWorldContent& c){
    LocalSpellCritStats result;
    if(p.classId<1||p.classId>11||p.classId==10||p.level<1||p.level>80)return result;
    const auto key=unsigned(p.classId)*100+p.level;
    const auto it=std::lower_bound(std::begin(spellCritRatios),std::end(spellCritRatios),key,
        [](const auto& a,unsigned b){return unsigned(a.clazz)*100+a.level<b;});
    const auto stats=localMeleeStats(p,c);
    if(it==std::end(spellCritRatios)||unsigned(it->clazz)*100+it->level!=key||!stats.sourceStats)return result;
    int64_t rating=0;
    for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* item=worn(p,c,slot);item&&!item->scaling){
        const auto entry=std::lower_bound(std::begin(spellCritItems),std::end(spellCritItems),item->id,
            [](const auto& a,uint32_t b){return a.id<b;});
        if(entry!=std::end(spellCritItems)&&entry->id==item->id)rating+=entry->rating;
    }
    result.sourceStats=true;result.basePct=it->base*100;
    result.intellectPct=std::max(0,stats.attributes[3])*it->intellect*100;
    rating+=localTimedRating(p,c,10); // 4.139 CR_CRIT_SPELL
    result.itemRating=int32_t(std::clamp(rating,int64_t(0),int64_t(1000000)));
    if(const auto* armor=activeMoltenArmor(p,c))
        result.auraRating=int32_t(int64_t(std::max(0,stats.attributes[4]))*moltenArmorSpiritPct(p,c,*armor)/100);
    result.ratingPct=std::min(1000000,result.itemRating+result.auraRating)*it->ratingToPercent;
    result.talentPct=localTalentSpellCritPct(p,c);
    // 2.91: MOD_SPELL_CRIT_CHANCE from a creature view (m_baseSpellCritChance).
    // a raid aura's MOD_SPELL_CRIT_CHANCE (Moonkin Aura): m_baseSpellCritChance.
    float areaCrit=0;
    for(const auto& a:p.areaAuras)if(localAreaAuraApplies(p,a))
        if(const auto* d=c.spell(a.spellId);d&&d->areaAuraProfile&&a.amount)
            for(unsigned k=0;k<3;++k)if(((a.effectMask>>k)&1u)&&d->areaAuraTypes[k]==57)areaCrit+=float(a.amount);
    // Flametongue Weapon (Passive)'s zero MOD_SPELL_CRIT_CHANCE (EFFECT3) on each hand wearing the
    // imbue, raised by Glyph of Flametongue Weapon's SPELLMOD_EFFECT3 +2 (bp 1, die 1).
    if(localGlyphAuraActive(p,c,55451))
        for(const bool off:{false,true})if(const auto* stack=off?localOffHandStack(const_cast<LocalRealmPlayer&>(p)):localMainHandStack(p);stack&&stack->instance.temporaryEnchantId)
            for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
                if(const auto* d=c.spell(a.spellId);d&&d->weaponImbueKind==1&&d->weaponImbueEnchant==stack->instance.temporaryEnchantId&&d->unsupportedReason.empty()){areaCrit+=2.f;break;}
    result.crit=std::clamp(result.basePct+result.intellectPct+result.ratingPct+result.talentPct+float(localPlayerViewSpellEffects(p,c).spellCritPct)+areaCrit,0.f,100.f);
    return result;
}
// Player::_ApplyItemBonuses' ITEM_MOD_HASTE_SPELL_RATING and ITEM_MOD_HASTE_RATING
// on CR_HASTE_SPELL, as GetRatingBonusValue reads it: the worn items' rating
// (a scaling heirloom's rating is not in the table, as for the spell critical
// rating) times the class's scalar over the level's rating.
int32_t localSpellHasteRating(const LocalRealmPlayer& p,const LocalWorldContent& c){
    int64_t rating=0;
    for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* item=worn(p,c,slot);item&&!item->scaling){
        const auto entry=std::lower_bound(std::begin(spellHasteItems),std::end(spellHasteItems),item->id,
            [](const auto& a,uint32_t b){return a.id<b;});
        if(entry!=std::end(spellHasteItems)&&entry->id==item->id)rating+=entry->rating;
    }
    rating+=localTimedRating(p,c,19); // 4.139 CR_HASTE_SPELL
    return int32_t(std::clamp(rating,int64_t(0),int64_t(1000000)));
}
float localSpellHasteRatingPct(const LocalRealmPlayer& p,const LocalWorldContent& c){
    if(p.classId<1||p.classId>11||p.classId==10||p.level<1||p.level>80)return 0.f;
    const auto key=unsigned(p.classId)*100+p.level;
    const auto it=std::lower_bound(std::begin(spellHasteRatios),std::end(spellHasteRatios),key,
        [](const auto& a,unsigned b){return unsigned(a.clazz)*100+a.level<b;});
    if(it==std::end(spellHasteRatios)||unsigned(it->clazz)*100+it->level!=key)return 0.f;
    return float(localSpellHasteRating(p,c))*it->ratingToPercent;
}
// Player::GetRatingBonusValue(CR_ARMOR_PENETRATION): the worn items'
// ITEM_MOD_ARMOR_PENETRATION_RATING, the enchantments' and timed MOD_RATING auras'
// (localTimedRating), times the class's scalar over the level's rating.
float localArmorPenetrationRatingPct(const LocalRealmPlayer& p,const LocalWorldContent& c){
    if(p.classId<1||p.classId>11||p.classId==10||p.level<1||p.level>80)return 0.f;
    int64_t rating=0;
    for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* item=worn(p,c,slot);item&&!item->scaling){
        const auto entry=std::lower_bound(std::begin(armorPenetrationItems),std::end(armorPenetrationItems),item->id,
            [](const auto& a,uint32_t b){return a.id<b;});
        if(entry!=std::end(armorPenetrationItems)&&entry->id==item->id)rating+=entry->rating;
    }
    rating=std::clamp(rating+int64_t(localTimedRating(p,c,24)),int64_t(0),int64_t(1000000));
    const auto key=unsigned(p.classId)*100+p.level;
    const auto it=std::lower_bound(std::begin(armorPenetrationRatios),std::end(armorPenetrationRatios),key,
        [](const auto& a,unsigned b){return unsigned(a.clazz)*100+a.level<b;});
    if(it==std::end(armorPenetrationRatios)||unsigned(it->clazz)*100+it->level!=key)return 0.f;
    return float(rating)*it->ratingToPercent;
}
float localSpellCritFromIntellect(const LocalRealmPlayer& p,const LocalWorldContent& c){const auto s=localSpellCritStats(p,c);return s.basePct+s.intellectPct;}
float localSpellCritRatingBonus(const LocalRealmPlayer& p,const LocalWorldContent& c){return localSpellCritStats(p,c).ratingPct;}
int32_t localRangedCritRating(const LocalRealmPlayer& p,const LocalWorldContent& c){
    int64_t rating=localSpellCritStats(p,c).auraRating;
    for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* item=worn(p,c,slot);item&&!item->scaling){
        const auto entry=std::lower_bound(std::begin(spellCritItems),std::end(spellCritItems),item->id,
            [](const auto& a,uint32_t b){return a.id<b;});
        if(entry!=std::end(spellCritItems)&&entry->id==item->id)rating+=entry->rangedRating;
    }
    rating+=localTimedRating(p,c,9); // 4.139 CR_CRIT_RANGED
    return int32_t(std::clamp(rating,int64_t(0),int64_t(1000000)));
}
float localRangedCritRatingBonus(const LocalRealmPlayer& p,const LocalWorldContent& c){
    const auto key=unsigned(p.classId)*100+p.level;
    const auto it=std::lower_bound(std::begin(spellCritRatios),std::end(spellCritRatios),key,
        [](const auto& a,unsigned b){return unsigned(a.clazz)*100+a.level<b;});
    return p.level>=1&&p.level<=80&&it!=std::end(spellCritRatios)&&unsigned(it->clazz)*100+it->level==key?
        localRangedCritRating(p,c)*it->rangedRatingToPercent:0;
}
// SPELL_AURA_MOD_CRIT_PERCENT of the raid auras the character holds (Rampage).
float localAreaAuraWeaponCritPct(const LocalRealmPlayer& p,const LocalWorldContent& c){
    float crit=0;
    for(const auto& a:p.areaAuras)if(localAreaAuraApplies(p,a))
        if(const auto* d=c.spell(a.spellId);d&&d->areaAuraProfile&&a.amount)
            for(unsigned k=0;k<3;++k)if(((a.effectMask>>k)&1u)&&d->areaAuraTypes[k]==52)crit+=float(a.amount);
    return crit;
}
float localRangedCritChance(const LocalRealmPlayer& p,const LocalWorldContent& c){
    const auto stats=localMeleeStats(p,c);
    if(!stats.sourceStats || p.level<1 || p.level>80)return 0;
    const auto& ratio=ratios[(p.classId==11?9:p.classId-1)*80+p.level-1].values;
    const auto* form=localActiveForm(p);
    const bool feral=form&&(form->form==1||form->form==5||form->form==8||form->form==16);
    const auto* weapon=feral?nullptr:worn(p,c,17);
    const auto talent=weapon&&weapon->itemClass==2?
        localTalentWeaponCritPct(p,c,weapon->itemClass,weapon->subclass,weapon->inventoryType):
        localTalentWeaponCritPct(p,c,UINT32_MAX,UINT32_MAX,UINT32_MAX);
    return std::clamp((ratio[0]+stats.attributes[1]*ratio[1])*100+localRangedCritRatingBonus(p,c)+talent+localFeralCritPct(p,c)+
                      float(localPlayerViewSpellEffects(p,c).critPct)+localAreaAuraWeaponCritPct(p,c)/* 4.751 */,0.f,100.f);
}
float localSpellCritChance(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t schoolMask){
    if(!schoolMask||(schoolMask&~127u))return 0;
    // SpellDoneCritChance reads PLAYER_SPELL_CRIT_PERCENTAGE1 of the mask's first school.
    const unsigned school=unsigned(__builtin_ctz(schoolMask));
    return std::clamp(localSpellCritStats(p,c).crit+localSchoolSpellCritBonus(p,c,school),0.f,100.f);
}
float localSchoolSpellCritBonus(const LocalRealmPlayer& p,const LocalWorldContent& c,unsigned school){
    return school?float(localTalentSchoolSpellCritPct(p,c,school)):0.f;
}
float localSpellCritChance(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& d){
    const float base=localSpellCritChance(p,c,d.schoolMask);
    if(base<=0.f || d.sourceCantCrit)return 0.f;
    const auto flat=localTalentCastModifier(p,c,d,7,false);
    const auto pct=localTalentCastModifier(p,c,d,7,true);
    return std::clamp((base+float(flat))*float(100+pct)/100.f,0.f,100.f);
}
// the holder's timed negative MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE (63058).
float localTimedCritTakenReduction(const LocalRealmPlayer& p,const LocalWorldContent& c){
    float total=0;
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&d->buffAttackerCritReductionPct)total+=float(d->buffAttackerCritReductionPct);
    return total;
}
float localIncomingCritReductionPct(const LocalRealmPlayer& p,const LocalWorldContent& c){
    const auto* armor=activeMoltenArmor(p,c);float total=(armor?float(armor->incomingCritReductionPct):0)+localTimedCritTakenReduction(p,c);
    // a talent's negative MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE (Survival of the Fittest).
    if(!p.dead&&p.classId>=1&&p.classId<=11&&validLocalTalents(p))for(auto [id,rank]:p.talents)
        if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveCritTakenReductionPct&&
           (d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d))total+=float(d->passiveCritTakenReductionPct);
    // a talent's MOD_ATTACKER_SPELL_CRIT_CHANCE (Demonic Resilience; the magic schools only).
    if(!p.dead&&p.classId>=1&&p.classId<=11&&validLocalTalents(p))for(auto [id,rank]:p.talents)
        if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveSpellCritTakenPct&&
           (d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d))total+=float(d->passiveSpellCritTakenPct);
    return total;
}
uint32_t localClassBaseMana(const LocalRealmPlayer& p){const auto* base=classPool(p);return base?base->mana:0;}
uint32_t localClassBaseMana(uint8_t classId,uint8_t level){const auto* base=classPool(classId,level);return base?base->mana:0;}
LocalRegenerationRates localRegenerationRates(const LocalRealmPlayer& p,const LocalWorldContent& c){
    LocalRegenerationRates rate;
    // HasAuraType(SPELL_AURA_INTERRUPT_REGEN): a timed aura of this
    // map (Bloodrage's 29131).
    if(!p.dead&&p.health)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->buffInterruptRegen&&d->unsupportedReason.empty()&&!d->passive&&localHasTimedAura(*d))
            rate.interruptRegen=true;
    if(!p.dead&&p.health)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->buffEnergyRegenPct&&d->unsupportedReason.empty()&&!d->passive)
            rate.energyRegenPct+=d->buffEnergyRegenPct; // 4.292
    // a talent's MOD_POWER_REGEN_PERCENT of energy (Vitality).
    if(!p.dead&&p.health)for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveEnergyRegenPct)
        rate.energyRegenPct+=d->passiveEnergyRegenPct;
    // a talent's MOD_POWER_REGEN of rage (Anger Management).
    if(!p.dead&&p.health)for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveRagePer5Tenths)
        rate.rageTenthsPer5+=d->passiveRagePer5Tenths;
    // a talent's MOD_POWER_REGEN of runic power (Butchery).
    if(!p.dead&&p.health)for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveRunicPer5Tenths)
        rate.runicTenthsPer5+=d->passiveRunicPer5Tenths;
    const auto key=unsigned(p.classId)*100+p.level;
    const auto it=std::lower_bound(std::begin(regenRatios),std::end(regenRatios),key,[](const auto& a,unsigned b){return unsigned(a.clazz)*100+a.level<b;});
    const auto stats=localMeleeStats(p,c);
    if(it==std::end(regenRatios)||unsigned(it->clazz)*100+it->level!=key||!stats.sourceStats)return rate;
    rate.sourceValues=true;
    const double spirit=std::max(0,stats.attributes[4]);
    rate.healthSpiritPerSecond=std::min(50.0,spirit)*it->healthBase+std::max(0.0,spirit-50)*it->healthMore;
    // Player::RegenerateHealth: SPELL_AURA_MOD_HEALTH_REGEN_PERCENT (AddPct on
    // the spirit part out of combat) - the caster's own Health Funnel channel, -100.
    if(p.castChanneling)if(const auto* channel=c.spell(p.castingSpellId);channel&&channel->channelHealthRegenPct)
        rate.healthSpiritPerSecond=std::max(0.0,rate.healthSpiritPerSecond*(100.0+double(channel->channelHealthRegenPct))/100.0);
    int64_t mp5=0,hp5=0;
    for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* item=worn(p,c,slot);item&&!item->scaling){
        const auto entry=std::lower_bound(std::begin(regenItems),std::end(regenItems),item->id,[](const auto& a,uint32_t b){return a.id<b;});
        if(entry!=std::end(regenItems)&&entry->id==item->id){mp5+=entry->manaPer5;hp5+=entry->healthPer5;}
    }
    const auto enchantTotals=localItemEnchantTotals(p,c);{mp5+=enchantTotals.manaPer5; // 4.136 an enchantment's ITEM_MOD_MANA_REGENERATION
     hp5+=enchantTotals.healthPer5;} // 4.196 ITEM_MOD_HEALTH_REGEN: m_baseHealthRegen / 2.5 a tick, in combat too
    rate.healthItemPerSecond=double(std::clamp(hp5,int64_t(0),int64_t(1000000)))/5+double(std::clamp(enchantTotals.healthPerTick,0,1000000))/2; // 4.202 every 2-second tick, in combat too
    if(!p.dead&&p.health)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&(d->buffHealthRegenPer5||(d->foodMaxPct&&!d->foodMaxMana))&&d->unsupportedReason.empty()&&!d->passive&&localHasTimedAura(*d))
            rate.healthAuraPer5+=int64_t(d->foodMaxPct&&!d->foodMaxMana?a.procAmountSnapshot:uint32_t(d->buffHealthRegenPer5))*std::max<uint8_t>(1,std::min(a.stacks,d->maxAuraStacks)); // 4.207 the snapshot
    if(!p.dead&&p.health)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->buffHealthRegenInCombat&&d->unsupportedReason.empty()&&!d->passive&&localHasTimedAura(*d))
            rate.healthAlwaysPerTick+=d->buffHealthRegenInCombat; // 4.156
    rate.healthAlwaysPerTick=std::clamp<int64_t>(rate.healthAlwaysPerTick,-1000000,1000000);
    // OBS_MOD_HEALTH (Fel Armor) ticks with its aura since 4.50
    // (AuraEffect::HandlePeriodicHealAurasTick), in combat too.
    rate.healthAuraPer5=std::clamp<int64_t>(rate.healthAuraPer5,-1000000,1000000);
    if(localClassBaseMana(p)){
        uint32_t interruptedSpiritPct=0;
        double statManaPerSecond=0;
        // Derive from the confirmed learned rank, not knownSpells or aura icons.
        // Learning, rank replacement and reset therefore affect host and UI
        // together without an additional saved bonus or invalidation cache.
        if(!p.dead&&validLocalTalents(p))for(auto [id,rank]:p.talents){
            const auto* talent=localTalentSpell(c,id,rank);
            if(!talent||!talent->passive||!talent->unsupportedReason.empty()||
               !(talent->allowableClasses&(1u<<(p.classId-1))))continue;
            interruptedSpiritPct=std::min(100u,interruptedSpiritPct+uint32_t(talent->passiveManaRegenInterruptPct));
            for(size_t stat=0;stat<talent->passiveManaRegenStatPct.size();++stat)
                statManaPerSecond+=double(std::max(0,stats.attributes[stat]))*talent->passiveManaRegenStatPct[stat]/500.0;
        }
        // a timed self buff's MOD_MANA_REGEN_INTERRUPT (Mage Armor).
        if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
            if(const auto* d=c.spell(a.spellId);d&&d->buffManaRegenInterruptPct&&d->unsupportedReason.empty()&&!d->passive)
                // its EFFECT2 modifier from the caster's glyphs (Glyph of Mage Armor, a self buff).
                interruptedSpiritPct=std::min(100u,interruptedSpiritPct+uint32_t(std::max(0,int32_t(d->buffManaRegenInterruptPct)+
                    (d->buffManaRegenInterruptSlot==1&&(!a.casterGuid||a.casterGuid==p.guid)?localTalentCastModifier(p,c,*d,12,false):0))));
        rate.manaSpiritCoefficient=spirit*it->mana;
        // Player::UpdateManaRegen: the spirit part times GetTotalAuraMultiplierByMiscValue(
        // SPELL_AURA_MOD_POWER_REGEN_PERCENT, POWER_MANA) of a timed aura (Holy Concentration).
        double spiritRegenMultiplier=1.0;
        if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
            if(const auto* d=c.spell(a.spellId);d&&d->buffManaSpiritRegenPct&&d->unsupportedReason.empty()&&!d->passive)
                spiritRegenMultiplier*=1.0+d->buffManaSpiritRegenPct/100.0;
        const double spiritManaPerSecond=std::sqrt(double(std::max(0,stats.attributes[3])))*rate.manaSpiritCoefficient*spiritRegenMultiplier;
        const double fixedManaPerSecond=double(std::clamp(mp5,int64_t(0),int64_t(1000000)))/5+statManaPerSecond;
        // Aura 219 grants stat*percent/500 mana per second in both states.
        // Aura 134 retains only the spirit component during the five-second
        // rule; it never scales equipped MP5 or a timed aura's separate credit.
        // Formula reference: AzerothCore 4e80596c, Player::UpdateManaRegen.
        rate.manaInterruptedPerSecond=std::min(1000000.0,fixedManaPerSecond+spiritManaPerSecond*interruptedSpiritPct/100.0);
        rate.manaPerSecond=std::min(1000000.0,fixedManaPerSecond+spiritManaPerSecond);
    }
    // CONFIG_LOW_LEVEL_REGEN_BOOST: below level 15 the spirit health regeneration and the mana regeneration take
    // (2.066 - level x 0.066) (Player::RegenerateHealth / Regenerate(POWER_MANA)).
    if(p.level<15){const double boost=2.066-double(p.level)*0.066;rate.healthSpiritPerSecond*=boost;rate.manaPerSecond*=boost;rate.manaInterruptedPerSecond*=boost;}
    return rate;
}
uint32_t localRegenerationAuraManaPer5(const LocalRealmPlayer& p,const LocalWorldContent& c){
    if(p.dead||!p.health||!localClassBaseMana(p))return 0;
    uint64_t amount=0;
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive&&localHasTimedAura(*d)&&validLocalProc(*d)&&
           (!d->buffAbsorb||a.absorbRemaining)&&(!d->proc.charges||a.procCharges))
            amount+=localStackedAuraAmount(localStatAuraManaPer5(a,*d),std::min(a.stacks,d->maxAuraStacks));
    return uint32_t(std::min(amount,uint64_t(1000000)));
}
LocalResourcePools localResourcePools(const LocalRealmPlayer& p,const LocalWorldContent& c){
    LocalResourcePools pools;const auto* base=classPool(p);const auto stats=localMeleeStats(p,c);
    int64_t flatHealth=0,flatMana=0;
    for(size_t slot=0;slot<p.equipment.size();++slot){const auto id=p.equipment[slot];const auto* item=id?c.item(id):nullptr;
        if(!item||!localEquipmentFits(item->inventoryType,item->slot,slot))continue;
        uint64_t owned=0;for(const auto& stack:p.inventory)if(stack.itemId==id)owned+=stack.count;
        if(uint64_t(std::count(p.equipment.begin(),p.equipment.begin()+slot+1,id))>owned||localWornBroken(p,slot))continue; // 4.872
        if(const auto* source=localMeleeItem(id)){
            // Source Stamina is already counted through primary attributes.
            // Do not add the old catalog's Stamina*10 approximation a second time.
            if(source->scaling)continue;
            const auto it=std::lower_bound(std::begin(itemPools),std::end(itemPools),id,[](const auto& a,uint32_t b){return a.id<b;});
            if(it!=std::end(itemPools)&&it->id==id){flatHealth+=it->health;flatMana+=it->mana;}
        }else flatHealth+=item->maxHealth; // Explicit custom local item bonus.
    }
    if(base&&stats.sourceStats){
        pools.sourceValues=true;pools.baseHealth=base->health;pools.baseMana=base->mana;
        flatHealth+=base->health+localPrimaryPoolBonus(uint32_t(stats.attributes[2]),10);
        flatMana=base->mana?flatMana+base->mana+int64_t(localPrimaryPoolBonus(uint32_t(stats.attributes[3]),15)):0;
    }else{
        // A custom unsupported class/level retains a bounded legacy fallback.
        pools.baseHealth=100+uint32_t(std::max(uint8_t(1),p.level)-1)*25;
        pools.baseMana=100+uint32_t(std::max(uint8_t(1),p.level)-1)*10;
        flatHealth+=pools.baseHealth;flatMana+=pools.baseMana;
    }
    flatHealth+=uint64_t(localTalentBonus(p,c,false))+localStatAuraBonus(p,c,false);
    // a talent's MOD_INCREASE_HEALTH_PERCENT (Endurance Training): a TOTAL_PCT of UNIT_MOD_HEALTH per aura.
    if(p.classId>=1&&p.classId<=11&&validLocalTalents(p))
        for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveMaxHealthPct&&
            localTalentPrerequisitesReady(p,c,*d))flatHealth=flatHealth*(100+d->passiveMaxHealthPct)/100;
    // an enchantment's ITEM_MOD_HEALTH / ITEM_MOD_MANA: UNIT_MOD_HEALTH / MANA BASE_VALUE.
    const auto enchants=localItemEnchantTotals(p,c);
    flatHealth+=enchants.health;if(flatMana)flatMana+=enchants.mana;
    // a creature view's MOD_INCREASE_HEALTH (TOTAL_VALUE) and MOD_INCREASE_HEALTH_PERCENT (TOTAL_PCT, last).
    if(!p.harmfulAuras.empty()){const auto view=localPlayerViewSpellEffects(p,c);
        flatHealth=int64_t(double(flatHealth+view.maxHealthFlat)*double(view.maxHealthMultiplier));}
    pools.health=uint32_t(std::clamp(flatHealth,int64_t(1),int64_t(1000000)));
    // SPELL_AURA_MOD_INCREASE_ENERGY_PERCENT of mana (Hymn of Hope): a TOTAL_PCT of UNIT_MOD_MANA.
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* s=c.spell(a.spellId);s&&s->buffMaxManaPct&&s->unsupportedReason.empty())flatMana=flatMana*(100+s->buffMaxManaPct)/100;
    // a worn meta gem's MOD_INCREASE_ENERGY_PERCENT of mana (Beaming Earthsiege: 2 %).
    forEachLocalItemEnchantAmount(p,132,0u,[&](int32_t pct){flatMana=flatMana*(100+pct)/100;});
    // a talent's MOD_INCREASE_ENERGY_PERCENT of mana (Fel Vitality): a TOTAL_PCT of UNIT_MOD_MANA.
    if(p.classId>=1&&p.classId<=11&&validLocalTalents(p))
        for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveMaxManaPct&&
            localTalentPrerequisitesReady(p,c,*d))flatMana=flatMana*(100+d->passiveMaxManaPct)/100;
    pools.mana=uint32_t(std::clamp(flatMana,int64_t(0),int64_t(1000000)));
    return pools;
}
float localMeleeRatingBonus(const LocalRealmPlayer& p,const LocalWorldContent& c,int rating){
    if(rating==9)return localRangedCritRatingBonus(p,c);
    if(rating==10)return localSpellCritRatingBonus(p,c);
    constexpr int indexes[]={1,2,3,4,5,8,17,23};
    for(size_t i=0;i<8;++i)if(indexes[i]==rating)return localMeleeStats(p,c).ratingBonus[i];return 0;
}
uint32_t localMeleeArmor(const LocalRealmPlayer& p,const LocalWorldContent& c){
    const auto s=localMeleeStats(p,c);return armorFromAttributes(p,c,s.attributes[1],s.attributes);
}
float localWeaponTalentDamageMultiplier(const LocalRealmPlayer& p,const LocalWorldContent& c,bool off) {
    const auto* form=localActiveForm(p);
    if(form&&(form->form==1||form->form==5||form->form==8||form->form==16))return 1.f;
    if(off&&!localMeleeStats(p,c).offHand)return 1.f;
    const auto* item=worn(p,c,off?16:15);
    return item&&item->itemClass==2?localTalentWeaponDamageMultiplier(p,c,item->itemClass,item->subclass,item->inventoryType):1.f;
}
// Unit::CalcArmorReducedDamage's MOD_ARMOR_PENETRATION_PCT of an aura with an
// EquippedItemClass: IsItemFitToSpellRequirements against the attack type's weapon (Mace Specialization).
float localWeaponTalentArmorPenetrationPct(const LocalRealmPlayer& p,const LocalWorldContent& c,unsigned slot){
    if(p.dead||p.classId<1||p.classId>11||!validLocalTalents(p)||(slot!=15&&slot!=16&&slot!=17))return 0.f;
    // an aura with EquippedItemClass -1 (Serrated Blades) counts for every physical hit, no weapon asked.
    float pct=0.f;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveArmorPenetrationPct&&
        d->requiredItemClass==-1&&(d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d))pct+=float(d->passiveArmorPenetrationPct);
    const auto* form=localActiveForm(p);
    if(slot!=17&&form&&(form->form==1||form->form==5||form->form==8||form->form==16))return pct;
    const auto* item=worn(p,c,slot);
    if(!item||item->itemClass!=2)return pct;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveArmorPenetrationPct&&
        d->requiredItemClass==2&&(d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d)&&
        (!d->requiredItemSubclasses||(item->subclass<32&&(d->requiredItemSubclasses&(1u<<item->subclass))))&&
        (!d->requiredInventoryTypes||(item->inventoryType<32&&(d->requiredInventoryTypes&(1u<<item->inventoryType)))))
        pct+=float(d->passiveArmorPenetrationPct);
    return pct;
}
LocalWeaponAmounts localWeaponAmounts(const LocalRealmPlayer& p,const LocalWorldContent& c,bool off,bool normalized,bool applyDamageModifiers){
    const auto s=localMeleeStats(p,c);LocalWeaponAmounts a;
    float secondaryLow=0,secondaryHigh=0,secondaryMagicLow=0,secondaryMagicHigh=0;
    if(off&&!s.offHand){a.active=false;a.low=a.high=0;return a;}
    const auto* form=localActiveForm(p);const bool feral=form&&(form->form==1||form->form==5||form->form==8);
    // MOD_DISARM from a creature view (2.37): Player::CanUseAttackType is
    // false for the main hand, so CalculateMinMaxDamage and
    // SetRegularAttackTime read no weapon there (unarmed range, 2 s).
    const auto* item=!off&&localPlayerDisarmed(p)?nullptr:worn(p,c,off?16:15);
    if(feral){a.seconds=form->form==1?1.f:2.5f;a.apSeconds=a.seconds;a.low=std::min(60u,unsigned(p.level))*.85f*a.seconds;a.high=std::min(60u,unsigned(p.level))*1.25f*a.seconds;}
    else if(form&&form->form==16){
        // GetWeaponForAttack(useable=true) returns null in Ghost Wolf. The
        // regular swing becomes 2s, normalized AP uses the unarmed 2.4s, and
        // no offhand, weapon school or secondary damage is available. Source
        // CalculateMinMaxDamage still retains the stored primary weapon range
        // because this form has no explicit attack-speed override in the DBC.
        a.seconds=2;a.apSeconds=normalized?2.4f:2.f;
        if(item&&item->itemClass==2&&!item->scaling&&item->damage[0]<=item->damage[1]){
            a.low=item->damage[0];a.high=item->damage[1];
        }
    }
    else if(item&&item->itemClass==2&&item->delay&&item->scaling&&localHeirloomBonus(item->id,p.level).dps){
        // Player::_ApplyWeaponDamage: a scaling weapon's first damage is getDPSMod x Delay / 1000,
        // 70 % / 130 % of it as minimum / maximum.
        a.seconds=item->delay/1000.f;
        const float average=float(localHeirloomBonus(item->id,p.level).dps)*a.seconds;
        a.low=.7f*average;a.high=1.3f*average;
        a.apSeconds=normalized?(item->inventoryType==17?3.3f:item->subclass==15?1.7f:2.4f):a.seconds;
    }
    else if(item&&item->itemClass==2&&item->delay&&!item->scaling&&item->damage[0]<=item->damage[1]&&item->damage[2]<=item->damage[3]){
        a.low=a.high=0;a.seconds=item->delay/1000.f;
        if(item->school[0]==0){a.low=item->damage[0];a.high=item->damage[1];}
        else{a.magicLow=item->damage[0];a.magicHigh=item->damage[1];}
        if(item->school[1]==0){secondaryLow=item->damage[2];secondaryHigh=item->damage[3];}
        else{secondaryMagicLow=item->damage[2];secondaryMagicHigh=item->damage[3];}
        a.apSeconds=normalized?(item->inventoryType==17?3.3f:item->subclass==15?1.7f:2.4f):a.seconds;
    }else a.apSeconds=normalized?2.4f:a.seconds;
    a.low+=s.attackPower/14*a.apSeconds;a.high+=s.attackPower/14*a.apSeconds;
    // Rockbiter's ITEM_ENCHANTMENT_TYPE_TOTEM on the main hand (Player::ApplyEnchantment):
    // UNIT_MOD_DAMAGE_MAINHAND TOTAL_VALUE + amount x the item's Delay / 1000.
    if(!off&&!feral&&item&&item->itemClass==2&&item->delay&&!p.dead)
        if(const auto* stack=localMainHandStack(p);stack&&stack->instance.temporaryEnchantId)
            for(const auto& aura:p.statAuras)if(aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId)
                if(const auto* d=c.spell(aura.spellId);d&&d->weaponImbueKind==5&&d->weaponImbueEnchant==stack->instance.temporaryEnchantId){
                    const float add=float(d->weaponImbueAmount)*float(item->delay)/1000.f;a.low+=add;a.high+=add;break;}
    if(off){const float factor=.5f*offhandTalentMultiplier(p,c);a.low*=factor;a.high*=factor;a.magicLow*=factor;a.magicHigh*=factor;}
    // the hand's ITEM_ENCHANTMENT_TYPE_DAMAGE (a sharpening stone, Striking):
    // UNIT_MOD_DAMAGE_MAINHAND / OFFHAND TOTAL_VALUE (Player::UpdateDamageDoneMods).
    if(item&&!p.dead){const auto enchants=localItemEnchantTotals(p,c);const int32_t add=off?enchants.offHandDamage:enchants.mainHandDamage;
        if(add){a.low=std::max(0.f,a.low+float(add));a.high=std::max(0.f,a.high+float(add));}}
    // the caster's own physical MOD_DAMAGE_DONE (Tiger's Fury): TOTAL_VALUE of
    // UNIT_MOD_DAMAGE_MAINHAND / OFFHAND, after BASE_PCT (the off-hand half) and
    // before TOTAL_PCT (Player::CalculateMinMaxDamage).
    if(!p.dead)for(const auto& aura:p.statAuras)if(aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId)
        if(const auto* d=c.spell(aura.spellId);d&&d->buffWeaponDamage&&d->unsupportedReason.empty()&&!d->passive) {
            int32_t add=d->buffWeaponDamage;
            // SpellEffectInfo::CalcValue's RealPointsPerLevel at the level the aura holds (Enrage 12686).
            if(d->buffSpellPerLevel!=0.f&&aura.casterLevel) {
                int32_t level=aura.casterLevel;
                if(level>int32_t(d->maxLevel)&&d->maxLevel>0)level=int32_t(d->maxLevel);else if(level<int32_t(d->baseLevel))level=int32_t(d->baseLevel);
                level-=int32_t(std::max<uint32_t>(d->baseLevel,d->spellLevel));
                add+=int32_t(float(level)*d->buffSpellPerLevel);
            }
            add*=std::max<int32_t>(1,std::min(aura.stacks,d->maxAuraStacks)); // P13 times the stacks (Restless Strength 24662)
            a.low=std::max(0.f,a.low+float(add));a.high=std::max(0.f,a.high+float(add));
        }
    if(applyDamageModifiers){
        const float weaponFactor=!feral&&!(form&&form->form==16)&&item&&item->itemClass==2?
            localTalentWeaponDamageMultiplier(p,c,item->itemClass,item->subclass,item->inventoryType):1.f;
        const float factor=localTalentPhysicalDamageMultiplier(p,c)*localTimedDamageMultiplier(p,c,false)*weaponFactor;
        a.low*=factor;a.high*=factor;a.totalPct=factor;
        // Creature views on the player: MOD_DAMAGE_DONE (physical, TOTAL_VALUE
        // of UNIT_MOD_DAMAGE_MAINHAND) then MOD_DAMAGE_PERCENT_DONE (TOTAL_PCT).
        if(const auto mods=localPlayerViewModifiers(p,1);mods.damageDoneFlat||mods.damageDonePct){
            const float pct=1.f+float(std::max(-99,mods.damageDonePct))/100.f;
            a.low=std::max(0.f,(a.low+float(mods.damageDoneFlat))*pct);a.high=std::max(0.f,(a.high+float(mods.damageDoneFlat))*pct);
        }
    }
    a.primaryLow=a.low+a.magicLow;a.primaryHigh=a.high+a.magicHigh;
    // The source returns secondary item damage before applying offhand/AP
    // modifiers. Keep it outside both the baseline half and specialization.
    a.low+=secondaryLow;a.high+=secondaryHigh;a.magicLow+=secondaryMagicLow;a.magicHigh+=secondaryMagicHigh;
    return a;
}
uint32_t localMeleeSpecialAmount(float attackPower,uint32_t coefficientPct){
    if(!std::isfinite(attackPower)||attackPower<=0||!coefficientPct)return 0;
    return uint32_t(std::min(1000000.0,double(attackPower)*coefficientPct/100.0));
}
bool localRollMeleeSpecialBlock(const LocalRealmPlayer& p,const LocalRealmNpc& n,uint32_t roll){
    if((localNpcMeleeFlags(n.entry)&16)||!front(n.x,n.y,n.orientation,p.x,p.y))return false;
    const float chance=std::clamp(5.f+(int(p.level)-int(localNpcLevelForTarget(n,p.level)))*.2f,0.f,100.f); // 3.13: the creature's level for its target
    return roll<chance*100;
}
float localMeleeAuraHastePct(const LocalRealmPlayer& p,const LocalWorldContent& c){
    if(!p.guid||p.dead||!validLocalTalents(p)||p.statAuras.size()>kLocalMaxStatAuras)return 0;
    uint32_t percent=0;
    for(const auto& aura:p.statAuras){
        const auto* d=c.spell(aura.spellId);
        if(!aura.remainingMs||aura.mapId!=p.mapId||aura.instanceId!=p.instanceId||
           aura.casterGuid!=p.guid||!d||!d->triggeredOnly||!d->unsupportedReason.empty()||
           !d->meleeHastePct||!validLocalProc(*d)||
           d->proc.effect!=LocalProcEffect::ConsumeOwnerAuraCharge||
           !aura.procCharges||aura.procCharges>d->proc.charges||aura.stacks!=1||
           aura.absorbRemaining>1000000||aura.procCooldownMs>60000||aura.manaRegenRemainder>=5000||
           aura.procAmountSnapshot>1000000||(aura.hasProcAmountSnapshot!=(aura.procAmountSnapshot!=0))||
           aura.remainingMs>d->durationMs||!localProcChildTalentReady(p,c,*d))continue;
        // Dispatch keeps consumed auras until its root ends. An unrelated
        // zero-duration tombstone must not suppress this still-active aura.
        if(std::count_if(p.statAuras.begin(),p.statAuras.end(),[&](const auto& other){
            return other.remainingMs&&other.spellId==aura.spellId;
        })!=1)continue;
        // Flurry is one current-rank aura, never additive copies or old ranks.
        percent=std::max(percent,uint32_t(d->meleeHastePct));
    }
    return float(percent);
}
float localRendWeaponBonus(const LocalRealmPlayer& p,const LocalWorldContent& c){
    // Player::_ApplyWeaponDamage sums nothing for an unusable main hand: a
    // disarm unapplies the weapon (BASE_MINDAMAGE 1, BASE_MAXDAMAGE 2) and the
    // base attack time returns to BASE_ATTACK_TIME. Both damage entries count,
    // whatever their school. ApplyAttackTimePercentMod scales the attack time
    // field and m_modAttackSpeedPct together, so GetAttackTime is the weapon's.
    const auto* item=localPlayerDisarmed(p)?nullptr:worn(p,c,15);
    float low=1,high=2;uint32_t attackTime=2000;
    if(item&&item->itemClass==2&&item->delay&&!item->scaling&&item->damage[0]<=item->damage[1]&&item->damage[2]<=item->damage[3]) {
        low=float(item->damage[0])+float(item->damage[2]);high=float(item->damage[1])+float(item->damage[3]);attackTime=item->delay;
    }
    const float ap=localMeleeStats(p,c).attackPower;
    return ((low+high)/2+ap*float(int32_t(attackTime))/14000)*.2f;
}
// the weapon period localWeaponAmounts reads (its `seconds` and
// `active`), without the damage it also rolls up: the same branches in the
// same order - an off hand without one inactive, a feral form's fixed speed,
// Ghost Wolf's 2 s, a usable weapon's delay (none in a disarmed main hand),
// else the unarmed 2 s.
static bool localWeaponSeconds(const LocalRealmPlayer& p,const LocalWorldContent& c,bool off,const LocalMeleeStats& s,float& seconds){
    seconds=2;
    if(off&&!s.offHand)return false;
    const auto* form=localActiveForm(p);
    if(form&&(form->form==1||form->form==5||form->form==8)){seconds=form->form==1?1.f:2.5f;return true;}
    if(form&&form->form==16){seconds=2;return true;}
    const auto* item=!off&&localPlayerDisarmed(p)?nullptr:worn(p,c,off?16:15);
    if(item&&item->itemClass==2&&item->delay&&!item->scaling&&item->damage[0]<=item->damage[1]&&item->damage[2]<=item->damage[3])
        seconds=item->delay/1000.f;
    return true;
}
static float localMeleeSpeedWith(const LocalRealmPlayer& p,const LocalWorldContent& c,bool off,const LocalMeleeStats& s){
    float seconds=2;if(!localWeaponSeconds(p,c,off,s,seconds))return 0;
    struct{float seconds;}a{seconds};
    double multiplier=(1+double(s.haste)/100)*(1+double(localMeleeAuraHastePct(p,c))/100);
    // a totem's raid aura of MOD_MELEE_HASTE (Windfury Totem).
    if(!p.dead)multiplier*=localAreaMeleeHasteFactor(p,c);
    // a talent's MOD_MELEE_HASTE (Lightning Reflexes): ApplyAttackTimePercentMod per aura.
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);activeStatTalent(p,c,d)&&d->passiveMeleeHastePct)
        multiplier*=1+double(d->passiveMeleeHastePct)/100;
    // a self buff's MOD_MELEE_HASTE (Slice and Dice), one factor per aura.
    if(!p.dead)for(const auto& aura:p.statAuras)if(aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId)
        if(const auto* d=c.spell(aura.spellId);d&&d->buffMeleeHastePct&&d->unsupportedReason.empty()&&!d->passive)multiplier*=1+double(d->buffMeleeHastePct)/100;
    // Swift Retribution's 63531 EFFECT3 (MELEE_SLOW: attack and casting speed), the snapshot's second byte.
    if(!p.dead)for(const auto& aura:p.statAuras)if(aura.spellId==63531&&aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId&&aura.hasProcAmountSnapshot)
        multiplier*=1+double((aura.procAmountSnapshot>>8)&0xffu)/100;
    // Unit::ApplyAttackTimePercentMod for a creature's MOD_MELEE_HASTE view:
    // a positive amount divides the attack time, a negative one multiplies it.
    if(const auto viewHaste=localPlayerViewModifiers(p,1).hastePct;viewHaste>0)multiplier*=1+double(viewHaste)/100;
    else if(viewHaste<0)multiplier/=1+double(-viewHaste)/100;
    if(!std::isfinite(a.seconds)||!std::isfinite(multiplier)||a.seconds<=0||multiplier<=0)return 0;
    return float(std::clamp(double(a.seconds)/multiplier,.2,10.0));
}
float localMeleeSpeed(const LocalRealmPlayer& p,const LocalWorldContent& c,bool off){
    return localMeleeSpeedWith(p,c,off,localMeleeStats(p,c));
}
float localRescaledMeleeTimer(float remaining,float oldPeriod,float newPeriod){
    if(!std::isfinite(remaining)||remaining<=0||!std::isfinite(newPeriod)||newPeriod<=0)return 0;
    const auto boundedPeriod=std::clamp(double(newPeriod),.2,10.0);
    if(!std::isfinite(oldPeriod)||oldPeriod<=0)return float(boundedPeriod);
    // A scheduler or a weapon transition can leave more than one full period
    // remaining. Preserve that fraction too; only bound float overflow.
    return float(std::min(double(remaining)/oldPeriod*boundedPeriod,double(std::numeric_limits<float>::max())));
}
void localRescaleMeleeTimers(LocalRealmPlayer& p,float oldMainPeriod,float oldOffPeriod,const LocalWorldContent& c){
    const auto stats=localMeleeStats(p,c); // 4.72 once for both hands
    p.meleePeriodMain=localMeleeSpeedWith(p,c,false,stats);p.meleePeriodOff=localMeleeSpeedWith(p,c,true,stats);
    p.attackTimer=localRescaledMeleeTimer(p.attackTimer,oldMainPeriod,p.meleePeriodMain);
    p.offHandTimer=localRescaledMeleeTimer(p.offHandTimer,oldOffPeriod,p.meleePeriodOff);
}
namespace {
/// 4.1896 Unit::RollMeleeOutcomeAgainst (Unit.cpp:3016-3062): a creature victim that casts or channels
/// (IsNonMeleeSpellCast(false, false, true)) or is UNIT_STATE_CONTROLLED (stunned, fleeing, confused) dodges, parries and
/// blocks nothing; the miss, glancing, crushing and critical terms stay.
bool npcAvoidanceSuppressed(const LocalRealmNpc& n) {
    if(n.npcCastingSpellId||localNpcStunned(n)||localNpcFearControl(n))return true;
    for(const auto& a:n.controls)if(a.remainingMs&&a.kind==uint8_t(LocalNpcControlKind::Confuse))return true;
    return false;
}
}
LocalMeleeOutcome localRollPlayerMelee(const LocalRealmPlayer& p,const LocalRealmNpc& n,const LocalMeleeStats& s,bool special,uint32_t roll,uint32_t criticalRoll,bool offHand,LocalMeleeSpellRules rules,bool nextSwingQueued){
    const auto flags=localNpcMeleeFlags(n.entry);const float levelDiff=(int(localNpcLevelForTarget(n,p.level))-int(p.level))*5.f; // 3.13: GetUnitMeleeSkill(attacker) = getLevelForTarget * 5
    // GetWeaponSkillValue: the hand's current skill below the level maximum widens the miss, dodge, parry,
    // block and glancing terms (MeleeSpellMissChance, RollMeleeOutcomeAgainst's skillBonus); the critical keeps the
    // level's maximum (GetUnitCriticalChance).
    const float diff=levelDiff+localWeaponSkillDeficit(p,offHand);
    const float crit=(offHand?s.offHandCrit:s.crit)+float(n.attackerCritPct)+localNpcCritForCaster(n,p.guid)+(special?rules.critFlat:0.f); // 4.73 Unit::GetUnitCriticalChance's victim aura
    float sum=0;auto take=[&](float chance){sum+=std::max(0.f,chance)*100;return roll<sum;};
    // The special-attack critical is a separate roll after the hit result
    // (Unit::SpellDoneCritChance runs in Spell::DoAllEffectOnTarget once
    // MeleeSpellHitResult has returned SPELL_MISS_NONE); ALWAYS_HIT skips the
    // hit result entirely (Unit.cpp:3321-3322) and still reaches that roll.
    const auto specialCritical=[&]{return criticalRoll<std::max(0.f,crit-levelDiff*.04f)*100?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit;};
    if(special&&rules.alwaysHit)return specialCritical();
    // the dual-wield +19 %: a white swing only, and not while a next-swing
    // attack is CURRENT_MELEE_SPELL (Unit::MeleeSpellMissChance).
    // Unit::MeleeSpellMissChance: less the victim's MOD_ATTACKER_MELEE_HIT_CHANCE.
    const float attackerHit=float(localNpcBuffTotal(n,&LocalNpcBuff::attackerMeleeHitPct));
    if(take(std::clamp(5+(diff>10?1+(diff-10)*.4f:diff*.1f)+(s.offHand&&!special&&!nextSwingQueued?19:0)-s.hit-attackerHit,0.f,60.f)))return LocalMeleeOutcome::Miss;
    // SPELL_ATTR0_NO_ACTIVE_DEFENSE: "Same spells cannot be parry/dodge" -
    // MeleeSpellHitResult returns SPELL_MISS_NONE right after the miss roll
    // (Unit.cpp:3354-3355), before the mechanic resist, dodge, parry and block.
    if(special&&rules.noActiveDefense)return specialCritical();
    const auto it=std::lower_bound(std::begin(npcs),std::end(npcs),n.entry,[](const auto& a,uint32_t b){return a.id<b;});
    const bool boss=it!=std::end(npcs)&&it->id==n.entry&&it->rank==3;
    // 2.37: the creature's own MOD_DODGE/PARRY/BLOCK_PERCENT buffs enter
    // GetUnitDodgeChance / GetUnitParryChance / GetUnitBlockChance as
    // GetTotalAuraModifier terms.
    const float buffDodge=float(localNpcBuffTotal(n,&LocalNpcBuff::dodgePct)),buffParry=float(localNpcBuffTotal(n,&LocalNpcBuff::parryPct)),buffBlock=float(localNpcBuffTotal(n,&LocalNpcBuff::blockPct));
    const bool canAvoid=!npcAvoidanceSuppressed(n); // 4.1896
    if(!(special&&rules.noDodge)&&take(!canAvoid||flags&0x800000?0:(boss?5.85f:5.f)+buffDodge+s.targetDodge+diff*.04f-s.expertise))return LocalMeleeOutcome::Dodge;
    const bool facing=front(n.x,n.y,n.orientation,p.x,p.y)&&canAvoid;
    const float npcParry=(it!=std::end(npcs)&&it->id==n.entry?(it->rank==3?13.4f:it->type==7?5.f:0.f):0.f)+buffParry;
    if(take(!facing||(flags&4)||!(npcParry>0)?0:npcParry+diff*.04f-s.expertise))return LocalMeleeOutcome::Parry;
    // Active attacks have a separate crit roll after miss/dodge/parry, unlike white swings.
    if(special){
        // The full block of a COMPLETELY_BLOCKED spell (Unit.cpp:3475-3483):
        // GetUnitBlockChance 5 % - 0.04 per skill point, from the front, not
        // CREATURE_FLAG_EXTRA_NO_BLOCK. No accepted row reaches this arm at the
        // pin (localSpellFullyBlockable); a Block here is a nullified hit, not
        // the partial block of a white swing.
        if(rules.fullBlock&&take(!facing||(flags&16)?0:5+buffBlock+diff*.04f))return LocalMeleeOutcome::Block;
        return specialCritical();
    }
    if(take(!facing||(flags&16)?0:5+buffBlock+diff*.04f))return LocalMeleeOutcome::Block;
    if(take(localNpcLevelForTarget(n,p.level)>p.level?std::min(40.f,10+diff):0))return LocalMeleeOutcome::Glancing; // Unit.cpp:3092 GetLevel() < victim->getLevelForTarget(this)
    if(take(std::max(0.f,crit-levelDiff*.04f)))return LocalMeleeOutcome::Critical;
    return LocalMeleeOutcome::Hit;
}
LocalMeleeOutcome localRollNpcAgainstPet(const LocalRealmNpc& n,const LocalRealmPet& pet,uint32_t roll,float missBonus){
    // Creature attacker against an owned creature. The victim has no defence
    // rating, no shield and - for the beast families this realm can summon -
    // no parry, so only miss, dodge, crushing and the base critical remain.
    const float diff=(int(pet.level)-int(localNpcLevelForTarget(n,pet.level)))*5.f; // 3.13
    float sum=0;auto take=[&](float chance){sum+=std::max(0.f,chance)*100;return roll<sum;};
    // Unit::MeleeSpellMissChance: the victim's MOD_ATTACKER_MELEE_HIT_CHANCE (Warp) and the attacker's MOD_HIT_CHANCE
    // (Dust Cloud, Suffering) move the miss.
    if(take(std::clamp(5+missBonus+(diff>0?diff*.04f:diff*.02f)-float(localNpcBuffTotal(n,&LocalNpcBuff::hitChancePct)),0.f,60.f)))return LocalMeleeOutcome::Miss;
    const auto talents=localPetTalentMods(pet.spellBook); // 4.383 Natural Armor/Pet Barding dodge, Grace of the Mantis
    if(take(5+float(talents.dodgePct)+diff*.04f))return LocalMeleeOutcome::Dodge;
    if(take(localNpcLevelForTarget(n,pet.level)>=pet.level+4?-diff*2-15:0))return LocalMeleeOutcome::Crushing;
    if(take(5+float(talents.meleeCritTakenPct)-diff*.04f))return LocalMeleeOutcome::Critical;
    return LocalMeleeOutcome::Hit;
}
LocalMeleeOutcome localRollNpcAgainstNpc(const LocalRealmNpc& a,const LocalRealmNpc& n,uint32_t roll,float missBonus){
    const auto flags=localNpcMeleeFlags(n.entry),attackerFlags=localNpcMeleeFlags(a.entry);
    // 3.13: each creature's level for the other (a world boss: the other's level plus three).
    const int aLevel=int(localNpcLevelForTarget(a,n.level)),nLevel=int(localNpcLevelForTarget(n,a.level));const float diff=float(nLevel-aLevel)*5.f;
    float sum=0;auto take=[&](float chance){sum+=std::max(0.f,chance)*100;return roll<sum;};
    // A creature has neither hit rating nor expertise; its MOD_HIT_CHANCE buffs lower the miss.
    // 3.03: missBonus is the dual-wield penalty (Unit::MeleeSpellMissChance).
    if(take(std::clamp(5+missBonus+(diff>10?1+(diff-10)*.4f:diff*.1f)-float(localNpcBuffTotal(a,&LocalNpcBuff::hitChancePct)),0.f,60.f)))return LocalMeleeOutcome::Miss;
    const auto it=std::lower_bound(std::begin(npcs),std::end(npcs),n.entry,[](const auto& x,uint32_t b){return x.id<b;});
    const bool boss=it!=std::end(npcs)&&it->id==n.entry&&it->rank==3;
    const float buffDodge=float(localNpcBuffTotal(n,&LocalNpcBuff::dodgePct)),buffParry=float(localNpcBuffTotal(n,&LocalNpcBuff::parryPct)),buffBlock=float(localNpcBuffTotal(n,&LocalNpcBuff::blockPct));
    const bool canAvoid=!npcAvoidanceSuppressed(n); // 4.1896
    if(take(!canAvoid||flags&0x800000?0:(boss?5.85f:5.f)+buffDodge+diff*.04f))return LocalMeleeOutcome::Dodge;
    const bool facing=front(n.x,n.y,n.orientation,a.x,a.y)&&canAvoid;
    const float npcParry=(it!=std::end(npcs)&&it->id==n.entry?(it->rank==3?13.4f:it->type==7?5.f:0.f):0.f)+buffParry;
    if(take(!facing||(flags&4)||!(npcParry>0)?0:npcParry+diff*.04f))return LocalMeleeOutcome::Parry;
    if(take(!facing||(flags&16)?0:5+buffBlock+diff*.04f))return LocalMeleeOutcome::Block;
    if(take(aLevel>=nLevel+4&&!(attackerFlags&32)?-diff*2-15:0))return LocalMeleeOutcome::Crushing;
    if(take(5+float(localNpcBuffTotal(a,&LocalNpcBuff::critPct))-diff*.04f))return LocalMeleeOutcome::Critical;
    return LocalMeleeOutcome::Hit;
}
LocalMeleeOutcome localRollPetMelee(const LocalRealmPet& pet,const LocalRealmNpc& n,uint32_t roll,int32_t ownerCritPct){
    const auto flags=localNpcMeleeFlags(n.entry);const float diff=(int(localNpcLevelForTarget(n,pet.level))-int(pet.level))*5.f; // 3.13
    float sum=0;auto take=[&](float chance){sum+=std::max(0.f,chance)*100;return roll<sum;};
    // A creature attacker has neither hit rating nor expertise; the victim's
    // avoidance is the same creature table the player path reads.
    if(take(std::clamp(5+(diff>10?1+(diff-10)*.4f:diff*.1f),0.f,60.f)))return LocalMeleeOutcome::Miss;
    const auto it=std::lower_bound(std::begin(npcs),std::end(npcs),n.entry,[](const auto& a,uint32_t b){return a.id<b;});
    const bool boss=it!=std::end(npcs)&&it->id==n.entry&&it->rank==3;
    const float buffDodge=float(localNpcBuffTotal(n,&LocalNpcBuff::dodgePct)),buffParry=float(localNpcBuffTotal(n,&LocalNpcBuff::parryPct)),buffBlock=float(localNpcBuffTotal(n,&LocalNpcBuff::blockPct));
    const bool canAvoid=!npcAvoidanceSuppressed(n); // 4.1896
    if(take(!canAvoid||flags&0x800000?0:(boss?5.85f:5.f)+buffDodge+diff*.04f))return LocalMeleeOutcome::Dodge;
    const bool facing=front(n.x,n.y,n.orientation,pet.x,pet.y)&&canAvoid;
    const float npcParry=(it!=std::end(npcs)&&it->id==n.entry?(it->rank==3?13.4f:it->type==7?5.f:0.f):0.f)+buffParry;
    if(take(!facing||(flags&4)||!(npcParry>0)?0:npcParry+diff*.04f))return LocalMeleeOutcome::Parry;
    if(take(!facing||(flags&16)?0:5+buffBlock+diff*.04f))return LocalMeleeOutcome::Block;
    if(take(pet.level>=localNpcLevelForTarget(n,pet.level)+4&&!(flags&32)?-diff*2-15:0))return LocalMeleeOutcome::Crushing;
    if(take(5+float(localPetTalentMods(pet.spellBook).critPct)+float(ownerCritPct)-diff*.04f))return LocalMeleeOutcome::Critical; // 4.383 Spider's Bite; 4.793 Ferocity
    return LocalMeleeOutcome::Hit;
}
// Unit::MeleeSpellHitResult (Unit.cpp:3316-3486) for a creature's melee or
// ranged special against a player, roll in 0..10000. MeleeSpellMissChance keeps the
// victim's base miss and defense terms but never the dual-wield penalty; a
// creature has no expertise or hit auras. Crushing blows and crits do not
// exist for spells (SpellDoneCritChance returns -100 for creatures).
LocalMeleeOutcome localRollNpcMeleeSpell(const LocalRealmNpc& n,const LocalRealmPlayer& p,const LocalMeleeStats& s,
                                         const LocalSpellDefinition& d,uint32_t roll){
    if(d.sourceAlwaysHit)return LocalMeleeOutcome::Hit;
    // skillDiff = creature weapon skill - victim max skill = (n - p) * 5; 3.13: the creature's level for its target.
    const float diff=(int(p.level)-int(localNpcLevelForTarget(n,p.level)))*5.f;
    // 2.37: MOD_HIT_CHANCE on the creature (m_modMeleeHitChance) lowers its
    // miss chance before the clamp (Unit::MeleeSpellMissChance).
    // the victim's MOD_ATTACKER_RANGED_HIT_CHANCE for a RANGED-class spell.
    const float miss=d.sourceNoAttackMiss?0.f:std::clamp(5+(diff>0?diff*.04f:diff*.02f)+s.missBonus+(d.sourceDamageClass==3?s.rangedMissBonus:s.meleeMissBonus)-
                                                         float(localNpcBuffTotal(n,&LocalNpcBuff::hitChancePct)),0.f,60.f);
    uint32_t sum=uint32_t(miss*100.f);
    if(roll<sum)return LocalMeleeOutcome::Miss;
    if(d.sourceNoActiveDefense)return LocalMeleeOutcome::Hit;
    bool canDodge=!d.sourceNoAttackDodge,canParry=!d.sourceNoAttackParry;
    bool canBlock=d.sourceCompletelyBlocked&&!d.sourceDirectDamage;
    // Ranged attacks can only miss, be deflected or, as a COMPLETELY_BLOCKED
    // spell, be blocked. 4.54 the deflection (Deterrence): the attacker in the
    // victim's front, the victim not stunned.
    if(d.sourceDamageClass==3) {
        if(s.deflect>0&&!(localPlayerControl(p)&1u)&&front(p.x,p.y,p.orientation,n.x,n.y)){sum+=uint32_t(s.deflect*100.f);if(roll<sum)return LocalMeleeOutcome::Deflect;}
        canDodge=false;canParry=false;
    }
    // From behind a player can neither dodge nor parry nor block.
    if(!front(p.x,p.y,p.orientation,n.x,n.y)){canDodge=false;canParry=false;canBlock=false;}
    // IsNonMeleeSpellCast / UNIT_STATE_CONTROLLED: a casting or stunned
    // victim has no active defense.
    const bool casting=p.castingSpellId!=0||(localPlayerControl(p)&0xdu);
    const auto take=[&](bool allowed,float pct){
        int32_t chance=allowed&&!casting?int32_t(pct*100.f)+int32_t(diff*4.f):0;
        if(chance<0)chance=0;
        sum+=uint32_t(chance);return roll<sum;
    };
    if(canDodge&&take(true,s.dodge))return LocalMeleeOutcome::Dodge;
    if(canParry&&take(s.parry>0,s.parry))return LocalMeleeOutcome::Parry;
    if(canBlock&&take(s.block>0,s.block))return LocalMeleeOutcome::Block;
    return LocalMeleeOutcome::Hit;
}
// Unit::isSpellBlocked (Unit.cpp:3262-3286): partial block of a physical
// melee special, rolled separately; the attacker's skill lead raises it.
bool localNpcMeleeSpellBlocked(const LocalRealmNpc& n,const LocalRealmPlayer& p,const LocalMeleeStats& s,
                               const LocalSpellDefinition& d,uint32_t roll){
    if(d.sourceNoActiveDefense||d.sourceAlwaysHit||s.block<=0||p.castingSpellId||(localPlayerControl(p)&0xdu))return false;
    if(!front(p.x,p.y,p.orientation,n.x,n.y))return false;
    const float chance=s.block+(int(localNpcLevelForTarget(n,p.level))-int(p.level))*5.f*.04f; // 3.13
    return chance>0&&float(roll)<chance*100.f;
}
LocalMeleeOutcome localRollNpcMelee(const LocalRealmNpc& n,const LocalRealmPlayer& p,const LocalMeleeStats& s,uint32_t roll){
    const auto flags=localNpcMeleeFlags(n.entry);const float diff=(int(p.level)-int(localNpcLevelForTarget(n,p.level)))*5.f; // 3.13: GetMaxSkillValueForLevel(victim)
    float sum=0;auto take=[&](float chance){sum+=std::max(0.f,chance)*100;return roll<sum;};
    if(take(std::clamp(5+(diff>0?diff*.04f:diff*.02f)+s.missBonus+s.meleeMissBonus-float(localNpcBuffTotal(n,&LocalNpcBuff::hitChancePct)),0.f,60.f)))return LocalMeleeOutcome::Miss;
    // IsNonMeleeSpellCast / UNIT_STATE_CONTROLLED: no active defense while
    // casting or stunned.
    const bool facing=front(p.x,p.y,p.orientation,n.x,n.y)&&!p.castingSpellId&&!(localPlayerControl(p)&0xdu);
    // the attacker's SPELL_AURA_MOD_ENEMY_DODGE: dodge_chance x GetTotalAuraMultiplier, before the skill term.
    float enemyDodge=1.f;for(const auto& b:n.npcBuffs)if(b.enemyDodgePct&&(b.remainingMs||b.indefinite))enemyDodge*=1.f+float(b.enemyDodgePct)/100.f;
    if(take(facing?s.dodge*enemyDodge+diff*.04f:0))return LocalMeleeOutcome::Dodge;
    if(take(facing&&s.parry>0?s.parry+diff*.04f:0))return LocalMeleeOutcome::Parry;
    if(take(facing&&s.block>0?s.block+diff*.04f:0))return LocalMeleeOutcome::Block;
    // the victim's current defense skill: below the maximum it raises the crushing blow (capped at the maximum,
    // rating included) and the critical (GetDefenseSkillValue with the rating).
    const float defenseDeficit=localDefenseSkillDeficit(p),crushExtra=std::max(0.f,defenseDeficit-s.defense);
    if(take(localNpcLevelForTarget(n,p.level)>=p.level+4&&!(flags&32)?(-diff+crushExtra)*2-15:0))return LocalMeleeOutcome::Crushing; // Unit.cpp:3109
    // Unit::GetUnitCriticalChance: a creature's 5 % plus its MOD_WEAPON_CRIT_PERCENT auras.
    if(take(flags&0x20000?0:5+float(localNpcBuffTotal(n,&LocalNpcBuff::critPct))-(diff-defenseDeficit+s.defense)*.04f-s.incomingCritReductionPct))return LocalMeleeOutcome::Critical;
    return LocalMeleeOutcome::Hit;
}
// P4 pet PvP Unit::RollMeleeOutcomeAgainst for an owned creature swinging at a character: MeleeSpellMissChance with
// the pet's level x 5 against the victim's maximum skill; the victim's dodge / parry / block from the front, none
// while it casts or is controlled; no glancing (the victim is a player) and no crushing blow (IsControlledByPlayer);
// GetUnitCriticalChance's 5 % plus the owner-given pet crit, less ApplyResilience(CR_CRIT_TAKEN_MELEE) and the
// victim's defense.
LocalMeleeOutcome localRollPetMeleeAgainstPlayer(const LocalRealmPet& pet,const LocalRealmPlayer& p,const LocalMeleeStats& s,uint32_t roll,int32_t ownerCritPct,float resilienceCritReduction){
    const float diff=(int(p.level)-int(pet.level))*5.f;
    float sum=0;auto take=[&](float chance){sum+=std::max(0.f,chance)*100;return roll<sum;};
    if(take(std::clamp(5+(diff>0?diff*.04f:diff*.02f)+s.missBonus+s.meleeMissBonus,0.f,60.f)))return LocalMeleeOutcome::Miss;
    const bool facing=front(p.x,p.y,p.orientation,pet.x,pet.y)&&!p.castingSpellId&&!(localPlayerControl(p)&0xdu);
    if(take(facing?s.dodge+diff*.04f:0))return LocalMeleeOutcome::Dodge;
    if(take(facing&&s.parry>0?s.parry+diff*.04f:0))return LocalMeleeOutcome::Parry;
    if(take(facing&&s.block>0?s.block+diff*.04f:0))return LocalMeleeOutcome::Block;
    const float defenseDeficit=localDefenseSkillDeficit(p);
    if(take(5+float(localPetTalentMods(pet.spellBook).critPct)+float(ownerCritPct)-(diff-defenseDeficit+s.defense)*.04f-s.incomingCritReductionPct-resilienceCritReduction))return LocalMeleeOutcome::Critical;
    return LocalMeleeOutcome::Hit;
}
}

namespace wowee::game {
int32_t localItemEnchantSkillBonus(const LocalRealmPlayer& p,uint32_t skill){ // 4.157, 4.259 and the timed buffs' (stats())
    int32_t total=localItemEnchantSkillBonusInline(p,skill);
    for(const auto& [id,amount]:p.auraSkillBonus)if(id&&id==skill)total+=amount;
    return total;
}
}
