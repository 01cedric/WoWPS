// World entry recovery (local_entry_recovery.hpp), included by local_gameplay.cpp after validatePlayer.
//
// Player::LoadFromDB never refuses a character for content it no longer has: _LoadInventory deletes an item whose
// template is gone ("has a broken item ... deleted"), _LoadSpells / _LoadQuestStatus skip rows whose spell or quest
// does not exist, and a position that cannot be entered is relocated (RelocateToHomebind; an instanced map to its
// entrance; an unknown transport is dropped and the map position kept). repairPlayer does the same against the
// installed content, so validatePlayer (unchanged, still strict) accepts what it hands back.

// Player::RelocateToHomebind, with the nearest graveyard (WorldSafeLocs) of the map asked first and an instance's entrance
// (the return binding the portal recorded) before both. `acceptable` lets the caller skip a place it cannot load.
std::string LocalGameplay::relocatePlayerToSafety(LocalRealmPlayer& p, const LocalEntryPlaceFilter& acceptable) const {
    struct Place { const char* label; uint32_t mapId, instanceId; float x, y, z, o; };
    std::vector<Place> places;
    const auto& c = content();
    const bool returnValid = p.hasInstanceReturn && localEntryPositionValid(p.returnX, p.returnY, p.returnZ) &&
        (!p.returnInstanceId || std::any_of(impl_->instances.begin(), impl_->instances.end(),
            [&](const auto& i) { return i.id == p.returnInstanceId && i.mapId == p.returnMapId; }));
    if (p.instanceId && returnValid)
        places.push_back({"instance entrance", p.returnMapId, p.returnInstanceId, p.returnX, p.returnY, p.returnZ, p.returnOrientation});
    // WorldSafeLocs nearest the saved spot on its own map (the entrance's map for an instance), for the character's race.
    const uint32_t graveMap = p.instanceId && returnValid ? p.returnMapId : p.mapId;
    const float ox = p.instanceId && returnValid ? p.returnX : p.x, oy = p.instanceId && returnValid ? p.returnY : p.y;
    const uint32_t raceBit = p.race > 0 && p.race <= 32 ? 1u << (p.race - 1) : 0;
    const LocalGraveyardSite* best = nullptr; float bestDistance = std::numeric_limits<float>::max();
    for (const auto& site : impl_->graveyards) {
        if (site.mapId != graveMap || (site.raceMask && !(site.raceMask & raceBit))) continue;
        const float dx = site.x - ox, dy = site.y - oy, d = std::isfinite(dx * dx + dy * dy) ? dx * dx + dy * dy : 0.f;
        if (d < bestDistance) { best = &site; bestDistance = d; }
    }
    if (best) places.push_back({"graveyard", best->mapId, 0, best->x, best->y, best->z, best->orientation});
    if (p.hasHome && localEntryPositionValid(p.homeX, p.homeY, p.homeZ))
        places.push_back({"home", p.homeMapId, 0, p.homeX, p.homeY, p.homeZ, p.homeOrientation});
    // playercreateinfo: the race/class start, else the content's own start.
    if (c.catalog) for (const auto& s : c.catalog->starts()) if (s.race == p.race && s.classId == p.classId) {
        places.push_back({"start", s.mapId, 0, s.x, s.y, s.z, s.orientation}); break;
    }
    places.push_back({"start", c.start.mapId, 0, c.start.x, c.start.y, c.start.z, c.start.orientation});
    const Place* chosen = nullptr;
    for (const auto& place : places) {
        if (place.mapId == p.mapId && place.instanceId == p.instanceId && std::fabs(place.x - p.x) < 1.f &&
            std::fabs(place.y - p.y) < 1.f && std::fabs(place.z - p.z) < 1.f) continue; // the spot that failed
        if (acceptable && !acceptable(place.mapId, place.x, place.y, place.z)) continue;
        chosen = &place; break;
    }
    // A filter belongs to an actual load attempt. Never publish or persist
    // an address the map/geometry probe just rejected.
    if (!chosen && acceptable) return {};
    if (!chosen) chosen = &places.back();
    clearLocalTravelMotion(p);
    p.hasInstanceReturn = false; // out of the instance (or at its door): the binding is used up
    p.mapId = chosen->mapId; p.instanceId = chosen->instanceId;
    p.x = chosen->x; p.y = chosen->y; p.z = chosen->z; p.orientation = chosen->o;
    p.zoneId = 0; p.outOfBounds = false; p.vehicleGuid = 0; p.vehicleId = 0; p.vehicleSeat = 0; p.vehicleControl = false; p.portalCooldown = 2;
    ++p.positionRevision;
    finishLocalTeleport(p, c);
    LOG_WARNING("[ENTRY_RECOVERY] relocated guid=", p.guid, " to ", chosen->label, " map=", p.mapId, " xyz=", p.x, ",", p.y, ",", p.z);
    return chosen->label;
}

