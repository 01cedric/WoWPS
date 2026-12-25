#pragma once
// consoleport_bridge.hpp - the client's built-in pad mapper for ConsolePortLK.
//
// 3.3.5a has no gamepad API. On a PC, ConsolePort (github.com/leoaviana/
// ConsolePortLK) is driven by an external mapper - WoWmapper / WoWpadX - that
// turns every pad button into a keypress; the addon declares one binding slot
// per button in ConsolePort/Bindings.xml (CP_R_DOWN, CP_L_UP, CP_T1, ...), the
// player "calibrates" each slot to the mapper's key, and the addon then lays its
// controller layout over those keys with SHIFT-/CTRL-/CTRL-SHIFT- override
// bindings (ConsolePort/Config/Binds.lua LoadBindingSet, Controllers/PS4/PS4.lua).
//
// This is the same mapper, built in: while ConsolePort is loaded the pad layer
// (platform/ps4/input_ps4.cpp, external-mapper mode) presses exactly the keys
// below, L1/L2 hold shift/control, L3/R3 are the mouse buttons, the left stick
// walks with the movement keys and the right stick moves the mouse - the camera
// while mouse-look is on, the cursor otherwise. seedLua() binds every slot to
// its key before ConsolePort's first file runs, so nothing needs calibrating.
//
// The key choice is WoWpadX's default (WoWpadX/KeybindDefaults.h, style 0: face
// buttons F9-F12, D-pad F1-F4, R1/R2 F7/F8, L1 shift, L2 control, Back F5,
// Start F6, Guide numpad-multiply). A DualShock 4 has neither a Share bit nor a
// PS button the title can read (OrbisPadButton carries no bit for either), so
// the touchpad click stands in for both, split as WoWpadX splits it in its
// touchpad "binds" mode: the left half is Back (CP_X_LEFT), the right half the
// centre button (CP_X_CENTER). Options is Start (CP_X_RIGHT).
//
// Pure and SDK-free, so tools/tests/consoleport_bridge_test.cpp checks it
// off-console; the bit values are OrbisPadButton's, asserted where both meet.

#include <cstdint>
#include <string>
#include <string_view>

