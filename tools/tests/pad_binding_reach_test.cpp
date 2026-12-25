// 4.1896 Every 3.3.5a key binding command against the PS4 pad (ui/pad_binding_reach.hpp), with each
// route checked against the code: a Direct claim needs a Base-layer pad row that sends that key and
// is not skipped while the original interface's bar lanes own Square and Triangle; a lane claim
// needs the frame in ui/pad_lanes.hpp; a Panel claim needs the panel in kPadPanels; a Bridge claim
// needs its marker in the bridge's source; a Pointer claim needs the R3 cursor and a left click;
// a Wheel claim needs the command in a slot of the binding wheel's default layout
// (ui/pad_binding_wheel.hpp), the bridge to run it and the pad layer to stand down under the chord.
// Prints the commands with no route.
#include "platform/ps4/input_ps4.hpp"
#include "ui/pad_binding_reach.hpp"
#include "ui/pad_binding_wheel.hpp"
#include "ui/pad_lanes.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>

using namespace wowee;
using platform::ps4::Action;
using platform::ps4::Layer;
using platform::ps4::kBindings;
using ui::PadReach;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) { std::printf("FAIL %s\n", what.c_str()); ++failures; }
}
std::string readFile(const std::string& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
// The Base rows still active while the bar lanes own Square and Triangle (input_ps4.cpp skips those).
bool baseRow(Action action, SDL_Scancode key = SDL_SCANCODE_UNKNOWN) {
    for (const auto& b : kBindings) {
        if (b.layer != Layer::Base || b.action != action) continue;
        if (b.button == ORBIS_PAD_BUTTON_SQUARE || b.button == ORBIS_PAD_BUTTON_TRIANGLE) continue;
        if (action != Action::Key || b.key == key) return true;
    }
    return false;
}
bool directReaches(const std::string& d) {
    static const std::map<std::string, SDL_Scancode> keys = {
        {"A", SDL_SCANCODE_A}, {"D", SDL_SCANCODE_D}, {"NUMLOCK", SDL_SCANCODE_NUMLOCKCLEAR},
        {"ESCAPE", SDL_SCANCODE_ESCAPE}};
    if (auto it = keys.find(d); it != keys.end()) return baseRow(Action::Key, it->second);
    // Base Cross is a jump (SPACE) in look mode and a left click in cursor mode (input_ps4.cpp).
    if (d == "SPACE" || d == "left click") return baseRow(Action::MouseLeft);
    if (d == "right click") return baseRow(Action::MouseRight);
    if (d == "wheel up") return baseRow(Action::WheelUp);
    if (d == "wheel down") return baseRow(Action::WheelDown);
    return false;
}
std::string stripDigits(std::string s) {
    while (!s.empty() && std::isdigit(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}
} // namespace

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const std::string bridge = readFile(root + "/src/addons/local_framexml_input.cpp") +
                               readFile(root + "/src/core/application_local_ui.cpp") +
                               readFile(root + "/include/addons/local_framexml.hpp");
    const std::string panels = readFile(root + "/include/ui/framexml_pad_navigation.hpp");
    check(!bridge.empty() && !panels.empty(), "sources readable (pass the repository root)");
    const bool pointer = baseRow(Action::CursorToggle) && baseRow(Action::MouseLeft) && baseRow(Action::MouseRight);
    check(pointer, "R3 cursor, Cross and Circle on the Base layer");

    // The binding wheel: its default layout, its parser, its state, and the two halves that use it.
    std::map<std::string, int> wheelSlots;
    for (const auto& page : ui::padWheelDefaultLayout())
        for (const auto& c : page.commands)
            if (!c.empty()) ++wheelSlots[c];
    for (const auto& [c, n] : wheelSlots) check(n == 1, "one wheel slot for " + c);
    const std::string input = readFile(root + "/src/platform/ps4/input_ps4.cpp");
    check(input.find("padBindingWheelChord(gameplayButtons)") != std::string::npos,
          "the pad layer stands down while the wheel's chord is held");
    check(bridge.find("padBindingWheel()") != std::string::npos && bridge.find("RunBinding('") != std::string::npos,
          "the bridge runs the wheel and its command through RunBinding");
    check(platform::ps4::padBindingWheelChord(ORBIS_PAD_BUTTON_L2 | ORBIS_PAD_BUTTON_R2) &&
              !platform::ps4::padBindingWheelChord(ORBIS_PAD_BUTTON_L2) &&
              !platform::ps4::padBindingWheelChord(ORBIS_PAD_BUTTON_R2),
          "the chord is both triggers");
    {
        ui::PadBindingWheel w;
        check(w.frame(false, 0, 0).empty() && !w.open(), "closed without the chord");
        check(w.frame(true, 0, 0) == "SITORSTAND" && w.open(), "page 1 up runs SITORSTAND");
        check(w.frame(true, -1, -1).empty() && w.page() == static_cast<int>(w.layout().size()) - 1, "L1 wraps to the last page");
        w.frame(true, 1, -1);
        w.frame(false, 0, -1);
        check(!w.open() && w.page() == 0, "releasing closes and keeps the page");
        std::vector<std::string> errors;
        auto layout = ui::parsePadWheelLayout("# mine\npage Mine\nsquare SCREENSHOT\nbogus X\ncross lower\n"
                                              "up A B\npage\nleft TOGGLEUI # hide\n", &errors);
        check(layout.size() == 2 && layout[0].title == "Mine" && layout[0].commands[7] == "SCREENSHOT" &&
                  layout[1].title == "Page 2" && layout[1].commands[3] == "TOGGLEUI",
              "the layout file is read");
        check(errors.size() == 3, "three malformed lines reported");
        check(ui::parsePadWheelLayout("page Empty\n").empty(), "a file with no slot keeps the defaults");
        w.setLayout(std::move(layout));
        check(w.frame(true, 0, 7) == "SCREENSHOT", "a user layout runs its own command");
    }

    std::map<PadReach, int> counts;
    std::set<std::string> seen;
    std::vector<std::string> none;
    for (const auto& r : ui::kPadBindingReach) {
        const int n = r.count ? r.count : 1;
        for (int i = 1; i <= n; ++i) {
            const std::string command = r.count ? std::string(r.command) + std::to_string(i) + r.suffix : r.command;
            const std::string d = ui::padReachDetail(r, i);
            check(seen.insert(command).second, "listed once: " + command);
            check(!d.empty(), "has a detail: " + command);
            ++counts[r.route];
            switch (r.route) {
            case PadReach::Direct: check(directReaches(d), "direct pad row for " + command + " (" + d + ")"); break;
            case PadReach::Stick: break;
            case PadReach::Bridge: check(bridge.find(d) != std::string::npos, "bridge marker for " + command + " (" + d + ")"); break;
            case PadReach::ActionLane: {
                bool ok = false;
                for (auto p : ui::kPadActionLanePrefixes) ok |= stripDigits(d) == p;
                check(ok, "action lane walks " + d + " for " + command);
                break;
            }
            case PadReach::MenuLane: {
                bool ok = false;
                for (auto b : ui::kPadMenuLaneButtons) ok |= d == b;
                check(ok, "menu lane walks " + d + " for " + command);
                break;
            }
            case PadReach::Panel: check(panels.find("\"" + d + "\"") != std::string::npos, "pad panel " + d + " for " + command); break;
            case PadReach::Pointer: check(pointer, "cursor for " + command); break;
            case PadReach::Wheel: check(d == command && wheelSlots.count(command), "wheel slot for " + command); break;
            case PadReach::Removed: break;
            case PadReach::None: none.push_back(command + ": " + d); break;
            }
        }
    }
    const int total = static_cast<int>(seen.size());
    const int reached = total - counts[PadReach::None] - counts[PadReach::Removed];
    std::printf("commands %d: direct %d, stick %d, bridge %d, action lane %d, menu lane %d, panel %d, pointer %d, "
                "wheel %d, removed %d, none %d -> reachable %d/%d\n",
                total, counts[PadReach::Direct], counts[PadReach::Stick], counts[PadReach::Bridge],
                counts[PadReach::ActionLane], counts[PadReach::MenuLane], counts[PadReach::Panel],
                counts[PadReach::Pointer], counts[PadReach::Wheel], counts[PadReach::Removed], counts[PadReach::None], reached,
                total - counts[PadReach::Removed]);
    for (const auto& n : none) std::printf("NO ROUTE %s\n", n.c_str());
    check(total >= 200, "the 3.3.5a command list is all there");
    check(counts[PadReach::None] == 0, "every command has a pad route");
    std::printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
