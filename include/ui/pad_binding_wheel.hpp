#pragma once
// P19 The pad's binding wheel: a modifier layer that gives every 3.3.5a key binding command the
// pad has no other route to (ui/pad_binding_reach.hpp, PadReach::Wheel) a press of its own.
//
// Hold L2 and R2 together while the original interface is up in the world. The wheel opens with
// its current page; the four D-pad directions and the four face buttons are its eight slots, L1 / R1
// turn the page, and a slot's press runs its command through RunBinding - the stock Bindings.xml
// script, exactly as the command's key would. Letting go of either trigger closes it.
//
// Nothing the pad did before changes: L2 or R2 alone still walk the menu lane, and while both are
// held the pad layer (src/platform/ps4/input_ps4.cpp) stops sending the Base rows, so a slot's press
// is not also a jump, a click, a zoom or a turn.
//
// The layout is the user's: kPadWheelDefaultLayout is what it is out of the box, and a text file
// (padWheelConfigFile, under the config root) replaces it - one "page <title>" line to start each
// page, then "<slot> <COMMAND>" lines with slot one of up right down left triangle circle cross
// square. '#' starts a comment. A malformed line is reported and skipped; a file with no valid
// slot leaves the defaults in place.
//
// Pure (no pad, no Lua), so tools/tests/pad_binding_reach_test.cpp can check it off the console.

#include <array>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace wowee::ui {

/// The eight slots: the D-pad's four, then the face buttons' four.
enum class PadWheelSlot : uint8_t { Up, Right, Down, Left, Triangle, Circle, Cross, Square, Count };
inline constexpr int kPadWheelSlots = static_cast<int>(PadWheelSlot::Count);
inline constexpr std::string_view kPadWheelSlotNames[kPadWheelSlots] = {
    "up", "right", "down", "left", "triangle", "circle", "cross", "square"};

struct PadWheelPage {
    std::string title;
    std::array<std::string, kPadWheelSlots> commands{};   ///< empty: the slot does nothing
};
using PadWheelLayout = std::vector<PadWheelPage>;

struct PadWheelDefault { const char* title; std::array<const char*, kPadWheelSlots> commands; };
/// Out of the box: the 32 commands that had no pad route before, grouped by what they are for.
inline constexpr PadWheelDefault kPadWheelDefaultLayout[] = {
    {"Character", {"SITORSTAND", "TOGGLESHEATH", "TOGGLERUN", "OPENALLBAGS",
                   "TARGETLASTHOSTILE", "TARGETLASTTARGET", "REPLY", "REPLY2"}},
    {"Interface", {"TOGGLEMINIMAP", "TOGGLEBATTLEFIELDMINIMAP", "TOGGLEUI", "ITEMCOMPARISONCYCLING",
                   "SCREENSHOT", "TOGGLEFPS", "", ""}},
    {"Camera views", {"SETVIEW1", "SETVIEW2", "SETVIEW3", "SETVIEW4",
                      "SETVIEW5", "NEXTVIEW", "PREVVIEW", "FLIPCAMERAYAW"}},
    {"Save view", {"SAVEVIEW1", "SAVEVIEW2", "SAVEVIEW3", "SAVEVIEW4", "SAVEVIEW5", "", "", ""}},
    {"Reset view", {"RESETVIEW1", "RESETVIEW2", "RESETVIEW3", "RESETVIEW4", "RESETVIEW5", "", "", ""}},
};

inline PadWheelLayout padWheelDefaultLayout() {
    PadWheelLayout out;
    for (const auto& d : kPadWheelDefaultLayout) {
        PadWheelPage p;
        p.title = d.title;
        for (int i = 0; i < kPadWheelSlots; ++i) p.commands[i] = d.commands[i];
        out.push_back(std::move(p));
    }
    return out;
}

/// The file under core::getConfigRoot() that replaces the default layout.
inline constexpr const char* kPadWheelConfigFile = "pad_binding_wheel.txt";

inline int padWheelSlotByName(std::string_view name) {
    for (int i = 0; i < kPadWheelSlots; ++i)
        if (kPadWheelSlotNames[i] == name) return i;
    return -1;
}

