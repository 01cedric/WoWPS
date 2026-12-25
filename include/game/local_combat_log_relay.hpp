#pragma once
#include "game/local_combat_events.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace wowee::game {
// P20 LAN268 the combat log of the fights around a console (the CombatLogs message; the host reads its authority's
// LocalCombatHistory). AzerothCore 4e80596 sends every log packet to the clients in range of the unit it concerns
// (SendMessageToSet / SendMessageToSetInRange): Unit::SendAttackStateUpdate (SMSG_ATTACKERSTATEUPDATE),
// Unit::SendSpellNonMeleeDamageLog (SMSG_SPELLNONMELEEDAMAGELOG), Unit::SendSpellMiss (SMSG_SPELLLOGMISS),
// Unit::SendPeriodicAuraLog (SMSG_PERIODICAURALOG), Unit::SendHealSpellLog (SMSG_SPELLHEALLOG),
// Unit::SendEnergizeSpellLog (SMSG_SPELLENERGIZELOG) and Unit::DealDamageShieldDamage's SMSG_SPELLDAMAGESHIELD. A row is
// one such packet of the reference: the authority's event, the striking unit (the reflector of a reflected spell) and the
// struck one, the spell, the effective amount (the resource gained for an energize), what was absorbed, resisted and
// blocked, the outcome and, for an energize, the power. What a character's melee views (LocalRealmPlayer::meleeViews)
// already carry to it - the hits it deals or takes - is not relayed to it again.
inline constexpr uint8_t kLocalCombatLogOffHand = 1, kLocalCombatLogKilled = 2;
struct LocalCombatLogRow {
    uint64_t sequence = 0, source = 0, target = 0;
    uint32_t spell = 0, amount = 0, absorbed = 0, resisted = 0, blocked = 0;
    LocalCombatEventKind kind = LocalCombatEventKind::PlayerMelee;
    LocalMeleeOutcome outcome = LocalMeleeOutcome::Hit;
    uint8_t flags = 0, powerType = 0;
    bool operator==(const LocalCombatLogRow&) const = default;
};
// The kinds that are a log packet of the reference (an aura application, a cast, a kill or a combo point is not).
inline bool localCombatLogKind(LocalCombatEventKind k) {
    using K = LocalCombatEventKind;
    return k == K::PlayerMelee || k == K::NpcMelee || k == K::PetMelee || k == K::PlayerRanged || k == K::SpellDamage ||
           k == K::PeriodicDamage || k == K::DirectHeal || k == K::PeriodicHeal || k == K::ProcDamage || k == K::ProcHeal ||
           k == K::ProcMana || k == K::ProcPower;
}
// The kinds the owner's melee views always carry when they involve it (LocalGameplay's meleeViews rule); a proc's damage
// rides them only for a proc that can crit, which needs the content to tell.
inline bool localMeleeViewKind(LocalCombatEventKind k) {
    using K = LocalCombatEventKind;
    return k == K::PlayerMelee || k == K::NpcMelee || k == K::PlayerRanged || k == K::PetMelee || k == K::SpellDamage ||
           k == K::PeriodicDamage || k == K::DirectHeal;
}
inline bool localEnergizeKind(LocalCombatEventKind k) { return k == LocalCombatEventKind::ProcMana || k == LocalCombatEventKind::ProcPower; }
// P20 LAN272 a creature's cast (its SpellCast phase: Spell::cast's SendSpellGo, SMSG_SPELL_GO to the set) rides the same rows:
// the creature as the source, the unit it named (itself without one) as the target, the spell; no amounts. A character's
// casts are its PlayerCasts record, not a row.
inline bool localCastRowKind(LocalCombatEventKind k) { return k == LocalCombatEventKind::SpellCast; }
// A row a guest accepts: a known kind, a struck unit, an outcome of the enumeration, a power only for an energize (POWER_MANA
// .. POWER_RUNIC_POWER), amounts no hit reaches, and never a melee-view kind naming the guest itself (its own views carry it).
inline bool validLocalCombatLogRow(const LocalCombatLogRow& r, uint64_t self) {
    if (localCastRowKind(r.kind))
        return r.sequence && r.target && r.source && r.spell && !r.amount && !r.absorbed && !r.resisted && !r.blocked &&
               r.outcome == LocalMeleeOutcome::Hit && !r.flags && !r.powerType;
    if (!r.sequence || !r.target || !localCombatLogKind(r.kind) || uint8_t(r.outcome) > uint8_t(LocalMeleeOutcome::Deflect) ||
        r.flags > 3 || r.powerType > 6 || (r.powerType && !localEnergizeKind(r.kind))) return false;
    constexpr uint32_t Cap = 50000000;
    if (r.amount > Cap || r.absorbed > Cap || r.resisted > Cap || r.blocked > Cap) return false;
    if (localMeleeViewKind(r.kind) && self && (r.source == self || r.target == self)) return false;
    return true;
}
// AzerothCore's worldserver.conf.dist Visibility.Distance.Continents (100), .Instances (170) and .BGArenas (250): the reach of
// SendMessageToSet. A battleground or arena is one of the maps below (MapEntry::IsBattlegroundOrArena).
inline constexpr float kLocalVisibilityCompensation = 15.f; // ObjectDefines.h VISIBILITY_COMPENSATION
inline float localCombatLogRange(uint32_t mapId, uint32_t instanceId) {
    switch (mapId) {
        case 30: case 489: case 529: case 566: case 607: case 628: case 559: case 562: case 572: case 617: case 618: return 250.f;
        default: return instanceId ? 170.f : 100.f;
    }
}

