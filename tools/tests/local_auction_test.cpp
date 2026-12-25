#include "game/local_bots.hpp"
#include "game/local_auction_catalog.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <optional>

using namespace wowee::game;
static size_t itemReads = 0;

// Host fixture for the indexed world catalog: item definitions retain the
// actual generated server fields. No renderer, PS4 syscall or MPQ is mocked as
// a successful operation; these tests exercise the production market engine.
namespace wowee::game {
const LocalItemDefinition* LocalWorldContent::item(uint32_t id) const {
    ++itemReads;
    for (const auto& item : items) if (item.id == id) return &item;
    const auto* metadata = localAuctionMetadata(id);
    if (!metadata) return nullptr;
    auto& item = itemCache[id];
    item.id=id; item.name="Item "+std::to_string(id); item.value=metadata->sellPrice; item.stack=metadata->stack;
    return &item;
}
const LocalSpellDefinition* LocalWorldContent::spell(uint32_t id) const {
    for (const auto& spell:spells) if(spell.id==id)return &spell;
    return nullptr;
}
}

static uint32_t count(const LocalRealmPlayer& player, uint32_t id) {
    uint32_t result=0; for (const auto& stack:player.inventory) if(stack.itemId==id)result+=stack.count;
    return result;
}

static const LocalAuction& auction(const LocalBotDirector& market, uint32_t id) {
    const auto& entries=market.auctions();
    const auto it=std::find_if(entries.begin(),entries.end(),[id](const auto& a){return a.id==id;});
    assert(it!=entries.end()); return *it;
}

static void assertPostedPrices(const LocalBotDirector& market, const std::vector<LocalAuction>& posted) {
    for(const auto& before:posted) {
        const auto& after=auction(market,before.id);
        assert(after.buyout==before.buyout && after.bid==before.bid);
        assert(after.highestBid==before.highestBid && after.highestBidder==before.highestBidder);
    }
}

static void fillMarket(LocalBotDirector& market, const LocalWorldContent& world,
                       std::vector<LocalRealmPlayer>& players) {
    for(int i=0;i<200 && market.auctions().size()<LocalBotDirector::MaxMarketAuctions;++i) {
        const auto reads=itemReads;
        market.tick(1.f,world,players);
        assert(itemReads-reads<=12); // bounded supply work even while the board fills
    }
    assert(market.auctions().size()==LocalBotDirector::MaxMarketAuctions);
}

// Goal-directed bots against a hand-built live creature roster (what the realm
// passes from LocalGameplay::npcs()); no gameplay is linked, so the test plays
// the realm's part: it marks kills, aggro and leashing on the roster itself.
static LocalRealmNpc creature(uint32_t id, uint8_t level, float x, float y, bool hostile = true) {
    LocalRealmNpc n; n.guid = 0xf130000000000000ULL | id; n.entry = 1000 + id; n.mapId = 0;
    n.level = level; n.health = n.maxHealth = 100; n.hostile = n.aggressive = hostile; n.x = x; n.y = y; n.z = 52;
    return n;
}
struct BotFixture {
    LocalBotDirector director; std::vector<LocalRealmPlayer> players; std::vector<LocalRealmNpc> npcs;
    explicit BotFixture(const LocalWorldContent& world, uint32_t seed = 4242) {
        director.setEnabled(true); director.setBotCount(1); director.setSeed(seed);
        LocalRealmPlayer reference; reference.guid = 7; reference.mapId = 0; reference.x = 0; reference.y = 0; reference.z = 50; reference.level = 10;
        director.populate(world, reference, players);
        assert(players.size() == 1 && director.bots().size() == 1);
        players[0].level = 10;
    }
    const LocalBotState& bot() const { return director.bots()[0]; }
    LocalRealmPlayer& self() { return players[0]; }
    /// The realm's command path when a test plays it (LocalGameplay::execute's part): every command is logged, and
    /// `answer` decides it.
    std::vector<LocalRealmCommand> log;
    std::function<bool(LocalRealmPlayer&, const LocalRealmCommand&, std::string&)> answer;
    LocalBotCommandPath command;
    void playRealm(std::function<bool(LocalRealmPlayer&, const LocalRealmCommand&, std::string&)> realm) {
        answer = std::move(realm);
        command = [this](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) { log.push_back(c); return answer(p, c, why); };
    }
    /// The realm's game object states (LocalGameplay::gameObjectStates), for the gathering bots.
    std::vector<LocalGameObjectState> objects;
    /// The realm's ground height (LocalGameplay::groundSampler) and its pet view (LocalGameplay::pets), handed over before
    /// each tick as the realm does; unset, neither is.
    const LocalGroundSampler* ground = nullptr;
    std::optional<std::vector<LocalBotPet>> pets;
    void run(const LocalWorldContent& world, float seconds) {
        for (float t = 0; t < seconds; t += .25f) {
            director.setGround(ground);
            if (pets) director.setPets(*pets);
            director.tick(.25f, world, players, &npcs, command ? &command : nullptr, &objects);
        }
    }
    size_t count(LocalAction action) const { return size_t(std::count_if(log.begin(), log.end(), [&](const auto& c) { return c.action == action; })); }
    LocalRealmNpc* npc(uint64_t guid) { for (auto& n : npcs) if (n.guid == guid) return &n; return nullptr; }
};

static void goalDirectedBots(const LocalWorldContent& world) {
    // Goal selection: a fitting camp (levels 9..11) beats a nearer camp two
    // levels up, a gray camp, a fitting vendor and a fitting creature outside the zone.
    {
        BotFixture f(world);
        const float hx = f.bot().homeX, hy = f.bot().homeY;
        f.npcs = {creature(1, 12, hx + 20, hy), creature(2, 12, hx + 24, hy + 4), creature(3, 13, hx + 22, hy - 5),
                  creature(4, 3, hx - 20, hy), creature(5, 4, hx - 24, hy + 3),
                  creature(10, 9, hx, hy + 70), creature(11, 10, hx + 6, hy + 75), creature(12, 11, hx - 5, hy + 78),
                  creature(20, 10, hx + 400, hy)};
        auto vendor = creature(30, 10, hx, hy - 10, false); vendor.vendor = true; f.npcs.push_back(vendor);
        const auto fitting = [](uint64_t g) { return (g & 0xffff) >= 10 && (g & 0xffff) <= 12; };
        f.run(world, 8);
        assert(f.bot().prey && fitting(f.bot().prey) && f.bot().hasGoal);
        assert(std::fabs(f.bot().goalY - (hy + 70)) < 12);
        // It walks there and engages (the realm's melee swings from here on).
        for (int i = 0; i < 120 && !f.self().attackTarget; ++i) f.run(world, .25f);
        assert(f.self().attackTarget == f.bot().prey && f.bot().activity == LocalBotActivity::Fighting);
        f.run(world, 4);
        auto* first = f.npc(f.bot().prey); assert(first);
        assert(std::hypot(f.self().x - first->x, f.self().y - first->y) <= 4.f); // in melee range
        // Killed with loot reserved to the bot: the next camp member is the next prey.
        first->dead = true; first->health = 0; first->lootOwner = f.self().guid; first->targetGuid = 0;
        const auto killed = first->guid;
        f.run(world, 2);
        assert(f.bot().kills == 1 && f.bot().prey && f.bot().prey != killed && fitting(f.bot().prey));
        // Never more than LevelAbove over its own level, however long it hunts.
        for (int i = 0; i < 200; ++i) {
            f.run(world, .5f);
            if (auto* n = f.npc(f.bot().prey); n && f.self().attackTarget == n->guid) { n->dead = true; n->health = 0; n->lootOwner = f.self().guid; }
            assert(!f.bot().prey || fitting(f.bot().prey));
        }
        assert(f.bot().kills == 3);   // the camp is cleared; the higher and gray camps were left alone
        std::cout << "PASS bot goals: fitting-level camp in its zone, engage, next camp member after a kill\n";
    }
    // Rest when low, stand when whole.
    {
        BotFixture f(world);
        f.self().health = 30;
        f.run(world, 8);
        assert(f.bot().activity == LocalBotActivity::Resting && f.self().standState == 1 && !f.self().attackTarget);
        const float x = f.self().x, y = f.self().y;
        f.run(world, 10);
        assert(f.bot().activity == LocalBotActivity::Resting && f.self().x == x && f.self().y == y);
        f.self().health = 95;   // the realm's regeneration
        f.run(world, 2);
        assert(f.bot().activity != LocalBotActivity::Resting && f.self().standState == 0);
        std::cout << "PASS bot rests (sits) while low and gets up once regenerated\n";
    }
    // Flee when outmatched; a single weak attacker is fought instead.
    {
        BotFixture f(world);
        const float hx = f.bot().homeX, hy = f.bot().homeY;
        f.npcs = {creature(1, 10, hx + 60, hy), creature(2, 10, hx + 62, hy + 2)};
        for (int i = 0; i < 200 && !f.self().attackTarget; ++i) f.run(world, .25f);
        assert(f.self().attackTarget);
        f.run(world, 6);
        for (auto& n : f.npcs) n.targetGuid = f.self().guid;   // both aggro
        f.self().health = 20;
        f.run(world, 1);
        assert(f.bot().activity == LocalBotActivity::Fleeing && !f.self().attackTarget);
        const float before = std::hypot(f.self().x - hx, f.self().y - hy);
        f.run(world, 2);
        assert(std::hypot(f.self().x - hx, f.self().y - hy) < before - 8);
        for (auto& n : f.npcs) n.targetGuid = 0;   // they leash back
        f.run(world, 15);
        assert(std::hypot(f.self().x - hx, f.self().y - hy) < 4 && f.bot().activity == LocalBotActivity::Resting);
        BotFixture brave(world);
        auto weak = creature(3, 10, brave.bot().homeX + 3, brave.bot().homeY); weak.health = 10; weak.targetGuid = brave.self().guid;
        brave.npcs = {weak};
        brave.self().health = 20;
        brave.run(world, 8);
        assert(brave.bot().activity == LocalBotActivity::Fighting && brave.self().attackTarget == weak.guid);
        std::cout << "PASS bot flees home when hurt and outmatched, fights a single weak attacker\n";
    }
    // Town visit cycle: out of the field along the 4.1899 auction walk to the
    // auctioneer of its own house, listing there, a short stay, out again; with
    // no auctioneer in reach, to a vendor instead.
    {
        BotFixture f(world);
        const float hx = f.bot().homeX, hy = f.bot().homeY;
        const LocalBotAuctioneer auctioneer{0, hx - 40, hy + 30, 52, kLocalAuctionHouseAlliance};
        f.director.setAuctioneers({auctioneer});
        f.npcs = {creature(10, 10, hx + 60, hy), creature(11, 10, hx + 64, hy + 3)};
        f.self().inventory = {{800001, 3}};
        bool sold = false, visited = false;
        for (int i = 0; i < 2000 && !visited; ++i) {
            f.run(world, .5f);
            if (auto* n = f.npc(f.self().attackTarget)) { n->dead = true; n->health = 0; n->lootOwner = f.self().guid; }
            sold = sold || f.bot().activity == LocalBotActivity::Selling;
            visited = sold && f.bot().activity == LocalBotActivity::Idle && !f.bot().selling;
        }
        assert(sold && visited && f.bot().townTimer >= 230 && f.bot().kills == 0);
        assert(std::hypot(f.self().x - auctioneer.x, f.self().y - auctioneer.y) <= kLocalBotSellReach);
        // (Whether the listing goes up is listFromBot's: the director's own market
        // has filled the simulated board here; the lifecycle suite covers posting.)
        f.run(world, 20);
        assert(f.bot().activity != LocalBotActivity::Idle && f.bot().activity != LocalBotActivity::Selling);

        BotFixture g(world);
        auto vendor = creature(50, 30, g.bot().homeX + 35, g.bot().homeY - 20, false); vendor.vendor = true;
        g.npcs = {vendor};
        bool walked = false; visited = false;
        for (int i = 0; i < 2000 && !visited; ++i) {
            g.run(world, .5f);
            walked = walked || g.bot().activity == LocalBotActivity::Visiting;
            visited = walked && g.bot().activity == LocalBotActivity::Idle;
        }
        assert(walked && visited && g.bot().townX == vendor.x && g.bot().townY == vendor.y && g.bot().townTimer >= 230);
        assert(std::hypot(g.self().x - vendor.x, g.self().y - vendor.y) <= 5.f);
        std::cout << "PASS bot town cycle: auction walk to its own house, short stay, new goal; a vendor without one\n";
    }
    // Determinism: a reload (a new director from the same seed) replays the
    // same decisions and positions against the same world.
    {
        const auto trace = [&](BotFixture& f) {
            const float hx = f.bot().homeX, hy = f.bot().homeY;
            f.npcs = {creature(1, 10, hx + 50, hy), creature(2, 9, hx + 55, hy + 5), creature(3, 11, hx - 70, hy + 20),
                      creature(4, 10, hx - 72, hy + 25)};
            std::vector<std::array<float, 4>> out;
            for (int i = 0; i < 400; ++i) {
                f.director.tick(.25f, world, f.players, &f.npcs);
                if (auto* n = f.npc(f.self().attackTarget); n && i % 37 == 0) { n->dead = true; n->health = 0; n->lootOwner = f.self().guid; }
                out.push_back({f.self().x, f.self().y, f.self().z, float(int(f.bot().activity))});
            }
            return out;
        };
        BotFixture a(world, 99), b(world, 99);
        assert(trace(a) == trace(b) && a.bot().randomState == b.bot().randomState);
        std::cout << "PASS bot goals are deterministic per seed across a reload\n";
    }
}

