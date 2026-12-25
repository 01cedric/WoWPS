#pragma once
// a text dump of a pad panel's eligible controls, taken from the live FrameXML tree the client builds from
// its archives, and its reader. The runtime writes one file per panel the first time the pad focuses it when
// WOWEE_PAD_TREE_DUMP_DIR is set (src/addons/local_framexml_input.cpp); tools/tests/framexml_pad_focus_walk_test.cpp
// replays every dump in WOWEE_PAD_TREE_DUMPS with the same padDirectionalStep reachability walk it runs over its
// synthetic layouts. The repo carries no Blizzard interface files, so real trees only exist where a client
// installation ran with the variable set.
//
// Format (one control per line, tab-separated, after a "panel<TAB>name" header line):
//   control<TAB>name<TAB>objectType<TAB>left<TAB>bottom<TAB>width<TAB>height
#include "ui/widget_tree.hpp"
#include <cstdio>
#include <istream>
#include <sstream>
#include <string>
#include <vector>

namespace wowee::ui {

struct PadDumpControl { std::string name, objectType; float left = 0, bottom = 0, width = 0, height = 0; };
struct PadPanelDump { std::string panel; std::vector<PadDumpControl> controls; };

template<class Eligible>
inline std::string padDumpPanel(const WidgetTree& tree, uint32_t rootId, Eligible eligible) {
    const auto* root = tree.get(rootId);
    if (!root) return {};
    std::string out = "panel\t" + root->name + "\n";
    char line[64];
    for (uint32_t id = 1; id < tree.size(); ++id) if (const auto* w = tree.get(id); eligible(w)) {
        out += "control\t" + (w->name.empty() ? std::string("#") + std::to_string(id) : w->name) + "\t" + w->objectType;
        std::snprintf(line, sizeof line, "\t%.2f\t%.2f\t%.2f\t%.2f\n", w->left, w->bottom, w->rectW, w->rectH);
        out += line;
    }
    return out;
}

inline bool padLoadPanelDump(std::istream& in, PadPanelDump& dump) {
    dump = {};
    std::string raw;
    while (std::getline(in, raw)) {
        if (raw.empty()) continue;
        std::istringstream row(raw);
        std::string tag;
        std::getline(row, tag, '\t');
        if (tag == "panel") { std::getline(row, dump.panel); continue; }
        if (tag != "control") return false;
        PadDumpControl c;
        std::string field;
        if (!std::getline(row, c.name, '\t') || !std::getline(row, c.objectType, '\t')) return false;
        float* values[4] = {&c.left, &c.bottom, &c.width, &c.height};
        for (auto* v : values) {
            if (!std::getline(row, field, '\t')) return false;
            try { *v = std::stof(field); } catch (...) { return false; }
        }
        dump.controls.push_back(std::move(c));
    }
    return !dump.panel.empty();
}

} // namespace wowee::ui