// P20 LAN268 a notice of the authority to the clients the reference sends it to (the UnitNotices message): kind, the unit
// it names, who receives it (a character; zero: the clients in range of the unit, kLocalNoticeBreakTarget to all but the
// unit, kLocalNoticeClearTarget to the hostile ones) and where it happened.
//  kLocalNoticeCancelCombat      Player::SendAttackSwingCancelAttack (SMSG_CANCEL_COMBAT) of Unit::CombatStop and the
//                                feign death aura's AttackStop (AuraEffect::HandleFeignDeath), to the character itself;
//  kLocalNoticeCancelAutoRepeat  Player::SendAutoRepeatCancel (SMSG_CANCEL_AUTO_REPEAT, the unit's packed guid);
//  kLocalNoticeFishEscaped       GameObject::Update of a FISHINGNODE whose bite went unanswered (SMSG_FISH_ESCAPED);
//  kLocalNoticeBreakTarget       Unit::SendClearTarget (SMSG_BREAK_TARGET, SendMessageToSet without the unit itself);
//  kLocalNoticeClearTarget       Spell::EffectForceDeselect's SMSG_CLEAR_TARGET (MessageDistDelivererToHostile);
//  kLocalNoticeEnchantmentLog    Item::SetEnchantment's WorldSession::SendEnchantmentLog (SMSG_ENCHANTMENTLOG, SendMessageToSet
//                                with the owner): the item's owner, the caster (none for the enchantment it replaces), the
//                                item entry and the enchantment.
// P20 LAN269
//  kLocalNoticeLootMoney         WorldSession::HandleLootMoneyOpcode's SMSG_LOOT_MONEY_NOTIFY to each sharer: `item` the copper,
//                                `enchant` 1 for the only one ("You loot...") and 0 for a share ("Your share is...");
//  kLocalNoticeLootListGroup     Group::SendLooter (SMSG_LOOT_LIST) to each group member, addressed: the corpse as the subject,
//                                the round-robin looter as `caster` (none under FREE_FOR_ALL), `enchant` 1 when the
//                                group's master looter is named (MASTER_LOOT with an over-threshold item);
//  kLocalNoticeLootListSolo      Unit::Kill's SMSG_LOOT_LIST without a group looter (uint8 0, uint8 0), SendMessageToSet
//                                of the killer: the corpse as the subject, broadcast in range;
//  kLocalNoticePlayerBound       Spell::EffectBind's SMSG_PLAYERBOUND after SMSG_BINDPOINTUPDATE, to the bound character: the
//                                caster of the bind spell (the innkeeper casting 3286 in WorldSession::SendBindPoint) as
//                                `caster`, the home's area as `item`;
//  kLocalNoticeDispelLog         Spell::EffectDispel's SMSG_SPELLDISPELLOG (SendMessageToSet of the caster, the caster too):
//                                the dispelled unit as the subject, the caster, the dispel spell as `item` and one dispelled
//                                aura's spell as `enchant` - one notice per aura of the success list, merged again into one
//                                packet by the client;
//  kLocalNoticeStealLog          Spell::EffectStealBeneficialBuff's SMSG_SPELLSTEALLOG, laid out as the dispel log;
//  kLocalNoticeBf*               the Battlefield Manager's packets to a character (BattlefieldHandler.cpp), `item` the battle
//                                id: SendBfInvitePlayerToQueue (SMSG_BATTLEFIELD_MGR_QUEUE_INVITE, `enchant` warmup 1),
//                                SendBfQueueInviteResponse (..._QUEUE_REQUEST_RESPONSE, `enchant` bit 0 can queue, bit 1
//                                full), SendBfInvitePlayerToWar (..._ENTRY_INVITE, `enchant` the seconds to accept),
//                                SendBfEntered (..._ENTERED, `enchant` the AFK flag), SendBfLeaveMessage (..._EJECTED,
//                                `enchant` the BFLeaveReason).
// P20 LAN270
//  kLocalNoticeSpellVisual       Unit::SendPlaySpellVisual (SMSG_PLAY_SPELL_VISUAL, SendMessageToSet(self too)): the unit as
//                                the subject, the SpellVisualKit as `item`;
//  kLocalNoticeSpellImpact       Unit::SendPlaySpellImpact (SMSG_PLAY_SPELL_IMPACT, SendMessageToSet of the sender, self
//                                too): the unit the kit plays on as the subject, the sender as `caster`, the kit as `item`;
//  kLocalNoticeInstakillLog      Spell::EffectInstaKill's SMSG_SPELLINSTAKILLLOG (SendMessageToSet of the caster, self too):
//                                the victim as the subject, the caster, the spell as `item`.
// P20 LAN272
//  kLocalNoticeTriggerMovie      Player::SendMovieStart (SMSG_TRIGGER_MOVIE) to the character: the Movie.dbc id as `item`;
//  kLocalNoticeOverrideLight     Map::SetZoneOverrideLight's SMSG_OVERRIDE_LIGHT (SendZoneMessage) to each character of the
//                                zone: the override light as `item` (0: the map's default again), the fade in ms as `enchant`;
//  kLocalNoticeEncounterUnit     InstanceScript::SendEncounterUnit (SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT, InstanceMap's
//                                SendToPlayers) to each character of the instance: `enchant` the ENCOUNTER_FRAME type (bits
//                                0-7, 0..7), param1 (8-15) and param2 (16-23); the subject the unit of ENGAGE / DISENGAGE /
//                                UPDATE_PRIORITY (types 0-2), else the character itself;
//  kLocalNoticeEnvironmentalDamage Player::EnvironmentalDamage's SMSG_ENVIRONMENTAL_DAMAGE_LOG (SendMessageToSet, self too):
//                                the victim as the subject, the damage as `item`, the EnviromentalDamage type as `enchant`
//                                (DAMAGE_FALL_TO_VOID sent as DAMAGE_FALL: 0..5), the absorbed part in the high and the
//                                resisted part in the low word of `caster`.
inline constexpr uint8_t kLocalNoticeCancelCombat = 1, kLocalNoticeCancelAutoRepeat = 2, kLocalNoticeFishEscaped = 3,
    kLocalNoticeBreakTarget = 4, kLocalNoticeClearTarget = 5, kLocalNoticeEnchantmentLog = 6,
    kLocalNoticeLootMoney = 7, kLocalNoticeLootListGroup = 8, kLocalNoticeLootListSolo = 9, kLocalNoticePlayerBound = 10,
    kLocalNoticeDispelLog = 11, kLocalNoticeStealLog = 12, kLocalNoticeBfQueueInvite = 13, kLocalNoticeBfQueueResponse = 14,
    kLocalNoticeBfEntryInvite = 15, kLocalNoticeBfEntered = 16, kLocalNoticeBfEjected = 17,
    kLocalNoticeSpellVisual = 18, kLocalNoticeSpellImpact = 19, kLocalNoticeInstakillLog = 20,
    kLocalNoticeTriggerMovie = 21, kLocalNoticeOverrideLight = 22, kLocalNoticeEncounterUnit = 23, kLocalNoticeEnvironmentalDamage = 24;
