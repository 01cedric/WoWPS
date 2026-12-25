#include "audio/spell_sound_manager.hpp"
#include "audio/sample_load.hpp"
#include "audio/audio_engine.hpp"
#include "pipeline/asset_manager.hpp"
#include "core/logger.hpp"
#include <algorithm>
#include <random>

namespace wowee {
namespace audio {

namespace {
    std::random_device rd;
    std::mt19937 gen(rd());
}

bool SpellSoundManager::initialize(pipeline::AssetManager* assets) {
    if (!assets) {
        LOG_ERROR("SpellSoundManager: AssetManager is null");
        return false;
    }

    LOG_INFO("SpellSoundManager: Initializing...");
    assets_ = assets;
    visualKitsLoaded_ = false; visualKitSounds_.clear(); soundEntryPaths_.clear();

    // Load Fire precast sounds
    precastFireLowSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastFireLow.wav", precastFireLowSounds_[0], assets);

    precastFireMediumSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastFireMedium.wav", precastFireMediumSounds_[0], assets);

    precastFireHighSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastFireHigh.wav", precastFireHighSounds_[0], assets);

    // Load Frost precast sounds
    precastFrostLowSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastFrostMagicLow.wav", precastFrostLowSounds_[0], assets);

    precastFrostMediumSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastFrostMagicMedium.wav", precastFrostMediumSounds_[0], assets);

    precastFrostHighSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastFrostMagicHigh.wav", precastFrostHighSounds_[0], assets);

    // Load Holy precast sounds
    precastHolyLowSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastHolyMagicLow.wav", precastHolyLowSounds_[0], assets);

    precastHolyMediumSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastHolyMagicMedium.wav", precastHolyMediumSounds_[0], assets);

    precastHolyHighSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastHolyMagicHigh.wav", precastHolyHighSounds_[0], assets);

    // Load Nature precast sounds
    precastNatureLowSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastNatureMagicLow.wav", precastNatureLowSounds_[0], assets);

    precastNatureMediumSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastNatureMagicMedium.wav", precastNatureMediumSounds_[0], assets);

    precastNatureHighSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastNatureMagicHigh.wav", precastNatureHighSounds_[0], assets);

    // Load Shadow precast sounds
    precastShadowLowSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastShadowMagicLow.wav", precastShadowLowSounds_[0], assets);

    precastShadowMediumSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastShadowMagicMedium.wav", precastShadowMediumSounds_[0], assets);

    precastShadowHighSounds_.resize(1);
    loadSound("Sound\\Spells\\PreCastShadowMagicHigh.wav", precastShadowHighSounds_[0], assets);

    // Load Arcane precast sounds
    precastArcaneSounds_.resize(1);
    loadSound("Sound\\Spells\\Arcane_Form_Precast.wav", precastArcaneSounds_[0], assets);

    // Load Cast sounds (when spell fires)
    castFireSounds_.resize(1);
    loadSound("Sound\\Spells\\Cast\\FireCast.wav", castFireSounds_[0], assets);

    castFrostSounds_.resize(1);
    loadSound("Sound\\Spells\\Cast\\IceCast.wav", castFrostSounds_[0], assets);

    castHolySounds_.resize(1);
    loadSound("Sound\\Spells\\Cast\\HolyCast.wav", castHolySounds_[0], assets);

    castNatureSounds_.resize(1);
    loadSound("Sound\\Spells\\Cast\\NatureCast.wav", castNatureSounds_[0], assets);

    castShadowSounds_.resize(1);
    loadSound("Sound\\Spells\\Cast\\ShadowCast.wav", castShadowSounds_[0], assets);

    // Load Impact sounds
    impactFireballSounds_.resize(3);
    loadSound("Sound\\Spells\\FireBallImpactA.wav", impactFireballSounds_[0], assets);
    loadSound("Sound\\Spells\\FireBallImpactB.wav", impactFireballSounds_[1], assets);
    loadSound("Sound\\Spells\\FireBallImpactC.wav", impactFireballSounds_[2], assets);

    impactBlizzardSounds_.resize(6);
    loadSound("Sound\\Spells\\BlizzardImpact1a.wav", impactBlizzardSounds_[0], assets);
    loadSound("Sound\\Spells\\BlizzardImpact1b.wav", impactBlizzardSounds_[1], assets);
    loadSound("Sound\\Spells\\BlizzardImpact1c.wav", impactBlizzardSounds_[2], assets);
    loadSound("Sound\\Spells\\BlizzardImpact1d.wav", impactBlizzardSounds_[3], assets);
    loadSound("Sound\\Spells\\BlizzardImpact1e.wav", impactBlizzardSounds_[4], assets);
    loadSound("Sound\\Spells\\BlizzardImpact1f.wav", impactBlizzardSounds_[5], assets);

    impactHolySounds_.resize(4);
    loadSound("Sound\\Spells\\DirectDamage\\HolyImpactDDLow.wav", impactHolySounds_[0], assets);
    loadSound("Sound\\Spells\\DirectDamage\\HolyImpactDDMedium.wav", impactHolySounds_[1], assets);
    loadSound("Sound\\Spells\\DirectDamage\\HolyImpactDDHigh.wav", impactHolySounds_[2], assets);
    loadSound("Sound\\Spells\\DirectDamage\\HolyImpactDDUber.wav", impactHolySounds_[3], assets);

    impactArcaneMissileSounds_.resize(3);
    loadSound("Sound\\Spells\\ArcaneMissileImpact1a.wav", impactArcaneMissileSounds_[0], assets);
    loadSound("Sound\\Spells\\ArcaneMissileImpact1b.wav", impactArcaneMissileSounds_[1], assets);
    loadSound("Sound\\Spells\\ArcaneMissileImpact1c.wav", impactArcaneMissileSounds_[2], assets);

    LOG_INFO("SpellSoundManager: Precast sounds - Fire: ", precastFireLowSounds_[0].loaded ? "YES" : "NO",
             ", Frost: ", precastFrostLowSounds_[0].loaded ? "YES" : "NO",
             ", Holy: ", precastHolyLowSounds_[0].loaded ? "YES" : "NO");
    LOG_INFO("SpellSoundManager: Cast sounds - Fire: ", castFireSounds_[0].loaded ? "YES" : "NO",
             ", Frost: ", castFrostSounds_[0].loaded ? "YES" : "NO",
             ", Shadow: ", castShadowSounds_[0].loaded ? "YES" : "NO");
    LOG_INFO("SpellSoundManager: Impact sounds - Fireball: ", impactFireballSounds_[0].loaded ? "YES" : "NO",
             ", Blizzard: ", impactBlizzardSounds_[0].loaded ? "YES" : "NO",
             ", Holy: ", impactHolySounds_[0].loaded ? "YES" : "NO");

    initialized_ = true;
    LOG_INFO("SpellSoundManager: Initialization complete");
    return true;
}

void SpellSoundManager::shutdown() {
    initialized_ = false;
}

bool SpellSoundManager::loadSound(const std::string& path, SpellSample& sample, pipeline::AssetManager* assets) {
    // Quietly: not every sound in this bank ships with every install.
    return loadSampleFile(path, sample, assets, nullptr);
}

void SpellSoundManager::playSound(const std::vector<SpellSample>& library, float volumeMultiplier) {
    if (!initialized_ || library.empty() || !library[0].loaded) return;

    float volume = 0.75f * volumeScale_ * volumeMultiplier;
    AudioEngine::instance().playSound2D(samplePlaybackSource(library[0]), volume, 1.0f);
}

void SpellSoundManager::playRandomSound(const std::vector<SpellSample>& library, float volumeMultiplier) {
    if (!initialized_) return;
    // Among the ones that loaded - see pickLoadedSample. The base volume is
    // this bank's own and stays here.
    const SpellSample* chosen = pickLoadedSample(library, gen);
    if (!chosen) return;
    const float volume = 0.75f * volumeScale_ * volumeMultiplier;
    AudioEngine::instance().playSound2D(samplePlaybackSource(*chosen), volume, 1.0f);
}

void SpellSoundManager::setVolumeScale(float scale) {
    volumeScale_ = std::clamp(scale, .0f, 1.f);
}

void SpellSoundManager::loadVisualKitSounds() {
    visualKitsLoaded_ = true;
    if (!assets_) return;
    auto visuals = assets_->loadDBCOptional("SpellVisual.dbc");
    auto kits = assets_->loadDBCOptional("SpellVisualKit.dbc");
    auto sounds = assets_->loadDBCOptional("SoundEntries.dbc");
    // 3.3.5a SpellVisual: ID, PrecastKit 1, CastKit 2, ImpactKit 3; SpellVisualKit field 15 SoundID (Fireball's
    // precast kit 30 -> 702 "Precast Fire Low", cast kit 38 -> 1484 "Fire Cast", impact kit 286 -> 1507).
    if (!visuals || !visuals->isLoaded() || visuals->getFieldCount() < 4 ||
        !kits || !kits->isLoaded() || kits->getFieldCount() < 16 ||
        !sounds || !sounds->isLoaded() || sounds->getFieldCount() < 24) return;
    std::unordered_map<uint32_t, uint32_t> kitSound;
    for (uint32_t r = 0; r < kits->getRecordCount(); ++r)
        if (const uint32_t snd = kits->getUInt32(r, 15)) kitSound[kits->getUInt32(r, 0)] = snd;
    const auto soundOf = [&](uint32_t kit) { const auto it = kitSound.find(kit); return it == kitSound.end() ? 0u : it->second; };
    std::unordered_map<uint32_t, bool> wanted;
    for (uint32_t r = 0; r < visuals->getRecordCount(); ++r) {
        const std::array<uint32_t,3> ids{soundOf(visuals->getUInt32(r, 1)), soundOf(visuals->getUInt32(r, 2)), soundOf(visuals->getUInt32(r, 3))};
        visualKitSounds_[visuals->getUInt32(r, 0)] = ids;
        for (auto id : ids) if (id) wanted[id] = true;
    }
    // SoundEntries fields 3-12 File[0..9], 23 DirectoryBase (the layout ZoneManager reads).
    for (uint32_t r = 0; r < sounds->getRecordCount(); ++r) {
        const uint32_t id = sounds->getUInt32(r, 0);
        if (!wanted.count(id)) continue;
        const std::string dir = sounds->getString(r, 23);
        auto& paths = soundEntryPaths_[id];
        for (uint32_t f = 3; f <= 12; ++f) {
            std::string name = sounds->getString(r, f);
            if (!name.empty()) paths.push_back(dir.empty() ? name : dir + "\\" + name);
        }
    }
    LOG_INFO("SpellSoundManager: ", visualKitSounds_.size(), " spell visuals, ", soundEntryPaths_.size(), " kit sounds");
}

const std::vector<std::string>* SpellSoundManager::visualKitSoundPaths(uint32_t visualId, KitSlot slot) {
    if (!visualId) return nullptr;
    if (!visualKitsLoaded_) loadVisualKitSounds();
    const auto v = visualKitSounds_.find(visualId);
    if (v == visualKitSounds_.end()) return nullptr;
    const uint32_t sound = v->second[size_t(slot)];
    const auto p = sound ? soundEntryPaths_.find(sound) : soundEntryPaths_.end();
    return p == soundEntryPaths_.end() || p->second.empty() ? nullptr : &p->second;
}

void SpellSoundManager::playPrecast(MagicSchool school, SpellPower power, uint32_t visualId) {
    if (const auto* paths = visualKitSoundPaths(visualId, KitSlot::Precast)) {
        stopPrecast();
        std::uniform_int_distribution<size_t> pick(0, paths->size() - 1);
        activePrecastId_ = AudioEngine::instance().playSound2DStoppable((*paths)[pick(gen)], 0.75f * volumeScale_);
        if (activePrecastId_) return;
    }
    // A known visual whose precast kit is silent stays silent; an unknown one keeps the school library.
    if (visualId && visualKitSounds_.count(visualId)) { stopPrecast(); return; }
    playPrecast(school, power);
}

void SpellSoundManager::playCast(MagicSchool school, uint32_t visualId) {
    stopPrecast();
    if (const auto* paths = visualKitSoundPaths(visualId, KitSlot::Cast)) {
        std::uniform_int_distribution<size_t> pick(0, paths->size() - 1);
        if (AudioEngine::instance().playSound2D((*paths)[pick(gen)], 0.8f * volumeScale_)) return;
    }
    // A known visual whose cast kit is silent (Flash Heal) stays silent at the cast, as the client is.
    if (visualId && visualKitSounds_.count(visualId)) return;
    playCast(school);
}

void SpellSoundManager::playImpact(MagicSchool school, SpellPower power, uint32_t visualId) {
    if (const auto* paths = visualKitSoundPaths(visualId, KitSlot::Impact)) {
        std::uniform_int_distribution<size_t> pick(0, paths->size() - 1);
        if (AudioEngine::instance().playSound2D((*paths)[pick(gen)], 0.8f * volumeScale_)) return;
    }
    if (visualId && visualKitSounds_.count(visualId)) return; // the original visual has no impact sound
    playImpact(school, power);
}

void SpellSoundManager::playPrecast(MagicSchool school, SpellPower power) {
    const std::vector<SpellSample>* library = nullptr;

    switch (school) {
        case MagicSchool::FIRE:
            library = (power == SpellPower::LOW) ? &precastFireLowSounds_ :
                     (power == SpellPower::MEDIUM) ? &precastFireMediumSounds_ :
                     &precastFireHighSounds_;
            break;
        case MagicSchool::FROST:
            library = (power == SpellPower::LOW) ? &precastFrostLowSounds_ :
                     (power == SpellPower::MEDIUM) ? &precastFrostMediumSounds_ :
                     &precastFrostHighSounds_;
            break;
        case MagicSchool::HOLY:
            library = (power == SpellPower::LOW) ? &precastHolyLowSounds_ :
                     (power == SpellPower::MEDIUM) ? &precastHolyMediumSounds_ :
                     &precastHolyHighSounds_;
            break;
        case MagicSchool::NATURE:
            library = (power == SpellPower::LOW) ? &precastNatureLowSounds_ :
                     (power == SpellPower::MEDIUM) ? &precastNatureMediumSounds_ :
                     &precastNatureHighSounds_;
            break;
        case MagicSchool::SHADOW:
            library = (power == SpellPower::LOW) ? &precastShadowLowSounds_ :
                     (power == SpellPower::MEDIUM) ? &precastShadowMediumSounds_ :
                     &precastShadowHighSounds_;
            break;
        case MagicSchool::ARCANE:
            library = &precastArcaneSounds_;
            break;
        default:
            return;
    }

    if (library && !library->empty() && (*library)[0].loaded) {
        stopPrecast();  // Stop any previous precast still playing
        float volume = 0.75f * volumeScale_;
        activePrecastId_ = AudioEngine::instance().playSound2DStoppable(samplePlaybackSource((*library)[0]), volume);
    }
}

void SpellSoundManager::stopPrecast() {
    if (activePrecastId_ != 0) {
        AudioEngine::instance().stopSound(activePrecastId_);
        activePrecastId_ = 0;
    }
}

void SpellSoundManager::playCast(MagicSchool school) {
    stopPrecast();  // Ensure precast doesn't overlap the cast sound
    switch (school) {
        case MagicSchool::FIRE:
            playSound(castFireSounds_);
            break;
        case MagicSchool::FROST:
            playSound(castFrostSounds_);
            break;
        case MagicSchool::HOLY:
            playSound(castHolySounds_);
            break;
        case MagicSchool::NATURE:
            playSound(castNatureSounds_);
            break;
        case MagicSchool::SHADOW:
            playSound(castShadowSounds_);
            break;
        default:
            break;
    }
}

void SpellSoundManager::playImpact(MagicSchool school, SpellPower power) {
    switch (school) {
        case MagicSchool::FIRE:
            playRandomSound(impactFireballSounds_);
            break;
        case MagicSchool::FROST:
            playRandomSound(impactBlizzardSounds_);
            break;
        case MagicSchool::HOLY:
            if (power == SpellPower::LOW) {
                playSound(impactHolySounds_);  // Use first (low)
            } else if (power == SpellPower::MEDIUM && impactHolySounds_.size() > 1) {
                playSound({impactHolySounds_[1]});
            } else if (power == SpellPower::HIGH && impactHolySounds_.size() > 2) {
                playSound({impactHolySounds_[2]});
            }
            break;
        case MagicSchool::ARCANE:
            playRandomSound(impactArcaneMissileSounds_);
            break;
        default:
            break;
    }
}
} // namespace audio
} // namespace wowee
