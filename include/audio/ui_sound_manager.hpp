#pragma once
#include <chrono>

#include <unordered_map>
#include <vector>
#include <memory>
#include <string>
#include <cstdint>

namespace wowee {
namespace pipeline {
class AssetManager;
}

namespace audio {

class UiSoundManager {
public:
    UiSoundManager() = default;
    ~UiSoundManager() = default;

    // Initialization
    bool initialize(pipeline::AssetManager* assets);
    void shutdown();

    /// Play a sound by the name FrameXML asks for - PlaySound("igQuestFailed")
    /// and its sixty-seven siblings.
    ///
    /// Resolved through SoundEntries.dbc, which is where those names come
    /// from: the interface is naming a row, and the row names the files. That
    /// is the real sound rather than the nearest one this client had already
    /// loaded, and it covers every name rather than the forty-four somebody
    /// mapped by hand.
    ///
    /// False when the name is not in the table or its file will not load, so
    /// the caller can fall back rather than going silent.
    bool playByName(const std::string& soundName);

    /// Play a sound by path, which is what PlaySoundFile takes. Cached the
    /// same way and by the same store: a path and a name are both just keys,
    /// and nothing can be both.
    bool playFile(const std::string& path);

    /// 4.1618 Play a sound by its SoundEntries.dbc row id - PlaySound(856) and
    /// every other numeric id the interface or an addon hands it. The row's
    /// name is looked up and played as playByName plays it, so an id and its
    /// name sound the same. False when the id is not in the table.
    bool playById(uint32_t soundId);

    /// 4.1868 UISoundLookups: the names the original client's own code plays its interface sounds by
    /// (LEVELUP, TELLMESSAGE, NEWTAXIPATH, MINIMAPZOOMIN, ...), each naming a SoundEntries row. False
    /// when the name is not listed or its files do not load.
    bool playUiLookup(std::string_view lookupName);
    /// New flight path learned (SMSG_NEW_TAXI_PATH): UISoundLookups NEWTAXIPATH.
    void playNewTaxiPath();

    /// 4.1645 The character's spoken error line (VocalUISounds.dbc) for one
    /// VocalUIEnum, in the voice of this race and gender. False when the race
    /// has no line for it. Throttled: the client does not repeat a voice while
    /// the previous one is still speaking.
    /// 4.1894 soundFilterId: the SoundFilter chain a death knight speaker's voice goes through (0 = none).
    bool playVocalError(int vocalEnum, uint8_t race, bool female, uint32_t soundFilterId = 0);

    /// 4.1645 The sound a text emote makes for a speaker of this race and
    /// gender (EmotesTextSound.dbc - /cheer, /laugh, /roar and the rest).
    bool playTextEmoteSound(uint32_t textEmoteId, uint8_t race, bool female, uint32_t soundFilterId = 0);
    /// 4.1894 the cursor sound of an item: ItemDisplayInfo field 12 GroupSoundIndex -> ItemGroupSounds
    /// (1 pick-up, 2 put-down), the client's per-material clink, cloth rustle or gem tick.
    bool playItemGroupSound(uint32_t displayId, bool putDown);
    /// The SoundEntries id that would play (0 when none); answers without the audio engine.
    uint32_t itemGroupSoundId(uint32_t displayId, bool putDown);

    // Volume control
    void setVolumeScale(float scale);
    [[nodiscard]] float getVolumeScale() const { return volumeScale_; }

    // Window sounds
    void playBagOpen();
    void playBagClose();
    void playQuestLogOpen();
    void playQuestLogClose();
    void playCharacterSheetOpen();
    void playCharacterSheetClose();
    void playGuildBankOpen();
    void playGuildBankClose();
    void playAuctionHouseOpen();
    void playAuctionHouseClose();

    // Button sounds
    void playButtonClick();
    void playMenuButtonClick();

    // Quest sounds
    void playQuestActivate();
    void playQuestComplete();
    void playQuestFailed();
    void playQuestUpdate();
    void playFishingBite();

    // Loot sounds
    void playLootCoinSmall();
    void playLootCoinLarge();
    void playLootItem();

    // Item sounds
    void playDropOnGround();
    void playPickupBag();
    /// Picking an item up sounds like the thing it is - cloth, food or a gem.
    /// Chosen by item class; anything else keeps the bag rustle.
    void playPickupBook();

