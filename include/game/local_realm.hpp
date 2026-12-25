#pragma once

#include <cstddef>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <optional>
#include <vector>
#include "game/local_bg_spirit_snapshot.hpp"
#include "game/local_ground_height.hpp"
#include "game/local_map_area.hpp"
#include "game/local_bots.hpp"
#include "game/local_party.hpp"
#include "game/local_chat.hpp"
#include "game/local_social.hpp"
#include "game/local_mail.hpp"
#include "game/local_gameplay.hpp"
#include "game/local_character_change.hpp" // 4.1905
#include "game/local_pet.hpp"
#include "game/local_test_characters.hpp"
#include "game/local_battleground_snapshot.hpp"
#include "game/local_arena_score_snapshot.hpp"
#include "game/local_arena_teams.hpp"
#include "game/local_petitions.hpp"
#include "game/local_wsg_snapshot.hpp"
#include "game/local_arathi_basin_snapshot.hpp"
#include "game/local_eye_of_the_storm_snapshot.hpp"
#include "game/local_alterac_valley_snapshot.hpp"
#include "game/local_strand_of_the_ancients_snapshot.hpp"
#include "game/local_isle_of_conquest_snapshot.hpp"
#include "game/local_lfg_packets.hpp"
#include "game/local_raid_browser.hpp" // 4.1898
#include "game/local_calendar.hpp"

namespace wowee::game {
struct LocalStableSlotPrices;
struct LocalStableOwnerView;

// Standalone authority for singleplayer and trusted local LAN sessions.
struct LocalLfgPacketRecordView { uint32_t serial = 0; uint8_t kind = 0; std::vector<uint8_t> bytes; }; // 4.917
struct LocalCalendarPacketRecordView { uint32_t serial = 0; uint8_t kind = 0; std::vector<uint8_t> bytes; }; // 4.920
// P20 the GM ticket queue (local_ticket_authority.inc): the client's CMSG_GMTICKET_* requests and the realm's SMSG_GMTICKET_*
// answers, each carrying its packet body unchanged.
enum class LocalTicketRequest : uint8_t { Create = 1, UpdateText, Delete, GetTicket, SystemStatus, Complain /* CMSG_COMPLAIN */, Resolve /* CMSG_GMRESPONSE_RESOLVE */ };
enum class LocalTicketPacket : uint8_t { Create = 1, UpdateText, DeleteTicket, GetTicket, SystemStatus, ComplainResult /* SMSG_COMPLAIN_RESULT */, ResponseStatus /* SMSG_GMRESPONSE_STATUS_UPDATE */ };
inline bool validLocalTicketRequest(uint8_t kind) { return kind >= 1 && kind <= uint8_t(LocalTicketRequest::Resolve); }
inline bool validLocalTicketPacket(uint8_t kind) { return kind >= 1 && kind <= uint8_t(LocalTicketPacket::ResponseStatus); }
// P20 LAN267 a character's text emote animation (WorldSession::HandleTextEmoteOpcode -> Unit::HandleEmoteCommand's SMSG_EMOTE,
// or EMOTE_STATE_DANCE in UNIT_NPC_EMOTESTATE): the EmotesText.dbc id the emoter chose; every client resolves the Emotes.dbc
// row (EmotesText's EmoteRef) from its own copy of the same DBC, as the reference's server does from its store.
struct LocalPlayerEmote { uint32_t serial = 0; uint64_t guid = 0; uint32_t mapId = 0, instanceId = 0, textEmoteId = 0; uint64_t target = 0; };
// P20 LAN267 what SMSG_INSPECT_TALENT carries of another character (Player::BuildPlayerTalentsInfoData: the unspent points,
// every talent group with its talents - rank 1..5 here, zero-based on the WoW wire - and its six glyphs).
struct LocalInspectView {
    uint64_t guid = 0; uint32_t unspentTalents = 0; uint8_t groupCount = 0, activeGroup = 0;
    std::array<std::vector<std::pair<uint32_t,uint8_t>>,2> talents; std::array<std::array<uint16_t,6>,2> glyphs{};
    // P20 LAN267 MSG_INSPECT_HONOR_STATS (WorldSession::HandleInspectHonorStatsOpcode, the same distance and attack checks):
    // the honor points truncated to the byte the reference writes, PLAYER_FIELD_KILLS' today / yesterday halves, the two
    // contribution fields and PLAYER_FIELD_LIFETIME_HONORABLE_KILLS.
    uint8_t honorByte = 0; uint16_t todayKills = 0, yesterdayKills = 0; uint32_t todayContribution = 0, yesterdayContribution = 0, lifetimeKills = 0;
    // P20 LAN267 MSG_INSPECT_ARENA_TEAMS (HandleInspectArenaTeamsOpcode -> ArenaTeam::Inspect, one per team): the slot
    // (0 2v2, 1 3v3, 2 5v5), the team's id, rating, season games and wins, the member's season games and personal rating.
    struct ArenaTeam { uint8_t slot = 0; uint32_t teamId = 0, rating = 0, seasonGames = 0, seasonWins = 0, playerGames = 0, personalRating = 0; };
    std::vector<ArenaTeam> arenaTeams;
};
// P20 LAN267 what SMSG_RESPOND_INSPECT_ACHIEVEMENTS carries of another character (AchievementMgr::BuildAllDataPacket): its
// earned achievements with their dates and its criteria progress.
struct LocalInspectAchievements {
    uint64_t guid = 0; std::vector<LocalAchievementEarned> earned; std::vector<LocalAchievementProgress> progress;
};
// P20 LAN267 MSG_QUEST_PUSH_RESULT relayed to the sharer (WorldSession::HandleQuestPushResult: the member who answered the
// shared quest, QUEST_PARTY_MSG_ACCEPT_QUEST 2 or _DECLINE_QUEST 3).
struct LocalQuestPushResult { uint32_t serial = 0; uint64_t sharer = 0, member = 0; uint32_t quest = 0; uint8_t message = 0; };
enum class LocalRealmState { Stopped, SinglePlayer, Hosting, Browsing, Connecting, Connected, Error };

/// A character this console saved in a realm directory: the slot whose
/// identity file owns it, and the player as last saved.
struct LocalSavedCharacter {
    uint8_t slot = 0;
    LocalRealmPlayer player;
    bool online = false;
};

class LocalRealm {
public:
    static constexpr uint16_t DefaultPort = 3725;
    static constexpr size_t MinPlayers = 2;
    static constexpr size_t DefaultPlayers = 8;
    static constexpr size_t MaxPlayers = 100;
    static constexpr uint8_t MaxCharacterSlots = 10;

