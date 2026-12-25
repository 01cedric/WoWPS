// ConsolePortLK in the client's own addon environment, headless: the real AddonManager and
// LuaEngine (src/addons), linked without the game (tools/tests/run_consoleport_tests.sh), with the
// pad layer replaced by a recorder of the keys the binding layer holds.
//
//   1. Without ConsolePort the binding layer answers keys as it always did.
//   2. The addon loader: (name, private table) as `...`, DefaultState disabled, RequiredDeps, and
//      a load-on-demand addon pulling in its dependency - on fixture addons written here.
//   3. The bridge: the seed binds every CP_* slot and provides WoWmapper; ConsolePort's layout,
//      applied the way Config/Binds.lua LoadBindingSet applies it (SetOverrideBinding(handler,
//      false, modifier..GetBindingKey(slot), command)), answers simulated pad presses: Cross,
//      L1+Cross, L1+L2+Cross (a CLICK binding), R1, R1+Cross, a release after the modifier let go.
//      The movement calls behind the left stick's bindings hold the client's movement keys.
//      The layout comes from the fetched Controllers/PS4/PS4.lua when it is there.
//   4. The fetched addon itself (ConsolePort, ConsolePortBar, ConsolePortUI_Menu, ConsolePortUI_Loot,
//      ConsolePortLoader, ConsolePortHelp on demand, ConsolePortKeyboard disabled) on top of the
//      original FrameXML: initialises without a Lua error and its own LoadBindingSet answers the
//      pad. Needs WOWPS_RETAIL_FRAME_XML_DIR (Blizzard's FrameXML, never in this repository) and
//      addons/ConsolePort (tools/addons/fetch_consoleportlk.py); skipped with a message otherwise.
#include "addons/addon_manager.hpp"
#include "addons/consoleport_bridge.hpp"
#include "addons/lua_api_registrations.hpp"

#include <imgui.h>
extern "C" {
#include <lua.h>
}

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <unistd.h>

namespace fs = std::filesystem;
namespace cp = wowee::addons::consoleport;
using wowee::addons::AddonManager;
using wowee::addons::LuaEngine;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++failures;
}

std::vector<std::string> g_holds;
void recordHold(const std::string& key, bool down) { g_holds.push_back((down ? "+" : "-") + key); }
bool g_mouselook = false;
void recordMouselook(bool on) { g_mouselook = on; }
bool readMouselook() { return g_mouselook; }

std::string str(LuaEngine& e, const std::string& expr) {
    e.executeString("__cpt = tostring(" + expr + ")");
    lua_getglobal(e.getState(), "__cpt");
    const char* s = lua_tostring(e.getState(), -1);
    std::string out = s ? s : "";
    lua_pop(e.getState(), 1);
    return out;
}

/// A pad press as the built-in mapper delivers it: the button's key, with the modifiers L1/L2 hold.
bool press(LuaEngine& e, uint32_t button, uint32_t held, bool down) {
    const char* key = cp::keyForButton(button);
    return key && e.dispatchBindingKeyName(key, (held & cp::kShiftButton) != 0,
                                           (held & cp::kCtrlButton) != 0, false, down);
}
std::string holds() {
    std::string s;
    for (const auto& h : g_holds) s += h + " ";
    g_holds.clear();
    return s;
}
void writeFile(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p) << text;
}
}  // namespace

