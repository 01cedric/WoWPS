#include "local_group_rewards_fixture.hpp"
#include "local_wsg_objectives_fixture.hpp"
#include "game/local_wsg_objectives.hpp"
#include <iostream>
namespace {
struct CapacityFixture {
    LocalGameplay game;LocalRealmPlayer owner=rewardPlayer(1);std::string result;
    CapacityFixture() {
        auto c=rewardContent();addAuthoredWsgObjectives(*c);
        // Synthetic instant portal spell; actual pinned SPELLCASTER object entry.
        // Tests software capacity, not original Spell.dbc/MPQ/PS4 acceptance.
        LocalSpellDefinition portal;portal.id=2;portal.name="Authored capacity portal";
        portal.portalObjectEntry=176296;portal.portalEffectSpell=17334;
        portal.durationMs=60000;portal.resourceType=255;portal.range=100;
        c->spells.push_back(portal);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);owner.knownSpells.push_back(2);owner.classId=8;owner.level=80;
        assert(game.setClientMaps({{0,0,0,0,"World"},{489,3,20,0,"WSG"}},result));
        assert(game.setAreaTriggers(authoredWsgCaptureVolumes(),result));
    }
    bool portal() {
        owner.globalCooldownMs=0;owner.cooldowns.clear();owner.categoryCooldowns.clear();
        return game.execute(owner,{LocalAction::CastSpell,owner.guid,2},{&owner},result);
    }
    bool prepare(uint64_t match,uint64_t member) {
        uint32_t world=0;
        assert(game.reservePvpInstance(match,489,false,{{member,0}},world,result));
        return game.prepareBattlegroundObjectives(match,result);
    }
};
}
int main() {
    std::cout.setf(std::ios::unitbuf);
    for(unsigned worlds:{1u,2u}) {
        CapacityFixture f;
        for(unsigned i=0;i<worlds;++i)assert(f.prepare(i+1,10+i));
        const unsigned portals=256-18*worlds;
        for(unsigned i=0;i<portals;++i)assert(f.portal());
        assert(f.game.transientObjects().size()==256-6*worlds); // Six buff traps per match are reserved but hidden before activation.
        const auto revision=f.game.transientObjectsRevision();
        assert(!f.portal()&&f.game.transientObjects().size()==256-6*worlds);
        assert(f.game.transientObjectsRevision()==revision);
        // Reserved slots survive carrier/waiting visibility changes; unrelated
        // portal admission must never consume a future respawn slot.
        for(unsigned i=0;i<worlds;++i)assert(f.game.finishBattlegroundObjectives(i+1,2));
        assert(!f.portal()); // Reservation is retained until world release.
        for(unsigned i=0;i<worlds;++i)assert(f.game.releasePvpInstance(i+1,{&f.owner},f.result));
        for(unsigned i=0;i<18*worlds;++i)assert(f.portal());
        assert(f.game.transientObjects().size()==256&&!f.portal());
    }
    {
        CapacityFixture f;for(unsigned i=0;i<245;++i)assert(f.portal());
        const auto revision=f.game.transientObjectsRevision();
        assert(!f.prepare(1,10)&&!f.game.battlegroundObjectives(1));
        assert(f.game.transientObjects().size()==245&&f.game.transientObjectsRevision()==revision);
        assert(f.portal()&&f.portal()&&f.game.transientObjects().size()==247);
    }
    std::cout<<"PASS actual portal producer respects 18 WSG flag/gate/buff reservations across two worlds, finish/release, and failed preparation at245 objects; synthetic spell metadata\n";
}
