#include "game/local_stat_auras.hpp"
#include "game/game_utils.hpp" // P20 LAN272 isActiveExpansion
#include "game/local_unit_movement_speeds.hpp" // P20
#include "game/local_spell_mod_table.hpp" // P20 SMSG_SET_FLAT/PCT_SPELL_MODIFIER
#include "core/collision_height.hpp" // P20 Unit::GetCollisionHeight
#include "game/local_npc_auras.hpp"
#include "game/local_forms.hpp"
#include "game/local_outdoor_pvp.hpp" // 4.927
#include "game/local_transform.hpp"
#include "game/local_feral_talents.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_bonus.hpp"
#include "game/local_regeneration_rates.hpp"
#include "game/combat_handler.hpp"
#include "game/inventory_handler.hpp" // P20 LAN269 the loot window
#include "game/local_realm.hpp"
#include "game/local_pvp_presentation.hpp"
#include "game/protocol_constants.hpp"
#include "addons/local_vehicle_api.hpp"
#include "game/local_threat_view.hpp"
#include "game/local_npc_spirit_flags.hpp"
#include "game/local_bg_spirit_channel.hpp"
#include "game/local_bg_spirit_channel_fields.hpp"
#include "game/local_action_spell_ranks.hpp"
#include <chrono>
#include "game/local_aura_presentation.hpp"
#include "game/local_wsg_aura.hpp"
#include "game/local_arathi_basin_snapshot.hpp"
#include "game/local_eye_of_the_storm_snapshot.hpp"
#include "game/local_alterac_valley_snapshot.hpp"
#include "game/local_strand_of_the_ancients_snapshot.hpp"
#include "game/local_isle_of_conquest_snapshot.hpp"
#include "game/local_ui_spell_metadata.hpp"
#include "game/game_handler.hpp"
#include "game/weather_state.hpp"
#include "game/entity_controller.hpp"
#include "game/local_gameplay.hpp"
#include "game/local_mount.hpp"
#include "game/movement_handler.hpp"
#include "game/local_character_visuals.hpp"
#include "game/local_barber.hpp"
#include "game/packed_time.hpp"
#include "game/local_quest_pois.hpp"
#include "game/local_heroic.hpp"
#include "game/local_creature_addons.hpp"
#include "game/local_creature_equipment.hpp"
#include "game/social_handler.hpp"
#include "audio/audio_coordinator.hpp"
#include "audio/ui_sound_manager.hpp"
#include <ctime>
#include "pipeline/asset_manager.hpp"
#include "core/coordinates.hpp"
#include "core/logger.hpp"
#include "audio/audio_coordinator.hpp"
#include "audio/npc_voice_manager.hpp"
#include "audio/combat_sound_manager.hpp"
#include "audio/activity_sound_manager.hpp"
#include "audio/spell_sound_manager.hpp"
#include "audio/ui_sound_manager.hpp"
#include "rendering/renderer.hpp"
#include "rendering/camera_controller.hpp"
#include "rendering/post_process_pipeline.hpp"
#include "rendering/animation_controller.hpp"
#include "rendering/spell_visual_system.hpp"
#include "game/glyph_sockets.hpp"
#include <algorithm>

