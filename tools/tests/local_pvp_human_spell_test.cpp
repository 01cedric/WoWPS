#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "local_bg_spirit_templates_fixture.hpp"
#include <iostream>
using namespace wowee::game;
// Separate real-host defect probe. Every map/site/spell is an authored fixture;
// success cannot establish original client tables or PS4 hardware acceptance.
int main() {
    std::cout.setf(std::ios::unitbuf);
    LocalRealm realm;auto& host=*realm.impl_;
    const auto done=[&](int code,const char* message){host.state=LocalRealmState::Stopped;std::cout<<message<<'\n';return code;};
    auto content=rewardContent();LocalNpcDefinition service;service.id=88;service.name="Authored battlemaster";
    service.npcFlags=kLocalNpcFlagBattlemaster;content->npcs.push_back(service);
    auto& direct=content->spells.front();direct.damage=25;direct.resourceType=255;
    direct.castTimeMs=0;direct.cooldownMs=0;direct.globalCooldownMs=0;
    direct.clientSpell=true;direct.sourceDamageClass=1;direct.schoolMask=4;
    direct.sourceAlwaysHit=true;direct.sourceCantCrit=true;direct.range=30;direct.mana=3;
    const auto base=direct;
    auto delayed=base;delayed.id=2;delayed.castTimeMs=1000;delayed.mana=10;content->spells.push_back(delayed);
    auto rolled=base;rolled.id=3;rolled.sourceAlwaysHit=false;rolled.sourceCantCrit=false;content->spells.push_back(rolled);
    auto unsupported=base;unsupported.id=4;unsupported.periodicDamage=5;unsupported.periodicIntervalMs=1000;
    content->spells.push_back(unsupported);
    auto noReflect=base;noReflect.id=5;noReflect.sourceCantReflect=true;content->spells.push_back(noReflect);
    auto holy=base;holy.id=6;holy.schoolMask=2;content->spells.push_back(holy);
    auto physical=base;physical.id=7;physical.schoolMask=1;content->spells.push_back(physical);
    auto facing=base;facing.id=8;facing.sourceFacingFlags=1;content->spells.push_back(facing);
    auto projectile=base;projectile.id=9;projectile.sourceProjectileSpeed=20;content->spells.push_back(projectile);
    auto shaped=base;shaped.id=10;shaped.targetCreatureType=1;content->spells.push_back(shaped); // Beast-only.
    auto cooldown=base;cooldown.id=11;cooldown.cooldownMs=2000;cooldown.globalCooldownMs=1500;
    content->spells.push_back(cooldown);
    auto bypass=base;bypass.id=12;bypass.sourceNoImmunities=true;content->spells.push_back(bypass);
    LocalSpellDefinition immunity;immunity.id=202;immunity.buffSchoolImmunity=4;immunity.durationMs=30000;
    content->spells.push_back(immunity);
    LocalSpellDefinition resistance;resistance.id=203;resistance.buffResistExclusive=400;
    resistance.buffResistMask=4;resistance.durationMs=30000;content->spells.push_back(resistance);
    LocalSpellDefinition ward;ward.id=543;ward.wardProfile=1;ward.buffAbsorb=100;ward.absorbSchoolMask=4;
    ward.durationMs=30000;content->spells.push_back(ward);
    LocalItemDefinition chest;chest.id=12415;chest.inventoryType=5;content->items.push_back(chest);
    LocalItemDefinition scaling;scaling.id=42943;scaling.inventoryType=17;content->items.push_back(scaling);
    addAuthoredBgSpiritTemplates(*content);
    addAuthoredWsgObjectives(*content);
    host.gameplay.useContent(content);
    assert(host.gameplay.setGraveyards(buildPinnedLocalGraveyards(),host.error));
    assert(host.gameplay.content().npc(88)&&host.gameplay.content().npc(88)->npcFlags==kLocalNpcFlagBattlemaster);
    host.gameplay.seedGameObjectRandom(1234);
    std::vector<LocalHumanRatingRatio> ratios;
    for(unsigned clazz=1;clazz<=11;++clazz)if(clazz!=10)for(unsigned level=1;level<=80;++level)
        ratios.push_back({uint8_t(clazz),uint8_t(level),{.25f,.5f,.75f}});
    assert(realm.setHumanRatingRatios(ratios));
    LocalBgProfile profile;profile.id=2;profile.map=489;profile.minTeam=5;profile.maxTeam=10;
    profile.preparationMs=1000;profile.brackets={{80,80}};profile.start={{{489,0,0,0,0},{489,1,0,0,0}}};
    assert(realm.setClientMaps({{0,0,0,0,"Authored world"},{489,3,20,0,"Authored battleground"}}));
    assert(realm.setAreaTriggers(authoredWsgCaptureVolumes()));
    assert(realm.setBattlegroundContent({profile},{{88,2}}));
    host.state=LocalRealmState::Hosting;host.realmId=123;host.playerLimit=100;
    host.self=rewardPlayer(1);host.self.level=80;host.self.race=1;host.self.classId=8;
    host.self.mana=host.self.maxMana=1000;host.self.knownSpells={1,2,3,4,5,6,7,8,9,10,11,12};
    host.saved.push_back({{1,21},host.self});
    for(uint64_t guid=2;guid<=10;++guid) {
        auto player=rewardPlayer(guid);player.level=80;player.race=guid<=5?1:2;
        LocalRealm::Impl::Peer peer;peer.guid=guid;peer.identity={guid,guid+20};peer.session=guid+1000;
        peer.loading=false;host.peers.push_back(peer);host.saved.push_back({peer.identity,player});
    }
    auto npc=rewardNpc(8800);npc.entry=88;npc.hostile=false;npc.battlemaster=true;npc.lootOwner=0;
    host.gameplay.setRemoteNpcs({npc});std::string error;
    assert(realm.joinBattleground(8800,2));
    LocalRealmCommand join{LocalAction::BattlegroundJoin};join.id=2;join.serviceNpcGuid=8800;
    for(auto& row:host.saved)if(row.player.guid!=1)assert(host.runCommand(row.player,join,error));
    const auto match=host.battlegroundDirector.matches().front().id;
    assert(realm.answerBattleground(match,true));LocalRealmCommand accept{LocalAction::BattlegroundAnswer,match,1};
    for(auto& row:host.saved)if(row.player.guid!=1)assert(host.runCommand(row.player,accept,error));
    auto live=host.activePlayers();auto& victim=host.findSaved(6)->player;
    const auto before=host.self.mana;const auto health=victim.health;
    assert(!host.gameplay.execute(host.self,{LocalAction::CastSpell,victim.guid,1},live,error));
    assert(host.self.mana==before&&victim.health==health);
    realm.setWorldLoading(false);assert(realm.confirmWorldEntry(489,host.self.instanceId,host.self.positionRevision));
    for(auto& peer:host.peers) {
        auto& player=host.findSaved(peer.guid)->player;peer.loading=false;
        assert(host.acknowledgeBattlegroundEntry(player.guid,player.mapId,player.instanceId,player.positionRevision));
    }
    host.now=double(host.battlegroundDirector.match(1)->startAt)/1000;host.syncBattlegrounds();
    assert(host.battlegroundDirector.match(1)->phase==LocalBgPhase::Active);
    live=host.activePlayers();
    // Entering the battleground recomputes health and mana from the stats, so measure from here.
    const auto activeHealth=victim.health,activeMana=host.self.mana;
    if(!host.gameplay.execute(host.self,{LocalAction::CastSpell,victim.guid,1},live,error)) {
        std::cout<<"REFUSAL "<<error<<'\n';
        return done(3,"BASELINE BUG actual Active human-target direct harmful spell is unavailable");
    }
    assert(victim.health<activeHealth&&host.gameplay.combatActive(host.self)&&host.gameplay.combatActive(victim));
    const auto events=host.gameplay.combatEvents();
    assert(std::any_of(events.begin(),events.end(),[&](const auto& event){
        return event.kind==LocalCombatEventKind::SpellDamage&&event.source==1&&event.target==6&&event.effective;
    }));
    assert(host.self.mana==activeMana-3);
    const auto hitEvent=[&](uint64_t target,uint32_t spell){
        const auto& rows=host.gameplay.combatEvents();
        auto found=std::find_if(rows.rbegin(),rows.rend(),[&](const auto& event){
            return event.kind==LocalCombatEventKind::SpellDamage&&event.source==1&&event.target==target&&event.spell==spell;});
        assert(found!=rows.rend());return *found;
    };
    const auto refuse=[&](uint64_t target,uint32_t spell){
        const auto mana=host.self.mana,hp=victim.health;const auto serial=host.self.castRevision;
        assert(!host.gameplay.execute(host.self,{LocalAction::CastSpell,target,spell},live,error));
        assert(host.self.mana==mana&&victim.health==hp&&host.self.castRevision==serial);
    };
    refuse(2,1);refuse(99,1);refuse(1,1);refuse(6,4);refuse(6,10); // P4 spell 9's missile is admitted (below)
    const auto phase=victim.phaseMask;victim.phaseMask=host.self.phaseMask<<1;refuse(6,1);victim.phaseMask=phase;
    const auto map=victim.mapId;victim.mapId=0;refuse(6,1);victim.mapId=map;
    const auto instance=victim.instanceId;victim.instanceId=999;refuse(6,1);victim.instanceId=instance;
    victim.x=100;refuse(6,1);victim.x=10;
    host.self.orientation=3.14159265358979f;refuse(6,8);host.self.orientation=0;
    victim.equipment[15]=42943;victim.inventory.push_back({42943,1});refuse(6,1);
    victim.equipment[15]=0;victim.inventory.pop_back();
    victim.equipment[4]=12415;victim.inventory.push_back({12415,1});
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,1},live,error));
    auto event=hitEvent(6,1);assert(event.effective==localHumanResilienceDamage(event.attempted,12.f,false));
    // 4.140 the worn enchantments are known now. Rockbiter 3 (SpellItemEnchantment 1, ITEM_ENCHANTMENT_TYPE_TOTEM):
    // Player::ApplyEnchantment only calls UpdateDamageDoneMods for GetAttackBySlot's weapon slot, the chest's is
    // MAX_ATTACK, so the resilience stays the chest's 16 (12 % at this ratio) and the cast is admitted.
    auto& chestState=victim.inventory.back().instance;
    chestState.permanentEnchantId=1;assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,1},live,error));
    event=hitEvent(6,1);assert(event.effective==localHumanResilienceDamage(event.attempted,12.f,false));
    // Exceptional Resilience 3245: ApplyEnchantment's ITEM_ENCHANTMENT_TYPE_STAT case adds its 20
    // ITEM_MOD_RESILIENCE_RATING (ApplyRatingMod CR_CRIT_TAKEN_*): 36 rating, 27 %.
    chestState.permanentEnchantId=3245;assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,1},live,error));
    event=hitEvent(6,1);assert(event.effective==localHumanResilienceDamage(event.attempted,27.f,false));
    // An enchantment this realm has not imported (2788, +9 resilience in the client table) is still refused
    // rather than counted as zero resilience (localHumanEquipmentResilience).
    chestState.permanentEnchantId=2788;refuse(6,1);chestState.permanentEnchantId=0;
    victim.equipment[4]=0;victim.inventory.pop_back();
    victim.health=victim.maxHealth=1000;
    LocalStatAura aura{202,30000,victim.mapId,victim.instanceId,victim.guid};victim.statAuras={aura};
    const auto immuneMana=host.self.mana;assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,1},live,error));
    event=hitEvent(6,1);assert(event.outcome==LocalMeleeOutcome::Immune&&!event.effective&&host.self.mana==immuneMana-3);
    assert(victim.health==1000);
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,12},live,error));
    event=hitEvent(6,12);assert(event.effective&&event.outcome==LocalMeleeOutcome::Hit);
    victim.statAuras.clear();victim.health=1000;
    aura={543,30000,victim.mapId,victim.instanceId,victim.guid};aura.absorbRemaining=100;victim.statAuras={aura};
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,1},live,error));
    event=hitEvent(6,1);assert(event.absorbed==event.attempted&&!event.effective&&victim.health==1000);
    assert(victim.statAuras.front().absorbRemaining==100-event.absorbed);
    victim.statAuras.front().reflectChanceBasisPointsSnapshot=10000;
    const auto sourceHp=host.self.health,targetHp=victim.health;
    const auto scoreBeforeReflection=*host.gameplay.pvpScores(match);
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,1},live,error));
    event=hitEvent(1,1);assert(event.reflectionSource==6&&event.source==1&&event.target==1&&event.effective);
    assert(host.self.health==sourceHp-event.effective&&victim.health==targetHp);
    assert(*host.gameplay.pvpScores(match)==scoreBeforeReflection); // Self damage is not DamageDone.
    const auto reflectedEvents=host.gameplay.combatEvents();
    assert(std::any_of(reflectedEvents.begin(),reflectedEvents.end(),[](const auto& e){
        return e.reflectionOnly&&e.reflectionSource==6&&e.source==1&&e.target==6&&e.outcome==LocalMeleeOutcome::Reflect;
    }));
    LocalStatAura sourceWard{543,30000,host.self.mapId,host.self.instanceId,host.self.guid};
    sourceWard.absorbRemaining=100;sourceWard.reflectChanceBasisPointsSnapshot=10000;host.self.statAuras={sourceWard};
    const auto sourceProtected=host.self.health;
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,1},live,error));
    event=hitEvent(1,1);assert(event.reflectionSource==6&&!event.effective&&event.absorbed);
    assert(host.self.health==sourceProtected);host.self.statAuras.clear(); // Absorbed, never reflected twice.
    host.self.equipment[15]=42943;host.self.inventory.push_back({42943,1});refuse(6,1);
    host.self.equipment[15]=0;host.self.inventory.pop_back();
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,5},live,error));
    event=hitEvent(6,5);assert(!event.reflectionSource&&event.absorbed);victim.statAuras.clear();
    aura={203,30000,victim.mapId,victim.instanceId,victim.guid};victim.statAuras={aura};
    bool resisted=false;
    for(unsigned k=0;k<64&&!resisted;++k) {
        victim.health=victim.maxHealth=1000;assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,1},live,error));
        event=hitEvent(6,1);resisted=event.resisted>0;
        assert(event.effective+event.resisted==event.attempted);
    }
    assert(resisted);victim.statAuras.clear();
    victim.health=victim.maxHealth=1000;host.self.mana=1000;
    // P4 a missile (SpellInfo::Speed 20 yd/s, humanMagicRiderProfile): nothing at the cast, the hit after its travel time.
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,9},live,error));assert(victim.health==1000);
    for(unsigned k=0;k<8&&victim.health==1000;++k)host.gameplay.tick(.25f,live);
    assert(victim.health<1000);hitEvent(6,9);
    victim.health=victim.maxHealth=1000;host.self.mana=1000;host.self.globalCooldownMs=0;
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,2},live,error));
    assert(host.self.castingSpellId==2&&host.self.castRemainingMs==1000&&host.self.mana==1000);
    // Tick intentionally caps each authority update at 250ms, not caller wall time.
    for(unsigned k=0;k<3;++k){host.gameplay.tick(.25f,live);assert(host.self.castingSpellId==2&&victim.health==1000);}
    host.gameplay.tick(.25f,live);assert(!host.self.castingSpellId&&host.self.castStatus==LocalCastStatus::Finished);
    assert(victim.health<1000&&host.self.mana==990);event=hitEvent(6,2);
    host.self.regenerationTickMs=0;victim.regenerationTickMs=0;
    const auto interruptedMana=host.self.mana;
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,2},live,error));victim.x=100;
    host.gameplay.tick(.25f,live);assert(!host.self.castingSpellId&&host.self.castStatus==LocalCastStatus::Interrupted);
    assert(host.self.mana==interruptedMana);victim.x=10;
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,2},live,error));
    assert(host.gameplay.setPvpMatchActive(match,false));host.gameplay.tick(.25f,live);
    assert(!host.self.castingSpellId&&host.self.mana==interruptedMana);host.syncBattlegrounds();
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,11},live,error));refuse(6,11);
    host.self.globalCooldownMs=0;refuse(6,11);host.self.cooldowns.clear();
    bool missed=false,critical=false;
    for(unsigned k=0;k<1000&&(!missed||!critical);++k) {
        victim.health=victim.maxHealth=1000;host.self.mana=1000;
        assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,3},live,error));event=hitEvent(6,3);
        missed|=event.outcome==LocalMeleeOutcome::Miss;critical|=event.outcome==LocalMeleeOutcome::Critical;
        if(event.outcome==LocalMeleeOutcome::Miss)assert(!event.effective&&!event.attempted);
        assert(host.self.mana==997); // A mana miss is not refunded.
    }
    assert(missed&&critical);
    victim.health=1;const auto xp=host.self.xp,money=host.self.money;
    assert(host.gameplay.execute(host.self,{LocalAction::CastSpell,6,1},live,error));
    assert(victim.dead&&!victim.health&&victim.corpseValid&&host.self.xp==xp&&host.self.money==money);
    refuse(6,1);
    return done(0,"PASS scoped authored actual Active human direct magic, typed admission/cost/mitigation/absorb/immunity/instant reflection/castfinish/interrupt/event/corpse; not complete spell/DR/periodic/projectile/modifier/original-data/hardware acceptance");
}
