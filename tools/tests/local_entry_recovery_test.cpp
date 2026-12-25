// World entry recovery: a selected character always gets into the world.
//
// The defect: entering the world with a character saved by an older build was refused before the world loaded.
//   - startAuthority ran LocalGameplay::validatePlayer over EVERY saved character and failed the whole start with
//     "Saved character <name> is incompatible with world content: <reason>. Original save preserved." as soon as one
//     of them held an item, spell, quest or recipe the installed content no longer has, and with "Saved character
//     references a missing instance binding; save preserved" when its instance was gone.
//   - parseSave refused the whole realm ("Local realm save is damaged; original files were preserved") when an
//     auction or a game object row named something the content had retired - the character screen still listed the
//     characters (its scan reads without content), Enter World then failed.
//   - the client refused entry with "The world could not load at your character's position" when no terrain or
//     walkable floor stood under the saved position, and with "World or character data is missing" when the saved
//     map tile could not be read.
// Each group below first shows the refusal (the strict validator still says no) and then that the start succeeds
// with the relocation / migration AzerothCore's Player::LoadFromDB would do.
#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include <filesystem>
#include <iostream>
using namespace wowee::game;
namespace fs = std::filesystem;

namespace {
unsigned gFailures = 0;
void expect(bool ok, const std::string& what) {
    if (ok) return;
    ++gFailures;
    std::cerr << "FAIL " << what << "\n";
}

std::shared_ptr<LocalWorldContent> content() {
    auto c = rewardContent();
    c->sourcePath = "entry-recovery-fixture"; // a started realm must not look for world.json
    c->start.mapId = 0; c->start.x = 100; c->start.y = 100; c->start.z = 10;
    LocalItemDefinition extra; extra.id = 555; extra.name = "Retired later"; extra.stack = 5; c->items.push_back(extra);
    return c;
}
std::shared_ptr<LocalWorldContent> updatedContent() { // the next build: item 555 and quest 1 retired, spell 1 kept
    auto c = content();
    std::erase_if(c->items, [](const auto& i) { return i.id == 555; });
    c->quests.clear();
    return c;
}
LocalGraveyardSite grave(uint32_t id, uint32_t map, float x, float y, float z) {
    LocalGraveyardSite s; s.id = id; s.mapId = map; s.x = x; s.y = y; s.z = z; return s;
}

// A height field: terrain at 0 everywhere, except a hill rising to 200 yd around (500, 500) - the spot a character
// saved by an older build stands 150 yd under (no floor in reach), and a ledge at 20 around (700, 700).
LocalGroundSample heightField(uint32_t, float x, float y, float, float) {
    LocalGroundSample s;
    if (std::fabs(x - 500) < 50 && std::fabs(y - 500) < 50) s.grid = 200.f;
    else if (std::fabs(x - 700) < 50 && std::fabs(y - 700) < 50) s.grid = 20.f;
    else if (std::fabs(x) < 5000 && std::fabs(y) < 5000) s.grid = 0.f;
    return s;
}

void probe() {
    using Kind = LocalEntryFloor::Kind;
    expect(localProbeEntryFloor({}, 0, 1, 1, 1).kind == Kind::Unknown, "no sampler: unknown, nothing is moved");
    expect(localProbeEntryFloor(heightField, 0, 9000, 9000, 1).kind == Kind::Unknown, "outside the data: unknown");
    expect(localProbeEntryFloor(heightField, 0, 10, 10, 0.5f).kind == Kind::Supported, "standing on terrain: supported");
    expect(localProbeEntryFloor(heightField, 0, 10, 10, 120).kind == Kind::Supported, "high over terrain: falls, supported");
    const auto lifted = localProbeEntryFloor(heightField, 0, 700, 700, 5);
    expect(lifted.kind == Kind::Lifted && lifted.z == 20.f, "15 yd under the ledge: lifted onto it");
    expect(localProbeEntryFloor(heightField, 0, 500, 500, 50).kind == Kind::Unsupported, "150 yd under the hill: unsupported");
    expect(localProbeEntryFloor(heightField, 0, NAN, 0, 0).kind == Kind::Unsupported, "a non-finite position is unsupported");
    expect(localProbeEntryFloor(heightField, 0, 20000, 0, 0).kind == Kind::Unsupported, "off the map is unsupported");
    expect(localProbeEntryFloor(heightField, 0, 0, 0, -2500).kind == Kind::Unsupported, "below the world floor is unsupported");
    // A WMO floor (static tree) under the feet wins over terrain above (a cellar under a hill).
    const auto cellar = localProbeEntryFloor([](uint32_t, float, float, float z, float) {
        LocalGroundSample s; s.grid = 200.f; if (z > -10) s.vmap = -10.f; return s; }, 0, 500, 500, -9);
    expect(cellar.kind == Kind::Supported && cellar.z == -10.f, "a model floor under the feet is supported");
    std::cout << "PASS floor probe: unknown without data, supported on / over a floor, lifted onto a floor just above, "
                 "unsupported deep under terrain or at an impossible position\n";
}

void repairContentRows() {
    LocalGameplay game; game.useContent(updatedContent());
    auto p = rewardPlayer(7);
    p.inventory = {{117, 3}, {555, 2}, {117, 30}}; p.equipment[0] = 0;
    p.knownSpells = {1, 424242}; p.knownRecipes = {99};
    std::string error;
    expect(!game.validatePlayer(p, error) && error.find("is incompatible with world content") != std::string::npos,
           "reproduction: the strict validator refuses the old character: " + error);
    const auto repair = game.repairPlayer(p);
    expect(game.validatePlayer(p, error), "after repairPlayer the character validates: " + error);
    expect(!repair.fixes.empty() && repair.relocatedTo.empty() && !repair.rebuilt, "content rows fixed, no relocation, no rebuild");
    expect(p.inventory.size() == 2 && p.inventory[0].itemId == 117 && p.inventory[1].count == 20, "retired item dropped, stack cut to 20");
    expect(p.knownSpells == std::vector<uint32_t>{1}, "unknown spell dropped, known one kept");
    expect(p.quests.empty() && p.knownRecipes.empty(), "retired quest and unknown recipe left the log");
    expect(p.level == rewardPlayer(7).level && p.guid == 7, "identity and level kept");
    std::cout << "PASS content migration: " << repair.fixes.size() << " outdated rows corrected, the character validates\n";
}

void relocation() {
    LocalGameplay game; game.useContent(content());
    std::string error;
    expect(game.setGraveyards({grave(1, 0, 40, 40, 5), grave(2, 0, 3000, 3000, 5), grave(3, 1, 1, 1, 1)}, error), "graveyards: " + error);
    // A character inside an instance the save no longer has.
    auto p = rewardPlayer(8); p.mapId = 0; p.instanceId = 77; p.x = 30; p.y = 30; p.z = 1;
    expect(!game.validatePlayer(p, error) && error.find("missing instance binding") != std::string::npos,
           "reproduction: missing instance refused: " + error);
    auto r = game.repairPlayer(p);
    expect(game.validatePlayer(p, error), "relocated character validates: " + error);
    expect(r.relocatedTo == "graveyard" && p.instanceId == 0 && p.x == 40 && p.y == 40, "nearest graveyard of the map, not the far one");
    // The same with an entrance recorded by the portal: back out of the door (AreaTriggerTeleport).
    p = rewardPlayer(8); p.mapId = 33; p.instanceId = 77; p.hasInstanceReturn = true; p.returnMapId = 0; p.returnX = 11;
    p.returnY = 12; p.returnZ = 13;
    r = game.repairPlayer(p);
    expect(r.relocatedTo == "instance entrance" && p.mapId == 0 && p.x == 11 && !p.hasInstanceReturn && game.validatePlayer(p, error),
           "instance gone: the entrance");
    // No graveyard on the map: the hearthstone; no home either: the race/class start.
    p = rewardPlayer(8); p.mapId = 530; p.instanceId = 77; p.hasHome = true; p.homeMapId = 1; p.homeX = 5; p.homeY = 6; p.homeZ = 7;
    r = game.repairPlayer(p);
    expect(r.relocatedTo == "home" && p.mapId == 1 && p.x == 5, "no graveyard there: home");
    p = rewardPlayer(8); p.mapId = 530; p.x = NAN;
    r = game.repairPlayer(p);
    expect(r.relocatedTo == "start" && p.mapId == 0 && p.x == 100 && game.validatePlayer(p, error), "impossible spot, no home: start");
    // An unknown transport is dropped, the map position kept (Player::LoadFromDB "transport not found").
    p = rewardPlayer(8); p.transportEntry = 4242; p.transportOffsetX = 3; p.x = 1; p.y = 2;
    r = game.repairPlayer(p);
    expect(!p.transportEntry && !p.transportOffsetX && p.x == 1 && p.y == 2 && r.relocatedTo.empty(), "unknown transport dropped");
    // A filter (the client cannot load the place) skips to the next one.
    p = rewardPlayer(8); p.x = 30; p.y = 30;
    const auto to = game.relocatePlayerToSafety(p, [](uint32_t, float x, float, float) { return x != 40; });
    expect(to == "start" && p.x == 100, "unloadable graveyard skipped");
    std::cout << "PASS relocation: graveyard, instance entrance, home and start in Player::RelocateToHomebind's order; "
                 "unknown transport dropped\n";
}

LocalRealm::Impl::SavedPlayer* own(LocalRealm& realm) { return realm.impl_->findIdentity(realm.impl_->identity); }

void realmStart() {
    const auto dir = fs::temp_directory_path() / ("entry-recovery-" + std::to_string(::getpid()));
    std::error_code ec; fs::remove_all(dir, ec); fs::create_directories(dir);
    {   // An older build: the character holds item 555 and quest 1 and stands under the hill.
        LocalRealm first; first.impl_->gameplay.useContent(content());
        expect(first.startSinglePlayer(dir.string(), "Oldhero"), "first start: " + first.error());
        auto& self = first.impl_->self;
        self.inventory = {{555, 2}, {117, 1}}; self.quests = {{1, LocalQuestStatus::Active, {0}}};
        self.mapId = 0; self.x = 500; self.y = 500; self.z = 50;
        first.stop();
    }
    {   // Reproduction: at 87677e04 the start failed with the validator's refusal for this save.
        LocalGameplay strict; strict.useContent(updatedContent());
        const auto chars = LocalRealm::savedCharacters(dir.string());
        std::string error;
        expect(chars.size() == 1 && !strict.validatePlayer(chars[0].player, error), "reproduction: the saved character is refused: " + error);
    }
    LocalRealm next; next.impl_->gameplay.useContent(updatedContent());
    std::string error;
    expect(next.impl_->gameplay.setGraveyards({grave(1, 0, 40, 40, 5)}, error), error);
    next.setEntryFloorSampler(heightField);
    expect(next.startSinglePlayer(dir.string(), "Oldhero"), "the old character now enters: " + next.error());
    const auto* p = next.localPlayer();
    expect(p && p->inventory.size() == 1 && p->inventory[0].itemId == 117 && p->quests.empty(), "content rows migrated");
    expect(p && p->x == 40 && p->y == 40 && p->mapId == 0, "no floor under the saved spot: moved to the graveyard");
    const auto notice = next.takeEntryNotice();
    expect(notice.find("updated for this version") != std::string::npos && notice.find("Position corrected") != std::string::npos &&
           notice.find("graveyard") != std::string::npos, "the status line says what was corrected: " + notice);
    bool backup = false;
    for (const auto& e : fs::directory_iterator(dir)) backup = backup || e.path().filename().string().rfind("realm.wprs.recovery-", 0) == 0;
    expect(backup, "the save before the recovery is kept");
    next.stop();
    {   // Persisted: the next start has nothing left to correct.
        LocalRealm again; again.impl_->gameplay.useContent(updatedContent());
        again.setEntryFloorSampler(heightField);
        expect(again.startSinglePlayer(dir.string(), "Oldhero"), "second start: " + again.error());
        expect(again.localPlayer() && again.localPlayer()->x == 40 && again.takeEntryNotice().empty(), "corrected position persisted");
        // The client could not load that place either (map data missing): the authority relocates again, never refuses.
        expect(again.recoverLocalPosition([](uint32_t, float x, float, float) { return x != 40; }, "test"), "client-side relocation");
        expect(again.localPlayer()->x == 100 && again.takeEntryNotice().find("starting area") != std::string::npos, "to the start");
        again.stop();
        expect(LocalRealm::savedCharacters(dir.string()).at(0).player.x == 100, "client-side relocation saved");
    }
    {   // Lifted: a character 15 yd under a ledge stands on it.
        LocalRealm l; l.impl_->gameplay.useContent(updatedContent());
        expect(l.startSinglePlayer(dir.string(), "Oldhero"), l.error());
        l.impl_->self.x = 700; l.impl_->self.y = 700; l.impl_->self.z = 5; l.stop();
        LocalRealm m; m.impl_->gameplay.useContent(updatedContent()); m.setEntryFloorSampler(heightField);
        expect(m.startSinglePlayer(dir.string(), "Oldhero") && m.localPlayer()->x == 700 && std::fabs(m.localPlayer()->z - 20.05f) < 0.01f,
               "sunk character lifted onto the floor above");
        m.stop();
    }
    fs::remove_all(dir, ec);
    std::cout << "PASS realm start: an old character with retired content under the terrain enters at the graveyard, "
                 "the correction is saved, announced and backed up; a client-side failure relocates instead of refusing\n";
}

void salvage() {
    const auto dir = fs::temp_directory_path() / ("entry-salvage-" + std::to_string(::getpid()));
    std::error_code ec; fs::remove_all(dir, ec); fs::create_directories(dir);
    {
        LocalRealm first; first.impl_->gameplay.useContent(content());
        expect(first.startSinglePlayer(dir.string(), "Trader"), first.error());
        LocalAuction a; a.id = 1; a.itemId = 555; a.count = 1; a.bid = 10; a.buyout = 20; a.seller = first.impl_->self.guid;
        a.sellerName = "Trader"; a.remainingSeconds = 100; a.houseId = kLocalAuctionHouseNeutral;
        std::string error;
        expect(first.impl_->botDirector.restoreAuctions({a}, error), "auction listed: " + error);
        first.impl_->dirty = true; first.stop();
        // Played on after the listing: the rotated backup holds the listing too.
        fs::copy_file(dir / "realm.wprs", dir / "realm.wprs.bak", fs::copy_options::overwrite_existing);
    }
    {   // Reproduction: with item 555 retired the realm save itself does not parse with content.
        LocalRealm::Impl strict; strict.gameplay.useContent(updatedContent());
        expect(!strict.parseSave((dir / "realm.wprs").string()), "reproduction: the save is refused with the new content");
    }
    LocalRealm next; next.impl_->gameplay.useContent(updatedContent());
    expect(next.startSinglePlayer(dir.string(), "Trader"), "the character still enters: " + next.error());
    expect(next.localPlayer() && next.localPlayer()->name == "Trader", "the same character");
    expect(next.takeEntryNotice().find("all characters were kept") != std::string::npos, "and is told the world state was reset");
    next.stop();
    {   // A save from a newer build is refused with a message that says so, and is not touched.
        std::vector<uint8_t> bytes; expect(readFile((dir / "realm.wprs").string(), bytes, MaxSaveSize), "read save");
        bytes[4] = SaveVersion + 1;
        expect(atomicWrite((dir / "realm.wprs").string(), bytes, false) && atomicWrite((dir / "realm.wprs.bak").string(), bytes, false), "write");
        LocalRealm newer; newer.impl_->gameplay.useContent(updatedContent());
        expect(!newer.startSinglePlayer(dir.string(), "Trader") && newer.error().find("newer game version") != std::string::npos,
               "newer save: " + newer.error());
    }
    fs::remove_all(dir, ec);
    std::cout << "PASS salvage: a save the new content refuses keeps its characters (backup kept); a newer save is named as such\n";
}
} // namespace

int main() {
    probe();
    repairContentRows();
    relocation();
    realmStart();
    salvage();
    if (gFailures) { std::cerr << gFailures << " failure(s)\n"; return 1; }
    std::cout << "local_entry_recovery_test: all passed\n";
    return 0;
}
