// 3.81 ItemLimitCategory.dbc and Create Healthstone. Player::
// CanTakeMoreSimilarItems weighs, after maxcount, the item's
// ItemLimitCategory: in mode HAVE every owned item of the category (bags and
// bank) against its MaxCount; Spell::CheckItems' SPELL_EFFECT_CREATE_ITEM arm
// answers any store error of such an item with SPELL_FAILED_TOO_MANY_OF_ITEM,
// and Spell::DoCreateItem creates nothing on it. spell_warl_create_healthstone
// (SCRIPT_EFFECT) checks CanStoreNewItem(iTypes[rank - 1][0], 1) and creates
// iTypes[rank - 1][Improved Healthstone's rank]; every healthstone is in
// category 3 (one owned).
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
constexpr uint32_t kSoulShard=6265,kFiller=25; // Worn Shortsword: one per stack
constexpr uint32_t kCreate[]={6201,6202,5699,11729,11730,27230,47871,47878};
constexpr uint32_t kStones[8][3]={{5512,19004,19005},{5511,19006,19007},{5509,19008,19009},{5510,19010,19011},
    {9421,19012,19013},{22103,22104,22105},{36889,36890,36891},{36892,36893,36894}};
constexpr uint32_t kImprovedHealthstone=1221,kConjureStone=90001;
std::vector<LocalItemLimitCategory> gLimits;

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::shared_ptr<LocalWorldCatalog>& catalog,
            std::vector<std::pair<uint32_t,uint8_t>> talents={},bool limits=true) {
        c->catalog=catalog;
        for(const auto& d:spells)c->spells.push_back(d);
        // A hand-built SPELL_EFFECT_CREATE_ITEM of a healthstone: the
        // generic CheckItems arm.
        LocalSpellDefinition conjure;conjure.id=kConjureStone;conjure.name="Conjure test stone";conjure.createItemId=5512;conjure.createItemCount=1;c->spells.push_back(conjure);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        std::string error;if(limits&&!game.setItemLimitCategories(gLimits,error)){std::cerr<<error<<"\n";std::abort();}
        p.classId=9;p.race=1;p.level=80;p.resourceType=LocalResourceType::Mana;p.talents=std::move(talents);
        const auto pools=localResourcePools(p,*c);p.maxHealth=p.health=pools.health;p.maxMana=p.mana=pools.mana;
        p.knownSpells.clear();for(const auto& d:spells)if(!d.passive)p.knownSpells.push_back(d.id);p.knownSpells.push_back(kConjureStone);
        p.inventory.clear();p.equipment.fill(0);p.inventory.push_back({kSoulShard,10});
        game.setRemoteNpcs({});
    }
    bool cast(uint32_t id) {
        p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,p.guid,id},{&p},message);
    }
    void mustCast(uint32_t id){if(!cast(id)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p});ms-=step;}}
    void conjure(uint32_t id){mustCast(id);advance(6000);assert(!p.castingSpellId);}
    uint32_t count(uint32_t id)const{uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==id)n+=s.count;return n;}
    void drop(uint32_t id){p.inventory.erase(std::remove_if(p.inventory.begin(),p.inventory.end(),[&](const auto& s){return s.itemId==id;}),p.inventory.end());}
};
}