    // Eating/drinking
    void playEating();
    void playDrinking();

    // Level up
    void playLevelUp();

    // Achievement
    void playAchievementAlert();

    // Error/feedback
    void playError();
    void playTargetSelect();
    void playTargetDeselect();

    // Chat notifications
    void playWhisperReceived();
    void playMailReceived();

    // Minimap ping
    void playMinimapPing();

private:
    uint32_t voiceFilter_ = 0;   // 4.1894 the SoundFilter of the line playByName is playing
    bool itemSoundTablesBuilt_ = false;
    std::unordered_map<uint32_t, uint32_t> displayGroupSound_;                    // display -> group
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> itemGroupSounds_; // group -> (pick up, put down)

    std::chrono::steady_clock::time_point lastLevelUpAt_{};
    struct UISample {
        std::string path;
        std::vector<uint8_t> data;
        bool loaded;
    };

    // Sound libraries
    std::vector<UISample> bagOpenSounds_;
    std::vector<UISample> bagCloseSounds_;
    std::vector<UISample> questLogOpenSounds_;
    std::vector<UISample> questLogCloseSounds_;
    std::vector<UISample> characterSheetOpenSounds_;
    std::vector<UISample> characterSheetCloseSounds_;
    std::vector<UISample> auctionOpenSounds_;
    std::vector<UISample> auctionCloseSounds_;
    std::vector<UISample> guildBankOpenSounds_;
    std::vector<UISample> guildBankCloseSounds_;

    std::vector<UISample> buttonClickSounds_;
    std::vector<UISample> menuButtonSounds_;

    std::vector<UISample> questActivateSounds_;
    std::vector<UISample> questCompleteSounds_;
    std::vector<UISample> questFailedSounds_;
    std::vector<UISample> questUpdateSounds_;
    std::vector<UISample> fishingBiteSounds_;

    std::vector<UISample> lootCoinSmallSounds_;
    std::vector<UISample> lootCoinLargeSounds_;
    std::vector<UISample> lootItemSounds_;

    std::vector<UISample> dropSounds_;
    std::vector<UISample> pickupBagSounds_;
    std::vector<UISample> pickupBookSounds_;

    std::vector<UISample> eatingSounds_;
    std::vector<UISample> drinkingSounds_;

    std::vector<UISample> levelUpSounds_;
    std::vector<UISample> achievementSounds_;

    std::vector<UISample> errorSounds_;
    std::vector<UISample> selectTargetSounds_;
    std::vector<UISample> deselectTargetSounds_;
    std::vector<UISample> whisperSounds_;
    std::vector<UISample> mailSounds_;
    std::vector<UISample> minimapPingSounds_;

    // State tracking
    float volumeScale_ = 1.0f;
    bool initialized_ = false;

    // Helper methods
    bool loadSound(const std::string& path, UISample& sample, pipeline::AssetManager* assets);
    /// SoundEntries rows by upper-cased name, built on the first playByName.
    /// Empty after a build that found no table, which is also how the build is
    /// stopped from being attempted on every click.
    void ensureSoundEntriesLoaded();
    bool soundEntriesBuilt_ = false;
    std::unordered_map<std::string, std::vector<std::string>> soundPathsByName_;
    /// 4.1618 Row id to upper-cased name, filled by the same build.
    std::unordered_map<uint32_t, std::string> soundNameById_;
    /// 4.1868 UISoundLookups name (upper-cased) -> SoundEntries id, built with the entries.
    std::unordered_map<std::string, uint32_t> uiLookupIds_;
    /// Samples loaded on demand by name. Kept because a UI sound is played
    /// again and again, and reading it from the archive each time is the one
    /// cost this has that the preloaded libraries do not.
    std::unordered_map<std::string, UISample> namedSamples_;
    pipeline::AssetManager* assets_ = nullptr;
    void playSound(const std::vector<UISample>& library);
    /// 4.1645 VocalUISounds by (enum << 8 | race) -> {male, female} sound ids,
    /// and EmotesTextSound by (emote << 16 | race << 1 | female) -> sound id;
    /// both read once, on first use.
    void ensureVoiceTablesLoaded();
    bool voiceTablesBuilt_ = false;
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> vocalErrorSounds_;
    std::unordered_map<uint64_t, uint32_t> textEmoteSounds_;
    double lastVocalErrorTime_ = -100.0;
};

} // namespace audio
} // namespace wowee
