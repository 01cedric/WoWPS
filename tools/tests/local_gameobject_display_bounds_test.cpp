#include "game/local_gameobject_display_bounds.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace wowee;
using namespace wowee::game;
namespace {
void word(std::vector<uint8_t>& bytes,uint32_t value) {
    for(unsigned b=0;b<4;++b)bytes.push_back(uint8_t(value>>(8*b)));
}
std::vector<uint8_t> fixture(std::vector<LocalGameObjectDisplayBounds> rows,uint32_t fields=19) {
    std::vector<uint8_t> bytes={'W','D','B','C'};
    word(bytes,uint32_t(rows.size()));word(bytes,fields);word(bytes,fields*4);word(bytes,1);
    for(const auto& row:rows)for(uint32_t field=0;field<fields;++field) {
        uint32_t value=field==0?row.displayId:0xdeadbeefU;
        if(field>=12&&field<15)value=std::bit_cast<uint32_t>(row.minimum[field-12]);
        if(field>=15&&field<18)value=std::bit_cast<uint32_t>(row.maximum[field-15]);
        word(bytes,value);
    }
    bytes.push_back(0);return bytes;
}
}
int main() {
    const LocalGameObjectDisplayBounds a{17,{-1,-2,-3},{4,5,6}},b{23,{0,0,0},{0,0,0}};
    pipeline::DBCFile dbc;assert(dbc.load(fixture({b,a})));
    std::vector<LocalGameObjectDisplayBounds> rows;std::string error;
    assert(localImportGameObjectDisplayBounds12340(dbc,rows,error));
    assert(rows.size()==2&&rows[0].displayId==17&&rows[0].minimum==a.minimum&&rows[0].maximum==a.maximum);
    const auto originalHash=localGameObjectDisplayBoundsFingerprint(rows);
    assert(dbc.load(fixture({a,b})));assert(localImportGameObjectDisplayBounds12340(dbc,rows,error));
    assert(originalHash==localGameObjectDisplayBoundsFingerprint(rows));
    auto changed=rows;changed[0].maximum[2]+=1;
    assert(originalHash!=localGameObjectDisplayBoundsFingerprint(changed));
    const LocalGameObjectDisplayBounds reversed{17,{4,-2,6},{-1,5,-3}};
    std::vector<LocalGameObjectDisplayBounds> raw{reversed};
    assert(!localValidateGameObjectDisplayBounds(raw,error));
    size_t swapped=0;
    assert(dbc.load(fixture({b,reversed})));
    assert(localImportGameObjectDisplayBounds12340(dbc,rows,error,&swapped));
    assert(swapped==2 && originalHash==localGameObjectDisplayBoundsFingerprint(rows));
    for(const auto& bad:std::vector<std::vector<LocalGameObjectDisplayBounds>>{
        {a,a},{{0,{0,0,0},{0,0,0}}},{{1,{std::numeric_limits<float>::infinity(),0,0},{0,0,0}}},
        {{1,{std::numeric_limits<float>::quiet_NaN(),0,0},{1,1,1}}}}) {
        assert(dbc.load(fixture(bad)));
        assert(!localImportGameObjectDisplayBounds12340(dbc,rows,error));
        assert(originalHash==localGameObjectDisplayBoundsFingerprint(rows));
    }
    assert(dbc.load(fixture({a},18)));
    assert(!localImportGameObjectDisplayBounds12340(dbc,rows,error));
    assert(localFindGameObjectDisplayBounds(rows,17));assert(!localFindGameObjectDisplayBounds(rows,99));
    constexpr float r=5.5555553f;
    assert(localGameObjectAtInteractDistance(&b,1,0,r,r,r));
    assert(!localGameObjectAtInteractDistance(nullptr,1,0,r,r,r));
    assert(localGameObjectAtInteractDistance(nullptr,1,0,r,0,0));
    assert(!localGameObjectAtInteractDistance(nullptr,1,0,r+.001f,0,0));
    for(size_t axis=0;axis<3;++axis) {
        std::array<float,3> p={0,0,0};p[axis]=a.maximum[axis]+r+.001f;
        assert(!localGameObjectAtInteractDistance(&a,1,0,p[0],p[1],p[2]));
        p[axis]=a.minimum[axis]-r-.001f;
        assert(!localGameObjectAtInteractDistance(&a,1,0,p[0],p[1],p[2]));
    }
    assert(localGameObjectAtInteractDistance(&a,2,0,8+r,0,0));
    assert(!localGameObjectAtInteractDistance(&a,1,0,8+r,0,0));
    constexpr float yaw=1.57079632679f;
    assert(localGameObjectAtInteractDistance(&a,1,yaw,0,9,0));
    assert(!localGameObjectAtInteractDistance(&a,1,yaw,0,10,0));
    assert(!localGameObjectAtInteractDistance(&a,0,0,0,0,0));
    const LocalGameObjectDisplayBounds inverted{1,{1,0,0},{0,0,0}};
    const LocalGameObjectDisplayBounds nan{1,{0,0,0},{std::numeric_limits<float>::quiet_NaN(),0,0}};
    assert(!localGameObjectAtInteractDistance(&inverted,1,0,0,0,0));
    assert(!localGameObjectAtInteractDistance(&nan,1,0,0,0,0));
    const float enormous=std::numeric_limits<float>::max();
    assert(!localGameObjectAtInteractDistance(nullptr,1,0,enormous,enormous,enormous,enormous));
    std::cout<<"PASS real DBCFile synthetic build12340 bounds import, atomic validation, fingerprint, box/sphere/yaw/scale boundaries\n";
}
