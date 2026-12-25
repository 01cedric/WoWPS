// 3.48 Save53 / LAN115: a stat aura's caster level and SPELLMOD_ALL_EFFECTS
// percentage (the snapshot SpellEffectInfo::CalcValue reads at the aura's
// creation) through the production progress codec. Narrow codec regression;
// no full save/LAN/PS4 acceptance.
#include "../../src/game/local_realm.cpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main(){
    constexpr uint8_t Legacy=52; // the last format without the snapshot
    static_assert(Version==lan::GameplayVersion);
    static_assert(Legacy<SaveVersion);
    LocalRealmPlayer p;p.guid=1;p.classId=1;p.level=80;p.money=321;p.knownSpells={47436};
    LocalStatAura aura;aura.spellId=47436;aura.remainingMs=120000;aura.mapId=p.mapId;
    aura.instanceId=p.instanceId;aura.casterGuid=99;aura.stacks=1;aura.casterLevel=79;aura.effectModPct=25;
    p.statAuras={aura};
    Writer current;writeProgress(current,p);
    LocalRealmPlayer q=p;q.statAuras.clear();
    Reader read(current.bytes.data(),current.bytes.size());assert(readProgress(read,q)&&read.done());
    assert(q.statAuras==p.statAuras&&q.statAuras[0].casterLevel==79&&q.statAuras[0].effectModPct==25);
    // Save52 carries neither: the aura reads as a legacy one (0 / 0).
    Writer legacy;writeProgress(legacy,p,Legacy);
    assert(legacy.bytes.size()+12==current.bytes.size()); // Save53 caster + Save54 carry + Save55 rune snapshot
    q=p;Reader old(legacy.bytes.data(),legacy.bytes.size());assert(readProgress(old,q,Legacy)&&old.done());
    auto expected=aura;expected.casterLevel=0;expected.effectModPct=0;assert(q.statAuras.size()==1&&q.statAuras[0]==expected);
    // 4.58 an AMS pool is a remaining snapshot, not its imported buffAbsorb
    // sentinel. Progress save and LAN encoding must keep the spent capacity.
    auto shell=p;shell.classId=6;shell.statAuras[0].spellId=48707;
    shell.statAuras[0].remainingMs=4500;shell.statAuras[0].absorbRemaining=4250;
    Writer shellBytes;writeProgress(shellBytes,shell);
    Reader shellRead(shellBytes.bytes.data(),shellBytes.bytes.size());
    q=shell;q.statAuras.clear();assert(readProgress(shellRead,q)&&shellRead.done());
    assert(q.statAuras==shell.statAuras&&q.statAuras[0].absorbRemaining==4250);
    // Save54 and LAN123 preserve runic power down to one internal unit.
    // Old Save53 payloads have no carry and reset reused destination state.
    for(uint8_t carry=1;carry<10;++carry){
        auto dk=shell;dk.resourceType=LocalResourceType::RunicPower;
        dk.mana=15;dk.maxMana=100;dk.runicPowerTenths=carry;
        Writer saved;writeProgress(saved,dk);q=dk;q.runicPowerTenths=0;
        Reader sr(saved.bytes.data(),saved.bytes.size());assert(readProgress(sr,q)&&sr.done());
        assert(q.mana==15&&q.runicPowerTenths==carry);
        Writer network;writeNetworkVitals(network,dk);q=dk;q.runicPowerTenths=0;
        Reader nr(network.bytes.data(),network.bytes.size());readNetworkVitals(nr,q);
        assert(nr.valid&&nr.done()&&q.mana==15&&q.runicPowerTenths==carry);
        Writer oldPower;writeProgress(oldPower,dk,53);q=dk;
        Reader pr(oldPower.bytes.data(),oldPower.bytes.size());assert(readProgress(pr,q,53)&&pr.done());
        assert(q.mana==15&&!q.runicPowerTenths&&oldPower.bytes.size()+9==saved.bytes.size());
        Writer at54;writeProgress(at54,dk,54);assert(at54.bytes.size()+8==saved.bytes.size());
    }
    for(unsigned invalid=0;invalid<4;++invalid){
        auto dk=shell;dk.resourceType=LocalResourceType::RunicPower;
        dk.mana=15;dk.maxMana=100;dk.runicPowerTenths=7;
        if(invalid==0)dk.runicPowerTenths=10;
        if(invalid==1)dk.resourceType=LocalResourceType::Mana;
        if(invalid==2){dk.dead=true;dk.health=0;}
        if(invalid==3)dk.mana=dk.maxMana;
        Writer malformed;writeProgress(malformed,dk);
        Reader invalidRead(malformed.bytes.data(),malformed.bytes.size());assert(!readProgress(invalidRead,q));
        Writer network;writeNetworkVitals(network,dk);
        Reader invalidNetwork(network.bytes.data(),network.bytes.size());readNetworkVitals(invalidNetwork,q);
        assert(!invalidNetwork.valid);
    }
    lan::Realm oldPeer;oldPeer.protocol=122;assert(!oldPeer.compatible());
    lan::Realm currentPeer;assert(currentPeer.compatible());
    std::cout<<"PASS runic Save54/LAN123: all fractional carries round-trip, Save53 migrates to zero, malformed/full/dead/wrong-power values and LAN122 peer refused\n";
    // Out of bounds: a level above 100 or a modifier above 1000 % is refused.
    for(const auto& [level,pct]:std::vector<std::pair<uint8_t,uint16_t>>{{101,0},{80,1001}}) {
        auto bad=p;bad.statAuras[0].casterLevel=level;bad.statAuras[0].effectModPct=pct;
        Writer malformed;writeProgress(malformed,bad);Reader invalid(malformed.bytes.data(),malformed.bytes.size());
        assert(!readProgress(invalid,q));
    }
    for(size_t n=0;n<current.bytes.size();++n){Reader shortRead(current.bytes.data(),n);assert(!readProgress(shortRead,q)||!shortRead.done());}
    std::cout<<"PASS: Save"<<int(SaveVersion)<<"/LAN"<<int(Version)<<" progress codec keeps a stat aura's caster level and "
               "effect modifier; Save"<<int(Legacy)<<" reads them as 0 / 0; out-of-bounds values and every truncated "
               "payload refused; no full save/LAN/PS4 acceptance claimed\n";
}
