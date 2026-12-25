// 3.73 the consumables' on-use spells, part 4: TRIGGER_SPELL effects at the
// user (Spell::EffectTriggerSpell: a conjured food and drink's Food and
// Drink, a food's extra buff), protection potions (SPELL_AURA_SCHOOL_ABSORB
// of one school, CalcValue's dice at this realm's midpoint) and rage and
// energy potions (Spell::EffectEnergize: SPELLFAMILY_POTION reaches any
// power; Restore Energy's level rule; the reference's rage is x 10).
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_cooldowns.hpp"
#include "game/local_item_spell_shapes.hpp"
#include "game/local_item_use_spells.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_stand_state.hpp"
#include "game/local_stat_auras.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kMannaBiscuit=13724,kRefreshment=34762,kStaminaFood=13927,kFireProtection=6049,kThistleTea=7676,kRagePotion=5631;
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t classId,uint8_t level) {
        c->items.clear();
        for(const auto id:{kMannaBiscuit,kRefreshment,kStaminaFood,kFireProtection,kThistleTea,kRagePotion}) {
            LocalItemDefinition item;item.id=id;item.name="Item "+std::to_string(id);item.stack=20;c->items.push_back(item);
        }
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        p.classId=classId;p.race=1;p.level=level;
        p.resourceType=classId==1?LocalResourceType::Rage:classId==4?LocalResourceType::Energy:LocalResourceType::Mana;
        const auto pools=localResourcePools(p,*c);p.maxHealth=pools.health;p.health=1;
        if(classId==1||classId==4){p.maxMana=100;p.mana=0;}else{p.maxMana=pools.mana;p.mana=0;}
        p.knownSpells.clear();p.inventory.clear();p.equipment.fill(0);p.regenerationTickMs=0;
        game.setRemoteNpcs({});
    }
    bool use(uint32_t item){return game.execute(p,{LocalAction::UseItem,0,item},{&p},message);}
    void mustUse(uint32_t item){if(!use(item)){std::cerr<<"use "<<item<<": "<<message<<"\n";std::abort();}}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p});ms-=step;}}
    const LocalStatAura* aura(uint32_t spell)const{
        const auto it=std::find_if(p.statAuras.begin(),p.statAuras.end(),[&](const auto& a){return a.spellId==spell;});
        return it==p.statAuras.end()?nullptr:&*it;
    }
};
}

