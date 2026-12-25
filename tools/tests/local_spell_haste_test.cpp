// 3.85 a character's UNIT_MOD_CAST_SPEED with its equipment's CR_HASTE_SPELL
// (AzerothCore 4e80596): Player::_ApplyItemBonuses adds ITEM_MOD_HASTE_SPELL_RATING
// and ITEM_MOD_HASTE_RATING to the rating, Player::ApplyRatingMod applies the
// rating's percentage (GetRatingMultiplier: gtOCTClassCombatRatingScalar over
// gtCombatRatings) through Unit::ApplyCastTimePercentMod. The field shortens a
// MAGIC spell's cast time (Unit::ModSpellCastTime) and the category-133 global
// cooldown (Spell::TriggerGlobalCooldown), and for a spell of
// SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC - every channel - its duration
// (Spell::handle_immediate) and its periodic amplitude
// (AuraEffect::CalculatePeriodic): the same number of ticks in less time.
#include "local_group_rewards_fixture.hpp"
#include "game/local_cast_speed.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_world_catalog.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kRing=50714,kAmulet=50658; // Valanar's Other Signet Ring (78 haste), Amulet of the Silent Eulogy (68)
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;uint64_t seen=0;
    std::vector<LocalRealmPlayer*> all(){return {&p};}
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::shared_ptr<LocalWorldCatalog>& catalog,uint8_t classId,bool geared) {
        c->catalog=catalog;
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->npcs[0].health=10000000;c->npcs[0].level=80;c->npcs[0].damage=0;
        game.useContent(c);game.seedGameObjectRandom(385);
        p.classId=classId;p.race=1;p.level=80;p.maxHealth=100000;p.health=100000;
        p.resourceType=LocalResourceType::Mana;p.maxMana=p.mana=100000;
        p.knownSpells.clear();for(const auto& d:spells)if(!d.triggeredOnly&&!d.passive)p.knownSpells.push_back(d.id);
        p.inventory.clear();p.equipment.fill(0);
        if(geared){p.inventory.push_back({kRing,1});p.inventory.push_back({kAmulet,1});p.equipment[10]=kRing;p.equipment[1]=kAmulet;}
        auto n=rewardNpc(10);n.health=n.maxHealth=10000000;n.level=80;n.x=10;n.orientation=float(M_PI);
        game.setRemoteNpcs({n});
    }
    const LocalRealmNpc& npc(){return game.npcs()[0];}
    bool cast(uint32_t id){p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;return game.execute(p,{LocalAction::CastSpell,npc().guid,id},all(),message);}
    // A resisted channel channels nothing: cast again.
    void channel(uint32_t id){for(unsigned t=0;t<20;++t){fresh();if(!cast(id)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}if(p.castChanneling)return;}std::abort();}
    void run(float seconds){for(float t=0;t<seconds-1e-4f;t+=.1f)game.tick(.1f,all());}
    std::vector<LocalCombatEvent> fresh() {
        std::vector<LocalCombatEvent> out;
        for(const auto& e:game.combatEvents())if(e.sequence>seen)out.push_back(e);
        if(!game.combatEvents().empty())seen=std::max(seen,game.combatEvents().back().sequence);
        return out;
    }
};
}

