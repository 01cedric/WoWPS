// 4.1898 a character's heals on a friendly creature (Spell::EffectHeal / AuraEffect::HandlePeriodicHealAurasTick on an
// assistable unit): the direct heal lands (4.1155), and now a periodic heal does too - Renew's ticks raise the creature's
// health over the aura's duration and stop with it. Imported from the client's Spell.dbc as the game imports it.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_spell_import.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

int main(int argc,char** argv) {
    if(argc<2){std::cerr<<"usage: local_friendly_creature_heal_test <dbc dir>\n";return 2;}
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};
        if(!tables[name].load(bytes)){std::cerr<<"cannot load "<<name<<"\n";return 2;}
    }
    auto t=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"));
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    constexpr uint32_t kRenew=139,kLesserHeal=2050;
    const auto* renew=find(kRenew);const auto* heal=find(kLesserHeal);
    if(!renew||!renew->unsupportedReason.empty()||!renew->periodicHeal||!heal||!heal->unsupportedReason.empty()||!heal->heal) {
        std::cerr<<"Renew / Lesser Heal not imported as heals\n";return 1;
    }
    auto c=rewardContent();
    c->spells.push_back(*renew);c->spells.push_back(*heal);
    std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    auto& def=c->npcs[0];def.hostile=false;def.health=100000;def.level=80;
    LocalGameplay game;game.useContent(c);
    auto p=rewardPlayer(1);p.classId=5;p.race=1;p.level=80;p.resourceType=LocalResourceType::Mana;
    const auto pools=localResourcePools(p,*c);p.maxHealth=p.health=std::max<uint32_t>(pools.health,10000);p.maxMana=p.mana=100000;
    p.knownSpells.push_back(kRenew);p.knownSpells.push_back(kLesserHeal);
    std::vector<LocalRealmPlayer*> players{&p};
    auto n=rewardNpc(10);n.hostile=false;n.maxHealth=100000;n.health=20000;n.level=80;n.x=n.homeX=5.f;
    game.setRemoteNpcs({n});
    std::string message;
    const auto cast=[&](uint32_t id){p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        if(!game.execute(p,{LocalAction::CastSpell,10,id},players,message))return false;
        for(int i=0;i<40&&p.castingSpellId;++i)game.tick(.1f,players); // a cast time runs out
        return true;};
    int failures=0;
    const auto check=[&](bool ok,const char* what){if(!ok){std::cerr<<"FAIL: "<<what<<" ("<<message<<")\n";++failures;}};
    const auto health=[&]{return game.npcs()[0].health;};
    check(cast(kLesserHeal),"Lesser Heal is cast at the friendly creature");
    const auto afterDirect=health();
    check(afterDirect>20000,"the direct heal raises the creature's health");
    check(cast(kRenew),"Renew is cast at the friendly creature");
    const auto afterCast=health();
    for(int i=0;i<35;++i)game.tick(.1f,players); // 3.5 s: at least one 3 s tick
    check(health()>afterCast,"Renew's tick heals the creature");
    for(int i=0;i<200;++i)game.tick(.1f,players); // past its 15 s
    const auto settled=health();
    for(int i=0;i<60;++i)game.tick(.1f,players);
    check(health()==settled,"no tick after Renew ran out");
    if(failures){std::cerr<<failures<<" failure(s)\n";return 1;}
    std::cout<<"local friendly creature heal tests passed (direct "<<afterDirect-20000<<", periodic to "<<settled<<")\n";
    return 0;
}
