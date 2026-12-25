#include "local_bg_authority_fixture.hpp"
int main() {
    std::cout.setf(std::ios::unitbuf);
    {
        Fixture f;f.kill(0,2);f.kill(3,1);f.frames(11);
        assert(!f.owners[2].ghost&&!f.owners[1].ghost);
        const auto before=f.owners[2].positionRevision;f.frames(1);
        // 4.1879: since 4.989/4.1673 the three-second boundary only admits the release; in an instanceable map nothing
        // performs it by itself (AC Player::Update), the player's Release Spirit (CMSG_REPOP_REQUEST) does.
        assert(!f.owners[2].ghost&&!f.owners[1].ghost&&f.owners[2].positionRevision==before);
        assert(f.game.execute(f.owners[2],{LocalAction::Respawn},f.players,f.result));
        assert(f.game.execute(f.owners[1],{LocalAction::Respawn},f.players,f.result));
        f.assertGhost(2,772);f.assertGhost(1,771);assert(f.owners[2].positionRevision==before+1);
        const auto scores=*f.game.pvpScores(1);assert(scores[1].deaths==1&&scores[2].deaths==1);
        assert(scores[0].killingBlows==1&&scores[3].killingBlows==1);
        auto& p=f.owners[2];p.x=p.corpseX;p.y=p.corpseY;p.z=p.corpseZ;
        assert(localCanReclaimCorpse(p));
        assert(!f.game.execute(p,{LocalAction::ReclaimCorpse},f.players,f.result));
        assert(!f.game.execute(p,{LocalAction::Respawn},f.players,f.result));
        f.frames(140);assert(p.dead&&p.ghost&&p.instanceId==f.world&&*f.game.pvpScores(1)==scores);
        assert(f.game.setPvpMatchActive(1,false));f.frames(16);
        assert(p.dead&&p.instanceId==f.world&&*f.game.pvpScores(1)==scores);
        std::cout<<"PASS actual two-team BG deaths, three-second boundary, assigned-side pinned WSG graves, corpse/world/facing preservation, no implicit revival or reclaim bypass\n";
    }
    {
        Fixture f;assert(f.game.setPvpMatchActive(1,false));
        for(size_t index:{1u,2u}) {
            auto& p=f.owners[index];p.dead=true;p.health=0;p.deadTimer=3;
            assert(f.game.execute(p,{LocalAction::Respawn},f.players,f.result));
            f.assertGhost(index,index==1?769:770);
        }
        std::cout<<"PASS non-active WSG ghost release uses flag-room graves within its reserved world\n";
    }
    {
        Fixture f;assert(f.game.setGraveyards({},f.result));
        auto& p=f.owners[2];p.dead=true;p.health=0;p.deadTimer=3;const auto revision=p.positionRevision;
        assert(!f.game.execute(p,{LocalAction::Respawn},f.players,f.result));
        assert(!p.ghost&&!p.corpseValid&&p.instanceId==f.world&&p.positionRevision==revision&&p.x==1);
        assert(f.game.setGraveyards(buildPinnedLocalGraveyards(),f.result));
        auto foreign=p;foreign.guid=100;
        assert(!f.game.execute(foreign,{LocalAction::Respawn},{&foreign},f.result));
        assert(foreign.instanceId==f.world&&!foreign.ghost);
        LocalRealmCommand injected{LocalAction::Respawn};injected.id=772;
        assert(!f.game.execute(p,injected,f.players,f.result)&&!p.ghost);
        assert(f.game.execute(p,{LocalAction::Respawn},f.players,f.result));f.assertGhost(2,772);
        std::cout<<"PASS missing grave, foreign lease and injected grave fail closed; actual configured grave permits retry\n";
    }
    {
        Fixture f(529);auto& p=f.owners[2];p.dead=true;p.health=0;p.deadTimer=3;
        const auto revision=p.positionRevision;
        assert(!f.game.execute(p,{LocalAction::Respawn},f.players,f.result));
        assert(p.mapId==529&&p.instanceId==f.world&&!p.ghost&&p.positionRevision==revision);
        std::cout<<"PASS unsupported controlled BG grave policy never falls back to World/home/start\n";
    }
    {
        Fixture f(559,true);f.kill(0,2);f.frames(140);
        auto& p=f.owners[2];assert(p.dead&&!p.ghost&&p.corpseValid&&p.instanceId==f.world);
        assert(!f.game.execute(p,{LocalAction::Respawn},f.players,f.result));
        p.ghost=true;p.x=p.corpseX;p.y=p.corpseY;p.z=p.corpseZ;
        assert(!f.game.execute(p,{LocalAction::ReclaimCorpse},f.players,f.result));
        assert(p.dead&&p.instanceId==f.world);
        std::cout<<"PASS actual Arena death protected from BG release and corpse-reclaim injection\n";
    }
}
