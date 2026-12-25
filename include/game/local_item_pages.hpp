#pragma once
// the readable items (item_template.PageText / PageMaterial) and their page_text chains, from
// generate_item_pages.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalItemPageStart { uint32_t item, page, material, language; };
struct LocalItemPage { uint32_t id, next; const char* text; };
inline constexpr LocalItemPageStart kLocalItemPageStarts[] = {
#define LOCAL_ITEM_PAGES
#include "game/local_item_pages_generated.inc"
#undef LOCAL_ITEM_PAGES
};
inline constexpr LocalItemPage kLocalItemPages[] = {
#include "game/local_item_pages_generated.inc"
};
inline const LocalItemPageStart* localItemPageStart(uint32_t item) {
    const auto it = std::lower_bound(std::begin(kLocalItemPageStarts), std::end(kLocalItemPageStarts), item,
        [](const LocalItemPageStart& r, uint32_t i) { return r.item < i; });
    return it != std::end(kLocalItemPageStarts) && it->item == item ? &*it : nullptr;
}
inline const LocalItemPage* localItemPage(uint32_t id) {
    const auto it = std::lower_bound(std::begin(kLocalItemPages), std::end(kLocalItemPages), id,
        [](const LocalItemPage& r, uint32_t i) { return r.id < i; });
    return it != std::end(kLocalItemPages) && it->id == id ? &*it : nullptr;
}
}
