#pragma once

// Optional walking playerbots and an independent, bounded local auction board.
// Market sellers are records only; turning playerbots off never closes the
// auction service, removes player listings or stops escrow settlement.

#include "game/local_gameplay.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace wowee::game {

/// One listing on the local auction house.
struct LocalAuction {
    uint32_t id = 0;
    uint32_t itemId = 0;
    uint16_t count = 1;
    LocalItemInstanceState instance{};
    /// Copper. buyout is what the item sells for outright; bid is where the
    /// bidding starts. Cap-priced collectibles have the same bid and buyout.
    uint32_t bid = 0;
    uint32_t buyout = 0;
    /// Whose listing this is. A bot's guid, or a player's when they list one.
    uint64_t seller = 0;
    std::string sellerName;
    /// Seconds left before the listing expires and is removed.
    float remainingSeconds = 0;
    /// The highest bid so far and who made it; zero when nobody has bid.
    uint32_t highestBid = 0;
    uint64_t highestBidder = 0;
    /// 4.976 AuctionEntry::deposit: what the seller paid to list it, returned with a sale.
    uint32_t deposit = 0;
    /// 4.1887 AuctionEntry::houseId (AuctionHouseId): the board the listing stands on - 2 Alliance, 6 Horde,
    /// 7 neutral. AuctionHouseMgr keeps one AuctionHouseObject per house; an auctioneer only shows and acts on
    /// the listings of the house its faction template picks (GetAuctionsMap). Every listing is posted with an explicit
    /// house; the default only seeds a value-initialised record.
    uint8_t houseId = 2;
};
/// 4.1887 AuctionHouseId (AuctionHouseMgr.h).
inline constexpr uint8_t kLocalAuctionHouseAlliance = 2, kLocalAuctionHouseHorde = 6, kLocalAuctionHouseNeutral = 7;
inline constexpr bool validLocalAuctionHouse(uint8_t house) {
    return house == kLocalAuctionHouseAlliance || house == kLocalAuctionHouseHorde || house == kLocalAuctionHouseNeutral;
}
/// 4.1887 AuctionHouseMgr::GetAuctionHouseEntryFromFactionTemplate / GetAuctionsMap: the auctioneer's faction
/// template's ourMask (FactionTemplate.dbc factionGroup) picks the house - FACTION_MASK_ALLIANCE (2) the Alliance
/// house, FACTION_MASK_HORDE (4) the Horde house, anything else (and an unknown template) the neutral house.
/// CONFIG_ALLOW_TWO_SIDE_INTERACTION_AUCTION is off by default and not offered here.
inline constexpr uint8_t localAuctionHouseFor(uint32_t factionGroup, bool knownTemplate = true) {
    if (!knownTemplate) return kLocalAuctionHouseNeutral;
    if (factionGroup & 2u) return kLocalAuctionHouseAlliance;
    if (factionGroup & 4u) return kLocalAuctionHouseHorde;
    return kLocalAuctionHouseNeutral;
}
/// 4.976 the faction auction houses' AuctionHouse.dbc rates. 4.1881: AuctionHouse.dbc rows 1-6 (the Alliance and Horde
/// houses) carry depositPercent 5 and cutPercent 5 - the earlier 15 tripled every deposit. 4.1887: the neutral
/// Blackwater house (row 7, faction 369) is its own board with depositPercent 25 and cutPercent 15.
inline constexpr uint32_t kLocalAuctionDepositPercent = 5, kLocalAuctionCutPercent = 5, kLocalAuctionMinimumDeposit = 100;
inline constexpr uint32_t kLocalAuctionNeutralDepositPercent = 25, kLocalAuctionNeutralCutPercent = 15;
inline constexpr uint32_t localAuctionDepositPercent(uint8_t house) {
    return house == kLocalAuctionHouseNeutral ? kLocalAuctionNeutralDepositPercent : kLocalAuctionDepositPercent;
}
inline constexpr uint32_t localAuctionCutPercent(uint8_t house) {
    return house == kLocalAuctionHouseNeutral ? kLocalAuctionNeutralCutPercent : kLocalAuctionCutPercent;
}
/// AuctionHouseMgr::GetAuctionDeposit: (depositPercent x 3 %) x SellPrice x count / 3 x (hours / 12) x 3, at least
/// AH_MINIMUM_DEPOSIT; an item without a sell price pays the minimum.
inline uint32_t localAuctionDeposit(uint32_t sellPrice, uint32_t count, uint32_t durationMinutes,
                                    uint8_t house = kLocalAuctionHouseAlliance) {
    if (!sellPrice) return kLocalAuctionMinimumDeposit;
    const float multiplier = float(localAuctionDepositPercent(house)) * 3.f / 100.f;
    const uint32_t timeHr = durationMinutes / 60u / 12u;
    const auto deposit = uint32_t(((multiplier * float(sellPrice) * float(count) / 3.f) * float(timeHr) * 3.f));
    return deposit < kLocalAuctionMinimumDeposit ? kLocalAuctionMinimumDeposit : deposit;
}
/// AuctionEntry::GetAuctionCut: cutPercent of the winning bid.
inline uint32_t localAuctionCut(uint32_t bid, uint8_t house = kLocalAuctionHouseAlliance) {
    return uint32_t(uint64_t(bid) * localAuctionCutPercent(house) / 100u);
}
/// 4.1881 HandleAuctionRemoveItem: cancelling an auction that has a bid costs the seller the house cut of that bid.
inline uint32_t localAuctionCancelPenalty(const LocalAuction& a) { return a.highestBidder ? localAuctionCut(a.highestBid, a.houseId) : 0u; }
/// AuctionHouseMgr::SendAuctionSuccessfulMail: bid + deposit - cut.
inline uint32_t localAuctionProfit(const LocalAuction& a, uint32_t bid) {
    const uint64_t cut = localAuctionCut(bid, a.houseId);
    return uint32_t(std::min<uint64_t>(uint64_t(bid) + a.deposit - std::min<uint64_t>(uint64_t(bid) + a.deposit, cut), 2000000000u));
}