/// Reads the layout file's text. `errors` gets one line per skipped line. An empty result means
/// no valid slot was given, and the caller keeps the defaults.
inline PadWheelLayout parsePadWheelLayout(const std::string& text, std::vector<std::string>* errors = nullptr) {
    PadWheelLayout out;
    std::istringstream in(text);
    std::string line;
    int number = 0;
    bool any = false;
    const auto fail = [&](const std::string& why) {
        if (errors) errors->push_back("line " + std::to_string(number) + ": " + why);
    };
    while (std::getline(in, line)) {
        ++number;
        if (const auto hash = line.find('#'); hash != std::string::npos) line.erase(hash);
        std::istringstream words(line);
        std::string first, second, extra;
        if (!(words >> first)) continue;
        if (first == "page") {
            std::string title;
            std::getline(words, title);
            const auto start = title.find_first_not_of(" \t");
            PadWheelPage p;
            p.title = start == std::string::npos ? "Page " + std::to_string(out.size() + 1) : title.substr(start);
            while (!p.title.empty() && (p.title.back() == ' ' || p.title.back() == '\t' || p.title.back() == '\r'))
                p.title.pop_back();
            out.push_back(std::move(p));
            continue;
        }
        const int slot = padWheelSlotByName(first);
        if (slot < 0) { fail("unknown slot '" + first + "'"); continue; }
        if (!(words >> second) || (words >> extra)) { fail("expected '<slot> <COMMAND>'"); continue; }
        if (out.empty()) { fail("slot before any 'page' line"); continue; }
        for (char c : second)
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) {
                fail("'" + second + "' is not a binding command name");
                second.clear();
                break;
            }
        if (second.empty()) continue;
        out.back().commands[slot] = second;
        any = true;
    }
    if (!any) out.clear();
    return out;
}

/// The wheel's state from frame to frame. The bridge feeds it the chord and the slot / page
/// presses; it answers which command, if any, to run.
class PadBindingWheel {
public:
    void setLayout(PadWheelLayout layout) {
        layout_ = layout.empty() ? padWheelDefaultLayout() : std::move(layout);
        if (page_ >= static_cast<int>(layout_.size())) page_ = 0;
    }
    const PadWheelLayout& layout() const { return layout_; }
    bool open() const { return open_; }
    int page() const { return page_; }
    const PadWheelPage& currentPage() const { return layout_[static_cast<size_t>(page_)]; }

    /// One frame. `chord`: both triggers held. `pageStep`: +1 for R1, -1 for L1, 0 for neither.
    /// `slot`: the slot pressed this frame, or -1. Returns the command to run, or empty.
    /// The page is kept from one opening to the next, so the page used last comes back.
    std::string frame(bool chord, int pageStep, int slot) {
        if (!chord) { open_ = false; return {}; }
        open_ = true;
        const int pages = static_cast<int>(layout_.size());
        if (pageStep) page_ = ((page_ + pageStep) % pages + pages) % pages;
        if (slot < 0 || slot >= kPadWheelSlots) return {};
        return currentPage().commands[static_cast<size_t>(slot)];
    }

private:
    PadWheelLayout layout_ = padWheelDefaultLayout();
    bool open_ = false;
    int page_ = 0;
};

/// Where slot i sits on the drawn wheel, as a unit vector (+y down, screen space): the D-pad slots
/// at the compass points they point to, each face button on the diagonal clockwise of the D-pad
/// direction it sits at on the pad (Triangle top, Circle right, Cross bottom, Square left).
inline void padWheelSlotDirection(int slot, float& x, float& y) {
    static constexpr int kPosition[kPadWheelSlots] = {0, 2, 4, 6, 1, 3, 5, 7};   // eighths, clockwise from the top
    const int at = slot >= 0 && slot < kPadWheelSlots ? kPosition[slot] : 0;
    const float angle = static_cast<float>(at) * (6.28318530718f / kPadWheelSlots) - 1.57079632679f;
    x = std::cos(angle);
    y = std::sin(angle);
}

} // namespace wowee::ui
