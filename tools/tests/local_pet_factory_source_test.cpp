#include "local_group_rewards_fixture.hpp"
#include "game/local_pet.hpp"
#include "game/local_pet_catalog.hpp"
#include <iostream>

// Source: AzerothCore 4e80596cdaa21fa31830522f6f2d7ed8750bfffd,
// Player::SummonPet and Spell::EffectSummonPet. Effect 56 creates SUMMON_PET;
// creature type BEAST is not proof that the actor is a HUNTER_PET.
// Authored spell admission tests the actual LocalGameplay factory, not DBC
// provenance, persistence, Hunter taming or PS4 hardware behaviour.
int main() {
    using namespace wowee::game;
    for (uint8_t ownerClass : {8, 9, 7, 6}) {
      for (uint32_t entry : {3450u, 3939u, 416u, 510u}) {
        auto content = rewardContent();
        LocalSpellDefinition spell;
        spell.id = 2; spell.name = "Factory source regression";
        spell.clientSpell = true; spell.summonPetEntry = entry;
        spell.summonPetKind = uint8_t(LocalPetKind::Controlled);
        spell.summonPetEffectSlot = 0;
        content->spells.push_back(spell);
        auto owner = rewardPlayer(1);
        owner.classId = ownerClass; owner.level = 20; owner.knownSpells = {1, 2};
        LocalGameplay gameplay; gameplay.useContent(content);
        std::string result;
        assert(gameplay.execute(owner, {LocalAction::CastSpell, 0, 2}, {&owner}, result));
        assert(gameplay.pets().size() == 1);
        const auto& pet = gameplay.pets().front();
        const auto* row = localPetLevelStats(entry, owner.level);
        assert(row);
        if (pet.resourceType != 0) {
            std::cerr << "SUMMON_PET owner class=" << unsigned(ownerClass)
                      << " entry=" << entry << " wrongly uses power type "
                      << unsigned(pet.resourceType) << " instead of mana\n";
            return 1;
        }
        // A zero-mana row is not an invented one-point pool. Complete owner
        // stat/aura scaling is still a separate, unproven requirement.
        if (!row->mana()) assert(!pet.maxPower);
        assert(pet.power == pet.maxPower);
        const auto guid = pet.guid, epoch = pet.summonEpoch;
        const auto checkpoint=gameplay.petRuntimeCheckpoint();
        LocalGameplay foreign;
        assert(!foreign.restorePetRuntimeCheckpoint(checkpoint));
        assert(!pet.petNumber);
        assert(!gameplay.bindControlledPetNumber(owner.guid, guid + 1, 123));
        assert(!gameplay.bindControlledPetNumber(owner.guid + 1, guid, 123));
        assert(!gameplay.bindControlledPetNumber(owner.guid, guid, 0));
        assert(!gameplay.controlledPet(owner.guid)->petNumber);
        assert(gameplay.bindControlledPetNumber(owner.guid, guid, 123));
        assert(gameplay.bindControlledPetNumber(owner.guid, guid, 123));
        assert(!gameplay.bindControlledPetNumber(owner.guid, guid, 124));
        assert(gameplay.controlledPet(owner.guid)->petNumber == 123);
        auto injured = gameplay.pets(); injured.front().health = 1;
        injured.front().power = 0; gameplay.setRemotePets(injured);
        owner.globalCooldownMs = 0; owner.cooldowns.clear();
        assert(gameplay.execute(owner, {LocalAction::CastSpell, 0, 2}, {&owner}, result));
        assert(gameplay.pets().front().guid == guid);
        assert(gameplay.pets().front().summonEpoch == epoch);
        assert(gameplay.pets().front().petNumber == 123);
        assert(gameplay.pets().front().power == gameplay.pets().front().maxPower);
        assert(gameplay.restorePetRuntimeCheckpoint(checkpoint));
        assert(gameplay.pets().front().guid == guid);
        assert(gameplay.pets().front().summonEpoch == epoch);
        assert(!gameplay.pets().front().petNumber);
        assert(gameplay.bindControlledPetNumber(owner.guid, guid, 124));
        std::cout << "PASS actual SUMMON_PET factory and same-actor refresh class="
                  << unsigned(ownerClass) << " entry=" << entry << '\n';
      }
    }
}