// Durable escrow deliveries. A full bag or offline owner keeps its delivery
// pending; removing an auction must never destroy its item or its bid money.
struct LocalAuctionDelivery {
    uint64_t recipient = 0;
    uint32_t itemId = 0, money = 0;
    uint16_t count = 0;
    LocalItemInstanceState instance{};
};

/// What a bot is currently doing. Deliberately few states, each one a thing a
/// player recognises at a glance: grinding a camp, sitting to eat, running
/// away, walking to town. Never saved or sent: a LAN guest sees what any
/// player shows - position, facing and stand state - in the usual snapshot.
enum class LocalBotActivity : uint8_t {
    Idle = 0,
    Wandering,
    Fighting,
    Selling,     ///< walking a listing to the auction house
    Hunting,     ///< walking to a creature of its level in the chosen camp
    Resting,     ///< sitting until health and mana are back (the realm regenerates them)
    Fleeing,     ///< outmatched and hurt: running home instead of dying in a ditch
    Visiting,    ///< walking to a vendor, repairer or innkeeper in town (no auctioneer in reach), or a quest giver
    Looting,     ///< walking to the corpse of its kill to take the loot
    BackingOff,  ///< a caster or hunter stepping a few yards away from a creature that reached it
    Gathering,   ///< walking to a herb or ore node near its camp to gather it
    Following,   ///< a party companion keeping its place behind its leader (or holding a `.bot stay` spot)
};

/// The realm's own command path for a bot's character: LocalGameplay::execute, the path a client's command takes
/// (CMSG_LOOT, CMSG_SELL_ITEM, CMSG_REPAIR_ITEM, CMSG_CAST_SPELL, CMSG_QUESTGIVER_ACCEPT_QUEST / _CHOOSE_REWARD). With it
/// a bot loots, trades, casts and quests as a player does; without it (tests, a guest) it only melees.
using LocalBotCommandPath = std::function<bool(LocalRealmPlayer&, const LocalRealmCommand&, std::string&)>;
/// Does a creature entry's loot (creature_loot_template and the references it reaches) hold an item? The realm passes
/// the generated loot index; without it the catalog's own LocalNpcDefinition loot is all a bot knows.
using LocalBotDropCheck = bool (*)(uint32_t entry, uint32_t itemId);
/// A party companion's part in its group, chosen by class (LocalBotDirector::defaultRole) or the `.bot role` order:
/// damage (assist the leader's target), tank (hold the creatures on itself, taunting one off a groupmate) or healer
/// (keep the group alive from range, never pull).
enum class LocalBotRole : uint8_t { Dps = 0, Tank, Healer };
/// The `.bot` orders a leader gives its companions: follow it, hold where they stand, or attack its target now.
enum class LocalBotOrder : uint8_t { Follow = 0, Stay, Attack };
/// A party a bot is in, as the realm's LocalPartyDirector holds it (leader first), an invitation sent to a bot, and a
/// loot roll (Group::GroupLoot) a bot is in and has not answered yet. The realm refreshes them before each tick.
struct LocalBotGroup { uint32_t id = 0; std::vector<uint64_t> members; };
struct LocalBotInvite { uint64_t bot = 0, from = 0; uint32_t id = 0; };
struct LocalBotRoll { uint64_t bot = 0; uint32_t id = 0, itemId = 0; };
/// The realm's travel for a party companion: to its leader (into the leader's instance through the group's binding,
/// across the open world as an accepted summon), or - with no leader - out of the instance it was left in.
using LocalBotTravelPath = std::function<bool(LocalRealmPlayer& bot, const LocalRealmPlayer* leader, std::string& why)>;
/// What a companion needs beyond its own roster, borrowed for one tick: every active character (the humans it groups
/// with and the other bots) and the travel path.
struct LocalBotCompanionPath {
    const std::vector<LocalRealmPlayer*>* everyone = nullptr;
    LocalBotTravelPath travel;
    std::vector<LocalDangerZone> hazards;
    bool assistPulls=false;
};
/// A bot's controlled pet as the realm's LocalGameplay::pets() holds it (the realm refreshes them before each tick): its
/// owner, its victim, whether it lies dead (a hunter pet's corpse waits for Revive Pet) and its health.
struct LocalBotPet { uint64_t owner = 0, guid = 0, target = 0; bool dead = false, hunter = false; uint32_t health = 0, maxHealth = 0; };
/// Can a hunter tame this creature entry (a tameable family, not exotic)? The realm passes the generated tameable index;
/// without it a bot tames nothing.
using LocalBotTameCheck = bool (*)(uint32_t entry);