    // The character screen's view of a save directory, without starting a
    // realm: every slot with an identity file that owns a saved player.
    static std::vector<LocalSavedCharacter> savedCharacters(const std::string& saveDirectory);
    // The lowest slot that owns no saved player, or -1 when all ten are taken.
    static int freeCharacterSlot(const std::string& saveDirectory);
    // Remove a slot's player from the realm save and forget its identity.
    static bool deleteSavedCharacter(const std::string& saveDirectory, uint8_t slot);
    /// 4.1905 the at-login customize / faction / race change of a saved character (AzerothCore's callbacks): the
    /// ResponseCode (0 RESPONSE_SUCCESS).
    static uint8_t changeSavedCharacter(const std::string& saveDirectory, uint8_t slot, const LocalCharacterChange& change,
                                        const LocalAreaResolver& areaAt = {});
    LocalRealm();
    ~LocalRealm();
    LocalRealm(const LocalRealm&) = delete;
    LocalRealm& operator=(const LocalRealm&) = delete;

    // A host and singleplayer share their saved realm. Each joining console keeps
    // its identity in profileDirectory; its character is saved on the host.
    bool loadContent(const std::string& path);
    bool loadCatalog(const std::string& directory);
    bool setStarterSpells(const std::vector<LocalSpellDefinition>& spells, const std::string& diagnostic);
    bool setPetSpellMetadataResolver(std::function<std::optional<bool>(uint32_t)> resolver);
    /// 4.1652 Map::GetHeight from the authority's loaded scene (local_ground_height.hpp). Allowed at any time: the
    /// sampler only reads the client's terrain and WMO floors, and an absent answer keeps the asked height.
    void setGroundSampler(LocalGroundSampler sampler);
    /// P20 Map::GetLiquidData for the creatures' swim state (local_liquid.hpp): the host's ADT liquid.
    void setLiquidSampler(LocalLiquidSampler sampler);
    /// World entry recovery (local_entry_recovery.hpp): the floor under a saved position from the client's map data
    /// (the grid height and the static floor, any map, without the scene). Set before start; kept across restarts.
    void setEntryFloorSampler(LocalGroundSampler sampler);
    /// What the last start (or relocation) corrected about the character, once; empty when nothing was.
    std::string takeEntryNotice();
    /// The world could not be entered at the character's position (map data missing, no floor after loading): relocate
    /// it as Player::RelocateToHomebind would (local_gameplay.hpp relocatePlayerToSafety) and save. Authority only.
    bool recoverLocalPosition(const LocalEntryPlaceFilter& acceptable, const std::string& reason);
    void setAreaResolver(LocalAreaResolver resolver); // 4.1863 runtime map data (local_map_area.hpp)
    float groundZ(uint32_t mapId, float x, float y, float z) const;
    /// 4.1659 the line-of-sight half of the same scene (LocalGameplay::setLineOfSightSampler).
    void setLineOfSightSampler(LocalLineOfSightSampler sampler);
    /// 4.1899 creature paths on the runtime navigation mesh (LocalGameplay::setPathSampler).
    void setPathSampler(LocalPathSampler sampler);
    /// 4.1896 the dynamic tree's models (LocalGameplay::setObjectLineOfSightSampler).
    void setObjectLineOfSightSampler(LocalObjectLineOfSightSampler sampler);
    bool setPetSpellSourceCatalog(const std::vector<LocalPetSpellSourceInfo>& rows);
    bool setGlyphContent(const LocalGlyphContent& glyphs); // 2.89, after setStarterSpells
    bool setItemLimitCategories(const std::vector<LocalItemLimitCategory>& rows); // 3.81 ItemLimitCategory.dbc
    bool setTotemCategories(const std::vector<LocalTotemCategory>& rows); // 3.82 TotemCategory.dbc
    bool setItemExtendedCosts(const std::vector<LocalItemExtendedCost>& rows); // 4.963 ItemExtendedCost.dbc
    // the ItemExtendedCost row the selected merchant asks for this item (FrameXML costs).
    std::optional<LocalItemExtendedCost> vendorExtendedCost(uint32_t itemId, uint64_t npcGuid, bool* goldToo = nullptr) const;
    // Supplied StableSlotPrices.dbc admission before start, not a purchase.
    bool setStableSlotPrices(const LocalStableSlotPrices& prices);
    std::optional<uint32_t> stableSlotPrice(uint32_t purchasedSlots) const;
    bool buyStableSlot(uint64_t stableMasterGuid);
    bool setAppearanceHidden(uint8_t hidden); // 4.1040 bit 0 helm, bit 1 cloak
    bool setOptOutOfLoot(bool pass); // 4.1041 CMSG_OPT_OUT_OF_LOOT
    bool setInstanceExtended(uint32_t mapId, bool extend, uint8_t difficulty = 0); // 4.1042 CMSG_SET_SAVED_INSTANCE_EXTEND (P16 its difficulty)
    bool respondInstanceLock(bool accept); // 4.1043 CMSG_INSTANCE_LOCK_RESPONSE
    bool setDungeonDifficulty(uint8_t difficulty); // 4.1047 CMSG_SET_DUNGEON_DIFFICULTY
    bool setRaidDifficulty(uint8_t difficulty); // 4.1051 MSG_SET_RAID_DIFFICULTY
    bool stablePet(uint64_t stableMasterGuid); // 4.1037 CMSG_STABLE_PET
    bool unstablePet(uint64_t stableMasterGuid, uint32_t petNumber); // 4.1037 CMSG_UNSTABLE_PET
    // Immediate authoritative local-owner projection. Guest transport is
    // separate; this never exposes a caller-selected saved character.
    bool stableOwnerView(uint64_t stableMasterGuid, uint32_t requestId, LocalStableOwnerView& out);
    bool requestStableOwner(uint64_t stableMasterGuid); // zero closes the subscription
    const LocalStableOwnerView& stableOwnerSnapshot() const;
    uint64_t stableOwnerRevision() const;
    bool destroyTotem(uint8_t slot); // 3.82 CMSG_TOTEM_DESTROYED, summon slot 1-4
    bool setAreaTriggers(const std::vector<LocalAreaTriggerVolume>& volumes);
    /// Install resolved original map/bracket/start-site profiles and NPC entry
    /// bindings before start. Missing tables never produce fabricated sites.
    bool setBattlegroundContent(std::vector<LocalBgProfile> profiles,
                               std::vector<LocalBgBattlemaster> battlemasters);
    bool joinBattleground(uint64_t npc, uint32_t profile, bool asGroup = false,
                          uint8_t arenaSize = 0, bool rated = false);
    bool leaveBattlegroundQueue(uint64_t expectedTicket);
    bool answerBattleground(uint64_t expectedMatch, bool accept);
    const LocalBgOwnerView& battlegroundView() const;
    LocalArenaScoreView arenaScoreView() const;
    LocalWsgView battlegroundObjectiveView() const;
    LocalAbView arathiBasinView() const;
    LocalEyView eyeOfTheStormView() const; // 4.904
    std::vector<std::pair<uint32_t,uint32_t>> outdoorWorldStates() const; // 4.927 outdoor PvP
    LocalAvView alteracValleyView() const; // 4.910
    LocalSaView strandOfTheAncientsView() const; // 4.944
    LocalIcView isleOfConquestView() const; // 4.950
    bool queryBattlegroundSpiritHealer(uint64_t guide);
    bool queueBattlegroundSpiritHeal(uint64_t guide);
    LocalBgSpiritView battlegroundSpiritView() const;
    bool combatActive(const LocalRealmPlayer& player) const;
    bool setHumanRatingRatios(std::vector<LocalHumanRatingRatio> rows);
    std::optional<float> humanResilienceBonus(const LocalRealmPlayer& player,unsigned school=0) const;
    const std::vector<LocalBgProfile>& battlegroundProfiles() const;
    /// Drawing aid for a currently reachable host-projected NPC, not queue authority.
    /// The actual join command revalidates service flags, faction and bindings.
    std::vector<uint32_t> battlegroundProfilesForNpc(uint64_t npc) const;
    bool setCharacterSlot(uint8_t slot);
    bool setFactionTemplates(const std::vector<LocalFactionTemplate>& rows,
                             const std::array<uint32_t, 12>& raceTemplates);
    bool setFactionReputationBases(const std::vector<LocalFactionReputationBase>& rows);
    /// Install the player's WotLK Holidays.dbc stage durations before start.
    /// Calendar events fail closed when a referenced row is unavailable.
    bool setHolidayCalendar(std::vector<LocalHolidayDefinition> holidays);
    bool setQuestFactionRewards(const std::array<int32_t,10>& gains,
                                const std::array<int32_t,10>& losses);
    bool setCharacterOptions(uint8_t race, uint8_t classId, uint8_t gender);
    // Appearance for a character this start creates (an existing slot keeps its own).
    bool setCharacterAppearance(uint8_t skin, uint8_t face, uint8_t hairStyle, uint8_t hairColor,
                                uint8_t facialHair, bool useFemaleModel);
    bool setRealmName(const std::string& name);
    /// Run playerbots on this realm. Must be set before it starts: the roster
    /// is built with the world, and bots that appeared mid-session would be
    /// characters nobody logged in.
    void setPlayerbots(bool enabled, size_t count = 10);
    /// Extra follow distance for companions (client setting, 0..10 yards).
    void setPlayerbotFollowExtra(float yards);
    [[nodiscard]] bool playerbotsEnabled() const;
    /// The unit this console has selected, for the next `.bot` chat command (`.bot invite` / `.bot attack` / `.bot role`
    /// act on it). The chat path sets it just before it sends a `.bot` line; nothing else reads it.
    void setChatSelection(uint64_t guid);
    /// Solo-Balance "in the style of Wrathnilla 2.1" (local_solo_balance.hpp): the options as the settings chose them
    /// (`player` is ignored - the realm fills it in). They take effect only while this realm runs single-player
    /// (LocalRealmState::SinglePlayer); hosting a LAN session or joining one keeps AzerothCore's rules whatever is set.
    /// The `.danger` chat command flips dangerousOverworld here; soloBalance() returns the options as they now stand.
    void setSoloBalance(const LocalSoloBalance& options);
    [[nodiscard]] LocalSoloBalance soloBalance() const;
    /// What the gameplay runs with now: the options with this console's character when single-player, else all off.
    [[nodiscard]] LocalSoloBalance effectiveSoloBalance() const;
    /// MaxPrimaryTradeSkill as the realm runs it now (11 under Solo-Balance's profession option, else 2).
    [[nodiscard]] size_t maxPrimaryProfessions() const;
    /// The auction house, as the interface needs to read it.
    const std::vector<LocalAuction>& auctions() const;
    /// 4.1887 the AuctionHouseId (2 Alliance, 6 Horde, 7 neutral) of the auctioneer with this guid, by its faction
    /// template (LocalGameplay::auctionHouseFor); the neutral house when the NPC is not in view.
    uint8_t auctionHouseFor(uint64_t npcGuid) const;
    /// Buy, bid and list. Host-authoritative like every other action here.
    bool buyoutAuction(uint32_t auctionId, uint64_t npcGuid = 0);
    bool bidAuction(uint32_t auctionId, uint32_t amount, uint64_t npcGuid = 0);
    bool listAuction(uint32_t itemId, uint16_t count);
    bool listAuction(uint32_t itemId, uint16_t count, uint32_t bid, uint32_t buyout, uint32_t minutes);
    bool listAuctionStacks(uint32_t itemId, uint16_t count, uint16_t stacks,
                           uint32_t bid, uint32_t buyout, uint32_t minutes, uint64_t npcGuid = 0);
    bool cancelAuction(uint32_t auctionId, uint64_t npcGuid = 0);
    std::vector<LocalMail> inbox() const;
    uint64_t mailRevision() const;
    uint64_t mailResultRevision() const;
    bool mailResultSuccess() const;
    bool mailAccess(uint64_t service) const;
    void requestMail(uint64_t service);
    bool sendMail(uint64_t service,const std::string& recipient,const std::string& subject,
                  const std::string& body,uint32_t money,uint32_t cod,const std::vector<LocalTradeItem>& items);
    bool mailAction(LocalAction action,uint64_t service,uint32_t mail,uint32_t slot=0);
    /// Create the ten level-80 test characters described by `specs` in a save
    /// directory and write them, then leave the realm stopped. Returns how many
    /// were created; a slot that already owns a character is never overwritten,
    /// and zero means nothing was written (see error()).
    ///
    /// The realm must already have its content, catalog and starter spells:
    /// the characters' spellbooks and pools are derived from them, not stored.
    size_t seedTestCharacters(const std::string& saveDirectory,
                              const std::vector<LocalTestCharacterSpec>& specs);
    bool startSinglePlayer(const std::string& saveDirectory, const std::string& name);
    bool startHost(const std::string& saveDirectory, const std::string& name,
                   uint16_t port = DefaultPort, size_t playerLimit = DefaultPlayers);
    bool joinHost(const std::string& ipv4, const std::string& profileDirectory,
                  const std::string& name, uint16_t port = DefaultPort);
    // Lobby credentials remain local; all character records and progress stay on
    // the selected host. Browsing never spawns an avatar or reserves a player slot.
    bool browseHost(const std::string& ipv4, const std::string& profileDirectory,
                    uint16_t port = DefaultPort, uint64_t expectedRealmId = 0);
    const std::vector<LocalSavedCharacter>& remoteCharacters() const;
    bool characterListReady() const;
    bool characterOperationPending() const;
    uint64_t characterListRevision() const;
    bool refreshRemoteCharacters();
    bool createRemoteCharacter(uint8_t slot, const std::string& name);
    bool deleteRemoteCharacter(uint8_t slot, uint64_t guid);
    bool changeRemoteCharacter(uint8_t slot, uint64_t guid, const LocalCharacterChange& change); // 4.1907
    std::optional<uint8_t> takeCharacterChangeResponse(); // 4.1907 the host's ResponseCode, once
    bool connectCharacter(uint8_t slot);
    void setWorldLoading(bool loading);
    /// Called only after the application confirms this exact loaded world.
    bool confirmWorldEntry(uint32_t map,uint32_t instance,uint32_t positionRevision);
    bool failBattlegroundEntry();
    // Pump from the main thread, including while connecting/loading. No worker
    // thread, blocking receive, DNS lookup, or unbounded per-frame packet loop.
    void update(float deltaTime);
    /// Report where this console's character is and how it is moving. The
    /// movement bits are kLocalMovementFalling/kLocalMovementInLiquid, taken
    /// from the client's own collision and water - the authority has neither -
    /// and are what let the host measure this character's falls. Omitting them
    /// reports a character that is never in the air, which takes no fall damage.
    bool setLocalPosition(uint32_t mapId, float x, float y, float z, float orientation,
                          uint8_t movement = 0);
    bool setLocalTransportOffset(uint32_t entry, float x, float y, float z, float heading);
    /// P20 LAN267 this client's MovementInfo input flags (kLocalMoveReportMask), pitch and jump count, reported with the
    /// position; the realm relays them to the other clients (UnitMovement) as AzerothCore's MSG_MOVE_* broadcasts do.
    void setLocalMovement(uint32_t moveFlags, float pitch, uint8_t jumpSerial);
    /// P20 LAN267 the movement state of another character or a creature around this console (UnitMovement): nullptr while it
    /// moves in the default way (running, unrooted, base speeds) or the realm has no fresh view for this place.
    const LocalUnitMovement* unitMovement(uint64_t guid) const;
    uint32_t unitMovementRevision() const;
    /// P20 LAN268 a creature's threat list around this console (ThreatLists; the host reads its authority): nullptr when the
    /// creature holds none (SMSG_THREAT_CLEAR) or the realm has no fresh view for this place.
    const LocalNpcThreatList* threatList(uint64_t npc) const;
    uint32_t threatListRevision() const;
    /// P20 LAN268 the combat log rows of the fights around this console since the last call (CombatLogs; the host reads its
    /// authority): what the reference's log packets in range carry beyond this console's own melee views.
    std::vector<LocalCombatLogRow> takeCombatLogRows();
    /// P20 LAN268 the authority's notices to this console since the last call (UnitNotices): SMSG_CANCEL_COMBAT,
    /// SMSG_CANCEL_AUTO_REPEAT, SMSG_FISH_ESCAPED, SMSG_BREAK_TARGET, SMSG_CLEAR_TARGET, SMSG_ENCHANTMENTLOG.
    std::vector<LocalUnitNotice> takeUnitNotices();
    bool attack(uint64_t targetGuid);
    bool stopAttack();
    bool castSpell(uint32_t spellId, uint64_t targetGuid);
    /// 4.366 the client's totem bar (action buttons 132-143), sent with a
    /// SPELL_EFFECT_CAST_BUTTON cast (Call of the Elements).
    void setMultiCastSpells(const std::array<uint32_t, 12>& spells);
    /// 4.369 a destination spell (Blizzard, Flare, Far Sight) at a ground point.
    bool castSpellAt(uint32_t spellId, float x, float y, float z);
    bool cancelStatAura(uint32_t spellId);
    bool cancelCast();
    bool cancelForm(uint32_t expectedSpell=0);
    // Retire this owner's controlled summon. Host-authoritative like every other
    // action; the expected GUID rejects a stale pet bar instead of dismissing
    // whatever was summoned after it.
    bool dismissPet(uint64_t expectedPet=0);
    bool sendPetAction(uint64_t expectedPet, uint32_t packedAction, uint64_t targetGuid = 0);
    bool setPetSpellAutocast(uint64_t expectedPet, uint32_t spellId, bool enabled);
    // Complete or skip this owner's first-world intro; persists with the hero.
    bool completeIntro();
    bool acceptQuest(uint32_t questId, uint64_t npcGuid);
    bool turnInQuest(uint32_t questId, uint64_t npcGuid, uint32_t rewardChoice = 0);
    bool abandonQuest(uint32_t questId);
    bool loot(uint64_t npcGuid);
    bool skin(uint64_t npcGuid); // 4.966 SPELL_EFFECT_SKINNING on a skinnable corpse
    bool equipItem(uint32_t itemId, uint8_t slot = 255);
    bool unequipItem(uint8_t slot);
    bool useItem(uint32_t itemId, uint64_t target = 0);
    // an item used on a worn weapon (a rogue poison): the main or the off hand.
    bool useItemOnWeapon(uint32_t itemId, bool offHand);
    // whether the item is used on a worn weapon rather than at a unit.
    bool itemTargetsWeapon(uint32_t itemId) const;
    // the hand a weapon item goes to when no hand was picked: the main hand,
    // unless it already carries this poison and an off-hand weapon is worn.
    bool itemPrefersOffHand(uint32_t itemId) const;
    // an item enchant spell's item (an armor kit, a sharpening stone, an
    // enchanting scroll): whether it enchants a worn item, the worn slots it
    // fits (bit per equipment slot), and the use at the slot picked.
    bool itemEnchantsGear(uint32_t itemId) const;
    uint32_t itemEnchantSlots(uint32_t itemId) const;
    bool useItemOnEquipment(uint32_t itemId, uint8_t slot);
    /// 4.206 a skeleton key: the first locked bag item its OPEN_LOCK opens (0: none).
    uint32_t itemKeyTarget(uint32_t itemId) const;
    bool itemOpensLocks(uint32_t itemId) const;
    bool useItemOnItem(uint32_t itemId, uint32_t targetItemId);
    bool salvageItem(uint32_t spellId, uint32_t itemId); // 4.868 Disenchant, Prospecting, Milling
    bool castFishing(uint32_t spellId, float x, float y, float z); // 4.869 the bobber's water point
    // CMSG_STANDSTATECHANGE: 0 stand, 1 sit, 3 sleep, 8 kneel.
    bool setStandState(uint8_t state);
    bool dismount();
    bool respawn(); // Compatibility action: release spirit, never instant revive.
    void setLocalZone(uint32_t zoneId);
    uint32_t localZone() const; // 4.857
    /// 2.78: the AreaTable id under the local player (the terrain's area; the
    /// zone is setLocalZone's). Drives the spell_area phases.
    void setLocalArea(uint32_t areaId);
    bool reclaimCorpse();
    bool spiritResurrect(uint64_t healer); // 4.872
    bool barberChair(uint64_t chair); // 4.874
    bool setTitle(uint32_t bit); // 4.878
    bool togglePvp(uint32_t mode=0); // 4.926 CMSG_TOGGLE_PVP: 0 toggles, 1 clears, 2 sets the wish
    bool alterAppearance(uint32_t hair, uint32_t color, uint32_t facial, uint32_t skin); // 4.874
    /// 4.34 Accept or decline the resurrection offered to the dead character.
    bool answerResurrect(bool accept);
    bool canReclaimCorpse() const;
    /// 4.167 Reincarnation: offered while dead, before the spirit is released.
    bool canSelfRes() const;
    bool selfRes();
    bool setGraveyards(const std::vector<LocalGraveyardSite>& sites);
    bool interact(uint64_t npcGuid);
    bool switchVehicleSeat(uint8_t seat);
    // gossip (LAN109).
    bool gossipSelect(uint64_t npcGuid,uint32_t menuId,uint32_t optionId);
    bool closeGossip();
    bool textEmote(uint32_t emoteId,uint64_t targetGuid);
    // 2.89: inscribe a glyph item into a socket of the active talent group (a
    // cast of the item's spell); empty a socket. Sockets count from zero.
    bool applyGlyph(uint32_t itemId, uint8_t socket);
    bool removeGlyph(uint8_t socket);
    bool gossipText(uint32_t textId,LocalGossipText& out) const;
    bool useVehicleAbility(uint8_t slot,uint64_t target=0);
    bool useVehicleAbilityAt(uint8_t slot,float x,float y,float z); // 4.1543 a destination ability's ground point
    bool movePossessed(float x, float y, float z, float orientation); // 4.375
    bool aimVehicle(float yaw,float pitch);
    std::vector<LocalVehicleProjectile> vehicleProjectiles() const;
    std::vector<LocalVehicleCast> vehicleCasts() const;
    /// Host-owned shared schedule state. A guest exposes only a complete,
    /// context-matched LAN snapshot and never advances it locally.
    std::vector<LocalWorldEventState> worldEventStates() const;
    bool worldEventActive(uint32_t eventId) const;
    /// 3.32: whether game_event `gameEvent`'s quest starters offer (host: its
    /// gameplay; guest: the world event deck).
    bool eventQuestsRun(uint32_t gameEvent) const;
    /// Recent dialogue visible to this player. A guest exposes it only while
    /// the complete LAN deck still matches its current world revision.
    std::vector<LocalScriptDialogue> scriptDialogues() const;
    // 2.41: the summoned game objects the viewer sees (its own map and
    // instance; a guest's deck) and their templates from the catalog.
    std::vector<LocalTransientObjectView> transientObjects() const;
    uint64_t transientObjectsRevision() const;
    bool objectTemplate(uint32_t entry, LocalObjectTemplate& result) const;
    uint64_t overwrittenScriptDialogues() const;
    bool cycleVehicleSeat(int direction);
    bool useGameObject(uint32_t objectId);
    /// 4.45 a summoned GAMEOBJECT_TYPE_SPELLCASTER (a mage's portal) the
    /// character can reach (GetInteractionDistance), nearest first, and its use.
    /// `objects` is transientObjects() when the caller already built it this frame (one build per frame).
    std::optional<LocalTransientObjectView> nearbySpellcasterObject(const std::vector<LocalTransientObjectView>* objects=nullptr) const;
    std::optional<LocalRealmNpc> nearbyTransientQuestgiver(const std::vector<LocalTransientObjectView>* objects=nullptr) const;
    bool useTransientObject(uint64_t guid, uint64_t selection = 0);
    bool answerSummon(bool accept); // 4.368 the pending Meeting Stone Summon
    std::optional<LocalTransientObjectView> nearbyBattlegroundFlag() const;
    bool useBattlegroundFlag(uint64_t guid);
    std::optional<LocalTransientObjectView> nearbyArathiBasinNode() const;
    bool useArathiBasinNode(uint64_t guid);
    /// GAMEOBJECT_TYPE_CHAIR: nearest free slot for the local character. The
    /// client applies the seat (position, facing, stand state) itself; chairs
    /// own no shared authority state.
    bool chairSeat(uint32_t objectId,LocalChairSeat& seat) const;
    const LocalGameObjectState* gameObjectState(uint32_t objectId) const;
    /// 2.71: whether this character emptied the catalog quest chest (the host
    /// knows; a LAN guest always sees it, and its use is answered by the host).
    bool questObjectDepleted(uint32_t objectId) const;
    /// 2.73: whether a catalog object stands now (its world event, if any, runs).
    bool questObjectPresent(const LocalGameObject& object) const;
    std::vector<LocalGameObjectState> gameObjectStates() const;
    std::vector<LocalGameObjectAnimation> takeGameObjectAnimations();
    /// P20 LAN267 the other characters' text emote animations since the last call (the host's own record, or what a guest
    /// received in PlayerEmotes); the presentation plays each as SMSG_EMOTE / UNIT_NPC_EMOTESTATE would.
    std::vector<LocalPlayerEmote> takePlayerEmotes();
    /// P20 LAN267 CMSG_INSPECT of another character: the host answers from its authority at once, a guest asks the host
    /// (InspectRequest) and inspectRevision() advances when the InspectReply arrives. False when the realm refuses
    /// (WorldSession::HandleInspectOpcode: no such character, farther than INSPECT_DISTANCE, or a valid attack target).
    bool requestInspect(uint64_t guid);
    /// P20 LAN267 the answers of the members this console's character shared a quest with, since the last call.
    std::vector<LocalQuestPushResult> takeQuestPushResults();
    std::optional<LocalInspectView> inspectView(uint64_t guid) const;
    uint32_t inspectRevision() const;
    /// P20 LAN267 CMSG_QUERY_INSPECT_ACHIEVEMENTS (WorldSession::HandleQueryInspectAchievements: the same reach and attack
    /// rule as the inspect): the host answers at once, a guest's InspectAchievementsReply pages arrive later and
    /// inspectAchievementsRevision() advances when the answer is complete.
    bool requestInspectAchievements(uint64_t guid);
    const LocalInspectAchievements* inspectAchievements(uint64_t guid) const;
    uint32_t inspectAchievementsRevision() const;
    const LocalGameObject* nearbyGameObject() const;
    bool enterVehicle(uint64_t vehicleGuid, uint8_t seat = 0);
    bool exitVehicle();
    bool enterPortal(uint32_t portalId, bool privateInstance = false);
    bool leaveInstance();
    // 2.97: an instance object's state in this character's instance (none before a guest's deck arrived).
    std::optional<LocalInstanceObjectState> instanceObjectState(uint32_t id) const;
    bool resetInstances(); // 2.96 Player::ResetInstances (non-raid instances of a solo player or a group leader)
    // Local parties are session membership, not saved instance/loot/XP rules.
    bool partyCommand(LocalPartyAction action, uint64_t target = 0, uint32_t inviteId = 0, uint64_t second = 0);
    uint64_t partyPlayerByName(const std::string& name) const;
    const LocalPartyView& partyView() const;
    uint64_t partyRevision() const;
    uint64_t partyRosterRevision() const;
    bool arenaTeamCommand(const LocalArenaTeamRequest& request);
    const LocalArenaTeamView& arenaTeamView() const;
    uint64_t arenaTeamRevision() const;
    bool requestArenaTeamRoster(uint32_t teamId); // Zero cancels the private roster subscription.
    const LocalArenaTeamRosterView& arenaTeamRosterView() const;
    uint64_t arenaTeamRosterRevision() const;
    bool sendChat(LocalChatChannel channel, const std::string& text, const std::string& target = "");
    std::vector<LocalChatLine> takeChatMessages();
    bool startReadyCheck();
    bool answerReadyCheck(uint32_t check, bool ready);
    const LocalReadyCheck& readyCheck() const;
    double readyTimeLeft() const;
    const LocalTrade& tradeView() const;
    const LocalDuel& duelView() const; // 4.850
    bool duelOpponent(uint64_t guid) const; // the local player's opponent of a duel in progress
    // the local player's guild and pending invitation, and guild commands (GuildCreate .. GuildDisband).
    const LocalGuildView& guildView() const;
    uint64_t guildRevision() const;
    bool guildCommand(LocalAction action,const std::string& text={});
    bool saveGuildEmblem(uint64_t designer,const std::array<uint8_t,5>& emblem); // 4.1071 MSG_SAVE_GUILD_EMBLEM
    bool guildBankCommand(LocalAction action,uint64_t vault,uint32_t amount=0,const std::string& text={}); // 4.860
    // the charters this player carries and the one offered to it; the charter commands (PetitionBuy ..
    // PetitionRename: `target` the petitioner or the player offered to, `id` the client index or the petition).
    const LocalPetitionView& petitionView() const;
    uint64_t petitionRevision() const;
    bool petitionCommand(LocalAction action,uint64_t target,uint32_t id,const std::string& text={});
    // the loot rolls this player is in; a vote; the leader's loot method.
    const std::vector<LocalLootRollView>& lootRolls() const;
    uint64_t lootRollRevision() const;
    bool lootRollVote(uint32_t roll,uint8_t vote);
    bool socketGems(uint32_t equipSlot,const std::array<uint32_t,3>& gems); // 4.863
    bool wrapItem(uint32_t paper,uint32_t item); // P13 CMSG_WRAP_ITEM: wrap the item in the paper (LocalAction::WrapItem)
    // the character's equipment sets (this client's own file)
    const std::vector<LocalEquipmentSet>& equipmentSets() const;
    uint64_t equipmentSetRevision() const;
    bool saveEquipmentSet(uint32_t index,const std::string& name,const std::string& icon,uint32_t ignoreMask);
    bool deleteEquipmentSet(uint32_t index);
    bool useEquipmentSet(uint32_t index);
    bool setLootMethod(uint8_t method,uint8_t threshold,uint64_t master=0);
    // MASTER_LOOT: the master looter's held items and candidates; CMSG_LOOT_MASTER_GIVE.
    const LocalMasterLootView& masterLoot() const;
    uint64_t masterLootRevision() const;
    bool giveMasterLoot(uint32_t id,uint64_t target);
    /// P20 LAN269 the loot window this console's character has open (Player::SendLoot's LootView: SMSG_LOOT_RESPONSE /
    /// LOOT_REMOVED / LOOT_CLEAR_MONEY / LOOT_RELEASE_RESPONSE) and its commands: CMSG_LOOT on a corpse, then
    /// CMSG_AUTOSTORE_LOOT_ITEM of a loot slot, CMSG_LOOT_MONEY and CMSG_LOOT_RELEASE of the open window. loot() stays the
    /// one-transaction auto loot of a whole corpse.
    const LocalLootWindowView& lootWindow() const;
    uint64_t lootWindowRevision() const;
    bool openLoot(uint64_t npc);
    /// P20 LAN270 the client's loot windows (LocalAction::LootWindows): every other loot source opens its Loot in this window.
    bool setLootWindows(bool on);
    bool lootSlot(uint8_t slot);
    bool lootMoney();
    bool releaseLoot();
    /// P20 LAN269 the Battlefield Manager's answers: CMSG_BATTLEFIELD_MGR_QUEUE_INVITE_RESPONSE / ENTRY_INVITE_RESPONSE / EXIT_REQUEST
    /// (LocalAction::BfQueueInviteResponse .. BfExitRequest) for a battle id.
    bool battlefieldAnswer(LocalAction action, uint32_t battleId, bool accept);
    bool setFactionFlag(uint32_t faction,uint16_t flag,bool on); // 4.1001 at war / inactive
    bool guildBankItem(LocalAction action,uint64_t vault,uint32_t item,uint32_t cell,uint32_t tabSlot,uint32_t count); // 4.861
    bool randomRoll(uint32_t low,uint32_t high); // 4.854
    bool raidMark(uint64_t target,uint8_t icon); // 4.855 icon 0-7, 8 clears
    bool duelAction(LocalAction action,uint32_t duel,uint64_t target=0);
    // the Dungeon Finder: a CMSG_LFG_* request (see LocalAction::LfgJoin) and the
    // SMSG_LFG_* records the realm keeps for this client, oldest first.
    bool lfgAction(LocalAction action,uint64_t target,uint32_t id,const std::string& dungeons={});
    /// 4.1900 ArenaSeasonMgr::RewardTeamsForTheSeason (`.arena season reward $brackets`, host only): the season's
    /// rewards over the ladder of the given brackets (2, 3, 5; empty for all combined).
    bool rewardArenaSeason(uint8_t season,const std::vector<uint8_t>& brackets,std::string& error);
    std::vector<LocalLfgPacketRecordView> lfgPackets(uint32_t after = 0) const;
    unsigned dungeonReturnSeconds() const;
    // the calendar: the body of a CMSG_CALENDAR_* request (LocalCalendarRequest), and the
    // SMSG_CALENDAR_* records the realm keeps for this client, oldest first.
    bool calendarRequest(uint8_t kind,const std::vector<uint8_t>& body);
    std::vector<LocalCalendarPacketRecordView> calendarPackets() const;
    // P20 the GM ticket queue: the body of a CMSG_GMTICKET_* request (LocalTicketRequest), and the SMSG_GMTICKET_* records
    // for this client (LocalTicketPacket kinds; the host's own, or the ones a guest received), oldest first.
    bool ticketRequest(uint8_t kind,const std::vector<uint8_t>& body);
    std::vector<LocalCalendarPacketRecordView> ticketPackets() const;
    uint64_t socialRevision() const;
    bool tradeAction(LocalAction action,uint32_t trade,uint32_t revision,uint64_t value=0,
                     uint32_t bag=0,uint32_t slot=0,uint32_t expectedItem=0,uint16_t expectedCount=0);
    bool changeIgnore(const std::string& name,bool add);
    const std::vector<std::string>& ignoredNames() const;
    // the character's friends list (saved per character slot) and who of it is connected now.
    const std::vector<LocalFriend>& friendList() const;
    bool changeFriend(const std::string& name,bool add,const std::string& note="");
    bool setFriendNote(const std::string& name,const std::string& note);
    const LocalRealmPlayer* onlinePlayerNamed(const std::string& name) const;
    /// 4.1881 SocialMgr::GetFriendInfo for a friends-list name: online (zone, level, class) only when of this team.
    LocalFriendInfo friendInfo(const std::string& name) const;
    bool isIgnored(const std::string& name) const;
    std::vector<LocalRealmPortal> availablePortals() const;