// With the realm's command path (LocalBotCommandPath): the test plays LocalGameplay::execute's part - it answers each
// command and keeps a log - so what is checked here is what a bot asks the realm for, when, and from where. The
// realm's own answers (loot, sale, repair, cast, quest) are checked against the real gameplay in local_bots_realm_test.
static LocalSpellDefinition botSpell(uint32_t id, uint32_t damage, uint32_t heal, float range, uint32_t cost) {
    LocalSpellDefinition d; d.id = id; d.name = "Spell " + std::to_string(id); d.damage = damage; d.damageMax = damage + damage / 4;
    d.heal = heal; d.healMax = heal; d.range = range; d.mana = cost; d.clientSpell = true; return d;
}
static void commandPathBots(LocalWorldContent world) {
    LocalItemDefinition gray; gray.id = 900001; gray.name = "Broken Fang"; gray.quality = 0; gray.value = 7; gray.stack = 20;
    LocalItemDefinition white = gray; white.id = 900002; white.name = "Linen Cloth"; white.quality = 1; white.value = 40;
    LocalItemDefinition blade = gray; blade.id = 900003; blade.name = "Worn Blade"; blade.quality = 2; blade.value = 300; blade.stack = 1;
    world.items.insert(world.items.end(), {gray, white, blade});
    auto heroic = botSpell(78, 11, 0, 0, 150); heroic.nextSwing = true;            // rage in tenths, as Spell.dbc
    auto rend = botSpell(772, 0, 0, 0, 200); rend.periodicDamage = 5;              // periodic only: a DoT, never the finisher
    world.spells = {heroic, rend, botSpell(116, 10, 0, 30, 25), botSpell(133, 20, 0, 35, 30), botSpell(585, 15, 0, 30, 20),
                    botSpell(2050, 0, 50, 40, 40)};
    const auto realmLoot = [](BotFixture& f) {
        return [&f](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) {
            auto* n = f.npc(c.target);
            if (c.action != LocalAction::Loot || !n || !n->dead || !n->lootable || n->lootOwner != p.guid) { why = "Nothing to loot"; return false; }
            assert(std::hypot(p.x - n->x, p.y - n->y) <= LocalBotDirector::LootReach + .01f);  // within reach, as CMSG_LOOT needs
            n->lootable = false; n->skinnable = true; p.money += 7; p.inventory.push_back({900001, 1});
            return true;
        };
    };
    // Loot: the kill's corpse (loot reserved to the bot) is walked to and looted once; another's corpse is not.
    {
        BotFixture f(world);
        const float hx = f.bot().homeX, hy = f.bot().homeY;
        f.npcs = {creature(1, 10, hx + 45, hy), creature(2, 10, hx + 52, hy + 4)};
        f.playRealm(realmLoot(f));
        for (int i = 0; i < 200 && !f.self().attackTarget; ++i) f.run(world, .25f);
        auto* first = f.npc(f.self().attackTarget); assert(first);
        assert(std::hypot(f.self().x - first->x, f.self().y - first->y) > 10);   // engaged from range: a walk to the corpse
        first->dead = true; first->health = 0; first->lootable = true; first->lootOwner = f.self().guid;
        bool walked = false;
        for (int i = 0; i < 80 && !f.count(LocalAction::Loot); ++i) { f.run(world, .25f); walked = walked || f.bot().activity == LocalBotActivity::Looting; }
        assert(walked && f.count(LocalAction::Loot) == 1 && f.log.back().target == first->guid);
        assert(f.self().money == 7 && !first->lootable && f.bot().corpse == 0);
        f.run(world, 2);
        auto* second = f.npc(f.bot().prey); assert(second && second != first);   // on to the next one
        for (int i = 0; i < 200 && f.self().attackTarget != second->guid; ++i) f.run(world, .25f);
        second->dead = true; second->health = 0; second->lootable = true; second->lootOwner = 99;   // another's loot
        f.run(world, 6);
        assert(f.count(LocalAction::Loot) == 1);
        // A full bag answer marks the bags full (the early town trip below).
        BotFixture g(world);
        g.npcs = {creature(1, 10, g.bot().homeX + 3, g.bot().homeY)};
        g.playRealm([](LocalRealmPlayer&, const LocalRealmCommand& c, std::string& why) {
            why = c.action == LocalAction::Loot ? "Inventory full; free space before looting" : "Unsupported"; return false; });
        for (int i = 0; i < 200 && !g.self().attackTarget; ++i) g.run(world, .25f);
        auto* n = g.npc(g.self().attackTarget); assert(n);
        n->dead = true; n->health = 0; n->lootable = true; n->lootOwner = g.self().guid;
        g.run(world, 3);
        assert(g.count(LocalAction::Loot) == 1 && g.bot().bagsFull);
        std::cout << "PASS bot loots its kill: walks to the corpse, one loot command in reach, not another's; full bags noticed\n";
    }
    // Town: worn gear (10 %) sends it early to the repairer (over a nearer vendor and innkeeper); gray items are sold
    // there at the vendor, the rest kept, and everything repaired.
    {
        BotFixture f(world);
        const float hx = f.bot().homeX, hy = f.bot().homeY;
        auto inn = creature(60, 30, hx + 10, hy, false); inn.innkeeper = true;
        auto vendor = creature(61, 30, hx - 15, hy, false); vendor.vendor = true;
        auto smith = creature(62, 30, hx + 40, hy + 30, false); smith.vendor = smith.repairer = true;
        f.npcs = {inn, vendor, smith};
        LocalItemStack worn{900003, 1}; worn.instance.curDurability = 10; worn.instance.maxDurability = 100;
        f.self().inventory = {{900001, 3}, {900002, 2}, worn, {900001, 2}};
        f.self().equipment[15] = 900003;
        f.self().money = 100;
        const float due = f.bot().townTimer;
        f.playRealm([&f](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) {
            auto* n = f.npc(c.serviceNpcGuid);
            if (!n || std::hypot(p.x - n->x, p.y - n->y) > 8) { why = "Stand at a merchant"; return false; }
            if (c.action == LocalAction::SellToVendor && n->vendor) {
                uint32_t left = uint32_t(c.target);
                for (auto& s : p.inventory) if (s.itemId == c.id) { const auto take = std::min<uint32_t>(left, s.count); s.count -= uint16_t(take); left -= take; }
                std::erase_if(p.inventory, [](const LocalItemStack& s) { return !s.count; });
                p.money += 7 * uint32_t(c.target);
                return true;
            }
            if (c.action == LocalAction::RepairEquipment && n->repairer && !c.id) {
                for (auto& s : p.inventory) if (s.instance.maxDurability) s.instance.curDurability = s.instance.maxDurability;
                p.money -= 50; return true;
            }
            why = "Unsupported"; return false;
        });
        float t = 0;
        for (; t < 400 && !f.count(LocalAction::RepairEquipment); t += .5f) f.run(world, .5f);
        assert(t < due);   // before the timed visit
        assert(f.count(LocalAction::SellToVendor) == 1 && f.count(LocalAction::RepairEquipment) == 1);
        const auto& sale = f.log[0];
        assert(sale.action == LocalAction::SellToVendor && sale.id == 900001 && sale.target == 5 && sale.serviceNpcGuid == smith.guid);
        assert(f.log[1].serviceNpcGuid == smith.guid);
        assert(f.self().money == 100 + 35 - 50 && count(f.self(), 900001) == 0 && count(f.self(), 900002) == 2 && count(f.self(), 900003) == 1);
        f.run(world, 30);
        assert(f.count(LocalAction::RepairEquipment) == 1 && f.bot().townTimer > 200);   // no second trip
        std::cout << "PASS bot repairs early (gear below 30 %) at the repairer and sells its gray items there, keeps the rest\n";
    }
    const auto castRealm = [](BotFixture& f, std::vector<float>& ranges, uint32_t refuseOnce) {
        return [&f, &ranges, refuseOnce, refused = false](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) mutable {
            if (c.action != LocalAction::CastSpell) { why = "Unsupported"; return false; }
            if (c.id == refuseOnce && !refused) { refused = true; why = "Target not in line of sight"; return false; }
            const uint32_t cost = c.id == 133 ? 30 : c.id == 116 ? 25 : c.id == 585 ? 20 : c.id == 2050 ? 40 : c.id == 78 ? 15 : c.id == 772 ? 20 : 0;
            assert(p.mana >= cost); p.mana -= cost;
            if (auto* n = f.npc(c.target); n && c.id == 772) n->damageAuras.push_back({772, 15000, 15000, p.guid});   // Rend's aura view
            if (auto* n = f.npc(c.target)) ranges.push_back(std::hypot(p.x - n->x, p.y - n->y));
            else { assert(c.target == p.guid); ranges.push_back(-1); }
            return true;
        };
    };
    // A caster keeps its distance and casts its hardest-hitting spell it can pay for; a refused spell rests while the
    // next is cast; out of mana it closes into melee.
    {
        BotFixture f(world);
        f.self().classId = 8; f.self().resourceType = LocalResourceType::Mana; f.self().mana = f.self().maxMana = 600;
        f.self().knownSpells = {116, 133};
        f.npcs = {creature(1, 10, f.bot().homeX + 60, f.bot().homeY)};
        std::vector<float> ranges;
        f.playRealm(castRealm(f, ranges, 133));
        for (int i = 0; i < 400 && f.self().mana >= 25; ++i) f.run(world, .25f);
        f.run(world, 1);   // the next decision: nothing ranged it can pay for, so no stand-off
        assert(f.self().mana < 25 && f.bot().standOff == 0);
        // First Fireball refused: Frostbolt next, Fireball again only after its rest; every cast from the stand-off.
        std::vector<uint32_t> casts; for (const auto& c : f.log) casts.push_back(c.id);
        assert(casts.size() >= 4 && casts[0] == 133 && casts[1] == 116 && casts[2] == 116);
        assert(std::count(casts.begin(), casts.end(), 133) >= 3);
        for (const float r : ranges) assert(r >= 20 && r <= LocalBotDirector::EngageRange + .5f);   // engaged within 30 yd
        assert(ranges.back() <= LocalBotDirector::CasterRange + .5f);                               // then held at 25
        assert(f.self().attackTarget == f.npcs[0].guid);
        f.run(world, 6);
        assert(std::hypot(f.self().x - f.npcs[0].x, f.self().y - f.npcs[0].y) <= 4);   // out of mana: melee
        std::cout << "PASS bot caster casts from 25 yd (highest damage affordable, refused spell rests), melee when dry\n";
    }
    // A priest heals itself when low, then smites.
    {
        BotFixture f(world);
        f.self().classId = 5; f.self().resourceType = LocalResourceType::Mana; f.self().mana = f.self().maxMana = 200;
        f.self().knownSpells = {585, 2050};
        auto foe = creature(1, 10, f.bot().homeX + 3, f.bot().homeY); foe.targetGuid = f.self().guid; foe.health = 50;
        f.npcs = {foe};
        f.self().health = 35;
        std::vector<float> ranges;
        f.playRealm(castRealm(f, ranges, 0));
        for (int i = 0; i < 40 && f.log.empty(); ++i) f.run(world, .25f);
        assert(!f.log.empty() && f.log[0].id == 2050 && f.log[0].target == f.self().guid);
        f.self().health = 90;
        f.run(world, 3);   // (the foe in melee reach: a step back first, then the smite)
        assert(f.log.back().id == 585 && f.log.back().target == foe.guid);
        std::cout << "PASS bot heals itself below 40 % with its own heal, then casts its damage spell\n";
    }
    // A warrior opens with Rend (a DoT on a healthy victim, once while its aura lasts), then Heroic Strike in melee range
    // with the rage for it; nothing without the rage.
    {
        BotFixture f(world);
        f.self().classId = 1; f.self().resourceType = LocalResourceType::Rage; f.self().mana = 10; f.self().maxMana = 100;
        f.self().knownSpells = {78, 772};
        f.npcs = {creature(1, 10, f.bot().homeX + 40, f.bot().homeY)};
        std::vector<float> ranges;
        f.playRealm(castRealm(f, ranges, 0));
        for (int i = 0; i < 200 && !f.self().attackTarget; ++i) f.run(world, .25f);
        f.run(world, 6);
        assert(f.log.empty() && f.bot().standOff == 0);   // 10 rage: Heroic Strike costs 15, Rend 20
        f.self().mana = 60;
        f.run(world, 2);
        assert(f.log.size() >= 2 && f.log[0].id == 772);
        for (size_t i = 1; i < f.log.size(); ++i) assert(f.log[i].id == 78);
        for (const auto& c : f.log) assert(c.target == f.npcs[0].guid);
        for (const float r : ranges) assert(r <= 5);
        std::cout << "PASS bot warrior opens with Rend once, then Heroic Strike in melee with the rage for it, nothing without\n";
    }
    // Quests: a kill quest of its level from a giver in its town (not a collect quest, not one whose creatures are not
    // here), its creatures hunted over a nearer camp, handed in for the best reward choice.
    {
        LocalWorldContent questWorld = world;
        LocalQuestDefinition missing; missing.id = 499; missing.giverEntry = missing.turnInEntry = 1100;
        missing.objectives = {{LocalQuestObjective::Type::Kill, 1050, 2}};
        LocalQuestDefinition hunt = missing; hunt.id = 500; hunt.objectives = {{LocalQuestObjective::Type::Kill, 1010, 2}};
        hunt.rewardChoices = {{900002, 1}, {900003, 1}};
        LocalQuestDefinition collect = missing; collect.id = 501; collect.objectives = {{LocalQuestObjective::Type::Collect, 900002, 2}};
        questWorld.quests = {missing, hunt, collect};
        BotFixture f(questWorld);
        const float hx = f.bot().homeX, hy = f.bot().homeY;
        auto giver = creature(100, 10, hx + 20, hy + 20, false); giver.questGiver = true;
        auto a = creature(10, 10, hx + 70, hy), b = creature(11, 10, hx + 74, hy + 3); b.entry = 1010;
        auto c = creature(12, 10, hx - 25, hy), d = creature(13, 10, hx - 28, hy + 3); d.entry = 1012;
        f.npcs = {giver, a, b, c, d};
        uint32_t chosen = 0;
        f.playRealm([&f, &chosen](LocalRealmPlayer& p, const LocalRealmCommand& cmd, std::string& why) {
            auto* n = f.npc(cmd.target);
            if (!n || !n->questGiver || std::hypot(p.x - n->x, p.y - n->y) > 8) { why = "Move within 8 yards of the target"; return false; }
            if (cmd.action == LocalAction::AcceptQuest && cmd.id == 500) { p.quests.push_back({500, LocalQuestStatus::Active, {0}}); return true; }
            if (cmd.action == LocalAction::TurnInQuest && cmd.id == 500 && !p.quests.empty() && p.quests[0].status == LocalQuestStatus::Complete) {
                p.quests.clear(); p.completedQuestIds.push_back(500); chosen = cmd.bid; return true;
            }
            why = "This character does not offer that quest"; return false;
        });
        std::vector<uint32_t> killed;
        for (int i = 0; i < 1200 && !chosen; ++i) {
            f.run(questWorld, .25f);
            auto* n = f.npc(f.self().attackTarget);
            if (!n || n->dead) continue;
            n->dead = true; n->health = 0; n->lootOwner = f.self().guid; killed.push_back(n->entry);
            if (n->entry == 1010 && !f.self().quests.empty() && ++f.self().quests[0].progress[0] == 2) f.self().quests[0].status = LocalQuestStatus::Complete;
        }
        assert(f.count(LocalAction::AcceptQuest) == 1 && f.log[0].id == 500 && f.log[0].target == giver.guid);
        assert(killed.size() >= 2 && killed[0] == 1010 && killed[1] == 1010);   // the quest's creatures, not the nearer camp
        assert(chosen == 2 && f.bot().quest == 0 && f.count(LocalAction::TurnInQuest) == 1);
        std::cout << "PASS bot takes a fitting kill quest, hunts its creatures first, hands it in for the best reward choice\n";
    }
    // Deterministic with the command path too: the same seed, world and answers replay the same commands and moves.
    {
        const auto trace = [&](BotFixture& f) {
            f.self().classId = 8; f.self().mana = f.self().maxMana = 120; f.self().knownSpells = {116, 133};
            const float hx = f.bot().homeX, hy = f.bot().homeY;
            f.npcs = {creature(1, 10, hx + 50, hy), creature(2, 9, hx + 55, hy + 5), creature(3, 11, hx - 70, hy + 20)};
            f.playRealm([&f](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string&) {
                if (c.action == LocalAction::CastSpell) { p.mana -= std::min<uint32_t>(p.mana, 25); if (auto* n = f.npc(c.target)) { n->health = n->health > 40 ? n->health - 40 : 0; n->dead = !n->health; n->lootable = n->dead; n->lootOwner = p.guid; } }
                if (c.action == LocalAction::Loot) if (auto* n = f.npc(c.target)) n->lootable = false;
                return true;
            });
            std::vector<std::array<float, 5>> out;
            for (int i = 0; i < 600; ++i) {
                f.director.tick(.25f, world, f.players, &f.npcs, &f.command);
                if (i % 40 == 0) f.self().mana = f.self().maxMana;
                out.push_back({f.self().x, f.self().y, float(int(f.bot().activity)), float(f.log.size()), float(f.self().mana)});
            }
            return out;
        };
        BotFixture a(world, 99), b(world, 99);
        assert(trace(a) == trace(b) && a.bot().randomState == b.bot().randomState && a.log.size() > 4);
        for (size_t i = 0; i < a.log.size(); ++i) assert(a.log[i].action == b.log[i].action && a.log[i].target == b.log[i].target && a.log[i].id == b.log[i].id);
        std::cout << "PASS bot command path is deterministic per seed\n";
    }
}