namespace wowee::game {

void GameHandler::closeLocalBattlemaster() {
    localBgBattlemasterGuid_ = 0; localBgRequestedProfile_ = 0;
}

uint64_t GameHandler::getLocalBattlemasterGuid() const {
    const auto* realm = localServiceRealm();
    if (!realm || !localBgBattlemasterGuid_ ||
        realm->battlegroundProfilesForNpc(localBgBattlemasterGuid_).empty()) return 0;
    return localBgBattlemasterGuid_;
}

bool GameHandler::openLocalBattlemaster(uint64_t guid) {
    const auto* realm = localServiceRealm();
    if (!realm) return false;
    const auto allowed = realm->battlegroundProfilesForNpc(guid);
    for (const auto& profile : realm->battlegroundProfiles()) {
        if (std::find(allowed.begin(),allowed.end(),profile.id)==allowed.end()) continue;
        localBgBattlemasterGuid_ = guid; localBgRequestedProfile_ = profile.id;
        getBattlemasterInfo(profile.id); getAvailableBgs();
        // Populate the selected metadata and NPC context before synchronous Lua queries.
        if (addonEventCallback_) addonEventCallback_("BATTLEFIELDS_SHOW", {});
        return true;
    }
    return false;
}

bool GameHandler::isLocalBattlemasterArena() const {
    const auto* realm=localServiceRealm();
    const auto guid=getLocalBattlemasterGuid();
    if(!realm || !guid)return false;
    const auto offered=realm->battlegroundProfilesForNpc(guid);
    for(const auto& profile:realm->battlegroundProfiles())
        if(profile.id==localBgRequestedProfile_ && profile.arena &&
           std::find(offered.begin(),offered.end(),profile.id)!=offered.end())return true;
    return false;
}

bool GameHandler::refreshLocalBattlegroundQueues() const {
    const auto* realm = localServiceRealm();
    if (!realm) return false;
    const auto& view = realm->battlegroundView();
    if (localBgUiOwner_ != view.owner) {
        localBgUiOwner_ = view.owner; localBgUiTickets_.fill(0); localBgUiQueues_ = {};
    }
    for (size_t slot = 0; slot < 3; ++slot) {
        if (!std::any_of(view.slots.begin(), view.slots.end(), [&](const auto& q) { return q.ticket == localBgUiTickets_[slot]; }))
            localBgUiTickets_[slot] = 0;
        localBgUiQueues_[slot] = {}; localBgUiQueues_[slot].queueSlot = uint32_t(slot);
    }
    for (const auto& source : view.slots) {
        auto it = std::find(localBgUiTickets_.begin(), localBgUiTickets_.end(), source.ticket);
        if (it == localBgUiTickets_.end()) {
            it = std::find(localBgUiTickets_.begin(), localBgUiTickets_.end(), 0);
            if (it == localBgUiTickets_.end()) continue;
            *it = source.ticket;
        }
        const size_t slot = size_t(it - localBgUiTickets_.begin());
        auto& q = localBgUiQueues_[slot]; q.bgTypeId = source.profile; q.arenaType = source.arenaSize;
        // UI protocol has queue1/invite2/in-progress3. Host lifecycle retains
        // preparation/active/finished as distinct phases in its own message.
        q.statusId = source.phase < 3 ? source.phase : 3; q.isRated = source.rated;
        q.inviteTimeout = source.phase == 2 ? (source.remainingMs + 999) / 1000 : 0;
        q.inviteReceivedTime = std::chrono::steady_clock::now();
        for (const auto& p : realm->battlegroundProfiles()) if (p.id == source.profile && source.bracket < p.brackets.size()) {
            q.minLevel = p.brackets[source.bracket].minLevel; q.maxLevel = p.brackets[source.bracket].maxLevel;
        }
        const auto name = battlemasterList_.find(source.profile);
        if (name != battlemasterList_.end()) q.bgName = name->second.name;
        else if (const auto* map = realm->clientMap(source.map)) q.bgName = map->name;
        q.instanceId=source.instanceId; // host-reserved world, not match token
    }
    return true;
}

void GameHandler::setLocalCharacterList(std::vector<Character> list) {
    characters = std::move(list);
}
// the local Dungeon Finder: the realm's SMSG_LFG_* records go to the same
// handlers a server's packets reach, in the order the realm wrote them.
void GameHandler::updateLocalLfgClientEvents() {
    auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;
    if(!realm)return;
    const auto records=realm->lfgPackets(localLfgLastSerial_);
    if(records.empty())return;
    if(records.back().serial<localLfgLastSerial_)localLfgLastSerial_=0;   // a new realm session
    static constexpr Opcode kOpcodes[]={Opcode::SMSG_LFG_JOIN_RESULT,Opcode::SMSG_LFG_UPDATE_PLAYER,Opcode::SMSG_LFG_UPDATE_PARTY,
        Opcode::SMSG_LFG_ROLE_CHOSEN,Opcode::SMSG_LFG_ROLE_CHECK_UPDATE,Opcode::SMSG_LFG_QUEUE_STATUS,Opcode::SMSG_LFG_PROPOSAL_UPDATE,
        Opcode::SMSG_LFG_BOOT_PROPOSAL_UPDATE,Opcode::SMSG_LFG_PLAYER_REWARD,Opcode::SMSG_LFG_TELEPORT_DENIED,
        Opcode::SMSG_LFG_OFFER_CONTINUE,Opcode::SMSG_LFG_PLAYER_INFO,Opcode::SMSG_UPDATE_LFG_LIST, // 4.1898 the raid browser's list
        Opcode::SMSG_LFG_PARTY_INFO,Opcode::SMSG_LFG_UPDATE_SEARCH}; // P20 LAN268 the party's locks, the search ended at logout
    static_assert(std::size(kOpcodes)==size_t(LocalLfgPacket::UpdateSearch));
    for(const auto& record:records) {
        if(record.serial<=localLfgLastSerial_||!validLocalLfgPacket(record.kind))continue;
        localLfgLastSerial_=record.serial;
        const auto op=kOpcodes[record.kind-1];
        const auto handler=dispatchTable_.find(op);
        if(handler==dispatchTable_.end())continue;
        network::Packet packet(uint16_t(0),record.bytes);
        handler->second(packet);
    }
}
// the local calendar: requests go to the realm, and its SMSG_CALENDAR_*
// records reach the same handlers a server's packets do, in order.
bool GameHandler::sendLocalCalendarRequest(uint8_t kind,const std::vector<uint8_t>& body) {
    auto* realm=localServiceRealm();
    if(!realm)return false;
    if(!realm->calendarRequest(kind,body))LOG_WARNING("local calendar request ",unsigned(kind)," was not queued");
    return true;
}
// P20 the local GM ticket queue: requests go to the realm, its SMSG_GMTICKET_* records reach the packet handlers in order.
bool GameHandler::sendLocalTicketRequest(uint8_t kind,const std::vector<uint8_t>& body) {
    auto* realm=localServiceRealm();
    if(!realm||getSocket())return false;
    if(!realm->ticketRequest(kind,body))LOG_WARNING("local ticket request ",unsigned(kind)," was not queued");
    return true;
}
void GameHandler::updateLocalTicketClientEvents() {
    auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;
    if(!realm)return;
    const auto records=realm->ticketPackets();
    if(records.empty())return;
    if(records.back().serial<localTicketLastSerial_)localTicketLastSerial_=0;   // a new realm session
    static constexpr Opcode kOpcodes[]={Opcode::SMSG_GMTICKET_CREATE,Opcode::SMSG_GMTICKET_UPDATETEXT,Opcode::SMSG_GMTICKET_DELETETICKET,
        Opcode::SMSG_GMTICKET_GETTICKET,Opcode::SMSG_GMTICKET_SYSTEMSTATUS,Opcode::SMSG_COMPLAIN_RESULT,
        Opcode::SMSG_GMRESPONSE_STATUS_UPDATE};
    static_assert(std::size(kOpcodes)==size_t(LocalTicketPacket::ResponseStatus));
    for(const auto& record:records) {
        if(record.serial<=localTicketLastSerial_||!validLocalTicketPacket(record.kind))continue;
        localTicketLastSerial_=record.serial;
        const auto handler=dispatchTable_.find(kOpcodes[record.kind-1]);
        if(handler==dispatchTable_.end())continue;
        network::Packet packet(uint16_t(0),record.bytes);
        handler->second(packet);
    }
}
void GameHandler::updateLocalCalendarClientEvents() {
    auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;
    if(!realm)return;
    const auto records=realm->calendarPackets();
    if(records.empty())return;
    if(records.back().serial<localCalendarLastSerial_)localCalendarLastSerial_=0;   // a new realm session
    static constexpr Opcode kOpcodes[]={Opcode::SMSG_CALENDAR_SEND_CALENDAR,Opcode::SMSG_CALENDAR_SEND_EVENT,
        Opcode::SMSG_CALENDAR_EVENT_INVITE,Opcode::SMSG_CALENDAR_EVENT_INVITE_ALERT,Opcode::SMSG_CALENDAR_EVENT_INVITE_REMOVED,
        Opcode::SMSG_CALENDAR_EVENT_INVITE_REMOVED_ALERT,Opcode::SMSG_CALENDAR_EVENT_STATUS,Opcode::SMSG_CALENDAR_EVENT_UPDATED_ALERT,
        Opcode::SMSG_CALENDAR_EVENT_REMOVED_ALERT,Opcode::SMSG_CALENDAR_EVENT_MODERATOR_STATUS_ALERT,Opcode::SMSG_CALENDAR_COMMAND_RESULT,
        Opcode::SMSG_CALENDAR_CLEAR_PENDING_ACTION,Opcode::SMSG_CALENDAR_SEND_NUM_PENDING,Opcode::SMSG_CALENDAR_FILTER_GUILD,
        Opcode::SMSG_CALENDAR_ARENA_TEAM,Opcode::SMSG_CALENDAR_RAID_LOCKOUT_ADDED,Opcode::SMSG_CALENDAR_RAID_LOCKOUT_REMOVED,
        Opcode::SMSG_CALENDAR_RAID_LOCKOUT_UPDATED};
    static_assert(std::size(kOpcodes)==size_t(LocalCalendarPacket::RaidLockoutUpdated));
    for(const auto& record:records) {
        if(record.serial<=localCalendarLastSerial_||!validLocalCalendarPacket(record.kind))continue;
        localCalendarLastSerial_=record.serial;
        const auto handler=dispatchTable_.find(kOpcodes[record.kind-1]);
        if(handler==dispatchTable_.end())continue;
        network::Packet packet(uint16_t(0),record.bytes);
        handler->second(packet);
    }
}
void GameHandler::updateLocalBattlegroundClientEvents() {
    updateLocalWsgWorldStateEvents();
    const auto* realm = localServiceRealm();
    if (!realm) {
        localBgEventRevision_ = UINT64_MAX; localBgEventOwner_ = 0;localArenaScoreEventView_={};localArenaScoreboard_={};
        if(localBgSpiritEventGuid_) {
            localBgSpiritEventGuid_=0;localBgSpiritEventPosition_=0;
            areaSpiritHealerGuid_=0;areaSpiritHealerSeconds_=0;
            if(addonEventCallback_)addonEventCallback_("AREA_SPIRIT_HEALER_OUT_OF_RANGE",{});
        }
        return;
    }
    const auto& bg = realm->battlegroundView();
    if (localBgEventOwner_ != bg.owner || localBgEventRevision_ != bg.revision) {
        localBgEventOwner_ = bg.owner; localBgEventRevision_ = bg.revision;
        // Populate before the synchronous Lua event queries GetBattlefieldStatus.
        refreshLocalBattlegroundQueues();
        if (addonEventCallback_) addonEventCallback_("UPDATE_BATTLEFIELD_STATUS", {});
    }
    const auto score=realm->arenaScoreView();
    if(score!=localArenaScoreEventView_) {
        localArenaScoreEventView_=score;(void)getBgScoreboard();
        if(addonEventCallback_)addonEventCallback_("UPDATE_BATTLEFIELD_SCORE",{});
    }
    const auto spirit=realm->battlegroundSpiritView();
    if(spirit.match) {
        areaSpiritHealerGuid_=spirit.guide;areaSpiritHealerSeconds_=float(spirit.remainingMs)/1000.f;
        if(localBgSpiritEventGuid_!=spirit.guide||localBgSpiritEventPosition_!=spirit.positionRevision) {
            // Populate first: FrameXML synchronously queries time and can
            // explicitly queue through AcceptAreaSpiritHeal from this event.
            localBgSpiritEventGuid_=spirit.guide;localBgSpiritEventPosition_=spirit.positionRevision;
            if(addonEventCallback_)addonEventCallback_("AREA_SPIRIT_HEALER_IN_RANGE",{});
        }
    } else if(localBgSpiritEventGuid_) {
        localBgSpiritEventGuid_=0;localBgSpiritEventPosition_=0;
        areaSpiritHealerGuid_=0;areaSpiritHealerSeconds_=0;
        if(addonEventCallback_)addonEventCallback_("AREA_SPIRIT_HEALER_OUT_OF_RANGE",{});
    }
}

void GameHandler::updateLocalArenaTeamClientEvents() {
    auto* realm=localServiceRealm();
    if(!realm||!realm->ready()||!realm->localPlayer()) {
        localArenaTeamEventRevision_=UINT64_MAX;localArenaTeamEventOwner_=0;
        localArenaRosterEventRevision_=UINT64_MAX;localArenaRosterEventOwner_=0;
        localArenaTeamEventView_={};localArenaTeamStats_.clear();
        localArenaTeamStatsRevision_=UINT64_MAX;localArenaTeamStatsRealm_=nullptr;
        localArenaTeamRoster_={};localArenaTeamRosterRevision_=UINT64_MAX;localArenaTeamRosterRealm_=nullptr;
        return;
    }
    const auto& view=realm->arenaTeamView();
    const auto revision=realm->arenaTeamRevision();
    if(localArenaTeamEventOwner_!=view.owner||localArenaTeamEventRevision_!=revision) {
        const auto previous=localArenaTeamEventView_;
        localArenaTeamEventOwner_=view.owner;localArenaTeamEventRevision_=revision;
        localArenaTeamEventView_=view;
        // Populate synchronously queried getters before waking FrameXML.
        (void)getArenaTeamStats();
        if(addonEventCallback_)addonEventCallback_("ARENA_TEAM_UPDATE",{});
        for(const auto& invite:view.invitations) {
            const auto old=std::find_if(previous.invitations.begin(),previous.invitations.end(),[&](const auto& item){return item.id==invite.id;});
            if(old==previous.invitations.end())
                addSystemChatMessage(invite.fromName+" has invited you to join a "+std::to_string(invite.type)+"v"+
                    std::to_string(invite.type)+" Arena team.");
        }
    }
    const auto rosterRevision=realm->arenaTeamRosterRevision();
    if(localArenaRosterEventOwner_!=view.owner||localArenaRosterEventRevision_!=rosterRevision) {
        localArenaRosterEventOwner_=view.owner;localArenaRosterEventRevision_=rosterRevision;
        (void)getArenaTeamRoster(realm->arenaTeamRosterView().teamId);
        if(addonEventCallback_)addonEventCallback_("ARENA_TEAM_ROSTER_UPDATE",{});
    }
}

bool GameHandler::refreshLocalWsgWorldStates() const {
    const auto* realm=localServiceRealm();
    if(!realm){localWsgWorldStates_.clear();localWsgWorldStateMap_=0;localWsgRemainingMs_.reset();return false;}
    const auto ab=realm->arathiBasinView();
    if(ab.match) {
        localWsgWorldStates_=localAbWorldStates(ab);
        localWsgWorldStateMap_=localWsgWorldStates_.empty()?0:kLocalArathiBasinMap;
        localWsgRemainingMs_.reset();
        return true;
    }
    // Isle of Conquest: reinforcements, gates and banners of BattlegroundIC.
    const auto ic=realm->isleOfConquestView();
    if(ic.match) {
        localWsgWorldStates_=localIcWorldStates(ic);
        localWsgWorldStateMap_=localWsgWorldStates_.empty()?0:kLocalIsleOfConquestMap;
        localWsgRemainingMs_.reset();
        return true;
    }
    // Strand of the Ancients: gates, graveyards, attackers and the round timer of BattlegroundSA.
    const auto sa=realm->strandOfTheAncientsView();
    if(sa.match) {
        localWsgWorldStates_=localSaWorldStates(sa);
        localWsgWorldStateMap_=localWsgWorldStates_.empty()?0:kLocalStrandOfTheAncientsMap;
        localWsgRemainingMs_.reset();
        return true;
    }
    // Alterac Valley: nodes, mines and reinforcements of BattlegroundAV.
    const auto av=realm->alteracValleyView();
    if(av.match) {
        localWsgWorldStates_=localAvWorldStates(av);
        localWsgWorldStateMap_=localWsgWorldStates_.empty()?0:kLocalAlteracValleyMap;
        localWsgRemainingMs_.reset();
        return true;
    }
    // Eye of the Storm: tower and flag world states of BattlegroundEY.
    const auto ey=realm->eyeOfTheStormView();
    if(ey.match) {
        localWsgWorldStates_=localEyWorldStates(ey);
        localWsgWorldStateMap_=localWsgWorldStates_.empty()?0:kLocalEyeOfTheStormMap;
        localWsgRemainingMs_.reset();
        return true;
    }
    // outdoor PvP: the zone's towers and the slider of the capture point the character stands in.
    if(const auto outdoor=realm->outdoorWorldStates();!outdoor.empty()) {
        localWsgWorldStates_.clear();for(const auto& [key,value]:outdoor)localWsgWorldStates_[key]=value;
        // Wintergrasp's (WORLD_STATE_BATTLEFIELD_WG_DEFENDER 3802) belong to Northrend (571).
        localWsgWorldStateMap_=localWsgWorldStates_.count(3802)?571u:kLocalOutlandMap;localWsgRemainingMs_.reset();
        return true;
    }
    const auto view=realm->battlegroundObjectiveView();
    localWsgWorldStates_=localWsgWorldStates(view);
    localWsgWorldStateMap_=localWsgWorldStates_.empty()?0:489;
    localWsgRemainingMs_=localWsgWorldStateMap_&&view.phase==4?std::optional<uint32_t>(view.remainingMs):std::nullopt;
    return true;
}
const std::unordered_map<uint32_t,uint32_t>& GameHandler::getWorldStates() const {
    return refreshLocalWsgWorldStates()?localWsgWorldStates_:worldStates_;
}
std::optional<uint32_t> GameHandler::getWorldState(uint32_t key) const {
    const auto& states=getWorldStates();const auto found=states.find(key);
    return found==states.end()?std::nullopt:std::optional<uint32_t>(found->second);
}
uint32_t GameHandler::getWorldStateMapId() const {
    return refreshLocalWsgWorldStates()?localWsgWorldStateMap_:worldStateMapId_;
}
std::optional<uint32_t> GameHandler::getLocalWsgRemainingMs() const {
    return refreshLocalWsgWorldStates()?localWsgRemainingMs_:std::nullopt;
}
void GameHandler::updateLocalWsgWorldStateEvents() {
    (void)refreshLocalWsgWorldStates();
    const auto second=localWsgRemainingMs_?(*localWsgRemainingMs_+999)/1000:0;
    if(localWsgEventMap_==localWsgWorldStateMap_&&localWsgEventStates_==localWsgWorldStates_&&localWsgEventSecond_==second)return;
    localWsgEventMap_=localWsgWorldStateMap_;localWsgEventStates_=localWsgWorldStates_;localWsgEventSecond_=second;
    // Both own HUD and synchronous FrameXML queries observe the committed
    // state before the event. Clock subsecond changes do not spam Lua events.
    if(addonEventCallback_)addonEventCallback_("UPDATE_WORLD_STATES",{});
}
void GameHandler::resumeLocalTransport(uint32_t entry,uint32_t map,const glm::vec3& headingOffset) {
    if(!entry)return;
    pendingPlayerTransportTransfer_=true;
    pendingPlayerTransportGuid_=0xf1c0000000000000ULL|entry;
    pendingPlayerTransportEntry_=entry;pendingPlayerTransportMapId_=map;
    // Hull assets face local -X; the authoritative passenger frame faces +X.
    pendingPlayerTransportOffset_=glm::vec3(-headingOffset.x,-headingOffset.y,headingOffset.z);
}

// P20 the realm's login constants, as WorldSession::HandlePlayerLoginFromDB (CharacterHandler.cpp) writes them for every
// character: SMSG_FEATURE_SYSTEM_STATUS uint8 2 (COMPLAINT_ENABLED_WITH_AUTO_IGNORE - the local realm answers CMSG_COMPLAIN,
// local_ticket_authority.inc) and uint8 0 (no voice chat), and SMSG_LEARNED_DANCE_MOVES uint32 0, uint32 0. The host's
// console and a guest's (on its Welcome) feed them to the same handlers as the character enters the world.
void GameHandler::presentLocalLoginFeatures() {
    const auto feed=[this](Opcode op,std::vector<uint8_t> bytes){
        const auto handler=dispatchTable_.find(op);
        if(handler==dispatchTable_.end())return;
        network::Packet packet(uint16_t(0),std::move(bytes));
        handler->second(packet);
    };
    feed(Opcode::SMSG_FEATURE_SYSTEM_STATUS,{2,0});
    feed(Opcode::SMSG_LEARNED_DANCE_MOVES,{0,0,0,0,0,0,0,0});
}
void GameHandler::beginLocalExploration(const Character& character, float serverOrientation, bool transportTransfer) {
    const uint64_t riding = transportTransfer ? playerTransportGuid_ : 0;
    const glm::vec3 deckOffset = playerTransportOffset_;
    // Map transfers re-enter here for the same character. Preserve the
    // successful proposal and cursor across that transition.
    if (!localExploration_ || activeCharacterGuid_ != character.guid) {
        localLfgLastSerial_ = 0;
        if (socialHandler_) socialHandler_->resetLocalFinder();
    }
    resetLocalPresentation();
    localActionKnownSpells_.clear();localActionRanksInitialized_=false;
    disconnect();
    localExploration_ = true;localChannelsJoined_ = false; // 4.857
    spellNameCache_.clear();
    spellNameCacheLoaded_ = false;
    localEquipmentVisuals_.clear();
    inventory = Inventory{};
    characters = {character};
    activeCharacterGuid_ = character.guid;
    // The bar the player arranged. setActionBarSlot writes it out through
    // saveCharacterConfig on every change, but nothing read it back on this
    // path - so a local character's action bar was rebuilt from the spell list
    // at every login and anything dragged onto it was gone by the next session.
    loadCharacterConfig();
    playerGuid = character.guid;
    currentMapId_ = character.mapId;
    targetGuid = 0;
    movementInfo = {};
    const auto p = core::coords::serverToCanonical(glm::vec3(character.x, character.y, character.z));
    movementInfo.x = p.x;
    movementInfo.y = p.y;
    movementInfo.z = p.z;
    movementInfo.orientation = core::coords::serverToCanonicalYaw(serverOrientation);
    forceClearTaxiAndMovementState();
    if (riding) {
        pendingPlayerTransportTransfer_ = true;
        pendingPlayerTransportGuid_ = riding;
        pendingPlayerTransportEntry_ = uint32_t(riding);
        pendingPlayerTransportMapId_ = character.mapId;
        pendingPlayerTransportOffset_ = deckOffset;
    }
    setState(WorldState::IN_WORLD);
    if (!transportTransfer) presentLocalLoginFeatures(); // P20
    syncLocalExplorationPlayer(character, serverOrientation);
    LOG_INFO("[LOCAL_REALM] enter exploration name=", character.name, " map=", character.mapId);
    if (worldEntryCallback_) worldEntryCallback_(character.mapId, character.x, character.y, character.z, true);
}

void GameHandler::syncLocalExplorationPlayer(const Character& character, float serverOrientation) {
    if (!localExploration_ || character.mapId != currentMapId_) return;
    auto& manager = entityController_->getEntityManager();
    auto entity = manager.getEntity(character.guid);
    const bool fresh = !entity;
    if (fresh) {
        entity = std::make_shared<Player>(character.guid);
        manager.addEntity(character.guid, entity);
    }
    const auto p = core::coords::serverToCanonical(glm::vec3(character.x, character.y, character.z));
    const float yaw = core::coords::serverToCanonicalYaw(serverOrientation);
    if (fresh || character.guid == playerGuid) {
        entity->setPosition(p.x, p.y, p.z, yaw);
        if (character.guid != playerGuid) updateLocalUnitMovement(character.guid, 0.f); // P20 LAN267
    } else {
        const glm::vec3 destination(entity->getLatestX(), entity->getLatestY(), entity->getLatestZ());
        const auto change = p - destination;
        // P20 LAN267 the character's movement state (UnitMovement): its flags' animation, its jump, its pace.
        const float glide = updateLocalUnitMovement(character.guid, std::sqrt(glm::dot(change, change)));
        if (glm::dot(change, change) > 0.0001f)
            entity->startMoveTo(p.x, p.y, p.z, yaw, glide);
        else
            entity->setOrientation(yaw);
    }
    auto player = std::static_pointer_cast<Player>(entity);
    player->setName(character.name);
    if (fresh) {
        player->setHealth(100);
        player->setMaxHealth(100);
    }
    player->setLevel(character.level);
    uint32_t displayId = player->getDisplayId();
    if (fresh) {
        // ChrRaces.dbc raw fields 4/5 are the male/female display IDs in 3.3.5a.
        // Resolve from the supplied client data so non-human avatars never inherit 49/50.
        if (auto* assets = services_.assetManager) {
            if (const auto dbc = assets->loadDBC("ChrRaces.dbc"); dbc && dbc->isLoaded() && dbc->getFieldCount() >= 6) {
                for (uint32_t row = 0; row < dbc->getRecordCount(); ++row)
                    if (dbc->getUInt32(row, 0) == static_cast<uint8_t>(character.race)) {
                        displayId = dbc->getUInt32(row, character.gender == Gender::FEMALE ? 5 : 4);
                        break;
                    }
            }
        }
        if (!displayId) LOG_WARNING("[LOCAL_WORLD] race display metadata missing race=", static_cast<int>(character.race));
    }
    player->setDisplayId(displayId);
    if (fresh && character.guid != playerGuid && playerSpawnCallback_) {
        try {
            playerSpawnCallback_(character.guid, displayId, static_cast<uint8_t>(character.race),
                static_cast<uint8_t>(character.gender), character.appearanceBytes,
                character.facialFeatures, p.x, p.y, p.z, yaw);
        } catch (...) {
            manager.removeEntity(character.guid);
            throw;
        }
        LOG_INFO("[LOCAL_REALM] remote avatar spawn name=", character.name, " guid=", character.guid);
    }
}

void GameHandler::removeLocalExplorationPlayer(uint64_t guid) {
    if (!localExploration_ || guid == playerGuid) return;
    if (playerDespawnCallback_) playerDespawnCallback_(guid);
    entityController_->getEntityManager().removeEntity(guid);
    localEquipmentVisuals_.erase(guid);localFormVisuals_.erase(guid);localTransformVisuals_.erase(guid);localScaleVisuals_.erase(guid);
    localPresentationStates_.erase(guid);
    localGhostUnits_.erase(guid);
    if(spellHandler_)spellHandler_->removeUnitAuraCache(guid);
    localRemoteCasts_.erase(guid);localDancingPlayers_.erase(guid);localUnitMovements_.erase(guid); // P20
    if(spellHandler_)spellHandler_->syncLocalUnitCast(guid,0,false,0.f,0.f);
    LOG_INFO("[LOCAL_REALM] remote avatar removed guid=", guid);
}

bool GameHandler::localVehicleUiAvailable() const {
    const auto v=addons::localVehicleView(localServiceRealm());return v.active();
}
bool GameHandler::localVehicleAimSettled() const {return localVehicleAimInput_.settled();}
void GameHandler::requestLocalVehicleAim(float yaw,float pitch) {
    const auto v=addons::localVehicleView(localServiceRealm());
    if(!v.alive() || !v.aimed())return;
    const double now=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    localVehicleAimInput_.observe(v.player->guid,v.hull->guid,v.player->vehicleSeat,
        v.hull->vehicleAim[v.player->vehicleSeat][0],v.hull->vehicleAim[v.player->vehicleSeat][1],now);
    localVehicleAimInput_.edit(yaw,pitch,v.kit->minPitch,v.kit->maxPitch);
}
void GameHandler::setLocalVehicleAimDirection(int direction) {
    const auto v=addons::localVehicleView(localServiceRealm());
    localVehicleAimDirection_=v.alive() && v.aimed()?std::clamp(direction,-1,1):0;
}
void GameHandler::syncLocalVehicleUi() {
    const auto v=addons::localVehicleView(localServiceRealm());
    LocalVehicleUiState next;
    if(v.player && v.hull) {
        next.guid=v.hull->guid;next.seat=v.player->vehicleSeat;next.available=v.active();
        next.health=v.hull->health;next.maxHealth=v.hull->maxHealth;
        next.power=v.hull->vehiclePower;next.maxPower=v.kit?v.kit->maxPower:0;
        if(v.active()) {
            next.yaw=v.hull->vehicleAim[next.seat][0];next.pitch=v.hull->vehicleAim[next.seat][1];
            for(int i=0;i<6;++i) {
                next.cooldowns[size_t(i)]=v.cooldown(i);
                if(v.usable(i))next.usableMask|=uint8_t(1u<<i);
            }
        }
        for(const auto& p:v.realm->players())if(p.vehicleGuid==next.guid)
            next.roster^=(p.guid*1099511628211ULL)^(uint64_t(p.vehicleSeat+1)*1469598103934665603ULL);
    }
    // Commands may refresh the snapshot; Lua event handlers can synchronously
    // exit or change seats. Retain values only before either boundary.
    const bool canAim=v.alive() && v.aimed();
    const uint64_t owner=v.player?v.player->guid:0;
    const uint32_t vehicleId=v.player?v.player->vehicleId:0;
    const float minPitch=next.available?v.kit->minPitch:0;
    const float maxPitch=next.available?v.kit->maxPitch:0;
    auto* const realm=v.realm;
    const auto old=localVehicleUiState_;
    const bool identity=old.guid!=next.guid || old.seat!=next.seat || old.available!=next.available;
    const bool angleChanged=next.available && (identity || old.pitch!=next.pitch);
    const float normalizedAngle=maxPitch>minPitch?
        std::clamp((next.pitch-minPitch)/(maxPitch-minPitch),0.f,1.f):0;
    if(identity)localVehicleAimDirection_=0;
    const double now=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const float elapsed=localVehicleAimLastTick_?float(std::clamp(now-localVehicleAimLastTick_,0.0,.1)):0;
    localVehicleAimLastTick_=now;
    localVehicleAimInput_.observe(owner,canAim?next.guid:0,next.seat,next.yaw,next.pitch,now);
    if(canAim) {
        if(localVehicleAimDirection_)localVehicleAimInput_.edit(localVehicleAimInput_.yaw,
            localVehicleAimInput_.pitch+elapsed*localVehicleAimDirection_,minPitch,maxPitch);
        if(localVehicleAimInput_.ready(now))localVehicleAimInput_.submitted(now,
            realm->aimVehicle(localVehicleAimInput_.yaw,localVehicleAimInput_.pitch));
    }
    next.settled=localVehicleAimInput_.settled();
    localVehicleUiState_=next;
    vehicleId_=vehicleId;
    if(old.guid && (old.guid!=next.guid || (old.available && !next.available))) {
        fireAddonEvent("UNIT_EXITING_VEHICLE",{"player"});
        fireAddonEvent("UNIT_EXITED_VEHICLE",{"player"});
        fireAddonEvent("PLAYER_LOSES_VEHICLE_DATA",{"player"});
    }
    if(next.guid && identity) {
        const std::vector<std::string> args{"player",next.available?"1":kEventNil,"Mechanical",kEventNil,kEventNil,"0"};
        fireAddonEvent("UNIT_ENTERING_VEHICLE",args);fireAddonEvent("UNIT_ENTERED_VEHICLE",args);
        fireAddonEvent("PLAYER_GAINS_VEHICLE_DATA",{"player","0"});
    }
    // P16 4.1900 the override action bar (PLAYER_FIELD_BYTES2's override spells id) shown or gone: the bonus page repages.
    {const auto* player=realm?realm->localPlayer():nullptr;
     const uint32_t overrideId=player&&!player->dead?player->overrideSpellsId:0u;
     if(overrideId!=localOverrideSpellsSeen_) {
        localOverrideSpellsSeen_=overrideId;
        fireAddonEvent("UPDATE_BONUS_ACTIONBAR",{});fireAddonEvent("ACTIONBAR_PAGE_CHANGED",{});
        fireAddonEvent("ACTIONBAR_SLOT_CHANGED",{"0"});fireAddonEvent("ACTIONBAR_UPDATE_USABLE",{});
     }}
    if(identity) {
        fireAddonEvent("VEHICLE_UPDATE",{});fireAddonEvent("UPDATE_BONUS_ACTIONBAR",{});
        fireAddonEvent("ACTIONBAR_PAGE_CHANGED",{});fireAddonEvent("ACTIONBAR_SLOT_CHANGED",{"0"});
        fireAddonEvent("UNIT_DISPLAYPOWER",{"vehicle"});
        // GERATEN: the 3.3.5a client raises these when it builds the vehicle bar for a new seat: VEHICLE_ANGLE_SHOW 1 when
        // the seat can aim, VEHICLE_POWER_SHOW 1 when the vehicle has a power bar (0 on leaving). Arguments inferred from
        // VehicleMenuBar's use (pitch slider / power bar shown or hidden), not taken from the client binary.
        fireAddonEvent("VEHICLE_ANGLE_SHOW",{next.guid&&canAim?"1":"0"});
        fireAddonEvent("VEHICLE_POWER_SHOW",{next.guid&&next.maxPower>0?"1":"0"});
    }
    if(identity || old.roster!=next.roster)fireAddonEvent("VEHICLE_PASSENGERS_CHANGED",{});
    if(identity || old.health!=next.health)fireAddonEvent("UNIT_HEALTH",{"vehicle"});
    if(identity || old.maxHealth!=next.maxHealth)fireAddonEvent("UNIT_MAXHEALTH",{"vehicle"});
    if(identity || old.power!=next.power)fireAddonEvent("UNIT_ENERGY",{"vehicle"});
    if(identity || old.maxPower!=next.maxPower)fireAddonEvent("UNIT_MAXENERGY",{"vehicle"});
    bool cooldownChanged=identity;
    for(size_t i=0;i<6;++i)if(next.cooldowns[i]>old.cooldowns[i] || (!next.cooldowns[i] && old.cooldowns[i]))cooldownChanged=true;
    if(cooldownChanged)fireAddonEvent("ACTIONBAR_UPDATE_COOLDOWN",{});
    if(identity || old.power!=next.power || old.health!=next.health || old.usableMask!=next.usableMask ||
       old.settled!=next.settled || cooldownChanged)
        fireAddonEvent("ACTIONBAR_UPDATE_USABLE",{});
    if(angleChanged)fireAddonEvent("VEHICLE_ANGLE_UPDATE",{std::to_string(normalizedAngle)});
}

// The realm's achievements as AchievementMgr sends them: the whole list once (SendAllAchievementData), then each
// new one with its toast, sound and ACHIEVEMENT_EARNED (SendAchievementEarned), and CRITERIA_UPDATE as progress moves.
void GameHandler::syncLocalAchievements(const LocalRealmPlayer& snapshot) {
    if (!snapshot.achievementsKnown) return; // 4.889 a LAN guest before the host's first achievement state
    uint64_t digest = snapshot.achievementProgress.size();
    for (const auto& c : snapshot.achievementProgress) digest = digest * 1099511628211ull ^ (uint64_t(c.criteria) << 32 | c.counter);
    if (localAchievementsSynced_ && snapshot.achievementsEarned.size() == localAchievementsSeen_ && digest == localCriteriaDigest_) return;
    const bool first = !localAchievementsSynced_;
    const auto packed = [](uint32_t date) {
        const std::time_t t = std::time_t(date);
        const std::tm* tm = std::localtime(&t);
        if (!tm) return 0u;
        WowDate d; d.minute = tm->tm_min; d.hour = tm->tm_hour; d.weekday = tm->tm_wday; d.day = tm->tm_mday;
        d.month = tm->tm_mon + 1; d.yearSince2000 = tm->tm_year - 100;
        return packWowPackedTime(d);
    };
    if (first) { earnedAchievements_.clear(); achievementDates_.clear(); criteriaProgress_.clear(); loadAchievementNameCache(); }
    for (const auto& e : snapshot.achievementsEarned) {
        if (!earnedAchievements_.insert(e.achievement).second) continue;
        achievementDates_[e.achievement] = packed(e.date);
        if (first) continue;
        const auto name = achievementNameCache_.find(e.achievement);
        const std::string achName = name != achievementNameCache_.end() ? name->second : std::string();
        addSystemChatMessage(achName.empty() ? "Achievement earned! (ID " + std::to_string(e.achievement) + ")" : "Achievement earned: " + achName);
        if (auto* ac = services().audioCoordinator) if (auto* sfx = ac->getUiSoundManager()) sfx->playAchievementAlert();
        if (achievementEarnedCallback_) achievementEarnedCallback_(e.achievement, achName);
        if (addonEventCallback_) addonEventCallback_("ACHIEVEMENT_EARNED", {std::to_string(e.achievement)});
    }
    bool criteriaChanged = false;
    for (const auto& c : snapshot.achievementProgress) {
        auto& counter = criteriaProgress_[c.criteria];
        if (counter != c.counter) { counter = c.counter; criteriaChanged = true; }
    }
    // RemoveCriteriaProgress (a timed criteria run out or stopped): SMSG_CRITERIA_DELETED drops the client's row.
    for (auto it = criteriaProgress_.begin(); it != criteriaProgress_.end();) {
        const auto at = std::lower_bound(snapshot.achievementProgress.begin(), snapshot.achievementProgress.end(), it->first,
            [](const LocalAchievementProgress& e, uint32_t k) { return e.criteria < k; });
        const bool kept = at != snapshot.achievementProgress.end() && at->criteria == it->first;
        if (kept) ++it; else { it = criteriaProgress_.erase(it); criteriaChanged = true; }
    }
    localAchievementsSeen_ = snapshot.achievementsEarned.size(); localCriteriaDigest_ = digest; localAchievementsSynced_ = true;
    // PLAYER__FIELD_KNOWN_TITLES: SMSG_TITLE_EARNED's line for a title gained after the first snapshot.
    bool titlesChanged = false;
    for (uint32_t bit = 1; bit < 6 * 32; ++bit) {
        if (!(snapshot.knownTitles[bit / 32] >> (bit % 32) & 1u) || !knownTitleBits_.insert(bit).second) continue;
        titlesChanged = true;
        if (!first) addSystemChatMessage("Title earned: " + (getFormattedTitle(bit).empty() ? "bit " + std::to_string(bit) : getFormattedTitle(bit)) + "!");
    }
    if (titlesChanged) fireAddonEvent("KNOWN_TITLES_UPDATE", {});
    if (first) chosenTitleBit_ = snapshot.chosenTitle ? int32_t(snapshot.chosenTitle) : -1;
    if (first) { if (addonEventCallback_) addonEventCallback_("RECEIVED_ACHIEVEMENT_LIST", {}); }
    else if (criteriaChanged && addonEventCallback_) addonEventCallback_("CRITERIA_UPDATE", {});
}
bool GameHandler::syncLocalRealmPlayer(const LocalRealmPlayer& snapshot, const LocalWorldContent& content) {
    if (!localExploration_ || snapshot.mapId != currentMapId_) return false;
    if (snapshot.ghost) localGhostUnits_.insert(snapshot.guid);
    else localGhostUnits_.erase(snapshot.guid);
    if (snapshot.guid == playerGuid) {
        syncLocalVehicleUi();
        syncLocalAchievements(snapshot); // 4.876
        // Player::SetDrunkValue's SMSG_CROSSED_INEBRIATION_THRESHOLD (GetDrunkenstateByValue: sober 0, tipsy from 1,
        // drunk from 50, smashed from 90).
        {
            const uint32_t state = snapshot.drunk >= 90 ? 3u : snapshot.drunk >= 50 ? 2u : snapshot.drunk > 0 ? 1u : 0u;
            if (state != localDrunkState_) {
                const bool first = localDrunkState_ == UINT32_MAX;
                localDrunkState_ = state;
                if (!first || state) {
                    if (state == 1) addSystemChatMessage("You feel tipsy.");
                    else if (state == 2) addSystemChatMessage("You feel drunk.");
                    else if (state == 3) addSystemChatMessage("You feel completely smashed.");
                    else addSystemChatMessage("You feel sober again.");
                }
                const float amount = float(state) / 3.0f;
                if (auto* renderer = services_.renderer) {
                    if (auto* camera = renderer->getCameraController()) camera->setIntoxication(amount);
                    if (auto* post = renderer->getPostProcessPipeline()) post->setIntoxication(amount);
                }
            }
        }
        // SMSG_RAID_GROUP_ONLY: the homebind timer of an instance whose party the character left.
        if ((snapshot.instanceInvalidMs != 0) != localInstanceInvalid_) {
            localInstanceInvalid_ = snapshot.instanceInvalidMs != 0;
            if (localInstanceInvalid_)
                addSystemChatMessage("You are not in the party that owns this instance. You will be teleported out in " +
                                     std::to_string((snapshot.instanceInvalidMs + 999) / 1000) + " seconds.");
        }
        // SMSG_INSTANCE_DIFFICULTY: the difficulty set, and whether this instance is a heroic one.
        if (socialHandler_ && socialHandler_->setLocalDifficulty(snapshot.dungeonDifficulty,
                snapshot.instanceId && ((snapshot.dungeonDifficulty && localHeroicMap(snapshot.mapId)) ||
                    (snapshot.raidDifficulty >= 2 && localDifficultyMap(snapshot.mapId, snapshot.raidDifficulty))), snapshot.raidDifficulty))
            fireAddonEvent("PLAYER_DIFFICULTY_CHANGED", {});
        // SMSG_INSTANCE_LOCK_WARNING_QUERY: the authority's pending bind opens (and its end closes) the prompt.
        if ((snapshot.pendingBindMs != 0) != localPendingBind_) {
            localPendingBind_ = snapshot.pendingBindMs != 0;
            if (socialHandler_) socialHandler_->showLocalInstanceLock(snapshot.pendingBindMs, snapshot.pendingBindMask);
        }
        // SMSG_QUEST_POI_QUERY_RESPONSE: the log's quests' markers on this map - the objectives
        // while a quest is open, its turn-in (objective -1) once complete.
        {
            uint64_t key = 1469598103934665603ull ^ snapshot.mapId;
            for (const auto& q : snapshot.quests) key = (key ^ (uint64_t(q.id) << 2 | uint64_t(q.status))) * 1099511628211ull;
            if (key != localQuestPoiKey_) {
                localQuestPoiKey_ = key;
                std::vector<GossipPoi> pois;
                const auto* realm = localServiceRealm();
                for (const auto& q : snapshot.quests) {
                    if (q.status == LocalQuestStatus::Rewarded) continue;
                    const auto [first, last] = localQuestPois(q.id);
                    const auto* def = realm ? realm->content().quest(q.id) : nullptr;
                    const bool complete = q.status == LocalQuestStatus::Complete;
                    for (auto it = first; it != last; ++it) {
                        if (it->mapId != snapshot.mapId || (it->objective == -1) != complete) continue;
                        GossipPoi poi; poi.x = it->x; poi.y = it->y; poi.icon = 6; poi.data = q.id;
                        poi.questObjectiveIndex = it->objective; poi.name = def && !def->title.empty() ? def->title : "Quest objective";
                        pois.push_back(std::move(poi));
                    }
                }
                replaceLocalQuestPois(std::move(pois));
            }
        }
        // SMSG_WEATHER: the authority's weather of the character's zone.
        weatherType_ = snapshot.weatherType; weatherIntensity_ = float(snapshot.weatherGrade) / 255.f; localWeatherKnown_ = true;
        weatherState_ = weatherStateFor(weatherType_, weatherIntensity_);   // 4.1894 AzerothCore GetWeatherState
        // SMSG_LOG_XPGAIN of the latest kill or quest.
        if (snapshot.xpLogRevision != localXpLogRevision_) {
            const bool fresh = localXpLogRevision_ != 0 || snapshot.xpLogRevision == 1;
            localXpLogRevision_ = snapshot.xpLogRevision;
            if (fresh && snapshot.xpLogAmount) {
                const uint32_t total = snapshot.xpLogAmount + snapshot.xpLogRested;
                std::string victim;
                if (auto* realm = snapshot.xpLogVictimEntry ? localServiceRealm() : nullptr)
                    if (const auto* npc = realm->content().npc(snapshot.xpLogVictimEntry)) victim = npc->name;
                std::string msg = victim.empty() ? "You gain " + std::to_string(total) + " experience."
                                                 : victim + " dies, you gain " + std::to_string(total) + " experience.";
                if (snapshot.xpLogRested) msg += " (+" + std::to_string(snapshot.xpLogRested) + " exp Rested bonus)";
                addLocalChatLine(ChatType::COMBAT_XP_GAIN, msg);
                addCombatText(CombatTextEntry::XP_GAIN, static_cast<int32_t>(total), 0, true);
            }
        }
        // PLAYER_REST_STATE_EXPERIENCE and PLAYER_FLAGS_RESTING.
        {
            const uint32_t rested = static_cast<uint32_t>(snapshot.restBonus);
            const bool resting = snapshot.restFlags != 0;
            if (rested != playerRestedXp_) { playerRestedXp_ = rested; fireAddonEvent("UPDATE_EXHAUSTION", {}); }
            if (resting != isResting_) {
                isResting_ = resting;
                addSystemChatMessage(resting ? "You are now resting." : "You are no longer resting.");
                fireAddonEvent("PLAYER_UPDATE_RESTING", {});
                fireAddonEvent("UPDATE_EXHAUSTION", {});
            }
        }
        // SMSG_EXPLORATION_EXPERIENCE of the realm's latest discovery.
        if (snapshot.exploredRevision != localExploredRevision_) {
            const bool fresh = localExploredRevision_ != 0 || snapshot.exploredRevision == 1;
            localExploredRevision_ = snapshot.exploredRevision;
            if (fresh && snapshot.lastExploredXp > 0) {
                const std::string areaName = getAreaName(snapshot.lastExploredArea);
                addLocalChatLine(ChatType::COMBAT_XP_GAIN, areaName.empty() ? "Discovered new area! Gained " + std::to_string(snapshot.lastExploredXp) + " experience." :
                                 "Discovered " + areaName + "! Gained " + std::to_string(snapshot.lastExploredXp) + " experience.");
                addCombatText(CombatTextEntry::XP_GAIN, static_cast<int32_t>(snapshot.lastExploredXp), 0, true);
                if (areaDiscoveryCallback_) areaDiscoveryCallback_(areaName, snapshot.lastExploredXp);
            }
        }
        // the authority's appearance (PLAYER_BYTES / PLAYER_BYTES_2) once the barber shop is closed: a paid style
        // replaces the preview the shop put back on leaving.
        if (!barberShopOpen_) if (const auto* ch = getActiveCharacter()) {
            const uint32_t bytes = uint32_t(snapshot.skin) | uint32_t(snapshot.face) << 8 | uint32_t(snapshot.hairStyle) << 16 | uint32_t(snapshot.hairColor) << 24;
            if (ch->appearanceBytes != bytes || ch->facialFeatures != snapshot.facialHair) previewPlayerAppearance(bytes, snapshot.facialHair);
        }
        const bool ghostChanged = releasedSpirit_ != snapshot.ghost;
        const bool wasDead = playerDead_;
        playerDead_ = snapshot.dead;
        releasedSpirit_ = snapshot.dead && snapshot.ghost;
        corpsePositionValid_ = snapshot.corpseValid;
        corpseMapId_ = snapshot.corpseMapId;
        corpseX_ = snapshot.corpseX;
        corpseY_ = snapshot.corpseY;
        corpseZ_ = snapshot.corpseZ;
        corpseReclaimAvailableMs_ = 0;
        // Deliver the state transition before optional body allocation; an
        // exhausted heap must not swallow PLAYER_ALIVE/PLAYER_UNGHOST events.
        if (ghostChanged && ghostStateCallback_) ghostStateCallback_(releasedSpirit_);
        if (wasDead != playerDead_ || ghostChanged)
            fireAddonEvent(playerDead_ ? (releasedSpirit_ ? "PLAYER_ALIVE" : "PLAYER_DEAD") : "PLAYER_UNGHOST", {});
        // Keep a separate body at the death position while the avatar travels
        // as a ghost. The corpse uses the same equipment/appearance callbacks
        // as local players, with a reserved corpse GUID namespace.
        const bool showBody = snapshot.dead && snapshot.ghost && snapshot.corpseValid &&
                              snapshot.corpseMapId == snapshot.mapId &&
                              snapshot.corpseInstanceId == snapshot.instanceId;
        if (!showBody && localCorpseVisualGuid_) {
            removeLocalExplorationPlayer(localCorpseVisualGuid_);
            localCorpseVisualGuid_ = 0;
        }
        if (showBody) {
            localCorpseVisualGuid_ = 0xF101000000000000ULL | (snapshot.guid & 0x0000FFFFFFFFFFFFULL);
            corpseGuid_ = localCorpseVisualGuid_;
            // Only instantiate/update on appearance changes or initial return
            // to this map: no whole-player snapshot copy every ghost frame.
            if (!entityController_->getEntityManager().getEntity(localCorpseVisualGuid_) ||
                !localPresentationStates_.count(localCorpseVisualGuid_) ||
                localEquipmentVisuals_[localCorpseVisualGuid_] != snapshot.equipment) {
                LocalRealmPlayer body = snapshot;
                body.guid = localCorpseVisualGuid_;
                body.ghost = false; body.corpseValid = false;
                body.x = snapshot.corpseX; body.y = snapshot.corpseY; body.z = snapshot.corpseZ;
                body.orientation = snapshot.corpseOrientation;
                body.health = 0; body.attackTarget = 0;
                syncLocalRealmPlayer(body, content);
            }
        } else if (!snapshot.corpseValid) corpseGuid_ = 0;
    }
    const LocalUnitPresentationState current{snapshot.health, snapshot.level, snapshot.attackTarget,
                                            snapshot.dead && !snapshot.ghost};
    const auto previous = localPresentationStates_.find(snapshot.guid);
    const auto event = localUnitPresentationEvents(
        previous != localPresentationStates_.end() ? &previous->second : nullptr, current);
    Character character = localCharacterVisual(snapshot, &content, LocalEquipmentSource::AuthoritySnapshot);
    std::array<uint32_t, 19> displays{};
    std::array<uint8_t, 19> types{};
    for (size_t slot = 0; slot < displays.size(); ++slot) {
        displays[slot] = character.equipment[slot].displayModel;
        types[slot] = character.equipment[slot].inventoryType;
    }
    // PLAYER_FLAGS_HIDE_HELM / HIDE_CLOAK: another character's hidden head and back models.
    if (snapshot.guid != playerGuid) {
        if (snapshot.hideAppearance & 1) { displays[0] = 0; types[0] = 0; }
        if (snapshot.hideAppearance & 2) { displays[14] = 0; types[14] = 0; }
    }
    syncLocalExplorationPlayer(character, snapshot.orientation);
    // Publish the event baseline only after entity creation/spawn succeeds,
    // so allocation failure remains retryable on the next authority snapshot.
    localPresentationStates_[snapshot.guid] = current;
    auto unit = std::static_pointer_cast<Unit>(entityController_->getEntityManager().getEntity(snapshot.guid));
    unit->setHealth(snapshot.health);
    unit->setMaxHealth(snapshot.maxHealth);
    const auto* serviceRealm=localServiceRealm();
    const auto* viewer=serviceRealm?serviceRealm->localPlayer():nullptr;
    const auto pvpRelation=viewer?localPvpViewRelation(*viewer,snapshot,serviceRealm->battlegroundView()):LocalPvpRelation::Invalid;
    // the open world: the other team's flagged character is an attackable enemy (the authority still
    // decides sanctuaries).
    const auto team=[](const LocalRealmPlayer& p){return p.race&&p.race<=32&&((1u<<(p.race-1))&kLocalRaceMaskAlliance)?0:1;};
    const bool worldEnemy=viewer&&pvpRelation==LocalPvpRelation::Unrelated&&
        viewer->mapId==snapshot.mapId&&viewer->instanceId==snapshot.instanceId&&
        ((snapshot.pvpActive&&team(*viewer)!=team(snapshot))||(viewer->ffaPvp&&snapshot.ffaPvp)); // 4.1021 both FFA
    const bool enemy=viewer&&(pvpRelation==LocalPvpRelation::Enemy||worldEnemy||
        serviceRealm->duelOpponent(snapshot.guid)); // 4.850 the duel in progress
    unit->setHostile(enemy);unit->setFactionTemplate(enemy?14:12);
    const bool combat=serviceRealm?serviceRealm->combatActive(snapshot):snapshot.authorityInCombat;
    constexpr uint32_t kUnitFlagPvp=0x00001000u; // UNIT_FLAG_PVP, read by UnitIsPVP
    unit->setUnitFlags((unit->getUnitFlags()&~(UNIT_FLAG_IN_COMBAT|kUnitFlagPvp))|(combat?UNIT_FLAG_IN_COMBAT:0)|(snapshot.pvpActive?kUnitFlagPvp:0));
    {const auto field=fieldIndex(UF::UNIT_FIELD_FLAGS);unit->setField(field,(unit->getField(field)&~kUnitFlagPvp)|(snapshot.pvpActive?kUnitFlagPvp:0));}
    syncLocalCharacterChannel(snapshot, *unit); // P15
    if (snapshot.guid != playerGuid) presentLocalRemoteCast(snapshot, content); // P20 LAN267
    // UNIT_FIELD_CHARM: the creature this character possesses (UnitIsPossessed) - the seat's hull whose possessor it is.
    if (const auto charm = fieldIndex(UF::UNIT_FIELD_CHARM); charm != 0xFFFF && serviceRealm) {
        uint64_t possessed = 0;
        if (snapshot.vehicleGuid) for (const auto& n : serviceRealm->npcs()) if (n.guid == snapshot.vehicleGuid) { if (n.npcPossessedBy == snapshot.guid) possessed = n.guid; break; }
        unit->setField(charm, static_cast<uint32_t>(possessed & 0xFFFFFFFFULL));
        unit->setField(uint16_t(charm + 1), static_cast<uint32_t>(possessed >> 32));
    }
    const auto oldMana=unit->getPowerByType(0),oldManaMax=unit->getMaxPowerByType(0);
    for(uint8_t type=0;type<7;++type){unit->setPowerByType(type,0);unit->setMaxPowerByType(type,0);}
    unit->setPowerType(static_cast<uint8_t>(snapshot.resourceType));
    unit->setPower(snapshot.mana);
    unit->setMaxPower(snapshot.maxMana);
    if(snapshot.guid==playerGuid&&snapshot.classId==11){unit->setPowerByType(0,localAvailableMana(snapshot));unit->setMaxPowerByType(0,localManaCapacity(snapshot));if(oldMana!=localAvailableMana(snapshot))fireAddonEvent("UNIT_MANA",{"player"});if(oldManaMax!=localManaCapacity(snapshot))fireAddonEvent("UNIT_MAXMANA",{"player"});}
    unit->setDynamicFlags(snapshot.dead && !snapshot.ghost ? UNIT_DYNFLAG_DEAD : 0);
    const auto* mount=localActiveMount(content,snapshot);
    const uint32_t mountDisplay=mount && !snapshot.dead ? mount->mountDisplayId : 0;
    const auto* form=localActiveForm(snapshot);
    const uint8_t formId=form?form->form:0;
    const uint32_t formDisplay=localFormDisplay(snapshot);
    const auto oldDisplay=unit->getDisplayId();
    // a positive transform shows only without a form model (AuraEffect::
    // HandleAuraTransform), then Unit::RestoreDisplayId's native model.
    const uint32_t transformDisplay=formDisplay?0u:localTransformDisplay(snapshot);
    if(formDisplay)unit->setDisplayId(formDisplay);
    else if(transformDisplay)unit->setDisplayId(transformDisplay);
    else if(localFormVisuals_[snapshot.guid]||localTransformVisuals_[snapshot.guid]){
        if(auto* assets=services_.assetManager)if(auto races=assets->loadDBC("ChrRaces.dbc"))
            for(uint32_t row=0;row<races->getRecordCount();++row)if(races->getUInt32(row,0)==snapshot.race){unit->setDisplayId(races->getUInt32(row,(snapshot.gender==1||snapshot.useFemaleModel)?5:4));break;}
    }
    const bool formChanged=localFormVisuals_[snapshot.guid]!=snapshot.formSpellId || (snapshot.guid==playerGuid&&shapeshiftFormId_!=formId) ||
        localTransformVisuals_[snapshot.guid]!=transformDisplay;
    localFormVisuals_[snapshot.guid]=snapshot.formSpellId;localTransformVisuals_[snapshot.guid]=transformDisplay;
    if(formChanged){
        if(snapshot.guid==playerGuid){
            shapeshiftFormId_=formId;
            for(const char* name:{"UPDATE_SHAPESHIFT_FORM","UPDATE_SHAPESHIFT_FORMS","UPDATE_BONUS_ACTIONBAR","ACTIONBAR_PAGE_CHANGED","ACTIONBAR_UPDATE_USABLE"})fireAddonEvent(name,{});
            fireAddonEvent("UNIT_DISPLAYPOWER",{"player"});fireAddonEvent("UNIT_MODEL_CHANGED",{"player"});fireAddonEvent("UNIT_PORTRAIT_UPDATE",{"player"});
            if(playerModelRebuildCallback_)playerModelRebuildCallback_();
        }else if(oldDisplay!=unit->getDisplayId()){
            if(playerDespawnCallback_)playerDespawnCallback_(snapshot.guid);
            if(playerSpawnCallback_)playerSpawnCallback_(snapshot.guid,unit->getDisplayId(),snapshot.race,snapshot.gender,character.appearanceBytes,character.facialFeatures,unit->getX(),unit->getY(),unit->getZ(),unit->getOrientation());
        }
    }
    // Unit::RecalculateObjectScale: re-sent while it differs from the
    // native scale, as a rebuilt model starts again at 1.
    {const float scale=localObjectScale(snapshot,content);auto& shown=localScaleVisuals_[snapshot.guid];
     if((scale!=1.f||shown!=1.f||formChanged)&&unitScaleCallback_)unitScaleCallback_(snapshot.guid,scale);shown=scale;}
    const auto oldMount=unit->getMountDisplayId();unit->setMountDisplayId(mountDisplay);
    if(snapshot.guid!=playerGuid && oldMount!=mountDisplay && otherPlayerMountCallback_)
        otherPlayerMountCallback_(snapshot.guid,mountDisplay);
    // P20 Unit::Mount / Dismount: SMSG_MOVE_SET_COLLISION_HGT (packed guid, movement counter, GetCollisionHeight) to the
    // character's own client - fed to its handler - and the MSG_MOVE_SET_COLLISION_HGT relay of the ack
    // (HandleSetCollisionHeightAck), whose handler sets the height on the unit, for the others.
    if(oldMount!=mountDisplay) {
        const float height=localCollisionHeight(snapshot.race,uint8_t((snapshot.gender==1||snapshot.useFemaleModel)?1:0),mountDisplay,
                                                localObjectScale(snapshot,content));
        if(snapshot.guid==playerGuid) {
            if(const auto handler=dispatchTable_.find(Opcode::SMSG_MOVE_SET_COLLISION_HGT);handler!=dispatchTable_.end()) {
                network::Packet w;w.writePackedGuid(snapshot.guid);w.writeUInt32(0);w.writeFloat(height);
                network::Packet packet(uint16_t(0),w.getData());handler->second(packet);
            }
        } else unit->setCollisionHeight(height);
    }
    // Unit::UpdateSpeed: unmounted, the character runs at the largest
    // MOD_INCREASE_SPEED - its form's or a creature view's (a feared flight).
    float objectiveSpeed=0;uint8_t objectiveSlow=0;
    if(snapshot.guid==playerGuid&&(localPetTalentTree_!=snapshot.petTalentTree||localPetTalentPointsMax_!=snapshot.petTalentPointsMax||
       localPetTalentSpells_!=snapshot.petTalentSpells)) { // 4.382 PET_TALENT_UPDATE (Player::SendTalentsInfoData(true))
        localPetTalentTree_=snapshot.petTalentTree;localPetTalentPointsMax_=snapshot.petTalentPointsMax;localPetTalentSpells_=snapshot.petTalentSpells;
        fireAddonEvent("PET_TALENT_UPDATE",{});
    }
    if(snapshot.guid==playerGuid)localPetBarSpells_=snapshot.petBarSpells; // 4.385 read by the pet bar reconcile
    if(snapshot.guid==playerGuid) {
        // the pet's spellbook (the pet tab, read by the pet bar reconcile) and its cooldowns. A cooldown that
        // starts, restarts or ends raises PET_BAR_UPDATE_COOLDOWN, as the connected client does for the pet's
        // SMSG_SPELL_COOLDOWN / SMSG_COOLDOWN_EVENT (PetActionBar_UpdateCooldowns), and SPELL_UPDATE_COOLDOWN for the
        // spellbook's pet tab. A countdown that merely ran on raises nothing: the spiral already shows it.
        localPetBookSpells_=snapshot.petBookSpells;
        const auto now=std::chrono::steady_clock::now();
        bool cooldownChanged=false;
        std::unordered_map<uint32_t,std::pair<float,std::chrono::steady_clock::time_point>> next;
        for(const auto& [spell,remainingMs]:snapshot.petCooldowns) {
            const float seconds=remainingMs/1000.0f;
            const float before=getLocalPetCooldown(spell);
            if(before<=0.0f||seconds>before+0.5f)cooldownChanged=true;
            next[spell]={seconds,now};
        }
        for(const auto& [spell,entry]:localPetCooldowns_)if(!next.count(spell)&&getLocalPetCooldown(spell)>0.25f)cooldownChanged=true;
        localPetCooldowns_.swap(next);
        if(cooldownChanged){fireAddonEvent("PET_BAR_UPDATE_COOLDOWN",{});fireAddonEvent("SPELL_UPDATE_COOLDOWN",{});}
    }
    if(snapshot.guid==playerGuid)if(const auto* realm=localServiceRealm()) {
        for(const auto& aura:localWsgAuraRows(snapshot,realm->battlegroundObjectiveView(),realm->wsgSpellMetadata(),true))
            if(const auto* source=localReviewedWsgSpellMetadata(realm->wsgSpellMetadata(),aura.spellId))
                for(const auto& effect:source->effects) {
                    if(effect.auraType==31)objectiveSpeed=std::max(objectiveSpeed,float(effect.amount));
                    if(effect.auraType==33)objectiveSlow=std::max(objectiveSlow,uint8_t(std::clamp(effect.amount,0,99)));
                }
    }
    // mounted: max(1 + MOD_MOUNTED_SPEED_NOT_STACK, 1) scaled by the
    // mount's MOD_INCREASE_MOUNTED_SPEED (Crusader Aura).
    // P20 Unit::UpdateSpeed, shared with the authority's view of every character (local_unit_movement.hpp).
    const auto moveSpeeds=localPlayerMoveSpeeds(snapshot,content,snapshot.guid==playerGuid,objectiveSpeed,objectiveSlow);
    const float ghostRunMultiplier=moveSpeeds.runMultiplier;
    // A creature's stun or root holds the local character in place
    // (MOVEMENTFLAG_ROOT, as SMSG_FORCE_MOVE_ROOT sets it online); the host
    // refuses a stunned character's actions.
    if(snapshot.guid==playerGuid&&movementHandler_) {
        const auto control=localPlayerControl(snapshot,content);
        // A stun or root holds the character; a fear or confuse takes the
        // sticks away and moves it (CameraController::setForcedMovement).
        const bool charmed=(control&32u)!=0; // 4.1080 the charmer's AI moves the character
        const bool held=((control&3u)!=0&&!charmed)||(control&64u)!=0; // P4 possessed by a character: its charmer moves it
        auto& info=movementHandler_->getMovementInfoMut();
        if(held!=localControlRooted_) {
            localControlRooted_=held;
            if(held)info.flags|=static_cast<uint32_t>(MovementFlags::ROOT);
            else if(!localLogoutRooted_)info.flags&=~static_cast<uint32_t>(MovementFlags::ROOT); // P20 a logout holds it too
            LOG_INFO("[LOCAL_CONTROL] ",held?"rooted":"released"," control=",unsigned(control));
        }
        const uint8_t forced=held?0:charmed?3:(control&4u)?1:(control&8u)?2:0;
        localForcedMoveHasSource_=false;
        // SimpleCharmedAI: chase the victim, or follow the charmer out of its combat.
        if(forced==3) {
            uint64_t toward=snapshot.attackTarget;
            if(!toward)for(const auto& view:snapshot.harmfulAuras)if(view.controlKind==6){toward=view.casterGuid;break;}
            if(auto unit=toward?entityController_->getEntityManager().getEntity(toward):nullptr) {
                localForcedMoveFrom_=core::coords::canonicalToRender(glm::vec3(unit->getX(),unit->getY(),unit->getZ()));
                localForcedMoveHasSource_=true;
            }
        }
        if(forced==1)for(const auto& view:snapshot.harmfulAuras)if(localControlKindMask(view.controlKind)&4u) {
            if(auto fright=entityController_->getEntityManager().getEntity(view.casterGuid)) {
                localForcedMoveFrom_=core::coords::canonicalToRender(glm::vec3(fright->getX(),fright->getY(),fright->getZ()));
                localForcedMoveHasSource_=true;
            }
            break;
        }
        if(forced!=localForcedMoveMode_){localForcedMoveMode_=forced;LOG_INFO("[LOCAL_CONTROL] forced movement mode=",unsigned(forced));}
        // A creature's knockback (SMSG_MOVE_KNOCK_BACK's fields; the host
        // negates nothing, so the vertical speed is negated here as the wire
        // reader expects an upward launch to arrive negative).
        if(snapshot.knockbackSequence&&snapshot.knockbackSequence!=localKnockbackSequence_) {
            const bool first=localKnockbackSequence_==0&&!localKnockbackSeen_;
            localKnockbackSequence_=snapshot.knockbackSequence;localKnockbackSeen_=true;
            if(!first&&knockBackCallback_){knockBackCallback_(snapshot.knockbackCos,snapshot.knockbackSin,snapshot.knockbackSpeedXY,-snapshot.knockbackSpeedZ);
                LOG_INFO("[LOCAL_CONTROL] knockback xy=",snapshot.knockbackSpeedXY," z=",snapshot.knockbackSpeedZ);}
        }
        if(!snapshot.knockbackSequence)localKnockbackSeen_=true;
        // the character's charge (Spell::EffectCharge's MoveCharge), once.
        if(snapshot.chargeSequence&&snapshot.chargeSequence!=localChargeSequence_) {
            const bool first=localChargeSequence_==0&&!localChargeSeen_;
            localChargeSequence_=snapshot.chargeSequence;localChargeSeen_=true;
            if(!first&&localChargeCallback_){localChargeCallback_(snapshot.chargeX,snapshot.chargeY,snapshot.chargeZ,snapshot.chargeSpeed);
                LOG_INFO("[LOCAL_CONTROL] charge to ",snapshot.chargeX,",",snapshot.chargeY," speed=",snapshot.chargeSpeed);}
        }
        if(!snapshot.chargeSequence)localChargeSeen_=true;
    }
    // Unit::UpdateSpeed: the strongest MOD_DECREASE_SPEED applies to every
    // movement type after the positive modifiers (creature auras only here).
    uint8_t slowPercent=moveSpeeds.slowPercent;
    // Unit::UpdateSpeed(MOVE_SWIM): the largest MOD_INCREASE_SWIM_SPEED - Aquatic Form's passive 5421 (+50, its
    // EFFECT1 +50 more with the Glyph of Aquatic Form), Unending Breath's 0 (+20 with the caster's Glyph of Unending
    // Breath; this client knows its own character's glyphs), a swim speed potion's.
    const int32_t swimBonus=moveSpeeds.swimBonus;
    if(snapshot.guid==playerGuid && !snapshot.flight.active &&
       (formChanged || mountAuraSpellId_!=snapshot.mountSpellId || currentMountDisplayId_!=mountDisplay || localRealmRunMultiplier_!=ghostRunMultiplier ||
        localRealmSlowPercent_!=slowPercent || localRealmCanFly_!=snapshot.mountCanFly || localRealmSwimBonus_!=swimBonus)) {
        localRealmRunMultiplier_=ghostRunMultiplier;localRealmSlowPercent_=slowPercent;localRealmSwimBonus_=swimBonus;
        // Unit::SetCanFly (MOVEMENTFLAG_CAN_FLY) while a flying mount may fly
        // here; taking it away drops FLYING too, so the character falls.
        localRealmCanFly_=snapshot.mountCanFly;
        if(movementHandler_) {
            auto& info=movementHandler_->getMovementInfoMut();
            if(snapshot.mountCanFly)info.flags|=static_cast<uint32_t>(MovementFlags::CAN_FLY);
            else info.flags&=~(static_cast<uint32_t>(MovementFlags::CAN_FLY)|static_cast<uint32_t>(MovementFlags::FLYING));
        }
        // Unit::UpdateSpeed(MOVE_FLIGHT): the largest MOD_INCREASE_MOUNTED_FLIGHT_SPEED.
        if(mountCallback_)mountCallback_(mountDisplay);
        const float multiplier=ghostRunMultiplier;
        const float slow=float(100-slowPercent)/100.f;
        const auto& v=moveSpeeds.speeds;
        if(movementHandler_)movementHandler_->applyServerMovementSpeeds(v[kLocalMoveWalk],v[kLocalMoveRun],v[kLocalMoveRunBack],v[kLocalMoveSwim],
            v[kLocalMoveSwimBack],v[kLocalMoveFlight],v[kLocalMoveFlightBack],v[kLocalMoveTurnRate],v[kLocalMovePitchRate]);
        LOG_INFO("[LOCAL_MOUNT] spell=",snapshot.mountSpellId," display=",mountDisplay," run=",7.f*multiplier*slow," slow=",unsigned(slowPercent));
    }
    // P20 the unit this character's client controls (a driven vehicle or a possessed creature, the seat machinery's hull):
    // its held DISABLE_GRAVITY / CAN_FLY as the client's own (SMSG_MOVE_GRAVITY_DISABLE / ENABLE, SMSG_MOVE_SET_CAN_FLY).
    if(snapshot.guid==playerGuid) {
        const auto* realm=localServiceRealm();
        const LocalUnitMovement* controlled=realm&&snapshot.vehicleGuid&&snapshot.vehicleControl?realm->unitMovement(snapshot.vehicleGuid):nullptr;
        applyLocalControlledMovement(controlled?controlled->flags:0u);
    }
    // the breath bar: a new run (or its direction changing) restarts it from the authority's value.
    if(snapshot.guid==playerGuid&&(snapshot.breathScale!=localBreathScale_||(snapshot.breathMs<0)!=(localBreathMs_<0))) {
        localBreathScale_=snapshot.breathScale;localBreathMs_=snapshot.breathMs;
        applyLocalBreathTimer(snapshot.breathMs,snapshot.breathMaxMs,snapshot.breathScale);
    }
    // the FATIGUE mirror timer (SendMirrorTimer(FATIGUE_TIMER)), the bar's index 0.
    if(snapshot.guid==playerGuid&&(snapshot.fatigueScale!=localFatigueScale_||(snapshot.fatigueMs<0)!=(localFatigueMs_<0))) {
        localFatigueScale_=snapshot.fatigueScale;localFatigueMs_=snapshot.fatigueMs;
        applyLocalBreathTimer(snapshot.fatigueMs,60000,snapshot.fatigueScale,0);
    }
    // the authority's stand state: food and drink sit the character
    // down; a move, a cast or a hostile spell stands it up. The presentation
    // follows each change of it, as SMSG_STANDSTATE_UPDATE does.
    if(snapshot.guid==playerGuid&&snapshot.standState!=localAuthorityStandState_) {
        localAuthorityStandState_=snapshot.standState;
        if(!snapshot.dead)applyLocalStandState(snapshot.standState);
    }
    // a change of the hidden helm or cloak redraws the model as an equipment change does.
    const auto hiddenBefore = localAppearanceHidden_.find(snapshot.guid);
    const bool appearanceChanged = hiddenBefore == localAppearanceHidden_.end() || hiddenBefore->second != snapshot.hideAppearance;
    localAppearanceHidden_[snapshot.guid] = snapshot.hideAppearance;
    if (snapshot.guid == playerGuid && appearanceChanged) {
        helmVisible_ = !(snapshot.hideAppearance & 1); cloakVisible_ = !(snapshot.hideAppearance & 2);
        markOnlineEquipmentDirty();
    }
    // a new guild emblem redraws a worn Guild Tabard as an equipment change does.
    bool emblemChanged = false;
    {
        std::array<uint8_t,5> emblem{};
        const bool has = snapshot.guid == playerGuid ? localGuildEmblem(emblem) : guildEmblemOf(snapshot.guid, emblem);
        std::array<uint8_t,6> seen{}; seen[0] = has ? 1 : 0; std::copy(emblem.begin(), emblem.end(), seen.begin() + 1);
        const auto before = localEmblemSeen_.find(snapshot.guid);
        emblemChanged = before != localEmblemSeen_.end() && before->second != seen;
        localEmblemSeen_[snapshot.guid] = seen;
        if (emblemChanged && snapshot.guid == playerGuid) markOnlineEquipmentDirty();
    }
    const bool equipmentChanged = formChanged || appearanceChanged || emblemChanged || !localEquipmentVisuals_.count(snapshot.guid) ||
        localEquipmentVisuals_[snapshot.guid] != snapshot.equipment;
    localEquipmentVisuals_[snapshot.guid] = snapshot.equipment;
    if (snapshot.guid == playerGuid) {
        const auto regen=localRegenerationRates(snapshot,content);
        const auto auraMana=localRegenerationAuraManaPer5(snapshot,content)/5.0;
        const float manaRegen=float(regen.manaPerSecond+auraMana),manaInterrupted=float(regen.manaInterruptedPerSecond+auraMana);
        const bool regenChanged=playerManaRegen_!=manaRegen||playerManaRegenCasting_!=manaInterrupted;
        playerManaRegen_=manaRegen;playerManaRegenCasting_=manaInterrupted;
        if(regenChanged)LOG_INFO("[LOCAL_REGEN] class=",unsigned(snapshot.classId)," level=",unsigned(snapshot.level),
            " form=",snapshot.formSpellId," source=",regen.sourceValues," manaPerSecond=",manaRegen,
            " interruptedPerSecond=",manaInterrupted," timedAuraPerSecond=",auraMana," talents=",snapshot.talents.size());
        // the character sheet's derived stats (about a dozen full
        // localMeleeStats rebuilds) refresh at 8 Hz, at once on a change of
        // equipment, form or level; they only feed the sheet and addon events.
        static std::chrono::steady_clock::time_point sheetAt{};
        static uint32_t sheetLevel=0;
        const auto sheetNow=std::chrono::steady_clock::now();
        const bool sheetDue=equipmentChanged||sheetLevel!=snapshot.level||sheetNow-sheetAt>=std::chrono::milliseconds(125);
        bool meleeChanged=false;
        if(sheetDue){sheetAt=sheetNow;sheetLevel=snapshot.level;
        const auto melee=localMeleeStats(snapshot,content);const auto armor=int32_t(localMeleeArmor(snapshot,content));
        const std::array<float,2> meleeSpeeds{localMeleeSpeed(snapshot,content),melee.offHand?localMeleeSpeed(snapshot,content,true):0.f};
        meleeChanged=localMeleePresentationSpeeds_!=meleeSpeeds||playerArmorRating_!=armor||equipmentChanged||playerMeleeAP_!=int32_t(melee.attackPower)||playerCritPct_!=melee.crit||
            playerDodgePct_!=melee.dodge||playerParryPct_!=melee.parry||playerBlockPct_!=melee.block||serverPlayerLevel_!=snapshot.level;
        for(size_t i=0;i<5;++i){meleeChanged=meleeChanged||playerStats_[i]!=melee.attributes[i];playerStats_[i]=melee.attributes[i];}
        localMeleePresentationSpeeds_=meleeSpeeds;
        playerArmorRating_=armor;playerMeleeAP_=int32_t(melee.attackPower);playerCritPct_=melee.crit;playerDodgePct_=melee.dodge;
        playerParryPct_=melee.parry;playerBlockPct_=melee.block;
        // UNIT_FIELD_RESISTANCES 1..6: the character's buffs and the creature views.
        const auto resistances=localPlayerResistances(snapshot,content);
        for(size_t i=0;i<6;++i){meleeChanged=meleeChanged||playerResistances_[i]!=int32_t(resistances[i]);playerResistances_[i]=int32_t(resistances[i]);}
        constexpr size_t ratingSlots[]={1,2,3,4,5,8,17,23};
        for(size_t i=0;i<8;++i){meleeChanged=meleeChanged||playerCombatRatings_[ratingSlots[i]]!=melee.ratings[i];playerCombatRatings_[ratingSlots[i]]=melee.ratings[i];}
        const auto spellCrit=localSpellCritStats(snapshot,content);
        const auto rangedCritRating=localRangedCritRating(snapshot,content);
        const auto rangedCrit=localRangedCritChance(snapshot,content);
        bool spellCritChanged=playerCombatRatings_[10]!=spellCrit.itemRating+spellCrit.auraRating||playerCombatRatings_[9]!=rangedCritRating||playerRangedCritPct_!=rangedCrit;
        playerRangedCritPct_=rangedCrit;
        playerCombatRatings_[9]=rangedCritRating;
        playerCombatRatings_[10]=spellCrit.itemRating+spellCrit.auraRating;
        // PLAYER_FIELD_COMBAT_RATING_1 + CR_HASTE_SPELL: the equipment's rating.
        const auto spellHasteRating=localSpellHasteRating(snapshot,content);
        spellCritChanged=spellCritChanged||playerCombatRatings_[19]!=spellHasteRating;playerCombatRatings_[19]=spellHasteRating;
        for(size_t school=0;school<7;++school){const float crit=school?std::clamp(spellCrit.crit+localSchoolSpellCritBonus(snapshot,content,unsigned(school)),0.f,100.f):0.f;
            spellCritChanged=spellCritChanged||playerSpellCritPct_[school]!=crit;playerSpellCritPct_[school]=crit;}
        // PLAYER_FIELD_MOD_DAMAGE_DONE_POS (schools 1-6) and
        // PLAYER_FIELD_MOD_HEALING_DONE_POS: the equipment's spell power; 3.84
        // per school with the totems' auras (Player::UpdateSpellDamageAndHealingBonus:
        // SpellBaseDamageBonusDone(1 << school), SpellBaseHealingBonusDone(all)).
        const auto spellHealing=localPlayerSpellPower(snapshot,content,true,127u);
        for(size_t school=1;school<7;++school){const auto spellDamage=localPlayerSpellPower(snapshot,content,false,1u<<school);
            spellCritChanged=spellCritChanged||playerSpellDmgBonus_[school]!=spellDamage;playerSpellDmgBonus_[school]=spellDamage;}
        spellCritChanged=spellCritChanged||playerHealBonus_!=spellHealing;playerHealBonus_=spellHealing;
        if(spellCritChanged)fireAddonEvent("COMBAT_RATING_UPDATE",{});
        } // 4.72 sheetDue
        for(const auto& v:snapshot.meleeViews){
            if(snapshot.meleeViewPositionRevision!=snapshot.positionRevision||!v.serial||(localMeleePresentationSerial_&&int32_t(v.serial-localMeleePresentationSerial_)<=0))continue;
            localMeleePresentationSerial_=v.serial;if(!combatHandler_)continue;
            using T=CombatTextEntry::Type;T type=v.healing?T::HEAL:(v.spell?T::SPELL_DAMAGE:T::MELEE_DAMAGE);
            switch(v.outcome){case LocalMeleeOutcome::Miss:type=T::MISS;break;case LocalMeleeOutcome::Dodge:type=T::DODGE;break;
                case LocalMeleeOutcome::Parry:type=T::PARRY;break;case LocalMeleeOutcome::Critical:type=v.healing?T::CRIT_HEAL:T::CRIT_DAMAGE;break;
                case LocalMeleeOutcome::Glancing:type=T::GLANCING;break;case LocalMeleeOutcome::Crushing:type=T::CRUSHING;break;
                // The original combat-text vocabulary already declares these.
                case LocalMeleeOutcome::Resist:type=T::RESIST;break;case LocalMeleeOutcome::Immune:type=T::IMMUNE;break;
                case LocalMeleeOutcome::Deflect:type=T::DEFLECT;break;default:break;}
            // A zero-amount outcome still renders: the damage-nullifying
            // predicate, not the melee-avoidance one, decides that.
            // A full resist is one RESIST line carrying the resisted amount,
            // as the network realm's SMSG_SPELLNONMELEEDAMAGELOG renders it
            // (combat_handler.cpp:780-781); a partial resist is the damage line
            // followed by a RESIST line, exactly like a partial block.
            const bool fullResistLine=v.outcome==LocalMeleeOutcome::Resist&&v.resisted;
            const bool outgoing=v.source==playerGuid || (snapshot.vehicleGuid && v.source==snapshot.vehicleGuid);
            if((v.amount||localOutcomeNullifiesDamage(v.outcome))&&!fullResistLine)combatHandler_->addCombatText(type,int32_t(v.amount),v.spell,outgoing,0,v.source,v.target);
            if(v.blocked)combatHandler_->addCombatText(T::BLOCK,int32_t(v.blocked),v.spell,outgoing,0,v.source,v.target);
            if(v.resisted)combatHandler_->addCombatText(T::RESIST,int32_t(v.resisted),v.spell,outgoing,0,v.source,v.target);
        }
        if(comboPoints_!=snapshot.comboPoints||comboTarget_!=snapshot.comboTarget){
            comboPoints_=snapshot.comboPoints;comboTarget_=snapshot.comboTarget;
            fireAddonEvent("PLAYER_COMBO_POINTS",{});fireAddonEvent("UNIT_COMBO_POINTS",{"player"});
            fireAddonEvent("ACTIONBAR_UPDATE_USABLE",{});fireAddonEvent("SPELL_UPDATE_USABLE",{});
        }
        if(formChanged&&form&&form->bar){
            const size_t first=(6+form->bar-1)*SLOTS_PER_BAR;
            bool empty=first+SLOTS_PER_BAR<=actionBar.size();
            for(size_t i=first;empty&&i<first+SLOTS_PER_BAR;++i)empty=actionBar[i].id==0;
            if(empty){
                actionBar[first].type=ActionBarSlot::SPELL;actionBar[first].id=SPELL_ID_ATTACK;
                size_t slot=first+1;
                for(auto id:snapshot.knownSpells){const auto* d=content.spell(id);if(!d||d->passive||d->triggeredOnly||d->formId||!d->unsupportedReason.empty()||!localSpellFormReady(snapshot,*d)||
                    (d->resourceType!=255&&d->resourceType!=uint8_t(snapshot.resourceType)))continue;
                    if(slot>=first+SLOTS_PER_BAR)break;actionBar[slot].type=ActionBarSlot::SPELL;actionBar[slot++].id=id;
                }
                saveCharacterConfig();for(size_t i=first;i<first+SLOTS_PER_BAR;++i)fireAddonEvent("ACTIONBAR_SLOT_CHANGED",{std::to_string(i+1)});
            }
        }
        if(content.talentIndexReady&&(!localActionRanksInitialized_||localActionKnownSpells_!=snapshot.knownSpells)) {
            localActionRanksInitialized_=true;localActionKnownSpells_=snapshot.knownSpells;
            std::vector<size_t> changedSlots;
            for(size_t i=0;i<actionBar.size();++i) {
                auto& action=actionBar[i];if(action.type!=ActionBarSlot::SPELL||!action.id)continue;
                const auto replacement=localActionSpellRank(content,snapshot.knownSpells,action.id);
                if(replacement==action.id)continue;
                action=ActionBarSlot{};
                if(replacement){action.type=ActionBarSlot::SPELL;action.id=replacement;}
                changedSlots.push_back(i);
            }
            if(!changedSlots.empty()) {
                saveCharacterConfig();
                for(auto slot:changedSlots)fireAddonEvent("ACTIONBAR_SLOT_CHANGED",{std::to_string(slot+1)});
                fireAddonEvent("ACTIONBAR_UPDATE_STATE",{});
            }
        }
        if (!spellNameCacheLoaded_) {
            auto compact=localUiSpellMetadata<SpellNameEntry>(content);
            spellNameCache_.swap(compact);
            spellNameCacheLoaded_ = true;
            LOG_INFO("[LOCAL_FRAMEXML] compact spell metadata ready: ", spellNameCache_.size(),
                     " entries; no full Spell.dbc UI reload");
        }
        characters = {character};
        movementInfo.x = unit->getX(); movementInfo.y = unit->getY(); movementInfo.z = unit->getZ();
        movementInfo.orientation = unit->getOrientation();
        serverPlayerLevel_ = snapshot.level;
        // Publish stat events after all source fields and the level are installed.
        // Regen-only talent/aura changes still refresh the original paperdoll.
        if(meleeChanged){for(const char* event:{"UNIT_RESISTANCES","UNIT_STATS","UNIT_ATTACK_POWER","UNIT_DAMAGE","UNIT_ATTACK_SPEED","UNIT_RANGEDDAMAGE","UNIT_DEFENSE"})fireAddonEvent(event,{"player"});fireAddonEvent("COMBAT_RATING_UPDATE",{});}
        else if(regenChanged)fireAddonEvent("UNIT_STATS",{"player"});
        if(spellHandler_){
            // per-specialization action bars: buying the second group
            // copies the bar (Player::UpdateSpecCount), a switch trades them
            // (ActivateSpec loads the new group's character_action rows).
            if(snapshot.talentGroupCount==2&&!inactiveActionBarValid_) {
                for(size_t i=0;i<actionBar.size();++i){inactiveActionBar_[i]=ActionBarSlot{};inactiveActionBar_[i].type=actionBar[i].type;inactiveActionBar_[i].id=actionBar[i].id;}
                inactiveActionBarValid_=true;actionBarGroup_=snapshot.activeTalentGroup;saveCharacterConfig();
            }
            if(snapshot.talentGroupCount==2&&inactiveActionBarValid_&&snapshot.activeTalentGroup!=actionBarGroup_) {
                for(size_t i=0;i<actionBar.size();++i) {
                    ActionBarSlot incoming=inactiveActionBar_[i];
                    inactiveActionBar_[i]=ActionBarSlot{};inactiveActionBar_[i].type=actionBar[i].type;inactiveActionBar_[i].id=actionBar[i].id;
                    actionBar[i]=ActionBarSlot{};actionBar[i].type=incoming.type;actionBar[i].id=incoming.id;
                }
                actionBarGroup_=snapshot.activeTalentGroup;saveCharacterConfig();
                fireAddonEvent("ACTIONBAR_SLOT_CHANGED",{"0"});
            }
            spellHandler_->syncLocalTalents(snapshot.talents,snapshot.inactiveTalents,snapshot.glyphs,snapshot.inactiveGlyphs,
                                            snapshot.talentGroupCount,snapshot.activeTalentGroup,snapshot.level);
            auto& list=spellHandler_->getPlayerAurasMut();
            const auto now=uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
            // Timed stat auras, healing views and derived area aura applications,
            // in that fixed order and bounded by the presentation (see
            // include/game/local_aura_presentation.hpp). An area aura row carries
            // zero durations - the buff has no timer - and its own flag byte,
            // whose effect bits are empty when a dominant source stripped it.
            const auto* objectiveRealm=localServiceRealm();
            const auto objectiveRows=objectiveRealm?localWsgAuraRows(snapshot,objectiveRealm->battlegroundObjectiveView(),objectiveRealm->wsgSpellMetadata()):std::vector<LocalOwnerAuraView>{};
            const auto ordinary=localOwnerAuraCount(snapshot);
            const auto count=ordinary+objectiveRows.size();
            bool changed=list.size()!=count;
            for(size_t i=0;i<count&&!changed;++i){const auto a=i<ordinary?localOwnerAuraAt(snapshot,content,i):objectiveRows[i-ordinary];
                changed=list[i].spellId!=a.spellId||list[i].casterGuid!=a.casterGuid||list[i].charges!=a.stacks||
                    list[i].flags!=a.flags||list[i].maxDurationMs!=int64_t(a.durationMs)||
                    std::abs(int64_t(list[i].getRemainingMs(now))-a.remainingMs)>1500;
            }
            list.resize(count);
            for(size_t i=0;i<count;++i){const auto a=i<ordinary?localOwnerAuraAt(snapshot,content,i):objectiveRows[i-ordinary];auto& slot=list[i];
                slot.spellId=a.spellId;slot.flags=a.flags;slot.level=snapshot.level;slot.charges=a.stacks;
                slot.durationMs=a.remainingMs;slot.maxDurationMs=a.durationMs;slot.casterGuid=a.casterGuid;slot.receivedAtMs=now;
            }
            spellHandler_->mirrorAurasByGuid(snapshot.guid,list);
            if(changed&&addonEventCallback_){addonEventCallback_("UNIT_AURA",{"player"});addonEventCallback_("PLAYER_AURAS_CHANGED",{});}
        }
        playerXp_ = snapshot.xp;
        playerNextLevelXp_ = snapshot.xpToLevel;
        playerMoneyCopper_ = snapshot.money;
        if(playerHonorPoints_!=snapshot.honorPoints) {
            playerHonorPoints_=snapshot.honorPoints;
            if(addonEventCallback_){addonEventCallback_("HONOR_CURRENCY_UPDATE",{});addonEventCallback_("CURRENCY_DISPLAY_UPDATE",{});} // 4.1914
        }
        // the kill counters: PLAYER_PVP_KILLS_CHANGED as the update fields change.
        const uint32_t today=snapshot.honorKillDay==uint32_t(std::time(nullptr)/86400)?snapshot.todayHonorableKills:0u;
        if(playerLifetimeHonorableKills_!=snapshot.lifetimeHonorableKills||playerTodayHonorableKills_!=today) {
            // P20 LAN268 the kill's SMSG_PVP_CREDIT is the owner's kill notice now (updateLocalKillLog).
            playerLifetimeHonorableKills_=snapshot.lifetimeHonorableKills;playerTodayHonorableKills_=today;
            if(addonEventCallback_)addonEventCallback_("PLAYER_PVP_KILLS_CHANGED",{"player"});
        }
        honorKillsSynced_=true;
        if(playerArenaPointsRef()!=snapshot.arenaPoints) {
            playerArenaPointsRef()=snapshot.arenaPoints;
            if(addonEventCallback_)addonEventCallback_("ARENA_POINTS_UPDATE",{});
        }
        if(snapshot.classId==6) for(size_t i=0;i<playerRunes_.size();++i) {
            auto& rune=playerRunes_[i];
            const auto type=static_cast<RuneType>(snapshot.runeTypes[i]);
            const auto remaining=std::min(snapshot.runeCooldownMs[i],kLocalRuneRechargeMs);
            const bool ready=remaining==0;
            const float fraction=1.0f-float(remaining)/kLocalRuneRechargeMs;
            const bool changed=rune.type!=type||rune.ready!=ready||fraction+0.05f<rune.readyFraction;
            rune.type=type;rune.ready=ready;rune.readyFraction=fraction;
            if(changed)fireRuneUpdate(static_cast<uint32_t>(i));
        }
        presentLocalCast(snapshot, content);
        // the worn items' durability (ITEM_FIELD_DURABILITY): a change redraws the slots and fires
        // UPDATE_INVENTORY_DURABILITY for the durability figure.
        std::array<uint32_t,19> wornDurability{};
        for(size_t i=0;i<snapshot.equipment.size()&&i<wornDurability.size();++i)
            if(const auto* stack=localWornStack(snapshot,i))wornDurability[i]=stack->instance.curDurability|(stack->instance.maxDurability<<16);
        const bool durabilityChanged=wornDurability!=localWornDurability_;
        localWornDurability_=wornDurability;
        if(durabilityChanged&&addonEventCallback_)addonEventCallback_("UPDATE_INVENTORY_DURABILITY",{});
        if (equipmentChanged || durabilityChanged) {
            for (size_t i = 0; i < snapshot.equipment.size(); ++i) {
                ItemDef visual{};
                if (const auto* item = localEquippedItem(snapshot, &content, i, LocalEquipmentSource::AuthoritySnapshot)) {
                    visual.itemId = item->id;
                    visual.name = item->name;
                    visual.displayInfoId = item->displayId;
                    visual.inventoryType = types[static_cast<size_t>(kLocalEquipmentVisualSlots[i])];
                    visual.armor = item->armor;
                    visual.damageMin = visual.damageMax = static_cast<float>(item->attack);
                    visual.delayMs = 2000;
                    if(const auto* stack=localWornStack(snapshot,i)){visual.curDurability=stack->instance.curDurability;visual.maxDurability=stack->instance.maxDurability;
                        visual.randomPropertyId=stack->instance.randomPropertyId;visual.suffixFactor=stack->instance.suffixFactor;} // 4.872, 4.971
                    if(const auto* source=localMeleeItem(item->id);source&&source->itemClass==2&&!source->scaling&&source->damage[0]<=source->damage[1]&&source->damage[2]<=source->damage[3]){
                        visual.damageMin=source->damage[0]+source->damage[2];visual.damageMax=source->damage[1]+source->damage[3];visual.delayMs=source->delay;
                    }
                }
                inventory.setEquipSlot(kLocalEquipmentVisualSlots[i], visual);
            }
        }
        if (playerHealthCallback_) playerHealthCallback_(snapshot.health, snapshot.maxHealth);
        if ((event.deathPose || event.respawn) && standStateCallback_)
            standStateCallback_(snapshot.dead && !snapshot.ghost ? 7 : 0);
        // A nonlethal wound must not visually cancel a wind-up that the
        // authority still runs, including its replicated pushback delay.
        if (event.wound && !localCastPresentation_.activeSpell && !localCastCommittedThisFrame_ && hitReactionCallback_)
            hitReactionCallback_(playerGuid, HitReaction::WOUND);
        if (event.wound && services_.audioCoordinator)
            if (auto* activity = services_.audioCoordinator->getActivitySoundManager()) activity->playWound();
        if (event.deathSound && services_.audioCoordinator)
            if (auto* activity = services_.audioCoordinator->getActivitySoundManager()) activity->playDeath();
        if (event.levelUp && levelUpCallback_) {
            levelUpCallback_(snapshot.level);
            LOG_INFO("[LOCAL_PRESENTATION] level-up level=", unsigned(snapshot.level));
        }
        if (snapshot.level != localLevelUpLevel_) {
            // Player::GiveLevel's SMSG_LEVELUP_INFO raises PLAYER_LEVEL_UP: the level, then the create
            // health and mana deltas (player_class_stats basehealth/basemana) and the five create stat deltas
            // (player_levelstats), new level against the old one. ChatFrame's LEVEL_UP lines read all nine.
            // The fourth argument is the client's own talent point count for the step (one from level 10,
            // CalculateTalentPoints); this path sends it like the client derives it.
            const auto pools = localResourcePools(snapshot, content);
            const auto stats = localMeleeStats(snapshot, content);
            // Only a level the presentation saw gained (not a character switch or the first snapshot).
            if (event.levelUp && localLevelUpLevel_ && snapshot.level > localLevelUpLevel_) {
                std::vector<std::string> args{std::to_string(snapshot.level),
                    std::to_string(int64_t(pools.baseHealth) - int64_t(localLevelUpHealth_)),
                    std::to_string(int64_t(pools.baseMana) - int64_t(localLevelUpMana_)),
                    std::to_string(snapshot.level >= 10 ? int(snapshot.level) - std::max(9, int(localLevelUpLevel_)) : 0)};
                for (size_t i = 0; i < 5; ++i) args.push_back(std::to_string(stats.base[i] - localLevelUpStats_[i]));
                fireAddonEvent("PLAYER_LEVEL_UP", args);
                GlyphSockets::fireSocketChanges(localLevelUpLevel_, snapshot.level,
                    [&](const char* ev, std::string socket) { fireAddonEvent(ev, {std::move(socket)}); });
                // into a new ten-level battleground bracket (see the external realm's SMSG_LEVELUP_INFO).
                if (snapshot.level / 10 != localLevelUpLevel_ / 10) fireAddonEvent("PVPQUEUE_ANYWHERE_UPDATE_AVAILABLE", {});
            }
            localLevelUpLevel_ = snapshot.level; localLevelUpHealth_ = pools.baseHealth; localLevelUpMana_ = pools.baseMana;
            localLevelUpStats_ = stats.base;
        }
        const auto progress = localProgressPresentation_.observe(snapshot);
        if (auto* audio = services_.audioCoordinator) if (auto* ui = audio->getUiSoundManager()) {
            if (progress.questRewarded) ui->playQuestComplete();
            else if (progress.questAccepted) ui->playQuestActivate();
            else if (progress.objectiveUpdated) ui->playQuestUpdate();
            if (progress.itemReceived) ui->playLootItem();
            if (progress.moneyReceived) ui->playLootCoinSmall();
        }
        return equipmentChanged;
    }
    // LAN134 remote character aura cache.
    if(spellHandler_) {
        const auto now=uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
        const auto* prior=spellHandler_->getUnitAuras(snapshot.guid);
        const auto count=snapshot.dead||snapshot.ghost||!snapshot.health?size_t(0):
            std::min(snapshot.publicAuraIconsReady?snapshot.publicAuraIcons.size():localOwnerAuraCount(snapshot),kLocalMaxPublicAuraIcons);
        std::vector<AuraSlot> auras;auras.reserve(count);
        bool changed=!prior?count!=0:prior->size()!=count;
        for(size_t i=0;i<count;++i){
            const auto a=snapshot.publicAuraIconsReady?snapshot.publicAuraIcons[i]:localOwnerAuraAt(snapshot,content,i);
            if(!changed){const auto& old=(*prior)[i];changed=old.spellId!=a.spellId||old.casterGuid!=a.casterGuid||
                old.charges!=a.stacks||old.flags!=a.flags||old.maxDurationMs!=int64_t(a.durationMs)||
                std::abs(int64_t(old.getRemainingMs(now))-a.remainingMs)>1500;}
            AuraSlot slot;slot.spellId=localDisplaySpellId(a.spellId);slot.flags=a.flags;slot.level=snapshot.level;slot.charges=a.stacks;
            slot.durationMs=a.remainingMs;slot.maxDurationMs=a.durationMs;slot.casterGuid=a.casterGuid;slot.receivedAtMs=now;
            auras.push_back(slot);
        }
        spellHandler_->mirrorAurasByGuid(snapshot.guid,auras);
        if(changed&&addonEventCallback_){
            if(getTargetGuid()==snapshot.guid)addonEventCallback_("UNIT_AURA",{"target"});
            if(getFocusGuid()==snapshot.guid)addonEventCallback_("UNIT_AURA",{"focus"});
            if(getMouseoverGuid()==snapshot.guid)addonEventCallback_("UNIT_AURA",{"mouseover"});
            size_t partyIndex=0,raidIndex=0;
            // Match resolveUnitGuid: party excludes self; raid is roster order.
            for(const auto& member:getPartyData().members){
                ++raidIndex;
                if(member.guid==snapshot.guid&&raidIndex<=40)addonEventCallback_("UNIT_AURA",{"raid"+std::to_string(raidIndex)});
                if(member.guid==playerGuid)continue;
                ++partyIndex;
                if(member.guid==snapshot.guid&&partyIndex<=4)addonEventCallback_("UNIT_AURA",{"party"+std::to_string(partyIndex)});
            }
        }
    }
    // END LAN134 remote character aura cache.
    if (equipmentChanged && playerEquipmentCallback_) playerEquipmentCallback_(snapshot.guid, displays, types);
    if (event.deathPose && npcDeathCallback_) npcDeathCallback_(snapshot.guid);
    if (event.respawn && npcRespawnCallback_) npcRespawnCallback_(snapshot.guid);
    if (event.wound && hitReactionCallback_) hitReactionCallback_(snapshot.guid, HitReaction::WOUND);
    if (event.levelUp && otherPlayerLevelUpCallback_) otherPlayerLevelUpCallback_(snapshot.guid, snapshot.level);
    return false;
}

void GameHandler::greetLocalRealmNpc(const LocalRealmNpc& npc) {
    if(localExploration_ && !npc.dead && !npc.hostile && npcGreetingCallback_)
        npcGreetingCallback_(npc.guid,core::coords::serverToCanonical(glm::vec3(npc.x,npc.y,npc.z)));
}

void GameHandler::syncLocalRealmSpiritChannel(const LocalRealmNpc& npc, Unit& unit) {
    const bool active=localBgSpiritChannelActive(npc);
    if(!active&&!localSpiritChannelUnits_.count(npc.guid))return;
    setLocalBgSpiritChannelFields(unit,npc.guid,active);
    if(!active) {
        const auto prior=localSpiritChannelUnits_.find(npc.guid);
        const bool started=prior!=localSpiritChannelUnits_.end()&&prior->second;
        localSpiritChannelUnits_.erase(npc.guid);
        if(started&&spellCastAnimCallback_)spellCastAnimCallback_(npc.guid,false,true,SpellCastType::OMNI);
        return;
    }
    // Creature spawn is asynchronous. Do not consume the start edge before
    // a real render instance exists; restart when streaming replaces it.
    if(!spellCastAnimCallback_||!unitRenderInstanceResolver_){localSpiritChannelUnits_[npc.guid]=0;return;}
    const auto instance=unitRenderInstanceResolver_(npc.guid);
    if(!instance){localSpiritChannelUnits_[npc.guid]=0;return;}
    const auto previous=localSpiritChannelUnits_.find(npc.guid);
    if(previous!=localSpiritChannelUnits_.end()&&previous->second==instance)return;
    localSpiritChannelUnits_[npc.guid]=instance;
    spellCastAnimCallback_(npc.guid,true,true,SpellCastType::OMNI);
}

// P15 a character's channel as the unit fields carry it (UNIT_CHANNEL_SPELL, UNIT_FIELD_CHANNEL_OBJECT - what
// MSG_CHANNEL_START and Unit::SetChannelObjectGuid give the reference's clients): a channel cast in the cast slot (its
// castTarget; the cast bar and UNIT_SPELLCAST_CHANNEL_* come from presentLocalCast) or a script's channel outside it
// (auraChannelSpell: the Ribbon Pole's ribbon), whose start and end also loop / stop the channel animation and fire
// UNIT_SPELLCAST_CHANNEL_START / _STOP for the unit. The realm carries no duration for a script channel, so no bar runs.
void GameHandler::syncLocalCharacterChannel(const LocalRealmPlayer& snapshot, Unit& unit) {
    const bool slot=snapshot.castChanneling&&snapshot.castingSpellId;
    const uint32_t spell=slot?snapshot.castingSpellId:(snapshot.dead?0u:snapshot.auraChannelSpell);
    const uint64_t object=slot?snapshot.castTarget:(spell?snapshot.auraChannelTarget:0u);
    const auto set=[&](UF field,uint32_t value){const auto index=fieldIndex(field);if(index!=0xffff)unit.setField(index,value);};
    set(UF::UNIT_CHANNEL_SPELL,spell);
    set(UF::UNIT_FIELD_CHANNEL_OBJECT_LO,uint32_t(object));
    set(UF::UNIT_FIELD_CHANNEL_OBJECT_HI,uint32_t(object>>32));
    const uint32_t script=slot?0u:spell;
    const auto shown=localCharacterChannels_.find(snapshot.guid);
    const uint32_t before=shown!=localCharacterChannels_.end()?shown->second:0u;
    if(script==before)return;
    const std::string unitId=snapshot.guid==playerGuid?std::string("player"):guidToUnitId(snapshot.guid);
    const auto event=[&](const char* name,uint32_t id){
        if(!unitId.empty()&&addonEventCallback_)addonEventCallback_(name,{unitId,getSpellName(id),getSpellRank(id),std::to_string(id),std::to_string(id)});};
    if(before) {
        if(spellCastAnimCallback_)spellCastAnimCallback_(snapshot.guid,false,true,SpellCastType::DIRECTED);
        event("UNIT_SPELLCAST_CHANNEL_STOP",before);
    }
    if(script) {
        localCharacterChannels_[snapshot.guid]=script;
        if(spellCastAnimCallback_)spellCastAnimCallback_(snapshot.guid,true,true,object?SpellCastType::DIRECTED:SpellCastType::OMNI);
        event("UNIT_SPELLCAST_CHANNEL_START",script);
    } else localCharacterChannels_.erase(snapshot.guid);
    LOG_INFO("[LOCAL_PRESENTATION] character channel guid=",snapshot.guid," spell=",script," object=",object);
}

void GameHandler::clearLocalRealmSpiritChannel(uint64_t guid) {
    const auto prior=localSpiritChannelUnits_.find(guid);
    if(prior==localSpiritChannelUnits_.end())return;
    const bool started=prior->second!=0;localSpiritChannelUnits_.erase(prior);
    const auto entity=getEntityManager().getEntity(guid);
    if(entity&&(entity->getType()==ObjectType::UNIT||entity->getType()==ObjectType::PLAYER))
        setLocalBgSpiritChannelFields(*std::static_pointer_cast<Unit>(entity),guid,false);
    if(started&&spellCastAnimCallback_)spellCastAnimCallback_(guid,false,true,SpellCastType::OMNI);
}

void GameHandler::clearLocalRealmSpiritChannels() {
    while(!localSpiritChannelUnits_.empty())clearLocalRealmSpiritChannel(localSpiritChannelUnits_.begin()->first);
}

void GameHandler::syncLocalRealmNpc(const LocalRealmNpc& npc) {
    if (!localExploration_ || npc.mapId != currentMapId_) return;
    auto& manager = entityController_->getEntityManager();
    auto entity = manager.getEntity(npc.guid);
    const bool fresh = !entity;
    if (fresh) {
        entity = std::make_shared<Unit>(npc.guid);
        manager.addEntity(npc.guid, entity);
    }
    auto unit = std::static_pointer_cast<Unit>(entity);
    const LocalUnitPresentationState current{npc.health, npc.level, npc.targetGuid, npc.dead};
    const auto previous = localPresentationStates_.find(npc.guid);
    const auto event = localUnitPresentationEvents(
        previous != localPresentationStates_.end() ? &previous->second : nullptr, current);
    localPresentationStates_[npc.guid] = current;
    const auto p = core::coords::serverToCanonical(glm::vec3(npc.x, npc.y, npc.z));
    const float yaw = core::coords::serverToCanonicalYaw(npc.orientation);
    if (npc.transportEntry) {
        setTransportAttachment(npc.guid, ObjectType::UNIT,
            0xf1c0000000000000ULL | npc.transportEntry,
            glm::vec3(npc.transportX,npc.transportY,npc.transportZ),true,
            core::coords::serverToCanonicalYaw(npc.transportOrientation));
    } else clearTransportAttachment(npc.guid);
    if (fresh || npc.dead || npc.transportEntry) {entity->setPosition(p.x, p.y, p.z, yaw);updateLocalUnitMovement(npc.guid, 0.f);}
    else {
        const glm::vec3 destination(entity->getLatestX(), entity->getLatestY(), entity->getLatestZ());
        // P20 LAN267 the creature's spline state (UnitMovement): walk / run, root, flight, hover, its speeds.
        const float glide = updateLocalUnitMovement(npc.guid, std::sqrt(glm::dot(p - destination, p - destination)));
        if (glm::dot(p - destination, p - destination) > 0.0001f)
            entity->startMoveTo(p.x, p.y, p.z, yaw, glide);
        else entity->setOrientation(yaw);
    }
    if(spellHandler_) {
        const auto now=uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
        const auto* prior=spellHandler_->getUnitAuras(npc.guid);
        std::vector<AuraSlot> auras;auras.reserve(npc.snares.size()+npc.damageAuras.size()+npc.stormstrikeAuras.size()+npc.controls.size()+npc.npcBuffs.size());
        // The creature's own buffs (2.36 SmartAI self-casts) draw as positive
        // auras: flags without NEGATIVE (0x80), NOT_CASTER kept.
        for(const auto& b:npc.npcBuffs) {
            // one aura holds a periodic damage effect and hostile auras
            // (Frost Fever, Insect Swarm): its damage row below draws it once.
            if(std::any_of(npc.damageAuras.begin(),npc.damageAuras.end(),[&](const auto& a){return a.spellId==b.spellId&&a.casterGuid==b.casterGuid;}))continue;
            AuraSlot slot{};slot.spellId=localDisplaySpellId(b.spellId);slot.flags=0x1f;slot.level=npc.level;slot.charges=std::max<uint8_t>(1,b.stacks);
            slot.durationMs=b.indefinite?0:b.remainingMs;slot.maxDurationMs=b.indefinite?0:b.durationMs;
            slot.casterGuid=b.casterGuid;slot.receivedAtMs=now;auras.push_back(slot);
        }
        for(const auto& a:npc.controls) {
            const auto* realm=localServiceRealm();const auto* d=realm?realm->content().spell(a.spellId):nullptr;
            AuraSlot slot{};slot.spellId=localDisplaySpellId(a.spellId);slot.flags=0x9f;slot.level=npc.level;slot.charges=1;
            slot.durationMs=a.remainingMs;slot.maxDurationMs=d?d->durationMs:a.remainingMs;
            slot.casterGuid=a.casterGuid;slot.receivedAtMs=now;auras.push_back(slot);
        }
        for(const auto& a:npc.snares) {
            const auto* realm=localServiceRealm();const auto* d=realm?realm->content().spell(a.spellId):nullptr;
            AuraSlot slot{};slot.spellId=localDisplaySpellId(a.spellId);slot.flags=0x9f;slot.level=npc.level;slot.charges=1;
            slot.durationMs=a.remainingMs;slot.maxDurationMs=d?d->durationMs:a.remainingMs;
            slot.casterGuid=a.casterGuid;slot.receivedAtMs=now;auras.push_back(slot);
        }
        for(const auto& a:npc.damageAuras) {
            AuraSlot slot{};slot.spellId=localDisplaySpellId(a.spellId);slot.flags=0x9f;slot.level=npc.level;slot.charges=a.stacks;
            slot.durationMs=a.remainingMs;slot.maxDurationMs=a.durationMs;slot.casterGuid=a.casterGuid;slot.receivedAtMs=now;auras.push_back(slot);
        }
        for(const auto& a:npc.stormstrikeAuras) {
            AuraSlot slot{};slot.spellId=localDisplaySpellId(a.spellId);slot.flags=0x9f;slot.level=npc.level;slot.charges=a.charges;
            slot.durationMs=a.remainingMs;slot.maxDurationMs=12000;slot.casterGuid=a.casterGuid;slot.receivedAtMs=now;auras.push_back(slot);
        }
        bool changed=!prior?!auras.empty():prior->size()!=auras.size();
        if(!changed&&prior)for(size_t i=0;i<auras.size();++i) {
            const auto& old=(*prior)[i];const auto& a=auras[i];
            if(old.spellId!=a.spellId||old.casterGuid!=a.casterGuid||old.charges!=a.charges||old.maxDurationMs!=a.maxDurationMs||
               std::abs(int64_t(old.getRemainingMs(now))-a.durationMs)>1500){changed=true;break;}
        }
        spellHandler_->mirrorAurasByGuid(npc.guid,auras);
        if(changed&&addonEventCallback_&&getTargetGuid()==npc.guid)addonEventCallback_("UNIT_AURA",{"target"});
    }
    if(getTargetGuid()==npc.guid)if(const auto* realm=localServiceRealm())if(const auto* player=realm->localPlayer()) {
        const auto threat=localThreatView(npc,*player);
        const std::array<uint64_t,4> signature{threat.amount,threat.rawBasisPoints,threat.scaledBasisPoints,uint64_t(threat.status)|(uint64_t(threat.present)<<8)};
        if(localThreatTargetGuid_!=npc.guid||localThreatTargetSignature_!=signature) {
            localThreatTargetGuid_=npc.guid;localThreatTargetSignature_=signature;
            if(addonEventCallback_){addonEventCallback_("UNIT_THREAT_LIST_UPDATE",{"target"});addonEventCallback_("UNIT_THREAT_SITUATION_UPDATE",{"player"});}
        }
    }
    unit->setName(npc.name);
    unit->setEntry(npc.entry);
    // the latest control's transform model (Polymorph, Hex), else
    // Unit::RestoreDisplayId's native one; a change rebuilds the model.
    uint32_t shownDisplay=localNpcShownDisplay(npc); // P13 an item aura's transform too
    // SmartAI's SetObjectScale and its weapons (UNIT_VIRTUAL_ITEM_SLOT_ID) rebuild the model as a display change does.
    const float shownScale=localNpcShownScale(npc)>0.f?localNpcShownScale(npc):1.0f; // a MOD_SCALE debuff too
    const auto shownItems=npc.npcEquipSet?npc.npcEquipOverride:localCreatureEquipment(npc.spawnId,npc.entry);
    bool looksChanged=false;
    if(!fresh){
        const auto scaleIt=localScaleVisuals_.find(npc.guid);
        looksChanged=(scaleIt!=localScaleVisuals_.end()?scaleIt->second:1.0f)!=shownScale;
        for(uint16_t i=0;i<3;++i)if(unit->getField(uint16_t(56+i))!=shownItems[i])looksChanged=true;
    }
    const bool displayChanged=!fresh&&((unit->getDisplayId()&&unit->getDisplayId()!=shownDisplay)||looksChanged);
    unit->setDisplayId(shownDisplay);
    unit->setLevel(npc.level);
    unit->setHealth(npc.health);
    unit->setMaxHealth(npc.maxHealth);
    const auto* spiritRealm=localServiceRealm();
    const auto* spiritDefinition=spiritRealm?spiritRealm->content().npc(npc.entry):nullptr;
    unit->setNpcFlags(localNpcServicePresentationFlags(npc,spiritDefinition));
    unit->setHostile(npc.hostile);
    unit->setFactionTemplate(npc.hostile ? 14 : 12);
    // 2.79: a feign death aura (spell_gen_feign_death_all_flags) looks dead.
    unit->setDynamicFlags((npc.dead || localNpcFeignDead(npc) || (npc.npcDynamicFlags & UNIT_DYNFLAG_DEAD) ? UNIT_DYNFLAG_DEAD : 0) | // 4.1088 SmartAI's dynamic flags
                          (npc.lootable ? UNIT_DYNFLAG_LOOTABLE : 0));
    // P04: the authority's control list, expressed in the field the client
    // already carries. Nothing else is needed - the entity has the field and
    // the pick and nameplate code already read it.
    // UNIT_FLAG_SKINNABLE: the looted corpse a gatherer may skin.
    // UNIT_FLAG_POSSESSED (0x01000000) while a character possesses it (Unit::SetCharmedBy, CHARM_TYPE_POSSESS).
    unit->setUnitFlags((localNpcStunned(npc) ? UNIT_FLAG_STUNNED : 0u) |
                       (localNpcSilenced(npc) ? UNIT_FLAG_SILENCED : 0u) |
                       (npc.skinnable ? 0x04000000u : 0u) |
                       (npc.npcPossessedBy ? 0x01000000u : 0u));
    // UNIT_FIELD_CHARMEDBY: the possessor (UnitIsCharmed); the possessor's own UNIT_FIELD_CHARM is set with its snapshot.
    if (const auto charmedBy = fieldIndex(UF::UNIT_FIELD_CHARMEDBY); charmedBy != 0xFFFF) {
        entity->setField(charmedBy, static_cast<uint32_t>(npc.npcPossessedBy & 0xFFFFFFFFULL));
        entity->setField(uint16_t(charmedBy + 1), static_cast<uint32_t>(npc.npcPossessedBy >> 32));
    }
    // Creature::LoadCreaturesAddon: the emote state and mount the model spawns with.
    const auto* addon = localCreatureAddon(npc.spawnId, npc.entry);
    if (fresh || event.respawn) {
        unit->setNpcEmoteState(addon ? addon->emote : 0u);
        // the mount model under the creature (the remote rider path).
        const uint32_t addonMount = npc.npcMountSet ? npc.npcMountOverride : addon ? addon->mount : 0u; // 4.1087 SmartAI's
        if (unit->getMountDisplayId() != addonMount && otherPlayerMountCallback_) otherPlayerMountCallback_(npc.guid, addonMount);
        unit->setMountDisplayId(addonMount);
        // Creature::LoadEquipment: UNIT_VIRTUAL_ITEM_SLOT_ID (56-58) for the weapons the model holds.
        for (uint16_t i = 0; i < 3; ++i) unit->setField(uint16_t(56 + i), shownItems[i]);
        if (npc.npcEmoteStateSet) unit->setNpcEmoteState(npc.npcEmoteState);
    } else {
        for (uint16_t i = 0; i < 3; ++i) unit->setField(uint16_t(56 + i), shownItems[i]); // 4.1087
        // SmartAI's Mount / Dismount, else the addon's mount.
        const uint32_t wantedMount = npc.npcMountSet ? npc.npcMountOverride : (addon ? addon->mount : 0u);
        if (unit->getMountDisplayId() != wantedMount) {
            if (otherPlayerMountCallback_) otherPlayerMountCallback_(npc.guid, wantedMount);
            unit->setMountDisplayId(wantedMount);
        }
        // SMART_ACTION_SET_EMOTE_STATE: the state loop changes as UNIT_NPC_EMOTESTATE does online.
        const uint32_t wanted = npc.npcEmoteStateSet ? npc.npcEmoteState : (addon ? addon->emote : 0u);
        if (unit->getNpcEmoteState() != wanted) {
            unit->setNpcEmoteState(wanted);
            const uint32_t animId = wanted ? rendering::AnimationController::getEmoteAnimByEmotesId(wanted) : 0;
            if (emoteAnimCallback_ && (!wanted || animId)) emoteAnimCallback_(npc.guid, animId, true);
        }
    }
    if (displayChanged && creatureDespawnCallback_ && creatureSpawnCallback_) {
        creatureDespawnCallback_(npc.guid);
        creatureSpawnCallback_(npc.guid, shownDisplay, p.x, p.y, p.z, yaw, shownScale);
        localScaleVisuals_[npc.guid]=shownScale;
    }
    if (fresh && creatureSpawnCallback_) {
        creatureSpawnCallback_(npc.guid, shownDisplay, p.x, p.y, p.z, yaw, shownScale);
        localScaleVisuals_[npc.guid]=shownScale;
        LOG_INFO("[LOCAL_GAMEPLAY] creature spawn entry=", npc.entry, " name=", npc.name,
                 " guid=", npc.guid, " display=", npc.displayId);
    }
    // the addon's stand state (sitting, sleeping, kneeling...) while the creature is alive and out of combat;
    // an engaged creature stands (its retained pose is cleared) and takes it again after.
    // SMART_ACTION_SET/REMOVE_UNIT_FIELD_BYTES_1: byte 0 (UNIT_STAND_STATE) replaces the addon's.
    if (emoteAnimCallback_) {
        const uint8_t stand = npc.npcBytes1Set ? uint8_t(npc.npcBytes1 & 0xffu) : (addon ? uint8_t(addon->standState) : 0u);
        const bool emoting = npc.npcEmoteStateSet ? npc.npcEmoteState != 0 : (addon && addon->emote);
        const uint32_t pose = emoting ? 0u : localStandStateAnimation(stand);
        const uint32_t want = pose && !npc.dead && !npc.targetGuid ? pose : 0u;
        const auto shownIt = localAddonPoses_.find(npc.guid);
        const uint32_t shown = shownIt != localAddonPoses_.end() ? shownIt->second : 0u;
        if (want != shown || ((fresh || event.respawn) && want)) {
            if (want) localAddonPoses_[npc.guid] = want; else localAddonPoses_.erase(npc.guid);
            emoteAnimCallback_(npc.guid, want, true);
        }
    }
    if (event.deathPose && npcDeathCallback_) npcDeathCallback_(npc.guid);
    syncLocalRealmSpiritChannel(npc,*unit);
    // P19 a creature's channel as its unit fields carry it (UNIT_CHANNEL_SPELL, UNIT_FIELD_CHANNEL_OBJECT: the channel spell
    // and its target) - what the channel beams read; the battleground spirit guide's own channel keeps its fields.
    if(!localBgSpiritChannelActive(npc)) {
        const bool channel=npc.npcCastingSpellId&&npc.npcChanneling&&!npc.dead;
        const uint64_t object=channel?npc.npcCastTargetGuid:0u;
        const auto set=[&](UF field,uint32_t value){const auto index=fieldIndex(field);if(index!=0xffff)unit->setField(index,value);};
        set(UF::UNIT_CHANNEL_SPELL,channel?npc.npcCastingSpellId:0u);
        set(UF::UNIT_FIELD_CHANNEL_OBJECT_LO,uint32_t(object));
        set(UF::UNIT_FIELD_CHANNEL_OBJECT_HI,uint32_t(object>>32));
    }
    // the creature's cast or channel for the target / focus / boss cast bars (UnitCastingInfo,
    // UnitChannelInfo, UNIT_SPELLCAST_*): the realm's npcCastingSpellId with its remaining time; the total is
    // the spell's cast time (a channel: its duration), at least what remains.
    if(spellHandler_) {
        const auto* realm=localServiceRealm();const auto* d=realm&&npc.npcCastingSpellId?realm->content().spell(npc.npcCastingSpellId):nullptr;
        const bool channel=npc.npcCastingSpellId&&npc.npcChanneling;
        const uint32_t remainingMs=channel?npc.npcChannelRemainingMs:npc.npcCastRemainingMs;
        const uint32_t totalMs=d?(channel?d->durationMs:d->castTimeMs):0;
        // A cast with no time left to run is the instant part of a SmartAI cast, not a bar.
        // P20 a missile in flight (SPELL_STATE_DELAYED, after SMSG_SPELL_GO) has no bar.
        const uint32_t shown=npc.dead||!npc.npcCastingSpellId||!remainingMs||(npc.npcSpellLaunched&&!channel)?0:npc.npcCastingSpellId;
        // P20 LAN273 Spell::SendInterrupted (SMSG_SPELL_FAILURE / SMSG_SPELL_FAILED_OTHER): a new cancel of the creature's cast.
        const auto failSeen=localNpcCastFails_.find(npc.guid);
        if(failSeen!=localNpcCastFails_.end()&&failSeen->second!=npc.npcCastFailSerial&&npc.npcCastFailSpell)
            spellHandler_->interruptLocalUnitCast(npc.guid,npc.npcCastFailSpell);
        localNpcCastFails_[npc.guid]=npc.npcCastFailSerial;
        spellHandler_->syncLocalUnitCast(npc.guid,shown,channel,float(totalMs)/1000.f,float(remainingMs)/1000.f,false);
    }
    if (event.respawn && npcRespawnCallback_) npcRespawnCallback_(npc.guid);
    if (event.wound && hitReactionCallback_)
        hitReactionCallback_(npc.guid, HitReaction::WOUND);
    if (event.aggro && npcAggroCallback_) npcAggroCallback_(npc.guid, p);
    if (auto* audio = services_.audioCoordinator) if (auto* voices = audio->getNpcVoiceManager()) {
        const auto renderPosition = core::coords::canonicalToRender(p);
        if (event.deathSound) voices->playCombatDeath(npc.guid, npc.displayId, renderPosition);
        else if (event.wound) voices->playCombatWound(npc.guid, npc.displayId, renderPosition);
    }
    if (event.deathPose || event.respawn)
        LOG_INFO("[LOCAL_PRESENTATION] npc=", npc.guid, event.deathPose ? " death pose" : " respawn pose");
}

// P20 SMSG_MIRRORIMAGE_DATA. AzerothCore 4e80596: npc_pet_mage_mirror_image's InitializeAI has the owner cast Clone Me!
// (45204) at each image - SPELL_AURA_CLONE_CASTER (AuraEffect::HandleAuraCloneCaster: the caster's display id and
// UNIT_FLAG2_MIRROR_IMAGE) and, through spell_gen_clone's script effects, Copy Weapon 41055 / Copy Off-hand Weapon 45206
// (spell_gen_clone_weapon_aura: the caster's main and off hand items in the image's virtual item slots). The client asks
// CMSG_GET_MIRRORIMAGE_DATA for an image and WorldSession::HandleMirrorImageDataRequest answers the caster's display id,
// race, gender, class, skin, face, hair style and colour, facial hair and the display of its head (none under
// PLAYER_FLAGS_HIDE_HELM), shoulders, shirt, chest, waist, legs, feet, wrists, hands, back (none under HIDE_CLOAK) and
// tabard. On the LAN the image is the Pets record (its owner and entry) and the caster's appearance and equipped items
// its public player record, so host and guest draw the image from the same data: the caster's character model with
// those armour displays and the two weapons. The realm's only CLONE_CASTER guardian is the mage's image (kLocalMirrorImageEntry).
bool GameHandler::presentLocalMirrorImage(const LocalRealmPet& pet, bool fresh) {
    auto* realm = localServiceRealm();
    const LocalRealmPlayer* creator = nullptr;
    if (realm && pet.entry == kLocalMirrorImageEntry && pet.kind == LocalPetKind::Guardian) {
        if (const auto* self = realm->localPlayer(); self && self->guid == pet.ownerGuid) creator = self;
        else for (const auto& c : realm->players()) if (c.guid == pet.ownerGuid) { creator = &c; break; }
    }
    if (!creator) return false;
    const Character visual = localCharacterVisual(*creator, &realm->content(), LocalEquipmentSource::AuthoritySnapshot);
    std::array<uint32_t, 19> displays{};
    std::array<uint8_t, 19> types{};
    for (const auto slot : {EquipSlot::HEAD, EquipSlot::SHOULDERS, EquipSlot::SHIRT, EquipSlot::CHEST, EquipSlot::WAIST,
                            EquipSlot::LEGS, EquipSlot::FEET, EquipSlot::WRISTS, EquipSlot::HANDS, EquipSlot::BACK,
                            EquipSlot::TABARD, EquipSlot::MAIN_HAND, EquipSlot::OFF_HAND}) {
        const auto i = static_cast<size_t>(slot);
        if ((slot == EquipSlot::HEAD && (creator->hideAppearance & 1)) || (slot == EquipSlot::BACK && (creator->hideAppearance & 2))) continue;
        displays[i] = visual.equipment[i].displayModel; types[i] = visual.equipment[i].inventoryType;
    }
    uint32_t displayId = 0;
    if (const auto owner = std::dynamic_pointer_cast<Unit>(entityController_->getEntityManager().getEntity(creator->guid)))
        displayId = owner->getDisplayId();
    if (auto unit = std::static_pointer_cast<Unit>(entityController_->getEntityManager().getEntity(pet.guid)); unit && displayId)
        unit->setDisplayId(displayId);
    const auto shownBefore = localMirrorImageVisuals_.find(pet.guid);
    const bool spawn = fresh || shownBefore == localMirrorImageVisuals_.end(); // drawn once its caster is in view
    if (spawn && playerSpawnCallback_) {
        const auto p = core::coords::serverToCanonical(glm::vec3(pet.x, pet.y, pet.z));
        playerSpawnCallback_(pet.guid, displayId, creator->race, creator->gender, visual.appearanceBytes, visual.facialFeatures,
                             p.x, p.y, p.z, core::coords::serverToCanonicalYaw(pet.orientation));
        LOG_INFO("[LOCAL_GAMEPLAY] mirror image guid=", pet.guid, " drawn as ", creator->name);
    }
    auto& shown = localMirrorImageVisuals_[pet.guid];
    if ((spawn || shown != displays) && playerEquipmentCallback_) playerEquipmentCallback_(pet.guid, displays, types);
    shown = displays;
    return true;
}

void GameHandler::syncLocalRealmPet(const LocalRealmPet& pet) {
    if (!localExploration_ || pet.mapId != currentMapId_) return;
    auto& manager = entityController_->getEntityManager();
    auto entity = manager.getEntity(pet.guid);
    // P20 a mirror image is a character model (SMSG_MIRRORIMAGE_DATA), any other summon a creature's.
    const bool image = pet.entry == kLocalMirrorImageEntry;
    if (entity && image != (entity->getType() == ObjectType::PLAYER)) {
        if (image) { if (creatureDespawnCallback_) creatureDespawnCallback_(pet.guid); }
        else if (playerDespawnCallback_) playerDespawnCallback_(pet.guid);
        manager.removeEntity(pet.guid); localMirrorImageVisuals_.erase(pet.guid); entity = nullptr;
    }
    const bool fresh = !entity;
    if (fresh) {
        if (image) entity = std::make_shared<Player>(pet.guid); else entity = std::make_shared<Unit>(pet.guid);
        manager.addEntity(pet.guid, entity);
    }
    auto unit = std::static_pointer_cast<Unit>(entity);
    const LocalUnitPresentationState current{pet.health, pet.level, pet.targetGuid, pet.dead};
    const auto previous = localPresentationStates_.find(pet.guid);
    const auto event = localUnitPresentationEvents(
        previous != localPresentationStates_.end() ? &previous->second : nullptr, current);
    localPresentationStates_[pet.guid] = current;
    const auto p = core::coords::serverToCanonical(glm::vec3(pet.x, pet.y, pet.z));
    const float yaw = core::coords::serverToCanonicalYaw(pet.orientation);
    if (fresh || pet.dead) entity->setPosition(p.x, p.y, p.z, yaw);
    else {
        const glm::vec3 destination(entity->getLatestX(), entity->getLatestY(), entity->getLatestZ());
        if (glm::dot(p - destination, p - destination) > 0.0001f)
            entity->startMoveTo(p.x, p.y, p.z, yaw, 0.1f);
        else entity->setOrientation(yaw);
    }
    unit->setName(pet.name);
    // UNIT_CAN_BE_RENAMED of the player's own hunter pet until it is renamed (HandlePetRename).
    if (pet.ownerGuid == playerGuid && pet.petType == 1) petRenameablePending_ = !pet.petWasRenamed;
    unit->setEntry(pet.entry);
    if (!image) unit->setDisplayId(pet.displayId);
    unit->setLevel(pet.level);
    unit->setHealth(pet.health);
    unit->setMaxHealth(pet.maxHealth);
    // A summon offers no service, is never attackable by its owner and carries
    // no loot: no npc flags, the friendly faction template, no lootable bit.
    unit->setNpcFlags(0);
    unit->setHostile(false);
    unit->setFactionTemplate(12);
    // resourceType 255 is a summon with no bar. Clearing all seven slots first
    // and leaving max power at zero is what makes FrameXML hide it; the player
    // path at the top of this file does the same for the same reason.
    for(uint8_t type=0;type<7;++type){unit->setPowerByType(type,0);unit->setMaxPowerByType(type,0);}
    unit->setPowerType(pet.resourceType == 255 ? 0 : pet.resourceType);
    unit->setPower(pet.power);
    unit->setMaxPower(pet.maxPower);
    // UNIT_FLAG_PLAYER_CONTROLLED is what separates the pet the owner commands
    // from a guardian that merely belongs to them.
    unit->setUnitFlags(pet.kind == LocalPetKind::Controlled ? UNIT_FLAG_PLAYER_CONTROLLED : 0u);
    unit->setDynamicFlags(pet.dead ? UNIT_DYNFLAG_DEAD : 0);
    // Who summoned it. The unit APIs read the owner out of these two halves;
    // an expansion whose table has no wire index for them cannot carry the
    // relationship at all, so write nothing rather than field index 0xFFFF.
    const auto summonedByLo = fieldIndex(UF::UNIT_FIELD_SUMMONEDBY_LO);
    const auto summonedByHi = fieldIndex(UF::UNIT_FIELD_SUMMONEDBY_HI);
    if (summonedByLo != 0xFFFF && summonedByHi != 0xFFFF) {
        entity->setField(summonedByLo, static_cast<uint32_t>(pet.ownerGuid & 0xFFFFFFFFULL));
        entity->setField(summonedByHi, static_cast<uint32_t>(pet.ownerGuid >> 32));
    }
    if (image && !presentLocalMirrorImage(pet, fresh)) unit->setDisplayId(pet.displayId); // the caster not in view yet
    if (fresh && !image && creatureSpawnCallback_) {
        creatureSpawnCallback_(pet.guid, pet.displayId, p.x, p.y, p.z, yaw, 1.0f);
        LOG_INFO("[LOCAL_GAMEPLAY] pet spawn entry=", pet.entry, " name=", pet.name,
                 " guid=", pet.guid, " display=", pet.displayId, " owner=", pet.ownerGuid);
    }
    if (event.deathPose && npcDeathCallback_) npcDeathCallback_(pet.guid);
    if (event.respawn && npcRespawnCallback_) npcRespawnCallback_(pet.guid);
    if (event.wound && hitReactionCallback_)
        hitReactionCallback_(pet.guid, HitReaction::WOUND);
    if (event.aggro && npcAggroCallback_) npcAggroCallback_(pet.guid, p);
    if (auto* audio = services_.audioCoordinator) if (auto* voices = audio->getNpcVoiceManager()) {
        const auto renderPosition = core::coords::canonicalToRender(p);
        if (event.deathSound) voices->playCombatDeath(pet.guid, pet.displayId, renderPosition);
        else if (event.wound) voices->playCombatWound(pet.guid, pet.displayId, renderPosition);
    }
    if (event.deathPose || event.respawn)
        LOG_INFO("[LOCAL_PRESENTATION] pet=", pet.guid, event.deathPose ? " death pose" : " respawn pose");
}

void GameHandler::removeLocalRealmNpc(uint64_t guid) {
    if (!localExploration_) return;
    clearLocalRealmSpiritChannel(guid);
    clearTransportAttachment(guid);
    if (creatureDespawnCallback_) creatureDespawnCallback_(guid);
    entityController_->getEntityManager().removeEntity(guid);
    localPresentationStates_.erase(guid);localUnitMovements_.erase(guid);localNpcCastFails_.erase(guid); // P20 LAN267, LAN273
    localGhostUnits_.erase(guid);
    if(spellHandler_)spellHandler_->removeUnitAuraCache(guid);
    if (targetGuid == guid) targetGuid = 0;
}

void GameHandler::removeLocalRealmPet(uint64_t guid) {
    if (!localExploration_) return;
    const auto entity = entityController_->getEntityManager().getEntity(guid);
    if (entity && entity->getType() == ObjectType::PLAYER) { if (playerDespawnCallback_) playerDespawnCallback_(guid); } // P20 an image
    else if (creatureDespawnCallback_) creatureDespawnCallback_(guid);
    localMirrorImageVisuals_.erase(guid);
    entityController_->getEntityManager().removeEntity(guid);
    localPresentationStates_.erase(guid);
    localGhostUnits_.erase(guid);
    if (targetGuid == guid) targetGuid = 0;
}

void GameHandler::presentLocalMeleeImpact(uint64_t attackerGuid, uint64_t victimGuid) {
    if (!localExploration_ || !attackerGuid || !victimGuid) return;
    const auto attacker = entityController_->getEntityManager().getEntity(attackerGuid);
    if (!attacker || (attacker->getType() != ObjectType::UNIT && attacker->getType() != ObjectType::PLAYER)) return;
    const auto unit = std::static_pointer_cast<Unit>(attacker);
    if (!unit->getHealth()) return;
    const bool localAttacker = attackerGuid == playerGuid;
    // Snapshot damage can also be caused by a spell. Never replace its
    // wind-up/release animation with the old damage-derived melee fallback.
    if (localAttacker && (localCastPresentation_.activeSpell || localCastCommittedThisFrame_)) return;
    if (localAttacker) {
        if (meleeSwingCallback_) meleeSwingCallback_(0);
    } else if (npcSwingCallback_) npcSwingCallback_(attackerGuid);
    auto* audio = services_.audioCoordinator;
    if (!audio) return;
    if (attacker->getType() == ObjectType::UNIT) if (auto* voices = audio->getNpcVoiceManager()) {
        const glm::vec3 canonical(unit->getLatestX(), unit->getLatestY(), unit->getLatestZ());
        voices->playCombatAttack(attackerGuid, unit->getDisplayId(), core::coords::canonicalToRender(canonical));
    }
    if (localAttacker || victimGuid == playerGuid) {
        if (auto* combat = audio->getCombatSoundManager()) {
            // WeaponImpactSounds by the attacker's weapon and the struck body's chest piece.
            // Deviation: the snapshot carries the damage only, so every such swing plays as a plain hit.
            const auto picked = meleeSoundItems(attackerGuid, victimGuid);
            if (!combat->playMeleeFromTables({picked[0], picked[1], picked[2], picked[3]},
                                             audio::CombatSoundManager::MeleeOutcome::HIT)) {
                combat->playWeaponSwing(audio::CombatSoundManager::WeaponSize::MEDIUM, false);
                combat->playImpact(audio::CombatSoundManager::WeaponSize::MEDIUM,
                    audio::CombatSoundManager::ImpactType::FLESH, false);
            }
        }
        if (localAttacker) if (auto* activity = audio->getActivitySoundManager()) activity->playAttackGrunt();
    }
}

namespace {
audio::SpellSoundManager::MagicSchool localSpellSchool(uint32_t mask) {
    using School = audio::SpellSoundManager::MagicSchool;
    if (mask & 4) return School::FIRE;
    if (mask & 16) return School::FROST;
    if (mask & 2) return School::HOLY;
    if (mask & 8) return School::NATURE;
    if (mask & 32) return School::SHADOW;
    if (mask & 64) return School::ARCANE;
    return School::PHYSICAL;
}
}

void GameHandler::presentLocalCast(const LocalRealmPlayer& snapshot, const LocalWorldContent& content) {
    const auto event = localCastPresentation_.observe(snapshot);
    // a next-swing attack becoming or ceasing to be CURRENT_MELEE_SPELL
    // changes the state ActionButton_UpdateState shows.
    if (snapshot.nextSwingSpellId != localQueuedMeleeSpell_) {
        localQueuedMeleeSpell_ = snapshot.nextSwingSpellId;
        fireAddonEvent("CURRENT_SPELL_CAST_CHANGED", {});
        fireAddonEvent("ACTIONBAR_UPDATE_STATE", {});
    }
    localCastCommittedThisFrame_ = event.completed;
    auto* renderer = services_.renderer;
    auto* visuals = renderer ? renderer->getSpellVisualSystem() : nullptr;
    auto* audio = services_.audioCoordinator;
    auto* sounds = audio ? audio->getSpellSoundManager() : nullptr;
    const auto position = [&](uint64_t guid, glm::vec3& out) {
        if (guid == playerGuid && renderer) { out = renderer->getCharacterPosition(); return true; }
        const auto entity = entityController_->getEntityManager().getEntity(guid);
        if (!entity) return false;
        out = core::coords::canonicalToRender(glm::vec3(entity->getLatestX(), entity->getLatestY(), entity->getLatestZ()));
        return true;
    };
    const auto animate = [&](uint32_t id, uint64_t target, bool start) {
        // Existing callbacks inspect this spell ID for class-specific casting
        // animation selection; the regular getter still exposes the active cast.
        struct ResetId { uint32_t& id; ~ResetId() { id = 0; } } reset{localCastCallbackSpellId_};
        localCastCallbackSpellId_ = id;
        const auto type = !target || target == snapshot.guid ? SpellCastType::OMNI : SpellCastType::DIRECTED;
        if (spellCastAnimCallback_) spellCastAnimCallback_(snapshot.guid, start, false, type);
    };
    // UnitCastingInfo and FrameXML use the spell ID as their cast token.
    // The owner wire sequence separately distinguishes an actual recast from
    // pushback, even if an intermediate cancellation snapshot was not received.
    const auto castEvent = [&](const char* name, uint32_t id) {
        fireAddonEvent(name, {"player", getSpellName(id), getSpellRank(id),
            std::to_string(id), std::to_string(id)});
    };
    if (event.stopPrecast) {
        if (visuals) visuals->cancelAllPrecastVisuals();
        if (sounds) sounds->stopPrecast();
    }
    if (event.interrupted) {
        if (renderer) if (auto* animation = renderer->getAnimationController()) animation->cancelSpellCast();
        castEvent(snapshot.castStatus == LocalCastStatus::Failed ? "UNIT_SPELLCAST_FAILED" : "UNIT_SPELLCAST_INTERRUPTED", event.previousSpell);
        castEvent(event.previousChannel ? "UNIT_SPELLCAST_CHANNEL_STOP" : "UNIT_SPELLCAST_STOP", event.previousSpell);
        LOG_INFO("[LOCAL_PRESENTATION] cast interrupted spell=", event.previousSpell);
    }
    if (event.channelFinished) {
        // a channel that ran its course (Spell::finish, SendChannelUpdate(0)).
        if (renderer) if (auto* animation = renderer->getAnimationController()) animation->cancelSpellCast();
        castEvent("UNIT_SPELLCAST_CHANNEL_STOP", event.previousSpell);
        LOG_INFO("[LOCAL_PRESENTATION] channel finished spell=", event.previousSpell);
    }
    if (event.completed) {
        if (event.previousSpell != event.completedSpell) animate(event.completedSpell, event.completedTarget, true);
        animate(event.completedSpell, event.completedTarget, false);
        if (const auto* spell = content.spell(event.completedSpell)) {
            glm::vec3 casterPosition, targetPosition;
            if (visuals && spell->visualId) {
                if (position(snapshot.guid, casterPosition))
                    visuals->playSpellVisual(spell->visualId, casterPosition, false, resolveUnitRenderInstance(snapshot.guid));
                const auto target = event.completedTarget ? event.completedTarget : snapshot.guid;
                if (position(target, targetPosition)) visuals->playSpellVisual(spell->visualId, targetPosition, true);
            }
            if (sounds) {
                const auto school = localSpellSchool(spell->schoolMask);
                // the spell's own SpellVisualKit sounds, the school library only as fallback.
                sounds->playCast(school, spell->visualId);
                sounds->playImpact(school, audio::SpellSoundManager::SpellPower::MEDIUM, spell->visualId);
            }
        }
        castEvent("UNIT_SPELLCAST_SUCCEEDED", event.completedSpell);
        castEvent("UNIT_SPELLCAST_STOP", event.completedSpell);
        LOG_INFO("[LOCAL_PRESENTATION] cast complete spell=", event.completedSpell, " revision=", snapshot.castRevision);
    }
    if (event.started) {
        animate(event.startedSpell, event.startedTarget, true);
        if (const auto* spell = content.spell(event.startedSpell)) {
            glm::vec3 casterPosition;
            if (visuals && spell->visualId && position(snapshot.guid, casterPosition))
                visuals->playSpellVisualPrecast(spell->visualId, casterPosition, snapshot.castRemainingMs,
                    resolveUnitRenderInstance(snapshot.guid));
            if (sounds) sounds->playPrecast(localSpellSchool(spell->schoolMask), audio::SpellSoundManager::SpellPower::MEDIUM, spell->visualId);
        }
        castEvent(event.startedChannel ? "UNIT_SPELLCAST_CHANNEL_START" : "UNIT_SPELLCAST_START", event.startedSpell);
        LOG_INFO("[LOCAL_PRESENTATION] cast start spell=", event.startedSpell, " remainingMs=", snapshot.castRemainingMs);
    }
    if (event.delayed) fireAddonEvent(localCastPresentation_.channel ? "UNIT_SPELLCAST_CHANNEL_UPDATE" : "UNIT_SPELLCAST_DELAYED", {"player"});
    if (visuals && snapshot.castingSpellId)
        visuals->synchronizePrecastRemaining(resolveUnitRenderInstance(snapshot.guid), snapshot.castRemainingMs);
}

void GameHandler::resetLocalPresentation() {
    localAchievementsSynced_ = false; localAchievementsSeen_ = 0; localCriteriaDigest_ = 0; // 4.876
    honorKillsSynced_ = false; playerLifetimeHonorableKills_ = playerTodayHonorableKills_ = 0; // 4.888
    clearLocalRealmSpiritChannels();
    localBgBattlemasterGuid_ = 0; localBgRequestedProfile_ = 0;
    if(vehicleId_) {vehicleId_=0;fireAddonEvent("UNIT_EXITED_VEHICLE",{"player"});}
    localVehicleUiState_={};localVehicleAimInput_={};localVehicleAimDirection_=0;localVehicleAimLastTick_=0;
    playerDead_ = false;
    releasedSpirit_ = false;
    corpsePositionValid_ = false;
    corpseGuid_ = 0;
    corpseReclaimAvailableMs_ = 0;
    corpseInRangeAnnounced_ = false;
    deathReleaseValid_ = false;
    localMeleePresentationSerial_=0;localMeleePresentationSpeeds_={};
    comboPoints_=0;comboTarget_=0;fireAddonEvent("PLAYER_COMBO_POINTS",{});
    if (localCastPresentation_.activeSpell) {
        if (auto* renderer = services_.renderer) {
            if (auto* visuals = renderer->getSpellVisualSystem()) visuals->cancelAllPrecastVisuals();
            if (auto* animation = renderer->getAnimationController()) animation->cancelSpellCast();
        }
        if (auto* audio = services_.audioCoordinator)
            if (auto* sounds = audio->getSpellSoundManager()) sounds->stopPrecast();
    }
    localCastPresentation_ = {};
    localQueuedMeleeSpell_ = 0;
    localProgressPresentation_ = {};
    localPresentationStates_.clear();
    localGhostUnits_.clear();
    localCorpseVisualGuid_ = 0;
    localCastCallbackSpellId_ = 0;
    localCastCommittedThisFrame_ = false;
}

} // namespace wowee::game

