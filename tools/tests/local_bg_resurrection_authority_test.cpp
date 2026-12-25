#include "local_bg_authority_fixture.hpp"
#include "game/local_bg_spirit_channel.hpp"
// Actual LocalGameplay factories, death/release/counter/tick producers.
// Creature models are authored test inputs, not an Original-data claim.
namespace {
uint64_t guide(const Fixture& f,uint32_t side) {
    const auto& npcs=f.game.npcs();
    const auto found=std::find_if(npcs.begin(),npcs.end(),[&](const auto& n){
        return n.entry==13116+side&&n.instanceId==f.world;
    });
    assert(found!=npcs.end());return found->guid;
}
// 4.1879: since 4.989/4.1673 a battleground (instanceable map) never frees the spirit by itself (AC Player::Update's
// m_deathTimer runs only when !GetMap()->Instanceable()); the player's Release Spirit (CMSG_REPOP_REQUEST) does it.
void repop(Fixture& f,size_t victim) {
    auto& p=f.owners[victim];assert(p.dead&&!p.ghost);
    assert(f.game.execute(p,{LocalAction::Respawn},f.players,f.result));
}
void release(Fixture& f,size_t victim=2) {
    f.kill(victim==2?0:3,victim);f.frames(12);repop(f,victim);f.assertGhost(victim,victim==2?772:771);
}
void prepare(Fixture& f) {
    assert(f.game.prepareBattlegroundSpiritGuides(1,f.result));
    assert(f.game.npcs().size()==2);
    assert(f.game.prepareBattlegroundSpiritGuides(1,f.result));
    assert(f.game.npcs().size()==2);
    for(const auto& canonical:f.game.npcs()) {
        assert(localBgSpiritChannelActive(canonical));
        assert(!canonical.npcChanneling&&!canonical.npcCastingSpellId&&canonical.npcBuffs.empty());
        auto hostileGuide=canonical;hostileGuide.hostile=true;
        for(const auto& player:f.owners)assert(!f.game.canAttack(player,hostileGuide));
    }
}
}
int main() {
    std::cout.setf(std::ios::unitbuf);
    {
        Fixture f(489,false,true);prepare(f);
        f.kill(0,2);f.kill(3,1);f.frames(12);repop(f,2);repop(f,1);f.assertGhost(2,772);f.assertGhost(1,771);
        auto& alliance=f.owners[1];auto& horde=f.owners[2];
        const auto a=guide(f,0),h=guide(f,1);
        assert(!f.game.queueBattlegroundResurrection(alliance,h,f.result));
        assert(!f.game.queueBattlegroundResurrection(horde,a,f.result));
        assert(f.game.queueBattlegroundResurrection(alliance,a,f.result));
        assert(f.game.queueBattlegroundResurrection(horde,h,f.result));
        const auto scores=*f.game.pvpScores(1);
        const auto aRevision=alliance.positionRevision,hRevision=horde.positionRevision;
        f.frames(108);assert(alliance.dead&&horde.dead);f.frames(2);assert(alliance.dead&&horde.dead);
        f.frames(1);assert(!alliance.dead&&!horde.dead&&alliance.health==alliance.maxHealth&&horde.health==horde.maxHealth);
        assert(alliance.mana==alliance.maxMana&&horde.mana==horde.maxMana);
        assert(alliance.positionRevision==aRevision+1&&horde.positionRevision==hRevision+1);
        assert(alliance.instanceId==f.world&&horde.instanceId==f.world&&*f.game.pvpScores(1)==scores);
        // A new death on the same side cannot inherit the consumed first ticket.
        f.owners[0].x=horde.x;f.owners[0].y=horde.y;f.owners[0].z=horde.z;
        f.kill(0,2);f.frames(12);repop(f,2);f.frames(120);assert(horde.dead&&horde.ghost);
        assert(!f.game.battlegroundResurrectionStatus(horde,h)->queued);
        assert(f.game.queueBattlegroundResurrection(horde,h,f.result));
        const auto freshScores=*f.game.pvpScores(1);f.frames(124);assert(!horde.dead&&*f.game.pvpScores(1)==freshScores);
        std::cout<<"PASS actual simultaneous two-team wave, exact500ms no revival, both max pools, unchanged world/counters and consumed ticket never revives a later death\n";
    }
    for(const auto& [cls,resource]:std::array<std::pair<uint8_t,LocalResourceType>,4>{{
        {8,LocalResourceType::Mana},{4,LocalResourceType::Energy},
        {1,LocalResourceType::Rage},{6,LocalResourceType::RunicPower}}}) {
        Fixture f(489,false,true);prepare(f);auto& p=f.owners[2];p.classId=cls;p.resourceType=resource;
        release(f);const auto h=guide(f,1);p.mana=0;
        assert(f.game.queueBattlegroundResurrection(p,h,f.result));
        const auto scores=*f.game.pvpScores(1);f.frames(111);
        const auto expected=(resource==LocalResourceType::Mana||resource==LocalResourceType::Energy)?p.maxMana:0;
        assert(!p.dead&&!p.ghost&&p.health==p.maxHealth&&p.mana==expected&&!p.rageTenths&&!p.runicPowerTenths);
        assert(*f.game.pvpScores(1)==scores&&p.mapId==489&&p.instanceId==f.world);
    }
    std::cout<<"PASS actual BG wave for Mage mana/Rogue energy/Warrior rage/DK runic pools with no heal-score credit; authored character inputs, not original class completeness\n";
    {
        Fixture f(489,false,true);prepare(f);release(f);auto& p=f.owners[2];
        const auto oldGuide=guide(f,1);assert(f.game.queueBattlegroundResurrection(p,oldGuide,f.result));
        const auto scores=*f.game.pvpScores(1);
        f.game.useContent(std::make_shared<LocalWorldContent>(f.game.content()));
        assert(f.game.npcs().empty());prepare(f);const auto freshGuide=guide(f,1);
        assert(freshGuide!=oldGuide&&!f.game.battlegroundResurrectionStatus(p,oldGuide));
        assert(!f.game.queueBattlegroundResurrection(p,oldGuide,f.result));
        f.frames(240);assert(p.dead&&p.ghost&&*f.game.pvpScores(1)==scores);
        assert(!f.game.battlegroundResurrectionStatus(p,freshGuide)->queued);
        assert(f.game.queueBattlegroundResurrection(p,freshGuide,f.result));
        f.frames(125);assert(!p.dead&&*f.game.pvpScores(1)==scores);
        std::cout<<"PASS actual content/NPC rebuild preserves world/timer/counters but destroys old guide identities and queue/pending authority; explicit fresh registration required\n";
    }
    {
        Fixture f(489,false,true);prepare(f);
        const auto a=guide(f,0),h=guide(f,1);assert(a!=h);
        auto& p=f.owners[2];release(f);
        assert(!f.game.battlegroundResurrectionStatus(p,a));
        assert(!f.game.queueBattlegroundResurrection(p,a,f.result));
        auto status=f.game.battlegroundResurrectionStatus(p,h);
        assert(status&&!status->queued&&status->remainingMs==27000&&status->positionRevision==p.positionRevision);
        f.frames(121);assert(p.dead&&p.ghost); // No implicit registration/revival.
        const auto scores=*f.game.pvpScores(1);const auto revision=p.positionRevision;
        status=f.game.battlegroundResurrectionStatus(p,h);assert(status&&!status->queued);
        const auto remaining=status->remainingMs;
        assert(f.game.queueBattlegroundResurrection(p,h,f.result));
        assert(f.game.queueBattlegroundResurrection(p,h,f.result));
        assert(f.game.battlegroundResurrectionStatus(p,h)->remainingMs==remaining);
        const unsigned untilWave=remaining/250;
        assert(untilWave&&remaining%250==0);f.frames(untilWave);
        assert(p.dead&&p.ghost&&f.game.battlegroundResurrectionStatus(p,h)->queued);
        f.frames(2);assert(p.dead&&p.ghost); // Exactly500ms still dead.
        f.frames(1);assert(!p.dead&&!p.ghost&&p.health==p.maxHealth&&p.mana==p.maxMana);
        assert(!p.corpseValid&&!p.resurrectGuid&&p.positionRevision==revision+1);
        assert(p.mapId==489&&p.instanceId==f.world&&*f.game.pvpScores(1)==scores);
        assert(!f.game.battlegroundResurrectionStatus(p,h));
        std::cout<<"PASS real death/release, canonical two-side guides, query-only no revival, idempotent explicit queue,30s wave and strict >500ms boundary, no score credit\n";
    }
    {
        Fixture f(489,false,true);prepare(f);release(f);auto& p=f.owners[2];const auto h=guide(f,1);
        auto forged=f.game.npcs();auto clone=forged.back();clone.guid+=100;forged.push_back(clone);
        f.game.setRemoteNpcs(forged);
        assert(!f.game.queueBattlegroundResurrection(p,clone.guid,f.result));
        p.x+=6;assert(!f.game.battlegroundResurrectionStatus(p,h));
        assert(!f.game.queueBattlegroundResurrection(p,h,f.result));p.x-=6;
        assert(f.game.queueBattlegroundResurrection(p,h,f.result));
        p.x+=1000;f.frames(120);assert(!p.dead); // Original queue survives movement.
        std::cout<<"PASS forged same-entry guide and distant registration refused; legitimate registered ghost may move\n";
    }
    for(unsigned reason=0;reason<7;++reason) {
        Fixture f(489,false,true);prepare(f);release(f);auto& p=f.owners[2];const auto h=guide(f,1);
        bool ready=true;f.game.setPvpResurrectionReadyProvider([&](uint64_t){return ready;});
        assert(f.game.queueBattlegroundResurrection(p,h,f.result));
        if(reason==0)++p.positionRevision;
        if(reason==1)p.corpseX+=1;
        if(reason==2)ready=false; // Offline/loading readiness, not saved-record existence.
        if(reason==3){auto npcs=f.game.npcs();for(auto& n:npcs)if(n.guid==h)++n.combatEpoch;f.game.setRemoteNpcs(npcs);}
        if(reason==4){auto npcs=f.game.npcs();std::erase_if(npcs,[&](const auto& n){return n.guid==h;});f.game.setRemoteNpcs(npcs);}
        if(reason==5)assert(f.game.setPvpMatchActive(1,false));
        if(reason==6)p.deadTimer=0;
        f.frames(121);assert(p.dead&&p.ghost&&!p.health);
        ready=true;f.frames(121);assert(p.dead); // Cancellation is permanent, not a deferred old ticket.
    }
    std::cout<<"PASS stale relocation/corpse/new-life, loading/offline, NPC epoch/deletion and finished match cancel tickets permanently\n";
    {
        Fixture f(489,false,true);prepare(f);release(f);auto& p=f.owners[2];const auto h=guide(f,1);
        assert(f.game.queueBattlegroundResurrection(p,h,f.result));f.frames(108); // Pending at30s.
        assert(p.dead);++p.positionRevision;f.frames(3);assert(p.dead);
        assert(f.game.setPvpMatchActive(1,true)); // RepeatedActive must not reset the wave.
        assert(f.game.battlegroundResurrectionStatus(p,h)->remainingMs==29250);
        std::cout<<"PASS pending-stage stale ticket cancellation and repeatedActive no timer restart\n";
    }
    {
        Fixture missing;const auto before=missing.game.npcs().size();
        assert(!missing.game.prepareBattlegroundSpiritGuides(1,missing.result)&&missing.game.npcs().size()==before);
        Fixture arena(559,true,true);assert(!arena.game.prepareBattlegroundSpiritGuides(1,arena.result));
        Fixture other(529,false,true);assert(!other.game.prepareBattlegroundSpiritGuides(1,other.result));
        Fixture f(489,false,true);assert(!f.game.setBattlegroundResurrectionInterval(0));
        assert(!f.game.setBattlegroundResurrectionInterval(3601));
        assert(!f.game.setBattlegroundResurrectionInterval(10)); // Active match owns its interval.
        assert(f.game.setPvpMatchActive(1,false));assert(f.game.setBattlegroundResurrectionInterval(10));
        prepare(f);assert(f.game.setPvpMatchActive(1,true));release(f);
        assert(f.game.battlegroundResurrectionStatus(f.owners[2],guide(f,1))->remainingMs==7000);
        std::cout<<"PASS missing actual templates/unsupported world/invalid or live config fail closed; configured interval applies before activation\n";
    }
    {
        Fixture f(489,false,true);prepare(f);const auto h=guide(f,1);release(f);
        assert(f.game.queueBattlegroundResurrection(f.owners[2],h,f.result));
        for(auto* p:f.players){p->mapId=0;p->instanceId=0;}
        assert(f.game.departPvpInstance(1,f.owners[2],f.result));
        assert(f.game.releasePvpInstance(1,f.players,f.result));assert(f.game.npcs().empty());
        assert(!f.game.battlegroundResurrectionStatus(f.owners[2],h));f.frames(121);assert(f.owners[2].dead);
        std::cout<<"PASS departure and world release remove guide actors and queue authority\n";
    }
}
