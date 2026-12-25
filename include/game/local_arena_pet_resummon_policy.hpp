#pragma once
#include <cstdint>

namespace wowee::game {
// Player::CanResummonPet, AC 4e80596cdaa21fa31830522f6f2d7ed8750bfffd.
// DK visibility is PLAYER_EXTRA_SHOW_DK_PET, not an inferred talent/class flag.
template<class HasSpell,class HasAura>
inline bool localCanResummonPetFromSource(uint8_t classId,uint32_t lastPetSpell,
    bool canSeeDkPet,HasSpell hasSpell,HasAura hasAura) {
    if(classId==6) {
        if(canSeeDkPet)return true;
        if(lastPetSpell==52150)return false;
    }
    if(classId==8&&hasSpell(31687)&&hasAura(70937))return true;
    if(classId==3)return true;
    return hasSpell(lastPetSpell);
}
// Player::IsPetNeedBeTemporaryUnsummoned. The authoritative session/world
// must supply these facts; a guest packet is not permission to resummon.
inline bool localPetNeedsTemporaryUnsummonFromSource(bool loggingOut,bool inWorld,
    bool alive,bool mounted,bool inVehicle,bool teleporting) {
    return loggingOut||!inWorld||!alive||mounted||inVehicle||teleporting;
}
inline bool localPetCanAttemptTemporaryResummonFromSource(bool hasRememberedPet,
    bool spectator,bool hasActivePet,bool loggingOut,bool inWorld,bool alive,
    bool mounted,bool inVehicle,bool teleporting) {
    return hasRememberedPet&&!spectator&&!hasActivePet&&
        !localPetNeedsTemporaryUnsummonFromSource(loggingOut,inWorld,alive,mounted,inVehicle,teleporting);
}
}