int main(int argc,char** argv) {
    assert(argc==3);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius","ItemLimitCategory"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    // The table as the application reads it: fields 0, 18 and 19.
    {
        const auto* dbc=t("ItemLimitCategory");assert(dbc->getFieldCount()==20);
        for(uint32_t row=0;row<dbc->getRecordCount();++row)
            gLimits.push_back({dbc->getUInt32(row,0),uint16_t(dbc->getUInt32(row,18)),uint8_t(dbc->getUInt32(row,19))});
        const auto find=[&](uint32_t id){for(const auto& l:gLimits)if(l.id==id)return l;std::abort();};
        assert(gLimits.size()==83&&find(3).maxCount==1&&find(3).mode==0&&find(4).maxCount==1&&find(4).mode==0&&find(2).maxCount==3&&find(2).mode==1);
        LocalGameplay g;std::string error;
        auto bad=gLimits;bad.push_back(bad.front());assert(!g.setItemLimitCategories(bad,error)&&error=="Invalid or duplicate ItemLimitCategory.dbc row");
        bad=gLimits;bad[0].mode=2;assert(!g.setItemLimitCategories(bad,error));
        std::cout<<"PASS ItemLimitCategory.dbc: 83 rows (Healthstone 3 and Mana Gem 4: one owned; Jeweler's Gems 2: three equipped); "
                   "a duplicate or an unknown mode is refused\n";
    }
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
    auto catalog=std::make_shared<LocalWorldCatalog>();
    {std::string error;if(!catalog->load(argv[2],error)){std::cerr<<"catalog: "<<error<<"\n";return 1;}}
    std::cout<<std::unitbuf;
    // --- the decoder -------------------------------------------------------------------------------
    {
        for(size_t r=0;r<8;++r) {
            const auto& d=admitted(kCreate[r]);
            assert(d.scriptCreateHealthstone&&d.createItemId==kStones[r][0]&&d.createItemCount==1&&d.reagentItems[0]==kSoulShard&&
                   d.reagentCounts[0]==1&&!d.damage&&!d.heal&&!d.durationMs);
        }
        for(const auto id:{18692u,18693u}){const auto& d=admitted(id);assert(d.passive&&d.scriptDummyIcon==284&&d.talentId==kImprovedHealthstone);}
        LocalItemDefinition item;std::string error;
        for(const auto& rank:kStones)for(const auto id:rank){assert(catalog->item(id,item,error));assert(item.itemLimitCategory==3&&!item.maxCount);}
        std::cout<<"PASS decoder: Create Healthstone 1-8 (the plain stone, a Soul Shard), Improved Healthstone 1-2 (the DUMMY the script "
                   "reads); all 24 stones in ItemLimitCategory 3\n";
    }
    std::vector<LocalSpellDefinition> set;
    for(const auto id:kCreate)set.push_back(admitted(id));
    for(const auto id:{18692u,18693u})set.push_back(admitted(id));
    // --- one healthstone owned ------------------------------------------------------------------------
    {
        Fixture f(set,catalog);
        f.conjure(47878);
        assert(f.count(36892)==1&&f.count(kSoulShard)==9);
        // Any stone of the category refuses the script's CheckCast, the shard kept.
        assert(!f.cast(47878)&&f.message=="Too many of item"&&f.count(kSoulShard)==9);
        assert(!f.cast(6201)&&f.message=="Too many of item");
        // In the bank it counts as well.
        f.drop(36892);f.p.bank[0]={19005,1};
        assert(!f.cast(47878)&&f.message=="Too many of item");
        f.p.bank[0]={};
        // No Soul Shard: CheckItems' reagent comes first.
        f.p.inventory.push_back({5512,1});f.drop(kSoulShard);
        assert(!f.cast(47878)&&f.message.rfind("Missing reagent",0)==0);
        f.drop(5512);f.p.inventory.push_back({kSoulShard,2});
        // A stone arriving during the 3 s cast: the CheckCast at completion
        // refuses it, the shard stays and nothing is created.
        f.mustCast(47878);f.advance(1000);f.p.inventory.push_back({5509,1});f.advance(5000);
        assert(f.count(5509)==1&&f.count(36892)==0&&f.count(kSoulShard)==2);
        std::cout<<"PASS one owned: Create Healthstone 8 makes a Fel Healthstone (36892) for a Soul Shard; any healthstone in the bags or "
                   "the bank is \"Too many of item\"; a missing shard is reported first; a stone gained during the cast refuses it at completion\n";
    }
    // --- Improved Healthstone and the ranks ------------------------------------------------------------
    {
        for(size_t r=0;r<8;++r)for(uint8_t talent=0;talent<3;++talent) {
            Fixture f(set,catalog,talent?std::vector<std::pair<uint32_t,uint8_t>>{{kImprovedHealthstone,talent}}:std::vector<std::pair<uint32_t,uint8_t>>{});
            f.conjure(kCreate[r]);
            if(f.count(kStones[r][talent])!=1){std::cerr<<kCreate[r]<<" with Improved Healthstone "<<unsigned(talent)<<": no "<<kStones[r][talent]<<"\n";std::abort();}
        }
        std::cout<<"PASS iTypes: each of the 8 ranks makes its stone, Improved Healthstone 1 / 2 the improved ones (24 items)\n";
    }
    // --- the bags, the generic CREATE_ITEM arm, no table ----------------------------------------------------
    {
        Fixture f(set,catalog);
        while(f.p.inventory.size()<LocalGameplay::MaxInventory)f.p.inventory.push_back({kFiller,1});
        assert(!f.cast(47878)&&f.message=="Too many of item");
        // SPELL_EFFECT_CREATE_ITEM of an item with a category: any store error
        // is TOO_MANY_OF_ITEM, full bags as well.
        assert(!f.cast(kConjureStone)&&f.message=="Too many of item");
        Fixture g(set,catalog);
        g.conjure(kConjureStone);assert(g.count(5512)==1);
        assert(!g.cast(kConjureStone)&&g.message=="Too many of item");
        // Without ItemLimitCategory.dbc a category is EQUIP_ERR_ITEM_CANT_BE_EQUIPPED:
        // nothing can be stored.
        Fixture h(set,catalog,{},false);
        assert(!h.cast(47878)&&h.message=="Too many of item"&&!h.cast(kConjureStone)&&h.message=="Too many of item");
        std::cout<<"PASS store errors: full bags are \"Too many of item\" for the script and for a CREATE_ITEM of a category's item, which "
                   "makes one and then no second; with no ItemLimitCategory row nothing of the category is stored\n";
    }
    return 0;
}