int main(int argc, char** argv) {
    const fs::path root = fs::absolute(argc > 1 ? fs::path(argv[1]) : fs::current_path());
    const fs::path temp = fs::temp_directory_path() / ("wowee-consoleport-" + std::to_string(::getpid()));
    fs::create_directories(temp / "home");
    // Off-console the scan also looks in ./addons and its parents; from here only the fixtures
    // (and, for part 4, the root given on the command line) are found.
    fs::current_path(temp);
    setenv("HOME", (temp / "home").c_str(), 1);
    setenv("XDG_CONFIG_HOME", (temp / "home").c_str(), 1);
    ImGui::CreateContext();
    ImGui::GetIO().DisplaySize = ImVec2(1920, 1080);
    auto& hooks = wowee::addons::clientInputHooks();
    hooks.holdKey = recordHold;
    hooks.setMouselook = recordMouselook;
    hooks.mouselooking = readMouselook;

    // ---- 1 and 2: fixture addons, no ConsolePort --------------------------------------------
    const fs::path fixtures = temp / "AddOns";
    writeFile(fixtures / "CptA/CptA.toc", "## Interface: 30300\n## Title: A\nfirst.lua\nsecond.lua\n");
    writeFile(fixtures / "CptA/first.lua", "local name, ns = ...\nns.value = 42\nCptA_Name = name\n");
    writeFile(fixtures / "CptA/second.lua", "local _, ns = ...\nCptA_Shared = ns.value\n");
    writeFile(fixtures / "CptB/CptB.toc", "## Interface: 30300\n## RequiredDeps: CptA\nb.lua\n");
    writeFile(fixtures / "CptB/b.lua", "local name, ns = ...\nCptB_Loaded = (ns.value == nil) and name\n");
    writeFile(fixtures / "CptC/CptC.toc", "## Interface: 30300\n## DefaultState: disabled\nc.lua\n");
    writeFile(fixtures / "CptC/c.lua", "CptC_Loaded = true\n");
    writeFile(fixtures / "CptD/CptD.toc", "## Interface: 30300\n## RequiredDeps: CptMissing\nd.lua\n");
    writeFile(fixtures / "CptD/d.lua", "CptD_Loaded = true\n");
    writeFile(fixtures / "CptE/CptE.toc", "## Interface: 30300\n## LoadOnDemand: 1\n## Dependencies: CptF\ne.lua\n");
    writeFile(fixtures / "CptE/e.lua", "CptE_Loaded = CptF_Loaded\n");
    writeFile(fixtures / "CptF/CptF.toc", "## Interface: 30300\n## LoadOnDemand: 1\nf.lua\n");
    writeFile(fixtures / "CptF/f.lua", "CptF_Loaded = true\n");
    setenv("WOWEE_LOAD_FRAMEXML", "0", 1);
    {
        AddonManager mgr;
        check(mgr.initialize(nullptr), "AddonManager initialises headless");
        LuaEngine& e = *mgr.getLuaEngine();
        mgr.scanAddons(fixtures.string());
        mgr.loadAllAddons();
        check(str(e, "CptA_Name") == "CptA" && str(e, "CptA_Shared") == "42",
              "addon files get (name, private table) as ..., one table per addon");
        check(str(e, "CptB_Loaded") == "CptB", "RequiredDeps met: loaded after its dependency, own private table");
        check(str(e, "CptC_Loaded") == "nil", "DefaultState: disabled is not loaded");
        check(str(e, "CptD_Loaded") == "nil" && str(e, "IsAddOnLoaded('CptD')") == "false" &&
              str(e, "IsAddOnLoaded('CptA')") == "true", "a missing RequiredDeps is not loaded, nor reported loaded");
        check(!e.evaluateBoolean("false") && e.evaluateBoolean("1 + 1 == 2") && !e.evaluateBoolean("nil"),
              "LuaEngine::evaluateBoolean answers the expression (it read a discarded result before)");
        check(str(e, "LoadAddOn('CptE')") == "true" && str(e, "CptE_Loaded") == "true",
              "LoadAddOn loads a load-on-demand dependency first");

        // 1. ConsolePort absent: the client's mapping is in charge and keys answer as before.
        check(!e.evaluateBoolean("ConsolePort ~= nil and IsAddOnLoaded('ConsolePort') and true or false"),
              "ConsolePort absent: the bridge's activation test (LocalFrameXml::refreshConsolePort) is false");
        check(str(e, "GetBindingAction('W')") == "MOVEFORWARD" && str(e, "GetBindingAction('SPACE')") == "JUMP" &&
              str(e, "GetBindingAction('1')") == "ACTIONBUTTON1", "default keys keep their commands");
        check(!e.dispatchBindingKeyName("SPACE", false, false, false, true) &&
              !e.dispatchBindingKeyName("W", false, false, false, true) &&
              !e.dispatchBindingKeyName("F11", false, false, false, true) && holds().empty(),
              "without overrides: the client's own keys are left to the client, F11 is unbound, nothing held");
    }

    // ---- 3: the bridge against ConsolePort's PS4 layout -------------------------------------------
    {
        AddonManager mgr;
        mgr.initialize(nullptr);
        LuaEngine& e = *mgr.getLuaEngine();
        check(e.executeSource(cp::seedLua(), "=seed"), "seed runs");
        bool seeded = true;
        for (const auto& k : cp::kPadKeys)
            seeded = seeded && str(e, std::string("GetBindingKey('") + k.slot + "')") == k.key &&
                     str(e, std::string("GetBindingAction('") + k.key + "')") == k.slot;
        check(seeded, "every CP_* slot is bound to the mapper's key (no calibration needed)");
        check(str(e, "WoWmapper.Keys.CP_R_DOWN") == "F11" && str(e, "WoWmapper.Settings.type") == "PS4",
              "WoWmapper table in Init/Init.lua's format");

        // ConsolePort's PS4 defaults: from the fetched addon, else the four rows this test needs
        // (Controllers/PS4/PS4.lua at 9947937).
        const fs::path ps4 = root / "addons/ConsolePort/Controllers/PS4/PS4.lua";
        bool fromAddon = false;
        if (fs::is_regular_file(ps4)) {
            std::ifstream in(ps4);
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            fromAddon = e.executeSource(text, "@PS4.lua", "ConsolePort") &&
                        e.executeSource("local _, db = ...; CPT_Bindings = db.Controllers.PS4.Bindings", "=x", "ConsolePort");
        }
        if (!fromAddon) {
            std::printf("NOTE addons/ConsolePort absent: using PS4.lua's rows for CP_R_DOWN and CP_T1\n");
            e.executeString("CPT_Bindings = {"
                            "CP_R_DOWN = {[''] = 'JUMP', ['SHIFT-'] = 'ACTIONBUTTON9', ['CTRL-'] = 'EXTRAACTIONBUTTON1',"
                            "  ['CTRL-SHIFT-'] = 'CLICK ConsolePortUtilityToggle:LeftButton'},"
                            "CP_T1 = {[''] = 'ACTIONBUTTON4', ['SHIFT-'] = 'TARGETNEARESTENEMY'}}");
        }
        // Config/Binds.lua SetTempBinding / LoadBindingSet, as the addon does it.
        check(e.executeString(
                  "local handler = CreateFrame('Frame', 'CPT_Handler')\n"
                  "ClearOverrideBindings(handler)\n"
                  "for name, set in pairs(CPT_Bindings) do\n"
                  "  local base = (not name:match('CP_T_.3')) and set['']\n"
                  "  for _, mod in ipairs({'', 'SHIFT-', 'CTRL-', 'CTRL-SHIFT-'}) do\n"
                  "    local key = GetBindingKey(name)\n"
                  "    local command = set[mod] or base\n"
                  "    if key and command then SetOverrideBinding(handler, false, mod .. key, command) end\n"
                  "  end\n"
                  "end\n"
                  "CPT_Clicks = {}\n"
                  "local b = CreateFrame('Button', 'ConsolePortUtilityToggle', UIParent)\n"
                  "b:RegisterForClicks('LeftButtonDown')\n"
                  "b:SetScript('OnClick', function(self, button, down) CPT_Clicks[#CPT_Clicks + 1] = button .. tostring(down) end)\n"
                  "CPT_Updates = 0\n"
                  "local watcher = CreateFrame('Frame')\n"
                  "watcher:RegisterEvent('UPDATE_BINDINGS')\n"
                  "watcher:SetScript('OnEvent', function() CPT_Updates = CPT_Updates + 1 end)\n"),
              "ConsolePort's layout applied through SetOverrideBinding");
        check(str(e, "GetBindingAction('F11')") == "CP_R_DOWN" && str(e, "GetBindingAction('F11', true)") == "JUMP" &&
              str(e, "GetBindingAction('SHIFT-F11', true)") == "ACTIONBUTTON9" &&
              str(e, "GetBindingAction('CTRL-SHIFT-F11', true)") == "CLICK ConsolePortUtilityToggle:LeftButton",
              "overrides answer first, the saved binding stays underneath");
        e.dispatchOnUpdate(0.016f);
        const std::string afterFirst = str(e, "CPT_Updates");
        e.executeString("for name, set in pairs(CPT_Bindings) do local key = GetBindingKey(name)\n"
                        "  if set[''] then SetOverrideBinding(CPT_Handler, false, key, set['']) end end");
        e.dispatchOnUpdate(0.016f);
        check(afterFirst == "1" && str(e, "CPT_Updates") == "1",
              "UPDATE_BINDINGS once for the change, not again for re-applying the same layout");

        using namespace cp;
        holds();
        check(press(e, kPadCross, kPadCross, true) && holds() == "+SPACE " &&
              press(e, kPadCross, 0, false) && holds() == "-SPACE ",
              "Cross -> F11 -> JUMP: the client's jump key held for the press");
        check(press(e, kPadCross, kPadL1 | kPadCross, true) && holds() == "+9 " &&
              press(e, kPadCross, kPadCross, false) && holds() == "-9 ",
              "L1+Cross -> SHIFT-F11 -> ACTIONBUTTON9, released by Cross after L1 let go");
        check(press(e, kPadCross, kPadL1 | kPadL2 | kPadCross, true) && press(e, kPadCross, 0, false) &&
              str(e, "#CPT_Clicks") == "1" && str(e, "CPT_Clicks[1]") == "LeftButtontrue" && holds().empty(),
              "L1+L2+Cross -> CLICK ConsolePortUtilityToggle on the press (registered LeftButtonDown)");
        if (fromAddon) {
            check(press(e, kPadR1, kPadR1, true) && holds() == "+4 " && press(e, kPadR1, 0, false) && holds() == "-4 ",
                  "R1 -> F7 -> CP_T1 -> ACTIONBUTTON4");
            check(press(e, kPadR1, kPadR1, true) && press(e, kPadCross, kPadR1 | kPadCross, true) &&
                  holds() == "+4 +SPACE " && press(e, kPadCross, kPadR1, false) && press(e, kPadR1, 0, false) &&
                  holds() == "-SPACE -4 ", "R1+Cross: both buttons, each its own binding");
            check(press(e, kPadSquare, kPadSquare, true) && holds() == "+1 " && press(e, kPadSquare, 0, false) &&
                  holds() == "-1 ", "Square -> F12 -> CP_R_LEFT -> ACTIONBUTTON1");
        }
        // The left stick: the pad layer walks with the client's movement keys (input_ps4.cpp,
        // applyLeftStick, unchanged); the binding scripts' calls reach the same keys.
        check(e.executeString("MoveForwardStart() StrafeLeftStart() MoveForwardStop() StrafeLeftStop() "
                              "JumpOrAscendStart() AscendStop() ToggleAutoRun()") &&
              holds() == "+W +Q -W -Q +SPACE -SPACE +NUMLOCK -NUMLOCK ",
              "movement, jump and autorun calls hold the client's keys");
        check(e.executeString("MouselookStart()") && str(e, "IsMouselooking()") == "true" &&
              e.executeString("MouselookStop()") && str(e, "IsMouselooking()") == "false",
              "MouselookStart/Stop reach the pad layer's right stick");
        // Headless the widget tree has no screen to lay frames out on, so the rects are given.
        e.executeString("local function rect(l, b, w, h, s) return {GetLeft = function() return l end,\n"
                        "  GetRight = function() return l + w end, GetTop = function() return b + h end,\n"
                        "  GetBottom = function() return b end, GetEffectiveScale = function() return s end} end\n"
                        "local a, b, c = rect(10, 10, 100, 100, 1), rect(60, 60, 100, 100, 1), rect(500, 500, 10, 10, 1)\n"
                        "local half = rect(20, 20, 10, 10, 0.5)\n"
                        "CPT_Overlap, CPT_Apart = UIDoFramesIntersect(a, b), UIDoFramesIntersect(a, c)\n"
                        "CPT_Scaled = UIDoFramesIntersect(half, rect(0, 0, 12, 12, 1))");
        check(str(e, "CPT_Overlap") == "1" && str(e, "CPT_Apart") == "nil" && str(e, "CPT_Scaled") == "1" &&
              str(e, "IsWindowsClient()") == "false" && str(e, "IsLinuxClient()") == "false",
              "UIDoFramesIntersect, IsWindowsClient, IsLinuxClient");
        e.executeString("ClearOverrideBindings(CPT_Handler)");
        e.dispatchOnUpdate(0.016f);
        check(str(e, "GetBindingAction('F11', true)") == "CP_R_DOWN" && str(e, "CPT_Updates") == "2" &&
              !press(e, kPadCross, kPadCross, true) && holds().empty(),
              "ClearOverrideBindings: F11 is the bare slot again");
    }

    // ---- 4: the fetched addon on the original FrameXML -------------------------------------
    const char* frameXml = std::getenv("WOWPS_RETAIL_FRAME_XML_DIR");
    if (!fs::is_directory(root / "addons/ConsolePort")) {
        std::printf("SKIP full ConsolePortLK load: addons/ConsolePort is absent "
                    "(run tools/addons/fetch_consoleportlk.py)\n");
    } else if (!frameXml || !fs::is_directory(frameXml)) {
        std::printf("SKIP full ConsolePortLK load: set WOWPS_RETAIL_FRAME_XML_DIR to the extracted 3.3.5a "
                    "FrameXML (ConsolePort is written against it; it is Blizzard data and not in this repository)\n");
    } else {
        setenv("WOWEE_LOAD_FRAMEXML", "1", 1);
        AddonManager mgr;
        mgr.initialize(nullptr);
        LuaEngine& e = *mgr.getLuaEngine();
        std::vector<std::string> errors;
        e.setLuaErrorCallback([&](const std::string& m) { errors.push_back(m); });
        mgr.setFrameXmlDir(frameXml);
        mgr.scanAddons((root / "addons").string());
        mgr.loadAllAddons();
        for (const char* event : {"VARIABLES_LOADED", "PLAYER_LOGIN", "PLAYER_ENTERING_WORLD", "SPELLS_CHANGED"})
            mgr.fireEvent(event);
        for (int i = 0; i < 10; ++i) e.dispatchOnUpdate(0.016f);
        std::vector<std::string> ours;
        for (const auto& m : errors)
            if (m.find("ConsolePort") != std::string::npos) ours.push_back(m);
        for (size_t i = 0; i < ours.size() && i < 20; ++i) std::printf("  Lua error: %s\n", ours[i].c_str());
        check(ours.empty(), "ConsolePortLK initialises without a Lua error (" + std::to_string(ours.size()) + ")");
        check(str(e, "IsAddOnLoaded('ConsolePort') and IsAddOnLoaded('ConsolePortBar') and "
                     "IsAddOnLoaded('ConsolePortUI_Menu') and IsAddOnLoaded('ConsolePortUI_Loot') and "
                     "IsAddOnLoaded('ConsolePortLoader') and true") == "true",
              "ConsolePort, Bar, UI_Menu, UI_Loot and Loader loaded");
        check(str(e, "IsAddOnLoaded('ConsolePortKeyboard')") != "true", "ConsolePortKeyboard stays disabled");
        check(str(e, "LoadAddOn('ConsolePortHelp')") == "true", "ConsolePortHelp loads on demand");
        check(str(e, "GetBindingKey('CP_R_DOWN')") == "F11" && str(e, "GetBindingKey('CP_L_UP')") == "F1",
              "CP_* slots seeded");
        e.executeString("ConsolePort:LoadBindingSet(ConsolePort:GetDefaultBindingSet())");
        e.dispatchOnUpdate(0.016f);
        check(str(e, "GetBindingAction('F11', true)") == "JUMP" &&
              str(e, "GetBindingAction('SHIFT-F11', true)") == "ACTIONBUTTON9",
              "ConsolePort's own LoadBindingSet binds the PS4 layout over the mapper's keys");
        holds();
        check(press(e, cp::kPadCross, cp::kPadCross, true) && holds() == "+SPACE ",
              "a Cross press reaches JUMP through ConsolePort");
        press(e, cp::kPadCross, 0, false);
    }

    std::error_code ec;
    fs::current_path(root, ec);
    fs::remove_all(temp, ec);
    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("PASS consoleport addon environment\n");
    return 0;
}
