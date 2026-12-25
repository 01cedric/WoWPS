// 3.68 SPELL_EFFECT_CREATE_ITEM of a character's spell (Spell::EffectCreateItem
// -> Spell::DoCreateItem): Conjure Food, Water and Refreshment, Create
// Soulstone, Spellstone and Firestone. The count is SpellEffectInfo::CalcValue
// (RealPointsPerLevel up to the spell's MaxLevel) clamped to the item's stack;
// Spell::CheckItems asks Player::CanStoreNewItem for that count at the start
// and again when the cast completes - the template's maxcount
// (Player::CanTakeMoreSimilarItems, the bank counted) and the bag room - and
// the reagent is taken only by a cast that completes. The catalog carries
// item_template.maxcount and ItemLimitCategory (patch_item_limit_catalog.py).
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_world_catalog.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kSoulShard=6265,kMuffin=5349,kCrystalWater=8079,kManaPie=43518,kManaStrudel=43523,kMinorSoulstone=5232;
constexpr uint32_t kFiller=25; // Worn Shortsword: one per stack

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint8_t classId,uint8_t level,const std::shared_ptr<LocalWorldCatalog>& catalog) {
        c->catalog=catalog;
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        p.classId=classId;p.race=1;p.level=level;p.resourceType=LocalResourceType::Mana;
        const auto pools=localResourcePools(p,*c);p.maxHealth=p.health=pools.health;p.maxMana=p.mana=std::max<uint32_t>(pools.mana,100000);
        p.knownSpells.clear();for(const auto& d:spells)p.knownSpells.push_back(d.id);
        p.inventory.clear();p.equipment.fill(0);
        game.setRemoteNpcs({});
    }
    bool cast(uint32_t id) {
        p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,p.guid,id},{&p},message);
    }
    void mustCast(uint32_t id){if(!cast(id)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p});ms-=step;}}
    // A cast of `id` that runs to completion.
    void conjure(uint32_t id){mustCast(id);advance(6000);assert(!p.castingSpellId);}
    uint32_t count(uint32_t id)const{uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==id)n+=s.count;return n;}
    void fill(size_t stacks){for(size_t k=0;k<stacks;++k)p.inventory.push_back({kFiller,1});}
};
}

