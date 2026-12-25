#pragma once

#include "game/local_arena_score_snapshot.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace wowee::game {

inline constexpr size_t kLocalArenaScorePageRows=16; // 4.890 a row's honorable kills; 4.910 Alterac Valley's three columns: 16 rows a page
inline constexpr size_t kLocalArenaScoreMaxPages=
    (kLocalArenaScoreMaxRows+kLocalArenaScorePageRows-1)/kLocalArenaScorePageRows;
inline constexpr size_t kLocalArenaScorePageEnvelopeBytes=4+1+1+1;
static_assert(20+kLocalArenaScorePageEnvelopeBytes+kLocalArenaScoreViewBytes+
    kLocalArenaScorePageRows*(kLocalArenaScoreRowBytes+4+12)+1<=1400); // 4.890 honorable kills, 4.910 towers and mines

struct LocalArenaScorePage {
    uint32_t tick=0;
    uint8_t index=0,count=0,totalRows=0;
    LocalArenaScoreView view; // Header plus this page's rows.
};

inline bool sameLocalArenaScorePageHeader(const LocalArenaScoreView& a,const LocalArenaScoreView& b) {
    auto left=a,right=b;left.rows.clear();right.rows.clear();return left==right;
}

template<class Writer>
bool writeLocalArenaScorePage(Writer& w,const LocalArenaScoreView& view,uint32_t tick,uint8_t pageIndex) {
    if(!tick||!validLocalArenaScoreView(view))return false;
    const auto pageCount=(view.rows.size()+kLocalArenaScorePageRows-1)/kLocalArenaScorePageRows;
    if(pageCount>kLocalArenaScoreMaxPages||pageIndex>=pageCount)return false;
    const auto first=size_t(pageIndex)*kLocalArenaScorePageRows;
    const auto count=std::min(kLocalArenaScorePageRows,view.rows.size()-first);
    w.u32(tick);w.u8(pageIndex);w.u8(uint8_t(pageCount));w.u8(uint8_t(view.rows.size()));
    w.u64(view.owner);w.u64(view.match);w.u64(view.directorRevision);
    w.u32(view.profile);w.u32(view.map);w.u32(view.instance);w.u32(view.positionRevision);
    w.u8(view.bracket);w.u8(view.arenaSize);w.u8(view.phase);w.u8(view.winner);w.u8(uint8_t(count));
    for(size_t n=first;n<first+count;++n) {
        const auto& row=view.rows[n];const auto& i=row.identity;const auto& s=row.score;
        w.u64(i.guid);w.name(i.name);w.u8(i.team);w.u8(i.classId);w.u8(i.race);
        w.u64(s.damageDone);w.u64(s.healingDone);w.u32(s.killingBlows);w.u32(s.deaths);
        w.u32(s.flagCaptures);w.u32(s.flagReturns);w.u32(s.bonusHonor);w.u32(s.honorableKills);
        w.u32(s.towersAssaulted);w.u32(s.towersDefended);w.u32(s.minesCaptured); // 4.910
    }
    w.u8(view.rated?1:0);
    if(view.rated)for(size_t side=0;side<2;++side) {
        w.name(view.teamNames[side]);w.u32(view.teamRatingBefore[side]);w.u32(view.teamRatingAfter[side]);
    }
    return true;
}

