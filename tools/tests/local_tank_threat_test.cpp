// 3.64 Tank Class Passive Threat (57339): spell_linked_spell's SPELL_LINK_AURA
// rows of Defensive Stance Passive (7376) and Bear Form (Passive2) (21178) add
// MOD_THREAT +43 on every school with the form's own +45, and
// ThreatManager::UpdateMySpellSchoolModifiers multiplies them
// (GetTotalAuraMultiplierByMiscMask): a tank's threat is x 1.45 x 1.43.
#include "local_group_rewards_fixture.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_threat_talents.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;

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
    std::cout<<std::unitbuf;
    const LocalSpellDefinition* tank=nullptr;
    for(const auto& d:imported.spells)if(d.id==57339&&!d.npcOnly)tank=&d;
    assert(tank&&tank->unsupportedReason.empty()&&tank->passive&&tank->triggeredOnly&&tank->formLinkedThreatPct==143);
    std::cout<<"PASS decoder: Tank Class Passive Threat 57339 (+43 %, every school) for the links of 7376 and 21178\n";
    auto c=rewardContent();for(const auto& d:imported.spells)c->spells.push_back(d);
    std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    LocalRealmPlayer p=rewardPlayer(1);p.level=80;
    const auto threat=[&](uint8_t cls,uint32_t form){p.classId=cls;p.formSpellId=form;return localTalentThreat(p,*c,nullptr,1000000);};
    // Defensive Stance and both bear forms: 1000000 x 145 / 100 x 143 / 100.
    assert(threat(1,71)==2073500&&threat(11,5487)==2073500&&threat(11,9634)==2073500);
    // Battle and Berserker Stance, Cat Form: the form's own multiplier alone.
    const auto own=[&](uint8_t cls,uint32_t form){p.classId=cls;p.formSpellId=form;return uint64_t(1000000)*localActiveForm(p)->threatPercent/100;};
    assert(threat(1,2457)==own(1,2457)&&threat(1,2458)==own(1,2458)&&threat(11,768)==own(11,768));
    assert(threat(1,0)==1000000&&threat(11,0)==1000000);
    std::cout<<"PASS threat: Defensive Stance, Bear and Dire Bear Form x 1.45 x 1.43 (1000000 -> 2073500); the other forms "
               "their own multiplier; no form x 1\n";
    std::cout<<"ALL TANK THREAT TESTS PASSED\n";
}
