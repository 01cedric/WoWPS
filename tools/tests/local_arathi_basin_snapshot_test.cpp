#include "game/local_arathi_basin_snapshot.hpp"
#include "game/local_arena_score_pages.hpp"
#include "game/local_arena_scoreboard.hpp"
#include "game/bg_score_defs.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>

using namespace wowee::game;

struct Writer {
    std::vector<uint8_t> bytes;
    void u8(uint8_t v) { bytes.push_back(v); }
    void u16(uint16_t v) { u8(uint8_t(v)); u8(uint8_t(v >> 8)); }
    void u32(uint32_t v) { u16(uint16_t(v)); u16(uint16_t(v >> 16)); }
    void u64(uint64_t v) { u32(uint32_t(v)); u32(uint32_t(v >> 32)); }
    void name(const std::string& value) { for(size_t i=0;i<17;++i)u8(i<value.size()?uint8_t(value[i]):0); }
};
struct Reader {
    const std::vector<uint8_t>& bytes;
    size_t pos = 0;
    uint8_t u8() { if(pos>=bytes.size()){valid=false;return 0;}return bytes[pos++]; }
    uint16_t u16() { const auto a=u8(); return uint16_t(a | (uint16_t(u8()) << 8)); }
    uint32_t u32() { const auto a=u16(); return uint32_t(a) | (uint32_t(u16()) << 16); }
    uint64_t u64() { const auto a=u32(); return uint64_t(a) | (uint64_t(u32()) << 32); }
    std::string name() { std::string out;bool ended=false;for(size_t i=0;i<17;++i){const auto c=u8();if(!c)ended=true;else if(ended||i==16)valid=false;else out.push_back(char(c));}return out; }
    bool valid=true;
    bool done() const { return valid&&pos == bytes.size(); }
};

static LocalAbView sample() {
    LocalAbView v;
    v.owner=1; v.match=77; v.directorRevision=5;
    v.profile=3; v.map=kLocalArathiBasinMap; v.instance=2; v.positionRevision=9;
    v.score={300,120}; v.controlled={2,1};
    v.nodes={LocalAbNodePhase::AllianceOccupied, LocalAbNodePhase::HordeOccupied,
        LocalAbNodePhase::AllianceOccupied, LocalAbNodePhase::AllianceContested,
        LocalAbNodePhase::Neutral};
    v.captureRemainingMs={0,0,0,41750,0};
    v.bracket=0; v.phase=4; v.winner=2;
    return v;
}

static LocalBgOwnerView ownerView() {
    LocalBgOwnerView bg; bg.owner=1; bg.revision=5;
    LocalBgQueueView slot; slot.ticket=8; slot.match=77; slot.profile=3; slot.map=kLocalArathiBasinMap;
    slot.bracket=0; slot.phase=4; slot.team=0; slot.winner=2; slot.instanceId=2;
    bg.slots.push_back(slot);
    bg.players={{1,0,true,true},{2,0,true,true},{3,1,true,true},{4,1,true,true}};
    return bg;
}

