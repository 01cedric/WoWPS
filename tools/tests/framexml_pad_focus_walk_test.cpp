// 4.1503 CPU walk of the pad focus order (ui::padDirectionalStep, the D-pad step local_framexml_input.cpp
// uses) over every panel the FrameXML pad layer admits (ui::kPadPanels).
//
// For each panel a control layout of the shape its original window has - slot grids (bags, bank, guild bank,
// loot), title lists with a close button (gossip, quest, mail, friends), two-column paper-doll slots with a
// bottom bar (character, inspect, dress-up), and stacked buttons whose centres coincide (check boxes over
// their labels, tabs over their highlights) - is built under a root of that name. From every control the four
// D-pad directions are followed, and the test fails if any control cannot be reached from every other one
// (an island no press leads to, or a trap no press leaves). It also checks that 3.3.5a's UIPanelWindows
// and the Blizzard_* addon panels that open as UI panels are all listed, since an unlisted panel's controls
// are not pad-reachable at all.
//
// Real FrameXML trees come from the client archives at runtime; these layouts stand in for them, so this
// proves the step and the panel scope, not a hardware pad walk.
#include "ui/framexml_pad_navigation.hpp"
#include "ui/framexml_pad_tree_dump.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <cstdlib>
#include <queue>
#include <set>
#include <string>
#include <vector>
using namespace wowee::ui;

static void require(bool ok, const std::string& text) {
    if (!ok) { std::fprintf(stderr, "FAIL %s\n", text.c_str()); std::exit(1); }
}
static uint32_t make(WidgetTree& tree, const std::string& name, uint32_t parent, float x, float y,
                     float width = 36, float height = 36) {
    const auto id = tree.create(WidgetKind::Frame, parent, name);
    auto& w = *tree.get(id);
    w.objectType = "Button"; w.visible = w.shown = w.enabled = w.mouseEnabled = true;
    w.left = x; w.bottom = y; w.rectW = width; w.rectH = height; w.effScale = 1; w.alpha = 1; w.effLevel = 10;
    return id;
}

enum class Shape { Grid, List, PaperDoll, Stacked };

static std::vector<uint32_t> build(WidgetTree& tree, uint32_t root, const std::string& panel, Shape shape) {
    std::vector<uint32_t> controls;
    const auto add = [&](const std::string& suffix, float x, float y, float w = 36, float h = 36) {
        controls.push_back(make(tree, panel + suffix, root, x, y, w, h));
    };
    switch (shape) {
    case Shape::Grid: // a 4 x 4 slot grid with the close button above its right column
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c)
            add("Item" + std::to_string(r * 4 + c + 1), 20.f + c * 40.f, 40.f + r * 40.f);
        add("CloseButton", 150, 230, 24, 24);
        break;
    case Shape::List: // eight title rows, a scroll arrow pair, a goodbye button and the corner close button
        for (int i = 0; i < 8; ++i) add("TitleButton" + std::to_string(i + 1), 30, 340.f - i * 22.f, 260, 18);
        add("ScrollUpButton", 300, 330, 16, 16);
        add("ScrollDownButton", 300, 170, 16, 16);
        add("GoodbyeButton", 230, 120, 80, 22);
        add("CloseButton", 320, 400, 24, 24);
        break;
    case Shape::PaperDoll: // two slot columns, a weapon row underneath and tabs at the bottom edge
        for (int i = 0; i < 8; ++i) {
            add("LeftSlot" + std::to_string(i + 1), 20, 380.f - i * 40.f);
            add("RightSlot" + std::to_string(i + 1), 260, 380.f - i * 40.f);
        }
        for (int i = 0; i < 3; ++i) add("WeaponSlot" + std::to_string(i + 1), 100.f + i * 40.f, 40);
        for (int i = 0; i < 4; ++i) add("Tab" + std::to_string(i + 1), 10.f + i * 70.f, -30, 64, 24);
        add("CloseButton", 300, 430, 24, 24);
        break;
    case Shape::Stacked: // check boxes whose labels are buttons over the same centre, plus two OK / Cancel buttons
        for (int i = 0; i < 5; ++i) {
            add("Check" + std::to_string(i + 1), 40, 300.f - i * 30.f, 24, 24);
            add("Check" + std::to_string(i + 1) + "Label", 40, 300.f - i * 30.f, 24, 24); // same centre
        }
        add("OkayButton", 60, 60, 80, 22);
        add("CancelButton", 160, 60, 80, 22);
        add("Tab1", 20, 360, 64, 24);
        add("Tab1Highlight", 20, 360, 64, 24); // coincides with its tab
        break;
    }
    return controls;
}