/// A bot's own state, beside the LocalRealmPlayer that represents it.
struct LocalBotState {
    uint64_t guid = 0;
    LocalBotActivity activity = LocalBotActivity::Idle;
    /// Where it started, and how far it is allowed to stray. A bot that walks
    /// out of its level range would be a bot dying in a ditch.
    float homeX = 0, homeY = 0, homeZ = 0;
    float roamRadius = 45.0f;
    /// Where it is heading right now.
    float targetX = 0, targetY = 0, targetZ = 0;
    float decisionTimer = 0;
    /// Seconds until this bot next considers listing something.
    float auctionTimer = 0;
    /// 4.1899 a listing on its way to the auction house (LocalBotActivity::Selling): the auctioneer it walks to and
    /// how long it has been walking.
    bool selling = false;
    float sellX = 0, sellY = 0, sellZ = 0, sellSeconds = 0;
    /// Deterministic per-bot stream, so a host replays the same wandering after
    /// a reload rather than resimulating a different world.
    uint32_t randomState = 0;
    /// Goal-directed play (tick with the live creature roster). Never saved:
    /// populate() rebuilds a bot from the realm seed, and its goals follow
    /// from the roster again. goal* is the centre of the creature camp it
    /// grinds, prey the creature it hunts, town* where it goes when no
    /// auctioneer is in reach (home until a service NPC is seen), townTimer the
    /// seconds until the next town visit, restTimer how long it may still sit
    /// or stay in town.
    float goalX = 0, goalY = 0, goalZ = 0;
    bool hasGoal = false;
    uint64_t prey = 0;
    float townX = 0, townY = 0, townZ = 0;
    float townTimer = 0, restTimer = 0;
    uint16_t kills = 0;
    /// With the realm's command path (never saved either): the creature it is
    /// fighting (victim), the corpse it walks to loot and for how long, the
    /// service NPC of its town trip (townNpc), whether its bags filled up, the
    /// spells the cast path refused and the seconds until each is tried again,
    /// its distance in a fight (0 melee, else a caster's stand-off), and its
    /// kill quest: the quest giver or ender it walks to (questNpc; questTurnIn
    /// on the way to hand it in), the quest the giver offers there, the quests
    /// refused at acceptance and the seconds until the next look for a giver.
    uint64_t victim = 0, corpse = 0, townNpc = 0, questNpc = 0;
    float corpseSeconds = 0, standOff = 0, questScan = 0, errandSeconds = 0;
    bool bagsFull = false, questTurnIn = false;
    uint32_t questOffer = 0;
    /// The kill quest it works (accepted from a giver by its own errand) and its index in LocalWorldContent::quests.
    uint32_t quest = 0, questSlot = 0;
    std::vector<std::pair<uint32_t, float>> spellRest;
    std::vector<uint32_t> refusedQuests;
    /// Third pass, never saved either: the times it stepped back from a creature in this fight and where to
    /// (back*), the seconds until it asks its pet again (0 after a pet answered), the victim its pet was sent at,
    /// its band (up to two bots of its level nearby it hunts, assists and rests with - mates - led by the one first in
    /// roster order, bandLeader, which is its own guid when it leads), the gathering node it walks to and the seconds until
    /// the next look for one, nodes the realm refused it a while, and the items it gathered or skinned (listed first at the
    /// auction house).
    uint8_t backoffs = 0;
    float backX = 0, backY = 0, petProbe = 0, gatherScan = 0, gatherSeconds = 0, nodeX = 0, nodeY = 0, nodeZ = 0;
    uint64_t petVictim = 0, bandLeader = 0;
    std::array<uint64_t, 2> mates{};
    uint32_t node = 0;
    std::vector<std::pair<uint32_t, float>> nodeRest;
    std::vector<uint32_t> gathered;
    /// Fourth pass, never saved either: the debuff it keeps on its victim (debuffSpell, the aura's own spell id, on
    /// debuffTarget), where its walking last asked the ground (ground*; groundKnown while the realm's height knew it), the
    /// creatures a cliff kept it from and for how long, and a step the ground refused this frame.
    uint64_t debuffTarget = 0;
    uint32_t debuffSpell = 0;
    float groundX = 0, groundY = 0, groundZ = 0;
    bool groundKnown = false, blocked = false;
    std::vector<LocalPathPoint> route;
    size_t waypoint=0;
    bool evading=false,exitValid=false;
    float exitX=0,exitY=0,escapeAngle=0,pullDelay=0;
    float routeX=0, routeY=0, routeZ=0, repath=0, blockedFor=0, pause=0;
    uint32_t routeMap=0;
    bool noRoute=false;
    std::vector<std::pair<uint64_t, float>> unreachable;
    /// As a party companion (never saved either - neither is the group): the group it is in and the human it follows
    /// (the party's leader, else its first human member; 0 plays on its own), its role, a `.bot stay` spot, the creature
    /// a `.bot attack` named, its place in the formation behind the leader, the seconds until a refused travel is tried
    /// again, and whether `.bot add` made it (removed again with `.bot remove` instead of returning to its own goals).
    uint32_t group = 0;
    uint64_t leader = 0, assist = 0;
    LocalBotRole role = LocalBotRole::Dps;
    bool roleSet = false, staying = false, companion = false;
    float stayX = 0, stayY = 0, stayZ = 0, travelRest = 0;
    uint8_t slot = 0;
};