// Third pass: DoTs, hunters, backing off, skinning and gathering, collect quests, buddies. The test plays the realm's
// part again (LocalGameplay::execute's answers, the creatures' auras and movement) and checks what a bot asks for.
static void smarterBots(LocalWorldContent world) {
    LocalItemDefinition leather; leather.id = 900004; leather.name = "Light Leather"; leather.quality = 1; leather.value = 30; leather.stack = 20;
    LocalItemDefinition ore = leather; ore.id = 900005; ore.name = "Copper Ore"; ore.value = 25;
    LocalItemDefinition tooth = leather; tooth.id = 900006; tooth.name = "Gnoll Tooth"; tooth.value = 0;
    LocalItemDefinition fang = leather; fang.id = 900001; fang.name = "Broken Fang"; fang.quality = 0; fang.value = 7;
    world.items.insert(world.items.end(), {leather, ore, tooth, fang});
    const auto casts = [](const BotFixture& f, uint32_t id) {
        return size_t(std::count_if(f.log.begin(), f.log.end(), [&](const auto& c) { return c.action == LocalAction::CastSpell && c.id == id; }));
    };
    // DoTs first on a healthy victim (the strongest first), never again while its own aura lasts, refreshed near expiry,
    // put on beside another caster's; direct damage once the victim is below half. A warlock's pet is sent once.
    {
        auto corruption = botSpell(172, 0, 0, 30, 10); corruption.periodicDamage = 40; corruption.periodicIntervalMs = 3000; corruption.durationMs = 12000;
        auto agony = botSpell(980, 0, 0, 30, 10); agony.periodicDamage = 10; agony.periodicIntervalMs = 2000; agony.durationMs = 24000;
        LocalWorldContent w = world; w.spells = {corruption, agony, botSpell(686, 20, 0, 30, 10)};
        BotFixture f(w);
        f.self().classId = 9; f.self().resourceType = LocalResourceType::Mana; f.self().mana = f.self().maxMana = 5000;
        f.self().knownSpells = {686, 980, 172};
        f.npcs = {creature(1, 10, f.bot().homeX + 20, f.bot().homeY)};
        f.npcs[0].health = f.npcs[0].maxHealth = 1000;
        size_t pets = 0;
        f.playRealm([&f, &pets](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) {
            if (c.action == LocalAction::PetAction) { assert(c.serviceNpcGuid == f.npcs[0].guid); ++pets; return true; }
            if (c.action != LocalAction::CastSpell) { why = "Unsupported"; return false; }
            auto* n = f.npc(c.target); assert(n);
            if (c.id == 172 || c.id == 980) {
                // Its periodic damage view on the creature (refreshHealingViews: one per caster and spell).
                std::erase_if(n->damageAuras, [&](const LocalHealingAuraView& a) { return a.spellId == c.id && a.casterGuid == p.guid; });
                const uint32_t ms = c.id == 172 ? 12000 : 24000;
                n->damageAuras.push_back({c.id, ms, ms, p.guid});
            } else n->health -= 10;
            return true;
        });
        for (int i = 0; i < 400 && casts(f, 686) < 4; ++i) f.run(w, .25f);
        std::vector<uint32_t> order; for (const auto& c : f.log) if (c.action == LocalAction::CastSpell) order.push_back(c.id);
        assert(order.size() == 6 && order[0] == 172 && order[1] == 980 && order[2] == 686 && order[5] == 686);
        assert(casts(f, 172) == 1 && casts(f, 980) == 1 && pets == 1);
        for (auto& a : f.npcs[0].damageAuras) if (a.spellId == 172) a.remainingMs = LocalBotDirector::DotRefreshMs - 1000;
        f.run(w, 1);
        assert(casts(f, 172) == 2 && casts(f, 980) == 1);   // refreshed near expiry, the other left alone
        for (auto& a : f.npcs[0].damageAuras) if (a.spellId == 980) a.casterGuid = 0xf00;   // another warlock's Agony
        f.run(w, 1);
        assert(casts(f, 980) == 2 && casts(f, 172) == 2);
        f.npcs[0].health = 400; f.npcs[0].damageAuras.clear();   // below DotAbovePct: finished with direct damage
        const size_t before = f.log.size();
        f.run(w, 3);
        assert(f.log.size() > before + 3);
        for (size_t i = before; i < f.log.size(); ++i) assert(f.log[i].id == 686);
        assert(pets == 1);
        std::cout << "PASS bot DoTs: strongest first on a healthy victim, not re-applied while its own lasts, refreshed near expiry, direct damage below half\n";
    }
    // A hunter starts Auto Shot once (never toggles it off) and its shots between 8 and 35 yd, holds 30 yd; a creature in
    // the dead zone makes it step back (BackOffsPerFight times), then it melees: the swing on, the shot stopped.
    {
        auto shot = botSpell(75, 0, 0, 35, 0); shot.rangedAutoProfile = 1;
        auto arcane = botSpell(3044, 15, 0, 35, 10); arcane.minRange = 5;
        auto raptor = botSpell(2973, 8, 0, 0, 10); raptor.nextSwing = true;
        LocalWorldContent w = world; w.spells = {shot, arcane, raptor};
        BotFixture f(w);
        f.self().classId = 3; f.self().resourceType = LocalResourceType::Mana; f.self().mana = f.self().maxMana = 50000;
        f.self().knownSpells = {75, 3044, 2973}; f.self().equipment[17] = 2504;
        f.npcs = {creature(1, 10, f.bot().homeX + 25, f.bot().homeY)};
        f.npcs[0].health = f.npcs[0].maxHealth = 50000;
        std::vector<std::pair<uint32_t, float>> shots;
        size_t toggledOff = 0, pets = 0;
        float shotX = 0, shotY = 0;
        f.playRealm([&](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) {
            if (c.action == LocalAction::PetAction) { ++pets; why = "No active summon"; return false; }
            auto* n = f.npc(c.target);
            const float d = n ? std::hypot(p.x - n->x, p.y - n->y) : -1.f;
            if (c.action == LocalAction::Attack) { p.attackTarget = c.target; p.rangedAutoSpellId = 0; p.rangedTarget = 0; shots.emplace_back(0, d); return true; }
            if (c.action != LocalAction::CastSpell) { why = "Unsupported"; return false; }
            if (c.id == 75) {
                if (p.rangedAutoSpellId == 75 && p.rangedTarget == c.target) { ++toggledOff; p.rangedAutoSpellId = 0; p.rangedTarget = 0; return true; }
                if (d < LocalBotDirector::HunterDeadZone) { why = "Target is too close"; return false; }
                p.rangedAutoSpellId = 75; p.rangedTarget = c.target; p.attackTarget = 0; shotX = p.x; shotY = p.y;
            }
            shots.emplace_back(c.id, d);
            return true;
        });
        // The realm's ranged tick: a shooter that moved stops (localRangedPositionChanged).
        const auto step = [&](float seconds) {
            for (float t = 0; t < seconds; t += .25f) {
                f.run(w, .25f);
                if (f.self().rangedAutoSpellId && (f.self().x != shotX || f.self().y != shotY)) { f.self().rangedAutoSpellId = 0; f.self().rangedTarget = 0; }
            }
        };
        step(12);
        const auto count = [&](uint32_t id) { return size_t(std::count_if(shots.begin(), shots.end(), [&](const auto& s) { return s.first == id; })); };
        assert(f.self().rangedAutoSpellId == 75 && f.self().rangedTarget == f.npcs[0].guid && !f.self().attackTarget);
        assert(f.bot().standOff == LocalBotDirector::HunterRange && !toggledOff && count(75) == 1 && count(3044) >= 4);
        for (const auto& [id, d] : shots) assert(d >= LocalBotDirector::HunterDeadZone && d <= LocalBotDirector::HunterMaxRange);
        assert(pets == 1);   // no pet: asked once, not again within PetProbeSeconds
        std::vector<float> backed;
        for (int round = 0; round < 4; ++round) {
            auto& n = f.npcs[0]; n.targetGuid = f.self().guid; n.x = f.self().x + 2; n.y = f.self().y;
            bool back = false;
            for (int i = 0; i < 12; ++i) { step(.25f); back = back || f.bot().activity == LocalBotActivity::BackingOff; }
            if (back) backed.push_back(std::hypot(f.self().x - n.x, f.self().y - n.y));
        }
        assert(backed.size() == LocalBotDirector::BackOffsPerFight);
        for (const float d : backed) assert(d >= LocalBotDirector::HunterDeadZone);
        assert(f.self().attackTarget == f.npcs[0].guid && !f.self().rangedAutoSpellId && f.bot().standOff == 0 && count(0) >= 1);
        assert(count(2973) >= 1 && !toggledOff && pets == 1);
        for (const auto& [id, d] : shots) {
            if (id == 75 || id == 3044) assert(d >= LocalBotDirector::HunterDeadZone);
            if (id == 2973) assert(d <= 5);
        }
        std::cout << "PASS bot hunter: Auto Shot once and shots from 8-35 yd at 30, steps back from the dead zone twice, then melees\n";
    }
    // A caster that a creature reached steps BackOffYards away on its own ground inside its zone, BackOffsPerFight times
    // a fight, casting on; a warrior never does.
    {
        LocalWorldContent w = world; w.spells = {botSpell(133, 20, 0, 35, 30), botSpell(78, 11, 0, 0, 0)};
        w.spells[1].nextSwing = true;
        BotFixture f(w), g(w);
        f.self().classId = 8; f.self().resourceType = LocalResourceType::Mana; f.self().mana = f.self().maxMana = 100000; f.self().knownSpells = {133};
        g.self().classId = 1; g.self().knownSpells = {78};
        for (auto* x : {&f, &g}) {
            x->npcs = {creature(1, 10, x->bot().homeX + 25, x->bot().homeY)};
            x->npcs[0].health = x->npcs[0].maxHealth = 100000;
            x->playRealm([](LocalRealmPlayer&, const LocalRealmCommand& c, std::string& why) {
                if (c.action == LocalAction::CastSpell) return true; why = "Unsupported"; return false; });
            x->run(w, 10);
        }
        assert(f.bot().standOff == LocalBotDirector::CasterRange && casts(f, 133) >= 4);
        std::vector<float> backed;
        for (int round = 0; round < 3; ++round) {
            for (auto* x : {&f, &g}) { auto& n = x->npcs[0]; n.targetGuid = x->self().guid; n.x = x->self().x + 1.5f; n.y = x->self().y; }
            const float z = f.self().z;
            const size_t before = casts(f, 133);
            bool back = false, warriorBack = false;
            for (int i = 0; i < 12; ++i) {
                f.run(w, .25f); g.run(w, .25f);
                back = back || f.bot().activity == LocalBotActivity::BackingOff;
                warriorBack = warriorBack || g.bot().activity == LocalBotActivity::BackingOff;
            }
            assert(!warriorBack && f.self().z == z && casts(f, 133) > before);
            if (back) backed.push_back(std::hypot(f.self().x - f.npcs[0].x, f.self().y - f.npcs[0].y));
            assert(std::hypot(f.self().x - f.bot().homeX, f.self().y - f.bot().homeY) <= LocalBotDirector::HuntRadius + .01f);
        }
        assert(backed.size() == LocalBotDirector::BackOffsPerFight);
        for (const float d : backed) assert(d >= LocalBotDirector::BackOffYards);
        std::cout << "PASS bot caster steps back from a creature in melee (twice a fight, on its own ground), a warrior stands\n";
    }
    // Skinning after the loot: a bot with Skinning skins its emptied corpse once; one without does not; the leather goes up
    // first at the auction house.
    {
        LocalWorldContent w = world; w.spells.clear();
        BotFixture f(w), g(w);
        f.self().professions = {{393, 50, 75}};
        for (auto* x : {&f, &g}) {
            x->npcs = {creature(1, 10, x->bot().homeX + 45, x->bot().homeY)};
            x->playRealm([x](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) {
                auto* n = x->npc(c.target);
                if (!n || !n->dead) { why = "Nothing to loot"; return false; }
                assert(std::hypot(p.x - n->x, p.y - n->y) <= LocalBotDirector::LootReach + .01f);
                if (c.action == LocalAction::Loot && n->lootable) { n->lootable = false; n->skinnable = true; p.inventory.push_back({900001, 1}); return true; }
                if (c.action == LocalAction::SkinCreature && n->skinnable && !n->lootable) { n->skinnable = false; p.inventory.push_back({900004, 1}); return true; }
                why = "Target unskinnable"; return false;
            });
            for (int i = 0; i < 200 && !x->self().attackTarget; ++i) x->run(w, .25f);
            auto* n = x->npc(x->self().attackTarget); assert(n);
            n->dead = true; n->health = 0; n->lootable = true; n->lootOwner = x->self().guid;
            x->run(w, 10);
            assert(x->count(LocalAction::Loot) == 1);
        }
        assert(f.count(LocalAction::SkinCreature) == 1 && f.log.back().action == LocalAction::SkinCreature && f.log.back().target == f.npcs[0].guid);
        assert(count(f.self(), 900004) == 1 && g.count(LocalAction::SkinCreature) == 0 && count(g.self(), 900004) == 0);
        f.npcs.clear();
        f.director.setAuctioneers({{0, f.bot().homeX + 10, f.bot().homeY + 10, 52, kLocalAuctionHouseAlliance}});
        // A virtual buyer keeps the simulated market from filling the board (MaxMarketAuctions), so the bot's own
        // listing has room; its purchases are bot-addressed deliveries that deliver() drops.
        LocalRealmPlayer buyer; buyer.guid = kLocalBotGuidPrefix | 0x99;
        const LocalAuction* listed = nullptr;
        for (int i = 0; i < 2400 && !listed; ++i) {
            f.run(w, .25f);
            std::vector<uint32_t> market;
            for (const auto& a : f.director.auctions()) if (a.seller != f.self().guid) market.push_back(a.id);
            for (const uint32_t id : market) { std::string why; buyer.money = 2000000000u; f.director.buyout(id, buyer, w, why); }
            f.director.deliver(buyer, w);
            for (const auto& a : f.director.auctions()) if (a.seller == f.self().guid) listed = &a;
        }
        assert(listed && listed->itemId == 900004);
        std::cout << "PASS bot skins its looted corpse with Skinning (not without), lists the leather first at the auction house\n";
    }
    // Gathering: a Mining bot walks to the ready ore vein near it and uses it through the realm's object path with its
    // state revision, once; a depleted vein is left; an Herbalism bot does not mine.
    {
        LocalWorldContent w = world;
        BotFixture f(w), g(w);
        LocalGameObject vein; vein.id = 7001; vein.entry = 1731; vein.mapId = 0; vein.name = "Copper Vein";
        vein.kind = LocalGameObjectKind::Resource; vein.requiredSkillId = 186; vein.requiredSkill = 1;
        vein.x = f.bot().homeX + 18; vein.y = f.bot().homeY; vein.z = 52;
        w.gameObjects = {vein};
        f.self().professions = {{186, 30, 75}}; g.self().professions = {{182, 30, 75}};
        f.objects = g.objects = {{7001, 4, kLocalGameObjectReady, 0}};
        f.playRealm([&f](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) {
            if (c.action != LocalAction::UseGameObject) { why = "Unsupported"; return false; }
            assert(c.target == localGameObjectGuid(7001) && c.id == 7001 && c.bid == f.objects[0].revision && f.objects[0].status == kLocalGameObjectReady);
            assert(std::hypot(p.x - (f.bot().homeX + 18), p.y - f.bot().homeY) <= 3.01f);
            p.inventory.push_back({900005, 2});
            f.objects[0].status = kLocalGameObjectDepleted; ++f.objects[0].revision;
            return true;
        });
        g.playRealm([](LocalRealmPlayer&, const LocalRealmCommand&, std::string& why) { why = "Unsupported"; return false; });
        bool walked = false;
        for (int i = 0; i < 160; ++i) { f.run(w, .25f); g.run(w, .25f); walked = walked || f.bot().activity == LocalBotActivity::Gathering; }
        assert(walked && f.count(LocalAction::UseGameObject) == 1 && count(f.self(), 900005) == 2 && f.bot().node == 0);
        assert(g.count(LocalAction::UseGameObject) == 0 && f.bot().gathered.size() == 1 && f.bot().gathered[0] == 900005);
        std::cout << "PASS bot gathers a ready node near it with its Mining (object state revision), once; Herbalism does not mine\n";
    }
    // A collect quest: accepted when the creatures of its zone drop the item (the realm's loot index), those creatures
    // hunted over a nearer camp, the items looted, handed in. Without a drop source it is not taken.
    {
        LocalWorldContent w = world;
        LocalQuestDefinition teeth; teeth.id = 502; teeth.giverEntry = teeth.turnInEntry = 1100;
        teeth.objectives = {{LocalQuestObjective::Type::Collect, 900006, 2}};
        w.quests = {teeth};
        BotFixture f(w), g(w);
        f.director.setDropCheck([](uint32_t entry, uint32_t item) { return entry == 1010 && item == 900006; });
        for (auto* x : {&f, &g}) {
            const float hx = x->bot().homeX, hy = x->bot().homeY;
            auto giver = creature(100, 10, hx + 20, hy + 20, false); giver.questGiver = true;
            auto a = creature(10, 10, hx + 70, hy), b = creature(11, 10, hx + 74, hy + 3); b.entry = 1010;
            auto c = creature(12, 10, hx - 25, hy), d = creature(13, 10, hx - 28, hy + 3); d.entry = 1012;
            x->npcs = {giver, a, b, c, d};
            x->playRealm([x](LocalRealmPlayer& p, const LocalRealmCommand& cmd, std::string& why) {
                auto* n = x->npc(cmd.target);
                if (cmd.action == LocalAction::Loot && n && n->dead && n->lootable) { n->lootable = false; if (n->entry == 1010) p.inventory.push_back({900006, 1}); return true; }
                if (!n || !n->questGiver || std::hypot(p.x - n->x, p.y - n->y) > 8) { why = "Move within 8 yards of the target"; return false; }
                if (cmd.action == LocalAction::AcceptQuest && cmd.id == 502) { p.quests.push_back({502, LocalQuestStatus::Active, {0}}); return true; }
                if (cmd.action == LocalAction::TurnInQuest && cmd.id == 502 && !p.quests.empty() && p.quests[0].status == LocalQuestStatus::Complete) {
                    std::erase_if(p.inventory, [](const LocalItemStack& s) { return s.itemId == 900006; });
                    p.quests.clear(); p.completedQuestIds.push_back(502); return true;
                }
                why = "This character does not offer that quest"; return false;
            });
        }
        std::vector<uint32_t> killed;
        for (int i = 0; i < 1600 && !f.count(LocalAction::TurnInQuest); ++i) {
            f.run(w, .25f);
            if (auto* n = f.npc(f.self().attackTarget); n && !n->dead) {
                n->dead = true; n->health = 0; n->lootable = true; n->lootOwner = f.self().guid; killed.push_back(n->entry);
            }
            if (!f.self().quests.empty() && count(f.self(), 900006) >= 2) f.self().quests[0].status = LocalQuestStatus::Complete;
        }
        assert(f.count(LocalAction::AcceptQuest) == 1 && f.log[0].id == 502);
        assert(killed.size() >= 2 && killed[0] == 1010 && killed[1] == 1010 && f.count(LocalAction::Loot) >= 2);
        assert(f.count(LocalAction::TurnInQuest) == 1 && f.bot().quest == 0 && count(f.self(), 900006) == 0);
        g.run(w, 30);
        assert(g.count(LocalAction::AcceptQuest) == 0);
        std::cout << "PASS bot takes a collect quest whose item its zone's creatures drop, hunts and loots them, hands it in\n";
    }
    // Buddies: two bots of a level near each other pair up, grind one camp, assist each other's target and wait for each
    // other to rest; three levels apart they stay apart. Deterministic per seed.
    {
        LocalWorldContent w = world;
        struct Pair { LocalBotDirector director; std::vector<LocalRealmPlayer> players; std::vector<LocalRealmNpc> npcs; };
        const auto make = [&](uint32_t seed, Pair& p) {
            p.director.setEnabled(true); p.director.setBotCount(2); p.director.setSeed(seed);
            LocalRealmPlayer reference; reference.guid = 7; reference.mapId = 0; reference.z = 50; reference.level = 10;
            p.director.populate(w, reference, p.players);
            for (auto& q : p.players) { q.level = 10; q.health = q.maxHealth = 100; }
        };
        uint32_t seed = 1;
        for (;; ++seed) {
            Pair probe; make(seed, probe);
            const auto& b = probe.director.bots();
            if (std::hypot(b[0].homeX - b[1].homeX, b[0].homeY - b[1].homeY) <= 40) break;
            assert(seed < 500);
        }
        const auto play = [&](Pair& p, bool apart, std::vector<std::array<float, 6>>* trace) {
            make(seed, p);
            if (apart) p.players[1].level = 13;
            const auto tick = [&](float seconds) {
                for (float t = 0; t < seconds; t += .25f) {
                    p.director.tick(.25f, w, p.players, &p.npcs);
                    if (trace) trace->push_back({p.players[0].x, p.players[0].y, p.players[1].x, p.players[1].y,
                                                 float(int(p.director.bots()[0].activity)), float(int(p.director.bots()[1].activity))});
                }
            };
            const auto& b = p.director.bots();
            // Two camps, each beyond one bot's home on the far side from the other.
            const float mx = (b[0].homeX + b[1].homeX) / 2, my = (b[0].homeY + b[1].homeY) / 2;
            const auto camp = [&](const LocalBotState& s, uint32_t first) {
                float dx = s.homeX - mx, dy = s.homeY - my; const float l = std::max(1.f, std::hypot(dx, dy)); dx /= l; dy /= l;
                for (uint32_t i = 0; i < 3; ++i) p.npcs.push_back(creature(first + i, 10, s.homeX + dx * 40 + float(i) * 3, s.homeY + dy * 40));
            };
            camp(b[0], 1); camp(b[1], 11);
            tick(8);
            if (apart) {
                assert(!b[0].bandLeader && !b[1].bandLeader && b[0].hasGoal && b[1].hasGoal);
                assert(std::hypot(b[0].goalX - b[1].goalX, b[0].goalY - b[1].goalY) > LocalBotDirector::ClusterRadius);
                return;
            }
            assert(b[0].bandLeader == b[0].guid && b[1].bandLeader == b[0].guid && b[0].mates[0] == b[1].guid && b[1].mates[0] == b[0].guid && b[0].hasGoal && b[1].hasGoal);
            assert(std::hypot(b[0].goalX - b[1].goalX, b[0].goalY - b[1].goalY) <= LocalBotDirector::ClusterRadius);
            // Assist: one creature between them; whoever engages first, the other takes the same victim.
            p.npcs = {creature(30, 10, mx, my)};
            for (auto& q : p.players) q.attackTarget = 0;
            tick(20);
            assert(p.players[0].attackTarget == p.npcs[0].guid && p.players[1].attackTarget == p.npcs[0].guid);
            p.npcs[0].dead = true; p.npcs[0].health = 0;
            // Rest: the first sits low; its buddy sits with it until it is whole, then both get up.
            p.players[0].health = 30;
            tick(4);
            assert(b[0].activity == LocalBotActivity::Resting && b[1].activity == LocalBotActivity::Resting);
            assert(p.players[0].standState == 1 && p.players[1].standState == 1);
            p.players[0].health = 100;
            tick(3);
            assert(b[0].activity != LocalBotActivity::Resting && b[1].activity != LocalBotActivity::Resting);
            assert(p.players[0].standState == 0 && p.players[1].standState == 0);
        };
        Pair apart; play(apart, true, nullptr);
        std::vector<std::array<float, 6>> ta, tb;
        Pair a, b; play(a, false, &ta); play(b, false, &tb);
        assert(ta == tb && a.director.bots()[0].randomState == b.director.bots()[0].randomState);
        std::cout << "PASS bot buddies: pair by level and home, share a camp, assist, wait on rest; apart three levels up; deterministic\n";
    }
}

