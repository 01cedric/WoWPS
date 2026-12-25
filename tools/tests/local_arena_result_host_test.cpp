#include "game/local_bots.hpp"
#include "game/local_pet_stable_codec.hpp"
#include "game/local_stable_owner_snapshot.hpp"
#include "game/local_npc_stable_flags.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "game/local_pvp_spell_rules.hpp"
#include "game/local_arena_maps.hpp"
#include "local_npc_spell_fixture.hpp"
#include <iostream>
using namespace wowee::game;
// Actual host/director/gameplay, authored humans/spells/maps/ratios.
// Not UDP/FrameXML/Original-DBC/collision or PS4 acceptance.
struct Fixture {
    LocalRealm realm;LocalRealm::Impl& h=*realm.impl_;std::string result;uint64_t match=0;uint32_t world=0;
    Fixture(bool pooled=false,uint32_t seed=0,bool startMatch=true,const std::string& saveDirectory={},bool waitForStart=false,bool injuredEntry=false){
        if(!saveDirectory.empty()){h.directory=saveDirectory;std::filesystem::create_directories(h.directory);}
        auto c=rewardContent();c->spells.clear();
        // 4.924 the arenas' own doors and buffs need their object templates.
        const auto addArenaObjects=[&](const auto& spawns){for(const auto& spawn:spawns)if(!c->objectTemplates.contains(spawn.entry)){
            LocalObjectTemplate row;row.entry=spawn.entry;row.type=0;row.displayId=411;row.size=1;row.name="Authored arena object";
            c->objectTemplates[row.entry]=std::move(row);}};
        addArenaObjects(kLocalArenaNagrand);addArenaObjects(kLocalArenaBladesEdge);addArenaObjects(kLocalArenaRuinsOfLordaeron);
        addArenaObjects(kLocalArenaDalaranSewers);addArenaObjects(kLocalArenaRingOfValor);
        LocalSpellDefinition d;d.id=40000;d.damage=d.damageMax=1000000;d.range=30;d.clientSpell=true;
        d.sourceDamageClass=1;d.schoolMask=4;d.sourceAlwaysHit=d.sourceCantCrit=true;d.resourceType=255;c->spells.push_back(d);
        auto dot=d;dot.id=40001;dot.damage=dot.damageMax=0;dot.periodicDamage=dot.periodicDamageMax=5;
        dot.durationMs=4000;dot.periodicIntervalMs=1000;c->spells.push_back(dot);
        auto gated=d;gated.id=40002;gated.damage=gated.damageMax=1;gated.sourceNotInArena=true;c->spells.push_back(gated);
        gated.id=40003;gated.sourceNotInArena=false;gated.sourceRecoveryTimeMs=600000;gated.cooldownMs=0;c->spells.push_back(gated);
        gated.id=40004;gated.sourceIgnoreArenaRestrictions=true;c->spells.push_back(gated);
        gated.id=40005;gated.sourceNotInArena=true;c->spells.push_back(gated);
        gated.id=40006;gated.sourceNotInArena=gated.sourceIgnoreArenaRestrictions=false;
        gated.sourceRecoveryTimeMs=0;gated.sourceCategoryRecoveryTimeMs=600000;c->spells.push_back(gated);
        LocalSpellDefinition heal;heal.id=40007;heal.heal=heal.healMax=30;heal.range=30;heal.clientSpell=true;
        heal.resourceType=255;heal.sourceCantCrit=true;c->spells.push_back(heal);
        auto hot=heal;hot.id=40012;hot.heal=hot.healMax=0;hot.periodicHeal=hot.periodicHealMax=10;
        hot.durationMs=5000;hot.periodicIntervalMs=1000;c->spells.push_back(hot);
        hot.id=40013;hot.sourceAllowEnteringArena=true;c->spells.push_back(hot);
        hot.id=40014;hot.sourceRemoveEnteringArena=true;c->spells.push_back(hot);
        auto reagentHeal=heal;reagentHeal.id=40008;reagentHeal.castTimeMs=1000;
        reagentHeal.reagentItems[0]=117;reagentHeal.reagentCounts[0]=1;
        reagentHeal.sourceNoReagentCostWithAura=true;c->spells.push_back(reagentHeal);
        reagentHeal.id=40009;reagentHeal.sourceNoReagentCostWithAura=false;c->spells.push_back(reagentHeal);
        reagentHeal.id=40010;reagentHeal.sourceNoReagentCostWithAura=true;
        reagentHeal.resourceType=0;reagentHeal.mana=10;reagentHeal.schoolMask=4;c->spells.push_back(reagentHeal);
        reagentHeal.id=40011;reagentHeal.schoolMask=16;c->spells.push_back(reagentHeal);
        // Authored source metadata and manually held aura, not a claim that
        // real preparation admission or the director's lifecycle is implemented.
        LocalSpellDefinition prep;prep.id=40100;prep.clientSpell=true;prep.effectMask=1;
        prep.sourceEffect[0]=6;prep.effectAura[0]=215;prep.durationMs=10000;prep.buffSelfOnly=true;c->spells.push_back(prep);
        prep.id=40101;prep.durationMs=0;prep.indefiniteDuration=true;c->spells.push_back(prep);
        prep.id=32727;prep.triggeredOnly=true;prep.effectMask=3;prep.sourceEffect[1]=6;prep.effectAura[1]=72;
        prep.preparationPowerCostPct[2]=-100;c->spells.push_back(prep);
        prep.id=44521;prep.effectMask=7;prep.sourceEffect[2]=6;prep.effectAura[2]=73;
        prep.preparationPowerCostPct[2]=50;prep.preparationPowerCostFlat[2]=10;c->spells.push_back(prep);
        LocalSpellDefinition ward;ward.id=543;ward.clientSpell=true;ward.wardProfile=1;ward.buffAbsorb=100;ward.absorbSchoolMask=4;
        ward.durationMs=30000;c->spells.push_back(ward);
        LocalNpcDefinition service;service.id=88;service.npcFlags=kLocalNpcFlagBattlemaster;c->npcs.push_back(service);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});h.gameplay.useContent(c);
        h.gameplay.seedGameObjectRandom(1234);std::vector<LocalHumanRatingRatio> ratios;
        for(unsigned cls=1;cls<=11;++cls)if(cls!=10)for(unsigned lv=1;lv<=80;++lv)ratios.push_back({uint8_t(cls),uint8_t(lv),{.25f,.5f,.75f}});
        assert(realm.setHumanRatingRatios(ratios));
        LocalBgProfile p;p.id=4;p.map=559;p.arena=true;p.maxTeam=5;p.preparationMs=1000;p.brackets={{80,80}};
        p.start={{{559,0,0,0,0},{559,1,0,0,0}}};
        assert(realm.setClientMaps({{0,0,0,0,"Authored world"},{559,4,10,0,"Authored arena"},{562,4,10,0,"Authored second arena"}}));
        const uint32_t profile=pooled?6:4;auto catalog=std::vector<LocalBgProfile>{p};
        if(pooled){auto second=p;second.id=5;second.map=562;for(auto& s:second.start)s.map=562;
            auto pool=p;pool.id=6;pool.map=0;pool.start={};pool.pool={{4,1},{5,3}};catalog.push_back(second);catalog.push_back(pool);}
        assert(realm.setBattlegroundContent(catalog,{{88,profile}}));h.battlegroundDirector.seedArenaRandom(seed);
        h.state=LocalRealmState::Hosting;h.realmId=123;h.playerLimit=100;
        h.self=rewardPlayer(1);h.self.level=80;h.self.classId=8;h.self.race=1;h.self.health=h.self.maxHealth=1000;
        h.self.mana=h.self.maxMana=10000;h.self.knownSpells.clear();for(const auto& s:c->spells)h.self.knownSpells.push_back(s.id);
        h.saved.push_back({{1,21},h.self});
        for(uint64_t id=2;id<=4;++id){auto player=h.self;player.guid=id;LocalRealm::Impl::Peer peer;
            peer.guid=id;peer.identity={id,id+20};peer.session=id+1000;peer.loading=false;h.peers.push_back(peer);h.saved.push_back({peer.identity,player});}
        auto npc=rewardNpc(8800);npc.entry=88;npc.hostile=false;npc.battlemaster=true;h.gameplay.setRemoteNpcs({npc});
        if(!startMatch)return;
        if(injuredEntry)for(uint64_t guid=1;guid<=4;++guid) {
            auto* p=h.battlegroundPlayer(guid);p->health=7;p->mana=3;
            p->rageTenths=p->runicPowerTenths=9;p->resourceRegenRemainder=13;
            p->cooldowns={{40003,777}}; // Original 10-minute spell, not remaining-duration classification.
        }
        assert(realm.joinBattleground(8800,profile,false,2,false));
        if(pooled){const auto& queued=realm.battlegroundView();assert(validLocalBgOwnerView(queued)&&queued.slots.front().profile==6&&!queued.slots.front().map);}
        LocalRealmCommand join{LocalAction::BattlegroundJoin};join.id=profile;join.bid=2;join.serviceNpcGuid=8800;
        for(auto& r:h.saved)if(r.player.guid!=1)assert(h.runCommand(r.player,join,result));
        match=h.battlegroundDirector.matches().front().id;assert(realm.answerBattleground(match,true));
        for(auto& r:h.saved)if(r.player.guid!=1)assert(h.runCommand(r.player,{LocalAction::BattlegroundAnswer,match,1},result));
        world=h.self.instanceId;realm.setWorldLoading(false);assert(realm.confirmWorldEntry(h.self.mapId,world,h.self.positionRevision));
        for(auto& peer:h.peers){auto& player=h.findSaved(peer.guid)->player;peer.loading=false;
            assert(h.acknowledgeBattlegroundEntry(player.guid,player.mapId,player.instanceId,player.positionRevision));}
        if(waitForStart){assert(current().phase==LocalBgPhase::Preparing);return;}
        h.now=double(h.battlegroundDirector.match(1)->startAt)/1000;h.syncBattlegrounds();assert(current().phase==LocalBgPhase::Active);
    }
    ~Fixture(){h.state=LocalRealmState::Stopped;}
    const LocalBgMatch& current(){return h.battlegroundDirector.matches().front();}
    std::vector<LocalRealmPlayer*> side(uint8_t team){std::vector<LocalRealmPlayer*> out;
        for(const auto& p:current().players)if(p.team==team)out.push_back(h.battlegroundPlayer(p.guid));return out;}
    bool cast(LocalRealmPlayer& caster,LocalRealmPlayer& target,uint32_t spell){return h.runCommand(caster,{LocalAction::CastSpell,target.guid,spell},result);}
    void advance(unsigned count,bool reconcile=true){for(unsigned i=0;i<count;++i){h.now+=.25;h.gameplay.tick(.25f,h.activePlayers());if(reconcile)h.syncBattlegrounds();}}
};

// Save70 and later append more per-character sections after the enchantment times
// (item charges, drunk, achievements, explored zones, titles, honorable kills,
// the PvP toggle, the refundable purchases); read them in parseSave's order.
void skipCharacterTailAfterEnchantTimes(Reader& r, LocalRealmPlayer& player, uint8_t version) {
    if (version >= kSaveItemChargesVersion) assert(readItemCharges(r, player));
    if (version >= kSaveDrunkVersion) (void)r.u8();
    if (version >= kSaveAchievementsVersion) assert(readAchievements(r, player));
    if (version >= kSaveExploredZonesVersion) assert(readExploredZones(r, player));
    if (version >= kSaveTitlesVersion) { for (auto& bits : player.knownTitles) bits = r.u32(); (void)r.u32(); }
    if (version >= kSaveHonorKillsVersion) { (void)r.u32(); (void)r.u32(); (void)r.u16(); }
    if (version >= kSavePvpVersion) (void)r.u8();
    if (version >= kSaveItemRefundVersion) assert(readItemRefunds(r, player));
    if (version >= kSaveBopTradeVersion) assert(readBopTrades(r, player));
    if (version >= 93) assert(readItemDurations(r, player));
    if (version >= 94) assert(readWeaponSkills(r, player));
    assert(readSeasonalRewards(r, player, version));
    if (version >= 98) assert(r.u8() <= 3);
    if (version >= 100) assert(r.u8() <= 1);
    if (version >= 101) {
        auto n = r.u8(); assert(n <= 25);
        for (unsigned i=0; i<n; ++i) { assert(r.u32()); (void)r.u32(); }
    }
    if (version >= 102) assert(r.u8() <= 3);
    if (version >= kSaveRandomBgVersion) (void)r.u32();
    if (version >= kSaveReclaimDelayVersion) { (void)r.u32(); (void)r.u32(); }
    if (version >= kSaveCraftCooldownVersion) {
        auto n=r.u8(); assert(n <= kLocalMaxCraftCooldowns);
        for (unsigned i=0; i<n; ++i) { assert(r.u32()); (void)r.u32(); }
    }
    assert(readRewardedRepeatableQuests(r, player, version));
}

std::vector<size_t> savedArenaPointOffsets(const std::vector<uint8_t>& bytes) {
    assert(bytes.size() >= 4);
    Reader r(bytes.data(), bytes.size() - 4);
    assert(r.u32() == SaveMagic);const auto version=r.u8();assert(version>=61&&version<=SaveVersion);
    (void)r.u64();
    const auto count = r.u16();
    assert(count && count <= MaxSavedPlayers);
    std::vector<size_t> offsets;
    for (unsigned i = 0; i < count; ++i) {
        (void)r.u64(); (void)r.u64();
        auto player = readPlayer(r);
        assert(readProgress(r, player, version));
        offsets.push_back(r.offset - sizeof(uint32_t));
        assert(readAppearance(r, player) && readHistory(r, player));
        const auto intro = r.u8(); assert(intro <= 1);
        uint32_t serial = 0; std::vector<LocalMerchantBuyback> buyback;
        assert(readBuyback(r, serial, buyback) && readTimedQuests(r, player));
        if (version >= 69) assert(readEnchantTimes(r, player));
        skipCharacterTailAfterEnchantTimes(r, player, version);
    }
    assert(r.valid);
    return offsets;
}

// The legacy fixtures below predate Save69: a current save's characters are
// written again with the realm's own Save68 codec (no enchantment times, none
// of the Save70..80 sections, no Save74/75 progress fields); the shared tail
// after the characters is unchanged since Save67.
void stripEnchantTimesForSave68(std::vector<uint8_t>& bytes) {
    assert(bytes.size() >= 4 && bytes[4] == SaveVersion);
    Reader r(bytes.data(), bytes.size() - 4);
    assert(r.u32() == SaveMagic);const auto version=r.u8();(void)r.u64();
    const auto count = r.u16();
    const size_t begin = r.offset;
    Writer legacy;
    for (unsigned i = 0; i < count; ++i) {
        const auto a = r.u64(), b = r.u64();
        auto player = readPlayer(r);
        assert(readProgress(r, player, version) && readAppearance(r, player) && readHistory(r, player));
        const auto intro = r.u8(); assert(intro <= 1);
        assert(readBuyback(r, player.buybackSerial, player.buyback) && readTimedQuests(r, player));
        assert(readEnchantTimes(r, player));
        skipCharacterTailAfterEnchantTimes(r, player, version);
        legacy.u64(a); legacy.u64(b); writePlayer(legacy, player); writeProgress(legacy, player, 68, true);
        writeAppearance(legacy, player);
        legacy.u32(uint32_t(player.completedQuestIds.size()));
        for (auto id : player.completedQuestIds) legacy.u32(id);
        legacy.u8(intro);
        writeBuyback(legacy, player.buybackSerial, player.buyback);
        writeTimedQuests(legacy, player);
    }
    assert(r.valid);
    // These fixtures contain no persisted events. Remove the verified
    // Save104 and Save109 fields, which were appended after the stable.
    Writer suffix;
    LocalSunsReachState state{};
    suffix.u8(state.phase); suffix.u8(state.subphaseMask);
    for(auto n:state.counters) suffix.u32(n);
    suffix.u16(uint16_t(localWorldStates().size()));
    for(const auto& [key,value]:localWorldStates()) { suffix.u32(key); suffix.u32(value); }
    assert(bytes.size()>=r.offset+4+suffix.bytes.size());
    auto suffixPos=bytes.end()-4-ptrdiff_t(suffix.bytes.size());
    assert(std::equal(suffix.bytes.begin(),suffix.bytes.end(),suffixPos));
    bytes.erase(suffixPos,bytes.end()-4);
    bytes.erase(bytes.begin() + ptrdiff_t(begin), bytes.begin() + ptrdiff_t(r.offset));
    bytes.insert(bytes.begin() + ptrdiff_t(begin), legacy.bytes.begin(), legacy.bytes.end());
}

void eraseArenaPointsForLegacySave(std::vector<uint8_t>& bytes) {
    const auto offsets = savedArenaPointOffsets(bytes);
    for (auto it = offsets.rbegin(); it != offsets.rend(); ++it)
        bytes.erase(bytes.begin() + ptrdiff_t(*it), bytes.begin() + ptrdiff_t(*it + sizeof(uint32_t)));
}