namespace wowee::game {
void GameHandler::applyLocalStandState(uint8_t standState) {
    if(standState>9 || standState==standState_)return;
    standState_=standState;
    if(standStateCallback_)standStateCallback_(standState_);
}
} // namespace wowee::game

namespace wowee::game {
uint16_t GameHandler::getLocalGlyphForItem(uint32_t itemId) const {
    if(auto* realm=localServiceRealm())if(const auto* item=realm->content().glyphItem(itemId))return item->unsupportedReason.empty()?item->glyphId:0;
    return 0;
}
uint8_t GameHandler::getTalentGroupCount() const {
    const uint8_t count=spellHandler_?spellHandler_->getTalentGroupCount():0;
    return count?count:1;
}
// SMSG_EMOTE of a local authority creature: the Emotes.dbc row's one-shot animation.
void GameHandler::presentLocalEmote(uint64_t guid, uint32_t emoteId) {
    if (!emoteId || !emoteAnimCallback_) return;
    const uint32_t animId = rendering::AnimationController::getEmoteAnimByEmotesId(emoteId);
    // P13 SMSG_EMOTE of EMOTE_STATE_DANCE at another character (the Piccolo of the Flaming Fire): the dance held as the
    // text emote's is (updateLocalPlayerEmotes), until that character moves or turns.
    if (animId && emoteId == 10 && guid != playerGuid) {
        const auto entity = entityController_->getEntityManager().getEntity(guid);
        if (entity && entity->getType() == ObjectType::PLAYER) {
            emoteAnimCallback_(guid, animId, true);
            localDancingPlayers_[guid] = {entity->getLatestX(), entity->getLatestY(), entity->getLatestZ(), entity->getOrientation()};
            return;
        }
    }
    if (animId) emoteAnimCallback_(guid, animId, false);
}

}