int main() {
    // 3.3.5a UIParent.lua UIPanelWindows plus the addon panels that register there, the
    // windows every player can open.
    const char* required[] = {
        "GameMenuFrame", "VideoOptionsFrame", "AudioOptionsFrame", "InterfaceOptionsFrame", "CharacterFrame",
        "ItemTextFrame", "SpellBookFrame", "LootFrame", "TaxiFrame", "QuestFrame", "QuestLogFrame", "MerchantFrame",
        "TradeFrame", "BankFrame", "FriendsFrame", "WorldMapFrame", "TabardFrame", "PVPBannerFrame", "PetitionFrame",
        "HelpFrame", "GossipFrame", "MailFrame", "BattlefieldFrame", "PetStableFrame", "WorldStateScoreFrame",
        "DressUpFrame", "LFDParentFrame", "LFRParentFrame", "ArenaRegistrarFrame", "GuildRegistrarFrame", "PVPFrame",
        "ChatConfigFrame", "KeyBindingFrame", "MacroFrame", "PlayerTalentFrame", "ClassTrainerFrame",
        "TradeSkillFrame", "AuctionFrame", "InspectFrame", "AchievementFrame", "CalendarFrame", "GuildBankFrame",
        "BarberShopFrame", "TimeManagerFrame", "ItemSocketingFrame",
        // 4.1645 the UIParent-parented windows beside those panels.
        "ContainerFrame13", "OpenMailFrame", "QuestLogDetailFrame", "StackSplitFrame", "ColorPickerFrame",
        "LFDDungeonReadyDialog", "LFDRoleCheckPopup", "RolePollPopup", "PVPParentFrame",
    };
    for (const char* name : required) {
        bool listed = false;
        for (auto panel : kPadPanels) if (panel == name) listed = true;
        require(listed, std::string("pad panel list carries ") + name);
    }
    std::puts("PASS every 3.3.5a UI panel window is in the pad panel list");

    size_t walked = 0, steps = 0;
    unsigned index = 0;
    for (auto panelName : kPadPanels) {
        const std::string panel(panelName);
        // The world map has its own pad navigation (LocalFrameXml::worldMapOwnsPad); padPanelAllows keeps it out.
        if (panel == "WorldMapFrame") continue;
        WidgetTree tree;
        const auto root = make(tree, panel, 0, 0, -40, 400, 520);
        tree.get(root)->mouseEnabled = false;
        const Shape shape = static_cast<Shape>(index++ % 4);
        const auto controls = build(tree, root, panel, shape);
        const auto eligible = [&](const Widget* w) {
            return w && w->visible && w->enabled && w->mouseEnabled && w->objectType == "Button" &&
                   padPanelAllows(tree, *tree.get(root), *w);
        };
        for (auto id : controls) require(eligible(tree.get(id)), panel + ": control " + tree.get(id)->name + " is eligible");
        // From every control, the set reached by any sequence of D-pad presses must be every control.
        for (auto start : controls) {
            std::set<uint32_t> seen{start};
            std::queue<uint32_t> open;
            open.push(start);
            while (!open.empty()) {
                const auto at = open.front(); open.pop();
                const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (const auto& d : dirs) {
                    const auto* next = padDirectionalStep(tree, tree.get(at), d[0], d[1], eligible);
                    ++steps;
                    require(next != nullptr, panel + ": a step never loses focus");
                    if (seen.insert(next->id).second) open.push(next->id);
                }
            }
            for (auto id : controls)
                require(seen.count(id) != 0, panel + ": " + tree.get(id)->name + " reachable from " + tree.get(start)->name);
        }
        ++walked;
    }
    std::printf("PASS focus walk: %zu panels, every control reachable from every control (%zu steps)\n", walked, steps);

    // The step never leaves the panel for a control another panel owns (no focus escape behind the window).
    WidgetTree t;
    const auto gossip = make(t, "GossipFrame", 0, 0, 0, 300, 400); t.get(gossip)->mouseEnabled = false;
    const auto row = make(t, "GossipTitleButton1", gossip, 20, 300, 260, 18);
    const auto bag = make(t, "ContainerFrame1", 0, 600, 0, 200, 300); t.get(bag)->mouseEnabled = false;
    make(t, "ContainerFrame1Item1", bag, 620, 300);
    t.get(bag)->shown = false; // a hidden bag's slot is not a target
    const auto eligible = [&](const Widget* w) {
        return w && w->objectType == "Button" && w->mouseEnabled && padWidgetShown(t, w) &&
               padPanelAllows(t, *t.get(gossip), *w);
    };
    require(padDirectionalStep(t, t.get(row), 1, 0, eligible)->id == row, "Right stays on the gossip row with the bag hidden");
    std::puts("PASS focus stays inside the shown panels");

    // 4.1507 the dump format round-trips (writer and reader of ui/framexml_pad_tree_dump.hpp).
    {
        std::istringstream in(padDumpPanel(t, gossip, eligible));
        PadPanelDump dump;
        require(padLoadPanelDump(in, dump), "a written dump reads back");
        require(dump.panel == "GossipFrame" && dump.controls.size() == 1 && dump.controls[0].name == "GossipTitleButton1" &&
                dump.controls[0].width == 260 && dump.controls[0].height == 18, "the dump keeps the panel and its control");
        std::puts("PASS pad tree dump round trip");
    }

    // 4.1507 real trees: every *.padtree the client wrote (WOWEE_PAD_TREE_DUMP_DIR) under WOWEE_PAD_TREE_DUMPS is
    // walked like the synthetic layouts. Without the variable this part is skipped - the repo has no interface files.
    if (const char* dir = std::getenv("WOWEE_PAD_TREE_DUMPS"); dir && *dir) {
        size_t realPanels = 0;
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            if (entry.path().extension() != ".padtree") continue;
            std::ifstream file(entry.path());
            PadPanelDump dump;
            require(padLoadPanelDump(file, dump), "readable dump " + entry.path().string());
            if (dump.controls.empty()) continue;
            WidgetTree tree;
            const auto root = make(tree, dump.panel, 0, 0, 0, 1, 1);
            tree.get(root)->mouseEnabled = false;
            std::vector<uint32_t> controls;
            for (const auto& c : dump.controls) {
                const auto id = make(tree, c.name, root, c.left, c.bottom, c.width, c.height);
                tree.get(id)->objectType = c.objectType;
                controls.push_back(id);
            }
            const auto eligibleReal = [&](const Widget* w) {
                return w && w->id != root && w->parent == root && w->visible && w->enabled && w->mouseEnabled;
            };
            for (auto start : controls) {
                std::set<uint32_t> seen{start};
                std::queue<uint32_t> open;
                open.push(start);
                while (!open.empty()) {
                    const auto at = open.front(); open.pop();
                    const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (const auto& d : dirs) {
                        const auto* next = padDirectionalStep(tree, tree.get(at), d[0], d[1], eligibleReal);
                        if (next && seen.insert(next->id).second) open.push(next->id);
                    }
                }
                for (auto id : controls)
                    require(seen.count(id) != 0, dump.panel + " (real tree): " + tree.get(id)->name + " reachable from " +
                                                     tree.get(start)->name);
            }
            ++realPanels;
        }
        std::printf("PASS real tree walk: %zu panels from %s\n", realPanels, dir);
    } else {
        std::puts("SKIP real tree walk (set WOWEE_PAD_TREE_DUMPS to a directory of client-written *.padtree dumps)");
    }
    return 0;
}
