#pragma once
#include "pipeline/dbc_loader.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
namespace wowee::game {
struct LocalGameObjectDisplayBounds {
    uint32_t displayId = 0;
    std::array<float,3> minimum{}, maximum{};
};
// Primary source, pinned AzerothCore 4e80596cdaa21fa31830522f6f2d7ed8750bfffd:
// src/server/shared/DataStores/DBCStructure.h GameObjectDisplayInfoEntry;
// src/server/shared/DataStores/DBCfmt.h: nsxxxxxxxxxxffffffx.
// https://github.com/azerothcore/azerothcore-wotlk/blob/4e80596cdaa21fa31830522f6f2d7ed8750bfffd/src/server/shared/DataStores/DBCfmt.h
inline bool localValidateGameObjectDisplayBounds(
    std::vector<LocalGameObjectDisplayBounds>& rows, std::string& error) {
    if(rows.size()>100000) {error="Too many gameobject display bounds";return false;}
    std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.displayId<b.displayId;});
    for(size_t i=0;i<rows.size();++i) {
        const auto& row=rows[i];
        if(!row.displayId||(i&&rows[i-1].displayId==row.displayId)) {
            error="Invalid or duplicate gameobject display ID";return false;
        }
        for(size_t axis=0;axis<3;++axis)
            if(!std::isfinite(row.minimum[axis])||!std::isfinite(row.maximum[axis])||
               row.minimum[axis]>row.maximum[axis]) {
                error="Invalid gameobject display bounds";return false;
            }
    }
    error.clear();return true;
}
// Caller establishes build 12340; field count alone is not build detection.
// Atomic output: malformed data never replaces a previously valid table.
inline bool localImportGameObjectDisplayBounds12340(const pipeline::DBCFile& dbc,
    std::vector<LocalGameObjectDisplayBounds>& output,std::string& error,size_t* reversedAxes=nullptr) {
    size_t swaps=0;
    if(!dbc.isLoaded()||dbc.getFieldCount()!=19||dbc.getRecordSize()!=76) {
        error="GameObjectDisplayInfo requires build12340 19-field records";return false;
    }
    if(dbc.getRecordCount()>100000) {error="Too many gameobject display bounds";return false;}
    std::vector<LocalGameObjectDisplayBounds> rows;
    rows.reserve(dbc.getRecordCount());
    for(uint32_t record=0;record<dbc.getRecordCount();++record) {
        LocalGameObjectDisplayBounds row;row.displayId=dbc.getUInt32(record,0);
        for(uint32_t axis=0;axis<3;++axis) {
            row.minimum[axis]=dbc.getFloat(record,12+axis);
            row.maximum[axis]=dbc.getFloat(record,15+axis);
            // Some WotLK models have reversed extents on a single axis.
            // Sort each pair before applying strict finite-value checks.
            if(row.minimum[axis]>row.maximum[axis]) {
                std::swap(row.minimum[axis],row.maximum[axis]);
                ++swaps;
            }
        }
        rows.push_back(row);
    }
    if(!localValidateGameObjectDisplayBounds(rows,error))return false;
    if(reversedAxes)*reversedAxes=swaps;
    output=std::move(rows);return true;
}
inline const LocalGameObjectDisplayBounds* localFindGameObjectDisplayBounds(
    const std::vector<LocalGameObjectDisplayBounds>& rows,uint32_t displayId) {
    const auto it=std::lower_bound(rows.begin(),rows.end(),displayId,
        [](const auto& row,uint32_t id){return row.displayId<id;});
    return it!=rows.end()&&it->displayId==displayId?&*it:nullptr;
}
// Fold current validated/sorted Impl rows into networkContentFingerprint's
// fresh seed on every call. Setters never mutate shared content fingerprints.
inline uint32_t localGameObjectDisplayBoundsFingerprint(
    const std::vector<LocalGameObjectDisplayBounds>& rows,uint32_t seed=2166136261U) {
    const auto hash=[&](uint32_t value){for(unsigned byte=0;byte<4;++byte)
        seed=(seed^uint8_t(value>>(byte*8)))*16777619U;};
    hash(0x47444231U);hash(uint32_t(rows.size()));
    for(const auto& row:rows) {
        hash(row.displayId);
        for(float value:row.minimum)hash(std::bit_cast<uint32_t>(value));
        for(float value:row.maximum)hash(std::bit_cast<uint32_t>(value));
    }
    return seed;
}
// Primary source: GameObject.cpp GetInteractionDistance, IsAtInteractDistance.
// https://github.com/azerothcore/azerothcore-wotlk/blob/4e80596cdaa21fa31830522f6f2d7ed8750bfffd/src/server/game/Entities/GameObject/GameObject.cpp
// Native WSG producers have yaw-only orientation (no parent rotation).
inline bool localGameObjectAtInteractDistance(const LocalGameObjectDisplayBounds* bounds,
    float scale,float yaw,float dx,float dy,float dz,float radius=5.5555553f) {
    if(!std::isfinite(scale)||scale<=0||!std::isfinite(yaw)||
       !std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(dz)||
       !std::isfinite(radius)||radius<0)return false;
    const double x=dx,y=dy,z=dz,r=radius;
    if(!bounds)return x*x+y*y+z*z<=r*r;
    const double c=std::cos(double(yaw)),s=std::sin(double(yaw));
    const std::array<double,3> local={c*x+s*y,-s*x+c*y,z};
    for(size_t axis=0;axis<3;++axis) {
        if(!std::isfinite(bounds->minimum[axis])||!std::isfinite(bounds->maximum[axis])||
           bounds->minimum[axis]>bounds->maximum[axis])return false;
        const double low=double(bounds->minimum[axis])*double(scale)-r;
        const double high=double(bounds->maximum[axis])*double(scale)+r;
        if(!std::isfinite(local[axis])||!std::isfinite(low)||!std::isfinite(high)||
           local[axis]<low||local[axis]>high)return false;
    }
    return true;
}
}
