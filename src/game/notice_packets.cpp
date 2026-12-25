#include "game/notice_packets.hpp"

#include "network/packet.hpp"

#include <zlib.h>

namespace wowee {
namespace game {

namespace {
bool packed(network::Packet& p, uint64_t& g) {
    if (!p.hasFullPackedGuid()) return false;
    g = p.readPackedGuid();
    return true;
}
} // namespace

// ---- Combat, runes, threat, spells, pets ----

bool parseAddRunePower(network::Packet& p, uint32_t& mask) {
    if (!p.hasRemaining(4)) return false;
    mask = p.readUInt32();
    return true;
}

bool parseClearTarget(network::Packet& p, uint64_t& casterGuid) {
    if (!p.hasRemaining(8)) return false;
    casterGuid = p.readUInt64();
    return true;
}

bool parseConvertRune(network::Packet& p, ConvertRuneData& out) {
    if (!p.hasRemaining(2)) return false;
    out.index = p.readUInt8();
    out.type = p.readUInt8();
    return true;
}

bool parseResyncRunes(network::Packet& p, ResyncRunesData& out) {
    out = {};
    if (!p.hasRemaining(4)) return false;
    const uint32_t count = p.readUInt32();
    if (count > 6 || !p.hasRemaining(count * 2u)) return false;
    out.runes.resize(count);
    for (auto& r : out.runes) { r.type = p.readUInt8(); r.elapsed = p.readUInt8(); }
    return true;
}

bool parseDestructibleBuildingDamage(network::Packet& p, DestructibleDamageData& out) {
    if (!packed(p, out.building) || !packed(p, out.attacker) || !packed(p, out.owner)) return false;
    if (!p.hasRemaining(8)) return false;
    out.change = static_cast<int32_t>(p.readUInt32());
    out.spellId = p.readUInt32();
    return true;
}

bool parseThreatUpdate(network::Packet& p, bool highest, ThreatUpdateData& out) {
    out = {};
    if (!packed(p, out.unitGuid)) return false;
    if (highest && !packed(p, out.highestGuid)) return false;
    if (!p.hasRemaining(4)) return false;
    const uint32_t count = p.readUInt32();
    if (count > 1000) return false;
    out.rows.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        ThreatRow r;
        if (!packed(p, r.victimGuid) || !p.hasRemaining(4)) return false;
        r.threat = p.readUInt32();
        out.rows.push_back(r);
    }
    return true;
}

bool parseThreatRemove(network::Packet& p, uint64_t& unitGuid, uint64_t& victimGuid) {
    return packed(p, unitGuid) && packed(p, victimGuid);
}

bool parseZoneUnderAttack(network::Packet& p, uint32_t& areaId) {
    if (!p.hasRemaining(4)) return false;
    areaId = p.readUInt32();
    return true;
}

bool parsePlaySpellImpact(network::Packet& p, uint64_t& guid, uint32_t& visualId) {
    if (!p.hasRemaining(12)) return false;
    guid = p.readUInt64();
    visualId = p.readUInt32();
    return true;
}

bool parsePowerUpdate(network::Packet& p, PowerUpdateData& out) {
    if (!packed(p, out.guid) || !p.hasRemaining(5)) return false;
    out.power = p.readUInt8();
    out.value = p.readUInt32();
    return true;
}

bool parseSpellTargetNotice(network::Packet& p, SpellTargetNoticeData& out) {
    if (!p.hasRemaining(20)) return false;
    out.caster = p.readUInt64();
    out.target = p.readUInt64();
    out.spellId = p.readUInt32();
    out.flag = p.hasRemaining(1) ? p.readUInt8() : 0;
    return true;
}

bool parseDamageShield(network::Packet& p, DamageShieldData& out) {
    if (!p.hasRemaining(32)) return false;
    out.victim = p.readUInt64();
    out.caster = p.readUInt64();
    out.spellId = p.readUInt32();
    out.damage = p.readUInt32();
    out.overkill = p.readUInt32();
    out.schoolMask = p.readUInt32();
    return true;
}

bool parseResurrectRequest(network::Packet& p, ResurrectRequestData& out) {
    out = {};
    if (!p.hasRemaining(12)) return false;
    out.caster = p.readUInt64();
    (void)p.readUInt32();                         // name length with its terminator
    out.name = p.readString();
    if (p.hasRemaining(1)) (void)p.readUInt8();   // the second terminator
    out.sickness = p.hasRemaining(1) && p.readUInt8() != 0;
    if (p.hasRemaining(4)) { (void)p.readUInt32(); out.noTimer = true; }
    return true;
}

bool parseSummonRequest(network::Packet& p, SummonRequestData& out) {
    if (!p.hasRemaining(16)) return false;
    out.summoner = p.readUInt64();
    out.zoneId = p.readUInt32();
    out.timeoutMs = p.readUInt32();
    return true;
}

bool parseMirrorImageData(network::Packet& p, MirrorImageData& out) {
    out = {};
    if (!p.hasRemaining(15)) return false;
    out.guid = p.readUInt64();
    out.displayId = p.readUInt32();
    out.race = p.readUInt8();
    out.gender = p.readUInt8();
    out.cls = p.readUInt8();
    if (!p.hasRemaining(53)) return true;   // the appearance block is optional to the handler
    for (auto& b : out.appearance) b = p.readUInt8();
    out.guildId = p.readUInt32();
    for (auto& d : out.itemDisplay) d = p.readUInt32();
    return true;
}

bool parseTransferPending(network::Packet& p, TransferPendingData& out) {
    if (!p.hasRemaining(4)) return false;
    out.mapId = p.readUInt32();
    out.onTransport = p.hasRemaining(8);
    if (out.onTransport) { out.transportEntry = p.readUInt32(); out.transportMapId = p.readUInt32(); }
    return !p.hasRemaining(1);
}

bool parseTransferAborted(network::Packet& p, TransferAbortedData& out) {
    if (!p.hasRemaining(5)) return false;
    out.mapId = p.readUInt32(); out.reason = p.readUInt8();
    out.hasArg = out.reason == 7 || out.reason == 8 || out.reason == 9;
    if (out.hasArg) {
        if (!p.hasRemaining(1)) return false;
        out.arg = p.readUInt8();
    }
    return true;
}

bool parseAddonInfo(network::Packet& p, size_t addonsListed, AddonInfoData& out) {
    out = {};
    for (size_t i = 0; i < addonsListed; ++i) {
        if (!p.hasRemaining(2)) return false;
        AddonInfoData::Addon a;
        a.state = p.readUInt8();
        a.crcChecked = p.readUInt8() != 0;
        if (a.crcChecked) {
            if (!p.hasRemaining(1)) return false;
            a.publicKeySent = p.readUInt8() != 0;
            if (a.publicKeySent) { if (!p.hasRemaining(256)) return false; for (int k = 0; k < 256; ++k) p.readUInt8(); }
            if (!p.hasRemaining(4)) return false;
            p.readUInt32();
        }
        if (!p.hasRemaining(1)) return false;
        if (p.readUInt8() != 0) {   // a URL string follows when this byte is set; AC writes 0
            while (p.hasRemaining(1) && p.readUInt8() != 0) {}
        }
        out.addons.push_back(a);
    }
    if (!p.hasRemaining(4)) return false;
    const uint32_t count = p.readUInt32();
    if (count > 4096) return false;
    for (uint32_t i = 0; i < count; ++i) {
        if (!p.hasRemaining(4 + 16 + 16 + 4 + 4)) return false;
        AddonInfoData::Banned b;
        b.id = p.readUInt32();
        for (int k = 0; k < 32; ++k) p.readUInt8();
        b.timestamp = p.readUInt32(); b.banned = p.readUInt32();
        out.banned.push_back(b);
    }
    return !p.hasRemaining(1);
}

bool parsePetActionSound(network::Packet& p, uint64_t& unit, int32_t& action) {
    if (!p.hasRemaining(12)) return false;
    unit = p.readUInt64(); action = static_cast<int32_t>(p.readUInt32());
    return true;
}

bool parsePetDismissSound(network::Packet& p, int32_t& modelId, float& x, float& y, float& z) {
    if (!p.hasRemaining(16)) return false;
    modelId = static_cast<int32_t>(p.readUInt32()); x = p.readFloat(); y = p.readFloat(); z = p.readFloat();
    return true;
}

bool parseU8Notice(network::Packet& p, uint8_t& value) {
    if (!p.hasRemaining(1)) return false;
    value = p.readUInt8();
    return true;
}

bool parseU32Notice(network::Packet& p, uint32_t& value) {
    if (!p.hasRemaining(4)) return false;
    value = p.readUInt32();
    return true;
}

// ---- Groups, loot rolls, instances, dungeon finder ----

bool parseRaidInstanceMessage(network::Packet& p, RaidInstanceMessageData& out) {
    if (!p.hasRemaining(16)) return false;
    out.type = p.readUInt32(); out.mapId = p.readUInt32(); out.difficulty = p.readUInt32(); out.seconds = p.readUInt32();
    if (out.type == 4) {
        if (!p.hasRemaining(2)) return false;
        out.locked = p.readUInt8(); out.extended = p.readUInt8();
    }
    return true;
}

bool parseU32PairNotice(network::Packet& p, uint32_t& first, uint32_t& second) {
    if (!p.hasRemaining(8)) return false;
    first = p.readUInt32();
    second = p.readUInt32();
    return true;
}

bool parseStringNotice(network::Packet& p, std::string& value) {
    if (!p.hasData()) return false;
    value = p.readString();
    return true;
}

bool parseGuidByteNotice(network::Packet& p, uint64_t& guid, uint8_t& value) {
    if (!p.hasRemaining(9)) return false;
    guid = p.readUInt64();
    value = p.readUInt8();
    return true;
}

bool parseInstanceLockWarning(network::Packet& p, InstanceLockWarningData& out) {
    if (!p.hasRemaining(9)) return false;
    out.timerMs = p.readUInt32();
    out.completedMask = p.readUInt32();
    out.extending = p.readUInt8();
    return true;
}

bool parseLfgRoleChosen(network::Packet& p, LfgRoleChosenData& out) {
    if (!p.hasRemaining(13)) return false;
    out.guid = p.readUInt64();
    out.ready = p.readUInt8() != 0;
    out.roles = p.readUInt32();
    return true;
}

bool parseRaidInstanceInfo(network::Packet& p, std::vector<RaidInstanceInfoRow>& out) {
    out.clear();
    if (!p.hasRemaining(4)) return false;
    const uint32_t count = p.readUInt32();
    for (uint32_t i = 0; i < count && p.hasRemaining(22); ++i) {
        RaidInstanceInfoRow r;
        r.mapId = p.readUInt32();
        r.difficulty = p.readUInt32();
        r.instanceGuid = p.readUInt64();
        r.locked = p.readUInt8() != 0;
        r.extended = p.readUInt8() != 0;
        r.secondsLeft = p.readUInt32();
        out.push_back(r);
    }
    return true;
}

bool parseLootStartRoll(network::Packet& p, LootStartRollData& out) {
    if (!p.hasRemaining(37)) return false;
    out.guid = p.readUInt64();
    out.mapId = p.readUInt32();
    out.slot = p.readUInt32();
    out.itemId = p.readUInt32();
    out.randomSuffix = p.readUInt32();
    out.randomPropertyId = p.readUInt32();
    out.count = p.readUInt32();
    out.countdownMs = p.readUInt32();
    out.voteMask = p.readUInt8();
    return true;
}

bool parseLootRoll(network::Packet& p, LootRollData& out) {
    if (!p.hasRemaining(35)) return false;
    out.guid = p.readUInt64();
    out.slot = p.readUInt32();
    out.player = p.readUInt64();
    out.itemId = p.readUInt32();
    out.randomSuffix = p.readUInt32();
    out.randomPropertyId = p.readUInt32();
    out.rollNumber = p.readUInt8();
    out.rollType = p.readUInt8();
    out.autoPass = p.readUInt8();
    return true;
}

bool parseLootRollWon(network::Packet& p, LootRollWonData& out) {
    if (!p.hasRemaining(34)) return false;
    out.guid = p.readUInt64();
    out.slot = p.readUInt32();
    out.itemId = p.readUInt32();
    out.randomSuffix = p.readUInt32();
    out.randomPropertyId = p.readUInt32();
    out.winner = p.readUInt64();
    out.rollNumber = p.readUInt8();
    out.rollType = p.readUInt8();
    return true;
}

bool parseLootAllPassed(network::Packet& p, LootAllPassedData& out) {
    if (!p.hasRemaining(24)) return false;
    out.guid = p.readUInt64();
    out.slot = p.readUInt32();
    out.itemId = p.readUInt32();
    out.randomPropertyId = p.readUInt32();
    out.randomSuffix = p.readUInt32();
    return true;
}

bool parseLootMasterList(network::Packet& p, std::vector<uint64_t>& out) {
    out.clear();
    if (!p.hasRemaining(1)) return false;
    const uint8_t count = p.readUInt8();
    for (uint8_t i = 0; i < count && p.hasRemaining(8); ++i) out.push_back(p.readUInt64());
    return true;
}

// ---- Items, vendors, bank, loot money ----

bool parseGuidU32Notice(network::Packet& p, uint64_t& guid, uint32_t& value) {
    if (!p.hasRemaining(12)) return false;
    guid = p.readUInt64();
    value = p.readUInt32();
    return true;
}

bool parseItemPushResult(network::Packet& p, ItemPushResultData& out) {
    if (!p.hasRemaining(45)) return false;
    out.playerGuid = p.readUInt64();
    out.received = p.readUInt32();
    out.created = p.readUInt32();
    out.showInChat = p.readUInt32();
    out.bagSlot = p.readUInt8();
    out.slot = p.readUInt32();
    out.itemId = p.readUInt32();
    out.suffixFactor = p.readUInt32();
    out.randomPropertyId = static_cast<int32_t>(p.readUInt32());
    out.count = p.readUInt32();
    out.countInInventory = p.readUInt32();
    return true;
}

bool parseSellItemResult(network::Packet& p, VendorResultData& out) {
    out = {};
    if (!p.hasRemaining(17)) return false;
    out.vendor = p.readUInt64();
    out.itemGuid = p.readUInt64();
    if (p.hasRemaining(5)) out.param = p.readUInt32();
    out.msg = p.readUInt8();
    return true;
}

bool parseBuyFailed(network::Packet& p, VendorResultData& out) {
    out = {};
    if (!p.hasRemaining(13)) return false;
    out.vendor = p.readUInt64();
    out.item = p.readUInt32();
    if (p.hasRemaining(5)) out.param = p.readUInt32();
    out.msg = p.readUInt8();
    return true;
}

bool parseBuyItem(network::Packet& p, BuyItemData& out) {
    if (!p.hasRemaining(20)) return false;
    out.vendor = p.readUInt64();
    out.vendorSlot = p.readUInt32();
    out.newCount = p.readUInt32();
    out.count = p.readUInt32();
    return true;
}

bool parseInventoryChangeFailure(network::Packet& p, InventoryChangeFailureData& out) {
    out = {};
    if (!p.hasRemaining(1)) return false;
    out.msg = p.readUInt8();
    if (out.msg == 0 || !p.hasRemaining(17)) return true;
    out.item1 = p.readUInt64();
    out.item2 = p.readUInt64();
    out.bagSubclass = p.readUInt8();
    switch (out.msg) {
        case 1: case 87:
            if (p.hasRemaining(4)) out.requiredLevel = p.readUInt32();
            break;
        case 81:
            if (p.hasRemaining(20)) { (void)p.readUInt64(); (void)p.readUInt32(); (void)p.readUInt64(); }
            break;
        case 84: case 85: case 89:
            if (p.hasRemaining(4)) out.limitCategory = p.readUInt32();
            break;
        default: break;
    }
    return true;
}

bool parseEquipmentSetSaved(network::Packet& p, uint32_t& index, uint64_t& setGuid) {
    if (!p.hasRemaining(5)) return false;
    index = p.readUInt32();
    return packed(p, setGuid);
}

bool parseLootMoneyNotify(network::Packet& p, uint32_t& money, uint8_t& soleLooter) {
    if (!p.hasRemaining(4)) return false;
    money = p.readUInt32();
    soleLooter = p.hasRemaining(1) ? p.readUInt8() : 0;
    return true;
}

bool parseSocketGemsResult(network::Packet& p, SocketGemsResultData& out) {
    if (!p.hasRemaining(8)) return false;
    out.itemGuid = p.readUInt64();
    for (auto& e : out.enchantIds) e = p.hasRemaining(4) ? p.readUInt32() : 0;
    return true;
}

// ---- World session notices ----

bool parsePackedGuidNotice(network::Packet& p, uint64_t& guid) { return packed(p, guid); }

bool parseU32GuidNotice(network::Packet& p, uint32_t& value, uint64_t& guid) {
    if (!p.hasRemaining(12)) return false;
    value = p.readUInt32();
    guid = p.readUInt64();
    return true;
}

bool parseU8U32Notice(network::Packet& p, uint8_t& first, uint32_t& second) {
    if (!p.hasRemaining(5)) return false;
    first = p.readUInt8();
    second = p.readUInt32();
    return true;
}

bool parseU32TripleNotice(network::Packet& p, uint32_t& a, uint32_t& b, uint32_t& c) {
    if (!p.hasRemaining(12)) return false;
    a = p.readUInt32(); b = p.readUInt32(); c = p.readUInt32();
    return true;
}

bool parseDeathReleaseLoc(network::Packet& p, DeathReleaseLocData& out) {
    if (!p.hasRemaining(16)) return false;
    out.mapId = p.readUInt32();
    out.x = p.readFloat(); out.y = p.readFloat(); out.z = p.readFloat();
    return true;
}

bool parseWeather(network::Packet& p, WeatherData& out) {
    if (!p.hasRemaining(8)) return false;
    out.weatherId = p.readUInt32();
    out.intensity = p.readFloat();
    out.abrupt = p.hasRemaining(1) ? p.readUInt8() : 0;
    return true;
}

bool parseStartMirrorTimer(network::Packet& p, StartMirrorTimerData& out) {
    if (!p.hasRemaining(21)) return false;
    out.timer = p.readUInt32();
    out.value = static_cast<int32_t>(p.readUInt32());
    out.maxValue = static_cast<int32_t>(p.readUInt32());
    out.scale = static_cast<int32_t>(p.readUInt32());
    out.paused = p.readUInt8();
    out.spellId = p.readUInt32();
    return true;
}

bool parsePauseMirrorTimer(network::Packet& p, uint32_t& timer, uint8_t& paused) {
    if (!p.hasRemaining(5)) return false;
    timer = p.readUInt32();
    paused = p.readUInt8();
    return true;
}

bool parseCrossedInebriation(network::Packet& p, InebriationData& out) {
    if (!p.hasRemaining(16)) return false;
    out.guid = p.readUInt64();
    out.threshold = p.readUInt32();
    out.itemId = p.readUInt32();
    return true;
}

bool parseNewWorld(network::Packet& p, NewWorldData& out) {
    if (!p.hasRemaining(20)) return false;
    out.mapId = p.readUInt32();
    out.x = p.readFloat(); out.y = p.readFloat(); out.z = p.readFloat(); out.o = p.readFloat();
    return true;
}

bool parseLevelUpInfo(network::Packet& p, LevelUpInfoData& out) {
    if (!p.hasRemaining(56)) return false;
    out.level = p.readUInt32();
    out.healthDelta = p.readUInt32();
    for (auto& v : out.powerDelta) v = p.readUInt32();
    for (auto& v : out.statDelta) v = p.readUInt32();
    return true;
}

bool parseTutorialFlags(network::Packet& p, std::array<uint32_t, 8>& out) {
    if (!p.hasRemaining(32)) return false;
    for (auto& v : out) v = p.readUInt32();
    return true;
}

bool inflateCompressedUpdate(network::Packet& p, std::vector<uint8_t>& out) {
    out.clear();
    if (!p.hasRemaining(4)) return false;
    const uint32_t size = p.readUInt32();
    const size_t at = p.getReadPos();
    const size_t compressed = p.getRemainingSize();
    p.skipAll();
    if (size == 0 || size > 5u * 1024u * 1024u) return false;
    out.resize(size);
    uLongf destLen = size;
    if (uncompress(out.data(), &destLen, p.getData().data() + at, static_cast<uLong>(compressed)) != Z_OK) {
        out.clear();
        return false;
    }
    out.resize(destLen);
    return true;
}

bool parseWho(network::Packet& p, WhoData& out) {
    out = {};
    if (!p.hasRemaining(8)) return false;
    out.displayCount = p.readUInt32();
    out.matchCount = p.readUInt32();
    for (uint32_t i = 0; i < out.displayCount && p.hasData(); ++i) {
        WhoRow r;
        r.name = p.readString();
        r.guild = p.readString();
        if (!p.hasRemaining(17)) break;
        r.level = p.readUInt32(); r.classId = p.readUInt32(); r.raceId = p.readUInt32();
        r.gender = p.readUInt8();
        r.zoneId = p.readUInt32();
        out.rows.push_back(std::move(r));
    }
    return true;
}

bool parseLfgPlayerInfo(network::Packet& p, LfgPlayerInfoData& out) {
    out = {};
    if (!p.hasRemaining(1)) return false;
    const uint8_t randomCount = p.readUInt8();
    for (uint8_t i = 0; i < randomCount; ++i) {
        if (!p.hasRemaining(22)) return false;
        LfgRewardRow r;
        r.entry = p.readUInt32();
        r.done = p.readUInt8() != 0;
        r.money = p.readUInt32();
        r.xp = p.readUInt32();
        (void)p.readUInt32(); (void)p.readUInt32();
        const uint8_t items = p.readUInt8();
        for (uint8_t j = 0; j < items; ++j) {
            if (!p.hasRemaining(12)) return false;
            LfgRewardItemRow it;
            it.itemId = p.readUInt32(); it.displayInfoId = p.readUInt32(); it.count = p.readUInt32();
            r.items.push_back(it);
        }
        out.rewards.push_back(std::move(r));
    }
    if (!p.hasRemaining(4)) return false;
    const uint32_t lockCount = p.readUInt32();
    for (uint32_t i = 0; i < lockCount && p.hasRemaining(8); ++i) {
        const uint32_t entry = p.readUInt32();
        out.locks.emplace_back(entry, p.readUInt32());
    }
    return true;
}

bool parseEncounterUnit(network::Packet& p, EncounterUnitData& out) {
    out = {};
    if (!p.hasRemaining(4)) return false;
    out.type = p.readUInt32();
    switch (out.type) {
        case 0: case 1: case 2:
            if (!packed(p, out.guid) || !p.hasRemaining(1)) return false;
            out.param1 = p.readUInt8();
            return true;
        case 3: case 4: case 6:
            if (!p.hasRemaining(1)) return false;
            out.param1 = p.readUInt8();
            return true;
        case 5:
            if (!p.hasRemaining(2)) return false;
            out.param1 = p.readUInt8();
            out.param2 = p.readUInt8();
            return true;
        default:
            return true;   // REFRESH_FRAMES and anything newer: the type alone
    }
}

// ---- Chat, guild, petitions ----

bool parsePetitionQueryResponse(network::Packet& p, PetitionQueryData& out) {
    out = {};
    if (!p.hasRemaining(12)) return false;
    out.petitionId = p.readUInt32();
    out.owner = p.readUInt64();
    out.name = p.readString();
    out.body = p.readString();
    if (!p.hasRemaining(12)) return true;
    out.needed = p.readUInt32();
    out.neededAgain = p.readUInt32();
    out.arenaType = p.readUInt32();
    // fields 5..14: uint32 x 4, uint16, uint32 x 3, ten empty strings, uint32
    if (!p.hasRemaining(4 * 4 + 2 + 3 * 4 + 10 + 4 + 4)) return true;
    for (int i = 0; i < 4; ++i) (void)p.readUInt32();
    (void)p.readUInt16();
    for (int i = 0; i < 3; ++i) (void)p.readUInt32();
    for (int i = 0; i < 10; ++i) (void)p.readUInt8();
    (void)p.readUInt32();
    out.isArena = p.readUInt32();
    return true;
}

bool parsePetitionSignResults(network::Packet& p, PetitionSignResultData& out) {
    if (!p.hasRemaining(20)) return false;
    out.petition = p.readUInt64();
    out.player = p.readUInt64();
    out.result = p.readUInt32();
    return true;
}

bool parseGuildBankText(network::Packet& p, uint8_t& tab, std::string& text) {
    if (!p.hasRemaining(1)) return false;
    tab = p.readUInt8();
    text = p.readString();
    return true;
}

// ---- PvP, quests, NPC services ----

bool parseU32ThreeBytes(network::Packet& p, U32ThreeBytesData& out) {
    if (!p.hasRemaining(7)) return false;
    out.value = p.readUInt32();
    out.a = p.readUInt8(); out.b = p.readUInt8(); out.c = p.readUInt8();
    return true;
}

bool parseU32U8Notice(network::Packet& p, uint32_t& value, uint8_t& flag) {
    if (!p.hasRemaining(5)) return false;
    value = p.readUInt32();
    flag = p.readUInt8();
    return true;
}

bool parseTwoStrings(network::Packet& p, std::string& first, std::string& second) {
    if (!p.hasData()) return false;
    first = p.readString();
    second = p.readString();
    return true;
}

bool parseTrainerBuyFailed(network::Packet& p, uint64_t& trainer, uint32_t& spellId, uint32_t& reason) {
    if (!p.hasRemaining(12)) return false;
    trainer = p.readUInt64();
    spellId = p.readUInt32();
    reason = p.hasRemaining(4) ? p.readUInt32() : 0;
    return true;
}

bool parseArenaTeamEvent(network::Packet& p, ArenaTeamEventData& out) {
    out = {};
    if (!p.hasRemaining(2)) return false;
    out.event = p.readUInt8();
    const uint8_t count = p.readUInt8();
    for (uint8_t i = 0; i < count && i < 3 && p.hasData(); ++i) out.strings.push_back(p.readString());
    if (p.hasRemaining(8)) out.guid = p.readUInt64();
    return true;
}

bool parseQuestQueryResponse(network::Packet& p, QuestQueryData& q) {
    q = {};
    constexpr size_t kFixedHead = 30 * 4 + 20 * 4 + 15 * 4 + 16;   // through the POI option
    if (!p.hasRemaining(kFixedHead)) return false;
    auto u = [&]() { return p.readUInt32(); };
    auto i = [&]() { return static_cast<int32_t>(p.readUInt32()); };
    q.questId = u(); q.method = u(); q.level = i(); q.minLevel = u(); q.zoneOrSort = i();
    q.type = u(); q.suggestedPlayers = u();
    (void)u(); (void)u(); (void)u(); (void)u();   // reputation objective faction / value, twice
    q.nextQuest = u(); q.xpId = u(); q.rewardMoney = i(); q.rewardMoneyMaxLevel = u();
    q.rewardSpell = u(); q.rewardSpellCast = i(); q.rewardHonor = u(); q.honorMultiplier = p.readFloat();
    q.sourceItem = u(); q.flags = u(); q.titleId = u(); q.playersSlain = u(); q.bonusTalents = u();
    q.arenaPoints = u(); (void)u();
    for (size_t k = 0; k < 4; ++k) { q.rewardItem[k] = u(); q.rewardItemCount[k] = u(); }
    for (size_t k = 0; k < 6; ++k) { q.choiceItem[k] = u(); q.choiceItemCount[k] = u(); }
    for (auto& v : q.factionId) v = u();
    for (auto& v : q.factionValue) v = i();
    for (auto& v : q.factionOverride) v = i();
    q.poiMap = u(); q.poiX = p.readFloat(); q.poiY = p.readFloat(); q.poiOpt = u();
    if (!p.hasData()) return false;
    q.title = p.readString(); q.objectives = p.readString(); q.details = p.readString();
    q.areaDescription = p.readString(); q.completedText = p.readString();
    if (!p.hasRemaining(4 * 16 + 6 * 8)) return false;
    for (size_t k = 0; k < 4; ++k) {
        const uint32_t raw = u();
        q.npcOrGo[k] = (raw & 0x80000000u) ? -static_cast<int32_t>(raw & 0x7FFFFFFFu) : static_cast<int32_t>(raw);
        q.npcOrGoCount[k] = u(); q.itemDrop[k] = u(); (void)u();
    }
    for (size_t k = 0; k < 6; ++k) { q.requiredItem[k] = u(); q.requiredItemCount[k] = u(); }
    for (auto& t : q.objectiveText) { if (!p.hasData()) return false; t = p.readString(); }
    return true;
}

bool parseNpcText(network::Packet& p, NpcTextData& out) {
    out = {};
    if (!p.hasRemaining(4)) return false;
    out.textId = p.readUInt32();
    for (int i = 0; i < 8; ++i) {
        NpcTextOption o;
        if (!p.hasRemaining(4)) return false;
        o.probability = p.readFloat();
        if (!p.hasData()) return false;
        o.text0 = p.readString();
        if (!p.hasData()) return false;
        o.text1 = p.readString();
        if (!p.hasRemaining(28)) return false;
        o.language = p.readUInt32();
        for (auto& e : o.emotes) e = p.readUInt32();
        out.options.push_back(std::move(o));
    }
    return true;
}

bool parseQuestPoiQueryResponse(network::Packet& p, std::vector<QuestPoiQuestData>& out) {
    out.clear();
    if (!p.hasRemaining(4)) return false;
    const uint32_t questCount = p.readUInt32();
    for (uint32_t q = 0; q < questCount; ++q) {
        if (!p.hasRemaining(8)) return false;
        QuestPoiQuestData quest;
        quest.questId = p.readUInt32();
        const uint32_t poiCount = p.readUInt32();
        for (uint32_t i = 0; i < poiCount; ++i) {
            if (!p.hasRemaining(32)) return false;
            QuestPoiData poi;
            poi.id = p.readUInt32();
            poi.objectiveIndex = static_cast<int32_t>(p.readUInt32());
            poi.mapId = p.readUInt32(); poi.areaId = p.readUInt32(); poi.floorId = p.readUInt32();
            (void)p.readUInt32(); (void)p.readUInt32();
            const uint32_t points = p.readUInt32();
            if (p.getRemainingSize() < static_cast<size_t>(points) * 8) return false;
            for (uint32_t k = 0; k < points; ++k) {
                QuestPoiPointData pt;
                pt.x = static_cast<int32_t>(p.readUInt32()); pt.y = static_cast<int32_t>(p.readUInt32());
                poi.points.push_back(pt);
            }
            quest.pois.push_back(std::move(poi));
        }
        out.push_back(std::move(quest));
    }
    return true;
}

// ---- Chat channels ----

bool parseChannelNotify(network::Packet& p, ChannelNoticeData& out) {
    out = {};
    if (!p.hasRemaining(2)) return false;
    out.notice = p.readUInt8();
    out.channel = p.readString();
    auto guid = [&](uint64_t& g) { if (!p.hasRemaining(8)) return false; g = p.readUInt64(); return true; };
    switch (out.notice) {
        case 0: case 1: case 7: case 8: case 13: case 14: case 15: case 16: case 23: case 24: case 34: case 35:
            return guid(out.guid);
        case 2:
            if (!p.hasRemaining(9)) return false;
            out.flags = p.readUInt8(); out.channelId = p.readUInt32(); (void)p.readUInt32();
            return true;
        case 3:
            if (!p.hasRemaining(5)) return false;
            out.channelId = p.readUInt32(); out.constant = p.readUInt8();
            return true;
        case 9: case 11: case 22: case 29: case 30:
            if (!p.hasData()) return false;
            out.name = p.readString();
            return true;
        case 12:
            if (!guid(out.guid) || !p.hasRemaining(2)) return false;
            out.oldFlags = p.readUInt8(); out.newFlags = p.readUInt8();
            return true;
        case 18: case 20: case 21:
            return guid(out.guid) && guid(out.guid2);
        default:
            return true;
    }
}

bool parseChannelMemberCount(network::Packet& p, std::string& channel, uint8_t& flags, uint32_t& count) {
    if (!p.hasData()) return false;
    channel = p.readString();
    if (!p.hasRemaining(5)) return false;
    flags = p.readUInt8();
    count = p.readUInt32();
    return true;
}

} // namespace game
} // namespace wowee
