#pragma once
#include "ui/widget_tree.hpp"

namespace wowee::ui {
// Size hidden panels once for anchor references. Afterwards follow the current
// Show/Hide state (not the previous layout's visibility). Visiting the direct
// children of a shown frame includes hidden sibling anchors and button artwork.
template<class Size>
inline void sizeActiveRegions(WidgetTree& tree, bool initial, Size size) {
    if (initial) {
        for (uint32_t id : tree.sizingCandidates())
            if (auto* w = tree.get(id)) size(*w);
        return;
    }
    auto visit = [&](auto&& descend, uint32_t id, unsigned depth) -> void {
        auto* w = tree.get(id);
        if (!w || depth >= 256) return;
        if (w->kind != WidgetKind::Frame || w->isTooltip || w->objectType == "GameTooltip") size(*w);
        if (w->shown) for (auto child : w->children) descend(descend, child, depth + 1);
    };
    visit(visit, tree.rootId(), 0);
}
}
