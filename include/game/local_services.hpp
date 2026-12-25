#pragma once

// Local realm services. Merchant offers and prices are generated from the
// same pinned AzerothCore SQL snapshot as the world catalog. They are static,
// bounded tables: SQL is never loaded by the console. No item is inferred from
// an NPC's name, level or general vendor flag. See VENDOR_IMPORT_REPORT.json
// for excluded currency/condition/reputation offers and provenance.

#include "game/local_gameplay.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <utility>
#include <string>
#include <vector>

namespace wowee::game {

// --- Service NPCs ----------------------------------------------------------

/// One row of the transcribed npcflag table. Sorted by entry.
struct LocalServiceNpcRecord {
    uint32_t entry = 0;
    uint32_t npcFlags = 0;
    /// The SkillLine this NPC trains, resolved from its subname, or 0 when the
    /// subname named something this realm does not model (Pet, Portal).
    uint16_t trainerSkill = 0;
    /// The class this NPC trains, 1-11, or 0.
    uint8_t trainerClass = 0;
};

/// The transcribed record for a creature entry, or nullptr.
const LocalServiceNpcRecord* localServiceNpcRecord(uint32_t entry);

/// The npcflag this realm should act on for a definition: the catalog's own
/// value when it has one, otherwise the transcribed fallback. A catalog that
/// carries the field therefore overrides every row of the built-in table,
/// including a row that disagrees with it.
uint32_t localEffectiveNpcFlags(const LocalNpcDefinition& definition);

const std::vector<LocalMailboxSite>& localMailboxSites(const LocalWorldContent& content,const LocalRealmPlayer& player);
const LocalMailboxSite* nearbyLocalMailbox(const LocalWorldContent& content,const LocalRealmPlayer& player,uint64_t guid=0);

// --- Merchants -------------------------------------------------------------

/// Vendor service flags, packed in the existing LAN representation.
enum class LocalVendorCategory : uint8_t {
    General = 0, Food = 1, Ammunition = 2, Reagent = 3, Poison = 4
};

struct LocalVendorOffer {
    uint32_t entry = 0, itemId = 0, maxCount = 0, restockSeconds = 0;
    uint32_t requiredReputationFaction = 0;
    uint8_t requiredReputationRank = 0;
    // npc_vendor.ExtendedCost (an ItemExtendedCost.dbc id, zero for coin only); the
    // item's AllowableClass when it binds on pickup (zero: any class) and its Flags2 bits
    // FACTION_HORDE 1 / FACTION_ALLIANCE 2 / DONT_IGNORE_BUY_PRICE 4 (SendListInventory,
    // VendorItem::IsGoldRequired).
    uint32_t extendedCost = 0, classMask = 0;
    uint8_t flags = 0;
};
inline constexpr uint8_t kLocalVendorOfferHorde = 1, kLocalVendorOfferAlliance = 2, kLocalVendorOfferGoldToo = 4;
struct LocalVendorPrice {
    uint32_t itemId = 0, buyPrice = 0, buyCount = 1, sellPrice = 0;
};

/// Only genuine purchasable rows from this NPC's npc_vendor list. An explicit
/// catalog override remains authoritative; an unknown NPC has an empty shop.
std::vector<uint32_t> localVendorStockForNpc(uint32_t entry,
                                            const std::vector<uint32_t>& catalogStock,
                                            const LocalWorldContent& content);
const LocalVendorOffer* localVendorOffer(uint32_t entry, uint32_t itemId);
// ConditionMgr::GetConditionsForNpcVendorEvent(creature entry, item): the npc_vendor
// condition rows of this offer (empty when it is unconditional).
struct LocalVendorCondition {
    uint32_t entry = 0, itemId = 0, type = 0, elseGroup = 0;
    int32_t negative = 0;
    uint32_t value1 = 0, value2 = 0, value3 = 0;
};
std::vector<LocalGossipCondition> localVendorConditions(uint32_t entry, uint32_t itemId);
const LocalVendorPrice* localVendorPrice(uint32_t itemId);
uint32_t localVendorBuyCount(uint32_t itemId);

/// Service categories only: they identify a merchant, never determine stock.
uint8_t localVendorCategories(uint32_t npcFlags);
// Wide total for authority affordability checks; display APIs retain their
// bounded 32-bit price. A price above the wallet limit must never be discounted.
uint64_t localVendorBuyTotal(const LocalItemDefinition& item, uint32_t count);
/// WotLK faction discount: Friendly/Honored/Revered/Exalted = 5/10/15/20%.
inline constexpr uint16_t localReputationDiscountBasisPoints(uint8_t reputationRank) {
    switch (reputationRank) {
        case 4: return 500;
        case 5: return 1000;
        case 6: return 1500;
        case 7: return 2000;
        default: return 0;
    }
}
uint64_t localVendorDiscountedBuyTotal(const LocalItemDefinition& item, uint32_t count, uint8_t reputationRank);
uint32_t localVendorBuyPrice(const LocalItemDefinition& item, uint32_t count);
uint32_t localVendorSellPrice(const LocalItemDefinition& item, uint32_t count);

/// Shared authoritative limited stock. Only depleted offers need a record;
/// full records expire after restocking. The cap rejects new depletion instead
/// of silently resetting another merchant's stock to make room. Independent of
/// render/streaming lifetime and of walking player bots.
class LocalVendorInventory {
public:
    static constexpr size_t MaxDepletedOffers = 4096;
    uint32_t available(uint64_t npcGuid, const LocalVendorOffer& offer,
                       uint32_t buyCount, double now) const;
    bool consume(uint64_t npcGuid, const LocalVendorOffer& offer, uint32_t count,
                 uint32_t buyCount, double now);
    void clear() { depleted_.clear(); }
    size_t retainedOffers() const { return depleted_.size(); }
    std::vector<LocalVendorStockRecord> snapshot(double now) const;
    // Validates every row before replacing current state, including when the
    // character menu reads a save without loading the world catalog.
    bool restore(const std::vector<LocalVendorStockRecord>& records, double now);
private:
    struct Stock { uint32_t remaining = 0, maximum = 0, bundle = 1, interval = 1; double since = 0; uint32_t entry = 0; };
    static uint32_t restocked(const Stock& stock, double now);
    std::map<std::pair<uint64_t, uint32_t>, Stock> depleted_;
};

// --- Professions -----------------------------------------------------------

/// The fourteen professions of 3.3.5a, with their SkillLine.dbc ids. Used only
/// until the application installs the client's own SkillLine rows, and checked
/// against them when it does.
const std::vector<LocalSkillLine>& localBuiltinProfessions();

const LocalSkillLine* localProfession(const std::vector<LocalSkillLine>& lines, uint32_t skillId);

/// A trainable rank. The caps are the ones the client's own skill window shows;
/// the character levels are the retail requirements for reaching them. The
/// price is not retail - trainer prices live in npc_trainer, which is server
/// data - it is a documented local schedule that rises with the rank.
struct LocalProfessionRank {
    uint16_t cap = 0;
    uint8_t level = 0;
    uint32_t cost = 0;
    const char* name = "";
};

/// The rank ladder, lowest first. Learning a profession grants the first entry.
const std::vector<LocalProfessionRank>& localProfessionRanks();

/// The rank a character with this cap may buy next, or nullptr when the ladder
/// is finished.
const LocalProfessionRank* localNextProfessionRank(uint16_t cap);

/// Retail's two-primary-profession rule. Secondary skills are unlimited.
inline constexpr size_t kLocalMaxPrimaryProfessions = 2;

/// The chance, in thousandths, that crafting `recipe` at `skill` grants a skill
/// point - the orange/yellow/green/grey curve, taken from the recipe's own
/// SkillLineAbility trivial ranks rather than from a table written here.
///
/// 4.978 SkillGainChance's steps: orange below TrivialSkillLineRankLow (100 %), yellow from Low (75 %), green
/// from the midpoint of Low and High (25 %), grey from High (0); Player::UpdateSkillPro rolls it per craft.
uint32_t localCraftSkillChance(const LocalRecipe& recipe, uint16_t skill);
/// What a profession trainer charges to teach a recipe. Like the class
/// trainer's price this is a documented local schedule, not a retail claim:
/// npc_trainer holds the real ones and this console does not have it.
inline constexpr uint32_t kLocalRecipeCostPerSkill = 20;
uint32_t localRecipeCost(const LocalRecipe& recipe);

bool localRecipeAllows(const LocalRecipe& recipe, const LocalRealmPlayer& player);
// Inventory copies available as reagents, excluding equipment and one retained
// copy of an exact required tool. Shared by authority and original TradeSkill UI.
uint32_t localRecipeReagentCount(const LocalRecipe& recipe, const LocalRealmPlayer& player, uint32_t itemId);
bool localRecipeHasTools(const LocalRecipe& recipe, const LocalRealmPlayer& player);

// --- Class trainers --------------------------------------------------------

/// What a class trainer charges for an ability.
///
/// Trainer prices are npc_trainer rows - server data this console does not
/// have - so this is a documented local schedule rather than a retail claim:
/// one silver per level of the ability being taught, which keeps an early
/// ability affordable to the character who has just earned it and a late one
/// worth saving for.
inline constexpr uint32_t kLocalTrainerCostPerLevel = 100;
uint32_t localTrainerSpellCost(const LocalSpellDefinition& spell);

/// The level at which this realm makes an ability available.
///
/// The reference takes this from `trainer_spell.ReqLevel` (ObjectMgr.cpp:9950,
/// :9965) - a world-database column, not a client one - so like the price above
/// this is a documented local stand-in built from the client's own data:
/// max(BaseLevel, SpellLevel), floored at 1 because Spell.dbc leaves both
/// columns at zero for a great many rows and those are available from the start
/// rather than never, and capped at the realm's level ceiling. Since the implementation it is
/// the single definition of "available at" that the trainer list, the trainer
/// price and the trainer window all read, so the gate and the number beside it
/// can no longer disagree.
///
/// the implementation read BaseLevel alone and recorded, correctly at the time, that moving
/// to SpellLevel was "measured identical" over the 990 accepted definitions -
/// every one whose columns differed was BaseLevel 0 against SpellLevel 1, which
/// the floor at 1 absorbs. the implementation's census admits one definition for which that
/// is no longer true: Stance Mastery 12678 is BaseLevel **0** against SpellLevel
/// **20**, and reading BaseLevel alone would offer a level-1 warrior a spell the
/// game teaches at 20. The subtrahend SpellEffectInfo::CalcValue itself uses
/// (SpellInfo.cpp:428) is max(BaseLevel, SpellLevel), which is the level below
/// which the spell has no meaning, so that is what this reads. Measured over the
/// 1,004: exactly one definition's unlock level moves, and it is that one.
inline uint8_t localSpellUnlockLevel(const LocalSpellDefinition& d) {
    return uint8_t(std::clamp<uint32_t>(std::max<uint32_t>(d.baseLevel, d.spellLevel), 1, 80));
}

} // namespace wowee::game