/// 4.1899 an auctioneer a walking bot can sell at: where it stands and its house (AuctionHouseMgr's, by faction).
struct LocalBotAuctioneer { uint32_t mapId = 0; float x = 0, y = 0, z = 0; uint8_t houseId = 0; };
/// A bot only walks to an auctioneer of its own faction's house within this distance of it; it lists once within
/// INTERACTION_DISTANCE and gives up after two minutes on the way.
inline constexpr float kLocalBotSellRange = 200.0f, kLocalBotSellReach = 5.0f, kLocalBotSellGiveUpSeconds = 120.0f;

/// Overflow-safe local market prices in copper. Each new simulated seller
/// draws its own 4..10 multiplier, then applies rarity and a small price spread.
class LocalAuctionPricing {
public:
    static constexpr uint32_t MoneyCap = 1000000000u;
    static constexpr uint32_t MinMultiplier = 4;
    static constexpr uint32_t MaxMultiplier = 10;
    /// The existing suggested quote for the player's posting form. Simulated
    /// sellers always supply an independently drawn multiplier instead.
    static constexpr uint32_t ReferenceMultiplier = 10;
    static uint32_t buyoutFor(const LocalItemDefinition& item, uint16_t count,
                             float variation, uint32_t multiplier = ReferenceMultiplier);
    static uint32_t bidFor(uint32_t buyout);
    static uint32_t rarityPremiumBasisPoints(uint16_t knownDropChanceBp);
};

/// Player simulation remains optional; the auction service always advances.
class LocalBotDirector {
public:
    /// How many bots a realm runs. Bounded like every other list in the local
    /// simulation - these are simulated players, and each one costs what a
    /// player costs.
    static constexpr size_t MaxBots = 16;
    /// `.bot add` companions beside the roster: a party of five holds four of them, a raid a few more.
    static constexpr size_t MaxCompanions = 9;
    static constexpr size_t MaxAuctions = 256;
    static constexpr size_t MaxMarketAuctions = 224; // 32 places reserved for players
    static constexpr size_t MaxDeliveries = 1024;
    static bool isMarketSeller(uint64_t guid);
    /// How long a listing stands before it expires, in seconds. Short compared
    /// to retail's twelve hours: a standalone session is not twelve hours long,
    /// and a board that never turns over is a board nobody watches.
    static constexpr float AuctionDurationSeconds = 1800.0f;

    LocalBotDirector() = default;

    /// Turn bots on or off. Off is the default and removes every bot; this is
    /// the checkbox the host screen offers before a realm starts.
    void setEnabled(bool enabled) { enabled_ = enabled; }
    [[nodiscard]] bool enabled() const { return enabled_; }

    /// How many bots to run when enabled.
    void setBotCount(size_t count);
    [[nodiscard]] size_t botCount() const { return botCount_; }

    /// Extra yards a following companion keeps behind its leader, on top of
    /// FollowDistance/HealerDistance (Settings: Begleiter-Abstand). 0 = default.
    void setFollowExtra(float yards) { followExtra_ = yards < 0.0f ? 0.0f : (yards > 10.0f ? 10.0f : yards); }
    [[nodiscard]] float followExtra() const { return followExtra_; }

    /// Deterministic seed. A realm replays the same bots from the same seed,
    /// so a reload does not produce a different set of characters.
    void setSeed(uint32_t seed) { seed_ = seed ? seed : 1u; marketRandom_ = seed_ ^ 0x74db9103u; }

    /// Create the bot roster around a starting point. Existing bots are kept:
    /// this is called whenever the realm starts, including after a reload.
    void populate(const LocalWorldContent& content, const LocalRealmPlayer& reference,
                  std::vector<LocalRealmPlayer>& players);

    /// Remove every bot from the roster. Called when bots are switched off.
    void clear(std::vector<LocalRealmPlayer>& players);