void eraseArenaSettlementForSave61(std::vector<uint8_t>& bytes, const LocalArenaMatchResult& result) {
    const auto& lastName = result.rows.back().identity.name;
    const auto nameAt = std::find_end(bytes.begin(), bytes.end() - 4, lastName.begin(), lastName.end());
    assert(nameAt != bytes.end() - 4);
    const size_t resultStart = size_t(std::distance(bytes.begin(), nameAt)) - 8 - 20 -
        (result.rows.size() - 1) * kLocalArenaResultRowBytes;
    const size_t settlement = resultStart + 20 + result.rows.size() * kLocalArenaResultRowBytes +
        kLocalArenaResultTeamIdentityBytes;
    assert(settlement < bytes.size() - 4 && bytes[settlement] <= 1);
    bytes.erase(bytes.begin() + ptrdiff_t(settlement));
}

void eraseArenaWeekPeriodForSave62(std::vector<uint8_t>& bytes) {
    assert(bytes.size() >= 8);
    bytes.erase(bytes.end() - 8, bytes.end() - 4); // Save63 period, before checksum.
}

void replaceArenaResultForSave63(std::vector<uint8_t>& bytes,const LocalArenaMatchResult& result) {
    Writer current,legacy;
    assert(writeLocalArenaMatchResult(current,result,64));
    assert(writeLocalArenaMatchResult(legacy,result,63)); // No fabricated captured-MMR downgrade.
    assert(current.bytes.size()==legacy.bytes.size()+9);
    const auto at=std::find_end(bytes.begin(),bytes.end()-4,current.bytes.begin(),current.bytes.end());
    assert(at!=bytes.end()-4);
    const auto offset=std::distance(bytes.begin(),at);
    bytes.erase(at,at+ptrdiff_t(current.bytes.size()));
    bytes.insert(bytes.begin()+offset,legacy.bytes.begin(),legacy.bytes.end());
}

std::vector<uint8_t> finishLegacySave(std::vector<uint8_t> bytes, uint8_t version) {
    assert(bytes.size() >= 4);
    bytes[4] = version;
    bytes.resize(bytes.size() - 4);
    Writer out; out.bytes = std::move(bytes);
    out.u32(checksum(out.bytes.data(), out.bytes.size()));
    return std::move(out.bytes);
}

