// the hunter's pet (HUNTER_PET): Tame Beast, Call Pet, Dismiss Pet,
// Revive Pet, the corpse, happiness and the durable stable record. Included
// inside LocalGameplay::Impl; see local_hunter_pet.hpp for the reference.
std::unordered_map<uint64_t,uint32_t> hunterPetCorpseMs,hunterPetHappinessMs;
/// 4.123 Feed Pet Effect (1539) on a pet: PERIODIC_ENERGIZE of happiness.
struct PetFeeding { uint64_t guid=0; uint32_t spell=0,benefit=0,remainingMs=0,tickMs=0,intervalMs=0; };
std::vector<PetFeeding> petFeedings;
std::function<void(uint64_t,const LocalRealmPet&,LocalPetSaveSlot)> petRetireAuthority;
/// Player::CanTameExoticPets: SPELL_AURA_ALLOW_TAME_PET_TYPE (Beast Mastery).
bool canTameExoticPets(const LocalRealmPlayer& p)const {return localPlayerHasSpell(p,kLocalBeastMasterySpell);}
/// The stable's pet Pet::GetLoadPetInfo(stable, 0, 0, false) loads: the current,
/// else the first unslotted one.
std::optional<LocalStablePetInfo> hunterStablePet(LocalRealmPlayer& p) {
    return petRecallAuthority?petRecallAuthority(p,0):std::nullopt;
}
/// spell_hun_tame_beast::CheckCast in its order; empty when the beast may be tamed.
std::string tameBeastFailure(LocalRealmPlayer& p,const LocalRealmNpc& n) {
    if(p.classId!=3)return "Only hunters can tame beasts";
    if(n.level>p.level)return "That creature is too high level";
    const auto* tameable=localTameableCreature(n.entry);
    const bool exotic=canTameExoticPets(p);
    if(tameable&&tameable->exotic&&!exotic)return "You cannot tame exotic creatures";
    if(!tameable)return "That creature is not tameable";
    if(controlledPetOf(p.guid))return "You already have a pet";
    if(const auto stabled=hunterStablePet(p))
        return stabled->type==LocalStablePetType::Hunter?"You have too many pets":"You already have a pet";
    if(n.npcSummonType||n.dead||!n.health)return "That creature is not tameable";
    return {};
}
/// Guardian::InitStatsForLevel's HUNTER_PET arm through applyPetLevelStats
/// (pet_levelstats entry 1) and a full pool of focus.
void initHunterPetStats(LocalRealmPet& summon,uint8_t level) {
    summon.resourceType=2;summon.maxPower=kLocalPetMaxFocus;
    applyPetLevelStats(summon,level);
    summon.attackPeriodMs=kLocalHunterPetAttackMs;
}
/// Spell::EffectTameCreature at the end of the channel: the beast leaves the
/// world and the hunter's pet takes its place at its level (at least five below
/// the hunter's), named after its family, happiness 166500, saved as current.
bool tameBeast(LocalRealmPlayer& p,LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    if(!tameBeastFailure(p,n).empty()||n.mapId!=p.mapId||n.instanceId!=p.instanceId)return false;
    if(pets.size()-localTotemCount(pets)>=kLocalMaxPets)return false;
    const auto* tameable=localTameableCreature(n.entry);
    LocalRealmPet summon;
    summon.guid=allocatePetGuid(p.instanceId);summon.ownerGuid=p.guid;summon.summonEpoch=allocateSummonEpoch();
    summon.entry=n.entry;summon.displayId=n.displayId;summon.mapId=p.mapId;summon.instanceId=p.instanceId;
    summon.summonSpellId=kLocalTameCreatureSpell;summon.kind=LocalPetKind::Controlled;summon.petType=1;
    summon.command=kLocalPetDefaultCommand;summon.react=kLocalPetDefaultReact;
    initHunterPetStats(summon,localTamedPetLevel(n.level,p.level));
    summon.health=summon.maxHealth;summon.power=summon.maxPower;
    summon.petHappiness=kLocalPetHappinessTamed;
    const auto* family=localCreatureFamily(tameable->family);
    const auto* def=content->npc(n.entry);
    summon.name=family?family->name:def?def->name:"";
    summon.x=n.x;summon.y=n.y;summon.z=n.z;summon.orientation=n.orientation;
    learnHunterPetAbilities(summon); // 4.124
    if(!validLocalPet(summon))return false;
    pets.push_back(std::move(summon));
    try {
        if(petBirthAuthority&&!petBirthAuthority(p,pets.back())){pets.pop_back();return false;}
    } catch(...) {pets.pop_back();throw;}
    npcForceDespawn(n,players);
    LOG_INFO("[LOCAL_PET] owner=",p.guid," pet=",pets.back().guid," entry=",pets.back().entry,
        " action=tame level=",unsigned(pets.back().level)," family=",unsigned(tameable->family)," name=",pets.back().name);
    return true;
}
/// 4.123 the food Feed Pet eats: the explicit item when one is named, else the
/// first one in the bags the pet's diet holds that still benefits it.
uint32_t feedPetItem(const LocalRealmPlayer& p,const LocalRealmPet& summon,uint32_t requested)const {
    const auto* tameable=localTameableCreature(summon.entry);
    if(!tameable)return 0;
    const auto fits=[&](uint32_t id){
        const auto* food=localPetFoodItem(id);
        return food&&localPetEatsFood(tameable->family,*food)&&localPetFoodBenefit(summon.level,food->itemLevel)&&totalItem(p,id);
    };
    if(requested)return fits(requested)?requested:0;
    for(const auto& slot:p.inventory)if(slot.itemId&&fits(slot.itemId))return slot.itemId;
    return 0;
}
/// Spell::CheckCast's FEED_PET arm: empty when allowed.
std::string feedPetFailure(LocalRealmPlayer& p,uint32_t requested) {
    const auto* summon=controlledPetOf(p.guid);
    if(!summon||!localHunterPet(*summon))return "You do not have a pet";
    if(summon->dead)return "Your pet is dead";
    if(requested) {
        const auto* food=localPetFoodItem(requested);
        const auto* tameable=localTameableCreature(summon->entry);
        if(!totalItem(p,requested))return "You do not have that food";
        if(!food||!tameable||!localPetEatsFood(tameable->family,*food))return "Your pet doesn't like that food";
        if(!localPetFoodBenefit(summon->level,food->itemLevel))return "That food's level is not high enough for your pet";
    } else if(!feedPetItem(p,*summon,0))return "You have no food your pet will eat";
    if(combatActive(p)||summon->targetGuid)return "You can't do that while in combat";
    return {};
}
/// Spell::EffectFeedPet: one food is destroyed and Feed Pet Effect restores the
/// benefit every amplitude (CastCustomSpell's base points) for its duration.
bool feedPet(LocalRealmPlayer& p,const LocalSpellDefinition& d,uint32_t requested) {
    auto* summon=controlledPetOf(p.guid);
    if(!summon||!localHunterPet(*summon)||summon->dead)return false;
    const auto item=feedPetItem(p,*summon,requested);
    const auto* food=item?localPetFoodItem(item):nullptr;
    if(!food)return false;
    const auto benefit=localPetFoodBenefit(summon->level,food->itemLevel);
    removeItem(p,item,1);
    std::erase_if(petFeedings,[&](const PetFeeding& f){return f.guid==summon->guid;});
    petFeedings.push_back({summon->guid,d.hunterPetFeedSpell,benefit,d.hunterPetFeedDurationMs,d.hunterPetFeedIntervalMs,d.hunterPetFeedIntervalMs});
    LOG_INFO("[LOCAL_PET] owner=",p.guid," pet=",summon->guid," action=feed item=",item," benefit=",benefit);
    return true;
}
/// The aura's ticks; it ends with its duration or the pet.
void tickPetFeeding(LocalRealmPet& summon,uint32_t elapsedMs) {
    for(auto& f:petFeedings) {
        if(f.guid!=summon.guid)continue;
        for(uint32_t rest=std::min(elapsedMs,f.remainingMs);rest;) {
            const auto step=std::min(rest,f.tickMs);rest-=step;f.tickMs-=step;f.remainingMs-=step;
            if(!f.tickMs){summon.petHappiness=std::min(kLocalPetHappinessMax,summon.petHappiness+f.benefit);f.tickMs=f.intervalMs;}
        }
    }
    std::erase_if(petFeedings,[&](const PetFeeding& f){return f.guid==summon.guid&&!f.remainingMs;});
}
/// AuraInterruptFlags TAKE_DAMAGE / MELEE_ATTACK of Feed Pet Effect.
void interruptPetFeeding(uint64_t guid) {
    if(!petFeedings.empty())std::erase_if(petFeedings,[&](const PetFeeding& f){return f.guid==guid;});
}
/// 4.123 KillRewarder::_RewardXP -> Pet::GivePetXP: a living hunter pet below
/// its owner's level takes the kill's experience; each PETNEXTLEVELEXP it
/// fills is a level (GivePetLevel -> InitStatsForLevel, full health), and at
/// the owner's level the remainder is dropped.
void giveHunterPetXp(const LocalRealmPlayer& owner,uint32_t xp) {
    auto* summon=controlledPetOf(owner.guid);
    if(!summon||!localHunterPet(*summon)||summon->dead||!xp)return;
    const uint8_t maxLevel=std::min<uint8_t>(80,owner.level);
    if(summon->level>=maxLevel)return;
    uint64_t total=uint64_t(summon->petExperience)+xp;
    uint8_t level=summon->level;
    while(level<maxLevel&&total>=localHunterPetNextLevelXp(level)){total-=localHunterPetNextLevelXp(level);++level;}
    if(level!=summon->level) {
        initHunterPetStats(*summon,level);learnHunterPetAbilities(*summon);refreshHunterPetScaling(*summon,owner);summon->health=summon->maxHealth;
        LOG_INFO("[LOCAL_PET] owner=",owner.guid," pet=",summon->guid," action=level level=",unsigned(level));
    }
    summon->petExperience=level<maxLevel?uint32_t(total):0;
}
/// Spell::CheckCast for Call Pet / Revive Pet against the stable: empty when allowed.
std::string hunterPetCastFailure(LocalRealmPlayer& p,const LocalSpellDefinition& d) {
    const auto* live=controlledPetOf(p.guid);
    if(d.hunterPetAction==1) {
        if(live)return "You already have a pet";
        const auto stabled=hunterStablePet(p);
        if(!stabled||stabled->type!=LocalStablePetType::Hunter)return "You do not have a pet to summon";
        if(!stabled->health)return "Your pet is dead";
        const auto* tameable=localTameableCreature(stabled->creatureId);
        if(!tameable||(tameable->exotic&&!canTameExoticPets(p)))return "You cannot control that pet";
        return {};
    }
    if(d.hunterPetAction==2) {
        if(!live||!localHunterPet(*live)||live->dead)return "You do not have a pet";
        return {};
    }
    if(d.hunterPetAction==5)return live&&localHunterPet(*live)?std::string{}:"You do not have a pet"; // spell_hun_kill_command::CheckCast
    if(d.hunterPetAction==8||d.hunterPetAction==9)return {}; // 4.128 Beast Lore, Call Stabled Pet
    if(d.hunterPetAction==6||d.hunterPetAction==7) {
        if(!live||!localHunterPet(*live))return "You do not have a pet";
        if(live->dead)return "Your pet is dead";
        return {};
    }
    if(d.hunterPetAction==3) {
        if(live)return live->dead?std::string{}:"Your pet is alive";
        const auto stabled=hunterStablePet(p);
        if(!stabled||stabled->type!=LocalStablePetType::Hunter)return "You do not have a pet";
        return {};
    }
    return "Invalid pet spell";
}
/// Pet::LoadPetFromDB of the stable's hunter pet beside its owner. A positive
/// percentage is EffectResurrectPet's: the pet comes back at that share of its
/// health; otherwise it keeps the saved health and focus.
bool loadHunterPet(LocalRealmPlayer& p,const LocalSpellDefinition& d,uint8_t healthPct,const std::vector<LocalRealmPlayer*>& players) {
    (void)players;
    const auto info=hunterStablePet(p);
    if(!info||info->type!=LocalStablePetType::Hunter||!validLocalStablePetInfo(*info))return false;
    if(!healthPct&&!info->health)return false;
    if(pets.size()-localTotemCount(pets)>=kLocalMaxPets)return false;
    LocalRealmPet summon;
    summon.guid=allocatePetGuid(p.instanceId);summon.ownerGuid=p.guid;summon.summonEpoch=allocateSummonEpoch();
    summon.entry=info->creatureId;summon.displayId=info->displayId;summon.mapId=p.mapId;summon.instanceId=p.instanceId;
    summon.summonSpellId=info->createdBySpellId?info->createdBySpellId:kLocalTameCreatureSpell;
    summon.kind=LocalPetKind::Controlled;summon.petType=1;
    summon.command=kLocalPetDefaultCommand;summon.react=LocalPetReact(info->reactState);
    initHunterPetStats(summon,info->level);
    summon.health=healthPct?std::max(1u,uint32_t(uint64_t(summon.maxHealth)*healthPct/100)):std::min(info->health,summon.maxHealth);
    summon.power=std::min(info->mana,summon.maxPower);
    summon.petNumber=info->petNumber;summon.name=info->name;
    summon.petExperience=info->experience;summon.petHappiness=std::min(info->happiness,kLocalPetHappinessMax);
    summon.petWasRenamed=info->wasRenamed;summon.petActionBar=info->actionBar;
    summon.pendingSavedSpells=info->savedSpells;
    localLoadPetActionBar(summon.petActionBar,summon.loadedActionBar,[this](uint32_t id) {
        return petSpellMetadataResolver?petSpellMetadataResolver(id):std::nullopt;
    });
    summon.x=p.x;summon.y=p.y;summon.z=p.z;summon.orientation=p.orientation;
    learnHunterPetAbilities(summon); // 4.124
    restorePetTalents(summon,p,info->savedSpells); // 4.382
    // Pet::_LoadSpells: a saved ability's autocast state comes back.
    for(const auto& saved:info->savedSpells)
        if(saved.active==pet::ActionType::Enabled&&localHunterPetAbility(saved.id)&&summon.spellBook.hasSpell(saved.id))
            localSetLearnedPetAutocast(summon.spellBook,summon.loadedActionBar,saved.id,true,true);
    summon.pendingSavedSpells.clear();
    if(!validLocalPet(summon))return false;
    pets.push_back(std::move(summon));
    try {
        if(petBirthAuthority&&!petBirthAuthority(p,pets.back())){pets.pop_back();return false;}
    } catch(...) {pets.pop_back();throw;}
    LOG_INFO("[LOCAL_PET] owner=",p.guid," pet=",pets.back().guid," entry=",pets.back().entry,
        " action=load spell=",d.id," level=",unsigned(pets.back().level)," health=",pets.back().health,"/",pets.back().maxHealth);
    return true;
}
/// The cast's effect: Call Pet loads, Dismiss Pet drains happiness and removes
/// the pet NOT_IN_SLOT, Revive Pet raises the corpse (EffectResurrectPet) or
/// loads the stabled pet at the percentage.
bool castHunterPetSpell(LocalRealmPlayer& p,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    auto* live=controlledPetOf(p.guid);
    if(d.hunterPetAction==1)return !live&&loadHunterPet(p,d,0,players);
    if(d.hunterPetAction==2) {
        if(!live||!localHunterPet(*live)||live->dead)return false;
        live->petHappiness=live->petHappiness>d.hunterPetHappinessDrain?live->petHappiness-d.hunterPetHappinessDrain:0;
        retirePet(live->guid,"dismissed",players);
        return true;
    }
    if(d.hunterPetAction==5){if(!live)return false;killCommand(p);return true;}
    // Beast Lore's EMPATHY only shows the client the beast's details; Call
    // Stabled Pet's OPEN_STABLE lets the hunter be its own stable master.
    if(d.hunterPetAction==8)return true;
    if(d.hunterPetAction==9) {
        std::erase_if(openStableAuras,[&](const auto& a){return a.first==p.guid;});
        openStableAuras.emplace_back(p.guid,d.hunterPetAuraMs);return true;
    }
    if(d.hunterPetAction==6||d.hunterPetAction==7) {
        if(!live||live->dead)return false;
        auto& list=d.hunterPetAction==6?petIntimidations:petWraths;
        std::erase_if(list,[&](const PetTimedEffect& e){return e.pet==live->guid;});
        list.push_back({live->guid,d.hunterPetEffectSpell,d.hunterPetAction==6?d.hunterPetAuraMs:d.hunterPetEffectMs,
                        d.hunterPetEffectMs,d.hunterPetEffectValue});
        return true;
    }
    if(d.hunterPetAction==3) {
        if(!live)return loadHunterPet(p,d,d.hunterPetRevivePct,players);
        if(!live->dead)return false;
        live->dead=false;live->targetGuid=0;live->commandAttack=false;live->attackTimer=0;
        live->health=std::max(1u,uint32_t(uint64_t(live->maxHealth)*d.hunterPetRevivePct/100));
        live->x=p.x;live->y=p.y;live->z=p.z;live->orientation=p.orientation;
        if(live->command==LocalPetCommand::Stay){live->command=LocalPetCommand::Follow;live->stayX=live->stayY=live->stayZ=0;}
        hunterPetCorpseMs.erase(live->guid);
        LOG_INFO("[LOCAL_PET] owner=",p.guid," pet=",live->guid," action=revive health=",live->health,"/",live->maxHealth);
        return true;
    }
    return false;
}
/// Pet::setDeathState(CORPSE) of a hunter pet: one happiness level outside
/// battlegrounds and arenas, and the corpse stays for its decay time.
void hunterPetDied(LocalRealmPet& summon) {
    if(!localHunterPet(summon))return;
    const auto* map=definition(maps,summon.mapId);
    if(!map||(map->instanceType!=3&&map->instanceType!=4))
        summon.petHappiness=summon.petHappiness>kLocalPetHappinessLevel?summon.petHappiness-kLocalPetHappinessLevel:0;
    hunterPetCorpseMs[summon.guid]=kLocalHunterPetCorpseMs;
}
/// Pet::Update's HUNTER_PET parts: the corpse decays (then Remove(NOT_IN_SLOT)),
/// a living pet loses happiness every 7.5 s. Returns whether the corpse is gone.
bool hunterPetTick(LocalRealmPet& summon,uint32_t elapsedMs) {
    if(summon.dead) {
        auto& left=hunterPetCorpseMs.try_emplace(summon.guid,kLocalHunterPetCorpseMs).first->second;
        if(left>elapsedMs){left-=elapsedMs;return false;}
        return true;
    }
    if(!petFeedings.empty())tickPetFeeding(summon,elapsedMs);
    auto& timer=hunterPetHappinessMs.try_emplace(summon.guid,kLocalPetHappinessIntervalMs).first->second;
    for(uint32_t rest=elapsedMs;rest;) {
        const auto step=std::min(rest,timer);rest-=step;timer-=step;
        if(!timer){localPetLoseHappiness(summon,summon.targetGuid!=0);timer=kLocalPetHappinessIntervalMs;}
    }
    return false;
}
/// Player::RemovePet's save of a hunter pet: the durable record takes the live
/// state, and the reason picks the slot (Pet::Remove's PetSaveMode).
void saveHunterPetOnRetire(const LocalRealmPet& summon,const char* reason) {
    if(!localHunterPet(summon)||!summon.petNumber||!petRetireAuthority)return;
    const std::string_view why=reason;
    const auto mode=why=="abandoned"?LocalPetSaveSlot::Deleted:
        (why=="dismissed"||why=="corpse decayed")?LocalPetSaveSlot::Unslotted:LocalPetSaveSlot::Current;
    petRetireAuthority(summon.ownerGuid,summon,mode);
}
/// 4.124 Pet::InitLevelupSpellsForLevel of a hunter pet (4.129 and a demon): the family's abilities
/// up to its level; a higher rank replaces the lower one in the book and on the
/// bar (keeping its autocast state), a new one is ACT_DECIDE -> ACT_DISABLED
/// and takes the first empty spell button.
/// The pet's creature family: a hunter pet's tamed creature's, a summoned
/// demon's pet template's (4.129).
/// 4.1900 the summed amount of a held passive levelup aura (kLocalPetLevelupPassives) for a school mask.
int32_t petPassiveAuraTotal(const LocalRealmPet& summon,uint32_t aura,uint32_t schoolMask)const {
    int32_t total=0;
    for(const auto& row:kLocalPetLevelupPassives)
        if(row.aura==aura&&(row.misc&schoolMask)&&summon.spellBook.hasSpell(row.spell)){total+=row.amount;break;}
    return total;
}
/// 4.1900 a pet's resistance by school (holy .. arcane): Guardian::InitStatsForLevel's template resistances (not for a
/// hunter pet), spell_hun_generic_scaling / spell_warl_generic_scaling's 40 % of the owner's, and its MOD_RESISTANCE
/// passives (Tamed Pet Passive).
std::array<uint16_t,6> petResistances(const LocalRealmPet& summon,const std::vector<LocalRealmPlayer*>& players)const {
    std::array<int64_t,6> r{};
    if(!localHunterPet(summon))if(const auto* def=content->npc(summon.entry))for(unsigned i=0;i<6;++i)r[i]+=def->resistances[i];
    if(const auto* owner=localPetOwner(summon,players);owner&&summon.kind==LocalPetKind::Controlled&&(owner->classId==3||owner->classId==9)) {
        const auto own=localPlayerResistances(*owner,*content);
        for(unsigned i=0;i<6;++i)r[i]+=int64_t(own[i])*40/100;
        // P4 spell_warl_generic_scaling: Void Star Talisman's 37386 on the owner, +130 to the demon's fire .. arcane (not holy).
        if(owner->classId==9&&localWearsEquipSpell(*owner,kLocalVoidStarTalismanSpell))for(unsigned i=1;i<6;++i)r[i]+=kLocalVoidStarTalismanResistance;
    }
    for(unsigned i=0;i<6;++i)r[i]+=petPassiveAuraTotal(summon,22,1u<<(i+1));
    std::array<uint16_t,6> out{};
    for(unsigned i=0;i<6;++i)out[i]=uint16_t(std::clamp<int64_t>(r[i],0,65535));
    return out;
}
uint32_t petFamily(const LocalRealmPet& summon)const {
    if(summon.kind!=LocalPetKind::Controlled)return 0;
    if(localHunterPet(summon)){const auto* t=localTameableCreature(summon.entry);return t?t->family:0;}
    const auto* tmpl=localPetTemplate(summon.entry);return tmpl?tmpl->family:0;
}
void learnHunterPetAbilities(LocalRealmPet& summon) {
    const uint32_t family=petFamily(summon);if(!family)return;
    // the passive levelup auras (kLocalPetLevelupPassives): learned at their level and held, never on the bar.
    for(const auto& row:kLocalPetLevelupPassives)
        if((row.family?row.family==family:localHunterPet(summon))&&row.level<=summon.level&&!summon.spellBook.hasSpell(row.spell))
            summon.spellBook.spells[row.spell]=LocalPetKnownSpell{pet::ActionType::Passive,LocalPetSpellState::New,LocalPetSpellType::Family};
    std::unordered_map<uint32_t,const LocalHunterPetAbility*> best;
    for(const auto& row:kLocalHunterPetAbilities)
        if(row.family==family&&row.level<=summon.level) {
            auto& slot=best[row.firstRank];
            if(!slot||slot->level<row.level)slot=&row;
        }
    for(const auto& [chain,row]:best) {
        if(summon.spellBook.hasSpell(row->spell))continue;
        auto active=pet::ActionType::Disabled;
        uint32_t replaced=0;
        for(auto it=summon.spellBook.spells.begin();it!=summon.spellBook.spells.end();++it) {
            const auto* old=localHunterPetAbility(it->first);
            if(old&&old->firstRank==chain){active=it->second.active;replaced=it->first;summon.spellBook.spells.erase(it);break;}
        }
        summon.spellBook.spells[row->spell]=LocalPetKnownSpell{active,LocalPetSpellState::New,LocalPetSpellType::Family};
        std::erase(summon.spellBook.autocast,replaced);
        if(active==pet::ActionType::Enabled)summon.spellBook.autocast.push_back(row->spell);
        bool placed=false;
        for(auto& button:summon.loadedActionBar)
            if(replaced&&pet::petActionId(button)==replaced){button=pet::packPetAction(active,row->spell);placed=true;break;}
        if(!placed)for(unsigned i=pet::kActionBarSpellStart;i<pet::kActionBarSpellEnd;++i)
            if(!pet::petActionId(summon.loadedActionBar[i])){summon.loadedActionBar[i]=pet::packPetAction(active,row->spell);break;}
    }
}
/// 4.382 a hunter pet's talent tree: its family's petTalentType (Ferocity,
/// Tenacity, Cunning); none for any other pet.
uint8_t petTalentTree(const LocalRealmPet& summon)const {
    if(!localHunterPet(summon))return kLocalNoPetTalentTree;
    const auto* row=localCreatureFamily(petFamily(summon));
    return row&&row->talentType<kLocalPetTalentTrees?uint8_t(row->talentType):kLocalNoPetTalentTree;
}
/// Pet::GetMaxTalentPointsForLevel: (level-16)/4 from level 20, plus the
/// owner's SPELL_AURA_MOD_PET_TALENT_POINTS (Beast Mastery 53270, +4).
uint32_t petTalentPointsMax(const LocalRealmPet& summon,const LocalRealmPlayer& owner)const {
    if(petTalentTree(summon)==kLocalNoPetTalentTree)return 0;
    const bool beastMastery=std::any_of(owner.talents.begin(),owner.talents.end(),
        [](const auto& t){return t.first==kLocalBeastMasteryTalent&&t.second>0;});
    return localPetTalentPointsForLevel(summon.level)+(beastMastery?kLocalBeastMasteryPetPoints:0u);
}
uint32_t petTalentPointsSpent(const LocalRealmPet& summon)const {
    const auto tree=petTalentTree(summon);if(tree==kLocalNoPetTalentTree)return 0;
    return localPetTalentPointsSpent(tree,[&](uint32_t id){return summon.spellBook.hasSpell(id);});
}
/// Pet::resetTalents: every talent rank leaves the book.
void resetPetTalents(LocalRealmPet& summon) {
    for(auto& [id,known]:summon.spellBook.spells)
        if(known.type==LocalPetSpellType::Talent&&known.state!=LocalPetSpellState::Removed){
            known.state=LocalPetSpellState::Removed;std::erase(summon.spellBook.autocast,id);
            for(auto& button:summon.loadedActionBar)if(pet::petActionId(button)==id)button=0; // 4.384
        }
}
/// Pet::InitTalentForLevel: more points spent than the level and the owner
/// allow resets the talents (the owner lost Beast Mastery, or a low pet).
void reconcilePetTalents(LocalRealmPet& summon,const LocalRealmPlayer& owner) {
    if(petTalentPointsSpent(summon)>petTalentPointsMax(summon,owner))resetPetTalents(summon);
}
void addPetTalentRank(LocalRealmPet& summon,const LocalPetTalent& row,uint8_t rank) {
    for(uint8_t i=0;i<row.rankCount;++i)if(i+1!=rank)
        if(auto it=summon.spellBook.spells.find(row.ranks[i]);it!=summon.spellBook.spells.end())
            it->second.state=LocalPetSpellState::Removed;
    const uint32_t spell=row.ranks[rank-1];
    const bool active=localHunterPetAbility(spell)!=nullptr||spell==55709; // 4.384 an active talent goes on the bar (4.387 Heart of the Phoenix)
    // Pet::addSpell's ACT_DECIDE: an autocastable ability starts ACT_DISABLED
    // (4.385 the bar shows it, so the owner toggles autocast).
    summon.spellBook.spells[spell]=LocalPetKnownSpell{active?pet::ActionType::Disabled:pet::ActionType::Passive,LocalPetSpellState::New,LocalPetSpellType::Talent};
    if(active&&std::none_of(summon.loadedActionBar.begin(),summon.loadedActionBar.end(),[&](auto b){return pet::petActionId(b)==spell;}))
        for(unsigned i=pet::kActionBarSpellStart;i<pet::kActionBarSpellEnd;++i)
            if(!pet::petActionId(summon.loadedActionBar[i])){summon.loadedActionBar[i]=pet::packPetAction(pet::ActionType::Disabled,spell);break;}
}
/// Player::LearnPetTalent (Player.cpp): a hunter pet, the talent in the pet's
/// tree, the next rank, a free point, (row*MAX_PET_TALENT_RANK) points already
/// in the tree, and the prerequisite talent at its DependsOnRank.
bool learnPetTalent(LocalRealmPet& summon,const LocalRealmPlayer& owner,uint32_t talent,uint32_t rank0,std::string& error) {
    auto reject=[&](const char* why){error=why;return false;};
    const auto tree=petTalentTree(summon);
    if(tree==kLocalNoPetTalentTree)return reject("Your pet cannot learn talents");
    const auto* row=localPetTalent(talent);
    if(!row||row->tree!=tree)return reject("That talent is not in your pet's tree");
    const auto has=[&](uint32_t id){return summon.spellBook.hasSpell(id);};
    const uint8_t current=localPetTalentRank(*row,has);
    if(rank0>=row->rankCount||rank0!=current)return reject("Invalid pet talent rank");
    if(petTalentPointsSpent(summon)>=petTalentPointsMax(summon,owner))return reject("Your pet has no free talent points");
    if(row->tier&&localPetTalentPointsSpent(tree,has,row->tier)<uint32_t(row->tier)*kLocalMaxPetTalentRank)
        return reject("Your pet needs more points in this tree");
    if(row->prereqTalent) {
        const auto* dep=localPetTalent(row->prereqTalent);
        if(!dep||localPetTalentRank(*dep,has)<=row->prereqRank)return reject("Your pet needs the prerequisite talent");
    }
    addPetTalentRank(summon,*row,uint8_t(rank0+1));
    return true;
}
/// Pet::_LoadSpells of the PETSPELL_TALENT rows, then InitTalentForLevel.
void restorePetTalents(LocalRealmPet& summon,const LocalRealmPlayer& owner,const std::vector<LocalPetSavedSpell>& saved) {
    const auto tree=petTalentTree(summon);if(tree==kLocalNoPetTalentTree)return;
    for(const auto& row:saved){
        uint8_t rank=0;const auto* talent=localPetTalentBySpell(row.id,tree,&rank);
        if(talent&&localPetTalentRank(*talent,[&](uint32_t id){return summon.spellBook.hasSpell(id);})<rank)
            addPetTalentRank(summon,*talent,rank);
    }
    for(auto& [id,known]:summon.spellBook.spells)if(known.type==LocalPetSpellType::Talent&&known.state==LocalPetSpellState::New)known.state=LocalPetSpellState::Unchanged;
    reconcilePetTalents(summon,owner);
}
/// spell_hun_generic_scaling: the owner's share of attack power and stamina.
/// 4.388 Wild Hunt (62758/62762, spell_hun_generic_scaling's dummy of icon
/// 3748): effect 0 raises the 45 % stamina share, effect 1 the 22 % attack
/// power and 12.87 % spell power shares, by AddPct.
std::pair<int32_t,int32_t> petWildHunt(const LocalRealmPet& summon)const {
    if(summon.spellBook.hasSpell(62762))return {40,30};
    if(summon.spellBook.hasSpell(62758))return {20,15};
    return {0,0};
}
float hunterPetOwnerAp(const LocalRealmPlayer& owner,const LocalRealmPet* summon=nullptr)const {
    const float wild=summon?float(petWildHunt(*summon).second):0.f;
    // P4 spell_hun_generic_scaling CalculateAPAmount: + 70 after the share while the owner holds Leggings of Beast Mastery's 38297.
    return localRangedAttackPower(owner,*content)*float(kLocalHunterPetApPct)*(1.f+wild/100.f)/100.f+
        (localWearsEquipSpell(owner,kLocalLeggingsOfBeastMasterySpell)?float(kLocalBeastMasteryPetAttackPower):0.f);
}
void refreshHunterPetScaling(LocalRealmPet& summon,const LocalRealmPlayer& owner) {
    if(!localHunterPet(summon)||summon.dead)return;
    const auto* row=localPetLevelStats(kLocalHunterPetStatsEntry,summon.level);if(!row)return;
    const auto stats=localMeleeStats(owner,*content);
    const uint32_t stamina=uint32_t(std::max(0,stats.attributes[2]))*kLocalHunterPetStaminaPct*uint32_t(100+petWildHunt(summon).first)/10000 // 4.388 Wild Hunt
        +uint32_t(std::max(0,petWellFedStat(summon.guid,2))) // 4.935 Well Fed's stamina
        +(localWearsEquipSpell(owner,kLocalLeggingsOfBeastMasterySpell)?kLocalBeastMasteryPetStamina:0u); // P4 CalculateStatAmount's + 52 (38297)
    // Great Stamina / Blood of the Rhino: MOD_TOTAL_STAT_PERCENTAGE of
    // the pet's whole stamina; Cobra Reflexes: MOD_ATTACKSPEED.
    const auto talents=localPetTalentMods(summon.spellBook);
    const uint32_t talentStamina=uint32_t(std::max<int64_t>(0,int64_t(row->stat(2)+stamina)*talents.staminaPct/100));
    // Endurance Training: Tamed Pet Passive 03's MOD_INCREASE_HEALTH_PERCENT (TOTAL_PCT of the pet's health).
    const auto owners=ownerPetBonus(owner);hunterOwnerPetBonus[summon.guid]=owners;
    const uint32_t maxHealth=localPetTalentScaled(std::max(1u,row->health()+(stamina+talentStamina)*kLocalHunterPetHealthPerStamina),owners.health)+petLastStandBonus(summon.guid);
    summon.attackPeriodMs=kLocalHunterPetAttackMs*100/uint32_t(std::max(1,100+talents.attackSpeedPct));
    // Frenzy Effect (19615): MOD_MELEE_HASTE +30 % while it lasts (ApplyAttackTimePercentMod).
    for(const auto& t:petTalentAuras)if(t.pet==summon.guid&&t.kind==19&&t.remainingMs)summon.attackPeriodMs=summon.attackPeriodMs*100/(100+t.amount);
    if(maxHealth!=summon.maxHealth){summon.maxHealth=maxHealth;summon.health=std::min(summon.health,maxHealth);}
}
/// Pet cooldowns and the 1.5 s global cooldown of category 133.
std::unordered_map<uint64_t,std::unordered_map<uint32_t,uint32_t>> hunterPetCooldowns;
std::unordered_map<uint64_t,uint32_t> hunterPetGcdMs;
struct KillCommand { uint64_t owner=0; uint32_t stacks=0,remainingMs=0; };
std::vector<KillCommand> killCommands;
void advanceHunterPetCooldowns(uint64_t guid,uint32_t elapsedMs) {
    if(auto it=hunterPetGcdMs.find(guid);it!=hunterPetGcdMs.end())it->second-=std::min(it->second,elapsedMs);
    if(auto it=hunterPetCooldowns.find(guid);it!=hunterPetCooldowns.end())
        std::erase_if(it->second,[&](auto& entry){entry.second-=std::min(entry.second,elapsedMs);return !entry.second;});
}
/// 4.131 the ability's power cost: its flat cost plus ManaCostPercentage of the
/// pet's base mana (pet_levelstats).
uint32_t petAbilityCost(const LocalRealmPet& summon,const LocalHunterPetAbility& a)const {
    if(a.costIsHealth)return 0; // 4.132 paid in health (petAbilityHealthCost)
    if(petOwlsFocus.contains(summon.guid))return 0; // 4.388 Owl's Focus
    uint32_t cost=a.focus;
    if(a.costPct)if(const auto* row=localPetLevelStats(summon.entry,summon.level))cost+=row->mana()*a.costPct/100;
    return cost;
}
/// 4.794 the master's SPELLMOD_COOLDOWN on a demon's ability (Spell::SendSpellCooldown through the pet's
/// SpellModOwner): Lash of Pain (flags[0] 0x2000) and Shadow Bite (flags[1] 0x400000).
uint32_t petAbilityCooldownMs(const LocalRealmPlayer& owner,const LocalHunterPetAbility& a)const {
    if(owner.classId!=9||(a.firstRank!=7814&&a.firstRank!=54049))return a.cooldownMs;
    LocalSpellDefinition probe;probe.id=a.spell;probe.spellFamily=5;
    probe.spellFamilyFlags=a.firstRank==7814?std::array<uint32_t,3>{0x2000u,0,0}:std::array<uint32_t,3>{0,0x400000u,0};
    const int64_t flat=std::max<int64_t>(0,int64_t(a.cooldownMs)+localTalentCastModifier(owner,*content,probe,11));
    return uint32_t(std::max<int64_t>(0,flat*(100+localTalentCastModifier(owner,*content,probe,11,true))/100));
}
/// 4.797 the master's SPELLMOD_ALL_EFFECTS on a voidwalker's ability (flags[0] 0x2000000: Torment, Suffering,
/// Sacrifice; Demonic Brutality) as 100 + the percentage.
uint32_t petAllEffectsPct(const LocalRealmPlayer& owner,const LocalHunterPetAbility& a)const {
    if(owner.classId!=9||a.family!=16)return 100;
    LocalSpellDefinition probe;probe.id=a.spell;probe.spellFamily=5;probe.spellFamilyFlags={0x2000000u,0,0};
    return uint32_t(std::max(0,100+localTalentCastModifier(owner,*content,probe,8,true)));
}
/// 4.794 Improved Felhunter's ENERGIZE_PCT (54425) when Shadow Bite hits.
uint32_t ownerShadowBiteManaPct(const LocalRealmPlayer& owner)const {
    if(owner.classId!=9||owner.dead||!validLocalTalents(owner))return 0;
    uint32_t pct=0;
    for(auto [tid,rank]:owner.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
        localTalentPrerequisitesReady(owner,*content,*s))pct+=s->passiveShadowBiteManaPct;
    return pct;
}
/// 4.132 a POWER_HEALTH cost: the percentage of the pet's base health.
uint32_t petAbilityHealthCost(const LocalRealmPet& summon,const LocalHunterPetAbility& a)const {
    if(!a.costIsHealth)return 0;
    const auto* row=localPetLevelStats(summon.entry,summon.level);
    return row?row->health()*a.costPct/100:0;
}
/// 4.837 Seduction (Spell::prepare at the pet): its GCD at once, the cast time through the master's SPELLMOD_CASTING_TIME
/// (Improved Succubus); at completion its mana, the hit and the MOD_STUN, then the channel the succubus holds - the
/// channel ends with the aura (damage, expiry), and the aura with the channel (the pet moves, dies or is called back).
struct PetAbilityCast { uint64_t pet=0,epoch=0,target=0,targetEpoch=0; uint32_t spell=0,remainingMs=0; float x=0,y=0,z=0; bool human=false; }; // P4 pet PvP `human`: a character
std::vector<PetAbilityCast> petAbilityCasts;
struct PetChannel { uint64_t pet=0,epoch=0,owner=0,target=0,targetEpoch=0; uint32_t spell=0,remainingMs=0; float x=0,y=0,z=0; bool human=false; };
std::vector<PetChannel> petChannels;
bool petAbilityBusy(uint64_t guid)const {
    return std::any_of(petAbilityCasts.begin(),petAbilityCasts.end(),[&](const PetAbilityCast& c){return c.pet==guid;})||
           std::any_of(petChannels.begin(),petChannels.end(),[&](const PetChannel& c){return c.pet==guid;})||
           std::any_of(petHealChannels.begin(),petHealChannels.end(),[&](const PetHealChannel& c){return c.pet==guid;}); // 4.840
}
void startPetAbilityCast(LocalRealmPet& summon,const LocalRealmPlayer& owner,const LocalRealmNpc& target,const LocalHunterPetAbility& a) {
    const auto* d=content->spell(a.spell);
    if(!d||petAbilityCasts.size()>=256)return;
    if(a.gcdMs)hunterPetGcdMs[summon.guid]=a.gcdMs;
    const int64_t flat=std::max<int64_t>(0,int64_t(a.childMs)+localTalentCastModifier(owner,*content,*d,10,false));
    const auto castMs=petHeldSlowed(summon.guid,4,uint32_t(std::max<int64_t>(0,flat*(100+localTalentCastModifier(owner,*content,*d,10,true))/100))); // P4
    std::erase_if(petAbilityCasts,[&](const PetAbilityCast& c){return c.pet==summon.guid;});
    petAbilityCasts.push_back({summon.guid,summon.summonEpoch,target.guid,target.combatEpoch,a.spell,castMs,summon.x,summon.y,summon.z});
    summon.orientation=std::atan2(target.y-summon.y,target.x-summon.x);
}
void endPetChannel(const PetChannel& ch,const std::vector<LocalRealmPlayer*>* players=nullptr) {
    if(ch.human){endPetChannelAtHuman(ch,players);return;} // P4 pet PvP
    auto* n=npc(ch.target);
    if(!n||n->combatEpoch!=ch.targetEpoch)return;
    for(size_t k=0;k<n->controls.size();++k)if(n->controls[k].spellId==ch.spell&&n->controls[k].casterGuid==ch.owner) {
        if(const auto* d=content->spell(ch.spell))localDiminishingApply(*n,localDiminishingGroupForSpell(*d,false),false,authorityClockMs);
        queueControlRemoval(n->controls[k],*n);
        n->controls.erase(n->controls.begin()+ptrdiff_t(k));
        break;
    }
}
void cancelPetAbility(uint64_t guid,const std::vector<LocalRealmPlayer*>* players=nullptr) {
    std::erase_if(petAbilityCasts,[&](const PetAbilityCast& c){return c.pet==guid;});
    std::erase_if(petChannels,[&](const PetChannel& ch){if(ch.pet!=guid)return false;endPetChannel(ch,players);return true;});
    std::erase_if(petHealChannels,[&](const PetHealChannel& ch){return ch.pet==guid;}); // 4.840
}
template<class Gameplay>
void tickPetAbilityCasts(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players,const Gameplay& gameplay) {
    std::erase_if(petHealChannels,[&](PetHealChannel& ch){ // 4.840
        auto* summon=pet(ch.pet);
        if(!summon||summon->dead||!summon->health||summon->summonEpoch!=ch.epoch||distance2(summon->x,summon->y,summon->z,ch.x,ch.y,ch.z)>.01f)return true;
        for(uint32_t rest=std::min(elapsedMs,ch.remainingMs);rest;) {
            const auto step=std::min(rest,ch.tickMs);rest-=step;ch.tickMs-=step;ch.remainingMs-=step;
            if(!ch.tickMs){summon->health=uint32_t(std::min<uint64_t>(summon->maxHealth,uint64_t(summon->health)+ch.amount));ch.tickMs=ch.interval;}
        }
        return !ch.remainingMs;
    });
    std::erase_if(petChannels,[&](PetChannel& ch){
        if(ch.human) { // P4 pet PvP the channel at a character: its aura held, the succubus standing, alive and on its map
            auto* summon=pet(ch.pet);auto* p=player(ch.target,players);
            if(!p||p->dead||!petChannelHeldAtHuman(ch))return true;
            ch.remainingMs-=std::min(ch.remainingMs,elapsedMs);
            if(!summon||summon->dead||!summon->health||summon->summonEpoch!=ch.epoch||summon->mapId!=p->mapId||summon->instanceId!=p->instanceId||
               distance2(summon->x,summon->y,summon->z,ch.x,ch.y,ch.z)>.01f||!ch.remainingMs){endPetChannel(ch,&players);return true;}
            return false;
        }
        auto* summon=pet(ch.pet);auto* n=npc(ch.target);
        const bool held=n&&!n->dead&&n->combatEpoch==ch.targetEpoch&&std::any_of(n->controls.begin(),n->controls.end(),
            [&](const LocalNpcControl& a){return a.spellId==ch.spell&&a.casterGuid==ch.owner&&a.remainingMs;});
        if(!held)return true;
        ch.remainingMs-=std::min(ch.remainingMs,elapsedMs);
        const bool interrupted=!summon||summon->dead||!summon->health||summon->summonEpoch!=ch.epoch||summon->mapId!=n->mapId||
            summon->instanceId!=n->instanceId||distance2(summon->x,summon->y,summon->z,ch.x,ch.y,ch.z)>.01f;
        if(interrupted||!ch.remainingMs){endPetChannel(ch);return true;}
        return false;
    });
    std::vector<PetAbilityCast> done;
    std::erase_if(petAbilityCasts,[&](PetAbilityCast& c){
        if(c.human) { // P4 pet PvP a cast at a character its owner may attack
            auto* summon=pet(c.pet);auto* owner=summon?localPetOwner(*summon,players):nullptr;
            auto* target=summon&&owner?petHumanVictim(*summon,*owner,c.target,players):nullptr;
            if(!summon||!owner||summon->dead||summon->summonEpoch!=c.epoch||!localPetOwnerEligible(*summon,owner)||!target||target->dead||
               distance2(summon->x,summon->y,summon->z,c.x,c.y,c.z)>.01f)return true;
            c.remainingMs-=std::min(c.remainingMs,elapsedMs);
            if(c.remainingMs)return false;
            done.push_back(c);return true;
        }
        auto* summon=pet(c.pet);auto* target=npc(c.target);
        auto* owner=summon?localPetOwner(*summon,players):nullptr;
        if(!summon||!owner||summon->dead||summon->summonEpoch!=c.epoch||!localPetOwnerEligible(*summon,owner)||!target||target->dead||
           target->combatEpoch!=c.targetEpoch||!gameplay.canAttack(*owner,*target)||distance2(summon->x,summon->y,summon->z,c.x,c.y,c.z)>.01f)return true;
        c.remainingMs-=std::min(c.remainingMs,elapsedMs);
        if(c.remainingMs)return false;
        done.push_back(c);return true;
    });
    for(const auto& c:done) {
        if(c.human) {
            auto* summon=pet(c.pet);auto* owner=summon?localPetOwner(*summon,players):nullptr;
            auto* target=summon&&owner?petHumanVictim(*summon,*owner,c.target,players):nullptr;
            const auto* a=localHunterPetAbility(c.spell);const auto* d=content->spell(c.spell);
            if(summon&&owner&&target&&a&&d&&d->unsupportedReason.empty())finishPetAbilityCastAtHuman(*summon,*owner,*target,*a,*d,players);
            continue;
        }
        auto* summon=pet(c.pet);auto* target=npc(c.target);
        auto* owner=summon?localPetOwner(*summon,players):nullptr;
        const auto* a=localHunterPetAbility(c.spell);const auto* d=content->spell(c.spell);
        if(!summon||!owner||!target||!a||!d||!d->unsupportedReason.empty()||petChannels.size()>=256)continue;
        // Spell::cast's CheckCast again: the range with both reaches and the line of sight.
        const float range=float(a->rangeCm)/100.f,reach=localCreatureCombatReach(content->npc(target->entry));
        if(!localWithinCombatRange(distance2(summon->x,summon->y,summon->z,target->x,target->y,target->z),range,kLocalDefaultCombatReach,reach)||
           !localLineOfSightReady(&collision,summon->mapId,summon->x,summon->y,summon->z,target->x,target->y,target->z,reach))continue;
        const uint32_t cost=petAbilityCost(*summon,*a);
        if(summon->power<cost)continue;
        summon->power-=cost;
        if(a->cooldownMs)hunterPetCooldowns[summon->guid][a->spell]=petAbilityCooldownMs(*owner,*a);
        LocalCombatEvent event{0,summon->guid,target->guid,d->id,summon->mapId,summon->instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=7;emitCombatEvent(event,players);
        // P4 the import names no controlProfile for 6358: its MOD_STUN (petControlShape).
        auto shaped=*d;petControlShape(shaped);
        if(!castTriggeredControl(*owner,*target,shaped,players))continue;
        // Glyph of Succubus (spell_warl_seduction's apply): the held unit loses its PERIODIC_DAMAGE / _PERCENT / LEECH auras.
        if(localGlyphAuraActive(*owner,*content,56250))for(auto& dot:periodicDamage)if(dot.target==target->guid)dot.remaining=0;
        uint32_t held=0;
        for(const auto& control:target->controls)if(control.spellId==d->id&&control.casterGuid==owner->guid)held=control.remainingMs;
        if(held)petChannels.push_back({summon->guid,summon->summonEpoch,owner->guid,target->guid,target->combatEpoch,d->id,held,summon->x,summon->y,summon->z});
    }
}
/// 4.839 Blood Pact / Fel Intelligence: the demon's indefinite APPLY_AREA_AURA_PARTY once cast (by hand or by PetAI's
/// autocast of a positive spell it does not hold); every member of the warlock's party within the radius holds the
/// effect, its amount through the master's SPELLMOD_ALL_EFFECTS (Improved Imp). It goes with the pet.
struct PetPartyAura { uint64_t pet=0; uint32_t spell=0; };
std::vector<PetPartyAura> petPartyAuras;
bool petPartyAuraReady(const LocalRealmPet& summon,const LocalHunterPetAbility& a)const {
    return !summon.dead&&summon.health&&summon.spellBook.hasSpell(a.spell)&&!petHeldSilenced(summon.guid,a.spell,a.damageClass)&& // P4
        std::none_of(petPartyAuras.begin(),petPartyAuras.end(),[&](const PetPartyAura& p){return p.pet==summon.guid&&p.spell==a.spell;});
}
bool castPetPartyAura(LocalRealmPet& summon,LocalRealmPlayer& owner,const LocalHunterPetAbility& a,const std::vector<LocalRealmPlayer*>& players) {
    if(a.kind!=23||!petPartyAuraReady(summon,a)||petPartyAuras.size()>=256)return false;
    std::erase_if(petPartyAuras,[&](const PetPartyAura& p){const auto* o=localHunterPetAbility(p.spell);return p.pet==summon.guid&&o&&o->firstRank==a.firstRank;});
    petPartyAuras.push_back({summon.guid,a.spell});
    LocalCombatEvent event{0,summon.guid,summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    event.spellTypeMask=7;emitCombatEvent(event,players);
    petPartyAuraTick(summon,owner,players);
    return true;
}
void petPartyAuraTick(LocalRealmPet& summon,LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players) {
    std::erase_if(petPartyAuras,[&](const PetPartyAura& p){return p.pet==summon.guid&&(summon.dead||!summon.spellBook.hasSpell(p.spell));});
    if(summon.dead||!summon.health)return;
    for(const auto spell:summon.spellBook.autocast)
        if(const auto* a=localHunterPetAbility(spell);a&&a->kind==23&&petPartyAuraReady(summon,*a))castPetPartyAura(summon,owner,*a,players);
    petFireShieldAutocast(summon,owner,players); // 4.841
    for(const auto& held:petPartyAuras) {
        if(held.pet!=summon.guid)continue;
        const auto* a=localHunterPetAbility(held.spell);const auto* d=content->spell(held.spell);
        if(!a||!d||!d->unsupportedReason.empty())continue;
        const float radius=float(a->radiusCm)/100.f;
        const auto pct=uint16_t(std::clamp(localTalentCastModifier(owner,*content,*d,8,true),0,1000));
        for(auto* member:players) {
            if(!member||member->dead||!member->health||member->mapId!=summon.mapId||member->instanceId!=summon.instanceId)continue;
            if(member!=&owner&&(!friendlyPlayer(owner,*member)||!samePlayerParty(owner,*member)))continue;
            if(distance2(summon.x,summon.y,summon.z,member->x,member->y,member->z)>radius*radius)continue;
            LocalStatAura* aura=nullptr;
            for(auto& x:member->statAuras)if(x.spellId==d->id&&x.casterGuid==owner.guid&&x.remainingMs)aura=&x;
            if(!aura&&localApplyItemTriggeredAura(*member,*content,*d,owner.guid))
                for(auto& x:member->statAuras)if(x.spellId==d->id&&x.casterGuid==owner.guid)aura=&x;
            if(aura){aura->remainingMs=std::max(aura->remainingMs,d->durationMs);aura->effectModPct=pct;}
        }
    }
}
/// 4.840 Consume Shadows: the voidwalker's channelled PERIODIC_HEAL on itself - its value plus RealPointsPerLevel up to
/// the spell's MaxLevel, every amplitude while it stands and channels.
struct PetHealChannel { uint64_t pet=0,epoch=0; uint32_t spell=0,remainingMs=0,tickMs=0,interval=0,amount=0; float x=0,y=0,z=0; };
std::vector<PetHealChannel> petHealChannels;
bool petSelfChannelReady(const LocalRealmPet& summon,const LocalHunterPetAbility& a)const {
    if(petHeldSilenced(summon.guid,a.spell,a.damageClass))return false; // P4
    if(summon.dead||!summon.health||!summon.spellBook.hasSpell(a.spell)||summon.power<petAbilityCost(summon,a)||petAbilityBusy(summon.guid))return false;
    if(a.gcdMs)if(auto it=hunterPetGcdMs.find(summon.guid);it!=hunterPetGcdMs.end()&&it->second)return false;
    if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(a.spell))return false;
    return true;
}
bool castPetSelfChannel(LocalRealmPet& summon,const LocalRealmPlayer& owner,const LocalHunterPetAbility& a,const std::vector<LocalRealmPlayer*>& players) {
    if(a.kind!=24||!petSelfChannelReady(summon,a)||!a.dotIntervalMs||!a.durationMs||petHealChannels.size()>=256)return false;
    summon.power-=std::min(summon.power,petAbilityCost(summon,a));
    if(a.gcdMs)hunterPetGcdMs[summon.guid]=a.gcdMs;
    if(a.cooldownMs)hunterPetCooldowns[summon.guid][a.spell]=petAbilityCooldownMs(owner,a);
    const int32_t levels=std::max(0,int32_t(std::min<uint32_t>(summon.level,a.childSpell?a.childSpell:summon.level))-int32_t(a.level));
    const int32_t amount=std::max(0,a.low+int32_t(float(levels)*float(a.dotApMicro)/1e6f));
    petHealChannels.push_back({summon.guid,summon.summonEpoch,a.spell,a.durationMs,a.dotIntervalMs,a.dotIntervalMs,uint32_t(amount),summon.x,summon.y,summon.z});
    LocalCombatEvent event{0,summon.guid,summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    event.spellTypeMask=7;emitCombatEvent(event,players);
    return true;
}
/// 4.842 Phase Shift (MOD_UNATTACKABLE) / Lesser Invisibility (MOD_INVISIBILITY): the demon leaves every creature's
/// threat list (Unit::CombatStop / the creature loses sight of it) and no creature can pick it, until the aura ends -
/// cancelled by recasting, expired, or broken by its AuraInterruptFlags (melee attack, spell attack, damage taken).
struct PetHidden { uint64_t pet=0; uint32_t spell=0,remainingMs=0,interruptFlags=0; bool indefinite=false; uint32_t stealth=0; }; // 4.867 stealth: Prowl's MOD_STEALTH
std::vector<PetHidden> petHiddens;
bool petHidden(uint64_t guid)const {
    return std::any_of(petHiddens.begin(),petHiddens.end(),[&](const PetHidden& h){return h.pet==guid;});
}
/// 4.867 whether the creature cannot see the pet: unattackable or invisible, or prowling beyond WorldObject::CanDetectStealthOf
/// (inside its combat reach always; else in front within (30 + 5 x (level - 1) - stealth) x 0.3 + combat reach yards).
bool petHiddenFrom(const LocalRealmNpc& n,const LocalRealmPet& summon)const {
    for(const auto& h:petHiddens)if(h.pet==summon.guid) {
        if(!h.stealth)return true;
        const float reach=localCreatureCombatReach(content->npc(n.entry));
        const float distance=std::sqrt(distance2(n.x,n.y,n.z,summon.x,summon.y,summon.z));
        if(distance<reach)continue;
        if(!localHasInArcPi(n.x,n.y,n.orientation,summon.x,summon.y))return true;
        const int64_t detection=30+(int64_t(localNpcLevelForTarget(n,summon.level))-1)*5-int64_t(h.stealth);
        if(distance>float(detection)*0.3f+reach)return true;
    }
    return false;
}
bool petHideReady(const LocalRealmPet& summon,const LocalHunterPetAbility& a)const {
    if(petHeldSilenced(summon.guid,a.spell,a.damageClass))return false; // P4
    if(summon.dead||!summon.health||!summon.spellBook.hasSpell(a.spell)||summon.power<petAbilityCost(summon,a)||petAbilityBusy(summon.guid))return false;
    if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(a.spell))return false;
    return !std::any_of(petHiddens.begin(),petHiddens.end(),[&](const PetHidden& h){return h.pet==summon.guid&&h.spell==a.spell;});
}
bool castPetHide(LocalRealmPet& summon,const LocalRealmPlayer& owner,const LocalHunterPetAbility& a,const std::vector<LocalRealmPlayer*>& players) {
    if(a.kind!=29&&a.kind!=38)return false; // 4.867 Prowl
    // a held aura is cancelled by the same button
    if(std::any_of(petHiddens.begin(),petHiddens.end(),[&](const PetHidden& h){return h.pet==summon.guid&&h.spell==a.spell;})) {
        std::erase_if(petHiddens,[&](const PetHidden& h){return h.pet==summon.guid&&h.spell==a.spell;});return true;
    }
    if(!petHideReady(summon,a)||petHiddens.size()>=256)return false;
    summon.power-=std::min(summon.power,petAbilityCost(summon,a));
    if(a.cooldownMs)hunterPetCooldowns[summon.guid][a.spell]=petAbilityCooldownMs(owner,a);
    uint32_t duration=a.durationMs;
    if(duration) { // the master's SPELLMOD_DURATION (Improved Succubus on Lesser Invisibility)
        LocalSpellDefinition probe;probe.id=a.spell;probe.spellFamily=5;probe.spellFamilyFlags={0x40000000u,0,0};
        const int64_t flat=std::max<int64_t>(0,int64_t(duration)+localTalentCastModifier(owner,*content,probe,1,false));
        duration=uint32_t(std::clamp<int64_t>(flat*(100+localTalentCastModifier(owner,*content,probe,1,true))/100,1,3600000));
    }
    petHiddens.push_back({summon.guid,a.spell,duration,uint32_t(a.takenPct),duration==0,a.kind==38?uint32_t(std::max(0,a.low)):0u});
    if(a.kind!=38)for(auto& n:npcs) { // MOD_STEALTH keeps the threat (it is not Unit::CombatStop)
        if(std::none_of(n.threat.begin(),n.threat.end(),[&](const auto& e){return e.guid==summon.guid;}))continue;
        for(auto& e:n.threat)if(e.guid==summon.guid)e={};
        if(n.targetGuid==summon.guid){n.targetGuid=0;selectThreatTarget(n,players);}
    }
    if(summon.targetGuid&&a.low==93)summon.targetGuid=0; // the unattackable imp stops its attack
    LocalCombatEvent event{0,summon.guid,summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    event.spellTypeMask=7;emitCombatEvent(event,players);
    return true;
}
void interruptPetHidden(uint64_t guid,uint32_t flags) {
    if(!petHiddens.empty())std::erase_if(petHiddens,[&](const PetHidden& h){return h.pet==guid&&(h.interruptFlags&flags);});
}
void tickPetHidden(uint64_t guid,uint32_t elapsedMs) {
    for(auto& h:petHiddens)if(h.pet==guid&&!h.indefinite)h.remainingMs-=std::min(h.remainingMs,elapsedMs);
    std::erase_if(petHiddens,[&](const PetHidden& h){return h.pet==guid&&!h.indefinite&&!h.remainingMs;});
}
/// 4.841 Fire Shield at a friendly character (the master or a party member in range and sight); PetAI's autocast
/// keeps it on whichever of them lacks it.
bool castPetFireShield(LocalRealmPet& summon,const LocalRealmPlayer& owner,LocalRealmPlayer& target,const LocalHunterPetAbility& a,
                       const std::vector<LocalRealmPlayer*>& players) {
    if(a.kind!=27||summon.dead||!summon.health||!summon.spellBook.hasSpell(a.spell)||summon.power<petAbilityCost(summon,a)||petAbilityBusy(summon.guid))return false;
    if(petHeldSilenced(summon.guid,a.spell,a.damageClass))return false; // P4
    if(a.gcdMs)if(auto it=hunterPetGcdMs.find(summon.guid);it!=hunterPetGcdMs.end()&&it->second)return false;
    if(target.dead||!target.health||target.mapId!=summon.mapId||target.instanceId!=summon.instanceId)return false;
    if(&target!=&owner&&(!friendlyPlayer(owner,target)||!samePlayerParty(owner,target)))return false;
    const float range=float(a.rangeCm)/100.f;
    if(distance2(summon.x,summon.y,summon.z,target.x,target.y,target.z)>(range+2.f*kLocalDefaultCombatReach)*(range+2.f*kLocalDefaultCombatReach)||
       !localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,target.x,target.y,target.z,kLocalDefaultCombatReach))return false;
    const auto* d=content->spell(a.spell);
    if(!d||!d->unsupportedReason.empty())return false;
    summon.power-=std::min(summon.power,petAbilityCost(summon,a));
    if(a.gcdMs)hunterPetGcdMs[summon.guid]=a.gcdMs;
    localApplyItemTriggeredAura(target,*content,*d,owner.guid);
    LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    event.spellTypeMask=7;emitCombatEvent(event,players);
    return true;
}
void petFireShieldAutocast(LocalRealmPet& summon,const LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players) {
    for(const auto spell:summon.spellBook.autocast)if(const auto* a=localHunterPetAbility(spell);a&&a->kind==27)
        for(auto* member:players) {
            if(!member||std::any_of(member->statAuras.begin(),member->statAuras.end(),[&](const LocalStatAura& x){
                const auto* o=localHunterPetAbility(x.spellId);return x.remainingMs&&o&&o->firstRank==a->firstRank;}))continue;
            if(castPetFireShield(summon,owner,*member,*a,players))return;
        }
}
/// 4.1902 Serenity Dust 52014 (kind 47): the rank whose MOD_ATTACK_POWER_PCT is at TARGET_UNIT_TARGET_ALLY - the
/// PERIODIC_HEAL on the moth, the attack power on the friendly unit it is cast at (target null: the moth itself).
/// SpellRange 1 makes Spell::CheckRange pass; the character must be alive, on the map, in the master's party and in
/// sight. Focus, the GCD and the cooldown are spent.
bool petFriendlyAuraHeld(const LocalRealmPet& summon,const LocalRealmPlayer* target,uint32_t spell)const {
    if(target)return std::any_of(target->statAuras.begin(),target->statAuras.end(),[&](const LocalStatAura& x){return x.spellId==spell&&x.remainingMs;});
    return std::any_of(petTalentAuras.begin(),petTalentAuras.end(),[&](const PetTalentAura& t){return t.pet==summon.guid&&t.spell==spell&&t.remainingMs;});
}
bool castPetFriendlyAura(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer* target,const LocalHunterPetAbility& a,
                         const std::vector<LocalRealmPlayer*>& players) {
    if(a.kind!=47||summon.dead||!summon.health||!summon.spellBook.hasSpell(a.spell)||summon.power<petAbilityCost(summon,a)||petAbilityBusy(summon.guid))return false;
    if(petHeldSilenced(summon.guid,a.spell,a.damageClass))return false; // P4
    if(a.gcdMs)if(auto it=hunterPetGcdMs.find(summon.guid);it!=hunterPetGcdMs.end()&&it->second)return false;
    if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(a.spell))return false;
    const LocalSpellDefinition* d=nullptr;
    if(target) {
        if(target->dead||!target->health||target->mapId!=summon.mapId||target->instanceId!=summon.instanceId)return false;
        if(target!=&owner&&(!friendlyPlayer(owner,*target)||!samePlayerParty(owner,*target)))return false;
        if(!localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,target->x,target->y,target->z,kLocalDefaultCombatReach))return false;
        d=content->spell(a.spell);
        if(!d||!d->unsupportedReason.empty())return false;
    }
    summon.power-=std::min(summon.power,petAbilityCost(summon,a));
    if(a.gcdMs)hunterPetGcdMs[summon.guid]=a.gcdMs;
    if(a.cooldownMs)hunterPetCooldowns[summon.guid][a.spell]=petAbilityCooldownMs(owner,a);
    std::erase_if(petTalentAuras,[&](const PetTalentAura& t){const auto* o=localHunterPetAbility(t.spell);return t.pet==summon.guid&&o&&o->firstRank==a.firstRank;});
    petTalentAuras.push_back({summon.guid,owner.guid,a.spell,35,uint32_t(std::max(0,a.low)),a.durationMs,a.dotIntervalMs,a.dotIntervalMs,uint32_t(std::max(0,a.high-a.low))});
    if(!target&&a.takenPct>0)petTalentAuras.push_back({summon.guid,owner.guid,a.spell,16,uint32_t(a.takenPct),a.durationMs,0,0,0});
    if(target)localApplyItemTriggeredAura(*target,*content,*d,owner.guid);
    LocalCombatEvent event{0,summon.guid,target?target->guid:summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    event.spellTypeMask=7;emitCombatEvent(event,players);
    return true;
}
/// PetAI::UpdateAI's autocast of a positive spell in combat: no enemy passes Spell::CanAutoCast (CheckPetCast refuses a
/// hostile unit for TARGET_UNIT_TARGET_ALLY), so it walks m_AllySet in guid order - the master's party members on the
/// map (the master left out, PetAI::UpdateAllies), else the master, then the pet - and casts at the first that holds no
/// aura of the spell.
bool petFriendlyAuraAutocast(LocalRealmPet& summon,LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players) {
    for(const auto spell:summon.spellBook.autocast) {
        const auto* a=localHunterPetAbility(spell);
        if(!a||a->kind!=47)continue;
        std::vector<LocalRealmPlayer*> allies;
        for(auto* member:players)if(member&&member!=&owner&&member->mapId==owner.mapId&&member->instanceId==owner.instanceId&&
            friendlyPlayer(owner,*member)&&samePlayerParty(owner,*member))allies.push_back(member);
        if(allies.empty())allies.push_back(&owner);
        std::sort(allies.begin(),allies.end(),[](const LocalRealmPlayer* x,const LocalRealmPlayer* y){return x->guid<y->guid;});
        for(auto* ally:allies)if(!petFriendlyAuraHeld(summon,ally,a->spell)&&castPetFriendlyAura(summon,owner,ally,*a,players))return true;
        if(!petFriendlyAuraHeld(summon,nullptr,a->spell)&&castPetFriendlyAura(summon,owner,nullptr,*a,players))return true;
    }
    return false;
}
/// 4.841 Intercept's CheckCast: its cooldown and power, the enemy between the minimum and maximum range (both reaches)
/// and in sight.
bool petInterceptReady(const LocalRealmPet& summon,const LocalHunterPetAbility& a,const LocalRealmNpc& target)const {
    if(summon.dead||!summon.health||!summon.spellBook.hasSpell(a.spell)||summon.power<petAbilityCost(summon,a)||petAbilityBusy(summon.guid))return false;
    if(a.gcdMs)if(auto it=hunterPetGcdMs.find(summon.guid);it!=hunterPetGcdMs.end()&&it->second)return false;
    if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(a.spell))return false;
    if(target.dead||!target.health||target.mapId!=summon.mapId||target.instanceId!=summon.instanceId)return false;
    const float reach=localCreatureCombatReach(content->npc(target.entry));
    const float squared=distance2(summon.x,summon.y,summon.z,target.x,target.y,target.z);
    const float minimum=float(a.radiusCm)/100.f,maximum=float(a.rangeCm)/100.f;
    return localWithinCombatRange(squared,maximum,kLocalDefaultCombatReach,reach)&&!localWithinCombatRange(squared,minimum,kLocalDefaultCombatReach,reach)&&
        localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,target.x,target.y,target.z,reach);
}
/// 4.839 Demonic Frenzy (32850, the felguard's passive): PROC_TRIGGER_SPELL on a landed melee attack - 32851,
/// MOD_ATTACK_POWER_PCT +5 a stack, ten stacks, 10 s.
struct DemonicFrenzy { uint64_t pet=0; uint8_t stacks=0; uint32_t remainingMs=0; };
std::vector<DemonicFrenzy> demonicFrenzies;
uint8_t demonicFrenzyStacks(uint64_t guid)const {
    for(const auto& f:demonicFrenzies)if(f.pet==guid&&f.remainingMs)return f.stacks;
    return 0;
}
void demonicFrenzyHit(const LocalRealmPet& summon) {
    if(summon.entry!=17252||summon.kind!=LocalPetKind::Controlled)return;
    auto it=std::find_if(demonicFrenzies.begin(),demonicFrenzies.end(),[&](const DemonicFrenzy& f){return f.pet==summon.guid;});
    if(it==demonicFrenzies.end()){if(demonicFrenzies.size()<256)demonicFrenzies.push_back({summon.guid,1,10000});return;}
    it->stacks=it->remainingMs?uint8_t(std::min(10,it->stacks+1)):uint8_t(1);it->remainingMs=10000;
}
void demonicFrenzyTick(uint64_t guid,uint32_t elapsedMs) {
    for(auto& f:demonicFrenzies)if(f.pet==guid)f.remainingMs-=std::min(f.remainingMs,elapsedMs);
    std::erase_if(demonicFrenzies,[&](const DemonicFrenzy& f){return f.pet==guid&&!f.remainingMs;});
}
/// 4.839 a warlock's demon's weapon bonus: Guardian::UpdateAttackPowerAndDamage (the imp's strength - 10, any other
/// 2 x strength - 20), spell_warl_generic_scaling's 57 % of the master's higher fire / shadow spell power (Glyph of
/// Felguard's percentage of the whole on the felguard), Demonic Frenzy's TOTAL_PCT, then UpdateDamagePhysical's AP / 14
/// x the attack time.
uint32_t demonWeaponBonus(const LocalRealmPet& summon,const LocalRealmPlayer& owner)const {
    static constexpr uint32_t entries[5]={416,1860,1863,417,17252};
    if(summon.kind!=LocalPetKind::Controlled||owner.classId!=9||std::find(std::begin(entries),std::end(entries),summon.entry)==std::end(entries))return 0;
    const auto* row=localPetLevelStats(summon.entry,summon.level);if(!row)return 0;
    const float strength=float(row->stat(0));
    const float base=summon.entry==416?strength-10.f:2.f*strength-20.f;
    const int32_t sp=std::max(localPlayerSpellPower(owner,*content,false,4u),localPlayerSpellPower(owner,*content,false,32u));
    const float inherited=float(int32_t(float(std::max(0,sp))*57.f/100.f))+petTalentApFlat(summon.guid); // P13 an item's MOD_ATTACK_POWER at the demon (23720): TOTAL_VALUE too
    const float pct=1.f+float(demonicFrenzyStacks(summon.guid))*5.f/100.f;
    float glyph=0.f;
    if(summon.entry==17252)forEachLocalGlyphPassive(owner,*content,[&](const LocalSpellDefinition& g){if(g.id==kLocalGlyphOfFelguardSpell)glyph=float(g.glyphDummyAmount);});
    const float glyphBonus=float(int32_t((base+inherited)*pct*glyph/100.f));
    const float ap=std::max(0.f,(base+inherited+glyphBonus)*pct);
    return uint32_t(std::clamp(ap/14.f*float(summon.attackPeriodMs)/1000.f,0.f,1000000.f));
}
/// 4.132 Sacrifice's SCHOOL_ABSORB on the warlock: what it still absorbs.
struct SacrificeShield { uint64_t owner=0; uint32_t spell=0,remaining=0,remainingMs=0; };
std::vector<SacrificeShield> sacrificeShields;
uint32_t absorbSacrifice(const LocalRealmPlayer& p,uint32_t damage) {
    for(auto& s:sacrificeShields)if(s.owner==p.guid&&damage) {
        const auto absorbed=std::min(damage,s.remaining);s.remaining-=absorbed;damage-=absorbed;
        if(!s.remaining)s.remainingMs=0;
    }
    return damage;
}
void tickSacrificeShields(uint32_t elapsedMs) {
    for(auto& s:sacrificeShields)s.remainingMs-=std::min(s.remainingMs,elapsedMs);
    std::erase_if(sacrificeShields,[](const SacrificeShield& s){return !s.remainingMs;});
}
/// Whether the pet can use this ability at the target now.
/// 4.126 the pet's PERIODIC_DAMAGE on a creature, and its own
/// MOD_DAMAGE_PERCENT_TAKEN (Cower, Shell Shield).
struct PetDot { uint64_t pet=0,target=0,targetEpoch=0; uint32_t spell=0,amount=0,interval=0,tickMs=0,remainingMs=0,school=1; };
std::vector<PetDot> petDots;
struct PetTakenBuff { uint64_t pet=0; uint32_t spell=0,remainingMs=0; int32_t pct=0; };
std::vector<PetTakenBuff> petTakenBuffs;
uint32_t petTakenAfterBuffs(uint64_t guid,uint32_t damage)const {
    for(const auto& b:petTakenBuffs)if(b.pet==guid)damage=uint32_t(std::max<int64_t>(0,int64_t(damage)*(100+b.pct)/100));
    return damage;
}
void tickPetDots(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& b:petTakenBuffs)b.remainingMs-=std::min(b.remainingMs,elapsedMs);
    std::erase_if(petTakenBuffs,[](const PetTakenBuff& b){return !b.remainingMs;});
    if(!petHumanDots.empty())tickPetHumanDots(elapsedMs,players); // P4 pet PvP
    std::vector<PetDot> due;
    for(auto& dot:petDots) {
        for(uint32_t rest=std::min(elapsedMs,dot.remainingMs);rest;) {
            const auto step=std::min(rest,dot.tickMs);rest-=step;dot.tickMs-=step;dot.remainingMs-=step;
            if(!dot.tickMs){due.push_back(dot);dot.tickMs=dot.interval;}
        }
    }
    std::erase_if(petDots,[](const PetDot& d){return !d.remainingMs;});
    for(const auto& tick:due) {
        auto* summon=pet(tick.pet);auto* target=npc(tick.target);
        auto* owner=summon?localPetOwner(*summon,players):nullptr;
        if(!summon||!owner||!target||target->dead||target->combatEpoch!=tick.targetEpoch)continue;
        // Periodic damage ignores armour, never misses and never crits here.
        damageNpcByPet(*target,*summon,*owner,tick.amount,players,LocalMeleeOutcome::Hit,0,tick.spell,true);
    }
}
/// P4 the abilities whose targets are the pet itself, its master or the enemies around it (TARGET_UNIT_CASTER / _SRC_AREA_ENEMY):
/// 6 Cower / Shell Shield, 8 Suffering, 10 Sacrifice, 12 Thunderstomp, 13 Last Stand, 14-17 Lick Your Wounds, Roar of Recovery,
/// Call of the Wild, Rabid, 32 Furious Howl, 34 Bad Attitude, 35 Serenity Dust, 36 Dust Cloud, 42 Dash / Dive, 44 Bullheaded.
/// Pet::HandlePetActionHelper casts them whatever the victim - a creature or a character.
static bool petSelfOrAreaKind(uint32_t kind) {
    return kind==6||kind==8||kind==10||kind==12||kind==13||(kind>=14&&kind<=17)||kind==32||kind==34||kind==35||kind==36||kind==42||kind==44;
}
/// Their readiness without the victim: the cooldown, the power or health they cost, the GCD, not while the aura holds, and the
/// autocast heuristics (Lick Your Wounds below half health, Serenity Dust below 80 %, Last Stand below 30 %).
bool petSelfAbilityReady(const LocalRealmPet& summon,const LocalHunterPetAbility& a)const {
    if(summon.dead||!summon.spellBook.hasSpell(a.spell))return false;
    if(petHeldSilenced(summon.guid,a.spell,a.damageClass))return false; // P4 a reflected Spell Lock's 24259
    if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(a.spell))return false;
    if((a.kind>=14&&a.kind<=17)||a.kind==32||a.kind==34||a.kind==35||a.kind==42||a.kind==44) { // 4.386 a timed talent aura, not while it holds
        if(a.kind==35&&uint64_t(summon.health)*10>=uint64_t(summon.maxHealth)*8)return false;
        if(a.kind>=32&&summon.power<petAbilityCost(summon,a))return false; // 4.844 Furious Howl's focus
        if(std::any_of(petTalentAuras.begin(),petTalentAuras.end(),[&](const PetTalentAura& t){return t.pet==summon.guid&&t.spell==a.spell;}))return false;
        return a.kind!=14||uint64_t(summon.health)*2<summon.maxHealth;
    }
    if(a.kind==10)return summon.health>petAbilityHealthCost(summon,a); // 4.132 Sacrifice
    if(summon.power<petAbilityCost(summon,a))return false;
    if(a.kind==6)return std::none_of(petTakenBuffs.begin(),petTakenBuffs.end(),[&](const PetTakenBuff& b){return b.pet==summon.guid&&b.spell==a.spell;});
    if(a.gcdMs)if(auto it=hunterPetGcdMs.find(summon.guid);it!=hunterPetGcdMs.end()&&it->second)return false; // 8, 12, 13, 36
    return a.kind!=13||uint64_t(summon.health)*100<uint64_t(summon.maxHealth)*30; // 4.384 Last Stand
}
bool hunterPetAbilityReady(const LocalRealmPet& summon,const LocalHunterPetAbility& a,const LocalRealmNpc& target,bool inMelee)const {
    if(petHeldSilenced(summon.guid,a.spell,a.damageClass))return false; // P4 a reflected Spell Lock's 24259 (SPELL_FAILED_SILENCED)
    if(a.kind==23)return petPartyAuraReady(summon,a); // 4.839 no enemy involved
    if(a.kind==24)return petSelfChannelReady(summon,a); // 4.840 on itself
    if(a.kind==27)return false; // 4.841 a friendly unit's: castPetFireShield
    if(a.kind==29||a.kind==38)return petHideReady(summon,a); // 4.842 on itself (4.867 Prowl)
    if(a.kind==28)return petInterceptReady(summon,a,target); // 4.841 its own range band
    if(a.kind==31&&a.high<=0&&(target.dead||!target.npcCastingSpellId))return false; // 4.844 Pummel: only at a cast to interrupt
    if(a.kind==26) { // 4.840 Devour Magic: SPELL_FAILED_NOTHING_TO_DISPEL without a magic aura to take
        LocalSpellDefinition devour;devour.id=a.spell;devour.dispelTypes[0]=1;devour.dispelCounts[0]=1;
        if(!npcDispellableBuffCount(target,devour))return false;
    }
    if(a.kind==41)return false; // 4.899 Carrion Feeder names no enemy: castPetCarrionFeeder
    if(a.kind==45||a.kind==46)return false; // 4.922 at an ally: castPetAllyTalent
    if(a.kind==47)return false; // 4.1902 at a friendly unit: castPetFriendlyAura
    if(a.kind==43) { // 4.922 Charge / Swoop: SpellRange 95 (8-25 yd), line of sight
        if(summon.dead||!summon.spellBook.hasSpell(a.spell)||summon.power<petAbilityCost(summon,a)||target.dead||!target.health)return false;
        if(a.gcdMs)if(auto it=hunterPetGcdMs.find(summon.guid);it!=hunterPetGcdMs.end()&&it->second)return false;
        if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(a.spell))return false;
        const float squared=distance2(summon.x,summon.y,summon.z,target.x,target.y,target.z);
        const float reach=kLocalDefaultCombatReach+localCreatureCombatReach(content->npc(target.entry));
        const float low=float(a.radiusCm)/100.f,high=float(a.rangeCm)/100.f+reach;
        if(squared<low*low||squared>high*high)return false;
        return localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,target.x,target.y,target.z,localCreatureCombatReach(content->npc(target.entry)));
    }
    if(petSelfOrAreaKind(a.kind)) { // P4 the pet's own and area abilities (petSelfAbilityReady); Thunderstomp reaches the enemy
        if(!petSelfAbilityReady(summon,a))return false;
        if(a.kind==12) { // P4 Thunderstomp's RangeIndex 2 (Combat Range, melee): its target within the pet's melee reach
            if(target.dead||!localWithinMeleeRange(distance2(summon.x,summon.y,summon.z,target.x,target.y,target.z),kLocalDefaultCombatReach,
                                                   localCreatureCombatReach(content->npc(target.entry))))return false;
        }
        return !target.dead;
    }
    if(a.kind==11&&target.targetGuid==summon.guid)return false; // Taunt only a creature fighting someone else
    if(a.kind==40&&!petWolverineReady(summon,target))return false; // 4.898 Wolverine Bite: the combo point of a critical hit
    // Seduction: TargetCreatureType humanoid, and not while the succubus casts or channels.
    if(a.kind==22&&(petAbilityBusy(summon.guid)||localNpcCreatureType(target.entry)!=7))return false;
    // a ranged special (Lightning Breath: 20 yd) reaches past melee:
    // the range plus both combat reaches, and line of sight.
    if(a.rangeCm>500) {
        const float range=float(a.rangeCm)/100.f;
        const float squared=distance2(summon.x,summon.y,summon.z,target.x,target.y,target.z);
        inMelee=localWithinCombatRange(squared,range,kLocalDefaultCombatReach,localCreatureCombatReach(content->npc(target.entry)))&&
            localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,target.x,target.y,target.z,localCreatureCombatReach(content->npc(target.entry)));
    }
    if(summon.dead||!summon.spellBook.hasSpell(a.spell)||summon.power<petAbilityCost(summon,a)||!inMelee)return false;
    if(a.gcdMs)if(auto it=hunterPetGcdMs.find(summon.guid);it!=hunterPetGcdMs.end()&&it->second)return false;
    if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(a.spell))return false;
    return !target.dead&&target.health;
}
/// The pet's attack power and spell power for its ability's SpellDamageBonusDone: ap_bonus x attack power, direct_bonus x
/// the pet's spell power (4.125 spell_hun_generic_scaling: 12.87 % of the owner's RAP; 4.129 spell_warl_generic_scaling:
/// 15 % of the warlock's spell power).
std::pair<float,float> petAbilityPower(const LocalRealmPet& summon,const LocalRealmPlayer& owner,const LocalHunterPetAbility& a) {
    const bool hunter=localHunterPet(summon);
    const auto* row=localPetLevelStats(hunter?kLocalHunterPetStatsEntry:summon.entry,summon.level);
    const float ap=((row?std::max(0.f,2.f*float(row->stat(0))-20.f):0.f)+(hunter?hunterPetOwnerAp(owner,&summon):0.f)+petTalentApFlat(summon.guid))*(1.f+float(petTalentApPct(summon.guid))/100.f); // 4.386 (4.388 Wild Hunt)
    const float spellPower=(hunter?localRangedAttackPower(owner,*content)*kLocalHunterPetSpellPowerPct*(1.f+float(petWildHunt(summon).second)/100.f)/100.f:
        float(std::max(0,localWardEquipmentSpellPower(owner,*content)))*0.15f)+petItemSpellDamage(summon.guid,a.schoolMask); // P13 23720's MOD_DAMAGE_DONE
    return {ap,spellPower};
}
/// The ability's roll with its bonuses and Kill Command's stacks (one spent by a hit that `lands`).
float petAbilityRoll(const LocalRealmPlayer& owner,const LocalHunterPetAbility& a,float ap,float spellPower,bool lands) {
    float damage=float(a.low+int32_t(meleeRoll(uint32_t(std::max(0,a.high-a.low)))))+ap*float(a.apBonusMicro)/1e6f+spellPower*float(a.spBonusMicro)/1e6f;
    for(auto& kc:killCommands)if(kc.owner==owner.guid&&kc.stacks) {
        damage*=1.f+float(kLocalKillCommandPctPerStack*kc.stacks)/100.f;
        if(lands)--kc.stacks;
    }
    std::erase_if(killCommands,[](const KillCommand& kc){return !kc.stacks;});
    return damage;
}
/// The ability lands: a basic attack's SCHOOL_DAMAGE (base roll + ap_bonus x the
/// pet's attack power, Kill Command's stacks, a melee-class hit table, x2 on a
/// critical), Growl's THREAT. Focus, the cooldown and the GCD are spent.
/// P4 the pet's own abilities (petSelfOrAreaKind's self kinds), whatever its victim: the aura on the pet or its master and the
/// cast event; false for another kind. Power, cooldown and GCD are spent by the caller (useHunterPetAbility's and
/// useHunterPetAbilityAtHuman's common head).
bool usePetSelfAbility(LocalRealmPet& summon,LocalRealmPlayer& owner,const LocalHunterPetAbility& a,const std::vector<LocalRealmPlayer*>& players) {
    // Bad Attitude: the DAMAGE_SHIELD on the pet; Serenity Dust: PERIODIC_HEAL and MOD_ATTACK_POWER_PCT on it.
    if(a.kind==34||a.kind==35) {
        std::erase_if(petTalentAuras,[&](const PetTalentAura& t){const auto* o=localHunterPetAbility(t.spell);return t.pet==summon.guid&&o&&o->firstRank==a.firstRank;});
        const uint32_t range=uint32_t(std::max(0,a.high-a.low));
        petTalentAuras.push_back({summon.guid,owner.guid,a.spell,a.kind,uint32_t(std::max(0,a.low)),a.durationMs,a.kind==35?a.dotIntervalMs:0u,a.kind==35?a.dotIntervalMs:0u,range});
        if(a.kind==35&&a.takenPct>0)petTalentAuras.push_back({summon.guid,owner.guid,a.spell,16,uint32_t(a.takenPct),a.durationMs,0,0,0});
        LocalCombatEvent event{0,summon.guid,summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return true;
    }
    if(a.kind==32) { // 4.844 Furious Howl: the pet's own MOD_ATTACK_POWER, and the master's when within the radius
        std::erase_if(petTalentAuras,[&](const PetTalentAura& t){const auto* o=localHunterPetAbility(t.spell);return t.pet==summon.guid&&o&&o->firstRank==a.firstRank;});
        petTalentAuras.push_back({summon.guid,owner.guid,a.spell,a.kind,uint32_t(std::max(0,a.low)),a.durationMs,0,0,0});
        const float radius=float(a.radiusCm)/100.f;
        if(const auto* d=content->spell(a.spell);d&&d->unsupportedReason.empty()&&!owner.dead&&owner.health&&owner.mapId==summon.mapId&&
           owner.instanceId==summon.instanceId&&distance2(summon.x,summon.y,summon.z,owner.x,owner.y,owner.z)<=radius*radius) {
            localApplyItemTriggeredAura(owner,*content,*d,owner.guid);
        }
        LocalCombatEvent event{0,summon.guid,summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return true;
    }
    // Dash / Dive: the pet's speed aura. Bullheaded: the loss-of-control and movement-impairing auras the pet holds
    // end, then 63896's MOD_DAMAGE_PERCENT_TAKEN.
    if(a.kind==42||a.kind==44) {
        std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.spell==a.spell;});
        petTalentAuras.push_back({summon.guid,owner.guid,a.spell,a.kind,uint32_t(std::max(0,a.low)),a.durationMs,0,0,0});
        if(a.kind==44)petBullheadedDispel(summon);
        // Mobility (Ferocity 53483/53485, Cunning 53554/53555): the pet's ADD_FLAT_MODIFIER SPELLMOD_COOLDOWN -8/-16 s on
        // flags[1] 0x20000000 (Dash, Dive).
        if(a.kind==42)if(const uint32_t cut=(summon.spellBook.hasSpell(53485)||summon.spellBook.hasSpell(53555))?16000:
                                            (summon.spellBook.hasSpell(53483)||summon.spellBook.hasSpell(53554))?8000:0)
            if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end())
                if(auto cd=it->second.find(a.spell);cd!=it->second.end())cd->second-=std::min(cd->second,cut);
        LocalCombatEvent event{0,summon.guid,summon.guid,a.kind==44?a.childSpell:a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return true;
    }
    if(a.kind>=14&&a.kind<=17) { // 4.386
        std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.spell==a.spell;});
        petTalentAuras.push_back({summon.guid,owner.guid,a.spell,a.kind,uint32_t(std::max(0,a.low)),a.durationMs,a.dotIntervalMs,a.dotIntervalMs,0});
        if(a.kind==16)petPartyAura(summon,owner,53434,0,players); // 4.897 Call of the Wild on the master and the party
        LocalCombatEvent event{0,summon.guid,a.kind==15?owner.guid:summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return true;
    }
    // Last Stand: 53479's MOD_INCREASE_HEALTH of 30 % of the pet's maximum
    // health (the health comes with it) until the aura ends.
    if(a.kind==13) {
        const uint32_t bonus=uint32_t(uint64_t(summon.maxHealth)*uint32_t(std::max(0,a.low))/100);
        std::erase_if(petLastStands,[&](const PetLastStand& s){return s.pet==summon.guid;});
        petLastStands.push_back({summon.guid,bonus,a.durationMs});
        summon.maxHealth+=bonus;summon.health+=bonus;
        LocalCombatEvent event{0,summon.guid,summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return true;
    }
    // Sacrifice: the pet pays its health, its master holds the absorb
    // for the aura's duration (a recast replaces it).
    if(a.kind==10) {
        summon.health-=std::min(summon.health-1,petAbilityHealthCost(summon,a));
        std::erase_if(sacrificeShields,[&](const SacrificeShield& s){return s.owner==owner.guid;});
        sacrificeShields.push_back({owner.guid,a.spell,uint32_t(uint64_t(std::max(0,a.low))*petAllEffectsPct(owner,a)/100),a.durationMs}); // 4.797
        LocalCombatEvent event{0,summon.guid,owner.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return true;
    }
    if(a.kind==6) {
        std::erase_if(petTakenBuffs,[&](const PetTakenBuff& b){return b.pet==summon.guid&&b.spell==a.spell;});
        petTakenBuffs.push_back({summon.guid,a.spell,a.durationMs,a.takenPct});
        LocalCombatEvent event{0,summon.guid,summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return true;
    }
    return false;
}
/// P4 the pet's area abilities around it (TARGET_UNIT_SRC_AREA_ENEMY): the creatures as before (`victim`, the creature it was
/// used at, null at a character) and the characters its master may attack inside the radius (guardianAreaHumans) -
/// Suffering 5-7's MOD_HIT_CHANCE (its THREAT has no list at a character), Thunderstomp's magic-class SCHOOL_DAMAGE,
/// Dust Cloud's 54404. P4 Thunderstomp 63900 is TARGET_DEST_TARGET_ENEMY + TARGET_UNIT_DEST_AREA_ENEMY: its area is centred on the
/// enemy it is used at (`victim`, or the character `humanVictim`), not on the pet.
void usePetAreaAbility(LocalRealmPet& summon,LocalRealmPlayer& owner,const LocalHunterPetAbility& a,LocalRealmNpc* victim,const std::vector<LocalRealmPlayer*>& players,
                       const LocalRealmPlayer* humanVictim=nullptr) {
    // Thunderstomp: a magic-class SCHOOL_DAMAGE roll at every enemy
    // fighting the pet or its owner within the radius around its target (P4).
    if(a.kind==12) {
        const float radius=float(a.radiusCm)/100.f;
        const std::array<float,3> centre=victim?std::array<float,3>{victim->x,victim->y,victim->z}:
            humanVictim?std::array<float,3>{humanVictim->x,humanVictim->y,humanVictim->z}:std::array<float,3>{summon.x,summon.y,summon.z};
        const auto* row=localPetLevelStats(kLocalHunterPetStatsEntry,summon.level);
        const float ap=((row?std::max(0.f,2.f*float(row->stat(0))-20.f):0.f)+hunterPetOwnerAp(owner,&summon)+petTalentApFlat(summon.guid))*(1.f+float(petTalentApPct(summon.guid))/100.f);
        const float spellPower=localRangedAttackPower(owner,*content)*kLocalHunterPetSpellPowerPct*(1.f+float(petWildHunt(summon).second)/100.f)/100.f;
        const auto talents=localPetTalentMods(summon.spellBook);
        for(auto& n:npcs) {
            if(n.dead||!n.health||n.mapId!=summon.mapId||n.instanceId!=summon.instanceId)continue;
            if(distance2(centre[0],centre[1],centre[2],n.x,n.y,n.z)>radius*radius)continue;
            if(&n!=victim&&std::none_of(n.threat.begin(),n.threat.end(),[&](const auto& e){return e.guid==summon.guid||e.guid==owner.guid;}))continue;
            const int difference=int(n.level)-int(summon.level);
            const int hit=difference<3?96-difference:94-(difference-2)*11;
            auto outcome=LocalMeleeOutcome::Hit;
            if(meleeRoll()+1<uint32_t(10000-std::clamp(hit*100,100,10000)))outcome=LocalMeleeOutcome::Miss;
            else if(meleeRoll()<500u+uint32_t(std::max(0,petSpecialCrit(summon.guid)))*100u)outcome=LocalMeleeOutcome::Critical; // 4.793 Ferocity (4.805 Cobra Strikes)
            if(const auto* definition=content->npc(n.entry);definition&&(definition->immuneSchoolMask&a.schoolMask))outcome=LocalMeleeOutcome::Immune;
            float damage=float(a.low+int32_t(meleeRoll(uint32_t(std::max(0,a.high-a.low)))))+ap*float(a.apBonusMicro)/1e6f+spellPower*float(a.spBonusMicro)/1e6f;
            if(outcome==LocalMeleeOutcome::Critical)damage*=1.5f;
            uint32_t raw=localOutcomeNullifiesDamage(outcome)?0:uint32_t(std::clamp(damage,0.f,1000000.f));
            if(!petWraths.empty())raw=petDamageDoneAfterWrath(summon.guid,raw);
            raw=petTalentDamageDone(summon,n,raw);
            damageNpcByPet(n,summon,owner,raw,players,outcome,0,a.spell,true);
            if(outcome==LocalMeleeOutcome::Critical&&raw){petFrenzyCrit(summon,n.guid);petInvigoration(summon,owner);petCobraStrikesDrop(summon.guid);} // 4.800, 4.804, 4.805
        }
        // P4 the characters inside: MagicSpellHitResult at a character (petHumanMagicHit), the critical less resilience, then
        // petSpellDamageHuman's area arm (CalculateAOEDamageReduction, ApplyResilience).
        LocalSpellDefinition fallback;fallback.id=a.spell;fallback.schoolMask=a.schoolMask;fallback.sourceDamageClass=1;fallback.areaKind=1;
        const auto* found=content->spell(a.spell);const auto& spell=found?*found:fallback;
        for(auto* v:guardianAreaHumans(summon,owner,radius,players,&centre)) {
            auto outcome=petHumanMagicHit(summon,owner,*v,spell,false);
            const float critical=5.f+float(std::max(0,petSpecialCrit(summon.guid)))-humanResilienceBonus(*v,2).value_or(0.f);
            if(outcome==LocalMeleeOutcome::Hit&&critical>0&&meleeRoll()<uint32_t(std::clamp(critical,0.f,100.f)*100))outcome=LocalMeleeOutcome::Critical;
            float damage=float(a.low+int32_t(meleeRoll(uint32_t(std::max(0,a.high-a.low)))))+ap*float(a.apBonusMicro)/1e6f+spellPower*float(a.spBonusMicro)/1e6f;
            if(outcome==LocalMeleeOutcome::Critical)damage*=1.5f;
            uint32_t raw=localOutcomeNullifiesDamage(outcome)?0:uint32_t(std::clamp(damage,0.f,1000000.f));
            if(!petWraths.empty())raw=petDamageDoneAfterWrath(summon.guid,raw);
            raw=petTalentDamageDone(summon,*v,raw);
            petSpellDamageHuman(summon,owner,*v,spell,raw,outcome,players,true);
            if(petHumanOutcome==LocalMeleeOutcome::Critical&&raw){petFrenzyCrit(summon,v->guid);petInvigoration(summon,owner);petCobraStrikesDrop(summon.guid);}
        }
        return;
    }
    // Suffering: THREAT on every creature fighting the pet or its owner
    // within the radius around the pet.
    if(a.kind==8) {
        const float radius=float(a.radiusCm)/100.f;
        for(auto& n:npcs) {
            if(n.dead||!n.health||n.mapId!=summon.mapId||n.instanceId!=summon.instanceId)continue;
            if(distance2(summon.x,summon.y,summon.z,n.x,n.y,n.z)>radius*radius)continue;
            if(std::none_of(n.threat.begin(),n.threat.end(),[&](const auto& e){return e.guid==summon.guid||e.guid==owner.guid;}))continue;
            addThreat(n,summon.guid,uint64_t(std::max(0,a.threat))*1000*uint64_t(petAllEffectsPct(owner,a))/100);selectThreatTarget(n,players); // 4.797
            if(const auto* d=content->spell(a.spell);d&&d->unsupportedReason.empty()&&d->debuffHitChancePct) // 4.845 Suffering 5-7
                if(const auto* def=content->npc(n.entry);!def||!localNpcImmuneToSpell(*def,n,*d,false))applyCharacterDebuff(owner,n,*d,0,d->durationMs);
        }
        // P4 the characters inside: EffectThreat returns (!CanHaveThreatList); ranks 5-7's MOD_HIT_CHANCE holds (petAuraAtHuman).
        if(const auto* d=content->spell(a.spell);d&&d->unsupportedReason.empty()&&d->debuffHitChancePct)
            for(auto* v:guardianAreaHumans(summon,owner,radius,players))petAuraAtHuman(owner,*v,*d,d->durationMs,petSpellHitAtHuman(summon,owner,*v,*d),players);
        LocalCombatEvent event{0,summon.guid,summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return;
    }
    // Dust Cloud: 54404 (triggered) at every enemy within its radius of the pet, unless its template is immune.
    if(a.kind==36) {
        const float radius=float(a.radiusCm)/100.f;
        if(const auto* d=content->spell(a.childSpell);d&&d->unsupportedReason.empty()&&d->debuffHitChancePct)
            for(auto& n:npcs) {
                if(n.dead||!n.health||n.mapId!=summon.mapId||n.instanceId!=summon.instanceId||!npcAttackableBy(owner,n))continue;
                if(distance2(summon.x,summon.y,summon.z,n.x,n.y,n.z)>radius*radius)continue;
                if(const auto* def=content->npc(n.entry);def&&localNpcImmuneToSpell(*def,n,*d,false))continue;
                applyCharacterDebuff(owner,n,*d,0,d->durationMs);addThreat(n,summon.guid,1);
            }
        if(const auto* d=content->spell(a.childSpell);d&&d->unsupportedReason.empty()&&d->debuffHitChancePct) // P4 and the characters
            for(auto* v:guardianAreaHumans(summon,owner,radius,players))petAuraAtHuman(owner,*v,*d,d->durationMs,petSpellHitAtHuman(summon,owner,*v,*d),players,true);
        LocalCombatEvent event{0,summon.guid,summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return;
    }
}
void useHunterPetAbility(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc& target,const LocalHunterPetAbility& a,
                         const std::vector<LocalRealmPlayer*>& players) {
    if(a.kind==22){startPetAbilityCast(summon,owner,target,a);return;} // 4.837 its power is taken when the cast completes
    if(a.kind==23){castPetPartyAura(summon,owner,a,players);return;} // 4.839
    if(a.kind==24){castPetSelfChannel(summon,owner,a,players);return;} // 4.840
    if(a.kind==27){castPetFireShield(summon,owner,owner,a,players);return;} // 4.841
    if(a.kind==47){castPetFriendlyAura(summon,owner,&owner,a,players);return;} // 4.1902
    if(a.kind==29||a.kind==38){castPetHide(summon,owner,a,players);return;} // 4.842 (4.867 Prowl)
    interruptPetHidden(summon.guid,kLocalAuraInterruptSpellAttack); // 4.842 the ability at the enemy
    if(a.kind==40)petWolverineWindow.erase(summon.guid); // 4.898 the finishing move spends the combo point
    summon.power-=std::min(summon.power,petAbilityCost(summon,a));
    // Owl's Focus: a held charge is spent; a new one may proc.
    petOwlsFocus.erase(summon.guid);
    if(const uint32_t owl=summon.spellBook.hasSpell(53516)?30:summon.spellBook.hasSpell(53514)?15:0;owl&&meleeRoll(99)<owl)petOwlsFocus.insert(summon.guid);
    if(a.gcdMs)hunterPetGcdMs[summon.guid]=a.gcdMs;
    if(a.cooldownMs)hunterPetCooldowns[summon.guid][a.spell]=petAbilityCooldownMs(owner,a); // 4.794
    summon.orientation=std::atan2(target.y-summon.y,target.x-summon.x);
    if(usePetSelfAbility(summon,owner,a,players))return; // P4 the pet's own abilities (petSelfOrAreaKind)
    if(a.kind==8||a.kind==12||a.kind==36){usePetAreaAbility(summon,owner,a,&target,players);return;} // P4 and its area ones
    // Intercept: Spell::EffectCharge to the enemy (the felguard closes in at once), then its TRIGGER_SPELL - one melee
    // roll for the whole spell: SCHOOL_DAMAGE of its value and the MOD_STUN.
    if(a.kind==28) {
        const float reach=localCreatureCombatReach(content->npc(target.entry));
        const float angle=std::atan2(summon.y-target.y,summon.x-target.x);
        summon.x=target.x+std::cos(angle)*reach;summon.y=target.y+std::sin(angle)*reach;summon.z=target.z;
        summon.orientation=std::atan2(target.y-summon.y,target.x-summon.x);
        summon.targetGuid=target.guid;
        const auto* child=content->spell(a.childSpell);
        if(!child||!child->unsupportedReason.empty())return;
        LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        if(const auto* def=content->npc(target.entry);def&&localNpcImmuneToSpell(*def,target,*child,false)) {
            damageNpcByPet(target,summon,owner,0,players,LocalMeleeOutcome::Immune,0,child->id);return;
        }
        auto outcome=localRollPetMelee(summon,target,meleeRoll());
        if(outcome==LocalMeleeOutcome::Glancing||outcome==LocalMeleeOutcome::Crushing)outcome=LocalMeleeOutcome::Hit;
        uint32_t raw=localOutcomeNullifiesDamage(outcome)?0:uint32_t(std::max(0,a.low));
        if(outcome==LocalMeleeOutcome::Critical)raw*=2;
        raw=petTalentDamageDone(summon,target,raw);
        damageNpcByPet(target,summon,owner,raw,players,outcome,outcome==LocalMeleeOutcome::Block?localCreatureBlockValue(target):0,child->id);
        if(!target.dead&&!localOutcomeNullifiesDamage(outcome)&&!localMeleeAvoided(outcome))castTriggeredControl(owner,target,*child,players,true,true);
        return;
    }
    // Soothing Kiss: Spell::EffectThreat below zero (ThreatMgr::AddThreat, never under none); rank 5's
    // MOD_MELEE_HASTE at the enemy for its duration.
    if(a.kind==25) {
        for(auto& e:target.threat)if(e.guid==summon.guid)e.amount=uint64_t(std::max<int64_t>(0,int64_t(e.amount)+int64_t(a.low)*1000));
        if(a.threat&&a.durationMs) {
            LocalSpellDefinition aura;aura.id=a.spell;aura.spellFamily=5;aura.spellFamilyFlags={0x40000000u,0,0};
            aura.debuffMeleeHastePct=a.threat;aura.debuffHasteSlot=1;aura.durationMs=a.durationMs;
            applyCharacterDebuff(owner,target,aura,0,a.durationMs);
        }
        selectThreatTarget(target,players);
        LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return;
    }
    // Devour Magic: Spell::EffectDispel of one magic aura the enemy holds, then on success 19658 at the felhunter
    // with EFFECT_1's value (and, with Glyph of Felhunter, at its master).
    if(a.kind==26) {
        LocalSpellDefinition devour;devour.id=a.spell;devour.dispelTypes[0]=1;devour.dispelCounts[0]=1;
        const auto before=npcDispellableBuffCount(target,devour);
        dispelNpcBuffs(owner,target,devour);
        if(npcDispellableBuffCount(target,devour)<before&&a.low>0) {
            summon.health=uint32_t(std::min<uint64_t>(summon.maxHealth,uint64_t(summon.health)+uint64_t(a.low)));
            bool glyph=false;forEachLocalGlyphPassive(owner,*content,[&](const LocalSpellDefinition& g){if(g.id==kLocalGlyphOfFelhunterSpell)glyph=true;});
            if(glyph&&!owner.dead&&owner.health)owner.health=uint32_t(std::min<uint64_t>(owner.maxHealth,uint64_t(owner.health)+uint64_t(a.low)));
        }
        LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return;
    }
    // Charge / Swoop: Spell::EffectCharge to the enemy, 53148's MOD_ROOT on it, and the pet's MOD_ATTACK_POWER_PCT
    // whose one charge its next melee attack spends (petChargeSwing).
    if(a.kind==43) {
        const float reach=localCreatureCombatReach(content->npc(target.entry));
        const float angle=std::atan2(summon.y-target.y,summon.x-target.x);
        summon.x=target.x+std::cos(angle)*reach;summon.y=target.y+std::sin(angle)*reach;summon.z=target.z;
        summon.orientation=std::atan2(target.y-summon.y,target.x-summon.x);
        summon.targetGuid=target.guid;
        std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.kind==43;});
        petTalentAuras.push_back({summon.guid,owner.guid,a.spell,a.kind,uint32_t(std::max(0,a.low)),a.durationMs,0,0,0});
        LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        if(const auto* child=content->spell(a.childSpell);child&&child->unsupportedReason.empty()&&!target.dead) {
            if(const auto* def=content->npc(target.entry);!def||!localNpcImmuneToSpell(*def,target,*child,false))
                castTriggeredControl(owner,target,*child,players,true,true);
        }
        addThreat(target,summon.guid,1);
        return;
    }
    // Taunt: EffectTaunt (the pet takes the top of the threat list) and
    // MOD_TAUNT forcing the creature onto it for the aura's duration.
    if(a.kind==11) {
        uint64_t top=0;for(const auto& e:target.threat)top=std::max<uint64_t>(top,e.amount);
        addThreat(target,summon.guid,1);
        for(auto& e:target.threat)if(e.guid==summon.guid)e.amount=std::max<uint64_t>(e.amount,top);
        target.targetGuid=summon.guid;
        LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return;
    }
    // Spell Lock: EffectInterruptCast at the enemy (its schools locked for
    // the spell's duration) and the triggered MOD_SILENCE (mechanic 9).
    if(a.kind==7) {
        LocalSpellDefinition lock;lock.id=a.spell;
        interruptNpcCast(target,lock,a.durationMs);
        const auto* def=content->npc(target.entry);
        if(def&&!((def->immuneMechanicsMask>>9)&1u)&&a.childMs) {
            std::erase_if(target.controls,[&](const LocalNpcControl& c){return c.spellId==a.childSpell;});
            if(target.controls.size()<kLocalMaxNpcControls)
                target.controls.push_back({a.childSpell,a.childMs,owner.guid,owner.positionRevision,uint8_t(LocalNpcControlKind::Silence)});
        }
        addThreat(target,summon.guid,1000);selectThreatTarget(target,players);
        LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return;
    }
    // Spore Cloud: its PERSISTENT_AREA_AURA (a DynamicObject at the enemy's position for the spell's duration).
    if(a.kind==39) {
        if(petClouds.size()<256)petClouds.push_back({summon.guid,owner.guid,a.spell,summon.summonEpoch,summon.mapId,summon.instanceId,target.x,target.y,target.z,
            float(a.radiusCm)/100.f,a.durationMs,0});
        pulsePetCloud(petClouds.back(),players,false);
        LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return;
    }
    // Warp: THREAT at the enemy, 35779's TELEPORT_UNITS to TARGET_DEST_TARGET_BACK (its radius behind the enemy's
    // facing), and 4 s of MOD_ATTACKER_MELEE_HIT_CHANCE on the pet (Unit::MeleeSpellMissChance of a creature's swing).
    if(a.kind==37) {
        const float dist=float(a.radiusCm)/100.f,angle=target.orientation+3.14159265f;
        const float x=target.x+std::cos(angle)*dist,y=target.y+std::sin(angle)*dist;
        if(std::isfinite(x)&&std::isfinite(y)){summon.x=x;summon.y=y;summon.z=target.z;}
        summon.orientation=std::atan2(target.y-summon.y,target.x-summon.x);
        addThreat(target,summon.guid,uint64_t(std::max(0,a.threat))*1000);selectThreatTarget(target,players);
        std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.kind==37;});
        petTalentAuras.push_back({summon.guid,owner.guid,a.spell,37,uint32_t(std::max(0,-a.low)),a.durationMs,0,0,0});
        LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return;
    }
    // Felguard Cleave: WEAPON_DAMAGE (the pet's weapon roll + the effect's points + ap_bonus x attack power) at the
    // enemy and the chain's count of others beside it - P4 characters among them (felguardCleave).
    if(a.kind==9){felguardCleave(summon,owner,nullptr,&target,a,players);return;}
    if(a.kind==2) {
        // Guard Dog (53178/53179: Growl's threat +10/20 %) and Silverback
        // (62764/62765: Growl heals the pet for 1/2 % of its maximum health),
        // the talents' DUMMY auras on the Growl family.
        uint32_t threatPct=100,healPct=0;
        for(const auto& [id,known]:summon.spellBook.spells)if(known.type==LocalPetSpellType::Talent&&known.state!=LocalPetSpellState::Removed){
            if(id==53178)threatPct+=10;else if(id==53179)threatPct+=20;else if(id==62764)healPct+=1;else if(id==62765)healPct+=2;
        }
        if(healPct&&!summon.dead)summon.health=uint32_t(std::min<uint64_t>(summon.maxHealth,summon.health+uint64_t(summon.maxHealth)*healPct/100));
        addThreat(target,summon.guid,uint64_t(std::max(0,a.low))*1000*threatPct/100*uint64_t(petAllEffectsPct(owner,a))/100); // 4.797 Torment
        selectThreatTarget(target,players);
        LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.attackType=LocalCombatAttackType::Melee;event.spellTypeMask=7;emitCombatEvent(event,players);
        return;
    }
    interruptPetFeeding(summon.guid);
    // A melee-class ability rolls the melee table (no glancing or crushing); a
    // magic-class one (4.125 Lightning Breath) the spell hit of the level gap,
    // a 5 % critical at x1.5, and no armour.
    const bool magic=a.damageClass==1;
    auto outcome=LocalMeleeOutcome::Hit;
    if(magic) {
        const int difference=int(target.level)-int(summon.level);
        const int hit=difference<3?96-difference:94-(difference-2)*11;
        if(meleeRoll()+1<uint32_t(10000-std::clamp(hit*100,100,10000)))outcome=LocalMeleeOutcome::Miss;
        else if(meleeRoll()<500u+uint32_t(std::max(0,petSpecialCrit(summon.guid)))*100u)outcome=LocalMeleeOutcome::Critical; // 4.793 Ferocity (4.805 Cobra Strikes)
    } else outcome=localRollPetMelee(summon,target,meleeRoll(),petSpecialCrit(summon.guid)); // 4.805
    if(outcome==LocalMeleeOutcome::Glancing||outcome==LocalMeleeOutcome::Crushing)outcome=LocalMeleeOutcome::Hit;
    if(const auto* definition=content->npc(target.entry);definition&&a.schoolMask!=1&&(definition->immuneSchoolMask&a.schoolMask))outcome=LocalMeleeOutcome::Immune;
    const auto [ap,spellPower]=petAbilityPower(summon,owner,a);
    float damage=petAbilityRoll(owner,a,ap,spellPower,!localOutcomeNullifiesDamage(outcome));
    if(a.kind==5)damage=0; // 4.126 the aura alone
    if(outcome==LocalMeleeOutcome::Critical)damage*=magic?1.5f:2.f;
    uint32_t raw=localOutcomeNullifiesDamage(outcome)?0:uint32_t(std::clamp(damage,0.f,1000000.f));
    if(!petWraths.empty())raw=petDamageDoneAfterWrath(summon.guid,raw); // 4.127
    raw=petTalentDamageDone(summon,target,raw); // 4.383 Spiked Collar (4.388 Feeding Frenzy, Culling the Herd)
    // the periodic aura lands with a hit: its amount and the per-tick
    // dot / ap_dot coefficients of spell_bonus_data; a recast refreshes it.
    if((a.kind==4||a.kind==5||a.kind==30)&&!localOutcomeNullifiesDamage(outcome)&&a.dotIntervalMs&&a.durationMs) {
        if(a.threat&&a.kind!=30)addThreat(target,summon.guid,uint64_t(a.threat)*1000);
        float tick=float(std::max(0,a.dotAmount))+ap*float(a.dotApMicro)/1e6f+spellPower*float(a.dotSpMicro)/1e6f;
        if(a.kind==30&&a.threat>1)tick+=float(meleeRoll(uint32_t(a.threat-1))); // 4.843 the aura's die, rolled at the application
        std::erase_if(petDots,[&](const PetDot& d){return d.pet==summon.guid&&d.target==target.guid&&d.spell==a.spell;});
        if(petDots.size()<512)petDots.push_back({summon.guid,target.guid,target.combatEpoch,a.spell,uint32_t(std::clamp(tick,0.f,100000.f)),
                                                   a.dotIntervalMs,a.dotIntervalMs,a.durationMs,a.schoolMask});
        if(a.kind==5) {
            LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
            event.spellTypeMask=7;emitCombatEvent(event,players);
            selectThreatTarget(target,players);
            return;
        }
    }
    if(a.kind==5)return;
    // the hit's aura at the enemy (and Demoralizing Screech's at every enemy around the pet).
    if(a.kind==33&&a.childMs) { // 4.844 Monstrous Strength on the pet, one stack more up to its StackAmount, refreshed
        auto it=std::find_if(petTalentAuras.begin(),petTalentAuras.end(),[&](const PetTalentAura& t){return t.pet==summon.guid&&t.kind==33;});
        if(it==petTalentAuras.end())petTalentAuras.push_back({summon.guid,owner.guid,a.childSpell,33,uint32_t(std::max(0,a.takenPct)),a.childMs,0,0,1});
        else{it->remainingMs=a.childMs;it->amount=uint32_t(std::max(0,a.takenPct));it->stacks=std::min<uint32_t>(std::max<uint32_t>(1,uint32_t(a.threat)),it->stacks+1);}
    }
    if(a.kind==30||a.kind==31||a.kind==33) {
        if(a.high>0)damageNpcByPet(target,summon,owner,raw,players,outcome,outcome==LocalMeleeOutcome::Block?localCreatureBlockValue(target):0,a.spell,a.schoolMask!=1);
        else {
            LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
            event.spellTypeMask=7;emitCombatEvent(event,players);
            if(localOutcomeNullifiesDamage(outcome))damageNpcByPet(target,summon,owner,0,players,outcome,0,a.spell,a.schoolMask!=1);
            else addThreat(target,summon.guid,1);
        }
        // Pummel / Nether Shock: Spell::EffectInterruptCast at a hit enemy, its schools locked for the spell's duration.
        if(a.kind==31&&!localOutcomeNullifiesDamage(outcome)&&!localMeleeAvoided(outcome)&&!target.dead) {
            LocalSpellDefinition interrupt;interrupt.id=a.childSpell?a.childSpell:a.spell;
            interruptNpcCast(target,interrupt,a.durationMs);
        }
        if(const auto* found=a.kind==30?content->spell(a.spell):nullptr;found&&found->unsupportedReason.empty()&&!localOutcomeNullifiesDamage(outcome)&&!localMeleeAvoided(outcome)&&!target.dead) {
            const auto hit=petHitAura(*found,a);const auto* d=&hit; // P4 the npc row's control and snare (petHitAura)
            if(d->controlProfile)castTriggeredControl(owner,target,*d,players,true,true);
            if(d->snarePercent&&!target.dead)if(const auto* def=content->npc(target.entry);!def||!localNpcImmuneToSpell(*def,target,*d,false))
                applyCharacterSnare(owner,target,*d,d->durationMs);
            if(localHasCharacterDebuff(*d)) {
                if(d->debuffAttackPower&&a.radiusCm) {
                    const float radius=float(a.radiusCm)/100.f;
                    for(auto& n:npcs)if(!n.dead&&n.health&&n.mapId==summon.mapId&&n.instanceId==summon.instanceId&&
                        distance2(summon.x,summon.y,summon.z,n.x,n.y,n.z)<=radius*radius&&
                        (&n==&target||std::any_of(n.threat.begin(),n.threat.end(),[&](const auto& e){return e.guid==summon.guid||e.guid==owner.guid;})))
                        applyCharacterDebuff(owner,n,*d,0,d->durationMs);
                } else applyCharacterDebuff(owner,target,*d,0,d->durationMs);
            }
        }
        if(outcome==LocalMeleeOutcome::Critical&&raw){petFrenzyCrit(summon,target.guid);petInvigoration(summon,owner);petCobraStrikesDrop(summon.guid);}
        if(!localOutcomeNullifiesDamage(outcome))petBloodthirsty(summon);
        return;
    }
    damageNpcByPet(target,summon,owner,raw,players,outcome,outcome==LocalMeleeOutcome::Block?localCreatureBlockValue(target):0,a.spell,a.schoolMask!=1);
    if(outcome==LocalMeleeOutcome::Critical&&raw){petFrenzyCrit(summon,target.guid);petInvigoration(summon,owner);petCobraStrikesDrop(summon.guid);} // 4.800, 4.804, 4.805
    if(!localOutcomeNullifiesDamage(outcome)){ // 4.388
        if(a.kind==1&&outcome==LocalMeleeOutcome::Critical)petCullingTheHerd(summon,owner,players);
        petBloodthirsty(summon);
        if(a.firstRank==54049&&summon.resourceType==0&&summon.maxPower)if(const auto pct=ownerShadowBiteManaPct(owner))
            {const auto before=summon.power;summon.power=std::min(summon.maxPower,summon.power+uint32_t(uint64_t(summon.maxPower)*pct/100)); // 4.794 Improved Felhunter
             energizeLog(summon.guid,summon,54425,uint32_t(uint64_t(summon.maxPower)*pct/100),summon.power-before,true,players);} // P20 LAN272 SMSG_SPELLENERGIZELOG
    }
    if(!localOutcomeNullifiesDamage(outcome)&&!petIntimidations.empty()&&a.damageClass==2)petIntimidationHit(summon,owner,target,players); // 4.127
}
/// PetAI::UpdateAI's autocast: the first autocast ability that is ready.
bool hunterPetAutocast(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc& target,bool inMelee,const std::vector<LocalRealmPlayer*>& players) {
    if(castPetAllyTalent(summon,owner,players))return true; // 4.922
    if(petFriendlyAuraAutocast(summon,owner,players))return true; // 4.1902
    for(const auto spell:summon.spellBook.autocast)
        if(const auto* a=localHunterPetAbility(spell);a&&(a->kind!=7||target.npcCastingSpellId)&&hunterPetAbilityReady(summon,*a,target,inMelee)) {
            useHunterPetAbility(summon,owner,target,*a,players);return true;
        }
    return false;
}
/// Kill Command's cast: the owner and its pet hold three stacks for 30 s.
void killCommand(LocalRealmPlayer& p) {
    std::erase_if(killCommands,[&](const KillCommand& kc){return kc.owner==p.guid;});
    killCommands.push_back({p.guid,kLocalKillCommandStacks,kLocalKillCommandMs});
}
void tickKillCommands(uint32_t elapsedMs) {
    for(auto& kc:killCommands)kc.remainingMs-=std::min(kc.remainingMs,elapsedMs);
    std::erase_if(killCommands,[](const KillCommand& kc){return !kc.remainingMs||!kc.stacks;});
}
/// 4.127 Intimidation's charge on the pet (its next hit stuns) and Bestial
/// Wrath's MOD_DAMAGE_PERCENT_DONE, each held for its aura's duration.
/// 4.386 the timed talent auras: Lick Your Wounds, Roar of Recovery, Call of
/// the Wild, Rabid (with its Rabid Power stacks).
struct PetTalentAura { uint64_t pet=0,owner=0; uint32_t spell=0,kind=0,amount=0,remainingMs=0,intervalMs=0,nextMs=0,stacks=0; };
std::vector<PetTalentAura> petTalentAuras;
/// 4.935 a pet food's Well Fed on the pet: one MOD_STAT aura per stat (its `stacks` the stat), no ticks.
static constexpr uint32_t kPetWellFedKind=60;
static constexpr uint32_t kPetItemAttackPowerKind=61; // P13 an item's MOD_ATTACK_POWER at the pet (Primal Instinct 50708)
static constexpr uint32_t kPetItemDamageDoneKind=62; // a set proc's MOD_DAMAGE_PERCENT_DONE at the pet (70728 / 70840)
static constexpr uint32_t kPetItemSpellDamageKind=160,kPetItemArmorKind=161; // P13 Blessing of the Black Book 23720's MOD_DAMAGE_DONE (`stacks` its school mask) and armor
/// Exploit Weakness 70728 / Devious Minds 70840 at TARGET_UNIT_PET (SpellInfoCorrections' TargetB): the holder's
/// controlled pet holds the same MOD_DAMAGE_PERCENT_DONE for the aura's duration (a recast refreshes it, Aura::RefreshDuration).
void petItemDamageAura(const LocalRealmPlayer& owner,const LocalSpellDefinition& d) {
    auto* summon=controlledPetOf(owner.guid);
    if(!summon||summon->dead||!d.buffDamageDonePct||!d.durationMs||summon->mapId!=owner.mapId||summon->instanceId!=owner.instanceId)return;
    std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon->guid&&t.spell==d.id;});
    petTalentAuras.push_back({summon->guid,owner.guid,d.id,kPetItemDamageDoneKind,uint32_t(int32_t(d.buffDamageDonePct)),d.durationMs,0,0,0});
    LOG_INFO("[LOCAL_PET] owner=",owner.guid," pet=",summon->guid," action=item_damage_aura spell=",d.id," pct=",d.buffDamageDonePct);
}
/// Unit::SpellDamageBonusDone / MeleeDamageBonusDone's TOTAL_PCT factor of those auras (each its own multiplier).
uint32_t petItemDamageDone(uint64_t guid,uint32_t raw)const {
    for(const auto& t:petTalentAuras)if(t.pet==guid&&t.kind==kPetItemDamageDoneKind&&t.remainingMs)raw=localPetTalentScaled(raw,int32_t(t.amount));
    return raw;
}
/// P13 Unit::SpellBaseDamageBonusDone's MOD_DAMAGE_DONE of the pet's item auras whose mask holds the spell's school (23720: +200).
float petItemSpellDamage(uint64_t guid,uint32_t schoolMask)const {
    float flat=0.f;
    for(const auto& t:petTalentAuras)if(t.pet==guid&&t.kind==kPetItemSpellDamageKind&&t.remainingMs&&(t.stacks&schoolMask))flat+=float(int32_t(t.amount));
    return flat;
}
/// P13 UNIT_MOD_ARMOR's TOTAL_VALUE of the pet's item auras (23720: MOD_RESISTANCE +1600 of SPELL_SCHOOL_MASK_NORMAL).
int32_t petItemArmor(uint64_t guid)const {
    int32_t flat=0;
    for(const auto& t:petTalentAuras)if(t.pet==guid&&t.kind==kPetItemArmorKind&&t.remainingMs)flat+=int32_t(t.amount);
    return flat;
}
int32_t petWellFedStat(uint64_t guid,uint32_t stat)const {
    int32_t total=0;
    for(const auto& t:petTalentAuras)if(t.pet==guid&&t.kind==kPetWellFedKind&&t.stacks==stat&&t.remainingMs)total+=int32_t(t.amount);
    return total;
}
/// Spell::EffectApplyAura at TARGET_UNIT_PET (the same spell replaces itself) and EffectEnergize of
/// POWER_HAPPINESS (Pet::ModifyPower up to its maximum).
void petWellFed(LocalRealmPlayer& owner,const LocalSpellDefinition& d) {
    auto* summon=controlledPetOf(owner.guid);
    if(!summon||summon->dead)return;
    std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon->guid&&t.spell==d.id;});
    const uint32_t duration=d.durationMs?d.durationMs:kLocalIndefiniteStatAuraMs;
    for(uint32_t stat=0;stat<d.itemPetStat.size();++stat)if(d.itemPetStat[stat])
        petTalentAuras.push_back({summon->guid,owner.guid,d.id,kPetWellFedKind,uint32_t(int32_t(d.itemPetStat[stat])),duration,0,0,stat});
    // P13 a timed MOD_ATTACK_POWER at the pet (Primal Instinct 50708): petTalentApFlat's term while it lasts, renewed by a recast.
    if(d.itemPetAttackPower)petTalentAuras.push_back({summon->guid,owner.guid,d.id,kPetItemAttackPowerKind,uint32_t(int32_t(d.itemPetAttackPower)),duration,0,0,0});
    // P13 Blessing of the Black Book 23720: the pet's flat spell damage of the magic schools (petItemSpellDamage) and armor (petItemArmor).
    if(d.itemPetSpellDamage)petTalentAuras.push_back({summon->guid,owner.guid,d.id,kPetItemSpellDamageKind,uint32_t(int32_t(d.itemPetSpellDamage)),duration,0,0,d.itemPetSpellDamageMask});
    if(d.itemPetArmor)petTalentAuras.push_back({summon->guid,owner.guid,d.id,kPetItemArmorKind,uint32_t(int32_t(d.itemPetArmor)),duration,0,0,0});
    if(d.itemPetHappiness&&localHunterPet(*summon))summon->petHappiness=std::min(kLocalPetHappinessMax,summon->petHappiness+d.itemPetHappiness);
    refreshHunterPetScaling(*summon,owner);
    LOG_INFO("[LOCAL_PET] owner=",owner.guid," pet=",summon->guid," action=well_fed spell=",d.id," happiness=",summon->petHappiness);
}
/// 4.383/4.388 the pet talents' MOD_DAMAGE_PERCENT_DONE: Spiked Collar, Shark
/// Attack, Cornered; Feeding Frenzy (53511/53512's periodic dummy casts
/// 60096/60097, +8/16 %, while the victim is below 35 % health); Culling the
/// Herd's 70893 (kind 18 below).
/// 4.956 Glyph of Possessed Strength (57900: SPELLMOD_EFFECT3 +50 on Eyes of the Beast): the channel's
/// MOD_DAMAGE_PERCENT_DONE at the pet, 0 alone, becomes +50 % - a factor of its own while the hunter holds it.
std::vector<std::pair<uint64_t,uint64_t>> possessedStrengthPets; // owner, pet
void updatePossessedStrength(const LocalRealmPlayer& p) {
    std::erase_if(possessedStrengthPets,[&](const auto& e){return e.first==p.guid;});
    if(!p.castChanneling||p.castingSpellId!=kLocalEyesOfTheBeastSpell||!content||!localGlyphAuraActive(p,*content,kLocalGlyphOfPossessedStrength))return;
    if(const auto* pet=controlledPetOf(p.guid);pet&&!pet->dead)possessedStrengthPets.emplace_back(p.guid,pet->guid);
}
template<class Victim> uint32_t petTalentDamageDone(const LocalRealmPet& summon,const Victim& target,uint32_t raw)const { // P4 pet PvP a character too
    if(std::any_of(possessedStrengthPets.begin(),possessedStrengthPets.end(),[&](const auto& e){return e.second==summon.guid;}))
        raw=localPetTalentScaled(raw,kLocalPossessedStrengthPct);
    int32_t pct=localPetTalentMods(summon.spellBook).damageDonePct;
    if(target.maxHealth&&uint64_t(target.health)*100<uint64_t(target.maxHealth)*35)
        pct+=summon.spellBook.hasSpell(53512)?16:summon.spellBook.hasSpell(53511)?8:0;
    for(const auto& t:petTalentAuras)if(t.pet==summon.guid&&t.kind==18)pct+=int32_t(t.amount);
    for(const auto& t:petTalentAuras)if(t.pet==summon.guid&&t.kind==33&&t.remainingMs)pct+=int32_t(t.amount*t.stacks); // 4.844 Monstrous Strength
    const auto scaled=localPetTalentScaled(raw,pct);
    // Unleashed Fury: Tamed Pet Passive 01's MOD_DAMAGE_PERCENT_DONE, its own TOTAL_PCT factor.
    // Kindred Spirits: the pet's 57447..57458 MOD_DAMAGE_PERCENT_DONE (spell_pet_auras of the rank), a factor of its own.
    if(const auto it=hunterOwnerPetBonus.find(summon.guid);it!=hunterOwnerPetBonus.end())
        return localPetTalentScaled(localPetTalentScaled(localPetTalentScaled(scaled,it->second.damage),it->second.kindred), // 4.795 Unholy Power
            (it->second.demonologistDoneMask&1u)?it->second.demonologistDone:0); // 4.831 Master Demonologist (Felguard)
    return scaled;
}
/// 4.388 Culling the Herd (61680/61681/52858): a critical Claw, Bite or Smack
/// (spell_pet_culling_the_herd's icon filter: the basic attacks, kind 1) casts
/// 70893 - +1/2/3 % damage done for 10 s; 4.897 the master and the party around the pet hold it too.
void petCullingTheHerd(const LocalRealmPet& summon,LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players) {
    const uint32_t pct=summon.spellBook.hasSpell(52858)?3:summon.spellBook.hasSpell(61681)?2:summon.spellBook.hasSpell(61680)?1:0;
    if(!pct)return;
    std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.kind==18;});
    petTalentAuras.push_back({summon.guid,summon.ownerGuid,70893,18,pct,10000,0,0,0});
    petPartyAura(summon,owner,70893,uint16_t(pct-1),players);
}
/// 4.897 a pet talent's party aura at TARGET_UNIT_CASTER_AREA_PARTY (100 yd around the pet): the master and the party
/// members there take the imported aura (refreshed); `extraFlat` adds to its basepoints (Culling the Herd's rank).
void petPartyAura(const LocalRealmPet& summon,LocalRealmPlayer& owner,uint32_t spell,uint16_t extraFlat,const std::vector<LocalRealmPlayer*>& players) {
    const auto* d=content->spell(spell);
    if(!d||!d->unsupportedReason.empty()||owner.mapId!=summon.mapId||owner.instanceId!=summon.instanceId)return;
    std::array<LocalRealmPlayer*,40> members{};
    const size_t count=partyAreaPlayers(owner,owner,summon.x,summon.y,summon.z,100.f,players,members);
    for(size_t i=0;i<count;++i)if(localApplyItemTriggeredAura(*members[i],*content,*d,owner.guid))
        for(auto& a:members[i]->statAuras)if(a.spellId==spell&&a.remainingMs){a.effectModFlat=extraFlat;break;}
}
/// 4.801 Kindred Spirits' 57485..57475 (spell_pet_auras): the pet's APPLY_AREA_AURA_OWNER of MOD_INCREASE_SPEED +2..10 %
/// within 100 yd - held on the hunter while her pet lives near her (the pet's own speed follows its master here).
/// 4.822 Ferocious Inspiration (spell_pet_auras 34455/34459/34460 -> 75593/75446/75447): the pet's APPLY_AREA_AURA_RAID of
/// MOD_DAMAGE_PERCENT_DONE +1/2/3 % (every school) on the master's raid within 100 yd of it - a short aura it refreshes.
void ferociousInspiration(const LocalRealmPet& summon,const LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players) {
    if(summon.dead||owner.classId!=3||!validLocalTalents(owner))return;
    const LocalSpellDefinition* aura=nullptr;
    for(auto [tid,rank]:owner.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
        s->passiveFerociousInspirationChild&&localTalentPrerequisitesReady(owner,*content,*s)){aura=content->spell(s->passiveFerociousInspirationChild);break;}
    if(!aura||!aura->unsupportedReason.empty())return;
    for(auto* member:players) {
        if(!member||member->dead||member->mapId!=summon.mapId||member->instanceId!=summon.instanceId)continue;
        if(member!=&owner&&(!friendlyPlayer(owner,*member)||!samePlayerRaid(owner,*member)))continue;
        if(distance2(summon.x,summon.y,summon.z,member->x,member->y,member->z)>100.f*100.f)continue;
        bool held=false;
        for(auto& a:member->statAuras)if(a.spellId==aura->id&&a.remainingMs){a.remainingMs=std::max(a.remainingMs,aura->durationMs);held=true;break;}
        if(!held)localApplyItemTriggeredAura(*member,*content,*aura,owner.guid);
    }
}
void kindredSpiritsOwnerAura(const LocalRealmPet& summon,LocalRealmPlayer& owner) {
    const auto it=hunterOwnerPetBonus.find(summon.guid);
    if(it==hunterOwnerPetBonus.end()||summon.dead||owner.dead||summon.mapId!=owner.mapId||summon.instanceId!=owner.instanceId)return;
    if(distance2(summon.x,summon.y,summon.z,owner.x,owner.y,owner.z)>100.f*100.f)return;
    // and Focused Fire's 35060 / 35061: the same owner area aura of MOD_DAMAGE_PERCENT_DONE +1/2 % (every school).
    for(const uint32_t id:{it->second.kindredSpeedSpell,it->second.focusedFireSpell}) {
        const auto* aura=id?content->spell(id):nullptr;
        if(!aura||!aura->unsupportedReason.empty())continue;
        bool held=false;
        for(auto& a:owner.statAuras)if(a.spellId==aura->id&&a.remainingMs){a.remainingMs=std::max(a.remainingMs,aura->durationMs);held=true;break;}
        if(!held)localApplyItemTriggeredAura(owner,*content,*aura,owner.guid);
    }
}
/// 4.801 Spirit Bond (spell_pet_auras 19578 -> 19579, 20895 -> 24529): the pet's APPLY_AREA_AURA_OWNER of OBS_MOD_HEALTH
/// +1/2 % every 10 s and MOD_HEALING_PCT +5/10 % on itself and its master within 100 yd. The pet holds the tick (kind 20);
/// the master's healing taken is a short aura the pet refreshes while near her.
void spiritBondAuras(const LocalRealmPet& summon,LocalRealmPlayer& owner) {
    const auto it=hunterOwnerPetBonus.find(summon.guid);
    if(it==hunterOwnerPetBonus.end()||!it->second.spiritSpell||summon.dead){std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.kind==20;});return;}
    if(std::none_of(petTalentAuras.begin(),petTalentAuras.end(),[&](const PetTalentAura& t){return t.pet==summon.guid&&t.kind==20;}))
        petTalentAuras.push_back({summon.guid,owner.guid,it->second.spiritSpell,20,uint32_t(it->second.spiritHeal),kLocalIndefiniteStatAuraMs,10000,10000,0});
    else for(auto& t:petTalentAuras)if(t.pet==summon.guid&&t.kind==20)t.remainingMs=kLocalIndefiniteStatAuraMs;
    if(owner.dead||summon.mapId!=owner.mapId||summon.instanceId!=owner.instanceId||distance2(summon.x,summon.y,summon.z,owner.x,owner.y,owner.z)>100.f*100.f)return;
    const auto* aura=content->spell(it->second.spiritSpell);
    if(!aura||!aura->unsupportedReason.empty())return;
    for(auto& a:owner.statAuras)if(a.spellId==aura->id&&a.remainingMs){a.remainingMs=std::max(a.remainingMs,aura->durationMs);return;}
    localApplyItemTriggeredAura(owner,*content,*aura,owner.guid);
}
/// 4.801 a pet's MOD_HEALING_PCT: Blood of the Rhino's and Spirit Bond's 19579 / 24529 - the strongest one
/// (GetMaxPositiveAuraModifier).
int32_t petHealingTakenPct(const LocalRealmPet& summon)const {
    int32_t pct=localPetTalentMods(summon.spellBook).healingTakenPct;
    if(const auto it=hunterOwnerPetBonus.find(summon.guid);it!=hunterOwnerPetBonus.end())pct=std::max(pct,it->second.spiritTaken);
    return pct;
}
/// 4.804 Invigoration: the pet's 53397 (PROC_TRIGGER_SPELL of 53412 at its master on a critical special: spell_proc
/// DAMAGE at HIT, HitMask CRITICAL; ProcFlags 0x11110, no white swing); spell_hun_invigoration rolls the master's DUMMY
/// (icon 3487, 50/100) and casts 53398 - ENERGIZE_PCT 1 % of her mana.
void petInvigoration(const LocalRealmPet& summon,LocalRealmPlayer& owner) {
    const auto it=hunterOwnerPetBonus.find(summon.guid);
    if(it==hunterOwnerPetBonus.end()||it->second.invigoration<=0||!localHunterPet(summon)||owner.dead||!owner.maxMana)return;
    if(meleeRoll(99)>=uint32_t(it->second.invigoration))return;
    const auto before=owner.mana;
    owner.mana=uint32_t(std::min<uint64_t>(owner.maxMana,uint64_t(owner.mana)+uint64_t(owner.maxMana)/100));
    if(tickPlayers)energizeLog(owner.guid,owner,53398,owner.maxMana/100,owner.mana-before,true,*tickPlayers); // P20 LAN272 SMSG_SPELLENERGIZELOG
}
/// 4.805 a pet special's critical chance: Ferocity and Cobra Strikes' 53257 (+100 while a stack holds).
int32_t petSpecialCrit(uint64_t pet)const {
    int32_t crit=hunterOwnerPetCrit(pet);
    for(const auto& t:petTalentAuras)if(t.pet==pet&&t.kind==21&&t.stacks&&t.remainingMs){crit+=int32_t(t.amount);break;}
    return crit;
}
void petCobraStrikesDrop(uint64_t pet) {
    for(auto& t:petTalentAuras)if(t.pet==pet&&t.kind==21&&t.stacks){if(!--t.stacks)t.remainingMs=0;break;}
}
/// 4.899 Carrion Feeder (54044, spell_hun_pet_carrion_feeder): CheckIfCorpseNear - AnyDeadUnitSpellTargetInRangeCheck
/// (TARGET_CHECK_ENEMY): a dead creature hostile to the master within its 5 yd - else SPELL_FAILED_NO_EDIBLE_CORPSES;
/// its cooldown; then the DUMMY casts 54045 on the pet (OBS_MOD_HEALTH 20 % of its maximum health every 2 s for 10 s,
/// ticking as Lick Your Wounds'); 4.966 its OBS_MOD_POWER happiness too.
bool castPetCarrionFeeder(LocalRealmPet& summon,LocalRealmPlayer& owner,const LocalHunterPetAbility& a,const std::vector<LocalRealmPlayer*>& players) {
    if(summon.dead||!summon.spellBook.hasSpell(a.spell))return false;
    if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(a.spell))return false;
    const bool corpse=std::any_of(npcs.begin(),npcs.end(),[&](const LocalRealmNpc& n){return n.dead&&!n.npcDespawned&&n.mapId==summon.mapId&&
        n.instanceId==summon.instanceId&&distance2(summon.x,summon.y,summon.z,n.x,n.y,n.z)<=5.f*5.f&&npcAttackableBy(owner,n);});
    if(!corpse)return false;
    if(a.cooldownMs)hunterPetCooldowns[summon.guid][a.spell]=petAbilityCooldownMs(owner,a);
    std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.spell==a.childSpell;});
    petTalentAuras.push_back({summon.guid,owner.guid,a.childSpell,14,uint32_t(std::max(0,a.low)),a.durationMs,a.dotIntervalMs,a.dotIntervalMs,0});
    LocalCombatEvent event{0,summon.guid,summon.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    event.spellTypeMask=7;emitCombatEvent(event,players);
    return true;
}
/// 4.898 the pet's Wolverine Bite window: {victim with its combo point, expiry in ms}.
std::unordered_map<uint64_t,std::pair<uint64_t,uint64_t>> petWolverineWindow;
bool petWolverineReady(const LocalRealmPet& summon,const LocalRealmNpc& target)const {
    const auto it=petWolverineWindow.find(summon.guid);
    return it!=petWolverineWindow.end()&&it->second.first==target.guid&&it->second.second>uint64_t(now*1000.0);
}
/// 4.800 Frenzy: Tamed Pet Passive 07 (20784) - PROC_TRIGGER_SPELL of Frenzy Effect (19615: MOD_MELEE_HASTE +30 %, 8 s)
/// on a critical damaging hit (spell_proc 20784: DAMAGE at HIT, HitMask CRITICAL), its chance 0 raised by the hunter's
/// SPELLMOD_CHANCE_OF_SUCCESS +20..100 (flags[0] 0x80000000).
void petFrenzyCrit(const LocalRealmPet& summon,uint64_t victim=0) {
    // Unit::ProcSkillsAndReactives: a hunter pet's critical hit adds a combo point on the victim and starts
    // REACTIVE_WOLVERINE_BITE (5 s) - Wolverine Bite (53508, NeedComboPoints) is usable while both hold.
    if(victim&&localHunterPet(summon)&&!summon.dead)petWolverineWindow[summon.guid]={victim,uint64_t(now*1000.0)+5000};
    const auto it=hunterOwnerPetBonus.find(summon.guid);
    if(it==hunterOwnerPetBonus.end()||it->second.frenzy<=0||!localHunterPet(summon)||summon.dead)return;
    if(meleeRoll(99)>=uint32_t(it->second.frenzy))return;
    std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.kind==19;});
    petTalentAuras.push_back({summon.guid,summon.ownerGuid,19615,19,30,8000,0,0,0});
}
/// 4.388 Bloodthirsty (53186/53187: 10/20 % on a landed melee hit or ability)
/// casts 54131 - OBS_MOD_HEALTH 1 % a second for 5 s (kind 14's tick).
void petBloodthirsty(const LocalRealmPet& summon) {
    const uint32_t chance=summon.spellBook.hasSpell(53187)?20:summon.spellBook.hasSpell(53186)?10:0;
    if(!chance||meleeRoll(99)>=chance)return;
    std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.spell==54131;});
    petTalentAuras.push_back({summon.guid,summon.ownerGuid,54131,14,1,5000,1000,1000,0});
}
/// 4.388 Owl's Focus (53514/53516: 15/30 % on an ability) holds 53515 - the
/// next ability costs no focus (ADD_PCT_MODIFIER -100 % cost, one charge).
std::unordered_set<uint64_t> petOwlsFocus;
/// 4.844 Furious Howl's MOD_ATTACK_POWER on the pet.
float petTalentApFlat(uint64_t guid)const {
    float flat=0.f;
    for(const auto& t:petTalentAuras)if(t.pet==guid&&(t.kind==32||t.kind==kPetItemAttackPowerKind)&&t.remainingMs)flat+=float(t.amount); // P13 Primal Instinct
    for(const auto& t:petTalentAuras)if(t.pet==guid&&t.kind==kPetWellFedKind&&t.stacks==0&&t.remainingMs)flat+=2.f*float(int32_t(t.amount)); // 4.935 strength: 2 AP
    return flat;
}
/// MOD_ATTACK_POWER_PCT of Call of the Wild and Rabid Power on the pet.
int32_t petTalentApPct(uint64_t guid)const {
    int32_t pct=0;
    for(const auto& t:petTalentAuras)if(t.pet==guid){if(t.kind==16||t.kind==43)pct+=int32_t(t.amount);if(t.kind==17)pct+=int32_t(t.amount*t.stacks);}
    // Animal Handler: spell_hun_animal_handler's 68361 MOD_ATTACK_POWER_PCT (the owner's dummy EFFECT_1), its own factor.
    if(const auto it=hunterOwnerPetBonus.find(guid);it!=hunterOwnerPetBonus.end()&&it->second.ap)pct=(100+pct)*(100+it->second.ap)/100-100;
    return pct;
}
/// Rabid's PROC_FLAG_DONE_MELEE_AUTO_ATTACK at 50 %: one more Rabid Power stack (five at most).
void petRabidSwing(uint64_t guid) {
    for(auto& t:petTalentAuras)if(t.pet==guid&&t.kind==17&&t.stacks<5&&meleeRoll(99)<50)++t.stacks;
}
/// 4.922 Charge / Swoop: the attack power aura's one charge (procFlags DONE_MELEE_AUTO_ATTACK | DONE_SPELL_MELEE_DMG_CLASS)
/// goes with the pet's next melee attack.
void petChargeSwing(uint64_t guid) {
    std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==guid&&t.kind==43;});
}
/// 4.922 Dash / Dive: the pet's MOD_INCREASE_SPEED on its run.
static constexpr uint32_t kLocalCowerSpell=1742u;
static constexpr int32_t kLocalCowerSlowPct=-50;
float petSpeedFactor(uint64_t guid)const {
    int32_t pct=0;
    for(const auto& t:petTalentAuras)if(t.pet==guid&&t.kind==42&&t.remainingMs)pct=std::max(pct,int32_t(t.amount));
    float factor=1.f+float(pct)/100.f;
    // Cower (1742)'s MOD_DECREASE_SPEED -50; AuraEffect::CalculateAmount adds
    // Improved Cower's DUMMY (53180 -50 %, 53181 -100 %) to it.
    for(const auto& b:petTakenBuffs)if(b.pet==guid&&b.spell==kLocalCowerSpell&&b.remainingMs) {
        int32_t improved=0;
        for(const auto& v:pets)if(v.guid==guid)for(const auto& [id,known]:v.spellBook.spells)
            if(known.type==LocalPetSpellType::Talent&&known.state!=LocalPetSpellState::Removed)
                for(const auto& e:kLocalPetTalentEffects)if(e.spell==id&&e.aura==4&&(id==53180u||id==53181u))improved+=e.amount;
        const int32_t slow=kLocalCowerSlowPct*(100+std::max(-100,improved))/100;
        factor*=float(100+slow)/100.f;
        break;
    }
    if(!petControls.empty())factor*=petNpcSlowFactor(guid); // 4.1078
    return factor;
}
/// 4.922 Bullheaded's 63896: MOD_DAMAGE_PERCENT_TAKEN on the pet.
uint32_t petBullheadedTaken(uint64_t guid,uint32_t damage)const {
    for(const auto& t:petTalentAuras)if(t.pet==guid&&t.kind==44&&t.remainingMs)damage=uint32_t(uint64_t(damage)*(100-std::min<uint32_t>(t.amount,100))/100);
    return damage;
}
/// 4.922 IMMUNE_TO_MOVEMENT_IMPAIRMENT_AND_LOSS_CONTROL_MASK: the pet's own control auras - Intercept's lockout, a
/// hide, a held cast - are the ones this realm keeps on a pet; they end.
void petBullheadedDispel(const LocalRealmPet& summon) {
    if(!petHiddens.empty())interruptPetHidden(summon.guid,kLocalAuraInterruptTakeDamage);
    if(!petControls.empty())std::erase_if(petControls,[&](const PetControl& c){return c.pet==summon.guid;}); // 4.1075 a creature's stun, root, fear, confuse
}
/// 4.922 Roar of Sacrifice: the pet's ally holds the SPLIT_DAMAGE_PCT; the share of a hit it takes goes to the pet.
LocalRealmPet* petRoarOfSacrifice(uint64_t ally,uint32_t& pct) {
    for(const auto& t:petTalentAuras)if(t.owner==ally&&t.kind==45&&t.remainingMs)if(auto* s=pet(t.pet);s&&!s->dead&&s->health){pct=t.amount;return s;}
    return nullptr;
}
bool petRoarCritImmune(uint64_t ally)const {
    return std::any_of(petTalentAuras.begin(),petTalentAuras.end(),[&](const PetTalentAura& t){return t.owner==ally&&t.kind==45&&t.remainingMs;});
}
/// 4.922 Intervene: Unit::GetMeleeHitRedirectTarget of the ally's ADD_CASTER_HIT_TRIGGER - the pet in the creature's
/// line of sight takes the attack and the aura's one charge is spent.
LocalRealmPet* petInterveneRedirect(const LocalRealmNpc& n,uint64_t victim) {
    for(auto& t:petTalentAuras) {
        if(t.owner!=victim||t.kind!=46||!t.remainingMs)continue;
        auto* s=pet(t.pet);
        if(!s||s->dead||!s->health||s->mapId!=n.mapId||s->instanceId!=n.instanceId)continue;
        if(!collision.empty()&&!collision.isInLineOfSight(n.mapId,n.x,n.y,n.z+2.f,s->x,s->y,s->z+2.f,false))continue;
        t.remainingMs=0;
        return s;
    }
    return nullptr;
}
/// 4.922 PetAI::UpdateAllies: the positive talents at a group member - Roar of Sacrifice on the master while it fights
/// (within 40 yd), Intervene on the master 8-25 yd away while a creature attacks it.
bool castPetAllyTalent(LocalRealmPet& summon,LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players) {
    if(summon.dead||!summon.health||owner.dead||!owner.health||owner.mapId!=summon.mapId||owner.instanceId!=summon.instanceId)return false;
    for(const auto spell:summon.spellBook.autocast) {
        const auto* a=localHunterPetAbility(spell);
        if(!a||(a->kind!=45&&a->kind!=46)||!summon.spellBook.hasSpell(a->spell)||summon.power<petAbilityCost(summon,*a))continue;
        if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(a->spell))continue;
        if(a->gcdMs)if(auto it=hunterPetGcdMs.find(summon.guid);it!=hunterPetGcdMs.end()&&it->second)continue;
        if(std::any_of(petTalentAuras.begin(),petTalentAuras.end(),[&](const PetTalentAura& t){return t.pet==summon.guid&&t.spell==a->spell;}))continue;
        const float squared=distance2(summon.x,summon.y,summon.z,owner.x,owner.y,owner.z);
        const float high=float(a->rangeCm)/100.f+2.f*kLocalDefaultCombatReach,low=float(a->radiusCm)/100.f;
        if(squared>high*high||squared<low*low)continue;
        const bool attacked=std::any_of(npcs.begin(),npcs.end(),[&](const LocalRealmNpc& n){return !n.dead&&n.targetGuid==owner.guid&&n.mapId==owner.mapId&&n.instanceId==owner.instanceId;});
        if(!attacked)continue;
        summon.power-=std::min(summon.power,petAbilityCost(summon,*a));
        if(a->gcdMs)hunterPetGcdMs[summon.guid]=a->gcdMs;
        if(a->cooldownMs)hunterPetCooldowns[summon.guid][a->spell]=petAbilityCooldownMs(owner,*a);
        if(a->kind==46) { // Spell::EffectCharge to the member
            const float angle=std::atan2(summon.y-owner.y,summon.x-owner.x);
            summon.x=owner.x+std::cos(angle)*kLocalDefaultCombatReach;summon.y=owner.y+std::sin(angle)*kLocalDefaultCombatReach;summon.z=owner.z;
            summon.orientation=std::atan2(owner.y-summon.y,owner.x-summon.x);
        }
        petTalentAuras.push_back({summon.guid,owner.guid,a->spell,a->kind,uint32_t(std::max(0,a->low)),a->durationMs,0,0,0});
        LocalCombatEvent event{0,summon.guid,owner.guid,a->spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.spellTypeMask=7;emitCombatEvent(event,players);
        return true;
    }
    return false;
}
/// 4.867 Spore Cloud's DynamicObject: every enemy inside holds the armour aura (refreshed each pulse while inside, gone
/// when it leaves or the cloud ends) and takes the PERIODIC_DAMAGE tick each amplitude - nature, its die and
/// spell_bonus_data's dot share of the pet's spell power; the periodic tick rolls no hit and ignores armour.
struct PetCloud { uint64_t pet=0,owner=0; uint32_t spell=0; uint64_t epoch=0; uint32_t mapId=0,instanceId=0; float x=0,y=0,z=0,radius=0; uint32_t remainingMs=0,elapsedMs=0; };
std::vector<PetCloud> petClouds;
void pulsePetCloud(const PetCloud& cloud,const std::vector<LocalRealmPlayer*>& players,bool tick) {
    auto* summon=pet(cloud.pet);auto* owner=player(cloud.owner,players);
    const auto* a=localHunterPetAbility(cloud.spell);const auto* d=content->spell(cloud.spell);
    if(!summon||summon->dead||summon->summonEpoch!=cloud.epoch||!owner||!a||!d||!d->unsupportedReason.empty())return;
    const bool hunter=localHunterPet(*summon);
    const float spellPower=hunter?localRangedAttackPower(*owner,*content)*kLocalHunterPetSpellPowerPct*(1.f+float(petWildHunt(*summon).second)/100.f)/100.f:0.f;
    for(auto& n:npcs) {
        if(n.dead||!n.health||n.mapId!=cloud.mapId||n.instanceId!=cloud.instanceId||!npcAttackableBy(*owner,n))continue;
        if(distance2(cloud.x,cloud.y,cloud.z,n.x,n.y,n.z)>cloud.radius*cloud.radius)continue;
        const auto* def=content->npc(n.entry);
        if(def&&localNpcImmuneToSpell(*def,n,*d,false))continue;
        applyCharacterDebuff(*owner,n,*d,0,d->durationMs);
        if(!tick)continue;
        if(def&&(def->immuneSchoolMask&a->schoolMask))continue;
        const float damage=float(a->low+int32_t(meleeRoll(uint32_t(std::max(0,a->high-a->low)))))+spellPower*float(a->dotSpMicro)/1e6f;
        damageNpcByPet(n,*summon,*owner,uint32_t(std::clamp(damage,0.f,1000000.f)),players,LocalMeleeOutcome::Hit,0,cloud.spell,true);
    }
    // P4 pet PvP the characters inside its owner may attack: the armour aura (applyHumanControl, refreshed each pulse) and the
    // periodic tick (petSpellDamageHuman's periodic arm: no hit roll, resilience, resist and absorbs).
    for(auto* o:players)if(auto* h=o?petHumanVictim(*summon,*owner,o->guid,players):nullptr;h&&!h->dead&&h->health&&h->mapId==cloud.mapId&&
        h->instanceId==cloud.instanceId&&distance2(cloud.x,cloud.y,cloud.z,h->x,h->y,h->z)<=cloud.radius*cloud.radius) {
        petAuraAtHuman(*owner,*h,*d,d->durationMs,LocalMeleeOutcome::Hit,players);
        if(!tick||h->dead)continue;
        const float damage=float(a->low+int32_t(meleeRoll(uint32_t(std::max(0,a->high-a->low)))))+spellPower*float(a->dotSpMicro)/1e6f;
        petSpellDamageHuman(*summon,*owner,*h,*d,uint32_t(std::clamp(damage,0.f,1000000.f)),LocalMeleeOutcome::Hit,players,false,true);
    }
}
void tickPetClouds(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& cloud:petClouds) {
        const auto* a=localHunterPetAbility(cloud.spell);const uint32_t interval=a?a->dotIntervalMs:0;
        auto left=std::min(elapsedMs,cloud.remainingMs);
        while(interval&&left) {
            const uint32_t step=std::min(left,interval-cloud.elapsedMs%interval);
            cloud.elapsedMs+=step;cloud.remainingMs-=step;left-=step;
            if(cloud.elapsedMs%interval==0)pulsePetCloud(cloud,players,true);
        }
        if(!interval)cloud.remainingMs=0;
    }
    std::erase_if(petClouds,[](const PetCloud& c){return !c.remainingMs;});
}
void tickPetTalentAuras(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& t:petTalentAuras) {
        auto elapsed=std::min(elapsedMs,t.remainingMs);t.remainingMs-=elapsed;
        auto* summon=pet(t.pet);
        if(!summon||summon->dead){t.remainingMs=0;continue;}
        while(t.intervalMs&&t.nextMs<=elapsed) {
            elapsed-=t.nextMs;t.nextMs=t.intervalMs;
            if(t.kind==14||t.kind==20) { // OBS_MOD_HEALTH: the percentage of the pet's maximum health
                const uint32_t amount=localPetTalentScaled(uint32_t(uint64_t(summon->maxHealth)*t.amount/100),petHealingTakenPct(*summon));
                const uint32_t effective=std::min(amount,summon->maxHealth-std::min(summon->health,summon->maxHealth));
                summon->health+=effective;
                emitCombatEvent({0,summon->guid,summon->guid,t.spell,summon->mapId,summon->instanceId,amount,effective,0,LocalCombatEventKind::PeriodicHeal},players);
                // the OBS_MOD_POWER (POWER_HAPPINESS) beside it: Bloodthirsty's 54131 2 % and Carrion Feeder's
                // 54045 20 % of the maximum happiness each tick (HandleObsModPowerAuraTick: amount * max / 100).
                if(const uint32_t happy=t.spell==54131?2u:t.spell==54045?20u:0u;happy&&localHunterPet(*summon))
                    summon->petHappiness=std::min<uint32_t>(kLocalPetHappinessMax,summon->petHappiness+kLocalPetHappinessMax*happy/100);
                // Spirit Bond's area aura holds on the master within 100 yd too: her own OBS_MOD_HEALTH tick.
                if(t.kind==20)if(auto* owner=player(t.owner,players);owner&&!owner->dead&&owner->health&&owner->mapId==summon->mapId&&owner->instanceId==summon->instanceId&&
                   distance2(owner->x,owner->y,owner->z,summon->x,summon->y,summon->z)<=100.f*100.f) {
                    const uint32_t gain=uint32_t(float(uint32_t(uint64_t(owner->maxHealth)*t.amount/100))*localPlayerHealingTakenMod(*owner,*content));
                    const uint32_t got=std::min(healAbsorb(*owner,gain),owner->maxHealth-std::min(owner->health,owner->maxHealth));owner->health+=got; // 4.1501 HealBySpell's CalcHealAbsorb
                    emitCombatEvent({0,summon->guid,owner->guid,t.spell,owner->mapId,owner->instanceId,gain,got,0,LocalCombatEventKind::PeriodicHeal},players);
                }
            } else if(t.kind==35) { // 4.845 Serenity Dust's PERIODIC_HEAL: its value and die
                const uint32_t amount=localPetTalentScaled(t.amount+(t.stacks?meleeRoll(t.stacks):0u),petHealingTakenPct(*summon));
                const uint32_t effective=std::min(amount,summon->maxHealth-std::min(summon->health,summon->maxHealth));
                summon->health+=effective;
                emitCombatEvent({0,summon->guid,summon->guid,t.spell,summon->mapId,summon->instanceId,amount,effective,0,LocalCombatEventKind::PeriodicHeal},players);
            } else if(t.kind==15) { // OBS_MOD_POWER on the master: its maximum mana's percentage
                auto* owner=player(t.owner,players);
                if(owner&&!owner->dead&&owner->maxMana&&owner->resourceType==LocalResourceType::Mana)
                    owner->mana=uint32_t(std::min<uint64_t>(owner->maxMana,uint64_t(owner->mana)+uint64_t(owner->maxMana)*t.amount/100));
            }
        }
        if(t.intervalMs&&elapsed)t.nextMs-=std::min(t.nextMs,elapsed);
    }
    std::erase_if(petTalentAuras,[](const PetTalentAura& t){return !t.remainingMs;});
}
/// 4.387 Heart of the Phoenix (spell_hun_pet_heart_of_the_phoenix): a dead pet
/// that holds no Weakened Heart (55711, 8 min) has its owner cast 54114 at it -
/// RESURRECT_NEW at 100 % - and takes the debuff; 55709's cooldown is 8 min.
std::unordered_map<uint64_t,uint32_t> petWeakenedHearts;
bool heartOfThePhoenix(LocalRealmPet& summon,const LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players,std::string& why) {
    constexpr uint32_t spell=55709,cooldownMs=480000,debuffMs=480000;
    if(!summon.spellBook.hasSpell(spell)){why="Your pet does not know that ability";return false;}
    if(!summon.dead){why="Your pet is not dead";return false;}
    if(owner.dead){why="You are dead";return false;}
    if(petWeakenedHearts.contains(summon.guid)){why="Your pet's heart is still weakened";return false;}
    if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(spell)){why="Your pet can't do that yet";return false;}
    summon.dead=false;summon.health=summon.maxHealth;hunterPetCorpseMs.erase(summon.guid);
    hunterPetCooldowns[summon.guid][spell]=cooldownMs;petWeakenedHearts[summon.guid]=debuffMs;
    LocalCombatEvent event{0,owner.guid,summon.guid,54114,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    event.spellTypeMask=7;emitCombatEvent(event,players);
    why="Your pet rises";return true;
}
void tickPetWeakenedHearts(uint32_t elapsedMs) {
    std::erase_if(petWeakenedHearts,[&](auto& e){e.second-=std::min(e.second,elapsedMs);return !e.second;});
}
/// 4.384 Last Stand's health (53479) held for its duration.
struct PetLastStand { uint64_t pet=0; uint32_t bonus=0,remainingMs=0; };
std::vector<PetLastStand> petLastStands;
uint32_t petLastStandBonus(uint64_t guid)const {
    for(const auto& s:petLastStands)if(s.pet==guid)return s.bonus;
    return 0;
}
struct PetTimedEffect { uint64_t pet=0; uint32_t spell=0,remainingMs=0,effectMs=0; int32_t value=0; };
std::vector<PetTimedEffect> petIntimidations,petWraths;
void tickPetTimedEffects(uint32_t elapsedMs) {
    for(auto& s:petLastStands)s.remainingMs-=std::min(s.remainingMs,elapsedMs);
    std::erase_if(petLastStands,[](const PetLastStand& s){return !s.remainingMs;});
    for(auto* list:{&petIntimidations,&petWraths}) {
        for(auto& e:*list)e.remainingMs-=std::min(e.remainingMs,elapsedMs);
        std::erase_if(*list,[](const PetTimedEffect& e){return !e.remainingMs;});
    }
}
uint32_t petDamageDoneAfterWrath(uint64_t guid,uint32_t damage)const {
    for(const auto& e:petWraths)if(e.pet==guid)damage=uint32_t(std::min<int64_t>(1000000,int64_t(damage)*(100+e.value)/100));
    return damage;
}
/// The charge spent on a landed hit: 24394's threat and a MOD_STUN (mechanic
/// 12) at the victim for its duration, unless the creature is immune.
void petIntimidationHit(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc& target,const std::vector<LocalRealmPlayer*>& players) {
    const auto it=std::find_if(petIntimidations.begin(),petIntimidations.end(),[&](const PetTimedEffect& e){return e.pet==summon.guid;});
    if(it==petIntimidations.end()||target.dead)return;
    const auto effect=*it;petIntimidations.erase(it);
    if(effect.value>0)addThreat(target,summon.guid,uint64_t(effect.value)*1000);
    const auto* def=content->npc(target.entry);
    if(!def||((def->immuneMechanicsMask>>12)&1u)||target.controls.size()>=kLocalMaxNpcControls)return;
    LocalNpcControl control{effect.spell,effect.effectMs,owner.guid,owner.positionRevision,uint8_t(LocalNpcControlKind::Stun)};
    std::erase_if(target.controls,[&](const LocalNpcControl& c){return c.spellId==effect.spell;});
    target.controls.push_back(control);
    localResetNpcSpellState(target);
    LocalCombatEvent applied{0,summon.guid,target.guid,effect.spell,target.mapId,target.instanceId,0,0,0,LocalCombatEventKind::ProcAura};
    applied.auraOwnerGuid=applied.auraCasterGuid=owner.guid;applied.auraApplied=true;applied.auraDurationMs=effect.effectMs;emitCombatEvent(applied,players);
    selectThreatTarget(target,players);
}
/// 4.128 SPELL_AURA_OPEN_STABLE holders and the time their aura has left.
std::vector<std::pair<uint64_t,uint32_t>> openStableAuras;
void tickOpenStableAuras(uint32_t elapsedMs) {
    for(auto& a:openStableAuras)a.second-=std::min(a.second,elapsedMs);
    std::erase_if(openStableAuras,[](const auto& a){return !a.second;});
}
