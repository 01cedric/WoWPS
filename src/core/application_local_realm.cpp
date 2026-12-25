#include "game/local_deserter.hpp"
#include "game/local_guild_bank.hpp"
#include "game/local_barber.hpp"
#include "core/application.hpp"
#include "core/presentation_recovery.hpp"
#include "game/local_faction_dbc.hpp"
#include "game/local_client_table_import.hpp"
#include "game/local_go_animation_delivery.hpp"
#include <chrono>
#include <cstdio>
#include "core/entity_spawner.hpp"
#include "core/coordinates.hpp"
#include "core/config_paths.hpp"
#include "core/logger.hpp"
#include "game/local_realm.hpp"
#include "game/local_map_area.hpp"
#include "game/local_entry_recovery.hpp"
#include "game/local_line_of_sight.hpp" // 4.1659 localSceneFirstHit
#include "game/local_services.hpp"
#include "game/local_scripted_portals.hpp"
#include "rendering/spell_visual_system.hpp"
#include "rendering/character_renderer.hpp"
#include "addons/addon_manager.hpp"
#include "game/local_character_visuals.hpp"
#include "game/local_area_trigger_import.hpp"
#include "game/local_gameobject_display_bounds.hpp"
#include "game/local_map_import.hpp"
#include "game/local_battleground_import.hpp"
#include "game/local_human_ratings.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_pet_spell_metadata.hpp"
#include "game/local_unit_movement_speeds.hpp" // P4 a possessed character's run speed
#include "game/local_arena_enchant_import.hpp"
#include "game/local_glyph_import.hpp"
#include "game/local_world_catalog.hpp"
#include "game/local_graveyard_sites.hpp"
#include "game/local_pet.hpp"
#include "game/local_stable_slot_prices.hpp"
#include "game/local_pet_bar.hpp"
#include "game/local_talents.hpp"
#include "game/pet_action.hpp"
#include "game/game_handler.hpp"
#include "game/transport_manager.hpp"
#include "audio/audio_coordinator.hpp"
#include "game/expansion_profile.hpp"
#include "auth/auth_handler.hpp"
#include "pipeline/asset_manager.hpp"
#include "pipeline/wdt_loader.hpp"
#include "pipeline/wmo_loader.hpp"
#include "pipeline/wmo_group_path.hpp"
#include "rendering/wmo_renderer.hpp"
#include "rendering/m2_renderer.hpp"
#include "rendering/renderer.hpp"
#include "rendering/camera_controller.hpp"
#include "rendering/terrain_manager.hpp"
#include "rendering/water_renderer.hpp"
#include <random>
#include "ui/ui_manager.hpp"
#include "ui/game_screen.hpp"
#include "rendering/animation_controller.hpp"
#include <fstream>
#include <filesystem>
#include <system_error>
#include <algorithm>
#include <imgui.h>
#ifdef WOWEE_PS4
#include "platform/ps4/input_ps4.hpp"
#include "platform/ps4/cpu_memory.hpp"
#include "platform/ps4/heap_growth.hpp"
#include "core/window.hpp"
#include "rendering/loading_screen.hpp"
#include "platform/ps4/ps4_platform.hpp"
#endif
#include <cmath>
#include <cstdlib>