void checkStableCodec() {
    LocalPetStable stable;stable.maxStabledPets=4;
    auto info=[](uint32_t id) {
        LocalStablePetInfo pet;pet.petNumber=id;pet.creatureId=416;pet.displayId=123;
        pet.experience=456;pet.health=13;pet.mana=7;pet.happiness=333000;pet.lastSaveTime=123456;
        pet.createdBySpellId=688;pet.level=80;pet.reactState=2;pet.type=LocalStablePetType::Summon;
        pet.wasRenamed=true;pet.name=std::string(200,'n');pet.actionBar=std::string(300,'a');return pet;
    };
    stable.currentPet=info(1);for(unsigned i=0;i<4;++i)stable.stabledPets[i]=info(i+2);
    stable.unslottedPets={info(6),info(7)};
    Writer wire;assert(writeLocalPetStable(wire,stable));
    LocalPetStable decoded;Reader reader(wire.bytes.data(),wire.bytes.size());
    assert(readLocalPetStable(reader,decoded)&&reader.done()&&decoded==stable);
    for(size_t cut=0;cut<wire.bytes.size();++cut) {
        auto retained=stable;Reader shortRead(wire.bytes.data(),cut);
        assert(!readLocalPetStable(shortRead,retained)&&retained==stable);
    }
    for(unsigned mode=0;mode<5;++mode) {
        auto bad=stable;
        if(mode==0)bad.unslottedPets[0].petNumber=bad.currentPet->petNumber;
        if(mode==1)bad.maxStabledPets=5;
        if(mode==2)bad.currentPet->type=LocalStablePetType::Unknown;
        if(mode==3)bad.currentPet->level=81;
        if(mode==4)bad.currentPet->actionBar=std::string(65536,'x');
        Writer unchanged;unchanged.u8(123);const auto before=unchanged.bytes;
        assert(!writeLocalPetStable(unchanged,bad)&&unchanged.bytes==before);
    }
    for(unsigned mode=0;mode<3;++mode) {
        auto bytes=wire.bytes;
        if(mode==0)bytes[1]|=0x80;
        if(mode==1)bytes[41]=2; // Noncanonical renamed boolean.
        if(mode==2)bytes[40]=4; // Unknown pet type.
        auto retained=stable;Reader corrupt(bytes.data(),bytes.size());
        assert(!readLocalPetStable(corrupt,retained)&&retained==stable);
    }
    Writer duplicate;duplicate.u8(0);duplicate.u8(1);localWriteStablePetInfo(duplicate,*stable.currentPet);
    duplicate.u16(1);localWriteStablePetInfo(duplicate,*stable.currentPet);
    auto retained=stable;Reader duplicateRead(duplicate.bytes.data(),duplicate.bytes.size());
    assert(!readLocalPetStable(duplicateRead,retained)&&retained==stable);
    const uint8_t shortRoster[]={0,0,255,255};Reader oversized(shortRoster,sizeof(shortRoster));
    assert(!readLocalPetStable(oversized,retained)&&retained==stable);
    LocalPetStable longText;longText.currentPet=info(8);
    longText.currentPet->name=std::string(65535,'n');longText.currentPet->actionBar=std::string(65535,'a');
    Writer full;assert(writeLocalPetStable(full,longText));Reader fullRead(full.bytes.data(),full.bytes.size());
    assert(readLocalPetStable(fullRead,decoded)&&fullRead.done()&&decoded==longText);
    std::cout<<"PASS actual realm Writer/Reader PetStable codec: all slots/fields, long text lossless, every truncation, duplicate IDs/type/boolean/mask/length refusal and atomic destination\n";
}
static void checkStableOwnerRealmCodec() {
    LocalStableOwnerView view;view.owner=0x0102030405060708ULL;
    view.master=0xf130000000000088ULL;view.revision=9;view.map=0;
    view.instance=3;view.positionRevision=7;view.requestId=42;
    view.purchasedSlots=2;view.nextSlotPrice=123;
    view.pets={{11,30,80,"Current",true},{12,31,79,"Stable",false}};
    Writer w;assert(writeLocalStableOwnerView(w,view));
    // Real Realm transport is big-endian, unlike the authored component harness.
    for(unsigned i=0;i<8;++i)assert(w.bytes[i]==i+1);
    LocalStableOwnerView decoded;Reader r(w.bytes.data(),w.bytes.size());
    assert(readLocalStableOwnerView(r,decoded)&&decoded==view&&r.done());
    const auto sentinel=decoded;
    for(size_t n=0;n<w.bytes.size();++n) {
        Reader shortRead(w.bytes.data(),n);decoded=sentinel;
        assert(!readLocalStableOwnerView(shortRead,decoded)&&decoded==sentinel);
    }
    auto trailer=w.bytes;trailer.push_back(0);Reader trailing(trailer.data(),trailer.size());
    assert(!readLocalStableOwnerView(trailing,decoded)&&decoded==sentinel);
    auto invalid=w.bytes;invalid[41]=2;Reader badPrice(invalid.data(),invalid.size());
    assert(!readLocalStableOwnerView(badPrice,decoded)&&decoded==sentinel);
    invalid=w.bytes;invalid.back()=3;Reader badFlag(invalid.data(),invalid.size());
    assert(!readLocalStableOwnerView(badFlag,decoded)&&decoded==sentinel);
    auto large=view;large.purchasedSlots=3;large.pets.clear();
    for(unsigned i=0;i<5;++i)large.pets.push_back({100+i,30+i,80,std::string(65535,char('A'+i)),i==0});
    Writer full;assert(writeLocalStableOwnerView(full,large)&&full.bytes.size()==kLocalStableOwnerMaxBytes);
    Reader fullRead(full.bytes.data(),full.bytes.size());assert(readLocalStableOwnerView(fullRead,decoded)&&decoded==large);
    auto closed=view;closed.master=0;closed.map=closed.instance=closed.positionRevision=0;
    closed.purchasedSlots=0;closed.nextSlotPrice.reset();closed.pets.clear();
    Writer closeBytes;assert(writeLocalStableOwnerView(closeBytes,closed));
    Reader closeRead(closeBytes.bytes.data(),closeBytes.bytes.size());assert(readLocalStableOwnerView(closeRead,decoded)&&decoded==closed);
    std::cout<<"PASS actual Realm Writer/Reader stable owner codec: big-endian bytes, lossless 327797-byte maximum, all short-packet truncations, malformed price/flags/trailer atomic, canonical close; no transport/authority/UI claim\n";
}
int main(int argc,char** argv){std::cout.setf(std::ios::unitbuf);assert(argc==2);
    checkStableOwnerRealmCodec();
    checkStableCodec();
    {
        Fixture f(false,0,false);auto& h=f.h;
        auto npc=h.gameplay.npcs().front();npc.npcFlagsOverridden=true;
        npc.npcFlagsOverride=kLocalNpcFlagStableMaster;h.gameplay.setRemoteNpcs({npc});
        h.self.positionRevision=5;h.findSaved(2)->player.positionRevision=6;
        LocalStableSlotPrices prices;prices.prices={100u,0u,200u,300u};h.stableSlotPrices=prices;
        auto makePet=[](uint32_t n,const std::string& name){LocalStablePetInfo p;
            p.petNumber=n;p.creatureId=30;p.level=80;p.type=LocalStablePetType::Hunter;p.name=name;return p;};
        auto& own=h.findSaved(h.self.guid)->petStable;own.maxStabledPets=1;
        own.currentPet=makePet(10,"HostCurrent");own.stabledPets[3]=makePet(11,"HostStable");
        own.unslottedPets={makePet(12,"HostPrivateUnslotted")};
        auto& guest=h.findSaved(2)->petStable;guest.maxStabledPets=2;
        guest.unslottedPets={makePet(20,"GuestHunter")};guest.stabledPets[0]=makePet(21,"GuestStable");
        LocalStableOwnerView view;assert(f.realm.stableOwnerView(npc.guid,7,view));
        assert(view.owner==h.self.guid&&view.master==npc.guid&&view.requestId==7&&view.revision==1&&
            view.positionRevision==5&&view.purchasedSlots==1&&view.nextSlotPrice==0&&view.pets.size()==2&&
            view.pets[0].name=="HostCurrent"&&view.pets[1].name=="HostStable");
        const auto sentinel=view;
        auto deny=[&](LocalRealmPlayer& player,uint64_t master,uint32_t request){
            const auto serial=h.stableOwnerViewSerial;view=sentinel;
            assert(!h.projectStableOwnerFor(player,master,request,view)&&view==sentinel&&h.stableOwnerViewSerial==serial);
        };
        auto copied=h.self;deny(copied,npc.guid,7);deny(h.self,npc.guid,0);deny(h.self,999,7);
        h.worldLoading=true;deny(h.self,npc.guid,7);h.worldLoading=false;
        h.self.dead=true;deny(h.self,npc.guid,7);h.self.dead=false;
        h.self.flight.active=true;deny(h.self,npc.guid,7);h.self.flight.active=false;
        h.state=LocalRealmState::Connected;deny(h.self,npc.guid,7);h.state=LocalRealmState::Hosting;
        h.peers[0].loading=true;deny(h.findSaved(2)->player,npc.guid,8);h.peers[0].loading=false;
        assert(h.projectStableOwnerFor(h.findSaved(2)->player,npc.guid,8,view));
        assert(view.owner==2&&view.purchasedSlots==2&&view.nextSlotPrice==200&&view.pets.size()==2&&
            view.pets[0].name=="GuestHunter"&&view.pets[1].name=="GuestStable");
        assert(f.realm.stableOwnerView(0,9,view)&&view.owner==h.self.guid&&!view.master&&
            !view.map&&!view.instance&&!view.positionRevision&&!view.purchasedSlots&&
            !view.nextSlotPrice&&view.pets.empty());
        h.stableSlotPrices={};assert(f.realm.stableOwnerView(npc.guid,10,view)&&!view.nextSlotPrice);
        own.stabledPets[3]->petNumber=10;deny(h.self,npc.guid,11);own.stabledPets[3]->petNumber=11;
        h.stableOwnerViewSerial=UINT64_MAX;deny(h.self,npc.guid,12);
        std::cout<<"PASS actual stable owner authority projection/public host API: live pointer/session ownership, private host/guest rows, purchased/free/missing price, copied/loading/dead/flight/remote/malformed/serial refusal atomic and close privacy; no UDP/subscription/UI/full CheckStableMaster claim\n";
    }
    {
        Fixture f(false,0,false,std::string(argv[1])+"/stable-purchase");auto& h=f.h;
        LocalStableSlotPrices prices;prices.prices={123u,0u,77u,1000u};
        h.state=LocalRealmState::Stopped;assert(f.realm.setStableSlotPrices(prices));h.state=LocalRealmState::Hosting;
        auto npc=h.gameplay.npcs().front();npc.npcFlagsOverridden=true;npc.npcFlagsOverride=kLocalNpcFlagStableMaster;
        h.gameplay.setRemoteNpcs({npc});h.self.money=500;h.findSaved(2)->player.money=500;
        assert(h.saveRealm());
        LocalRealmCommand buy{LocalAction::BuyStableSlot,npc.guid};
        const auto stable=[&](uint64_t owner)->LocalPetStable& {return h.findSaved(owner)->petStable;};
        auto reject=[&](LocalRealmCommand request) {
            const auto beforeMoney=h.self.money;const auto beforeStable=stable(1);
            std::vector<uint8_t> before,after;assert(readFile(h.directory+"/realm.wprs",before,MaxSaveSize));
            assert(!h.runCommand(h.self,request,f.result));
            assert(h.self.money==beforeMoney&&stable(1)==beforeStable);
            assert(readFile(h.directory+"/realm.wprs",after,MaxSaveSize)&&after==before);
        };
        auto spoof=buy;spoof.bid=1;reject(spoof);spoof=buy;spoof.id=1;reject(spoof);
        spoof=buy;spoof.serviceNpcGuid=2;reject(spoof);spoof=buy;spoof.target=999;reject(spoof);
        h.worldLoading=true;reject(buy);h.worldLoading=false;
        h.self.dead=true;reject(buy);h.self.dead=false;
        const auto admitted=h.stableSlotPrices;h.stableSlotPrices={};reject(buy);h.stableSlotPrices=admitted;
        assert(f.realm.buyStableSlot(npc.guid)&&stable(1).maxStabledPets==1&&h.self.money==377);
        assert(f.realm.buyStableSlot(npc.guid)&&stable(1).maxStabledPets==2&&h.self.money==377);
        assert(f.realm.buyStableSlot(npc.guid)&&stable(1).maxStabledPets==3&&h.self.money==300);
        reject(buy); // Fourth price comes from authority, not the quoted/default command fields.
        auto packet=[&](uint32_t id,uint32_t quote=0) {
            Writer w;w.u32(id);w.u8(uint8_t(LocalAction::BuyStableSlot));w.u64(npc.guid);
            w.u32(0);w.u32(quote);w.u32(0);w.u32(0);w.u64(0);return w.bytes;
        };
        auto bytes=packet(1);Reader reader(bytes.data(),bytes.size());h.receiveCommand(h.peers[0],reader);
        assert(h.peers[0].lastCommandSuccess&&stable(2).maxStabledPets==1&&h.findSaved(2)->player.money==377);
        Reader replay(bytes.data(),bytes.size());h.receiveCommand(h.peers[0],replay);
        assert(stable(2).maxStabledPets==1&&h.findSaved(2)->player.money==377&&stable(1).maxStabledPets==3);
        bytes=packet(2,999);Reader quoted(bytes.data(),bytes.size());h.receiveCommand(h.peers[0],quoted);
        assert(!h.peers[0].lastCommandSuccess&&stable(2).maxStabledPets==1&&h.findSaved(2)->player.money==377);
        const auto directory=h.directory;std::vector<uint8_t> before,after;
        assert(readFile(directory+"/realm.wprs",before,MaxSaveSize));
        const auto priorGuest=h.findSaved(2)->player.money,priorSavedHost=h.findSaved(1)->player.money;
        assert(atomicWrite(directory+"/not-a-directory",{1,2,3},false));h.directory=directory+"/not-a-directory";
        assert(!h.runCommand(h.findSaved(2)->player,buy,f.result));
        assert(stable(2).maxStabledPets==1&&h.findSaved(2)->player.money==priorGuest&&
            h.findSaved(1)->player.money==priorSavedHost&&h.self.money==300);
        h.directory=directory;assert(readFile(directory+"/realm.wprs",after,MaxSaveSize)&&after==before);
        LocalRealm loaded;loaded.impl_->gameplay.useContent(h.gameplay.sharedContent());
        assert(loaded.setClientMaps(h.gameplay.clientMaps())&&loaded.impl_->parseSave(directory+"/realm.wprs"));
        assert(loaded.impl_->findSaved(1)->petStable.maxStabledPets==3&&loaded.impl_->findSaved(1)->player.money==300);
        assert(loaded.impl_->findSaved(2)->petStable.maxStabledPets==1&&loaded.impl_->findSaved(2)->player.money==377);
        h.self.money=1000;assert(f.realm.buyStableSlot(npc.guid)&&stable(1).maxStabledPets==4&&h.self.money==0);
        reject(buy);h.state=LocalRealmState::Stopped;
        std::cout<<"PASS actual stable slot purchase authority: exact paid/free prices, four-slot cap, own private stable, malformed/world/dead/missing/insufficient refusal, command-parser owner binding and replay no debit, real I/O failure rollback and Save67 reload; no UDP/private stable UI deck/full CheckStableMaster proof\n";
    }
    {
        LocalGameplay gameplay;auto content=rewardContent();
        LocalNpcDefinition service;service.id=88;service.name="Stable service fixture";
        service.npcFlags=kLocalNpcFlagStableMaster;content->npcs.push_back(service);gameplay.useContent(content);
        auto player=rewardPlayer(1);auto npc=rewardNpc(8800);npc.entry=88;npc.hostile=false;
        gameplay.setRemoteNpcs({npc});
        assert(gameplay.serviceNpc(player,kLocalNpcFlagStableMaster,npc.guid));
        auto refused=[&](LocalRealmNpc changed) {
            gameplay.setRemoteNpcs({changed});assert(!gameplay.serviceNpc(player,kLocalNpcFlagStableMaster,npc.guid));
        };
        auto changed=npc;changed.npcFlagsOverridden=true;changed.npcFlagsOverride=0;refused(changed);
        changed=npc;changed.dead=true;changed.health=0;refused(changed);
        changed=npc;changed.mapId=1;refused(changed);
        changed=npc;changed.instanceId=1;refused(changed);
        changed=npc;changed.x=100;refused(changed);
        changed=npc;changed.hostile=true;refused(changed);
        gameplay.setRemoteNpcs({npc});assert(!gameplay.serviceNpc(player,kLocalNpcFlagStableMaster,999));
        std::cout<<"PASS actual stable service NPC flag admission: effective source flag, override removal, dead/world/range/hostile/wrong GUID refusal; no purchase or complete CheckStableMaster proof\n";
    }
    {
        LocalRealm realm;auto& host=*realm.impl_;
        assert(!realm.stableSlotPrice(0));
        LocalStableSlotPrices prices;prices.prices={123u,0u,987654u,0xffffffffu};
        assert(realm.setStableSlotPrices(prices));
        assert(realm.stableSlotPrice(0)==123&&realm.stableSlotPrice(1)==0&&
            realm.stableSlotPrice(2)==987654&&realm.stableSlotPrice(3)==0xffffffff);
        assert(!realm.stableSlotPrice(4)&&!realm.stableSlotPrice(0xffffffff));
        auto invalid=prices;invalid.prices[2].reset();
        assert(!realm.setStableSlotPrices(invalid)&&host.stableSlotPrices==prices);
        LocalRealm::Impl retained;retained.retainConfiguration(host);
        assert(retained.stableSlotPrices==prices&&!retained.stableOwnerViewSerial&&
            !retained.stableRequestSerial&&retained.localStableOwner==LocalStableOwnerView{});
        auto replacement=prices;replacement.prices[0]=456;
        for(const auto state:{LocalRealmState::SinglePlayer,LocalRealmState::Hosting,
                             LocalRealmState::Connected,LocalRealmState::Connecting}) {
            host.state=state;
            assert(!realm.setStableSlotPrices(replacement)&&host.stableSlotPrices==prices);
        }
        host.state=LocalRealmState::Stopped;
        assert(realm.setStableSlotPrices(replacement)&&realm.stableSlotPrice(0)==456);
        std::cout<<"PASS actual Realm stable price admission: unavailable missing data, exact zero/max prices, four-slot cap, invalid/live/connecting rejection preserves prior configuration, actual retainConfiguration carries prices but no private session state; no original Application data proof\n";
    }
    {
        Fixture f(false,0,false,std::string(argv[1])+"/stable-save67");
        auto info=[](uint32_t number) {
            LocalStablePetInfo p;p.petNumber=number;p.creatureId=416;p.displayId=123;p.experience=456;
            p.health=13;p.mana=7;p.happiness=333000;p.lastSaveTime=123456;p.createdBySpellId=688;
            p.level=80;p.reactState=2;p.type=LocalStablePetType::Summon;p.wasRenamed=true;
            p.savedSpells={{42,pet::ActionType::Enabled},{43,pet::ActionType::Disabled}};
            p.name=std::string(200,'n');p.actionBar=std::string(300,'a');return p;
        };
        auto& first=f.h.findSaved(1)->petStable;first.maxStabledPets=4;
        first.currentPet=info(10);first.stabledPets[0]=info(11);first.unslottedPets={info(12)};
        auto& second=f.h.findSaved(2)->petStable;second.maxStabledPets=2;second.stabledPets[1]=info(20);
        const auto firstSaved=first,secondSaved=second;f.h.nextStablePetNumber=21;
        assert(f.h.saveRealm());std::vector<uint8_t> bytes;assert(readFile(f.h.directory+"/realm.wprs",bytes,MaxSaveSize));
        LocalRealm loaded;loaded.impl_->gameplay.useContent(f.h.gameplay.sharedContent());
        assert(loaded.setClientMaps(f.h.gameplay.clientMaps())&&loaded.impl_->parseSave(f.h.directory+"/realm.wprs"));
        assert(loaded.impl_->findSaved(1)->petStable==firstSaved&&loaded.impl_->findSaved(2)->petStable==secondSaved&&
            loaded.impl_->nextStablePetNumber==21&&loaded.impl_->gameplay.pets().empty());
        second.stabledPets[1]->petNumber=10;
        assert(!f.h.saveRealm());std::vector<uint8_t> retained;assert(readFile(f.h.directory+"/realm.wprs",retained,MaxSaveSize)&&retained==bytes);
        second=secondSaved;f.h.nextStablePetNumber=20;assert(!f.h.saveRealm());f.h.nextStablePetNumber=21;
        assert(readFile(f.h.directory+"/realm.wprs",retained,MaxSaveSize)&&retained==bytes);
        Writer originalTail;originalTail.u64(21);originalTail.u16(2);originalTail.u64(1);
        assert(writeLocalPetStable(originalTail,firstSaved,true));originalTail.u64(2);assert(writeLocalPetStable(originalTail,secondSaved,true));
        stripEnchantTimesForSave68(bytes); // the legacy fixtures below predate Save69
        const auto offset=bytes.size()-4-originalTail.bytes.size();
        assert(std::equal(originalTail.bytes.begin(),originalTail.bytes.end(),bytes.begin()+ptrdiff_t(offset)));
        for(unsigned mode=0;mode<4;++mode) {
            Writer badTail;badTail.u64(mode==3?20:21);badTail.u16(2);badTail.u64(1);
            assert(writeLocalPetStable(badTail,firstSaved));badTail.u64(mode==1?999:mode==2?1:2);
            auto badSecond=secondSaved;if(mode==0)badSecond.stabledPets[1]->petNumber=10;
            assert(writeLocalPetStable(badTail,badSecond));
            auto corrupt=bytes;corrupt.erase(corrupt.begin()+ptrdiff_t(offset),corrupt.end()-4);
            corrupt.insert(corrupt.begin()+ptrdiff_t(offset),badTail.bytes.begin(),badTail.bytes.end());
            corrupt=finishLegacySave(std::move(corrupt),67);
            const auto path=f.h.directory+"/invalid-stable-"+std::to_string(mode)+".wprs";
            assert(atomicWrite(path,corrupt,false)&&!loaded.impl_->parseSave(path));
            assert(loaded.impl_->findSaved(1)->petStable==firstSaved&&loaded.impl_->findSaved(2)->petStable==secondSaved&&
                loaded.impl_->nextStablePetNumber==21);
        }
        Writer legacy67Tail;legacy67Tail.u64(21);legacy67Tail.u16(2);legacy67Tail.u64(1);
        assert(writeLocalPetStable(legacy67Tail,firstSaved,false));legacy67Tail.u64(2);
        assert(writeLocalPetStable(legacy67Tail,secondSaved,false));
        auto legacy67=bytes;legacy67.erase(legacy67.begin()+ptrdiff_t(offset),legacy67.end()-4);
        legacy67.insert(legacy67.begin()+ptrdiff_t(offset),legacy67Tail.bytes.begin(),legacy67Tail.bytes.end());
        legacy67=finishLegacySave(std::move(legacy67),67);
        const auto legacy67Path=f.h.directory+"/legacy67.wprs";assert(atomicWrite(legacy67Path,legacy67,false));
        LocalRealm old67;old67.impl_->gameplay.useContent(f.h.gameplay.sharedContent());
        assert(old67.setClientMaps(f.h.gameplay.clientMaps())&&old67.impl_->parseSave(legacy67Path));
        auto expectedFirst67=firstSaved,expectedSecond67=secondSaved;
        auto clearSpellRows=[](LocalPetStable& stable){
            if(stable.currentPet)stable.currentPet->savedSpells.clear();
            for(auto& pet:stable.stabledPets)if(pet)pet->savedSpells.clear();
            for(auto& pet:stable.unslottedPets)pet.savedSpells.clear();
        };
        clearSpellRows(expectedFirst67);clearSpellRows(expectedSecond67);
        assert(old67.impl_->findSaved(1)->petStable==expectedFirst67&&
            old67.impl_->findSaved(2)->petStable==expectedSecond67&&old67.impl_->nextStablePetNumber==21);
        std::cout<<"PASS actual Save68 private spell rows and Save67 legacy empty-spell migration\n";
        auto legacy=bytes;legacy.erase(legacy.begin()+ptrdiff_t(offset),legacy.end()-4);
        legacy=finishLegacySave(std::move(legacy),66);const auto legacyPath=f.h.directory+"/legacy66.wprs";
        assert(atomicWrite(legacyPath,legacy,false));LocalRealm old66;old66.impl_->gameplay.useContent(f.h.gameplay.sharedContent());
        assert(old66.setClientMaps(f.h.gameplay.clientMaps())&&old66.impl_->parseSave(legacyPath));
        assert(old66.impl_->nextStablePetNumber==1);
        for(const auto& record:old66.impl_->saved)assert(record.petStable.empty());
        std::cout<<"PASS actual Save67 durable PetStable fields/owners/number sequence, global duplicate/owner/counter refusal without state or file mutation and Save66 empty-stable migration; no actor/service integration\n";
    }
    {
        LocalGameplay first,same,different;std::string error;
        const auto before=first.content().fingerprint;
        assert(first.setArenaAllowedEnchantments({1},error));
        assert(first.content().arenaEnchantmentsReady&&first.content().fingerprint!=before);
        const auto installed=first.content().fingerprint;
        assert(first.setArenaAllowedEnchantments({1},error)&&first.content().fingerprint==installed);
        assert(!first.setArenaAllowedEnchantments({2},error)&&first.content().fingerprint==installed);
        assert(same.setArenaAllowedEnchantments({1},error)&&same.content().fingerprint==installed);
        assert(different.setArenaAllowedEnchantments({2},error)&&different.content().fingerprint!=installed);
        LocalGameplay invalid;
        for(const auto& ids:std::vector<std::vector<uint32_t>>{{0},{2,1},{1,1}})
            assert(!invalid.setArenaAllowedEnchantments(ids,error)&&!invalid.content().arenaEnchantmentsReady);
        LocalRealm configured,replacement;
        LocalPetSpellSourceInfo petSource;petSource.id=42;
        petSource.attributes[0]=0x40;petSource.casterAuraState=17;petSource.casterAuraSpell=0xf1234567u;
        std::vector<LocalPetSpellSourceInfo> petSources{petSource};
        assert(configured.setPetSpellSourceCatalog(petSources));
        petSources[0].casterAuraSpell=1; // Configuration owns its data.
        assert(configured.impl_->gameplay.petSpellSourceInfo(42)==std::optional<LocalPetSpellSourceInfo>(petSource));
        assert(!configured.impl_->gameplay.petSpellSourceInfo(99));
        auto invalidSources=petSources;invalidSources[0].id=0;
        assert(!configured.setPetSpellSourceCatalog(invalidSources));
        assert(configured.impl_->gameplay.petSpellSourceInfo(42)==std::optional<LocalPetSpellSourceInfo>(petSource));
        assert(configured.setPetSpellMetadataResolver([](uint32_t id)->std::optional<bool>{
            if(id==7800)return true;if(id==3110)return false;return std::nullopt;
        }));
        assert(configured.setArenaAllowedEnchantments({1,2}));
        replacement.impl_->retainConfiguration(*configured.impl_);
        assert(replacement.impl_->gameplay.petSpellSourceInfo(42)==std::optional<LocalPetSpellSourceInfo>(petSource));
        assert(replacement.impl_->gameplay.pets().empty()); // Metadata grants no creature/spell knowledge.
        assert(replacement.impl_->petSpellMetadataResolver);
        assert(replacement.impl_->petSpellMetadataResolver(7800)==std::optional<bool>(true));
        assert(replacement.impl_->petSpellMetadataResolver(3110)==std::optional<bool>(false));
        assert(!replacement.impl_->petSpellMetadataResolver(99999));
        assert(replacement.impl_->gameplay.content().arenaEnchantmentsReady);
        assert((replacement.impl_->gameplay.content().arenaAllowedEnchantments==std::vector<uint32_t>{1,2}));
        const auto retainedFingerprint=replacement.impl_->gameplay.content().fingerprint;
        assert(replacement.setArenaAllowedEnchantments({1,2}));
        assert(replacement.impl_->gameplay.content().fingerprint==retainedFingerprint);
    }
    for(bool refuseEnchantEntry:{true,false}) {
        Fixture f(false,0,false,std::string(argv[1])+(refuseEnchantEntry?"/enchant-refused":"/enchant-committed"));
        auto content=std::make_shared<LocalWorldContent>(f.h.gameplay.content());
        for(uint32_t id:{62401u,62402u}) {
            LocalItemDefinition item;item.id=id;item.name="Arena enchant weapon";item.stack=1;
            item.inventoryType=13;item.sourceItemClass=2;content->items.push_back(item);
        }
        for(uint32_t id:{62010u,62011u}) {
            LocalSpellDefinition spell;spell.id=id;spell.name="Authored item modifier";
            spell.weaponImbueKind=5;spell.weaponImbueEnchant=id==62010?1:2;
            spell.durationMs=10000;spell.buffWeaponDamage=6;
            spell.sourceAllowEnteringArena=id==62011;content->spells.push_back(spell);
        }
        std::sort(content->items.begin(),content->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        std::sort(content->spells.begin(),content->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        if(refuseEnchantEntry)for(auto& spell:content->spells)if(spell.id==543)spell.sourceAllowEnteringArena=true;
        f.h.gameplay.useContent(content);std::string error;
        assert(f.h.gameplay.setArenaAllowedEnchantments({1},error));
        assert(!f.realm.setArenaAllowedEnchantments({1})); // Active session API refusal.
        LocalBgMatch match;match.id=908;match.key={4,0,2,false};match.phase=LocalBgPhase::Preparing;
        for(uint64_t guid=1;guid<=4;++guid) {
            auto* player=f.h.battlegroundPlayer(guid);player->inventory={{62401,1,0},{62402,1,1}};
            player->inventory[0].instance.temporaryEnchantId=1;
            player->inventory[1].instance.temporaryEnchantId=2;
            for(auto& item:player->inventory){item.instance.permanentEnchantId=777;item.instance.socketEnchantIds[0]=999;}
            player->bank[0]=player->inventory[1];player->bank[0].bagSlot=255;
            player->equipment[15]=62401;
            player->statAuras={{62010,10000,player->mapId,player->instanceId,guid},
                              {62011,10000,player->mapId,player->instanceId,guid}};
            match.players.push_back({guid,uint8_t(guid>2),true,false,false});
        }
        if(refuseEnchantEntry) {
            auto* third=f.h.battlegroundPlayer(3);
            third->statAuras.assign(kLocalMaxStatAuras,{543,10000,third->mapId,third->instanceId,third->guid});
        }
        std::vector<LocalRealmPlayer> before;
        for(uint64_t guid=1;guid<=4;++guid)before.push_back(*f.h.battlegroundPlayer(guid));
        assert(f.h.beginBattlegroundTransfer(match)==!refuseEnchantEntry);
        if(refuseEnchantEntry) {
            for(const auto& old:before) {
                const auto* player=f.h.battlegroundPlayer(old.guid);
                assert(player->inventory==old.inventory&&player->bank==old.bank&&player->equipment==old.equipment&&player->statAuras==old.statAuras);
            }
            continue;
        }
        assert(!f.h.gameplay.setArenaAllowedEnchantments({1},error)); // World reservation guard.
        f.h.gameplay.tick(.25f,f.h.activePlayers());
        for(uint64_t guid=1;guid<=4;++guid) {
            const auto* player=f.h.battlegroundPlayer(guid);
            assert(player->inventory[0].instance.temporaryEnchantId==1&&player->inventory[1].instance.temporaryEnchantId==0);
            assert(player->bank[0].instance.temporaryEnchantId==2);
            for(const auto& item:player->inventory)assert(item.instance.permanentEnchantId==777&&item.instance.socketEnchantIds[0]==999);
            assert(std::any_of(player->statAuras.begin(),player->statAuras.end(),[](const auto& aura){return aura.spellId==62010&&aura.remainingMs==9750;}));
            assert(std::none_of(player->statAuras.begin(),player->statAuras.end(),[](const auto& aura){return aura.spellId==62011;}));
        }
        assert(f.h.saveRealm());
        LocalRealm reload;reload.impl_->gameplay.useContent(f.h.gameplay.sharedContent());
        assert(reload.setClientMaps(f.h.gameplay.clientMaps())&&reload.impl_->parseSave(f.h.directory+"/realm.wprs"));
        for(uint64_t guid=1;guid<=4;++guid) {
            const auto* record=reload.impl_->findSaved(guid);assert(record);
            const auto* player=f.h.battlegroundPlayer(guid);
            assert(record->player.inventory==player->inventory&&record->player.bank==player->bank);
            assert(std::any_of(record->player.statAuras.begin(),record->player.statAuras.end(),[](const auto& aura){return aura.spellId==62010&&aura.remainingMs==9750;}));
            assert(std::none_of(record->player.statAuras.begin(),record->player.statAuras.end(),[](const auto& aura){return aura.spellId==62011;}));
        }
        std::cout<<"PASS actual Arena temporary-enchant policy/fingerprint, allowed worn modifier survives tick, forbidden carried modifier removed, permanent/socket/bank retained and active mutation refused; authored source only\n";
    }
    // Real four-owner admission, not merely a helper call. A failed third
    // owner's preparation must preserve even the first two staged inventories.
    for(bool refusePreparation:{true,false}) {
        Fixture f(false,0,false,std::string(argv[1])+(refusePreparation?"/conjured-refused":"/conjured-committed"));
        auto content=std::make_shared<LocalWorldContent>(f.h.gameplay.content());
        for(uint32_t id:{61001u,61002u,61003u}) {
            LocalItemDefinition item;item.id=id;item.name="Arena entry fixture";item.stack=20;
            item.sourceItemClass=id==61003?2:0;item.sourceItemFlags=id==61002?0:2;
            content->items.push_back(item);
        }
        std::sort(content->items.begin(),content->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalQuestDefinition collect;collect.id=2;collect.title="Conjured removal progress";
        collect.objectives={{LocalQuestObjective::Type::Collect,61001,5}};
        content->quests.push_back(collect);
        if(refusePreparation) {
            for(auto& spell:content->spells)if(spell.id==543)spell.sourceAllowEnteringArena=true;
            auto* third=f.h.battlegroundPlayer(3);
            third->statAuras.assign(kLocalMaxStatAuras,{543,10000,third->mapId,third->instanceId,third->guid});
        }
        f.h.gameplay.useContent(content);
        LocalBgMatch match;match.id=909;match.key={4,0,2,false};match.phase=LocalBgPhase::Preparing;
        std::vector<LocalRealmPlayer> before;
        for(uint64_t guid=1;guid<=4;++guid) {
            auto* player=f.h.battlegroundPlayer(guid);
            player->inventory={{61001,5,0},{61002,2,1},{61003,1,2}};
            // Bank position is its array index; bagSlot is carried-inventory
            // metadata and is not part of the canonical bank save payload.
            player->bank[0]={61001,10};player->equipment[0]=61001;
            player->bank[0].instance.permanentEnchantId=777;
            player->bank[0].instance.temporaryEnchantId=888;
            player->bank[0].instance.socketEnchantIds[0]=999;
            player->quests.push_back({2,LocalQuestStatus::Complete,{5}});
            before.push_back(*player);match.players.push_back({guid,uint8_t(guid>2),true,false,false});
        }
        assert(f.h.beginBattlegroundTransfer(match)==!refusePreparation);
        for(const auto& old:before) {
            const auto* player=f.h.battlegroundPlayer(old.guid);
            assert(player->bank==old.bank);
            if(refusePreparation) {
                assert(player->inventory==old.inventory&&player->equipment==old.equipment);
                assert(player->quests.back().status==LocalQuestStatus::Complete&&player->quests.back().progress[0]==5);
            }
            else {
                assert(player->inventory.size()==2&&player->equipment[0]==0);
                assert(player->inventory[0].itemId==61002&&player->inventory[1].itemId==61003);
                assert(player->quests.back().status==LocalQuestStatus::Active&&player->quests.back().progress[0]==0);
                auto durable=*player;assert(f.h.projectBattlegroundSave(durable));
                assert(durable.inventory==player->inventory&&durable.bank==old.bank);
            }
        }
        if(!refusePreparation) {
            const auto live=f.h.self;
            assert(f.h.saveRealm());
            assert(f.h.self.inventory==live.inventory&&f.h.self.bank==live.bank&&f.h.self.instanceId==live.instanceId);
            LocalRealm reload;reload.impl_->gameplay.useContent(content);
            assert(reload.setClientMaps(f.h.gameplay.clientMaps())&&reload.impl_->parseSave(f.h.directory+"/realm.wprs"));
            for(const auto& old:before) {
                const auto* record=reload.impl_->findSaved(old.guid);assert(record);
                const auto* current=f.h.battlegroundPlayer(old.guid);
                assert(record->player.inventory==current->inventory);
                assert(record->player.bank==old.bank);
                assert(!record->player.mapId&&!record->player.instanceId);
                assert(record->player.quests.back().status==LocalQuestStatus::Active&&record->player.quests.back().progress[0]==0);
            }
        }
    }
    std::cout<<"PASS actual four-owner Arena conjured-consumable commit, bank/non-consumable preservation, preparation-failure rollback and safe-return save projection\n";
    {
        // Actual staged host transfer: Original fields and live duration/locks.
        Fixture f(false,0,false);auto content=std::make_shared<LocalWorldContent>(f.h.gameplay.content());
        const auto prototype=*content->spell(40007);
        for(unsigned variant=0;variant<7;++variant) {
            auto spell=prototype;spell.id=60010+variant;
            spell.sourceRecoveryTimeMs=variant==1||variant==3?600000:599999;
            spell.sourceCategoryRecoveryTimeMs=variant==2?600000:0;
            spell.sourceIgnoreArenaRestrictions=variant==3||variant==6;content->spells.push_back(spell);
        }
        std::sort(content->spells.begin(),content->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        f.h.gameplay.useContent(content);
        for(uint64_t guid=1;guid<=4;++guid) {
            auto* p=f.h.battlegroundPlayer(guid);
            p->cooldowns={{60010,777},{60011,777},{60012,777},{60013,777},{69999,777},
                {60014,777,0,0,600000},{60015,777,0,0,777,true},{60016,777,0,0,777,true}};
        }
        LocalBgMatch match;match.id=905;match.key={4,0,2,false};match.phase=LocalBgPhase::Preparing;
        for(uint64_t guid=1;guid<=4;++guid)match.players.push_back({guid,uint8_t(guid>2),true,false,false});
        assert(f.h.beginBattlegroundTransfer(match));
        for(uint64_t guid=1;guid<=4;++guid) {
            const auto* p=f.h.battlegroundPlayer(guid);
            const auto remains=[&](uint32_t spell){return std::any_of(p->cooldowns.begin(),p->cooldowns.end(),[&](const auto& row){return row.spellId==spell&&row.remainingMs==777;});};
            assert(!remains(60010)&&remains(60011)&&remains(60012)&&!remains(60013)&&remains(69999));
            assert(remains(60014)&&remains(60015)&&!remains(60016));
        }
        std::cout<<"PASS actual Arena host cooldown Original Recovery/Category and live maximum 600000 boundary, infinite lock preservation and override precedence; unknown spell preserved\n";
    }
    for(unsigned variant=0;variant<6;++variant) {
        NpcSpellFixture f(4008);
        for(auto& d:f.c->spells)if(d.id==5401) {
            d.sourceAlwaysHit=true;d.sourceCantCrit=true;d.damage=d.damageMax=8;d.damagePerLevel=0;
            d.periodicDamage=d.periodicDamageMax=10;d.periodicIntervalMs=1000;d.durationMs=5000;
            d.sourceAllowEnteringArena=variant==1||variant==3;
            d.deathPersistent=variant==2;d.sourceRemoveEnteringArena=variant==3;
            if(variant==4){d.npcRemovalSpellId=61000;d.npcRemovalLow=d.npcRemovalHigh=7;d.npcRemovalSchool=8;}
            if(variant==5){d.periodicDamage=d.periodicDamageMax=d.periodicIntervalMs=0;d.npcPlayerControl=1;d.mechanic=kLocalMechanicStunned;}
        }
        f.arm();f.tick();assert(f.p.harmfulAuras.size()==1);
        if(variant==5)assert(std::any_of(f.p.diminishing.begin(),f.p.diminishing.end(),[](const auto& row){return row.stack==1;}));
        f.game.setRemoteNpcs({}); // Combat ended; committed ordinary aura remains on its holder.
        f.p.attackTarget=f.q.attackTarget=0;
        uint32_t world=0;std::string error;
        assert(f.game.setClientMaps({{0,0,0,0,"Authored world"},{559,4,10,0,"Authored arena"}},error));
        assert(f.game.reservePvpInstance(904,559,true,{{1,0},{2,1}},world,error));
        assert(f.game.transferToPvp(f.p,904,{559,world,0,0,0,0},error));
        assert(f.game.transferToPvp(f.q,904,{559,world,1,0,0,0},error));
        const auto health=f.p.health;
        f.game.reconcileArenaEntryPeriodicAuras(904,{&f.p,&f.q});
        const bool retained=variant==1||variant==2;
        assert(f.p.harmfulAuras.size()==unsigned(retained));
        if(variant==5)assert(std::all_of(f.p.diminishing.begin(),f.p.diminishing.end(),[](const auto& row){return row.stack==0;}));
        if(variant==4) {
            assert(f.p.health==health-7);
            const auto events=f.game.combatEvents();
            assert(std::count_if(events.begin(),events.end(),[](const auto& event){return event.spell==61000&&event.effective==7;})==1);
            f.game.reconcileArenaEntryPeriodicAuras(904,{&f.p,&f.q});
            assert(f.p.health==health-7);
        }
        f.tick(4);
        assert(f.p.harmfulAuras.size()==unsigned(retained));
        if(retained)assert(f.p.harmfulAuras.front().remainingMs<5000);
    }
    std::cout<<"PASS actual NPC-applied Arena negative periodic entry: ordinary/forced removal, allow/death-persistent retention, queued removal damage once and retained timer advances; no original DBC or pet proof\n";
    {
        Fixture f(false,0,false);
        auto outsider=f.h.self;outsider.guid=5;
        LocalRealm::Impl::Peer peer;peer.guid=5;peer.identity={5,25};peer.session=1005;
        peer.loading=false;f.h.peers.push_back(peer);f.h.saved.push_back({peer.identity,outsider});
        auto* caster=f.h.battlegroundPlayer(5);assert(caster);
        assert(f.cast(*caster,f.h.self,40013));
        LocalBgMatch match;match.id=903;match.key={4,0,2,false};match.phase=LocalBgPhase::Preparing;
        for(uint64_t guid=1;guid<=4;++guid)match.players.push_back({guid,uint8_t(guid>2),true,false,false});
        assert(f.h.beginBattlegroundTransfer(match));
        auto& target=f.h.self;
        assert(caster->mapId==0&&target.mapId==559);
        assert(target.healingAuras.size()==1&&target.healingAuras.front().casterGuid==5);
        target.health=100;f.advance(4,false);
        assert(target.health>=110&&target.healingAuras.size()==1&&target.healingAuras.front().remainingMs==4000);
        auto ticks=f.h.gameplay.combatEvents();
        assert(std::count_if(ticks.begin(),ticks.end(),[](const auto& event){
            return event.kind==LocalCombatEventKind::PeriodicHeal&&event.spell==40013&&event.source==5&&event.target==1&&
                   event.mapId==559&&event.attempted==10&&event.effective==10;
        })==1);
        std::erase_if(f.h.peers,[](const auto& value){return value.guid==5;});
        target.health=100;f.advance(4,false);
        assert(target.health>=110&&target.healingAuras.size()==1&&target.healingAuras.front().remainingMs==3000);
        ticks=f.h.gameplay.combatEvents();
        assert(std::count_if(ticks.begin(),ticks.end(),[](const auto& event){
            return event.kind==LocalCombatEventKind::PeriodicHeal&&event.spell==40013&&event.source==5&&event.target==1&&
                   event.mapId==559&&event.attempted==10&&event.effective==10;
        })==2);
        std::cout<<"PASS actual Arena allowed ordinary HoT survives foreign-world and disconnected caster with stored caster GUID and advancing timer; pet/channel cleanup not covered\n";
    }
    {
        Fixture f(false,0,false);auto& p=f.h.self;
        for(uint32_t id:{40012u,40013u,40014u}){p.globalCooldownMs=0;assert(f.cast(p,p,id));}
        assert(p.healingAuras.size()==3);
        LocalBgMatch match;match.id=902;match.key={4,0,2,false};match.phase=LocalBgPhase::Preparing;
        for(uint64_t guid=1;guid<=4;++guid)match.players.push_back({guid,uint8_t(guid>2),true,false,false});
        assert(f.h.beginBattlegroundTransfer(match));
        assert(p.healingAuras.size()==1&&p.healingAuras.front().spellId==40013&&p.healingAuras.front().remainingMs==5000);
        p.health=100;f.advance(4,false);
        assert(p.healingAuras.size()==1&&p.healingAuras.front().spellId==40013&&p.healingAuras.front().remainingMs==4000);
        std::cout<<"PASS actual Arena entry periodic self-heals: ordinary and forced-remove applications cleared, allowed application retains amount/timer and advances in new world; other-map caster and pet cleanup not covered\n";
    }
    {
        Fixture f(false,0,false);auto content=std::make_shared<LocalWorldContent>(f.h.gameplay.content());
        const auto ward=*content->spell(543);
        for(unsigned kind=1;kind<=4;++kind) {
            auto aura=ward;aura.id=60000+kind;
            aura.sourceAllowEnteringArena=kind==1||kind==4;
            aura.sourceRemoveEnteringArena=kind==4;
            aura.markerDebuff=kind==2||kind==3;aura.deathPersistent=kind==2;
            content->spells.push_back(aura);
        }
        std::sort(content->spells.begin(),content->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        f.h.gameplay.useContent(content);
        for(uint64_t guid=1;guid<=4;++guid) {
            auto* p=f.h.battlegroundPlayer(guid);
            for(uint32_t id:{543u,60001u,60002u,60003u,60004u})p->statAuras.push_back({id,10000,p->mapId,p->instanceId,p->guid});
        }
        LocalBgMatch match;match.id=901;match.key={4,0,2,false};match.phase=LocalBgPhase::Preparing;
        for(uint64_t guid=1;guid<=4;++guid)match.players.push_back({guid,uint8_t(guid>2),true,false,false});
        assert(f.h.beginBattlegroundTransfer(match));
        for(uint64_t guid=1;guid<=4;++guid) {
            const auto* p=f.h.battlegroundPlayer(guid);
            assert(p->statAuras.size()==3);
            for(uint32_t id:{32727u,60001u,60002u})assert(std::any_of(p->statAuras.begin(),p->statAuras.end(),
                [&](const auto& a){return a.spellId==id&&a.mapId==p->mapId&&a.instanceId==p->instanceId;}));
        }
        std::cout<<"PASS actual atomic Arena entry stored stat auras: ordinary positive/negative removed, allow and death-persistent negative retained, forced-remove overrides allow, canonical preparation applied after cleanup; periodic/pet cleanup not covered\n";
    }
    {
        Fixture f(false,0,true,{},true,true);
        for(const auto& member:f.current().players) {
            const auto* p=f.h.battlegroundPlayer(member.guid);
            assert(p->health==p->maxHealth&&p->mana==p->maxMana&&
                   !p->rageTenths&&!p->runicPowerTenths&&!p->resourceRegenRemainder);
            assert(p->cooldowns.size()==1&&p->cooldowns.front().remainingMs==777);
        }
        f.h.self.health=9;f.h.self.mana=4;f.h.syncBattlegrounds();
        assert(f.current().phase==LocalBgPhase::Preparing&&f.h.self.health==9&&f.h.self.mana==4);
        std::cout<<"PASS actual Arena entry one-shot power reset before start: all injured owners restored, carry discarded, unrelated cooldown preserved and repeated Preparing reconciliation does not heal\n";
    }
    {
        for(unsigned scenario=0;scenario<3;++scenario) {
            Fixture f(false,0,false);auto content=std::make_shared<LocalWorldContent>(f.h.gameplay.content());
            auto prep=std::find_if(content->spells.begin(),content->spells.end(),[](const auto& d){return d.id==32727;});
            assert(prep!=content->spells.end());
            if(scenario==0)prep->unsupportedReason="Authored unavailable Original profile";
            if(scenario==1)prep->triggeredOnly=false;
            if(scenario==2)for(auto& spell:content->spells)if(spell.id==543)spell.sourceAllowEnteringArena=true;
            f.h.gameplay.useContent(content); // Before any live reservation.
            if(scenario==2) {
                auto* third=f.h.battlegroundPlayer(3);
                third->statAuras.assign(kLocalMaxStatAuras,{543,10000,third->mapId,third->instanceId,third->guid});
            }
            std::vector<LocalRealmPlayer> before;
            LocalBgMatch match;match.id=900;match.key={4,0,2,false};match.phase=LocalBgPhase::Preparing;
            for(uint64_t guid=1;guid<=4;++guid) {
                auto* owner=f.h.battlegroundPlayer(guid);owner->health=7;owner->mana=3;
                owner->rageTenths=owner->runicPowerTenths=9;owner->resourceRegenRemainder=13;
                before.push_back(*f.h.battlegroundPlayer(guid));
                match.players.push_back({guid,uint8_t(guid>2),true,false,false});
            }
            assert(!f.h.beginBattlegroundTransfer(match));
            assert(f.h.battlegroundTransfers.empty()&&f.h.gameplay.pvpInstances().empty());
            assert(!f.h.battlegroundPreparationResetAt.count(match.id));
            for(size_t i=0;i<before.size();++i) {
                const auto& old=before[i];const auto* now=f.h.battlegroundPlayer(old.guid);
                assert(now->mapId==old.mapId&&now->instanceId==old.instanceId&&now->positionRevision==old.positionRevision&&
                       now->x==old.x&&now->y==old.y&&now->z==old.z&&now->statAuras==old.statAuras);
                assert(now->health==old.health&&now->mana==old.mana&&now->rageTenths==old.rageTenths&&
                       now->runicPowerTenths==old.runicPowerTenths&&now->resourceRegenRemainder==old.resourceRegenRemainder);
            }
        }
        std::cout<<"PASS actual host preparation atomic admission: refused source, non-server-only source and third-owner capacity failure preserve all four owners and release reservation without transfer/clock commit\n";
    }
    {
        Fixture f(false,0,true,{},true);std::string error;auto& player=f.h.self;
        for(const auto& member:f.current().players) {
            const auto* actor=f.h.battlegroundPlayer(member.guid);assert(actor);
            assert(actor->statAuras.size()==1&&actor->statAuras.front().spellId==32727&&
                   actor->statAuras.front().remainingMs==kLocalIndefiniteStatAuraMs);
        }
        assert(!f.cast(player,player,32727)); // No learned/client command authority.
        const auto original=player.statAuras;
        assert(f.h.gameplay.applyPvpPreparation(player,f.match,error));
        assert(player.statAuras.size()==1); // No duplicate holder on replay.
        player.statAuras.assign(kLocalMaxStatAuras,{543,10000,player.mapId,player.instanceId,player.guid});
        const auto full=player.statAuras;
        assert(!f.h.gameplay.applyPvpPreparation(player,f.match,error)&&player.statAuras==full);
        auto foreign=player;foreign.guid=9999;
        assert(!f.h.gameplay.applyPvpPreparation(foreign,f.match,error)&&foreign.statAuras==full);
        player.statAuras=original;
        f.h.now=double(f.current().startAt)/1000;f.h.syncBattlegrounds();
        assert(f.current().phase==LocalBgPhase::Active);
        for(const auto& member:f.current().players)
            assert(f.h.battlegroundPlayer(member.guid)->statAuras.empty());
        assert(!f.h.gameplay.applyPvpPreparation(player,f.match,error)&&player.statAuras.empty());
        std::cout<<"PASS actual director preparation entry/start: all owners receive authored server-only canonical aura, replay no duplicate, capacity/foreign/active refusal no mutation, client cast denied and start removes every preparation holder\n";
    }
    {
        LocalGameplay base,matching,different;std::string error;
        LocalSpellDefinition d;d.id=49999;d.name="Authored preparation reagent contract";
        d.clientSpell=true;d.allowableClasses=128;d.damage=1;
        assert(base.setStarterSpells({d},"",error));
        assert(matching.setStarterSpells({d},"",error));
        assert(base.content().fingerprint==matching.content().fingerprint);
        d.sourceNoReagentCostWithAura=true;
        assert(different.setStarterSpells({d},"",error));
        assert(base.content().fingerprint!=different.content().fingerprint);
        assert(different.content().spell(d.id)->sourceNoReagentCostWithAura);
        std::cout<<"PASS preparation reagent attribute changes actual starter spell content fingerprint, absent attribute remains compatible\n";
    }
    {
        for(unsigned scenario=0;scenario<7;++scenario) {
            Fixture f;auto& player=f.h.self;player.health=100;player.inventory.clear();
            const auto hold=[&](uint64_t caster){player.statAuras.push_back({40100,10000,player.mapId,player.instanceId,caster});};
            if(scenario==0) {
                assert(!f.cast(player,player,40008)&&f.result=="Missing reagent: Reward item");continue;
            }
            if(scenario==6) {
                assert(f.cast(player,player,40101));
                assert(player.statAuras.size()==1&&player.statAuras.front().spellId==40101&&
                       player.statAuras.front().remainingMs==kLocalIndefiniteStatAuraMs);
                player.globalCooldownMs=0;
            } else hold(player.guid);
            if(scenario==1) {
                assert(!f.cast(player,player,40009)&&f.result=="Missing reagent: Reward item");continue;
            }
            if(scenario==3||scenario==4)player.inventory.push_back({117,1});
            if(scenario==5)hold(2);
            assert(f.cast(player,player,40008)&&player.castingSpellId==40008);
            if(scenario==2||scenario==4)player.statAuras.clear();
            if(scenario==5)player.statAuras.erase(player.statAuras.begin());
            f.advance(4,false);
            assert(!player.castingSpellId);
            assert(player.health==(scenario==2?100u:130u));
            const auto count=player.inventory.empty()?0u:player.inventory.front().count;
            if(count!=(scenario==3?1u:0u)) {
                std::cerr<<"Reagent scenario="<<scenario<<" health="<<player.health<<" count="<<count<<" slots="<<player.inventory.size()<<" result="<<f.result<<"\n";
                for(const auto& slot:player.inventory)std::cerr<<" item="<<slot.itemId<<" count="<<slot.count<<"\n";
                for(const auto& aura:player.statAuras)std::cerr<<" aura="<<aura.spellId<<" ms="<<aura.remainingMs<<" map="<<aura.mapId<<" instance="<<aura.instanceId<<"\n";
            }
            assert(count==(scenario==3?1u:0u));
            if(scenario==6)assert(player.statAuras.size()==1&&player.statAuras.front().remainingMs==kLocalIndefiniteStatAuraMs);
        }
        std::cout<<"PASS actual casts with authored aura215: missing reagent without aura/attribute, waived check and retained reagent, completion recheck after remove, paid completion, surviving second holder and actual UntilRemoved aura cast/tick; director preparation lifecycle not covered\n";
    }
    {
        for(unsigned scenario=0;scenario<4;++scenario) {
            Fixture f;auto& player=f.h.self;player.health=100;player.mana=100;player.inventory={{117,1}};
            // A recent mana expenditure suppresses spirit regeneration while
            // this test measures the debit; normal regeneration has its suite.
            player.manaRegenDelayMs=5000;player.resourceRegenRemainder=0;player.manaRegenSubMilli=0;
            if(scenario) {
                // Cost/debit test holds authored canonical metadata; actual
                // server-only application and phase transitions have a separate case.
                player.statAuras.push_back({scenario==3?44521u:32727u,kLocalIndefiniteStatAuraMs,
                                           player.mapId,player.instanceId,player.guid});
                player.globalCooldownMs=0;
            }
            const uint32_t spell=scenario==2?40011:40010;
            const uint32_t cost=scenario==1?0:scenario==3?30:10;
            assert(f.cast(player,player,spell)&&player.castCostPrepared&&player.castPreparedCost==cost);
            f.advance(4,false);
            if(player.castingSpellId||player.health!=130||player.mana!=100-cost)
                std::cerr<<"Cost scenario="<<scenario<<" quote="<<cost<<" mana="<<player.mana<<" maxMana="<<player.maxMana<<" health="<<player.health<<" casting="<<player.castingSpellId<<" status="<<unsigned(player.castStatus)<<"\n";
            assert(!player.castingSpellId&&player.health==130&&player.mana==100-cost);
            const uint32_t reagent=player.inventory.empty()?0:player.inventory.front().count;
            assert(reagent==(scenario?1u:0u));
        }
        std::cout<<"PASS actual casts with authored preparation holders: mana debit baseline10, matching school zero, different school10, flat10 then percent50 gives30; reagent waiver independent of school cost\n";
    }
    {
        Fixture f(false,0,true,std::string(argv[1])+"/preparation-save");auto& player=f.h.self;
        LocalStatAura ward{543,10000,player.mapId,player.instanceId,player.guid};ward.absorbRemaining=100;
        player.statAuras={{32727,kLocalIndefiniteStatAuraMs,player.mapId,player.instanceId,player.guid},
                         {44521,kLocalIndefiniteStatAuraMs,player.mapId,player.instanceId,player.guid},ward};
        const auto live=player.statAuras;auto projected=player;
        assert(f.h.projectBattlegroundSave(projected));
        assert(projected.mapId==0&&!projected.instanceId&&projected.statAuras.size()==1&&projected.statAuras.front().spellId==543);
        assert(player.statAuras==live&&player.instanceId==f.world);
        assert(f.h.saveRealm());assert(player.statAuras==live&&player.instanceId==f.world);
        LocalRealm reload;reload.impl_->gameplay.useContent(std::make_shared<LocalWorldContent>(f.h.gameplay.content()));
        assert(reload.setClientMaps(f.h.gameplay.clientMaps())&&reload.impl_->parseSave(f.h.directory+"/realm.wprs"));
        const auto* saved=reload.impl_->findSaved(player.guid);assert(saved&&saved->player.mapId==0&&!saved->player.instanceId);
        assert(saved->player.statAuras.size()==1&&saved->player.statAuras.front().spellId==543);
        assert(f.h.battlegroundReturn(player,f.h.battlegroundTransfers.at(player.guid),false));
        assert(player.statAuras.size()==1&&player.statAuras.front().spellId==543);
        std::cout<<"PASS actual preparation safe-save/return: both canonical temporary auras removed, unrelated ward preserved, live save owner unchanged and disk reload safe\n";
    }
    {
        Fixture f;auto owners=f.h.activePlayers();
        std::sort(owners.begin(),owners.end(),[](auto* a,auto* b){return a->guid<b->guid;});
        assert(owners.size()==4);
        const std::array<LocalResourceType,4> pools={LocalResourceType::Mana,LocalResourceType::Energy,LocalResourceType::Rage,LocalResourceType::RunicPower};
        for(size_t i=0;i<owners.size();++i){auto& p=*owners[i];p.resourceType=pools[i];p.health=7;p.mana=3;
            p.rageTenths=p.runicPowerTenths=7;p.attackTarget=owners[(i+1)%4]->guid;p.authorityInCombat=true;
            p.castingSpellId=40004;p.castTarget=p.attackTarget;p.castRemainingMs=p.castTotalMs=1000;p.castStatus=LocalCastStatus::Casting;}
        owners[3]->classId=6;owners[3]->runeCooldownMs[0]=4000;
        const auto runes=owners[3]->runeCooldownMs;
        LocalRealmPet pet;pet.guid=kLocalPetGuidPrefix|1;pet.ownerGuid=1;pet.targetGuid=2;pet.kind=LocalPetKind::Controlled;
        pet.entry=416;pet.summonSpellId=688;pet.health=13;pet.maxHealth=100;pet.mapId=f.h.self.mapId;pet.instanceId=f.world;
        pet.command=LocalPetCommand::Stay;pet.commandAttack=true;pet.resourceType=2;pet.power=7;pet.maxPower=100;
        auto unrelated=pet;unrelated.guid=kLocalPetGuidPrefix|2;unrelated.ownerGuid=999;unrelated.mapId=0;unrelated.instanceId=0;
        assert(f.h.gameplay.restorePets({pet,unrelated},f.result));
        assert(!f.h.gameplay.stopPvpParticipantCombat(f.match,*owners[0])&&owners[0]->attackTarget);
        assert(f.h.battlegroundDirector.finish(f.match,0,f.h.battlegroundNow()));f.h.syncBattlegrounds();
        for(size_t i=0;i<owners.size();++i){const auto& p=*owners[i];
            assert(p.health==p.maxHealth&&p.mana==(i<2?p.maxMana:0)&&!p.rageTenths&&!p.runicPowerTenths);
            assert(!p.attackTarget&&!p.castingSpellId&&!p.castTarget&&!p.authorityInCombat&&p.castStatus==LocalCastStatus::Interrupted);}
        assert(owners[3]->runeCooldownMs==runes);
        const auto* stopped=f.h.gameplay.controlledPet(1);assert(stopped&&!stopped->targetGuid&&!stopped->commandAttack&&
            stopped->health==13&&stopped->power==7&&stopped->command==LocalPetCommand::Stay);
        const auto& pets=f.h.gameplay.pets();const auto other=std::find_if(pets.begin(),pets.end(),[](const auto& p){return p.ownerGuid==999;});
        assert(other!=pets.end()&&other->targetGuid==2&&other->commandAttack);
        assert(!f.realm.setLocalPosition(f.h.self.mapId,f.h.self.x+1,f.h.self.y,f.h.self.z,f.h.self.orientation));
        for(auto* p:owners){p->health=2;p->mana=1;}f.h.syncBattlegrounds();
        for(const auto* p:owners)assert(p->health==2&&p->mana==1);
        f.h.now=double(f.current().removeAt)/1000+.001;f.h.syncBattlegrounds();
        assert(!f.h.self.instanceId&&f.realm.setLocalPosition(0,f.h.self.x+1,f.h.self.y,f.h.self.z,f.h.self.orientation));
        std::cout<<"PASS actual Arena one-shot end health/power reset, preserved rune cooldowns/pet pools/command, scoped player+pet combat stop, result movement block and return-world release\n";
    }
    {
        Fixture f(false,0,true,std::string(argv[1])+"/arena-pet-save");
        LocalRealmPet pet;pet.guid=kLocalPetGuidPrefix|1;pet.ownerGuid=1;pet.targetGuid=2;
        pet.kind=LocalPetKind::Controlled;
        pet.entry=416;pet.summonSpellId=688;pet.health=13;pet.maxHealth=100;
        pet.mapId=f.h.self.mapId;pet.instanceId=f.world;pet.x=25;pet.y=26;pet.z=27;
        pet.command=LocalPetCommand::Stay;pet.commandAttack=true;pet.stayX=25;pet.stayY=26;pet.stayZ=27;
        pet.resourceType=2;pet.power=7;pet.maxPower=100;
        auto guest=pet;guest.guid=kLocalPetGuidPrefix|2;guest.ownerGuid=2;
        guest.command=LocalPetCommand::Follow;guest.stayX=guest.stayY=guest.stayZ=0;
        auto unrelated=guest;unrelated.guid=kLocalPetGuidPrefix|3;unrelated.ownerGuid=999;
        unrelated.mapId=0;unrelated.instanceId=0;
        assert(f.h.gameplay.restorePets({pet,guest,unrelated},f.result));
        const auto live=f.h.gameplay.pets();
        assert(f.h.saveRealm());
        assert(f.h.gameplay.pets()==live&&f.h.self.instanceId==f.world);
        LocalRealm loaded;loaded.impl_->gameplay.useContent(f.h.gameplay.sharedContent());
        assert(loaded.setClientMaps(f.h.gameplay.clientMaps()));
        assert(loaded.impl_->parseSave(f.h.directory+"/realm.wprs"));
        auto* owner=loaded.impl_->findSaved(1);auto* guestOwner=loaded.impl_->findSaved(2);
        assert(owner&&guestOwner&&owner->player.mapId==0&&!owner->player.instanceId);
        for(uint64_t guid:{1ULL,2ULL}) {
            const auto* restored=loaded.impl_->gameplay.controlledPet(guid);assert(restored);
            const auto* savedOwner=loaded.impl_->findSaved(guid);assert(savedOwner);
            assert(restored->mapId==savedOwner->player.mapId&&restored->instanceId==savedOwner->player.instanceId);
            assert(restored->x==savedOwner->player.x&&restored->y==savedOwner->player.y&&restored->z==savedOwner->player.z);
            assert(restored->health==13&&restored->power==7&&!restored->targetGuid&&!restored->commandAttack);
            if(guid==1)assert(restored->command==LocalPetCommand::Stay&&restored->stayX==restored->x&&
                restored->stayY==restored->y&&restored->stayZ==restored->z);
        }
        const auto& restoredPets=loaded.impl_->gameplay.pets();
        const auto untouched=std::find_if(restoredPets.begin(),restoredPets.end(),[](const auto& p){return p.ownerGuid==999;});
        assert(untouched!=restoredPets.end()&&untouched->targetGuid==unrelated.targetGuid&&untouched->x==unrelated.x);
        loaded.impl_->gameplay.tick(.1f,{&owner->player,&guestOwner->player});
        assert(loaded.impl_->gameplay.controlledPet(1)&&loaded.impl_->gameplay.controlledPet(2));
        // Return can commit before the next pet tick. Its old transient actor
        // still needs a safe projection even after the transfer is removed.
        const auto transfer=f.h.battlegroundTransfers.at(1);
        assert(f.h.battlegroundReturn(f.h.self,transfer,false));
        f.h.battlegroundTransfers.erase(1);
        assert(f.h.saveRealm()&&f.h.gameplay.pets()==live);
        LocalRealm returned;returned.impl_->gameplay.useContent(f.h.gameplay.sharedContent());
        assert(returned.setClientMaps(f.h.gameplay.clientMaps()));
        assert(returned.impl_->parseSave(f.h.directory+"/realm.wprs"));
        assert(returned.impl_->gameplay.controlledPet(1)->mapId==0&&
            returned.impl_->gameplay.controlledPet(1)->instanceId==0);
        std::vector<uint8_t> before,after;
        assert(readFile(f.h.directory+"/realm.wprs",before,MaxSaveSize));
        std::erase_if(f.h.saved,[](const auto& record){return record.player.guid==2;});
        assert(!f.h.saveRealm()&&f.h.error.find("durable owner")!=std::string::npos);
        assert(readFile(f.h.directory+"/realm.wprs",after,MaxSaveSize)&&before==after);
        assert(f.h.gameplay.pets()==live);
        std::cout<<"PASS actual Arena pet safe-save projection/reload: host and guest world/position/STAY, pools preserved, live roster untouched, unrelated owner unchanged and first tick retains pets\n";
        std::cout<<"PASS actual Arena pet return-before-tick safe save and missing-owner refusal preserve prior file and live roster\n";
    }
    {uint64_t wide=UINT64_MAX-1;localPvpScoreAdd(wide,uint64_t(9));assert(wide==UINT64_MAX);
     uint32_t narrow=UINT32_MAX;localPvpScoreAdd(narrow,uint32_t(1));assert(narrow==UINT32_MAX);}
    {Fixture f(false,0,false);const auto revision=f.h.battlegroundDirector.revision();
     assert(!f.realm.joinBattleground(8800,4,false,2,true));
     assert(f.h.battlegroundDirector.queues().empty()&&f.h.battlegroundDirector.revision()==revision&&
            f.h.battlegroundDirector.matches().empty());
     std::cout<<"PASS actual host refuses Rated Arena without durable team/MMR authority and mutates no queue/match state\n";}
    {Fixture f(false,0,false,std::string(argv[1])+"/arena-teams");
     // 4.962 a team is founded only by turning in a signed charter (HandleTurnInPetitionOpcode); the charter's
     // ArenaTeam::Create is seeded here, and the direct command founds nothing.
     const auto found=[&](uint64_t captain,uint8_t type,const std::string& name){uint32_t id=0;
         assert(f.h.arenaTeams.create(captain,type,name,0,1500,id));f.h.dirty=true;assert(f.h.saveRealm());f.h.syncArenaTeams(true);return id;};
     LocalArenaTeamRequest create;create.action=LocalArenaTeamAction::Create;create.type=2;create.name="LAN Team";
     assert(!f.realm.arenaTeamCommand(create)&&f.h.arenaTeams.teams().empty());found(1,2,"LAN Team");
     const auto* created=f.h.arenaTeams.teamFor(1,2);assert(created&&created->id==1&&created->captain==1);
     const uint32_t createdId=created->id;
     LocalArenaTeamRequest invite;invite.action=LocalArenaTeamAction::Invite;invite.teamId=createdId;invite.target=2;
     assert(f.realm.arenaTeamCommand(invite));const auto* pending=f.h.arenaTeamDirector.invitation(2,2);assert(pending);
     const auto inviteId=pending->id;LocalRealmCommand accept{LocalAction::ArenaTeamAccept,0,inviteId};
     auto* guest=f.h.findSaved(2);assert(guest&&f.h.runCommand(guest->player,accept,f.result));
     const auto* team=f.h.arenaTeams.team(createdId);assert(team&&team->members.size()==2&&LocalArenaTeamStore::member(*team,2));
     auto guestView=f.h.arenaTeamViewFor(2);assert(validLocalArenaTeamView(guestView,2)&&guestView.teams.size()==1&&guestView.invitations.empty());
     LocalRealm client;client.impl_->state=LocalRealmState::Connected;client.impl_->self.guid=2;
     Writer deck;deck.u32(1);assert(writeLocalArenaTeamView(deck,guestView,2));Reader decoded(deck.bytes.data(),deck.bytes.size());
     client.impl_->receiveArenaTeams(decoded);assert(client.arenaTeamView()==guestView&&client.arenaTeamRevision()==1);
     const auto bgRoster=f.h.battlegroundActors();
     for(uint64_t guid:{1ULL,2ULL}){const auto actor=std::find_if(bgRoster.begin(),bgRoster.end(),[&](const auto& row){return row.guid==guid;});
         assert(actor!=bgRoster.end()&&actor->arenaAuthority[0].team==createdId&&actor->arenaAuthority[0].matchmakingRating==1500&&
                !actor->arenaAuthority[1].team&&!actor->arenaAuthority[2].team);}
     const auto nonmember=std::find_if(bgRoster.begin(),bgRoster.end(),[](const auto& row){return row.guid==3;});
     assert(nonmember!=bgRoster.end()&&!nonmember->arenaAuthority[0].team);
     LocalArenaTeamRequest promote;promote.action=LocalArenaTeamAction::Promote;promote.teamId=createdId;promote.target=2;
     const auto savedDirectory=f.h.directory;f.h.directory+="/missing-parent/subdirectory";
     assert(!f.realm.arenaTeamCommand(promote));assert(f.h.arenaTeams.team(createdId)->captain==1);
     f.h.directory=savedDirectory;assert(f.h.saveRealm());
     const auto runTeam=[&](LocalRealmPlayer& player,LocalAction action,uint32_t id,uint64_t target,const std::string& name={}){
         LocalRealmCommand cmd{action};cmd.id=id;cmd.target=target;cmd.arenaTeamName=name;return f.h.runCommand(player,cmd,f.result);};
     const auto runParty=[&](LocalRealmPlayer& player,LocalAction action,uint64_t target,uint32_t inviteId=0){
         LocalRealmCommand cmd{action};cmd.target=target;cmd.id=inviteId;return f.h.runCommand(player,cmd,f.result);};
     auto* player3=f.h.findSaved(3);auto* player4=f.h.findSaved(4);assert(player3&&player4);
     assert(!runTeam(player3->player,LocalAction::ArenaTeamCreate,2,0,"Second Team"));found(3,2,"Second Team");
     const auto* team2=f.h.arenaTeams.teamFor(3,2);assert(team2&&team2->id!=createdId);const auto team2Id=team2->id;
     assert(runTeam(player3->player,LocalAction::ArenaTeamInvite,team2Id,4));
     const auto* invite4=f.h.arenaTeamDirector.invitation(4,2);assert(invite4);
     assert(runTeam(player4->player,LocalAction::ArenaTeamAccept,invite4->id,0));
     assert(runParty(f.h.self,LocalAction::PartyInvite,2));const auto* party2=f.h.partyDirector.invitation(2);assert(party2);
     assert(runParty(f.h.findSaved(2)->player,LocalAction::PartyAccept,0,party2->id));
     assert(runParty(player3->player,LocalAction::PartyInvite,4));const auto* party4=f.h.partyDirector.invitation(4);assert(party4);
     assert(runParty(player4->player,LocalAction::PartyAccept,0,party4->id));
     auto seededRatedWeek=f.h.arenaTeams.teams();
     for(auto& team:seededRatedWeek){team.weekGames=9;team.weekWins=4;
         for(auto& member:team.members) {
             member.weekGames=9;member.weekWins=4;
             if(team.id==createdId) {
                 member.matchmakerRating=member.guid==1?1200:1801;
                 member.maxMatchmakerRating=std::max(member.maxMatchmakerRating,member.matchmakerRating);
             }
         }}
     assert(f.h.arenaTeams.restore(f.h.arenaTeams.nextId(),std::move(seededRatedWeek)));
     f.h.arenaWeekPeriod=200;assert(f.h.saveRealm());
     const auto ratedJoin=[&](LocalRealmPlayer& player){LocalRealmCommand cmd{LocalAction::BattlegroundJoin};
         cmd.id=4;cmd.bid=2;cmd.buyout=1;cmd.durationMinutes=1;cmd.serviceNpcGuid=8800;return f.h.runCommand(player,cmd,f.result);};
     assert(ratedJoin(f.h.self));assert(f.h.battlegroundDirector.queues().size()==1&&
         f.h.battlegroundDirector.queues().front().arenaTeam==createdId&&f.h.battlegroundDirector.queues().front().matchmakingRating==1500);
     assert(f.h.arenaTeamHasRatedActivity(createdId)&&!f.realm.arenaTeamCommand(promote)&&f.h.arenaTeams.team(createdId)->captain==1);
     assert(ratedJoin(player3->player));
     assert(f.h.battlegroundDirector.matches().size()==1&&f.h.battlegroundDirector.matches().front().key.rated&&
         f.h.battlegroundDirector.matches().front().groups.size()==2&&f.h.battlegroundDirector.queues().empty());
     f.match=f.h.battlegroundDirector.matches().front().id;
     const auto invited=f.h.battlegroundDirector.matches().front().players;
     for(const auto& participant:invited){auto* player=f.h.battlegroundPlayer(participant.guid);assert(player);
         assert(f.h.runCommand(*player,{LocalAction::BattlegroundAnswer,f.match,1},f.result));}
     assert(f.current().phase==LocalBgPhase::Preparing);
     f.world=f.h.self.instanceId;assert(f.world);f.realm.setWorldLoading(false);
     assert(f.realm.confirmWorldEntry(f.h.self.mapId,f.world,f.h.self.positionRevision));
     for(auto& peer:f.h.peers){auto* player=f.h.findSaved(peer.guid);assert(player);peer.loading=false;
         assert(f.h.acknowledgeBattlegroundEntry(player->player.guid,player->player.mapId,player->player.instanceId,
                                                player->player.positionRevision));}
     f.h.now=double(f.current().startAt)/1000.0;f.h.syncBattlegrounds();assert(f.current().phase==LocalBgPhase::Active);
     assert(f.h.arenaTeamHasRatedActivity(createdId));
     assert(!f.realm.arenaTeamCommand(promote)&&f.h.arenaTeams.team(createdId)->captain==1);
     auto winners=f.side(0),losers=f.side(1);assert(winners.size()==2&&losers.size()==2);
     assert(f.cast(*winners[0],*losers[0],40000)&&losers[0]->dead&&f.current().phase==LocalBgPhase::Active);
     assert(f.cast(*winners[1],*losers[1],40000)&&losers[1]->dead&&f.current().phase==LocalBgPhase::Finished&&f.current().winner==0);
      f.h.syncBattlegrounds();assert(f.h.arenaResultJournal.size()==1);
     const auto& ratedResult=f.h.arenaResultJournal.front();
     assert((ratedResult.rated&&ratedResult.teamIds==std::array<uint32_t,2>{createdId,team2Id}&&ratedResult.settled&&
             f.h.arenaTeams.team(createdId)->seasonGames==1&&f.h.arenaTeams.team(team2Id)->seasonGames==1));
     assert((ratedResult.matchmakingCaptured&&ratedResult.matchmakingRatings==std::array<uint32_t,2>{1500,1500}));
     // Both winners remain above the newly created team's post-match rating.
     assert(LocalArenaTeamStore::member(*f.h.arenaTeams.team(createdId),1)->matchmakerRating==1200&&
            LocalArenaTeamStore::member(*f.h.arenaTeams.team(createdId),2)->matchmakerRating==1801);
     for(uint64_t guid:{1ULL,2ULL,3ULL,4ULL}){const auto* player=f.h.findSaved(guid);assert(player&&player->player.arenaPoints==0);}
     assert(f.h.processArenaWeeklyReset(201));
     for(uint64_t guid:{1ULL,2ULL,3ULL,4ULL}){const auto* player=f.h.findSaved(guid);assert(player&&player->player.arenaPoints>0);}
     for(const auto& team:f.h.arenaTeams.teams()){assert(!team.weekGames&&!team.weekWins);
         for(const auto& member:team.members)assert(!member.weekGames&&!member.weekWins);}
     assert(f.h.saveRealm());LocalRealm ratedReload;ratedReload.impl_->gameplay.useContent(rewardContent());
     assert(ratedReload.setClientMaps(f.h.gameplay.clientMaps())&&ratedReload.impl_->parseSave(f.h.directory+"/realm.wprs"));
     assert(ratedReload.impl_->arenaResultJournal==f.h.arenaResultJournal&&
            ratedReload.impl_->arenaTeams.teams()==f.h.arenaTeams.teams()&&ratedReload.impl_->arenaWeekPeriod==201);
     for(uint64_t guid:{1ULL,2ULL,3ULL,4ULL}){const auto* persisted=ratedReload.impl_->findSaved(guid);const auto* original=f.h.findSaved(guid);
         assert(persisted&&original&&persisted->player.arenaPoints==original->player.arenaPoints&&persisted->player.arenaPoints>0);}
     ratedReload.impl_->state=LocalRealmState::Hosting;const auto persistedRatings=ratedReload.impl_->arenaTeams.teams();
     assert(!ratedReload.impl_->captureArenaResults()&&ratedReload.impl_->arenaTeams.teams()==persistedRatings);
     LocalRealm reload;reload.impl_->gameplay.useContent(rewardContent());
     assert(reload.setClientMaps(f.h.gameplay.clientMaps())&&reload.impl_->parseSave(savedDirectory+"/realm.wprs"));
     assert(reload.impl_->arenaTeams.teams()==f.h.arenaTeams.teams());
     std::cout<<"PASS actual host Arena team commands: create/invite/accept, recipient-bound LAN deck and save-failure rollback\n";}
    for(uint32_t seed=0;seed<8;++seed){Fixture f(true,seed);const auto* venue=f.h.battlegroundDirector.venue(f.current());
        assert(venue&&f.current().key.profile==6&&venue->map==f.h.self.mapId);
        for(const auto& member:f.current().players){const auto* player=f.h.battlegroundPlayer(member.guid);assert(player&&player->mapId==venue->map&&player->instanceId==f.world);}
        auto view=f.h.battlegroundOwnerView(f.h.self.guid);assert(validLocalBgOwnerView(view)&&view.slots.front().profile==6&&view.slots.front().map==venue->map);
        const auto sequence=f.h.battlegroundSequence;f.h.localBattleground={};
        const auto receive=[&](LocalBgOwnerView incoming,uint32_t tick){Writer w;w.u32(tick);assert(writeLocalBgOwnerView(w,incoming));Reader r(w.bytes.data(),w.bytes.size());f.h.receiveBattleground(r);};
        auto bad=view;bad.slots.front().map=489;receive(bad,1);assert(f.h.battlegroundSequence==sequence&&f.h.localBattleground.slots.empty());
        bad=view;bad.slots.front().bracket=1;receive(bad,1);assert(f.h.battlegroundSequence==sequence);
        receive(view,1);assert(f.h.localBattleground.slots.front().map==venue->map&&f.h.battlegroundSequence==1);
        const auto digest=f.h.networkContentFingerprint();++f.h.battlemasters.front().entry;assert(f.h.networkContentFingerprint()!=digest);--f.h.battlemasters.front().entry;
        auto modified=f.h.battlegroundDirector.profiles();auto pool=std::find_if(modified.begin(),modified.end(),[](const auto& p){return p.id==6;});++pool->pool.front().weight;
        LocalBattlegroundDirector changed;std::string error;assert(changed.install(modified,error));
        auto original=std::move(f.h.battlegroundDirector);f.h.battlegroundDirector=std::move(changed);
        assert(f.h.networkContentFingerprint()!=digest);f.h.battlegroundDirector=std::move(original);
        std::cout<<"PASS actual Arena pool host seed="<<seed<<": authoritative venue/transfer/owner projection/catalog receiver and pool weight/binding handshake digest\n";
    }
    {Fixture f;auto a=f.side(0),b=f.side(1);const auto protectedHealth=b[0]->health;
     LocalStatAura ward{543,30000,b[0]->mapId,b[0]->instanceId,b[0]->guid};
     ward.absorbRemaining=100;ward.reflectChanceBasisPointsSnapshot=10000;b[0]->statAuras={ward};a[0]->health=1;
     assert(f.cast(*a[0],*b[0],40000)&&a[0]->dead&&b[0]->health==protectedHealth&&f.current().phase==LocalBgPhase::Active);
     const auto events=f.h.gameplay.combatEvents();assert(std::any_of(events.begin(),events.end(),[&](const auto& e){
         return e.kind==LocalCombatEventKind::SpellDamage&&e.source==a[0]->guid&&e.target==a[0]->guid&&e.reflectionSource==b[0]->guid&&e.killed;}));
     const auto* scores=f.h.gameplay.pvpScores(f.match);assert(scores&&scores->size()==4);
     for(const auto& row:*scores)assert(!row.damageDone&&!row.killingBlows&&!row.healingDone&&row.deaths==uint32_t(row.guid==a[0]->guid));
     std::cout<<"PASS actual Arena lethal reflection: committed self death1, no self DamageDone/killing blow and no invented reflector damage credit\n";}
    {Fixture f(false,0,true,argv[1]);auto a=f.side(0),b=f.side(1);
     const auto score=[&](uint64_t guid)->LocalPvpScoreRow{const auto* rows=f.h.gameplay.pvpScores(f.match);assert(rows&&rows->size()==4);
         const auto row=std::find_if(rows->begin(),rows->end(),[&](const auto& s){return s.guid==guid;});assert(row!=rows->end());return *row;};
     assert(!f.h.gameplay.pvpScores(9999));for(const auto& row:*f.h.gameplay.pvpScores(f.match))assert(!row.damageDone&&!row.healingDone&&!row.deaths&&!row.killingBlows);
     assert(f.cast(*a[0],*b[0],40000)&&b[0]->dead&&f.current().phase==LocalBgPhase::Active);
     assert(score(a[0]->guid).damageDone==1000000&&score(a[0]->guid).killingBlows==1&&score(b[0]->guid).deaths==1);
     auto beforeRows=*f.h.gameplay.pvpScores(f.match);assert(!f.cast(*a[0],*b[0],40000));assert(*f.h.gameplay.pvpScores(f.match)==beforeRows);
     a[0]->health=a[0]->maxHealth-10;const auto beforeHealth=a[0]->health;assert(f.cast(*a[0],*a[0],40007));
     const auto gain=a[0]->health-beforeHealth;assert(gain&&gain<=30&&score(a[0]->guid).healingDone==gain);
     a[0]->health=a[0]->maxHealth;assert(f.cast(*a[0],*a[0],40007));assert(score(a[0]->guid).healingDone==gain);
     beforeRows=*f.h.gameplay.pvpScores(f.match);assert(!f.cast(*a[0],*b[1],40007));assert(*f.h.gameplay.pvpScores(f.match)==beforeRows);
     // The actual script-action save checkpoint now preserves the score side
     // of its rollback. This is NOT a general cross-player HP transaction test.
     const auto checkpoint=f.h.gameplay.scriptActionCheckpoint();a[0]->health=a[0]->maxHealth-10;
     assert(f.cast(*a[0],*a[0],40007)&&score(a[0]->guid).healingDone>gain);
     f.h.gameplay.restoreScriptActionCheckpoint(checkpoint);assert(*f.h.gameplay.pvpScores(f.match)==beforeRows);
     const auto world=f.world;std::vector<LocalPvpMember> members;for(const auto& p:f.current().players)members.push_back({p.guid,p.team});
     uint32_t replay=0;std::string error;assert(f.h.gameplay.reservePvpInstance(f.match,559,true,members,replay,error)&&replay==world);
     assert(*f.h.gameplay.pvpScores(f.match)==beforeRows); // Reservation replay never resets counters.
     assert(f.cast(*a[0],*b[1],40001));b[1]->health=1;f.advance(4,false);
     assert(b[1]->dead&&f.current().phase==LocalBgPhase::Finished);
     assert(score(a[0]->guid).damageDone==1000005&&score(a[0]->guid).killingBlows==2&&score(b[1]->guid).deaths==1);
     beforeRows=*f.h.gameplay.pvpScores(f.match);f.h.syncBattlegrounds();assert(*f.h.gameplay.pvpScores(f.match)==beforeRows);
     assert(!f.cast(*a[0],*b[1],40000));assert(*f.h.gameplay.pvpScores(f.match)==beforeRows);
     assert(f.h.runCommand(*a[0],{LocalAction::LeaveInstance},f.result));assert(*f.h.gameplay.pvpScores(f.match)==beforeRows);
     std::cout<<"PASS actual Arena committed score counters: final mitigated overkill, last lethal DoT before freeze, deaths/killing blows, no overheal/denied/replay/postfinish inflation, native checkpoint restore and departed result retention\n";}
    {Fixture f(false,0,true,std::string(argv[1])+"/result-migrations");auto a=f.side(0),b=f.side(1);
     // useContent accepts already fingerprinted content. Exercise the actual
     // spell installer, from an identical seed for every independent mutation.
     auto base=f.h.gameplay.content().spells;for(auto& d:base)d.allowableClasses=0x7ff;
     const auto fingerprint=[](const auto& spells){LocalGameplay hashing;std::string error;
         hashing.useContent(std::make_shared<LocalWorldContent>());
         assert(hashing.setStarterSpells(spells,"authored arena hash fixture",error));
         return hashing.content().fingerprint;};
     const auto originalHash=fingerprint(base);
     for(unsigned field=0;field<5;++field){auto changed=base;auto& d=changed.front();
         if(field==0)d.sourceOnlyBattlegrounds=!d.sourceOnlyBattlegrounds;
         if(field==1)d.sourceNotInArena=!d.sourceNotInArena;
         if(field==2)d.sourceIgnoreArenaRestrictions=!d.sourceIgnoreArenaRestrictions;
         if(field==3)++d.sourceRecoveryTimeMs;if(field==4)++d.sourceCategoryRecoveryTimeMs;
         assert(fingerprint(changed)!=originalHash);}
     const auto mana=a[0]->mana,revision=a[0]->castRevision;
     for(uint32_t id:{40002u,40003u,40005u,40006u}){assert(!f.cast(*a[0],*b[0],id));assert(a[0]->mana==mana&&a[0]->castRevision==revision);}
     assert(f.cast(*a[0],*b[0],40004));
     assert(f.cast(*a[0],*b[1],40000)&&b[1]->dead&&f.current().phase==LocalBgPhase::Active);
     assert(f.cast(*b[0],*a[1],40000)&&a[1]->dead&&f.current().phase==LocalBgPhase::Active);
     f.advance(13);assert(b[1]->dead&&!b[1]->ghost&&b[1]->instanceId==f.world);
     assert(!f.h.runCommand(*b[1],{LocalAction::Respawn},f.result));
     assert(f.cast(*a[0],*b[0],40001)&&f.cast(*b[0],*a[0],40001));f.advance(3);
     a[0]->health=b[0]->health=1;const auto sequence=f.h.gameplay.combatEvents().back().sequence;
     f.advance(1,false);assert(b[0]->dead&&!a[0]->dead&&a[0]->health==1);
     assert(f.current().phase==LocalBgPhase::Finished&&f.current().winner==0);
     size_t later=0;for(const auto& e:f.h.gameplay.combatEvents())if(e.sequence>sequence&&e.kind==LocalCombatEventKind::PeriodicDamage)++later;assert(later==1);
     f.h.syncBattlegrounds();assert(!b[0]->dead&&!b[0]->ghost&&b[0]->health==b[0]->maxHealth&&b[0]->instanceId==f.world);
     // Pinned Player::ResetAllPowers also heals living participants at EndBattleground.
     assert(a[0]->health==a[0]->maxHealth);
     f.advance(13);assert(!b[0]->dead&&!b[0]->ghost&&b[0]->instanceId==f.world);
     const auto view=f.h.battlegroundOwnerView(a[0]->guid);assert(validLocalBgOwnerView(view)&&view.slots.front().winner==0);
     f.h.now=double(f.current().removeAt)/1000+.001;f.h.syncBattlegrounds();
     assert(f.h.battlegroundDirector.matches().empty()&&f.h.battlegroundTransfers.empty()&&f.h.gameplay.pvpInstances().empty());
     assert(f.h.arenaResultJournal.size()==1&&f.h.arenaResultJournal.front().match==f.match&&
            f.h.arenaResultJournal.front().winner==0&&validLocalArenaResultJournal(f.h.arenaResultJournal));
     const auto journal=f.h.arenaResultJournal;assert(!f.h.captureArenaResults()&&f.h.arenaResultJournal==journal);
     auto ratedCodec=journal.front();ratedCodec.rated=true;ratedCodec.teamIds={71,92};ratedCodec.settled=true;
     assert(validLocalArenaMatchResult(ratedCodec));
     Writer ratedWire;assert(writeLocalArenaMatchResult(ratedWire,ratedCodec,SaveVersion));
     Reader ratedReader(ratedWire.bytes.data(),ratedWire.bytes.size());LocalArenaMatchResult ratedDecoded;
     assert(readLocalArenaMatchResult(ratedReader,ratedDecoded,SaveVersion)&&ratedReader.done()&&ratedDecoded==ratedCodec);
     Writer ratedSave61Wire;assert(writeLocalArenaMatchResult(ratedSave61Wire,ratedCodec,61));
     Reader ratedSave61Reader(ratedSave61Wire.bytes.data(),ratedSave61Wire.bytes.size());LocalArenaMatchResult ratedSave61;
     assert(readLocalArenaMatchResult(ratedSave61Reader,ratedSave61,61)&&ratedSave61Reader.done()&&
            !ratedSave61.settled&&ratedSave61.rated&&ratedSave61.teamIds==ratedCodec.teamIds);
     auto invalidRated=ratedCodec;invalidRated.teamIds[1]=invalidRated.teamIds[0];assert(!validLocalArenaMatchResult(invalidRated));
     Writer legacyRatedWire;assert(writeLocalArenaMatchResult(legacyRatedWire,ratedCodec,59));
     Reader legacyRatedReader(legacyRatedWire.bytes.data(),legacyRatedWire.bytes.size());LocalArenaMatchResult legacyRated;
     assert(readLocalArenaMatchResult(legacyRatedReader,legacyRated,59)&&legacyRatedReader.done()&&
            !legacyRated.rated&&!legacyRated.teamIds[0]&&!legacyRated.teamIds[1]&&legacyRated.rows==ratedCodec.rows);
     for(auto* p:{a[0],a[1],b[0],b[1]})assert(!p->mapId&&!p->instanceId&&!p->dead&&!p->ghost&&p->health);
     for(auto* p:{a[1],b[0],b[1]})assert(p->health==p->maxHealth);
      uint32_t arenaTeamId=0;assert(f.h.arenaTeams.create(a[0]->guid,2,"Northwind",0,1500,arenaTeamId));
      assert(f.h.arenaTeams.add(a[0]->guid,arenaTeamId,a[1]->guid,0,1500));
     f.h.self.arenaPoints=9876;assert(f.h.findSaved(2));f.h.findSaved(2)->player.arenaPoints=4321;
     assert(f.h.saveRealm());
     LocalRealm reload;reload.impl_->gameplay.useContent(rewardContent());
     assert(reload.setClientMaps(f.h.gameplay.clientMaps())&&reload.impl_->parseSave(f.h.directory+"/realm.wprs"));
     assert(reload.impl_->arenaResultJournal==f.h.arenaResultJournal&&reload.impl_->arenaMatchSequence==f.h.arenaMatchSequence&&
            reload.impl_->arenaMatchSequence>f.match);
     assert(reload.impl_->findSaved(f.h.self.guid)->player.arenaPoints==9876&&
            reload.impl_->findSaved(2)->player.arenaPoints==4321);
      assert(reload.impl_->arenaTeams.nextId()==f.h.arenaTeams.nextId()&&
             reload.impl_->arenaTeams.teams()==f.h.arenaTeams.teams()&&
             reload.impl_->arenaTeams.teamFor(a[0]->guid,2)->id==arenaTeamId);
     assert(reload.setBattlegroundContent(f.h.battlegroundDirector.profiles(),{{88,4}})&&
            reload.impl_->battlegroundDirector.nextMatchId()==f.match+1);
     std::vector<uint8_t> currentSave;assert(readFile(f.h.directory+"/realm.wprs",currentSave,MaxSaveSize));
     stripEnchantTimesForSave68(currentSave); // they predate Save69's enchantment times too
     // These legacy journal fixtures predate the appended Save67 stable tail.
     // Their stables are empty; remove exactly its u64 sequence/u16 count.
     for(const auto& record:f.h.saved)assert(record.petStable.empty());
     Writer emptyStableTail;emptyStableTail.u64(f.h.nextStablePetNumber);emptyStableTail.u16(0);
     assert(std::equal(emptyStableTail.bytes.begin(),emptyStableTail.bytes.end(),currentSave.end()-14));
     currentSave.erase(currentSave.end()-14,currentSave.end()-4);
      Writer encodedTeams;assert(writeLocalArenaTeamStore(encodedTeams,f.h.arenaTeams));
      const size_t teamBytes=encodedTeams.bytes.size();
      const size_t resultBytes=8+2+20+f.h.arenaResultJournal.front().rows.size()*kLocalArenaResultRowBytes+
          kLocalArenaResultTeamIdentityBytes;
      assert(currentSave.size()>teamBytes+resultBytes+4+5);
      auto save63=currentSave;replaceArenaResultForSave63(save63,f.h.arenaResultJournal.front());
      save63=finishLegacySave(std::move(save63),63);
      assert(atomicWrite(f.h.directory+"/realm-save63.wprs",save63,false));
      LocalRealm old63;old63.impl_->gameplay.useContent(rewardContent());
      assert(old63.setClientMaps(f.h.gameplay.clientMaps())&&old63.impl_->parseSave(f.h.directory+"/realm-save63.wprs"));
      assert(old63.impl_->arenaResultJournal==f.h.arenaResultJournal&&old63.impl_->arenaTeams.teams()==f.h.arenaTeams.teams());
      auto save62=save63;eraseArenaWeekPeriodForSave62(save62);save62=finishLegacySave(std::move(save62),62);
      assert(atomicWrite(f.h.directory+"/realm-save62.wprs",save62,false));
      LocalRealm old62;old62.impl_->gameplay.useContent(rewardContent());
      assert(old62.setClientMaps(f.h.gameplay.clientMaps())&&old62.impl_->parseSave(f.h.directory+"/realm-save62.wprs"));
      assert(old62.impl_->arenaResultJournal==f.h.arenaResultJournal&&old62.impl_->arenaTeams.teams()==f.h.arenaTeams.teams()&&
             old62.impl_->arenaWeekPeriod==0&&old62.impl_->saved.front().player.arenaPoints==9876);
      old62.impl_->directory=f.h.directory+"/save62-period-migration";
      std::filesystem::create_directories(old62.impl_->directory);
      auto unperiodedTeams=old62.impl_->arenaTeams.teams();
      for(auto& team:unperiodedTeams) {
          team.weekGames=10;team.weekWins=6;
          for(auto& member:team.members)member.weekGames=10,member.weekWins=6;
      }
      assert(old62.impl_->arenaTeams.restore(old62.impl_->arenaTeams.nextId(),unperiodedTeams));
      for(auto& record:old62.impl_->saved)record.player.arenaPoints=0;
      old62.impl_->state=LocalRealmState::Hosting;
      assert(old62.impl_->processArenaWeeklyReset(201)&&old62.impl_->arenaWeekPeriod==201);
      for(const auto& team:old62.impl_->arenaTeams.teams()) {
          assert(!team.weekGames&&!team.weekWins);
          for(const auto& member:team.members)assert(!member.weekGames&&!member.weekWins);
      }
      for(const auto& record:old62.impl_->saved)assert(!record.player.arenaPoints);
      LocalRealm seeded62;seeded62.impl_->gameplay.useContent(rewardContent());
      assert(seeded62.setClientMaps(f.h.gameplay.clientMaps())&&
             seeded62.impl_->parseSave(old62.impl_->directory+"/realm.wprs")&&
             seeded62.impl_->arenaWeekPeriod==201&&seeded62.impl_->arenaTeams.teams()==old62.impl_->arenaTeams.teams());
      auto save61=save62;eraseArenaSettlementForSave61(save61,f.h.arenaResultJournal.front());
      save61=finishLegacySave(std::move(save61),61);
      assert(atomicWrite(f.h.directory+"/realm-save61.wprs",save61,false));
      LocalRealm old61;old61.impl_->gameplay.useContent(rewardContent());
      assert(old61.setClientMaps(f.h.gameplay.clientMaps())&&old61.impl_->parseSave(f.h.directory+"/realm-save61.wprs"));
      assert(old61.impl_->arenaResultJournal==f.h.arenaResultJournal&&old61.impl_->saved.front().player.arenaPoints==9876&&
             old61.impl_->saved[1].player.arenaPoints==4321);
      auto save60=save61;
      eraseArenaPointsForLegacySave(save60);save60=finishLegacySave(std::move(save60),60);
      assert(atomicWrite(f.h.directory+"/realm-save60.wprs",save60,false));
      LocalRealm old60;old60.impl_->gameplay.useContent(rewardContent());
      assert(old60.setClientMaps(f.h.gameplay.clientMaps())&&old60.impl_->parseSave(f.h.directory+"/realm-save60.wprs"));
      assert(old60.impl_->arenaResultJournal==f.h.arenaResultJournal&&old60.impl_->arenaTeams.teams()==f.h.arenaTeams.teams());
      for(const auto& row:old60.impl_->saved)assert(!row.player.arenaPoints);
      auto save59=save60;save59.erase(save59.end()-ptrdiff_t(teamBytes+4+kLocalArenaResultTeamIdentityBytes),
          save59.end()-ptrdiff_t(teamBytes+4));save59=finishLegacySave(std::move(save59),59);
      assert(atomicWrite(f.h.directory+"/realm-save59.wprs",save59,false));
      LocalRealm old59;old59.impl_->gameplay.useContent(rewardContent());
      assert(old59.setClientMaps(f.h.gameplay.clientMaps())&&old59.impl_->parseSave(f.h.directory+"/realm-save59.wprs"));
      assert(old59.impl_->arenaResultJournal==f.h.arenaResultJournal&&old59.impl_->arenaTeams.teams()==f.h.arenaTeams.teams());
      auto save58=save60;save58.erase(save58.end()-ptrdiff_t(teamBytes+4),save58.end()-4);
      save58.erase(save58.end()-ptrdiff_t(kLocalArenaResultTeamIdentityBytes+4),save58.end()-4);
      save58=finishLegacySave(std::move(save58),58);
      assert(atomicWrite(f.h.directory+"/realm-save58.wprs",save58,false));
      LocalRealm old58;old58.impl_->gameplay.useContent(rewardContent());
      assert(old58.setClientMaps(f.h.gameplay.clientMaps())&&old58.impl_->parseSave(f.h.directory+"/realm-save58.wprs"));
      assert(old58.impl_->arenaResultJournal==f.h.arenaResultJournal&&old58.impl_->arenaMatchSequence==f.h.arenaMatchSequence&&
             old58.impl_->arenaTeams.teams().empty()&&old58.impl_->arenaTeams.nextId()==1);
      auto save57=save60;save57.erase(save57.end()-ptrdiff_t(teamBytes+resultBytes+4),save57.end()-4);
      save57=finishLegacySave(std::move(save57),57);
      assert(atomicWrite(f.h.directory+"/realm-save57.wprs",save57,false));
      LocalRealm old57;old57.impl_->gameplay.useContent(rewardContent());
      assert(old57.setClientMaps(f.h.gameplay.clientMaps())&&old57.impl_->parseSave(f.h.directory+"/realm-save57.wprs"));
      assert(old57.impl_->arenaResultJournal.empty()&&old57.impl_->arenaMatchSequence==1&&
             old57.impl_->arenaTeams.teams().empty()&&old57.impl_->arenaTeams.nextId()==1);
      auto malformedTeams=save62;
      const size_t teamStart=malformedTeams.size()-4-teamBytes;
      const size_t recordStart=teamStart+6;
      const auto nameLength=malformedTeams[recordStart+5];
      const size_t memberCountOffset=recordStart+4+1+1+nameLength+8+20;
      assert(malformedTeams[memberCountOffset]==2);
      const size_t firstMember=memberCountOffset+1,secondMember=firstMember+kLocalArenaTeamMemberWireBytes;
      std::copy_n(malformedTeams.begin()+firstMember,8,malformedTeams.begin()+secondMember);
      malformedTeams.resize(malformedTeams.size()-4);Writer malformedTeamSave;malformedTeamSave.bytes=std::move(malformedTeams);
      malformedTeamSave.u32(checksum(malformedTeamSave.bytes.data(),malformedTeamSave.bytes.size()));
      assert(atomicWrite(f.h.directory+"/realm-save62-duplicate-team-member.wprs",malformedTeamSave.bytes,false));
      LocalRealm rejectedTeam;rejectedTeam.impl_->gameplay.useContent(rewardContent());
      assert(rejectedTeam.setClientMaps(f.h.gameplay.clientMaps())&&
             !rejectedTeam.impl_->parseSave(f.h.directory+"/realm-save62-duplicate-team-member.wprs"));
      assert(rejectedTeam.impl_->arenaTeams.teams().empty()&&rejectedTeam.impl_->saved.empty());
     std::vector<uint8_t> malformed;assert(readFile(f.h.directory+"/realm.wprs",malformed,MaxSaveSize));
       const std::string& lastName=f.h.arenaResultJournal.front().rows.back().identity.name;
     const auto nameAt=std::find_end(malformed.begin(),malformed.end()-4,lastName.begin(),lastName.end());
     assert(nameAt!=malformed.end()-4);
     const size_t resultStart=size_t(std::distance(malformed.begin(),nameAt))-8-20-
         (f.h.arenaResultJournal.front().rows.size()-1)*kLocalArenaResultRowBytes;
     Reader originalInspect(malformed.data()+resultStart,malformed.size()-resultStart-4);LocalArenaMatchResult originalResult;
     const bool originalDecoded=readLocalArenaMatchResult(originalInspect,originalResult);
     uint64_t firstGuid=0;for(unsigned i=0;i<8;++i)firstGuid=(firstGuid<<8)|malformed[resultStart+20+i];
     for(unsigned i=0;i<8;++i)malformed[resultStart+20+kLocalArenaResultRowBytes+i]=uint8_t(firstGuid>>(8*(7-i)));
     Reader inspect(malformed.data()+resultStart,malformed.size()-resultStart-4);LocalArenaMatchResult inspected;
     const bool resultDecoded=readLocalArenaMatchResult(inspect,inspected);
     malformed.resize(malformed.size()-4);Writer corrupt;corrupt.bytes=std::move(malformed);
     corrupt.u32(checksum(corrupt.bytes.data(),corrupt.bytes.size()));
      assert(atomicWrite(f.h.directory+"/realm-save59-malformed.wprs",corrupt.bytes,false));
     LocalRealm rejected;rejected.impl_->gameplay.useContent(rewardContent());
     const bool rejectMaps=rejected.setClientMaps(f.h.gameplay.clientMaps());
      const bool malformedAccepted=rejectMaps&&rejected.impl_->parseSave(f.h.directory+"/realm-save59-malformed.wprs");
     if(!rejectMaps||malformedAccepted||!rejected.impl_->arenaResultJournal.empty()||!rejected.impl_->saved.empty())
          std::cerr<<"Save63 corruption diagnostics mapSetup="<<rejectMaps<<" accepted="<<malformedAccepted
                  <<" error="<<rejected.impl_->error<<" rows="<<rejected.impl_->arenaResultJournal.size()
                  <<" players="<<rejected.impl_->saved.size()<<" resultStart="<<resultStart<<" bytes="<<corrupt.bytes.size()
                  <<" decoded="<<resultDecoded<<" guids="<<(inspected.rows.empty()?0:inspected.rows.front().identity.guid)
                  <<','<<(inspected.rows.size()<2?0:inspected.rows[1].identity.guid)<<" firstRaw="<<firstGuid
                  <<" originalDecode="<<originalDecoded<<" originalRows="<<originalResult.rows.size()<<'\n';
     assert(rejectMaps&&!malformedAccepted&&rejected.impl_->arenaResultJournal.empty()&&rejected.impl_->saved.empty());
     // Separately drive the production reconciliation entry point with a durable,
     // pending rated receipt to retain corruption and retry-boundary coverage.
     auto pending=f.h.arenaResultJournal.front();pending.match=f.match+1;pending.rated=true;
     pending.teamIds={arenaTeamId,0};pending.settled=false;
     uint32_t opposingTeamId=0;
     assert(f.h.arenaTeams.create(b[0]->guid,2,"Southwind",0,1500,opposingTeamId));
     assert(f.h.arenaTeams.add(b[0]->guid,opposingTeamId,b[1]->guid,0,1500));
     pending.teamIds[1]=opposingTeamId;assert(validLocalArenaMatchResult(pending));
     f.h.arenaResultJournal.push_back(pending);f.h.arenaMatchSequence=f.match+2;
     // The director lease is gone: only the durable pending receipt may lock
     // these teams. Exercise actual host commands, not a guard facade.
     assert(f.h.battlegroundDirector.matches().empty()&&f.h.battlegroundDirector.queues().empty());
     const auto pendingTeams=f.h.arenaTeams.teams();const auto pendingJournal=f.h.arenaResultJournal;
     for(const auto& pair:{std::pair{a[0],arenaTeamId},std::pair{b[0],opposingTeamId}}){
         LocalRealmCommand disband{LocalAction::ArenaTeamDisband};disband.id=pair.second;
         assert(!f.h.runCommand(*pair.first,disband,f.result));
         assert(f.result=="Arena team roster is locked while a rated queue, match or unsettled result is active");
     }
     assert(f.h.arenaTeams.teams()==pendingTeams&&f.h.arenaResultJournal==pendingJournal);
     for(const auto& actor:f.h.battlegroundActors())assert(!actor.arenaAuthority[0].team);
     const auto gamesBefore=f.h.arenaTeams.team(arenaTeamId)->seasonGames;
     assert(f.h.captureArenaResults());
     assert(f.h.arenaResultJournal.back().match==pending.match&&f.h.arenaResultJournal.back().settled&&
            f.h.arenaTeams.team(arenaTeamId)->seasonGames==gamesBefore+1&&
            f.h.arenaTeams.team(opposingTeamId)->seasonGames==1);
     const auto onceTeams=f.h.arenaTeams.teams();const auto onceJournal=f.h.arenaResultJournal;
     assert(f.h.saveRealm());
     LocalRealm settledReload;settledReload.impl_->gameplay.useContent(rewardContent());
     assert(settledReload.setClientMaps(f.h.gameplay.clientMaps())&&
            settledReload.impl_->parseSave(f.h.directory+"/realm.wprs"));
     assert(settledReload.impl_->arenaResultJournal==onceJournal&&
            settledReload.impl_->arenaTeams.teams()==onceTeams&&
            settledReload.impl_->arenaResultJournal.back().settled);
     settledReload.impl_->state=LocalRealmState::Hosting;
     const auto persistedGames=settledReload.impl_->arenaTeams.team(arenaTeamId)->seasonGames;
     assert(!settledReload.impl_->captureArenaResults()&&
            settledReload.impl_->arenaTeams.team(arenaTeamId)->seasonGames==persistedGames&&
            settledReload.impl_->arenaResultJournal==onceJournal);
      std::cout<<"PASS actual Save63 Arena result settlement receipt: production capture settles pending rated receipt once, atomic team/receipt save and reload, Save62/61/60/59/58/57 migrations, currency reload and malformed team/roster rejection\n";
     auto weeklyRows=f.h.arenaTeams.teams();
     for(auto& team:weeklyRows) {
         team.weekGames=10;team.weekWins=6;
         for(auto& member:team.members)member.weekGames=10,member.weekWins=6;
     }
     assert(f.h.arenaTeams.restore(f.h.arenaTeams.nextId(),weeklyRows));
     f.h.self.arenaPoints=0;for(auto& record:f.h.saved)record.player.arenaPoints=0;
     std::map<uint64_t,uint64_t> expectedWeeklyPoints;
     for(const auto& team:f.h.arenaTeams.teams())for(const auto& member:team.members) {
         uint32_t points=0;assert(localArenaPointsForRating(team.type,team.rating,member.personalRating,{},points));
         expectedWeeklyPoints[member.guid]=std::max<uint64_t>(expectedWeeklyPoints[member.guid],points);
     }
     f.h.arenaWeekPeriod=200;
     const auto failedSaveDirectory=f.h.directory;const auto beforeFailedResetTeams=f.h.arenaTeams.teams();
     const auto beforeFailedResetSaved=f.h.saved;const auto beforeFailedResetSelf=f.h.self;
     const auto sameSavedArenaState=[&](){
         if(f.h.saved.size()!=beforeFailedResetSaved.size())return false;
         for(size_t i=0;i<f.h.saved.size();++i)if(f.h.saved[i].identity.a!=beforeFailedResetSaved[i].identity.a||
             f.h.saved[i].identity.b!=beforeFailedResetSaved[i].identity.b||
             f.h.saved[i].player.guid!=beforeFailedResetSaved[i].player.guid||
             f.h.saved[i].player.arenaPoints!=beforeFailedResetSaved[i].player.arenaPoints)return false;
         return true;
     };
     f.h.directory+="/missing-parent/realm-save";
     assert(!f.h.processArenaWeeklyReset(201)&&f.h.arenaWeekPeriod==200&&
            f.h.arenaTeams.teams()==beforeFailedResetTeams&&sameSavedArenaState()&&
            f.h.self.arenaPoints==beforeFailedResetSelf.arenaPoints);
     f.h.directory=failedSaveDirectory;f.h.now=f.h.arenaWeekRetryAfter;
     assert(f.h.processArenaWeeklyReset(201)&&f.h.arenaWeekPeriod==201);
     for(const auto& [guid,points]:expectedWeeklyPoints)assert(f.h.findSaved(guid)&&
         f.h.findSaved(guid)->player.arenaPoints==std::min<uint64_t>(10000,points));
     for(const auto& team:f.h.arenaTeams.teams()) {
         assert(!team.weekGames&&!team.weekWins);
         for(const auto& member:team.members)assert(!member.weekGames&&!member.weekWins);
     }
     LocalRealm weeklyReload;weeklyReload.impl_->gameplay.useContent(rewardContent());
     assert(weeklyReload.setClientMaps(f.h.gameplay.clientMaps())&&weeklyReload.impl_->parseSave(f.h.directory+"/realm.wprs"));
     assert(weeklyReload.impl_->arenaWeekPeriod==201&&weeklyReload.impl_->arenaTeams.teams()==f.h.arenaTeams.teams());
     for(const auto& [guid,points]:expectedWeeklyPoints)assert(weeklyReload.impl_->findSaved(guid)&&
         weeklyReload.impl_->findSaved(guid)->player.arenaPoints==std::min<uint64_t>(10000,points));
     weeklyReload.impl_->state=LocalRealmState::Hosting;
     assert(!weeklyReload.impl_->processArenaWeeklyReset(201)&&weeklyReload.impl_->arenaWeekPeriod==201);
     std::cout<<"PASS Save63 weekly Arena settlement: eligibility/rating awards, 10,000 cap-safe currency, weekly counter reset, durable period receipt and duplicate-week no-op\n";
     std::cout<<"PASS actual host Arena: spell gates before mutation, first committed lethal DoT wins/freezes same frame, no arena spirit exit, owner result and120s safe return\n";}
    {Fixture f;auto a=f.side(0);for(auto& peer:f.h.peers)peer.loading=true;f.h.syncBattlegrounds();assert(f.current().phase==LocalBgPhase::Active);
     std::string why;assert(!f.h.gameplay.departPvpInstance(f.match,*a[0],why));
     assert(!f.h.runCommand(*a[0],{LocalAction::LeaveInstance,123},f.result));
     assert(f.h.runCommand(*a[0],{LocalAction::LeaveInstance},f.result));assert(!a[0]->instanceId&&!f.h.battlegroundDirector.match(a[0]->guid));
     assert(f.current().phase==LocalBgPhase::Active&&f.current().players.size()==4);
     assert(f.h.runCommand(*a[1],{LocalAction::LeaveInstance},f.result));assert(f.current().phase==LocalBgPhase::Finished&&f.current().winner==1);
     uint32_t fresh=0;assert(f.h.gameplay.reservePvpInstance(999,559,true,{{a[0]->guid,0},{a[1]->guid,1}},fresh,why)&&fresh!=f.world);
     std::cout<<"PASS actual host Arena: loading not logout, malformed leave denied, safe return before lease release, historical roster and fresh reservation\n";}
    {Fixture f;uint8_t removed=0;
     // Same-faction matching does not promise that the host lands on side0.
     const auto first=f.side(removed);
     if(std::any_of(first.begin(),first.end(),[&](const auto* p){return p->guid==f.h.self.guid;}))removed=1;
     auto b=f.side(removed);for(const auto* p:b){assert(p->guid!=f.h.self.guid);
         std::erase_if(f.h.peers,[&](const auto& peer){return peer.guid==p->guid;});}
     f.h.syncBattlegrounds();assert(f.current().phase==LocalBgPhase::Finished&&f.current().winner==1-removed);
     std::cout<<"PASS actual host Arena confirmed peer removal drives winner without offline saved actors\n";}
    {Fixture f;const auto first=f.side(0);const uint8_t ownerSide=std::any_of(first.begin(),first.end(),[&](const auto* p){return p->guid==f.h.self.guid;})?0:1;
     const auto departing=f.side(ownerSide);
     for(auto* p:departing)assert(f.h.runCommand(*p,{LocalAction::LeaveInstance},f.result));
     assert(!f.h.self.instanceId&&f.current().phase==LocalBgPhase::Finished&&f.current().winner==1-ownerSide);
     std::cout<<"PASS actual Arena owner-side departure safely returns host and finishes for remaining team\n";}
    return 0;
}
