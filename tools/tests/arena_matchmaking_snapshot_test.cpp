#include "game/local_arena_score_snapshot.hpp"
#include <cassert>
#include <cstdio>
using namespace wowee::game;
struct Writer {
    std::vector<uint8_t> bytes;
    void u8(uint8_t v){bytes.push_back(v);}
    void u32(uint32_t v){for(int i=0;i<4;++i)u8(uint8_t(v>>(8*i)));}
    void u64(uint64_t v){for(int i=0;i<8;++i)u8(uint8_t(v>>(8*i)));}
    void name(const std::string& s){u8(uint8_t(s.size()));for(auto c:s)u8(uint8_t(c));}
};
struct Reader {
    const std::vector<uint8_t>& bytes;size_t pos=0;bool valid=true;
    uint8_t u8(){if(pos>=bytes.size()){valid=false;return 0;}return bytes[pos++];}
    uint32_t u32(){uint32_t v=0;for(int i=0;i<4;++i)v|=uint32_t(u8())<<(8*i);return v;}
    uint64_t u64(){uint64_t v=0;for(int i=0;i<8;++i)v|=uint64_t(u8())<<(8*i);return v;}
    std::string name(){const auto n=u8();std::string s;for(unsigned i=0;i<n;++i)s+=char(u8());return s;}
};
int main(){
    LocalArenaMatchResult result;result.match=1;result.profile=4;result.map=559;
    result.arenaSize=2;result.winner=0;result.rated=true;result.teamIds={7,9};
    for(uint64_t guid=1;guid<=4;++guid){LocalArenaScoreRow row;
        row.identity={guid,"Player",uint8_t(guid>2),1,1};row.score.guid=guid;result.rows.push_back(row);}
    Writer old;assert(writeLocalArenaMatchResult(old,result,63));
    Reader legacy{old.bytes};LocalArenaMatchResult decoded;
    assert(readLocalArenaMatchResult(legacy,decoded,63)&&decoded==result&&!decoded.matchmakingCaptured);
    result.matchmakingCaptured=true;result.matchmakingRatings={0,5000};
    Writer refused;assert(!writeLocalArenaMatchResult(refused,result,63)&&refused.bytes.empty());
    Writer current;assert(writeLocalArenaMatchResult(current,result,64)&&current.bytes.size()==old.bytes.size()+9);
    Reader reader{current.bytes};assert(readLocalArenaMatchResult(reader,decoded,64)&&decoded==result&&reader.pos==current.bytes.size());
    const auto intact=decoded;
    for(size_t trim=1;trim<=9;++trim){auto truncated=current.bytes;truncated.resize(truncated.size()-trim);
        Reader broken{truncated};assert(!readLocalArenaMatchResult(broken,decoded,64)&&decoded==intact);}
    auto invalid=current.bytes;invalid[invalid.size()-9]=2;
    Reader flag{invalid};assert(!readLocalArenaMatchResult(flag,decoded,64)&&decoded==intact);
    result.matchmakingRatings[1]=5001;assert(!validLocalArenaMatchResult(result));
    result.matchmakingCaptured=false;result.matchmakingRatings={1,0};assert(!validLocalArenaMatchResult(result));
    puts("PASS actual Arena Save64 MMR codec: captured zero/max, legacy63 without invented snapshot, downgrade refused, truncation/flag/range and unchanged failed-decode output");
}
