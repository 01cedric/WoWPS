#include "game/local_arena_pet_resummon_policy.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    const auto none=[](uint32_t){return false;};
    const auto known=[](uint32_t spell){return spell==52150||spell==31687||spell==688;};
    const auto glyph=[](uint32_t aura){return aura==70937;};
    assert(localCanResummonPetFromSource(6,999,true,none,none));
    assert(!localCanResummonPetFromSource(6,52150,false,known,none));
    assert(localCanResummonPetFromSource(6,688,false,known,none));
    assert(localCanResummonPetFromSource(8,999,false,known,glyph));
    assert(!localCanResummonPetFromSource(8,999,false,known,none));
    assert(localCanResummonPetFromSource(8,688,false,known,none));
    assert(localCanResummonPetFromSource(3,0,false,none,none));
    assert(localCanResummonPetFromSource(9,688,false,known,none));
    assert(!localCanResummonPetFromSource(9,999,false,known,none));
    for(unsigned mask=0;mask<64;++mask) {
        const bool out=mask&1,inWorld=mask&2,alive=mask&4,mounted=mask&8,vehicle=mask&16,teleport=mask&32;
        assert(localPetNeedsTemporaryUnsummonFromSource(out,inWorld,alive,mounted,vehicle,teleport)==
               (out||!inWorld||!alive||mounted||vehicle||teleport));
    }
    for(unsigned mask=0;mask<512;++mask) {
        assert(localPetCanAttemptTemporaryResummonFromSource(mask&1,mask&2,mask&4,
            mask&8,mask&16,mask&32,mask&64,mask&128,mask&256)==(mask==49));
    }
    std::cout<<"PASS pinned Pet resummon class/spell/glyph/DK-extra-flag, all64 world-state and512 remembered/spectator/active-pet context combinations; no actor/epoch/save/lifecycle proof\n";
}