LocalEntryRepair LocalGameplay::repairPlayer(LocalRealmPlayer& p) {
    LocalEntryRepair out;
    std::string error;
    if (!validCharacterOptions(p.race, p.classId, p.gender)) return out; // identity itself: nothing to recover to
    const auto fix = [&](std::string what) { LOG_WARNING("[ENTRY_RECOVERY] guid=", p.guid, " ", what); out.fixes.push_back(std::move(what)); };
    // The position first: a missing instance or return binding, an unknown transport, an impossible spot.
    bool relocate = !localEntryPositionValid(p.x, p.y, p.z);
    if (p.instanceId) {
        bool found = std::any_of(impl_->instances.begin(), impl_->instances.end(),
            [&](const auto& i) { return i.id == p.instanceId && i.mapId == p.mapId; });
        for (const auto& world : impl_->pvpInstances)
            if (world.id == p.instanceId && world.mapId == p.mapId &&
                std::any_of(world.members.begin(), world.members.end(), [&](const auto& m) { return m.guid == p.guid; })) found = true;
        if (!found) { fix("instance " + std::to_string(p.instanceId) + " no longer exists"); relocate = true; }
    }
    if (p.hasInstanceReturn && p.returnInstanceId && (p.returnInstanceId == p.instanceId ||
        std::none_of(impl_->instances.begin(), impl_->instances.end(),
            [&](const auto& i) { return i.id == p.returnInstanceId && i.mapId == p.returnMapId; }))) {
        if (!relocate) fix("instance return binding pointed at a removed instance"); // relocation drops it either way
        p.hasInstanceReturn = false;
    }
    if (p.transportEntry && std::none_of(impl_->travel.transportRoutes().begin(), impl_->travel.transportRoutes().end(),
            [&](const auto& route) { return route.entry == p.transportEntry; })) {
        // Player::LoadFromDB: "transport ... not found" - drop the transport, keep the map position.
        fix("transport " + std::to_string(p.transportEntry) + " is gone");
        p.transportEntry = 0; p.transportOffsetX = p.transportOffsetY = p.transportOffsetZ = 0; p.transportLastYaw = 0;
    }
    if (relocate) out.relocatedTo = relocatePlayerToSafety(p);
    if (validatePlayer(p, error)) return out;
    // Content rows: what _LoadInventory / _LoadSpells / _LoadQuestStatus would delete or skip.
    const auto& c = content();
    if (p.honorPoints > kLocalHonorPointsCap) { p.honorPoints = kLocalHonorPointsCap; fix("honor clamped"); }
    if (p.manaRegenDelayMs > 5000 || p.resourceRegenRemainder >= 1000) { p.manaRegenDelayMs = 0; p.resourceRegenRemainder = 0; fix("regeneration state reset"); }
    if (!p.gameplayInitialized) return out;
    if (!p.phaseMask) { p.phaseMask = 1; fix("phase mask reset"); }
    if (p.inventory.size() > MaxInventory) { p.inventory.resize(MaxInventory); fix("inventory over its limit"); }
    if (p.quests.size() > MaxQuests) { p.quests.resize(MaxQuests); fix("quest log over its limit"); }
    if (p.cooldowns.size() > MaxCooldowns) { p.cooldowns.resize(MaxCooldowns); fix("cooldowns over their limit"); }
    if (!validLocalCategoryCooldowns(p)) { p.categoryCooldowns.clear(); fix("category cooldowns reset"); }
    if (!validLocalScriptStates(p.scriptStates) || !validLocalScriptTimers(p.scriptTimers) || !validLocalScriptAreaIds(p.scriptAreaIds) ||
        p.scriptAreaInstanceId > 65535 || (p.scriptAreaIds.empty() && p.scriptAreaInstanceId)) {
        p.scriptStates.clear(); p.scriptTimers.clear(); p.scriptAreaIds.clear(); p.scriptAreaInstanceId = 0; fix("script state reset");
    }
    bool escortOk = validLocalEscortProgress(p.escort);
    if (escortOk && p.escort.routeId) {
        const auto* route = c.escortRoute(p.escort.routeId);
        const auto spawn = route ? std::find_if(c.spawns.begin(), c.spawns.end(), [&](const auto& s) { return s.id == route->spawnId; }) : c.spawns.end();
        const auto* guide = spawn == c.spawns.end() ? nullptr : c.npc(spawn->entry);
        escortOk = route && p.escort.nextPoint <= route->points.size() && guide && p.escort.guideHealth <= guide->health;
    }
    if (!escortOk) { p.escort = {}; fix("escort reset"); }
    // _LoadInventory: an item whose template is gone is deleted; a stack above its template's stack size is cut to it.
    const auto before = p.inventory.size();
    std::erase_if(p.inventory, [&](const auto& s) { const auto* d = c.item(s.itemId); return !d || !s.count || !validLocalItemInstance(s); });
    if (before != p.inventory.size()) fix(std::to_string(before - p.inventory.size()) + " unknown items removed");
    for (auto& s : p.inventory) if (const auto* d = c.item(s.itemId); d && s.count > d->stack) { s.count = uint16_t(d->stack); fix("stack of item " + std::to_string(s.itemId) + " cut to its limit"); }
    for (auto& s : p.bank) {
        if (!s.itemId && !s.count && validLocalItemInstance(s)) continue;
        const auto* d = c.item(s.itemId);
        if (!d || !s.count || !validLocalItemInstance(s)) { s = {}; fix("unknown bank item removed"); }
        else if (s.count > d->stack) { s.count = uint16_t(d->stack); fix("bank stack cut to its limit"); }
    }
    {
        bool ok = p.buyback.size() <= kLocalMaxBuyback; uint64_t prev = uint64_t(p.buybackSerial) + 1;
        for (const auto& row : p.buyback) { if (!row.id || row.id >= prev || !row.count || row.price > 1000000000 || !c.item(row.itemId)) ok = false; prev = row.id; }
        if (!ok) { p.buyback.clear(); fix("buyback list cleared"); }
    }
    if (!validEquipment(p, c)) {
        for (size_t slot = 0; slot < p.equipment.size(); ++slot) if (const auto id = p.equipment[slot]) {
            const auto* item = c.item(id);
            if (!item || !localEquipmentFits(item->inventoryType, item->slot, slot) ||
                uint32_t(std::count(p.equipment.begin(), p.equipment.end(), id)) > totalItem(p, id)) p.equipment[slot] = 0;
        }
        if (!validEquipment(p, c)) p.equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)] = 0;
        if (!validEquipment(p, c)) p.equipment.fill(0);
        fix("equipment re-checked (items stay in the bags)");
    }
    {
        std::set<uint16_t> seen; const auto& ranks = localProfessionRanks(); const auto n = p.professions.size();
        std::erase_if(p.professions, [&](auto& s) {
            if (!s.skillId || !seen.insert(s.skillId).second) return true;
            if (s.skillId == kLocalSkillLockpicking) {
                if (s.max % 5 || s.max > 400 || !s.current) return true;
            } else if (std::none_of(ranks.begin(), ranks.end(), [&](const auto& r) { return r.cap == s.max; })) return true;
            if (!s.current) return true;
            s.current = std::min(s.current, s.max); if (s.progress >= 1000) s.progress = 0;
            return false;
        });
        if (p.professions.size() > MaxProfessions) p.professions.resize(MaxProfessions);
        if (n != p.professions.size()) fix("invalid professions removed");
    }
    {
        const auto n = p.knownRecipes.size();
        std::sort(p.knownRecipes.begin(), p.knownRecipes.end());
        p.knownRecipes.erase(std::unique(p.knownRecipes.begin(), p.knownRecipes.end()), p.knownRecipes.end());
        std::erase_if(p.knownRecipes, [&](uint32_t id) {
            const auto* r = id ? c.recipe(id) : nullptr;
            return !r || std::none_of(p.professions.begin(), p.professions.end(), [&](const auto& s) { return s.skillId == r->skillId; });
        });
        if (p.knownRecipes.size() > MaxRecipes) p.knownRecipes.resize(MaxRecipes);
        if (n != p.knownRecipes.size()) fix("unknown recipes removed");
    }
    if (p.hasHome && (p.homeMapId > 10000 || !localEntryPositionValid(p.homeX, p.homeY, p.homeZ) || !std::isfinite(p.homeOrientation))) {
        p.hasHome = false; fix("broken hearthstone binding cleared");
    }
    if (!std::isfinite(p.hearthCooldown) || p.hearthCooldown < 0 || p.hearthCooldown > HearthCooldownSeconds) { p.hearthCooldown = 0; fix("hearthstone cooldown reset"); }
    {   // _LoadSpells: "spell does not exist" rows are skipped (and deleted).
        const auto n = p.knownSpells.size();
        std::erase_if(p.knownSpells, [&](uint32_t id) { return !c.spell(id); });
        if (p.knownSpells.size() > MaxSpells) p.knownSpells.resize(MaxSpells);
        if (n != p.knownSpells.size()) fix(std::to_string(n - p.knownSpells.size()) + " unknown spells removed");
        const auto m = p.cooldowns.size();
        std::erase_if(p.cooldowns, [&](const auto& cd) {
            const auto* spell = c.spell(cd.spellId);
            return !spell || (std::find(p.knownSpells.begin(), p.knownSpells.end(), cd.spellId) == p.knownSpells.end() &&
                (!spell->itemSpell || !spell->unsupportedReason.empty() || !localCatalogItemCooldownSpell(cd.spellId)) && !spell->selfResPct);
        });
        if (m != p.cooldowns.size()) fix("stale cooldowns removed");
    }
    const auto sortedUnique = [&](std::vector<uint32_t>& ids, size_t limit, const char* what) {
        const auto copy = ids;
        std::sort(ids.begin(), ids.end()); ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        std::erase(ids, 0u); if (ids.size() > limit) ids.resize(limit);
        if (copy != ids) fix(what);
    };
    sortedUnique(p.completedQuestIds, MaxCompletedQuests, "completed quest history normalized");
    sortedUnique(p.rewardedRepeatableQuests, kLocalMaxRewardedRepeatableQuests, "repeatable quest history normalized");
    {
        const auto n = p.timedQuestRewards.size(); std::set<uint32_t> ids;
        std::erase_if(p.timedQuestRewards, [&](const auto& d) { return !d.questId || d.kind < 1 || d.kind > 3 || !ids.insert(d.questId).second; });
        if (p.timedQuestRewards.size() > kLocalMaxTimedQuestRewards) p.timedQuestRewards.resize(kLocalMaxTimedQuestRewards);
        if (n != p.timedQuestRewards.size()) fix("daily/weekly quest records normalized");
    }
    {   // _LoadQuestStatus: a quest that no longer exists (or whose objectives changed) leaves the log.
        const auto n = p.quests.size(); std::set<uint32_t> ids;
        std::erase_if(p.quests, [&](const auto& q) {
            const auto* d = q.id ? c.quest(q.id) : nullptr;
            return !d || !ids.insert(q.id).second || questRewarded(p, q.id) || d->objectives.size() != q.progress.size() ||
                (q.status != LocalQuestStatus::Active && q.status != LocalQuestStatus::Complete && q.status != LocalQuestStatus::Failed);
        });
        for (auto& q : p.quests) if (const auto* d = c.quest(q.id))
            for (size_t i = 0; i < q.progress.size(); ++i) q.progress[i] = std::min<uint16_t>(q.progress[i], d->objectives[i].count);
        if (n != p.quests.size()) fix(std::to_string(n - p.quests.size()) + " changed quests removed from the log");
    }
    if (validatePlayer(p, error)) return out;
    // Still refused (a rune, form or riding state this build reads differently): keep the core and derive the rest, as
    // a fresh character of the same identity and level would be (backup of the save kept by the realm).
    LOG_WARNING("[ENTRY_RECOVERY] guid=", p.guid, " rebuilding from core data: ", error);
    LocalRealmPlayer core;
    core.guid = p.guid; core.name = p.name; core.race = p.race; core.classId = p.classId; core.gender = p.gender;
    core.skin = p.skin; core.face = p.face; core.hairStyle = p.hairStyle; core.hairColor = p.hairColor;
    core.facialHair = p.facialHair; core.useFemaleModel = p.useFemaleModel; core.introSeen = p.introSeen;
    initializePlayer(core, true, std::clamp<uint8_t>(p.level, 1, 80));
    core.xp = p.level < 80 ? std::min(p.xp, core.xpToLevel ? core.xpToLevel - 1 : 0u) : 0; core.money = p.money;
    core.completedQuestIds = p.completedQuestIds; core.knownTaxiNodes = p.knownTaxiNodes;
    core.playedTotal = p.playedTotal; core.playedLevel = p.playedLevel; core.playedLevelOf = p.playedLevelOf;
    core.hasHome = p.hasHome; core.homeMapId = p.homeMapId; core.homeX = p.homeX; core.homeY = p.homeY; core.homeZ = p.homeZ;
    core.homeOrientation = p.homeOrientation;
    core.mapId = p.mapId; core.instanceId = p.instanceId; core.x = p.x; core.y = p.y; core.z = p.z; core.orientation = p.orientation;
    core.hasInstanceReturn = p.hasInstanceReturn; core.returnMapId = p.returnMapId; core.returnInstanceId = p.returnInstanceId;
    core.returnX = p.returnX; core.returnY = p.returnY; core.returnZ = p.returnZ; core.returnOrientation = p.returnOrientation;
    core.positionRevision = p.positionRevision + 1;
    if (!validatePlayer(core, error)) {
        core.hasInstanceReturn = false; core.instanceId = 0; core.completedQuestIds.clear(); core.hasHome = false;
        relocatePlayerToSafety(core);
    }
    p = std::move(core); out.rebuilt = true;
    return out;
}
