#include "audio/combat_sound_manager.hpp"
#include "audio/sample_load.hpp"
#include "audio/audio_engine.hpp"
#include "pipeline/asset_manager.hpp"
#include "core/logger.hpp"
#include "pipeline/dbc_loader.hpp"
#include <algorithm>
#include <iterator>
#include <random>

namespace wowee {
namespace audio {

namespace {
    std::random_device rd;
    std::mt19937 gen(rd());
}

bool CombatSoundManager::initialize(pipeline::AssetManager* assets) {
    if (!assets) {
        LOG_ERROR("CombatSoundManager: AssetManager is null");
        return false;
    }

    LOG_INFO("CombatSoundManager: Initializing...");

    // Load weapon swing sounds
    swingSmallSounds_.resize(3);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshSmall1.wav", swingSmallSounds_[0], assets);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshSmall2.wav", swingSmallSounds_[1], assets);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshSmall3.wav", swingSmallSounds_[2], assets);

    swingMediumSounds_.resize(3);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshMedium1.wav", swingMediumSounds_[0], assets);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshMedium2.wav", swingMediumSounds_[1], assets);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshMedium3.wav", swingMediumSounds_[2], assets);

    swingLargeSounds_.resize(3);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshLarge1.wav", swingLargeSounds_[0], assets);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshLarge2.wav", swingLargeSounds_[1], assets);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshLarge3.wav", swingLargeSounds_[2], assets);

    swingSmallCritSounds_.resize(1);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshSmallCrit.wav", swingSmallCritSounds_[0], assets);

    swingMediumCritSounds_.resize(1);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshMediumCrit.wav", swingMediumCritSounds_[0], assets);

    swingLargeCritSounds_.resize(1);
    loadSound("Sound\\Item\\Weapons\\WeaponSwings\\mWooshLargeCrit.wav", swingLargeCritSounds_[0], assets);

    missWhoosh1HSounds_.resize(1);
    loadSound("Sound\\Item\\Weapons\\MissSwings\\MissWhoosh1Handed.wav", missWhoosh1HSounds_[0], assets);

    missWhoosh2HSounds_.resize(1);
    loadSound("Sound\\Item\\Weapons\\MissSwings\\MissWhoosh2Handed.wav", missWhoosh2HSounds_[0], assets);

    // Load impact sounds (using 1H axe as base)
    hitFleshSounds_.resize(3);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitFlesh1a.wav", hitFleshSounds_[0], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitFlesh1b.wav", hitFleshSounds_[1], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitFlesh1c.wav", hitFleshSounds_[2], assets);

    hitChainSounds_.resize(3);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitChain1a.wav", hitChainSounds_[0], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitChain1b.wav", hitChainSounds_[1], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitChain1c.wav", hitChainSounds_[2], assets);

    hitPlateSounds_.resize(3);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitPlate1a.wav", hitPlateSounds_[0], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitPlate1b.wav", hitPlateSounds_[1], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitPlate1c.wav", hitPlateSounds_[2], assets);

    hitShieldSounds_.resize(3);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitMetalShield1a.wav", hitShieldSounds_[0], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitMetalShield1b.wav", hitShieldSounds_[1], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitMetalShield1c.wav", hitShieldSounds_[2], assets);

    hitMetalWeaponSounds_.resize(1);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitMetalWeapon1a.wav", hitMetalWeaponSounds_[0], assets);

    hitWoodSounds_.resize(3);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitWood1A.wav", hitWoodSounds_[0], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitWood1B.wav", hitWoodSounds_[1], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitWood1C.wav", hitWoodSounds_[2], assets);

    hitStoneSounds_.resize(3);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitStone1A.wav", hitStoneSounds_[0], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitStone1B.wav", hitStoneSounds_[1], assets);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitStone1C.wav", hitStoneSounds_[2], assets);

    // Load crit impact sounds
    hitFleshCritSounds_.resize(1);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitFleshCrit.wav", hitFleshCritSounds_[0], assets);

    hitChainCritSounds_.resize(1);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitChainCrit.wav", hitChainCritSounds_[0], assets);

    hitPlateCritSounds_.resize(1);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitPlateCrit.wav", hitPlateCritSounds_[0], assets);

    hitShieldCritSounds_.resize(1);
    loadSound("Sound\\Item\\Weapons\\Axe1H\\m1hAxeHitMetalShieldCrit.wav", hitShieldCritSounds_[0], assets);

    assets_ = assets; // 4.1547 the original's melee sound tables, read on first use
    meleeTablesBuilt_ = false;
    initialized_ = true;
    LOG_INFO("CombatSoundManager: Initialization complete");
    return true;
}

