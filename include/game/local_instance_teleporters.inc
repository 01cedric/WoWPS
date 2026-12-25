// instance teleporters (members of LocalGameplay::Impl, included after local_instance_ports.inc).
//
// AzerothCore 4e80596:
// - Northrend/IcecrownCitadel/icecrown_citadel_teleport.cpp: icecrown_citadel_teleport (the Scourge Transporters 202223,
//   202235, 202242-202246: OnGossipHello adds the menu's rows by option index after the boss checks, OnGossipSelect casts
//   the option's teleport spell unless the character is in combat) and at_frozen_throne_teleport (5718).
// - Northrend/IcecrownCitadel/icecrown_citadel.cpp: at_icc_saurfang_portal (5698) and at_icc_shutdown_traps (5649), the
//   two writers of DATA_COLDFLAME_JETS that the Upper Spire option reads.
// - The Ulduar Teleporter 194569: its SmartGameObjectAI (GOSSIP_SELECT 10389 / n casts 64014, 64032, 64028, 64031, 64030,
//   64029, 64024, 64025, 65042 at the invoker), menu 10389's CONDITION_INSTANCE_INFO rows and spell_ulduar_teleporter's
//   OnCheckCast (the target is a player not in combat).
// - Northrend/Naxxramas/instance_naxxramas.cpp: ActivateWingPortal - a wing's Naxxramas Portal (181575-181578) turns usable
//   (GO_STATE_ACTIVE, NOT_SELECTABLE removed) when the wing's last boss is DONE; using it casts its goober spell 28444.
// Every teleport spell is a TELEPORT_UNITS on the caster to its spell_target_position row (same map), here a near teleport.
//
// DEVIATIONS:
// - Conditions on encounters that cannot run locally count as met, as the boss ports already treat them (4.1579, 4.1589):
//   the Icecrown Gunship Battle (Deathbringer's Rise: Lady Deathwhisper DONE instead), Valithria Dreamwalker and the
//   Sindragosa gauntlet (Sindragosa's Lair: the Sister Svalna encounter DONE instead, the Frostwing Halls' first boss here).
// - at_icc_saurfang_portal's Frost Freeze Trap actions (the coldflame jet traps' timers) are not run: the traps have no port.
// - The Ulduar Teleporter's Spark of Imagination option (DATA_CALL_TRAM: the Mimiron tram used) never shows: the tram (a
//   static transport) is not ported.
// - The teleport is the near teleport itself, not the cast (no cast bar, no spell visual).
struct LocalInstanceTeleportSpot { uint32_t spell; uint32_t map; float x, y, z, o; };
// spell_target_position (AzerothCore 4e80596 db_world) rows of the ported teleport spells; sorted by spell.
static constexpr LocalInstanceTeleportSpot kLocalInstanceTeleportSpots[] = {
    {28444u, 533u, 3005.51f, -3434.64f, 304.195f, 6.2831f},   // Naxxramas Portal: the entrance
    {64014u, 603u, -706.122f, -92.602f, 430.27f, 0.110212f},  // Expedition Base Camp Teleport
    {64024u, 603u, 2086.28f, -23.963f, 421.71f, 3.11016f},    // Conservatory of Life Teleport
    {64025u, 603u, 2518.22f, 2569.11f, 412.69f, 3.10668f},    // Halls of Invention Teleport
    {64028u, 603u, 553.233f, -12.324f, 410.07f, 3.1765f},     // Colossal Forge Teleport
    {64029u, 603u, 1859.72f, -24.884f, 449.21f, 3.11016f},    // Shattered Walkway Teleport
    {64030u, 603u, 1498.09f, -24.246f, 421.36f, 6.27619f},    // Antechamber of Ulduar Teleport
    {64031u, 603u, 926.292f, -11.463f, 418.99f, 3.13459f},    // Scrapyard Teleport
    {64032u, 603u, 131.248f, -35.38f, 410.2f, 3.1765f},       // Formation Grounds Teleport
    {65042u, 603u, 1854.8f, -11.46f, 334.57f, 4.79266f},      // Prison of Yogg-Saron Teleport
    {70781u, 631u, -17.0711f, 2211.47f, 30.0546f, 3.66333f},  // Light's Hammer Teleport
    {70856u, 631u, -503.593f, 2211.47f, 62.7621f, 3.66333f},  // Oratory of the Damned Teleport
    {70857u, 631u, -615.146f, 2211.47f, 199.909f, 0.523333f}, // Rampart of Skulls Teleport
    {70858u, 631u, -549.073f, 2211.29f, 539.223f, 0.523333f}, // Deathbringer's Rise Teleport
    {70859u, 631u, 4199.48f, 2769.32f, 351.372f, 0.523333f},  // Upper Spire Teleport
    {70860u, 631u, 529.302f, -2124.49f, 840.857f, 3.1765f},   // Frozen Throne Teleport
    {70861u, 631u, 4356.58f, 2565.75f, 220.402f, 5.23333f},   // Sindragosa's Lair Teleport
};
// the data-driven instance teleporters (generate_instance_teleports.py): an object whose spellcaster / goober spell,
// or a gossip option whose SMART_EVENT_GOSSIP_SELECT INVOKER_CAST, is one TELEPORT_UNITS to a spell_target_position on the
// same instance map - the Nexus Portal (The Oculus), the Orbs of Naxxramas (Sapphiron), Berthold's Guardian's Library
// (Karazhan) and the Spirits of Udalo / Olum (Black Temple). The option's own conditions (CONDITION_INSTANCE_INFO boss
// states, local_npc_gossip.inc case 13) decide when it shows.
struct LocalGoTeleport { uint32_t entry, spell, map; float x, y, z, o; };
static constexpr LocalGoTeleport kLocalGoTeleports[] = {
#define LOCAL_INSTANCE_GO_TELEPORTS
#include "game/local_instance_teleports_generated.inc"
#undef LOCAL_INSTANCE_GO_TELEPORTS
};
struct LocalGossipTeleport { uint32_t source, entry, menu, option, spell, map; float x, y, z, o; };
static constexpr LocalGossipTeleport kLocalGossipTeleports[] = {
#define LOCAL_INSTANCE_GOSSIP_TELEPORTS
#include "game/local_instance_teleports_generated.inc"
#undef LOCAL_INSTANCE_GOSSIP_TELEPORTS
};
// P16 the cross-map rows (LOCAL_INSTANCE_GO_ENTRIES / LOCAL_INSTANCE_GOSSIP_ENTRIES): the spell's TELEPORT_UNITS leads into a
// dungeon or raid every spawn of its object or creature stands outside of - the Portal to Inner Maraudon (Desolace), the Orb
// of Command and Lothos Riftwaker (Blackrock Mountain). Player::TeleportTo to that map is an instance entry, which
// LocalGameplay::enterInstanceAt runs as EnterPortal does (MapMgr::PlayerCannotEnter, the binding, Player::Satisfy).
static constexpr LocalGoTeleport kLocalGoInstanceEntries[] = {
#define LOCAL_INSTANCE_GO_ENTRIES
#include "game/local_instance_teleports_generated.inc"
#undef LOCAL_INSTANCE_GO_ENTRIES
};
static constexpr LocalGossipTeleport kLocalGossipInstanceEntries[] = {
#define LOCAL_INSTANCE_GOSSIP_ENTRIES
#include "game/local_instance_teleports_generated.inc"
#undef LOCAL_INSTANCE_GOSSIP_ENTRIES
};
static const LocalGoTeleport* goInstanceEntry(uint32_t entry) {
    for(const auto& t:kLocalGoInstanceEntries)if(t.entry==entry)return &t;
    return nullptr;
}
static const LocalGossipTeleport* gossipInstanceEntry(uint32_t source,uint32_t entry,uint32_t menu,uint32_t option) {
    for(const auto& t:kLocalGossipInstanceEntries)if(t.source==source&&t.entry==entry&&t.menu==menu&&t.option==option)return &t;
    return nullptr;
}
struct InstanceTeleporters {
    // Icecrown Citadel (icecrown_citadel.h)
    enum : uint32_t { kIccMap=631, kIccMarrowgar=0, kIccDeathwhisper=1, kIccSaurfang=3, kIccPutricide=6, kIccLanathel=8,
                      kIccSvalna=9, kIccSindragosa=11, kIccLichKing=12,
                      kTransporterFirst=202242, kTransporterOratory=202243, kTransporterRampart=202245, kTransporterSaurfang=202244,
                      kTransporterUpperSpire=202235, kTransporterSindragosa=202246, kTransporterLichKing=202223 };
    // Ulduar (ulduar.h)
    enum : uint32_t { kUlduarMap=603, kUlduarTeleporter=194569, kUlduarMenu=10389, kLeviathan=0, kXt002=3, kKologarn=5,
                      kAuriaya=6, kVezax=11 };
    // Naxxramas (naxxramas.h)
    enum : uint32_t { kNaxxMap=533, kNaxxPortalSpell=28444 };
};
std::map<uint32_t,uint8_t> iccColdflameJets; // instance -> DATA_COLDFLAME_JETS (NOT_STARTED / IN_PROGRESS / DONE)
static const LocalInstanceTeleportSpot* instanceTeleportSpot(uint32_t spell) {
    for(const auto& s:kLocalInstanceTeleportSpots)if(s.spell==spell)return &s;
    return nullptr;
}
static bool instanceTeleporterEntry(uint32_t entry) {
    using T=InstanceTeleporters;
    return entry==T::kUlduarTeleporter||entry==T::kTransporterLichKing||entry==T::kTransporterUpperSpire||(entry>=202242u&&entry<=202246u);
}
/// The spell an ICC Scourge Transporter option casts (ICCTeleportOption -> the GossipMenuItem action).
static uint32_t iccTeleportSpell(uint32_t option) {
    switch(option){case 0:return 70781u;case 1:return 70856u;case 3:return 70857u;case 4:return 70858u;case 5:return 70859u;case 6:return 70861u;default:return 0;}
}
/// The Ulduar Teleporter's GOSSIP_SELECT rows: option n of menu 10389 -> its cast.
static uint32_t ulduarTeleportSpell(uint32_t option) {
    static constexpr uint32_t spells[9]={64014u,64032u,64028u,64031u,64030u,64029u,64024u,64025u,65042u};
    return option<9?spells[option]:0;
}
/// icecrown_citadel_teleport::OnGossipHello's checks for one option of transporter `entry`.
bool iccTeleportOptionShown(uint32_t instanceId,uint32_t entry,uint32_t option) const {
    using T=InstanceTeleporters;
    const auto done=[&](uint32_t boss){return bossState(instanceId,boss)==kLocalBossDone;};
    switch(option) {
        case 0:return entry!=T::kTransporterFirst;                                         // Light's Hammer
        case 1:return done(T::kIccMarrowgar)&&entry!=T::kTransporterOratory;              // Oratory of the Damned
        case 3:return done(T::kIccDeathwhisper)&&entry!=T::kTransporterRampart;           // Rampart of Skulls
        case 4:return done(T::kIccDeathwhisper)&&entry!=T::kTransporterSaurfang;          // Deathbringer's Rise (the gunship: deviation)
        case 5: {                                                                          // Upper Spire: DATA_COLDFLAME_JETS == DONE
            const auto it=iccColdflameJets.find(instanceId);
            return it!=iccColdflameJets.end()&&it->second==kLocalBossDone&&entry!=T::kTransporterUpperSpire;
        }
        case 6:return done(T::kIccSvalna)&&entry!=T::kTransporterSindragosa;               // Sindragosa's Lair (Valithria, gauntlet: deviation)
        default:return false;
    }
}
/// Menu 10389's CONDITION_INSTANCE_INFO rows (ConditionTarget 1, the object; ConditionValue3 2 = boss state, 0 = data).
bool ulduarTeleportOptionShown(uint32_t instanceId,uint32_t option) const {
    using T=InstanceTeleporters;
    const auto state=[&](uint32_t boss){return bossState(instanceId,boss);};
    switch(option) {
        case 0:case 1:return state(T::kLeviathan)!=kLocalBossNotStarted;  // boss 0 == NOT_STARTED, negated
        case 2:return state(T::kLeviathan)==kLocalBossDone;
        case 3:case 4:return state(T::kXt002)==kLocalBossDone;
        case 5:return state(T::kKologarn)==kLocalBossDone;
        case 6:return state(T::kAuriaya)==kLocalBossDone;
        case 7:return false;                                               // DATA_CALL_TRAM != 0: the tram is not ported
        case 8:return state(T::kVezax)==kLocalBossDone;
        default:return false;
    }
}
/// After the object's menu is prepared (goGossipHello): only the options the script adds stay.
void instanceTeleporterHello(const LocalGameObject& o,LocalRealmPlayer& p) {
    using T=InstanceTeleporters;
    if(!o.instanceObject||!instanceTeleporterEntry(o.entry))return;
    const bool ulduar=o.entry==T::kUlduarTeleporter;
    std::erase_if(p.gossip.options,[&](const LocalGossipShownOption& opt){
        return ulduar?!ulduarTeleportOptionShown(p.instanceId,opt.id):!iccTeleportOptionShown(p.instanceId,o.entry,opt.id);});
    gossipTouch(p);
    LOG_INFO("[LOCAL_INSTANCE_PORT] teleporter hello player=",p.guid," entry=",o.entry," options=",p.gossip.options.size());
}
/// Near teleport of the character to the spell's spell_target_position row (TELEPORT_UNITS on the caster, same map).
bool instanceTeleportPlayer(LocalRealmPlayer& p,uint32_t spell) {
    const auto* s=instanceTeleportSpot(spell);
    if(!s||p.dead||p.mapId!=s->map||p.flight.active)return false;
    p.x=s->x;p.y=s->y;p.z=s->z;p.orientation=s->o;
    p.transportEntry=0;p.portalCooldown=2;++p.positionRevision;finishLocalTeleport(p,*content);
    LOG_INFO("[LOCAL_INSTANCE_PORT] teleport player=",p.guid," spell=",spell," map=",p.mapId," x=",p.x," y=",p.y," z=",p.z);
    return true;
}
/// 4.1705 the near teleport of a data-driven row (TELEPORT_UNITS on the caster, same map).
bool instanceTeleportTo(LocalRealmPlayer& p,uint32_t spell,uint32_t map,float x,float y,float z,float o) {
    if(p.dead||p.mapId!=map||!p.instanceId||p.flight.active||p.vehicleGuid)return false;
    p.x=x;p.y=y;p.z=z;p.orientation=o;
    p.transportEntry=0;p.portalCooldown=2;++p.positionRevision;finishLocalTeleport(p,*content);
    LOG_INFO("[LOCAL_INSTANCE_PORT] teleport player=",p.guid," spell=",spell," map=",p.mapId," x=",p.x," y=",p.y," z=",p.z);
    return true;
}
/// 4.1705 GameObject::Use of a data-driven teleporter (spellcaster data0 / goober data10): its spell at the user. Returns
/// whether the object is one; `ok` whether the teleport happened.
bool goTeleporterUsed(LocalRealmPlayer& p,const LocalGameObject& o,bool& ok) {
    for(const auto& t:kLocalGoTeleports)if(t.entry==o.entry){ok=instanceTeleportTo(p,t.spell,t.map,t.x,t.y,t.z,t.o);return true;}
    return false;
}
/// 4.1705 SMART_EVENT_GOSSIP_SELECT -> SMART_ACTION_INVOKER_CAST of a teleport (the chosen option of the shown menu).
bool gossipTeleportSelected(LocalRealmPlayer& p,uint32_t source,uint32_t entry,uint32_t menu,uint32_t option) {
    for(const auto& t:kLocalGossipTeleports)if(t.source==source&&t.entry==entry&&t.menu==menu&&t.option==option) {
        gossipClose(p);
        return instanceTeleportTo(p,t.spell,t.map,t.x,t.y,t.z,t.o);
    }
    return false;
}
/// icecrown_citadel_teleport::OnGossipSelect and the Ulduar Teleporter's GOSSIP_SELECT casts (with spell_ulduar_teleporter's
/// combat check): the shown option's teleport, refused in combat (SPELL_FAILED_AFFECTING_COMBAT).
bool instanceTeleporterSelect(const LocalGameObject& o,LocalRealmPlayer& p,uint32_t optionId,std::string& why) {
    using T=InstanceTeleporters;
    const uint32_t spell=o.entry==T::kUlduarTeleporter?ulduarTeleportSpell(optionId):iccTeleportSpell(optionId);
    gossipClose(p);
    if(!spell){why="That option is not offered";return false;}
    if(combatActive(p)){why="You can't do that while in combat";return false;}
    if(!instanceTeleportPlayer(p,spell)){why="Nothing happens";return false;}
    return true;
}
/// GameObject::Use of a Naxxramas Portal: usable once its wing's last boss is DONE (ActivateWingPortal), then its goober spell
/// 28444 (Teleport to the entrance) at the user.
bool naxxWingPortalUsed(LocalRealmPlayer& p,const LocalGameObject& o,std::string& why) {
    using T=InstanceTeleporters;
    // the wing portals' bosses: 181575 Maexxna (8), 181576 Thaddius (9), 181577 Loatheb (5), 181578 the Four Horsemen (12)
    const uint32_t boss=o.entry==181575u?8u:o.entry==181576u?9u:o.entry==181577u?5u:o.entry==181578u?12u:~0u;
    if(boss==~0u||p.mapId!=T::kNaxxMap){why="Object is not ready yet";return false;}
    if(bossState(p.instanceId,boss)!=kLocalBossDone){why="Object is not ready yet";return false;} // NOT_SELECTABLE until then
    if(!instanceTeleportPlayer(p,T::kNaxxPortalSpell)){why="Nothing happens";return false;}
    return true;
}
/// The ICC area triggers: at_frozen_throne_teleport (5718), at_icc_saurfang_portal (5698), at_icc_shutdown_traps (5649).
void iccTeleportAreaTrigger(LocalRealmPlayer& p,uint32_t id) {
    using T=InstanceTeleporters;
    if(p.mapId!=T::kIccMap||!p.instanceId||p.dead)return;
    const auto done=[&](uint32_t boss){return bossState(p.instanceId,boss)==kLocalBossDone;};
    if(id==5718u) {
        if(combatActive(p))return; // SPELL_FAILED_AFFECTING_COMBAT
        if(done(T::kIccPutricide)&&done(T::kIccLanathel)&&done(T::kIccSindragosa)&&bossState(p.instanceId,T::kIccLichKing)!=kLocalBossInProgress)
            instanceTeleportPlayer(p,70860u);
        return;
    }
    if(id==5698u) {
        if(!done(T::kIccSaurfang))return;
        auto& jets=iccColdflameJets[p.instanceId];
        if(jets==kLocalBossNotStarted)jets=kLocalBossInProgress; // the Frost Freeze Traps' DoAction: deviation (not ported)
        p.x=4126.35f;p.y=2769.23f;p.z=350.963f;p.orientation=0.f; // player->TeleportTo(631, destPos)
        p.transportEntry=0;p.portalCooldown=2;++p.positionRevision;finishLocalTeleport(p,*content);
        LOG_INFO("[LOCAL_INSTANCE_PORT] icc saurfang portal player=",p.guid," instance=",p.instanceId);
        return;
    }
    if(id==5649u)iccColdflameJets[p.instanceId]=kLocalBossDone;
}
