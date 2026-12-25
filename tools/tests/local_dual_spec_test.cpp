// 2.89 Package 12: Dual Talent Specialization and glyphs on the local authority,
// through the save file and the LAN owner snapshot.
//
// Reference (AzerothCore at the pinned commit): PlayerGossip.cpp
// GOSSIP_OPTION_LEARNDUALSPEC / DUALSPEC_INFO, Player::UpdateSpecCount,
// Player::ActivateSpec, Spell::EffectActivateSpec, Spell::EffectApplyGlyph,
// Spell::CheckCast (SPELL_ATTR0_CANT_USED_IN_COMBAT, SPELL_FAILED_UNIQUE_GLYPH),
// WorldSession::HandleRemoveGlyph, Player::InitGlyphsForLevel.
#include "game/local_class_pools.hpp"
#include "game/local_bots.hpp"
#include "game/local_glyph_import.hpp"
#include "game/local_talents.hpp"
#include "game/local_talent_groups.hpp"
#include "game/local_spell_amount.hpp"
#include "game/local_cooldowns.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>
using namespace wowee::game;
namespace net=wowee::net;

namespace {
constexpr uint32_t kHealthTalent=10,kActiveTalent=20,kActiveSpell=201,kGlyphTarget=301;
constexpr uint32_t kMajorGlyphItem=40000,kMinorGlyphItem=40001,kBlockedGlyphItem=40002,kSecondMajorItem=40003;
constexpr uint16_t kMajorGlyph=100,kMinorGlyph=101,kSecondMajorGlyph=103;
constexpr uint32_t kTrainerEntry=60;
constexpr uint64_t kTrainerGuid=0xf130000000000abcULL;

std::shared_ptr<LocalWorldContent> dualSpecContent() {
    auto c=rewardContent();
    for(uint8_t rank=1;rank<=5;++rank){LocalSpellDefinition s;s.id=100+rank;s.name="Health talent";s.talentId=kHealthTalent;s.talentTab=1;s.talentRank=rank;s.passive=true;s.passiveHealth=rank*10;s.allowableClasses=1;c->spells.push_back(s);}
    LocalSpellDefinition active;active.id=kActiveSpell;active.name="Active talent";active.talentId=kActiveTalent;active.talentTab=1;active.talentRank=1;active.talentRow=1;
    active.talentPrerequisites[0]=kHealthTalent;active.talentPrerequisiteRanks[0]=4;active.allowableClasses=1;active.damage=20;active.range=30;c->spells.push_back(active);
    for(const auto [id,group]:{std::pair{63645u,1},std::pair{63644u,2}}) {
        LocalSpellDefinition s;s.id=id;s.name=group==1?"Activate Primary Spec":"Activate Secondary Spec";s.clientSpell=true;s.allowableClasses=0x5ff;s.resourceType=255;
        s.range=0;s.castTimeMs=5000;s.interruptFlags=15;s.sourceNotInCombat=true;s.talentSpecSelect=uint8_t(group);c->spells.push_back(s);
    }
    LocalSpellDefinition target;target.id=kGlyphTarget;target.name="Glyphed strike";target.damage=10;target.range=30;target.cooldownMs=10000;
    target.spellFamily=4;target.spellFamilyFlags={1,0,0};target.allowableClasses=1;c->spells.push_back(target);
    const auto aura=[&](uint32_t id,uint16_t glyph,uint8_t op,int32_t amount){
        LocalSpellDefinition g;g.id=id;g.name="Glyph aura";g.clientSpell=true;g.passive=true;g.glyphId=glyph;g.allowableClasses=1;g.spellFamily=4;
        g.passiveCastModifiers[0].active=true;g.passiveCastModifiers[0].operation=op;g.passiveCastModifiers[0].amount=amount;g.passiveCastModifiers[0].mask={1,0,0};
        c->spells.push_back(g);
    };
    aura(58000,kMajorGlyph,11,-2000);aura(58001,kMinorGlyph,1,1000);aura(58003,kSecondMajorGlyph,14,-1);
    std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    for(uint32_t id:{kMajorGlyphItem,kMinorGlyphItem,kBlockedGlyphItem,kSecondMajorItem}){LocalItemDefinition item;item.id=id;item.name="Glyph";item.stack=20;c->items.push_back(item);}
    std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    // A class trainer with the reference's two dual-spec menus.
    LocalNpcDefinition trainer;trainer.id=kTrainerEntry;trainer.name="Warrior Trainer";trainer.npcFlags=0x1u|kLocalNpcFlagTrainer|kLocalNpcFlagTrainerClass;
    trainer.trainerClass=1;trainer.health=100;c->npcs.push_back(trainer);
    std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    LocalGossipMenu root;root.id=5000;
    LocalGossipOption info;info.id=1;info.type=20;info.npcFlag=1;info.actionMenuId=10371;info.text="Learn about Dual Talent Specialization.";root.options.push_back(info);
    LocalGossipOption reset;reset.id=2;reset.type=16;reset.icon=2;reset.npcFlag=16;reset.text="I wish to unlearn my talents";root.options.push_back(reset);
    LocalGossipMenu about;about.id=10371;about.texts.push_back({14391,{}});
    LocalGossipOption buy;buy.id=0;buy.type=18;buy.icon=2;buy.npcFlag=16;buy.actionMenuId=10373;buy.boxMoney=10000000;buy.text="Purchase a Dual Talent Specialization.";
    buy.boxText="Are you sure you wish to purchase a Dual Talent Specialization?";about.options.push_back(buy);
    LocalGossipMenu done;done.id=10373;done.texts.push_back({14393,{}});
    c->gossipMenus[root.id]=root;c->gossipMenus[about.id]=about;c->gossipMenus[done.id]=done;
    c->gossipOwners[kTrainerEntry]={kTrainerEntry,5000,trainer.npcFlags};
    return c;
}
LocalGlyphContent glyphContent() {
    LocalGlyphContent g;
    g.glyphs={{kMajorGlyph,58000,0,0},{kMinorGlyph,58001,0,1},{kSecondMajorGlyph,58003,0,0}};
    const std::array<uint8_t,6> types{0,1,1,0,1,0};
    for(size_t i=0;i<6;++i)g.sockets[i]={uint16_t(21+i),types[i]};
    g.socketsReady=true;
    const auto item=[](uint32_t id,uint32_t spell,uint16_t glyph,std::string reason={}){
        LocalGlyphItem i;i.itemId=id;i.spellId=spell;i.glyphId=glyph;i.allowableClasses=1;i.classId=1;i.requiredLevel=15;i.castTimeMs=5000;
        i.interruptFlags=63;i.notInCombat=true;i.consume=true;i.unsupportedReason=std::move(reason);return i;
    };
    g.items={item(kMajorGlyphItem,57000,kMajorGlyph),item(kMinorGlyphItem,57001,kMinorGlyph),
             item(kBlockedGlyphItem,57002,0,"Glyph effect: SPELL_AURA_DUMMY read by a class script is not implemented"),
             item(kSecondMajorItem,57003,kSecondMajorGlyph)};
    g.dualSpec.ready=true;g.dualSpec.specCount=2;g.dualSpec.taughtSpells={63645,63644};
    return g;
}
LocalRealmPlayer warrior() {
    auto p=rewardPlayer(1);p.classId=1;p.race=1;p.level=80;p.quests.clear();p.resourceType=LocalResourceType::Rage;
    p.money=15000000;p.knownSpells={1,kGlyphTarget};p.x=p.y=p.z=0;return p;
}
LocalRealmNpc trainerNpc() {
    LocalRealmNpc n=rewardNpc(kTrainerGuid);n.entry=kTrainerEntry;n.name="Warrior Trainer";n.hostile=false;n.health=n.maxHealth=100;
    n.classTrainer=true;n.trainerClass=1;n.lootOwner=0;return n;
}
bool shows(const LocalRealmPlayer& p,uint8_t type){
    return std::any_of(p.gossip.options.begin(),p.gossip.options.end(),[&](const auto& o){return o.type==type;});
}
bool knows(const LocalRealmPlayer& p,uint32_t spell){return std::find(p.knownSpells.begin(),p.knownSpells.end(),spell)!=p.knownSpells.end();}
uint32_t count(const LocalRealmPlayer& p,uint32_t item){uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==item)n+=s.count;return n;}
sockaddr_in loopback(uint16_t port){sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;}
}

