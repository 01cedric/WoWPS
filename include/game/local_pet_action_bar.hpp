#pragma once
#include "game/pet_action.hpp"
#include <array>
#include <charconv>
#include <optional>
#include <string_view>

namespace wowee::game {
using LocalPetActionBar=std::array<uint32_t,pet::kActionBarSlots>;
inline LocalPetActionBar localDefaultPetActionBar() {
    LocalPetActionBar bar{};
    for(unsigned i=0;i<bar.size();++i)bar[i]=pet::defaultPetActionSlot(i);
    return bar;
}
// AC4e80596 CharmInfo::LoadPetActionBar / StringConvert::FromString.
// Lookup returns nullopt for a missing spell, otherwise IsAutocastable.
// This is decoding, NOT spell knowledge admission, execution or cleanup.
template<class Lookup> bool localLoadPetActionBar(std::string_view data,
    LocalPetActionBar& bar,Lookup lookup) {
    std::array<std::string_view,20> tokens{};size_t count=0,begin=0;
    while(begin<data.size()) {
        while(begin<data.size()&&data[begin]==' ')++begin;
        if(begin==data.size())break;
        const auto end=data.find(' ',begin);
        if(count==tokens.size())return false;
        const auto stop=end==std::string_view::npos?data.size():end;
        tokens[count++]=data.substr(begin,stop-begin);begin=stop;
    }
    if(count!=tokens.size())return false;
    for(size_t i=0;i<bar.size();++i) {
        uint32_t type=0,action=0;
        auto parse=[](std::string_view token,uint32_t& value) {
            const auto r=std::from_chars(token.data(),token.data()+token.size(),value,10);
            return r.ec==std::errc{}&&r.ptr==token.data()+token.size();
        };
        if(!parse(tokens[i*2],type)||type>255||!parse(tokens[i*2+1],action))continue;
        // Source MAKE_UNIT_ACTION_BUTTON uses unmasked OR; malformed high
        // action bits can change the effective type. Do not use UI pack here.
        auto packed=action|(type<<24);
        const auto effective=packed>>24;
        if(effective==1||effective==129||effective==193) {
            const auto spell=lookup(packed&0x00ffffffu);
            if(!spell)packed=pet::packPetAction(pet::ActionType::Passive,0);
            else if(!*spell)packed=pet::packPetAction(pet::ActionType::Passive,packed&0x00ffffffu);
        }
        bar[i]=packed;
    }
    return true;
}
}
