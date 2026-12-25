// Layout-cap stress, not original-DBC/content admission or hardware acceptance.
#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
#define main localCategoryCooldownOrderRegressionMain
#include "local_category_cooldown_order_test.cpp"
#undef main
namespace net=wowee::net;
namespace {
Writer owner(const LocalRealmPlayer& p) {
    Writer w;w.u64(p.guid);w.u32(1);w.u32(0);
    writePosition(w,p);writeProgress(w,p);writeRuneTypes(w,p);
    writeVehicle(w,p);writeCast(w,p);writeHealingViews(w,p);
    writeAreaAuraViews(w,p);writeGossip(w,p);w.u8(p.introSeen?1:0);
    // LAN228 the quest timers and Raid Info rows (none here), P20 LAN267 the logout state, LAN268 the kill notices.
    w.u8(uint8_t(p.questTimers.size()));for(const auto& t:p.questTimers){w.u32(t.first);w.u32(t.second);}w.u8(0);
    writeLogout(w,p);writeKillLog(w,p);
    // LAN272 adds spawn mode and rewarded repeatable markers. This fixture has no gated quests.
    writeMarkerState(w,p,{});return w;
}
LocalRealmPlayer fullLayout() {
    LocalRealmPlayer p;p.guid=2;p.classId=6;p.level=80;
    p.resourceType=LocalResourceType::RunicPower;
    for(unsigned i=0;i<LocalGameplay::MaxInventory;++i)p.inventory.push_back({100+i,1});
    for(unsigned i=0;i<LocalGameplay::MaxQuests;++i) {
        LocalQuestProgress q;q.id=100+i;q.progress.resize(4);p.quests.push_back(q);
    }
    for(unsigned i=0;i<LocalGameplay::MaxSpells;++i)p.knownSpells.push_back(100+i);
    for(unsigned i=0;i<LocalGameplay::MaxCooldowns;++i)p.cooldowns.push_back({100+i,1});
    p.categoryCooldowns.resize(kLocalMaxCategoryCooldowns);
    p.professions.resize(LocalGameplay::MaxProfessions);
    for(unsigned i=0;i<LocalGameplay::MaxRecipes;++i)p.knownRecipes.push_back(100+i);
    p.knownTaxiNodes.resize(512);p.flight.active=true;
    p.statAuras.resize(kLocalMaxStatAuras);
    for(size_t i=0;i<kLocalKillLogSize;++i){LocalKillRecord k;k.kind=kLocalKillPartyKill;k.killer=2;k.victim=3+i;localPushKillRecord(p,k);} // P20 LAN268 a full log
    for(unsigned i=0;i<p.statAuras.size();++i) {
        p.statAuras[i].spellId=100+i;p.statAuras[i].remainingMs=1;
        p.statAuras[i].casterLevel=80;p.statAuras[i].effectModPct=25;
        p.statAuras[i].hasRuneAuraSnapshot=true;
        p.statAuras[i].runeAuraCounts={6,6,6};p.statAuras[i].applicationDurationMs=600000;
        if(i%3){p.statAuras[i].hasRuneAuraSnapshot=false;p.statAuras[i].runeAuraCounts={};
            p.statAuras[i].applicationDurationMs=3600000;}
        if(i%3==2){p.statAuras[i].remainingMs=kLocalIndefiniteStatAuraMs;p.statAuras[i].applicationDurationMs=0;}
    }
    p.talents.resize(71);p.talentGroupCount=2;p.inactiveTalents.resize(71);
    p.inactiveTalentSpells.resize(kLocalMaxTalentGroupSpells);
    p.reputations.resize(kLocalMaxReputations);p.scriptStates.resize(kLocalMaxScriptStates);
    p.scriptTimers.resize(kLocalMaxScriptTimers);p.scriptAreaIds.resize(kLocalMaxScriptAreas);
    p.areaEmitters.resize(kLocalMaxAreaAuraEmitters);p.areaAuras.resize(kLocalMaxAreaAuraApplications);
    p.healingAuras.resize(kLocalMaxHealingAuraViews);p.harmfulAuras.resize(kLocalMaxHealingAuraViews);
    p.schoolLockouts.resize(kLocalMaxSchoolLockouts);
    p.gossip.npcGuid=0xf130000000000001ULL;p.gossip.menuId=1;
    p.gossip.options.resize(kLocalMaxGossipOptions);return p;
}
}
int main(int argc,char** argv) {
    assert(argc==2);
    std::cout.setf(std::ios::unitbuf);
    static_assert(Version==lan::GameplayVersion&&/* 4.1669 */ SaveVersion>=103&&StatAuraWireBytes==66); // 4.1747 at least that save format (the version moves on)
    assert(localCategoryCooldownOrderRegressionMain()==0);
    { // 4.965 Save81 refundable purchases: carried and banked records round-trip; malformed rows are refused.
        LocalRealmPlayer p;p.inventory={{16437,1},{117,5}};p.bank={{33006,1}};
        p.inventory[0].instance.refundMoney=5;p.inventory[0].instance.refundExtendedCost=465;
        p.inventory[0].instance.refundPlayedAt=70;p.inventory[0].instance.refundRecipient=9;
        p.bank[0].instance.refundExtendedCost=2377;p.bank[0].instance.refundRecipient=9;
        Writer w;writeItemRefunds(w,p);
        LocalRealmPlayer q;q.inventory={{16437,1},{117,5}};q.bank={{33006,1}};
        Reader r(w.bytes.data(),w.bytes.size());assert(readItemRefunds(r,q)&&r.done()&&q.inventory==p.inventory&&q.bank==p.bank);
        auto bad=w.bytes;bad[1]=1; // the stack of five cannot hold a purchase record
        LocalRealmPlayer s;s.inventory={{16437,1},{117,5}};s.bank={{33006,1}};
        Reader rb(bad.data(),bad.size());assert(!readItemRefunds(rb,s));
    }
    {
        auto content=rewardContent();content->spells.clear();
        LocalSpellDefinition a;a.id=60030;a.clientSpell=true;a.heal=a.healMax=10;a.resourceType=255;
        a.range=30;a.sourceCantCrit=true;a.spellFamily=3;a.cooldownCategory=45;
        a.cooldownMs=5000;a.categoryCooldownMs=1000;
        auto b=a;b.id=60031;b.cooldownMs=1000;b.categoryCooldownMs=2000;
        content->spells={a,b};LocalGameplay game;game.useContent(content);
        auto player=rewardPlayer(1);player.classId=8;player.level=20;player.knownSpells={a.id,b.id};
        game.tick(0,{&player});std::string error;
        assert(game.execute(player,{LocalAction::CastSpell,player.guid,a.id},{&player},error));
        assert(localSpellCooldownRemaining(player,*content,a)==5000&&localSpellCooldownRemaining(player,*content,b)==1000);
        for(unsigned step=0;step<4;++step)game.tick(.25f,{&player});player.globalCooldownMs=0;
        assert(!localSpellCooldownRemaining(player,*content,b));
        assert(game.execute(player,{LocalAction::CastSpell,player.guid,b.id},{&player},error));
        assert(localSpellCooldownRemaining(player,*content,a)==2000&&localSpellCooldownRemaining(player,*content,b)==1000);
        for(unsigned step=0;step<4;++step)game.tick(.25f,{&player});player.globalCooldownMs=0;
        assert(localSpellCooldownRemaining(player,*content,a)==1000&&!localSpellCooldownRemaining(player,*content,b));
        assert(game.execute(player,{LocalAction::CastSpell,player.guid,b.id},{&player},error));
        for(auto& cooldown:player.cooldowns)if(cooldown.spellId==a.id)cooldown.infinite=true;
        for(unsigned step=0;step<4;++step)game.tick(.25f,{&player});player.globalCooldownMs=0;
        assert(game.execute(player,{LocalAction::CastSpell,player.guid,b.id},{&player},error));
        assert(std::none_of(player.cooldowns.begin(),player.cooldowns.end(),[&](const auto& cooldown){return cooldown.spellId==a.id&&cooldown.infinite;}));
        assert(localSpellCooldownRemaining(player,*content,a)==2000);
        std::cout<<"PASS actual gameplay class casts: category overwrite, origin recovery expires independently and legal origin recast before other category timer\n";
    }
    {
        LocalRealmPlayer source;source.knownSpells={60020};source.cooldowns={{60020,777}};
        source.categoryCooldowns={{45|kLocalItemCategoryCooldownFlag,3,2000,60021}};
        Writer current;writeProgress(current,source);Reader read(current.bytes.data(),current.bytes.size());LocalRealmPlayer restored;
        assert(readProgress(read,restored)&&read.done()&&restored.categoryCooldowns.front().originSpellId==60021);
        assert(restored.cooldowns.front().maxDurationMs==777);
        Writer old;writeProgress(old,source,64);Reader oldRead(old.bytes.data(),old.bytes.size());LocalRealmPlayer legacy;
        assert(readProgress(oldRead,legacy,64)&&oldRead.done()&&legacy.categoryCooldowns.front().originSpellId==0);
        auto invalid=source;invalid.categoryCooldowns.front().originSpellId=100001;
        assert(!validLocalCategoryCooldowns(invalid));
        assert(restored.categoryCooldowns.front().maxDurationMs==2000);
        source.cooldowns.front().infinite=true;
        source.categoryCooldowns.front().infinite=true;source.categoryCooldowns.front().arenaClearPolicy=2;
        Writer packed;writeProgress(packed,source);Reader packedRead(packed.bytes.data(),packed.bytes.size());LocalRealmPlayer packedPlayer;
        assert(readProgress(packedRead,packedPlayer)&&packedRead.done());
        assert(packedPlayer.cooldowns.front().infinite&&packedPlayer.categoryCooldowns.front().infinite);
        assert(packedPlayer.categoryCooldowns.front().arenaClearPolicy==2&&packedPlayer.categoryCooldowns.front().originSpellId==60021);
        Writer disk;writeProgress(disk,source,SaveVersion,true);Reader diskRead(disk.bytes.data(),disk.bytes.size());LocalRealmPlayer diskPlayer;
        assert(readProgress(diskRead,diskPlayer)&&diskRead.done()&&diskPlayer.cooldowns.empty()&&diskPlayer.categoryCooldowns.empty());
        Writer old65;writeProgress(old65,source,65);Reader read65(old65.bytes.data(),old65.bytes.size());LocalRealmPlayer player65;
        assert(readProgress(read65,player65,65)&&read65.done()&&!player65.cooldowns.front().infinite);
        assert(player65.categoryCooldowns.front().originSpellId==60021&&!player65.categoryCooldowns.front().arenaClearPolicy);
        source.categoryCooldowns.front().arenaClearPolicy=3;
        Writer badPolicy;writeProgress(badPolicy,source);Reader badRead(badPolicy.bytes.data(),badPolicy.bytes.size());LocalRealmPlayer badPlayer;
        assert(!readProgress(badRead,badPlayer));
        std::cout<<"PASS Save66 packed cooldown flags, disk omission of infinite locks, Save65/64 migration and invalid policy refusal\n";
    }
    {
        auto content=rewardContent();content->spells.clear();
        LocalSpellDefinition shortSpell;shortSpell.id=60040;shortSpell.spellFamily=3;shortSpell.cooldownCategory=45;
        shortSpell.sourceRecoveryTimeMs=599999;
        auto longSpell=shortSpell;longSpell.id=60041;longSpell.sourceRecoveryTimeMs=600000;
        auto overrideSpell=longSpell;overrideSpell.id=60042;overrideSpell.sourceIgnoreArenaRestrictions=true;
        content->spells={shortSpell,longSpell,overrideSpell};
        for(unsigned policy=0;policy<3;++policy){
            LocalRealmPlayer p;p.knownSpells={60040,60041,60042};
            p.categoryCooldowns={{45,3,777,60043}};
            auto& category=p.categoryCooldowns.front();category.maxDurationMs=policy==1?600000:777;category.infinite=policy==2;
            localRemoveArenaEntryCooldowns(p,*content);
            assert(localSpellCooldownRemaining(p,*content,shortSpell)==(policy?policy==2?3600000u:777u:0u));
            assert(localSpellCooldownRemaining(p,*content,longSpell)==(policy==2?3600000u:777u));
            assert(!localSpellCooldownRemaining(p,*content,overrideSpell));
            Writer w;writeProgress(w,p);Reader r(w.bytes.data(),w.bytes.size());LocalRealmPlayer restored;
            assert(readProgress(r,restored)&&r.done());
            for(const auto& spell:content->spells)assert(localSpellCooldownRemaining(restored,*content,spell)==localSpellCooldownRemaining(p,*content,spell));
        }
        std::cout<<"PASS Arena category clearing survives Save66 owner roundtrip without short-lock resurrection or loss of long/infinite locks\n";
    }
    {
        auto content=rewardContent();content->items.clear();content->spells.clear();
        LocalItemDefinition potion;potion.id=118;potion.name="Minor Healing Potion";potion.stack=20;content->items={potion};
        LocalSpellDefinition heal;heal.id=439;heal.itemSpell=true;heal.heal=heal.healMax=70;
        heal.healingSelfOnly=true;heal.resourceType=255;heal.range=30;heal.spellFamily=13;heal.sourceCantCrit=true;
        content->spells={heal};LocalGameplay game;game.useContent(content);
        auto p=rewardPlayer(1);p.classId=8;p.level=20;p.knownSpells.clear();p.quests.clear();p.inventory={{118,1}};
        game.tick(0,{&p});p.health=1;std::string error;
        assert(game.execute(p,{LocalAction::UseItem,0,118},{&p},error));
        assert(p.inventory.empty()&&p.knownSpells.empty()&&!p.cooldowns.empty()&&p.cooldowns.front().spellId==439);
        assert(localItemSpellCooldownRemaining(p,*localItemUseSpell(118),heal)==60000);
        Writer w;writeProgress(w,p);Reader r(w.bytes.data(),w.bytes.size());auto restored=p;
        assert(readProgress(r,restored)&&r.done());
        assert(restored.knownSpells.empty()&&localItemSpellCooldownRemaining(restored,*localItemUseSpell(118),heal)==60000);
        assert(game.validatePlayer(restored,error));
        Writer old;writeProgress(old,p,65);Reader oldRead(old.bytes.data(),old.bytes.size());auto oldPlayer=p;
        assert(readProgress(oldRead,oldPlayer,65)&&oldRead.done()&&oldPlayer.cooldowns.front().spellId==439);
        auto forged=p;forged.cooldowns.front().spellId=69998;
        Writer bad;writeProgress(bad,forged);Reader badRead(bad.bytes.data(),bad.bytes.size());LocalRealmPlayer badPlayer;
        assert(!readProgress(badRead,badPlayer));
        {
            LocalRealm realm;auto& host=*realm.impl_;host.state=LocalRealmState::Hosting;host.realmId=123;
            host.directory=argv[1];std::filesystem::create_directories(host.directory);
            host.gameplay.useContent(content);host.self=p;host.saved.push_back({{1,11},p});
            assert(host.saveRealm());
            LocalRealm reloaded;reloaded.impl_->gameplay.useContent(content);
            assert(reloaded.impl_->parseSave(host.directory+"/realm.wprs"));
            assert(reloaded.impl_->saved.size()==1);
            const auto& diskPlayer=reloaded.impl_->saved.front().player;
            assert(diskPlayer.knownSpells.empty()&&diskPlayer.inventory.empty());
            assert(localItemSpellCooldownRemaining(diskPlayer,*localItemUseSpell(118),heal)==60000);
            host.self.cooldowns.front().infinite=true;host.self.categoryCooldowns.front().infinite=true;
            assert(host.saveRealm()&&host.self.cooldowns.front().infinite&&host.self.categoryCooldowns.front().infinite);
            LocalRealm unlocked;unlocked.impl_->gameplay.useContent(content);
            assert(unlocked.impl_->parseSave(host.directory+"/realm.wprs"));
            assert(unlocked.impl_->saved.front().player.cooldowns.empty()&&unlocked.impl_->saved.front().player.categoryCooldowns.empty());
            std::cout<<"PASS actual realm.wprs atomic save/reload after potion, infinite locks omitted without mutating live state\n";
        }
        auto noItemContent=std::make_shared<LocalWorldContent>(*content);noItemContent->spells.front().itemSpell=false;
        game.useContent(noItemContent);assert(!game.validatePlayer(restored,error));
        std::cout<<"PASS actual unlearned potion UseItem cooldown survives owner/save codec; unrelated unlearned spell refused\n";
    }
    LocalRealmPlayer currency;currency.guid=2;currency.name="Currency";currency.honorPoints=12345;currency.arenaPoints=4321;
    Writer currencySave;writeProgress(currencySave,currency);
    Reader currencyRead(currencySave.bytes.data(),currencySave.bytes.size());LocalRealmPlayer restored;
    assert(readProgress(currencyRead,restored)&&currencyRead.done()&&restored.honorPoints==12345&&restored.arenaPoints==4321);
    Writer save61;writeProgress(save61,currency,61);
    Reader save61Read(save61.bytes.data(),save61.bytes.size());LocalRealmPlayer save61Player;
    assert(readProgress(save61Read,save61Player,61)&&save61Read.done()&&save61Player.honorPoints==12345&&save61Player.arenaPoints==4321);
    Writer legacySave;writeProgress(legacySave,currency,60);
    Reader legacyRead(legacySave.bytes.data(),legacySave.bytes.size());LocalRealmPlayer legacy;
    assert(readProgress(legacyRead,legacy,60)&&legacyRead.done()&&legacy.honorPoints==12345&&!legacy.arenaPoints);
    Writer invalidSave;currency.honorPoints=75001;writeProgress(invalidSave,currency);
    Reader invalidRead(invalidSave.bytes.data(),invalidSave.bytes.size());LocalRealmPlayer invalid;
    assert(!readProgress(invalidRead,invalid)&&invalid.honorPoints==75001);
    currency.honorPoints=12345;currency.arenaPoints=10001;
    Writer overArenaCap;writeProgress(overArenaCap,currency);
    Reader overArenaCapRead(overArenaCap.bytes.data(),overArenaCap.bytes.size());LocalRealmPlayer invalidArena;
    assert(!readProgress(overArenaCapRead,invalidArena)&&invalidArena.arenaPoints==10001);
    currency.honorPoints=12345;currency.arenaPoints=4321;
    LocalRealm::Impl incomingHost;incomingHost.state=LocalRealmState::Hosting;
    incomingHost.saved.push_back({{2,22},currency});LocalRealm::Impl::Peer incomingPeer;
    incomingPeer.guid=2;incomingPeer.session=987;incomingPeer.identity={2,22};
    incomingPeer.address.sin_family=AF_INET;incomingPeer.address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    incomingPeer.address.sin_port=htons(3726);incomingHost.peers.push_back(incomingPeer);
    Reader forgedProgress(nullptr,0);
    incomingHost.handleHost(Message::Progress,forgedProgress,incomingPeer.address,incomingPeer.session,1);
    assert(incomingHost.saved.front().player.honorPoints==12345&&incomingHost.saved.front().player.arenaPoints==4321);
    LocalRealm::Impl progressGuest;progressGuest.self=currency;progressGuest.self.honorPoints=321;progressGuest.self.arenaPoints=99;
    auto authoritative=currency;authoritative.honorPoints=74999;authoritative.arenaPoints=9876;progressGuest.applyProgress(authoritative,1);
    assert(progressGuest.self.honorPoints==74999&&progressGuest.self.arenaPoints==9876);
    std::cout<<"PASS Save63 Arena currency roundtrip, Save61 migration retained/Save60 migration zero, over-cap refusal and authoritative LAN150 Progress delivery to guest\n";
    auto p=fullLayout();const auto full=owner(p);
    p.honorPoints=75000;const auto withHonor=owner(p);assert(withHonor.bytes.size()==full.bytes.size());
    p.honorPoints=0;
    std::cout<<"MEASURE full capped owner layout="<<full.bytes.size()
             <<" budget="<<MaxOwnerProgressBytes<<" chunks="<<MaxProgressChunks<<'\n';
    auto empty=p;empty.statAuras.clear();const auto base=owner(empty);
    for(size_t n=0;n<=kLocalMaxStatAuras;++n) {
        auto row=p;row.statAuras.resize(n);const auto bytes=owner(row);
        assert(bytes.bytes.size()==base.bytes.size()+n*66&&StatAuraWireBytes==66);
    }
    assert(full.bytes.size()<=MaxOwnerProgressBytes);
    assert((full.bytes.size()+ProgressChunkBytes-1)/ProgressChunkBytes<=MaxProgressChunks);
    auto transient=p;
    for(auto& a:transient.statAuras) {a.applicationGeneration=99;a.runeEffectTokens={7,8,9};}
    assert(owner(transient).bytes==full.bytes);
    for(size_t offset=0;offset<full.bytes.size();offset+=ProgressChunkBytes)
        assert(HeaderSize+10+std::min(ProgressChunkBytes,full.bytes.size()-offset)<=MaxPacket);
    std::cout<<"PASS owner budget: all bounded decks, 0..16 actual mixed rune/normal/permanent 60-byte aura rows, session identities absent and fragment MTU\n";

    // Exercise the actual host fragment writer over loopback. The capped
    // decks above deliberately stress LAYOUT, not DBC gameplay admission;
    // compare the reconstructed bytes, without admitting these dummy profiles.
    LocalRealm::Impl h,g;h.state=LocalRealmState::Hosting;h.realmId=123;
    h.saved.push_back({{2,22},p});assert(h.openSocket(0)&&g.openSocket(0));
    LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.session=987;
    initAddress(peer.address);peer.address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    peer.address.sin_port=htons(g.port);h.progress(peer);
    std::vector<std::vector<uint8_t>> fragments(MaxProgressChunks);
    size_t seen=0;uint32_t snapshot=0;const auto expectedParts=(full.bytes.size()+ProgressChunkBytes-1)/ProgressChunkBytes;
    for(;;) {
        std::array<uint8_t,MaxPacket+1> buffer{};
        const auto n=::recvfrom(g.socket,reinterpret_cast<char*>(buffer.data()),buffer.size(),net::datagramFlags(),nullptr,nullptr);
        if(n<0){assert(net::isWouldBlock(net::lastError()));break;}
        assert(size_t(n)<=MaxPacket);Reader r(buffer.data(),size_t(n));
        assert(r.u32()==WireMagic&&r.u8()==WireByte&&Message(r.u8())==Message::Progress&&r.u16()==n);
        r.u32();assert(r.u64()==peer.session);const auto id=r.u32();
        const auto part=r.u8(),parts=r.u8();const auto total=r.u16(),length=r.u16();
        assert(parts==expectedParts&&total==full.bytes.size()&&part<parts&&fragments[part].empty());
        assert(length==std::min(ProgressChunkBytes,full.bytes.size()-part*ProgressChunkBytes));
        assert(HeaderSize+10+length==size_t(n));if(seen)assert(snapshot==id);snapshot=id;
        fragments[part].assign(buffer.begin()+HeaderSize+10,buffer.begin()+n);++seen;
    }
    assert(seen==expectedParts);
    std::vector<uint8_t> assembled(full.bytes.size());
    // Assemble in reverse arrival order too; placement follows part identity.
    for(size_t part=seen;part-->0;)
        std::copy(fragments[part].begin(),fragments[part].end(),assembled.begin()+part*ProgressChunkBytes);
    assert(assembled==full.bytes);
    net::closeSocket(h.socket);h.socket=INVALID_SOCK;net::closeSocket(g.socket);g.socket=INVALID_SOCK;
    std::cout<<"PASS owner UDP budget: "<<seen<<" real fragments, canonical lengths, identity and reverse byte-for-byte reassembly\n";
}
