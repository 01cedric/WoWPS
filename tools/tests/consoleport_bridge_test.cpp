// The built-in mapper for ConsolePortLK (include/addons/consoleport_bridge.hpp), off-console with
// the pad stub: the pad bits are OrbisPadButton's, every ConsolePort PS4 slot has one distinct key,
// a press with L1/L2 held reaches the SHIFT-/CTRL- chord ConsolePort binds, the scancodes are SDL's,
// and the client's own pad mapping (kBindings, padLayerFor) - what runs without ConsolePort - is
// unchanged. With the fetched addon (tools/addons/fetch_consoleportlk.py) present, the slot list is
// also checked against its Controllers/PS4/PS4.lua and Bindings.xml.
#include "platform/ps4/input_ps4.hpp"
#include "addons/consoleport_bridge.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <string>

using namespace wowee;
namespace cp = wowee::addons::consoleport;
using platform::ps4::kBindings;
using platform::ps4::Layer;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) { std::printf("FAIL %s\n", what.c_str()); ++failures; }
}
std::string readFile(const std::string& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
}  // namespace

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";

    // 1. The bits.
    check(cp::kPadCross == ORBIS_PAD_BUTTON_CROSS && cp::kPadCircle == ORBIS_PAD_BUTTON_CIRCLE &&
          cp::kPadSquare == ORBIS_PAD_BUTTON_SQUARE && cp::kPadTriangle == ORBIS_PAD_BUTTON_TRIANGLE &&
          cp::kPadL1 == ORBIS_PAD_BUTTON_L1 && cp::kPadR1 == ORBIS_PAD_BUTTON_R1 &&
          cp::kPadL2 == ORBIS_PAD_BUTTON_L2 && cp::kPadR2 == ORBIS_PAD_BUTTON_R2 &&
          cp::kPadL3 == ORBIS_PAD_BUTTON_L3 && cp::kPadR3 == ORBIS_PAD_BUTTON_R3 &&
          cp::kPadUp == ORBIS_PAD_BUTTON_UP && cp::kPadDown == ORBIS_PAD_BUTTON_DOWN &&
          cp::kPadLeft == ORBIS_PAD_BUTTON_LEFT && cp::kPadRight == ORBIS_PAD_BUTTON_RIGHT &&
          cp::kPadOptions == ORBIS_PAD_BUTTON_OPTIONS && cp::kPadTouchPad == ORBIS_PAD_BUTTON_TOUCH_PAD,
          "consoleport_bridge.hpp pad bits are OrbisPadButton's");

    // 2. One distinct key per slot, every one a key SDL and the binding layer know.
    const std::set<std::string> expectedSlots = {
        "CP_R_UP", "CP_R_RIGHT", "CP_R_DOWN", "CP_R_LEFT", "CP_L_UP", "CP_L_RIGHT", "CP_L_DOWN",
        "CP_L_LEFT", "CP_T1", "CP_T2", "CP_X_LEFT", "CP_X_RIGHT", "CP_X_CENTER"};
    std::set<std::string> slots, keys;
    std::set<uint32_t> buttons;
    for (const auto& k : cp::kPadKeys) {
        slots.insert(k.slot);
        keys.insert(k.key);
        buttons.insert(k.button);
        check(cp::scancodeForWowKey(k.key) > 0, std::string("scancode for ") + k.key);
        check(k.button != cp::kShiftButton && k.button != cp::kCtrlButton,
              std::string(k.slot) + " is not on a modifier");
    }
    check(slots == expectedSlots, "the mapper covers exactly ConsolePort's calibrated PS4 slots");
    check(keys.size() == std::size(cp::kPadKeys) && buttons.size() == std::size(cp::kPadKeys),
          "one key and one button per slot");

    // 3. A press, with the modifiers held, reaches the chord ConsolePort binds (Config/Binds.lua
    // SetTempBinding: modifier .. GetBindingKey(slot), modifiers "SHIFT-", "CTRL-", "CTRL-SHIFT-").
    check(cp::chordFor(cp::kPadCross, cp::kPadCross) == "F11", "Cross -> F11 (CP_R_DOWN)");
    check(cp::chordFor(cp::kPadCross, cp::kPadCross | cp::kPadL1) == "SHIFT-F11", "L1+Cross -> SHIFT-F11");
    check(cp::chordFor(cp::kPadCross, cp::kPadCross | cp::kPadL2) == "CTRL-F11", "L2+Cross -> CTRL-F11");
    check(cp::chordFor(cp::kPadCross, cp::kPadCross | cp::kPadL1 | cp::kPadL2) == "CTRL-SHIFT-F11",
          "L1+L2+Cross -> CTRL-SHIFT-F11");
    check(cp::chordFor(cp::kPadR1, cp::kPadR1 | cp::kPadCross) == "F7", "R1 is CP_T1's own key, not a modifier");
    check(cp::chordFor(cp::kPadCross, cp::kPadR1 | cp::kPadCross) == "F11", "R1+Cross: Cross stays unmodified");
    check(cp::chordFor(cp::kPadSquare, cp::kPadSquare) == "F12" && cp::chordFor(cp::kPadTriangle, 0) == "F9" &&
          cp::chordFor(cp::kPadCircle, 0) == "F10" && cp::chordFor(cp::kPadR2, 0) == "F8" &&
          cp::chordFor(cp::kPadUp, 0) == "F1" && cp::chordFor(cp::kPadOptions, 0) == "F6",
          "face, trigger, D-pad and Options keys (WoWpadX default layout)");
    check(cp::chordFor(cp::kPadL1, cp::kPadL1).empty() && cp::chordFor(cp::kPadL3, cp::kPadL3).empty(),
          "the modifiers and the stick clicks press no key of their own");
    check(cp::splitTouchPad(cp::kPadTouchPad, 0.2f) == cp::kTouchLeftHalf &&
          cp::splitTouchPad(cp::kPadTouchPad, 0.8f) == cp::kTouchRightHalf &&
          cp::splitTouchPad(cp::kPadTouchPad, -1.0f) == cp::kTouchRightHalf &&
          cp::splitTouchPad(cp::kPadCross, 0.2f) == cp::kPadCross,
          "touchpad click: left half Back, right half (or no finger) the centre button");
    check(cp::chordFor(cp::splitTouchPad(cp::kPadTouchPad, 0.1f), 0) == "F5" &&
          cp::chordFor(cp::splitTouchPad(cp::kPadTouchPad, 0.9f), 0) == "NUMPADMULTIPLY",
          "touchpad halves -> F5 (CP_X_LEFT) and NUMPADMULTIPLY (CP_X_CENTER)");

    // 4. Scancodes are SDL's, for the mapper's keys and the client's own command keys.
    const struct { const char* key; SDL_Scancode sc; } scancodes[] = {
        {"F1", SDL_SCANCODE_F1}, {"F5", SDL_SCANCODE_F5}, {"F11", SDL_SCANCODE_F11}, {"F12", SDL_SCANCODE_F12},
        {"NUMPADMULTIPLY", SDL_SCANCODE_KP_MULTIPLY}, {"LSHIFT", SDL_SCANCODE_LSHIFT}, {"LCTRL", SDL_SCANCODE_LCTRL},
        {"SPACE", SDL_SCANCODE_SPACE}, {"W", SDL_SCANCODE_W}, {"Q", SDL_SCANCODE_Q}, {"Z", SDL_SCANCODE_Z},
        {"1", SDL_SCANCODE_1}, {"9", SDL_SCANCODE_9}, {"0", SDL_SCANCODE_0}, {"-", SDL_SCANCODE_MINUS},
        {"=", SDL_SCANCODE_EQUALS}, {"/", SDL_SCANCODE_SLASH}, {"TAB", SDL_SCANCODE_TAB},
        {"ENTER", SDL_SCANCODE_RETURN}, {"ESCAPE", SDL_SCANCODE_ESCAPE}, {"NUMLOCK", SDL_SCANCODE_NUMLOCKCLEAR},
        {"PRINTSCREEN", SDL_SCANCODE_PRINTSCREEN},
    };
    for (const auto& s : scancodes)
        check(cp::scancodeForWowKey(s.key) == static_cast<int>(s.sc), std::string("SDL scancode of ") + s.key);
    check(cp::scancodeForWowKey("F13") == 0 && cp::scancodeForWowKey("BUTTON1") == 0 &&
          cp::scancodeForWowKey("") == 0, "unknown keys have no scancode");

    // 5. The seed: the WoWmapper table Init/Init.lua reads and one SetBinding per slot.
    const std::string seed = cp::seedLua();
    for (const auto& k : cp::kPadKeys)
        check(seed.find(std::string(k.slot) + " = '" + k.key + "'") != std::string::npos,
              std::string("seed binds ") + k.slot);
    check(seed.find("WoWmapper.Keys") != std::string::npos && seed.find("WoWmapper.Settings") != std::string::npos &&
          seed.find("SetBinding(key, slot)") != std::string::npos, "seed shape");

    // 6. Without ConsolePort the client's own mapping is what it was: kBindings and the layer rule.
    //    The fingerprint is of every row; a change to the table is a change to this pin, on purpose.
    uint64_t fingerprint = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { fingerprint = (fingerprint ^ v) * 1099511628211ull; };
    for (const auto& b : kBindings) {
        mix(b.button); mix(static_cast<uint64_t>(b.layer)); mix(static_cast<uint64_t>(b.action)); mix(b.key);
    }
    check(std::size(kBindings) == 47, "kBindings row count (" + std::to_string(std::size(kBindings)) + ")");
    std::printf("kBindings fingerprint %016llx\n", static_cast<unsigned long long>(fingerprint));
    check(fingerprint == 0x4d7dba00214e56eeull, "kBindings unchanged (pinned at 1d27fe83, before the bridge)");
    using platform::ps4::padLayerFor;
    check(padLayerFor(ORBIS_PAD_BUTTON_L1, false, true, false) == Layer::L1 &&
          padLayerFor(ORBIS_PAD_BUTTON_R2, false, true, false) == Layer::R2 &&
          padLayerFor(ORBIS_PAD_BUTTON_L1, true, true, false) == Layer::Text &&
          padLayerFor(ORBIS_PAD_BUTTON_L1, false, true, true) == Layer::Base,
          "padLayerFor rules");

    // 7. Against the fetched addon, when it is there.
    const std::string ps4 = readFile(root + "/addons/ConsolePort/Controllers/PS4/PS4.lua");
    const std::string bindingsXml = readFile(root + "/addons/ConsolePort/Bindings.xml");
    if (ps4.empty() || bindingsXml.empty()) {
        std::printf("SKIP fetched-addon cross-check: addons/ConsolePort is absent "
                    "(run tools/addons/fetch_consoleportlk.py)\n");
    } else {
        // The PS4 controller's Bindings table names its buttons; the two stick clicks are mouse buttons.
        const auto bindingsAt = ps4.find("Bindings = {");
        const auto sharedAt = ps4.find("Shared = {");
        check(bindingsAt != std::string::npos && sharedAt != std::string::npos, "PS4.lua has Bindings and Shared");
        std::set<std::string> fromAddon;
        const std::string table = ps4.substr(bindingsAt, sharedAt - bindingsAt);
        const std::regex slot(R"(\['(CP_[A-Z0-9_]+)'\]\s*=\s*\{)");
        for (std::sregex_iterator it(table.begin(), table.end(), slot), end; it != end; ++it)
            if ((*it)[1] != "CP_T_L3" && (*it)[1] != "CP_T_R3") fromAddon.insert((*it)[1]);
        check(fromAddon == expectedSlots, "the mapper's slots are Controllers/PS4/PS4.lua's calibrated buttons");
        for (const auto& s : expectedSlots)
            check(bindingsXml.find("name=\"" + s + "\"") != std::string::npos, s + " is declared in Bindings.xml");
        std::printf("PASS fetched-addon cross-check (%zu slots)\n", fromAddon.size());
    }

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("PASS consoleport bridge: %zu pad keys, chords, scancodes, seed, client mapping unchanged\n",
                std::size(cp::kPadKeys));
    return 0;
}
