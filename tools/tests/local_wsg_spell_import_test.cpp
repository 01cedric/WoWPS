#include "game/local_wsg_spell_import.hpp"
#include "game/local_spell_import.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <memory>
using namespace wowee::game;
using Db=wowee::pipeline::DBCFile;
using Rows=std::vector<std::vector<uint32_t>>;
static uint32_t bits(float value){uint32_t b;std::memcpy(&b,&value,4);return b;}
static std::unique_ptr<Db> dbc(const Rows& rows,const std::string& strings=std::string(1,'\0')){
    assert(!rows.empty());std::vector<uint8_t> data{'W','D','B','C'};
    const auto put=[&](uint32_t value){for(unsigned n=0;n<4;++n)data.push_back(uint8_t(value>>(8*n)));};
    put(uint32_t(rows.size()));put(uint32_t(rows.front().size()));put(uint32_t(rows.front().size()*4));put(uint32_t(strings.size()));
    for(const auto& row:rows){assert(row.size()==rows.front().size());for(auto value:row)put(value);}
    data.insert(data.end(),strings.begin(),strings.end());auto db=std::make_unique<Db>();assert(db->load(data));return db;
}
struct Fixture {
    Rows spells,durations={{1,UINT32_MAX,0,UINT32_MAX},{2,3000,0,3000}},icons={{1,1}};
    std::string names=std::string("\0Synthetic WSG\0",15),paths=std::string("\0Interface\\Icons\\Synthetic\0",27);
    Fixture(){
        for(uint32_t id:{23333u,23335u,42792u,46392u,46393u}){
            std::vector<uint32_t> row(234);row[0]=id;row[40]=id==42792?2:1;
            row[133]=1;row[136]=1;row[71]=6;row[86]=1;row[95]=4;row[74]=1;
            row[32]=1u;
            if(id==46392||id==46393){row[95]=87;row[80]=9;row[110]=127;row[4]=0x04000000u;}
            spells.push_back(std::move(row));
        }
    }
    auto read() const {
        auto spellDb=dbc(spells,names),durationDb=dbc(durations),iconDb=dbc(icons,paths);
        return importClientWsgSpellMetadata(spellDb.get(),durationDb.get(),iconDb.get());
    }
};
static void refused(const Fixture& fixture,size_t index,const char* why){
    const auto result=fixture.read();assert(!result[index].reviewed);assert(!result[index].refusal.empty());
    assert(result[index].definition.unsupportedReason==result[index].refusal);
    assert(result[index].refusal.find(why)!=std::string::npos);
}
int main(){
    Fixture original;auto result=original.read();
    std::string metadataError;assert(validLocalWsgSpellMetadata(result,metadataError));
    const auto originalFingerprint=localWsgSpellMetadataFingerprint(result,123);
    auto altered=result;altered[0].noAuraCancel=true;
    assert(!validLocalWsgSpellMetadata(altered,metadataError));
    altered=result;altered[3].damageTakenPct+=1;
    assert(!validLocalWsgSpellMetadata(altered,metadataError));
    assert(localWsgSpellMetadataFingerprint(altered,123)!=originalFingerprint);
    for(size_t n=0;n<5;++n){const auto& row=result[n];assert(row.reviewed&&row.refusal.empty());
        assert(row.definition.id==original.spells[n][0]&&row.definition.triggeredOnly&&row.definition.clientSpell);
        assert(row.definition.name=="Synthetic WSG"&&row.definition.iconPath=="Interface\\Icons\\Synthetic");
        assert(row.auraEffectMask==1&&row.definition.effectMask==1);}
    assert(result[0].positive&&result[0].cancelable()&&result[0].definition.indefiniteDuration);
    assert(result[2].positive&&result[2].definition.durationMs==3000); // no invented Recent negativity
    assert(!result[3].positive&&result[3].damageTakenPct==10&&result[3].damageTakenSchoolMask==127);
    assert(result[3].auraInterruptFlags==0x80001u&&result[4].auraInterruptFlags==0x80001u); // pinned OR source correction
    assert(original.spells[3][32]==1u); // importer never mutates DBC source
    {Fixture f;f.spells[0][4]=0x80000000u;auto r=f.read();assert(r[0].reviewed&&r[0].positive&&r[0].noAuraCancel&&!r[0].cancelable());}
    {Fixture f;f.spells[0][4]=0x40u;auto r=f.read();assert(r[0].reviewed&&r[0].passive&&!r[0].cancelable());}
    {Fixture f;f.spells[0][4]=0x04000000u;f.spells[0][3]=29;auto r=f.read();assert(r[0].reviewed&&!r[0].positive);}
    for(uint32_t misc:{16u,19u,21u,25u}){
        Fixture f;f.spells[0][95]=77;f.spells[0][110]=misc;auto r=f.read();assert(r[0].reviewed&&!r[0].positive);
        f.spells[0][3]=29;r=f.read();assert(r[0].reviewed&&r[0].positive);
    }
    {Fixture f;f.spells[0][95]=77;f.spells[0][110]=12;assert(f.read()[0].positive);}
    {Fixture f;f.spells[0][95]=77;f.spells[0][110]=32;refused(f,0,"mechanic immunity");}
    {Fixture f;f.spells[0][2]=12;refused(f,0,"dispel/mechanic");}
    {Fixture f;f.spells[0][3]=32;refused(f,0,"dispel/mechanic");}
    {Fixture f;f.spells[0][2]=1;f.spells[0][3]=29;auto r=f.read();
        assert(r[0].definition.dispelType==1&&r[0].definition.mechanic==29&&validLocalWsgSpellMetadata(r,metadataError));}
    {Fixture f;f.spells[4][95]=33;f.spells[4][80]=29;f.spells[4][110]=0;auto r=f.read();
        assert(r[4].reviewed&&r[4].speedAuraAmount==30&&r[4].effects[0].auraType==33);}
    {Fixture f;f.spells[3][74]=0;f.spells[3][80]=10;assert(f.read()[3].damageTakenPct==10);}
    {Fixture f;f.spells[0][95]=31;f.spells[0][74]=0;f.spells[0][80]=0;
        f.spells[0][72]=6;f.spells[0][87]=1;f.spells[0][96]=33;refused(f,0,"speed aura shape");}
    {Fixture f;f.spells[0][72]=6;f.spells[0][87]=1;f.spells[0][96]=4;assert(f.read()[0].auraEffectMask==3);}
    {Fixture f;f.spells[0][4]=0x80u;assert(f.read()[0].hidden);}
    for(uint32_t column:{77u,119u}){Fixture f;f.spells[0][column]=bits(1);refused(f,0,"fixed");}
    {Fixture f;f.spells[0][74]=2;refused(f,0,"fixed");}
    {Fixture f;f.spells[0][71]=2;refused(f,0,"APPLY_AURA");}
    {Fixture f;f.spells[0][71]=2;auto r=f.read();assert(!r[0].reviewed);for(size_t n=1;n<5;++n)assert(r[n].reviewed);}
    {Fixture f;f.spells[0][95]=23;refused(f,0,"source review");}
    {Fixture f;f.spells[0][116]=9;refused(f,0,"nontriggered");}
    {Fixture f;f.spells[0][86]=6;refused(f,0,"self");}
    {Fixture f;f.spells[0][89]=1;refused(f,0,"self");}
    {Fixture f;f.spells[0][5]=4;refused(f,0,"channeled");}
    {Fixture f;f.spells[0][71]=0;refused(f,0,"no supported aura");}
    {Fixture f;f.spells[0][40]=2;refused(f,0,"indefinite");}
    {Fixture f;f.spells[2][40]=1;refused(f,2,"timed");}
    {Fixture f;f.durations[1][2]=1;refused(f,2,"scaling");}
    {Fixture f;f.durations[1][3]=4000;refused(f,2,"scaling");}
    {Fixture f;f.durations[1][1]=f.durations[1][3]=60001;refused(f,2,"bounded source timed");}
    {Fixture f;f.spells[2][40]=999;refused(f,2,"missing");}
    {Fixture f;f.spells.push_back(f.spells[0]);refused(f,0,"duplicated");}
    {Fixture f;f.durations.push_back(f.durations[0]);refused(f,0,"duplicated");}
    {Fixture f;f.icons.push_back(f.icons[0]);refused(f,0,"duplicated");}
    {Fixture f;f.spells.erase(f.spells.begin());refused(f,0,"missing");}
    {Fixture f;f.spells[0][136]=0;refused(f,0,"name/icon");}
    {Fixture f;f.spells[0][133]=999;refused(f,0,"icon record");}
    {Fixture f;f.icons[0][1]=0;refused(f,0,"icon path");}
    {Fixture f;f.spells[3][110]=0;refused(f,3,"school shape");}
    {Fixture f;f.spells[3][110]=128;refused(f,3,"school shape");}
    {Fixture f;f.spells[3][80]=1000;refused(f,3,"school shape");}
    auto absent=importClientWsgSpellMetadata(nullptr,nullptr,nullptr);
    for(const auto& row:absent)assert(!row.reviewed&&!row.refusal.empty());
    {auto malformed=dbc({std::vector<uint32_t>(233)}),duration=dbc(original.durations),icon=dbc(original.icons,original.paths);
        auto rows=importClientWsgSpellMetadata(malformed.get(),duration.get(),icon.get());for(const auto& row:rows)assert(!row.reviewed);}
    {
        Fixture f;for(const auto id:kLocalWsgBuffSpellIds) {
            std::vector<uint32_t> row(234);row[0]=id;row[28]=1;row[40]=2;row[46]=1;
            row[68]=UINT32_MAX;row[71]=6;row[74]=1;row[80]=19;row[86]=1;
            row[95]=31;row[133]=1;row[136]=1;f.spells.push_back(std::move(row));
        }
        auto spellDb=dbc(f.spells,f.names);std::vector<uint32_t> range(40);range[0]=1;
        auto rangeDb=dbc({range}),castDb=dbc({{1,0,0,0}}),durationDb=dbc(f.durations);
        const auto imported=importClientStarterSpells(spellDb.get(),rangeDb.get(),castDb.get(),durationDb.get());
        for(const auto id:kLocalWsgBuffSpellIds) {
            const auto found=std::find_if(imported.spells.begin(),imported.spells.end(),[&](const auto& d){return d.id==id;});
            assert(found!=imported.spells.end()&&found->triggeredOnly&&!found->allowableClasses&&
                found->buffSelfOnly&&found->durationMs==3000&&found->buffSpeedPct==20&&
                found->unsupportedReason.empty()&&localHasTimedAura(*found));
        }
        auto badRows=f.spells;const auto bad=std::find_if(badRows.begin(),badRows.end(),
            [](const auto& row){return row[0]==23493;});assert(bad!=badRows.end());(*bad)[71]=2;
        auto badDb=dbc(badRows,f.names);
        const auto refusedImport=importClientStarterSpells(badDb.get(),rangeDb.get(),castDb.get(),durationDb.get());
        const auto refusedBuff=std::find_if(refusedImport.spells.begin(),refusedImport.spells.end(),
            [](const auto& d){return d.id==23493;});
        assert(refusedBuff!=refusedImport.spells.end()&&refusedBuff->triggeredOnly&&
            !refusedBuff->allowableClasses&&!refusedBuff->unsupportedReason.empty());
    }
    std::cout<<"PASS actual DBCFile WSG scoped metadata importer: owned strings, five rows, positivity/cancel attributes, source corrections, aura masks, fixed amounts and explicit per-row refusals; synthetic data only\n";
}