int main(int argc,char** argv) {
    assert(argc==3);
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
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    const auto refused=[&](uint32_t id){
        if(const auto* d=find(id))return d->unsupportedReason;
        for(const auto& r:imported.audit)if(r.id==id)return r.status;
        return std::string("absent");};
    auto catalog=std::make_shared<LocalWorldCatalog>();
    {std::string error;if(!catalog->load(argv[2],error)){std::cerr<<"catalog: "<<error<<"\n";return 1;}}
    std::cout<<std::unitbuf;
    // --- the decoder -------------------------------------------------------------------------------
    {
        struct Row{uint32_t spell,item,count;float perLevel;};
        const Row rows[]={
            {587,5349,2,2},{597,1113,2,2},{990,1114,2,2},{6129,1487,2,2},{10144,8075,2,2},{10145,8076,2,2},{28612,22895,10,2},{33717,22019,10,2},
            {5504,5350,2,2},{5505,2288,2,2},{5506,2136,2,2},{6127,3772,2,2},{10138,8077,2,2},{10139,8078,2,2},{10140,8079,10,2},{37420,30703,10,2},{27090,22018,10,2},
            {42955,43518,20,0},{42956,43523,20,0},
            {693,5232,1,0},{20752,16892,1,0},{20755,16893,1,0},{20756,16895,1,0},{20757,16896,1,0},{27238,22116,1,0},{47884,36895,1,0},
            {2362,41191,1,0},{17727,41192,1,0},{17728,41193,1,0},{28172,41194,1,0},{47886,41195,1,0},{47888,41196,1,0},
            {6366,41170,1,0},{17951,41169,1,0},{17952,41171,1,0},{17953,41172,1,0},{27250,40773,1,0},{60219,41173,1,0},{60220,41174,1,0}};
        for(const auto& r:rows) {
            const auto& d=admitted(r.spell);
            if(d.createItemId!=r.item||d.createItemCount!=r.count||d.createItemPerLevel!=r.perLevel||d.damage||d.heal||d.durationMs) {
                std::cerr<<r.spell<<": item "<<d.createItemId<<" x"<<d.createItemCount<<" +"<<d.createItemPerLevel<<"\n";std::abort();
            }
            const bool warlock=&r-rows>=19; // the Create Soulstone / Spellstone / Firestone rows
            assert(warlock?d.reagentItems[0]==kSoulShard&&d.reagentCounts[0]==1:!d.reagentItems[0]);
        }
        // Conjure Mana Gem: its EFFECT_1 names the recast and its gems an
        // ItemLimitCategory - neither is implemented.
        for(const auto id:{759u,3552u,10053u,10054u,27101u,42985u})
            if(refused(id)!="Conjure Mana Gem's recharge cast and its gem's ItemLimitCategory are not implemented"){std::cerr<<id<<": "<<refused(id)<<"\n";std::abort();}
        std::cout<<"PASS decoder: "<<std::size(rows)<<" create-item ranks (Conjure Food 1-8, Water 1-9, Refreshment 1-2, Create Soulstone 1-7,"
                   " Spellstone 1-6, Firestone 1-7) with their items, counts and Soul Shard; Conjure Mana Gem refused ("<<refused(759)<<")\n";
    }
    // --- the catalog's limits ------------------------------------------------------------------------
    {
        LocalItemDefinition item;std::string error;
        const auto limit=[&](uint32_t id){assert(catalog->item(id,item,error));return std::make_pair(item.maxCount,item.itemLimitCategory);};
        assert(limit(kMinorSoulstone)==std::make_pair(1u,uint16_t(0))&&limit(kSoulShard)==std::make_pair(32u,uint16_t(0)));
        assert(limit(kMuffin)==std::make_pair(0u,uint16_t(0))&&limit(kManaStrudel)==std::make_pair(80u,uint16_t(0)));
        assert(limit(5514)==std::make_pair(0u,uint16_t(4))); // Mana Agate
        std::cout<<"PASS catalog: item_template maxcount (Minor Soulstone 1, Soul Shard 32, Conjured Mana Strudel 80, Conjured Muffin none) and"
                   " ItemLimitCategory (Mana Agate 4)\n";
    }
    // --- CalcValue's level term and the stack clamp ---------------------------------------------------------
    {
        const auto& food=admitted(587);
        for(const auto& [level,expected]:std::vector<std::pair<uint8_t,uint32_t>>{{6,2},{10,10},{20,20},{80,20}}) {
            Fixture f({food},8,level,catalog);
            f.conjure(587);
            if(f.count(kMuffin)!=expected){std::cerr<<"level "<<unsigned(level)<<": "<<f.count(kMuffin)<<" muffins\n";std::abort();}
        }
        Fixture f({admitted(10140)},8,80,catalog);
        f.conjure(10140);assert(f.count(kCrystalWater)==20);
        std::cout<<"PASS count: Conjure Food 1 makes 2 + 2 x (level - 6) up to its MaxLevel 15 (2, 10, 20 at 6, 10, 20), Conjure Water 7"
                   " 10 + 2 x 5 = 20 at 80\n";
    }
    // --- the bags -----------------------------------------------------------------------------------
    {
        const auto& food=admitted(587);
        {
            Fixture f({food},8,10,catalog);
            f.p.inventory.push_back({kMuffin,15});
            f.conjure(587);assert(f.count(kMuffin)==25&&f.p.inventory.size()==2);
        }
        {
            // 23 full slots and 15 muffins: 5 fit, 10 are asked - refused at the start.
            Fixture f({food},8,10,catalog);
            f.fill(23);f.p.inventory.push_back({kMuffin,15});
            assert(!f.cast(587)&&f.message=="Inventory is full"&&f.count(kMuffin)==15);
            // With room at the start, bags filled during the cast: Spell::cast re-runs CheckCast.
            f.p.inventory.pop_back();f.p.inventory.pop_back();
            f.mustCast(587);f.fill(2);
            f.advance(6000);assert(!f.p.castingSpellId&&f.count(kMuffin)==0);
        }
        std::cout<<"PASS bags: 10 muffins join a stack of 15 (20 + 5); refused when they do not all fit, at the start or at completion\n";
    }
    // --- maxcount -------------------------------------------------------------------------------------
    {
        const auto& stone=admitted(693);
        Fixture f({stone},9,20,catalog);
        assert(!f.cast(693)&&f.message=="Missing reagent: Soul Shard");
        f.p.inventory.push_back({kSoulShard,2});
        f.conjure(693);assert(f.count(kMinorSoulstone)==1&&f.count(kSoulShard)==1);
        assert(!f.cast(693)&&f.message=="You can't carry any more of those items"&&f.count(kSoulShard)==1);
        // GetItemCount(entry, true): one in the bank counts as well.
        f.p.inventory.erase(std::remove_if(f.p.inventory.begin(),f.p.inventory.end(),[](const auto& s){return s.itemId==kMinorSoulstone;}),f.p.inventory.end());
        f.p.bank[0]={kMinorSoulstone,1};
        assert(!f.cast(693)&&f.message=="You can't carry any more of those items");
        f.p.bank[0]={};
        // A soulstone arriving during the cast: refused at completion, the shard kept.
        f.mustCast(693);f.p.inventory.push_back({kMinorSoulstone,1});f.advance(6000);
        assert(!f.p.castingSpellId&&f.count(kSoulShard)==1&&f.count(kMinorSoulstone)==1);
        const auto& strudel=admitted(42956);
        Fixture g({strudel},8,80,catalog);
        g.p.inventory={{kManaStrudel,20},{kManaStrudel,20},{kManaStrudel,20}};
        g.conjure(42956);assert(g.count(kManaStrudel)==80);
        assert(!g.cast(42956)&&g.message=="You can't carry any more of those items");
        g.p.inventory={{kManaStrudel,20},{kManaStrudel,20},{kManaStrudel,20},{kManaStrudel,10}};
        assert(!g.cast(42956)&&g.message=="You can't carry any more of those items"); // 70 + 20 > 80: all 20 are asked
        Fixture h({admitted(42955)},8,80,catalog);
        h.conjure(42955);assert(h.count(kManaPie)==20);
        std::cout<<"PASS maxcount: one Minor Soulstone (a shard spent; a second refused, also with one in the bank; none made and the shard"
                   " kept when one arrives during the cast); Mana Strudel to 80, not from 70; 20 Mana Pies\n";
    }
    std::cout<<"ALL CREATE ITEM TESTS PASSED\n";
}
