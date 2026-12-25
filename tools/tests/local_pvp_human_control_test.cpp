#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "local_bg_spirit_templates_fixture.hpp"
#include "game/local_diminishing.hpp"
#include "game/local_aura_presentation.hpp"
#include <iostream>
using namespace wowee::game;
// Actual ten-character host/director/authority, authored coefficients/spells.
// Not original client provenance, collision-pack or PS4 hardware acceptance.
int main() {
    std::cout.setf(std::ios::unitbuf);LocalRealm realm;auto& host=*realm.impl_;
    auto content=rewardContent();auto& direct=content->spells.front();
    direct.damage=25;direct.range=30;direct.clientSpell=true;direct.sourceDamageClass=1;
    direct.schoolMask=4;direct.sourceAlwaysHit=true;direct.sourceCantCrit=true;direct.resourceType=255;
    const auto directShape=direct;
    LocalSpellDefinition uiControl;uiControl.controlProfile=1;
    assert(localSpellCommandTarget(uiControl,rewardPlayer(1),6,{})==6);
    auto base=directShape;base.damage=0;base.mana=3;base.durationMs=20000;
    for(const auto [id,profile,mechanic]:std::vector<std::array<unsigned,3>>{{20,1,12},{21,2,9},{22,4,7},{23,5,5},{24,6,14}}) {
        auto d=base;d.id=id;d.controlProfile=profile;d.mechanic=mechanic;
        if(id==23){d.controlBreakable=true;d.controlBreakCharge=true;}
        content->spells.push_back(d);
    }
    auto delayed=base;delayed.id=25;delayed.controlProfile=1;delayed.mechanic=12;delayed.castTimeMs=1000;content->spells.push_back(delayed);
    auto mixed=base;mixed.id=26;mixed.controlProfile=4;mixed.periodicDamage=1;mixed.periodicIntervalMs=1000;content->spells.push_back(mixed);
    auto cast=directShape;cast.id=30;cast.castTimeMs=1000;cast.preventionType=kLocalPreventionSilence;content->spells.push_back(cast);
    cast.id=31;cast.preventionType=0;content->spells.push_back(cast);
    for(unsigned id=100;id<=108;++id){auto d=base;d.id=id;d.controlProfile=4;d.mechanic=7;d.spellFamily=1;content->spells.push_back(d);}
    LocalSpellDefinition immunity;immunity.id=202;immunity.buffMechanicImmunityMask=1u<<12;immunity.durationMs=30000;content->spells.push_back(immunity);
    LocalSpellDefinition ward;ward.id=543;ward.wardProfile=1;ward.buffAbsorb=100;ward.absorbSchoolMask=4;ward.durationMs=30000;content->spells.push_back(ward);
    LocalNpcDefinition service;service.id=88;service.npcFlags=kLocalNpcFlagBattlemaster;content->npcs.push_back(service);
    addAuthoredBgSpiritTemplates(*content);
    addAuthoredWsgObjectives(*content);
    host.gameplay.useContent(content);host.gameplay.seedGameObjectRandom(1234);
    assert(host.gameplay.setGraveyards(buildPinnedLocalGraveyards(),host.error));
    assert(host.gameplay.content().npc(88)&&host.gameplay.content().npc(88)->npcFlags==kLocalNpcFlagBattlemaster);
    std::vector<LocalHumanRatingRatio> ratios;
    for(unsigned c=1;c<=11;++c)if(c!=10)for(unsigned l=1;l<=80;++l)ratios.push_back({uint8_t(c),uint8_t(l),{.25f,.5f,.75f}});
    assert(realm.setHumanRatingRatios(ratios));
    LocalBgProfile profile;profile.id=2;profile.map=489;profile.minTeam=5;profile.maxTeam=10;
    profile.preparationMs=1000;profile.brackets={{80,80}};profile.start={{{489,0,0,0,0},{489,1,0,0,0}}};
    assert(realm.setClientMaps({{0,0,0,0,"Authored world"},{489,3,20,0,"Authored battleground"}}));
    assert(realm.setAreaTriggers(authoredWsgCaptureVolumes()));
    assert(realm.setBattlegroundContent({profile},{{88,2}}));host.state=LocalRealmState::Hosting;host.realmId=123;host.playerLimit=100;
    host.self=rewardPlayer(1);host.self.level=80;host.self.classId=8;host.self.race=1;
    host.self.health=host.self.maxHealth=1000;host.self.mana=host.self.maxMana=10000;
    host.self.knownSpells.clear();
    for(const auto& d:content->spells)host.self.knownSpells.push_back(d.id);
    host.saved.push_back({{1,21},host.self});
    for(uint64_t id=2;id<=10;++id){auto p=host.self;p.guid=id;p.race=id<=5?1:2;
        LocalRealm::Impl::Peer peer;peer.guid=id;peer.identity={id,id+20};peer.session=id+1000;peer.loading=false;
        host.peers.push_back(peer);host.saved.push_back({peer.identity,p});}
    auto npc=rewardNpc(8800);npc.entry=88;npc.hostile=false;npc.battlemaster=true;npc.lootOwner=0;host.gameplay.setRemoteNpcs({npc});
    std::string error;assert(realm.joinBattleground(8800,2));LocalRealmCommand join{LocalAction::BattlegroundJoin};join.id=2;join.serviceNpcGuid=8800;
    for(auto& row:host.saved)if(row.player.guid!=1)assert(host.runCommand(row.player,join,error));
    const auto match=host.battlegroundDirector.matches().front().id;assert(realm.answerBattleground(match,true));
    LocalRealmCommand accept{LocalAction::BattlegroundAnswer,match,1};for(auto& row:host.saved)if(row.player.guid!=1)assert(host.runCommand(row.player,accept,error));
    auto live=host.activePlayers();auto& victim=host.findSaved(6)->player;auto& other=host.findSaved(7)->player;auto& second=host.findSaved(2)->player;
    const auto refuse=[&](uint64_t target,uint32_t spell){const auto mana=host.self.mana,serial=host.self.castRevision;
        assert(!host.gameplay.execute(host.self,{LocalAction::CastSpell,target,spell},live,error));assert(host.self.mana==mana&&host.self.castRevision==serial);};
    refuse(6,20);
    realm.setWorldLoading(false);assert(realm.confirmWorldEntry(489,host.self.instanceId,host.self.positionRevision));
    for(auto& peer:host.peers){auto& p=host.findSaved(peer.guid)->player;peer.loading=false;assert(host.acknowledgeBattlegroundEntry(p.guid,p.mapId,p.instanceId,p.positionRevision));}
    host.now=double(host.battlegroundDirector.match(1)->startAt)/1000;host.syncBattlegrounds();live=host.activePlayers();
    assert(host.battlegroundDirector.match(1)->phase==LocalBgPhase::Active);
    const auto apply=[&](LocalRealmPlayer& source,uint64_t target,uint32_t spell){
        if(!host.gameplay.execute(source,{LocalAction::CastSpell,target,spell},live,error)){std::cerr<<"REFUSAL "<<error<<'\n';assert(false);}};
    const auto aura=[&](const LocalRealmPlayer& p,uint32_t id){
        const auto it=std::find_if(p.harmfulAuras.begin(),p.harmfulAuras.end(),[&](const auto& a){return a.spellId==id;});
        assert(it!=p.harmfulAuras.end());return *it;};
    const auto tick=[&](float dt,unsigned count=1){for(unsigned i=0;i<count;++i){for(auto* p:live)p->regenerationTickMs=0;host.gameplay.tick(dt,live);}};
    refuse(2,20);refuse(99,20);refuse(1,20);refuse(6,26);
    const auto phase=victim.phaseMask;victim.phaseMask=host.self.phaseMask<<1;refuse(6,20);victim.phaseMask=phase;
    victim.x=100;refuse(6,20);victim.x=10;
    // No tick before this ladder: the real nonzero authority-clock seed matters.
    apply(host.self,6,20);assert(aura(victim,20).remainingMs==10000&&localPlayerControl(victim)==1);
    const auto stamp=victim.diminishing.front().hitTimeMs;assert(stamp==1);
    apply(second,6,20);assert(aura(victim,20).remainingMs==5000&&aura(victim,20).casterGuid==2);
    apply(host.self,6,20);assert(aura(victim,20).remainingMs==2500);
    assert(victim.diminishing.front().stack==1&&victim.diminishing.front().hitTimeMs==stamp);
    const auto mana=host.self.mana;apply(host.self,6,20);assert(host.self.mana==mana-3&&aura(victim,20).remainingMs==2500);
    const auto events=host.gameplay.combatEvents();assert(std::any_of(events.begin(),events.end(),[](const auto& e){return e.spell==20&&e.source==1&&e.target==6&&e.outcome==LocalMeleeOutcome::Immune;}));
    apply(host.self,7,20);assert(aura(other,20).remainingMs==10000); // Independent actual victim, same owner/group.
    tick(.25f,10);assert(victim.harmfulAuras.empty()&&victim.diminishing.front().stack==0);
    const auto removed=victim.diminishing.front().hitTimeMs;assert(removed==2501);
    tick(.25f,60);apply(host.self,6,20);assert(victim.harmfulAuras.empty()&&victim.diminishing.front().hitTimeMs==removed);
    tick(.001f);apply(host.self,6,20);assert(aura(victim,20).remainingMs==10000);
    tick(.25f,40);assert(victim.harmfulAuras.empty());
    // Actual target control gates, not a view manually injected by the test.
    apply(victim,1,30);assert(victim.castingSpellId==30);apply(host.self,6,21);
    assert(!victim.castingSpellId&&victim.castStatus==LocalCastStatus::Interrupted&&localPlayerControl(victim)==16);
    const auto held=victim.mana;assert(!host.gameplay.execute(victim,{LocalAction::CastSpell,1,30},live,error)&&victim.mana==held);
    tick(.25f,80);assert(victim.harmfulAuras.empty());
    apply(victim,1,31);apply(host.self,6,21);assert(victim.castingSpellId==31);tick(.25f,4);assert(!victim.castingSpellId);
    tick(.25f,76);assert(victim.harmfulAuras.empty());
    apply(victim,1,30);apply(host.self,6,22);assert(victim.castingSpellId==30&&localPlayerControl(victim)==2);
    tick(.25f,40);assert(victim.harmfulAuras.empty());
    apply(victim,1,30);victim.rangedAutoSpellId=30;apply(host.self,6,24);
    assert(!victim.castingSpellId&&!victim.rangedAutoSpellId&&localPlayerControl(victim)==8);
    tick(.25f,40);apply(host.self,6,23);assert(localPlayerControl(victim)==4);
    apply(host.self,6,1);assert(victim.harmfulAuras.empty()); // One-charge break on actual damage.
    // Mechanic immunity consumes cast cost but does not increment DR.
    victim.diminishing.clear();victim.statAuras={{202,30000,victim.mapId,victim.instanceId,victim.guid}};
    apply(host.self,6,20);assert(victim.harmfulAuras.empty()&&victim.diminishing.empty());victim.statAuras.clear();
    // Instant reflection uses the original human caster; a returning aura must
    // keep its lease, without a second reflection or a second source hit roll.
    LocalStatAura reflect{543,30000,victim.mapId,victim.instanceId,victim.guid};reflect.reflectChanceBasisPointsSnapshot=10000;
    reflect.absorbRemaining=100;
    victim.statAuras={reflect};apply(host.self,6,20);assert(localPlayerControl(host.self)==1&&victim.harmfulAuras.empty());
    const auto heldX=host.self.x;
    assert(!realm.setLocalPosition(host.self.mapId,heldX+10,host.self.y,host.self.z,host.self.orientation));
    assert(host.self.x==heldX);
    tick(.25f);assert(localPlayerControl(host.self)==1);victim.statAuras.clear();tick(.25f,39);assert(host.self.harmfulAuras.empty());
    apply(victim,1,22);assert(localPlayerControl(host.self)==2);
    assert(!realm.setLocalPosition(host.self.mapId,host.self.x+10,host.self.y,host.self.z,host.self.orientation));
    assert(realm.setLocalPosition(host.self.mapId,host.self.x,host.self.y,host.self.z,host.self.orientation+.5f)); // Root permits turning.
    tick(.25f,40);assert(host.self.harmfulAuras.empty());
    auto& castVictim=host.findSaved(8)->player;
    const auto castMana=host.self.mana;apply(host.self,8,25);
    assert(host.self.castingSpellId==25&&host.self.mana==castMana&&castVictim.harmfulAuras.empty());
    tick(.25f,4);assert(!host.self.castingSpellId&&host.self.mana==castMana-3&&localPlayerControl(castVictim)==1);
    apply(host.self,9,25);assert(host.self.castingSpellId==25);
    host.findSaved(9)->player.x=100;tick(.25f);
    assert(!host.self.castingSpellId&&host.self.castStatus==LocalCastStatus::Interrupted);
    host.findSaved(9)->player.x=1;
    // Independent duration-unlimited groups explicitly authored for capacity.
    victim.diminishing.clear();for(unsigned id=100;id<=107;++id)apply(host.self,6,id);
    assert(victim.harmfulAuras.size()==8);refuse(6,108);apply(host.self,6,100);assert(victim.harmfulAuras.size()==8);
    assert(host.gameplay.setPvpMatchActive(match,false));tick(.25f);assert(victim.harmfulAuras.empty());host.syncBattlegrounds();
    // A committed aura survives source death; immediate victim death clears
    // all controls and DR before any same-frame resurrection can reuse them.
    apply(second,6,20);second.dead=true;second.health=0;tick(.25f);assert(localPlayerControl(victim)==1);
    second.dead=false;second.health=1000;victim.health=1;apply(host.self,6,1);
    assert(victim.dead&&victim.harmfulAuras.empty()&&victim.diminishing.empty()&&victim.corpseValid);
    host.state=LocalRealmState::Stopped;
    std::cout<<"PASS bounded authored actual ten-human controls/DR first-frame ladder/refresh/removal window/interrupts/immune/instant reflection/capacity/match lease/death; not full profiles/procs/periodic/original-data/collision/hardware acceptance\n";
}