// Fourth pass: bands of three, pets through the player paths, a druid's Bear Form tank, non-damage debuffs from the
// creature's whole aura list, and walking over the realm's ground. The test plays the realm's part as above.
static void fourthPassBots(LocalWorldContent world) {
    const auto casts = [](const BotFixture& f, uint32_t id) {
        return size_t(std::count_if(f.log.begin(), f.log.end(), [&](const auto& c) { return c.action == LocalAction::CastSpell && c.id == id; }));
    };
    const auto firstCast = [](const BotFixture& f) {
        for (const auto& c : f.log) if (c.action == LocalAction::CastSpell) return c.id;
        return 0u;
    };
    // A band of three: three bots of one level with homes close together band up (the first in roster order leads), a
    // fourth five levels up stays out; the band grinds its leader's camp, all three on the leader's prey; a creature
    // between them is fought by all three; one member low makes the whole band sit until it is whole. Deterministic.
    {
        LocalWorldContent w = world;
        struct Band { LocalBotDirector director; std::vector<LocalRealmPlayer> players; std::vector<LocalRealmNpc> npcs; };
        const auto make = [&](uint32_t seed, Band& p) {
            p.director.setEnabled(true); p.director.setBotCount(4); p.director.setSeed(seed);
            LocalRealmPlayer reference; reference.guid = 7; reference.mapId = 0; reference.z = 50; reference.level = 10;
            p.director.populate(w, reference, p.players);
            for (auto& q : p.players) { q.level = 10; q.health = q.maxHealth = 100; }
            p.players[3].level = 15;
        };
        uint32_t seed = 1;
        for (;; ++seed) {
            Band probe; make(seed, probe);
            const auto& b = probe.director.bots();
            bool close = true;
            for (int i = 0; i < 3; ++i) for (int j = i + 1; j < 3; ++j) close = close && std::hypot(b[i].homeX - b[j].homeX, b[i].homeY - b[j].homeY) <= 45;
            // The leader looks first, so its camp is the band's from the start.
            if (close && b[0].decisionTimer + 1 < b[1].decisionTimer && b[0].decisionTimer + 1 < b[2].decisionTimer) break;
            assert(seed < 5000);
        }
        const auto play = [&](Band& p, std::vector<std::array<float, 6>>* trace) {
            make(seed, p);
            const auto tick = [&](float seconds) {
                for (float t = 0; t < seconds; t += .25f) {
                    p.director.tick(.25f, w, p.players, &p.npcs);
                    if (trace) trace->push_back({p.players[0].x, p.players[1].x, p.players[2].y, float(int(p.director.bots()[0].activity)),
                                                 float(int(p.director.bots()[1].activity)), float(int(p.director.bots()[2].activity))});
                }
            };
            const auto& b = p.director.bots();
            const float mx = (b[0].homeX + b[1].homeX + b[2].homeX) / 3, my = (b[0].homeY + b[1].homeY + b[2].homeY) / 3;
            for (uint32_t k = 0; k < 3; ++k) {
                float dx = b[k].homeX - mx, dy = b[k].homeY - my; const float l = std::max(1.f, std::hypot(dx, dy)); dx /= l; dy /= l;
                for (uint32_t i = 0; i < 3; ++i) p.npcs.push_back(creature(1 + k * 10 + i, 10, b[k].homeX + dx * 40 + float(i) * 3, b[k].homeY + dy * 40));
            }
            tick(1);
            for (int i = 0; i < 3; ++i) {
                assert(b[i].bandLeader == b[0].guid);
                for (int j = 0; j < 3; ++j) if (i != j) assert(std::find(b[i].mates.begin(), b[i].mates.end(), b[j].guid) != b[i].mates.end());
            }
            assert(!b[3].bandLeader && b[3].mates[0] == 0);
            tick(14);
            assert(b[0].hasGoal && p.players[0].attackTarget);
            for (int i = 1; i < 3; ++i) {
                assert(std::hypot(b[i].goalX - b[0].goalX, b[i].goalY - b[0].goalY) <= LocalBotDirector::ClusterRadius);
                assert(p.players[i].attackTarget == p.players[0].attackTarget);
            }
            // Assist: one creature amid them, the rest gone.
            p.npcs = {creature(40, 10, mx, my)};
            for (int i = 0; i < 4; ++i) p.players[i].attackTarget = 0;
            tick(20);
            for (int i = 0; i < 3; ++i) assert(p.players[i].attackTarget == p.npcs[0].guid);
            p.npcs[0].dead = true; p.npcs[0].health = 0;
            // Rest: the last member sits low; leader and the other mate sit with it until it is whole.
            p.players[2].health = 30;
            tick(4);
            for (int i = 0; i < 3; ++i) assert(b[i].activity == LocalBotActivity::Resting && p.players[i].standState == 1);
            p.players[2].health = 100;
            tick(3);
            for (int i = 0; i < 3; ++i) assert(b[i].activity != LocalBotActivity::Resting && p.players[i].standState == 0);
        };
        std::vector<std::array<float, 6>> ta, tb;
        Band a, b; play(a, &ta); play(b, &tb);
        assert(ta == tb);
        std::cout << "PASS bot bands of three: level and home, roster-order leader, the leader's camp and prey, assist, wait on rest; deterministic\n";
    }
    // Non-damage debuffs: a warlock's Curse of Weakness goes on a healthy, sturdy victim first and once (before its
    // damage, before an area debuff - one per victim), is read from the creature's aura list (not re-cast while it lasts,
    // refreshed near its end), and never on a victim below DebuffAbovePct or a weak one; another caster's curse is left.
    {
        auto curse = botSpell(702, 0, 0, 30, 10); curse.debuffAttackPower = -20; curse.durationMs = 120000;
        auto howl = botSpell(5484, 0, 0, 0, 5); howl.areaRadius = 30; howl.debuffMeleeHastePct = -20; howl.durationMs = 15000;
        LocalWorldContent w = world; w.spells = {botSpell(686, 20, 0, 30, 10), curse, howl};
        const auto make = [&](BotFixture& f, uint32_t health, uint32_t maxHealth) {
            f.self().classId = 9; f.self().resourceType = LocalResourceType::Mana; f.self().mana = f.self().maxMana = 50000;
            f.self().health = f.self().maxHealth = 1000; f.self().knownSpells = {686, 702, 5484};
            f.npcs = {creature(1, 10, f.bot().homeX + 20, f.bot().homeY)};
            f.npcs[0].health = health; f.npcs[0].maxHealth = maxHealth;
            f.playRealm([&f](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) {
                if (c.action != LocalAction::CastSpell) { why = "Unsupported"; return false; }
                auto* n = f.npc(c.target); assert(n);
                if (c.id == 702 || c.id == 5484) {
                    std::erase_if(n->npcBuffs, [&](const LocalNpcBuff& b) { return b.spellId == c.id && b.casterGuid == p.guid; });
                    LocalNpcBuff b; b.spellId = c.id; b.casterGuid = p.guid; b.remainingMs = b.durationMs = c.id == 702 ? 120000 : 15000;
                    n->npcBuffs.push_back(b);
                } else n->health -= std::min<uint32_t>(n->health - 1, 10);
                return true;
            });
        };
        BotFixture f(w); make(f, 1000, 1000);
        for (int i = 0; i < 400 && casts(f, 686) < 4; ++i) f.run(w, .25f);
        assert(firstCast(f) == 702 && casts(f, 702) == 1 && casts(f, 5484) == 0 && f.bot().debuffSpell == 702);
        for (auto& b : f.npcs[0].npcBuffs) if (b.spellId == 702) b.remainingMs = LocalBotDirector::DotRefreshMs - 1000;
        f.run(w, 1);
        assert(casts(f, 702) == 2 && casts(f, 5484) == 0);   // refreshed near its end, still one debuff per victim
        f.run(w, 3);
        assert(casts(f, 702) == 2);
        BotFixture low(w); make(low, 500, 1000);             // below DebuffAbovePct
        BotFixture weak(w); make(weak, 300, 300);            // less than half the bot's health
        BotFixture other(w); make(other, 1000, 1000);        // another warlock's curse already on it
        LocalNpcBuff theirs; theirs.spellId = 702; theirs.casterGuid = 0xf00; theirs.remainingMs = theirs.durationMs = 100000;
        other.npcs[0].npcBuffs = {theirs};
        for (auto* x : {&low, &weak, &other}) for (int i = 0; i < 400 && casts(*x, 686) < 3; ++i) x->run(w, .25f);
        assert(casts(low, 702) == 0 && casts(low, 5484) == 0 && casts(weak, 702) == 0 && casts(weak, 5484) == 0 && casts(other, 702) == 0);
        // A warrior's Sunder Armor counts by its triggered aura (58567) and goes before Demoralizing Shout (area).
        auto sunder = botSpell(7386, 0, 0, 5, 0); sunder.triggerDebuffSpell = 58567;
        auto armor = botSpell(58567, 0, 0, 5, 0); armor.debuffArmorPct = -4; armor.triggeredOnly = true;
        auto demo = botSpell(1160, 0, 0, 0, 0); demo.areaRadius = 10; demo.debuffAttackPower = -35;
        auto heroic = botSpell(78, 11, 0, 0, 0); heroic.nextSwing = true;
        LocalWorldContent ww = world; ww.spells = {heroic, demo, sunder, armor};
        BotFixture g(ww);
        g.self().classId = 1; g.self().resourceType = LocalResourceType::Rage; g.self().mana = 1000; g.self().maxMana = 1000;
        g.self().health = g.self().maxHealth = 1000; g.self().knownSpells = {78, 1160, 7386};
        g.npcs = {creature(1, 10, g.bot().homeX + 20, g.bot().homeY)}; g.npcs[0].health = g.npcs[0].maxHealth = 1000;
        g.playRealm([&g](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) {
            if (c.action != LocalAction::CastSpell) { why = "Unsupported"; return false; }
            auto* n = g.npc(c.target); assert(n);
            const uint32_t aura = c.id == 7386 ? 58567 : c.id == 1160 ? 1160 : 0;
            if (aura) { LocalNpcBuff b; b.spellId = aura; b.casterGuid = p.guid; b.remainingMs = b.durationMs = 30000; n->npcBuffs.push_back(b); }
            return true;
        });
        for (int i = 0; i < 400 && casts(g, 78) < 3; ++i) g.run(ww, .25f);
        assert(casts(g, 7386) == 1 && casts(g, 1160) == 0 && firstCast(g) == 7386 && g.bot().debuffSpell == 58567);
        std::cout << "PASS bot debuffs: one per victim from its aura list (Curse of Weakness, Sunder Armor's 58567), refreshed near expiry, none on a low or weak victim\n";
    }
    // Pets through the player paths. A warlock out of combat summons its best demon (the Voidwalker alone; refused - no
    // Soul Shard - the Imp next); the demon is sent at its victim once; a demon that died is summoned again once the fight
    // is over, never in it.
    {
        auto voidwalker = botSpell(697, 0, 0, 0, 10); voidwalker.summonPetEntry = 1860; voidwalker.summonPetKind = 1; voidwalker.summonPetEffectSlot = 0;
        auto imp = botSpell(688, 0, 0, 0, 10); imp.summonPetEntry = 416; imp.summonPetKind = 1; imp.summonPetEffectSlot = 0;
        LocalWorldContent w = world; w.spells = {botSpell(686, 20, 0, 30, 10), imp, voidwalker};
        BotFixture f(w);
        f.self().classId = 9; f.self().resourceType = LocalResourceType::Mana; f.self().mana = f.self().maxMana = 50000;
        f.self().health = f.self().maxHealth = 1000; f.self().knownSpells = {686, 688, 697};
        f.pets = std::vector<LocalBotPet>{};
        size_t orders = 0;
        f.playRealm([&](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) {
            if (c.action == LocalAction::PetAction) {
                assert(!f.pets->empty() && c.serviceNpcGuid == f.npcs[0].guid); ++orders; (*f.pets)[0].target = c.serviceNpcGuid; return true;
            }
            if (c.action != LocalAction::CastSpell) { why = "Unsupported"; return false; }
            if (c.id == 697) { why = "Missing reagent: Soul Shard"; return false; }
            if (c.id == 688) { assert(f.pets->empty() && !p.attackTarget); f.pets->push_back({p.guid, 0xf140000000000001ULL, 0, false, false, 100, 100}); return true; }
            return true;
        });
        f.run(w, 12);   // its first look comes within six seconds
        assert(casts(f, 697) == 1 && casts(f, 688) == 1 && firstCast(f) == 697 && f.pets->size() == 1);
        f.npcs = {creature(1, 10, f.bot().homeX + 20, f.bot().homeY)}; f.npcs[0].health = f.npcs[0].maxHealth = 100000;
        f.run(w, 20);
        assert(f.self().attackTarget == f.npcs[0].guid && orders == 1 && (*f.pets)[0].target == f.npcs[0].guid);
        f.pets->clear();                                    // the demon died (a dead demon is gone: Pet::Update)
        f.run(w, 5);
        assert(casts(f, 688) == 1);                        // not in the fight
        f.npcs[0].dead = true; f.npcs[0].health = 0;
        f.run(w, 5);
        assert(casts(f, 688) == 2 && f.pets->size() == 1);
        std::cout << "PASS bot warlock pet: summons its best demon out of combat (the next when one is refused), sends it once, summons again after it died\n";
    }
    // A hunter with no pet to call (Call Pet refused) tames the nearest tameable beast of its level near it (Tame Beast at
    // it, not at the nearer beast that cannot be tamed); a dead pet is revived; a hurt pet is mended in the fight.
    {
        auto call = botSpell(883, 0, 0, 0, 0); call.hunterPetAction = 1;
        auto revive = botSpell(982, 0, 0, 0, 10); revive.hunterPetAction = 3; revive.hunterPetRevivePct = 15;
        auto mend = botSpell(136, 0, 0, 0, 10); mend.healPetTarget = true; mend.heal = 50;
        auto tame = botSpell(1515, 0, 0, 30, 0); tame.channelProfile = 15;
        LocalWorldContent w = world; w.spells = {botSpell(2973, 8, 0, 0, 10), call, mend, revive, tame};
        BotFixture f(w);
        f.self().classId = 3; f.self().resourceType = LocalResourceType::Mana; f.self().mana = f.self().maxMana = 50000;
        f.self().health = f.self().maxHealth = 1000; f.self().knownSpells = {2973, 883, 136, 982, 1515};
        f.director.setTameCheck([](uint32_t entry) { return entry == 1002; });
        auto stone = creature(3, 9, f.bot().homeX + 4, f.bot().homeY, false);    // entry 1003: not tameable
        auto boar = creature(2, 9, f.bot().homeX + 12, f.bot().homeY, false);     // entry 1002
        f.npcs = {stone, boar};
        f.pets = std::vector<LocalBotPet>{};
        f.playRealm([&](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string& why) {
            if (c.action == LocalAction::PetAction) { (*f.pets)[0].target = c.serviceNpcGuid; return true; }
            if (c.action != LocalAction::CastSpell) { why = "Unsupported"; return false; }
            if (c.id == 883) { why = "You do not have a pet to summon"; return false; }
            if (c.id == 1515) { auto* n = f.npc(c.target); assert(n && n->entry == 1002); n->npcDespawned = true; f.pets->push_back({p.guid, 0xf140000000000002ULL, 0, false, true, 100, 100}); return true; }
            if (c.id == 982) { assert((*f.pets)[0].dead); (*f.pets)[0].dead = false; (*f.pets)[0].health = 15; return true; }
            if (c.id == 136) { (*f.pets)[0].health = 100; return true; }
            return true;
        });
        f.run(w, 12);
        assert(casts(f, 883) == 1 && casts(f, 1515) == 1 && firstCast(f) == 883 && f.pets->size() == 1);
        (*f.pets)[0].dead = true; (*f.pets)[0].health = 0;
        f.run(w, 14);   // a wandering bot looks again within twelve seconds
        assert(casts(f, 982) == 1 && !(*f.pets)[0].dead && casts(f, 1515) == 1);
        f.npcs = {creature(5, 10, f.bot().homeX + 3, f.bot().homeY)}; f.npcs[0].health = f.npcs[0].maxHealth = 100000;
        (*f.pets)[0].health = 30;
        f.run(w, 16);
        assert(f.self().attackTarget == f.npcs[0].guid && casts(f, 136) == 1 && (*f.pets)[0].target == f.npcs[0].guid);
        std::cout << "PASS bot hunter pet: Call Pet refused, tames the tameable beast near it, revives the dead pet, mends it in a fight\n";
    }
    // A druid companion that knows Bear Form takes the tank's place when the group's healer is there, shifts into the
    // form once when its creature comes, and fights in it.
    {
        auto bear = botSpell(5487, 0, 0, 0, 0); bear.formId = 5;
        auto maul = botSpell(6807, 12, 0, 0, 0); maul.nextSwing = true;
        LocalWorldContent w = world; w.spells = {bear, maul};
        LocalBotDirector director;
        std::vector<LocalRealmPlayer> players;
        LocalRealmPlayer leader; leader.guid = 7; leader.mapId = 0; leader.x = 10; leader.y = 10; leader.z = 50; leader.level = 10; leader.race = 4;
        leader.health = leader.maxHealth = 100;
        const uint64_t priest = director.addCompanion(leader, players, 5, LocalBotRole::Dps, false);
        const uint64_t druid = director.addCompanion(leader, players, 11, LocalBotRole::Dps, false);
        assert(priest && druid);
        for (auto& p : players) { p.health = p.maxHealth = 100; p.resourceType = LocalResourceType::Mana; p.mana = p.maxMana = 100; }
        players[1].knownSpells = {5487, 6807};
        std::vector<LocalRealmNpc> npcs = {creature(1, 10, 14, 10)};
        npcs[0].targetGuid = leader.guid; npcs[0].health = npcs[0].maxHealth = 10000;
        std::vector<LocalRealmCommand> log;
        const LocalBotCommandPath command = [&](LocalRealmPlayer& p, const LocalRealmCommand& c, std::string&) {
            log.push_back(c);
            if (c.action == LocalAction::CastSpell && c.id == 5487) { p.formSpellId = 5487; p.resourceType = LocalResourceType::Rage; p.mana = 500; p.maxMana = 1000; }
            return true;
        };
        std::vector<LocalRealmPlayer*> everyone{&leader};
        LocalBotCompanionPath path; path.everyone = &everyone;
        director.setGroups({{1, {leader.guid, priest, druid}}});
        for (int i = 0; i < 16; ++i) {
            everyone = {&leader}; for (auto& p : players) everyone.push_back(&p);
            director.tick(.25f, w, players, &npcs, &command, nullptr, &path);
        }
        assert(director.state(priest)->role == LocalBotRole::Healer && director.state(druid)->role == LocalBotRole::Tank);
        const auto bears = std::count_if(log.begin(), log.end(), [](const auto& c) { return c.action == LocalAction::CastSpell && c.id == 5487; });
        assert(bears == 1 && players[1].formSpellId == 5487 && players[1].attackTarget == npcs[0].guid);
        assert(std::any_of(log.begin(), log.end(), [](const auto& c) { return c.action == LocalAction::CastSpell && c.id == 6807; }));
        std::cout << "PASS bot druid tank: Bear Form known, the tank's place beside the healer, the form once, fights in it\n";
    }
    // Ground: a caster stepping back walks down the slope it stands on (the realm's height, not its own); at the edge of a
    // pit, straight back and to either side, it does not step back at all and fights on where it stands.
    {
        LocalWorldContent w = world; w.spells = {botSpell(133, 20, 0, 35, 30)};
        BotFixture f(w), g(w);
        float startX = 0, startY = 0; bool pit = false;
        const LocalGroundSampler slope = [&](uint32_t, float x, float, float, float) { LocalGroundSample s; s.grid = 50.f + .25f * (x - startX); return s; };
        const LocalGroundSampler cliff = [&](uint32_t, float x, float y, float, float) {
            LocalGroundSample s; s.grid = !pit || x >= startX - 1.f || std::hypot(x - startX, y - startY) <= 2.f ? 50.f : 20.f; return s; };
        f.ground = &slope; g.ground = &cliff;
        for (auto* x : {&f, &g}) {
            x->self().classId = 8; x->self().resourceType = LocalResourceType::Mana; x->self().mana = x->self().maxMana = 100000; x->self().knownSpells = {133};
            x->npcs = {creature(1, 10, x->bot().homeX + 25, x->bot().homeY)};
            x->npcs[0].health = x->npcs[0].maxHealth = 100000;
            x->playRealm([](LocalRealmPlayer&, const LocalRealmCommand& c, std::string& why) { if (c.action == LocalAction::CastSpell) return true; why = "Unsupported"; return false; });
        }
        startX = f.self().x;
        f.run(w, 10);
        assert(f.bot().standOff == LocalBotDirector::CasterRange && std::fabs(f.self().z - (50.f + .25f * (f.self().x - startX))) < .3f);
        { auto& n = f.npcs[0]; n.targetGuid = f.self().guid; n.x = f.self().x + 1.5f; n.y = f.self().y; }
        const float before = f.self().z;
        bool back = false;
        for (int i = 0; i < 12; ++i) { f.run(w, .25f); back = back || f.bot().activity == LocalBotActivity::BackingOff; }
        assert(back && f.self().z < before - 1.f && std::fabs(f.self().z - (50.f + .25f * (f.self().x - startX))) < .3f);
        startX = 0; g.run(w, 10);
        startX = g.self().x; startY = g.self().y; pit = true;
        { auto& n = g.npcs[0]; n.targetGuid = g.self().guid; n.x = g.self().x + 1.5f; n.y = g.self().y; }
        const size_t cast = casts(g, 133);
        back = false;
        for (int i = 0; i < 12; ++i) { g.run(w, .25f); back = back || g.bot().activity == LocalBotActivity::BackingOff; }
        assert(!back && std::hypot(g.self().x - startX, g.self().y - startY) < .01f && g.self().z == 50.f && casts(g, 133) > cast);
        std::cout << "PASS bot ground: a step back follows the realm's terrain height; at a pit it is not taken and the caster fights on\n";
    }
}

