#pragma once
// How each key binding command of the 3.3.5a interface (FrameXML Bindings.xml) is reached
// from the PS4 pad while the original interface is up in the world - the mode the console runs in,
// where padLayerFor answers the Base layer only and the shoulders walk the bars.
//
// Routes:
//   Direct     a Base-layer row of kBindings (platform/ps4/input_ps4.hpp) sends the command's key
//   Stick      the left stick walks and strafes; the right stick looks (pitch and turn)
//   Bridge     the original-interface pad bridge (src/addons/local_framexml_input.cpp) does it
//   ActionLane L1/R1 select the bar button, Square presses it (ui/pad_lanes.hpp)
//   MenuLane   L2/R2 select the micro or bag button, Square clicks it (ui/pad_lanes.hpp)
//   Panel      a control inside a panel the pad walks (kPadPanels): a tab, a checkbox, a slider
//   Pointer    R3 puts the right stick on the cursor; Cross clicks, Circle right-clicks the frame
//   Wheel      L2+R2 held opens the binding wheel (ui/pad_binding_wheel.hpp); a D-pad or face
//              button runs the command through RunBinding. `detail` is the command a slot of the
//              default layout runs (the layout is the user's to change)
//   Removed    the feature is not in this client (voice chat), so there is nothing to reach
//   None       no pad route; the reason is given
//
// `detail` names the frame, key or reason; '#' stands for the index of a numbered family.
// The command names are written down from the 3.3.5a Bindings.xml, which is the user's client data
// and not in this repository - tools/tests/pad_binding_reach_test.cpp checks every claim it can
// against the code (the pad rows, the lanes, the pad panels, the bridge).

#include <cstdint>
#include <string>
#include <string_view>

