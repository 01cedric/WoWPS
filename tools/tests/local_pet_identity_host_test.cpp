// Reuse the actual Realm host fixture, including its authored map/content.
// No wire/UI/Original-DBC or hardware acceptance is implied.
#define main existingArenaHostRegressionMain
#include "local_arena_result_host_test.cpp"
#undef main

template<class Actor> uint32_t durableActorPetNumber(const Actor& actor) {
    if constexpr (requires { actor.petNumber; }) return actor.petNumber;
    else return 0; // Keep a missing production field a runtime regression.
}

int main(int argc, char** argv) {
    assert(argc == 2);
    // Actual Save67 codec: authored durable metadata is rebound privately on
    // load. This does NOT prove automatic allocation by the command below.
    {
        Fixture seeded(false, 0, false, std::string(argv[1]) + "/rebind");
        auto content=std::make_shared<LocalWorldContent>(seeded.h.gameplay.content());
        LocalSpellDefinition spell;spell.id=50000;spell.clientSpell=true;
        spell.summonPetEntry=416;spell.summonPetEffectSlot=0;
        spell.summonPetKind=uint8_t(LocalPetKind::Controlled);
        content->spells.push_back(spell);
        std::sort(content->spells.begin(),content->spells.end(),
            [](const auto& a,const auto& b){return a.id<b.id;});
        seeded.h.gameplay.useContent(content);seeded.h.self.classId=9;
        seeded.h.gameplay.setPetBirthAuthority({}); // Authored durable load seed, not automatic allocation proof.
        seeded.h.self.knownSpells.push_back(spell.id);
        assert(seeded.h.gameplay.execute(seeded.h.self,{LocalAction::CastSpell,0,spell.id},
            seeded.h.activePlayers(),seeded.result));
        const auto* actor=seeded.h.gameplay.controlledPet(seeded.h.self.guid);assert(actor);
        LocalStablePetInfo info;info.petNumber=123;info.creatureId=actor->entry;
        info.displayId=actor->displayId;info.level=actor->level;info.name=actor->name;
        info.health=actor->health;info.mana=actor->power;info.type=LocalStablePetType::Summon;
        info.reactState=uint8_t(actor->react);info.createdBySpellId=actor->summonSpellId;
        info.actionBar="7 2 7 1 7 0 193 42 193 43 193 99 1 0 6 2 6 1 6 0";
        info.savedSpells={{42,pet::ActionType::Enabled},{43,pet::ActionType::Disabled}};
        seeded.h.findSaved(seeded.h.self.guid)->petStable.currentPet=info;
        seeded.h.nextStablePetNumber=124;
        assert(seeded.h.saveRealm());
        LocalRealm loaded;loaded.impl_->gameplay.useContent(content);
        assert(loaded.setPetSpellMetadataResolver([](uint32_t id)->std::optional<bool> {
            if(id==42)return true;if(id==43)return false;return std::nullopt;
        }));
        assert(loaded.setClientMaps(seeded.h.gameplay.clientMaps()));
        assert(loaded.impl_->parseSave(seeded.h.directory+"/realm.wprs"));
        const auto* restored=loaded.impl_->gameplay.controlledPet(seeded.h.self.guid);
        assert(restored&&durableActorPetNumber(*restored)==123);
        assert(restored->petActionBar==info.actionBar);
        assert(loaded.impl_->findSaved(seeded.h.self.guid)->petStable.currentPet->savedSpells==info.savedSpells);
        assert(restored->loadedActionBar[3]==pet::packPetAction(pet::ActionType::Enabled,42));
        assert(restored->loadedActionBar[4]==pet::packPetAction(pet::ActionType::Passive,43));
        assert(restored->loadedActionBar[5]==pet::packPetAction(pet::ActionType::Passive,0));
        std::cout<<"PASS actual Save67 private CurrentPet identity rebound to matching owner actor\n";
    }
    Fixture f(false, 0, false, argv[1]);
    auto content = std::make_shared<LocalWorldContent>(f.h.gameplay.content());
    LocalSpellDefinition summon;
    summon.id = 50000; summon.clientSpell = true;
    summon.summonPetEntry = 416;
    summon.summonPetKind = uint8_t(LocalPetKind::Controlled);
    summon.summonPetEffectSlot = 0;
    content->spells.push_back(summon);
    auto timed=summon;timed.id=50001;timed.castTimeMs=1000;
    content->spells.push_back(timed);
    std::sort(content->spells.begin(), content->spells.end(),
        [](const auto& a, const auto& b) { return a.id < b.id; });
    f.h.gameplay.useContent(content);
    f.h.self.classId = 9;
    f.h.self.knownSpells.push_back(summon.id);
    assert(f.h.runCommand(f.h.self, {LocalAction::CastSpell, 0, summon.id}, f.result));
    const auto* actor = f.h.gameplay.controlledPet(f.h.self.guid);
    assert(actor);
    const auto& stable = f.h.findSaved(f.h.self.guid)->petStable;
    if (!stable.currentPet) {
        std::cerr << "Actual Realm summon has no durable CurrentPet/PetNumber binding\n";
        return 1;
    }
    const auto number = stable.currentPet->petNumber;
    assert(number && uint64_t(number) != actor->guid);
    assert(durableActorPetNumber(*actor) == number);
    assert(stable.currentPet->type == LocalStablePetType::Summon);
    assert(stable.currentPet->creatureId == actor->entry);
    assert(f.h.nextStablePetNumber > number);
    auto* second=f.h.socialPlayer(2);assert(second);second->classId=9;
    second->knownSpells.push_back(timed.id);
    assert(f.h.runCommand(*second,{LocalAction::CastSpell,0,timed.id},f.result));
    assert(!f.h.gameplay.controlledPet(second->guid));
    assert(!f.h.findSaved(second->guid)->petStable.currentPet);
    for(unsigned step=0;step<8&&!f.h.gameplay.controlledPet(second->guid);++step)
        f.h.tickAuthoritySimulation(.25f);
    const auto* completed=f.h.gameplay.controlledPet(second->guid);assert(completed);
    const auto& secondInfo=f.h.findSaved(second->guid)->petStable.currentPet;
    assert(secondInfo&&secondInfo->petNumber!=number);
    assert(durableActorPetNumber(*completed)==secondInfo->petNumber);
    std::cout<<"PASS actual timed-cast completion binds distinct authority PetNumber\n";
    assert(f.h.saveRealm());
    LocalRealm loaded;
    loaded.impl_->gameplay.useContent(content);
    assert(loaded.setClientMaps(f.h.gameplay.clientMaps()));
    assert(loaded.impl_->parseSave(f.h.directory + "/realm.wprs"));
    const auto* record = loaded.impl_->findSaved(f.h.self.guid);
    assert(record && record->petStable.currentPet);
    assert(record->petStable.currentPet->petNumber == number);
    const auto* restored = loaded.impl_->gameplay.controlledPet(f.h.self.guid);
    assert(restored && restored->entry == record->petStable.currentPet->creatureId);
    assert(durableActorPetNumber(*restored) == number);
    std::cout << "PASS actual Realm summon allocates durable PetNumber and Save/Load preserves CurrentPet\n";
}