    /// 4.1899 the auctioneers in the world, which the realm refreshes before each step.
    void setAuctioneers(std::vector<LocalBotAuctioneer> auctioneers) { auctioneers_ = std::move(auctioneers); }

    /// One simulation step. `players` is the full roster including the bots.
    /// Returns true when something changed that is worth replicating.
    /// Without `npcs` a bot roams its home radius; with the realm's live
    /// creature roster it plays with a goal: grind a camp of creatures of its
    /// level, rest when low, flee when outmatched, visit town now and then.
    /// With `command` (the realm's command path) it also loots its kills, sells
    /// gray items and repairs in town, casts its class spells in a fight and
    /// takes, works and hands in kill quests of its level.
    /// With `objects` (the realm's game object states) a bot with Herbalism or Mining gathers the nodes near its camp.
    bool tick(float seconds, const LocalWorldContent& content,
              std::vector<LocalRealmPlayer>& players,
              const std::vector<LocalRealmNpc>* npcs = nullptr,
              const LocalBotCommandPath* command = nullptr,
              const std::vector<LocalGameObjectState>* objects = nullptr,
              const LocalBotCompanionPath* companions = nullptr);
    /// --- Party companions -------------------------------------------------------------------------------------
    /// The realm's parties with a bot in them, the invitations sent to bots and the loot rolls bots still owe, as they
    /// stand before this tick. A bot answers an invitation through the command path (PartyAccept within InviteLevels of
    /// the inviter, else PartyDecline), votes through it (LootRollVote: Pass on gear a human of its group can use,
    /// Greed on the rest - never Need), and follows the human of its group (LocalBotState::leader).
    void setGroups(std::vector<LocalBotGroup> groups) { groups_ = std::move(groups); }
    void setInvitations(std::vector<LocalBotInvite> invites) { invites_ = std::move(invites); }
    void setRolls(std::vector<LocalBotRoll> rolls) { rolls_ = std::move(rolls); }
    /// `.bot add`: a bot of this class (race of the reference's faction that may be it) at the reference's level, a few
    /// yards beside it - the populate() roster's own creation. Returns its guid, 0 when MaxBots are out or the class is
    /// none. It plays like any bot until it is grouped.
    /// `fixed` keeps `role` whatever the group holds; otherwise the group's composition picks it when it joins.
    uint64_t addCompanion(const LocalRealmPlayer& reference, std::vector<LocalRealmPlayer>& players, uint8_t classId,
                          LocalBotRole role, bool fixed = true);
    /// `.bot remove` of a bot `.bot add` made: gone from the roster (the realm's party prune drops it from its group).
    bool dismiss(uint64_t guid, std::vector<LocalRealmPlayer>& players);
    /// `.bot follow / stay / attack` to every companion following `leader`; `target` the creature to attack. Returns how
    /// many bots took the order.
    size_t order(uint64_t leader, LocalBotOrder order, uint64_t target = 0);
    /// `.bot role`: the bot's role from now on.
    bool setRole(uint64_t guid, LocalBotRole role);
    [[nodiscard]] const LocalBotState* state(uint64_t guid) const;
    /// Roster bots populate() made (companions not counted).
    [[nodiscard]] size_t rosterSize() const;
    /// A class's role without talents: warriors and paladins tank, priests, shamans and druids heal, everyone else deals
    /// damage. `.bot role` changes it (a druid tank takes Bear Form).
    static LocalBotRole defaultRole(uint8_t classId);
    /// The role a bot of this class takes in this group without being told: the first of its class's roles the group's
    /// bots do not fill yet - a tank (warrior, paladin, death knight; a druid that knows Bear Form once the healer is
    /// there), a healer (priest, shaman, druid, paladin) - else damage. So a group invited without any `.bot role` ends up
    /// with a tank, a healer and damage when the classes allow.
    LocalBotRole groupRole(uint8_t classId, const LocalBotGroup& group, uint64_t self, bool bearForm = false) const;
    static const char* roleName(LocalBotRole role);
    /// A loot roll's vote (ROLL_PASS 0, ROLL_GREED 2): a weapon or armour a human of the group may wear is passed.
    static uint8_t lootVote(uint32_t itemId, const std::vector<uint8_t>& humanClasses);
    /// Companion tuning: a bot answers an invitation within InviteLevels of the inviter; it travels to its leader when
    /// it is on another map or instance or farther than TravelRange (a refused travel waits TravelRestSeconds); it keeps
    /// FollowDistance behind the leader (a healer HealerDistance), runs at the leader's pace when it is mounted
    /// (MountedSpeed) and catches up (CatchUpFactor) beyond CatchUpRange; it fights what attacks the group within
    /// GuardRange of the leader; a healer heals a member below HealBelowGroupPct within HealRange and keeps
    /// HealerStandOff from the fight.
    static constexpr int InviteLevels = 10;
    static constexpr float TravelRange = 100.0f, TravelRestSeconds = 5.0f, FollowDistance = 3.0f, HealerDistance = 6.0f;
    static constexpr float MountedSpeed = 14.0f, CatchUpRange = 25.0f, CatchUpFactor = 1.5f, GuardRange = 40.0f;
    static constexpr float HealRange = 40.0f, HealerStandOff = 20.0f;
    static constexpr uint32_t HealBelowGroupPct = 75, DispelAbovePct = 50;
    /// The loot index collect quests are matched against (see LocalBotDropCheck).
    void setDropCheck(LocalBotDropCheck check) { dropCheck_ = check; }
    /// --- Pets and the ground -------------------------------------------------------------------------------------
    /// The bots' controlled pets as they stand before this tick. With them a hunter calls its pet (Call Pet), revives a
    /// dead one (Revive Pet), mends a hurt one (Mend Pet) and - with no pet to call - tames a fitting beast near it (Tame
    /// Beast, with the tameable check below); a warlock summons its demon (its best known SUMMON_PET spell) whenever it
    /// has none out of combat; the pet is sent at each new victim. Without the view (never set) a bot only sends a pet
    /// it may have, as before.
    void setPets(std::vector<LocalBotPet> pets) { pets_ = std::move(pets); petsKnown_ = true; }
    void setTameCheck(LocalBotTameCheck check) { tameCheck_ = check; }
    /// The realm's ground height (LocalGameplay::groundSampler, Map::GetHeight from the host's loaded terrain), borrowed
    /// for the next tick: a bot's walking follows it and stops short of a drop or a wall; a step back that would cross
    /// one is not taken. Unset, or unknown at a spot, the height runs as before (toward the destination's own height).
    void setGround(const LocalGroundSampler* ground) { ground_ = ground; }
    void setNavigation(const LocalPathSampler* path) { path_ = path; }