namespace wowee::game {
// P20 another character's cast as the reference's clients in range see it - SMSG_SPELL_START (Spell::SendSpellStart),
// MSG_CHANNEL_START, SMSG_SPELL_DELAYED / MSG_CHANNEL_UPDATE, SMSG_SPELL_GO and SMSG_SPELL_FAILED_OTHER: the target / focus /
// party cast bars and UNIT_SPELLCAST_START / CHANNEL_START / DELAYED / CHANNEL_UPDATE / INTERRUPTED / STOP through the spell
// handler's unit cast state (syncLocalUnitCast, as for a creature), the caster's cast animation and precast visual, and on
// each successful cast (castRevision) the spell's visual at caster and target with UNIT_SPELLCAST_SUCCEEDED. The host reads
// its authority's character; a guest the PlayerCasts record (LAN267). The owner's own cast is presentLocalCast's.
void GameHandler::presentLocalRemoteCast(const LocalRealmPlayer& snapshot, const LocalWorldContent& content) {
    if (snapshot.guid == playerGuid) return;
    auto& shown = localRemoteCasts_[snapshot.guid];
    const bool casting = snapshot.castStatus == LocalCastStatus::Casting && snapshot.castingSpellId && !snapshot.dead;
    const uint32_t spell = casting ? snapshot.castingSpellId : 0u;
    const bool channel = casting && snapshot.castChanneling;
    auto* renderer = services_.renderer;
    auto* visuals = renderer ? renderer->getSpellVisualSystem() : nullptr;
    const auto type = !snapshot.castTarget || snapshot.castTarget == snapshot.guid ? SpellCastType::OMNI : SpellCastType::DIRECTED;
    const auto position = [&](uint64_t guid, glm::vec3& out) {
        if (guid == playerGuid && renderer) { out = renderer->getCharacterPosition(); return true; }
        const auto entity = entityController_->getEntityManager().getEntity(guid);
        if (!entity) return false;
        out = core::coords::canonicalToRender(glm::vec3(entity->getLatestX(), entity->getLatestY(), entity->getLatestZ()));
        return true;
    };
    const bool fresh = spell != shown.spell || channel != shown.channel || (casting && snapshot.castSequence != shown.sequence);
    if (fresh && shown.spell) {
        if (spellCastAnimCallback_) spellCastAnimCallback_(snapshot.guid, false, shown.channel, type);
        if (visuals) visuals->synchronizePrecastRemaining(resolveUnitRenderInstance(snapshot.guid), 0);
    }
    // SMSG_SPELL_GO of a cast the realm finished (the instant ones included): the cast and impact kits, UNIT_SPELLCAST_SUCCEEDED.
    if (snapshot.castRevision && snapshot.castRevision != shown.revision) {
        const bool seen = shown.revision != 0;
        shown.revision = snapshot.castRevision;
        if (seen && snapshot.lastCastSpellId) {
            if (spellHandler_ && !channel) spellHandler_->syncLocalUnitCast(snapshot.guid, 0, false, 0.f, 0.f);
            if (const auto* d = content.spell(snapshot.lastCastSpellId); d && visuals && d->visualId) {
                glm::vec3 at;
                if (position(snapshot.guid, at)) visuals->playSpellVisual(d->visualId, at, false, resolveUnitRenderInstance(snapshot.guid));
                const auto target = snapshot.lastCastTarget ? snapshot.lastCastTarget : snapshot.guid;
                if (position(target, at)) visuals->playSpellVisual(d->visualId, at, true);
            }
            const std::string unitId = guidToUnitId(snapshot.guid);
            if (!unitId.empty() && addonEventCallback_)
                addonEventCallback_("UNIT_SPELLCAST_SUCCEEDED", {unitId, getSpellName(snapshot.lastCastSpellId), getSpellRank(snapshot.lastCastSpellId),
                    std::to_string(snapshot.lastCastSpellId), std::to_string(snapshot.lastCastSpellId)});
        }
    }
    if (spellHandler_ && (fresh || (casting && snapshot.castPushbackMs != shown.pushback)))
        spellHandler_->syncLocalUnitCast(snapshot.guid, spell, channel, float(snapshot.castTotalMs) / 1000.f, float(snapshot.castRemainingMs) / 1000.f);
    if (casting && !fresh && snapshot.castPushbackMs != shown.pushback && addonEventCallback_) {
        const std::string unitId = guidToUnitId(snapshot.guid);
        if (!unitId.empty()) addonEventCallback_(channel ? "UNIT_SPELLCAST_CHANNEL_UPDATE" : "UNIT_SPELLCAST_DELAYED", {unitId});
    }
    if (fresh && spell) {
        if (spellCastAnimCallback_) spellCastAnimCallback_(snapshot.guid, true, channel, type);
        if (const auto* d = content.spell(spell); d && visuals && d->visualId) {
            glm::vec3 at;
            if (position(snapshot.guid, at)) visuals->playSpellVisualPrecast(d->visualId, at, snapshot.castRemainingMs, resolveUnitRenderInstance(snapshot.guid));
        }
    }
    shown.spell = spell; shown.channel = channel; shown.sequence = casting ? snapshot.castSequence : 0u; shown.pushback = casting ? snapshot.castPushbackMs : 0u;
}

// P20 Unit::SetDisableGravity / Unit::SetCanFly of a unit a client controls (IsClientControlled: the possessed creature, the
// driven vehicle) - AzerothCore 4e80596 sends that client SMSG_MOVE_GRAVITY_DISABLE / ENABLE and SMSG_MOVE_SET_CAN_FLY /
// UNSET_CAN_FLY with an order counter, which MovementHandler::handleForceMoveFlagChange applies to its MovementInfo
// (LEVITATING / CAN_FLY) and acknowledges (CMSG_MOVE_GRAVITY_*_ACK, relayed to the others as MSG_MOVE_GRAVITY_CHNG). Here the
// unit's UnitMovement record carries the flags (the host's npcMovementView of a SmartAI SET_FLY's holds); the camera reads
// them through isGravityDisabled / canFly. CAN_FLY stays while a flying mount allows it (localRealmCanFly_).
void GameHandler::applyLocalControlledMovement(uint32_t flags) {
    if(!movementHandler_)return;
    auto& info=movementHandler_->getMovementInfoMut();
    const bool gravityOff=(flags&kLocalMoveDisableGravity)!=0,canFly=(flags&kLocalMoveCanFly)!=0;
    if(gravityOff!=localControlledGravityOff_) {
        localControlledGravityOff_=gravityOff;
        if(gravityOff)info.flags|=static_cast<uint32_t>(MovementFlags::LEVITATING);
        else info.flags&=~static_cast<uint32_t>(MovementFlags::LEVITATING);
        LOG_INFO("[LOCAL_CONTROL] gravity ",gravityOff?"disabled":"enabled"," (SMSG_MOVE_GRAVITY_",gravityOff?"DISABLE)":"ENABLE)");
    }
    if(canFly!=localControlledCanFly_) {
        localControlledCanFly_=canFly;
        if(canFly)info.flags|=static_cast<uint32_t>(MovementFlags::CAN_FLY);
        else if(!localRealmCanFly_)info.flags&=~(static_cast<uint32_t>(MovementFlags::CAN_FLY)|static_cast<uint32_t>(MovementFlags::FLYING));
        LOG_INFO("[LOCAL_CONTROL] can fly ",canFly?1:0," (SMSG_MOVE_",canFly?"SET_CAN_FLY)":"UNSET_CAN_FLY)");
    }
}

// P20 LAN267 another unit's movement state (UnitMovement: the host's authority, or what a guest received), as the reference
// client takes AzerothCore's relays (MovementHandler::applyOtherPlayerMovement and the spline handlers): every change of the
// flags reaches the swim / walk / fly animation state (unitMoveFlagsCallback, the full mask as a movement block passes), a
// new jump of a falling character plays JumpMid (unitAnimHintCallback 38, MSG_MOVE_JUMP), and the unit glides to its next
// position at its own MoveSpline pace (the speed for its flags) rather than in a fixed tenth of a second; a rooted unit
// does not glide. Returns the glide's duration in seconds.
float GameHandler::updateLocalUnitMovement(uint64_t guid, float distance) {
    const auto* realm = localServiceRealm();
    const LocalUnitMovement* current = realm ? realm->unitMovement(guid) : nullptr;
    LocalUnitMovement state = current ? *current : LocalUnitMovement{};
    state.guid = guid;
    const auto found = localUnitMovements_.find(guid);
    const bool seen = found != localUnitMovements_.end();
    if ((!seen || found->second.flags != state.flags) && unitMoveFlagsCallback_) unitMoveFlagsCallback_(guid, state.flags, ~0u);
    if (seen && state.jumpSerial != found->second.jumpSerial && (state.flags & kLocalMoveFalling) && unitAnimHintCallback_)
        unitAnimHintCallback_(guid, 38u);
    localUnitMovements_[guid] = state;
    if (state.flags & kLocalMoveRoot) return 0.f;
    const float pace = localUnitMovementPace(state);
    return pace > 0.01f ? std::clamp(distance / pace, 0.05f, 0.5f) : 0.1f;
}

// P20 the other characters' text emotes (LAN267 PlayerEmotes, or the host's own record), as WorldSession::HandleTextEmoteOpcode
// turns them into the animation: EmotesText's EmoteRef; nothing for EMOTE_STATE_SLEEP / SIT / KNEEL and EMOTE_ONESHOT_NONE,
// UNIT_NPC_EMOTESTATE for EMOTE_STATE_DANCE (cleared when the dancer moves or turns - MovementHandler's
// MOVEMENTFLAG_MASK_MOVING_OR_TURN), and otherwise Unit::HandleEmoteCommand's one-shot SMSG_EMOTE.
void GameHandler::updateLocalPlayerEmotes() {
    auto* realm = localAuctionRealm_ ? localAuctionRealm_() : nullptr;
    if (!realm || !realm->ready()) { localDancingPlayers_.clear(); return; }
    for (const auto& e : realm->takePlayerEmotes()) {
        if (e.guid == playerGuid) continue;
        const uint32_t emote = rendering::AnimationController::getEmoteRefByDbcId(e.textEmoteId);
        if (!emote || emote == 12 || emote == 13 || emote == 68) continue;
        const uint32_t animId = rendering::AnimationController::getEmoteAnimByEmotesId(emote);
        const auto entity = entityController_->getEntityManager().getEntity(e.guid);
        if (!animId || !emoteAnimCallback_ || !entity) continue;
        if (emote == 10) {
            emoteAnimCallback_(e.guid, animId, true);
            localDancingPlayers_[e.guid] = {entity->getLatestX(), entity->getLatestY(), entity->getLatestZ(), entity->getOrientation()};
        } else emoteAnimCallback_(e.guid, animId, false);
    }
    for (auto it = localDancingPlayers_.begin(); it != localDancingPlayers_.end();) {
        const auto entity = entityController_->getEntityManager().getEntity(it->first);
        const auto& at = it->second;
        const bool moved = !entity || std::abs(entity->getLatestX() - at[0]) > 0.01f || std::abs(entity->getLatestY() - at[1]) > 0.01f ||
                           std::abs(entity->getLatestZ() - at[2]) > 0.01f || std::abs(entity->getOrientation() - at[3]) > 0.001f;
        if (!moved) { ++it; continue; }
        if (entity && emoteAnimCallback_) emoteAnimCallback_(it->first, 0, true);
        it = localDancingPlayers_.erase(it);
    }
}

// P20 the answers of the members this character shared a quest with (LAN267 QuestPushResults, or the host's own record),
// shown as the MSG_QUEST_PUSH_RESULT handler shows QUEST_PARTY_MSG_ACCEPT_QUEST (ERR_QUEST_PUSH_ACCEPTED_S, chat) and
// _DECLINE_QUEST (ERR_QUEST_PUSH_DECLINED_S, the error frame and chat).
void GameHandler::updateLocalQuestPushResults() {
    auto* realm = localAuctionRealm_ ? localAuctionRealm_() : nullptr;
    if (!realm || !realm->ready()) return;
    for (const auto& q : realm->takeQuestPushResults()) {
        std::string who;
        for (const auto& p : realm->players()) if (p.guid == q.member) { who = p.name; break; }
        if (who.empty()) who = "Your party member";
        const std::string text = q.message == 2 ? who + " has accepted your quest." : who + " has declined your quest.";
        if (q.message != 2) addUIError(text);
        addSystemChatMessage(text);
    }
}

// P20 Player::SendSavedInstances after a far teleport (TeleportTo's SMSG_NEW_WORLD): SMSG_UPDATE_INSTANCE_OWNERSHIP (any
// permanent bind) and SMSG_UPDATE_LAST_INSTANCE for each permanent bind, from the realm's binds (on a guest the owner's
// progress block's Raid Info rows). The character's first map is its login, which sends neither.
void GameHandler::updateLocalInstanceOwnership() {
    auto* realm = localServiceRealm();
    const auto* self = realm && realm->ready() ? realm->localPlayer() : nullptr;
    if (!self) { localOwnershipGuid_ = 0; return; }
    if (localOwnershipGuid_ != self->guid) { localOwnershipGuid_ = self->guid; localOwnershipMap_ = self->mapId; return; }
    if (localOwnershipMap_ == self->mapId) return;
    localOwnershipMap_ = self->mapId;
    const auto locks = realm->instanceLocks();
    const auto feed = [this](Opcode op, uint32_t value) {
        const auto handler = dispatchTable_.find(op);
        if (handler == dispatchTable_.end()) return;
        network::Packet packet(uint16_t(0), std::vector<uint8_t>{uint8_t(value), uint8_t(value >> 8), uint8_t(value >> 16), uint8_t(value >> 24)});
        handler->second(packet);
    };
    feed(Opcode::SMSG_UPDATE_INSTANCE_OWNERSHIP, locks.empty() ? 0u : 1u);
    for (const auto& lock : locks) feed(Opcode::SMSG_UPDATE_LAST_INSTANCE, lock.mapId);
}

// P20 the realm's logout answers (the owner's progress block on a guest, the host's own record): a new request's
// SMSG_LOGOUT_RESPONSE (LogoutResult, Instant) and, as the phase moves on, SMSG_LOGOUT_COMPLETE (WorldSession::LogoutPlayer)
// or SMSG_LOGOUT_CANCEL_ACK - fed to the same handlers a server's packets reach. The first sight of a character only
// records its state (a session never starts mid-logout). While the request holds the character (sat down, SetRooted and
// UNIT_FLAG_STUNNED) its movement carries MOVEMENTFLAG_ROOT, as SMSG_FORCE_MOVE_ROOT sets it online.
void GameHandler::updateLocalLogout() {
    auto* realm = localServiceRealm();
    const auto* self = realm && realm->ready() ? realm->localPlayer() : nullptr;
    if (!self) { localLogoutOwner_ = 0; return; }
    const bool held = self->logoutPhase == kLocalLogoutCounting && (self->logoutFlags & kLocalLogoutHeld);
    if (movementHandler_ && held != localLogoutRooted_) {
        localLogoutRooted_ = held;
        auto& info = movementHandler_->getMovementInfoMut();
        if (held) info.flags |= static_cast<uint32_t>(MovementFlags::ROOT);
        else if (!localControlRooted_) info.flags &= ~static_cast<uint32_t>(MovementFlags::ROOT);
    }
    if (localLogoutOwner_ != self->guid) {
        localLogoutOwner_ = self->guid; localLogoutSerial_ = self->logoutSerial; localLogoutPhase_ = self->logoutPhase; return;
    }
    if (self->logoutSerial == localLogoutSerial_ && self->logoutPhase == localLogoutPhase_) return;
    const bool fresh = self->logoutSerial != localLogoutSerial_;
    const uint8_t was = fresh ? kLocalLogoutNone : localLogoutPhase_;
    localLogoutSerial_ = self->logoutSerial; localLogoutPhase_ = self->logoutPhase;
    const auto feed = [this](Opcode op, std::vector<uint8_t> bytes) {
        const auto handler = dispatchTable_.find(op);
        if (handler == dispatchTable_.end()) return;
        network::Packet packet(uint16_t(0), std::move(bytes));
        handler->second(packet);
    };
    const uint8_t phase = self->logoutPhase;
    if (fresh && phase != kLocalLogoutCancelled && phase != kLocalLogoutNone) { // LogoutResponse::Write: uint32 LogoutResult, uint8 Instant
        const uint32_t result = self->logoutResult;
        feed(Opcode::SMSG_LOGOUT_RESPONSE, {uint8_t(result), uint8_t(result >> 8), uint8_t(result >> 16), uint8_t(result >> 24),
                                            uint8_t((self->logoutFlags & kLocalLogoutInstant) ? 1 : 0)});
    }
    if (phase == kLocalLogoutComplete && was != kLocalLogoutComplete) feed(Opcode::SMSG_LOGOUT_COMPLETE, {});
    if (phase == kLocalLogoutCancelled) feed(Opcode::SMSG_LOGOUT_CANCEL_ACK, {});
}

// P20 the realm's answer to an open CMSG_INSPECT (LAN267 InspectReply on a guest): the inspect frame redrawn with the talents.
void GameHandler::updateLocalInspect() {
    auto* realm = localAuctionRealm_ ? localAuctionRealm_() : nullptr;
    // P20 LAN267 SMSG_RESPOND_INSPECT_ACHIEVEMENTS: the inspected character's earned achievements (id -> packed date) for
    // the comparison tab, then INSPECT_ACHIEVEMENT_READY - as the game handler's packet handler stores them.
    if (realm && realm->inspectAchievementsRevision() != localInspectAchievementsSeen_) {
        localInspectAchievementsSeen_ = realm->inspectAchievementsRevision();
        if (const auto guid = localInspectAchievementsPending_; guid) if (const auto* view = realm->inspectAchievements(guid)) {
            localInspectAchievementsPending_ = 0;
            loadAchievementNameCache();
            std::unordered_map<uint32_t, uint32_t> earned;
            for (const auto& e : view->earned) {
                const std::time_t t = std::time_t(e.date);
                const std::tm* tm = std::localtime(&t);
                if (!tm) { earned[e.achievement] = 0; continue; }
                WowDate d; d.minute = tm->tm_min; d.hour = tm->tm_hour; d.weekday = tm->tm_wday; d.day = tm->tm_mday;
                d.month = tm->tm_mon + 1; d.yearSince2000 = tm->tm_year - 100;
                earned[e.achievement] = packWowPackedTime(d);
            }
            inspectedPlayerAchievements_[guid] = std::move(earned);
            fireAddonEvent("INSPECT_ACHIEVEMENT_READY", {});
        }
    }
    if (!realm || !socialHandler_ || realm->inspectRevision() == localInspectRevisionSeen_) return;
    localInspectRevisionSeen_ = realm->inspectRevision();
    if (!localInspectPending_) return;
    const auto guid = localInspectPending_;
    const auto view = realm->inspectView(guid);
    if (!view) return;
    localInspectPending_ = 0;
    const LocalRealmPlayer* who = realm->localPlayer() && realm->localPlayer()->guid == guid ? realm->localPlayer() : nullptr;
    for (const auto& p : realm->players()) if (p.guid == guid) who = &p;
    if (!who) return;
    std::array<uint32_t,19> items{};
    for (size_t i = 0; i < items.size() && i < who->equipment.size(); ++i) items[i] = who->equipment[i];
    socialHandler_->applyLocalInspect(guid, who->name, who->classId, items, &*view);
}

// P20 LAN268 the threat lists of the creatures around this console (ThreatLists on a guest, the host's authority), fed to
// the handlers a server's packets reach as ThreatManager writes them: an entry gone is SMSG_THREAT_REMOVE
// (SendRemoveToClients), a changed list SMSG_HIGHEST_THREAT_UPDATE when its victim changed (SendThreatListToClients with
// newHighest: the packed creature, the new victim, then the list) or SMSG_THREAT_UPDATE, each entry its packed guid and
// uint32(threat x 100); a list gone is SMSG_THREAT_CLEAR (SendClearAllThreatToClients).
void GameHandler::updateLocalThreatLists() {
    auto* realm = localServiceRealm();
    std::unordered_map<uint64_t, LocalNpcThreatList> now;
    if (realm && realm->ready()) for (const auto& npc : realm->npcs()) if (const auto* list = realm->threatList(npc.guid)) now.emplace(npc.guid, *list);
    if (now == localThreatShown_) return;
    const auto feed = [this](Opcode op, network::Packet& written) {
        const auto handler = dispatchTable_.find(op);
        if (handler == dispatchTable_.end()) return;
        network::Packet packet(uint16_t(0), written.getData());
        handler->second(packet);
    };
    for (const auto& [npc, shown] : localThreatShown_) {
        const auto next = now.find(npc);
        if (next == now.end()) { network::Packet w; w.writePackedGuid(npc); feed(Opcode::SMSG_THREAT_CLEAR, w); continue; }
        for (const auto& e : shown.entries)
            if (std::none_of(next->second.entries.begin(), next->second.entries.end(), [&](const LocalNpcThreat& n) { return n.guid == e.guid; })) {
                network::Packet w; w.writePackedGuid(npc); w.writePackedGuid(e.guid); feed(Opcode::SMSG_THREAT_REMOVE, w);
            }
    }
    for (const auto& [npc, list] : now) {
        const auto shown = localThreatShown_.find(npc);
        if (shown != localThreatShown_.end() && shown->second == list) continue;
        const bool highest = list.victim && (shown == localThreatShown_.end() || shown->second.victim != list.victim);
        network::Packet w; w.writePackedGuid(npc);
        if (highest) w.writePackedGuid(list.victim);
        w.writeUInt32(uint32_t(list.entries.size()));
        for (const auto& e : list.entries) { w.writePackedGuid(e.guid); w.writeUInt32(uint32_t(std::min<uint64_t>(e.amount / 10, 0xFFFFFFFFu))); }
        feed(highest ? Opcode::SMSG_HIGHEST_THREAT_UPDATE : Opcode::SMSG_THREAT_UPDATE, w);
    }
    localThreatShown_ = std::move(now);
}

// P20 LAN268 the owner's kill notices (its progress block on a guest, the host's own record), fed to the handlers a server's
// packets reach, in serial order: SMSG_PVP_CREDIT as Player::RewardHonor writes it (uint32 honour, uint64 victim, uint32
// victim rank) and SMSG_PARTYKILLLOG as Unit::Kill writes it (uint64 killer, uint64 victim). The first sight of a character
// only records its serial (a session never replays old kills).
void GameHandler::updateLocalKillLog() {
    auto* realm = localServiceRealm();
    const auto* self = realm && realm->ready() ? realm->localPlayer() : nullptr;
    if (!self) { localKillLogOwner_ = 0; return; }
    if (localKillLogOwner_ != self->guid) { localKillLogOwner_ = self->guid; localKillLogSerial_ = self->killLogSerial; return; }
    if (self->killLogSerial == localKillLogSerial_) return;
    for (const auto& k : self->killLog) {
        if (!k.serial || int32_t(k.serial - localKillLogSerial_) <= 0) continue;
        network::Packet w;
        if (k.kind == kLocalKillPvpCredit) { w.writeUInt32(k.honor); w.writeUInt64(k.victim); w.writeUInt32(k.rank); }
        else if (k.kind == kLocalKillPartyKill) { w.writeUInt64(k.killer); w.writeUInt64(k.victim); }
        else continue;
        const auto handler = dispatchTable_.find(k.kind == kLocalKillPvpCredit ? Opcode::SMSG_PVP_CREDIT : Opcode::SMSG_PARTYKILLLOG);
        if (handler == dispatchTable_.end()) continue;
        network::Packet packet(uint16_t(0), w.getData());
        handler->second(packet);
    }
    localKillLogSerial_ = self->killLogSerial;
}

// P20 the owner's spell modifiers (localSpellModTable over its talents, glyphs, worn enchantments and timed auras - on a
// guest the owner's progress block and its own content copy), fed to the handlers a server's packets reach as
// Player::AddSpellMod writes them: per changed bit uint8 bit, uint8 op, int32 total, SMSG_SET_FLAT_SPELL_MODIFIER for the
// flat modifiers and SMSG_SET_PCT_SPELL_MODIFIER for the percentages; a total gone is written as 0, as AddSpellMod does
// when the last modifier of a bit is removed.
void GameHandler::updateLocalSpellMods() {
    auto* realm = localServiceRealm();
    const auto* self = realm && realm->ready() ? realm->localPlayer() : nullptr;
    if (!self) { localSpellModsOwner_ = 0; return; }
    auto table = localSpellModTable(*self, realm->content());
    if (localSpellModsOwner_ != self->guid) { spellFlatModsRef().clear(); spellPctModsRef().clear(); localSpellModsShown_.clear(); localSpellModsOwner_ = self->guid; }
    if (table == localSpellModsShown_) return;
    for (const bool pct : {false, true}) {
        network::Packet w;
        for (const auto& [key, value] : table)
            if (std::get<0>(key) == pct) {
                const auto shown = localSpellModsShown_.find(key);
                if (shown != localSpellModsShown_.end() && shown->second == value) continue;
                w.writeUInt8(std::get<2>(key)); w.writeUInt8(std::get<1>(key)); w.writeUInt32(uint32_t(value));
            }
        for (const auto& [key, value] : localSpellModsShown_)
            if (std::get<0>(key) == pct && !table.count(key)) { w.writeUInt8(std::get<2>(key)); w.writeUInt8(std::get<1>(key)); w.writeUInt32(0); }
        if (w.getData().empty()) continue;
        const auto handler = dispatchTable_.find(pct ? Opcode::SMSG_SET_PCT_SPELL_MODIFIER : Opcode::SMSG_SET_FLAT_SPELL_MODIFIER);
        if (handler == dispatchTable_.end()) continue;
        network::Packet packet(uint16_t(0), w.getData());
        handler->second(packet);
    }
    localSpellModsShown_ = std::move(table);
}

// P20 Unit::GetCollisionHeight from the client's DBCs: the native display (ChrRaces' male / female display) and its
// CreatureModelData; mounted, scale x (the mount model's MountHeight + CollisionHeight x Scale x display scale x 0.5),
// else scale x CollisionHeight x Scale x display scale; zero is DEFAULT_COLLISION_HEIGHT x scale. The field columns are
// AzerothCore's DBCfmt (CreatureDisplayInfofmt "nixifx..": ModelId 1, scale 4; CreatureModelDatafmt: Scale 4,
// CollisionHeight 15, MountHeight 16).
float GameHandler::localCollisionHeight(uint8_t race, uint8_t gender, uint32_t mountDisplay, float scale) {
    const float fallback = core::DEFAULT_COLLISION_HEIGHT * scale;
    auto* assets = services_.assetManager;
    if (!assets) return fallback;
    const auto races = assets->loadDBC("ChrRaces.dbc");
    const auto displays = assets->loadDBC("CreatureDisplayInfo.dbc");
    const auto models = assets->loadDBC("CreatureModelData.dbc");
    if (!races || !displays || !models || !races->isLoaded() || !displays->isLoaded() || !models->isLoaded()) return fallback;
    const int32_t raceRow = races->findRecordById(race);
    if (raceRow < 0) return fallback;
    const auto model = [&](uint32_t display, float& displayScale) -> int32_t {
        const int32_t row = display ? displays->findRecordById(display) : -1;
        if (row < 0) return -1;
        displayScale = displays->getFloat(uint32_t(row), 4);
        return models->findRecordById(displays->getUInt32(uint32_t(row), 1));
    };
    float nativeScale = 1.f, mountScale = 1.f;
    const int32_t native = model(races->getUInt32(uint32_t(raceRow), gender ? 5 : 4), nativeScale);
    if (native < 0) return fallback;
    const float body = models->getFloat(uint32_t(native), 15) * models->getFloat(uint32_t(native), 4) * nativeScale;
    float height = scale * body;
    if (mountDisplay) {
        const int32_t mount = model(mountDisplay, mountScale);
        height = mount < 0 ? 0.f : scale * (models->getFloat(uint32_t(mount), 16) + body * 0.5f);
    }
    return height == 0.f ? fallback : height;
}

// P20 LAN268 the log packets of the fights around this console (CombatLogs on a guest, the host's authority), as the
// reference client's handlers turn them into log lines: SMSG_ATTACKERSTATEUPDATE's swing and its avoidance, a spell's
// damage or SMSG_SPELLLOGMISS's miss, SMSG_PERIODICAURALOG's tick, SMSG_SPELLHEALLOG's heal and SMSG_SPELLENERGIZELOG's
// power, each followed by the blocked, resisted and absorbed parts. No floating combat text: that is the player's own.
void GameHandler::updateLocalCombatLogs() {
    auto* realm = localServiceRealm();
    if (!realm || !realm->ready()) return;
    const auto rows = realm->takeCombatLogRows();
    if (!combatHandler_) return;
    using T = CombatTextEntry::Type; using K = LocalCombatEventKind; using O = LocalMeleeOutcome;
    // P20 LAN272 a creature's SMSG_SPELL_GO (Spell::SendSpellGo to its set): the spell's kit at the caster and at the unit it
    // named, and UNIT_SPELLCAST_SUCCEEDED for the caster's unit id - as presentLocalRemoteCast does for a character. The cast
    // bar keeps following the creature's record (syncLocalUnitCast), which drops the finished cast.
    const auto presentLocalUnitSpellGo = [&](uint64_t caster, uint64_t target, uint32_t spellId) {
        auto* renderer = services_.renderer;
        auto* visuals = renderer ? renderer->getSpellVisualSystem() : nullptr;
        const auto position = [&](uint64_t guid, glm::vec3& out) {
            if (guid == playerGuid && renderer) { out = renderer->getCharacterPosition(); return true; }
            const auto entity = entityController_->getEntityManager().getEntity(guid);
            if (!entity) return false;
            out = core::coords::canonicalToRender(glm::vec3(entity->getLatestX(), entity->getLatestY(), entity->getLatestZ()));
            return true;
        };
        if (const auto* d = realm->content().spell(spellId); d && visuals && d->visualId) {
            glm::vec3 at;
            if (position(caster, at)) visuals->playSpellVisual(d->visualId, at, false, resolveUnitRenderInstance(caster));
            if (position(target, at)) visuals->playSpellVisual(d->visualId, at, true);
        }
        const std::string unitId = guidToUnitId(caster);
        if (!unitId.empty() && addonEventCallback_)
            addonEventCallback_("UNIT_SPELLCAST_SUCCEEDED", {unitId, getSpellName(spellId), getSpellRank(spellId),
                std::to_string(spellId), std::to_string(spellId)});
    };
    for (const auto& r : rows) {
        if (localCastRowKind(r.kind)) { presentLocalUnitSpellGo(r.source, r.target, r.spell); continue; }
        if (localEnergizeKind(r.kind)) { combatHandler_->addCombatLogRow(T::ENERGIZE, int32_t(r.amount), r.spell, r.powerType, r.source, r.target); continue; }
        const bool melee = r.kind == K::PlayerMelee || r.kind == K::NpcMelee || r.kind == K::PetMelee;
        const bool heal = r.kind == K::DirectHeal || r.kind == K::PeriodicHeal || r.kind == K::ProcHeal;
        T type = heal ? (r.kind == K::PeriodicHeal ? T::PERIODIC_HEAL : T::HEAL)
                      : r.kind == K::PeriodicDamage ? T::PERIODIC_DAMAGE : melee ? T::MELEE_DAMAGE : T::SPELL_DAMAGE;
        switch (r.outcome) {
            case O::Miss: type = T::MISS; break; case O::Dodge: type = T::DODGE; break; case O::Parry: type = T::PARRY; break;
            case O::Critical: type = heal ? T::CRIT_HEAL : T::CRIT_DAMAGE; break; case O::Glancing: type = T::GLANCING; break;
            case O::Crushing: type = T::CRUSHING; break; case O::Resist: type = T::RESIST; break; case O::Immune: type = T::IMMUNE; break;
            case O::Deflect: type = T::DEFLECT; break; case O::Reflect: type = T::REFLECT; break; default: break;
        }
        const bool fullResist = r.outcome == O::Resist && r.resisted; // one RESIST line carrying the whole hit, as the owner's views
        if ((r.amount || localOutcomeNullifiesDamage(r.outcome)) && !fullResist) combatHandler_->addCombatLogRow(type, int32_t(r.amount), r.spell, 0, r.source, r.target);
        if (r.blocked) combatHandler_->addCombatLogRow(T::BLOCK, int32_t(r.blocked), r.spell, 0, r.source, r.target);
        if (r.resisted) combatHandler_->addCombatLogRow(T::RESIST, int32_t(r.resisted), r.spell, 0, r.source, r.target);
        if (r.absorbed) combatHandler_->addCombatLogRow(T::ABSORB, int32_t(r.absorbed), r.spell, 0, r.source, r.target);
    }
}

// P20 LAN268 the authority's notices to this console (UnitNotices on a guest, the host's authority), fed to the handlers a
// server's packets reach as AzerothCore writes them: SMSG_CANCEL_COMBAT and SMSG_FISH_ESCAPED without a body,
// SMSG_CANCEL_AUTO_REPEAT and SMSG_BREAK_TARGET with the unit's packed guid, SMSG_CLEAR_TARGET with its full guid and
// SMSG_ENCHANTMENTLOG with the owner's and the caster's packed guids, the item and the enchantment.
void GameHandler::updateLocalUnitNotices() {
    auto* realm = localServiceRealm();
    if (!realm || !realm->ready()) return;
    const auto notices = realm->takeUnitNotices();
    for (size_t i = 0; i < notices.size(); ++i) {
        const auto& n = notices[i];
        network::Packet w; Opcode op;
        switch (n.kind) {
            case kLocalNoticeDispelLog: case kLocalNoticeStealLog: {
                // P20 LAN269 SMSG_SPELLDISPELLOG / SMSG_SPELLSTEALLOG: packed victim, packed caster, uint32 dispel spell, uint8 0,
                // uint32 count, per aura uint32 spell and uint8 0 - the success list of one effect (its notices in a row)
                op = n.kind == kLocalNoticeDispelLog ? Opcode::SMSG_SPELLDISPELLOG : Opcode::SMSG_SPELLSTEALLOG;
                std::vector<uint32_t> auras{n.enchant};
                while (i + 1 < notices.size() && notices[i + 1].kind == n.kind && notices[i + 1].subject == n.subject &&
                       notices[i + 1].caster == n.caster && notices[i + 1].item == n.item) auras.push_back(notices[++i].enchant);
                w.writePackedGuid(n.subject); w.writePackedGuid(n.caster); w.writeUInt32(n.item); w.writeUInt8(0);
                w.writeUInt32(uint32_t(auras.size()));
                for (const auto aura : auras) { w.writeUInt32(aura); w.writeUInt8(0); }
                break;
            }
            case kLocalNoticeCancelCombat: op = Opcode::SMSG_CANCEL_COMBAT; break;
            // P20 LAN270 Unit::SendPlaySpellVisual / SendPlaySpellImpact: uint64 unit, uint32 SpellVisualKit; Spell::EffectInstaKill:
            // uint64 caster, uint64 victim, uint32 spell.
            case kLocalNoticeSpellVisual: op = Opcode::SMSG_PLAY_SPELL_VISUAL; w.writeUInt64(n.subject); w.writeUInt32(n.item); break;
            case kLocalNoticeSpellImpact: op = Opcode::SMSG_PLAY_SPELL_IMPACT; w.writeUInt64(n.subject); w.writeUInt32(n.item); break;
            case kLocalNoticeInstakillLog: op = Opcode::SMSG_SPELLINSTAKILLLOG; w.writeUInt64(n.caster); w.writeUInt64(n.subject); w.writeUInt32(n.item); break;
            case kLocalNoticeCancelAutoRepeat: op = Opcode::SMSG_CANCEL_AUTO_REPEAT; w.writePackedGuid(n.subject); break;
            case kLocalNoticeFishEscaped: op = Opcode::SMSG_FISH_ESCAPED; break;
            case kLocalNoticeBreakTarget: op = Opcode::SMSG_BREAK_TARGET; w.writePackedGuid(n.subject); break;
            case kLocalNoticeClearTarget: op = Opcode::SMSG_CLEAR_TARGET; w.writeUInt64(n.subject); break;
            case kLocalNoticeEnchantmentLog: // WorldPackets::Item::EnchantmentLog: packed target, packed caster, item entry, enchantment
                op = Opcode::SMSG_ENCHANTMENTLOG; w.writePackedGuid(n.subject); w.writePackedGuid(n.caster); w.writeUInt32(n.item); w.writeUInt32(n.enchant); break;
            case kLocalNoticeLootMoney: // P20 LAN269 HandleLootMoneyOpcode: uint32 copper, uint8 sole looter
                op = Opcode::SMSG_LOOT_MONEY_NOTIFY; w.writeUInt32(n.item); w.writeUInt8(uint8_t(n.enchant)); break;
            case kLocalNoticeLootListGroup: case kLocalNoticeLootListSolo: { // P20 LAN269 Group::SendLooter / Unit::Kill
                op = Opcode::SMSG_LOOT_LIST; w.writeUInt64(n.subject);
                const uint64_t master = n.enchant ? realm->partyView().lootMaster : 0; // the group's master looter
                if (master) w.writePackedGuid(master); else w.writeUInt8(0);
                if (n.caster) w.writePackedGuid(n.caster); else w.writeUInt8(0);
                break;
            }
            // P20 LAN269 the Battlefield Manager (BattlefieldHandler.cpp): every packet opens with uint32 battle id.
            case kLocalNoticeBfQueueInvite: op = Opcode::SMSG_BATTLEFIELD_MGR_QUEUE_INVITE; w.writeUInt32(n.item); w.writeUInt8(uint8_t(n.enchant)); break;
            case kLocalNoticeBfQueueResponse: // uint32 zone, uint8 accepted, uint8 logging in (0 full), uint8 warmup 1
                op = Opcode::SMSG_BATTLEFIELD_MGR_QUEUE_REQUEST_RESPONSE; w.writeUInt32(n.item); w.writeUInt32(4197);
                w.writeUInt8(uint8_t(n.enchant & 1)); w.writeUInt8((n.enchant & 2) ? 0 : 1); w.writeUInt8(1); break;
            case kLocalNoticeBfEntryInvite: // uint32 zone, uint32 the game time to accept by
                op = Opcode::SMSG_BATTLEFIELD_MGR_ENTRY_INVITE; w.writeUInt32(n.item); w.writeUInt32(4197);
                w.writeUInt32(uint32_t(std::time(nullptr)) + n.enchant); break;
            case kLocalNoticeBfEntered: // uint8 1, uint8 1, uint8 AFK
                op = Opcode::SMSG_BATTLEFIELD_MGR_ENTERED; w.writeUInt32(n.item); w.writeUInt8(1); w.writeUInt8(1); w.writeUInt8(uint8_t(n.enchant)); break;
            case kLocalNoticeBfEjected: // uint8 reason, uint8 battle status 2, uint8 relocated 0
                op = Opcode::SMSG_BATTLEFIELD_MGR_EJECTED; w.writeUInt32(n.item); w.writeUInt8(uint8_t(n.enchant)); w.writeUInt8(2); w.writeUInt8(0); break;
            case kLocalNoticePlayerBound: // P20 LAN269 Spell::EffectBind: uint64 caster, uint32 area
                op = Opcode::SMSG_PLAYERBOUND; w.writeUInt64(n.caster); w.writeUInt32(n.item); break;
            // P20 LAN272 Player::SendMovieStart: uint32 movie.
            case kLocalNoticeTriggerMovie: op = Opcode::SMSG_TRIGGER_MOVIE; w.writeUInt32(n.item); break;
            // Map::SetZoneOverrideLight: uint32 the map's default light, uint32 override, uint32 fade ms. This client's handler
            // reads the override and the fade (its renderer keeps the map's own light), so the default goes as 0.
            case kLocalNoticeOverrideLight: op = Opcode::SMSG_OVERRIDE_LIGHT; w.writeUInt32(0); w.writeUInt32(n.item); w.writeUInt32(n.enchant); break;
            case kLocalNoticeEncounterUnit: { // InstanceScript::SendEncounterUnit: uint32 type, then per type
                op = Opcode::SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT;
                const uint32_t type = n.enchant & 0xff; const uint8_t p1 = uint8_t(n.enchant >> 8), p2 = uint8_t(n.enchant >> 16);
                w.writeUInt32(type);
                if (type <= 2) { w.writePackedGuid(n.subject); w.writeUInt8(p1); }
                else if (type == 3 || type == 4 || type == 6) w.writeUInt8(p1);
                else if (type == 5) { w.writeUInt8(p1); w.writeUInt8(p2); }
                break;
            }
            case kLocalNoticeEnvironmentalDamage: { // EnvironmentalDamageLog: uint64 victim, uint8 type, uint32 amount, then
                // AzerothCore's resisted and absorbed (the handler swaps them back for WotLK; older layouts send absorbed first)
                op = Opcode::SMSG_ENVIRONMENTAL_DAMAGE_LOG;
                const uint32_t absorbed = uint32_t(n.caster >> 32), resisted = uint32_t(n.caster);
                w.writeUInt64(n.subject); w.writeUInt8(uint8_t(n.enchant)); w.writeUInt32(n.item);
                const bool wotlk = isActiveExpansion("wotlk");
                w.writeUInt32(wotlk ? resisted : absorbed); w.writeUInt32(wotlk ? absorbed : resisted);
                break;
            }
            default: continue;
        }
        const auto handler = dispatchTable_.find(op);
        if (handler == dispatchTable_.end()) continue;
        network::Packet packet(uint16_t(0), w.getData());
        handler->second(packet);
        // the realm's wallet stays the truth: the notice's coin is already in it (the handler adds the share to its copy)
        if (op == Opcode::SMSG_LOOT_MONEY_NOTIFY) if (const auto* self = realm->localPlayer()) playerMoneyCopper_ = self->money;
    }
}

// P20 LAN269 the loot window this console's character has open (LootWindow on a guest, the host's authority), fed to the
// handlers a server's packets reach as AzerothCore writes them: Player::SendLoot's SMSG_LOOT_RESPONSE when a window opens
// (uint64 corpse, uint8 LOOT_CORPSE, LootView: uint32 gold, uint8 count, per item uint8 slot, uint32 entry, uint32 count,
// uint32 display, uint32 random suffix, int32 random property, uint8 LOOT_SLOT_TYPE_ALLOW_LOOT), NotifyItemRemoved's
// SMSG_LOOT_REMOVED (uint8 slot) for each item gone from it, NotifyMoneyRemoved's empty SMSG_LOOT_CLEAR_MONEY when its coin
// went, and Player::SendLootRelease's SMSG_LOOT_RELEASE_RESPONSE (uint64 corpse, uint8 1) when it closed - a window opened
// on another corpse releases the first (Player::SendLoot's DoLootRelease). While the local master loot window is up the
// change waits for it.
void GameHandler::updateLocalLootWindow() {
    auto* realm = localServiceRealm();
    LocalLootWindowView now;
    // P20 LAN270 this client takes every source's loot in the window (AzerothCore always sends SMSG_LOOT_RESPONSE; the
    // client's auto loot takes the items from it): LootWindows once for each character it plays.
    if (realm && realm->ready()) if (const auto* self = realm->localPlayer(); self && self->guid != localLootWindowsGuid_) {
        if (realm->setLootWindows(true)) localLootWindowsGuid_ = self->guid;
    }
    if (realm && realm->ready()) now = realm->lootWindow();
    if (now == localLootWindowShown_) return;
    if (inventoryHandler_ && inventoryHandler_->isLocalMasterLootOpen()) return;
    const auto feed = [this](Opcode op, network::Packet& written) {
        const auto handler = dispatchTable_.find(op);
        if (handler == dispatchTable_.end()) return;
        network::Packet packet(uint16_t(0), written.getData());
        handler->second(packet);
    };
    const auto& shown = localLootWindowShown_;
    const bool reopened = now.npc && (now.npc != shown.npc || now.openSerial != shown.openSerial);
    if (shown.npc && (!now.npc || now.npc != shown.npc)) {
        // the client's own CloseLoot already closed it: no second LOOT_CLOSED
        if (inventoryHandler_ && inventoryHandler_->isLootWindowOpen() && inventoryHandler_->getCurrentLoot().lootGuid == shown.npc) {
            network::Packet w; w.writeUInt64(shown.npc); w.writeUInt8(1); feed(Opcode::SMSG_LOOT_RELEASE_RESPONSE, w);
        }
    }
    if (reopened) {
        network::Packet w; w.writeUInt64(now.npc); w.writeUInt8(now.type ? now.type : 1); w.writeUInt32(now.money); w.writeUInt8(uint8_t(now.slots.size()));
        for (const auto& s : now.slots) {
            const auto* item = realm->content().item(s.itemId);
            w.writeUInt8(s.slot); w.writeUInt32(s.itemId); w.writeUInt32(s.count); w.writeUInt32(item ? item->displayId : 0);
            w.writeUInt32(0); w.writeUInt32(0); w.writeUInt8(0);
        }
        feed(Opcode::SMSG_LOOT_RESPONSE, w);
    } else if (now.npc) {
        for (const auto& s : shown.slots)
            if (std::none_of(now.slots.begin(), now.slots.end(), [&](const LocalLootWindowSlot& n) { return n.slot == s.slot; })) {
                network::Packet w; w.writeUInt8(s.slot); feed(Opcode::SMSG_LOOT_REMOVED, w);
            }
        if (shown.money && !now.money) { network::Packet w; feed(Opcode::SMSG_LOOT_CLEAR_MONEY, w); }
    }
    localLootWindowShown_ = now;
}
} // namespace wowee::game