    // --- Instances ----------------------------------------------------------
    /// Install the client's own Map.dbc rows, so a dungeon or raid the world
    /// catalog never carried is still recognised as one. Additive: without them
    /// the catalog decides exactly as it did before.
    bool setClientMaps(std::vector<LocalMapDefinition> maps);
    bool setGameObjectDisplayBounds(std::vector<LocalGameObjectDisplayBounds> rows);
    bool setWsgSpellMetadata(const std::array<LocalWsgSpellMetadata,5>& rows);
    bool setArenaAllowedEnchantments(const std::vector<uint32_t>& rows);
    const std::array<LocalWsgSpellMetadata,5>& wsgSpellMetadata() const;
    const std::vector<LocalMapDefinition>& clientMaps() const;
    const LocalMapDefinition* clientMap(uint32_t mapId) const;
    /// Which instances this realm currently holds, so the interface can show a
    /// character what they are saved to.
    const std::vector<LocalInstanceState>& instances() const;
    /// 4.1060 Player::SendRaidInfo: the local player's permanent binds (a guest's from its authority).
    std::vector<LocalInstanceLockView> instanceLocks() const;

    // --- Merchants, repair and trainers -------------------------------------
    /// Install the client's SkillLine.dbc rows. Only professions and secondary
    /// skills are kept; without them the documented built-in fourteen stand.
    bool setSkillLines(const std::vector<LocalSkillLine>& lines);
    const std::vector<LocalSkillLine>& skillLines() const;
    /// The merchant, blacksmith, trainer or innkeeper the player is standing
    /// at, or nullptr. Each is the same eight-yard reach as any conversation.
    const LocalRealmNpc* nearbyBanker(uint64_t npcGuid = 0) const;
    const LocalRealmNpc* nearbyVendor(uint64_t npcGuid = 0) const;
    const LocalRealmNpc* nearbyRepairer(uint64_t npcGuid = 0) const;
    const LocalRealmNpc* nearbyClassTrainer() const;
    const LocalRealmNpc* nearbyProfessionTrainer() const;
    const LocalRealmNpc* nearbyInnkeeper() const;
    /// What that merchant sells, and what a stack costs either way. Prices come
    /// from the item's own catalog value; see local_services.hpp.
    std::vector<uint32_t> vendorStock(uint64_t npcGuid = 0) const;
    int32_t vendorRemaining(uint32_t itemId, uint64_t npcGuid = 0) const;
    // Select/refresh one merchant's authority-owned stock and owner buyback.
    // Passing zero closes the subscription; no background all-world stock feed.
    void refreshMerchant(uint64_t npcGuid);
    std::vector<LocalMerchantBuyback> vendorBuyback(uint64_t npcGuid = 0) const;
    bool buybackItem(uint32_t entryId, uint64_t npcGuid = 0);
    uint32_t vendorBuyPrice(uint32_t itemId, uint16_t count) const;
    uint32_t vendorSellPrice(uint32_t itemId, uint16_t count) const;
    /// Abilities the nearby class trainer can teach this character right now.
    std::vector<uint32_t> trainableSpells(uint64_t npcGuid = 0) const;
    // what the profession trainer offers (LocalGameplay::trainerRecipeOffers / trainerRankOffer).
    std::vector<LocalGameplay::TrainerRecipeOffer> trainerRecipeOffers(uint64_t npcGuid = 0) const;
    std::vector<LocalGameplay::TrainerSpellOffer> trainerSpellOffers(uint64_t npcGuid = 0) const; // 3.39
    uint32_t flightCost(uint64_t npcGuid, uint32_t routeCost) const; // 4.1010
    std::optional<LocalGameplay::TrainerRankOffer> trainerRankOffer(uint64_t npcGuid, uint32_t skill) const;
    /// Host-authoritative like every other action here: each sends a command
    /// and the authority finds the NPC the player is standing at.
    /// 4.976 CMSG_DESTROYITEM of a backpack cell (1-24), `count` of the expected stack.
    bool destroyBackpackItem(uint32_t cell, uint16_t count, LocalItemStack expected);
    bool sellToVendor(uint32_t itemId, uint16_t count, uint64_t npcGuid = 0);
    bool buyFromVendor(uint32_t itemId, uint16_t count, uint64_t npcGuid = 0);
    bool repairEquipment(uint64_t npcGuid = 0, uint32_t which = 0); // 4.976 0 all, 1-19 worn slot, 101-260 backpack and bag cells
    bool equipBag(uint32_t cell, uint32_t bagSlot);    // 4.1004 cell 1-160 into bag slot 0-3
    bool pushQuest(uint32_t quest);                    // 4.1005 QuestLogPushQuest
    bool buyBankSlot(uint64_t banker);                 // 4.1006 PurchaseSlot
    bool equipBankBag(uint32_t cell, uint32_t bankBagSlot, uint64_t banker);   // 4.1006 cell 1-160 into bank bag slot 0-6
    bool unequipBankBag(uint32_t bankBagSlot, uint32_t cell, uint64_t banker); // 4.1006 bank bag slot 0-6 into cell 1-160 (0: any)
    bool answerQuestShare(uint32_t quest, bool accept); // 4.1005 the shared quest's Accept / Decline
    /// P20 CMSG_LOGOUT_REQUEST / CMSG_LOGOUT_CANCEL: the realm answers in the character's logout state (localPlayer()'s
    /// logoutSerial / logoutPhase / logoutResult / logoutFlags), which the client turns into SMSG_LOGOUT_RESPONSE,
    /// SMSG_LOGOUT_COMPLETE and SMSG_LOGOUT_CANCEL_ACK (GameHandler::updateLocalLogout).
    bool requestLogout();
    bool cancelLogout();
    bool unequipBag(uint32_t bagSlot, uint32_t cell);  // 4.1004 bag slot 0-3 into cell 1-160 (0: the first free one)
    bool learnSpell(uint32_t spellId, uint64_t npcGuid = 0);
    bool learnTalent(uint32_t id,uint32_t rank);
    bool learnPetTalent(uint64_t pet,uint32_t id,uint32_t rank); // 4.382
    bool resetTalents();
    bool renamePet(uint64_t pet, const std::string& name); // 4.1020 CMSG_PET_RENAME
    bool abandonPet(uint64_t pet); // 4.1037 CMSG_PET_ABANDON
    bool cancelTempEnchant(uint8_t hand); // 4.1024 CMSG_CANCEL_TEMP_ENCHANTMENT
    bool reportPvpAfk(uint64_t guid); // 4.1028 CMSG_REPORT_PVP_AFK
    bool trainRiding(uint16_t rank, uint64_t npcGuid);
    bool discoverTaxi(uint64_t npcGuid);
    bool depositBankItem(uint32_t itemId, uint16_t count, uint64_t npcGuid);
    bool depositBankFromSlot(uint32_t bagSlot, uint16_t count, LocalItemStack expectedSource, uint64_t npcGuid);
    bool depositBankSlot(uint32_t bagSlot, uint32_t bankSlot, uint16_t count,
                         LocalItemStack expectedSource, LocalItemStack expectedDestination, uint64_t npcGuid);
    bool withdrawBankItem(uint32_t slot, uint16_t count, uint32_t expectedItem, uint64_t npcGuid, uint16_t expectedCount = 0);
    bool moveBankItem(uint32_t sourceSlot, uint32_t destinationSlot, uint16_t count,
                      LocalItemStack expectedSource, LocalItemStack expectedDestination, uint64_t npcGuid);
    bool craftRecipe(uint32_t recipeId, uint32_t count = 1);
    bool craftEnchant(uint32_t recipeId, uint32_t slot); // 4.983 an enchanter's recipe at worn slot 1-19
    bool moveBackpackItem(uint32_t source,uint32_t destination,uint16_t count,LocalItemStack expectedSource,LocalItemStack expectedDestination,uint64_t banker=0,bool fromBank=false);
    bool unlearnProfession(uint32_t skillId);
    bool learnRecipe(uint32_t recipeId, uint64_t npcGuid = 0);
    bool learnProfession(uint32_t skillId, uint64_t npcGuid = 0);
    bool trainProfessionRank(uint32_t skillId, uint64_t npcGuid = 0);
    bool setHome(uint64_t npcGuid = 0);
    bool returnHome();
    bool hearthAndResurrect(); // 4.1665 CMSG_HEARTH_AND_RESURRECT: Wintergrasp to the homebind