int main() {
    LocalWorldContent world;
    LocalItemDefinition custom; custom.id=800001; custom.name="Fixture Material"; custom.value=100; custom.stack=20;
    world.items.push_back(custom);
    goalDirectedBots(world); // independent of the market fixtures below
    commandPathBots(world);  // a copy: its items, spells and quests stay out of the market below
    smarterBots(world);      // likewise
    fourthPassBots(world);   // likewise
    assert(LocalAuctionPricing::buyoutFor(custom,1,.5f,4)==400);
    assert(LocalAuctionPricing::buyoutFor(custom,1,.5f,10)==1000);
    assert(LocalAuctionPricing::buyoutFor(custom,1,.5f,1)==400);
    assert(LocalAuctionPricing::buyoutFor(custom,1,.5f,15)==1000);
    assert(LocalAuctionPricing::buyoutFor(custom,1,0.f,10)==980);
    assert(LocalAuctionPricing::buyoutFor(custom,1,1.f,10)==1020);
    custom.value=1; assert(LocalAuctionPricing::buyoutFor(custom,1,.5f,10)==10);
    custom.value=0; assert(LocalAuctionPricing::buyoutFor(custom,1,.5f,10)==0);
    custom.value=UINT32_MAX;
    assert(LocalAuctionPricing::buyoutFor(custom,UINT16_MAX,1.f,10)==LocalAuctionPricing::MoneyCap);
    custom.value=100;
    assert(LocalAuctionPricing::buyoutFor(custom,1,std::numeric_limits<float>::quiet_NaN(),10)==1000);
    const auto* tiger=localAuctionMetadata(49284); assert(tiger && tiger->has(LocalAuctionItemMetadata::TcgMount) && tiger->mountSpell);
    const auto* tigerItem=world.item(tiger->id);
    assert(LocalAuctionPricing::buyoutFor(*tigerItem,1,0.f,4)==LocalAuctionPricing::MoneyCap);
    assert(LocalAuctionPricing::bidFor(LocalAuctionPricing::MoneyCap)==LocalAuctionPricing::MoneyCap);
    assert(LocalAuctionPricing::rarityPremiumBasisPoints(0)==10000);
    assert(LocalAuctionPricing::rarityPremiumBasisPoints(10000)==10000);
    assert(LocalAuctionPricing::rarityPremiumBasisPoints(100)>LocalAuctionPricing::rarityPremiumBasisPoints(1000));
    assert(LocalAuctionPricing::rarityPremiumBasisPoints(1000)>LocalAuctionPricing::rarityPremiumBasisPoints(5000));
    assert(LocalAuctionPricing::rarityPremiumBasisPoints(1)<=80000);
    std::cout << "PASS market pricing: 4..10 multiplier, quality metadata, bounded small spreads, TCG cap, overflow\n";

    LocalBotDirector market;
    std::vector<LocalRealmPlayer> bots;
    market.setEnabled(false); market.setSeed(77);
    fillMarket(market,world,bots);
    assert(bots.empty() && market.bots().empty());
    assert(market.auctions().size()==LocalBotDirector::MaxMarketAuctions);
    unsigned materials=0;
    for(const auto& listing:market.auctions()) {
        assert(LocalBotDirector::isMarketSeller(listing.seller));
        const auto* meta=localAuctionMetadata(listing.itemId);assert(meta);
        if(meta->has(LocalAuctionItemMetadata::Material))++materials;
    }
    assert(materials>=40);
    const auto posted=market.auctions();
    const auto idleReads=itemReads;
    for(int i=0;i<120;++i)market.tick(1.f,world,bots);
    assertPostedPrices(market,posted);
    assert(itemReads==idleReads); // a full board needs no item I/O or price rerolls
    LocalBotDirector savedMarket;
    std::string message;
    assert(savedMarket.restoreAuctions(posted,message));
    savedMarket.tick(1.f,world,bots);
    assertPostedPrices(savedMarket,posted);
    LocalRealmPlayer buyer; buyer.guid=101; buyer.money=LocalAuctionPricing::MoneyCap;
    const auto initial=market.auctions().front();
    assert(market.buyout(initial.id,buyer,world,message));
    assert(count(buyer,initial.itemId)==0 && market.deliveries().size()==1);
    assert(market.deliver(buyer,world)); // Unit-level escrow claim; the realm migrates this to mail.
    assert(buyer.money==LocalAuctionPricing::MoneyCap-initial.buyout && count(buyer,initial.itemId)==initial.count);
    assert(market.deliveries().empty()); // virtual seller proceeds cannot fill human escrow forever
    assert(!market.buyout(initial.id,buyer,world,message));
    const auto remaining=market.auctions();
    for(int i=0;i<65;++i)market.tick(1.f,world,bots);
    assert(market.auctions().size()==LocalBotDirector::MaxMarketAuctions);
    assertPostedPrices(market,remaining);
    market.setEnabled(true);market.populate(world,buyer,bots);assert(!bots.empty());
    market.setEnabled(false);market.clear(bots);assert(bots.empty());
    assert(!market.auctions().empty());
    for(int i=0;i<4000;++i)market.tick(1.f,world,bots);
    assert(market.auctions().size()<=LocalBotDirector::MaxMarketAuctions && market.deliveries().empty());
    std::cout << "PASS independent market: no walking bots, bounded stock, material supply, purchase, expiry/restock\n";

    // Distinguish a per-listing draw from one random choice shared by the whole
    // realm. Non-overlapping price bands also verify every generated quote.
    LocalWorldContent rareWorld=world;
    for(const uint32_t mountId:{13335u,19872u,19902u,30480u,32768u,35513u,
                               49282u,49283u,49284u,49290u,54068u}) {
        const auto* data=localAuctionMetadata(mountId);assert(data && data->mountSpell);
        LocalSpellDefinition supported;supported.id=data->mountSpell;supported.mountDisplayId=1;
        rareWorld.spells.push_back(supported);
    }
    std::array<unsigned,7> multiplierCounts{};
    bool competingQuotes=false;
    unsigned rareDrops=0,tcgMounts=0;
    for(uint32_t seed=1;seed<=64;++seed) {
        LocalBotDirector sample; sample.setSeed(seed);
        fillMarket(sample,rareWorld,bots);
        std::array<bool,7> seen{};
        unsigned materialCount=0,mountCount=0;
        for(const auto& listing:sample.auctions()) {
            const auto* item=rareWorld.item(listing.itemId); assert(item);
            const auto* data=localAuctionMetadata(listing.itemId); assert(data);
            materialCount+=data->has(LocalAuctionItemMetadata::Material);
            if(data->has(LocalAuctionItemMetadata::Mount)) {
                ++mountCount;
                assert(rareWorld.spell(data->mountSpell));
                rareDrops+=data->has(LocalAuctionItemMetadata::DropMount);
                if(data->has(LocalAuctionItemMetadata::TcgMount)) {
                    ++tcgMounts;
                    assert(listing.bid==LocalAuctionPricing::MoneyCap && listing.buyout==listing.bid);
                }
            }
            assert(listing.buyout>=LocalAuctionPricing::buyoutFor(*item,listing.count,0.f,4));
            assert(listing.buyout<=LocalAuctionPricing::buyoutFor(*item,listing.count,1.f,10));
            unsigned matches=0,matched=0;
            for(unsigned multiplier=4;multiplier<=10;++multiplier) {
                if(listing.buyout>=LocalAuctionPricing::buyoutFor(*item,listing.count,0.f,multiplier) &&
                   listing.buyout<=LocalAuctionPricing::buyoutFor(*item,listing.count,1.f,multiplier)) {
                    ++matches;matched=multiplier-4;
                }
            }
            assert(matches); // includes premiums and copper rounding
            if(matches==1) {++multiplierCounts[matched];seen[matched]=true;}
            for(const auto& rival:sample.auctions())
                if(rival.itemId==listing.itemId && rival.seller!=listing.seller &&
                   uint64_t(rival.buyout)*listing.count!=uint64_t(listing.buyout)*rival.count)
                    competingQuotes=true;
        }
        assert(materialCount>=40 && mountCount<=2);
        assert(std::count(seen.begin(),seen.end(),true)>=4);
    }
    for(const auto occurrences:multiplierCounts)assert(occurrences>200);
    assert(competingQuotes && rareDrops && tcgMounts);
    std::cout << "PASS autonomous seller prices: all seven 4..10 choices across 64 seeds, competing quotes, supported rare/TCG supply, stable refill/reload\n";

    // A full virtual market leaves 32 posting places. Player prices and bid
    // escrow remain exactly as posted through both a refresh and a reload.
    LocalRealmPlayer holder;holder.guid=401;holder.name="Holder";holder.inventory={{800001,20},{800001,13}};holder.money=1000000; // 4.976 each listing pays its deposit
    for(int batch=0;batch<2;++batch)
        assert(savedMarket.listStacksPriced(holder,800001,1,16,100,LocalAuctionPricing::MoneyCap,720,world,message));
    assert(savedMarket.auctions().size()==LocalBotDirector::MaxAuctions && count(holder,800001)==1);
    assert(!savedMarket.listItemPriced(holder,800001,1,100,LocalAuctionPricing::MoneyCap,720,world,message));
    LocalRealmPlayer bidder;bidder.guid=402;bidder.money=LocalAuctionPricing::MoneyCap;
    const auto marketId=posted.front().id;
    assert(savedMarket.placeBid(marketId,bidder,auction(savedMarket,marketId).bid,message));
    const auto playerId=savedMarket.auctions().back().id;
    assert(savedMarket.placeBid(playerId,bidder,100,message));
    const auto protectedPrices=savedMarket.auctions();
    savedMarket.tick(61.f,world,bots);
    assertPostedPrices(savedMarket,protectedPrices);
    LocalBotDirector reloadWithBids;
    assert(reloadWithBids.restoreAuctions(savedMarket.auctions(),message));
    reloadWithBids.tick(61.f,world,bots);
    assertPostedPrices(reloadWithBids,protectedPrices);
    std::cout << "PASS player capacity and authority: 32 reserved places, unchanged manual prices and active bids on refresh/reload\n";

    LocalBotDirector exchange;
    // 4.976 a listing pays AuctionHouseMgr::GetAuctionDeposit (here the 100 copper minimum) and a sale returns
    // bid + deposit - cut (5 %); 4.1881 cancelling with a bid costs the cut of that bid (HandleAuctionRemoveItem).
    LocalRealmPlayer seller; seller.guid=201;seller.name="Seller";seller.inventory={{800001,20}};seller.money=104;
    LocalRealmPlayer first;first.guid=202;first.money=10000;
    LocalRealmPlayer second;second.guid=203;second.money=10000;
    assert(exchange.listItemPriced(seller,800001,5,100,500,720,world,message));
    auto id=exchange.auctions().front().id;
    assert(count(seller,800001)==15);
    assert(!exchange.buyout(id,seller,world,message));
    assert(exchange.placeBid(id,first,100,message));assert(first.money==9900);
    assert(exchange.placeBid(id,first,105,message));assert(first.money==9895);
    assert(exchange.placeBid(id,second,111,message));assert(second.money==9889);
    assert(exchange.deliver(first,world));assert(first.money==10000);
    assert(seller.money==4 && localAuctionCancelPenalty(auction(exchange,id))==5);
    assert(!exchange.cancelAuction(id,seller,message) && seller.money==4); // the cut of the 111 bid is not affordable
    assert(exchange.buyout(id,second,world,message));assert(second.money==9500);
    assert(count(second,800001)==0 && exchange.deliver(second,world));
    assert(count(second,800001)==5);
    assert(exchange.deliver(seller,world));assert(seller.money==4+500+100-25);
    assert(!exchange.deliver(seller,world));assert(seller.money==579);
    assert(exchange.listItemPriced(seller,800001,5,100,500,720,world,message));assert(seller.money==479);
    id=exchange.auctions().front().id;
    assert(exchange.cancelAuction(id,seller,message));assert(seller.money==479); // no bid: no penalty, deposit kept
    auto pending=exchange.deliveries();
    LocalBotDirector restored;
    assert(restored.restoreAuctions(exchange.auctions(),message));assert(restored.restoreDeliveries(pending));
    assert(restored.deliver(seller,world));assert(count(seller,800001)==15);
    assert(!restored.deliver(seller,world));
    // Expiration settles a bid even while playerbots remain disabled.
    assert(exchange.listItemPriced(seller,800001,1,100,500,720,world,message));
    id=exchange.auctions().front().id;
    assert(exchange.placeBid(id,first,100,message));
    exchange.tick(43201.f,world,bots);
    assert(exchange.deliver(first,world));assert(count(first,800001)==1);
    assert(exchange.deliver(seller,world));assert(seller.money==479-100+100+100-5);
    // 4.1881 cancelling with an affordable bid: the seller pays the cut, the bidder gets the bid back, the item returns.
    assert(exchange.listItemPriced(seller,800001,1,100,500,720,world,message));
    id=exchange.auctions().back().id; // the market refilled after the expiry tick; the new listing is the last
    assert(exchange.placeBid(id,second,200,message));
    { const auto before=second.money; const auto sellerBefore=seller.money;
      assert(exchange.cancelAuction(id,seller,message) && seller.money==sellerBefore-10 && std::none_of(exchange.auctions().begin(),exchange.auctions().end(),[&](const auto& a){return a.id==id;}));
      assert(exchange.deliver(second,world) && second.money==before+200);
      assert(exchange.deliver(seller,world) && count(seller,800001)>=1); }
    std::cout << "PASS transactions: escrow/refund, bid increment, own-auction guard, buyout delta, cancel/reload, expiry\n";

    // 4.1887 separate houses (AuctionHouseMgr::GetAuctionsMap / GetAuctionHouseEntryFromFactionTemplate): the
    // auctioneer's FactionTemplate ourMask picks Alliance (2), Horde (6) or neutral (7); AuctionHouse.dbc row 7 is
    // the neutral house at 25 % deposit / 15 % cut, rows 2 and 6 at 5 / 5.
    static_assert(localAuctionHouseFor(2) == kLocalAuctionHouseAlliance && localAuctionHouseFor(4) == kLocalAuctionHouseHorde &&
                  localAuctionHouseFor(0) == kLocalAuctionHouseNeutral && localAuctionHouseFor(2, false) == kLocalAuctionHouseNeutral);
    assert(localAuctionDeposit(1000, 10, 1440, kLocalAuctionHouseAlliance) == 3000 &&
           localAuctionDeposit(1000, 10, 1440, kLocalAuctionHouseNeutral) == 15000);
    assert(localAuctionCut(1000, kLocalAuctionHouseHorde) == 50 && localAuctionCut(1000, kLocalAuctionHouseNeutral) == 150);
    {
        LocalBotDirector houses;
        LocalRealmPlayer hSeller; hSeller.guid=301; hSeller.name="Gadget"; hSeller.inventory={{800001,10}}; hSeller.money=100000;
        LocalRealmPlayer hBuyer; hBuyer.guid=302; hBuyer.money=100000;
        assert(houses.listItemPriced(hSeller,800001,1,100,500,720,world,message,kLocalAuctionHouseNeutral));
        const auto neutralId = houses.auctions().back().id;
        assert(houses.auctions().back().houseId == kLocalAuctionHouseNeutral);
        assert(houses.listItemPriced(hSeller,800001,1,100,500,720,world,message,kLocalAuctionHouseHorde));
        const auto hordeId = houses.auctions().back().id;
        // The neutral house does not show or sell the Horde listing, and vice versa.
        assert(!houses.buyout(hordeId,hBuyer,world,message,kLocalAuctionHouseNeutral) && hBuyer.money==100000);
        assert(!houses.placeBid(neutralId,hBuyer,100,message,kLocalAuctionHouseAlliance));
        assert(!houses.cancelAuction(hordeId,hSeller,message,kLocalAuctionHouseAlliance));
        assert(houses.buyout(neutralId,hBuyer,world,message,kLocalAuctionHouseNeutral) && hBuyer.money==99500);
        // The neutral sale returns bid + deposit - 15 % cut.
        const auto before = hSeller.money;
        assert(houses.deliver(hSeller,world) && hSeller.money==before+500+100-75);
        assert(houses.cancelAuction(hordeId,hSeller,message,kLocalAuctionHouseHorde));
        auto saved = houses.auctions();
        if (!saved.empty()) { saved.front().houseId = 3; LocalBotDirector bad; assert(!bad.restoreAuctions(saved,message)); }
    }
    std::cout << "PASS houses: Alliance, Horde and neutral boards, per-house rates, cross-house actions refused\n";

    LocalBotDirector full;
    seller.inventory={{800001,1}};
    assert(full.listItemPriced(seller,800001,1,100,500,720,world,message));
    id=full.auctions().front().id;
    buyer.inventory.assign(LocalGameplay::MaxInventory,{800001,20});
    const auto money=buyer.money;
    assert(buyer.money==money && full.auctions().size()==1);
    assert(!full.listItemPriced(seller,800001,1,100,500,1,world,message));
    auto bad=full.auctions();bad.push_back(bad.front());
    assert(!full.restoreAuctions(bad,message));assert(full.auctions().size()==1);
    assert(!full.restoreDeliveries({{0,800001,0,1}}));
    assert(full.buyout(id,buyer,world,message));assert(buyer.money==money-500 && full.auctions().empty());
    assert(!full.deliver(buyer,world)); // Full bags retain purchased goods in escrow.
    std::cout << "PASS rejected transactions leave money/items unchanged; malformed restored state rejected\n";

    LocalBotDirector bulk;
    seller.inventory={{800001,20}};seller.money=400; // 4.976 four stacks, four 100-copper deposits
    assert(!bulk.listStacksPriced(seller,800001,5,5,100,500,720,world,message));
    assert(count(seller,800001)==20 && bulk.auctions().empty());
    assert(bulk.listStacksPriced(seller,800001,5,4,100,500,720,world,message));
    assert(count(seller,800001)==0 && bulk.auctions().size()==4 && seller.money==0);
    assert(!bulk.listStacksPriced(seller,800001,1,0,100,500,720,world,message));
    std::cout << "PASS bulk listings commit all stacks together or leave original bags/board unchanged\n";

    LocalBotDirector mounts;
    LocalAuction rare; rare.id=1;rare.itemId=tiger->id;rare.count=1;
    rare.bid=rare.buyout=LocalAuctionPricing::MoneyCap;rare.seller=0x0A11000000000001ULL;
    rare.sellerName="Aldren";rare.remainingSeconds=1000;
    assert(mounts.restoreAuctions({rare},message));
    buyer.inventory.clear();buyer.money=LocalAuctionPricing::MoneyCap;
    assert(!mounts.buyout(rare.id,buyer,world,message));
    assert(buyer.money==LocalAuctionPricing::MoneyCap && buyer.inventory.empty());
    LocalSpellDefinition groundMount;groundMount.id=tiger->mountSpell;groundMount.mountDisplayId=21974;
    world.spells.push_back(groundMount);
    assert(mounts.buyout(rare.id,buyer,world,message));
    assert(mounts.deliver(buyer,world));
    assert(buyer.money==0 && count(buyer,tiger->id)==1 && mounts.deliveries().empty());
    std::cout << "PASS mount purchases require supported learned mount spell; TCG costs exactly local gold cap\n";
}