namespace wowee::core {
namespace {
game::Character localCharacter(const game::LocalRealmPlayer& player,
                               const game::LocalWorldContent* content = nullptr) {
    auto character = game::localCharacterVisual(player, content);
    // Player::BuildEnumData's customize flags from the at-login services the host set.
    character.customizeFlags = game::localCharCustomizeFlags(player.atLoginFlags);
    if (player.dead) character.flags |= 0x2000u;
    return character;
}

std::string localContentPath() {
#ifdef WOWEE_PS4
    const std::string overrideContent = "/data/wow_ps/realm/world.json";
#else
    const std::string overrideContent = getConfigRoot() + "/realm/world.json";
#endif
    return std::ifstream(overrideContent).good()
        ? overrideContent : resolveRelativeAssetPath("assets/local_realm/world.json");
}
bool localMapAssetsReady(pipeline::AssetManager& assets, const game::LocalRealmPlayer& player, bool& wmoOnly) {
    std::string map = WorldLoader::mapIdToName(player.mapId);
    if (const auto dbc = assets.loadDBC("Map.dbc"); dbc && dbc->isLoaded() && dbc->getFieldCount() >= 2) {
        for (uint32_t row = 0; row < dbc->getRecordCount(); ++row)
            if (dbc->getUInt32(row, 0) == player.mapId) { map = dbc->getString(row, 1); break; }
    }
    if (map.empty()) { LOG_ERROR("[LOCAL_WORLD] map has no Map.dbc name: ", player.mapId); return false; }
    const std::string base = "World\\Maps\\" + map + "\\" + map;
    const auto wdt = assets.readFile(base + ".wdt");
    if (wdt.empty()) { LOG_ERROR("[LOCAL_WORLD] missing WDT: ", base); return false; }
    const auto info = pipeline::parseWDT(wdt);
    wmoOnly = info.isWMOOnly();
    bool geometry = false;
    if (wmoOnly && !info.rootWMOPath.empty()) {
        const auto rootBytes = assets.readFile(info.rootWMOPath);
        if (!rootBytes.empty()) {
            const auto root = pipeline::WMOLoader::load(rootBytes);
            geometry = root.nGroups > 0;
            for (uint32_t group = 0; geometry && group < root.nGroups; ++group) {
                bool found = false;
                for (const auto& path : pipeline::wmoGroupCandidates(info.rootWMOPath, group))
                    if (!assets.readFile(path).empty()) { found = true; break; }
                if (!found) {
                    LOG_ERROR("[LOCAL_WORLD] missing WMO group: ", info.rootWMOPath, " group=", group);
                    geometry = false;
                }
            }
        }
    }
    else {
        const auto position = coords::canonicalToRender(coords::serverToCanonical(glm::vec3(player.x, player.y, player.z)));
        const auto tile = coords::worldToTile(position.x, position.y);
        geometry = !assets.readFile(base + "_" + std::to_string(tile.first) + "_" + std::to_string(tile.second) + ".adt").empty();
    }
    const bool model = !assets.readFile(game::getPlayerModelPath(localCharacter(player))).empty();
    LOG_INFO("[LOCAL_WORLD] preflight map=", player.mapId, " name=", map, " instance=", player.instanceId,
             " WMO-only=", wmoOnly, " geometry=", geometry, " avatar=", model);
    return geometry && model;
}

std::string localSaveDirectory() {
#ifdef WOWEE_PS4
    return "/data/wow_ps/saves/local_realm";
#else
    return getConfigRoot() + "/saves/local_realm";
#endif
}

/// The marker that asks for the ten level-80 test characters.
///
/// The console has no keyboard, so the only way a player can ask for anything
/// is to put a file somewhere over FTP. The path is resolved through the
/// platform's own writable-root helper - the same one the boot log, the
/// settings and env.txt use, and the one that still answers with the legacy
/// /data/wow_ps/wowee tree on a console that has one - rather than through a
/// second hardcoded literal that would silently disagree with it. The client
/// never creates this file; it only ever consumes one.
std::string localTestCharacterMarker() {
#ifdef WOWEE_PS4
    return platform::ps4::writableRoot() + "/create_test_characters";
#else
    return getConfigRoot() + "/create_test_characters";
#endif
}
}

void Application::requestLocalRealm(int mode, const std::string& name, const std::string& host, uint8_t gender,
                                    uint8_t race, uint8_t classId, uint8_t characterSlot, const std::string& realmName, uint16_t realmPort) {
    if ((state != AppState::AUTHENTICATION && state != AppState::CHARACTER_SELECTION) || localRealmBusy()) return;
    if (mode < 1 || mode > 3 || characterSlot > 9 ||
        !game::isValidRaceClassCombo(static_cast<game::Race>(race), static_cast<game::Class>(classId))) return;
    pendingLocalRealm_ = LocalRealmRequest{mode, name, host, static_cast<uint8_t>(gender == 1 ? 1 : 0),
                                         race, classId, characterSlot};
    pendingLocalRealm_->playerLimit = localHostPlayerLimit_;
    pendingLocalRealm_->realmName = mode == 2 ? localHostRealmName_ : realmName;
    pendingLocalRealm_->realmPort = realmPort;
}

void Application::localRealmStatus(const std::string& message, bool isError) {
    if (isError) LOG_ERROR("[LOCAL_ENTRY] ", message);
    if (!uiManager) return;
    if (localCharacterFlow_ && (state == AppState::CHARACTER_SELECTION || state == AppState::CHARACTER_CREATION)) {
        if (state == AppState::CHARACTER_CREATION) uiManager->getCharacterCreateScreen().setStatus(message, isError);
        else uiManager->getCharacterScreen().setStatus(message, isError);
        return;
    }
    uiManager->getAuthScreen().setStatus(message, isError);
}

void Application::refreshLocalCharacterList() {
    localSlotCharacters_.clear();
    std::vector<game::Character> list;
    const auto savedCharacters = lanCharacterFlowActive()
        ? (localRealm_ ? localRealm_->remoteCharacters() : std::vector<game::LocalSavedCharacter>{})
        : game::LocalRealm::savedCharacters(localSaveDirectory());
    game::LocalGameplay previewContent;
    const game::LocalWorldContent* content = nullptr;
    if (lanCharacterFlowActive() && localRealm_) content = &localRealm_->content();
    else if (!savedCharacters.empty()) {
        std::string error;
        // Read once for this list refresh. This does not start a realm or
        // initialize/migrate a saved player, and honors the same world override.
        if (previewContent.loadContent(localContentPath(), error)) content = &previewContent.content();
        else LOG_WARNING("[LOCAL_REALM] saved equipment preview unavailable: ", error);
    }
    for (const auto& saved : savedCharacters) {
        auto character = localCharacter(saved.player, content);
        const auto visibleItems = std::count_if(character.equipment.begin(), character.equipment.end(),
            [](const game::EquipmentItem& item) { return !item.isEmpty(); });
        LOG_INFO("[LOCAL_REALM] saved appearance slot=", static_cast<int>(saved.slot),
                 " visibleItems=", visibleItems, " bytes=", character.appearanceBytes);
        list.push_back(std::move(character));
        localSlotCharacters_.push_back({saved.slot, saved.player.guid, saved.player.name,
                                        saved.player.race, saved.player.classId, saved.player.gender});
    }
    LOG_INFO("[LOCAL_REALM] character roster source=", lanCharacterFlowActive() ? "host" : "local", " count=", list.size());
    if (gameHandler) gameHandler->setLocalCharacterList(std::move(list));
}

void Application::beginLocalCharacterFlow(int mode, size_t playerLimit, const std::string& realmName) {
    localHostRealmName_ = realmName;
    if (state != AppState::AUTHENTICATION || localRealmBusy()) return;
    if (mode != 1 && mode != 2) return;
    if (!assetManager || !assetManager->isInitialized()) {
        if (uiManager) uiManager->getAuthScreen().setStatus(
            "Game data is missing. Copy your WotLK 3.3.5a MPQs to /data/wow_ps/gamefiles/wotlk/Data and restart.", true);
        return;
    }
    if (authHandler) authHandler->disconnect();
    localCharacterFlow_ = true;
    localCharacterMode_ = mode;
    localHostPlayerLimit_ = std::clamp(playerLimit, game::LocalRealm::MinPlayers, game::LocalRealm::MaxPlayers);
    // Ten level-80 test characters, one per class. There is no key for this, no
    // menu entry and no console command: the only trigger is a file the player
    // put under the writable root over FTP, so nothing in ordinary play can
    // reach it. The marker is consumed before anything is written, so it runs
    // at most once however it ends.
    std::error_code markerError;
    if (std::filesystem::exists(localTestCharacterMarker(), markerError)) {
        const auto& first = game::kLocalTestCharacters[0];
        LocalRealmRequest seed{mode, first.name, "", 0, first.race, first.classId, first.slot};
        seed.seedTestCharacters = true;
        seed.playerLimit = localHostPlayerLimit_;
        pendingLocalRealm_ = seed;
        LOG_WARNING("[LOCAL_SESSION] test character marker present at ", localTestCharacterMarker(),
                    "; seeding ", game::kLocalTestCharacterCount, " level-",
                    int(game::kLocalTestCharacterLevel), " characters on this entry");
    }
    refreshLocalCharacterList();
    if (uiManager) {
        auto& screen = uiManager->getCharacterScreen();
        screen.setLocalRealmMode(true);
        screen.reset();
        screen.setStatus(mode == 2 ? "LAN Host: the selected character opens the realm on this console." : "", false);
    }
    setState(AppState::CHARACTER_SELECTION);
}

void Application::beginLanCharacterFlow(const std::string& host, const std::string& realmName, uint16_t port, uint64_t realmId) {
    if (state != AppState::AUTHENTICATION || localRealmBusy()) return;
    if (!assetManager || !assetManager->isInitialized()) { localRealmStatus("Game data is not ready.", true); return; }
    if (authHandler) authHandler->disconnect();
    localCharacterFlow_ = true; localCharacterMode_ = 3; localRosterRevision_ = 0; localCreatedName_.clear();
    localHostRealmName_ = realmName; localSlotCharacters_.clear();
    if (gameHandler) gameHandler->setLocalCharacterList({});
    if (uiManager) { auto& screen = uiManager->getCharacterScreen(); screen.setLocalRealmMode(true); screen.reset(); }
    pendingLocalRealm_ = LocalRealmRequest{3, "Lobby", host, 0, 1, 1, 0};
    pendingLocalRealm_->realmName = realmName; pendingLocalRealm_->realmPort = port; pendingLocalRealm_->expectedRealmId = realmId;
    setState(AppState::CHARACTER_SELECTION);
    localRealmStatus("Reading characters from " + realmName + "...", false);
}
void Application::refreshLanCharacters() {
    if (!lanCharacterFlowActive() || !localRealm_ || !localRealm_->refreshRemoteCharacters()) return;
    localRealmStatus(localRealm_->status(), false);
}
void Application::enterLocalCharacter(uint64_t guid) {
    if (!localCharacterFlow_) return;
    for (const auto& c : localSlotCharacters_) {
        if (c.guid != guid) continue;
        if (lanCharacterFlowActive()) {
            const bool ok = localRealm_ && localRealm_->connectCharacter(c.slot);
            localRealmStatus(ok ? "Connecting: " + c.name + "..." : "Character unavailable. Refresh the list.", !ok);
            return;
        }
        requestLocalRealm(localCharacterMode_, c.name, "", c.gender, c.race, c.classId, c.slot);
        if (pendingLocalRealm_) localRealmStatus("Loading world: " + c.name + "...", false);
        else if (!localRealmBusy()) localRealmStatus("The selected character is incompatible with WotLK.",true);
        return;
    }
    localRealmStatus("Character not found. The list has been refreshed.", true);
    refreshLocalCharacterList();
}

// the realm's runtime map data (local_map_area.hpp), built once from the client's own DBCs and map files.
// also reached from the character screen: a faction change's flight-path rebuild asks Map::GetZoneId.
void Application::ensureLocalMapArea() {
    if (localMapArea_ || !assetManager) return;
    const auto mapDb=assetManager->loadDBCOptional("Map.dbc");
    const auto areaDb=assetManager->loadDBCOptional("AreaTable.dbc");
    const auto wmoAreaDb=assetManager->loadDBCOptional("WMOAreaTable.dbc");
    game::LocalMapAreaDbcRows rows;
    const auto rowsOf=[](const std::shared_ptr<pipeline::DBCFile>& db,uint32_t minFields)->uint32_t{
        return db&&db->isLoaded()&&db->getFieldCount()>minFields?db->getRecordCount():0u;};
    rows.mapRows=[&]{return rowsOf(mapDb,22);};
    rows.mapU32=[&](uint32_t r,uint32_t f){return mapDb->getUInt32(r,f);};
    rows.mapString=[&](uint32_t r,uint32_t f){return mapDb->getString(r,f);};
    rows.areaRows=[&]{return rowsOf(areaDb,2);};
    rows.areaU32=[&](uint32_t r,uint32_t f){return areaDb->getUInt32(r,f);};
    rows.wmoAreaRows=[&]{return rowsOf(wmoAreaDb,10);};
    rows.wmoAreaU32=[&](uint32_t r,uint32_t f){return wmoAreaDb->getUInt32(r,f);};
    const auto objectDisplayDb=assetManager->loadDBCOptional("GameObjectDisplayInfo.dbc"); // 4.1896 the dynamic tree's models
    rows.objectDisplayRows=[&]{return rowsOf(objectDisplayDb,1);};
    rows.objectDisplayU32=[&](uint32_t r,uint32_t f){return objectDisplayDb->getUInt32(r,f);};
    rows.objectDisplayString=[&](uint32_t r,uint32_t f){return objectDisplayDb->getString(r,f);};
    const auto liquidTypeDb=assetManager->loadDBCOptional("LiquidType.dbc"); // 4.1899 the navigation tiles' liquid areas
    rows.liquidTypeRows=[&]{return rowsOf(liquidTypeDb,3);};
    rows.liquidTypeU32=[&](uint32_t r,uint32_t f){return liquidTypeDb->getUInt32(r,f);};
    auto tables=game::localMapAreaTablesFromDbc(rows);
    LOG_INFO("[LOCAL_MAP_AREA] maps=",tables.mapDirectory.size()," areas=",tables.areaZone.size()," wmoAreas=",tables.wmoAreas.size());
    // the navigation tiles' Recast work on a worker thread; the file reads stay on this thread.
    localMapArea_=std::make_shared<game::LocalMapArea>(std::move(tables),
        [assets=assetManager.get()](const std::string& path){return assets->readFileOptional(path);},24,true);
}

// the character screen's customize / faction / race change of a local character: applied to its save before the
// world loads (LocalRealm::changeSavedCharacter), with the realm's answer as the status. 4.1907 a LAN guest's request goes
// to the host (LocalRealm::changeRemoteCharacter), whose answer arrives with the refreshed roster.
void Application::changeLocalCharacter(uint64_t guid, const game::LocalCharacterChange& change) {
    if (!localCharacterFlow_ || localRealmBusy()) return;
    for (const auto& c : localSlotCharacters_) {
        if (c.guid != guid) continue;
        if (lanCharacterFlowActive()) {   // 4.1907 a guest's character lives on the host, which applies the change
            const bool ok = localRealm_ && localRealm_->changeRemoteCharacter(c.slot, guid, change);
            localRealmStatus(ok ? "Changing character on host..." : "Character is unavailable or online.", !ok); return;
        }
        ensureLocalMapArea();
        game::LocalAreaResolver areaAt;
        if (localMapArea_) areaAt = [area = localMapArea_](uint32_t m, float x, float y, float z) { return area->zoneAndArea(m, x, y, z); };
        const uint8_t result = game::LocalRealm::changeSavedCharacter(localSaveDirectory(), c.slot, change, areaAt);
        refreshLocalCharacterList();
        if (result == game::kLocalCharResponseSuccess) { localRealmStatus("Character changed.", false); return; }
        const char* why = game::charResponseText(result);
        localRealmStatus(std::string("The change was refused") + (why ? std::string(": ") + why : std::string(".")), true);
        return;
    }
    localRealmStatus("Character not found. The list has been refreshed.", true);
    refreshLocalCharacterList();
}

void Application::createLocalCharacter(const game::CharCreateData& data) {
    if (!localCharacterFlow_ || localRealmBusy()) return;
    int slot = -1;
    if (lanCharacterFlowActive()) {
        if (!localRealm_ || !localRealm_->characterListReady()) { localRealmStatus("Wait for the host character list.", true); return; }
        for (int candidate = 0; candidate < game::LocalRealm::MaxCharacterSlots; ++candidate) {
            if (std::none_of(localSlotCharacters_.begin(), localSlotCharacters_.end(), [candidate](const auto& c) { return c.slot == candidate; })) { slot = candidate; break; }
        }
    } else slot = game::LocalRealm::freeCharacterSlot(localSaveDirectory());
    if (slot < 0) {
        localRealmStatus("All ten character slots are occupied.", true);
        return;
    }
    if (!game::isValidRaceClassCombo(data.race, data.characterClass)) {
        localRealmStatus("This race and class combination is not available.", true);
        return;
    }
    if (lanCharacterFlowActive()) {
        localRealm_->setCharacterOptions(uint8_t(data.race), uint8_t(data.characterClass), data.gender == game::Gender::FEMALE ? 1 : 0);
        localRealm_->setCharacterAppearance(data.skin, data.face, data.hairStyle, data.hairColor, data.facialHair, data.useFemaleModel);
        const bool ok = localRealm_->createRemoteCharacter(uint8_t(slot), data.name);
        if (ok) localCreatedName_ = data.name;
        localRealmStatus(ok ? "Saving new character on host..." : "Host character creation could not start.", !ok);
        return;
    }
    LocalRealmRequest request{localCharacterMode_, data.name, "",
                              static_cast<uint8_t>(data.gender == game::Gender::FEMALE ? 1 : 0),
                              static_cast<uint8_t>(data.race), static_cast<uint8_t>(data.characterClass),
                              static_cast<uint8_t>(slot)};
    request.skin = data.skin; request.face = data.face; request.hairStyle = data.hairStyle;
    request.hairColor = data.hairColor; request.facialHair = data.facialHair;
    request.useFemaleModel = data.useFemaleModel;
    request.createOnly = true;
    request.playerLimit = localHostPlayerLimit_;
    request.realmName = localHostRealmName_;
    pendingLocalRealm_ = request;
    localRealmStatus("Creating character...", false);
}

void Application::deleteLocalCharacter(uint64_t guid) {
    if (!localCharacterFlow_ || localRealmBusy()) return;
    for (const auto& c : localSlotCharacters_) {
        if (c.guid != guid) continue;
        if (lanCharacterFlowActive()) {
            const bool ok = localRealm_ && localRealm_->deleteRemoteCharacter(c.slot, guid);
            localRealmStatus(ok ? "Deleting character on host..." : "Character is unavailable or online.", !ok); return;
        }
        const auto name = c.name; // refresh clears the owning vector.
        const bool ok = game::LocalRealm::deleteSavedCharacter(localSaveDirectory(), c.slot);
        refreshLocalCharacterList();
        if (uiManager) uiManager->getCharacterScreen().reset();
        localRealmStatus(ok ? "Character deleted: " + name : "Deletion failed; see the log.", !ok);
        return;
    }
    localRealmStatus("Character not found.", true);
}

void Application::leaveLocalCharacterFlow() {
    localCharacterFlow_ = false;
    stopLocalRealm();
    if (gameHandler) gameHandler->setLocalCharacterList({});
    if (uiManager) {
        uiManager->getCharacterScreen().setLocalRealmMode(false);
        uiManager->getCharacterScreen().reset();
        uiManager->getAuthScreen().setStatus("", false);
    }
    setState(AppState::AUTHENTICATION);
}

bool Application::localRealmBusy() const {
    if (localRealm_ && localRealm_->state() == game::LocalRealmState::Browsing)
        return pendingLocalRealm_.has_value() || localRealm_->characterOperationPending();
    return pendingLocalRealm_.has_value() ||
        (localRealm_ && localRealm_->state() != game::LocalRealmState::Stopped &&
         localRealm_->state() != game::LocalRealmState::Error);
}

void Application::cancelLocalRealm() {
    // Called while the menu is rendering: no GPU objects are destroyed here.
    pendingLocalRealm_.reset();
    disconnectNotice_ = "Connection cancelled. Select the realm to reconnect.";
    logoutToLogin();
}

void Application::stopLocalRealm() {
    pendingLocalRealm_.reset();
    localRealmPendingGoAnimations_.clear();
    if (gameHandler) gameHandler->resetLocalPresentation();
    if (localRealm_) {
        const auto* saved = localRealm_->localPlayer();
        if (localRealmEntered_ && state == AppState::IN_GAME && playerCharacterSpawned && renderer && gameHandler &&
            saved && (!saved->dead || saved->ghost) && !localWorldEntryGate_.waiting() && !characterIntroOwnsView() &&
            (!worldLoader_ || (!worldLoader_->hasPendingEntry() && !worldLoader_->isLoadingWorld())) &&
            saved->positionRevision == localRealmPositionRevision_ &&
            saved->mapId == gameHandler->getCurrentMapId() && saved->instanceId == localRealmInstanceId_) {
            const auto p = coords::canonicalToServer(coords::renderToCanonical(renderer->getCharacterPosition()));
            localRealm_->setLocalPosition(gameHandler->getCurrentMapId(), p.x, p.y, p.z,
                coords::canonicalToServerYaw(coords::characterYawDegToCanonical(renderer->getCharacterYaw())));
        }
        localRealm_->stop();
        if (localRealmEntered_ && !localRealm_->error().empty() && disconnectNotice_.empty())
            disconnectNotice_ = localRealm_->error();
        // stop() closes networking and saves, but retains catalog/runtime caches.
        // Release them before the next character allocates another realm.
        localRealm_.reset();
    }
    localRealmEntered_ = false;
    localWorldEntryGate_.reset();
    localRealmInstanceId_ = 0;
    localRealmWmoOnly_ = false;
    localRealmTravelNotice_.clear();
    localEntryNotice_.clear();
    localEntryRecoveries_ = 0;
    localRealmRemoteGuids_.release();
    localRealmNpcGuids_.release();
    localRealmPetGuids_.release();
    localRealmTransportGuids_.release();
    localRealmPresentScratch_.release();
    localRealmMeleeScratch_.release();
    localRealmPresentationSnapshot_.reset();
    localPresentationOomFrames_ = 0;
    localRealmTarget_ = 0;
    localRealmMenuOpen_ = false;
#ifdef WOWEE_PS4
    platform::ps4::setInputMenuNavigation(platform::ps4::MenuOwner::LocalRealm, false);
#endif
    localRealmJournalOpen_ = false;
    localRealmInventoryOpen_ = false;
    localRealmNpcPanelOpen_ = false;
    localRealmDialogueNpc_ = 0;
    localRealmDialogueQuest_ = 0;
    localRealmNotice_ = {};
    localScriptDialogueNotice_ = {};
    localCreatureChatRevision_ = 0;
    if (renderer && renderer->getCameraController()) renderer->getCameraController()->setMovementRooted(false);
    if (renderer && renderer->getAnimationController()) {
        renderer->getAnimationController()->setDead(false);
        renderer->getAnimationController()->resetCombatVisualState();
    }
}

bool Application::recoverLocalEntryPosition(const std::string& reason) {
    if (!localRealm_ || !localRealm_->localPlayer() || !assetManager || localEntryRecoveries_ >= 3) return false;
    // A place qualifies when its map data is present and the client's data does not say "no floor" there.
    const auto floorSampler = [area = localMapArea_](uint32_t mapId, float x, float y, float z, float maxSearch) {
        game::LocalGroundSample sample;
        if (area) { sample.grid = area->gridHeight(mapId, x, y); sample.vmap = area->staticFloor(mapId, x, y, z, maxSearch); }
        return sample;
    };
    const auto acceptable = [&](uint32_t mapId, float x, float y, float z) {
        auto probe = *localRealm_->localPlayer();
        probe.mapId = mapId; probe.x = x; probe.y = y; probe.z = z; probe.instanceId = 0;
        bool wmoOnly = false;
        return localMapAssetsReady(*assetManager, probe, wmoOnly) &&
               game::localProbeEntryFloor(floorSampler, mapId, x, y, z).kind != game::LocalEntryFloor::Kind::Unsupported;
    };
    if (!localRealm_->recoverLocalPosition(acceptable, reason)) return false;
    ++localEntryRecoveries_;
    localEntryNotice_ = localRealm_->takeEntryNotice();
    localRealmStatus(localEntryNotice_, false);
    if (renderer && renderer->getCameraController()) renderer->getCameraController()->suspendGravityFor(2.f);
    return true;
}

bool Application::enterLocalRealmPortal(uint32_t portalId, bool privateInstance) {
    localRealmTravelNotice_.clear();
    if (!localRealm_ || !assetManager || !localRealm_->localPlayer()) return false;
    if (game::localScriptedPortal(portalId)) return localRealm_->enterPortal(portalId,false);
    if (!localRealm_->content().catalog) return false;
    for (const auto& destination : localRealm_->content().catalog->destinations()) {
        if (destination.id != portalId) continue;
        auto probe = *localRealm_->localPlayer();
        probe.mapId = destination.mapId; probe.x = destination.x; probe.y = destination.y;
        probe.z = destination.z; probe.orientation = destination.orientation;
        bool wmoOnly = false;
        if (!localMapAssetsReady(*assetManager, probe, wmoOnly)) {
            localRealmTravelNotice_ = "Destination map data is missing. Your character remains at the entrance.";
            LOG_ERROR("[LOCAL_WORLD] portal assets rejected before travel id=", portalId, " targetMap=", probe.mapId);
            return false;
        }
        return localRealm_->enterPortal(portalId, privateInstance);
    }
    return false;
}

void Application::prepareLocalFrameXml() {
    if (!localRealm_ || !addonManager_ || !gameHandler || !gameHandler->isLocalExploration()) return;
    localFrameXml_.install(*addonManager_->getLuaEngine(), [this]{return localRealm_.get();},
        [this]{return localRealmTarget_;}, [this]{logoutToLogin();}, [this](uint64_t guid){
            if(localRealm_ && gameHandler) for(const auto& n:localRealm_->npcs())
                if(n.guid==guid){gameHandler->greetLocalRealmNpc(n);break;}
        }, {}, gameHandler.get());
}

void Application::seedLocalTestCharacters(const std::string& saveDirectory) {
    const auto marker = localTestCharacterMarker();
    const auto consumed = marker + ".done";
    std::error_code ec;
    // Claim the marker BEFORE writing anything. A seeding run that is
    // interrupted - by a crash, by a full disk, by the player pulling the
    // power - must not be able to run again on the next boot and hand somebody
    // a second set of characters they did not ask for.
    std::filesystem::remove(consumed, ec);
    ec.clear();
    std::filesystem::rename(marker, consumed, ec);
    if (ec) {
        ec.clear();
        std::filesystem::remove(marker, ec);
    }
    ec.clear();
    if (std::filesystem::exists(marker, ec)) {
        LOG_ERROR("[LOCAL_SESSION] the test character marker ", marker,
                  " could not be renamed or removed; refusing to seed rather than seed on every boot");
        localRealm_->stop();
        localRealm_.reset();
        refreshLocalCharacterList();
        if (uiManager) uiManager->getCharacterScreen().reset();
        setState(AppState::CHARACTER_SELECTION);
        localRealmStatus("The test character marker could not be removed. Nothing was created.", true);
        return;
    }
    std::vector<game::LocalTestCharacterSpec> specs;
    specs.reserve(game::kLocalTestCharacterCount);
    for (const auto& row : game::kLocalTestCharacters)
        specs.push_back({row.slot, row.race, row.classId, 0, game::kLocalTestCharacterLevel, row.name});
    // The realm this is called with already carries the content, the catalog,
    // the faction templates and the imported spells; seedTestCharacters keeps
    // all of it (retainConfiguration) while replacing the session state, which
    // is exactly what startSinglePlayer does.
    const size_t created = localRealm_->seedTestCharacters(saveDirectory, specs);
    const auto failure = localRealm_->error();
    localRealm_->stop();
    localRealm_.reset();
    refreshLocalCharacterList();
    if (uiManager) uiManager->getCharacterScreen().reset();
    setState(AppState::CHARACTER_SELECTION);
    LOG_WARNING("[LOCAL_SESSION] seeded ", created, " test characters");
    if (created) {
        localRealmStatus("Seeded " + std::to_string(created) + " level-" +
                         std::to_string(int(game::kLocalTestCharacterLevel)) + " test characters.", false);
        return;
    }
    localRealmStatus(failure.empty() ? "No test characters were created; the ten slots are already in use."
                                     : failure, true);
}

void Application::updateLocalRealm(float deltaTime) {
    if(logoutToLoginPending_)return;
    if (pendingLocalRealm_) {
        const char* entryStage="profile";
        try {
#ifdef WOWEE_PS4
        platform::ps4::SpellStorageScope spellStorage(sizeof(game::LocalSpellDefinition));
#endif
        const auto request = *pendingLocalRealm_;
#ifdef WOWEE_PS4
        // Capture at confirmation. Loading may poll the controller again before the save opens.
        constexpr unsigned rescueButtons = ORBIS_PAD_BUTTON_L2 | ORBIS_PAD_BUTTON_R2;
        const bool rescue = request.mode == 1 && !request.createOnly && !request.seedTestCharacters &&
            (platform::ps4::padState().buttons & rescueButtons) == rescueButtons;
#endif
        pendingLocalRealm_.reset();
        if (!assetManager || !assetManager->isInitialized() || !worldLoader_ || !entitySpawner_) {
            localRealmStatus(
                "Game data is missing. Copy your WotLK 3.3.5a MPQs to /data/wow_ps/gamefiles/wotlk/Data and restart.", true);
            return;
        }
#ifdef WOWEE_PS4
        // Present the saved map before the first synchronous DBC pass. The
        // world loader resolves the final painting again after spawn recovery.
        rendering::LoadingScreen entry;
        bool showing = false;
        if (!request.createOnly && !request.seedTestCharacters && request.mode != 3 &&
            window && window->getVkContext() && gameHandler) {
            for (const auto& slot : localSlotCharacters_) {
                if (slot.slot != request.characterSlot) continue;
                for (const auto& c : gameHandler->getCharacters()) {
                    if (c.guid != slot.guid) continue;
                    entry.setVkContext(window->getVkContext());
                    entry.setSDLWindow(window->getSDLWindow());
                    entry.setBackgroundFromAssets(assetManager.get(), c.mapId);
                    showing = entry.initialize();
                    break;
                }
                break;
            }
        }
        const auto advance = [&](const char* stage, float progress) {
            if (!showing) return;
            beatWatchdog();
            entry.setProgress(progress);
            entry.setStatus(stage);
            entry.render();
            window->swapBuffers();
        };
        advance("Preparing local character...", 0.01f);
#endif
        // A remembered external login may have selected Classic/TBC tables.
        // The standalone realm uses only WotLK 3.3.5a maps and avatar metadata.
        if (!expansionRegistry_ || !expansionRegistry_->getActive() ||
            expansionRegistry_->getActive()->id != "wotlk") {
            if (!expansionRegistry_ || !expansionRegistry_->setActive("wotlk")) {
                localRealmStatus("The WotLK profile is missing.", true);
                return;
            }
            setAssetExpansionOverride({});
            reloadExpansionData();
        }
        if (authHandler) authHandler->disconnect();
        // A failed import may leave a stopped realm holding a complete catalog.
        // Release it before allocating the retry, including its DBC references.
        localRealm_.reset();
        localRealm_ = std::make_unique<game::LocalRealm>();
        const std::string contentPath = localContentPath();
        if (!localRealm_->loadContent(contentPath) ||
            !localRealm_->setCharacterOptions(request.race, request.classId, request.gender) ||
            !localRealm_->setCharacterAppearance(request.skin, request.face, request.hairStyle,
                                                 request.hairColor, request.facialHair, request.useFemaleModel) ||
            !localRealm_->setCharacterSlot(request.characterSlot)) {
            const auto message=localRealm_->error().empty()
                ? std::string("The selected character or save slot is invalid. Select another character.")
                : localRealm_->error();
            LOG_ERROR("[LOCAL_GAMEPLAY] content/character rejected: ",message);
            localRealmStatus(message,true);
            return;
        }
        LOG_INFO("[LOCAL_GAMEPLAY] content=", contentPath, " NPC spawns=", localRealm_->content().spawns.size(),
                 " quests=", localRealm_->content().quests.size());
#ifdef WOWEE_PS4
        const auto available=platform::ps4::queryAvailableCpuMemory();
        LOG_WARNING("[LOCAL_SESSION] before spell import freeMiB=",available.bytes/(1024*1024),
                    " measured=",available.measured," cached=",bool(localSpellImport_));
#endif
        if (!localSpellImport_) {
        LOG_WARNING("[LOCAL_SESSION] importing starter spells (first session only)");
#ifdef WOWEE_PS4
        assetManager->clearCache();
#endif
        entryStage="client tables";
        auto spellDb=assetManager->loadDBC("Spell.dbc");
        const auto rangeDb=assetManager->loadDBC("SpellRange.dbc");
        const auto castDb=assetManager->loadDBC("SpellCastTimes.dbc");
        const auto durationDb=assetManager->loadDBC("SpellDuration.dbc");
        const auto iconDb=assetManager->loadDBC("SpellIcon.dbc");
        const auto runeCostDb=assetManager->loadDBC("SpellRuneCost.dbc");
        const auto radiusDb=assetManager->loadDBC("SpellRadius.dbc");
        const auto abilities=assetManager->loadDBC("SkillLineAbility.dbc");
        const auto skills=assetManager->loadDBC("SkillLine.dbc");
        const auto talents=assetManager->loadDBC("Talent.dbc");
        const auto tabs=assetManager->loadDBC("TalentTab.dbc");
        // 2.38: the creature caster's summons read SummonProperties.dbc.
        const auto summonPropertiesDb=assetManager->loadDBC("SummonProperties.dbc");
        entryStage="spell definitions";
#ifdef WOWEE_PS4
        advance(entryStage, 0.035f);
#endif
#ifdef WOWEE_PS4
        LOG_INFO("[LOCAL_ENTRY] spell rows=",spellDb?spellDb->getRecordCount():0,
                 " bytesPerSpell=",sizeof(game::LocalSpellDefinition));
#endif
        auto importedSpells=game::importClientStarterSpells(spellDb.get(),rangeDb.get(),castDb.get(),durationDb.get(),iconDb.get(),
            abilities.get(),skills.get(),talents.get(),runeCostDb.get(),radiusDb.get(),summonPropertiesDb.get());
        entryStage="talents and pet metadata";
#ifdef WOWEE_PS4
        advance(entryStage, 0.15f);
#endif
        game::detail::importClientTalents(importedSpells,talents.get(),tabs.get(),spellDb.get(),rangeDb.get(),castDb.get(),durationDb.get(),iconDb.get(),runeCostDb.get(),radiusDb.get(),summonPropertiesDb.get());
        importedSpells.wsgMetadata=game::importClientWsgSpellMetadata(spellDb.get(),durationDb.get(),iconDb.get());
        if(spellDb&&spellDb->isLoaded()&&spellDb->getFieldCount()==234) {
            std::string petSourceError;
            if(!game::localImportPetSpellSourceInfo(*spellDb,importedSpells.petSpellSourceCatalog,petSourceError)) {
                localRealmStatus(petSourceError,true);stopLocalRealm();return;
            }
            auto& metadata=importedSpells.petSpellAutocastMetadata;
            metadata.reserve(spellDb->getRecordCount());
            for(uint32_t row=0;row<spellDb->getRecordCount();++row) {
                const auto id=spellDb->getUInt32(row,0);
                if(const auto value=game::localPetSpellAutocastMetadata(*spellDb,row,id))metadata.emplace_back(id,*value);
            }
            std::sort(metadata.begin(),metadata.end());
        }
        entryStage="enchantments and glyphs";
        const auto enchantmentsDb=assetManager->loadDBC("SpellItemEnchantment.dbc");
        std::string arenaEnchantError;
        if(!game::importClientArenaAllowedEnchantments(spellDb.get(),enchantmentsDb.get(),
                importedSpells.arenaAllowedEnchantments,arenaEnchantError)) {
            localRealmStatus(arenaEnchantError,true);stopLocalRealm();return;
        }
        // Keep actual client names/icons beside the dedicated objective facts.
        // Refused rows do not become supported generic casts or fake auras.
        for(const auto& wsg:importedSpells.wsgMetadata) {
            if(!wsg.reviewed){LOG_WARNING("[LOCAL_WSG_SPELL] spell=",wsg.definition.id," refusal=",wsg.refusal);continue;}
            if(importedSpells.spells.size()>=game::kLocalMaxSpellDefinitions){LOG_WARNING("[LOCAL_WSG_SPELL] compact spell capacity exhausted");break;}
            const auto found=std::find_if(importedSpells.spells.begin(),importedSpells.spells.end(),[&](const auto& spell){return spell.id==wsg.definition.id;});
            if(found==importedSpells.spells.end())importedSpells.spells.push_back(wsg.definition);
            else *found=wsg.definition;
        }
        // Deserter, the aura Player::LeaveBattleground puts on a character leaving a match in progress.
        if(const auto deserter=game::importClientDeserterSpell(spellDb.get(),durationDb.get(),iconDb.get());deserter&&
           importedSpells.spells.size()<game::kLocalMaxSpellDefinitions&&
           std::none_of(importedSpells.spells.begin(),importedSpells.spells.end(),[](const auto& s){return s.id==game::kLocalDeserterSpell;}))
            importedSpells.spells.push_back(*deserter);
        std::sort(importedSpells.spells.begin(),importedSpells.spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        // 2.89: glyphs and Dual Talent Specialization, from the same client tables.
        {
            const auto glyphProperties=assetManager->loadDBC("GlyphProperties.dbc");
            const auto glyphSlots=assetManager->loadDBC("GlyphSlot.dbc");
            game::importClientGlyphs(importedSpells,glyphProperties.get(),glyphSlots.get(),spellDb.get(),rangeDb.get(),castDb.get(),durationDb.get(),iconDb.get(),runeCostDb.get(),radiusDb.get());
        }
        // Check the complete import, including the last glyph and objective rows.
        game::detail::dedupeLocalSpellIds(importedSpells);
        const auto fallbackLabels=game::detail::normalizeEntryLabels(importedSpells.spells);
        if (fallbackLabels) LOG_WARNING("[LOCAL_SPELLS] oversized text fields replaced=",fallbackLabels);
        for(const auto& row:importedSpells.audit)
            LOG_DEBUG("[CLASS_AUDIT] spell=",row.id," classMask=",row.classes," talent=",row.talent," result=",row.status);
        LOG_INFO("[CLASS_AUDIT] rows=",importedSpells.audit.size()," scope=starter/class-skill/talent ranks; decoder support is not full gameplay verification");
        importedSpells.audit.clear();importedSpells.audit.shrink_to_fit();
#ifdef WOWEE_PS4
        // Import owns its strings/effects. Release this 49,839-row source table
        // before terrain decoding competes for the console's CPU heap.
        spellDb.reset();
        assetManager->evictDBC("Spell.dbc");
        LOG_INFO("[LOCAL_SPELLS] released Spell.dbc import cache before terrain loading");
#endif
        if (importedSpells.spells.empty()) {
            localRealmStatus(importedSpells.diagnostic, true);stopLocalRealm();return;
        }
        localSpellImport_ = std::make_unique<game::LocalSpellImport>(std::move(importedSpells));
        } else LOG_WARNING("[LOCAL_SESSION] reusing compact starter spells; no Spell.dbc reload");
        const auto& importedSpells = *localSpellImport_;
        entryStage="realm metadata";
        if(!localRealm_->setPetSpellSourceCatalog(importedSpells.petSpellSourceCatalog)) {
            localRealmStatus(localRealm_->error(),true);stopLocalRealm();return;
        }
        // Compact owned lookup survives eviction of the full Spell.dbc and
        // includes pet-only spells without granting executable spell effects.
        if(!localRealm_->setPetSpellMetadataResolver([metadata=importedSpells.petSpellAutocastMetadata](uint32_t id)->std::optional<bool> {
            const auto it=std::lower_bound(metadata.begin(),metadata.end(),id,
                [](const auto& row,uint32_t key){return row.first<key;});
            return it!=metadata.end()&&it->first==id?std::optional<bool>(it->second):std::nullopt;
        })) {localRealmStatus(localRealm_->error(),true);stopLocalRealm();return;}
        // Map::GetHeight for the authority (local_ground_height.hpp): the loaded ADT terrain stands in for the grid
        // height, the loaded WMO and M2 floors for the static tree. Only this console's current, fully loaded map is
        // sampled; anything else answers nothing and the caller keeps its height.
        // the realm's runtime map data (local_map_area.hpp): Map::GetAreaId / GetZoneId and the grid height from the
        // client's own ADT / WMO files and Map / AreaTable / WMOAreaTable DBCs, read through this asset source (the MPQs
        // the console extracted on first launch, the desktop's Data directory). Built once; nothing found answers
        // "unknown" and the realm keeps its behaviour from before.
        ensureLocalMapArea();
        localRealm_->setAreaResolver([area=localMapArea_](uint32_t mapId,float x,float y,float z)->std::optional<game::LocalAreaZone> {
            return area->zoneAndArea(mapId,x,y,z);
        });
        localRealm_->setGroundSampler([this,area=localMapArea_](uint32_t mapId,float x,float y,float z,float maxSearch)->game::LocalGroundSample {
            game::LocalGroundSample sample;
            // off the loaded scene (another map, a tile not streamed in, the world still loading): the grid height
            // from the client's map data (GridTerrainData::getHeight); the static tree stays unknown there.
            // and the static floor from the same data (StaticMapTree::getHeight, local_map_collision.hpp).
            const auto gridOnly=[&]{sample.grid=area->gridHeight(mapId,x,y);sample.vmap=area->staticFloor(mapId,x,y,z,maxSearch);return sample;};
            if(!renderer||!gameHandler||mapId!=gameHandler->getCurrentMapId())return gridOnly();
            if(worldLoader_&&(worldLoader_->hasPendingEntry()||worldLoader_->isLoadingWorld()))return gridOnly();
            const auto at=coords::canonicalToRender(coords::serverToCanonical(glm::vec3(x,y,z)));
            if(auto* terrain=renderer->getTerrainManager())sample.grid=terrain->getHeightAt(at.x,at.y);
            if(!sample.grid)sample.grid=area->gridHeight(mapId,x,y); // 4.1863 a tile the scene has not streamed in
            std::optional<float> best;
            const auto consider=[&](std::optional<float> floor){
                // StaticMapTree::getHeight: the first hit of a downward ray from z, within maxSearchDist
                if(floor&&*floor<=z+0.5f&&*floor>=z-maxSearch&&(!best||*floor>*best))best=floor;
            };
            if(auto* wmo=renderer->getWMORenderer())consider(wmo->getFloorHeight(at.x,at.y,z+0.5f));
            if(auto* m2=renderer->getM2Renderer())consider(m2->getFloorHeight(at.x,at.y,z+0.5f));
            sample.vmap=best;
            return sample;
        });
        // P20 Map::GetLiquidData for the creatures (local_liquid.hpp): the liquid of the client's own ADTs (MH2O / MCLQ), any
        // map, whatever the scene has loaded - Creature::UpdateMovementFlags' swim state (SMSG_SPLINE_MOVE_START_SWIM).
        localRealm_->setLiquidSampler([area=localMapArea_](uint32_t mapId,float x,float y,float z,float collisionHeight) {
            return area->liquidData(mapId,x,y,z,collisionHeight);
        });
        // World entry recovery (local_entry_recovery.hpp): the floor under a saved position from the client's own map data
        // (grid height and static floor), independent of what the scene has loaded.
        localRealm_->setEntryFloorSampler([area=localMapArea_](uint32_t mapId,float x,float y,float z,float maxSearch) {
            game::LocalGroundSample sample;
            sample.grid=area->gridHeight(mapId,x,y);sample.vmap=area->staticFloor(mapId,x,y,z,maxSearch);
            return sample;
        });
        // Map::isInLineOfSight / VMapManager2::getObjectHitPos for the authority (local_line_of_sight.hpp): the
        // loaded WMO collision stands in for the static tree. Only this console's current, fully loaded map answers;
        // anything else answers nothing and the test stays "visible", as without a collision pack.
        // Deviation: M2 doodads are never tested. Spell::CheckCast asks with ModelIgnoreFlags::M2 and the default
        // config keeps it; the SmartAI / aggro tests (ModelIgnoreFlags::Nothing) would need the M2 collision mesh,
        // and the renderer holds only M2 bounding boxes for rays - which would block on every tree crown. Also not
        // tested: WMO instances outside the renderer's collision focus around the camera (treated as clear), and the
        // dynamic tree (doors, CONFIG_CHECK_GOBJECT_LOS).
        // first the static tree built from the client's own ADT / WMO / M2 data (local_map_collision.hpp): any map,
        // any distance from the camera, the M2 bounding meshes under ModelIgnoreFlags::Nothing; the loaded scene only
        // where that data does not know the spot.
        localRealm_->setLineOfSightSampler([this,area=localMapArea_](uint32_t mapId,float x1,float y1,float z1,float x2,float y2,float z2,bool ignoreM2)->std::optional<float> {
            if(const auto hit=area->staticHit(mapId,x1,y1,z1,x2,y2,z2,ignoreM2))return hit;
            if(!renderer||!gameHandler||mapId!=gameHandler->getCurrentMapId())return std::nullopt;
            if(worldLoader_&&(worldLoader_->hasPendingEntry()||worldLoader_->isLoadingWorld()))return std::nullopt;
            auto* wmo=renderer->getWMORenderer();if(!wmo)return std::nullopt;
            const glm::vec3 from=coords::canonicalToRender(coords::serverToCanonical(glm::vec3(x1,y1,z1)));
            const glm::vec3 to=coords::canonicalToRender(coords::serverToCanonical(glm::vec3(x2,y2,z2)));
            const float length=glm::length(glm::vec3(x2-x1,y2-y1,z2-z1));
            return game::localSceneFirstHit(length,[&](float d){return wmo->segmentBlocked(from,from+(to-from)*(d/length));});
        });
        // PathGenerator for creature movement: the navigation mesh built from the same client data
        // (local_navmesh.hpp). Tiles are queued by the first ask and built by pumpNavMesh in update(); until then, and where
        // the data knows nothing, creatures keep the straight step.
        localRealm_->setPathSampler([area=localMapArea_](uint32_t mapId,float x,float y,float z,float dx,float dy,float dz,
                const game::LocalNavPathOptions& options){
            auto withTerrain=options;withTerrain.sourceTerrain=area->navTerrainAt(mapId,x,y,z); // UpdateFilter
            return area->calculatePath(mapId,x,y,z,dx,dy,dz,withTerrain);
        });
        // the dynamic tree: each enabled game object's display model from the same client data.
        localRealm_->setObjectLineOfSightSampler([area=localMapArea_](uint32_t display,float x,float y,float z,float o,float scale,
                float x1,float y1,float z1,float x2,float y2,float z2)->std::optional<float> {
            return area->collision().objectHit(display,x,y,z,o,scale,x1,y1,z1,x2,y2,z2,false);
        });
        entryStage="realm spell installation";
#ifdef WOWEE_PS4
        advance(entryStage, 0.18f);
#endif
        if(!localRealm_->setStarterSpells(importedSpells.spells,importedSpells.diagnostic)||
           !localRealm_->setWsgSpellMetadata(importedSpells.wsgMetadata)||
           !localRealm_->setArenaAllowedEnchantments(importedSpells.arenaAllowedEnchantments)||
           !localRealm_->setGlyphContent(importedSpells.glyphContent)) {
            localRealmStatus(localRealm_->error(),true);return;
        }
        entryStage="world tables";
#ifdef WOWEE_PS4
        LOG_INFO("[LOCAL_ENTRY] installed spells=",importedSpells.spells.size(),
                 " directMiB=",platform::ps4::spellStorageBytes()/(1024*1024),
                 " freeFlexibleMiB=",platform::ps4::queryAvailableCpuMemory().bytes/(1024*1024));
#endif
        LOG_INFO("[LOCAL_SPELLS] ",importedSpells.diagnostic);
        // ItemLimitCategory.dbc: MaxCount (field 18) and Mode (field 19)
        // per category; Player::CanTakeMoreSimilarItems reads them.
        {
            std::vector<game::LocalItemLimitCategory> limits;
            if (const auto dbc = assetManager->loadDBC("ItemLimitCategory.dbc"); dbc && dbc->isLoaded() && dbc->getFieldCount() >= 20) {
                limits.reserve(dbc->getRecordCount());
                for (uint32_t row = 0; row < dbc->getRecordCount(); ++row)
                    limits.push_back({dbc->getUInt32(row, 0), uint16_t(std::min<uint32_t>(dbc->getUInt32(row, 18), 65535)), uint8_t(dbc->getUInt32(row, 19))});
            }
            if (!localRealm_->setItemLimitCategories(limits)) { localRealmStatus(localRealm_->error(), true); return; }
            LOG_INFO("[LOCAL_ITEMS] client item limit categories=", limits.size());
        }
        // TotemCategory.dbc: the name (field 1), TotemCategoryType (18)
        // and TotemCategoryMask (19); Spell::CheckItems' tool arm reads them.
        {
            std::vector<game::LocalTotemCategory> categories;
            if (const auto dbc = assetManager->loadDBC("TotemCategory.dbc"); dbc && dbc->isLoaded() && dbc->getFieldCount() >= 20) {
                categories.reserve(dbc->getRecordCount());
                for (uint32_t row = 0; row < dbc->getRecordCount(); ++row) {
                    auto name = dbc->getString(row, 1);
                    if (name.size() > 96) name.resize(96);
                    categories.push_back({dbc->getUInt32(row, 0), dbc->getUInt32(row, 18), dbc->getUInt32(row, 19), std::move(name)});
                }
            }
            if (!localRealm_->setTotemCategories(categories)) { localRealmStatus(localRealm_->error(), true); return; }
            LOG_INFO("[LOCAL_ITEMS] client totem categories=", categories.size());
        }
        entryStage="vendor costs";
        {
            game::LocalVendorCosts costs;
            uint32_t sourceRows=0, warnings=0;
            if (const auto dbc=assetManager->loadDBC("ItemExtendedCost.dbc");dbc && dbc->isLoaded()) {
                sourceRows=dbc->getRecordCount();
                costs=game::importClientVendorCosts(*dbc,[&](uint32_t id,const char* reason) {
                    if(++warnings<=12)LOG_WARNING("[LOCAL_ITEMS] ItemExtendedCost.dbc rejected id=",id," reason=",reason);
                });
            }
            if (!localRealm_->setItemExtendedCosts(costs.rows)) { localRealmStatus(localRealm_->error(),true);return; }
            LOG_INFO("[LOCAL_ITEMS] ItemExtendedCost.dbc rows=",sourceRows," accepted=",costs.rows.size(),
                     " skipped=",sourceRows-costs.rows.size()," unused counts=",costs.ignoredCounts);
        }
        entryStage="factions";
        for(const auto& spell:importedSpells.spells) {
            if(!spell.iconPath.empty())localRealmSpellIconPaths_[spell.iconId]=spell.iconPath;
            if(!spell.talentId)LOG_DEBUG("[LOCAL_SPELLS] id=",spell.id," classMask=",spell.allowableClasses," name=",spell.name,
                " castMs=",spell.castTimeMs," gcdMs=",spell.globalCooldownMs," internal=",spell.triggeredOnly," supported=",spell.unsupportedReason.empty(),
                " reason=",spell.unsupportedReason);
        }
        std::array<uint32_t, 12> raceFactions{};
        if (const auto dbc = assetManager->loadDBC("ChrRaces.dbc"); dbc && dbc->isLoaded() && dbc->getFieldCount() >= 3) {
            for (uint32_t row = 0; row < dbc->getRecordCount(); ++row) {
                const auto race = dbc->getUInt32(row, 0);
                // WotLK's race 9 is an NPC race. Its template must not gate player login.
                if (race && race!=9 && race<raceFactions.size()) raceFactions[race] = dbc->getUInt32(row, 2);
            }
        }
        std::vector<game::LocalFactionTemplate> factions;
        if (const auto dbc = assetManager->loadDBC("FactionTemplate.dbc"); dbc && dbc->isLoaded() && dbc->getFieldCount() >= 14) {
            factions.reserve(dbc->getRecordCount());
            for (uint32_t row = 0; row < dbc->getRecordCount(); ++row) {
                game::LocalFactionTemplate value;
                value.id = dbc->getUInt32(row, 0); value.faction = dbc->getUInt32(row, 1);
                value.flags = dbc->getUInt32(row, 2); value.factionGroup = dbc->getUInt32(row, 3);
                value.friendGroup = dbc->getUInt32(row, 4); value.enemyGroup = dbc->getUInt32(row, 5);
                for (uint32_t i = 0; i < 4; ++i) {
                    value.enemies[i] = dbc->getUInt32(row, 6 + i); value.friends[i] = dbc->getUInt32(row, 10 + i);
                }
                factions.push_back(value);
            }
        }
        game::localUniqueClientRows(factions,[](uint32_t id,const char* reason){
            LOG_WARNING("[LOCAL_WORLD] FactionTemplate.dbc skipped id=",id," reason=",reason);
        });
        if (!localRealm_->setFactionTemplates(factions, raceFactions)) {
            localRealmStatus(localRealm_->error(), true);
            return;
        }
        LOG_INFO("[LOCAL_WORLD] client faction templates=", factions.size());

        // Holiday.dbc owns the stage lengths for original calendar events.
        // Absolute 3.3.5a dates are historical, so the authority combines
        // these lengths with the recurring WotLK holiday rules and the host's
        // current local console calendar. Missing rows fail closed.
        std::vector<game::LocalHolidayDefinition> holidays;
        if(const auto dbc=assetManager->loadDBC("Holidays.dbc");dbc&&dbc->isLoaded()&&dbc->getFieldCount()>=11) {
            holidays.reserve(dbc->getRecordCount());
            for(uint32_t row=0;row<dbc->getRecordCount();++row) {
                game::LocalHolidayDefinition holiday;holiday.id=dbc->getUInt32(row,0);
                for(uint32_t i=0;i<game::kLocalMaxHolidayDurations;++i)holiday.durationHours[i]=dbc->getUInt32(row,1+i);
                if(dbc->getFieldCount()>=55) { // 4.921 the calendar's copy of the row
                    for(uint32_t i=0;i<holiday.dates.size();++i)holiday.dates[i]=dbc->getUInt32(row,11+i);
                    holiday.region=dbc->getUInt32(row,37);holiday.looping=dbc->getUInt32(row,38);
                    for(uint32_t i=0;i<game::kLocalMaxHolidayDurations;++i)holiday.calendarFlags[i]=dbc->getUInt32(row,39+i);
                    holiday.texture=dbc->getString(row,51).substr(0,64);
                    holiday.priority=dbc->getUInt32(row,52);holiday.filterType=dbc->getUInt32(row,53);
                }
                if(game::validLocalHolidayDefinition(holiday))holidays.push_back(holiday);
            }
        }
        game::localUniqueClientRows(holidays,[](uint32_t id,const char* reason){
            LOG_WARNING("[LOCAL_WORLD_EVENT] Holidays.dbc skipped id=",id," reason=",reason);
        });
        if(!localRealm_->setHolidayCalendar(std::move(holidays))) {
            localRealmStatus(localRealm_->error(),true);return;
        }
        LOG_INFO("[LOCAL_WORLD_EVENT] client Holidays.dbc calendar installed");
        entryStage="reputation";
        std::vector<game::LocalFactionReputationBase> factionReputationBases;
        if (const auto dbc = assetManager->loadDBC("Faction.dbc"); dbc && dbc->isLoaded())
            factionReputationBases = game::localFactionReputationBasesFromDbc(*dbc);
        game::localPrepareReputationRows(factionReputationBases,[](uint32_t id,const char* reason) {
            LOG_WARNING("[LOCAL_REPUTATION] Faction.dbc id=",id," reason=",reason);
        });
        if (!localRealm_->setFactionReputationBases(factionReputationBases)) {
            localRealmStatus(localRealm_->error(), true);
            return;
        }
        LOG_INFO("[LOCAL_REPUTATION] client faction base rows=", factionReputationBases.size());
        std::array<int32_t,10> questRepGains{}, questRepLosses{};
        bool questRepRows = false;
        if (const auto dbc = assetManager->loadDBC("QuestFactionReward.dbc");
            dbc && dbc->isLoaded() && dbc->getFieldCount() >= 11) {
            bool gains=false, losses=false;
            for (uint32_t row=0; row<dbc->getRecordCount(); ++row) {
                const int32_t id=static_cast<int32_t>(dbc->getUInt32(row,0));
                auto* target=id==1?&questRepGains:id==2?&questRepLosses:nullptr;
                if(!target)continue;
                for(uint32_t c=0;c<10;++c)(*target)[c]=static_cast<int32_t>(dbc->getUInt32(row,c+1));
                if(id==1)gains=true;else losses=true;
            }
            questRepRows=gains&&losses;
        }
        if (questRepRows) {
            localRealm_->setQuestFactionRewards(questRepGains, questRepLosses);
            LOG_INFO("[LOCAL_REPUTATION] QuestFactionReward.dbc rows installed");
        } else {
            LOG_WARNING("[LOCAL_REPUTATION] QuestFactionReward.dbc unavailable; only explicit reputation overrides can reward reputation");
        }
        entryStage="graveyards and portals";
        const auto graveyards = game::buildPinnedLocalGraveyards();
        if (!localRealm_->setGraveyards(graveyards)) {
            localRealmStatus(localRealm_->error(), true);
            return;
        }
        LOG_INFO("[LOCAL_GRAVEYARDS] source-linked zone/faction sites=", graveyards.size());
        std::vector<game::LocalAreaTriggerVolume> portalVolumes;
        if (const auto dbc = assetManager->loadDBC("AreaTrigger.dbc"); dbc && dbc->isLoaded() && dbc->getFieldCount() >= 10) {
            portalVolumes.reserve(dbc->getRecordCount());
            for (uint32_t row = 0; row < dbc->getRecordCount(); ++row) {
                game::LocalAreaTriggerVolume volume;
                volume.id = dbc->getUInt32(row, 0); volume.mapId = dbc->getUInt32(row, 1);
                volume.x = dbc->getFloat(row, 2); volume.y = dbc->getFloat(row, 3); volume.z = dbc->getFloat(row, 4);
                volume.radius = dbc->getFloat(row, 5); volume.boxLength = dbc->getFloat(row, 6);
                volume.boxWidth = dbc->getFloat(row, 7); volume.boxHeight = dbc->getFloat(row, 8); volume.boxYaw = dbc->getFloat(row, 9);
                portalVolumes.push_back(volume);
            }
        }
        const auto sourceVolumeCount = portalVolumes.size();
        size_t rejectedVolumes = 0;
        portalVolumes = game::importClientAreaTriggers(portalVolumes,
            [&](const game::LocalAreaTriggerVolume& v, const std::string& reason) {
                ++rejectedVolumes;
                if (rejectedVolumes <= 32)
                    LOG_WARNING("[LOCAL_WORLD] AreaTrigger skipped id=", v.id, " map=", v.mapId,
                        " reason=", reason, " pos=", v.x, ",", v.y, ",", v.z,
                        " radius=", v.radius, " box=", v.boxLength, ",", v.boxWidth, ",", v.boxHeight);
            });
        LOG_INFO("[LOCAL_WORLD] AreaTrigger import rows=", sourceVolumeCount,
                 " accepted=", portalVolumes.size(), " skipped=", rejectedVolumes);
        if (!localRealm_->setAreaTriggers(portalVolumes)) {
            localRealmStatus(localRealm_->error(), true);
            return;
        }
        LOG_INFO("[LOCAL_WORLD] client portal volumes=", portalVolumes.size());
        // This startup path has selected the WotLK profile above. Import each
        // start, outside the starter-spell cache; realm configuration is retained.
        {
            entryStage="game object bounds";
            std::vector<game::LocalGameObjectDisplayBounds> bounds;
            const std::string path="DBFilesClient\\GameObjectDisplayInfo.dbc";
            if(assetManager->fileExists(path)) {
                // Read Original bytes directly: loadDBC can substitute cached,
                // JSON sidecar or shared db data with different geometry.
                const auto bytes=assetManager->readFile(path);
                pipeline::DBCFile original;
                std::string boundsError;
                size_t swappedAxes=0;
                if(bytes.size()<4||bytes[0]!='W'||bytes[1]!='D'||bytes[2]!='B'||bytes[3]!='C'||
                   !original.load(bytes)||
                   !game::localImportGameObjectDisplayBounds12340(original,bounds,boundsError,&swappedAxes)) {
                    // This optional table affects flag interaction distance only.
                    // Use the same sphere fallback as for an absent table.
                    LOG_WARNING("[LOCAL_GO_BOUNDS] GameObjectDisplayInfo.dbc unavailable, WSG sphere fallback: ",boundsError);
                } else {
                    LOG_INFO("[LOCAL_GO_BOUNDS] accepted=",bounds.size()," reversed axes=",swappedAxes);
                }
            } else {
                LOG_WARNING("[LOCAL_GO_BOUNDS] Original GameObjectDisplayInfo.dbc absent; WSG uses source sphere fallback");
            }
            if(!localRealm_->setGameObjectDisplayBounds(std::move(bounds))) {
                localRealmStatus(localRealm_->error(),true);return;
            }
        }

        // The travel network: flight routes and the transports that run them.
        //
        // Read from the player's own TaxiNodes/TaxiPath/TaxiPathNode DBCs -
        // the same three MovementHandler parses for online play - rather than
        // from a table shipped with this client. A route the client does not
        // describe therefore does not exist, which is what keeps a flight from
        // being sold over geometry nobody has.
        //
        // Failing to load them is not fatal. Without taxi data there are no
        // flight masters and no ships; everything else in the realm is
        // unaffected, so the world still opens.
        entryStage="travel network";
        loadLocalTravelNetwork();

        const auto saveDir = localSaveDirectory();
        // Content, catalog, faction templates and the imported starter spells
        // are all installed by now, which is what a level-80 spellbook and a
        // level-80 health/mana pool are derived from. Nothing below this point
        // is needed to write a character.
        if (request.seedTestCharacters) { seedLocalTestCharacters(saveDir); return; }
        if (!localRealm_->setRealmName(request.realmName)) {
            localRealmStatus("Realm name must be 1-48 letters, numbers, spaces, apostrophes, - or _.", true);
            return;
        }
        // Bots are part of the world, so the choice made on the host screen is
        // applied before it starts rather than switched on inside it. A guest
        // never sets this: the host's bots reach it as ordinary players.
        {
            // The world-bot count is a client setting (Settings > Gameplay >
            // Playerbots); use the same default without a settings window.
            size_t botCount = 10;
            if (uiManager) {
                botCount = static_cast<size_t>(std::max(
                    0, uiManager->getGameScreen().getSettingsPanel().pendingWorldBotCount));
            }
            localRealm_->setPlayerbots(localPlayerbotsEnabled_, botCount);
        }

        entryStage="start realm";
#ifdef WOWEE_PS4
        advance(entryStage, 0.20f);
#endif
        bool started = request.mode == 1
            ? localRealm_->startSinglePlayer(saveDir, request.name)
            : request.mode == 2 ? localRealm_->startHost(saveDir, request.name, game::LocalRealm::DefaultPort, request.playerLimit)
            : localRealm_->browseHost(request.host, saveDir + "/client", request.realmPort, request.expectedRealmId);
        if (!started) {
            localRealmStatus(localRealm_->error(), true);
            return;
        }
        if (request.createOnly) {
            // The realm ran only to create and save the character. Back to
            // the list with the new hero selected; Enter World starts it again.
            localRealm_->stop();
            localRealm_.reset();
            refreshLocalCharacterList();
            if (uiManager) {
                uiManager->getCharacterScreen().reset();
                uiManager->getCharacterScreen().selectCharacterByName(request.name);
            }
            setState(AppState::CHARACTER_SELECTION);
            localRealmStatus("Character created: " + request.name, false);
            return;
        }
#ifdef WOWEE_PS4
        if (rescue) {
            if (!recoverLocalEntryPosition("manual recovery at character selection")) {
                LOG_WARNING("[ENTRY_RECOVERY] no usable alternative for selected character");
                stopLocalRealm();
                localRealmStatus("No safe destination available. Check your map files.", true);
                return;
            }
        } else
#endif
        localEntryNotice_ = localRealm_->takeEntryNotice();
        localRealmStatus(localEntryNotice_.empty() ? localRealm_->status() : localEntryNotice_, false);
        if (!localEntryNotice_.empty()) LOG_WARNING("[ENTRY_RECOVERY] ", localEntryNotice_);
        } catch (const std::bad_alloc&) {
            // Unwind the DBC references and temporary vectors first. Never
            // start a partial realm or rewrite the selected save on failure.
            pendingLocalRealm_.reset();
            localRealm_.reset();
            localSpellImport_.reset();
            if(assetManager)assetManager->clearCache();
            LOG_ERROR("[LOCAL_ENTRY] allocation failed during ",entryStage);
            localRealmStatus("Not enough memory to enter the world. Please try again.",true);
            return;
        }
    }
    if (!localRealm_) return;
    localRealm_->update(deltaTime);
    if (localMapArea_) localMapArea_->pumpNavMesh(1.0); // 4.1899 hand the next navigation tile to the worker
    if (localRealm_->state() == game::LocalRealmState::Error) {
        const auto failure = localRealm_->error();
        disconnectNotice_ = failure;
        LOG_WARNING("[LAN_RECOVERY] connection error; scheduling full session unload entered=",localRealmEntered_);
        logoutToLoginPending_=true;
        return;
    }
    if (localRealm_->state() == game::LocalRealmState::Browsing) {
        if (localRosterRevision_ != localRealm_->characterListRevision()) {
            localRosterRevision_ = localRealm_->characterListRevision();
            refreshLocalCharacterList();
            if (localRealm_->characterListReady() && !localCreatedName_.empty()) {
                setState(AppState::CHARACTER_SELECTION);
                if (uiManager) { uiManager->getCharacterScreen().reset(); uiManager->getCharacterScreen().selectCharacterByName(localCreatedName_); }
                localCreatedName_.clear();
            }
            localRealmStatus(localRealm_->status(), !localRealm_->error().empty());
            // the host's answer to a character change: the character screen leaves its service sheet on success.
            if (const auto response = localRealm_->takeCharacterChangeResponse();
                response && *response == game::kLocalCharResponseSuccess && uiManager) uiManager->getCharacterScreen().reset();
        }
        return;
    }
    const auto* player = localRealm_->localPlayer();
    if (!localRealm_->ready() || !player) return;
    if (gameHandler) gameHandler->setLocalWorldTimeHours(localRealm_->worldTimeHours());
    if (!localRealmEntered_) {
        // Build the actual world-entry packet *after* any relocation. A
        // pre-recovery snapshot points at the failed map with a new revision.
        bool ready = localMapAssetsReady(*assetManager, *player, localRealmWmoOnly_);
        if (!ready) {
            const bool avatar = !assetManager->readFile(game::getPlayerModelPath(localCharacter(*player))).empty();
            if (avatar && recoverLocalEntryPosition("map data missing at the saved position")) {
                player = localRealm_->localPlayer();
                ready = player && localMapAssetsReady(*assetManager, *player, localRealmWmoOnly_);
            }
            if (!ready) {
                disconnectNotice_ = avatar
                    ? "No playable map tile found. Check the WotLK Data folder and patch archives."
                    : "Character model missing. Check your WotLK 3.3.5a client archives.";
                LOG_ERROR("[LOCAL_ENTRY] ",disconnectNotice_);
                logoutToLoginPending_=true;
                return;
            }
        }
        const auto c = localCharacter(*player, &localRealm_->content());
        LOG_INFO("[LOCAL_ENTRY] spawn guid=",c.guid," map=",c.mapId," xyz=",c.x,",",c.y,",",c.z,
                 " revision=",player->positionRevision);
        localRealm_->setWorldLoading(true);
        localRealmEntered_ = true;
        localRealmPositionRevision_ = player->positionRevision;
        // The avatar upload or ADT finalizer can be one frame behind the
        // world callback even when no worker still owns a queued tile.
        localWorldEntryGate_.beginRelocation();
        localRealmInstanceId_ = player->instanceId;
        localRealmTarget_ = 0;
        gameHandler->beginLocalExploration(c, player->orientation);
        if(player->transportEntry) gameHandler->resumeLocalTransport(player->transportEntry,player->mapId,
            glm::vec3(player->transportOffsetX,player->transportOffsetY,player->transportOffsetZ));
        gameHandler->setLocalWorldTimeHours(localRealm_->worldTimeHours());
        return; // WorldLoader processes the queued entry between frames.
    }
    if (state != AppState::IN_GAME || !renderer || !gameHandler) return;
    // WorldLoader owns queued map entry between frames. Do not repeatedly
    // enqueue the same relocation or declare its not-yet-published scene bad.
    if (worldLoader_ && (worldLoader_->hasPendingEntry() || worldLoader_->isLoadingWorld())) {
        localRealm_->setWorldLoading(true);
        return;
    }
    // Spell::SelectImplicitCasterDestTargets of TARGET_DEST_CASTER_FISHING: a point 10-20 yd (the spell's range) before
    // the caster within 35 degrees, the liquid level there unless no water lies above the ground (SPELL_FAILED_NOT_FISHABLE)
    // or it is less than 0.75 deep (SPELL_FAILED_TOO_SHALLOW); the realm places the bobber.
    if (const uint32_t fishing = gameHandler->takeLocalFishingRequest()) {
        static std::minstd_rand fishingRng(0x5f15u);
        const float dist = 10.f + std::uniform_real_distribution<float>(0.f, 10.f)(fishingRng) + 0.388888f;
        const float angle = player->orientation + std::uniform_real_distribution<float>(-0.30543f, 0.30543f)(fishingRng);
        const float sx = player->x + std::cos(angle) * dist, sy = player->y + std::sin(angle) * dist;
        const auto at = coords::canonicalToRender(coords::serverToCanonical(glm::vec3(sx, sy, player->z)));
        const auto water = renderer->getWaterRenderer() ? renderer->getWaterRenderer()->getNearestWaterHeightAt(at.x, at.y, player->z + 5.f, 20.f) : std::nullopt;
        const auto ground = renderer->getTerrainManager() ? renderer->getTerrainManager()->getHeightAt(at.x, at.y) : std::nullopt;
        if (!water || (ground && *water <= *ground)) gameHandler->raiseUiError("Your cast didn't land in fishable water");
        else if (ground && *ground + 0.75f > *water) gameHandler->raiseUiError("Water too shallow");
        else if (!localRealm_->castFishing(fishing, sx, sy, *water)) gameHandler->raiseUiError(localRealm_->actionStatus());
    }
    // Authority relocations (respawn/recovery) must be applied before sending
    // another controller position, or a stale camera would overwrite them.
    if (player->positionRevision != localRealmPositionRevision_) {
        localWorldEntryGate_.beginRelocation();
        const auto canonical = coords::serverToCanonical(glm::vec3(player->x, player->y, player->z));
        auto position = coords::canonicalToRender(canonical);
        bool acherusArrival=false;
        if(player->classId==6 && player->portalCooldown>0 && renderer->getWMORenderer()) {
            for(const auto& pad:game::LocalAcherusPortals) if(pad.contains(player->mapId,player->x,player->y,player->z)) {
                if(const auto floor=renderer->getWMORenderer()->getFloorHeight(position.x,position.y,
                        position.z+3.f,nullptr,position.z,.5f);floor && std::abs(*floor-position.z)<7.f)
                    position.z=*floor+.05f;
                acherusArrival=true;
                break;
            }
        }
        if (player->mapId != gameHandler->getCurrentMapId()) {
            localRealm_->setWorldLoading(true);
            if (!localMapAssetsReady(*assetManager, *player, localRealmWmoOnly_)) {
                if(localRealm_->failBattlegroundEntry())return;
                disconnectNotice_ = "Could not load the destination map. Check game data and the log.";
                logoutToLogin();
                return;
            }
            localRealmInstanceId_ = player->instanceId;
            const auto c = localCharacter(*player, &localRealm_->content());
            localRealmRemoteGuids_.clear();
            localRealmNpcGuids_.clear();
            localRealmPetGuids_.clear();
            localRealmTarget_ = 0;
            gameHandler->beginLocalExploration(c, player->orientation, player->transportEntry != 0);
            if(player->transportEntry) gameHandler->resumeLocalTransport(player->transportEntry,player->mapId,
                glm::vec3(player->transportOffsetX,player->transportOffsetY,player->transportOffsetZ));
        gameHandler->setLocalWorldTimeHours(localRealm_->worldTimeHours());
            return;
        }
        if (localRealmInstanceId_ != player->instanceId) {
            localRealmInstanceId_ = player->instanceId;
            localRealmTarget_ = 0;
            gameHandler->setTargetGuidRaw(0);
        }
        if (renderer->getCameraController()) renderer->getCameraController()->teleportTo(position);
        renderer->getCharacterPosition() = position;
        if(acherusArrival && renderer->getSpellVisualSystem())
            renderer->getSpellVisualSystem()->playAcherusTransition(position);
        renderer->setCharacterYaw(coords::canonicalToCharacterYawDeg(
            coords::serverToCanonicalYaw(player->orientation)));
        localRealmPositionRevision_ = player->positionRevision;
        LOG_INFO("[LOCAL_GAMEPLAY] authoritative relocation revision=", localRealmPositionRevision_,
                 " map=", player->mapId, " position=", player->x, ",", player->y, ",", player->z);
    }
    // Validate AFTER applying authority relocation: its camera determines
    // which terrain must stream next. Old city tiles can all retire before
    // the graveyard tile finishes uploading; tiles=0 alone is not a failure.
    auto* terrain = renderer->getTerrainManager();
    const auto entryPosition = renderer->getCharacterPosition();
    const bool geometryLoaded = localRealmWmoOnly_
        ? renderer->getWMORenderer() && renderer->getWMORenderer()->getInstanceCount() > 0
        : terrain && terrain->isTileLoadedAt(entryPosition.x, entryPosition.y);
    const bool streamPending = terrain && (terrain->getPendingTileCount() > 0 || terrain->hasFinalizationWork());
    const bool wasWaiting = localWorldEntryGate_.waiting();
    const auto entryGate = localWorldEntryGate_.update(playerCharacterSpawned,
        geometryLoaded || characterIntroOwnsView(), streamPending);
    if (entryGate != core::LocalWorldEntryGate::Result::Ready) {
        localRealm_->setWorldLoading(true);
        if (entryGate == core::LocalWorldEntryGate::Result::Waiting) {
            if (!wasWaiting)
                LOG_INFO("[LOCAL_WORLD_WAIT] destination scene pending map=", player->mapId,
                    " revision=", player->positionRevision, " avatar=", playerCharacterSpawned,
                    " pendingTiles=", terrain ? terrain->getPendingTileCount() : 0);
            if (auto* camera = renderer->getCameraController()) camera->suspendGravityFor(1.f);
            return; // Keep pumping WorldLoader/TerrainManager on subsequent frames.
        }
        if(localRealm_->failBattlegroundEntry())return;
        if(playerCharacterSpawned && recoverLocalEntryPosition("destination scene did not load")) return; // next frame applies the relocation
        disconnectNotice_ = "Could not load the destination world. Check game data and the log.";
        LOG_ERROR("[LOCAL_REALM] World entry failed after bounded streaming wait: avatar=",
            playerCharacterSpawned, " terrain tiles=", terrain ? terrain->getLoadedTileCount() : 0,
            " pendingTiles=", terrain ? terrain->getPendingTileCount() : 0);
        logoutToLogin();
        return;
    }
    if (wasWaiting) LOG_INFO("[LOCAL_WORLD_WAIT] destination ready map=", player->mapId,
                            " revision=", player->positionRevision);
    localRealm_->setWorldLoading(false);
    if (!localEntryNotice_.empty()) { gameHandler->addSystemChatMessage(localEntryNotice_); localEntryNotice_.clear(); }
    localRealm_->confirmWorldEntry(gameHandler->getCurrentMapId(),localRealmInstanceId_,localRealmPositionRevision_);
    if(player->vehicleGuid && !player->vehicleControl) {
        // Passengers follow authority snapshots; walking prediction must not
        // move them away from their seat between 10 Hz network updates.
        const auto position=coords::canonicalToRender(coords::serverToCanonical(glm::vec3(player->x,player->y,player->z)));
        renderer->getCharacterPosition()=position;
        if(auto* camera=renderer->getCameraController()) {camera->teleportTo(position);camera->suspendGravityFor(.2f);}
    }
    const bool resultBlocked=game::localBgMovementBlocked(localRealm_->battlegroundView(),
        player->guid,player->mapId,player->instanceId);
    if(resultBlocked) {
        // Camera orbit remains available; the controlled character's position
        // and facing stay authoritative until the result-world exit.
        const auto position=coords::canonicalToRender(coords::serverToCanonical(glm::vec3(player->x,player->y,player->z)));
        renderer->getCharacterPosition()=position;
        renderer->setCharacterYaw(coords::canonicalToCharacterYawDeg(coords::serverToCanonicalYaw(player->orientation)));
        if(auto* camera=renderer->getCameraController()){camera->clearMovementInputs();camera->teleportTo(position);}
    }
    if (!characterIntroOwnsView() && !resultBlocked && (!player->dead || player->ghost) && (!player->vehicleGuid || player->vehicleControl)) {
        const auto server = coords::canonicalToServer(coords::renderToCanonical(renderer->getCharacterPosition()));
        // Collision, liquid and interior-group state come from the local
        // geometry owner, alongside the existing position report. The realm
        // applies fall damage and outdoor-only form rules. This retains the
        // existing LAN movement trust model; it is not remote VMAP validation.
        const auto* fallCamera = renderer->getCameraController();
        const auto renderPosition=renderer->getCharacterPosition();
        const bool indoors=renderer->getWMORenderer() && renderer->getWMORenderer()->isInsideInteriorWMO(
            renderPosition.x,renderPosition.y,renderPosition.z+1.f);
        // Map::GetLiquidStatus at the character: under a water/ocean surface higher than the head
        // (the collision height), or in magma (WotLK liquid type % 4 == 2 after the first).
        bool underwater=false,inLava=false;uint8_t liquidAura=0;
        // LiquidType.dbc's Type (0 water, 1 ocean, 2 magma, 3 slime) rather than the row id's remainder,
        // which misread CoA Black Magma (121) and Chamber Magma (141) as water.
        static const std::unordered_map<uint32_t,uint8_t> liquidTypes=[&]{
            std::unordered_map<uint32_t,uint8_t> out;
            if(const auto dbc=assetManager->loadDBC("LiquidType.dbc");dbc&&dbc->isLoaded()&&dbc->getFieldCount()>3)
                for(uint32_t row=0;row<dbc->getRecordCount();++row)out[dbc->getUInt32(row,0)]=uint8_t(dbc->getUInt32(row,3)&3);
            return out;
        }();
        if(const auto* water=renderer->getWaterRenderer())
            if(const auto sample=water->getNearestWaterSampleAt(renderPosition.x,renderPosition.y,renderPosition.z,15.f)) {
                const auto known=liquidTypes.find(sample->liquidType);
                const uint8_t basic=sample->liquidType==0?0:known!=liquidTypes.end()?known->second:uint8_t((sample->liquidType-1)%4);
                if(basic<2&&sample->height>renderPosition.z+gameHandler->getServerCollisionHeight())underwater=true;
                if(basic==2&&sample->height>=renderPosition.z)inLava=true;
                if(sample->height>=renderPosition.z)liquidAura=game::localLiquidAuraSlot(sample->liquidType);
                // MAP_LIQUID_TYPE_DARK_WATER: an ocean (Type 1) layer of a Deep chunk the character is in.
                if(!liquidAura&&basic==1&&!sample->fromWmo()&&water->isDeepLiquidAt(renderPosition.x,renderPosition.y,sample->liquidType))
                    liquidAura=game::kLocalLiquidDarkWaterSlot;
            }
        const uint8_t movement = static_cast<uint8_t>(
            (fallCamera && fallCamera->isFalling() ? game::kLocalMovementFalling : 0u) |
            (fallCamera && fallCamera->isSwimming() ? game::kLocalMovementInLiquid : 0u) |
            (indoors ? game::kLocalMovementIndoors : 0u) |
            (underwater ? game::kLocalMovementUnderwater : 0u) | (inLava ? game::kLocalMovementInLava : 0u) |
            (uint32_t(liquidAura) << game::kLocalMovementLiquidAuraShift));
        localRealm_->setLocalPosition(gameHandler->getCurrentMapId(), server.x, server.y, server.z,
            coords::canonicalToServerYaw(coords::characterYawDegToCanonical(renderer->getCharacterYaw())),
            movement);
        // P20 LAN267 the MovementInfo input flags, pitch and jumps the other clients see (UnitMovement).
        if(auto* mover=gameHandler->getMovementHandler())
            localRealm_->setLocalMovement(mover->getMovementInfo().flags,mover->getMovementInfo().pitch,mover->jumpCount());
        if(const auto* hull=gameHandler->getTransportManager()->getTransport(gameHandler->getPlayerTransportGuid());
           hull && hull->locallyScheduled && player->transportEntry==hull->entry) {
            const glm::vec3 modelOffset(hull->invTransform * glm::vec4(renderer->getCharacterPosition(),1));
            localRealm_->setLocalTransportOffset(hull->entry,-modelOffset.x,-modelOffset.y,modelOffset.z,
                hull->serverYaw-game::TransportManager::transportModelBowOffset(hull->displayId));
        }
    }
    if(const auto* seated=localRealm_->localPlayer())updateLocalChairSeat(*seated);
    if(const auto* viewer=localRealm_->localPlayer())updateBindSightView(*viewer);
    // Physical deck tests own boarding; the authority retains that attachment at seams.
    if (!gameHandler->hasPendingPlayerTransportWorldTransfer()) {
        const uint64_t aboard = gameHandler->getPlayerTransportGuid();
        const auto* current = localRealm_->localPlayer();
        const auto* hull = gameHandler->getTransportManager()->getTransport(aboard);
        if (current && !current->vehicleGuid && !current->transportEntry && !current->instanceId && hull && hull->locallyScheduled)
            localRealm_->boardTransport(hull->entry);
        else if (current && current->transportEntry && !aboard)
            localRealm_->leaveTransport();
    }
    std::shared_ptr<game::LocalRealmPlayer> snapshot;
    const auto presentationResult = updatePresentationWithRecovery(localPresentationOomFrames_, [&] {
    // Retain vector/string capacity between frames, while owning a snapshot
    // independent of commands that rebuild the realm's player list. The local
    // shared owner also survives a callback scheduling session destruction.
    if (!localRealmPresentationSnapshot_)
        localRealmPresentationSnapshot_ = std::make_shared<game::LocalRealmPlayer>();
    snapshot = localRealmPresentationSnapshot_;
    *snapshot = *localRealm_->localPlayer();
    const auto& self = *snapshot;
    if(audioCoordinator_) {
        bool zeppelin=false;
        for(const auto& route:localRealm_->travel().transportRoutes())if(route.entry==self.transportEntry)
            zeppelin=(route.displayId==3031 || route.displayId==7546);
        audioCoordinator_->setTransportMusic(self.transportEntry,zeppelin,assetManager.get());
    }
    const uint64_t previousAttackTarget = gameHandler->previousLocalAttackTarget(self.guid);
    const auto oldSelf = gameHandler->getEntityManager().getEntity(self.guid);
    const bool tookDamage = oldSelf && std::static_pointer_cast<game::Unit>(oldSelf)->getHealth() > self.health;
    const bool wasSelfGhost = gameHandler->isLocalGhostUnit(self.guid);
    if (gameHandler->syncLocalRealmPlayer(self, localRealm_->content())) {
        if (uiManager) uiManager->getGameScreen().refreshLocalEquipment(gameHandler->getInventory());
        if (appearanceComposer_) appearanceComposer_->loadEquippedWeapons();
        LOG_INFO("[LOCAL_GAMEPLAY] equipped visuals synchronized");
    }
    // Reapply while ghost so a delayed avatar/equipment spawn receives the
    // presentation even if the transition callback ran before its instance
    // existed (or another callback consumer replaced it). Restore on reclaim
    // only, leaving ordinary living stealth/fade opacity untouched.
    if (self.ghost || wasSelfGhost)
        if (auto* characters = renderer->getCharacterRenderer())
            characters->setInstanceOpacity(renderer->getCharacterInstanceId(), self.ghost ? .5f : 1.f);
    if (auto* animation = renderer->getAnimationController()) {
        animation->setDead(self.dead && !self.ghost);
        animation->setInCombat(localRealm_->combatActive(self));
        animation->setLowHealth(self.health > 0 && self.health * 4 < self.maxHealth);
    }
    auto& present = localRealmPresentScratch_;
    present.clear();
    const double animationNow=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    for(const auto& event:localRealm_->takeGameObjectAnimations())
        if(localRealmPendingGoAnimations_.size()<256)
            localRealmPendingGoAnimations_.push_back({event.mapId,event.instanceId,event.objectId,event.animationId,
                self.positionRevision,self.phaseMask,animationNow+double(event.remainingMs)/1000});
    for (const auto& peer : localRealm_->players()) {
        // another character's corpse stays at its death position while its owner travels
        // as a ghost (Corpse, CORPSE_FIELD_OWNER); the body uses the same reserved GUID namespace
        // as the local character's own corpse.
        if (peer.guid != self.guid && peer.dead && peer.ghost && peer.corpseValid &&
            peer.corpseMapId == gameHandler->getCurrentMapId() && peer.corpseInstanceId == self.instanceId) {
            const uint64_t corpseGuid = 0xF101000000000000ULL | (peer.guid & 0x0000FFFFFFFFFFFFULL);
            if (!present.count(corpseGuid)) {
                present.insert(corpseGuid);
                if (!gameHandler->getEntityManager().getEntity(corpseGuid) || !localRealmRemoteGuids_.count(corpseGuid)) {
                    game::LocalRealmPlayer body = peer;
                    body.guid = corpseGuid; body.ghost = false; body.corpseValid = false;
                    body.mapId = peer.corpseMapId; body.instanceId = peer.corpseInstanceId;
                    body.x = peer.corpseX; body.y = peer.corpseY; body.z = peer.corpseZ; body.orientation = peer.corpseOrientation;
                    body.health = 0; body.attackTarget = 0; body.castingSpellId = 0;
                    gameHandler->syncLocalRealmPlayer(body, localRealm_->content());
                }
            }
        }
        if (peer.guid == self.guid || peer.mapId != gameHandler->getCurrentMapId() || peer.instanceId != self.instanceId) continue;
        present.insert(peer.guid);
        const bool wasPeerGhost = gameHandler->isLocalGhostUnit(peer.guid);
        gameHandler->syncLocalRealmPlayer(peer, localRealm_->content());
        if (peer.ghost || wasPeerGhost)
            if (auto* characters = renderer->getCharacterRenderer())
                characters->setInstanceOpacity(gameHandler->resolveUnitRenderInstance(peer.guid),
                                               peer.ghost ? .5f : 1.f);
    }
    for (auto guid : localRealmRemoteGuids_)
        if (!present.count(guid)) gameHandler->removeLocalExplorationPlayer(guid);
    localRealmRemoteGuids_.swap(present);
    present.clear();
    auto& presentedMelee = localRealmMeleeScratch_;
    presentedMelee.clear();
    const auto presentImpact = [&](uint64_t attacker, uint64_t victim) {
        if (presentedMelee.count(attacker)) return;
        presentedMelee.insert(attacker);
        gameHandler->presentLocalMeleeImpact(attacker, victim);
    };
    for (const auto& npc : localRealm_->npcs()) {
        if (npc.mapId != gameHandler->getCurrentMapId() || npc.instanceId != self.instanceId) continue;
        const float dx = npc.x - self.x, dy = npc.y - self.y;
        if (dx * dx + dy * dy > 350.0f * 350.0f) continue;
        present.insert(npc.guid);
        const auto old = gameHandler->getEntityManager().getEntity(npc.guid);
        const uint32_t oldHealth = old ? std::static_pointer_cast<game::Unit>(old)->getHealth() : npc.health;
        gameHandler->syncLocalRealmNpc(npc);
        // Local exploration bypasses the network-mode resync sweep. Restore
        // missing visuals after a transient parse/upload failure here too.
        // the model shown: a control's transform, else the native one.
        const uint32_t shownDisplay = game::localNpcShownDisplay(npc); // P13 an item aura's transform too
        if (shownDisplay && entitySpawner_ && entitySpawner_->canRetryCreature(npc.guid, shownDisplay)) {
            const auto p = coords::serverToCanonical(glm::vec3(npc.x, npc.y, npc.z));
            entitySpawner_->queueCreatureSpawn(npc.guid, shownDisplay, p.x, p.y, p.z,
                coords::serverToCanonicalYaw(npc.orientation), 1.0f);
        }
        if (game::localMeleeDamageObserved(oldHealth, npc, self.guid,
                                           self.attackTarget, previousAttackTarget)) {
            presentImpact(self.guid, npc.guid);
        }
        if (tookDamage && npc.targetGuid == self.guid && !npc.dead) {
            presentImpact(npc.guid, self.guid);
        }
        if (oldHealth > npc.health) {
            for (const auto& peer : localRealm_->players()) {
                if (peer.guid != self.guid && peer.attackTarget == npc.guid) {
                    presentImpact(peer.guid, npc.guid);
                }
            }
        }
    }
    for (auto guid : localRealmNpcGuids_) {
        if (present.count(guid)) continue;
        gameHandler->removeLocalRealmNpc(guid);
        if (localRealmTarget_ == guid) localRealmTarget_ = 0;
    }
    localRealmNpcGuids_.swap(present);
    present.clear();
    // Owned creatures walk the same gate and the same spawn retry as a spawn,
    // but their own retained set: the sweep above would evict every one of them.
    uint64_t controlledPet = 0;
    uint32_t petEntry = 0, petSpell = 0;
    uint8_t petLevel = 1;
    bool petAutocast = false;
    uint8_t petCommand = uint8_t(game::kLocalPetDefaultCommand);
    uint8_t petReact = uint8_t(game::kLocalPetDefaultReact);
    for (const auto& pet : localRealm_->pets()) {
        if (pet.mapId != gameHandler->getCurrentMapId() || pet.instanceId != self.instanceId) continue;
        const float dx = pet.x - self.x, dy = pet.y - self.y;
        if (dx * dx + dy * dy > 350.0f * 350.0f) continue;
        present.insert(pet.guid);
        if (pet.ownerGuid == self.guid && pet.kind == game::LocalPetKind::Controlled) {
            controlledPet = pet.guid;
            petEntry = pet.entry;
            petLevel = pet.level;
            petSpell = game::localPetFireboltSpell(pet.entry, pet.level);
            const auto* petSpellDefinition = localRealm_->content().spell(petSpell);
            if (!petSpellDefinition || !petSpellDefinition->npcOnly ||
                !petSpellDefinition->unsupportedReason.empty()) {
                petSpell = 0;
                petEntry = 0;
            }
            petAutocast = pet.fireboltAutocast;
            petCommand = uint8_t(pet.command);
            petReact = uint8_t(pet.react);
        }
        gameHandler->syncLocalRealmPet(pet);
        if (pet.displayId && entitySpawner_ && entitySpawner_->canRetryCreature(pet.guid, pet.displayId)) {
            const auto p = coords::serverToCanonical(glm::vec3(pet.x, pet.y, pet.z));
            entitySpawner_->queueCreatureSpawn(pet.guid, pet.displayId, p.x, p.y, p.z,
                coords::serverToCanonicalYaw(pet.orientation), 1.0f);
        }
    }
    for (auto guid : localRealmPetGuids_) {
        if (present.count(guid)) continue;
        gameHandler->removeLocalRealmPet(guid);
        if (localRealmTarget_ == guid) localRealmTarget_ = 0;
    }
    localRealmPetGuids_.swap(present);
    // the totem bar: SMSG_TOTEM_CREATED's slot, spell and duration for
    // each of this character's totems. GetTotemInfo draws a slot from its
    // spell, start and duration, so the start is where the remaining time
    // puts it; a slot whose totem went is cleared. PLAYER_TOTEM_UPDATE fires
    // for a slot whose totem changed.
    {
        std::array<const game::LocalRealmPet*, game::GameHandler::NUM_TOTEM_SLOTS> totems{};
        for (const auto& pet : localRealm_->pets())
            if (pet.kind == game::LocalPetKind::Totem && pet.ownerGuid == self.guid)
                if (const auto* d = localRealm_->content().spell(pet.summonSpellId); d && d->totemSlot >= 1 && d->totemSlot <= totems.size())
                    totems[d->totemSlot - 1] = &pet;
        auto& slots = gameHandler->activeTotemSlotsRef();
        const auto now = std::chrono::steady_clock::now();
        for (int i = 0; i < game::GameHandler::NUM_TOTEM_SLOTS; ++i) {
            auto& slot = slots[i];
            const auto* totem = totems[size_t(i)];
            if (!totem) {
                if (slot.spellId) { slot = {}; gameHandler->fireAddonEvent("PLAYER_TOTEM_UPDATE", {std::to_string(i + 1)}); }
                continue;
            }
            const auto* d = localRealm_->content().spell(totem->summonSpellId);
            const uint32_t total = std::max(totem->remainingMs, d ? game::localSpellDuration(self, localRealm_->content(), *d) : 0u);
            const auto placed = now - std::chrono::milliseconds(total - totem->remainingMs);
            const auto drift = std::chrono::duration_cast<std::chrono::milliseconds>(placed - slot.placedAt).count();
            if (slot.spellId == totem->summonSpellId && slot.durationMs == total && drift > -1000 && drift < 1000) continue;
            slot.spellId = totem->summonSpellId;
            slot.durationMs = total;
            slot.placedAt = placed;
            gameHandler->fireAddonEvent("PLAYER_TOTEM_UPDATE", {std::to_string(i + 1)});
        }
    }
    // What the Lua token "pet" resolves to. The network path announces the same
    // transition from SMSG_PET_SPELLS: UNIT_PET alone tells the frames the pet
    // changed but not that their interface should be redrawn.
    //
    // P07 : the pet bar and its stance ring are the same ones the
    // connected-server path draws out of SMSG_PET_SPELLS, and until now the
    // local path left every one of their inputs at zero. The ten slots are
    // CharmInfo::InitPetActionBar's own layout - three commands as
    // COMMAND_ATTACK - i, four empty spell slots, three reactions the same way
    // - and the command and react bytes are the two SMSG_PET_SPELLS sends
    // after the duration (Player::PetSpellInitialize, Player.cpp:9760-9765).
    // Reconcile rank and autocast even when the GUID stays the same: both a
    // level-up and a host-approved toggle can change the existing pet's bar.
    const bool changedPet = gameHandler->petGuidRef() != controlledPet;
    bool changedPetBar = changedPet;
    auto& slots = gameHandler->petActionSlotsRef();
    // a hunter pet's spell buttons come from the authority's projection
    // of its action bar (family and talent abilities, autocast as toggled).
    const auto& hunterBar = gameHandler->localPetBarSpells();
    const bool hunterButtons = controlledPet && std::any_of(hunterBar.begin(), hunterBar.end(), [](uint32_t b) { return b != 0; });
    for (unsigned slot = 0; slot < game::pet::kActionBarSlots; ++slot) {
        uint32_t desired = controlledPet
            ? game::localPetActionBarSlot(slot, petEntry, petLevel, petAutocast) : 0u;
        if (hunterButtons && slot >= game::pet::kActionBarSpellStart && slot < game::pet::kActionBarSpellEnd) {
            const uint32_t button = hunterBar[slot - game::pet::kActionBarSpellStart];
            desired = button ? button : game::pet::defaultPetActionSlot(slot);
        }
        if (slots[slot] != desired) { slots[slot] = desired; changedPetBar = true; }
    }
    // a spell learned or forgotten off the bar changes the book alone: the list the block below builds is
    // compared with the one the interface holds.
    if (!changedPetBar) {
        std::vector<uint32_t> wanted;
        if (petSpell) wanted.push_back(petSpell);
        if (hunterButtons) for (const uint32_t button : hunterBar) if (const uint32_t id = game::pet::petActionId(button)) wanted.push_back(id);
        if (controlledPet) for (const uint32_t id : gameHandler->localPetBookSpells())
            if (std::find(wanted.begin(), wanted.end(), id) == wanted.end()) wanted.push_back(id);
        if (wanted != gameHandler->petSpellListRef()) changedPetBar = true;
    }
    if (changedPetBar) {
        gameHandler->petGuidRef() = controlledPet;
        gameHandler->petSpellListRef().clear();
        gameHandler->petAutocastSpellsRef().clear();
        if (petSpell) {
            gameHandler->petSpellListRef().push_back(petSpell);
            if (petAutocast) gameHandler->petAutocastSpellsRef().insert(petSpell);
        }
        if (hunterButtons) for (const uint32_t button : hunterBar) if (const uint32_t id = game::pet::petActionId(button)) {
            gameHandler->petSpellListRef().push_back(id);
            if (game::pet::petActionType(button) == game::pet::ActionType::Enabled) gameHandler->petAutocastSpellsRef().insert(id);
        }
        // the rest of the pet's spellbook (SMSG_PET_SPELLS lists every known spell after the bar): the
        // spellbook's pet tab pages through this list, so a spell the bar does not hold is still in the book.
        if (controlledPet) for (const uint32_t id : gameHandler->localPetBookSpells()) {
            auto& list = gameHandler->petSpellListRef();
            if (std::find(list.begin(), list.end(), id) == list.end()) list.push_back(id);
        }
        if (changedPet) gameHandler->fireAddonEvent("UNIT_PET", {"player"});
        gameHandler->fireAddonEvent("PET_UI_UPDATE", {});
        gameHandler->fireAddonEvent("PET_BAR_UPDATE", {});
        gameHandler->fireAddonEvent("PET_BAR_UPDATE_USABLE", {});
    }
    if (gameHandler->petCommandRef() != petCommand || gameHandler->petReactRef() != petReact) {
        gameHandler->petCommandRef() = petCommand;
        gameHandler->petReactRef() = petReact;
        // The same event pair SMSG_PET_MODE fires: the bar redraws the pressed
        // command and the chosen stance from these two bytes and nothing else.
        gameHandler->fireAddonEvent("PET_BAR_UPDATE", {});
        gameHandler->fireAddonEvent("UNIT_PET", {"player"});
    }
    gameHandler->setTargetGuidRaw(localRealmTarget_);

    syncLocalRealmTransports(self);
    if(auto* visuals=renderer->getSpellVisualSystem()) {
        std::vector<std::pair<uint64_t,glm::vec3>> pads;
        if(self.classId==6 && !self.instanceId) for(const auto& pad:game::LocalAcherusPortals) {
            const float dx=self.x-pad.x,dy=self.y-pad.y;
            if(pad.mapId!=self.mapId || dx*dx+dy*dy>80.f*80.f)continue;
            auto position=coords::canonicalToRender(coords::serverToCanonical(glm::vec3(pad.x,pad.y,pad.arrivalZ())));
            if(auto* wmo=renderer->getWMORenderer())
                if(const auto floor=wmo->getFloorHeight(position.x,position.y,position.z+3.f,nullptr,position.z,.5f);
                   floor && std::abs(*floor-position.z)<7.f) position.z=*floor+.03f;
            pads.emplace_back(pad.id,position);
        }
        visuals->setAcherusPortals(pads);
    }
    }, [&] {
        if (assetManager) assetManager->trimFileCache();
    });
    if (presentationResult != PresentationUpdateResult::Complete) {
        // This path allocates no diagnostic string at exhausted headroom.
        // Finish the ordinary frame, then perform the normal session teardown
        // if thirty consecutive presentations could not be rebuilt.
        std::fprintf(stderr, "[LOCAL_PRESENTATION_MEMORY] allocation failure frame=%u action=%s\n",
            localPresentationOomFrames_, presentationResult == PresentationUpdateResult::EndSession
                ? "session unload queued" : "retry presentation next frame");
        if (presentationResult == PresentationUpdateResult::EndSession)
            logoutToLoginPending_ = true;
        return;
    }
    const auto& self = *snapshot;
    // Gameplay owns automatic entrance activation, not a particular HUD. This
    // also runs with the original interface or with every panel hidden.
    if(!self.dead && !self.flight.active && !self.transportEntry && !characterIntroOwnsView()) {
        const auto portals=localRealm_->availablePortals();
        const uint32_t inside=portals.empty()?0:portals.front().id;
        if(inside!=localRealmPortalDwellId_) {localRealmPortalDwellId_=inside;localRealmPortalDwell_=0;}
        else localRealmPortalDwell_+=std::max(0.f,deltaTime);
        if(inside && self.portalCooldown<=0 && localRealmPortalDwell_>=0) {
            // A failed preflight is retried after one second, never every frame.
            if(!enterLocalRealmPortal(inside,false)) localRealmPortalDwell_=-1.f;
        }
    }
}

/// Put the local realm's zeppelins and ships on screen.
///
/// TransportManager already knows how to place, animate and render a moving
/// hull - it does exactly that in online play for every ship and zeppelin a
/// real server sends. It had simply never been fed by anything other than
/// SMSG_UPDATE_OBJECT, so the standalone realm's harbours stood empty.
///
/// The route arithmetic lives in LocalTravelNetwork, which derives it from the
/// player's own TaxiPath data. Here a hull is spawned once and then pushed
/// through updateServerTransport every frame - the same call the packet path
/// makes, so the animation, the deck collision and the passenger transform all
/// behave as they do online rather than through a second implementation that
/// would have to be kept in step with them.
/// Read the taxi network out of the player's client DBCs into the local realm.
///
/// The same three files MovementHandler parses for online play. Field indices
/// come from the active expansion's layout when there is one and fall back to
/// the WotLK positions otherwise, exactly as loadTaxiDbc does - a 1.12 client
/// lays TaxiNodes out differently, and reading it as WotLK would place every
/// flight master in the sea.
///
/// Not fatal on failure. Without taxi data there are simply no flights and no
/// ships; the rest of the realm is untouched.
void Application::loadLocalTravelNetwork() {
    if (!localRealm_ || !assetManager) return;

    const auto* layout = pipeline::getActiveDBCLayout();
    // The layout's answer when it has one, and the documented 3.3.5a column
    // otherwise - per field, not per table.
    //
    // This used to fall back only when the whole table was missing, and the
    // installed dbc_layouts.json carries a Map entry with exactly two fields in
    // it: ID and InternalName. So the table was found, every other name came
    // back as tryField's 0xFFFFFFFF sentinel, and importClientMaps refused the
    // whole file for being narrower than a column index of four billion. The
    // log said "client maps=0" and every dungeon and raid entrance in the game
    // quietly went back to depending on the world catalog alone.
    const auto field = [&](const char* table, const char* name, uint32_t fallback) {
        const auto* l = layout ? layout->getLayout(table) : nullptr;
        if (!l) return fallback;
        const uint32_t found = l->tryField(name);
        return found == 0xFFFFFFFFu ? fallback : found;
    };

    // Which maps the client itself calls a dungeon or a raid. The catalog only
    // knows the maps AzerothCore's instance_template dump happened to carry;
    // Map.dbc covers every map this client can load, which is what makes an
    // entrance usable on the client's own authority rather than by luck.
    if (const auto dbc = assetManager->loadDBC("Map.dbc"); dbc && dbc->isLoaded()) {
        auto maps = game::importClientMaps(dbc.get(),
            field("Map", "ID", game::kMapDbcFieldId),
            field("Map", "InstanceType", game::kMapDbcFieldInstanceType),
            field("Map", "MapName", game::kMapDbcFieldName),
            field("Map", "InternalName", game::kMapDbcFieldDirectory),
            field("Map", "ExpansionID", game::kMapDbcFieldExpansion),
            field("Map", "MaxPlayers", game::kMapDbcFieldMaxPlayers));
        const auto count = maps.size();
        if (count && !localRealm_->setClientMaps(std::move(maps)))
            LOG_WARNING("[LOCAL_WORLD] Map.dbc rejected: ", localRealm_->error());
        else LOG_INFO("[LOCAL_WORLD] client maps=", count);
    }
    // Explicit original-table admission for concrete battleground venues. The
    // server's pinned start-site data is not a synthetic or client DBC census.
    // Missing DBCs leave PvP unavailable without changing ordinary realm start.
    const auto bgTypes = assetManager->loadDBC("BattlemasterList.dbc");
    const auto bgDifficulty = assetManager->loadDBC("PvPDifficulty.dbc");
    if (bgTypes && bgDifficulty) {
        std::vector<game::LocalBgProfile> profiles;
        std::vector<game::LocalBgBattlemaster> bindings;
        std::string diagnostic;
        if (game::importLocalBattlegroundContent(*bgTypes, *bgDifficulty, localRealm_->clientMaps(), profiles, bindings, diagnostic)) {
            const auto count = profiles.size();
            if (!localRealm_->setBattlegroundContent(std::move(profiles), std::move(bindings)))
                LOG_WARNING("[LOCAL_BG] content rejected: ", localRealm_->error());
            else LOG_INFO("[LOCAL_BG] admitted concrete/Arena-pool profiles=", count, "; objectives/rewards/scoreboard/hardware acceptance still in development");
        } else LOG_WARNING("[LOCAL_BG] original table admission unavailable: ", diagnostic);
    } else LOG_INFO("[LOCAL_BG] original BattlemasterList/PvPDifficulty tables unavailable");
    const auto stablePricesDb=assetManager->loadDBC("StableSlotPrices.dbc");
    game::LocalStableSlotPrices stablePrices;std::string stablePricesDiagnostic;
    if(game::importClientStableSlotPrices(stablePricesDb.get(),stablePrices,stablePricesDiagnostic)) {
        if(!localRealm_->setStableSlotPrices(stablePrices))
            LOG_WARNING("[LOCAL_STABLE] supplied slot prices rejected: ",localRealm_->error());
        else LOG_INFO("[LOCAL_STABLE] four supplied slot prices admitted; purchase/actor service acceptance remains pending");
    } else LOG_INFO("[LOCAL_STABLE] slot purchases unavailable: ",stablePricesDiagnostic);
    const auto humanRatings=assetManager->loadDBC("gtCombatRatings.dbc");
    const auto humanScalars=assetManager->loadDBC("gtOCTClassCombatRatingScalar.dbc");
    if(humanRatings&&humanScalars) {
        std::vector<game::LocalHumanRatingRatio> rows;std::string diagnostic;
        if(game::importLocalHumanRatingRatios(*humanRatings,*humanScalars,rows,diagnostic)) {
            if(!localRealm_->setHumanRatingRatios(std::move(rows)))
                LOG_WARNING("[LOCAL_PVP] human rating ratios rejected: ",localRealm_->error());
            else LOG_INFO("[LOCAL_PVP] original human rating ratios admitted; unresolved item modifiers remain unavailable");
        } else LOG_WARNING("[LOCAL_PVP] original human rating ratios unavailable: ",diagnostic);
    } else LOG_INFO("[LOCAL_PVP] original human rating tables missing; nonzero unresolved resilience refuses combat");
    // SkillLine.dbc names the professions a trainer can teach. Without it the
    // documented built-in set stands in, so this is not fatal either.
    std::vector<game::LocalSkillLine> skills;
    if (const auto dbc = assetManager->loadDBC("SkillLine.dbc"); dbc && dbc->isLoaded()) {
        const uint32_t idF = field("SkillLine", "ID", 0), catF = field("SkillLine", "Category", 1);
        const uint32_t nameF = field("SkillLine", "Name", 3);
        for (uint32_t row = 0; row < dbc->getRecordCount(); ++row) {
            game::LocalSkillLine line;
            line.id = dbc->getUInt32(row, idF);
            if (!line.id) continue;
            line.category = dbc->getUInt32(row, catF);
            if (dbc->getFieldCount() > nameF) line.name = dbc->getString(row, nameF);
            skills.push_back(std::move(line));
        }
    }
    if (!skills.empty() && !localRealm_->setSkillLines(skills))
        LOG_WARNING("[LOCAL_WORLD] SkillLine.dbc rejected: ", localRealm_->error());
    LOG_INFO("[LOCAL_WORLD] client skill lines=", localRealm_->skillLines().size());

    std::vector<game::LocalTaxiNode> nodes;
    if (const auto dbc = assetManager->loadDBC("TaxiNodes.dbc"); dbc && dbc->isLoaded()) {
        const uint32_t idF = field("TaxiNodes", "ID", 0);
        const uint32_t mapF = field("TaxiNodes", "MapID", 1);
        const uint32_t xF = field("TaxiNodes", "X", 2);
        const uint32_t yF = field("TaxiNodes", "Y", 3);
        const uint32_t zF = field("TaxiNodes", "Z", 4);
        const uint32_t nameF = field("TaxiNodes", "Name", 5);
        const uint32_t mountAF = field("TaxiNodes", "MountDisplayIdAlliance", 22);
        const uint32_t mountHF = field("TaxiNodes", "MountDisplayIdHorde", 23);
        const uint32_t fields = dbc->getFieldCount();
        nodes.reserve(dbc->getRecordCount());
        for (uint32_t row = 0; row < dbc->getRecordCount(); ++row) {
            game::LocalTaxiNode node;
            node.id = dbc->getUInt32(row, idF);
            if (!node.id) continue;
            node.mapId = dbc->getUInt32(row, mapF);
            node.x = dbc->getFloat(row, xF);
            node.y = dbc->getFloat(row, yF);
            node.z = dbc->getFloat(row, zF);
            node.name = dbc->getString(row, nameF);
            // A node with no mount for either faction is a boat, zeppelin or
            // tram stop rather than a flight point. Reading past the record
            // would answer with a name locale, so check the width first.
            if (fields > mountHF) {
                node.mountAlliance = dbc->getUInt32(row, mountAF);
                node.mountHorde = dbc->getUInt32(row, mountHF);
            }
            nodes.push_back(std::move(node));
        }
    }

    std::vector<game::LocalTaxiPath> paths;
    if (const auto dbc = assetManager->loadDBC("TaxiPath.dbc"); dbc && dbc->isLoaded()) {
        const uint32_t idF = field("TaxiPath", "ID", 0);
        const uint32_t fromF = field("TaxiPath", "FromNode", 1);
        const uint32_t toF = field("TaxiPath", "ToNode", 2);
        const uint32_t costF = field("TaxiPath", "Cost", 3);
        paths.reserve(dbc->getRecordCount());
        for (uint32_t row = 0; row < dbc->getRecordCount(); ++row) {
            game::LocalTaxiPath path;
            path.id = dbc->getUInt32(row, idF);
            if (!path.id) continue;
            path.fromNode = dbc->getUInt32(row, fromF);
            path.toNode = dbc->getUInt32(row, toF);
            path.cost = dbc->getUInt32(row, costF);
            paths.push_back(path);
        }
    }

    std::vector<game::LocalTaxiWaypoint> waypoints;
    if (const auto dbc = assetManager->loadDBC("TaxiPathNode.dbc"); dbc && dbc->isLoaded()) {
        const uint32_t pathF = field("TaxiPathNode", "PathID", 1);
        const uint32_t indexF = field("TaxiPathNode", "NodeIndex", 2);
        const uint32_t mapF = field("TaxiPathNode", "MapID", 3);
        const uint32_t xF = field("TaxiPathNode", "X", 4);
        const uint32_t yF = field("TaxiPathNode", "Y", 5);
        const uint32_t zF = field("TaxiPathNode", "Z", 6);
        waypoints.reserve(dbc->getRecordCount());
        for (uint32_t row = 0; row < dbc->getRecordCount(); ++row) {
            game::LocalTaxiWaypoint point;
            point.pathId = dbc->getUInt32(row, pathF);
            if (!point.pathId) continue;
            point.index = dbc->getUInt32(row, indexF);
            point.mapId = dbc->getUInt32(row, mapF);
            point.x = dbc->getFloat(row, xF);
            point.y = dbc->getFloat(row, yF);
            point.z = dbc->getFloat(row, zF);
            point.flags = dbc->getUInt32(row, field("TaxiPathNode", "Flags", 7));
            point.delaySeconds = dbc->getUInt32(row, field("TaxiPathNode", "Delay", 8));
            point.arrivalEvent = dbc->getUInt32(row, field("TaxiPathNode", "ArrivalEventID", 9));
            point.departureEvent = dbc->getUInt32(row, field("TaxiPathNode", "DepartureEventID", 10));
            waypoints.push_back(point);
        }
    }

    if (nodes.empty() || paths.empty()) {
        LOG_WARNING("[LOCAL_WORLD] No taxi data in the client archives; "
                    "flight masters and transports are unavailable "
                    "(nodes=", nodes.size(), " paths=", paths.size(), ")");
        return;
    }

    const size_t nodeCount = nodes.size(), pathCount = paths.size(), pointCount = waypoints.size();
    if (!localRealm_->setTravelNetwork(std::move(nodes), std::move(paths),
                                       std::move(waypoints))) {
        LOG_WARNING("[LOCAL_WORLD] Taxi data rejected: ", localRealm_->status());
        return;
    }
    LOG_INFO("[LOCAL_WORLD] taxi network nodes=", nodeCount, " paths=", pathCount,
             " waypoints=", pointCount, " transports=",
             localRealm_->travel().transportRoutes().size());
    // What the player's own client says the transport routes are, beside what
    // the built-in table offered. The two disagreeing is the difference
    // between a zeppelin that docks at its tower and one that does not.
    localRealm_->travel().logClientTransportPaths();
}

namespace {
/// The hull model a transport entry uses, from the route the local realm
/// accepted for it.
///
/// The display id is what resolves to a WMO or an M2 in the user's own MPQs,
/// and it is the same number transport_path_repository already recognises as a
/// ship or a zeppelin - so a locally spawned hull reaches the renderer exactly
/// as a server-spawned one does. Zero when no accepted route claims the entry,
/// which is how a transport the client's data cannot support quietly does not
/// appear rather than spawning as an untextured box.
uint32_t transportDisplayForEntry(const game::LocalTravelNetwork& travel, uint32_t entry) {
    for (const auto& route : travel.transportRoutes()) {
        if (route.entry == entry) return route.displayId;
    }
    // P16 an instance script's motion transport (the Icecrown gunships).
    if (const auto* motion = travel.motionTemplate(entry)) return motion->displayId;
    return 0;
}
} // namespace

void Application::useLocalRealmObject(uint32_t objectId) {
    if(!localRealm_)return;
    const auto* object=localRealm_->content().gameObject(objectId);
    // 2.71: a quest-giver object opens the quest dialogue, as a creature does.
    if(object && object->kind==game::LocalGameObjectKind::QuestGiver) {
        const auto guid=game::localGameObjectGuid(objectId);
        localRealm_->interact(guid);
        if(localFrameXml_.open(guid))return;
        localRealmDialogueNpc_=guid;localRealmDialogueQuest_=0;localRealmDialogueFocus_=true;
        localRealmNpcPanelOpen_=localRealmInventoryOpen_=localRealmJournalOpen_=false;
        return;
    }
    if(!object || object->kind!=game::LocalGameObjectKind::Chair){localRealm_->useGameObject(objectId);return;}
    game::LocalChairSeat seat;
    if(!renderer || !gameHandler || !localRealm_->chairSeat(objectId,seat))return;
    // GameObject::Use(CHAIR): teleport onto the slot with the chair's facing,
    // then UNIT_STAND_STATE_SIT_*_CHAIR. The next position report carries it.
    const auto position=coords::canonicalToRender(coords::serverToCanonical(glm::vec3(seat.x,seat.y,seat.z)));
    if(auto* camera=renderer->getCameraController()){camera->teleportTo(position);camera->suspendGravityFor(.2f);}
    renderer->getCharacterPosition()=position;
    renderer->setCharacterYaw(coords::canonicalToCharacterYawDeg(coords::serverToCanonicalYaw(seat.orientation)));
    gameHandler->applyLocalStandState(seat.standState);
    localChairMap_=seat.mapId;localChairX_=seat.x;localChairY_=seat.y;localChairStandState_=seat.standState;localChairSeatActive_=true;
    LOG_INFO("[LOCAL_CHAIR] seated object=",seat.objectId," slot=",int(seat.slot)," state=",int(seat.standState));
}
void Application::updateLocalChairSeat(const game::LocalRealmPlayer& self) {
    if(!localChairSeatActive_ || !gameHandler)return;
    // Any movement, map change, death or vehicle entry stands the character up.
    if(self.mapId!=localChairMap_ || self.dead || self.vehicleGuid ||
       std::hypot(self.x-localChairX_,self.y-localChairY_)>0.3f || gameHandler->getStandState()!=localChairStandState_) {
        if(gameHandler->getStandState()==localChairStandState_)gameHandler->applyLocalStandState(0);
        localChairSeatActive_=false;
    }
}
void Application::syncLocalRealmTransports(const game::LocalRealmPlayer& self) {
    if (!localRealm_ || !gameHandler || !entitySpawner_) return;
    auto* transportManager = gameHandler->getTransportManager();
    if (!transportManager) return;

    auto& present = localRealmPresentScratch_;
    present.clear();
    // Door revisions are only comparable inside one loaded realm and world
    // scope. Keep the token stable while distance streaming despawns models,
    // but change it across a realm/map/instance boundary so a reused authored
    // GUID cannot inherit the previous world's buffered pose.
    uint64_t presentationContext = 1469598103934665603ULL;
    const auto mixPresentationContext = [&](uint64_t value) {
        presentationContext = (presentationContext ^ value) * 1099511628211ULL;
    };
    mixPresentationContext(uint64_t(reinterpret_cast<uintptr_t>(localRealm_.get())));
    mixPresentationContext(localRealm_->content().fingerprint);
    mixPresentationContext(self.mapId);
    mixPresentationContext(self.instanceId);
    entitySpawner_->setGameObjectPresentationContext(presentationContext);
    for(const auto& object:localRealm_->content().gameObjects) {
        if(!game::localGameObjectVisible(object,self) || std::hypot(object.x-self.x,object.y-self.y)>120.f || std::abs(object.z-self.z)>120.f)continue;
        if(game::localGameObjectStateful(object.kind)) {
            const auto* state=localRealm_->gameObjectState(object.id);
            if(!state)continue;
            if(object.kind==game::LocalGameObjectKind::Door) {
                // Doors remain visible in both authority states. The spawner
                // buffers this revision across asynchronous/distance spawns
                // and applies the authored OPEN/CLOSE M2 end pose when one is
                // available; WMO and sequence-less models use its documented
                // stable visible fallback.
                entitySpawner_->setLocalDoorPresentation(
                    game::localGameObjectGuid(object.id),state->status==1,state->revision,1);
            } else if(state->status!=0) {
                // Depleted or pool-dormant chests/resources leave the presentation set.
                continue;
            }
        }
        const auto guid=game::localGameObjectGuid(object.id);present.insert(guid);
        if(!entitySpawner_->isGameObjectSpawned(guid)) {
            const auto pos=coords::serverToCanonical(glm::vec3(object.x,object.y,object.z));
            entitySpawner_->queueGameObjectSpawn(guid,object.entry,object.displayId,pos.x,pos.y,pos.z,
                coords::serverToCanonicalYaw(object.orientation),object.scale);
        }
    }
    // 2.97: the objects of the player's instance - doors and buttons in the
    // state this instance holds (a door's collision follows it), the rest as
    // they stand.
    // in the open world, its script objects.
    for(const auto* object:localRealm_->content().instanceObjectsNear(self.mapId,self.x,self.y,120.f)) {
        if(std::abs(object->z-self.z)>120.f||object->worldObject!=!self.instanceId)continue;
        if(!object->displayId)continue; // 4.1819 a model-less script spell focus is never drawn
        // an object of one world event (the Pumpkin Shrine, the Ice Stones) stands while that event runs.
        if(object->eventId&&!localRealm_->questObjectPresent(*object))continue;
        // InSamePhase; 4.1793 with the phase the object's script set (the shared state's; 0 the spawn's).
        const auto phaseState=localRealm_->instanceObjectState(object->id);
        if(!game::localGameObjectPhaseVisible(*object,self,phaseState?phaseState->phaseMask:0u))continue;
        const auto guid=game::localGameObjectGuid(object->id);
        if(object->kind==game::LocalGameObjectKind::Door||object->kind==game::LocalGameObjectKind::Button) {
            const auto& state=phaseState;
            if(!state)continue;
            entitySpawner_->setLocalDoorPresentation(guid,state->open,state->revision,
                object->kind!=game::LocalGameObjectKind::Door?0:object->blocking?1:2);
        } else if(object->kind==game::LocalGameObjectKind::Chest||object->kind==game::LocalGameObjectKind::Resource) {
            // 3.09: a looted instance chest is gone until it returns (4.1442 a gathered node alike).
            const auto state=localRealm_->instanceObjectState(object->id);
            if(!state||state->activated)continue;
        }
        present.insert(guid);
        if(!entitySpawner_->isGameObjectSpawned(guid)) {
            const auto pos=coords::serverToCanonical(glm::vec3(object->x,object->y,object->z));
            // P16 a tilted spawn drawn by its whole rotation (UPDATEFLAG_ROTATION's quaternion), not its yaw alone.
            if(object->hasRotation())entitySpawner_->setGameObjectRotation(guid,object->rotation[0],object->rotation[1],object->rotation[2],object->rotation[3]);
            entitySpawner_->queueGameObjectSpawn(guid,object->entry,object->displayId,pos.x,pos.y,pos.z,
                coords::serverToCanonicalYaw(object->orientation),object->scale);
        }
    }
    // 2.71: the catalog quest chests near the player that this character has
    // not emptied (open world only).
    if(!self.instanceId)for(const auto* object:localRealm_->content().questObjectsNear(self.mapId,self.x,self.y,120.f)) {
        if(std::abs(object->z-self.z)>120.f || localRealm_->questObjectDepleted(object->id) || !localRealm_->questObjectPresent(*object))continue;
        const auto guid=game::localGameObjectGuid(object->id);present.insert(guid);
        if(!entitySpawner_->isGameObjectSpawned(guid)) {
            const auto pos=coords::serverToCanonical(glm::vec3(object->x,object->y,object->z));
            entitySpawner_->queueGameObjectSpawn(guid,object->entry,object->displayId,pos.x,pos.y,pos.z,
                coords::serverToCanonicalYaw(object->orientation),object->scale);
        }
    }
    // 2.41: the summoned game objects (SUMMON_GO, the object spells) of the
    // player's map and instance, drawn from their catalog template.
    // GERATEN: the cache key is the gameplay's transientObjectsRevision plus the viewer's map, instance, position
    // revision and phase (everything transientObjectsFor() filters by). Not every mutation of the per-battleground
    // view builders is known to bump the revision, so the cached list is also refreshed at least every 250 ms.
    {
        const double cacheNow=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        auto& k=localRealmTransientKey_;
        const uint64_t revision=localRealm_->transientObjectsRevision();
        if(k.realm!=localRealm_.get()||k.revision!=revision||k.mapId!=self.mapId||k.instanceId!=self.instanceId||
           k.positionRevision!=self.positionRevision||k.phaseMask!=self.phaseMask||cacheNow-k.builtAt>0.25) {
            localRealmTransientCache_=localRealm_->transientObjects();
            k={localRealm_.get(),revision,self.mapId,self.instanceId,uint32_t(self.positionRevision),self.phaseMask,cacheNow};
        }
    }
    for(const auto& object:localRealmTransientCache_) {
        if(object.mapId!=self.mapId || object.instanceId!=self.instanceId || std::hypot(object.x-self.x,object.y-self.y)>120.f || std::abs(object.z-self.z)>120.f)continue;
        game::LocalObjectTemplate t;
        if(!localRealm_->objectTemplate(object.entry,t) || !t.displayId)continue;
        present.insert(object.guid);
        if(!entitySpawner_->isGameObjectSpawned(object.guid)) {
            const auto pos=coords::serverToCanonical(glm::vec3(object.x,object.y,object.z));
            entitySpawner_->queueGameObjectSpawn(object.guid,object.entry,t.displayId,pos.x,pos.y,pos.z,
                coords::serverToCanonicalYaw(object.orientation),t.size);
            if(!localRealmTransportGuids_.count(object.guid))
                LOG_INFO("[LOCAL_OBJECT] queued guid=",object.guid," entry=",object.entry," display=",t.displayId," at=",object.x,",",object.y,",",object.z);
        } else if(object.goState<=2) {
            const auto previous=localRealmTransientGoStates_.find(object.guid);
            if(previous==localRealmTransientGoStates_.end()||previous->second!=object.goState) {
                if(gameHandler->gameObjectStateCallbackRef())
                    gameHandler->gameObjectStateCallbackRef()(object.guid,object.goState);
                localRealmTransientGoStates_[object.guid]=object.goState;
            }
        }
    }
    // Static and transient objects must all be present before cue dispatch.
    // A newly queued spawn keeps its cue until the renderer has created it.
    const double animationNow=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    for(auto it=localRealmPendingGoAnimations_.begin();it!=localRealmPendingGoAnimations_.end();) {
        const uint64_t guid=it->objectId>0xffffffffULL?it->objectId:game::localGameObjectGuid(uint32_t(it->objectId));
        const auto decision=game::localGoAnimationPresentation(
            {it->mapId,it->instanceId,it->positionRevision,it->phaseMask},game::localGoAnimationContext(self),
            it->expiresAt,animationNow,present.count(guid)!=0,entitySpawner_->isGameObjectSpawned(guid),
            bool(gameHandler->gameObjectCustomAnimCallbackRef()));
        if(decision==game::LocalGoAnimationPresentation::Wait){++it;continue;}
        if(decision==game::LocalGoAnimationPresentation::Play)
            gameHandler->gameObjectCustomAnimCallbackRef()(guid,it->animationId);
        it=localRealmPendingGoAnimations_.erase(it);
    }
    if(!self.instanceId && assetManager){
        const uint32_t mailboxDisplay = entitySpawner_->localMailboxDisplayId();
        if(mailboxDisplay)for(const auto& m:game::localMailboxSites(localRealm_->content(),self)){
            if(m.mapId!=self.mapId || std::hypot(m.x-self.x,m.y-self.y)>120.f)continue;
            present.insert(m.guid);
            if(!entitySpawner_->isGameObjectSpawned(m.guid)){
                const auto pos=coords::serverToCanonical(glm::vec3(m.x,m.y,m.z));
                entitySpawner_->queueGameObjectSpawn(m.guid,142075,mailboxDisplay,pos.x,pos.y,pos.z,coords::serverToCanonicalYaw(m.orientation),1.f);
                // queueGameObjectSpawn coalesces pending requests; report each site once.
                if(!localRealmTransportGuids_.count(m.guid))
                    LOG_INFO("[LOCAL_MAILBOX] queued guid=",m.guid," map=",m.mapId," position=",m.x,",",m.y,",",m.z," display=",mailboxDisplay);
            }
        }
        // the barber chairs within sight.
        for(const auto& b:game::kLocalBarberChairs){
            if(b.mapId!=self.mapId || std::hypot(b.x-self.x,b.y-self.y)>120.f)continue;
            const auto guid=game::localBarberChairGuid(b);present.insert(guid);
            if(!entitySpawner_->isGameObjectSpawned(guid)){
                const auto pos=coords::serverToCanonical(glm::vec3(b.x,b.y,b.z));
                entitySpawner_->queueGameObjectSpawn(guid,b.entry,b.displayId,pos.x,pos.y,pos.z,coords::serverToCanonicalYaw(b.orientation),1.f);
            }
        }
        // the guild vaults (GAMEOBJECT_TYPE_GUILD_BANK spawns) within sight.
        for(const auto& v:game::kLocalGuildVaults){
            if(v.mapId!=self.mapId || std::hypot(v.x-self.x,v.y-self.y)>120.f)continue;
            const auto guid=game::localGuildVaultGuid(v);present.insert(guid);
            if(!entitySpawner_->isGameObjectSpawned(guid)){
                const auto pos=coords::serverToCanonical(glm::vec3(v.x,v.y,v.z));
                entitySpawner_->queueGameObjectSpawn(guid,v.entry,v.displayId,pos.x,pos.y,pos.z,coords::serverToCanonicalYaw(v.orientation),1.f);
            }
        }
    }
    // A world transport belongs to the open world, so a player inside an
    // instance sees none of them - only the hulls that instance's script made
    // (P16, the Icecrown gunships); the rest are retired below rather than left
    // floating in a dungeon that has no harbour.
    {
        for (const auto& hull : localRealm_->transports()) {
            if (hull.instanceId != self.instanceId) continue;
            if (hull.mapId != gameHandler->getCurrentMapId()) continue;
            if (self.transportEntry!=hull.entry && std::hypot(hull.x-self.x,hull.y-self.y)>1800.f) continue;

            const uint32_t displayId =
                transportDisplayForEntry(localRealm_->travel(), hull.entry);
            if (!displayId) continue;

            // MO_TRANSPORT's high guid, as the original client uses it, with
            // the gameobject entry below. Stable across frames and restarts,
            // so a hull keeps its identity when a player walks away and back.
            const uint64_t guid = 0xf1c0000000000000ULL | uint64_t(hull.entry);
            present.insert(guid);

            const auto canonical =
                coords::serverToCanonical(glm::vec3(hull.x, hull.y, hull.z));
            // The hull's facing, derived exactly as TransportAnimator derives
            // it for a server-driven transport on a TaxiPathNode route.
            //
            // This used to be serverToCanonicalYaw(hull.orientation), which is
            // the conversion for a *character's* facing and is wrong for a
            // transport by a constant 270 degrees: the animator's route yaw is
            // atan2 of the canonical tangent plus the hull's bow offset, and
            // every transport model in the data is authored bow-at--X so that
            // offset is PI. serverToCanonicalYaw instead subtracts PI/2. The
            // two differ by 3*PI/2, which is precisely a zeppelin flying
            // sideways and backwards along its route.
            //
            // updateServerTransport treats this client as the server here, and
            // the animator's own comment records that server yaw wins while the
            // server is also driving position - so the corrected route yaw has
            // to be computed here rather than left for the animator to fix.
            //
            // serverToCanonical swaps X and Y, so atan2(canonicalTangent.x,
            // canonicalTangent.y) is atan2(serverDy, serverDx) - which is what
            // LocalTravelNetwork::samplePath already returns as orientation.
            const float yaw = coords::normalizeAngleRad(
                hull.orientation + game::TransportManager::transportModelBowOffset(displayId));

            if (!entitySpawner_->isGameObjectSpawned(guid)) {
                // The render instance first: registration needs to know
                // whether the model resolved to a WMO or an M2, and only the
                // spawn can answer that.
                entitySpawner_->queueGameObjectSpawn(guid, hull.entry, displayId,
                                                     canonical.x, canonical.y,
                                                     canonical.z, yaw, 1.0f);
            }
            if (!transportManager->getTransport(guid) &&
                !entitySpawner_->hasTransportRegistrationPending(guid)) {
                entitySpawner_->queueTransportRegistration(guid, hull.entry, displayId,
                                                           canonical.x, canonical.y,
                                                           canonical.z, yaw);
            }

            // Where the hull is now. Before registration completes this is
            // held as a pending move and replayed - which is what the network
            // path does with a position that arrives ahead of its spawn.
            if (transportManager->getTransport(guid)) {
                transportManager->updateLocalTransportPose(
                    guid, glm::vec3(canonical.x, canonical.y, canonical.z), yaw, hull.docked);
                glm::vec3 restored;
                if(gameHandler->completePlayerTransportWorldTransfer(guid, restored) && renderer) {
                    const auto renderPosition=coords::canonicalToRender(restored);
                    renderer->getCharacterPosition()=renderPosition;
                    if(auto* camera=renderer->getCameraController()) {
                        camera->teleportTo(renderPosition);camera->suspendGravityFor(2.f);
                    }
                }
            } else {
                entitySpawner_->setTransportPendingMove(guid, canonical.x, canonical.y,
                                                        canonical.z, yaw);
            }
        }
    }

    for (auto guid : localRealmTransportGuids_) {
        if (present.count(guid)) continue;
        // Leaving the map, or entering an instance, retires the hull. Its
        // route is untouched: the schedule is a function of world time, so the
        // same transport reappears where it should when the player returns.
        entitySpawner_->despawnGameObject(guid);
    }
    std::erase_if(localRealmTransientGoStates_,[&](const auto& state){return !present.count(state.first);});
    localRealmTransportGuids_.swap(present);
    gameHandler->syncLocalTransportPassengers();
}


// the possessed Eye of Kilrogg: W/S move it along its facing at its run
// speed, A/D turn it (pi rad/s), its height the terrain's plus a hover; the realm
// takes at most ten positions a second (LocalAction::PossessMove).
// a ground unit (the Risen Ally) walks at its own run speed on the terrain and,
// left alone, takes up the realm's position again (its AI chases what it fights).
void Application::steerPossessedEye(const game::LocalRealmPet& eye, bool groundUnit) {
    steerPossessedUnit(eye.guid, eye.x, eye.y, eye.z, eye.orientation, groundUnit, game::kLocalRaiseAllyGhoulSpeed);
}
void Application::steerPossessedUnit(uint64_t guid, float unitX, float unitY, float unitZ, float unitO, bool groundUnit, float groundSpeed) {
    struct { uint64_t guid; float x, y, z, orientation; } eye{guid, unitX, unitY, unitZ, unitO};
    using clock = std::chrono::steady_clock;
    const auto now = clock::now();
    float dt = possessSteerAt_.time_since_epoch().count() ? std::chrono::duration<float>(now - possessSteerAt_).count() : 0.f;
    possessSteerAt_ = now;
    dt = std::clamp(dt, 0.f, 0.1f);
    if (possessEyeGuid_ != eye.guid) {
        possessEyeGuid_ = eye.guid; possessEyeX_ = eye.x; possessEyeY_ = eye.y; possessEyeZ_ = eye.z; possessEyeO_ = eye.orientation;
    }
    auto& input = Input::getInstance();
    const float forward = (input.isKeyPressed(SDL_SCANCODE_W) || input.isKeyPressed(SDL_SCANCODE_UP) ? 1.f : 0.f) -
                          (input.isKeyPressed(SDL_SCANCODE_S) || input.isKeyPressed(SDL_SCANCODE_DOWN) ? 1.f : 0.f);
    const float turn = (input.isKeyPressed(SDL_SCANCODE_A) || input.isKeyPressed(SDL_SCANCODE_LEFT) ? 1.f : 0.f) -
                       (input.isKeyPressed(SDL_SCANCODE_D) || input.isKeyPressed(SDL_SCANCODE_RIGHT) ? 1.f : 0.f);
    if (!forward && !turn) {
        if (groundUnit) { possessEyeX_ = eye.x; possessEyeY_ = eye.y; possessEyeZ_ = eye.z; possessEyeO_ = eye.orientation; }
        return;
    }
    possessEyeO_ = std::remainder(possessEyeO_ + turn * 3.141593f * dt, 6.283185f);
    // Glyph of Kilrogg (58081): the eye moves 50% faster.
    float glyphRate = 1.f;
    gameHandler->ensureGlyphPropertiesLoaded();
    for (const uint16_t glyph : gameHandler->getGlyphs())
        if (glyph && gameHandler->getGlyphSpellId(glyph) == 58081u) glyphRate = 1.5f;
    if (groundUnit) glyphRate = 1.f;
    const float speed = groundUnit ? groundSpeed : game::kLocalEyeOfKilroggSpeed;
    const float step = forward * speed * glyphRate * dt * (forward < 0 ? 0.5f : 1.f);
    possessEyeX_ += std::cos(possessEyeO_) * step; possessEyeY_ += std::sin(possessEyeO_) * step;
    if (auto* tm = renderer ? renderer->getTerrainManager() : nullptr) {
        const auto at = coords::canonicalToRender(coords::serverToCanonical(glm::vec3(possessEyeX_, possessEyeY_, possessEyeZ_)));
        if (const auto ground = tm->getHeightAt(at.x, at.y))
            possessEyeZ_ = coords::canonicalToServer(coords::renderToCanonical(glm::vec3(at.x, at.y, *ground))).z + (groundUnit ? 0.f : 1.5f);
    }
    if (now - possessSentAt_ >= std::chrono::milliseconds(100)) {
        possessSentAt_ = now;
        localRealm_->movePossessed(possessEyeX_, possessEyeY_, possessEyeZ_, possessEyeO_);
    }
}

// SPELL_AURA_BIND_SIGHT (Mind Vision): while the character channels it the
// client's view is the channel target's - a camera behind the creature, looking
// where it faces - and input to the character is held; the channel's end (or
// interruption) returns the ordinary follow camera.
void Application::updateBindSightView(const game::LocalRealmPlayer& self) {
    auto* controller = renderer ? renderer->getCameraController() : nullptr;
    auto* camera = renderer ? renderer->getCamera() : nullptr;
    const game::LocalRealmNpc* target = nullptr;
    float viewX = 0, viewY = 0, viewZ = 0, viewO = 0;
    bool viewing = false;
    if (controller && camera && !characterIntroOwnsView() && self.castingSpellId && self.castChanneling &&
        self.castStatus == game::LocalCastStatus::Casting) {
        const auto* spell = localRealm_->content().spell(self.castingSpellId);
        if (spell && spell->channelProfile == 17)
            for (const auto& npc : localRealm_->npcs())
                if (npc.guid == self.castTarget && !npc.dead && npc.mapId == self.mapId) { target = &npc; break; }
        // Eyes of the Beast: the controlled pet's view.
        if (spell && (spell->channelProfile == 18 || spell->channelProfile == 20)) // 4.372 Mind Control: the possessed unit's view
            for (const auto& pet : localRealm_->pets())
                if (pet.ownerGuid == self.guid && pet.kind == game::LocalPetKind::Controlled && !pet.dead && pet.mapId == self.mapId) {
                    viewX = pet.x; viewY = pet.y; viewZ = pet.z; viewO = pet.orientation; viewing = true; break;
                }
        // P4 Mind Control at a character: the possessed character's view, steered as the Risen Ally at its own run speed
        // (Unit::SetCharmedBy: the charmer's client controls it - LocalAction::PossessMove).
        if (spell && spell->channelProfile == 20)
            for (const auto& other : localRealm_->players())
                if (other.guid == self.castTarget && other.guid != self.guid && !other.dead && other.mapId == self.mapId) {
                    viewX = other.x; viewY = other.y; viewZ = other.z; viewO = other.orientation; viewing = true;
                    steerPossessedUnit(other.guid, other.x, other.y, other.z, other.orientation, true,
                                       game::localPlayerMoveSpeeds(other, localRealm_->content(), false).speeds[1]);
                    break;
                }
        // Eye of Kilrogg: the possessed eye's view; the movement keys steer it
        // (the character's own input is held by the scripted view).
        if (spell && spell->channelProfile == 21)
            for (const auto& pet : localRealm_->pets())
                if (pet.guid == self.castTarget && !pet.dead && pet.mapId == self.mapId) {
                    viewX = pet.x; viewY = pet.y; viewZ = pet.z; viewO = pet.orientation; viewing = true;
                    steerPossessedEye(pet);
                    break;
                }
        // Far Sight / Eagle Eye: the ground point the channel's sight sits at.
        if (spell && spell->channelProfile == 19 && self.castHasDest) {
            viewX = self.castDestX; viewY = self.castDestY; viewZ = self.castDestZ; viewO = self.orientation; viewing = true;
        }
    }
    // Raise Ally: the dead (unreleased) character sees through the Risen Ally it possesses and steers it.
    if (!viewing && controller && camera && !characterIntroOwnsView() && self.dead && !self.ghost)
        for (const auto& pet : localRealm_->pets())
            if (pet.ownerGuid == self.guid && pet.summonSpellId == game::kLocalRaiseAllySpell && !pet.dead && pet.mapId == self.mapId) {
                viewX = pet.x; viewY = pet.y; viewZ = pet.z; viewO = pet.orientation; viewing = true;
                steerPossessedEye(pet, true);
                break;
            }
    if (target) { viewX = target->x; viewY = target->y; viewZ = target->z; viewO = target->orientation; viewing = true; }
    if (!viewing) {
        if (bindSightView_ && controller) controller->setScriptedView(false);
        bindSightView_ = false;
        return;
    }
    if (!bindSightView_) controller->setScriptedView(true);
    bindSightView_ = true;
    const float back = 6.0f, up = 3.0f;
    const auto eye = coords::canonicalToRender(coords::serverToCanonical(glm::vec3(
        viewX - std::cos(viewO) * back, viewY - std::sin(viewO) * back, viewZ + up)));
    const auto look = coords::canonicalToRender(coords::serverToCanonical(glm::vec3(viewX, viewY, viewZ + 1.5f)));
    const auto direction = look - eye;
    const float horizontal = std::hypot(direction.x, direction.y);
    if (!std::isfinite(horizontal) || glm::length(direction) < 0.0001f) return;
    camera->setPosition(eye);
    camera->setRotation(glm::degrees(std::atan2(direction.y, direction.x)), glm::degrees(std::atan2(direction.z, horizontal)));
}

} // namespace wowee::core
