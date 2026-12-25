// 3.42 Unit::SpellDamageBonusDone / SpellHealingBonusDone for a character's
// spells: spell_bonus_data (the spell's row, else the first rank's), the
// effects' EffectBonusMultiplier without a row, the equipment's spell power
// (ITEM_MOD_SPELL_POWER / SPELL_DAMAGE_DONE / SPELL_HEALING_DONE),
// CalculateLevelPenalty and the rows' attack power bonuses - through the
// ordinary cast path (direct damage, direct heal, periodic damage).
#include "local_group_rewards_fixture.hpp"
#include "game/local_spell_bonus.hpp"
#include <cmath>
#include <iostream>

namespace {
constexpr uint32_t kStaff=50731; // item_template: ITEM_MOD_SPELL_POWER 893
constexpr uint32_t kSpellDamageItem=13113,kMixedItem=34967; // SPELL_DAMAGE_DONE 25; DAMAGE 5 + HEALING 4
void near(float actual,float expected){if(std::fabs(actual-expected)>1e-5f){std::cerr<<actual<<" != "<<expected<<"\n";std::abort();}}
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);LocalRealmNpc n=rewardNpc();std::string message;uint64_t seen=0;
    explicit Fixture(std::vector<LocalSpellDefinition> spells,uint8_t classId=8) {
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        for(auto& d:spells){p.knownSpells.push_back(d.id);c->spells.push_back(d);}
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        // 3.79 a fixed seed: the rolls no longer follow the clock.
        game.useContent(c);game.seedGameObjectRandom(342);
        p.classId=classId;p.level=80;p.health=p.maxHealth=100000;
        if(classId==1){p.resourceType=LocalResourceType::Rage;p.mana=p.maxMana=100;}else p.mana=p.maxMana=100000;
        n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=1;n.attackTimer=1000;
        game.setRemoteNpcs({n});
    }
    std::vector<LocalCombatEvent> events() {
        std::vector<LocalCombatEvent> r;for(const auto& e:game.combatEvents())if(e.sequence>seen)r.push_back(e);
        if(!r.empty())seen=r.back().sequence;return r;
    }
    // The amount the first landed event of `kind` carried (a missed or resisted
    // magic spell is cast again).
    uint32_t land(uint32_t spell,uint64_t target,LocalCombatEventKind kind,bool* critical=nullptr) {
        for(unsigned attempt=0;attempt<200;++attempt) {
            p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
            if(!game.execute(p,{LocalAction::CastSpell,target,spell},{&p},message)){std::cerr<<"cast "<<spell<<": "<<message<<"\n";std::abort();}
            for(const auto& e:events())if(e.kind==kind&&e.spell==spell&&!localOutcomeNullifiesDamage(e.outcome)&&!e.resisted) {
                if(critical)*critical=e.outcome==LocalMeleeOutcome::Critical;return e.attempted;
            }
        }
        std::cerr<<"spell "<<spell<<" never landed\n";std::abort();
    }
    // The first periodic tick of `spell`, cast on `target` again when the
    // cast missed or was resisted (no aura, so no tick in 4 s).
    uint32_t tick(uint32_t spell,uint64_t target) {
        for(unsigned attempt=0;attempt<200;++attempt) {
            p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
            if(!game.execute(p,{LocalAction::CastSpell,target,spell},{&p},message)){std::cerr<<"cast "<<spell<<": "<<message<<"\n";std::abort();}
            for(unsigned step=0;step<16;++step){game.tick(.25f,{&p});for(const auto& e:events())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==spell)return e.attempted;}
        }
        std::cerr<<"no tick of "<<spell<<"\n";std::abort();
    }
};
LocalSpellDefinition magic(uint32_t id,uint32_t damage) {
    LocalSpellDefinition d;d.id=id;d.name="Fixture "+std::to_string(id);d.clientSpell=true;d.sourceDamageClass=1;d.schoolMask=4;
    d.damage=d.damageMax=damage;d.range=40;d.sourceCantCrit=true;d.directEffectSlot=0;d.allowableClasses=0x7ff;return d;
}
}