namespace wowee::ui {

enum class PadReach : uint8_t { Direct, Stick, Bridge, ActionLane, MenuLane, Panel, Pointer, Wheel, Removed, None };

struct PadBindingReach {
    const char* command;   ///< the Bindings.xml name; with count > 0, the prefix of a numbered family
    int count;             ///< 0 for one command; N for command1..commandN
    PadReach route;
    const char* detail;    ///< frame / key / reason; '#' is the family index
    const char* suffix = "";  ///< for families named PREFIX#SUFFIX (MULTIACTIONBAR1BUTTON#)
};

inline constexpr PadBindingReach kPadBindingReach[] = {
    // ---- movement
    {"MOVEFORWARD", 0, PadReach::Stick, "left stick"},
    {"MOVEBACKWARD", 0, PadReach::Stick, "left stick"},
    {"STRAFELEFT", 0, PadReach::Stick, "left stick"},
    {"STRAFERIGHT", 0, PadReach::Stick, "left stick"},
    {"TURNLEFT", 0, PadReach::Direct, "A"},
    {"TURNRIGHT", 0, PadReach::Direct, "D"},
    {"PITCHUP", 0, PadReach::Stick, "right stick (look)"},
    {"PITCHDOWN", 0, PadReach::Stick, "right stick (look)"},
    {"JUMP", 0, PadReach::Direct, "SPACE"},
    {"TOGGLEAUTORUN", 0, PadReach::Direct, "NUMLOCK"},
    {"SITORSTAND", 0, PadReach::Wheel, "SITORSTAND"},
    {"TOGGLESHEATH", 0, PadReach::Wheel, "TOGGLESHEATH"},
    {"TOGGLERUN", 0, PadReach::Wheel, "TOGGLERUN"},
    {"FOLLOWTARGET", 0, PadReach::Pointer, "TargetFrame (its menu: Follow)"},
    // ---- chat
    {"OPENCHAT", 0, PadReach::Pointer, "ChatFrame1EditBox"},
    {"OPENCHATSLASH", 0, PadReach::Pointer, "ChatFrame1EditBox (then the keyboard's /)"},
    {"REPLY", 0, PadReach::Wheel, "REPLY"},
    {"REPLY2", 0, PadReach::Wheel, "REPLY2"},
    {"CHATPAGEUP", 0, PadReach::Pointer, "ChatFrame1UpButton"},
    {"CHATPAGEDOWN", 0, PadReach::Pointer, "ChatFrame1DownButton"},
    {"CHATBOTTOM", 0, PadReach::Pointer, "ChatFrame1BottomButton"},
    {"COMBATLOGPAGEUP", 0, PadReach::Pointer, "ChatFrame2UpButton"},
    {"COMBATLOGPAGEDOWN", 0, PadReach::Pointer, "ChatFrame2DownButton"},
    {"COMBATLOGBOTTOM", 0, PadReach::Pointer, "ChatFrame2BottomButton"},
    // ---- action bars
    {"ACTIONBUTTON", 12, PadReach::ActionLane, "ActionButton#"},
    {"MULTIACTIONBAR1BUTTON", 12, PadReach::ActionLane, "MultiBarBottomLeftButton#"},
    {"MULTIACTIONBAR2BUTTON", 12, PadReach::ActionLane, "MultiBarBottomRightButton#"},
    {"MULTIACTIONBAR3BUTTON", 12, PadReach::ActionLane, "MultiBarRightButton#"},
    {"MULTIACTIONBAR4BUTTON", 12, PadReach::ActionLane, "MultiBarLeftButton#"},
    {"SHAPESHIFTBUTTON", 10, PadReach::Pointer, "ShapeshiftButton#"},
    {"BONUSACTIONBUTTON", 10, PadReach::Pointer, "BonusActionButton#"},
    {"ACTIONPAGE", 6, PadReach::Pointer, "ActionBarUpButton / ActionBarDownButton (page #)"},
    {"PREVIOUSACTIONPAGE", 0, PadReach::Pointer, "ActionBarDownButton"},
    {"NEXTACTIONPAGE", 0, PadReach::Pointer, "ActionBarUpButton"},
    {"TOGGLEACTIONBARLOCK", 0, PadReach::Panel, "InterfaceOptionsFrame"},
    {"TOGGLEAUTOSELFCAST", 0, PadReach::Panel, "InterfaceOptionsFrame"},
    // ---- targeting
    {"TARGETNEARESTENEMY", 0, PadReach::Bridge, "[PAD_TARGET]"},
    {"TARGETPREVIOUSENEMY", 0, PadReach::Pointer, "WorldFrame (click the unit)"},
    {"TARGETNEARESTENEMYPLAYER", 0, PadReach::Pointer, "WorldFrame (click the player)"},
    {"TARGETPREVIOUSENEMYPLAYER", 0, PadReach::Pointer, "WorldFrame (click the player)"},
    {"TARGETNEARESTFRIEND", 0, PadReach::Pointer, "WorldFrame (click the unit)"},
    {"TARGETPREVIOUSFRIEND", 0, PadReach::Pointer, "WorldFrame (click the unit)"},
    {"TARGETNEARESTFRIENDPLAYER", 0, PadReach::Pointer, "WorldFrame (click the player)"},
    {"TARGETPREVIOUSFRIENDPLAYER", 0, PadReach::Pointer, "WorldFrame (click the player)"},
    {"TARGETSELF", 0, PadReach::Pointer, "PlayerFrame"},
    {"TARGETPARTYMEMBER", 4, PadReach::Pointer, "PartyMemberFrame#"},
    {"TARGETPET", 0, PadReach::Pointer, "PetFrame"},
    {"TARGETPARTYPET", 4, PadReach::Pointer, "PartyMemberFrame#PetFrame"},
    {"TARGETLASTHOSTILE", 0, PadReach::Wheel, "TARGETLASTHOSTILE"},
    {"TARGETLASTTARGET", 0, PadReach::Wheel, "TARGETLASTTARGET"},
    {"TARGETMOUSEOVER", 0, PadReach::Pointer, "WorldFrame (the unit under the cursor)"},
    {"TARGETTALKER", 0, PadReach::Removed, "voice chat is not in this client"},
    {"TARGETFOCUS", 0, PadReach::Pointer, "FocusFrame"},
    {"FOCUSTARGET", 0, PadReach::Pointer, "TargetFrame (its menu: Set Focus)"},
    {"INTERACTMOUSEOVER", 0, PadReach::Direct, "right click"},
    {"INTERACTTARGET", 0, PadReach::Direct, "right click"},
    {"ASSISTTARGET", 0, PadReach::Pointer, "TargetFrameToT"},
    {"ATTACKTARGET", 0, PadReach::Direct, "right click"},
    {"STARTATTACK", 0, PadReach::Direct, "right click"},
    {"PETATTACK", 0, PadReach::Pointer, "PetActionButton1"},
    {"NAMEPLATES", 0, PadReach::Panel, "InterfaceOptionsFrame"},
    {"FRIENDNAMEPLATES", 0, PadReach::Panel, "InterfaceOptionsFrame"},
    {"ALLNAMEPLATES", 0, PadReach::Panel, "InterfaceOptionsFrame"},
    {"RAIDTARGET", 8, PadReach::Pointer, "TargetFrame (its menu: Raid Target Icon)"},
    {"RAIDTARGETNONE", 0, PadReach::Pointer, "TargetFrame (its menu: Raid Target Icon)"},
    // ---- interface panels
    {"TOGGLEGAMEMENU", 0, PadReach::Direct, "ESCAPE"},
    {"TOGGLECHARACTER0", 0, PadReach::MenuLane, "CharacterMicroButton"},
    {"TOGGLECHARACTER1", 0, PadReach::Panel, "CharacterFrame"},
    {"TOGGLECHARACTER2", 0, PadReach::Panel, "CharacterFrame"},
    {"TOGGLECHARACTER3", 0, PadReach::Panel, "CharacterFrame"},
    {"TOGGLECHARACTER4", 0, PadReach::MenuLane, "PVPMicroButton"},
    {"TOGGLECURRENCY", 0, PadReach::Panel, "CharacterFrame"},
    {"TOGGLESPELLBOOK", 0, PadReach::MenuLane, "SpellbookMicroButton"},
    {"TOGGLEPETBOOK", 0, PadReach::Panel, "SpellBookFrame"},
    {"TOGGLETALENTS", 0, PadReach::MenuLane, "TalentMicroButton"},
    {"TOGGLEACHIEVEMENT", 0, PadReach::MenuLane, "AchievementMicroButton"},
    {"TOGGLESTATISTICS", 0, PadReach::Panel, "AchievementFrame"},
    {"TOGGLEQUESTLOG", 0, PadReach::MenuLane, "QuestLogMicroButton"},
    {"TOGGLESOCIAL", 0, PadReach::MenuLane, "SocialsMicroButton"},
    {"TOGGLEFRIENDSTAB", 0, PadReach::Panel, "FriendsFrame"},
    {"TOGGLEWHOTAB", 0, PadReach::Panel, "FriendsFrame"},
    {"TOGGLECHATTAB", 0, PadReach::Panel, "FriendsFrame"},
    {"TOGGLERAIDTAB", 0, PadReach::Panel, "FriendsFrame"},
    {"TOGGLEGUILDTAB", 0, PadReach::Panel, "FriendsFrame"},
    {"TOGGLECHANNELPULLOUT", 0, PadReach::Panel, "FriendsFrame"},
    {"TOGGLELFGPARENT", 0, PadReach::MenuLane, "LFDMicroButton"},
    {"TOGGLELFRPARENT", 0, PadReach::Panel, "FriendsFrame"},
    {"TOGGLEBACKPACK", 0, PadReach::MenuLane, "MainMenuBarBackpackButton"},
    {"TOGGLEBAG1", 0, PadReach::MenuLane, "CharacterBag0Slot"},
    {"TOGGLEBAG2", 0, PadReach::MenuLane, "CharacterBag1Slot"},
    {"TOGGLEBAG3", 0, PadReach::MenuLane, "CharacterBag2Slot"},
    {"TOGGLEBAG4", 0, PadReach::MenuLane, "CharacterBag3Slot"},
    {"OPENALLBAGS", 0, PadReach::Wheel, "OPENALLBAGS"},
    {"TOGGLEKEYRING", 0, PadReach::Pointer, "KeyRingButton"},
    {"TOGGLEWORLDMAP", 0, PadReach::Bridge, "kPadWorldMapButton"},
    {"TOGGLEWORLDMAPSIZE", 0, PadReach::Panel, "WorldMapFrame"},
    {"TOGGLEBATTLEFIELDMINIMAP", 0, PadReach::Wheel, "TOGGLEBATTLEFIELDMINIMAP"},
    {"TOGGLEMINIMAP", 0, PadReach::Wheel, "TOGGLEMINIMAP"},
    {"TOGGLEMINIMAPROTATION", 0, PadReach::Panel, "InterfaceOptionsFrame"},
    {"MINIMAPZOOMIN", 0, PadReach::Pointer, "MinimapZoomIn"},
    {"MINIMAPZOOMOUT", 0, PadReach::Pointer, "MinimapZoomOut"},
    {"TOGGLECALENDAR", 0, PadReach::Pointer, "GameTimeFrame"},
    {"TOGGLEUI", 0, PadReach::Wheel, "TOGGLEUI"},
    // ---- misc
    {"SCREENSHOT", 0, PadReach::Wheel, "SCREENSHOT"},
    {"TOGGLEFPS", 0, PadReach::Wheel, "TOGGLEFPS"},
    {"TOGGLESOUND", 0, PadReach::Panel, "AudioOptionsFrame"},
    {"TOGGLEMUSIC", 0, PadReach::Panel, "AudioOptionsFrame"},
    {"MASTERVOLUMEUP", 0, PadReach::Panel, "AudioOptionsFrame"},
    {"MASTERVOLUMEDOWN", 0, PadReach::Panel, "AudioOptionsFrame"},
    {"TOGGLEWINDOWED", 0, PadReach::Panel, "VideoOptionsFrame"},
    {"ITEMCOMPARISONCYCLING", 0, PadReach::Wheel, "ITEMCOMPARISONCYCLING"},
    {"PUSHTOTALK", 0, PadReach::Removed, "voice chat is not in this client"},
    {"TOGGLESELFMUTE", 0, PadReach::Removed, "voice chat is not in this client"},
    // ---- camera
    {"CAMERAZOOMIN", 0, PadReach::Direct, "wheel up"},
    {"CAMERAZOOMOUT", 0, PadReach::Direct, "wheel down"},
    {"NEXTVIEW", 0, PadReach::Wheel, "NEXTVIEW"},
    {"PREVVIEW", 0, PadReach::Wheel, "PREVVIEW"},
    {"SETVIEW", 5, PadReach::Wheel, "SETVIEW#"},
    {"SAVEVIEW", 5, PadReach::Wheel, "SAVEVIEW#"},
    {"RESETVIEW", 5, PadReach::Wheel, "RESETVIEW#"},
    {"FLIPCAMERAYAW", 0, PadReach::Wheel, "FLIPCAMERAYAW"},
    {"MOVEANDSTEER", 0, PadReach::Stick, "left stick with the right stick looking"},
    {"CAMERAORSELECTORMOVE", 0, PadReach::Direct, "left click"},
    {"TURNORACTION", 0, PadReach::Direct, "right click"},
    // ---- vehicles
    {"VEHICLEEXIT", 0, PadReach::Pointer, "VehicleMenuBarLeaveButton"},
    {"VEHICLEPREVSEAT", 0, PadReach::Pointer, "VehicleSeatIndicator (click the seat)"},
    {"VEHICLENEXTSEAT", 0, PadReach::Pointer, "VehicleSeatIndicator (click the seat)"},
    {"VEHICLEAIMUP", 0, PadReach::Pointer, "VehicleMenuBarPitchUpButton"},
    {"VEHICLEAIMDOWN", 0, PadReach::Pointer, "VehicleMenuBarPitchDownButton"},
    {"VEHICLEAIMINCREMENT", 0, PadReach::Pointer, "VehicleMenuBarPitchUpButton"},
    {"VEHICLEAIMDECREMENT", 0, PadReach::Pointer, "VehicleMenuBarPitchDownButton"},
};

/// The detail with '#' replaced by the index.
inline std::string padReachDetail(const PadBindingReach& r, int index) {
    std::string d = r.detail;
    for (size_t at = d.find('#'); at != std::string::npos; at = d.find('#', at + 1))
        d.replace(at, 1, std::to_string(index));
    return d;
}

} // namespace wowee::ui