template<class Reader>
bool readLocalArenaScorePage(Reader& r,LocalArenaScorePage& out) {
    LocalArenaScorePage page;auto& view=page.view;
    page.tick=r.u32();page.index=r.u8();page.count=r.u8();page.totalRows=r.u8();
    if(!page.tick||!page.count||page.count>kLocalArenaScoreMaxPages||page.index>=page.count||
       page.totalRows<2||page.totalRows>kLocalArenaScoreMaxRows||
       page.count!=(page.totalRows+kLocalArenaScorePageRows-1)/kLocalArenaScorePageRows)return false;
    view.owner=r.u64();view.match=r.u64();view.directorRevision=r.u64();
    view.profile=r.u32();view.map=r.u32();view.instance=r.u32();view.positionRevision=r.u32();
    view.bracket=r.u8();view.arenaSize=r.u8();view.phase=r.u8();view.winner=r.u8();
    const auto rows=r.u8();
    const auto first=size_t(page.index)*kLocalArenaScorePageRows;
    const auto expected=std::min(kLocalArenaScorePageRows,size_t(page.totalRows)-first);
    if(rows!=expected||!validLocalArenaScoreViewHeader(view,page.totalRows))return false;
    const bool wsg=view.arenaSize==0&&view.map==489;
    const bool arathi=view.arenaSize==0&&(view.map==kLocalArathiBasinMap||view.map==566||view.map==30||view.map==607||view.map==628); // 4.904 EY, 4.910 AV, 4.944 SA, 4.950 IC score like Arathi Basin
    view.rows.reserve(rows);
    for(unsigned n=0;n<rows;++n) {
        LocalArenaScoreRow row;auto& i=row.identity;auto& s=row.score;
        i.guid=r.u64();i.name=r.name();i.team=r.u8();i.classId=r.u8();i.race=r.u8();
        s.guid=i.guid;s.damageDone=r.u64();s.healingDone=r.u64();s.killingBlows=r.u32();s.deaths=r.u32();
        s.flagCaptures=r.u32();s.flagReturns=r.u32();s.bonusHonor=r.u32();s.honorableKills=r.u32();
        s.towersAssaulted=r.u32();s.towersDefended=r.u32();s.minesCaptured=r.u32(); // 4.910
        if(!validLocalArenaScoreIdentity(i)||s.guid!=i.guid||(view.arenaSize&&s.honorableKills)||
           (view.map!=30&&(s.towersAssaulted||s.towersDefended||s.minesCaptured))||
           (!wsg&&!arathi&&(s.flagCaptures||s.flagReturns||s.bonusHonor))||
           (!view.rows.empty()&&i.guid<=view.rows.back().identity.guid))return false;
        view.rows.push_back(std::move(row));
    }
    const auto rated=r.u8();if(rated>1)return false;view.rated=rated!=0;
    if(view.rated)for(size_t side=0;side<2;++side) {
        view.teamNames[side]=r.name();view.teamRatingBefore[side]=r.u32();view.teamRatingAfter[side]=r.u32();
    }
    if(!r.done()||!validLocalArenaScoreViewHeader(view,page.totalRows))return false;
    out=std::move(page);return true;
}

class LocalArenaScorePageAssembler {
public:
    void reset(){tick_=0;parts_=totalRows_=0;header_={};pages_.clear();}
    uint32_t tick()const{return tick_;}
    bool begin(const LocalArenaScorePage& page) {
        reset();
        if(!page.tick||!page.count||page.count>kLocalArenaScoreMaxPages||page.index>=page.count||
           page.count!=(page.totalRows+kLocalArenaScorePageRows-1)/kLocalArenaScorePageRows||
           !validLocalArenaScoreViewHeader(page.view,page.totalRows))return false;
        tick_=page.tick;parts_=page.count;totalRows_=page.totalRows;
        header_=page.view;header_.rows.clear();pages_.resize(parts_);
        return add(page);
    }
    bool add(const LocalArenaScorePage& page) {
        if(!tick_||page.tick!=tick_||page.count!=parts_||page.totalRows!=totalRows_||
           page.index>=pages_.size()||!sameLocalArenaScorePageHeader(header_,page.view))return false;
        const auto first=size_t(page.index)*kLocalArenaScorePageRows;
        const auto expected=std::min(kLocalArenaScorePageRows,size_t(totalRows_)-first);
        if(page.view.rows.size()!=expected||!validLocalArenaScoreViewHeader(page.view,totalRows_))return false;
        const bool wsg=page.view.arenaSize==0&&page.view.map==489;
        const bool arathi=page.view.arenaSize==0&&(page.view.map==kLocalArathiBasinMap||page.view.map==566||page.view.map==30||page.view.map==607||page.view.map==628); // 4.904 EY, 4.910 AV, 4.944 SA, 4.950 IC score like Arathi Basin
        uint64_t previous=0;
        for(const auto& row:page.view.rows) {
            const auto& identity=row.identity;
            if(!validLocalArenaScoreIdentity(identity)||identity.guid<=previous||row.score.guid!=identity.guid||
               (!wsg&&!arathi&&(row.score.flagCaptures||row.score.flagReturns||row.score.bonusHonor))||
               (page.view.map!=30&&(row.score.towersAssaulted||row.score.towersDefended||row.score.minesCaptured)))return false;
            previous=identity.guid;
        }
        auto& saved=pages_[page.index];
        if(saved)return *saved==page.view.rows;
        saved=page.view.rows;return true;
    }
    bool complete(LocalArenaScoreView& out)const {
        if(!tick_||pages_.empty()||std::any_of(pages_.begin(),pages_.end(),[](const auto& p){return !p;}))return false;
        LocalArenaScoreView result=header_;result.rows.reserve(totalRows_);
        for(const auto& page:pages_)result.rows.insert(result.rows.end(),page->begin(),page->end());
        if(result.rows.size()!=totalRows_||!validLocalArenaScoreView(result))return false;
        out=std::move(result);return true;
    }
private:
    uint32_t tick_=0;
    uint8_t parts_=0,totalRows_=0;
    LocalArenaScoreView header_;
    std::vector<std::optional<std::vector<LocalArenaScoreRow>>> pages_;
};

} // namespace wowee::game
