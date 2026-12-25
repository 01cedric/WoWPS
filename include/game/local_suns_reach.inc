// WorldState's Sun's Reach Reclamation (World/WorldState.cpp, scripts/World/suns_reach_reclamation.cpp): the
// Isle of Quel'Danas phases. npc_suns_reach_reclamation's OnQuestReward hands every quest reward to
// AddSunsReachProgress; the counted quests add to their counter, and a counter (or the sum of a phase's two counters)
// at Sunsreach.CounterMax (10000, twice that for a pair) moves the phase or opens a subphase. Each phase and subphase
// is a set of internal game events (GAME_EVENT_QUEL_DANAS_*, 101-115) started and stopped through
// GameEventMgr::StartEvent / StopEvent - here the forced world events (setForcedWorldEvent, local_outdoor_pvp.inc).
// The realm's save carries the phase, the subphase mask and the ten counters (WorldState::Save(SAVE_ID_QUEL_DANAS)).
// Not kept: the zone weather each phase sets, the world states with the progress percentages, the GM command, and
// K'iru's Song of Victory (SPELL_KIRU_SONG_OF_VICTORY) cast on the zone's characters when all subphases are open.
// AddSunsReachProgress is called for every quest reward: the counted quests are ended only by the
// npc_suns_reach_reclamation creatures, so the quest id alone decides as the creature script does.
static constexpr uint32_t kLocalSunsReachCounterMax = 10000; // CONFIG_SUNSREACH_COUNTER_MAX (Sunsreach.CounterMax)
enum : uint32_t { // GAME_EVENT_QUEL_DANAS_* (GameEventMgr.h)
    kLocalQdPhase1 = 101, kLocalQdPhase2Only = 102, kLocalQdPhase2Permanent = 103, kLocalQdPhase2NoPortal = 104,
    kLocalQdPhase2Portal = 105, kLocalQdPhase3Only = 106, kLocalQdPhase3Permanent = 107, kLocalQdPhase3NoAnvil = 108,
    kLocalQdPhase3Anvil = 109, kLocalQdPhase4 = 110, kLocalQdPhase4NoMonument = 111, kLocalQdPhase4Monument = 112,
    kLocalQdPhase4NoAlchemyLab = 113, kLocalQdPhase4AlchemyLab = 114, kLocalQdPhase4Kiru = 115,
};
enum : uint8_t { kLocalSrPhase1 = 0, kLocalSrPhase2 = 1, kLocalSrPhase3 = 2, kLocalSrPhase4 = 3 }; // SunsReachPhases
enum : uint8_t { kLocalSrPortal = 1, kLocalSrAnvil = 2, kLocalSrAlchemyLab = 4, kLocalSrMonument = 8, kLocalSrAll = 15 }; // SunsReachSubPhases
LocalSunsReachState sunsReach;
bool sunsReachStarted = false;
void sunsReachEvent(uint32_t id,bool on){setForcedWorldEvent(id,on);}
// WorldState::StopSunsReachPhase / StartSunsReachPhase.
void sunsReachStopPhase(bool forward) {
    switch(sunsReach.phase) {
        case kLocalSrPhase1:sunsReachEvent(kLocalQdPhase1,false);break;
        case kLocalSrPhase2:sunsReachEvent(kLocalQdPhase2Only,false);if(!forward)sunsReachEvent(kLocalQdPhase2Permanent,false);break;
        case kLocalSrPhase3:sunsReachEvent(kLocalQdPhase3Only,false);if(!forward)sunsReachEvent(kLocalQdPhase3Permanent,false);break;
        case kLocalSrPhase4:sunsReachEvent(kLocalQdPhase4,false);break;
        default:break;
    }
}
void sunsReachStartPhase(bool initial) {
    switch(sunsReach.phase) {
        case kLocalSrPhase1:sunsReachEvent(kLocalQdPhase1,true);break;
        case kLocalSrPhase2:sunsReachEvent(kLocalQdPhase2Only,true);sunsReachEvent(kLocalQdPhase2Permanent,true);break;
        case kLocalSrPhase3:
            if(initial)sunsReachEvent(kLocalQdPhase2Permanent,true);
            sunsReachEvent(kLocalQdPhase3Only,true);sunsReachEvent(kLocalQdPhase3Permanent,true);break;
        case kLocalSrPhase4:
            if(initial){sunsReachEvent(kLocalQdPhase2Permanent,true);sunsReachEvent(kLocalQdPhase3Permanent,true);}
            sunsReachEvent(kLocalQdPhase4,true);break;
        default:break;
    }
}
// WorldState::HandleSunsReachPhaseTransition (forward only: the counters never move a phase back).
void sunsReachPhaseTransition(uint8_t newPhase) {
    sunsReachStopPhase(newPhase>sunsReach.phase);
    const bool moreThanOne=newPhase>sunsReach.phase+1;
    sunsReach.phase=newPhase;
    sunsReachStartPhase(moreThanOne);
    switch(sunsReach.phase) {
        case kLocalSrPhase2:if(!(sunsReach.subphaseMask&kLocalSrPortal))sunsReachEvent(kLocalQdPhase2NoPortal,true);break;
        case kLocalSrPhase3:if(!(sunsReach.subphaseMask&kLocalSrAnvil))sunsReachEvent(kLocalQdPhase3NoAnvil,true);break;
        case kLocalSrPhase4:
            // As AzerothCore writes it: a missing Alchemy Lab starts the No Monument event and a missing Monument the No
            // Alchemy Lab event (HandleSunsReachSubPhaseTransition's initial branch pairs them the other way).
            if(!(sunsReach.subphaseMask&kLocalSrAlchemyLab))sunsReachEvent(kLocalQdPhase4NoMonument,true);
            if(!(sunsReach.subphaseMask&kLocalSrMonument))sunsReachEvent(kLocalQdPhase4NoAlchemyLab,true);
            break;
        default:break;
    }
    LOG_INFO("[LOCAL_SUNS_REACH] phase=",int(sunsReach.phase));
}
// WorldState::HandleSunsReachSubPhaseTransition (start only from the counters; initial at the world's load).
void sunsReachSubPhaseTransition(uint8_t subPhaseMask,bool initial) {
    sunsReach.subphaseMask|=subPhaseMask;
    const bool all=(sunsReach.subphaseMask&kLocalSrAll)==kLocalSrAll;
    if(initial) {
        if(sunsReach.phase>=kLocalSrPhase2&&!(subPhaseMask&kLocalSrPortal))sunsReachEvent(kLocalQdPhase2NoPortal,true);
        if(sunsReach.phase>=kLocalSrPhase3&&!(subPhaseMask&kLocalSrAnvil))sunsReachEvent(kLocalQdPhase3NoAnvil,true);
        if(sunsReach.phase>=kLocalSrPhase4) {
            if(!(subPhaseMask&kLocalSrAlchemyLab))sunsReachEvent(kLocalQdPhase4NoAlchemyLab,true);
            if(!(subPhaseMask&kLocalSrMonument))sunsReachEvent(kLocalQdPhase4NoMonument,true);
        }
    }
    const auto pair=[&](uint8_t bit,uint32_t first,uint32_t second){if(subPhaseMask&bit){sunsReachEvent(first,false);sunsReachEvent(second,true);}};
    pair(kLocalSrPortal,kLocalQdPhase2NoPortal,kLocalQdPhase2Portal);
    pair(kLocalSrAnvil,kLocalQdPhase3NoAnvil,kLocalQdPhase3Anvil);
    pair(kLocalSrAlchemyLab,kLocalQdPhase4NoAlchemyLab,kLocalQdPhase4AlchemyLab);
    pair(kLocalSrMonument,kLocalQdPhase4NoMonument,kLocalQdPhase4Monument);
    if(all)sunsReachEvent(kLocalQdPhase4Kiru,true);
    LOG_INFO("[LOCAL_SUNS_REACH] subphases=",int(sunsReach.subphaseMask));
}
// WorldState::Load's StartSunsReachPhase(true) and HandleSunsReachSubPhaseTransition(mask, true).
void sunsReachInitial() {
    for(uint32_t id=kLocalQdPhase1;id<=kLocalQdPhase4Kiru;++id)sunsReachEvent(id,false);
    sunsReachStarted=true;
    sunsReachStartPhase(true);
    const uint8_t mask=sunsReach.subphaseMask;sunsReach.subphaseMask=0;
    sunsReachSubPhaseTransition(mask,true);
}
// WorldState::AddSunsReachProgress.
void sunsReachQuestRewarded(uint32_t questId) {
    enum : uint8_t { Erratic, Wards, Armory, DeadScar, ManaCells, Reinforcements, Harbor, MakingReady, Roots, Donation };
    int counter=-1,other=-1;uint8_t subPhase=0;uint32_t added=1;
    switch(questId) {
        case 11524:counter=Erratic;other=Wards;break;            // QUEST_ERRATIC_BEHAVIOR
        case 11496:counter=Wards;other=Erratic;break;            // QUEST_SANCTUM_WARDS
        case 11538:counter=Armory;other=DeadScar;break;          // QUEST_BATTLE_FOR_THE_SUNS_REACH_ARMORY
        case 11532:counter=DeadScar;other=Armory;break;          // QUEST_DISTRACTION_AT_THE_DEAD_SCAR
        case 11513:counter=ManaCells;subPhase=kLocalSrPortal;break; // QUEST_INTERCEPTING_THE_MANA_CELLS
        case 11542:counter=Reinforcements;other=Harbor;break;    // QUEST_INTERCEPT_THE_REINFORCEMENTS
        case 11539:counter=Harbor;other=Reinforcements;break;    // QUEST_TAKING_THE_HARBOR
        case 11535:counter=MakingReady;subPhase=kLocalSrAnvil;break; // QUEST_MAKING_READY
        case 11520:counter=Roots;subPhase=kLocalSrAlchemyLab;break;  // QUEST_DISCOVERING_YOUR_ROOTS
        case 11545:counter=Donation;subPhase=kLocalSrMonument;break; // QUEST_A_CHARITABLE_DONATION
        case 11549:counter=Donation;subPhase=kLocalSrMonument;added=150;break; // QUEST_A_MAGNANIMOUS_BENEFACTOR
        default:return;
    }
    if(!sunsReachStarted)sunsReachInitial();
    auto& counters=sunsReach.counters;
    counters[size_t(counter)]=uint32_t(std::min<uint64_t>(uint64_t(counters[size_t(counter)])+added,0xffffffffu));
    uint64_t value=counters[size_t(counter)];uint64_t modifier=1;
    if(other>=0){modifier=2;value+=counters[size_t(other)];}
    if(value<uint64_t(kLocalSunsReachCounterMax)*modifier)return;
    switch(questId) {
        case 11524:case 11496:if(sunsReach.phase==kLocalSrPhase1)sunsReachPhaseTransition(kLocalSrPhase2);break;
        case 11538:case 11532:if(sunsReach.phase==kLocalSrPhase2)sunsReachPhaseTransition(kLocalSrPhase3);break;
        case 11542:case 11539:if(sunsReach.phase==kLocalSrPhase3)sunsReachPhaseTransition(kLocalSrPhase4);break;
        default:if(!(sunsReach.subphaseMask&subPhase))sunsReachSubPhaseTransition(subPhase,false);break;
    }
}