int main() {
    auto blocked=ownerView();assert(!localBgMovementBlocked(blocked,1,529,2));
    blocked.slots[0].phase=5;blocked.slots[0].winner=0;
    assert(localBgMovementBlocked(blocked,1,529,2));
    assert(!localBgMovementBlocked(blocked,2,529,2)&&!localBgMovementBlocked(blocked,1,0,2)&&
           !localBgMovementBlocked(blocked,1,529,3)&&!localBgMovementBlocked(blocked,1,529,0));
    blocked.players[0].departed=true;assert(!localBgMovementBlocked(blocked,1,529,2));
    blocked.players[0].departed=false;blocked.players[0].entered=false;
    assert(!localBgMovementBlocked(blocked,1,529,2));
    auto v=sample(); assert(validLocalAbView(v));
    Writer writer; assert(writeLocalAbView(writer,v));
    assert(writer.bytes.size()==kLocalAbViewBytes);
    Reader reader{writer.bytes}; LocalAbView decoded;
    assert(readLocalAbView(reader,decoded)&&decoded==v);

    const auto states=localAbWorldStates(v);
    const auto* scoreDef=findBgScoreDef(kLocalArathiBasinMap);
    assert(scoreDef&&scoreDef->allianceKey==1776&&scoreDef->hordeKey==1777);
    assert(states.size()==32&&states.at(1779)==2&&states.at(1778)==1);
    assert(states.at(1776)==300&&states.at(1777)==120&&states.at(1780)==1600&&states.at(1955)==1400);
    assert(states.at(1842)==0&&states.at(1767)==1&&states.at(1768)==0&&states.at(1769)==0&&states.at(1770)==0);
    assert(states.at(1846)==0&&states.at(1782)==0&&states.at(1783)==1);
    assert(states.at(1845)==0&&states.at(1772)==1);
    assert(states.at(1844)==0&&states.at(1794)==1);
    assert(states.at(1843)==1&&states.at(1787)==0);
    constexpr std::array<uint32_t,LocalArathiBasin::NodeCount> neutralIds={1842,1846,1845,1844,1843};
    constexpr std::array<uint32_t,LocalArathiBasin::NodeCount> captureBaseIds={1767,1782,1772,1792,1787};
    for(size_t node=0;node<LocalArathiBasin::NodeCount;++node)for(uint8_t raw=0;raw<=4;++raw) {
        auto one=v;one.nodes.fill(LocalAbNodePhase::Neutral);one.captureRemainingMs={};one.controlled={};
        one.nodes[node]=LocalAbNodePhase(raw);
        if(raw==1)one.controlled[0]=1;
        if(raw==2)one.controlled[1]=1;
        if(raw>=3)one.captureRemainingMs[node]=kLocalAbNodeCaptureMs;
        const auto mapping=localAbWorldStates(one);assert(mapping.size()==32);
        for(size_t i=0;i<LocalArathiBasin::NodeCount;++i) {
            assert(mapping.at(neutralIds[i])==uint32_t(i!=node||raw==0));
            for(uint8_t phase=1;phase<=4;++phase)
                assert(mapping.at(captureBaseIds[i]+phase-1)==uint32_t(i==node&&raw==phase));
        }
    }
    auto hordeContested=v;hordeContested.nodes[4]=LocalAbNodePhase::HordeContested;
    hordeContested.captureRemainingMs[4]=1;const auto contestedStates=localAbWorldStates(hordeContested);
    assert(contestedStates.at(1843)==0&&contestedStates.at(1790)==1&&
        contestedStates.at(1787)==0&&contestedStates.at(1788)==0&&contestedStates.at(1789)==0);
    auto noMatch=v;noMatch.match=0;noMatch.profile=0;noMatch.map=0;noMatch.instance=0;
    noMatch.positionRevision=0;noMatch.remainingMs=0;noMatch.score={};noMatch.controlled={};
    noMatch.nodes={};noMatch.captureRemainingMs={};noMatch.phase=0;noMatch.winner=2;
    assert(localAbWorldStates(noMatch).empty());

    const auto bg=ownerView();
    assert(localAbCurrent(v,bg,1,kLocalArathiBasinMap,2,9,false));
    assert(!localAbCurrent(v,bg,5,kLocalArathiBasinMap,2,9,false));
    assert(!localAbCurrent(v,bg,1,kLocalArathiBasinMap,2,10,false));
    assert(!localAbCurrent(v,bg,1,kLocalArathiBasinMap,2,9,true));

    auto bad=v; bad.controlled[0]=1; assert(!validLocalAbView(bad));
    bad=v; bad.captureRemainingMs[0]=1; assert(!validLocalAbView(bad));
    bad=v; bad.score[1]=kLocalAbMaxTeamScore+1; assert(!validLocalAbView(bad));
    bad=v; bad.nodes[4]=LocalAbNodePhase(255); assert(!validLocalAbView(bad));
    bad=v; bad.winner=0; assert(!validLocalAbView(bad));
    bad=v; bad.map=489; assert(!validLocalAbView(bad));

    auto finished=v; finished.phase=5; finished.winner=0; finished.score[0]=kLocalAbMaxTeamScore;
    assert(validLocalAbView(finished));
    auto preparing=v; preparing.phase=3; preparing.score={}; preparing.controlled={};
    preparing.nodes={}; preparing.captureRemainingMs={};
    assert(validLocalAbView(preparing));

    LocalArenaScoreView score;score.owner=1;score.match=77;score.directorRevision=5;
    score.profile=3;score.map=kLocalArathiBasinMap;score.instance=2;score.positionRevision=9;
    score.phase=4;score.winner=2;score.arenaSize=0;
    for(uint64_t guid=1;guid<=80;++guid) {
        auto name="Ab"+std::to_string(guid);name.resize(16,'x');
        LocalArenaScoreRow row;row.identity={guid,std::move(name),uint8_t(guid<=40?0:1),1,uint8_t(guid<=40?1:2)};
        row.score.guid=guid;row.score.damageDone=guid*100;row.score.flagCaptures=uint32_t(guid%4);
        row.score.flagReturns=uint32_t(guid%3);row.score.bonusHonor=uint32_t(guid*2);score.rows.push_back(std::move(row));
    }
    assert(validLocalArenaScoreView(score));
    const auto board=localArenaScoreboard(score);
    assert(!board.isArena&&board.players.size()==80);
    assert(board.players.front().bonusHonor==2);
    assert((board.players.front().bgStats==std::vector<std::pair<std::string,uint32_t>>{
        {"Bases Assaulted",1},{"Bases Defended",1}}));
    LocalArenaScorePage pages[kLocalArenaScoreMaxPages];
    auto honored=score;honored.rows.front().score.bonusHonor=992;
    Writer honorPage;assert(writeLocalArenaScorePage(honorPage,honored,123,0));
    Reader honorReader{honorPage.bytes};LocalArenaScorePage honorDecoded;
    assert(readLocalArenaScorePage(honorReader,honorDecoded));
    assert(honorDecoded.view.rows.front().score.bonusHonor==992);
    for(uint8_t index=0;index<kLocalArenaScoreMaxPages;++index) {
        Writer pageWriter;assert(writeLocalArenaScorePage(pageWriter,score,123,index));
        assert(pageWriter.bytes.size()+20<=1400);
        Reader pageReader{pageWriter.bytes};assert(readLocalArenaScorePage(pageReader,pages[index]));
        assert(pages[index].index==index&&pages[index].count==kLocalArenaScoreMaxPages&&pages[index].totalRows==80);
    }
    Writer badPageIndex;assert(!writeLocalArenaScorePage(badPageIndex,score,123,uint8_t(kLocalArenaScoreMaxPages)));
    Writer zeroTick;assert(!writeLocalArenaScorePage(zeroTick,score,0,0));
    LocalArenaScorePageAssembler assembler;assert(assembler.begin(pages[3]));
    LocalArenaScoreView assembled;assert(!assembler.complete(assembled));
    assert(assembler.add(pages[1])&&assembler.add(pages[0])&&assembler.add(pages[2]));
    assert(assembler.add(pages[0]));
    // 4.950 16 rows a page since 4.910: the fifth page too.
    assert(!assembler.complete(assembled)&&assembler.add(pages[4]));
    assert(assembler.complete(assembled)&&assembled==score);
    auto inconsistent=pages[2];++inconsistent.view.directorRevision;
    LocalArenaScorePageAssembler headerGuard;assert(headerGuard.begin(pages[3]));assert(!headerGuard.add(inconsistent));
    LocalArenaScorePageAssembler rowGuard;assert(rowGuard.begin(pages[0]));
    auto duplicateAcrossPages=pages[1];duplicateAcrossPages.view.rows.front().identity.guid=kLocalArenaScorePageRows;
    duplicateAcrossPages.view.rows.front().score.guid=kLocalArenaScorePageRows;assert(rowGuard.add(duplicateAcrossPages));
    assert(rowGuard.add(pages[2])&&rowGuard.add(pages[3])&&rowGuard.add(pages[4])&&!rowGuard.complete(assembled));
    LocalArenaScorePageAssembler sizeGuard;assert(sizeGuard.begin(pages[2]));
    auto shortRows=pages[3];shortRows.view.rows.pop_back();assert(!sizeGuard.add(shortRows));
    auto truncatedPage=Writer{};assert(writeLocalArenaScorePage(truncatedPage,score,124,3));
    truncatedPage.bytes.pop_back();LocalArenaScorePage rejectedPage;
    for(size_t cut=0;cut<=truncatedPage.bytes.size();++cut) {
        std::vector<uint8_t> prefix(truncatedPage.bytes.begin(),truncatedPage.bytes.begin()+cut);
        Reader truncatedPageReader{prefix};assert(!readLocalArenaScorePage(truncatedPageReader,rejectedPage));
    }

    auto truncated=writer.bytes; truncated.pop_back();
    Reader shortReader{truncated}; LocalAbView unchanged=v;
    assert(!readLocalAbView(shortReader,unchanged)&&unchanged==v);
    std::cout << "PASS AB owner/revision binding, MTU-bounded snapshot codec, node timers, scores and fail-closed validation\n";
}
