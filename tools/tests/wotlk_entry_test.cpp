#include "game/local_test_characters.hpp"
#include "game/local_entry_spells.hpp"
#include "game/local_item_use_spells.hpp"
#include "game/local_pet_import.hpp"
#include "game/edition_characters.hpp"
#include "game/local_realm.hpp"
#include "game/local_world_catalog.hpp"
#include "game/local_character_visuals.hpp"
#include "game/local_deserter.hpp"
#include "core/local_world_entry_gate.hpp"
#include "core/coordinates.hpp"
#include "local_wsg_binary_fixture.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <limits>
#include <chrono>
using namespace wowee::game;
namespace fs=std::filesystem;
int main(int argc,char** argv) {
    assert(argc==2);
    for(unsigned race=0;race<256;++race) for(unsigned cls=0;cls<256;++cls) {
        const bool accepted=acceptsCharacter(rosterFor("wotlk"),race,cls);
        for(unsigned gender=0;gender<2;++gender)
            assert(LocalGameplay::validCharacterOptions(race,cls,gender)==accepted);
        assert(!LocalGameplay::validCharacterOptions(race,cls,2));
    }
    std::cout<<"PASS WotLK menu and realm rules agree for all race and class IDs"<<std::endl;
    const std::string dir=argv[1];
    assert(!fs::exists(dir));
    wsg_import_fixture::Fixture db;
    auto row=db.spells.front(); row[0]=26013; row[40]=2;
    auto src=wsg_import_fixture::dbc({row},db.names);
    auto durations=wsg_import_fixture::dbc(db.durations);
    auto aura=importClientDeserterSpell(src.get(),durations.get(),nullptr);
    assert(aura&&aura->triggeredOnly&&!aura->allowableClasses);
    // Synthetic Spell.dbc and SummonProperties.dbc records, using the same
    // companion decoder as the production importer before realm installation.
    struct CompanionTables {
        const wsg_import_fixture::Db *spells, *summons, *durations;
        uint32_t spellIndex, summonIndex, durationIndex;
        static int lookup(uint32_t key,uint32_t id){return key==id ? 0 : -1;}
    };
    auto summons=wsg_import_fixture::dbc({{1,1,0,5,0,0}});
    std::vector<LocalSpellDefinition> companions;
    for(const auto& item:kLocalCompanionItems) {
        auto it=std::find_if(companions.begin(),companions.end(),[&](const auto& d){return d.id==item.spell;});
        if(it!=companions.end()) { assert(it->companionEntry==item.creature);continue; }
        auto& d=companions.emplace_back();
        d.clientSpell=true;d.id=item.spell;
        d.name=d.id==4055?"Mechanical Squirrel":"Companion "+std::to_string(item.creature);
        std::vector<uint32_t> source(234);
        source[0]=d.id;source[40]=1;source[71]=28;source[86]=32;
        source[110]=item.creature;source[113]=1;
        auto spells=wsg_import_fixture::dbc({source});
        CompanionTables tables{spells.get(),summons.get(),durations.get(),d.id,1,1};
        assert(decodeClientCompanion(tables,0,d) && d.companionEntry==item.creature);
    }
    const auto squirrel=companions.front();
    assert(squirrel.id==4055 && squirrel.companionEntry==2671 && squirrel.name.size()==19);
    {
        LocalGameplay game;
        std::string error;
        if(!game.loadContent("assets/local_realm/world.json",error)) { std::cerr<<error<<std::endl; std::abort(); }
        assert(game.content().catalog);
        const auto& starts=game.content().catalog->starts();
        assert(!starts.empty());
        auto normal=*aura; normal.id=501234; normal.triggeredOnly=false; normal.allowableClasses=0x5ff;
        normal.clientSpell=true;
        auto invalid=squirrel;invalid.companionEntry++;
        assert(!game.setStarterSpells({invalid},"wrong creature",error));
        invalid=squirrel;invalid.companionDurationMs=3000;
        assert(!game.setStarterSpells({invalid},"timed summon",error));
        invalid=squirrel;invalid.clientSpell=false;
        assert(!game.setStarterSpells({invalid},"missing client row",error));
        auto spells=companions;spells.push_back(normal);spells.push_back(*aura);
        assert(game.setStarterSpells(spells,"class matrix",error));
        for(const auto& item:kLocalCompanionItems) {
            auto* spell=game.content().spell(item.spell);
            assert(spell && spell->companionEntry==item.creature && !spell->allowableClasses);
            assert(!spell->triggeredOnly && !spell->npcOnly && !spell->itemSpell);
        }
        std::cout<<"PASS "<<std::size(kLocalCompanionItems)<<" companion items, "<<companions.size()
                 <<" distinct summons, invalid pair and source rejected"<<std::endl;
        {
            struct Audit {uint32_t id,classes;bool talent;std::string status;};
            struct Import {std::vector<LocalSpellDefinition> spells;std::vector<Audit> audit;};
            auto npc=normal;npc.npcOnly=true;npc.allowableClasses=0;
            auto longLabel=normal;
            longLabel.name=std::string(97,'n');
            longLabel.unsupportedReason=std::string(257,'x');
            auto later=normal;later.name="later";
            Import sample{{npc,*aura,longLabel,later},{}};
            const auto* data=sample.spells.data();
            detail::compactEntrySpells(sample);
            assert(sample.spells.data()==data && sample.spells.size()==2 && sample.audit.size()==2);
            assert(sample.spells[0].id==26013 && sample.spells[1].id==normal.id && !sample.spells[1].npcOnly);
            assert(detail::normalizeEntryLabels(sample.spells)==2);
            assert(sample.spells[1].name=="Spell #501234" && !sample.spells[1].unsupportedReason.empty());
            assert(detail::normalizeEntryLabels(sample.spells)==0);
            LocalGameplay check;
            check.useContent(std::make_shared<LocalWorldContent>());
            assert(check.setStarterSpells(sample.spells,"mixed labels",error));
            assert(!check.content().spell(501234)->unsupportedReason.empty());
            sample.spells[1].allowableClasses=0;
            assert(!check.setStarterSpells(sample.spells,"invalid mask",error));
            sample.spells[1].allowableClasses=0x5ff;
            sample.spells[1].id=0;
            assert(!check.setStarterSpells(sample.spells,"invalid id",error));
            std::cout<<"PASS mixed NPC and class spells, localized name and reason limits, strict ID and mask checks"<<std::endl;
        }
        size_t checked=0;
        for(const auto& start:starts) for(int level:{0,80}) {
            LocalRealmPlayer p{};
            p.guid=++checked; p.name="Entry"; p.race=start.race; p.classId=start.classId;
            game.initializePlayer(p,true,level);
            assert(p.mapId==start.mapId && p.x==start.x && p.y==start.y && p.z==start.z);
            assert(std::isfinite(p.z) && p.orientation==start.orientation);
            assert(p.level==(level ? level : start.level));
            assert(std::find(p.knownSpells.begin(),p.knownSpells.end(),26013)==p.knownSpells.end());
            for(auto id:p.knownSpells)assert(!game.content().spell(id) || !game.content().spell(id)->companionEntry);
            auto visual=localCharacterVisual(p,&game.content());
            assert(visual.mapId==p.mapId && visual.x==p.x && visual.y==p.y && visual.z==p.z);
        }
        LocalRealmPlayer warrior{};
        warrior.guid=700;warrior.name="North";warrior.race=1;warrior.classId=1;
        game.initializePlayer(warrior,true,8);
        const auto learned=[&](){return std::count(warrior.knownSpells.begin(),warrior.knownSpells.end(),4055);};
        assert(!learned());
        warrior.inventory.push_back({4401,1});
        assert(game.execute(warrior,{LocalAction::UseItem,0,4401},{&warrior},error));
        assert(learned()==1);
        assert(!game.execute(warrior,{LocalAction::UseItem,0,4401},{&warrior},error));
        assert(learned()==1);
        if(!game.execute(warrior,{LocalAction::CastSpell,0,4055},{&warrior},error)) {
            std::cerr<<"Companion cast failed: "<<error<<std::endl;std::abort();
        }
        std::cout<<"PASS level 8 human warrior learns 4055 only from item 4401 and summons companion"<<std::endl;
        std::cout<<"PASS catalog start positions for "<<starts.size()<<" race/class combinations, "
                 <<checked<<" initializations at native level and 80"<<std::endl;
    }
    auto login=[&](LocalRealm& r,int slot,const char* name,int race,int cls){
        if(!r.loadContent("assets/local_realm/world.json")) {std::cerr<<r.error()<<std::endl;std::abort();}
        assert(r.setCharacterSlot(slot)&&r.setCharacterOptions(race,cls,0));
        auto normal=*aura;normal.id=501234;normal.triggeredOnly=false;normal.clientSpell=true;
        assert(!r.setStarterSpells({normal},"bad class mask"));
        normal.allowableClasses=0x5ff;
        assert(!r.setStarterSpells({normal,normal},"duplicate id"));
        assert(r.setStarterSpells({normal,*aura,squirrel},"synthetic rows"));
        if(!r.startSinglePlayer(dir,name)) {std::cerr<<r.error()<<std::endl;std::abort();}
        assert(r.ready()&&r.localPlayer()&&r.localPlayer()->name==name);
        auto& p=*r.localPlayer();
        assert(p.race==race&&p.classId==cls);
        assert(std::find(p.knownSpells.begin(),p.knownSpells.end(),26013)==p.knownSpells.end());
        assert(r.content().spell(501234)&&r.content().spell(26013)&&r.content().spell(900001));
    };
    uint64_t guid=0; float x=0,y=0,z=0;
    {
        LocalRealm r;login(r,0,"North",1,1);
        const auto p=*r.localPlayer();guid=p.guid; x=p.x+1; y=p.y-1; z=p.z;
        r.setWorldLoading(true);
        assert(!r.setLocalPosition(0,0,0,0,0));
        r.setWorldLoading(false);
        assert(!r.setLocalPosition(0,NAN,1,1,0));
        assert(r.setLocalPosition(p.mapId,x,y,z,1.25f));
        r.stop();
    }
    {
        LocalRealm r;login(r,1,"South",2,1);
        assert(guid!=r.localPlayer()->guid);
        r.stop();
    }
    auto roster=LocalRealm::savedCharacters(dir);
    assert(roster.size()==2&&roster[0].player.guid==guid&&roster[1].player.name=="South");
    std::cout<<"PASS two slots, valid and invalid spell sets, roster and save round trip"<<std::endl;
    {
        LocalRealm r;login(r,0,"North",1,1);
        auto p=*r.localPlayer();
        assert(p.guid==guid&&p.x==x&&p.y==y&&p.z==z&&p.orientation==1.25f);
        assert(!r.recoverLocalPosition([](auto...){return false;},"no valid tile"));
        assert(r.localPlayer()->positionRevision==p.positionRevision&&r.localPlayer()->x==x);
        assert(r.recoverLocalPosition([](auto...){return true;},"valid replacement"));
        const auto& after=*r.localPlayer();
        const auto visual=localCharacterVisual(after,&r.content());
        assert(after.positionRevision!=p.positionRevision&&visual.mapId==after.mapId&&visual.x==after.x&&visual.y==after.y&&visual.z==after.z);
        std::cout<<"PASS slot re-entry, rejected fallback and fresh relocated spawn"<<std::endl;
        r.stop();
    }
    {
        const auto path=dir+"-warrior";
        auto setup=[&](LocalRealm& realm){
            assert(realm.loadContent("assets/local_realm/world.json"));
            auto rows=companions;
            auto warrior=*aura;warrior.id=78;warrior.clientSpell=true;
            warrior.triggeredOnly=false;warrior.allowableClasses=1;
            rows.push_back(warrior);
            assert(realm.setStarterSpells(rows,"client spells"));
        };
        { LocalRealm r;setup(r);assert(r.seedTestCharacters(path,{{0,1,1,0,8,"North"}})==1);r.stop(); }
        const auto original=LocalRealm::savedCharacters(path).at(0).player;
        for(int slot:{0,4,4,0}) {
            LocalRealm r;setup(r);
            assert(r.setCharacterSlot(slot) && r.setCharacterOptions(1,1,0));
            assert(r.startSinglePlayer(path,slot?"Abcdefg":"North") && r.ready() && r.localPlayer());
            auto& p=*r.localPlayer();
            assert(p.classId==1 && p.race==1 && p.level==(slot?1:8));
            if(!slot)assert(p.guid==original.guid && p.knownSpells==original.knownSpells);
            assert(std::find(p.knownSpells.begin(),p.knownSpells.end(),4055)==p.knownSpells.end());
            r.stop();
        }
        assert(LocalRealm::savedCharacters(path).size()==2);
        std::cout<<"PASS saved level 8 human warrior and fresh Abcdefg in slot 4, both re-entered"<<std::endl;
    }
    // Exercise save, restart and selection for the maximum ten-slot roster.
    const auto full=dir+"-full";
    assert(!fs::exists(full));
    std::vector<LocalTestCharacterSpec> specs;
    for (const auto& row:kLocalTestCharacters)
        specs.push_back({row.slot,row.race,row.classId,0,80,row.name});
    auto configure=[&](LocalRealm& r) {
        assert(r.loadContent("assets/local_realm/world.json"));
        auto s=*aura;s.id=501234;s.triggeredOnly=false;s.allowableClasses=0x5ff;s.clientSpell=true;
        assert(r.setStarterSpells({s,*aura},"full roster"));
    };
    {
        LocalRealm r;configure(r);
        assert(r.seedTestCharacters(full,specs)==specs.size());
        r.stop();
    }
    auto seeded=LocalRealm::savedCharacters(full);
    assert(seeded.size()==specs.size());
    for(auto it=specs.rbegin();it!=specs.rend();++it) {
        const auto& row=*it;
        auto entry=std::find_if(seeded.begin(),seeded.end(),[&](const auto& e){return e.slot==row.slot;});
        assert(entry!=seeded.end());
        const auto& old=entry->player;
        LocalRealm r;configure(r);
        assert(r.setCharacterSlot(row.slot) && r.setCharacterOptions(row.race,row.classId,row.gender));
        if(!r.startSinglePlayer(full,row.name)) {std::cerr<<r.error()<<std::endl;std::abort();}
        assert(r.ready() && r.localPlayer());
        const auto& player=*r.localPlayer();
        assert(player.guid==old.guid && player.level==80 && player.name==row.name);
        assert(player.race==row.race && player.classId==row.classId);
        assert(player.mapId==old.mapId && player.x==old.x && player.y==old.y && player.z==old.z);
        assert(std::isfinite(player.z) && player.maxHealth>0 && player.health>0);
        for(auto id:player.knownSpells) assert(id!=26013 && r.content().spell(id));
        const auto visual=localCharacterVisual(player,&r.content());
        assert(visual.mapId==old.mapId && visual.x==old.x && visual.y==old.y && visual.z==old.z);
        r.stop();
    }
    assert(LocalRealm::savedCharacters(full).size()==specs.size());
    std::cout<<"PASS all ten level 80 save slots re-entered after restart, identity, spell references and position verified"<<std::endl;
}
