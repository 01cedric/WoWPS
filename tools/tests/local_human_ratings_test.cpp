#include "game/local_human_ratings.hpp"
#include <cassert>
#include <bit>
#include <iostream>
#include <limits>
using namespace wowee::game;
using wowee::pipeline::DBCFile;
// Explicit authored binary-layout fixtures, NOT original client DBC files.
static void put(std::vector<uint8_t>& bytes,uint32_t value) {
    for(unsigned i=0;i<4;++i)bytes.push_back(uint8_t(value>>(i*8)));
}
static DBCFile table(unsigned fields,const std::vector<uint32_t>& words) {
    std::vector<uint8_t> bytes{'W','D','B','C'};assert(words.size()%fields==0);
    put(bytes,uint32_t(words.size()/fields));put(bytes,fields);put(bytes,fields*4);put(bytes,1);
    for(auto word:words)put(bytes,word);bytes.push_back(0);
    DBCFile result;assert(result.load(bytes));return result;
}
int main() {
    std::vector<uint32_t> ratingWords(1700,std::bit_cast<uint32_t>(20.f)),scalarWords;
    for(unsigned clazz=11;clazz;--clazz)if(clazz!=10)
        for(unsigned cr=16;cr>=14;--cr) {
            scalarWords.push_back((clazz-1)*32+cr+1);
            scalarWords.push_back(std::bit_cast<uint32_t>(float(cr-13)));
        }
    auto ratings=table(1,ratingWords),scalars=table(2,scalarWords);
    std::vector<LocalHumanRatingRatio> rows;std::string error;
    assert(importLocalHumanRatingRatios(ratings,scalars,rows,error)&&error.empty());
    assert(validLocalHumanRatingRatios(rows)&&rows.size()==800);
    assert(localHumanRatingBonus(rows,1,80,0,100)==5.f);
    assert(localHumanRatingBonus(rows,11,1,1,100)==10.f);
    assert(std::abs(*localHumanRatingBonus(rows,11,80,2,100)-15.f)<.00001f); // Float conversion; scalar keyed by ID, not physical row.
    assert(!localHumanRatingBonus(rows,10,80,0,100));
    assert(!localHumanRatingBonus(rows,1,0,0,100));
    assert(!localHumanRatingBonus(rows,1,81,0,100));
    assert(!localHumanRatingBonus(rows,1,80,3,100));
    assert(!localHumanRatingBonus(rows,1,80,0,-1));
    assert(!localHumanRatingBonus({},1,80,0,100));
    assert(localHumanRatingBonus({},1,80,0,0)==0.f); // Zero equipment rating needs no invented coefficient.
    const auto before=rows;
    auto fail=[&](const DBCFile& badRatings,const DBCFile& badScalars){
        assert(!importLocalHumanRatingRatios(badRatings,badScalars,rows,error));
        assert(rows==before&&!error.empty());
    };
    auto duplicateWords=scalarWords;duplicateWords.insert(duplicateWords.end(),scalarWords.begin(),scalarWords.begin()+2);
    fail(ratings,table(2,duplicateWords));
    auto missingWords=scalarWords;missingWords.erase(missingWords.begin(),missingWords.begin()+2);
    fail(ratings,table(2,missingWords));
    auto nanWords=scalarWords;nanWords[1]=std::bit_cast<uint32_t>(std::numeric_limits<float>::quiet_NaN());
    fail(ratings,table(2,nanWords));
    auto zeroWords=ratingWords;zeroWords[14*100+79]=0;fail(table(1,zeroWords),scalars);
    auto negativeWords=ratingWords;negativeWords[16*100]=std::bit_cast<uint32_t>(-1.f);fail(table(1,negativeWords),scalars);
    fail(table(2,std::vector<uint32_t>(1700,0)),scalars);
    fail(table(1,std::vector<uint32_t>(1699,std::bit_cast<uint32_t>(20.f))),scalars);
    fail(table(1,std::vector<uint32_t>(3201,std::bit_cast<uint32_t>(20.f))),scalars);
    auto invalid=rows;invalid[0].level=2;assert(!validLocalHumanRatingRatios(invalid));
    invalid=rows;invalid[0].criticalTaken[0]=std::numeric_limits<float>::infinity();
    assert(!validLocalHumanRatingRatios(invalid));
    assert(localHumanResilienceDamage(101,5.f,false)==91); // subtract floor(10.1), not floor(90.9).
    assert(localHumanResilienceDamage(101,5.f,true)==81); // 101-floor(11.11)=90; 90-floor(9)=81.
    assert(localHumanResilienceDamage(1000,20.f,true)==402); // critical cap33%, then total40%.
    assert(localHumanResilienceDamage(1000,50.f,false)==0);
    assert(localHumanResilienceDamage(1000,0.f,true)==1000);
    assert(localHumanResilienceDamage(1000,-1.f,false)==0);
    std::cout<<"PASS authored resilience importer/800 class-level ratios, school separation, atomic malformed refusal, integer damage/caps; not original DBC or live producer acceptance\n";
}