int main() {
    auto c=dualSpecContent();
    LocalGameplay game;game.useContent(c);std::string status;
    assert(game.setGlyphContent(glyphContent(),status));
    auto bad=glyphContent();bad.items[0].glyphId=999;LocalGameplay other;other.useContent(dualSpecContent());assert(!other.setGlyphContent(bad,status));
    auto p=warrior();game.setRemoteNpcs({trainerNpc()});
    const auto run=[&](LocalAction a,uint64_t target=0,uint32_t id=0,uint32_t bid=0){LocalRealmCommand cmd{a,target,id};cmd.bid=bid;const bool ok=game.execute(p,cmd,{&p},status);return ok;};
    const auto tick=[&](float seconds){for(float t=0;t<seconds;t+=.25f)game.tick(.25f,{&p});};

    // ---- GOSSIP_OPTION_DUALSPEC_INFO / LEARNDUALSPEC at the class trainer.
    p.level=39;assert(run(LocalAction::Interact,kTrainerGuid));assert(p.gossip.menuId==5000&&!shows(p,20)&&shows(p,16));
    p.level=80;assert(run(LocalAction::Interact,kTrainerGuid));assert(shows(p,20)&&shows(p,16));
    assert(run(LocalAction::GossipSelect,kTrainerGuid,1,5000));assert(p.gossip.menuId==10371&&shows(p,18));
    p.money=9999999;assert(!run(LocalAction::GossipSelect,kTrainerGuid,0,10371));assert(p.talentGroupCount==1&&!knows(p,63644)&&p.money==9999999);
    p.money=15000000;assert(run(LocalAction::Interact,kTrainerGuid)&&run(LocalAction::GossipSelect,kTrainerGuid,1,5000));
    assert(run(LocalAction::GossipSelect,kTrainerGuid,0,10371));
    assert(p.money==5000000&&p.talentGroupCount==2&&p.activeTalentGroup==0&&knows(p,63645)&&knows(p,63644)&&p.gossip.menuId==10373);
    assert(run(LocalAction::Interact,kTrainerGuid)&&!shows(p,20)&&validLocalTalentGroups(p));
    std::cout<<std::unitbuf<<"PASS dual specialization purchase: level 40 at the own class trainer, info menu, 1000 g box price, 63680/63624 teach both switches, offer gone afterwards\n";

    // ---- Talent groups: each group spends its own level-9 points.
    const auto baseHealth=localResourcePools(p,*c).health;const auto budget=localTalentPointsAvailable(p);
    for(uint32_t rank=0;rank<5;++rank)assert(run(LocalAction::LearnTalent,0,kHealthTalent,rank));
    assert(run(LocalAction::LearnTalent,0,kActiveTalent,0)&&knows(p,kActiveSpell)&&p.maxHealth==baseHealth+50);
    const auto groupOne=p.talents;
    // Spell::CheckCast: in combat, then an already active group.
    p.attackTarget=kTrainerGuid;assert(!run(LocalAction::CastSpell,0,63644));p.attackTarget=0;
    assert(!run(LocalAction::CastSpell,0,63645)&&status=="That specialization is already active");
    p.mana=40;
    assert(run(LocalAction::CastSpell,0,63644)&&p.castingSpellId==63644&&p.castRemainingMs==5000&&p.activeTalentGroup==0);
    tick(5.25f);
    assert(p.activeTalentGroup==1&&p.talents.empty()&&p.inactiveTalents==groupOne&&!p.castingSpellId);
    assert(!knows(p,kActiveSpell)&&p.inactiveTalentSpells==std::vector<uint32_t>{kActiveSpell}&&knows(p,kGlyphTarget)&&knows(p,63645));
    assert(p.mana==0&&p.maxHealth==baseHealth&&localTalentPointsAvailable(p)==budget);
    assert(run(LocalAction::LearnTalent,0,kHealthTalent,0)&&run(LocalAction::LearnTalent,0,kHealthTalent,1)&&localTalentPointsAvailable(p)==budget-2);
    // A reset resets the active group only.
    assert(run(LocalAction::ResetTalents)&&p.talents.empty()&&p.inactiveTalents==groupOne);
    assert(run(LocalAction::LearnTalent,0,kHealthTalent,0));
    // Moving interrupts the switch.
    assert(run(LocalAction::CastSpell,0,63645));p.x+=2;tick(.5f);assert(!p.castingSpellId&&p.activeTalentGroup==1);p.x=0;
    assert(run(LocalAction::CastSpell,0,63645));tick(5.25f);
    assert(p.activeTalentGroup==0&&p.talents==groupOne&&knows(p,kActiveSpell)&&p.inactiveTalentSpells.empty()&&
           (p.inactiveTalents==std::vector<std::pair<uint32_t,uint8_t>>{{kHealthTalent,1}})&&p.maxHealth==baseHealth+50);
    std::cout<<"PASS talent groups: independent point budgets, 5 s switch refused in combat and by movement, talent spells and passives trade places, reset touches the active group only, power reset\n";

    // ---- Glyphs.
    p.inventory.push_back({kMajorGlyphItem,2});p.inventory.push_back({kMinorGlyphItem,1});p.inventory.push_back({kBlockedGlyphItem,1});p.inventory.push_back({kSecondMajorItem,1});
    const auto& target=*c->spell(kGlyphTarget);
    assert(localSpellRecoveryDuration(p,*c,target,false)==10000);
    p.level=14;assert(!run(LocalAction::ApplyGlyph,0,kMajorGlyphItem,0)&&status=="You must reach level 15 to use that glyph");
    p.level=30;assert(!run(LocalAction::ApplyGlyph,0,kMinorGlyphItem,2)&&status=="That glyph socket is locked");p.level=80;
    assert(!run(LocalAction::ApplyGlyph,0,kMajorGlyphItem,1)&&status=="That glyph does not fit this socket");
    assert(!run(LocalAction::ApplyGlyph,0,kBlockedGlyphItem,0)&&status.rfind("Glyph unavailable",0)==0);
    assert(!run(LocalAction::ApplyGlyph,0,kMajorGlyphItem,6));
    p.attackTarget=kTrainerGuid;assert(!run(LocalAction::ApplyGlyph,0,kMajorGlyphItem,0));p.attackTarget=0;
    p.classId=2;assert(!run(LocalAction::ApplyGlyph,0,kMajorGlyphItem,0));p.classId=1;
    assert(run(LocalAction::ApplyGlyph,0,kMajorGlyphItem,0)&&p.castingSpellId==57000&&p.castItemId==kMajorGlyphItem);
    p.x+=2;tick(.5f);assert(!p.castingSpellId&&!p.castItemId&&!p.glyphs[0]&&count(p,kMajorGlyphItem)==2);p.x=0;
    // SPELL_INTERRUPT_FLAG_ABORT_ON_DMG: any damage ends the inscription.
    assert(run(LocalAction::ApplyGlyph,0,kMajorGlyphItem,0));assert(localItemCastTakeDamage(p,*c,5));
    assert(run(LocalAction::CancelCast)&&!p.castingSpellId&&!p.castItemId&&count(p,kMajorGlyphItem)==2);
    assert(run(LocalAction::ApplyGlyph,0,kMajorGlyphItem,0));tick(5.25f);
    assert(p.glyphs[0]==kMajorGlyph&&count(p,kMajorGlyphItem)==1&&!p.castItemId);
    assert(localSpellRecoveryDuration(p,*c,target,false)==8000);
    assert(!run(LocalAction::ApplyGlyph,0,kMajorGlyphItem,3)&&status=="You already have that glyph");
    assert(run(LocalAction::ApplyGlyph,0,kMinorGlyphItem,1));tick(5.25f);assert(p.glyphs[1]==kMinorGlyph&&!count(p,kMinorGlyphItem));
    // A new glyph replaces the old one in its socket.
    assert(run(LocalAction::ApplyGlyph,0,kSecondMajorItem,0));tick(5.25f);assert(p.glyphs[0]==kSecondMajorGlyph&&localSpellRecoveryDuration(p,*c,target,false)==10000);
    assert(run(LocalAction::ApplyGlyph,0,kMajorGlyphItem,0));tick(5.25f);assert(p.glyphs[0]==kMajorGlyph&&!count(p,kMajorGlyphItem));
    // The glyphs belong to their group.
    assert(run(LocalAction::CastSpell,0,63644));tick(5.25f);
    assert(p.activeTalentGroup==1&&!p.glyphs[0]&&!p.glyphs[1]&&p.inactiveGlyphs[0]==kMajorGlyph&&localSpellRecoveryDuration(p,*c,target,false)==10000);
    assert(run(LocalAction::CastSpell,0,63645));tick(5.25f);
    assert(p.activeTalentGroup==0&&p.glyphs[0]==kMajorGlyph&&p.glyphs[1]==kMinorGlyph&&localSpellRecoveryDuration(p,*c,target,false)==8000);
    assert(!run(LocalAction::RemoveGlyph,0,0,2)&&run(LocalAction::RemoveGlyph,0,0,0)&&!p.glyphs[0]&&localSpellRecoveryDuration(p,*c,target,false)==10000);
    std::cout<<"PASS glyphs: socket level, type, class, combat and bag gates, 5 s inscription interrupted by movement and damage, item spent, replacement, unique per group, per-group sockets, removal; the glyph's spell modifier follows the live socket\n";

    // ---- Structural rules.
    auto invalid=p;invalid.talentGroupCount=1;assert(!validLocalTalentGroups(invalid));
    invalid=p;invalid.inactiveGlyphs={kMinorGlyph,kMinorGlyph,0,0,0,0};assert(!validLocalTalentGroups(invalid));
    invalid=p;invalid.activeTalentGroup=2;assert(!validLocalTalentGroups(invalid));
    invalid=p;invalid.inactiveTalents={{kHealthTalent,5},{kHealthTalent,1}};assert(!validLocalTalentGroups(invalid));
    assert(localGlyphsEnabledMask(14)==0&&localGlyphsEnabledMask(15)==0x03&&localGlyphsEnabledMask(30)==0x0b&&localGlyphsEnabledMask(50)==0x0f&&localGlyphsEnabledMask(80)==0x3f);
    Writer legacy;writeProgress(legacy,p,46);Reader lr(legacy.bytes.data(),legacy.bytes.size());auto old=p;
    assert(readProgress(lr,old,46)&&lr.done()&&old.talentGroupCount==1&&old.activeTalentGroup==0&&old.inactiveTalents.empty()&&!old.glyphs[1]);
    Writer current;writeProgress(current,p);Reader cr(current.bytes.data(),current.bytes.size());LocalRealmPlayer copy=p;copy.talentGroupCount=1;copy.glyphs={};
    assert(readProgress(cr,copy)&&cr.done()&&copy.talentGroupCount==2&&copy.glyphs==p.glyphs&&copy.inactiveGlyphs==p.inactiveGlyphs&&copy.inactiveTalents==p.inactiveTalents);
    std::cout<<"PASS Save47 codec: groups, inactive allocation and spells, both groups' sockets; Save46 reads as one group with empty sockets; malformed groups refused\n";

    // ---- LAN owner snapshot and guest commands, and the realm save.
    char temp[]="/tmp/wowps-0289-XXXXXX";auto* dir=mkdtemp(temp);assert(dir);
    LocalRealm host,guest;auto& h=*host.impl_;auto& g=*guest.impl_;
    h.state=LocalRealmState::Hosting;g.state=LocalRealmState::Connected;h.realmId=g.realmId=123;h.directory=dir;
    auto hostPlayer=warrior();hostPlayer.guid=1;h.self=hostPlayer;
    auto member=p;member.guid=2;g.self=member;
    h.gameplay.useContent(c);g.gameplay.useContent(c);assert(h.gameplay.setGlyphContent(glyphContent(),status));
    h.gameplay.setRemoteNpcs({trainerNpc()});
    h.saved={{{1,11},h.self},{{2,22},member}};h.refreshPlayers();g.players=h.players;
    assert(h.openSocket(0)&&g.openSocket(0));g.host=loopback(h.port);g.session=987;
    LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.address=loopback(g.port);peer.session=g.session;peer.loading=false;h.peers.push_back(peer);
    auto& saved=h.saved[1].player;
    const auto receive=[&]{for(;;){std::array<uint8_t,MaxPacket+1> bytes{};auto n=::recvfrom(g.socket,reinterpret_cast<char*>(bytes.data()),bytes.size(),net::datagramFlags(),nullptr,nullptr);
        if(n<0){assert(net::isWouldBlock(net::lastError()));break;}Reader r(bytes.data(),n);assert(r.u32()==WireMagic&&r.u8()==WireByte);auto type=Message(r.u8());assert(r.u16()==n);
        auto seq=r.u32();auto token=r.u64();g.handleClient(type,r,g.host,token,seq);}};
    const auto settle=[&]{guest.update(.21f);h.receive();h.history(h.peers[0]);receive();assert(g.pendingCommands.empty());};
    h.progress(h.peers[0]);receive();
    assert(g.self.talentGroupCount==2&&g.self.glyphs==saved.glyphs&&g.self.inactiveTalents==saved.inactiveTalents&&g.self.inactiveGlyphs==saved.inactiveGlyphs);
    assert(guest.removeGlyph(1));settle();assert(!saved.glyphs[1]&&!g.self.glyphs[1]);
    saved.inventory.push_back({kMinorGlyphItem,1});
    assert(guest.applyGlyph(kMinorGlyphItem,2));settle();assert(saved.castItemId==kMinorGlyphItem&&saved.castGlyphSocket==2);
    for(int i=0;i<22;++i)h.gameplay.tick(.25f,{&h.self,&saved});
    assert(saved.glyphs[2]==kMinorGlyph&&!count(saved,kMinorGlyphItem));
    h.progress(h.peers[0]);receive();assert(g.self.glyphs[2]==kMinorGlyph);
    assert(h.saveRealm());LocalRealm::Impl loaded;loaded.gameplay.useContent(c);assert(loaded.parseSave(std::string(dir)+"/realm.wprs"));
    const auto& reloaded=loaded.findSaved(2)->player;
    assert(reloaded.talentGroupCount==2&&reloaded.activeTalentGroup==saved.activeTalentGroup&&reloaded.talents==saved.talents&&
           reloaded.inactiveTalents==saved.inactiveTalents&&reloaded.inactiveTalentSpells==saved.inactiveTalentSpells&&
           reloaded.glyphs==saved.glyphs&&reloaded.inactiveGlyphs==saved.inactiveGlyphs);
    // The purchase is a priced gossip option, so it is saved atomically: a
    // failed write leaves the guest on one group with its gold.
    auto buyer=warrior();buyer.guid=3;h.saved.push_back({{3,33},buyer});h.refreshPlayers();
    auto& savedBuyer=h.saved.back().player;
    std::string why;assert(h.gameplay.execute(savedBuyer,{LocalAction::Interact,kTrainerGuid},{&savedBuyer},why));
    LocalRealmCommand pick{LocalAction::GossipSelect,kTrainerGuid,1};pick.bid=5000;assert(h.gameplay.execute(savedBuyer,pick,{&savedBuyer},why));
    const auto good=h.directory;h.directory+="/missing";
    LocalRealmCommand purchase{LocalAction::GossipSelect,kTrainerGuid,0};purchase.bid=10371;
    assert(!h.runCommand(savedBuyer,purchase,why)&&savedBuyer.talentGroupCount==1&&savedBuyer.money==15000000);
    h.directory=good;assert(h.runCommand(savedBuyer,purchase,why)&&savedBuyer.talentGroupCount==2&&savedBuyer.money==5000000);
    LocalRealm::Impl reloadBuyer;reloadBuyer.gameplay.useContent(c);assert(reloadBuyer.parseSave(good+"/realm.wprs")&&reloadBuyer.findSaved(3)->player.talentGroupCount==2);
    std::cout<<"PASS LAN112/Save47: owner snapshot carries both groups and sockets, guest RemoveGlyph/ApplyGlyph on the host, the authority completes the inscription, realm save reload, atomic purchase with failed-write rollback\n";
    host.stop();guest.stop();std::filesystem::remove_all(dir);
}