int main(int argc,char** argv) {
    assert(argc==2);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::importClientTalents(imported,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::retireUnreachablePassives(imported);
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){
            std::string why=d?d->unsupportedReason:"absent";
            for(const auto& r:imported.itemAudit)if(r.id==id)why=r.status;
            std::cerr<<id<<": "<<why<<"\n";std::abort();}
        return *d;
    };
    std::cout<<std::unitbuf;
    // --- the decoder -----------------------------------------------------------------------------
    size_t triggers=0,absorbs=0,energizes=0,items=0;
    {
        for(const auto& d:imported.spells)if(d.itemSpell&&!d.triggeredOnly) {
            triggers+=localItemTriggers(d);absorbs+=d.buffAbsorb!=0;energizes+=d.energizeOther!=0;
        }
        for(const auto& row:kLocalItemUseSpells)if(const auto* d=find(row.spell);d&&d->itemSpell&&!d->triggeredOnly)++items;
        const auto& biscuit=admitted(18071);
        assert(localItemTriggerShape(biscuit)&&biscuit.itemTriggerSpells[0]==25695&&biscuit.itemTriggerSpells[1]==25696);
        const auto& food=admitted(25695);const auto& drink=admitted(25696);
        assert(food.triggeredOnly&&food.buffHealthRegenPer5==358&&localSeatedAura(food)&&drink.manaPer5==735&&!drink.manaPer5DelayMs);
        const auto& refreshment=admitted(57085);
        assert(localItemRestShape(refreshment)&&refreshment.itemPeriodicTriggerSpell==57079&&refreshment.itemTriggerSpells[0]==45548&&
               refreshment.itemTriggerSpells[1]==57073);
        const auto& fed=admitted(57079);assert(fed.buffAttackPower==60&&fed.buffRangedAttackPower==60&&fed.buffStats[2]==40);
        const auto& staminaFood=admitted(18229);assert(staminaFood.buffHealthRegenPer5==162&&staminaFood.itemTriggerSpells[1]==18191);
        const auto& stamina=admitted(18191);assert(stamina.buffStats[2]==10&&!localSeatedAura(stamina));
        const auto& fire=admitted(7233);assert(fire.buffAbsorb==1300&&fire.absorbSchoolMask==4&&localItemBuffShape(fire));
        const auto& tea=admitted(9512);assert(tea.energizeOther==100&&tea.energizeOtherPower==3&&localItemPotionShape(tea));
        const auto& rage=admitted(6612);assert(rage.energizeOther==200&&rage.energizeOtherMax==400&&rage.energizeOtherPower==1);
        // A drink whose Well Fed has a rating (43722, MOD_RATING crit 0x700 +20 and spirit +20): AuraEffect::HandleModRating
        // applies it (4.139 the timed rating buffs), so the drink is admitted whole with its child.
        const auto& enlightened=admitted(43722);assert(enlightened.buffRating==20&&enlightened.buffRatingMask==0x700&&enlightened.buffStats[4]==20);
        const auto& rated=admitted(43706);assert(rated.itemPeriodicTriggerSpell==43722);
        std::cout<<"PASS decoder: "<<triggers<<" on-use spells with TRIGGER_SPELL children, "<<absorbs<<" absorbs, "<<energizes
                 <<" rage or energy energizes; "<<items<<" of "<<std::size(kLocalItemUseSpells)<<" consumables through their spell; "
                   "Enriched Manna Biscuit 18071 casts Food 25695 (358) and Drink 25696 (735); Fire Protection 7233 absorbs 1300 "
                   "(975-1625) fire; Thistle Tea 100 energy; Rage Potion 200-400 (x 10 rage)\n";
    }
    std::vector<LocalSpellDefinition> spells;
    for(const auto id:{18071u,25695u,25696u,57085u,45548u,57073u,57079u,18229u,18191u,7233u,9512u,6612u})spells.push_back(admitted(id));
    // --- a conjured food and drink -----------------------------------------------------------------
    {
        Fixture f(spells,8,45);
        f.p.inventory={{kMannaBiscuit,2}};
        f.mustUse(kMannaBiscuit);
        assert(f.p.standState==1&&f.aura(25695)&&f.aura(25696)&&!f.aura(18071)&&f.p.inventory[0].count==1);
        const auto health=f.p.health,mana=f.p.mana;f.advance(6000);
        assert(f.p.health>health+3*143&&f.p.mana>=mana+735*6/5);
        // Standing ends both.
        assert(f.game.execute(f.p,{LocalAction::StandStateChange,0,0},{&f.p},f.message)&&!f.aura(25695)&&!f.aura(25696));
        std::cout<<"PASS conjured food and drink: the biscuit sits the user down with Food (358 per 5 s: 143 a tick) and Drink "
                   "(735 per 5 s) at once; standing ends both\n";
    }
    // --- a refreshment with Well Fed, a food with a buff --------------------------------------------------
    {
        Fixture f(spells,8,70);
        f.p.inventory={{kRefreshment,1},{kStaminaFood,1}};
        f.mustUse(kRefreshment);
        assert(f.aura(57085)&&f.aura(45548)&&f.aura(57073)&&!f.aura(57079));
        f.advance(10000);assert(f.aura(57079));
        Fixture g(spells,8,40);g.p.inventory={{kStaminaFood,1}};
        const auto before=localMeleeStats(g.p,*g.c).attributes[2];
        g.mustUse(kStaminaFood);assert(g.aura(18229)&&g.aura(18191)&&localMeleeStats(g.p,*g.c).attributes[2]==before+10);
        // The buff is not seated: standing ends the food only.
        assert(g.game.execute(g.p,{LocalAction::StandStateChange,0,0},{&g.p},g.message)&&!g.aura(18229)&&g.aura(18191));
        std::cout<<"PASS refreshment and buff food: its Food and Drink and, after 10 s, Well Fed (+60 attack power, +40 stamina); a "
                   "food's triggered +10 stamina stays when the user stands\n";
    }
    // --- a protection potion ------------------------------------------------------------------------
    {
        Fixture f(spells,8,30);
        f.p.inventory={{kFireProtection,1}};
        f.p.maxHealth=f.p.health=5000;
        f.mustUse(kFireProtection);
        const auto* shield=f.aura(7233);assert(shield&&shield->absorbRemaining==1300);
        // Fire is absorbed, frost is not.
        const auto frost=localAbsorbDamage(f.p,*f.c,500,16);assert(frost==500&&f.aura(7233)->absorbRemaining==1300);
        const auto fire=localAbsorbDamage(f.p,*f.c,1000,4);assert(fire==0&&f.aura(7233)->absorbRemaining==300);
        const auto rest=localAbsorbDamage(f.p,*f.c,1000,4);assert(rest==700&&!f.aura(7233));
        assert(std::any_of(f.p.categoryCooldowns.begin(),f.p.categoryCooldowns.end(),[](const auto& a){
            return a.category==(4u|kLocalItemCategoryCooldownFlag)&&a.remainingMs==60000;}));
        std::cout<<"PASS Fire Protection Potion: 1300 fire absorbed (the midpoint of 975-1625), frost passes; potion category 4 for 60 s\n";
    }
    // --- rage and energy ----------------------------------------------------------------------------
    {
        Fixture warrior(spells,1,20);warrior.p.inventory={{kRagePotion,1}};
        warrior.mustUse(kRagePotion);assert(warrior.p.mana==30);
        Fixture druid(spells,11,20);druid.p.inventory={{kRagePotion,1}};
        druid.mustUse(kRagePotion);assert(!druid.p.mana);
        Fixture rogue(spells,4,40);rogue.p.inventory={{kThistleTea,2}};
        rogue.mustUse(kThistleTea);assert(rogue.p.mana==100);
        Fixture veteran(spells,4,80);veteran.p.inventory={{kThistleTea,1}};
        veteran.mustUse(kThistleTea);assert(veteran.p.mana==20); // 100 - 2 x (80 - 40)
        std::cout<<"PASS rage and energy: Rage Potion +30 rage (300 of 200-400, x 10) for a warrior, nothing for a druid in "
                   "caster form; Thistle Tea +100 energy at level 40, +20 at 80\n";
    }
    std::cout<<"ALL ITEM TRIGGER TESTS PASSED\n";
}
