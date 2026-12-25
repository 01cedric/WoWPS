// 3.41 Packages 6-11: the class trainers of AzerothCore 4e80596 against the
// spell import, exactly as Application imports it (starter spells, then
// talents). A trainer_spell row of a class trainer (ObjectMgr::LoadTrainers,
// Trainer::Type::Class; include/game/local_trainer_offers_generated.inc) is
// castable when the character's own definition of that spell (not a
// creature's copy) is decoded without an unsupported reason; otherwise the
// import audit names why, or the row was never read as a class ability.
// Writes tools/tests/fixtures/CLASS_SPELL_COVERAGE.json when an output path is given.
#include "game/local_spell_import.hpp"
#include "game/local_trainers.hpp"
#include <nlohmann/json.hpp>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
using namespace wowee;
using namespace wowee::game;

namespace {
// ChrClasses.dbc: the ten playable classes.
constexpr const char* kClassNames[]={"","Warrior","Paladin","Hunter","Rogue","Priest","Death Knight","Shaman","Mage","Warlock","","Druid"};
// The measured coverage of this build: {class, trainer spells, castable}.
struct Expected { uint32_t cls, spells, castable; };
// 3.74: Holy Wrath (paladin +5), Cone of Cold (mage +8), Shadowflame (warlock +2).
// 3.75: Thunderstorm (shaman +3), Blast Wave (mage +8).
// 4.1108 measured again: every trainer spell but the Death Knight's Raise Ally (61999); 4.1110 Raise Ally too.
constexpr Expected kExpected[]={{1,133,133},{2,180,180},{3,172,172},{4,122,122},{5,240,240},{6,84,84},{7,276,276},{8,282,282},{9,235,235},{11,297,297}};
}

int main(int argc,char** argv) {
    assert(argc==2||argc==3);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine",
                          "Talent","TalentTab","SpellRuneCost","SpellRadius","SummonProperties"}) {
        std::ifstream f(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(f),{}};assert(tables[name].load(bytes));
    }
    auto get=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(get("Spell"),get("SpellRange"),get("SpellCastTimes"),get("SpellDuration"),get("SpellIcon"),
        get("SkillLineAbility"),get("SkillLine"),get("Talent"),get("SpellRuneCost"),get("SpellRadius"),
        get("SummonProperties")); // 3.82 as the application imports: the totem summons read SummonProperties.dbc
    detail::importClientTalents(imported,get("Talent"),get("TalentTab"),get("Spell"),get("SpellRange"),get("SpellCastTimes"),
        get("SpellDuration"),get("SpellIcon"),get("SpellRuneCost"),get("SpellRadius"));
    std::map<uint32_t,const LocalSpellDefinition*> character;
    for(const auto& d:imported.spells)if(!d.npcOnly)character[d.id]=&d;
    std::map<uint32_t,std::string> audit;
    for(const auto& row:imported.audit)if(!audit.count(row.id))audit[row.id]=row.status;
    std::map<uint32_t,std::set<uint32_t>> byClass;
    for(const auto& creature:kLocalTrainerCreatures)if(creature.type==kLocalTrainerTypeClass)
        for(const auto& row:localTrainerRows(creature.trainer))byClass[creature.requirement].insert(row.spell);
    nlohmann::json classes=nlohmann::json::object();std::map<std::string,size_t> reasons;
    size_t totalSpells=0,totalCastable=0;bool mismatch=false;
    for(const auto& expected:kExpected) {
        const auto& spells=byClass[expected.cls];size_t castable=0;
        nlohmann::json missing=nlohmann::json::array();
        for(const auto id:spells) {
            const auto it=character.find(id);
            if(it!=character.end()&&it->second->clientSpell&&it->second->unsupportedReason.empty()){++castable;continue;}
            std::string why=it!=character.end()?it->second->unsupportedReason:audit.count(id)?audit[id]:"Not read as a class ability";
            ++reasons[why];missing.push_back({{"spell",id},{"reason",why}});
        }
        std::cout<<"  class "<<expected.cls<<" "<<kClassNames[expected.cls]<<": "<<castable<<"/"<<spells.size()<<"\n";
        if(spells.size()!=expected.spells||castable!=expected.castable) {
            std::cerr<<"class "<<expected.cls<<" measured "<<castable<<"/"<<spells.size()<<", expected "
                     <<expected.castable<<"/"<<expected.spells<<"\n";mismatch=true;
        }
        totalSpells+=spells.size();totalCastable+=castable;
        classes[std::to_string(expected.cls)]={{"name",kClassNames[expected.cls]},{"trainerSpells",spells.size()},{"castable",castable},{"missing",missing}};
    }
    if(mismatch)std::abort();
    assert(byClass.size()==10&&!byClass.count(10));
    std::cout<<"PASS class trainer coverage: "<<totalCastable<<" of "<<totalSpells<<" trainer_spell rows of the class trainers castable\n";
    std::vector<std::pair<size_t,std::string>> sorted;for(const auto& [reason,n]:reasons)sorted.push_back({n,reason});
    std::sort(sorted.rbegin(),sorted.rend());
    for(size_t i=0;i<sorted.size()&&i<12;++i)std::cout<<"  "<<sorted[i].first<<"  "<<sorted[i].second<<"\n";
    if(argc==3) {
        nlohmann::json out;
        out["source"]="AzerothCore 4e80596 trainer_spell of the class trainers against the build-12340 client Spell.dbc import";
        out["trainerSpells"]=totalSpells;out["castable"]=totalCastable;out["byClass"]=classes;
        nlohmann::json why=nlohmann::json::array();for(const auto& [n,reason]:sorted)why.push_back({{"count",n},{"reason",reason}});
        out["refusals"]=why;
        std::ofstream(argv[2])<<out.dump(1)<<"\n";
        std::cout<<"wrote "<<argv[2]<<"\n";
    }
}
