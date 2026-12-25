#pragma once
// The two pad lanes over the original interface's bars, in one place so the input bridge
// (src/addons/local_framexml_input.cpp) and the binding reach table (ui/pad_binding_reach.hpp)
// cannot disagree about what L1/R1 and L2/R2 walk.
//
//   L1 / R1  the action buttons of the five bars, Square presses the selected one
//   L2 / R2  the micro menu and the bag bar, Square clicks the selected one

#include <string_view>

namespace wowee::ui {

/// Bar button name prefixes the action lane walks, each with buttons 1..12.
inline constexpr std::string_view kPadActionLanePrefixes[] = {
    "ActionButton", "MultiBarBottomLeftButton", "MultiBarBottomRightButton",
    "MultiBarRightButton", "MultiBarLeftButton",
};

/// The buttons the menu lane walks (sorted left to right on screen at run time).
inline constexpr std::string_view kPadMenuLaneButtons[] = {
    "CharacterMicroButton", "SpellbookMicroButton", "TalentMicroButton",
    "AchievementMicroButton", "QuestLogMicroButton", "SocialsMicroButton", "PVPMicroButton",
    "LFDMicroButton", "MainMenuMicroButton", "HelpMicroButton", "MainMenuBarBackpackButton",
    "CharacterBag0Slot", "CharacterBag1Slot", "CharacterBag2Slot", "CharacterBag3Slot",
};

} // namespace wowee::ui
