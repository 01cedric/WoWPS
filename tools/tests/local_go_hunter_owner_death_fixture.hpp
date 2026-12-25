// Include inside the runtime friend accessor only after the current release.
// Pinned GameObject::CastSpell uses a living WORLD_TRIGGER and retains the
// in-world owner's GUID/statistics even if that original caster has died.
// Synthetic spells: no original-DBC/class-admission claim.
static void hunterTrapOwnerDeath() {
    for(const uint32_t instance:{0u,7u})for(const uint32_t entry:{2561u,164638u,164839u})
    for(const unsigned deathStage:{0u,1u,2u}) {
        auto content=rewardContent();
        const auto* binding=localHunterTrapObject(entry);assert(binding);
        LocalSpellDefinition spell;spell.id=binding->spell;spell.clientSpell=true;
        spell.triggeredOnly=true;spell.durationMs=4000;
        if(entry==2561){spell.controlProfile=1;spell.mechanic=12;}
        else if(entry==164638){spell.periodicDamage=3;spell.periodicIntervalMs=1000;}
        else {
            spell.damage=3;spell.areaKind=1;spell.areaRadius=5;
            spell.groundAura=1;spell.groundRadius=5;spell.groundAmount=3;
            spell.groundIntervalMs=1000;
        }
        content->spells.push_back(spell);
        LocalGameplay game;game.useContent(content);auto& runtime=*game.impl_;
        auto owner=rewardPlayer(1);owner.mapId=1;owner.instanceId=instance;
        auto target=rewardNpc(10);target.mapId=1;target.instanceId=instance;
        target.health=target.maxHealth=10000;target.x=0;
        auto foreign=target;foreign.guid=11;foreign.instanceId=instance?0:7;
        auto observer=rewardPlayer(2);observer.mapId=1;observer.instanceId=foreign.instanceId;
        // Keep the other instance observed during real tick/region updates.
        std::vector<LocalRealmPlayer*> players{&owner,&observer};game.setRemoteNpcs({target,foreign});
        LocalSpellDefinition placing;placing.id=1499;placing.trapObjectEntry=entry;
        placing.trapSlot=1;placing.durationMs=60000;
        assert(runtime.placeHunterTrap(owner,placing,players));
        const auto guid=runtime.transientObjects.back().guid;
        const auto placed=game.scriptActionCheckpoint();
        const auto die=[&]{owner.dead=true;owner.health=0;};
        runtime.objectsTick(0,players,game);
        if(deathStage==0)die();
        runtime.objectsTick(kLocalHunterTrapStartDelayMs,players,game);
        assert(runtime.transientObject(guid)->lootState==2);
        assert(runtime.transientObject(guid)->lootStateUnit==10);
        if(deathStage==1)die();
        runtime.objectsTick(1,players,game);
        assert(runtime.transientObject(guid)->lootState==3);
        if(deathStage==2)die();
        if(entry==2561) {
            assert(runtime.npc(10)->controls.size()==1);
            assert(runtime.npc(10)->controls.front().casterGuid==owner.guid);
            assert(runtime.npc(11)->controls.empty());
            // A dead player does not personally cast: GO-trigger context
            // must be explicit rather than weakening every helper caller.
            assert(!runtime.castTriggeredControl(owner,*runtime.npc(10),spell,players));
        } else if(entry==164638) {
            assert(runtime.periodicDamage.size()==1);
            assert(runtime.periodicDamage.front().owner==owner.guid);
            const auto health=runtime.npc(10)->health;
            for(unsigned step=0;step<4;++step)game.tick(.25f,players);
            assert(runtime.npc(10)->health<health);
            assert(!runtime.periodicDamage.empty());
            assert(runtime.npc(11)->health==10000);
            assert(!runtime.castTriggeredPeriodicDamage(owner,*runtime.npc(10),spell,players));
        } else {
            assert(runtime.npc(10)->health<10000);
            assert(runtime.playerGrounds.size()==1);
            assert(runtime.playerGrounds.front().owner==owner.guid);
            const auto health=runtime.npc(10)->health;
            runtime.playerGroundsTick(1000,players,game);
            assert(runtime.npc(10)->health<health);
            assert(runtime.playerGrounds.size()==1);
            assert(runtime.npc(11)->health==10000);
        }
        runtime.objectsTick(1,players,game);assert(!runtime.transientObject(guid));
        assert(owner.dead&&owner.health==0); // no fabricated alive owner
        game.restoreScriptActionCheckpoint(placed);
        assert(runtime.transientObject(guid));
        // Death is not removal from the world; an absent owner is removal.
        runtime.objectsTick(0,{},game);assert(!runtime.transientObject(guid));
    }
    std::cout<<"PASS hunter owner death: control/periodic/area casts before/after selection, aura ticks, original attribution, instance isolation\n";
}