struct LocalUnitNotice {
    uint64_t sequence = 0, subject = 0, recipient = 0, caster = 0;
    uint32_t mapId = 0, instanceId = 0, item = 0, enchant = 0;
    float x = 0, y = 0, z = 0;
    uint8_t kind = 0;
    bool operator==(const LocalUnitNotice&) const = default;
};
inline bool localBroadcastNotice(uint8_t kind) {
    return kind == kLocalNoticeBreakTarget || kind == kLocalNoticeClearTarget || kind == kLocalNoticeEnchantmentLog ||
        kind == kLocalNoticeLootListSolo || kind == kLocalNoticeDispelLog || kind == kLocalNoticeStealLog ||
        kind == kLocalNoticeSpellVisual || kind == kLocalNoticeSpellImpact || kind == kLocalNoticeInstakillLog ||
        kind == kLocalNoticeEnvironmentalDamage;
}
// A broadcast notice sent with SendMessageToSet(self too): its unit hears it as well.
inline bool localNoticeReachesSubject(uint8_t kind) {
    return kind == kLocalNoticeEnchantmentLog || kind == kLocalNoticeDispelLog || kind == kLocalNoticeStealLog ||
        kind == kLocalNoticeSpellVisual || kind == kLocalNoticeSpellImpact || kind == kLocalNoticeInstakillLog ||
        kind == kLocalNoticeEnvironmentalDamage;
}
// A notice whose subject is not a character (the corpse of a loot list).
inline bool localUnitSubjectNotice(uint8_t kind) { return kind == kLocalNoticeLootListGroup || kind == kLocalNoticeLootListSolo; }
// Addressed notices name their character (a group loot list its member beside the corpse); the broadcast ones none. An
// enchantment log names an item and an enchantment, a money notice its copper and the sole flag, a group loot list its
// looter and the master flag.
inline bool validLocalUnitNotice(const LocalUnitNotice& n) {
    if (!n.sequence || !n.subject || n.kind < kLocalNoticeCancelCombat || n.kind > kLocalNoticeEnvironmentalDamage) return false;
    switch (n.kind) {
        case kLocalNoticeEnchantmentLog: if (!n.item || !n.enchant) return false; break;
        case kLocalNoticeLootMoney: if (!n.item || n.enchant > 1 || n.caster) return false; break;
        case kLocalNoticePlayerBound: if (!n.caster || n.enchant) return false; break;
        case kLocalNoticeDispelLog: case kLocalNoticeStealLog: if (!n.caster || !n.item || !n.enchant) return false; break;
        case kLocalNoticeSpellVisual: if (!n.item || n.caster || n.enchant) return false; break; // P20 LAN270
        case kLocalNoticeSpellImpact: case kLocalNoticeInstakillLog: if (!n.item || !n.caster || n.enchant) return false; break;
        case kLocalNoticeBfQueueInvite: case kLocalNoticeBfQueueResponse: case kLocalNoticeBfEntryInvite: case kLocalNoticeBfEntered:
        case kLocalNoticeBfEjected:
            if (!n.item || n.caster || (n.kind == kLocalNoticeBfEntryInvite ? !n.enchant || n.enchant > 3600 :
                                        n.kind == kLocalNoticeBfEjected ? n.enchant > 0x10 : n.enchant > 3)) return false;
            break;
        case kLocalNoticeLootListGroup: if (n.item || n.enchant > 1 || !n.recipient || n.recipient == n.subject) return false; return true;
        // P20 LAN272
        case kLocalNoticeTriggerMovie: if (!n.item || n.caster || n.enchant) return false; break;
        case kLocalNoticeOverrideLight: if (n.caster || n.enchant > 600000) return false; break;
        case kLocalNoticeEncounterUnit: { // a unit for ENGAGE / DISENGAGE / UPDATE_PRIORITY, the character itself otherwise
            const uint32_t type = n.enchant & 0xff;
            if (type > 7 || (n.enchant >> 24) || n.item || n.caster || !n.recipient || (type <= 2) == (n.subject == n.recipient)) return false;
            return true;
        }
        case kLocalNoticeEnvironmentalDamage: if (n.enchant > 5) return false; break;
        default: if (n.item || n.enchant || n.caster) return false; break;
    }
    return localBroadcastNotice(n.kind) ? n.recipient == 0 : n.recipient == n.subject;
}
// The authority's bounded notice history (as LocalCombatHistory: an observation window, not a delivery queue).
class LocalUnitNoticeHistory {
public:
    static constexpr size_t Capacity = 128; // P20 LAN269 a raid kill's loot lists (one per member) beside the other notices
    void record(LocalUnitNotice n) {
        n.sequence = ++sequence_; if (!n.sequence) n.sequence = ++sequence_;
        rows_[next_] = n; next_ = (next_ + 1) % Capacity; if (count_ < Capacity) ++count_;
    }
    std::vector<LocalUnitNotice> snapshot() const {
        std::vector<LocalUnitNotice> out; out.reserve(count_);
        const auto first = (next_ + Capacity - count_) % Capacity;
        for (size_t i = 0; i < count_; ++i) out.push_back(rows_[(first + i) % Capacity]);
        return out;
    }
    // The newest row's sequence (0 when empty): snapshot().back().sequence without the copy.
    uint64_t latestSequence() const { return count_ ? rows_[(next_ + Capacity - 1) % Capacity].sequence : 0; }
    void clear() { next_ = count_ = 0; sequence_ = 0; }
private:
    std::array<LocalUnitNotice, Capacity> rows_{};
    size_t next_ = 0, count_ = 0;
    uint64_t sequence_ = 0;
};
}
