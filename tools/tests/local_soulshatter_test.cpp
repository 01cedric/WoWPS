// 3.78 Soulshatter (spell_warl_soulshatter): 8 % of the base health and a
// Soul Shard, a DUMMY on the enemies within 50 yd of the caster; at each whose
// threat list holds the caster above 0 the script casts 32835 on it
// (MODIFY_THREAT_PERCENT -50, ALWAYS_HIT). Soulshatter is NO_THREAT and
// SUPPRESS_TARGET_PROCS: SpellInfo::HasInitialAggro is false, so a creature
// not yet engaged is left alone.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_talents.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kSoulShard=6265;
struct Place {float x;uint64_t threat;};
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;std::vector<LocalRealmPlayer> party;std::string message;
    std::vector<LocalRealmPlayer*> all(){std::vector<LocalRealmPlayer*> v;for(auto& x:party)v.push_back(&x);return v;}
    LocalRealmPlayer& p(){return party[0];}
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::vector<Place>& places,uint16_t shards) {
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition shard;shard.id=kSoulShard;shard.name="Soul Shard";shard.stack=32;c->items.push_back(shard);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=10000000;def.level=80;def.damage=0;def.armor=0;
        game.useContent(c);game.seedGameObjectRandom(378);
        auto m=rewardPlayer(1);m.classId=9;m.race=1;m.level=80;m.resourceType=LocalResourceType::Mana;
        const auto pools=localResourcePools(m,*c);m.maxHealth=m.health=pools.health;m.maxMana=m.mana=pools.mana;
        if(shards)m.inventory.push_back({kSoulShard,shards});
        for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)m.knownSpells.push_back(d.id);
        party.push_back(m);
        std::vector<LocalRealmNpc> npcs;uint64_t guid=10;
        for(const auto& at:places){auto n=rewardNpc(guid++);n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=at.x;
            if(at.threat){n.threat[0]={1,at.threat};n.targetGuid=1;}npcs.push_back(n);}
        game.setRemoteNpcs(npcs);
    }
    const LocalRealmNpc& npc(uint64_t guid){for(const auto& n:game.npcs())if(n.guid==guid)return n;std::abort();}
    uint64_t threat(uint64_t guid){for(const auto& e:npc(guid).threat)if(e.guid==1)return e.amount;return 0;}
    uint32_t shards(){uint32_t n=0;for(const auto& s:p().inventory)if(s.itemId==kSoulShard)n+=s.count;return n;}
    bool cast(uint32_t id){auto& m=p();m.globalCooldownMs=0;m.cooldowns.clear();m.categoryCooldowns.clear();
        return game.execute(m,{LocalAction::CastSpell,0,id},all(),message);}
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
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    // --- the decoder ----------------------------------------------------------------------------
    {
        const auto& s=admitted(29858);
        assert(s.resourceType==kLocalHealthPower&&s.manaPercent==8&&s.areaKind==1&&s.areaRadius==50.f&&s.areaScriptThreatSpell==32835&&
               s.reagentItems[0]==kSoulShard&&s.reagentCounts[0]==1&&s.cooldownMs==180000&&s.sourceNoThreat&&s.sourceSuppressTargetProcs&&
               !s.damage&&!s.controlProfile);
        const auto& child=admitted(32835);
        assert(child.triggeredOnly&&child.threatPercent==-50&&child.sourceAlwaysHit&&!child.damage);
        std::cout<<"PASS decoder: Soulshatter (8 % of the base health, a Soul Shard, 3 min, the enemies within 50 yd; NO_THREAT, "
                   "SUPPRESS_TARGET_PROCS) and its 32835 (threat -50 %, ALWAYS_HIT)\n";
    }
    const std::vector<LocalSpellDefinition> set={admitted(29858),admitted(32835)};
    // --- the threat: halved where the caster is on the list, nothing else -----------------------------
    {
        // 10 yd engaged, 40 yd engaged, 20 yd not engaged, 60 yd engaged (beyond 50 + the reach).
        Fixture f(set,{{10.f,10000},{40.f,3001},{20.f,0},{60.f,8000}},2);
        const auto base=localResourcePools(f.p(),*f.c).baseHealth;const uint32_t cost=base*8/100;
        const auto before=f.p().health;
        if(!f.cast(29858)){std::cerr<<f.message<<"\n";std::abort();}
        assert(f.p().health==before-cost&&f.shards()==1);
        assert(f.threat(10)==5000&&f.threat(11)==1501&&f.threat(12)==0&&!f.npc(12).targetGuid&&f.threat(13)==8000);
        std::cout<<"PASS Soulshatter: "<<cost<<" health (8 % of base "<<base<<") and a Soul Shard; threat 10000 -> 5000 and 3001 -> 1501 "
                   "within 50 yd, the unengaged creature left alone, the one at 60 yd untouched\n";
    }
    // --- the gates: the shard, the health ----------------------------------------------------------------
    {
        Fixture f(set,{{10.f,10000}},0);
        assert(!f.cast(29858)&&f.message.rfind("Missing reagent",0)==0&&f.threat(10)==10000);
        Fixture g(set,{{10.f,10000}},1);
        const uint32_t cost=localResourcePools(g.p(),*g.c).baseHealth*8/100;
        g.p().health=cost;assert(!g.cast(29858)&&g.message=="You can't do that yet"&&g.threat(10)==10000&&g.shards()==1);
        std::cout<<"PASS gates: no Soul Shard is \"Missing reagent\", the health at the cost is \"You can't do that yet\"\n";
    }
    return 0;
}
