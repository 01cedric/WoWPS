#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_wsg_spell_metadata.hpp"
#include "game/local_human_ratings.hpp"
#include "game/local_graveyard_sites.hpp"
#include "local_group_rewards_fixture.hpp"
#include "local_bg_spirit_templates_fixture.hpp"
#include "local_ab_objectives_fixture.hpp"
#include "game/local_eye_of_the_storm.hpp"
#include "game/local_alterac_valley.hpp"
#include "game/local_strand_of_the_ancients.hpp"
#include "game/local_isle_of_conquest.hpp"
#include <iostream>
using namespace wowee::game;
// Actual gameplay deaths/releases; authored maps/spell/player profiles.
// Pinned grave coordinates are not Original-DBC or PS4 acceptance.
namespace {
struct Fixture {
    LocalGameplay game;std::array<LocalRealmPlayer,4> owners;
    std::vector<LocalRealmPlayer*> players;uint32_t world=0;std::string result;
    explicit Fixture(uint32_t map=489,bool arena=false,bool guideTemplates=false,bool objectives=false,
                     const std::array<LocalWsgSpellMetadata,5>* objectiveMetadata=nullptr,uint8_t hitMechanic=0,bool installImported=false,
                     const std::vector<LocalSpellDefinition>* extraSpells=nullptr) {
        auto c=rewardContent();auto& hit=c->spells.front();
        hit.damage=hit.damageMax=1000000;hit.range=100;hit.clientSpell=true;
        hit.sourceDamageClass=1;hit.schoolMask=4;hit.sourceAlwaysHit=hit.sourceCantCrit=true;
        hit.resourceType=255;
        hit.mechanic=hitMechanic;
        if(guideTemplates)addAuthoredBgSpiritTemplates(*c);
        if(objectives)addAuthoredWsgObjectives(*c);
        if(objectiveMetadata) {
            c->spells.front().damage=c->spells.front().damageMax=100;
            for(const auto& row:*objectiveMetadata) {
                std::erase_if(c->spells,[&](const auto& d){return d.id==row.definition.id;});
                c->spells.push_back(row.definition);
            }
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        }
        if(extraSpells) {
            c->spells.insert(c->spells.end(),extraSpells->begin(),extraSpells->end());
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        }
        if(map==kLocalArathiBasinMap)addAuthoredAbObjectives(*c);
        if(map==kLocalEyeOfTheStormMap)for(const uint32_t entry:{184141u,184142u,184493u,184380u,184381u,184382u}) { // 4.903
            LocalObjectTemplate row;row.entry=entry;row.type=10;row.displayId=600+entry%100;row.size=1;row.name="Authored EY object";
            c->objectTemplates[row.entry]=std::move(row);
        }
        if(map==kLocalAlteracValleyMap) { // 4.911 the generals and captains, authored stand-ins sorted into the NPC table
            for(const uint32_t entry:{11657u,11677u,11946u,11947u,11948u,11949u,13078u,13079u,13086u,13088u}) { // 4.912 the mine bosses
                LocalNpcDefinition npc;npc.id=entry;npc.name="Authored AV leader";npc.health=10;npc.hostile=true;npc.respawnSeconds=30;npc.displayId=800;
                c->npcs.push_back(std::move(npc));
            }
            std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        }
        if(map==kLocalAlteracValleyMap)for(const uint32_t entry:{178365u,178364u,179286u,179287u,178925u,178943u,178940u,179435u,180418u}) { // 4.909
            LocalObjectTemplate row;row.entry=entry;row.type=10;row.displayId=700+entry%100;row.size=1;row.name="Authored AV banner";
            c->objectTemplates[row.entry]=std::move(row);
        }
        if(map==kLocalStrandOfTheAncientsMap) { // 4.942 the gates, sigils, relic, flagpoles, flags and portals
            std::vector<uint32_t> entries={kLocalSaTitanRelicEntry,kLocalSaFlagpoleEntry,kLocalSaDefenderPortalEntry,191305u,191306u,191307u,191308u,191309u,191310u};
            for(const auto& gate:kLocalSaGates)entries.push_back(gate.entry);
            for(const auto entry:kLocalSaSigilEntries)entries.push_back(entry);
            for(const auto entry:entries) {
                LocalObjectTemplate row;row.entry=entry;row.type=entry>=190722u&&entry<=192549u&&entry!=191305u&&entry!=191306u&&entry!=191307u&&
                    entry!=191308u&&entry!=191309u&&entry!=191310u&&entry!=191311u?33:10;
                row.displayId=900+entry%100;row.size=1;row.name="Authored SA object";
                c->objectTemplates[row.entry]=std::move(row);
            }
            // 4.945 the Seaforium pile (SPELLCASTER), the charge (a bomb trap) and the Massive Seaforium Charge (MaxCount 1).
            for(const auto& [entry,type]:{std::pair<uint32_t,uint32_t>{kLocalSaBombEntry,22u},{kLocalSaChargeEntry,6u}}) {
                LocalObjectTemplate row;row.entry=entry;row.type=type;row.displayId=8582;row.size=entry==kLocalSaChargeEntry?2.f:1.f;row.name="Authored SA bomb";
                c->objectTemplates[row.entry]=std::move(row);
            }
            {LocalItemDefinition item;item.id=kLocalSaChargeItem;item.name="Massive Seaforium Charge";item.stack=10;item.maxCount=1;c->items.push_back(item);}
            // 4.946 an epic of item level 200 for Gear Scaling (GetAverageItemLevel 200: +30%).
            {LocalItemDefinition item;item.id=990001;item.name="Authored item level 200";item.inventoryType=1;item.itemLevel=200;item.quality=4;c->items.push_back(item);}
            // 4.943 the cannon and the demolisher (vehicles, their seats on a far authored spawn) and the salesmen.
            for(const uint32_t entry:{kLocalSaCannonEntry,kLocalSaDemolisherEntry,kLocalSaSparklightEntry,kLocalSaRigsparkEntry}) {
                LocalNpcDefinition npc;npc.id=entry;npc.name="Authored SA creature";npc.health=1000;npc.hostile=true;npc.aggroRadius=0;
                npc.respawnSeconds=300;npc.displayId=850;c->npcs.push_back(std::move(npc));
            }
            std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            for(const uint32_t entry:{kLocalSaCannonEntry,kLocalSaDemolisherEntry}) {
                LocalNpcSpawn spawn;spawn.id=0x3E000000u+entry;spawn.entry=entry;spawn.mapId=0;spawn.x=-90000;spawn.y=-90000;spawn.z=0;
                spawn.vehicleId=entry==kLocalSaCannonEntry?160:158;spawn.vehicleSeatCount=entry==kLocalSaCannonEntry?1:4;spawn.vehicleControllerSeat=0;
                c->spawns.push_back(spawn);
            }
        }
        if(map==kLocalIsleOfConquestMap) { // 4.949 the banners and gates, the keeps' bosses and guards
            for(const auto& node:kLocalIcNodes)for(const uint32_t entry:{node.initialEntry,node.banners[0],node.banners[1],node.banners[2],node.banners[3]}) {
                LocalObjectTemplate row;row.entry=entry;row.type=entry==node.initialEntry&&node.initialFaction==LocalIcTeam::Neutral?10:1;
                row.displayId=950+entry%50;row.size=1;row.name="Authored IC banner";c->objectTemplates[row.entry]=std::move(row);
            }
            for(const auto& gate:kLocalIcGates) {
                LocalObjectTemplate row;row.entry=gate.entry;row.type=33;row.displayId=9085;row.size=1;row.name="Authored IC gate";
                c->objectTemplates[row.entry]=std::move(row);
            }
            for(const uint32_t entry:{kLocalIcAllianceBoss,kLocalIcHordeBoss,34918u,34919u}) {
                LocalNpcDefinition npc;npc.id=entry;npc.name="Authored IC creature";npc.health=entry==34918u||entry==34919u?2082:5000;
                npc.hostile=true;npc.aggroRadius=0;npc.respawnSeconds=300;npc.displayId=870;c->npcs.push_back(std::move(npc));
            }
            // 4.950 the Seaforium piles (GOOBER), the charges (bomb traps), the bombs (MaxCount 1) and the vehicles
            // (their seats on far authored spawns).
            for(const auto& [entry,type]:{std::pair<uint32_t,uint32_t>{kLocalIcBombsEntry,10u},{kLocalIcHugeBombsAllianceKeep,10u},
                                          {kLocalIcHugeBombsHordeKeep,10u},{kLocalIcChargeEntry,6u},{kLocalIcHugeChargeEntry,6u}}) {
                LocalObjectTemplate row;row.entry=entry;row.type=type;row.displayId=8976;row.size=1;row.name="Authored IC bomb";
                c->objectTemplates[row.entry]=std::move(row);
            }
            {LocalItemDefinition item;item.id=kLocalIcBombItem;item.name="Seaforium Bombs";item.stack=1;item.maxCount=1;c->items.push_back(item);}
            {LocalItemDefinition item;item.id=kLocalIcHugeBombItem;item.name="Huge Seaforium Bombs";item.stack=1;item.maxCount=1;c->items.push_back(item);}
            const std::array<std::pair<uint32_t,uint32_t>,7> vehicles={{{kLocalIcKeepCannonEntry,510},{kLocalIcDemolisherEntry,509},
                {kLocalIcCatapultEntry,438},{kLocalIcSiegeEngineEntries[0],435},{kLocalIcSiegeEngineEntries[1],514},
                {kLocalIcGlaiveThrowerEntries[0],447},{kLocalIcGlaiveThrowerEntries[1],447}}};
            for(const auto& [entry,vehicle]:vehicles) {
                LocalNpcDefinition npc;npc.id=entry;npc.name="Authored IC vehicle";npc.health=1000;npc.hostile=true;npc.aggroRadius=0;
                npc.respawnSeconds=300;npc.displayId=880;c->npcs.push_back(std::move(npc));
                LocalNpcSpawn spawn;spawn.id=0x3E000000u+entry;spawn.entry=entry;spawn.mapId=0;spawn.x=-90000;spawn.y=-90000;spawn.z=0;
                spawn.vehicleId=vehicle;spawn.vehicleSeatCount=1;spawn.vehicleControllerSeat=0;c->spawns.push_back(spawn);
            }
            std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        }
        if(map==kLocalEyeOfTheStormMap&&!objectives) { // 4.906 the power-up traps share WSG's templates and spells
            addAuthoredWsgObjectives(*c);
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        }
        game.useContent(c);
        if(map==kLocalArathiBasinMap)assert(game.setFactionReputationBases(authoredAbReputationBases(),result));
        if(map==kLocalAlteracValleyMap) { // 4.909 Stormpike Guard and Frostwolf Clan, authored zero bases
            LocalFactionReputationBase stormpike,frostwolf;stormpike.factionId=730;frostwolf.factionId=729;
            stormpike.raceMasks[0]=frostwolf.raceMasks[0]=0xffffffffu;
            assert(game.setFactionReputationBases({stormpike,frostwolf},result));
        }
        if(installImported) {
            for(auto& d:c->spells)if(d.id==1)d.allowableClasses=1u<<7; // Authored mage test cast.
            assert(game.setStarterSpells(c->spells,"Synthetic binary WSG importer installer",result));
        }
        if(objectiveMetadata)assert(game.setWsgSpellMetadata(*objectiveMetadata,result));
        if(objectives)assert(game.setAreaTriggers(authoredWsgCaptureVolumes(),result));
        assert(game.setClientMaps({{0,0,0,0,"World"},{489,3,20,0,"WSG"},
            {529,3,30,0,"Arathi"},{559,4,10,0,"Arena"},{566,3,15,0,"EotS"},{30,3,40,0,"Alterac"},{607,3,15,0,"Strand"},{628,3,40,0,"Conquest"}},result));
        std::vector<LocalHumanRatingRatio> ratios;
        for(unsigned cls=1;cls<=11;++cls)if(cls!=10)for(unsigned lv=1;lv<=80;++lv)
            ratios.push_back({uint8_t(cls),uint8_t(lv),{.25f,.5f,.75f}});
        assert(game.setHumanRatingRatios(ratios,result));
        assert(game.setGraveyards(buildPinnedLocalGraveyards(),result));
        for(size_t i=0;i<owners.size();++i) {
            owners[i]=rewardPlayer(i+1);owners[i].race=1;owners[i].classId=8;owners[i].level=80;
            owners[i].health=owners[i].maxHealth=1000;players.push_back(&owners[i]);
        }
        assert(game.reservePvpInstance(1,map,arena,{{1,0},{2,0},{3,1},{4,1}},world,result));
        for(auto* p:players)assert(game.transferToPvp(*p,1,{map,world,1,2,3,1.25f},result));
        assert(game.setPvpMatchActive(1,true));
        if(objectives)assert(game.prepareBattlegroundObjectives(1,result));
    }
    void kill(size_t source,size_t target) {
        auto& p=owners[source];p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();
        assert(game.execute(p,{LocalAction::CastSpell,owners[target].guid,1},players,result));
        assert(owners[target].dead&&!owners[target].health);
    }
    void frames(unsigned count){for(unsigned i=0;i<count;++i)game.tick(.25f,players);}
    void assertGhost(size_t index,uint32_t site)const {
        const auto& p=owners[index];const auto& sites=game.graveyards();
        auto grave=std::find_if(sites.begin(),sites.end(),[&](const auto& s){return s.id==site&&s.mapId==489;});
        assert(grave!=sites.end());const auto& g=*grave;
        assert(p.dead&&p.ghost&&!p.health&&p.mapId==489&&p.instanceId==world);
        assert(p.x==g.x&&p.y==g.y&&p.z==g.z&&p.orientation==1.25f);
        assert(p.corpseValid&&p.corpseMapId==489&&p.corpseInstanceId==world);
        assert(p.corpseX==1&&p.corpseY==2&&p.corpseZ==3&&p.corpseOrientation==1.25f);
    }
};
}
