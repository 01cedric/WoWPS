#include "game/token_list.hpp"
#include "pipeline/dbc_loader.hpp"

#include <algorithm>
#include <map>

namespace wowee {
namespace game {

void TokenList::loadCategories(const pipeline::DBCFile* dbc) {
    if (!dbc || !dbc->isLoaded() || dbc->getFieldCount() < 3) return;
    for (uint32_t r = 0; r < dbc->getRecordCount(); ++r) {
        std::string name;
        for (uint32_t f = 2; f < std::min(dbc->getFieldCount(), 18u) && name.empty(); ++f) name = dbc->getString(r, f);
        addCategory(dbc->getUInt32(r, 0), std::move(name), dbc->getUInt32(r, 1));
    }
}

void TokenList::addCategory(uint32_t id, std::string name, uint32_t flags) {
    categories_[id] = {std::move(name), flags};
}

void TokenList::setSources(std::vector<Source> sources) {
    sources_.clear();
    for (auto& s : sources)
        if (s.count > 0 && s.currencyId) sources_.push_back(std::move(s));
    // A watched currency the player no longer holds drops off the backpack.
    std::erase_if(watched_, [&](uint32_t id) {
        return std::none_of(sources_.begin(), sources_.end(), [id](const Source& s) { return s.currencyId == id; });
    });
    rebuild();
}

void TokenList::rebuild() {
    rows_.clear();
    watchedRows_.clear();
    // Headers by name, "Unused" last; currencies by name inside a header.
    std::map<std::pair<int, std::string>, std::pair<uint32_t, std::vector<const Source*>>> groups;
    for (const auto& s : sources_) {
        const uint32_t cat = unused_.count(s.currencyId) ? kUnusedCategory : s.categoryId;
        auto it = categories_.find(cat);
        const std::string name = it != categories_.end() ? it->second.name : std::string("Miscellaneous");
        auto& g = groups[{cat == kUnusedCategory ? 1 : 0, name}];
        g.first = cat;
        g.second.push_back(&s);
    }
    for (auto& [key, group] : groups) {
        Row h;
        h.name = key.second;
        h.header = true;
        h.categoryId = group.first;
        h.expanded = !collapsed_.count(group.first);
        rows_.push_back(h);
        if (!h.expanded) continue;
        auto& list = group.second;
        std::sort(list.begin(), list.end(), [](const Source* a, const Source* b) {
            return a->name != b->name ? a->name < b->name : a->currencyId < b->currencyId;
        });
        for (const Source* s : list) {
            Row r;
            r.name = s->name;
            r.icon = s->icon;
            r.count = s->count;
            r.itemId = s->itemId;
            r.categoryId = s->categoryId;
            r.currencyId = s->currencyId;
            r.unused = unused_.count(s->currencyId) != 0;
            r.watched = std::find(watched_.begin(), watched_.end(), s->currencyId) != watched_.end();
            r.extraCurrencyType = s->itemId == kArenaPointsItem ? 1u : s->itemId == kHonorPointsItem ? 2u : 0u;
            rows_.push_back(r);
        }
    }
    for (uint32_t id : watched_) {
        for (const auto& s : sources_) {
            if (s.currencyId != id) continue;
            Row r;
            r.name = s.name; r.icon = s.icon; r.count = s.count; r.itemId = s.itemId;
            r.currencyId = s.currencyId; r.categoryId = s.categoryId; r.watched = true;
            r.extraCurrencyType = s.itemId == kArenaPointsItem ? 1u : s.itemId == kHonorPointsItem ? 2u : 0u;
            watchedRows_.push_back(r);
        }
    }
}

const TokenList::Row* TokenList::row(int index) const {
    if (index < 1 || static_cast<size_t>(index) > rows_.size()) return nullptr;
    return &rows_[static_cast<size_t>(index - 1)];
}

void TokenList::expand(int index, bool expand) {
    const Row* r = row(index);
    if (!r || !r->header) return;
    if (expand) collapsed_.erase(r->categoryId);
    else collapsed_.insert(r->categoryId);
    rebuild();
}

void TokenList::setUnused(int index, bool unused) {
    const Row* r = row(index);
    if (!r || r->header) return;
    if (unused) {
        unused_.insert(r->currencyId);
        std::erase(watched_, r->currencyId);   // an unused currency is not watched
    } else {
        unused_.erase(r->currencyId);
    }
    rebuild();
}

bool TokenList::setBackpack(int index, bool watch) {
    const Row* r = row(index);
    if (!r || r->header) return false;
    const uint32_t id = r->currencyId;
    const auto it = std::find(watched_.begin(), watched_.end(), id);
    if (!watch) {
        if (it != watched_.end()) watched_.erase(it);
    } else if (it == watched_.end()) {
        if (watched_.size() >= kMaxWatched) return false;
        watched_.push_back(id);
    }
    rebuild();
    return true;
}

const TokenList::Row* TokenList::backpack(int index) const {
    if (index < 1 || static_cast<size_t>(index) > watchedRows_.size()) return nullptr;
    return &watchedRows_[static_cast<size_t>(index - 1)];
}

} // namespace game
} // namespace wowee