namespace wowee::addons::consoleport {

// OrbisPadButton values (the console's <orbis/Pad.h>).
inline constexpr uint32_t kPadL3 = 0x0002, kPadR3 = 0x0004, kPadOptions = 0x0008;
inline constexpr uint32_t kPadUp = 0x0010, kPadRight = 0x0020, kPadDown = 0x0040, kPadLeft = 0x0080;
inline constexpr uint32_t kPadL2 = 0x0100, kPadR2 = 0x0200, kPadL1 = 0x0400, kPadR1 = 0x0800;
inline constexpr uint32_t kPadTriangle = 0x1000, kPadCircle = 0x2000, kPadCross = 0x4000, kPadSquare = 0x8000;
inline constexpr uint32_t kPadTouchPad = 0x100000;
// The two halves of a touchpad click: not pad bits, assigned by splitTouchPad.
inline constexpr uint32_t kTouchLeftHalf = 0x01000000, kTouchRightHalf = 0x02000000;

struct PadKey {
    uint32_t button;   ///< a pad bit, or one of the touchpad halves
    const char* slot;  ///< ConsolePort's binding slot (Bindings.xml)
    const char* key;   ///< the key the mapper presses (WoW's spelling)
    const char* note;
};

inline constexpr PadKey kPadKeys[] = {
    {kPadTriangle,    "CP_R_UP",     "F9",  "Triangle"},
    {kPadCircle,      "CP_R_RIGHT",  "F10", "Circle"},
    {kPadCross,       "CP_R_DOWN",   "F11", "Cross"},
    {kPadSquare,      "CP_R_LEFT",   "F12", "Square"},
    {kPadUp,          "CP_L_UP",     "F1",  "D-pad up"},
    {kPadRight,       "CP_L_RIGHT",  "F2",  "D-pad right"},
    {kPadDown,        "CP_L_DOWN",   "F3",  "D-pad down"},
    {kPadLeft,        "CP_L_LEFT",   "F4",  "D-pad left"},
    {kPadR1,          "CP_T1",       "F7",  "R1"},
    {kPadR2,          "CP_T2",       "F8",  "R2"},
    {kTouchLeftHalf,  "CP_X_LEFT",   "F5",  "touchpad click, left half (Share/Back)"},
    {kPadOptions,     "CP_X_RIGHT",  "F6",  "Options (Start)"},
    {kTouchRightHalf, "CP_X_CENTER", "NUMPADMULTIPLY", "touchpad click, right half (PS/Guide)"},
};

/// The modifiers: L1 holds shift and L2 control (ConsolePort's M1 and M2,
/// Settings CP_M1 = CP_TL1, CP_M2 = CP_TL2 in Controllers/PS4/PS4.lua).
inline constexpr uint32_t kShiftButton = kPadL1, kCtrlButton = kPadL2;
/// The stick clicks are the mouse buttons (Config/Binds.lua mouseBindings:
/// CP_T_L3 = BUTTON1, CP_T_R3 = BUTTON2).
inline constexpr uint32_t kLeftMouseButton = kPadL3, kRightMouseButton = kPadR3;

/// Replace the touchpad's click bit with the half it was pressed on.
/// `touchX` is the first finger's position across the pad, 0..1, negative
/// when the pad reported no finger (the click is then the centre button).
inline uint32_t splitTouchPad(uint32_t buttons, float touchX) {
    if (!(buttons & kPadTouchPad)) return buttons;
    buttons &= ~kPadTouchPad;
    return buttons | ((touchX >= 0.0f && touchX < 0.5f) ? kTouchLeftHalf : kTouchRightHalf);
}

/// The key a pad button (or touchpad half) presses, or nullptr.
inline const char* keyForButton(uint32_t button) {
    for (const auto& k : kPadKeys) if (k.button == button) return k.key;
    return nullptr;
}

/// The binding a pad press reaches with the modifiers held: "CTRL-SHIFT-F11"
/// for Cross with L1 and L2. Empty for a button the mapper does not press.
inline std::string chordFor(uint32_t button, uint32_t held) {
    const char* key = keyForButton(button);
    if (!key) return {};
    std::string chord;
    if (held & kCtrlButton) chord += "CTRL-";
    if (held & kShiftButton) chord += "SHIFT-";
    return chord + key;
}

/// SDL's scancode (the USB HID usage SDL uses) for a key by WoW's name, or 0.
/// Covers the mapper's keys and the keys the client polls for the commands it
/// performs itself (lua_action_api.cpp kClientDefaultKeys).
inline int scancodeForWowKey(std::string_view key) {
    if (key.size() == 1) {
        const char c = key[0];
        if (c >= 'A' && c <= 'Z') return 4 + (c - 'A');
        if (c >= '1' && c <= '9') return 30 + (c - '1');
        if (c == '0') return 39;
        if (c == '-') return 45;
        if (c == '=') return 46;
        if (c == '/') return 56;
        return 0;
    }
    if (key.size() >= 2 && key[0] == 'F' && key.size() <= 3) {
        int n = 0;
        for (char c : key.substr(1)) { if (c < '0' || c > '9') return 0; n = n * 10 + (c - '0'); }
        return (n >= 1 && n <= 12) ? 58 + (n - 1) : 0;
    }
    static constexpr struct { std::string_view name; int scancode; } kNamed[] = {
        {"ENTER", 40}, {"ESCAPE", 41}, {"BACKSPACE", 42}, {"TAB", 43}, {"SPACE", 44},
        {"PRINTSCREEN", 70}, {"RIGHT", 79}, {"LEFT", 80}, {"DOWN", 81}, {"UP", 82},
        {"NUMLOCK", 83}, {"NUMPADDIVIDE", 84}, {"NUMPADMULTIPLY", 85}, {"NUMPADMINUS", 86},
        {"NUMPADPLUS", 87}, {"NUMPAD0", 98}, {"LSHIFT", 225}, {"LCTRL", 224},
    };
    for (const auto& n : kNamed) if (n.name == key) return n.scancode;
    return 0;
}

/// Lua run before ConsolePort's first file: what WoWmapper would have exported
/// (the `WoWmapper` table Init/Init.lua reads: Keys = slot -> key, Settings =
/// controller settings) and the calibration itself - each slot bound to its
/// key, as ConsolePort's own calibration wizard would bind it
/// (Config/Splash.lua: SetBinding(key, slot)). The mapper's keys are fixed, so
/// the seed runs on every load; a slot already on its key is left as it is.
inline std::string seedLua() {
    std::string keys, settings;
    for (const auto& k : kPadKeys) keys += std::string("  ") + k.slot + " = '" + k.key + "',\n";
    return
        "WoWmapper = WoWmapper or {}\n"
        "WoWmapper.Keys = {\n" + keys + "}\n"
        "WoWmapper.Settings = {\n"
        "  id = 'wowee-ps4-builtin-1', type = 'PS4',\n"
        "  CP_M1 = 'CP_TL1', CP_M2 = 'CP_TL2', CP_T1 = 'CP_TR1', CP_T2 = 'CP_TR2',\n"
        "  skipGuideBtn = false,\n"
        "}\n"
        "for slot, key in pairs(WoWmapper.Keys) do\n"
        "  if GetBindingAction(key) ~= slot then SetBinding(key, slot) end\n"
        "end\n";
}

}  // namespace wowee::addons::consoleport
