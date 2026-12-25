// 4.1895 Blizzard_CombatLog's stored log (CombatLogQuickButtonFrame's refilter) over
// game::CombatLogStore: filters by event list, by flag mask (CombatLog_Object_IsA) and by GUID,
// cursor walks, retention and the COMBATLOG_OBJECT_* unit flags.
#include "game/combat_log_store.hpp"
#include "synthetic_dbc.hpp"

using testdbc::check;
using wowee::game::CombatLogStore;

int main() {
    using S = CombatLogStore;
    const uint32_t me = S::unitFlags(true, false, false, false, false, true);
    const uint32_t pet = S::unitFlags(false, true, false, false, false, false);
    const uint32_t mob = S::unitFlags(false, false, false, false, true, false);
    const uint32_t mate = S::unitFlags(false, false, true, false, false, true);
    check(me == (S::kMine | S::kFriendly | S::kControlPlayer | S::kTypePlayer), "the player: mine, friendly, player-controlled player (0x511)");
    check(pet == (S::kMine | S::kFriendly | S::kControlPlayer | S::kTypePet), "the pet: mine, player-controlled pet (0x1111)");
    check(mob == (S::kOutsider | S::kHostile | S::kControlNpc | S::kTypeNpc), "a hostile creature (0xA48)");
    check(mate == (S::kParty | S::kFriendly | S::kControlPlayer | S::kTypePlayer), "a party member");
    // COMBATLOG_FILTER_MINE = AFFILIATION_MINE | REACTION_FRIENDLY | CONTROL_PLAYER | TYPE_PLAYER | TYPE_OBJECT
    const uint32_t filterMine = 0x1 | 0x10 | 0x100 | 0x400 | 0x4000;
    // COMBATLOG_FILTER_MY_PET = AFFILIATION_MINE | REACTION_FRIENDLY | CONTROL_PLAYER | TYPE_GUARDIAN | TYPE_PET
    const uint32_t filterMyPet = 0x1 | 0x10 | 0x100 | 0x2000 | 0x1000;
    check(S::objectIsA(me, filterMine) && !S::objectIsA(mob, filterMine), "the Mine filter takes the player, not a creature");
    check(S::objectIsA(pet, filterMyPet) && !S::objectIsA(me, filterMyPet), "the My Pet filter takes the pet only");
    check(S::objectIsA(mob, 0), "an empty mask takes everything");

    S log;
    auto add = [&](double t, const char* ev, const char* src, uint32_t sf, const char* dst, uint32_t df) {
        S::Entry e; e.time = t; e.event = ev; e.sourceGuid = src; e.sourceName = "s"; e.sourceFlags = sf;
        e.destGuid = dst; e.destName = "d"; e.destFlags = df; e.params = {"133", "Fireball", "500"};
        log.add(e);
    };
    const char* ME = "0x0000000000000001";
    const char* MOB = "0xF130000000000099";
    add(100, "SPELL_DAMAGE", ME, me, MOB, mob);
    add(101, "SWING_DAMAGE", MOB, mob, ME, me);
    add(102, "SPELL_HEAL", ME, me, ME, me);
    add(103, "SPELL_DAMAGE", MOB, mob, ME, me);
    check(log.numEntries(false) == 4, "no filter: every entry shows");
    const auto args = log.current() ? log.current()->args() : std::vector<std::string>{};
    check(args.empty(), "no cursor until one is set");
    check(log.setCurrent(1, false) && log.current()->event == "SPELL_DAMAGE", "entry 1 is the oldest");
    const auto a = log.current()->args();
    check(a.size() == 11 && a[1] == "SPELL_DAMAGE" && a[2] == ME && a[4] == std::to_string(me) && a[9] == "Fireball",
          "the entry carries COMBAT_LOG_EVENT_UNFILTERED's argument list");

    log.addFilter("SPELL_DAMAGE, SPELL_HEAL", std::to_string(filterMine), "");
    check(log.numEntries(false) == 2 && log.numEntries(true) == 4, "events and a source mask filter; ignoreFilter counts all");
    check(log.setCurrent(1, false) && log.current()->time == 100, "first shown");
    check(log.advance(1, false) && log.current()->time == 102, "advancing skips the filtered-out entries");
    check(!log.advance(1, false) && !log.current(), "past the end: nil");
    check(log.setCurrent(0, false) && log.current()->time == 102, "index 0 is the newest shown");
    check(log.setCurrent(-1, false) && log.current()->time == 100, "negative counts back from the newest");
    log.addFilter("", MOB, "");
    check(log.numEntries(false) == 4, "a second filter (by GUID) widens: an entry passes either");
    log.resetFilter();
    log.addFilter("SWING_DAMAGE", "", ME);
    check(log.numEntries(false) == 1, "a dest GUID filter");
    log.resetFilter();
    check(log.numEntries(false) == 4, "reset: everything again");
    {   // 4.1916 add answers whether the new entry passes the filters set now (COMBAT_LOG_EVENT after _UNFILTERED).
        S fresh;
        S::Entry e; e.time = 1; e.event = "SPELL_HEAL"; e.sourceGuid = ME; e.sourceFlags = me; e.destGuid = MOB; e.destFlags = mob;
        check(fresh.add(e), "no filter: every entry is shown");
        fresh.addFilter("SPELL_DAMAGE", "", "");
        check(!fresh.add(e), "an event the filter leaves out is stored but not shown");
        e.event = "SPELL_DAMAGE";
        check(fresh.add(e) && fresh.numEntries(true) == 3 && fresh.numEntries(false) == 1, "one that passes is shown");
    }

    log.setRetention(2.5);
    log.expire(103.0);
    check(log.numEntries(true) == 3, "retention drops what is older than the retention time");
    log.clear();
    check(log.numEntries(true) == 0 && !log.current(), "CombatLogClearEntries empties the log");
    for (int i = 0; i < 2100; ++i) add(200 + i, "SWING_DAMAGE", ME, me, MOB, mob);
    check(log.numEntries(true) == S::kMaxEntries, "the log is bounded");
    return testdbc::finish();
}