void CombatSoundManager::shutdown() {
    initialized_ = false;
    assets_ = nullptr;
    meleeTablesBuilt_ = false;
    itemSounds_.clear();
    impactRows_.clear();
    std::fill(std::begin(swingSoundIds_), std::end(swingSoundIds_), 0u);
}

bool CombatSoundManager::loadSound(const std::string& path, CombatSample& sample, pipeline::AssetManager* assets) {
    // Quietly: not every sound in this bank ships with every install.
    return loadSampleFile(path, sample, assets, nullptr);
}

void CombatSoundManager::playSound(const std::vector<CombatSample>& library, float volumeMultiplier) {
    if (!initialized_ || library.empty() || !library[0].loaded) return;

    float volume = 0.8f * volumeScale_ * volumeMultiplier;
    AudioEngine::instance().playSound2D(samplePlaybackSource(library[0]), volume, 1.0f);
}

void CombatSoundManager::playRandomSound(const std::vector<CombatSample>& library, float volumeMultiplier) {
    if (!initialized_) return;
    // Among the ones that loaded - see pickLoadedSample. The base volume is
    // this bank's own and stays here.
    const CombatSample* chosen = pickLoadedSample(library, gen);
    if (!chosen) return;
    const float volume = 0.8f * volumeScale_ * volumeMultiplier;
    AudioEngine::instance().playSound2D(samplePlaybackSource(*chosen), volume, 1.0f);
}

void CombatSoundManager::setVolumeScale(float scale) {
    volumeScale_ = std::max(0.0f, std::min(1.0f, scale));
}

void CombatSoundManager::playWeaponSwing(WeaponSize size, bool isCrit) {
    if (isCrit) {
        switch (size) {
            case WeaponSize::SMALL:
                playSound(swingSmallCritSounds_);
                break;
            case WeaponSize::MEDIUM:
                playSound(swingMediumCritSounds_);
                break;
            case WeaponSize::LARGE:
                playSound(swingLargeCritSounds_);
                break;
        }
    } else {
        switch (size) {
            case WeaponSize::SMALL:
                playRandomSound(swingSmallSounds_);
                break;
            case WeaponSize::MEDIUM:
                playRandomSound(swingMediumSounds_);
                break;
            case WeaponSize::LARGE:
                playRandomSound(swingLargeSounds_);
                break;
        }
    }
}

void CombatSoundManager::playWeaponMiss(bool twoHanded) {
    if (twoHanded) {
        playSound(missWhoosh2HSounds_);
    } else {
        playSound(missWhoosh1HSounds_);
    }
}

void CombatSoundManager::playImpact([[maybe_unused]] WeaponSize weaponSize, ImpactType impactType, bool isCrit) {
    // Select appropriate impact sound library
    const std::vector<CombatSample>* normalLibrary = nullptr;
    const std::vector<CombatSample>* critLibrary = nullptr;

    switch (impactType) {
        case ImpactType::FLESH:
            normalLibrary = &hitFleshSounds_;
            critLibrary = &hitFleshCritSounds_;
            break;
        case ImpactType::CHAIN:
            normalLibrary = &hitChainSounds_;
            critLibrary = &hitChainCritSounds_;
            break;
        case ImpactType::PLATE:
            normalLibrary = &hitPlateSounds_;
            critLibrary = &hitPlateCritSounds_;
            break;
        case ImpactType::SHIELD:
            normalLibrary = &hitShieldSounds_;
            critLibrary = &hitShieldCritSounds_;
            break;
        case ImpactType::METAL_WEAPON:
            normalLibrary = &hitMetalWeaponSounds_;
            break;
        case ImpactType::WOOD:
            normalLibrary = &hitWoodSounds_;
            break;
        case ImpactType::STONE:
            normalLibrary = &hitStoneSounds_;
            break;
    }

    if (!normalLibrary) return;

    // Play crit version if available, otherwise use normal
    if (isCrit && critLibrary && !critLibrary->empty()) {
        playSound(*critLibrary, 1.2f);  // Crits slightly louder
    } else {
        playRandomSound(*normalLibrary);
    }
}

