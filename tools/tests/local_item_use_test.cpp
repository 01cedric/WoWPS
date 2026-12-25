// 3.70 the consumables' on-use spells, part 1: healing and mana potions.
// Player::CastItemUseSpell casts the item's ITEM_SPELLTRIGGER_ON_USE spell
// with the item; Player::CanUseItem gates it (level); Spell::TakeCastItem
// spends the item (SpellCharges -1); Player::AddSpellAndCategoryCooldowns
// reads the item's SpellCategory 4 / SpellCategoryCooldown 60000, shared by
// every item spell of that category and family; a potion used in combat
// starts its cooldown only when combat ends (Player::UpdatePotionCooldown)
// and blocks every potion until then (SPELL_FAILED_NOT_READY).
// SpellHealingBonusDone adds nothing to a SPELLFAMILY_POTION heal;
// Spell::EffectEnergize gives a potion's mana to a character whose active
// power is not mana only when it has mana at all.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_cooldowns.hpp"
#include "game/local_forms.hpp"
#include "game/local_item_use_spells.hpp"
#include "game/local_spell_import.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kMinorHealing=118,kHealing=929,kMinorMana=2455,kMinorRejuvenation=2456,kMajorHealing=13446,kJerky=117,kStaff=50731;
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t classId,uint8_t level) {
        c->items.clear();
        for(const auto id:{kJerky,kMinorHealing,kHealing,kMinorMana,kMinorRejuvenation,kMajorHealing}) {
            LocalItemDefinition item;item.id=id;item.name="Potion "+std::to_string(id);item.stack=20;
            if(id==kJerky){item.name="Tough Jerky";item.heal=30;}
            c->items.push_back(item);
        }
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        p.classId=classId;p.race=1;p.level=level;
        p.resourceType=classId==1?LocalResourceType::Rage:LocalResourceType::Mana;
        const auto pools=localResourcePools(p,*c);p.maxHealth=pools.health;p.health=1;
        p.maxMana=classId==1?100:std::max<uint32_t>(pools.mana,1000);p.mana=0;
        p.knownSpells.clear();p.inventory.clear();p.equipment.fill(0);
        game.setRemoteNpcs({});
    }
    bool use(uint32_t item){return game.execute(p,{LocalAction::UseItem,0,item},{&p},message);}
    void mustUse(uint32_t item){if(!use(item)){std::cerr<<"use "<<item<<": "<<message<<"\n";std::abort();}}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p});ms-=step;}}
    uint32_t count(uint32_t id)const{uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==id)n+=s.count;return n;}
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
    // --- the table and the decoder -----------------------------------------------------------------
    {
        const auto* minor=localItemUseSpell(kMinorHealing);
        assert(minor&&minor->spell==439&&minor->charges==-1&&minor->cooldownMs==0&&minor->category==4&&minor->categoryCooldownMs==60000&&
               minor->subClass==kLocalItemSubClassPotion&&minor->requiredLevel==1);
        assert(localItemUseSpell(kMajorHealing)->requiredLevel==45&&localItemUseSpell(kJerky)->spell==433);
        size_t usable=0;for(const auto& row:kLocalItemUseSpells)if(const auto* d=find(row.spell);d&&d->itemSpell)++usable;
        const auto& heal=admitted(439);
        assert(heal.itemSpell&&heal.heal==70&&heal.healMax==90&&heal.spellFamily==13&&heal.healingSelfOnly&&!heal.castTimeMs&&!heal.allowableClasses);
        const auto& mana=admitted(437);
        assert(mana.itemSpell&&mana.energizeMana==140&&mana.energizeManaMax==180&&!mana.heal);
        const auto& rejuvenation=admitted(2370);
        assert(rejuvenation.heal==90&&rejuvenation.healMax==150&&rejuvenation.energizeMana==90&&rejuvenation.energizeManaMax==150);
        // A protection potion and food: other shapes (3.71 admits the
        // elixirs: local_item_buffs_test; 3.72 food and drink:
        // local_food_drink_test; 3.73 the protection potions' absorb:
        // local_item_triggers_test).
        assert(find(7242)&&!localItemPotionShape(*find(7242))&&find(433)&&!localItemPotionShape(*find(433)));
        // P13 the Lucky Lunar Rocket (21744 -> 26521): the realm's item-use script answers it by its item (the cluster on the
        // nearest Cluster Launcher, kLocalLunarRocketClusters) - its ACTIVATE_OBJECT / SUMMON at the nearby entries are not decoded.
        // P13 Hourglass Sand 23645: spell_scripts' SCRIPT_COMMAND_REMOVE_AURA of Brood Affliction: Bronze 23170 on the user.
        {const auto& sand=admitted(23645);assert(sand.itemRemoveAuraSpell==23170&&localItemOnUseShape(sand));}
        {const auto& rocket=admitted(26521);assert(rocket.itemRuntimeUse&&localItemOnUseShape(rocket)&&localLunarRocketCluster(21744)->spell==26521);}
        std::cout<<"PASS decoder: "<<imported.itemSpellsImported<<" on-use spells admitted ("<<usable<<" of "<<std::size(kLocalItemUseSpells)
                 <<" consumables), "<<imported.itemSpellsRefused<<" other on-use spells refused; Minor Healing Potion 439 heals 70-90, "
                   "Minor Mana Potion 437 gives 140-180 mana, Minor Rejuvenation Potion 2370 both 90-150\n";
    }
    const auto potions=std::vector<LocalSpellDefinition>{admitted(439),admitted(441),admitted(437),admitted(2370),admitted(17534)};
    // --- a healing potion ------------------------------------------------------------------------
    {
        Fixture f(potions,8,20);
        f.p.inventory={{kMinorHealing,2},{kHealing,1}};
        f.mustUse(kMinorHealing);
        // CalcValue's range 70-90 at this realm's midpoint, no bonus, no critical.
        assert(f.p.health==81&&f.count(kMinorHealing)==1&&!f.p.lastPotionItem);
        const auto spell=std::find_if(f.p.cooldowns.begin(),f.p.cooldowns.end(),[](const auto& a){return a.spellId==439;});
        assert(spell!=f.p.cooldowns.end()&&spell->remainingMs==60000);
        assert(std::any_of(f.p.categoryCooldowns.begin(),f.p.categoryCooldowns.end(),[](const auto& a){
            return a.category==(4u|kLocalItemCategoryCooldownFlag)&&a.family==13&&a.remainingMs==60000;}));
        // The category holds every potion of it: the other one too.
        assert(!f.use(kHealing)&&f.message=="Item is not ready yet"&&!f.use(kMinorHealing));
        f.advance(59750);assert(!f.use(kHealing));
        f.advance(250);f.p.health=1;f.mustUse(kHealing);assert(f.p.health==1+320&&!f.count(kHealing));
        // 893 spell power on the staff adds nothing to a potion's heal.
        f.advance(60000);f.p.equipment[15]=kStaff;f.p.health=1;f.mustUse(kMinorHealing);assert(f.p.health==81&&!f.count(kMinorHealing));
        std::cout<<"PASS healing potion: 80 health (70-90), the item spent, 60 s on the spell and on item category 4 "
                   "(Healing Potion refused until then, then 320 of 280-360); 893 spell power adds nothing\n";
    }
    // --- a mana potion ---------------------------------------------------------------------------
    {
        Fixture mage(potions,8,20);
        mage.p.inventory={{kMinorMana,1},{kMinorRejuvenation,1}};
        mage.mustUse(kMinorMana);assert(mage.p.mana==160&&!mage.count(kMinorMana));
        mage.advance(60000);mage.p.mana=0;mage.p.health=1;mage.mustUse(kMinorRejuvenation);assert(mage.p.mana==120&&mage.p.health==1+120);
        // A warrior has no mana: the potion is spent and gives nothing.
        Fixture warrior(potions,1,20);
        warrior.p.inventory={{kMinorMana,1}};
        warrior.mustUse(kMinorMana);assert(!warrior.p.mana&&!warrior.count(kMinorMana));
        // A druid in cat form: the mana kept aside.
        Fixture druid(potions,11,20);
        druid.p.inventory={{kMinorMana,1}};
        druid.p.formSpellId=768;druid.p.resourceType=LocalResourceType::Energy;druid.p.mana=100;druid.p.maxMana=100;
        druid.p.druidMana=0;druid.p.druidManaCapacity=500;
        druid.mustUse(kMinorMana);assert(druid.p.druidMana==160&&druid.p.mana==100);
        std::cout<<"PASS mana potion: 160 mana (140-180); Minor Rejuvenation Potion 120 health and mana; a warrior spends it "
                   "for nothing; a druid in cat form gains the mana it keeps aside\n";
    }
    // --- in combat -------------------------------------------------------------------------------
    {
        Fixture f(potions,8,20);
        f.p.inventory={{kMinorHealing,3},{kMinorMana,1}};
        auto npc=rewardNpc(10);npc.x=f.p.x+3.f;npc.health=npc.maxHealth=100000;f.game.setRemoteNpcs({npc});
        f.p.attackTarget=npc.guid;
        f.mustUse(kMinorHealing);
        assert(f.p.health==81&&f.p.lastPotionItem==kMinorHealing&&f.p.cooldowns.empty()&&f.p.categoryCooldowns.empty());
        f.p.maxHealth=f.p.health=1000000; // the creature's blows for two minutes
        assert(!f.use(kMinorMana)&&f.message=="Item is not ready yet");
        f.advance(120000);assert(f.p.lastPotionItem==kMinorHealing&&!f.use(kMinorHealing));
        // Out of combat, the cooldown starts: 60 s from here.
        f.p.attackTarget=0;f.game.setRemoteNpcs({});f.advance(250);
        assert(!f.p.lastPotionItem&&!f.use(kMinorMana));
        f.advance(59500);assert(!f.use(kMinorMana));
        f.advance(250);f.mustUse(kMinorMana);
        std::cout<<"PASS potion in combat: no cooldown while in combat but every potion not ready; after combat the 60 s start\n";
    }
    // --- Player::CanUseItem, and what stays as it was --------------------------------------------
    {
        Fixture f(potions,8,20);
        f.p.inventory={{kMajorHealing,1},{kJerky,1}};
        assert(!f.use(kMajorHealing)&&f.message=="You must reach level 45 to use that item"&&f.count(kMajorHealing)==1);
        f.p.level=45;f.p.maxHealth=100000;f.mustUse(kMajorHealing);assert(f.p.health==1+1400&&!f.count(kMajorHealing));
        // Tough Jerky without its Food (433) in the content keeps the older path
        // (3.72 admits that spell: the character sits and eats, local_food_drink_test).
        f.p.health=1;f.mustUse(kJerky);assert(f.p.health==31&&!f.count(kJerky));
        // The spell alone is not castable.
        f.p.knownSpells.push_back(439);
        assert(!f.game.execute(f.p,{LocalAction::CastSpell,f.p.guid,439},{&f.p},f.message)&&f.message=="This spell is cast through its item");
        std::cout<<"PASS requirements: Major Healing Potion refused below level 45 (then 1400 of 1050-1750); Tough Jerky without its spell keeps its old use; "
                   "a potion spell is not cast on its own\n";
    }
    // --- 4.1894 a long-recovery teleport item: Dimensional Ripper - Everlook (18984, Engineering 260, Goblin Engineer) --
    {
        const auto* use=localItemUseSpell(18984);
        assert(use&&use->spell==23442&&use->cooldownMs==14400000&&use->requiredSkill==202&&use->requiredSkillRank==260&&use->requiredSpell==20222);
        const auto& ripper=admitted(23442);
        assert(ripper.casterTeleport&&ripper.casterTeleportMap==1);
        Fixture f({ripper},8,60);
        LocalItemDefinition item;item.id=18984;item.name="Dimensional Ripper - Everlook";item.stack=1;
        f.c->items.push_back(item);f.game.useContent(f.c);
        f.p.inventory={{18984,1}};
        f.p.professions.push_back({202,300,300});
        assert(!f.use(18984)&&f.message=="You do not have the required proficiency for that item");
        f.p.knownSpells.push_back(20222);
        f.mustUse(18984);f.advance(12000);
        const auto spell=std::find_if(f.p.cooldowns.begin(),f.p.cooldowns.end(),[](const auto& a){return a.spellId==23442;});
        assert(spell!=f.p.cooldowns.end()&&spell->remainingMs>14400000-13000&&spell->remainingMs<=14400000);
        assert(f.count(18984)==1);
        std::cout<<"PASS long recovery: the transporter wants Goblin Engineer (PlayerStorage.cpp:2389), then teleports and holds its "
                   "4 h SpellCooldown (map "<<f.p.mapId<<")\n";
    }
    // --- 4.1899 Drakuru's Last Wish (43059): 57553 at TARGET_UNIT_TARGET_ANY, cast at the user, to its spell_target_position --
    {
        const auto* use=localItemUseSpell(43059);
        assert(use&&use->spell==57553&&use->charges==-1);
        const auto& wish=admitted(57553);
        assert(wish.casterTeleport&&wish.casterTeleportMap==571);
        Fixture f({wish},8,75);
        LocalItemDefinition item;item.id=43059;item.name="Drakuru's Last Wish";item.stack=1;
        f.c->items.push_back(item);f.game.useContent(f.c);
        f.p.inventory={{43059,1}};
        f.mustUse(43059);f.advance(3000);
        std::cout<<"wish: map="<<f.p.mapId<<" at ("<<f.p.x<<", "<<f.p.y<<", "<<f.p.z<<") count="<<f.count(43059)<<"\n";
        assert(f.p.mapId==571&&std::fabs(f.p.x-5875.43f)<0.5f&&std::fabs(f.p.y+1981.37f)<0.5f&&f.count(43059)==0);
        std::cout<<"PASS Drakuru's Last Wish teleports its user (571, 5875.43, -1981.37) and is spent\n";
    }
    // --- 4.1896 the Gossamer Potion's vision: Out of Body Experience 49097 there, Arugal Teleport Back 49098 at expiry -------
    {
        Fixture f({},8,75);
        LocalItemDefinition item;item.id=37661;item.name="Gossamer Potion";item.stack=1;
        item.useEvent.spellId=49097;item.useEvent.targetSelf=true;item.useEvent.castMs=2000;
        item.useEvent.questComplete={12327};item.useEvent.creditDelayMs=30000;
        item.useEvent.teleport=true;item.useEvent.teleportMapId=0;item.useEvent.teleportX=-481.042f;item.useEvent.teleportY=1492.95f;item.useEvent.teleportZ=19.9321f;
        item.useEvent.returnTeleport=true;item.useEvent.returnMapId=571;item.useEvent.returnX=3842.16f;item.useEvent.returnY=-3428.43f;
        item.useEvent.returnZ=293.105f;item.useEvent.returnO=1.8776f;
        f.c->items.push_back(item);f.game.useContent(f.c);
        f.p.mapId=571;f.p.x=3841.f;f.p.y=-3425.f;f.p.z=294.f;f.p.inventory={{37661,1}};
        f.mustUse(37661);f.advance(2500);
        assert(f.p.mapId==0&&std::abs(f.p.x+481.042f)<0.01f);
        f.advance(28000);assert(f.p.mapId==0);
        f.advance(2000);
        assert(f.p.mapId==571&&std::abs(f.p.x-3842.16f)<0.01f&&std::abs(f.p.y+3428.43f)<0.01f);
        std::cout<<"PASS vision: 49097 takes the user to map 0 for its 30 s, 49098 brings it back to Grizzly Hills\n";
    }
    std::cout<<"ALL ITEM USE TESTS PASSED\n";
}
