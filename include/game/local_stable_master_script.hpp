#pragma once
// P15 npc_stable_master (World/npcs_special.cpp), the ScriptName of these creature_template entries (a SmartAI with
// sGossipSelect): after the SmartAI's own GOSSIP_SELECT rows, an option of menu 9820 ("I've lost ...", reached through
// "I'm looking for a lost companion." of menus 9821 / 9864 / 11971; its conditions show an option only to a character who
// earned the companion's quest, lacks its item and has not learned it) makes the character cast the companion's Teach
// spell at itself - SPELL_EFFECT_LEARN_SPELL of the companion's summon spell - and closes the page. Options 0-6:
// Miniwing (54573 -> 39181), Jubling (54611 -> 23811), Sprite Darter (54619 -> 15067), Worg Pup (54631 -> 15999),
// Smolderweb (54634 -> 16450), Prairie Chicken (54677 -> 10686), Wolpertinger (54688 -> 39709).
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace wowee::game {
inline constexpr uint32_t kLocalStableMasterLostMenu = 9820;
inline constexpr uint32_t kLocalStableMasterCompanions[7] = {39181u,23811u,15067u,15999u,16450u,10686u,39709u};
inline constexpr uint32_t kLocalStableMasterScriptEntries[] = {
    6749u,9896u,9976u,9977u,9978u,9979u,9980u,9981u,9982u,9983u,9984u,9985u,9986u,9987u,9988u,9989u,10045u,10046u,10047u,
    10048u,10049u,10050u,10051u,10052u,10053u,10054u,10055u,10056u,10057u,10058u,10059u,10060u,10061u,10062u,10063u,10085u,
    11069u,11104u,11105u,11117u,11119u,13616u,15131u,16094u,16185u,16586u,16656u,16764u,16824u,17485u,17666u,17896u,18244u,
    18250u,18984u,19018u,19325u,19368u,19476u,21336u,21517u,21518u,22468u,22469u,23392u,24066u,24067u,24154u,24350u,24905u,
    24974u,25037u,25519u,26597u,26721u,27010u,27056u,27065u,27068u,27150u,27183u,27194u,27385u,27948u,28057u,28690u,28790u,
    29250u,29251u,29658u,29740u,29906u,29948u,29959u,29967u,30008u,30039u,30155u,30304u,33854u,35290u,35291u,35344u};
inline bool localStableMasterScript(uint32_t entry) {
    return std::binary_search(std::begin(kLocalStableMasterScriptEntries), std::end(kLocalStableMasterScriptEntries), entry);
}
}