    /// Goal tuning. Levels are relative to the bot: it never hunts a creature
    /// more than LevelAbove over its own level (it still defends itself).
    static constexpr int LevelBelow = 3, LevelAbove = 1;
    static constexpr float HuntRadius = 150.0f;    ///< from home: the bot's zone
    static constexpr float ClusterRadius = 30.0f;  ///< creatures this close form one camp
    static constexpr float EngageRange = 30.0f;    ///< attack the prey from here
    static constexpr float TownRadius = 250.0f;    ///< service NPCs this close to home are its town
    static constexpr uint32_t RestBelowPct = 45, RestUntilPct = 90, FleeBelowPct = 30;
    /// With the command path: a self-heal below HealBelowPct health, town early
    /// below RepairBelowPct worn durability or with full bags, a caster's
    /// stand-off, loot within INTERACTION_DISTANCE, a refused spell's rest.
    static constexpr uint32_t HealBelowPct = 40, RepairBelowPct = 30;
    static constexpr float CasterRange = 25.0f, LootReach = 4.0f, SpellRestSeconds = 8.0f;
    static constexpr float QuestScanSeconds = 90.0f, ErrandGiveUpSeconds = 120.0f;
    /// Third pass. A damage-over-time spell goes on a victim above DotAbovePct health that does not carry it from this
    /// bot, again when less than DotRefreshMs of it is left. A hunter with Auto Shot and a ranged weapon holds HunterRange
    /// and shoots from HunterDeadZone (Auto Shot's SPELL_RANGE_RANGED minimum, 5 yd plus melee reach) to HunterMaxRange;
    /// inside the dead zone it melees. A ranged fighter steps BackOffYards away from a creature within BackOffTrigger
    /// at most BackOffsPerFight times a fight. Nodes within GatherRadius of it are gathered (scanned every
    /// GatherScanSeconds); a bot of its level (BuddyLevels) whose home lies within BuddyRadius is its buddy, assisted
    /// within AssistRange. A pet that is not there is asked about again after PetProbeSeconds.
    static constexpr uint32_t DotAbovePct = 50, DotRefreshMs = 3000, BackOffsPerFight = 2, BuddyLevels = 2;
    static constexpr float HunterRange = 30.0f, HunterDeadZone = 8.0f, HunterMaxRange = 35.0f;
    static constexpr float BackOffTrigger = 5.0f, BackOffYards = 8.0f, GatherRadius = 30.0f, GatherScanSeconds = 10.0f;
    static constexpr float BuddyRadius = 60.0f, AssistRange = 40.0f, PetProbeSeconds = 60.0f;
    /// Fourth pass. A band holds up to BandSize bots. A non-damage debuff (a curse, a shout, Sunder Armor, Faerie Fire,
    /// Hunter's Mark) goes once on a victim above DebuffAbovePct health with at least half the bot's maximum health,
    /// again when less than DotRefreshMs of it is left. A hunter mends its pet below MendPetBelowPct; a summon or tame
    /// the realm refused waits PetRestSeconds; a beast within TameRange may be tamed. Walking samples the ground every
    /// GroundSampleYards and refuses a step that drops more than CliffDropPerYard per yard (plus a yard) or climbs more
    /// than MaxClimb; an unreachable creature is left UnreachableSeconds.
    static constexpr size_t BandSize = 3;
    static constexpr uint32_t DebuffAbovePct = 60, MendPetBelowPct = 50;
    static constexpr float PetRestSeconds = 60.0f, TameRange = 30.0f, GroundSampleYards = 1.0f, CliffDropPerYard = 1.5f;
    static constexpr float MaxClimb = 2.5f, UnreachableSeconds = 30.0f;

