#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "game/local_npc_spirit_flags.hpp"
#include "local_bg_spirit_templates_fixture.hpp"
#include <iostream>
using namespace wowee::game;

// Real host command/service admission, not a facade or original-client fixture.
int main() {
    std::cout.setf(std::ios::unitbuf);
    static_assert(Version==lan::GameplayVersion&&/* 4.1669 no longer pinned */ TransientObjectWireBytes==41);
    LocalTransientObjectView summoned;summoned.guid=localTransientObjectGuid(7);
    summoned.entry=148838;summoned.mapId=summoned.instanceId=109;
    summoned.flags=kLocalGoFlagNotSelectable|0x20u;
    Writer summonedWire;writeTransientObjectView(summonedWire,summoned);
    assert(summonedWire.bytes.size()==TransientObjectWireBytes);
    LocalTransientObjectView decodedSummon;Reader summonedReader(summonedWire.bytes.data(),summonedWire.bytes.size());
    assert(readTransientObjectView(summonedReader,decodedSummon)&&decodedSummon==summoned);
    for(size_t length=0;length<summonedWire.bytes.size();++length) {
        Reader truncated(summonedWire.bytes.data(),length);LocalTransientObjectView rejected;
        assert(!readTransientObjectView(truncated,rejected));
    }
    LocalGameplay guestFlags;guestFlags.setRemoteTransientObjects({decodedSummon});
    assert(guestFlags.transientObjectFlags(summoned.guid)==summoned.flags);
    decodedSummon.flags=0x20u;guestFlags.setRemoteTransientObjects({decodedSummon});
    assert(guestFlags.transientObjectFlags(summoned.guid)==0x20u);
    guestFlags.setRemoteTransientObjects({});assert(!guestFlags.transientObjectFlags(summoned.guid));
    Writer fullPage;for(size_t i=0;i<TransientObjectsPerPage;++i)writeTransientObjectView(fullPage,summoned);
    assert(HeaderSize+23+fullPage.bytes.size()<=MaxPacket);
    LocalRealm realm; auto& h = *realm.impl_;
    const auto finish = [&](int code, const char* message) {
        // This fixture has no disk realm: never let destruction autosave it.
        h.state = LocalRealmState::Stopped;
        std::cout << message << '\n'; return code;
    };
    auto content = rewardContent();
    LocalNpcDefinition service; service.id = 88; service.name = "Battlemaster fixture";
    service.npcFlags = 1u|kLocalNpcFlagBattlemaster|0xc000u; content->npcs.push_back(service);
    addAuthoredBgSpiritTemplates(*content);
    LocalNpcSpawn spawn; spawn.id = 8800; spawn.entry = 88; content->spawns.push_back(spawn);
    h.gameplay.useContent(content);
    auto spawnObserver = rewardPlayer(1);
    h.gameplay.tick(2.f,{&spawnObserver});
    const auto spawned = std::find_if(h.gameplay.npcs().begin(), h.gameplay.npcs().end(),
        [](const auto& n) { return n.entry == 88; });
    if (spawned == h.gameplay.npcs().end() || !spawned->battlemaster ||
        !spawned->npcSpiritServicesKnown || !spawned->npcSpiritHealer || !spawned->npcSpiritGuide || !spawned->npcGossipFlag)
        return finish(2,"FAIL actual spawn did not derive battlemaster service");
    auto wireSpawn = *spawned;
    wireSpawn.playerThreat = localThreatView(*spawned,spawnObserver);
    Writer enabled; writeNpc(enabled,wireSpawn);
    Reader enabledReader(enabled.bytes.data(),enabled.bytes.size());
    auto copied = readNpc(enabledReader,*content);
    if (!enabledReader.done() || !copied.battlemaster || !copied.npcSpiritServicesKnown ||
        localNpcSpiritFlags(copied,content->npc(88))!=0xc000u || !copied.npcGossipFlag ||
        !(localNpcServicePresentationFlags(copied,content->npc(88))&1u))
        return finish(2,"FAIL actual NPC codec dropped battlemaster service");
    copied.battlemaster = false;
    Writer disabled; writeNpc(disabled,copied);
    Reader disabledReader(disabled.bytes.data(),disabled.bytes.size());
    auto disabledCopy = readNpc(disabledReader,*content);
    if (!disabledReader.done() || disabledCopy.battlemaster || disabled.bytes.size()!=enabled.bytes.size() || !disabledCopy.npcGossipFlag)
        return finish(2,"FAIL removed service roundtrip or NPC packet size changed");
    // All sixteen flag bits now have names; test each new service separately
    // and explicit removal, not the obsolete assumption that bit14 is unknown.
    for(unsigned spirit=0;spirit<4;++spirit) {
        auto actor=copied;actor.npcSpiritHealer=(spirit&1)!=0;actor.npcSpiritGuide=(spirit&2)!=0;
        Writer wire;writeNpc(wire,actor);Reader rd(wire.bytes.data(),wire.bytes.size());auto received=readNpc(rd,*content);
        if(!rd.done() || wire.bytes.size()!=enabled.bytes.size() || !received.npcSpiritServicesKnown || !received.npcGossipFlag ||
            localNpcSpiritFlags(received,content->npc(88))!=(spirit<<14))
            return finish(2,"FAIL authoritative spirit services roundtrip/removal or packet growth");
        for(size_t cut=0;cut<wire.bytes.size();++cut) {
            Reader shortPacket(wire.bytes.data(),cut);(void)readNpc(shortPacket,*content);
            if(shortPacket.valid)return finish(2,"FAIL truncated spirit NPC accepted");
        }
        received.npcFlagsOverridden=true;received.npcFlagsOverride=0;
        if(localNpcSpiritFlags(received,content->npc(88)))return finish(2,"FAIL override priority");
        if(localNpcServicePresentationFlags(received,content->npc(88))&1u)return finish(2,"FAIL gossip flag survived host removal");
    }
    for(const auto [effective,expected] : {std::pair<uint32_t,bool>{0, false}, {1,true}, {3,true}}) {
        auto view=wireSpawn;view.npcFlagsOverridden=true;view.npcFlagsOverride=effective;
        if(bool(localNpcServicePresentationFlags(view,content->npc(88))&1u)!=expected)
            return finish(2,"FAIL effective SmartAI gossip override projection");
    }
    if(HeaderSize+2*enabled.bytes.size()+19>MaxPacket)return finish(2,"FAIL two-NPC page MTU");
    for(auto& definition:content->npcs)if(definition.id==88)definition.questGiver=true;
    for(unsigned flags=0;flags<4;++flags) {
        auto actor=wireSpawn;actor.npcGossipFlag=(flags&1)!=0;actor.questGiver=(flags&2)!=0;
        Writer bytes;writeNpc(bytes,actor);Reader rd(bytes.bytes.data(),bytes.bytes.size());
        const auto received=readNpc(rd,*content);
        if(!rd.done()||received.npcGossipFlag!=actor.npcGossipFlag||received.questGiver!=actor.questGiver)
            return finish(2,"FAIL authoritative dialogue flags against stale template");
        // Prefix: 3 GUIDs, entry/map, position, health, level, u16 services.
        auto malformed=bytes.bytes;malformed[24+8+16+8+1+2]=32; // 4.962: bits 4 and 8 carry petitioner and tabard designer, 4.966 bit 16 skinnable
        Reader bad(malformed.data(),malformed.size());(void)readNpc(bad,*content);
        if(bad.valid)return finish(2,"FAIL unknown dialogue service bit accepted");
    }
    { // 4.966 UNIT_FLAG_SKINNABLE travels with the corpse.
        auto corpse=wireSpawn;corpse.npcBuffs.clear();corpse.bgSpiritChannel=false; // the spawn holds no threat view
        corpse.controls.clear();corpse.snares.clear();corpse.damageAuras.clear();corpse.stormstrikeAuras.clear();
        corpse.health=0;corpse.dead=true;corpse.skinnable=true;
        Writer bytes;writeNpc(bytes,corpse);Reader rd(bytes.bytes.data(),bytes.bytes.size());
        const auto received=readNpc(rd,*content);
        if(!rd.done()||!received.skinnable||received.petitioner||received.tabardDesigner) {
            return finish(2,"FAIL skinnable corpse flag");
        }
        auto living=corpse;living.dead=false;living.health=living.maxHealth;
        Writer alive;writeNpc(alive,living);Reader ra(alive.bytes.data(),alive.bytes.size());(void)readNpc(ra,*content);
        if(ra.valid)return finish(2,"FAIL a living creature carried the skinnable flag");
    }
    if(copied.bgSpiritChannel)return finish(2,"FAIL service/template flags manufactured guide channel");
    auto cosmetic=copied;cosmetic.guid=0xf130000940000001ULL;cosmetic.entry=13116;
    cosmetic.mapId=489;cosmetic.instanceId=9;cosmetic.health=cosmetic.maxHealth=500;
    cosmetic.dead=false;cosmetic.targetGuid=0;cosmetic.playerThreat={};
    cosmetic.playerThreat.viewerGuid=spawnObserver.guid; // Required actual NPC codec viewer context even for zero threat.
    cosmetic.npcSpiritServicesKnown=true;cosmetic.npcSpiritGuide=true;cosmetic.npcSpiritHealer=false;
    cosmetic.bgSpiritChannel=true;
    Writer channelWire;writeNpc(channelWire,cosmetic);
    Reader channelReader(channelWire.bytes.data(),channelWire.bytes.size());
    const auto channelNpc=readNpc(channelReader,*content);
    // The channel byte is no longer the record's last (LAN233 and later append the emote, looks, bytes, companion,
    // possession and channel fields): the same creature without the channel differs in that one byte, 1 against 0.
    auto quiet=cosmetic;quiet.bgSpiritChannel=false;Writer quietWire;writeNpc(quietWire,quiet);
    size_t differing=0;bool channelByte=quietWire.bytes.size()==channelWire.bytes.size();
    for(size_t i=0;channelByte&&i<channelWire.bytes.size();++i)if(channelWire.bytes[i]!=quietWire.bytes[i]){
        ++differing;channelByte=channelWire.bytes[i]==1&&quietWire.bytes[i]==0;}
    if(!channelReader.done()||!localBgSpiritChannelActive(channelNpc)||!channelByte||differing!=1)
        return finish(2,"FAIL canonical channel codec");
    auto badChannel=channelWire.bytes;badChannel.back()=2;
    Reader malformedChannel(badChannel.data(),badChannel.size());(void)readNpc(malformedChannel,*content);
    if(malformedChannel.valid)return finish(2,"FAIL nonboolean channel codec");
    auto spoof=enabled.bytes;spoof.back()=1;
    Reader spoofed(spoof.data(),spoof.size());(void)readNpc(spoofed,*content);
    if(spoofed.valid)return finish(2,"FAIL ordinary service forged canonical guide channel");
    for(size_t cut=0;cut<channelWire.bytes.size();++cut) {
        Reader shortChannel(channelWire.bytes.data(),cut);(void)readNpc(shortChannel,*content);
        if(shortChannel.valid)return finish(2,"FAIL truncated channel NPC accepted");
    }
    cosmetic.npcFlagsOverridden=true;cosmetic.npcFlagsOverride=0;
    Writer demoted;writeNpc(demoted,cosmetic);
    if(demoted.bytes.back()!=0)return finish(2,"FAIL service demotion did not stop guide channel");
    std::cout<<"PASS canonical guide channel codec/boolean/context/truncation and authority-side service demotion; not a combat spell or original visual proof\n";
    std::cout << "PASS actual factory plus NPC wire carry gossip/battlemaster/healer/guide including authoritative flag override, every byte cut and unchanged two-NPC MTU\n";
    LocalBgProfile p; p.id = 2; p.map = 489; p.minTeam = 5; p.maxTeam = 10;
    p.preparationMs = 120000; p.brackets = {{80,80}};
    p.start = {{{489,1,2,3,0},{489,4,5,6,0}}}; // Authored software-only sites.
    if (!realm.setClientMaps({{489,3,20,0,"Warsong fixture"}}) ||
        !realm.setBattlegroundContent({p},{{88,2}}))
        return finish(2,"FAIL baseline setup");
    h.state = LocalRealmState::Hosting; h.realmId = 123;
    h.self = rewardPlayer(1); h.self.race = 1; h.self.level = 80;
    auto npc = rewardNpc(8800); npc.entry = 88; npc.hostile = false; npc.lootOwner = 0;
    h.gameplay.setRemoteNpcs({npc});
    if (!realm.joinBattleground(8800,2) || realm.battlegroundView().slots.size()!=1)
        return finish(2,"FAIL enabled template service must be usable");
    if (!realm.leaveBattlegroundQueue(realm.battlegroundView().slots.front().ticket))
        return finish(2,"FAIL setup queue cleanup");

    // The host's real override fields are exactly what SET/ADD/REMOVE_NPC_FLAG
    // write. A stale client may still show the old service; it cannot authorize it.
    npc.npcFlagsOverridden = true; npc.npcFlagsOverride = kLocalNpcFlagVendor;
    h.gameplay.setRemoteNpcs({npc});
    if (realm.joinBattleground(8800,2))
        return finish(3,"BASELINE BUG host accepts battleground queue after effective battlemaster flag removal");
    if (!realm.battlegroundView().slots.empty())
        return finish(2,"FAIL denied service left a queue mutation");
    std::cout << "PASS real host rejects effective battlemaster removal despite stale template/UI\n";

    // ADD_NPC_FLAG can enable the same bound entry without changing its template.
    content->npcs.back().npcFlags = kLocalNpcFlagVendor;
    npc.npcFlagsOverride = kLocalNpcFlagVendor | kLocalNpcFlagBattlemaster;
    h.gameplay.setRemoteNpcs({npc});
    if (!realm.joinBattleground(8800,2))
        return finish(4,"FAIL host rejects effective battlemaster addition absent from template");
    return finish(0,"PASS real host accepts effective battlemaster addition for its admitted entry/profile");
}