int main() {
    // --- the tables ---------------------------------------------------------------
    {
        const auto* frostbolt=localSpellBonusRow(116);assert(frostbolt&&frostbolt->direct==0.172f&&!frostbolt->ap);
        const auto* top=localSpellBonusRow(42842);assert(top&&top->direct==0.857f);
        const auto* revenge=localSpellBonusRow(6572);assert(revenge&&revenge->ap==0.31f&&!revenge->direct);
        const auto* rake=localSpellBonusRow(1822);assert(rake&&rake->ap==0.01f&&rake->apDot==0.06f);
        assert(!localSpellBonusRow(78)); // Heroic Strike: a weapon strike, no row
        assert(localItemSpellPower(kStaff)->power==893&&localItemSpellPower(kSpellDamageItem)->damage==25);
        const auto* mixed=localItemSpellPower(kMixedItem);assert(mixed&&mixed->damage==5&&mixed->healing==4&&!mixed->power);
        LocalRealmPlayer p;p.equipment[15]=kStaff;p.equipment[2]=kSpellDamageItem;p.equipment[5]=kMixedItem;
        assert(localPlayerSpellPower(p,false)==893+25+5&&localPlayerSpellPower(p,true)==893+4);
        // Unit::CalculateLevelPenalty: SpellLevel 4 below MaxLevel 10, 60 % penalty,
        // (4 + 6) / level capped at 1.
        LocalSpellDefinition low;low.spellLevel=4;low.maxLevel=10;
        p.level=10;near(localSpellLevelPenalty(p,low),.4f);
        p.level=20;near(localSpellLevelPenalty(p,low),.5f*.4f);
        low.maxLevel=4;near(localSpellLevelPenalty(p,low),1.f); // SpellLevel >= MaxLevel
        low.maxLevel=0;near(localSpellLevelPenalty(p,low),1.f);
        std::cout<<"PASS tables: 1270 spell_bonus_data rows (own row or first rank), 2709 spell power items, CalculateLevelPenalty\n";
    }
    // --- direct damage: spell power x coefficient ------------------------------------
    {
        auto fireball=magic(133,100);            // spell_bonus_data 0.123
        auto noRow=magic(900050,100);noRow.bonusMultiplier={.5f,0,0}; // EffectBonusMultiplier without a row
        auto none=noRow;none.id=900051;none.sourceDamageClass=0;       // DmgClass NONE: no spell power
        auto ignoring=fireball;ignoring.id=900052;ignoring.sourceIgnoreCasterModifiers=true;ignoring.bonusMultiplier={1,0,0};
        Fixture f({fireball,noRow,none,ignoring});
        assert(f.land(133,f.n.guid,LocalCombatEventKind::SpellDamage)==100);
        f.p.equipment[15]=kStaff;f.p.equipment[2]=kSpellDamageItem;
        const int32_t power=893+25;
        assert(f.land(133,f.n.guid,LocalCombatEventKind::SpellDamage)==100+uint32_t(float(power)*.123f));
        assert(f.land(900050,f.n.guid,LocalCombatEventKind::SpellDamage)==100+uint32_t(float(power)*.5f));
        assert(f.land(900051,f.n.guid,LocalCombatEventKind::SpellDamage)==100);
        assert(f.land(900052,f.n.guid,LocalCombatEventKind::SpellDamage)==100);
        std::cout<<"PASS direct damage: +"<<uint32_t(float(power)*.123f)<<" from "<<power<<" spell power at 0.123; the effect's own multiplier without a row; none for DmgClass NONE or IGNORE_CASTER_MODIFIERS\n";
    }
    // --- the level penalty through a cast --------------------------------------------
    {
        auto low=magic(133,100);low.spellLevel=4;low.maxLevel=10;
        Fixture f({low});f.p.level=20;f.p.equipment[15]=kStaff;f.n.level=20;f.game.setRemoteNpcs({f.n});
        assert(f.land(133,f.n.guid,LocalCombatEventKind::SpellDamage)==100+uint32_t(893.f*.123f*(.5f*.4f)));
        std::cout<<"PASS level penalty: a level-4 rank at level 20 keeps 20 % of its bonus\n";
    }
    // --- healing: SPELL_POWER + SPELL_HEALING_DONE -----------------------------------
    {
        LocalSpellDefinition touch;touch.id=5185;touch.name="Healing Touch";touch.clientSpell=true;touch.sourceDamageClass=1;
        touch.schoolMask=8;touch.heal=touch.healMax=500;touch.range=40;touch.sourceCantCrit=true;touch.directEffectSlot=0;touch.allowableClasses=0x7ff;
        Fixture f({touch},11);f.p.health=1000;f.p.equipment[15]=kStaff;f.p.equipment[5]=kMixedItem;
        const auto healed=f.land(5185,f.p.guid,LocalCombatEventKind::DirectHeal);
        assert(healed==500+uint32_t(float(893+4)*.231f));
        std::cout<<"PASS direct heal: "<<healed<<" = 500 + (893 + 4 healing) x 0.231\n";
    }
    // --- periodic damage: the dot coefficient per tick ---------------------------------
    {
        auto corruption=magic(172,0);corruption.damage=corruption.damageMax=0;corruption.directEffectSlot=255;corruption.periodicEffectSlot=0;
        corruption.schoolMask=32;corruption.periodicDamage=corruption.periodicDamageMax=30;corruption.periodicIntervalMs=3000;corruption.durationMs=18000;
        Fixture f({corruption},9);f.p.equipment[15]=kStaff;
        const auto tick=f.tick(172,f.n.guid);
        assert(tick==30+uint32_t(893.f*.0624f));
        std::cout<<"PASS periodic damage: tick "<<tick<<" = 30 + 893 x 0.0624\n";
    }
    // --- attack power rows ----------------------------------------------------------------
    {
        LocalSpellDefinition hurl;hurl.id=57755;hurl.name="Heroic Throw";hurl.clientSpell=true;hurl.sourceDamageClass=2;hurl.schoolMask=1;
        hurl.damage=hurl.damageMax=12;hurl.range=30;hurl.directEffectSlot=0;hurl.allowableClasses=1;hurl.resourceType=1;
        Fixture f({hurl},1);
        const auto ap=localMeleeStats(f.p,*f.c).attackPower;assert(ap>0);
        bool critical=false;const auto hit=f.land(57755,f.n.guid,LocalCombatEventKind::SpellDamage,&critical);
        const auto expected=12+uint32_t(.5f*ap);
        assert(hit==expected*(critical?2u:1u));
        std::cout<<"PASS attack power row: Heroic Throw "<<hit<<" = 12 + 0.5 x "<<ap<<" attack power"<<(critical?" (critical)":"")<<"\n";
    }
    std::cout<<"ALL SPELL BONUS TESTS PASSED\n";
}