// The same lifetime rule applies to an already applied ordinary DoT, not
// only to hunter GO casts. A channel still ends with its caster's death.
static void persistentDamageCasterDeath() {
    for(const uint32_t instance:{0u,7u})for(const bool channel:{false,true}) {
        auto content=rewardContent();
        content->npcs.front().health=10000;
        LocalNpcSpawn spawn;spawn.id=10;spawn.entry=50;spawn.mapId=1;
        content->spawns.push_back(spawn);
        LocalSpellDefinition spell;spell.id=13797;spell.clientSpell=true;
        spell.triggeredOnly=true;spell.durationMs=4000;
        spell.periodicDamage=3;spell.periodicIntervalMs=1000;
        content->spells.push_back(spell);
        LocalGameplay game;game.useContent(content);auto& runtime=*game.impl_;
        auto owner=rewardPlayer(1);owner.mapId=1;owner.instanceId=instance;
        std::vector<LocalRealmPlayer*> players{&owner};
        // Use an authored, streamed actor rather than an injected low GUID:
        // region refreshes must preserve the same target through aura expiry.
        runtime.regions(players);
        const auto targetGuid=NpcPrefix|(uint64_t(instance)<<32)|spawn.id;
        const auto target=[&]() -> LocalRealmNpc& {
            auto* npc=runtime.npc(targetGuid);
            if(!npc)std::cerr<<"Missing DoT target guid="<<targetGuid<<" instance="<<instance
                <<" channel="<<channel<<" now="<<runtime.now<<" ownerMap="<<owner.mapId
                <<" ownerInstance="<<owner.instanceId<<" ownerPosition="<<owner.x<<','<<owner.y<<','<<owner.z
                <<" roster="<<runtime.npcs.size()<<" grid="<<runtime.grid.size()<<std::endl;
            assert(npc);return *npc;
        };
        assert(runtime.castTriggeredPeriodicDamage(owner,target(),spell,players));
        assert(runtime.periodicDamage.size()==1);
        runtime.periodicDamage.front().channel=channel;
        owner.dead=true;owner.health=0;owner.castChanneling=false;owner.castingSpellId=0;
        const auto before=target().health;
        for(unsigned step=0;step<4;++step)game.tick(.25f,players);
        if(channel) {
            assert(runtime.periodicDamage.empty());
            assert(target().health==before);
            assert(target().damageAuras.empty());
        } else {
            assert(runtime.periodicDamage.size()==1);
            assert(target().health<before);
            assert(runtime.periodicDamage.front().owner==owner.guid);
            assert(target().damageAuras.size()==1);
            assert(runtime.periodicDamage.front().remaining==3000);
            // The first second above covers an unreleased corpse. Continue
            // with its valid ghost in the same map/instance, as after returning
            // to the corpse: automatic release at 3s otherwise teleports the
            // synthetic player to a different map and unloads this region.
            // Death persistence is not a cross-map/orphan-caster assertion.
            assert(owner.corpseValid&&owner.corpseMapId==owner.mapId&&
                   owner.corpseInstanceId==owner.instanceId);
            owner.ghost=true;
            for(const uint32_t remaining:{2000u,1000u,0u}) {
                const auto after=target().health;
                for(unsigned step=0;step<4;++step)game.tick(.25f,players);
                assert(owner.mapId==spawn.mapId&&owner.instanceId==instance);
                assert(target().health<after);
                if(remaining) {
                    assert(runtime.periodicDamage.size()==1);
                    assert(runtime.periodicDamage.front().remaining==remaining);
                } else {
                    assert(runtime.periodicDamage.empty());
                    assert(target().damageAuras.empty());
                }
            }
        }
        assert(owner.dead&&owner.health==0);
    }
    std::cout<<"PASS persistent DoT caster death: ticks/auraview retained through expiry, channels removed, world/instance\n";
}
