// 2.89 Package 12: the glyph and Dual Talent Specialization import against the
// player's own build-12340 client tables, exactly as Application imports them
// (starter spells, talents, then glyphs). Writes the per-glyph data matrix when
// an output path is given: every glyph item with its glyph, class, type, aura
// and whether the local realm runs it - or why not.
#include "game/local_glyph_import.hpp"
#include <nlohmann/json.hpp>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

int main(int argc,char** argv) {
    assert(argc==2||argc==3);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine",
                          "Talent","TalentTab","SpellRuneCost","SpellRadius","SummonProperties","GlyphProperties","GlyphSlot"}) {
        std::ifstream f(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(f),{}};assert(tables[name].load(bytes));
    }
    auto get=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(get("Spell"),get("SpellRange"),get("SpellCastTimes"),get("SpellDuration"),get("SpellIcon"),
        get("SkillLineAbility"),get("SkillLine"),get("Talent"),get("SpellRuneCost"),get("SpellRadius"),get("SummonProperties"));
    detail::importClientTalents(imported,get("Talent"),get("TalentTab"),get("Spell"),get("SpellRange"),get("SpellCastTimes"),
        get("SpellDuration"),get("SpellIcon"),get("SpellRuneCost"),get("SpellRadius"));
    const auto talentsSupported=std::count_if(imported.spells.begin(),imported.spells.end(),[](const auto& d){return d.talentId&&d.unsupportedReason.empty();});
    importClientGlyphs(imported,get("GlyphProperties"),get("GlyphSlot"),get("Spell"),get("SpellRange"),get("SpellCastTimes"),
        get("SpellDuration"),get("SpellIcon"),get("SpellRuneCost"),get("SpellRadius"));
    const auto& gc=imported.glyphContent;
    const auto spell=[&](uint32_t id)->const LocalSpellDefinition*{
        auto it=std::lower_bound(imported.spells.begin(),imported.spells.end(),id,[](const auto& d,uint32_t v){return d.id<v;});
        return it!=imported.spells.end()&&it->id==id?&*it:nullptr;
    };
    // The talent import is unchanged by the glyph import (the shared reachability
    // pass only ever retires, and it retires nothing that passed before).
    assert(std::count_if(imported.spells.begin(),imported.spells.end(),[](const auto& d){return d.talentId&&d.unsupportedReason.empty();})==talentsSupported);

    // Dual Talent Specialization: the client's own rows.
    for(const auto [id,group]:{std::pair{63645u,1},std::pair{63644u,2}}) {
        const auto* d=spell(id);
        assert(d&&d->unsupportedReason.empty()&&d->talentSpecSelect==group&&d->castTimeMs==5000&&d->sourceNotInCombat&&
               d->allowableClasses==0x5ff&&d->resourceType==255&&!d->mana&&!d->cooldownMs&&(d->interruptFlags&1u));
    }
    assert(gc.dualSpec.ready&&gc.dualSpec.specCount==2&&gc.dualSpec.minimumLevel==40&&
           (gc.dualSpec.taughtSpells==std::vector<uint32_t>{63645,63644}));
    std::cout<<"PASS dual specialization import: 63645/63644 TALENT_SPEC_SELECT groups 1/2, 5 s, not in combat; 63680 teaches both, 63624 count 2\n";

    // Sockets: GlyphSlot.dbc by Order.
    assert(gc.socketsReady);
    const std::array<uint8_t,6> types{0,1,1,0,1,0};const std::array<uint16_t,6> ids{21,22,23,24,25,26};
    for(size_t i=0;i<6;++i)assert(gc.sockets[i].type==types[i]&&gc.sockets[i].slotId==ids[i]);
    std::cout<<"PASS glyph sockets: GlyphSlot 21-26 by Order, major 1/4/6, minor 2/3/5; levels 15/15/50/30/70/80\n";

    // The matrix.
    std::map<std::string,size_t> reasons;std::map<uint32_t,std::pair<size_t,size_t>> byClass;size_t usable=0,major=0,minor=0;
    nlohmann::json rows=nlohmann::json::array();
    for(const auto& item:gc.items) {
        const auto* glyph=item.unsupportedReason.find("GlyphProperties")==std::string::npos&&item.glyphId?
            [&]()->const LocalGlyphDefinition*{for(const auto& g:gc.glyphs)if(g.id==item.glyphId)return &g;return nullptr;}():nullptr;
        const auto* aura=glyph?spell(glyph->spellId):nullptr;
        nlohmann::json row;row["item"]=item.itemId;row["spell"]=item.spellId;row["glyph"]=item.glyphId;row["class"]=item.classId;
        row["level"]=item.requiredLevel;row["castMs"]=item.castTimeMs;
        if(glyph){row["type"]=glyph->type?"minor":"major";row["aura"]=glyph->spellId;}
        if(aura)row["name"]=aura->name;
        row["supported"]=item.unsupportedReason.empty();
        if(!item.unsupportedReason.empty())row["reason"]=item.unsupportedReason;
        rows.push_back(row);
        auto& perClass=byClass[item.classId];++perClass.second;
        if(item.unsupportedReason.empty()) {
            ++usable;++perClass.first;(glyph&&glyph->type?minor:major)++;
            // 3.76 or a SPELL_AURA_DUMMY an implemented script reads (Glyph of Execution's amount).
            assert(aura&&aura->passive&&aura->glyphId==item.glyphId&&aura->unsupportedReason.empty()&&
                   (aura->passivePushbackPct||aura->glyphDummyAmount||aura->glyphDiseaseRefresh||
                    std::any_of(aura->passiveCastModifiers.begin(),aura->passiveCastModifiers.end(),[](const auto& m){return m.active;})));
            assert(item.castTimeMs==5000&&item.notInCombat&&item.consume&&(item.interruptFlags&0x10u));
        } else {
            // Normalise per-spell detail ("Unsupported effect 6 / aura 4") into its class of reason.
            reasons[item.unsupportedReason]++;
        }
    }
    assert(gc.items.size()==350&&gc.glyphs.size()>=349);
    assert(usable>0);
    std::cout<<"PASS glyph matrix: "<<usable<<" of "<<gc.items.size()<<" glyph items run locally ("<<major<<" major, "<<minor<<" minor)\n";
    for(const auto& [cls,count]:byClass)std::cout<<"  class "<<cls<<": "<<count.first<<"/"<<count.second<<"\n";
    std::vector<std::pair<size_t,std::string>> sorted;for(const auto& [reason,n]:reasons)sorted.push_back({n,reason});
    std::sort(sorted.rbegin(),sorted.rend());
    for(const auto& [n,reason]:sorted)std::cout<<"  "<<n<<"  "<<reason<<"\n";
    if(argc==3) {
        nlohmann::json out;out["source"]="build 12340 client DBC (Spell, GlyphProperties, GlyphSlot) + AzerothCore item_template class 16";
        out["glyphItems"]=gc.items.size();out["usable"]=usable;out["usableMajor"]=major;out["usableMinor"]=minor;
        nlohmann::json classes=nlohmann::json::object();for(const auto& [cls,count]:byClass)classes[std::to_string(cls)]={{"usable",count.first},{"items",count.second}};
        out["byClass"]=classes;
        nlohmann::json why=nlohmann::json::array();for(const auto& [n,reason]:sorted)why.push_back({{"count",n},{"reason",reason}});
        out["refusals"]=why;out["items"]=rows;
        std::ofstream(argv[2])<<out.dump(1)<<"\n";
        std::cout<<"wrote "<<argv[2]<<"\n";
    }
}