    [[nodiscard]] const std::vector<LocalBotState>& bots() const { return bots_; }
    [[nodiscard]] const std::vector<LocalAuction>& auctions() const { return auctions_; }

    /// Is this guid one of ours? The realm uses it to keep a bot out of the
    /// character list and off the LAN player-slot count.
    [[nodiscard]] bool isBot(uint64_t guid) const;

    /// Buy a listing outright. Moves the item to the buyer, the gold to the
    /// seller, and removes the listing. Returns false with a reason when the
    /// buyer cannot afford it, has no room, or the listing is gone.
    /// 4.1887 `house` is the auctioneer's AuctionHouseId; a listing of another house is not found there
    /// (AuctionHouseMgr::GetAuctionsMap). 0 skips the check (tests and the virtual buyer only).
    bool buyout(uint32_t auctionId, LocalRealmPlayer& buyer,
                const LocalWorldContent& content, std::string& result, uint8_t house = 0);

    /// Place a bid; the prior bidder's money is kept in durable refund escrow.
    bool placeBid(uint32_t auctionId, LocalRealmPlayer& bidder, uint32_t amount,
                  std::string& result, uint8_t house = 0);

    /// List one stack from a player's own bags.
    bool listItem(LocalRealmPlayer& seller, uint32_t itemId, uint16_t count,
                  const LocalWorldContent& content, std::string& result,
                  uint8_t house = kLocalAuctionHouseAlliance);

    /// Restore listings from a save. Rejects a malformed set wholesale rather
    /// than importing half of it.
    bool restoreAuctions(const std::vector<LocalAuction>& auctions, std::string& error);
    uint32_t nextAuctionId() const { return nextAuctionId_; }
    bool restoreAuctionSequence(uint32_t next, std::string& error);
    bool listItemPriced(LocalRealmPlayer& seller, uint32_t itemId, uint16_t count,
                        uint32_t bid, uint32_t buyout, uint32_t durationMinutes,
                        const LocalWorldContent& content, std::string& result,
                        uint8_t house = kLocalAuctionHouseAlliance);
    bool listStacksPriced(LocalRealmPlayer& seller, uint32_t itemId, uint16_t count,
                         uint16_t stacks, uint32_t bid, uint32_t buyout, uint32_t durationMinutes,
                         const LocalWorldContent& content, std::string& result,
                         uint8_t house = kLocalAuctionHouseAlliance);
    bool cancelAuction(uint32_t id, LocalRealmPlayer& seller, std::string& result, uint8_t house = 0);
    const std::vector<LocalAuctionDelivery>& deliveries() const { return deliveries_; }
    bool restoreDeliveries(const std::vector<LocalAuctionDelivery>& deliveries);
    bool deliver(LocalRealmPlayer& player, const LocalWorldContent& content);

private:
    /// Advance one bot's own random stream. A tiny xorshift rather than a
    /// std::mt19937 per bot: this needs to be reproducible and cheap, not
    /// statistically excellent.
    static uint32_t nextRandom(uint32_t& state);
    static float randomUnit(uint32_t& state);
    static uint32_t randomPriceMultiplier(uint32_t& state);

