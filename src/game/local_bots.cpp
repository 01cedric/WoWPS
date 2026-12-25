#include "game/local_item_durations.hpp"
#include "game/local_bots.hpp"
#include "game/local_bot_avoidance.hpp"
#include "game/local_unit_movement.hpp"
#include "game/local_inventory_layout.hpp"
#include "game/local_auction_catalog.hpp"
#include "game/local_mount.hpp"
#include "game/local_chat.hpp"
#include "game/local_stand_state.hpp"
#include "game/pet_action.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <array>
#include <limits>
#include <tuple>

namespace wowee::game {
namespace {

/// Names for the bot roster. Ordinary given names rather than anything that
/// reads as a label: a roster of "Bot 1".."Bot 16" tells a player they are
/// alone more loudly than an empty roster would.
constexpr const char* kBotNames[] = {
    "Aldren",  "Brynja",  "Corvin",  "Dalia",   "Eirik",   "Fenna",
    "Gorim",   "Halvar",  "Ilka",    "Joren",   "Kesta",   "Lorin",
    "Mirren",  "Nadia",   "Oskar",   "Perrin",
};
constexpr size_t kBotNameCount = sizeof(kBotNames) / sizeof(kBotNames[0]);

bool humanRecipient(uint64_t guid) {
    return guid && (guid & 0xffff000000000000ULL) != kLocalBotGuidPrefix &&
        !LocalBotDirector::isMarketSeller(guid);
}

float distanceSq(const LocalRealmPlayer& a, float x, float y, float z) {
    const float dx = a.x - x, dy = a.y - y, dz = a.z - z;
    return dx * dx + dy * dy + dz * dz;
}

/// Total of an item across a player's bags.
uint16_t carried(const LocalRealmPlayer& player, uint32_t itemId) {
    uint32_t total = 0;
    for (const auto& stack : player.inventory) {
        if (stack.itemId == itemId) total += stack.count;
    }
    return static_cast<uint16_t>(std::min<uint32_t>(total, 65535));
}

/// Take `count` of an item out of a player's bags. Returns what was actually
/// removed, which is what a caller must credit rather than what it asked for.
uint16_t removeCarried(LocalRealmPlayer& player, uint32_t itemId, uint16_t count) {
    normalizeLocalInventory(player);
    uint16_t removed = 0;
    for (auto it = player.inventory.begin(); it != player.inventory.end() && removed < count;) {
        if (it->itemId != itemId) { ++it; continue; }
        const uint16_t take = static_cast<uint16_t>(std::min<uint32_t>(count - removed, it->count));
        it->count = static_cast<uint16_t>(it->count - take);
        removed = static_cast<uint16_t>(removed + take);
        if (it->count == 0) it = player.inventory.erase(it);
        else ++it;
    }
    return removed;
}

/// Remove one concrete, transferable stack slice and return its instance
/// snapshot. Auction escrow must retain the exact roll/enchant/durability state
/// instead of recreating an item from the template at delivery time.
bool takeCarriedSnapshot(LocalRealmPlayer& player,uint32_t itemId,uint16_t count,LocalItemStack& out) {
    normalizeLocalInventory(player);
    for(auto it=player.inventory.begin();it!=player.inventory.end();++it){
        if(it->itemId!=itemId || it->count<count || !validLocalItemInstance(*it) ||
           it->instance.soulbound || (it->instance.instanceFlags&1u))continue;
        out=*it;out.count=count;out.bagSlot=255;it->count-=count;
        if(!it->count)player.inventory.erase(it);
        return true;
    }
    return false;
}

/// Put items into a player's bags, respecting the stack size and the bag
/// limit. Returns false and changes nothing when they will not fit - a partial
/// delivery would take the buyer's gold for half an order.
bool giveCarried(LocalRealmPlayer& player, const LocalItemDefinition& item, uint16_t count) {
    auto candidate = player.inventory;
    const auto layout=localInventoryLayout(player);for(size_t i=0;i<candidate.size()&&i<layout.size();++i)candidate[i].bagSlot=layout[i];
    uint16_t remaining = count;
    const uint16_t stackSize = std::max<uint16_t>(1, item.stack);
    for (auto& stack : candidate) {
        if (remaining == 0) break;
        if (stack.itemId != item.id || stack.count >= stackSize) continue;
        const uint16_t room = static_cast<uint16_t>(stackSize - stack.count);
        const uint16_t put = std::min(room, remaining);
        stack.count = static_cast<uint16_t>(stack.count + put);
        remaining = static_cast<uint16_t>(remaining - put);
    }
    // a free cell of the backpack or a bag that takes the item, for every new stack.
    LocalRealmPlayer probe = player; probe.inventory = candidate;
    uint32_t freeCells = localInventoryFreeCells(probe, item.id);
    while (remaining > 0) {
        if (!freeCells) return false;
        --freeCells;
        const uint16_t put = std::min(stackSize, remaining);
        candidate.push_back({item.id, put});
        remaining = static_cast<uint16_t>(remaining - put);
    }
    player.inventory = std::move(candidate);
    normalizeLocalInventory(player);
    return true;
}

/// Walking pace toward a point. Bots are scenery with agency, not racers. The
/// realm has no navmesh, so height follows the home plane: a bot that walked
/// off a cliff would be a bot falling forever.
bool strollToward(LocalRealmPlayer& player, float x, float y, float homeZ, float seconds) {
    const float dx = x - player.x;
    const float dy = y - player.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.5f) return false;
    const float step = std::min(2.5f * seconds, length);
    player.x += dx / length * step;
    player.y += dy / length * step;
    player.z = homeZ;
    player.orientation = std::atan2(dy, dx);
    ++player.positionRevision;
    return true;
}

/// UNIT_FLAG_NON_ATTACKABLE, UNIT_FLAG_IMMUNE_TO_PC and UNIT_FLAG_NOT_SELECTABLE:
/// a creature a player cannot fight, whatever its faction says.
constexpr uint32_t kBotUnattackableFlags = 0x2u | 0x100u | 0x2000000u;

/// A living open-world creature on the bot's map.
bool besideBot(const LocalRealmNpc& n, const LocalRealmPlayer& p) {
    return !n.dead && n.health && !n.npcDespawned && !n.npcHidden && !n.npcUnsummoned &&
        !n.scriptActorRetired && !n.npcCompanion && n.mapId == p.mapId && !n.instanceId;
}
bool serviceNpc(const LocalRealmNpc& n) {
    return n.vendor || n.repairer || n.auctioneer || n.innkeeper || n.banker || n.flightMaster ||
        n.questGiver || n.classTrainer || n.professionTrainer || n.battlemaster;
}
float planarSq(float ax, float ay, float bx, float by) {
    const float dx = ax - bx, dy = ay - by;
    return dx * dx + dy * dy;
}
uint32_t percentOf(uint32_t value, uint32_t max) {
    return max ? uint32_t(std::min<uint64_t>(100, uint64_t(value) * 100 / max)) : 100;
}

/// Run toward a point at `speed`, stopping `stopAt` yards short. Without a
/// height map, height runs linearly from where the bot is to the destination's
/// own ground height (a spawn, an auctioneer or the home point) - the home-plane
/// rule of the stroll when both lie on the same ground.
bool runToward(LocalRealmPlayer& p, float x, float y, float z, float speed, float seconds, float stopAt) {
    const float dx = x - p.x, dy = y - p.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length <= stopAt + 0.05f) return false;
    const float step = std::min(speed * seconds, length - stopAt);
    if (step <= 0) return false;
    p.x += dx / length * step;
    p.y += dy / length * step;
    p.z += (z - p.z) * (step / length);
    p.orientation = std::atan2(dy, dx);
    ++p.positionRevision;
    return true;
}
/// Turn to face a point (the realm's melee needs the victim in front).
bool face(LocalRealmPlayer& p, float x, float y) {
    const float dx = x - p.x, dy = y - p.y;
    if (dx * dx + dy * dy < 0.01f) return false;
    const float o = std::atan2(dy, dx);
    if (std::fabs(o - p.orientation) < 0.01f) return false;
    p.orientation = o;
    ++p.positionRevision;
    return true;
}
const LocalRealmNpc* findNpc(const std::vector<LocalRealmNpc>& npcs, uint64_t guid) {
    if (!guid) return nullptr;
    for (const auto& n : npcs) if (n.guid == guid) return &n;
    return nullptr;
}

/// The worn items' durability as a percentage of their maximum (Player::DurabilityLoss* lowers it, a repair restores it),
/// each worn slot's stack as localWornStack picks it; 100 with nothing that wears.
uint32_t wornDurabilityPct(const LocalRealmPlayer& p) {
    uint64_t current = 0, maximum = 0;
    for (size_t slot = 0; slot < p.equipment.size(); ++slot) {
        const uint32_t id = p.equipment[slot];
        if (!id) continue;
        auto skip = std::count(p.equipment.begin(), p.equipment.begin() + ptrdiff_t(slot), id);
        for (const auto& s : p.inventory) if (s.itemId == id && s.count) {
            if (skip--) continue;
            if (s.instance.maxDurability) { current += s.instance.curDurability; maximum += s.instance.maxDurability; }
            break;
        }
    }
    return maximum ? uint32_t(current * 100 / maximum) : 100;
}

/// A spell a bot may cast from its spellbook in a fight: a plain, supported, cast-at-a-unit spell of its own. Forms,
/// mounts, pets, channels, ground-targeted, out-of-combat, item and multi-cast spells are a player's deliberate choice,
/// not a rotation's.
bool botCastable(const LocalSpellDefinition& d) {
    return d.unsupportedReason.empty() && !d.passive && !d.triggeredOnly && !d.npcOnly && !d.itemSpell && !d.mountDisplayId &&
        !d.formId && !d.channelProfile && !d.summonPetEntry && !d.hunterPetAction && !d.castButtonsCount && !d.talentSpecSelect &&
        !d.sourceNotInCombat && !d.dstChannelTarget && !d.summonGuardianAtDest && !d.learnSpells[0];
}
/// Its cost against the pool it would spend: the active class resource (resourceType 255) or that very pool, a rage or
/// runic power cost in tenths as Spell.dbc stores it (localSpellBaseResourceCost's unit); mana's ManaCostPercentage of
/// the maximum - an upper bound of the base mana the cast path charges. Talent cost modifiers are the cast path's.
bool botAffordable(const LocalRealmPlayer& p, const LocalSpellDefinition& d) {
    const uint8_t pool = uint8_t(p.resourceType);
    if (d.resourceType != 255 && d.resourceType != pool) return false;
    const uint64_t unit = (pool == 1 || pool == 6) ? 10 : 1;
    const uint64_t cost = (uint64_t(d.mana) + (pool == 0 ? uint64_t(p.maxMana) * d.manaPercent / 100 : 0) + unit - 1) / unit;
    return cost <= p.mana;
}
/// How far it reaches: its range, a melee strike NOMINAL_MELEE_RANGE (5 yd), a caster-centred area its radius.
float botReach(const LocalSpellDefinition& d) {
    if (d.range <= 0 && d.areaRadius > 0) return d.areaRadius;
    return std::max(d.range, 5.0f);
}
bool botMeleeStrike(const LocalSpellDefinition& d) {
    return d.weaponStrike || d.nextSwing || d.meleeSpecialProfile || botReach(d) <= 5.0f;
}

/// The unit it is fighting: its melee victim, else the target of its running Auto Shot (the realm's ranged path clears
/// attackTarget when the shot starts, as Unit::AttackStop does for the auto-repeat spell).
uint64_t engagedTarget(const LocalRealmPlayer& p) {
    return p.attackTarget ? p.attackTarget : p.rangedAutoSpellId ? p.rangedTarget : 0;
}
/// localStopRangedAuto's fields (local_ranged.hpp, kept out of this unit): the shot ends, its recovery stays.
void stopShooting(LocalRealmPlayer& p) { p.rangedAutoSpellId = 0; p.rangedTarget = 0; p.rangedWeapon = 0; }
bool knows(const LocalRealmPlayer& p, uint32_t spell) {
    return std::find(p.knownSpells.begin(), p.knownSpells.end(), spell) != p.knownSpells.end();
}
bool cooling(const LocalRealmPlayer& p, uint32_t id) {
    return std::any_of(p.cooldowns.begin(), p.cooldowns.end(), [&](const LocalCooldown& c) { return c.spellId == id && (c.remainingMs || c.infinite); });
}
bool resting(const std::vector<std::pair<uint32_t, float>>& rest, uint32_t id) {
    return std::any_of(rest.begin(), rest.end(), [&](const auto& r) { return r.first == id; });
}
void restFor(std::vector<std::pair<uint32_t, float>>& rest, uint32_t id, float seconds) {
    if (rest.size() >= 8) rest.erase(rest.begin());
    rest.emplace_back(id, seconds);
}
/// A hunter that may shoot: Auto Shot (75) known and not set aside, a ranged weapon worn (EQUIPMENT_SLOT_RANGED). The
/// ammunition, the weapon's kind and the range are the cast path's (localRangedAmounts); a refusal sets it aside.
bool hunterShooter(const LocalBotState& bot, const LocalRealmPlayer& p) {
    return p.classId == 3 && p.equipment[17] && knows(p, 75) && !resting(bot.spellRest, 75);
}
/// The gathering skills (SkillLine: Herbalism 182, Mining 186, Skinning 393) and the one a creature or node needs.
const LocalProfessionSkill* skill(const LocalRealmPlayer& p, uint32_t id) {
    for (const auto& s : p.professions) if (s.skillId == id) return &s;
    return nullptr;
}
/// What a command added to its bags (an item new to them or a larger stack): its gathered or skinned goods.
std::vector<std::pair<uint32_t, uint32_t>> bagCounts(const LocalRealmPlayer& p) {
    std::vector<std::pair<uint32_t, uint32_t>> out;
    for (const auto& s : p.inventory) {
        auto it = std::find_if(out.begin(), out.end(), [&](const auto& o) { return o.first == s.itemId; });
        if (it == out.end()) out.emplace_back(s.itemId, s.count); else it->second += s.count;
    }
    return out;
}
void noteGathered(LocalBotState& bot, const std::vector<std::pair<uint32_t, uint32_t>>& before, const LocalRealmPlayer& p) {
    for (const auto& [id, count] : bagCounts(p)) {
        const auto was = std::find_if(before.begin(), before.end(), [&](const auto& o) { return o.first == id; });
        if ((was != before.end() && was->second >= count) || std::find(bot.gathered.begin(), bot.gathered.end(), id) != bot.gathered.end()) continue;
        if (bot.gathered.size() >= 8) bot.gathered.erase(bot.gathered.begin());
        bot.gathered.push_back(id);
    }
}

} // namespace

// --- Pricing ---------------------------------------------------------------

uint32_t LocalAuctionPricing::rarityPremiumBasisPoints(uint16_t chance) {
    if (!chance || chance >= 10000) return 10000;
    // A bounded logarithmic premium: halving a documented drop probability
    // adds half the base price. Unknown reference/group probabilities are not
    // substituted with invented global rates.
    return uint32_t(std::min(80000.0, 10000.0 + 5000.0 * std::log2(10000.0 / chance)));
}

uint32_t LocalAuctionPricing::buyoutFor(const LocalItemDefinition& item, uint16_t count,
                                        float variation, uint32_t multiplier) {
    if (!count) return 0;
    const auto* metadata = localAuctionMetadata(item.id);
    if (metadata && metadata->has(LocalAuctionItemMetadata::TcgMount)) return MoneyCap;
    uint64_t unit = metadata ? metadata->sellPrice : item.value;
    if (!unit && metadata && metadata->has(LocalAuctionItemMetadata::Material))
        unit = std::max<uint64_t>(100u,metadata->buyPrice / 4u);
    if (metadata && metadata->has(LocalAuctionItemMetadata::Mount))
        unit = std::max<uint64_t>({unit, metadata->buyPrice / 4u, 100000u});
    if (!unit) return 0; // unsellable/quest items must not acquire a fabricated vendor value
    constexpr uint32_t qualityBp[] = {10000, 10000, 15000, 30000, 60000, 100000, 100000};
    const auto quality = metadata ? std::min<unsigned>(metadata->quality, 6) : 1u;
    uint64_t base = unit * uint64_t(count) * std::clamp(multiplier, MinMultiplier, MaxMultiplier);
    // Clamp between factors, keeping every multiplication within uint64_t.
    base = std::min<uint64_t>(base, MoneyCap);
    base = std::min<uint64_t>(base * qualityBp[quality] / 10000u, MoneyCap);
    base = std::min<uint64_t>(base * rarityPremiumBasisPoints(metadata ? metadata->dropChanceBp : 0) / 10000u, MoneyCap);
    if (metadata && metadata->has(LocalAuctionItemMetadata::Mount))
        base = std::min<uint64_t>(base * 25u, MoneyCap);
    if (base >= MoneyCap) return MoneyCap;
    if (!std::isfinite(variation)) variation = .5f;
    // Two percent, capped at two gold per stack: cheap materials move by
    // copper/silver, never by an arbitrary multi-gold surcharge.
    const int64_t spread = static_cast<int64_t>(std::max<uint64_t>(1, std::min<uint64_t>(base / 50u, 20000u)));
    const int64_t shift = static_cast<int64_t>((std::clamp(variation, 0.f, 1.f) * 2.0 - 1.0) * double(spread));
    return uint32_t(std::clamp<int64_t>(int64_t(base) + shift, 1, MoneyCap));
}

uint32_t LocalAuctionPricing::bidFor(uint32_t buyout) {
    if (buyout == MoneyCap) return MoneyCap; // cap-priced collectibles do not auction below the cap
    const uint32_t bid = uint32_t(uint64_t(buyout) * 3u / 4u);
    return std::max<uint32_t>(bid, 1);
}

// --- Director --------------------------------------------------------------