// Melee sounds from the original client's own tables instead of the
// fixed one-handed-axe bank above:
//   Item.dbc                SubclassID / Sound_override_subclassID / Material
//   WeaponImpactSounds.dbc  per weapon subclass ten impact and ten critical
//                           impact SoundEntries (flesh, chain, plate, metal
//                           shield, wood shield, metal parry, wood parry,
//                           wood, stone, ethereal)
//   WeaponSwingSounds2.dbc  light / medium / heavy swing, normal and critical
// The fixed bank stays the fallback when the tables or a row are missing.
void CombatSoundManager::buildMeleeTables() {
    meleeTablesBuilt_ = true;
    if (!assets_) return;
    auto item = assets_->loadDBCOptional("Item.dbc");
    if (item && item->isLoaded() && item->getFieldCount() >= 5) {
        itemSounds_.reserve(item->getRecordCount());
        for (uint32_t r = 0; r < item->getRecordCount(); ++r) {
            ItemSoundInfo info;
            info.itemClass = item->getUInt32(r, 1);
            info.subclass = item->getUInt32(r, 2);
            info.soundOverride = static_cast<int32_t>(item->getUInt32(r, 3));
            info.material = static_cast<int32_t>(item->getUInt32(r, 4));
            itemSounds_[item->getUInt32(r, 0)] = info;
        }
    }
    auto impact = assets_->loadDBCOptional("WeaponImpactSounds.dbc");
    if (impact && impact->isLoaded() && impact->getFieldCount() >= 23) {
        for (uint32_t r = 0; r < impact->getRecordCount(); ++r) {
            ImpactRow row;
            for (uint32_t i = 0; i < 10; ++i) {
                row.normal[i] = impact->getUInt32(r, 3 + i);
                row.crit[i] = impact->getUInt32(r, 13 + i);
            }
            impactRows_[impact->getUInt32(r, 1)] = row;
        }
    }
    auto swing = assets_->loadDBCOptional("WeaponSwingSounds2.dbc");
    if (swing && swing->isLoaded() && swing->getFieldCount() >= 4) {
        for (uint32_t r = 0; r < swing->getRecordCount(); ++r) {
            const uint32_t type = swing->getUInt32(r, 1), crit = swing->getUInt32(r, 2);
            if (type < 3 && crit < 2) swingSoundIds_[type * 2 + crit] = swing->getUInt32(r, 3);
        }
    }
    // SheatheSoundLookups.dbc: ID, ItemClass, ItemSubclass, Material,
    // CheckMaterial, SheatheSound, UnsheatheSound (SoundEntries ids).
    auto sheathe = assets_->loadDBCOptional("SheatheSoundLookups.dbc");
    if (sheathe && sheathe->isLoaded() && sheathe->getFieldCount() >= 7) {
        sheatheRows_.reserve(sheathe->getRecordCount());
        for (uint32_t r = 0; r < sheathe->getRecordCount(); ++r) {
            SheatheRow row;
            row.itemClass = sheathe->getUInt32(r, 1);
            row.subclass = sheathe->getUInt32(r, 2);
            row.material = static_cast<int32_t>(sheathe->getUInt32(r, 3));
            row.checkMaterial = sheathe->getUInt32(r, 4) != 0;
            row.sheathe = sheathe->getUInt32(r, 5);
            row.unsheathe = sheathe->getUInt32(r, 6);
            sheatheRows_.push_back(row);
        }
    }
    LOG_INFO("CombatSoundManager: melee tables ", itemSounds_.size(), " items, ",
             impactRows_.size(), " impact rows");
}

const CombatSoundManager::ItemSoundInfo* CombatSoundManager::itemSoundInfo(uint32_t entry) const {
    if (entry == 0) return nullptr;
    auto it = itemSounds_.find(entry);
    return it == itemSounds_.end() ? nullptr : &it->second;
}