    // --- Travel -----------------------------------------------------------
    /// Install the taxi rows read from the player's client DBCs. Without them
    /// there are no flights and no transports - not invented ones.
    bool setTravelNetwork(std::vector<LocalTaxiNode> nodes,
                          std::vector<LocalTaxiPath> paths,
                          std::vector<LocalTaxiWaypoint> waypoints);
    const LocalTravelNetwork& travel() const;
    /// Where every transport is, as of the last authority tick. A LAN guest
    /// gets these from the same deterministic schedule rather than over the
    /// wire, so a hull never lags the host by a round trip.
    const std::vector<LocalTransportState>& transports() const;
    /// The flight master the player is standing at, or nullptr.
    const LocalRealmNpc* nearbyFlightMaster() const;
    /// Nodes that flight master can sell a flight to, already filtered by what
    /// this character has discovered.
    std::vector<uint32_t> flightDestinations() const;
    /// Buy and board a flight to a node. The host validates it either way.
    bool takeFlight(uint32_t destinationNode);
    /// Board or leave a transport the player is standing on.
    bool boardTransport(uint32_t transportEntry);
    bool leaveTransport();
    std::vector<LocalQuestDefinition> questsForNpc(uint32_t entry) const;
    /// 2.71: a dialogue partner by guid - a creature, or a quest-giver
    /// gameobject presented as a stationary friendly contact (its entry is
    /// the object's; localQuestOffered compares giverObject / turnInObject).
    bool dialogueTarget(uint64_t guid, LocalRealmNpc& result) const;
    /// The quests of a dialogue partner (questsForNpc, or the object's lists).
    std::vector<LocalQuestDefinition> questsFor(const LocalRealmNpc& partner) const;
    const std::vector<LocalRealmNpc>& npcs() const;
    /// The owned creatures on this character's map and instance: the authority's
    /// own roster, or the replicated copy a guest received.
    const std::vector<LocalRealmPet>& pets() const;
    const LocalWorldContent& content() const;
    const std::string& actionStatus() const;
    uint64_t actionStatusRevision() const;
    bool save();
    void stop();

    LocalRealmState state() const;
    bool ready() const;
    bool isHost() const;
    const LocalRealmPlayer* localPlayer() const;
    const std::vector<LocalRealmPlayer>& players() const;
    const std::string& error() const;
    const std::string& status() const;
    uint16_t port() const;
    size_t playerLimit() const; // Total connected consoles, including the host.
    float worldTimeHours() const; // Host-synchronized, advances between snapshots.

private:
    bool command(const LocalRealmCommand& command);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace wowee::game