    void listFromBot(LocalBotState& bot, LocalRealmPlayer& player,
                     const LocalWorldContent& content);
    /// 4.1899 start the walk to the nearest auctioneer of the bot's own house in reach.
    bool startSelling(LocalBotState& bot, const LocalRealmPlayer& player);
    /// 4.1899 one step of that walk: 0 on the way, 1 listed on arrival, 2 gave up.
    int sellStep(LocalBotState& bot, LocalRealmPlayer& player, float seconds,
                 const LocalWorldContent& content, bool run, bool& changed);
    /// The goal-directed step: decisions on decisionTimer, movement per frame.
    bool steer(LocalBotState& bot, LocalRealmPlayer& player, float seconds,
               const LocalWorldContent& content, const std::vector<LocalRealmNpc>& npcs);
    void decide(LocalBotState& bot, LocalRealmPlayer& player,
                const LocalWorldContent& content, const std::vector<LocalRealmNpc>& npcs);
    bool pickPrey(LocalBotState& bot, const LocalRealmPlayer& player,
                  const std::vector<LocalRealmNpc>& npcs, const LocalWorldContent& content);
    /// The command-path steps: a spell at the victim or itself, the gray items and repair at a town NPC, a kill quest's
    /// giver and ender.
    bool castInFight(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
                     const LocalRealmNpc& victim, float distance);
    /// Does a creature of this entry drop the item (the catalog's loot, then the realm's loot index)?
    bool drops(const LocalWorldContent& content, uint32_t entry, uint32_t itemId) const;
    /// Form bands of up to BandSize bots of a level near each other (homes close), in roster order.
    void pairBuddies(const std::vector<LocalRealmPlayer>& players);
    /// Its mates (both sides agree) and its band's leader (nullptr when it leads or has no band).
    std::vector<LocalBotState*> matesOf(const LocalBotState& bot);
    const LocalBotState* leaderOf(const LocalBotState& bot) const;
    void nudgeBuddy(const LocalBotState& bot);
    /// Movement over the realm's ground (see setGround): runToward, then the height under the new spot; a refused step
    /// leaves it where it stood and sets LocalBotState::blocked. `drops` lets it step down any height (following a leader).
    bool walk(LocalBotState& bot, LocalRealmPlayer& p, float x, float y, float z, float speed, float seconds, float stopAt,
              bool drops = false);
    /// Would a straight line from the bot to (x, y) cross a drop or a wall? (The ground sampled every two yards.)
    bool cliffBetween(const LocalRealmPlayer& p, float x, float y) const;
    /// The step back from a creature that reached it: straight away, else 45 degrees to either side, kept within its zone
    /// when `zone`; false when the ground refuses all three.
    bool planBackOff(LocalBotState& bot, const LocalRealmPlayer& player, const LocalRealmNpc& victim, bool zone);
    /// Its pet: summoned, called, tamed, revived or mended out of a fight; sent at the victim in one. True when it cast.
    bool tendPet(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
                 const std::vector<LocalRealmNpc>& npcs, const LocalRealmNpc* victim);
    /// A druid tank's Bear Form (or Dire Bear Form) through the cast path when it is not in it.
    bool bearUp(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content);
    /// A herb or ore node near it that its skill gathers: start the walk (true), or nothing in reach.
    bool findNode(LocalBotState& bot, const LocalRealmPlayer& player, const LocalWorldContent& content);
    void trade(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
               const std::vector<LocalRealmNpc>& npcs);
    bool questErrand(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
                     const std::vector<LocalRealmNpc>& npcs);
    bool run(LocalRealmPlayer& player, const LocalRealmCommand& command, std::string& result) const {
        return command_ && (*command_)(player, command, result);
    }

    bool refreshMarket(const LocalWorldContent& content);
    /// Companions: invitations and rolls answered, the group and leader each bot follows, its step with the group.
    bool answerInvitations(std::vector<LocalRealmPlayer>& players);
    void answerRolls(std::vector<LocalRealmPlayer>& players);
    void followGroups(std::vector<LocalRealmPlayer>& players);
    const LocalRealmPlayer* everyone(uint64_t guid) const;
    bool companionStep(LocalBotState& bot, LocalRealmPlayer& player, const LocalRealmPlayer& leader, float seconds,
                       const LocalWorldContent& content, const std::vector<LocalRealmNpc>& npcs);
    void companionDecide(LocalBotState& bot, LocalRealmPlayer& player, const LocalRealmPlayer& leader,
                         const LocalWorldContent& content, const std::vector<LocalRealmNpc>& npcs);
    bool healGroup(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content,
                   const std::vector<const LocalRealmPlayer*>& members, const std::vector<LocalRealmNpc>& npcs);
    bool taunt(LocalBotState& bot, LocalRealmPlayer& player, const LocalWorldContent& content, const LocalRealmNpc& victim, float distance);
    void leaveGroup(LocalBotState& bot, LocalRealmPlayer& player);
    std::vector<LocalBotGroup> groups_;
    std::vector<LocalBotInvite> invites_;
    std::vector<LocalBotRoll> rolls_;
    const LocalBotCompanionPath* companions_ = nullptr; // set for the duration of one tick only
    uint32_t companionSerial_ = 0;
    uint32_t marketRandom_ = 0x74db9103u;
    float marketTimer_ = 0;
    bool enabled_ = false;
    size_t botCount_ = 10;
    float followExtra_ = 0.0f;
    uint32_t seed_ = 1;
    uint32_t nextAuctionId_ = 1;
    std::vector<LocalBotState> bots_;
    const LocalBotCommandPath* command_ = nullptr; // set for the duration of one tick only
    const std::vector<LocalGameObjectState>* objects_ = nullptr; // likewise
    const std::vector<LocalRealmPlayer>* players_ = nullptr; // likewise
    LocalBotDropCheck dropCheck_ = nullptr;
    LocalBotTameCheck tameCheck_ = nullptr;
    std::vector<LocalBotPet> pets_;
    bool petsKnown_ = false;
    const LocalPathSampler* path_ = nullptr;
    unsigned pathsLeft_=0;
    const LocalGroundSampler* ground_ = nullptr; // set for the duration of one tick only
    float buddyScan_ = 0;
    std::vector<LocalBotAuctioneer> auctioneers_; // 4.1899
    std::vector<LocalAuction> auctions_;
    std::vector<LocalAuctionDelivery> deliveries_;
};

// kLocalBotGuidPrefix (the guid prefix every bot carries) lives in local_party.hpp: a group may hold a bot.

} // namespace wowee::game