int main(int argc,char** argv) {
    assert(argc==3);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab",
                          "SpellRuneCost","SpellRadius","SummonProperties","gtCombatRatings","gtOCTClassCombatRatingScalar"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    std::cout<<std::unitbuf;
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),t("SpellIcon"),
        t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"),t("SummonProperties"));
    game::detail::importClientTalents(imported,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly){
            if(!d.unsupportedReason.empty()){std::cerr<<id<<": "<<d.unsupportedReason<<"\n";std::abort();}return d;}
        std::cerr<<id<<" absent\n";std::abort();
    };
    auto catalog=std::make_shared<LocalWorldCatalog>();
    {std::string error;if(!catalog->load(argv[2],error)){std::cerr<<"catalog: "<<error<<"\n";return 1;}}
    // The rating's percentage straight from the tables: CR_HASTE_SPELL (19) of a level-80 mage.
    float ratio=0;
    {
        const auto* ratings=t("gtCombatRatings");const auto* scalars=t("gtOCTClassCombatRatingScalar");
        float scalar=0;for(uint32_t row=0;row<scalars->getRecordCount();++row)if(scalars->getUInt32(row,0)==(8-1)*32+19+1)scalar=scalars->getFloat(row,1);
        ratio=scalar/ratings->getFloat(19*100+80-1,0);
        assert(scalar==1.f&&std::abs(1.f/ratio-32.79f)<.01f);
    }
    // --- the rating -------------------------------------------------------------------------------------
    const auto& frostbolt=admitted(42842);const auto& missiles=admitted(42846);
    std::vector<LocalSpellDefinition> mage{frostbolt,missiles,admitted(42845),admitted(2895)};
    float factor=0;
    {
        Fixture naked(mage,catalog,8,false),geared(mage,catalog,8,true);
        assert(localSpellHasteRating(naked.p,*naked.c)==0&&localSpellHasteRatingPct(naked.p,*naked.c)==0.f&&localPlayerModCastSpeed(naked.p,*naked.c)==1.f);
        assert(localSpellHasteRating(geared.p,*geared.c)==146);
        const float pct=146.f*ratio;
        assert(std::abs(localSpellHasteRatingPct(geared.p,*geared.c)-pct)<1e-4f);
        factor=localPlayerModCastSpeed(geared.p,*geared.c);
        assert(std::abs(factor-100.f/(100.f+pct))<1e-6f);
        // An unequipped ring counts for nothing.
        geared.p.equipment[10]=0;assert(localSpellHasteRating(geared.p,*geared.c)==68);
        std::cout<<"PASS rating: Valanar's Other Signet Ring 78 + Amulet of the Silent Eulogy 68 = 146 CR_HASTE_SPELL, "<<pct
                 <<" % at 32.79 rating per percent (level 80); UNIT_MOD_CAST_SPEED "<<factor<<"\n";
    }
    // --- the cast time and the global cooldown ---------------------------------------------------------
    {
        Fixture f(mage,catalog,8,true);
        const auto base=localSpellCastTime(f.p,*f.c,frostbolt);
        assert(base==3000&&frostbolt.sourceDamageClass==1&&!frostbolt.sourceHasteAffectsPeriodic);
        const auto hasted=uint32_t(int64_t(float(base)*factor)),gcd=uint32_t(std::max(1000,int32_t(1500.f*factor)));
        assert(f.cast(42842)&&f.p.castTotalMs==hasted&&f.p.globalCooldownMs==gcd);
        // Wrath of Air's 5 % multiplies in (a second ApplyCastTimePercentMod).
        f.p.areaAuras.push_back({2895,f.p.mapId,f.p.instanceId,0xF140000000000001ULL,1,5,1,true});
        assert(std::abs(localPlayerModCastSpeed(f.p,*f.c)-factor*(100.f/105.f))<1e-6f);
        std::cout<<"PASS cast: Frostbolt 3000 -> "<<hasted<<" ms, its global cooldown 1500 -> "<<gcd<<" ms; Wrath of Air multiplies in\n";
    }
    // --- a channel: its duration and its trigger's amplitude ---------------------------------------------
    {
        Fixture f(mage,catalog,8,true);
        assert(missiles.sourceHasteAffectsPeriodic&&missiles.channelIntervalMs==1000&&missiles.durationMs==5000);
        const auto duration=uint32_t(int64_t(5000.f*factor)),amplitude=uint32_t(int64_t(1000.f*factor));
        assert(localPlayerHastedPeriodic(f.p,*f.c,missiles,5000)==duration&&localPlayerHastedPeriodic(f.p,*f.c,missiles,1000)==amplitude);
        f.channel(42846);
        assert(f.p.castChanneling&&f.p.castTotalMs==duration&&f.p.castRemainingMs==duration);
        // All five missiles fly within the shortened channel; then it ends.
        f.run(float(duration)/1000.f+.15f);
        unsigned count=0;for(const auto& e:f.fresh())if(e.spell==42845&&e.kind==LocalCombatEventKind::SpellDamage)++count;
        assert(count==5&&!f.p.castChanneling);
        // A spell without the attribute keeps its duration (Corruption's 18 s).
        assert(!admitted(47813).sourceHasteAffectsPeriodic&&localPlayerHastedPeriodic(f.p,*f.c,admitted(47813),18000)==18000);
        std::cout<<"PASS channel: Arcane Missiles 5000 -> "<<duration<<" ms, a missile every "<<amplitude<<" ms, all five fired; "
                   "Corruption (no SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC) keeps its duration\n";
    }
    // --- a periodic channel aura: Drain Life's ticks ----------------------------------------------------
    {
        Fixture f({admitted(47857)},catalog,9,true);
        const auto warlockFactor=localPlayerModCastSpeed(f.p,*f.c);
        const auto duration=uint32_t(int64_t(5000.f*warlockFactor));
        f.channel(47857);
        assert(f.p.castTotalMs==duration);
        f.run(float(duration)/1000.f+.15f);
        unsigned ticks=0;for(const auto& e:f.fresh())if(e.spell==47857&&e.kind==LocalCombatEventKind::PeriodicDamage)++ticks;
        assert(ticks==5&&!f.p.castChanneling);
        std::cout<<"PASS periodic: Drain Life 5000 -> "<<duration<<" ms with its five ticks\n";
    }
    std::cout<<"ALL SPELL HASTE TESTS PASSED\n";
}