bool CombatSoundManager::playSoundEntryId(uint32_t soundId, float volumeMultiplier) {
    if (!initialized_ || !assets_ || soundId == 0 || volumeScale_ <= 0.0f) return false;
    if (!AudioEngine::instance().isInitialized()) return false;
    auto dbc = assets_->loadDBC("SoundEntries.dbc");
    if (!dbc || !dbc->isLoaded() || dbc->getFieldCount() < 24) return false;
    const int32_t rowIndex = dbc->findRecordById(soundId);
    if (rowIndex < 0) return false;
    const uint32_t row = static_cast<uint32_t>(rowIndex);
    const std::string directory = dbc->getString(row, 23);
    std::vector<std::string> paths;
    for (uint32_t field = 3; field <= 12; ++field) {
        const std::string file = dbc->getString(row, field);
        if (file.empty()) continue;
        std::string path = directory.empty() ? file : directory + "\\" + file;
        if (assets_->fileExists(path)) paths.push_back(std::move(path));
    }
    if (paths.empty()) return false;
    std::uniform_int_distribution<size_t> pick(0, paths.size() - 1);
    std::uniform_real_distribution<float> pitch(0.97f, 1.03f);
    return AudioEngine::instance().playSound2D(paths[pick(gen)], volumeScale_ * volumeMultiplier, pitch(gen));
}

bool CombatSoundManager::playSheathe(uint32_t itemEntry, bool sheathing) {
    if (!meleeTablesBuilt_) buildMeleeTables();
    const ItemSoundInfo* info = itemSoundInfo(itemEntry);
    if (!info) return false;
    // The first row for the item's class and subclass whose material matches
    // when the row asks for it.
    for (const SheatheRow& row : sheatheRows_) {
        if (row.itemClass != info->itemClass || row.subclass != info->subclass) continue;
        if (row.checkMaterial && row.material != info->material) continue;
        const uint32_t sound = sheathing ? row.sheathe : row.unsheathe;
        return sound != 0 && playSoundEntryId(sound, 1.0f);
    }
    return false;
}

bool CombatSoundManager::playMeleeFromTables(const MeleeSoundItems& items, MeleeOutcome outcome) {
    if (!initialized_) return false;
    if (!meleeTablesBuilt_) buildMeleeTables();
    if (impactRows_.empty() || swingSoundIds_[0] == 0) return false;

    // The weapon's sound subclass: the override where the item names one,
    // else its own subclass. Deviation: a bare hand (no weapon item, every
    // beast) uses the fist weapon row (13); the creature's own attack bark
    // still plays beside it from CreatureSoundData.
    uint32_t subclass = 13;
    if (const auto* w = itemSoundInfo(items.weapon); w && w->itemClass == 2)
        subclass = w->soundOverride >= 0 ? static_cast<uint32_t>(w->soundOverride) : w->subclass;
    // Deviation: the swing weight follows the weapon class (daggers, fist
    // weapons and bare hands light; two-handers, polearms, staves and spears
    // heavy; the rest medium); the client's own pick is not in the data.
    uint32_t swingType = 1;
    switch (subclass) {
        case 13: case 15: swingType = 0; break;
        case 1: case 5: case 6: case 8: case 10: case 17: swingType = 2; break;
        default: break;
    }
    const bool crit = outcome == MeleeOutcome::CRIT;
    if (outcome == MeleeOutcome::MISS) {
        playWeaponMiss(swingType == 2);
        return true;
    }
    playSoundEntryId(swingSoundIds_[swingType * 2 + (crit ? 1 : 0)], crit ? 1.1f : 1.0f);
    if (outcome == MeleeOutcome::DODGE) return true; // a whoosh, nothing struck

    auto rowIt = impactRows_.find(subclass);
    if (rowIt == impactRows_.end()) rowIt = impactRows_.find(13);
    if (rowIt == impactRows_.end()) return true;
    // The impact column from what was struck. Item.dbc Material: 1 metal,
    // 2 wood, 5 chain, 6 plate. Deviation: a body is read from its chest
    // piece only (metal counts as plate); a creature without one is flesh,
    // and the stone, wood and ethereal columns are never chosen.
    uint32_t column = 0;
    if (outcome == MeleeOutcome::PARRY) {
        const auto* v = itemSoundInfo(items.victimWeapon);
        column = (v && v->material == 2) ? 6u : 5u;
    } else if (outcome == MeleeOutcome::BLOCK) {
        const auto* sh = itemSoundInfo(items.victimOffhand);
        column = (sh && sh->material == 2) ? 4u : 3u;
    } else if (const auto* chest = itemSoundInfo(items.victimChest)) {
        if (chest->material == 5) column = 1;
        else if (chest->material == 6 || chest->material == 1) column = 2;
    }
    const auto& row = rowIt->second;
    uint32_t sound = crit ? row.crit[column] : row.normal[column];
    if (sound == 0) sound = crit ? row.crit[0] : row.normal[0];
    playSoundEntryId(sound, crit ? 1.2f : 1.0f);
    return true;
}
} // namespace audio
} // namespace wowee