uint32_t LocalBotDirector::nextRandom(uint32_t& state) {
    // xorshift32. Reproducible and cheap; this drives wandering and price
    // variation, not anything that needs statistical quality.
    if (state == 0) state = 0x9e3779b9u;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

float LocalBotDirector::randomUnit(uint32_t& state) {
    return static_cast<float>(nextRandom(state) >> 8) / 16777216.0f;
}

uint32_t LocalBotDirector::randomPriceMultiplier(uint32_t& state) {
    constexpr auto choices = LocalAuctionPricing::MaxMultiplier - LocalAuctionPricing::MinMultiplier + 1u;
    return LocalAuctionPricing::MinMultiplier + nextRandom(state) % choices;
}

void LocalBotDirector::setBotCount(size_t count) {
    botCount_ = std::min(count, MaxBots);
}

bool LocalBotDirector::isBot(uint64_t guid) const {
    return (guid & 0xffff000000000000ULL) == kLocalBotGuidPrefix;
}

bool LocalBotDirector::isMarketSeller(uint64_t guid) {
    return (guid & 0xffff000000000000ULL) == 0x0A11000000000000ULL;
}

bool LocalBotDirector::refreshMarket(const LocalWorldContent& content) {
    struct Pools {
        std::vector<const LocalAuctionItemMetadata*> materials, other, drops, tcg;
        Pools() {
            for (const auto& item : kLocalAuctionItems) {
                if (!item.has(LocalAuctionItemMetadata::Supply)) continue;
                auto& pool = item.has(LocalAuctionItemMetadata::TcgMount) ? tcg :
                    item.has(LocalAuctionItemMetadata::DropMount) ? drops :
                    item.has(LocalAuctionItemMetadata::Material) ? materials : other;
                pool.push_back(&item);
            }
        }
    };
    static const Pools pools;
    size_t marketCount = 0, materials = 0, mounts = 0;
    bool changed = false;
    for (const auto& listing : auctions_) {
        if (!isMarketSeller(listing.seller) && !isBot(listing.seller)) continue;
        ++marketCount;
        const auto* data = localAuctionMetadata(listing.itemId);
        if (data && data->has(LocalAuctionItemMetadata::Material)) ++materials;
        if (data && data->has(LocalAuctionItemMetadata::Mount)) ++mounts;
    }
    // Posted prices stay fixed for the life of a listing, including saved
    // listings and auctions with bids. Competition comes from each new seller's
    // independent price, not rerolling the whole board on every refill pass.
    // At most twelve supply candidate reads per restock, never a full MPQ/catalog
    // sweep. The first board fills over several seconds; later updates are one
    // minute apart and leave at least 32 slots for player-owned auctions.
    for (unsigned attempt = 0; attempt < 12 && marketCount < MaxMarketAuctions &&
         auctions_.size() < MaxAuctions && nextAuctionId_ != UINT32_MAX; ++attempt) {
        const bool material = materials < 48 || (nextRandom(marketRandom_) % 2u == 0);
        const std::vector<const LocalAuctionItemMetadata*>* pool = material ? &pools.materials : &pools.other;
        const uint32_t rareRoll = nextRandom(marketRandom_) % 100u;
        if (marketCount >= 48 && mounts < 2 && rareRoll < 3 && !pools.drops.empty()) pool = &pools.drops;
        if (marketCount >= 48 && mounts < 2 && rareRoll == 99 && !pools.tcg.empty()) pool = &pools.tcg;
        if (pool->empty()) continue;
        const auto* data = (*pool)[nextRandom(marketRandom_) % pool->size()];
        // Competing sellers sometimes restock an existing commodity. Limit
        // duplicates so one popular item cannot crowd out the whole market.
        if (data->has(LocalAuctionItemMetadata::Material) && !auctions_.empty() && nextRandom(marketRandom_) % 3u == 0) {
            const auto& rival = auctions_[nextRandom(marketRandom_) % auctions_.size()];
            if (const auto* candidate = localAuctionMetadata(rival.itemId);
                candidate && candidate->has(LocalAuctionItemMetadata::Material) && candidate->has(LocalAuctionItemMetadata::Supply))
                data = candidate;
        }
        if (std::count_if(auctions_.begin(), auctions_.end(), [&](const LocalAuction& a) {return a.itemId == data->id;}) >= 3) continue;
        // Only supported mount spells may enter the market: a flying/vehicle
        // mount must not consume the player's gold while local use is missing.
        if (data->has(LocalAuctionItemMetadata::Mount) && !localMountSupported(content,data->id)) continue;
        const auto* item = content.item(data->id);
        if (!item) continue; // a custom/small catalog need not contain the shipped market data
        LocalAuction listing;
        listing.id = nextAuctionId_;
        listing.itemId = data->id;
        const bool isMaterial = data->has(LocalAuctionItemMetadata::Material);
        listing.count = uint16_t(isMaterial ? std::min<unsigned>(item->stack, 20u) : 1u);
        if (!listing.count) continue;
        // Draw separately in a defined order; sharing the RNG in two function
        // arguments would make their evaluation order compiler-dependent.
        const auto multiplier = randomPriceMultiplier(marketRandom_);
        const auto variation = randomUnit(marketRandom_);
        listing.buyout = LocalAuctionPricing::buyoutFor(*item, listing.count, variation, multiplier);
        if (!listing.buyout) continue;
        listing.bid = LocalAuctionPricing::bidFor(listing.buyout);
        const auto seller = nextRandom(marketRandom_) % kBotNameCount;
        listing.seller = 0x0A11000000000000ULL | (seller + 1u);
        listing.sellerName = kBotNames[seller];
        listing.remainingSeconds = AuctionDurationSeconds;
        // the simulated market (this realm's own seller pool, not an AC system) stocks the three houses in
        // turn by listing id, so each AuctionHouseObject gets its share without drawing from the RNG stream.
        static constexpr uint8_t kMarketHouses[3] = {kLocalAuctionHouseAlliance, kLocalAuctionHouseHorde, kLocalAuctionHouseNeutral};
        listing.houseId = kMarketHouses[listing.id % 3u];
        auctions_.push_back(std::move(listing));
        ++nextAuctionId_; ++marketCount;
        if (isMaterial) ++materials;
        if (data->has(LocalAuctionItemMetadata::Mount)) ++mounts;
        changed = true;
    }
    // Virtual buyers can buy sensibly priced player listings, so selling is
    // useful even with no other consoles or walking bots online. Their item
    // exits the market and proceeds/refunds use the same durable escrow.
    if (nextRandom(marketRandom_) % 4u == 0) {
        const auto buyerMultiplier = randomPriceMultiplier(marketRandom_);
        for (auto it = auctions_.begin(); it != auctions_.end(); ++it) {
            if (!humanRecipient(it->seller) || !it->buyout || it->remainingSeconds <= 0) continue;
            const size_t needed = 1 + size_t(humanRecipient(it->highestBidder));
            if (needed > MaxDeliveries - deliveries_.size()) continue;
            const auto* item = content.item(it->itemId);
            if (!item) continue;
            const auto fair = LocalAuctionPricing::buyoutFor(*item, it->count, .5f, buyerMultiplier);
            if (!fair || uint64_t(it->buyout) > uint64_t(fair) * 105u / 100u) continue;
            deliveries_.reserve(deliveries_.size() + needed);
            deliveries_.push_back({it->seller, 0, localAuctionProfit(*it, it->buyout), 0}); // 4.976
            if (humanRecipient(it->highestBidder)) deliveries_.push_back({it->highestBidder, 0, it->highestBid, 0});
            auctions_.erase(it); changed = true; break;
        }
    }
    marketTimer_ = marketCount < MaxMarketAuctions && auctions_.size() < MaxAuctions ? 1.f : 60.f;
    return changed;
}

void LocalBotDirector::clear(std::vector<LocalRealmPlayer>& players) {
    players.erase(std::remove_if(players.begin(), players.end(),
                                 [this](const LocalRealmPlayer& p) { return isBot(p.guid); }),
                  players.end());
    bots_.clear();
}

namespace {
/// One bot's character and state, as populate() and `.bot add` make them: its stream seeded, scattered around the
/// reference (angle and radius drawn first), its looks, and a level around the reference's (the spread drawn last).
void createBot(LocalBotState& bot, LocalRealmPlayer& player, uint64_t guid, uint32_t stream, const char* name,
               const LocalRealmPlayer& reference, float (*unit)(uint32_t&), uint32_t (*next)(uint32_t&)) {
    bot.guid = guid;
    bot.randomState = stream ? stream : 1u;
    player.guid = bot.guid;
    player.name = name;
    player.mapId = reference.mapId;
    player.instanceId = 0;   // bots stay in the open world
    // Scattered around the reference rather than stacked on it.
    const float angle = unit(bot.randomState) * 6.2831853f;
    const float radius = 12.0f + unit(bot.randomState) * 40.0f;
    player.x = reference.x + std::cos(angle) * radius;
    player.y = reference.y + std::sin(angle) * radius;
    player.z = reference.z;
    player.orientation = angle;
    player.race = reference.race;
    player.classId = reference.classId;
    player.gender = static_cast<uint8_t>(next(bot.randomState) & 1u);
    player.useFemaleModel = player.gender != 0;
    player.skin = static_cast<uint8_t>(next(bot.randomState) % 8u);
    player.face = static_cast<uint8_t>(next(bot.randomState) % 8u);
    player.hairStyle = static_cast<uint8_t>(next(bot.randomState) % 8u);
    player.hairColor = static_cast<uint8_t>(next(bot.randomState) % 8u);
    player.facialHair = static_cast<uint8_t>(next(bot.randomState) % 6u);
    // Around the host's own level, so the world they populate is the one
    // the player is actually in rather than a crowd of level ones.
    const int spread = static_cast<int>(next(bot.randomState) % 5u) - 2;
    player.level = static_cast<uint8_t>(
        std::clamp(static_cast<int>(reference.level) + spread, 1, 80));
    player.introSeen = true;
    player.gameplayInitialized = false;   // the realm gives it stats
}

void settleSpawn(LocalBotState& bot, LocalRealmPlayer& p,const LocalRealmPlayer& owner,const LocalGroundSampler* ground) {
    if (!ground || !*ground) return;
    const float dx=p.x-owner.x,dy=p.y-owner.y;
    for (float scale : {1.f,.5f,.25f,.1f,0.f}) {
        const float x=owner.x+dx*scale,y=owner.y+dy*scale;
        const float rise=std::min(12.f,2.5f+std::sqrt(dx*dx+dy*dy)*scale*.45f);
        const auto sample=(*ground)(owner.mapId,x,y,owner.z+rise,kLocalDefaultHeightSearch);
        const float z=localSelectGroundHeight(owner.z+rise,sample);
        if (!std::isfinite(z) || z<=kLocalInvalidHeight || std::fabs(z-owner.z)>rise) continue;
        p.x=bot.groundX=x; p.y=bot.groundY=y; p.z=bot.groundZ=z;
        bot.groundKnown=true;
        return;
    }
    p.x=owner.x;p.y=owner.y;p.z=owner.z;
}

// Keep the last heading across a seam or a refused step. Animations use
// movement flags derived from the accepted displacement, including stops.
struct BotMotion {
    LocalRealmPlayer& p;
    float x,y,yaw,seconds;
    ~BotMotion() {
        const float moved=planarSq(p.x,p.y,x,y);
        const bool walking=moved>.000001f && !p.dead && !p.castingSpellId;
        p.moveFlags &= ~(kLocalMoveForward|kLocalMoveWalking);
        if (walking) p.moveFlags |= kLocalMoveForward | (moved<seconds*seconds*16.f?kLocalMoveWalking:0u);
        const float delta=std::remainder(p.orientation-yaw,6.2831853f);
        const float limit=std::max(0.f,seconds)*5.6f;
        p.orientation=std::remainder(yaw+std::clamp(delta,-limit,limit),6.2831853f);
    }
};
} // namespace

void LocalBotDirector::populate(const LocalWorldContent& content,
                                const LocalRealmPlayer& reference,
                                std::vector<LocalRealmPlayer>& players) {
    if (!enabled_) {
        clear(players);
        return;
    }
    (void)content;
    // A dungeon coordinate is not a valid open-world spawn location.
    if (reference.instanceId || reference.flight.active || reference.dead) return;

    // Trim first: lowering the count must remove bots rather than leave
    // orphans wandering with no state behind them. `.bot add` companions are
    // not the roster's and stay.
    for (size_t roster = rosterSize(); roster > botCount_; --roster) {
        const auto last = std::find_if(bots_.rbegin(), bots_.rend(), [](const LocalBotState& b) { return !b.companion; });
        const uint64_t guid = last->guid;
        players.erase(std::remove_if(players.begin(), players.end(),
                                     [guid](const LocalRealmPlayer& p) { return p.guid == guid; }),
                      players.end());
        bots_.erase(std::next(last).base());
    }

    for (size_t i = rosterSize(); i < botCount_; ++i) {
        LocalBotState bot;
        LocalRealmPlayer player;
        // Each bot's stream is seeded from the realm seed and its own index, so
        // the roster is the same on every load of the same realm and the bots
        // do not all walk in step.
        createBot(bot, player, kLocalBotGuidPrefix | (i + 1), seed_ * 2654435761u + static_cast<uint32_t>(i + 1) * 40503u,
                  kBotNames[i % kBotNameCount], reference, &LocalBotDirector::randomUnit, &LocalBotDirector::nextRandom);

        settleSpawn(bot,player,reference,ground_);
        bot.homeX = player.x; bot.homeY = player.y; bot.homeZ = player.z;
        bot.targetX = player.x; bot.targetY = player.y; bot.targetZ = player.z;
        bot.decisionTimer = randomUnit(bot.randomState) * 6.0f;
        bot.auctionTimer = 20.0f + randomUnit(bot.randomState) * 90.0f;
        // Town is home until a service NPC is seen. The first visit is four to
        // six minutes in, spread by the opening delay rather than a new draw,
        // so the appearance and auction streams stay what they were.
        bot.townX = player.x; bot.townY = player.y; bot.townZ = player.z;
        bot.townTimer = 240.0f + bot.decisionTimer * 20.0f;

        bots_.push_back(bot);
        players.push_back(std::move(player));
    }
}

void LocalBotDirector::listFromBot(LocalBotState& bot, LocalRealmPlayer& player,
                                   const LocalWorldContent& content) {
    if (auctions_.size() >= MaxAuctions || nextAuctionId_==UINT32_MAX) return;
    if (player.dead || engagedTarget(player) || player.castingSpellId || player.flight.active || player.instanceId) return;
    const size_t simulated = size_t(std::count_if(auctions_.begin(), auctions_.end(),
        [](const LocalAuction& a) { return !humanRecipient(a.seller); }));
    if (simulated >= MaxMarketAuctions || player.inventory.empty()) return;

    // Pick one stack the bot is carrying. Only what it actually farmed goes up:
    // a bot listing items it never had is a shop, not a player.
    size_t index = nextRandom(bot.randomState) % player.inventory.size();
    // What it gathered or skinned goes up first: the herbs, ore and leather a gathering player sells on.
    for (size_t i = 0; i < player.inventory.size(); ++i)
        if (std::find(bot.gathered.begin(), bot.gathered.end(), player.inventory[i].itemId) != bot.gathered.end()) { index = i; break; }
    const auto stack = player.inventory[index];
    const auto* item = content.item(stack.itemId);
    if (!item) return;
    if (const auto* data = localAuctionMetadata(stack.itemId); data &&
        (!data->tradeable() || (data->has(LocalAuctionItemMetadata::Mount) && !localMountSupported(content,stack.itemId)))) return;
    if (!LocalAuctionPricing::buyoutFor(*item, 1, .5f)) return;
    // Equipment the bot is wearing is not for sale.
    for (uint32_t worn : player.equipment) {
        if (worn == stack.itemId) return;
    }

    const uint16_t count = static_cast<uint16_t>(
        std::max<uint16_t>(1, std::min<uint16_t>(stack.count,
            static_cast<uint16_t>(1 + nextRandom(bot.randomState) % 5u))));
    LocalItemStack escrow;
    if (!takeCarriedSnapshot(player, stack.itemId, count, escrow)) return;

    LocalAuction listing;
    listing.id = nextAuctionId_++;
    listing.itemId = escrow.itemId;
    listing.count = escrow.count;
    listing.instance = escrow.instance;
    const auto multiplier = randomPriceMultiplier(bot.randomState);
    const auto variation = randomUnit(bot.randomState);
    listing.buyout = LocalAuctionPricing::buyoutFor(*item, escrow.count, variation, multiplier);
    listing.bid = LocalAuctionPricing::bidFor(listing.buyout);
    listing.seller = player.guid;
    listing.sellerName = player.name;
    listing.remainingSeconds = AuctionDurationSeconds;
    // a walking bot posts at its own faction's auction house.
    listing.houseId = localChatTeam(player.race) == 2 ? kLocalAuctionHouseHorde :
        localChatTeam(player.race) == 1 ? kLocalAuctionHouseAlliance : kLocalAuctionHouseNeutral;
    auctions_.push_back(std::move(listing));
}

bool LocalBotDirector::tick(float seconds, const LocalWorldContent& content,
                            std::vector<LocalRealmPlayer>& players,
                            const std::vector<LocalRealmNpc>* npcs,
                            const LocalBotCommandPath* command,
                            const std::vector<LocalGameObjectState>* objects,
                            const LocalBotCompanionPath* companions) {
    bool changed = false;
    // The command path (and the object states, roster and companion path) are borrowed for this tick only; a copy of
    // the director never holds them.
    struct Borrow {
        const LocalBotCommandPath*& slot; const std::vector<LocalGameObjectState>*& objects; const std::vector<LocalRealmPlayer>*& roster;
        const LocalBotCompanionPath*& companions; const LocalGroundSampler*& ground;
        ~Borrow() { slot = nullptr; objects = nullptr; roster = nullptr; companions = nullptr; ground = nullptr; }
    } borrow{command_, objects_, players_, companions_, ground_};
    if (ground_ && !*ground_) ground_ = nullptr;
    pathsLeft_=2;
    struct EndNavigation {const LocalPathSampler*& path; ~EndNavigation(){path=nullptr;}} endNavigation{path_};
    command_ = command && *command ? command : nullptr;
    objects_ = objects; players_ = &players;
    companions_ = companions && companions->everyone ? companions : nullptr;

    if (!std::isfinite(seconds) || seconds < 0) return false;
    for (auto it = auctions_.begin(); it != auctions_.end();) {
        it->remainingSeconds = std::max(0.0f, it->remainingSeconds - seconds);
        const auto& a = *it;
        const auto recipient = a.highestBidder ? a.highestBidder : a.seller;
        const bool itemDelivery = humanRecipient(recipient);
        const bool proceeds = a.highestBidder && humanRecipient(a.seller);
        const size_t needed = size_t(itemDelivery) + size_t(proceeds);
        if (a.remainingSeconds > 0 || needed > MaxDeliveries - deliveries_.size()) { ++it; continue; }
        deliveries_.reserve(deliveries_.size() + needed);
        if (itemDelivery) { LocalAuctionDelivery d{recipient,a.itemId,0,a.count}; d.instance=a.instance; deliveries_.push_back(std::move(d)); }
        if (proceeds) deliveries_.push_back({a.seller, 0, localAuctionProfit(a, a.highestBid), 0}); // 4.976
        it = auctions_.erase(it);
        changed = true;
    }

    marketTimer_ -= seconds;
    if (seconds > 0 && marketTimer_ <= 0) changed = refreshMarket(content) || changed;
    // Party companions play whether or not the roster does: `.bot add` makes them on a realm without walking bots.
    const bool anyCompanion = std::any_of(bots_.begin(), bots_.end(), [](const LocalBotState& b) { return b.companion || b.leader; });
    if (!enabled_ && !anyCompanion && invites_.empty()) return changed;
    // Invitations answered, groups followed and loot rolls voted through the command path, the party's own commands.
    if (command_ && companions_) {
        changed = answerInvitations(players) || changed;
        followGroups(players);
        answerRolls(players);
    }
    // Bands: a pass every ten seconds (at most 16 x 16 distance checks).
    if (npcs && (buddyScan_ -= seconds) <= 0) { buddyScan_ = 10.0f; pairBuddies(players); }

    for (auto& bot : bots_) {
        if (!enabled_ && !bot.companion && !bot.leader) continue;
        auto it = std::find_if(players.begin(), players.end(),
                               [&](const LocalRealmPlayer& p) { return p.guid == bot.guid; });
        if (it == players.end()) continue;
        LocalRealmPlayer& player = *it;
        BotMotion motion{player,player.x,player.y,player.orientation,seconds};
        bot.repath=std::max(0.f,bot.repath-seconds);
        if (player.dead && !player.ghost) {bot.route.clear();bot.repath=0;bot.pause=0;bot.evading=bot.exitValid=false;}
        if (player.ghost && player.corpseValid && player.corpseMapId==player.mapId &&
            player.corpseInstanceId==player.instanceId && command_) {
            if (planarSq(player.x,player.y,player.corpseX,player.corpseY)>16.f) {
                changed=walk(bot,player,player.corpseX,player.corpseY,player.corpseZ,7.f,seconds,2.f)||changed;
            } else if ((bot.decisionTimer-=seconds)<=0.f) {
                std::string reason;
                changed=run(player,LocalRealmCommand{LocalAction::ReclaimCorpse},reason)||changed;
                bot.decisionTimer=1.f;
            }
            continue;
        }
        // A party companion keeps to its group (its own goals wait), in an instance too.
        if (bot.leader && npcs) {
            if (const auto* leader = everyone(bot.leader)) { changed = companionStep(bot, player, *leader, seconds, content, *npcs) || changed; continue; }
        }

        if (player.dead || player.castingSpellId || player.flight.active || player.instanceId) {
            // Respawn, casting and travel belong to the realm; the bot waits.
            // A death forgets the hunt: the corpse run starts a fresh goal.
            bot.activity = LocalBotActivity::Idle;
            if (player.dead) { bot.prey = 0; bot.hasGoal = false; bot.victim = 0; bot.corpse = 0; bot.node = 0; bot.backoffs = 0; }
            continue;
        }

        if (npcs) {
            changed = steer(bot, player, seconds, content, *npcs) || changed;
        } else {
            // Whether it is fighting is not the bot's decision - it is whatever is
            // attacking it. The realm's NPC AI sets attackTarget on both sides.
            // a bot carrying a listing walks it to the auction house.
            bot.activity = player.attackTarget ? LocalBotActivity::Fighting
                         : bot.selling ? LocalBotActivity::Selling : LocalBotActivity::Wandering;

            if (bot.activity == LocalBotActivity::Wandering) {
                bot.decisionTimer -= seconds;
                if (bot.decisionTimer <= 0.0f || distanceSq(player, bot.targetX, bot.targetY,
                                                            bot.targetZ) < 4.0f) {
                    // Somewhere else within the home radius. Staying inside it is
                    // what keeps a bot in the level range it was created for.
                    const float angle = randomUnit(bot.randomState) * 6.2831853f;
                    const float radius = randomUnit(bot.randomState) * bot.roamRadius;
                    bot.targetX = bot.homeX + std::cos(angle) * radius;
                    bot.targetY = bot.homeY + std::sin(angle) * radius;
                    bot.targetZ = bot.homeZ;
                    bot.decisionTimer = 4.0f + randomUnit(bot.randomState) * 8.0f;
                }
                if (strollToward(player, bot.targetX, bot.targetY, bot.homeZ, seconds)) changed = true;
            } else if (bot.activity == LocalBotActivity::Selling) {
                sellStep(bot, player, seconds, content, false, changed);
            }
        }

        // Never sell inventory during combat, or while running from one or resting.
        if (engagedTarget(player) || bot.activity == LocalBotActivity::Fleeing ||
            bot.activity == LocalBotActivity::Resting) continue;
        if (bot.selling) continue;
        bot.auctionTimer -= seconds;
        if (bot.auctionTimer <= 0.0f) {
            bot.auctionTimer = 60.0f + randomUnit(bot.randomState) * 180.0f;
            if (player.inventory.empty() || !startSelling(bot, player)) continue;
            bot.activity = LocalBotActivity::Selling;
        }
    }
    return changed;
}

bool LocalBotDirector::startSelling(LocalBotState& bot, const LocalRealmPlayer& player) {
    // The nearest auctioneer of its own faction's house within reach; none near, nothing to sell today.
    const uint8_t house = localChatTeam(player.race) == 2 ? kLocalAuctionHouseHorde :
        localChatTeam(player.race) == 1 ? kLocalAuctionHouseAlliance : kLocalAuctionHouseNeutral;
    const LocalBotAuctioneer* nearest = nullptr;
    float best = kLocalBotSellRange * kLocalBotSellRange;
    for (const auto& a : auctioneers_) {
        if (a.mapId != player.mapId || a.houseId != house) continue;
        const float d = distanceSq(player, a.x, a.y, player.z);
        if (d <= best) { best = d; nearest = &a; }
    }
    if (!nearest) return false;
    bot.selling = true;
    bot.sellX = nearest->x; bot.sellY = nearest->y; bot.sellZ = nearest->z; bot.sellSeconds = 0;
    return true;
}

int LocalBotDirector::sellStep(LocalBotState& bot, LocalRealmPlayer& player, float seconds,
                               const LocalWorldContent& content, bool run, bool& changed) {
    bot.sellSeconds += seconds;
    const float dx = bot.sellX - player.x, dy = bot.sellY - player.y;
    if (dx * dx + dy * dy <= kLocalBotSellReach * kLocalBotSellReach) {
        // At the auctioneer: the listing goes up, and the bot heads back to its home range.
        const size_t listings = auctions_.size();
        listFromBot(bot, player, content);
        if (auctions_.size() != listings) changed = true;
        bot.selling = false;
        bot.decisionTimer = 0;
        return 1;
    }
    if (bot.sellSeconds >= kLocalBotSellGiveUpSeconds) {
        bot.selling = false;
        bot.decisionTimer = 0;
        return 2;
    }
    // A goal-directed bot runs (7 yd/s, a character's run speed) into reach.
    if (run ? runToward(player, bot.sellX, bot.sellY, bot.sellZ, 7.0f, seconds, kLocalBotSellReach - 1.0f)
            : strollToward(player, bot.sellX, bot.sellY, bot.homeZ, seconds)) changed = true;
    return 0;
}

bool LocalBotDirector::pickPrey(LocalBotState& bot, const LocalRealmPlayer& player,
                                const std::vector<LocalRealmNpc>& npcs, const LocalWorldContent& content) {
    // Creatures of a fitting level in the bot's zone, nobody else's fight and
    // not already another bot's prey. Bounded: at most 48 x 48 distance checks
    // per decision.
    std::vector<const LocalRealmNpc*> fitting;
    for (const auto& n : npcs) {
        if (fitting.size() >= 48) break;
        if (!besideBot(n, player) || !n.hostile || serviceNpc(n)) continue;
        if (n.npcUnitFlagsOverride && (n.npcUnitFlags & kBotUnattackableFlags)) continue;
        const int level = n.level, own = player.level;
        if (level < own - LevelBelow || level > own + LevelAbove) continue;
        if (n.targetGuid && n.targetGuid != player.guid) continue;
        if (planarSq(n.x, n.y, bot.homeX, bot.homeY) > HuntRadius * HuntRadius) continue;
        // Another bot's prey, unless that bot is of its band (the band hunts its leader's prey together); a creature a
        // cliff kept it from a while ago.
        if (std::any_of(bots_.begin(), bots_.end(), [&](const LocalBotState& o) {
                return o.guid != bot.guid && o.prey == n.guid && !(bot.bandLeader && o.bandLeader == bot.bandLeader); })) continue;
        if (std::any_of(bot.unreachable.begin(), bot.unreachable.end(), [&](const auto& u) { return u.first == n.guid; })) continue;
        fitting.push_back(&n);
    }
    if (fitting.empty()) { bot.hasGoal = false; return false; }
    // A quest it works: the creatures its objectives still need come first - a kill objective's (Player::KilledMonsterCredit
    // counts them) and the creatures whose loot holds a collect objective's item while it carries fewer than asked
    // (Player::StoreLootItem credits it) - while any of them is fair game here; otherwise any fitting creature as before.
    if (bot.quest && bot.questSlot < content.quests.size() && content.quests[bot.questSlot].id == bot.quest) {
        const auto& def = content.quests[bot.questSlot];
        const auto log = std::find_if(player.quests.begin(), player.quests.end(), [&](const LocalQuestProgress& q) { return q.id == bot.quest; });
        if (log != player.quests.end() && log->status == LocalQuestStatus::Active) {
            const auto needed = [&](uint32_t entry) {
                for (size_t i = 0; i < def.objectives.size(); ++i) {
                    const auto& o = def.objectives[i];
                    if (o.type == LocalQuestObjective::Type::Kill && o.entry == entry &&
                        (i >= log->progress.size() || log->progress[i] < o.count)) return true;
                    if (o.type == LocalQuestObjective::Type::Collect && carried(player, o.entry) < o.count && drops(content, entry, o.entry)) return true;
                }
                return false;
            };
            if (std::any_of(fitting.begin(), fitting.end(), [&](const LocalRealmNpc* n) { return needed(n->entry); }))
                std::erase_if(fitting, [&](const LocalRealmNpc* n) { return !needed(n->entry); });
        }
    }

    // Stay with the camp being worked while it has creatures left; otherwise
    // the nearest camp, where a camp of several outranks a lone creature a
    // little closer (each neighbour counts as 20 yards). A small per-bot draw
    // breaks ties, so two bots in one place do not pick in lockstep.
    const float clusterSq = ClusterRadius * ClusterRadius;
    // Its band's camp, while it has creatures for it: the leader chooses the camp and the prey, the band grinds them
    // together (the playerbots' group: one leader picks the target). A leader without a camp (in town, resting) leaves
    // its mates to choose their own meanwhile.
    if (const auto* leader = leaderOf(bot); leader && leader->hasGoal &&
        std::any_of(fitting.begin(), fitting.end(), [&](const LocalRealmNpc* n) { return planarSq(n->x, n->y, leader->goalX, leader->goalY) <= clusterSq; })) {
        bot.goalX = leader->goalX; bot.goalY = leader->goalY; bot.goalZ = leader->goalZ; bot.hasGoal = true;
        const auto it = std::find_if(fitting.begin(), fitting.end(), [&](const LocalRealmNpc* n) { return n->guid == leader->prey; });
        if (leader->prey && it != fitting.end()) {
            bot.prey = leader->prey;
            bot.targetX = (*it)->x; bot.targetY = (*it)->y; bot.targetZ = (*it)->z;
            return true;
        }
    }
    if (bot.hasGoal && std::none_of(fitting.begin(), fitting.end(), [&](const LocalRealmNpc* n) {
            return planarSq(n->x, n->y, bot.goalX, bot.goalY) <= clusterSq; }))
        bot.hasGoal = false;
    if (!bot.hasGoal) {
        const LocalRealmNpc* best = nullptr;
        float bestScore = 0;
        for (const auto* n : fitting) {
            size_t neighbours = 0;
            for (const auto* o : fitting)
                if (o != n && planarSq(n->x, n->y, o->x, o->y) <= clusterSq) ++neighbours;
            const float score = std::sqrt(planarSq(n->x, n->y, player.x, player.y)) -
                20.0f * float(std::min<size_t>(neighbours, 5)) + randomUnit(bot.randomState) * 5.0f;
            if (!best || score < bestScore) { best = n; bestScore = score; }
        }
        bot.goalX = best->x; bot.goalY = best->y; bot.goalZ = best->z;
        bot.hasGoal = true;
    }
    // The camp member nearest the bot is next.
    const LocalRealmNpc* next = nullptr;
    for (const auto* n : fitting) {
        if (planarSq(n->x, n->y, bot.goalX, bot.goalY) > clusterSq) continue;
        if (!next || planarSq(n->x, n->y, player.x, player.y) < planarSq(next->x, next->y, player.x, player.y)) next = n;
    }
    if (!next) return false;
    bot.prey = next->guid;
    bot.targetX = next->x; bot.targetY = next->y; bot.targetZ = next->z;
    return true;
}

void LocalBotDirector::decide(LocalBotState& bot, LocalRealmPlayer& player,
                              const LocalWorldContent& content, const std::vector<LocalRealmNpc>& npcs) {
    const auto stand = [&] {
        if (player.standState != kLocalStandStateStand) localSetStandState(player, kLocalStandStateStand, content);
    };
    const uint32_t health = percentOf(player.health, player.maxHealth);
    const bool manaUser = player.resourceType == LocalResourceType::Mana && player.maxMana;
    const uint32_t mana = manaUser ? percentOf(player.mana, player.maxMana) : 100;

    // The prey is down: the realm credited the kill (its loot is reserved to
    // the bot); on to the next creature of the camp.
    if (const auto* prey = findNpc(npcs, bot.prey); prey && prey->dead) {
        if (prey->lootOwner == player.guid) ++bot.kills;
        if (player.attackTarget == prey->guid) player.attackTarget = 0;
        if (player.rangedAutoSpellId && player.rangedTarget == prey->guid) stopShooting(player);
        bot.prey = 0;
    }
    // The creature it fought is down (its prey or one that set on it). With the command path a corpse whose loot is
    // reserved to it (Creature::lootRecipient) is walked to and looted; a kill quest's log is looked at soon after.
    if (const auto* fallen = findNpc(npcs, bot.victim); bot.victim && (!fallen || fallen->dead)) {
        if (fallen && player.attackTarget == fallen->guid) player.attackTarget = 0;
        if (fallen && player.rangedAutoSpellId && player.rangedTarget == fallen->guid) stopShooting(player);
        if (fallen && command_ && !bot.corpse && !bot.bagsFull && fallen->lootable && fallen->lootOwner == player.guid) {
            bot.corpse = fallen->guid; bot.corpseSeconds = 0;
        }
        if (fallen && bot.quest) bot.questScan = std::min(bot.questScan, 1.0f);
        bot.victim = 0; bot.backoffs = 0;
    }

    // Who is attacking it: creatures whose victim it is.
    size_t attackers = 0;
    uint32_t strongest = 0;
    const LocalRealmNpc* nearest = nullptr;
    for (const auto& n : npcs) {
        if (n.targetGuid != player.guid || !besideBot(n, player)) continue;
        ++attackers;
        strongest = std::max(strongest, percentOf(n.health, n.maxHealth));
        if (!nearest || planarSq(n.x, n.y, player.x, player.y) < planarSq(nearest->x, nearest->y, player.x, player.y)) nearest = &n;
    }

    bool cornered = false;
    if (bot.activity == LocalBotActivity::Fleeing) {
        // Run until home: the creatures leash back to theirs on the way. One
        // that followed all the way is fought; there is nowhere left to run.
        player.attackTarget = 0; stopShooting(player);
        if (planarSq(player.x, player.y, bot.homeX, bot.homeY) > 16.0f) { bot.decisionTimer = 0.5f; return; }
        bot.activity = LocalBotActivity::Resting;
        bot.restTimer = 60.0f;
        cornered = true;
    }

    // Outmatched: hurt, and either outnumbered or losing the trade badly.
    const bool outmatched = attackers >= 2 || (attackers && strongest >= health + 40);
    if (!cornered && attackers && health < FleeBelowPct && outmatched) {
        stand();
        player.attackTarget = 0; stopShooting(player);
        bot.prey = 0; bot.hasGoal = false; bot.selling = false; bot.victim = 0; bot.corpse = 0; bot.node = 0; bot.backoffs = 0;
        bot.activity = LocalBotActivity::Fleeing;
        bot.targetX = bot.homeX; bot.targetY = bot.homeY; bot.targetZ = bot.homeZ;
        bot.decisionTimer = 0.5f;
        return;
    }

    if (attackers || engagedTarget(player)) {
        // The fight: the creature it is attacking (or shooting) while that one lives,
        // otherwise the nearest one hitting it. A bot defends itself at any
        // level; it only never picks a fight above LevelAbove. A listing on its
        // way to the auction house waits for the fight to end.
        stand();
        bot.node = 0;
        const LocalRealmNpc* victim = findNpc(npcs, engagedTarget(player));
        if (victim && !besideBot(*victim, player)) victim = nullptr;
        if (!victim) victim = nearest;
        if (!victim) {
            player.attackTarget = 0; stopShooting(player);
            bot.prey = 0;
            bot.activity = LocalBotActivity::Hunting;
            bot.decisionTimer = 0.0f;
            return;
        }
        if (bot.victim != victim->guid) { bot.backoffs = 0; nudgeBuddy(bot); }
        bot.victim = victim->guid;
        // A running Auto Shot at it keeps the melee swing off (the ranged path cleared attackTarget when it began).
        if (!(player.rangedAutoSpellId && player.rangedTarget == victim->guid)) player.attackTarget = victim->guid;
        bot.activity = LocalBotActivity::Fighting;
        bot.targetX = victim->x; bot.targetY = victim->y; bot.targetZ = victim->z;
        bot.decisionTimer = 0.5f;
        // With the command path: its class spells at the victim, or itself when low (the cast path checks the rest).
        if (command_) {
            const float distance = std::sqrt(planarSq(victim->x, victim->y, player.x, player.y));
            // A caster or hunter that a creature reached steps BackOffYards straight away from it, at most
            // BackOffsPerFight times a fight, then stands and fights (the playerbots' flee-from-melee for ranged classes).
            // The point stays inside its zone (HuntRadius of home); with the realm's ground height the step follows the
            // terrain and is not taken across a drop or a wall (planBackOff tries 45 degrees to either side first).
            if ((bot.standOff > 0 || hunterShooter(bot, player)) && distance <= BackOffTrigger && victim->targetGuid == player.guid &&
                bot.backoffs < BackOffsPerFight && !player.castingSpellId) {
                ++bot.backoffs;
                if (planBackOff(bot, player, *victim, true)) {
                    bot.activity = LocalBotActivity::BackingOff;
                    bot.decisionTimer = BackOffYards / 7.0f + 0.5f;
                    return;
                }
            }
            face(player, victim->x, victim->y);
            // Its pet (a hunter's or warlock's): sent at each new victim (CMSG_PET_ACTION COMMAND_ATTACK, guid2 the victim).
            tendPet(bot, player, content, npcs, victim);
            castInFight(bot, player, content, *victim, distance);
            if (player.rangedAutoSpellId && player.rangedTarget == victim->guid) player.attackTarget = 0;
        }
        return;
    }

    // Its kill's loot: to the corpse, then the realm's loot-all (LocalAction::Loot, the CMSG_LOOT + autostore a
    // player's auto loot sends). Bags too full for it send it to town.
    if (bot.corpse) {
        const auto* corpse = findNpc(npcs, bot.corpse);
        if (!command_ || !corpse || !corpse->dead || !corpse->lootable || corpse->lootOwner != player.guid || bot.corpseSeconds > 30.0f) {
            bot.corpse = 0;
        } else if (planarSq(corpse->x, corpse->y, player.x, player.y) > LootReach * LootReach) {
            stand();
            bot.activity = LocalBotActivity::Looting;
            bot.targetX = corpse->x; bot.targetY = corpse->y; bot.targetZ = corpse->z;
            bot.decisionTimer = 0.5f;
            return;
        } else {
            stand();
            std::string why;
            const uint64_t guid = corpse->guid;
            const bool looted = run(player, LocalRealmCommand{LocalAction::Loot, guid}, why);
            bot.bagsFull = why.rfind("Inventory full", 0) == 0 || localInventoryFreeCells(player, 0) == 0;
            // Emptied, the corpse turns skinnable (Creature::AllLootRemovedFromCorpse): a bot with Skinning (or the
            // Herbalism / Mining some creatures take) skins it through the realm's SPELL_EFFECT_SKINNING path, which
            // checks the creature's skill and level; what it skins goes to the auction house with its next listing.
            const auto* skinnable = looted && !bot.bagsFull ? findNpc(npcs, guid) : nullptr;
            if (skinnable && skinnable->dead && skinnable->skinnable && !skinnable->lootable &&
                (skill(player, 393) || skill(player, 182) || skill(player, 186))) {
                const auto before = bagCounts(player);
                if (run(player, LocalRealmCommand{LocalAction::SkinCreature, guid}, why)) noteGathered(bot, before, player);
                else bot.bagsFull = bot.bagsFull || why.rfind("Inventory full", 0) == 0;
            }
            bot.corpse = 0;
            bot.activity = LocalBotActivity::Idle;
            bot.decisionTimer = 0.5f;
            return;
        }
    }

    // Its band's mates nearby (within AssistRange), its leader first: one that sits because it is low is waited for,
    // sitting beside it; one in a fight is assisted below.
    std::vector<std::pair<const LocalBotState*, const LocalRealmPlayer*>> near;
    for (const auto* mate : matesOf(bot)) {
        const LocalRealmPlayer* mp = nullptr;
        if (players_) for (const auto& p : *players_) if (p.guid == mate->guid) { mp = &p; break; }
        if (!mp || mp->dead || mp->mapId != player.mapId || planarSq(mp->x, mp->y, player.x, player.y) > AssistRange * AssistRange) continue;
        if (mate->guid == bot.bandLeader) near.insert(near.begin(), {mate, mp}); else near.emplace_back(mate, mp);
    }
    const bool buddyRests = !bot.selling && !bot.questNpc && bot.activity != LocalBotActivity::Visiting &&
        std::any_of(near.begin(), near.end(), [](const auto& m) {
            return m.first->activity == LocalBotActivity::Resting && (percentOf(m.second->health, m.second->maxHealth) < RestUntilPct ||
                (m.second->resourceType == LocalResourceType::Mana && m.second->maxMana && percentOf(m.second->mana, m.second->maxMana) < RestUntilPct));
        });

    bool rested = false;
    if (bot.activity == LocalBotActivity::Resting) {
        // Sit (eat and drink) until whole; the realm regenerates out of combat.
        // At most a minute, so a bot whose regeneration stalls moves on.
        if ((health < RestUntilPct || mana < RestUntilPct || buddyRests) && bot.restTimer > 0) {
            if (player.standState == kLocalStandStateStand) localSetStandState(player, kLocalStandStateSit, content);
            bot.decisionTimer = 1.0f;
            return;
        }
        stand();
        bot.activity = LocalBotActivity::Idle;
        bot.restTimer = 0;
        rested = true;
    }
    if ((!rested && (health < RestBelowPct || (manaUser && mana < RestBelowPct))) || buddyRests) {
        if (!buddyRests) nudgeBuddy(bot);
        bot.activity = LocalBotActivity::Resting;
        bot.restTimer = 60.0f;
        localSetStandState(player, kLocalStandStateSit, content);
        bot.decisionTimer = 1.0f;
        return;
    }

    // Its pet, out of the fight: a warlock's demon summoned, a hunter's pet called, revived, mended or tamed.
    if (tendPet(bot, player, content, npcs, nullptr)) { bot.decisionTimer = 1.0f; return; }
    if (bot.activity == LocalBotActivity::Idle && bot.restTimer > 0) {
        bot.decisionTimer = bot.restTimer;   // still in town
        return;
    }
    if (bot.selling) {
        // the walk to the auctioneer (sellStep) continues.
        bot.activity = LocalBotActivity::Selling;
        bot.decisionTimer = 1.0f;
        return;
    }
    if (bot.questNpc && questErrand(bot, player, content, npcs)) return;
    if (bot.activity == LocalBotActivity::Visiting) {
        if (planarSq(player.x, player.y, bot.townX, bot.townY) > 25.0f) { bot.decisionTimer = 1.0f; return; }
        // With the command path: the gray items sold and the gear repaired at the vendor or repairer it came to.
        if (command_) trade(bot, player, content, npcs);
        bot.bagsFull = false; bot.townNpc = 0;
        bot.activity = LocalBotActivity::Idle;
        bot.restTimer = 8.0f + randomUnit(bot.randomState) * 7.0f;
        bot.townTimer = 240.0f + randomUnit(bot.randomState) * 120.0f;
        bot.kills = 0;
        bot.decisionTimer = bot.restTimer;
        return;
    }
    // Full bags or worn-out gear (below RepairBelowPct) send it early, a minute after its last visit at the soonest.
    const bool worn = command_ && bot.townTimer <= 180.0f && wornDurabilityPct(player) < RepairBelowPct;
    const bool full = command_ && bot.townTimer <= 180.0f && bot.bagsFull;
    if (bot.townTimer <= 0 || worn || full) {
        // To town: the auction house with anything to list (the 4.1899 walk,
        // which lists on arrival); otherwise a vendor or repairer, else an
        // innkeeper, near home; the last town (home at first) when none is in view.
        // An early trip goes to a repairer (worn) or vendor (full) instead.
        bot.prey = 0; bot.hasGoal = false; bot.corpse = 0;
        if (!worn && !full && !player.inventory.empty() && startSelling(bot, player)) {
            bot.activity = LocalBotActivity::Selling;
            bot.decisionTimer = 1.0f;
            return;
        }
        const LocalRealmNpc* best = nullptr;
        int bestRank = 0;
        for (const auto& n : npcs) {
            if (!besideBot(n, player) || n.hostile) continue;
            if (planarSq(n.x, n.y, bot.homeX, bot.homeY) > TownRadius * TownRadius) continue;
            const int rank = ((n.vendor || n.repairer) ? 2 : n.innkeeper ? 1 : 0) +
                (worn && n.repairer ? 2 : 0) + (full && n.vendor ? 2 : 0);
            if (!rank) continue;
            if (!best || rank > bestRank || (rank == bestRank &&
                planarSq(n.x, n.y, bot.homeX, bot.homeY) < planarSq(best->x, best->y, bot.homeX, bot.homeY))) {
                best = &n; bestRank = rank;
            }
        }
        if (best) { bot.townX = best->x; bot.townY = best->y; bot.townZ = best->z; }
        bot.townNpc = best ? best->guid : 0;
        bot.activity = LocalBotActivity::Visiting;
        bot.targetX = bot.townX; bot.targetY = bot.townY; bot.targetZ = bot.townZ;
        bot.decisionTimer = 1.0f;
        return;
    }

    // A kill quest of its level at a giver in its town, or the one it finished to hand in (the command path).
    if (command_ && questErrand(bot, player, content, npcs)) return;

    // A mate's fight within AssistRange (its leader's first): the same victim (the playerbots' assist).
    for (const auto& [mate, mp] : near) {
        if (mate->activity != LocalBotActivity::Fighting || !mate->victim) continue;
        const auto* victim = findNpc(npcs, mate->victim);
        if (victim && besideBot(*victim, player) && planarSq(victim->x, victim->y, player.x, player.y) <= AssistRange * AssistRange) {
            bot.prey = 0; bot.node = 0;
            player.attackTarget = bot.victim = victim->guid;
            bot.backoffs = 0;
            bot.activity = LocalBotActivity::Fighting;
            bot.targetX = victim->x; bot.targetY = victim->y; bot.targetZ = victim->z;
            bot.decisionTimer = 0.0f;
            return;
        }
    }

    // A herb or ore node it passes (with the command path and the realm's object states): walked to and gathered
    // through the realm's GameObject::Use (UseGameObject with the node's state revision), which checks its skill, tool
    // and range and rolls the loot. A refused node is left alone for two minutes.
    if (bot.node) {
        const LocalGameObjectState* row = nullptr;
        if (objects_) {
            const auto it = std::lower_bound(objects_->begin(), objects_->end(), bot.node,
                [](const LocalGameObjectState& r, uint32_t id) { return r.id < id; });
            if (it != objects_->end() && it->id == bot.node) row = &*it;
        }
        if (!command_ || !row || row->status != kLocalGameObjectReady || bot.gatherSeconds > 30.0f) {
            bot.node = 0;
        } else if (planarSq(bot.nodeX, bot.nodeY, player.x, player.y) > 9.0f) {
            stand();
            bot.activity = LocalBotActivity::Gathering;
            bot.targetX = bot.nodeX; bot.targetY = bot.nodeY; bot.targetZ = bot.nodeZ;
            bot.decisionTimer = 0.5f;
            return;
        } else {
            stand();
            LocalRealmCommand use{LocalAction::UseGameObject, localGameObjectGuid(bot.node), bot.node};
            use.bid = row->revision;
            std::string why;
            const auto before = bagCounts(player);
            if (run(player, use, why)) noteGathered(bot, before, player);
            else {
                restFor(bot.nodeRest, bot.node, 120.0f);
                bot.bagsFull = bot.bagsFull || why.rfind("Inventory full", 0) == 0;
            }
            bot.node = 0;
            bot.activity = LocalBotActivity::Idle;
            bot.decisionTimer = 1.0f;
            return;
        }
    }
    if (command_ && objects_ && bot.gatherScan <= 0 && !bot.bagsFull) {
        bot.gatherScan = GatherScanSeconds;
        if (findNode(bot, player, content)) {
            bot.activity = LocalBotActivity::Gathering;
            bot.targetX = bot.nodeX; bot.targetY = bot.nodeY; bot.targetZ = bot.nodeZ;
            bot.decisionTimer = 0.5f;
            return;
        }
    }

    // Hunting: keep after the prey while it is still fair game, else choose. A band's mate follows its leader's choice.
    if (const auto* leader = leaderOf(bot); leader && leader->prey && bot.prey != leader->prey) bot.prey = 0;
    const LocalRealmNpc* prey = findNpc(npcs, bot.prey);
    if (!prey || !besideBot(*prey, player) || (prey->targetGuid && prey->targetGuid != player.guid)) {
        bot.prey = 0;
        if (!pickPrey(bot, player, npcs, content)) {
            // Nothing fitting in reach: roam the home radius as before.
            if (bot.activity==LocalBotActivity::Wandering && !bot.blocked &&
                planarSq(player.x,player.y,bot.targetX,bot.targetY)>2.25f) {
                bot.decisionTimer=2.f;
                return;
            }
            bot.activity = LocalBotActivity::Wandering;
            const float angle = randomUnit(bot.randomState) * 6.2831853f;
            const float radius = randomUnit(bot.randomState) * bot.roamRadius;
            bot.targetX = bot.homeX + std::cos(angle) * radius;
            bot.targetY = bot.homeY + std::sin(angle) * radius;
            bot.targetZ = bot.homeZ;
            bot.decisionTimer = 4.0f + randomUnit(bot.randomState) * 8.0f;
            return;
        }
        prey = findNpc(npcs, bot.prey);
    }
    bot.activity = LocalBotActivity::Hunting;
    bot.targetX = prey->x; bot.targetY = prey->y; bot.targetZ = prey->z;
    if (planarSq(prey->x, prey->y, player.x, player.y) <= EngageRange * EngageRange) {
        player.attackTarget = bot.victim = prey->guid;   // the realm's melee takes it from here
        bot.activity = LocalBotActivity::Fighting;
        bot.decisionTimer = 0.5f;
        return;
    }
    bot.decisionTimer = 1.0f;
}

bool LocalBotDirector::steer(LocalBotState& bot, LocalRealmPlayer& player, float seconds,
                             const LocalWorldContent& content, const std::vector<LocalRealmNpc>& npcs) {
    bot.townTimer -= seconds;
    bot.restTimer = std::max(0.0f, bot.restTimer - seconds);
    bot.decisionTimer -= seconds;
    // Decisions (a scan of the roster) only when the timer runs out - at most
    // twice a second in a fight; a frame otherwise moves the bot and no more.
    if (bot.decisionTimer <= 0.0f) decide(bot, player, content, npcs);
    if (bot.corpse) bot.corpseSeconds += seconds;
    if (bot.questNpc) bot.errandSeconds += seconds;
    if (bot.node) bot.gatherSeconds += seconds; else bot.gatherSeconds = 0;
    bot.questScan = std::max(-1.0f, bot.questScan - seconds);
    bot.gatherScan = std::max(-1.0f, bot.gatherScan - seconds);
    bot.petProbe = std::max(0.0f, bot.petProbe - seconds);
    for (auto* rests : {&bot.spellRest, &bot.nodeRest}) {
        if (rests->empty()) continue;
        for (auto& rest : *rests) rest.second -= seconds;
        std::erase_if(*rests, [](const std::pair<uint32_t, float>& rest) { return rest.second <= 0; });
    }
    if (!bot.unreachable.empty()) {
        for (auto& u : bot.unreachable) u.second -= seconds;
        std::erase_if(bot.unreachable, [](const std::pair<uint64_t, float>& u) { return u.second <= 0; });
    }
    // A cast it just began holds it still (moving would interrupt it); the realm finishes it.
    if (player.castingSpellId) return true;
    // A listing started by the auction timer turns the bot toward town too.
    if (bot.selling && (bot.activity == LocalBotActivity::Hunting || bot.activity == LocalBotActivity::Wandering ||
                        bot.activity == LocalBotActivity::Idle)) {
        bot.activity = LocalBotActivity::Selling;
        bot.prey = 0;
    }

    // A character's run speed (7 yd/s) with a purpose; a stroll while roaming. A step the ground refuses (a drop, a
    // wall: walk) gives up what it walked to - a corpse, a node, the prey for UnreachableSeconds, the town trip.
    bool changed = false;
    switch (bot.activity) {
    case LocalBotActivity::Fighting:
        // Into melee range (NOMINAL_MELEE_RANGE 5 yd), or a caster's stand-off, and facing the victim (which comes to it
        // when the ground keeps it from the victim).
        if (walk(bot, player, bot.targetX, bot.targetY, bot.targetZ, 7.0f, seconds, bot.standOff > 0 ? bot.standOff : 3.5f)) return true;
        return face(player, bot.targetX, bot.targetY);
    case LocalBotActivity::Looting:
        if (walk(bot, player, bot.targetX, bot.targetY, bot.targetZ, 7.0f, seconds, LootReach - 1.5f)) return true;
        if (bot.blocked) { bot.corpse = 0; bot.activity = LocalBotActivity::Idle; }
        bot.decisionTimer = std::min(bot.decisionTimer, 0.0f);
        return false;
    case LocalBotActivity::BackingOff:
        // Away from the creature at run speed over its ground (on its own height without the realm's); then back to the fight.
        if (walk(bot, player, bot.backX, bot.backY, player.z, 7.0f, seconds, 0.2f)) return true;
        bot.activity = LocalBotActivity::Fighting;
        bot.decisionTimer = std::min(bot.decisionTimer, 0.0f);
        return false;
    case LocalBotActivity::Gathering:
        if (walk(bot, player, bot.targetX, bot.targetY, bot.targetZ, 7.0f, seconds, 2.0f)) return true;
        if (bot.blocked) { restFor(bot.nodeRest, bot.node, 120.0f); bot.node = 0; bot.activity = LocalBotActivity::Idle; }
        bot.decisionTimer = std::min(bot.decisionTimer, 0.0f);
        return false;
    case LocalBotActivity::Fleeing:
        player.attackTarget = 0;
        if (walk(bot, player, bot.homeX, bot.homeY, bot.homeZ, 7.0f, seconds, 1.0f)) return true;
        // Cornered at a drop: nowhere left to run, it fights.
        if (bot.blocked) { bot.activity = LocalBotActivity::Idle; bot.decisionTimer = 0; }
        return false;
    case LocalBotActivity::Hunting:
        if (walk(bot, player, bot.targetX, bot.targetY, bot.targetZ, 7.0f, seconds, EngageRange * 0.5f)) return true;
        if (bot.blocked && bot.prey) {
            if (bot.unreachable.size() >= 8) bot.unreachable.erase(bot.unreachable.begin());
            bot.unreachable.emplace_back(bot.prey, UnreachableSeconds);
            bot.prey = 0; bot.hasGoal = false;
        }
        bot.decisionTimer = std::min(bot.decisionTimer, 0.0f);
        return false;
    case LocalBotActivity::Selling:
        if (!bot.selling) return false;
        if (sellStep(bot, player, seconds, content, true, changed) == 1) {
            // Arrived and listed: a short stay in town, then a new goal.
            bot.activity = LocalBotActivity::Idle;
            bot.restTimer = 8.0f + randomUnit(bot.randomState) * 7.0f;
            bot.townTimer = 240.0f + randomUnit(bot.randomState) * 120.0f;
            bot.kills = 0;
            bot.decisionTimer = bot.restTimer;
        }
        return changed;
    case LocalBotActivity::Visiting:
        if (walk(bot, player, bot.targetX, bot.targetY, bot.targetZ, 7.0f, seconds, 3.0f)) return true;
        if (bot.blocked) {
            if (bot.questNpc) { bot.questNpc=0;bot.questOffer=0;bot.questScan=15.f; }
            bot.townNpc = 0; bot.activity = LocalBotActivity::Idle; bot.townTimer = 120.0f;
        }
        bot.decisionTimer = std::min(bot.decisionTimer, 0.0f);
        return false;
    case LocalBotActivity::Wandering:
        if (walk(bot, player, bot.targetX, bot.targetY, bot.targetZ, 2.5f, seconds, 0.5f)) return true;
        bot.activity=LocalBotActivity::Idle;
        bot.decisionTimer=.65f+1.75f*randomUnit(bot.randomState);
        return false;
    default:
        return false;
    }
}

// --- The realm's command path: spells, trade, quests ------------------------

bool LocalBotDirector::castInFight(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
                                   const LocalRealmNpc& victim, float distance) {
    // A small rotation from its own spellbook (the starter and trainer ranks the realm gave it, the highest of each):
    // its strongest damage-over-time spell while the victim has DotAbovePct of its health or more and does not carry that
    // aura from this bot (its periodic damage view on the creature, LocalRealmNpc::damageAuras by caster) - again once
    // less than DotRefreshMs of it is left; otherwise the hardest-hitting damage spell it can pay for, off cooldown and in
    // reach (outside a minimum range: Spell::CheckRange's min_range plus melee reach); its strongest heal on itself below
    // HealBelowPct. A caster class (priest, shaman, mage, warlock, druid) with a ranged damage spell it can pay for keeps
    // CasterRange from the victim instead of closing into melee; out of mana it closes and swings. A hunter with Auto
    // Shot and a ranged weapon starts the shot (the realm's ranged-attack path, CMSG_CAST_SPELL 75) from HunterDeadZone
    // to HunterMaxRange, keeps HunterRange, and melees inside the dead zone.
    // Fourth pass: one non-damage debuff per victim (the playerbots' debuff strategies - a curse, a shout, Sunder Armor,
    // Faerie Fire, Hunter's Mark). The aura is the spell's own hostile aura (applyCharacterDebuff's: localHasCharacterDebuff)
    // or its TRIGGER_SPELL child's at the hit unit (Sunder Armor -> 58567). Read from the creature's whole aura list
    // (LocalRealmNpc::npcBuffs, where those auras land, any caster's): one it carries with more than DotRefreshMs left is
    // not cast again; the bot keeps the one it put on this victim (debuffSpell) and refreshes it near its end, never a
    // second one. A victim below DebuffAbovePct health, or with less than half the bot's maximum health, gets none.
    // Among several: single-target before area (Sunder before Demoralizing Shout), then the cheaper, then the lower id.
    const LocalSpellDefinition* debuff = nullptr;
    uint32_t debuffAura = 0;
    if (bot.debuffTarget != victim.guid) { bot.debuffTarget = victim.guid; bot.debuffSpell = 0; }
    const auto auraOf = [&](const LocalSpellDefinition& d) -> uint32_t {
        if (d.tauntProfile || d.debuffDetectRange || d.heal) return 0;
        if (localHasCharacterDebuff(d)) return d.id;
        if (const auto* child = d.triggerDebuffSpell ? content.spell(d.triggerDebuffSpell) : nullptr; child && localHasCharacterDebuff(*child)) return child->id;
        return 0;
    };
    const bool debuffWorth = percentOf(victim.health, victim.maxHealth) >= DebuffAbovePct && uint64_t(victim.maxHealth) * 2 >= player.maxHealth;
    const auto carriesDebuff = [&](uint32_t aura) {
        return std::any_of(victim.npcBuffs.begin(), victim.npcBuffs.end(), [&](const LocalNpcBuff& b) { return b.spellId == aura && b.remainingMs > DotRefreshMs; });
    };
    const auto areaOnly = [](const LocalSpellDefinition& d) { return d.range <= 0 && d.areaRadius > 0; };
    bool singleLater = false;   // a single-target debuff not in reach yet: the area one waits for it (a warrior closing in)
    const LocalSpellDefinition* strike = nullptr;
    const LocalSpellDefinition* heal = nullptr;
    const LocalSpellDefinition* dot = nullptr;
    bool ranged = false;
    const bool casterClass = player.classId == 5 || player.classId == 7 || player.classId == 8 || player.classId == 9 || player.classId == 11;
    const bool hunter = hunterShooter(bot, player);
    const uint32_t victimPct = percentOf(victim.health, victim.maxHealth);
    const auto average = [](uint32_t low, uint32_t high) { return uint64_t(low) + uint64_t(std::max(low, high)); };
    // Its own aura of this spell on the victim with more than DotRefreshMs left: a recast would only clip it.
    const auto lasting = [&](uint32_t id) {
        return std::any_of(victim.damageAuras.begin(), victim.damageAuras.end(), [&](const LocalHealingAuraView& a) {
            return a.spellId == id && a.casterGuid == player.guid && a.remainingMs > DotRefreshMs; });
    };
    // A DoT's whole damage: one tick's average times its ticks (duration / amplitude).
    const auto dotTotal = [&](const LocalSpellDefinition& d) {
        const uint64_t ticks = d.periodicIntervalMs ? std::max<uint64_t>(1, d.durationMs / d.periodicIntervalMs) : 1;
        return average(d.periodicDamage, d.periodicDamageMax) * ticks;
    };
    for (const uint32_t id : player.knownSpells) {
        const auto* d = content.spell(id);
        if (!d || !botCastable(*d) || d->rangedAutoProfile || d->healPetTarget) continue;   // the auto-repeat shot is started below
        if (bot.evading && (d->castTimeMs || d->channelProfile || d->nextSwing || d->areaRadius>0 ||
            (!d->damage && !localHasPeriodicDamage(*d) && !d->weaponStrike))) continue;
        if (const uint32_t aura = !bot.evading && debuffWorth ? auraOf(*d) : 0; aura && (!bot.debuffSpell || aura == bot.debuffSpell) && !carriesDebuff(aura) &&
            !resting(bot.spellRest, id) && !cooling(player, id) && botAffordable(player, *d) && !(d->minRange > 0 && distance < d->minRange + 3.0f)) {
            const auto key = [&](const LocalSpellDefinition& s) { return std::tuple{areaOnly(s), uint64_t(s.mana) + uint64_t(player.maxMana) * s.manaPercent / 100, s.id}; };
            if (distance > botReach(*d)) singleLater = singleLater || !areaOnly(*d);
            else if (!debuff || key(*d) < key(*debuff)) { debuff = d; debuffAura = aura; }
        }
        const bool periodic = localHasPeriodicDamage(*d) && !d->heal;
        const bool offensive = d->damage || d->weaponStrike || d->nextSwing || periodic;
        if (!offensive && !d->heal) continue;
        if (resting(bot.spellRest, id)) continue;
        if (std::any_of(player.cooldowns.begin(), player.cooldowns.end(), [&](const LocalCooldown& c) {
                return c.spellId == id && (c.remainingMs || c.infinite); })) continue;
        if (!botAffordable(player, *d)) continue;
        if (offensive) {
            if (casterClass && !botMeleeStrike(*d) && botReach(*d) >= CasterRange) ranged = true;
            if (distance > botReach(*d)) continue;
            if (d->minRange > 0 && distance < d->minRange + 3.0f) continue;
            if (periodic && lasting(id)) continue;
            if (periodic && victimPct >= DotAbovePct && (!dot || dotTotal(*d) > dotTotal(*dot))) dot = d;
            if (!d->damage && !d->weaponStrike && !d->nextSwing) continue;   // periodic only: never the finisher
            if (!strike || average(d->damage, d->damageMax) > average(strike->damage, strike->damageMax)) strike = d;
        } else if (!heal || average(d->heal, d->healMax) > average(heal->heal, heal->healMax)) {
            heal = d;
        }
    }
    if (debuff && areaOnly(*debuff) && singleLater) debuff = nullptr;
    bot.standOff = hunter ? (distance < HunterDeadZone ? 0 : HunterRange) : ranged ? CasterRange : 0;
    // Spell::CheckCast's own gates (a cast in progress) before anything is sent.
    if (player.castingSpellId) return false;
    std::string why;
    if (!bot.evading && hunter && distance >= HunterDeadZone && distance <= HunterMaxRange &&
        !(player.rangedAutoSpellId == 75 && player.rangedTarget == victim.guid)) {
        // A second Auto Shot at the same target would stop it (the cast path's toggle), so only one that is not running.
        if (run(player, LocalRealmCommand{LocalAction::CastSpell, victim.guid, 75}, why)) player.attackTarget = 0;
        else {
            // No usable weapon or ammunition, too close, out of sight: melee (or its casts) for a while.
            restFor(bot.spellRest, 75, SpellRestSeconds * 4);
            bot.standOff = ranged ? CasterRange : 0;
        }
    }
    // Inside the dead zone a running shot gives way to the melee swing (CMSG_ATTACKSWING, the realm's Attack, which stops
    // the auto-repeat spell).
    if (!bot.evading && hunter && distance < HunterDeadZone && player.rangedAutoSpellId && player.rangedTarget == victim.guid &&
        !run(player, LocalRealmCommand{LocalAction::Attack, victim.guid}, why)) {
        stopShooting(player); player.attackTarget = victim.guid;
    }
    if (player.globalCooldownMs) return false;
    const auto* pick = heal && percentOf(player.health, player.maxHealth) < HealBelowPct ? heal : debuff ? debuff : dot ? dot : strike;
    if (!pick) return false;
    if (run(player, LocalRealmCommand{LocalAction::CastSpell, pick == heal ? player.guid : victim.guid, pick->id}, why)) {
        if (pick == debuff) bot.debuffSpell = debuffAura;
        return true;
    }
    // Refused (facing, line of sight, a category cooldown, a reagent...): left alone for a while, the next tried.
    restFor(bot.spellRest, pick->id, SpellRestSeconds);
    return false;
}

bool LocalBotDirector::drops(const LocalWorldContent& content, uint32_t entry, uint32_t itemId) const {
    if (!entry || !itemId) return false;
    // The catalog's definitions are sorted by id (LocalWorldContent::npc's lookup), read here without that accessor.
    const auto it = std::lower_bound(content.npcs.begin(), content.npcs.end(), entry,
                                     [](const LocalNpcDefinition& n, uint32_t id) { return n.id < id; });
    if (const auto* def = it != content.npcs.end() && it->id == entry ? &*it : nullptr) {
        if (std::any_of(def->loot.begin(), def->loot.end(), [&](const LocalItemStack& s) { return s.itemId == itemId && s.count; }) ||
            std::any_of(def->lootTable.begin(), def->lootTable.end(), [&](const LocalGameObjectLootRow& r) { return r.itemId == itemId && r.chance > 0; }))
            return true;
    }
    return dropCheck_ && dropCheck_(entry, itemId);
}

void LocalBotDirector::nudgeBuddy(const LocalBotState& bot) {
    // Its mates look again within a second: a new fight to assist, a rest to wait on.
    for (auto* mate : matesOf(bot)) mate->decisionTimer = std::min(mate->decisionTimer, 1.0f);
}

std::vector<LocalBotState*> LocalBotDirector::matesOf(const LocalBotState& bot) {
    std::vector<LocalBotState*> out;
    if (!bot.bandLeader) return out;
    for (auto& o : bots_)
        if (&o != &bot && o.bandLeader == bot.bandLeader && std::find(bot.mates.begin(), bot.mates.end(), o.guid) != bot.mates.end() &&
            std::find(o.mates.begin(), o.mates.end(), bot.guid) != o.mates.end()) out.push_back(&o);
    return out;
}

const LocalBotState* LocalBotDirector::leaderOf(const LocalBotState& bot) const {
    if (!bot.bandLeader || bot.bandLeader == bot.guid || std::find(bot.mates.begin(), bot.mates.end(), bot.bandLeader) == bot.mates.end()) return nullptr;
    for (const auto& o : bots_)
        if (o.guid == bot.bandLeader && o.bandLeader == o.guid && std::find(o.mates.begin(), o.mates.end(), bot.guid) != o.mates.end()) return &o;
    return nullptr;
}

void LocalBotDirector::pairBuddies(const std::vector<LocalRealmPlayer>& players) {
    // Bands of up to BandSize (the playerbots' small groups): every two members within BuddyLevels of each other, their
    // homes within BuddyRadius, on one map outside instances, none a party's companion. A band keeps its members while
    // they fit (one that no longer fits an earlier member leaves; one left alone is no band). Then, in roster order, a
    // bot whose band has room - or that has none - takes the bots without a band that fit every member, the nearest home
    // first (roster order on a tie). The band's member first in roster order leads it. Deterministic in roster order.
    const size_t count = bots_.size();
    std::vector<const LocalRealmPlayer*> who(count, nullptr);
    for (size_t i = 0; i < count; ++i) for (const auto& p : players) if (p.guid == bots_[i].guid) { who[i] = &p; break; }
    const auto fits = [&](size_t a, size_t b) {
        const auto *pa = who[a], *pb = who[b];
        return pa && pb && !bots_[a].leader && !bots_[b].leader && !pa->instanceId && !pb->instanceId && pa->mapId == pb->mapId &&
            std::abs(int(pa->level) - int(pb->level)) <= int(BuddyLevels) &&
            planarSq(bots_[a].homeX, bots_[a].homeY, bots_[b].homeX, bots_[b].homeY) <= BuddyRadius * BuddyRadius;
    };
    const auto indexOf = [&](uint64_t guid) {
        for (size_t i = 0; i < count; ++i) if (bots_[i].guid == guid) return i;
        return count;
    };
    std::vector<std::vector<size_t>> bands;
    std::vector<size_t> bandOf(count, SIZE_MAX);
    for (size_t i = 0; i < count; ++i) {
        if (bandOf[i] != SIZE_MAX) continue;
        // Its band as it stood: its mates that name it back, in roster order; each must fit every earlier member.
        std::vector<size_t> members{i};
        for (const uint64_t m : bots_[i].mates) {
            const size_t j = m ? indexOf(m) : count;
            if (j == count || bandOf[j] != SIZE_MAX || std::find(bots_[j].mates.begin(), bots_[j].mates.end(), bots_[i].guid) == bots_[j].mates.end()) continue;
            members.push_back(j);
        }
        std::sort(members.begin(), members.end());
        std::vector<size_t> kept;
        for (const size_t m : members)
            if (std::all_of(kept.begin(), kept.end(), [&](size_t k) { return fits(k, m); })) kept.push_back(m);
        if (kept.size() < 2) continue;
        for (const size_t m : kept) bandOf[m] = bands.size();
        bands.push_back(std::move(kept));
    }
    for (size_t i = 0; i < count; ++i) {
        if (bandOf[i] != SIZE_MAX && bands[bandOf[i]].front() != i) continue;   // a band grows through its leader
        std::vector<size_t> members = bandOf[i] != SIZE_MAX ? bands[bandOf[i]] : std::vector<size_t>{i};
        if (members.size() >= BandSize) continue;
        std::vector<size_t> free;
        for (size_t j = 0; j < count; ++j)
            if (j != i && bandOf[j] == SIZE_MAX && std::all_of(members.begin(), members.end(), [&](size_t m) { return fits(m, j); })) free.push_back(j);
        std::stable_sort(free.begin(), free.end(), [&](size_t a, size_t b) {
            return planarSq(bots_[i].homeX, bots_[i].homeY, bots_[a].homeX, bots_[a].homeY) < planarSq(bots_[i].homeX, bots_[i].homeY, bots_[b].homeX, bots_[b].homeY); });
        for (const size_t j : free)
            if (members.size() < BandSize && std::all_of(members.begin(), members.end(), [&](size_t m) { return fits(m, j); })) members.push_back(j);
        if (members.size() < 2) continue;
        std::sort(members.begin(), members.end());
        const size_t slot = bandOf[i] != SIZE_MAX ? bandOf[i] : bands.size();
        if (slot == bands.size()) bands.emplace_back();
        for (const size_t m : members) bandOf[m] = slot;
        bands[slot] = std::move(members);
    }
    for (size_t i = 0; i < count; ++i) {
        auto& bot = bots_[i];
        bot.mates = {}; bot.bandLeader = 0;
        if (bandOf[i] == SIZE_MAX) continue;
        const auto& band = bands[bandOf[i]];
        bot.bandLeader = bots_[band.front()].guid;
        size_t k = 0;
        for (const size_t m : band) if (m != i && k < bot.mates.size()) bot.mates[k++] = bots_[m].guid;
    }
}

namespace {
/// Map::GetHeight at (x, y) searched down from z: the ground the sampler knows there, or kLocalInvalidHeight. `wall` is
/// set when the terrain there rises above z (the search starts under it).
float groundUnder(const LocalGroundSampler& g, uint32_t map, float x, float y, float z, bool* wall = nullptr) {
    const auto sample = g(map, x, y, z, kLocalDefaultHeightSearch);
    const float h = localSelectGroundHeight(z, sample);
    if (wall) *wall = h <= kLocalInvalidHeight && sample.grid && *sample.grid > z;
    return h;
}
} // namespace

bool LocalBotDirector::walk(LocalBotState& bot, LocalRealmPlayer& p, float x, float y, float z, float speed, float seconds,
                            float stopAt, bool drops) {
    // The realm's ground (Map::GetHeight from the host's loaded terrain and WMO floors, as the creatures' movement asks it):
    // asked every GroundSampleYards of walking from MaxClimb above the last ground; the height in between stays. A step
    // whose ground lies more than CliffDropPerYard per yard (and a yard) below the last - a cliff - or rises above the
    // climb - a wall - is not taken. Where the realm knows no ground, runToward's height stands (as before the sampler).
    bot.blocked=false;
    if (seconds<=0 || !std::isfinite(x+y+z)) return false;
    const float direct=planarSq(p.x,p.y,x,y);
    if (direct<=(stopAt+.05f)*(stopAt+.05f) && std::fabs(p.z-z)<3.f) {
        bot.route.clear();bot.noRoute=false;bot.blockedFor=0;return false;
    }
    const bool shifted=bot.routeMap!=p.mapId || planarSq(x,y,bot.routeX,bot.routeY)>6.25f || std::fabs(z-bot.routeZ)>3.f;
    if (shifted) {bot.route.clear();bot.noRoute=false;bot.repath=0;}
    if (path_ && *path_ && direct>4.f && bot.repath<=0 && (bot.route.empty() || shifted)) {
        // A crowded scene shares a small path budget. A deferred query holds
        // the goal instead of treating the frame budget as a route failure.
        if (!pathsLeft_) return true;
        --pathsLeft_;
        bot.routeX=x;bot.routeY=y;bot.routeZ=z;bot.routeMap=p.mapId;
        LocalNavPathOptions options;options.straightPath=true;
        auto path=(*path_)(p.mapId,p.x,p.y,p.z,x,y,z,options);
        bot.noRoute=(path.type&kLocalPathNoPath) && !(path.type&kLocalPathNotUsingPath);
        bot.repath=.8f+float(bot.guid%7)*.07f;
        if (path.usable()) {
            bot.route=std::move(path.points);bot.waypoint=1;
        }
    }
    if (bot.noRoute) {bot.blocked=true;return false;}
    while (bot.waypoint<bot.route.size() && planarSq(p.x,p.y,bot.route[bot.waypoint].x,bot.route[bot.waypoint].y)<.25f) ++bot.waypoint;
    if (bot.waypoint>=bot.route.size()) bot.route.clear();
    else {
        const auto& point=bot.route[bot.waypoint];
        if (bot.waypoint+1<bot.route.size()) {
            x=point.x;y=point.y;z=point.z;stopAt=.08f;
        }
    }
    const float ox=p.x,oy=p.y,oz=p.z,oldYaw=p.orientation;
    const auto revision=p.positionRevision;
    if (!runToward(p,x,y,z,speed,seconds,stopAt)) return false;
    if (bot.leader && companions_ && !companions_->hazards.empty() &&
        !botnav::clearPath(companions_->hazards,p,ox,oy,p.x,p.y)) {
        p.x=ox;p.y=oy;p.z=oz;p.orientation=oldYaw;p.positionRevision=revision;
        bot.route.clear();bot.blocked=true;
        return false;
    }
    if (!ground_ || !*ground_) return true;
    if (bot.groundKnown && (planarSq(ox,oy,bot.groundX,bot.groundY)>4.f || std::fabs(oz-bot.groundZ)>3.f)) bot.groundKnown=false;
    const float from=bot.groundKnown?bot.groundZ:oz;
    const float run=std::sqrt(planarSq(p.x,p.y,ox,oy));
    bool wall=false;
    const float h=groundUnder(*ground_,p.mapId,p.x,p.y,from+MaxClimb,&wall);
    const bool known=std::isfinite(h) && h>kLocalInvalidHeight;
    if (wall || (!known && bot.groundKnown) || (known && (h>from+MaxClimb ||
        h<from-(CliffDropPerYard*run+(drops?2.5f:1.f))))) {
        p.x=ox;p.y=oy;p.z=oz;p.orientation=oldYaw;p.positionRevision=revision;
        bot.route.clear();bot.blocked=true;bot.blockedFor+=seconds;
        return false;
    }
    if (known) {
        p.z=bot.groundZ=h;bot.groundX=p.x;bot.groundY=p.y;bot.groundKnown=true;
    }
    bot.blockedFor=0;
    return true;
}

bool LocalBotDirector::cliffBetween(const LocalRealmPlayer& p, float x, float y) const {
    if (!ground_ || !*ground_) return false;
    const float length = std::sqrt(planarSq(x, y, p.x, p.y));
    const int steps = std::max(1, int(std::ceil(length / 2.0f)));
    float last = p.z;
    for (int i = 1; i <= steps; ++i) {
        const float f = float(i) / float(steps), sx = p.x + (x - p.x) * f, sy = p.y + (y - p.y) * f;
        bool wall = false;
        const float h = groundUnder(*ground_, p.mapId, sx, sy, last + MaxClimb, &wall);
        if (wall || (h > kLocalInvalidHeight && h < last - (CliffDropPerYard * length / float(steps) + 1.0f))) return true;
        if (h > kLocalInvalidHeight) last = h;
    }
    return false;
}

bool LocalBotDirector::planBackOff(LocalBotState& bot, const LocalRealmPlayer& player, const LocalRealmNpc& victim, bool zone) {
    float ax = player.x - victim.x, ay = player.y - victim.y;
    float length = std::sqrt(ax * ax + ay * ay);
    if (length < 0.1f) { ax = -std::cos(player.orientation); ay = -std::sin(player.orientation); length = 1.0f; }
    const float away = std::atan2(ay, ax);
    for (const float turn : {0.0f, 0.7853982f, -0.7853982f}) {
        float bx = player.x + std::cos(away + turn) * BackOffYards, by = player.y + std::sin(away + turn) * BackOffYards;
        if (zone) {
            const float hx = bx - bot.homeX, hy = by - bot.homeY, fromHome = std::sqrt(hx * hx + hy * hy);
            if (fromHome > HuntRadius) { bx = bot.homeX + hx / fromHome * HuntRadius; by = bot.homeY + hy / fromHome * HuntRadius; }
        }
        if (cliffBetween(player, bx, by)) continue;
        bot.backX = bx; bot.backY = by;
        return true;
    }
    return false;
}

bool LocalBotDirector::tendPet(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
                               const std::vector<LocalRealmNpc>& npcs, const LocalRealmNpc* victim) {
    // A hunter's or warlock's pet through the player's own paths (the realm's pet command and cast paths):
    //  - in a fight, sent at each new victim (CMSG_PET_ACTION COMMAND_ATTACK, guid2 the victim) and, a hunter's, mended
    //    below MendPetBelowPct (Mend Pet, TARGET_UNIT_PET);
    //  - out of one, a warlock with no demon summons its best known one (Spell::EffectSummonPet: the Voidwalker for a bot
    //    grinding alone or tanking, else the Felguard, Felhunter, Imp, Succubus first); a hunter revives its dead pet
    //    (Revive Pet), calls it (Call Pet: the stable's current pet), or - with nothing to call - tames the nearest
    //    tameable beast of its level within TameRange that nobody fights (Tame Beast, spell_hun_tame_beast::CheckCast in
    //    the cast path). A refused spell waits PetRestSeconds; with nothing to do it looks again after PetProbeSeconds.
    // Without the realm's pet view (setPets never called) it only sends a pet it may have, asking again after
    // PetProbeSeconds when the realm says it has none.
    if (!command_ || (player.classId != 3 && player.classId != 9)) return false;
    std::string why;
    const auto attack = [&](const LocalRealmNpc& n) {
        LocalRealmCommand order{LocalAction::PetAction, 0, pet::packPetAction(pet::ActionType::Command, pet::kAttack)};
        order.serviceNpcGuid = n.guid;
        return run(player, order, why);
    };
    if (!petsKnown_) {
        if (victim && bot.petVictim != victim->guid && bot.petProbe <= 0) {
            if (attack(*victim)) bot.petVictim = victim->guid;
            else { bot.petVictim = 0; bot.petProbe = PetProbeSeconds; }
        }
        return false;
    }
    const LocalBotPet* pet = nullptr;
    for (const auto& p : pets_) if (p.owner == player.guid) { pet = &p; break; }
    const auto ready = [&](uint32_t id) -> const LocalSpellDefinition* {
        const auto* d = content.spell(id);
        return d && d->unsupportedReason.empty() && !resting(bot.spellRest, id) && !cooling(player, id) && botAffordable(player, *d) ? d : nullptr;
    };
    const auto cast = [&](const LocalSpellDefinition& d, uint64_t target) {
        if (run(player, LocalRealmCommand{LocalAction::CastSpell, target, d.id}, why)) return true;
        restFor(bot.spellRest, d.id, PetRestSeconds);
        return false;
    };
    if (pet && !pet->dead) {
        if (!victim) return false;
        if ((bot.petVictim != victim->guid || pet->target != victim->guid) && bot.petProbe <= 0) {
            if (attack(*victim)) bot.petVictim = victim->guid; else bot.petProbe = 5.0f;
        }
        if (player.classId == 3 && percentOf(pet->health, pet->maxHealth) < MendPetBelowPct && !player.castingSpellId && !player.globalCooldownMs)
            for (const uint32_t id : player.knownSpells)
                if (const auto* d = ready(id); d && d->healPetTarget) return cast(*d, player.guid);
        return false;
    }
    bot.petVictim = 0;
    if (victim || player.castingSpellId || player.globalCooldownMs || bot.petProbe > 0 || player.mountSpellId) return false;
    bot.petProbe = 2.0f;
    if (player.classId == 9) {
        // Demons by entry (creature_template): Voidwalker 1860, Felguard 17252, Felhunter 417, Imp 416, Succubus 1863.
        static constexpr std::array<uint32_t, 5> kSolo{1860, 17252, 417, 416, 1863}, kGroup{17252, 417, 416, 1863, 1860};
        const auto& order = bot.leader && bot.role != LocalBotRole::Tank ? kGroup : kSolo;
        const LocalSpellDefinition* best = nullptr;
        size_t bestRank = order.size();
        for (const uint32_t id : player.knownSpells) {
            const auto* d = ready(id);
            if (!d || !d->summonPetEntry || d->summonPetKind != 1 || d->summonPetDurationMs) continue;
            const size_t rank = size_t(std::find(order.begin(), order.end(), d->summonPetEntry) - order.begin());
            if (!best || rank < bestRank || (rank == bestRank && d->id > best->id)) { best = d; bestRank = rank; }
        }
        if (best) return cast(*best, player.guid);
        bot.petProbe = PetProbeSeconds;
        return false;
    }
    const auto known = [&](auto pred) -> const LocalSpellDefinition* {
        for (const uint32_t id : player.knownSpells) if (const auto* d = ready(id); d && pred(*d)) return d;
        return nullptr;
    };
    if (pet && pet->dead) {
        if (const auto* revive = known([](const LocalSpellDefinition& d) { return d.hunterPetAction == 3; })) return cast(*revive, player.guid);
        bot.petProbe = PetProbeSeconds;
        return false;
    }
    if (const auto* call = known([](const LocalSpellDefinition& d) { return d.hunterPetAction == 1; }); call && cast(*call, player.guid)) return true;
    if (const auto* tame = known([](const LocalSpellDefinition& d) { return d.channelProfile == 15; }); tame && tameCheck_) {
        const LocalRealmNpc* beast = nullptr;
        for (const auto& n : npcs) {
            if (n.dead || !n.health || n.npcDespawned || n.mapId != player.mapId || n.instanceId != player.instanceId || n.targetGuid ||
                n.npcSummonType || n.level > player.level || serviceNpc(n) || !tameCheck_(n.entry)) continue;
            if (planarSq(n.x, n.y, player.x, player.y) > TameRange * TameRange) continue;
            if (!beast || planarSq(n.x, n.y, player.x, player.y) < planarSq(beast->x, beast->y, player.x, player.y)) beast = &n;
        }
        if (beast) { face(player, beast->x, beast->y); return cast(*tame, beast->guid); }
    }
    bot.petProbe = PetProbeSeconds;
    return false;
}

bool LocalBotDirector::bearUp(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content) {
    // A druid tank takes Bear Form (FORM_BEAR 5) or Dire Bear Form (FORM_DIREBEAR 8), the higher it knows, through the
    // cast path (Spell::EffectApplyAura's SHAPESHIFT, which checks indoors, mounts and the rest); a refusal waits a minute.
    if (!command_ || player.classId != 11 || player.castingSpellId || player.globalCooldownMs) return false;
    const LocalSpellDefinition* form = nullptr;
    for (const uint32_t id : player.knownSpells) {
        const auto* d = content.spell(id);
        if (d && (d->formId == 5 || d->formId == 8) && (!form || d->formId > form->formId)) form = d;
    }
    if (!form || player.formSpellId == form->id || resting(bot.spellRest, form->id)) return false;
    std::string why;
    if (run(player, LocalRealmCommand{LocalAction::CastSpell, player.guid, form->id}, why)) return true;
    restFor(bot.spellRest, form->id, PetRestSeconds);
    return false;
}

bool LocalBotDirector::findNode(LocalBotState& bot, const LocalRealmPlayer& player, const LocalWorldContent& content) {
    // The open world's placed herb and ore nodes (GAMEOBJECT_TYPE_CHEST with a gathering lock: Resource) within
    // GatherRadius of it whose lock its Herbalism or Mining reaches, standing ready (the realm's shared state) and not
    // refused lately; the nearest one. The realm's use checks the rest (phase, tool, line of sight).
    if (!objects_ || player.instanceId) return false;
    const LocalGameObject* best = nullptr;
    float bestSq = GatherRadius * GatherRadius;
    for (const auto& o : content.gameObjects) {
        if (o.kind != LocalGameObjectKind::Resource || o.catalogObject || o.instanceObject || o.mapId != player.mapId) continue;
        if (o.requiredSkillId != 182 && o.requiredSkillId != 186) continue;
        const float d = planarSq(o.x, o.y, player.x, player.y);
        if (d > bestSq) continue;
        const auto* known = skill(player, o.requiredSkillId);
        if (!known || known->current < o.requiredSkill || resting(bot.nodeRest, o.id)) continue;
        const auto it = std::lower_bound(objects_->begin(), objects_->end(), o.id, [](const LocalGameObjectState& r, uint32_t id) { return r.id < id; });
        if (it == objects_->end() || it->id != o.id || it->status != kLocalGameObjectReady) continue;
        best = &o; bestSq = d;
    }
    if (!best) return false;
    bot.node = best->id; bot.nodeX = best->x; bot.nodeY = best->y; bot.nodeZ = best->z; bot.gatherSeconds = 0;
    bot.prey = 0;
    return true;
}

void LocalBotDirector::trade(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
                             const std::vector<LocalRealmNpc>& npcs) {
    const auto* npc = findNpc(npcs, bot.townNpc);
    if (!npc || !besideBot(*npc, player)) return;
    const uint64_t guid = npc->guid;
    const bool vendor = npc->vendor, repairer = npc->repairer;
    std::string why;
    if (vendor) {
        // Its gray (ITEM_QUALITY_POOR) items with a SellPrice, all of each, as a player empties junk at a merchant
        // (CMSG_SELL_ITEM: the vendor pays SellPrice x count). Worn items stay.
        std::vector<std::pair<uint32_t, uint32_t>> gray;
        for (const auto& stack : player.inventory) {
            if (!stack.itemId || !stack.count ||
                std::find(player.equipment.begin(), player.equipment.end(), stack.itemId) != player.equipment.end()) continue;
            const auto* item = content.item(stack.itemId);
            if (!item || item->quality != 0 || !item->value) continue;
            const auto it = std::find_if(gray.begin(), gray.end(), [&](const auto& g) { return g.first == stack.itemId; });
            if (it == gray.end()) gray.emplace_back(stack.itemId, stack.count); else it->second += stack.count;
        }
        for (const auto& [itemId, count] : gray) {
            LocalRealmCommand sell{LocalAction::SellToVendor, std::min<uint32_t>(count, 65535), itemId};
            sell.serviceNpcGuid = guid;
            run(player, sell, why);
        }
    }
    // CMSG_REPAIR_ITEM without an item: Player::DurabilityRepairAll at the repairer's price.
    if (repairer && std::any_of(player.inventory.begin(), player.inventory.end(), [](const LocalItemStack& s) {
            return s.instance.maxDurability && s.instance.curDurability < s.instance.maxDurability; })) {
        LocalRealmCommand repair{LocalAction::RepairEquipment};
        repair.serviceNpcGuid = guid;
        run(player, repair, why);
    }
}

bool LocalBotDirector::questErrand(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
                                   const std::vector<LocalRealmNpc>& npcs) {
    const float townSq = TownRadius * TownRadius;
    const auto giverNear = [&](const LocalRealmNpc& n) {
        return besideBot(n, player) && n.questGiver && !n.hostile && planarSq(n.x, n.y, bot.homeX, bot.homeY) <= townSq;
    };
    if (!bot.questNpc) {
        // At most every QuestScanSeconds (sooner after a kill while it works one): the quest log, and the givers of
        // its town for a kill quest of its level.
        if (bot.questScan > 0) return false;
        bot.questScan = bot.quest ? 4.f : 18.f+randomUnit(bot.randomState)*8.f;
        if (bot.quest) {
            const auto log = std::find_if(player.quests.begin(), player.quests.end(), [&](const LocalQuestProgress& q) { return q.id == bot.quest; });
            if (log == player.quests.end() || log->status == LocalQuestStatus::Failed || log->status == LocalQuestStatus::Rewarded ||
                bot.questSlot >= content.quests.size() || content.quests[bot.questSlot].id != bot.quest) {
                bot.quest = 0;
            } else {
                if (log->status != LocalQuestStatus::Complete) return false;
                // Complete: to its ender (quest_template's creature_questender) in its town.
                const uint32_t ender = content.quests[bot.questSlot].turnInEntry;
                for (const auto& n : npcs) if (ender && n.entry == ender && giverNear(n)) { bot.questNpc = n.guid; break; }
                if (!bot.questNpc) return false;
                bot.questOffer = bot.quest; bot.questTurnIn = true;
            }
        }
        if (!bot.questNpc) {
            // A giver in its town and the fitting creatures of its zone (the levels pickPrey hunts).
            std::vector<const LocalRealmNpc*> givers;
            std::vector<uint32_t> prey;
            for (const auto& n : npcs) {
                if (giverNear(n)) { if (givers.size() < 8) givers.push_back(&n); continue; }
                if (!besideBot(n, player) || !n.hostile || serviceNpc(n)) continue;
                if (int(n.level) < int(player.level) - LevelBelow || int(n.level) > int(player.level) + LevelAbove) continue;
                if (planarSq(n.x, n.y, bot.homeX, bot.homeY) > HuntRadius * HuntRadius) continue;
                if (prey.size() < 64 && std::find(prey.begin(), prey.end(), n.entry) == prey.end()) prey.push_back(n.entry);
            }
            if (givers.empty() || prey.empty() || player.race < 1 || player.race > 32 || player.classId < 1 || player.classId > 32) return false;
            // The first quest (by id) one of them gives whose objectives are all kills of those creatures or items their
            // loot holds (a collect objective: the drop the realm's loot tables name), open to it: its race, class and
            // level (Player::CanTakeQuest's basics), not taken or done, its prerequisite done. The realm's AcceptQuest
            // answers everything else; a refusal is remembered.
            const LocalRealmNpc* giver = nullptr;
            const auto workable = [&](const LocalQuestObjective& o) {
                if (o.type == LocalQuestObjective::Type::Kill) return std::find(prey.begin(), prey.end(), o.entry) != prey.end();
                return o.type == LocalQuestObjective::Type::Collect && o.count &&
                    std::any_of(prey.begin(), prey.end(), [&](uint32_t entry) { return drops(content, entry, o.entry); });
            };
            for (size_t i = 0; i < content.quests.size() && !giver; ++i) {
                const auto& q = content.quests[i];
                if (!q.giverEntry || q.objectives.empty() || q.minLevel > player.level) continue;
                if (std::none_of(givers.begin(), givers.end(), [&](const LocalRealmNpc* g) { return g->entry == q.giverEntry; })) continue;
                if ((q.allowableRaces && !(q.allowableRaces & (1u << (player.race - 1)))) ||
                    (q.allowableClasses && !(q.allowableClasses & (1u << (player.classId - 1))))) continue;
                if (!std::all_of(q.objectives.begin(), q.objectives.end(), workable)) continue;
                if (std::find(bot.refusedQuests.begin(), bot.refusedQuests.end(), q.id) != bot.refusedQuests.end()) continue;
                if (std::any_of(player.quests.begin(), player.quests.end(), [&](const LocalQuestProgress& l) { return l.id == q.id; }) ||
                    std::binary_search(player.completedQuestIds.begin(), player.completedQuestIds.end(), q.id)) continue;
                if (q.prerequisite && !std::binary_search(player.completedQuestIds.begin(), player.completedQuestIds.end(), q.prerequisite)) continue;
                for (const auto* g : givers) if (g->entry == q.giverEntry) { giver = g; bot.questOffer = q.id; bot.questSlot = uint32_t(i); break; }
            }
            if (!giver) return false;
            bot.questNpc = giver->guid; bot.questTurnIn = false;
        }
        bot.errandSeconds = 0;
    }
    const auto* npc = findNpc(npcs, bot.questNpc);
    if (!npc || !besideBot(*npc, player) || bot.errandSeconds > ErrandGiveUpSeconds) {
        bot.questNpc = 0; bot.questOffer = 0; bot.questTurnIn = false;
        return false;
    }
    bot.prey = 0; bot.hasGoal = false;
    if (planarSq(npc->x, npc->y, player.x, player.y) > 25.0f) {
        bot.activity = LocalBotActivity::Visiting;
        bot.targetX = npc->x; bot.targetY = npc->y; bot.targetZ = npc->z;
        bot.decisionTimer = 1.0f;
        return true;
    }
    std::string why;
    if (bot.questTurnIn) {
        // CMSG_QUESTGIVER_CHOOSE_REWARD: of the reward choices, the one the vendor pays most for (a bot's pick; the
        // realm's TurnInQuest takes the 1-based index, 0 without choices).
        LocalRealmCommand turnIn{LocalAction::TurnInQuest, npc->guid, bot.questOffer};
        const auto& def = content.quests[bot.questSlot];
        uint32_t best = 0;
        for (size_t i = 0; i < def.rewardChoices.size(); ++i) {
            const auto* item = content.item(def.rewardChoices[i].itemId);
            const uint32_t value = item ? item->value : 0;
            if (!turnIn.bid || value > best) { turnIn.bid = uint32_t(i + 1); best = value; }
        }
        if (run(player, turnIn, why)) { bot.quest = 0; bot.questScan=3.f; bot.prey=0;bot.hasGoal=false; }
        else bot.bagsFull = bot.bagsFull || why.rfind("Inventory full", 0) == 0;
    } else if (run(player, LocalRealmCommand{LocalAction::AcceptQuest, npc->guid, bot.questOffer}, why)) {
        bot.quest = bot.questOffer;bot.questScan=3.f;bot.prey=0;bot.hasGoal=false;
    } else {
        if (bot.refusedQuests.size() >= 16) bot.refusedQuests.erase(bot.refusedQuests.begin());
        bot.refusedQuests.push_back(bot.questOffer);
    }
    bot.questNpc = 0; bot.questOffer = 0; bot.questTurnIn = false;
    bot.activity = LocalBotActivity::Idle;
    bot.restTimer = 3.0f;
    bot.decisionTimer = 3.0f;
    return true;
}

bool LocalBotDirector::listItem(LocalRealmPlayer& seller, uint32_t itemId, uint16_t count,
                                const LocalWorldContent& content, std::string& result, uint8_t house) {
    const auto* item = content.item(itemId);
    if (!item) { result = "Unknown item"; return false; }
    const auto price = LocalAuctionPricing::buyoutFor(*item, count, 0.5f);
    return listItemPriced(seller, itemId, count, LocalAuctionPricing::bidFor(price), price,
                         720, content, result, house);
}

bool LocalBotDirector::listItemPriced(LocalRealmPlayer& seller, uint32_t itemId, uint16_t count,
                                     uint32_t bid, uint32_t buyout, uint32_t durationMinutes,
                                     const LocalWorldContent& content, std::string& result, uint8_t house) {
    if (!validLocalAuctionHouse(house)) { result = "Unknown auction house"; return false; }
    if (auctions_.size() >= MaxAuctions || nextAuctionId_ == UINT32_MAX) {
        result = "The auction house is full"; return false;
    }
    const auto* item = content.item(itemId);
    if (const auto* metadata = localAuctionMetadata(itemId); metadata && !metadata->tradeable()) {
        result = "Bound and quest items cannot be auctioned"; return false;
    }
    // HandleAuctionSellItem: no conjured item and none of limited duration.
    if (item && ((item->sourceItemFlags & 2U) || localItemDuration(itemId))) {
        result = "You can't auction that item"; return false;
    }
    if (const auto* metadata = localAuctionMetadata(itemId); metadata && metadata->has(LocalAuctionItemMetadata::Mount) && !localMountSupported(content,itemId)) {
        result = "Mount auctions require local mount learning and riding support"; return false;
    }
    if (!item || !count || count > item->stack || !bid || bid > 1000000000u ||
        buyout > 1000000000u || (buyout && buyout < bid) ||
        (durationMinutes != 720 && durationMinutes != 1440 && durationMinutes != 2880)) {
        result = "Invalid item, stack, price or auction duration"; return false;
    }
    const uint32_t worn = uint32_t(std::count(seller.equipment.begin(), seller.equipment.end(), itemId));
    if (uint32_t(carried(seller, itemId)) < uint32_t(count) + worn) {
        result = "Not enough unequipped items"; return false;
    }
    LocalRealmPlayer candidate = seller;
    LocalItemStack escrow;
    if (!takeCarriedSnapshot(candidate,itemId,count,escrow)) { result = "That concrete item is bound or no longer available"; return false; }
    // AuctionHouseMgr::GetAuctionDeposit, paid by a character when the listing is made.
    const uint32_t deposit = humanRecipient(seller.guid) ? localAuctionDeposit(item->value, count, durationMinutes, house) : 0u;
    if (seller.money < deposit) { result = "You don't have enough money for the deposit"; return false; }
    LocalAuction a;
    a.id = nextAuctionId_; a.itemId = itemId; a.count = count; a.instance=escrow.instance; a.deposit = deposit;
    a.bid = bid; a.buyout = buyout; a.seller = seller.guid; a.sellerName = seller.name;
    a.remainingSeconds = float(durationMinutes) * 60.0f; a.houseId = house;
    result = "Auction posted: " + item->name;
    auctions_.push_back(std::move(a)); // allocate before moving the seller's inventory
    seller.inventory.swap(candidate.inventory);
    seller.money -= deposit;
    ++nextAuctionId_;
    return true;
}

bool LocalBotDirector::buyout(uint32_t auctionId, LocalRealmPlayer& buyer,
                              const LocalWorldContent& content, std::string& result, uint8_t house) {
    auto it = std::find_if(auctions_.begin(), auctions_.end(),
                          [=](const LocalAuction& a) { return a.id == auctionId && (!house || a.houseId == house); });
    if (it == auctions_.end() || it->remainingSeconds <= 0 || !it->buyout) {
        result = "Auction unavailable for buyout"; return false;
    }
    if (it->seller == buyer.guid) { result = "That is your own auction"; return false; }
    const uint32_t held = it->highestBidder == buyer.guid ? it->highestBid : 0;
    const uint32_t due = it->buyout - std::min(it->buyout, held);
    if (buyer.money < due) { result = "You cannot afford that"; return false; }
    const auto* item = content.item(it->itemId);
    if (!item) { result = "Unknown item"; return false; }
    if (const auto* metadata = localAuctionMetadata(it->itemId); metadata && metadata->has(LocalAuctionItemMetadata::Mount) && !localMountSupported(content,it->itemId)) {
        result = "Mount purchases are unavailable until local mount riding is supported"; return false;
    }
    const bool proceeds = humanRecipient(it->seller);
    const bool refund = humanRecipient(it->highestBidder) && it->highestBidder != buyer.guid;
    const size_t needed = 1 + size_t(proceeds) + size_t(refund);
    if (needed > MaxDeliveries - deliveries_.size()) { result = "Auction delivery queue is full"; return false; }
    deliveries_.reserve(deliveries_.size() + needed);
    result = "Bought " + item->name + "; collect your mail at a mailbox";
    { LocalAuctionDelivery d{buyer.guid,it->itemId,0,it->count}; d.instance=it->instance; deliveries_.push_back(std::move(d)); }
    if (proceeds) deliveries_.push_back({it->seller, 0, localAuctionProfit(*it, it->buyout), 0}); // 4.976
    if (refund)
        deliveries_.push_back({it->highestBidder, 0, it->highestBid, 0});
    buyer.money -= due;
    auctions_.erase(it);
    return true;
}

bool LocalBotDirector::listStacksPriced(LocalRealmPlayer& seller, uint32_t itemId,
        uint16_t count, uint16_t stacks, uint32_t bid, uint32_t buyout, uint32_t durationMinutes,
        const LocalWorldContent& content, std::string& result, uint8_t house) {
    if (!stacks || stacks > LocalGameplay::MaxInventory ||
        auctions_.size() + stacks > MaxAuctions || uint64_t(nextAuctionId_) + stacks >= UINT32_MAX) {
        result = "Invalid stack count or insufficient auction space"; return false;
    }
    if (stacks == 1) return listItemPriced(seller,itemId,count,bid,buyout,durationMinutes,content,result,house);
    // All stacks are accepted and persisted as one command. A failure cannot
    // leave half a requested batch sold or require many synchronous saves.
    LocalBotDirector candidate = *this;
    LocalRealmPlayer inventoryCandidate = seller;
    for (uint16_t i=0;i<stacks;++i)
        if (!candidate.listItemPriced(inventoryCandidate,itemId,count,bid,buyout,durationMinutes,content,result,house)) return false;
    result = "Posted " + std::to_string(stacks) + " auction stacks";
    *this = std::move(candidate); seller = std::move(inventoryCandidate);
    return true;
}

bool LocalBotDirector::placeBid(uint32_t auctionId, LocalRealmPlayer& bidder,
                                uint32_t amount, std::string& result, uint8_t house) {
    auto it = std::find_if(auctions_.begin(), auctions_.end(),
                          [=](const LocalAuction& a) { return a.id == auctionId && (!house || a.houseId == house); });
    if (it == auctions_.end() || it->remainingSeconds <= 0) { result = "That auction has ended"; return false; }
    if (it->seller == bidder.guid) { result = "That is your own auction"; return false; }
    const uint64_t minimum = it->highestBid ? uint64_t(it->highestBid) + std::max(1u, it->highestBid / 20u) : it->bid;
    if (amount < minimum || amount > 1000000000u || (it->buyout && amount >= it->buyout)) {
        result = "Invalid bid; use buyout for the buyout price"; return false;
    }
    const uint32_t held = it->highestBidder == bidder.guid ? it->highestBid : 0;
    if (bidder.money < amount - held) { result = "You cannot afford that bid"; return false; }
    const bool refund = humanRecipient(it->highestBidder) && it->highestBidder != bidder.guid;
    if (refund && deliveries_.size() >= MaxDeliveries) { result = "Auction delivery queue is full"; return false; }
    deliveries_.reserve(deliveries_.size() + size_t(refund));
    result = "Bid placed";
    if (refund)
        deliveries_.push_back({it->highestBidder, 0, it->highestBid, 0});
    bidder.money -= amount - held;
    it->highestBid = amount; it->highestBidder = bidder.guid;
    return true;
}

bool LocalBotDirector::cancelAuction(uint32_t id, LocalRealmPlayer& seller, std::string& result, uint8_t house) {
    auto it = std::find_if(auctions_.begin(), auctions_.end(), [=](const LocalAuction& a) {return a.id == id && (!house || a.houseId == house);});
    if (it == auctions_.end() || it->seller != seller.guid) {
        result = "Only your own auction can be cancelled"; return false;
    }
    // WorldSession::HandleAuctionRemoveItem: with a bidder the seller pays the house cut of the current bid
    // (localAuctionCancelPenalty = AuctionEntry::GetAuctionCut) and the bidder's money goes back to them
    // (SendAuctionCancelledToBidderMail); the deposit stays with the house either way.
    const bool refund = it->highestBidder != 0;
    const uint32_t penalty = refund ? localAuctionCancelPenalty(*it) : 0u;
    if (penalty > seller.money) {result = "You don't have enough money to cancel that auction"; return false;}
    const size_t needed = 1 + size_t(refund && humanRecipient(it->highestBidder));
    if (needed > MaxDeliveries - deliveries_.size()) {result = "Auction delivery queue is full"; return false;}
    deliveries_.reserve(deliveries_.size() + needed);
    result = "Auction cancelled; item returned when there is bag space";
    { LocalAuctionDelivery d{seller.guid,it->itemId,0,it->count}; d.instance=it->instance; deliveries_.push_back(std::move(d)); }
    if (refund && humanRecipient(it->highestBidder)) deliveries_.push_back({it->highestBidder, 0, it->highestBid, 0});
    seller.money -= penalty;
    auctions_.erase(it); return true;
}

bool LocalBotDirector::restoreDeliveries(const std::vector<LocalAuctionDelivery>& entries) {
    if (entries.size() > MaxDeliveries) return false;
    for (const auto& d : entries) {
        LocalItemStack stack{d.itemId,d.count,255,d.instance};
        if (!d.recipient || (!d.itemId && !d.money) || (bool(d.itemId) != bool(d.count)) || d.money > 1000000000u ||
            (d.itemId && !validLocalItemInstance(stack)) || (!d.itemId && d.instance!=LocalItemInstanceState{})) return false;
    }
    deliveries_ = entries; return true;
}

bool LocalBotDirector::deliver(LocalRealmPlayer& player, const LocalWorldContent& content) {
    bool changed = false;
    for (auto it = deliveries_.begin(); it != deliveries_.end();) {
        // Bot auctions are a bounded local economy; retired bot proceeds do
        // not need to keep an offline human's delivery queue occupied.
        if (isBot(it->recipient) || isMarketSeller(it->recipient)) {it = deliveries_.erase(it); changed = true; continue;}
        if (it->recipient != player.guid || player.money > LocalAuctionPricing::MoneyCap) {++it; continue;}
        // Money-only escrow can drain as wallet space becomes available. Keep
        // the exact unpaid remainder; mixed item/money records remain atomic.
        const uint32_t room = LocalAuctionPricing::MoneyCap - player.money;
        if (!it->itemId && it->money > room) {
            if (room) { player.money += room; it->money -= room; changed = true; }
            ++it; continue;
        }
        if (it->money > room) {++it; continue;}
        if (it->itemId) {
            LocalItemStack stack{it->itemId,it->count,255,it->instance};
            if (!content.item(it->itemId) || !addLocalInventoryStack(player,stack,content)) {++it; continue;}
        }
        player.money += it->money;
        it = deliveries_.erase(it); changed = true;
    }
    return changed;
}

bool LocalBotDirector::restoreAuctionSequence(uint32_t next, std::string& error) {
    if (!next || next < nextAuctionId_) {
        error = "Invalid saved auction sequence"; return false;
    }
    nextAuctionId_ = next;
    error.clear(); return true;
}

bool LocalBotDirector::restoreAuctions(const std::vector<LocalAuction>& auctions,
                                       std::string& error) {
    if (auctions.size() > MaxAuctions) {
        error = "Saved auction count exceeds the limit";
        return false;
    }
    uint32_t next = 1;
    for (const auto& listing : auctions) {
        const LocalItemStack persisted{listing.itemId,listing.count,255,listing.instance};
        if (!listing.id || listing.id==UINT32_MAX || !listing.itemId || !listing.count || !listing.seller ||
            !validLocalItemInstance(persisted) || listing.instance.soulbound || (listing.instance.instanceFlags&1u) ||
            listing.sellerName.empty() || listing.sellerName.size()>48 || !validLocalAuctionHouse(listing.houseId) ||
            bool(listing.highestBid)!=bool(listing.highestBidder) ||
            listing.highestBidder==listing.seller || listing.highestBid>1000000000u ||
            (listing.highestBid && (listing.highestBid<listing.bid || (listing.buyout && listing.highestBid>=listing.buyout)))) {
            error = "Invalid saved auction";
            return false;
        }
        if (!listing.bid || listing.bid > 1000000000u || listing.buyout > 1000000000u || (listing.buyout && listing.bid > listing.buyout)) {
            error = "Invalid saved auction price";
            return false;
        }
        if (!std::isfinite(listing.remainingSeconds) || listing.remainingSeconds < 0.0f ||
            listing.remainingSeconds > 172800.0f) {
            error = "Invalid saved auction duration";
            return false;
        }
        for (const auto& other : auctions) {
            if (&other != &listing && other.id == listing.id) {
                error = "Duplicate saved auction id";
                return false;
            }
        }
        next = std::max(next, listing.id + 1);
    }
    auctions_ = auctions;
    nextAuctionId_ = next;
    error.clear();
    return true;
}

// --- Party companions --------------------------------------------------------
// A bot in a party with a human plays as that party's member: it follows the human (the party's leader, else its first
// human member), fights what attacks the group in its role, rests between fights, votes on the group's loot rolls and
// travels to its leader - into the leader's instance through the group's binding. Everything it does goes through the
// realm's command path (PartyAccept, LootRollVote, CastSpell, Loot): the commands a LAN guest's client sends.

namespace {
constexpr const char* kCompanionNames[] = {"Asgerd", "Bram", "Cedra", "Dagny", "Edvin", "Freya", "Gunnar", "Hilde", "Ivar", "Junia", "Kaelra", "Lyris"};
/// A living creature beside the character: its map and its instance (a companion fights in dungeons too).
bool sameWorld(const LocalRealmNpc& n, const LocalRealmPlayer& p) {
    return !n.dead && n.health && !n.npcDespawned && !n.npcHidden && !n.npcUnsummoned &&
        !n.scriptActorRetired && !n.npcCompanion && n.mapId == p.mapId && n.instanceId == p.instanceId;
}
/// A breakable crowd control on it (Polymorph, Sap, Freezing Trap - AuraEffect::HandleBreakableCCAuraProc's): left alone.
bool crowdControlled(const LocalRealmNpc& n) {
    return std::any_of(n.controls.begin(), n.controls.end(), [](const LocalNpcControl& c) { return c.breakable && c.remainingMs; });
}
/// LocalGameplay::validCharacterOptions' WotLK race/class table (the pinned playercreateinfo rows), kept here so a
/// suite that links the bots without the gameplay unit still links.
bool raceMayBe(uint8_t race, uint8_t cls) {
    constexpr uint16_t classes[] = {0x0, 0x376, 0x2da, 0x7e, 0x87a, 0x372, 0x8ca, 0x352, 0x1fa, 0x0, 0x37c, 0x1ee};
    return cls <= 11 && race < sizeof(classes) / sizeof(classes[0]) && (classes[race] & (1u << cls));
}
/// ChrRaces' faction side (Alliance 1, Horde 2).
uint8_t raceTeam(uint8_t race) {
    switch (race) {
        case 1: case 3: case 4: case 7: case 11: return 1;
        case 2: case 5: case 6: case 8: case 10: return 2;
        default: return 0;
    }
}
} // namespace

LocalBotRole LocalBotDirector::defaultRole(uint8_t classId) {
    switch (classId) {
        case 1: case 2: return LocalBotRole::Tank;                 // warrior, paladin
        case 5: case 7: case 11: return LocalBotRole::Healer;      // priest, shaman, druid
        default: return LocalBotRole::Dps;
    }
}
LocalBotRole LocalBotDirector::groupRole(uint8_t classId, const LocalBotGroup& group, uint64_t self, bool bearForm) const {
    bool tank = false, healer = false;
    for (const auto m : group.members) {
        const auto* mate = m == self ? nullptr : state(m);
        if (!mate || !mate->leader) continue;   // a bot of the group that already joined
        tank |= mate->role == LocalBotRole::Tank; healer |= mate->role == LocalBotRole::Healer;
    }
    using R = LocalBotRole;
    static constexpr R none = R::Dps;
    const std::array<R, 2> roles = classId == 1 || classId == 6 ? std::array<R, 2>{R::Tank, none}
        : classId == 2 ? std::array<R, 2>{R::Tank, R::Healer}
        : classId == 11 ? std::array<R, 2>{R::Healer, bearForm ? R::Tank : none}   // a druid tanks in Bear Form
        : classId == 5 || classId == 7 ? std::array<R, 2>{R::Healer, none} : std::array<R, 2>{none, none};
    for (const auto r : roles) {
        if (r == R::Tank && !tank) return R::Tank;
        if (r == R::Healer && !healer) return R::Healer;
    }
    return R::Dps;
}
const char* LocalBotDirector::roleName(LocalBotRole role) {
    return role == LocalBotRole::Tank ? "tank" : role == LocalBotRole::Healer ? "heal" : "dps";
}
uint8_t LocalBotDirector::lootVote(uint32_t itemId, const std::vector<uint8_t>& humanClasses) {
    // Weapons (ITEM_CLASS_WEAPON 2) and armour (ITEM_CLASS_ARMOR 4) a human of the group may wear (AllowableClass) are
    // the players' (ROLL_PASS); anything else a bot greeds (ROLL_GREED). A bot never rolls Need.
    const auto* meta = localAuctionMetadata(itemId);
    if (!meta || (meta->itemClass != 2 && meta->itemClass != 4)) return 2;
    for (const uint8_t c : humanClasses)
        if (c && c <= 32 && (!meta->allowableClasses || (meta->allowableClasses & (1u << (c - 1))))) return 0;
    return 2;
}
const LocalBotState* LocalBotDirector::state(uint64_t guid) const {
    for (const auto& b : bots_) if (b.guid == guid) return &b;
    return nullptr;
}
size_t LocalBotDirector::rosterSize() const {
    return size_t(std::count_if(bots_.begin(), bots_.end(), [](const LocalBotState& b) { return !b.companion; }));
}
const LocalRealmPlayer* LocalBotDirector::everyone(uint64_t guid) const {
    if (!companions_ || !guid) return nullptr;
    for (const auto* p : *companions_->everyone) if (p && p->guid == guid) return p;
    return nullptr;
}

uint64_t LocalBotDirector::addCompanion(const LocalRealmPlayer& reference, std::vector<LocalRealmPlayer>& players,
                                        uint8_t classId, LocalBotRole role, bool fixed) {
    if (!classId || classId > 11 || classId == 10) return 0;
    if (size_t(std::count_if(bots_.begin(), bots_.end(), [](const LocalBotState& b) { return b.companion; })) >= MaxCompanions) return 0;
    // A race of the reference's faction that may be this class (playercreateinfo): its own first.
    uint8_t race = raceMayBe(reference.race, classId) ? reference.race : 0;
    for (const uint8_t r : {1, 3, 4, 7, 11, 2, 5, 6, 8, 10})
        if (!race && raceTeam(r) == raceTeam(reference.race) && raceMayBe(r, classId)) race = r;
    if (!race) return 0;
    const uint32_t serial = ++companionSerial_;
    LocalBotState bot;
    LocalRealmPlayer player;
    createBot(bot, player, kLocalBotGuidPrefix | (0x1000u + serial), seed_ * 2654435761u + (0x1000u + serial) * 40503u,
              kCompanionNames[(serial - 1) % (sizeof(kCompanionNames) / sizeof(kCompanionNames[0]))], reference,
              &LocalBotDirector::randomUnit, &LocalBotDirector::nextRandom);
    // Beside the reference, of its level (a companion for a party matches the leader).
    // A partial dismissal must not reuse a surviving companion's name when
    // the serial wraps around the list.
    for (size_t i=0;i<std::size(kCompanionNames);++i) {
        const auto* name=kCompanionNames[(serial-1+i)%std::size(kCompanionNames)];
        if (!localChatNameEqual(reference.name,name) &&
            std::none_of(players.begin(),players.end(),[&](const auto& p){return localChatNameEqual(p.name,name);})) {
            player.name=name;break;
        }
    }
    player.race = race; player.classId = classId; player.level = std::max<uint8_t>(1, reference.level);
    player.x = reference.x + std::cos(player.orientation) * 4.0f;
    player.y = reference.y + std::sin(player.orientation) * 4.0f;
    player.z = reference.z;
    settleSpawn(bot,player,reference,ground_);
    bot.companion = true; bot.role = role; bot.roleSet = fixed;
    bot.homeX = bot.targetX = bot.townX = player.x; bot.homeY = bot.targetY = bot.townY = player.y; bot.homeZ = bot.targetZ = bot.townZ = player.z;
    bot.auctionTimer = 600.0f; bot.townTimer = 600.0f;
    bots_.push_back(bot);
    players.push_back(std::move(player));
    return bot.guid;
}

bool LocalBotDirector::dismiss(uint64_t guid, std::vector<LocalRealmPlayer>& players) {
    const auto it = std::find_if(bots_.begin(), bots_.end(), [&](const LocalBotState& b) { return b.guid == guid && b.companion; });
    if (it == bots_.end()) return false;
    for (auto& o : bots_) for (auto& m : o.mates) if (m == guid) m = 0;
    bots_.erase(it);
    players.erase(std::remove_if(players.begin(), players.end(), [&](const LocalRealmPlayer& p) { return p.guid == guid; }), players.end());
    return true;
}

size_t LocalBotDirector::order(uint64_t leader, LocalBotOrder order, uint64_t target) {
    size_t taken = 0;
    for (auto& bot : bots_) {
        if (!leader || bot.leader != leader) continue;
        ++taken;
        bot.staying = order == LocalBotOrder::Stay;
        bot.assist = order == LocalBotOrder::Attack ? target : 0;
        if (bot.staying) bot.stayX = std::numeric_limits<float>::quiet_NaN();   // where it stands at its next look
        bot.decisionTimer = 0;
    }
    return taken;
}

bool LocalBotDirector::setRole(uint64_t guid, LocalBotRole role) {
    for (auto& bot : bots_) if (bot.guid == guid) { bot.role = role; bot.roleSet = true; bot.decisionTimer = 0; return true; }
    return false;
}

bool LocalBotDirector::answerInvitations(std::vector<LocalRealmPlayer>& players) {
    // WorldSession::HandleGroupAcceptOpcode / HandleGroupDeclineOpcode from the bot: it joins a party whose inviter is
    // within InviteLevels of its own level, and declines the rest.
    bool changed = false;
    for (const auto& invite : invites_) {
        if (!state(invite.bot)) continue;
        const auto it = std::find_if(players.begin(), players.end(), [&](const LocalRealmPlayer& p) { return p.guid == invite.bot; });
        if (it == players.end()) continue;
        const auto* inviter = everyone(invite.from);
        const bool accept = inviter && !it->dead && std::abs(int(it->level) - int(inviter->level)) <= InviteLevels;
        std::string why;
        changed = run(*it, LocalRealmCommand{accept ? LocalAction::PartyAccept : LocalAction::PartyDecline, 0, invite.id}, why) || changed;
    }
    invites_.clear();
    return changed;
}

void LocalBotDirector::answerRolls(std::vector<LocalRealmPlayer>& players) {
    // CMSG_LOOT_ROLL from the bot (Group::CountRollVote): Pass on gear its group's humans may use, Greed on the rest.
    for (const auto& roll : rolls_) {
        const auto* bot = state(roll.bot);
        const auto it = std::find_if(players.begin(), players.end(), [&](const LocalRealmPlayer& p) { return p.guid == roll.bot; });
        if (!bot || it == players.end()) continue;
        std::vector<uint8_t> classes;
        for (const auto& g : groups_) if (g.id == bot->group)
            for (const auto m : g.members) if (!localBotGuid(m)) if (const auto* human = everyone(m)) classes.push_back(human->classId);
        std::string why;
        run(*it, LocalRealmCommand{LocalAction::LootRollVote, 0, roll.id, lootVote(roll.itemId, classes)}, why);
    }
    rolls_.clear();
}

void LocalBotDirector::followGroups(std::vector<LocalRealmPlayer>& players) {
    for (auto& bot : bots_) {
        const LocalBotGroup* group = nullptr;
        for (const auto& g : groups_)
            if (std::find(g.members.begin(), g.members.end(), bot.guid) != g.members.end()) { group = &g; break; }
        // The human it follows: the party's leader, else (a bot promoted) the first human member.
        uint64_t leader = 0;
        if (group) for (const auto m : group->members) if (!localBotGuid(m)) { leader = m; break; }
        const auto it = std::find_if(players.begin(), players.end(), [&](const LocalRealmPlayer& p) { return p.guid == bot.guid; });
        if (it == players.end()) continue;
        if (!leader || !everyone(leader)) {
            if (bot.leader) leaveGroup(bot, *it);
            continue;
        }
        if (bot.leader != leader || bot.group != group->id) {
            // Joined: its own goals wait (a listing on its way, a quest errand, a camp, a node), its band is let go.
            bot.leader = leader; bot.group = group->id;
            if (!bot.roleSet) bot.role = groupRole(it->classId, *group, bot.guid, knows(*it, 5487) || knows(*it, 9634)); // Bear / Dire Bear Form
            bot.prey = 0; bot.hasGoal = false; bot.selling = false; bot.corpse = 0; bot.node = 0; bot.questNpc = 0;
            bot.questTurnIn = false; bot.victim = 0; bot.backoffs = 0; bot.staying = false; bot.assist = 0;
            for (auto& o : bots_) for (auto& m : o.mates) if (m == bot.guid) m = 0;
            bot.mates = {}; bot.bandLeader = 0;
            bot.activity = LocalBotActivity::Following;
            bot.decisionTimer = 0;
        }
        // Its place in the formation: its index among the group's bots.
        uint8_t slot = 0;
        for (const auto m : group->members) { if (m == bot.guid) break; if (localBotGuid(m)) ++slot; }
        bot.slot = slot;
    }
}

void LocalBotDirector::leaveGroup(LocalBotState& bot, LocalRealmPlayer& player) {
    // Back to its own goals where it stands - out of the instance it was left in first (its entry point).
    bot.leader = 0; bot.group = 0; bot.staying = false; bot.assist = 0; bot.victim = 0; bot.corpse = 0; bot.backoffs = 0;
    player.attackTarget = 0; stopShooting(player);
    std::string why;
    if (player.instanceId && companions_ && companions_->travel) companions_->travel(player, nullptr, why);
    if (player.standState != kLocalStandStateStand) player.standState = kLocalStandStateStand;
    bot.homeX = bot.targetX = bot.townX = player.x; bot.homeY = bot.targetY = bot.townY = player.y; bot.homeZ = bot.targetZ = bot.townZ = player.z;
    bot.hasGoal = false; bot.prey = 0;
    bot.activity = LocalBotActivity::Idle;
    bot.decisionTimer = 0.5f;
}

bool LocalBotDirector::taunt(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
                             const LocalRealmNpc& victim, float distance) {
    // A taunt it knows (SPELL_EFFECT_ATTACK_ME with SPELL_AURA_MOD_TAUNT: Taunt, Hand of Reckoning, Growl - tauntProfile
    // 1) at a creature on a groupmate; the cast path checks its stance, range and the creature's taunt immunity.
    if (!command_ || player.castingSpellId || player.globalCooldownMs) return false;
    for (const uint32_t id : player.knownSpells) {
        const auto* d = content.spell(id);
        if (!d || d->tauntProfile != 1 || !botCastable(*d) || resting(bot.spellRest, id) || cooling(player, id) ||
            !botAffordable(player, *d) || distance > botReach(*d)) continue;
        std::string why;
        if (run(player, LocalRealmCommand{LocalAction::CastSpell, victim.guid, id}, why)) return true;
        restFor(bot.spellRest, id, SpellRestSeconds);
    }
    return false;
}

bool LocalBotDirector::healGroup(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
                                 const std::vector<const LocalRealmPlayer*>& members, const std::vector<LocalRealmNpc>& npcs) {
    if (!command_) return false;
    if (player.castingSpellId) return true;
    if (player.globalCooldownMs) return false;
    const auto ready = [&](const LocalSpellDefinition& d) {
        if (bot.evading && (d.castTimeMs || d.channelProfile)) return false;
        return botCastable(d) && !resting(bot.spellRest, d.id) && !cooling(player, d.id) && botAffordable(player, d);
    };
    // The member with the lowest health below HealBelowGroupPct within HealRange (itself too).
    const LocalRealmPlayer* lowest = nullptr;
    uint32_t lowestPct = HealBelowGroupPct;
    for (const auto* m : members) {
        const uint32_t pct = percentOf(m->health, m->maxHealth);
        if (pct >= lowestPct || planarSq(m->x,m->y,player.x,player.y)>HealRange*HealRange) continue;
        if (pct>=35 && std::any_of(members.begin(),members.end(),[&](const auto* other) {
            if(other==&player || !other->castingSpellId || other->castTarget!=m->guid)return false;
            const auto* spell=content.spell(other->castingSpellId);
            return spell && spell->heal && uint64_t(m->health)+spell->heal>=m->maxHealth;
        })) continue;
        lowest=m;lowestPct=pct;
    }
    std::string why;
    if (lowest) {
        // The right-sized heal: the smallest it knows whose average covers what is missing, else its largest.
        const uint64_t missing = lowest->maxHealth - lowest->health;
        const float distance = std::sqrt(planarSq(lowest->x, lowest->y, player.x, player.y));
        const auto average = [](const LocalSpellDefinition& d) { return (uint64_t(d.heal) + std::max(d.heal, d.healMax)) / 2; };
        const LocalSpellDefinition* fit = nullptr;
        const LocalSpellDefinition* largest = nullptr;
        for (const uint32_t id : player.knownSpells) {
            const auto* d = content.spell(id);
            if (!d || !d->heal || d->damage || localHasPeriodicDamage(*d) || !ready(*d)) continue;
            if (lowest != &player && d->range <= 0) continue;   // a heal of the caster alone
            if (d->range > 0 && distance > d->range) continue;
            if (average(*d) >= missing && (!fit || average(*d) < average(*fit))) fit = d;
            if (!largest || average(*d) > average(*largest)) largest = d;
        }
        const auto* pick = fit ? fit : largest;
        if (!pick) return false;
        if (run(player, LocalRealmCommand{LocalAction::CastSpell, lowest->guid, pick->id}, why)) return true;
        restFor(bot.spellRest, pick->id, SpellRestSeconds);
        return false;
    }
    // Nobody hurt: a cheap dispel (a pure friendly dispel - dispelProfile 2 - above DispelAbovePct mana) of a creature's
    // aura a member carries whose DispelType it removes. The cast path's NOTHING_TO_DISPEL answers the rest.
    if (player.resourceType != LocalResourceType::Mana || percentOf(player.mana, player.maxMana) < DispelAbovePct) return false;
    for (const uint32_t id : player.knownSpells) {
        const auto* d = content.spell(id);
        if (!d || d->dispelProfile != 2 || !(d->dispelTarget & 1) || !ready(*d)) continue;
        for (const auto* m : members) {
            if (d->range > 0 && planarSq(m->x, m->y, player.x, player.y) > d->range * d->range) continue;
            const bool dispellable = std::any_of(m->statAuras.begin(), m->statAuras.end(), [&](const LocalStatAura& a) {
                const auto* aura = content.spell(a.spellId);
                return a.casterGuid && aura && aura->dispelType &&
                    std::find(d->dispelTypes.begin(), d->dispelTypes.end(), aura->dispelType) != d->dispelTypes.end() && findNpc(npcs, a.casterGuid);
            });
            if (!dispellable) continue;
            if (run(player, LocalRealmCommand{LocalAction::CastSpell, m->guid, id}, why)) return true;
            restFor(bot.spellRest, id, SpellRestSeconds);
            return false;
        }
    }
    return false;
}

void LocalBotDirector::companionDecide(LocalBotState& bot, LocalRealmPlayer& player, const LocalRealmPlayer& leader,
                                       const LocalWorldContent& content, const std::vector<LocalRealmNpc>& npcs) {
    bot.decisionTimer = bot.role==LocalBotRole::Healer?.25f:.45f;
    const auto stand = [&] {
        if (player.standState != kLocalStandStateStand) localSetStandState(player, kLocalStandStateStand, content);
    };
    // The group beside it: its living members on this map and instance.
    const LocalBotGroup* group = nullptr;
    for (const auto& g : groups_) if (g.id == bot.group) { group = &g; break; }
    const auto member = [&](uint64_t guid) {
        return group && std::find(group->members.begin(), group->members.end(), guid) != group->members.end();
    };
    std::vector<const LocalRealmPlayer*> members;
    if (group) for (const auto m : group->members) {
        const auto* p = m == player.guid ? &player : everyone(m);
        if (p && p->mapId == player.mapId && p->instanceId == player.instanceId && !p->dead && !p->ghost && p->health) members.push_back(p);
    }
    // The creature it fought is down: its corpse's loot when the group's rules gave it the loot (round robin, free for all).
    if (const auto* fallen = findNpc(npcs, bot.victim); bot.victim && (!fallen || !sameWorld(*fallen, player))) {
        if (player.attackTarget == bot.victim) player.attackTarget = 0;
        if (player.rangedAutoSpellId && player.rangedTarget == bot.victim) stopShooting(player);
        if (fallen && fallen->dead && fallen->lootable && fallen->lootOwner == player.guid && command_ && !bot.bagsFull) {
            bot.corpse = fallen->guid; bot.corpseSeconds = 0;
        }
        bot.victim = 0; bot.backoffs = 0; bot.pullDelay=3.f;
    }
    if (const auto* named = findNpc(npcs, bot.assist); bot.assist && (!named || !sameWorld(*named, player))) bot.assist = 0;
    if (bot.staying && std::isnan(bot.stayX)) { bot.stayX = player.x; bot.stayY = player.y; bot.stayZ = player.z; }

    // What attacks the group within GuardRange of the leader: on a healer, on the other members (the lowest first), on it.
    const LocalRealmNpc* onHealer = nullptr;
    const LocalRealmNpc* onOther = nullptr;
    const LocalRealmNpc* onSelf = nullptr;
    const LocalRealmNpc* nearest = nullptr;
    uint32_t otherPct = 101;
    for (const auto& n : npcs) {
        if (!n.targetGuid || !sameWorld(n, player) || !member(n.targetGuid)) continue;
        if (planarSq(n.x, n.y, leader.x, leader.y) > GuardRange * GuardRange) continue;
        if (!nearest || planarSq(n.x, n.y, player.x, player.y) < planarSq(nearest->x, nearest->y, player.x, player.y)) nearest = &n;
        if (n.targetGuid == player.guid) { if (!onSelf) onSelf = &n; continue; }
        const auto* mate = state(n.targetGuid);
        if (mate && mate->role==LocalBotRole::Tank && bot.role==LocalBotRole::Tank)continue;
        if (mate && mate->role == LocalBotRole::Healer) { if (!onHealer) onHealer = &n; continue; }
        const auto* victim = n.targetGuid == leader.guid ? &leader : everyone(n.targetGuid);
        const uint32_t pct = victim ? percentOf(victim->health, victim->maxHealth) : 100;
        if (pct < otherPct) { onOther = &n; otherPct = pct; }
    }
    // The leader's target (its swing or shot, else its spell's): a creature, hostile or already on the group.
    const LocalRealmNpc* leaderTarget = nullptr;
    for (const uint64_t guid : {engagedTarget(leader), leader.castTarget}) {
        const auto* n = findNpc(npcs, guid);
        if (n && sameWorld(*n, player) && (n->hostile || member(n->targetGuid))) { leaderTarget = n; break; }
    }
    const LocalRealmNpc* named = findNpc(npcs, bot.assist);
    const LocalRealmNpc* current = findNpc(npcs, bot.victim);
    if (current && !sameWorld(*current, player)) current = nullptr;
    const LocalRealmNpc* tankVictim = nullptr;
    if (group) for (const auto m : group->members)
        if (const auto* mate = state(m); mate && mate != &bot && mate->role == LocalBotRole::Tank && mate->victim)
            if (const auto* n = findNpc(npcs, mate->victim); n && sameWorld(*n, player)) { tankVictim = n; break; }
    // Crowd control holds (a sheep is left a sheep) unless the leader named it with `.bot attack`.
    const auto free = [](const LocalRealmNpc* n) { return n && !crowdControlled(*n) ? n : nullptr; };

    if (bot.role == LocalBotRole::Healer) {
        // Heals first; in a fight it keeps HealerStandOff from the nearest creature on the group and never swings.
        player.attackTarget = 0;
        if (player.rangedAutoSpellId) stopShooting(player);
        if (healGroup(bot, player, content, members, npcs)) { stand(); return; }
        const LocalRealmPlayer* rescue=nullptr;
        for (const auto* m:members) {
            const float range=planarSq(m->x,m->y,player.x,player.y);
            if (range>24.f*24.f && range<65.f*65.f &&
                percentOf(m->health,m->maxHealth)<(rescue?percentOf(rescue->health,rescue->maxHealth):HealBelowGroupPct))rescue=m;
        }
        if (rescue) {
            stand();bot.victim=0;bot.activity=LocalBotActivity::Fighting;
            bot.targetX=rescue->x;bot.targetY=rescue->y;bot.targetZ=rescue->z;
            bot.standOff=HealerStandOff;
            return;
        }
        if (nearest) {
            stand();
            bot.victim = 0;
            bot.activity = LocalBotActivity::Fighting;
            bot.targetX = nearest->x; bot.targetY = nearest->y; bot.targetZ = nearest->z;
            bot.standOff = HealerStandOff;
            return;
        }
    } else {
        const LocalRealmNpc* target = nullptr;
        if (free(named)) target = named;
        else if (bot.role == LocalBotRole::Tank) {
            // A creature on a groupmate is pulled off it; otherwise what it holds, the leader's target, what hits it.
            target = free(onHealer);
            if (!target) target = free(onOther);
            if (!target && free(current) && current->targetGuid == player.guid) target = current;
            if (!target) target = free(leaderTarget);
            if (!target) target = free(onSelf);
            if (!target) target = free(current);
            // A ready group with an NPC main tank can advance one small pack at a time.
            if (!target && !nearest && !tankVictim && player.instanceId && companions_ &&
                companions_->assistPulls && !bot.staying && group && members.size()>=5 &&
                members.size()==group->members.size() && bot.pullDelay<=0) {
                bool ready=true,healer=false,hasHealerBot=false;
                for (const auto* m:members) {
                    const auto* mate=state(m->guid);
                    if(mate && mate->role==LocalBotRole::Tank && mate->guid<bot.guid)ready=false;
                    if(mate && mate->role==LocalBotRole::Healer) {
                        hasHealerBot=true;
                        healer=healer || percentOf(m->mana,m->maxMana)>=35;
                    }
                    if (engagedTarget(*m) || m->castingSpellId || percentOf(m->health,m->maxHealth)<80 ||
                        planarSq(m->x,m->y,leader.x,leader.y)>24.f*24.f || std::abs(m->z-leader.z)>4.f ||
                        !botnav::safe(companions_->hazards,*m,m->x,m->y,.5f)) ready=false;
                }
                if (!hasHealerBot && members.size()==5 &&
                    (leader.classId==2 || leader.classId==5 || leader.classId==7 || leader.classId==11))
                    healer=percentOf(leader.mana,leader.maxMana)>=35;
                const float fx=std::cos(leader.orientation),fy=std::sin(leader.orientation);
                float best=16.f*16.f;
                if (healer && ready) for (const auto& n:npcs) {
                    if (!sameWorld(n,player) || !n.hostile || n.targetGuid || serviceNpc(n) ||
                        (n.npcUnitFlags&kBotUnattackableFlags) || crowdControlled(n) || std::abs(n.z-leader.z)>3.f) continue;
                    const float dx=n.x-leader.x,dy=n.y-leader.y,d2=dx*dx+dy*dy;
                    if(d2>=best || dx*fx+dy*fy<.5f*std::sqrt(d2) ||
                       !botnav::clearPath(companions_->hazards,player,player.x,player.y,n.x,n.y))continue;
                    best=d2;target=&n;
                }
                if (target) {
                    unsigned pack=0;
                    for(const auto& m:npcs) if (m.hostile && sameWorld(m,player) &&
                        std::abs(m.z-target->z)<4.f && planarSq(m.x,m.y,target->x,target->y)<=9.f*9.f) {
                        if (m.targetGuid || crowdControlled(m) || ++pack>3) {target=nullptr;break;}
                    }
                    if (target && cliffBetween(player,target->x,target->y))target=nullptr;
                }
                bot.pullDelay=1.f;
            }
        } else {
            if(player.instanceId && tankVictim && member(tankVictim->targetGuid))target=free(tankVictim);
            if (!target) target = free(leaderTarget);
            if (!target && (!player.instanceId || (tankVictim && member(tankVictim->targetGuid)))) target = free(tankVictim);
            if (!target) target = free(current);
            if (!target) target = free(onSelf);
            if (!target) target = free(onHealer);
            if (!target) target = free(onOther);
        }
        if (target) {
            stand();
            bot.corpse = 0;
            if (bot.victim != target->guid) bot.backoffs = 0;
            bot.victim = target->guid;
            if (!(player.rangedAutoSpellId && player.rangedTarget == target->guid)) player.attackTarget = target->guid;
            bot.activity = LocalBotActivity::Fighting;
            bot.targetX = target->x; bot.targetY = target->y; bot.targetZ = target->z;
            if (!command_) return;
            const float distance = std::sqrt(planarSq(target->x, target->y, player.x, player.y));
            if (bot.role == LocalBotRole::Dps && (bot.standOff > 0 || hunterShooter(bot, player)) && distance <= BackOffTrigger &&
                target->targetGuid == player.guid && bot.backoffs < BackOffsPerFight && !player.castingSpellId) {
                ++bot.backoffs;
                if (planBackOff(bot, player, *target, false)) {
                    bot.activity = LocalBotActivity::BackingOff;
                    bot.decisionTimer = BackOffYards / 7.0f + 0.5f;
                    return;
                }
            }
            face(player, target->x, target->y);
            // A druid tank fights in Bear Form (the form's rage and armour; its rotation then takes the bear's abilities).
            if (bot.role == LocalBotRole::Tank && bearUp(bot, player, content)) return;
            if (bot.role == LocalBotRole::Tank && target->targetGuid && target->targetGuid != player.guid && member(target->targetGuid))
                taunt(bot, player, content, *target, distance);
            tendPet(bot, player, content, npcs, target);
            castInFight(bot, player, content, *target, distance);
            if (bot.role == LocalBotRole::Tank) bot.standOff = 0;   // in front of the creature, in melee
            if (player.rangedAutoSpellId && player.rangedTarget == target->guid) player.attackTarget = 0;
            return;
        }
    }

    // Out of the fight.
    if (bot.activity == LocalBotActivity::Fighting || bot.activity == LocalBotActivity::BackingOff) {
        player.attackTarget = 0; stopShooting(player);
        bot.activity = LocalBotActivity::Following;
    }
    if (bot.corpse) {
        const auto* corpse = findNpc(npcs, bot.corpse);
        if (!command_ || !corpse || !corpse->dead || !corpse->lootable || corpse->lootOwner != player.guid || bot.corpseSeconds > 30.0f) {
            bot.corpse = 0;
        } else if (planarSq(corpse->x, corpse->y, player.x, player.y) > LootReach * LootReach) {
            stand();
            bot.activity = LocalBotActivity::Looting;
            bot.targetX = corpse->x; bot.targetY = corpse->y; bot.targetZ = corpse->z;
            return;
        } else {
            std::string why;
            run(player, LocalRealmCommand{LocalAction::Loot, corpse->guid}, why);
            bot.bagsFull = why.rfind("Inventory full", 0) == 0 || localInventoryFreeCells(player, 0) == 0;
            bot.corpse = 0;
        }
    }
    // Between fights it eats and drinks (sits until RestUntilPct) while the leader stays near; a leader walking off
    // gets it up again.
    const uint32_t health = percentOf(player.health, player.maxHealth);
    const bool manaUser = player.resourceType == LocalResourceType::Mana && player.maxMana;
    const uint32_t mana = manaUser ? percentOf(player.mana, player.maxMana) : 100;
    const bool leaderNear = planarSq(leader.x, leader.y, player.x, player.y) <= 20.0f * 20.0f || bot.staying;
    // The leader sitting (eating, drinking, waiting at the keyboard) is the group's rest: the bots sit with it until it stands.
    const bool leaderSits = leader.standState != kLocalStandStateStand && !leader.mountSpellId && leaderNear;
    if (bot.activity == LocalBotActivity::Resting) {
        if ((((health < RestUntilPct || mana < RestUntilPct) && bot.restTimer > 0) || leaderSits) && leaderNear) {
            if (player.standState == kLocalStandStateStand) localSetStandState(player, kLocalStandStateSit, content);
            bot.decisionTimer = 1.0f;
            return;
        }
        bot.restTimer = 0;
    } else if ((health < RestBelowPct || mana < RestBelowPct || leaderSits) && leaderNear) {
        bot.activity = LocalBotActivity::Resting;
        bot.restTimer = 60.0f;
        localSetStandState(player, kLocalStandStateSit, content);
        bot.decisionTimer = 1.0f;
        return;
    }
    stand();
    bot.activity = LocalBotActivity::Following;
    // Its pet between fights (a warlock's demon, a hunter's pet called, revived or tamed) unless the leader rides off.
    if (!leader.mountSpellId && tendPet(bot, player, content, npcs, nullptr)) return;
    // Mounted with the leader when it knows a mount (its own mount spell through the cast path, which checks riding,
    // indoors and combat; a refusal rests that spell), and off again with it (CMSG_CANCEL_MOUNT_AURA, LocalAction::Dismount).
    // A bot without a mount keeps up on foot at the leader's mounted pace (companionStep).
    std::string why;
    if (command_ && leader.mountSpellId && !player.mountSpellId && !bot.staying) {
        for (const uint32_t id : player.knownSpells) {
            const auto* d = content.spell(id);
            if (!d || !d->mountDisplayId || resting(bot.spellRest, id) || cooling(player, id)) continue;
            if (!run(player, LocalRealmCommand{LocalAction::CastSpell, player.guid, id}, why)) restFor(bot.spellRest, id, SpellRestSeconds * 4);
            break;
        }
    } else if (command_ && !leader.mountSpellId && player.mountSpellId) {
        run(player, LocalRealmCommand{LocalAction::Dismount}, why);
    }
}

bool LocalBotDirector::companionStep(LocalBotState& bot, LocalRealmPlayer& player, const LocalRealmPlayer& leader, float seconds,
                                     const LocalWorldContent& content, const std::vector<LocalRealmNpc>& npcs) {
    bot.decisionTimer -= seconds;
    bot.travelRest = std::max(0.0f, bot.travelRest - seconds);
    bot.restTimer = std::max(0.0f, bot.restTimer - seconds);
    bot.petProbe = std::max(0.0f, bot.petProbe - seconds);
    if (bot.corpse) bot.corpseSeconds += seconds;
    if (!bot.spellRest.empty()) {
        for (auto& rest : bot.spellRest) rest.second -= seconds;
        std::erase_if(bot.spellRest, [](const std::pair<uint32_t, float>& rest) { return rest.second <= 0; });
    }
    // Death and flight are the realm's; a companion that came back far away travels to its leader again.
    if (player.dead || player.ghost) { bot.activity = LocalBotActivity::Idle; bot.victim = 0; bot.corpse = 0; return false; }
    if (player.flight.active) return false;
    // Another map or instance, or farther than TravelRange: the realm's travel to the leader (Player::SummonIfPossible
    // in the open world, LFGMgr::TeleportPlayer's group binding into an instance). A held `.bot stay` does not travel.
    const bool elsewhere = leader.mapId != player.mapId || leader.instanceId != player.instanceId;
    if (!bot.staying && (elsewhere || planarSq(leader.x, leader.y, player.x, player.y) > TravelRange * TravelRange) &&
        bot.travelRest <= 0 && !leader.dead && !leader.ghost && !leader.flight.active && companions_ && companions_->travel) {
        std::string why;
        if (companions_->travel(player, &leader, why)) {
            if (player.standState != kLocalStandStateStand) localSetStandState(player, kLocalStandStateStand, content);
            bot.activity = LocalBotActivity::Following; bot.victim = 0; bot.corpse = 0; bot.decisionTimer = 0.5f;
            return true;
        }
        bot.travelRest = TravelRestSeconds;
        return false;
    }
    if (elsewhere) return false;
    bot.pullDelay=std::max(0.f,bot.pullDelay-seconds);
    const auto* zones=companions_ ? &companions_->hazards : nullptr;
    if (zones && !zones->empty() && !botnav::safe(*zones,player,player.x,player.y,bot.evading?.95f:.5f)) {
        if (!bot.evading) {
            bot.evading=true;
            bot.exitValid=false;
            bot.pause=0;
            bot.route.clear();bot.repath=0;
            bot.escapeAngle=float(bot.slot)*2.3999632f;
        }
        if (player.castingSpellId) {
            std::string reason;
            run(player,LocalRealmCommand{LocalAction::CancelCast},reason);
            if (player.castingSpellId) return true;
        }
        if (!bot.exitValid || !botnav::safe(*zones,player,bot.exitX,bot.exitY,.95f) ||
            !botnav::clearPath(*zones,player,player.x,player.y,bot.exitX,bot.exitY)) {
            bot.exitValid=botnav::exitPoint(*zones,player,bot.escapeAngle,bot.exitX,bot.exitY,
                [&](float x,float y){return !cliffBetween(player,x,y);});
            bot.route.clear();bot.repath=0;
        }
        if (bot.exitValid) {
            walk(bot,player,bot.exitX,bot.exitY,player.z,7.f,seconds,.06f);
            if (bot.blocked) {
                bot.exitValid=false;bot.escapeAngle+=1.5707963f;
            }
        }
        bot.decisionTimer=0;
        bot.pause=std::max(0.f,bot.pause-seconds);
        if (bot.pause<=0 && !player.globalCooldownMs && command_) {
            bot.pause=.2f;
            if (bot.role==LocalBotRole::Healer) {
                std::vector<const LocalRealmPlayer*> members;
                for(const auto& g:groups_) if(g.id==bot.group) for(auto id:g.members) {
                    const auto* m=id==player.guid?&player:everyone(id);
                    if(m && !m->dead && !m->ghost && m->health && m->mapId==player.mapId &&
                       m->instanceId==player.instanceId)members.push_back(m);
                }
                healGroup(bot,player,content,members,npcs);
            } else {
                const auto* n=findNpc(npcs,bot.victim?bot.victim:engagedTarget(player));
                if(n && sameWorld(*n,player) && !crowdControlled(*n) && (n->hostile || n->targetGuid)) {
                    const auto range=std::sqrt(planarSq(n->x,n->y,player.x,player.y));
                    const float hold=bot.standOff;
                    face(player,n->x,n->y);
                    castInFight(bot,player,content,*n,range);
                    bot.standOff=hold;
                }
            }
        }
        return true;
    }
    if (bot.evading) {
        bot.evading=bot.exitValid=false;bot.pause=0;
        bot.route.clear();bot.repath=0;bot.decisionTimer=0;
    }
    if (player.castingSpellId) return true;
    if (bot.decisionTimer <= 0.0f) companionDecide(bot, player, leader, content, npcs);
    if (player.castingSpellId) return true;
    // Over the realm's ground (walk): a fight, a step back or a corpse stop short of a drop; following the leader steps down
    // after it (a leader that jumped is followed), and a wall is waited out until the leader is far enough to travel to.
    switch (bot.activity) {
    case LocalBotActivity::Fighting:
        if (walk(bot, player, bot.targetX, bot.targetY, bot.targetZ, 7.0f, seconds, bot.standOff > 0 ? bot.standOff : 3.5f)) return true;
        return bot.role == LocalBotRole::Healer ? false : face(player, bot.targetX, bot.targetY);
    case LocalBotActivity::BackingOff:
        if (walk(bot, player, bot.backX, bot.backY, player.z, 7.0f, seconds, 0.2f)) return true;
        bot.activity = LocalBotActivity::Fighting;
        bot.decisionTimer = std::min(bot.decisionTimer, 0.0f);
        return false;
    case LocalBotActivity::Looting:
        if (walk(bot, player, bot.targetX, bot.targetY, bot.targetZ, 7.0f, seconds, LootReach - 1.5f)) return true;
        if (bot.blocked) bot.corpse = 0;
        bot.decisionTimer = std::min(bot.decisionTimer, 0.0f);
        return false;
    case LocalBotActivity::Following: {
        // Its place behind the leader: alternating sides, the later bots a step farther back, a healer farther still;
        // or the `.bot stay` spot. The leader's pace when it rides, faster when it fell behind.
        float x = bot.stayX, y = bot.stayY, z = bot.stayZ;
        if (!bot.staying || std::isnan(x)) {
            const float side = (bot.slot % 2 ? -1.0f : 1.0f) * (0.5f + 0.35f * float(bot.slot / 2));
            const float row=float(bot.slot/2);
            const float back=followExtra_+(bot.role==LocalBotRole::Healer ? HealerDistance+.65f*row : FollowDistance+1.15f*row);
            if (planarSq(player.x,player.y,leader.x,leader.y) <= (back+.75f)*(back+.75f) &&
                std::fabs(player.z-leader.z)<2.5f && !(leader.moveFlags & kLocalMoveForward) &&
                planarSq(player.x,player.y,leader.x,leader.y)>2.25f) return false;
            const float a = leader.orientation + 3.14159265f + side;
            x = leader.x + std::cos(a) * back; y = leader.y + std::sin(a) * back; z = leader.z;
        }
        float speed = leader.mountSpellId ? MountedSpeed : 7.0f;
        if (planarSq(x, y, player.x, player.y) > CatchUpRange * CatchUpRange) speed *= CatchUpFactor;
        return walk(bot, player, x, y, z, speed, seconds, 0.5f, true);
    }
    default:
        return false;
    }
}

} // namespace wowee::game
