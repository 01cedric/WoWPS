#include "game/local_quest_extra_rewards.hpp"
#include "game/local_quest_xp.hpp"
#include "game/local_weapon_skill.hpp"
#include "game/local_item_pages.hpp"
#include "game/local_gossip_pois.hpp"
#include "game/local_item_durability.hpp"
#include "game/local_talents.hpp"
#include "game/local_quest_share.hpp"
#include "game/local_cooldowns.hpp"
#include "game/local_spell_range.hpp"
#include "game/local_aura_presentation.hpp"
#include "addons/local_framexml.hpp"
#include "game/shapeshift_forms.hpp"
#include "addons/local_framexml_lua.hpp"
#include "addons/local_auction_framexml_lua.hpp"
#include "addons/local_merchant_framexml_lua.hpp"
#include "addons/local_services_framexml_lua.hpp"
#include "addons/local_party_framexml_lua.hpp"
#include "addons/local_social_framexml_lua.hpp"
#include "addons/local_stable_framexml_lua.hpp"
#include "game/local_stable_owner_snapshot.hpp"
#include <ctime>
#include <cstdio>
#include "addons/lua_engine.hpp"
#include "game/local_realm.hpp"
#include "game/local_pet.hpp"
#include "game/local_services.hpp"
#include "game/local_mount.hpp"
#include "game/local_spell_equipment.hpp"
#include "game/local_runes.hpp"
#include "game/local_combo.hpp"
#include "game/game_handler.hpp"
#include "game/local_quest_dialogue.hpp"
#include "core/logger.hpp"
#include "ui/framexml_takeover.hpp"
#include <algorithm>
#include <map>
#include <cmath>
#include "core/app_clock.hpp"
#ifdef WOWEE_PS4
#include "platform/ps4/input_ps4.hpp"
#endif
extern "C" {
#include <lua.h>
#include <lauxlib.h>
}
namespace wowee::addons {
namespace {
void str(lua_State* L,const char* key,const std::string& s){lua_pushlstring(L,s.data(),s.size());lua_setfield(L,-2,key);}
void num(lua_State* L,const char* key,double n){lua_pushnumber(L,n);lua_setfield(L,-2,key);}
void flag(lua_State* L,const char* key,bool b){lua_pushboolean(L,b);lua_setfield(L,-2,key);}
}
std::string LocalFrameXml::itemIcon(uint32_t displayId) const {
    // The injected resolver first, then whatever the Lua bindings registered.
    // Both answer empty for a display id ItemDisplayInfo.dbc does not name, and
    // the shim turns that - and only that - into the question mark.
    if(itemIcon_)return itemIcon_(displayId);
    return ui::frameXmlItemIconPath(displayId);
}
void LocalFrameXml::install(LuaEngine& e,std::function<game::LocalRealm*()> realm,
        std::function<uint64_t()> target,std::function<void()> logout,std::function<void(uint64_t)> greeting,
        std::function<std::string(uint32_t)> itemIcon, game::GameHandler* handler) {
    reset();engine_=&e;realm_=std::move(realm);target_=std::move(target);logout_=std::move(logout);greeting_=std::move(greeting);
    itemIcon_=std::move(itemIcon);handler_=handler;
    if(handler_) handler_->setLocalAuctionRealm(realm_);
    auto* L=e.getState();lua_pushlightuserdata(L,this);lua_pushcclosure(L,command,1);
    lua_setglobal(L,"__WoWPSLocalCommand");
    lua_pushlightuserdata(L,this);lua_pushcclosure(L,socialCommand,1);lua_setglobal(L,"__WoWPSLocalSocialCommand");
    lua_pushlightuserdata(L,this);lua_pushcclosure(L,[](lua_State* state)->int {
        auto* bridge=static_cast<LocalFrameXml*>(lua_touserdata(state,lua_upvalueindex(1)));
        const char* name=luaL_checkstring(state,1);std::vector<std::string> args;
        for(int i=2;i<=lua_gettop(state);++i){const char* value=lua_tostring(state,i);args.emplace_back(value?value:"");}
        if(bridge->engine_)bridge->engine_->fireEvent(name,args);return 0;
    },1);lua_setglobal(L,"__WoWPSLocalSocialEvent");
    lua_pushlightuserdata(L,this);lua_pushcclosure(L,partyCommand,1);lua_setglobal(L,"__WoWPSLocalPartyCommand");
    lua_pushlightuserdata(L,this);lua_pushcclosure(L,[](lua_State* state)->int {
        const char* icon=luaL_optstring(state,1,"");ui::frameXmlSetCursorItem(icon);
        auto* bridge=static_cast<LocalFrameXml*>(lua_touserdata(state,lua_upvalueindex(1)));
        if(bridge->engine_)bridge->engine_->fireEvent("CURSOR_UPDATE");
        return 0;
    },1);lua_setglobal(L,"__WoWPSLocalBankCursorIcon");publish();
    installed_=e.executeSource(kLocalFrameXmlLua,"@WoWPS/LocalFrameXML.lua") &&
        e.executeSource(kLocalMerchantFrameXmlLua,"@WoWPS/LocalMerchantFrameXML.lua") &&
        e.executeSource(kLocalServicesFrameXmlLua,"@WoWPS/LocalServicesFrameXML.lua") &&
        e.executeSource(kLocalPartyFrameXmlLua,"@WoWPS/LocalPartyFrameXML.lua") &&
        e.executeSource(kLocalSocialFrameXmlLua,"@WoWPS/LocalSocialFrameXML.lua") &&
        e.executeSource(kLocalStableFrameXmlLua,"@WoWPS/LocalStableFrameXML.lua");
    if(!installed_)
        LOG_ERROR("[LOCAL_FRAMEXML] API bridge failed: ",e.lastError());
}
void LocalFrameXml::activate(bool enabled) {
    enabled_ = enabled && installed_;
    if (!enabled_ || !engine_) return;
    if (!engine_->executeString("assert(WoWPS_InstallLocalFrameXmlHooks(), 'retail bag/watch functions missing after FrameXML load')")) {
        enabled_ = false;
        LOG_ERROR("[LOCAL_FRAMEXML] post-load hooks failed: ", engine_->lastError());
        return;
    }
    publish();
    engine_->executeString("WoWPS_LocalPetPanel()");
    LOG_INFO("[LOCAL_FRAMEXML] post-load bag and quest hooks installed");
}
void LocalFrameXml::reset(){
stableRevision_=UINT64_MAX;stableUiRealm_=nullptr;
spellEventOwner_=0;spellEventKnown_.clear();spellBookTabs_.clear();
#ifdef WOWEE_PS4
platform::ps4::setInputMenuNavigation(platform::ps4::MenuOwner::FrameXml,false);
platform::ps4::setInputActionBars(false);
#endif
ui::frameXmlClearPadCursorAnchor();
questShareShown_=0;socialRevision_=UINT64_MAX;partyRevision_=partyRosterRevision_=0;partyInvite_=0;resurrectOffer_=0;craftSkill_=0;handler_=nullptr;installed_=false;closing_=false;enabled_=false;focus_=0;padFocus_.clear();navigationRoot_=0;phase_=DialoguePhase::None;pendingQuest_=0;pendingTurnIn_=false;missingNpcSeconds_=pendingQuestSeconds_=merchantRefreshSeconds_=0;padCrossHandled_=false;engine_=nullptr;realm_={};target_={};logout_={};greeting_={};itemIcon_={};changes_={};npc_=lastTarget_=revision_=0;selected_=0;timer_=0;}
bool LocalFrameXml::ready() const {
    if(!ui::frameXmlActive() || !enabled_ || !engine_ || !realm_ || !realm_()) return false;
    auto& tree=engine_->widgets();return tree.findByName("MainMenuBar") && tree.findByName("PlayerFrame");
}
namespace {
struct LocalCollection {
    uint32_t critter=0;
    bool controlled=false, hunter=false;
};
LocalCollection collectionFor(const game::LocalRealm& realm,const game::LocalRealmPlayer& p) {
    LocalCollection result;
    for (const auto& pet:realm.pets()) {
        if (pet.ownerGuid!=p.guid || pet.kind!=game::LocalPetKind::Controlled ||
            pet.mapId!=p.mapId || pet.instanceId!=p.instanceId) continue;
        result.controlled=true;
        result.hunter=pet.petType==1;
        break;
    }
    for (const auto& npc:realm.npcs()) {
        if (npc.npcCompanion && npc.npcSummoner==p.guid && !npc.npcUnsummoned &&
            !npc.npcDespawned && !npc.dead && npc.mapId==p.mapId && npc.instanceId==p.instanceId) {
            result.critter=npc.entry;
            break;
        }
    }
    return result;
}
bool collectionChanged(lua_State* L,const LocalCollection& c) {
    if(!L)return false;
    lua_getglobal(L,"__WoWPSLocal");
    if(!lua_istable(L,-1)){lua_pop(L,1);return true;}
    lua_getfield(L,-1,"critter");lua_getfield(L,-2,"controlledPet");lua_getfield(L,-3,"hunterPet");
    const bool different=lua_tonumber(L,-3)!=c.critter || bool(lua_toboolean(L,-2))!=c.controlled ||
                         bool(lua_toboolean(L,-1))!=c.hunter;
    lua_pop(L,4);
    return different;
}
}
void LocalFrameXml::publish() {
    if(!engine_ || !realm_) return;
    auto* realm=realm_();auto* p=realm?realm->localPlayer():nullptr;
    auto* L=engine_->getState();if(!L)return;
    if(!p){lua_pushnil(L);lua_setglobal(L,"__WoWPSLocal");return;}
    // Change-gated snapshot (at most every 200ms); APIs never copy the world.
    const auto& c=realm->content();const int top=lua_gettop(L);lua_newtable(L);
    snapshotTime_=core::appTimeSeconds();num(L,"time",snapshotTime_);
    str(L,"name",p->name);str(L,"bankOwner",std::to_string(p->guid));str(L,"bankNpc",std::to_string(npc_));num(L,"money",p->money);num(L,"xp",p->xp);num(L,"xpMax",p->xpToLevel);
    num(L,"formSpell",p->formSpellId);num(L,"formId",game::localActiveForm(*p)?game::localActiveForm(*p)->form:0);
    num(L,"comboPoints",p->comboPoints);str(L,"comboTarget",std::to_string(p->comboTarget));
    num(L,"level",p->level);num(L,"selected",selected_);flag(L,"dead",p->dead);num(L,"mountedSpell",p->mountSpellId);
    // IsCurrentAction / IsAutoRepeatAction: the spell being cast or queued for the next swing, the melee
    // auto attack, the ranged auto-repeat.
    num(L,"castingSpell",p->castingSpellId);num(L,"nextSwingSpell",p->nextSwingSpellId);
    flag(L,"autoAttack",p->attackTarget!=0);flag(L,"autoRepeat",p->rangedTarget!=0);num(L,"autoRepeatSpell",p->rangedTarget?p->rangedAutoSpellId:0);
    const auto collection=collectionFor(*realm,*p);
    flag(L,"controlledPet",collection.controlled);flag(L,"hunterPet",collection.hunter);
    num(L,"critter",collection.critter);
    flag(L,"ghost",p->ghost);flag(L,"corpseValid",p->corpseValid);
    flag(L,"canReclaimCorpse",realm->canReclaimCorpse());
    {   // 4.34 the resurrection offered to the dead character (ResurrectGetOfferer).
        std::string caster;
        if(p->dead&&p->resurrectGuid)for(const auto& other:realm->players())if(other.guid==p->resurrectGuid){caster=other.name;break;}
        str(L,"resurrectCaster",caster);flag(L,"resurrectOffered",p->dead&&p->resurrectGuid);
    }
    num(L,"health",p->health);num(L,"maxHealth",p->maxHealth);num(L,"power",p->mana);num(L,"maxPower",p->maxMana);
    const game::LocalRealmNpc* npc=nullptr;
    for(const auto& n:realm->npcs())if(n.guid==npc_){npc=&n;break;}
    // 2.71: a quest-giver gameobject partner.
    game::LocalRealmNpc objectPartner;
    if(!npc&&npc_&&realm->dialogueTarget(npc_,objectPartner))npc=&objectPartner;
    {   // 4.1005 a shared quest's giver is the sharing party member.
        std::string giver=npc?npc->name:"";
        if(!npc&&p->questShareId)for(const auto& other:realm->players())if(other.guid==p->questShareFrom){giver=other.name;break;}
        str(L,"npcName",giver);
    }
    {
        const auto& v=realm->stableOwnerSnapshot();
        const bool open=phase_==DialoguePhase::Stable&&v.master==npc_&&v.owner==p->guid&&
            v.map==p->mapId&&v.instance==p->instanceId&&v.positionRevision==p->positionRevision&&
            game::validLocalStableOwnerView(v)&&v.master;
        lua_newtable(L);flag(L,"open",open);num(L,"slots",open?v.purchasedSlots:0);
        flag(L,"priceKnown",open&&v.nextSlotPrice.has_value());
        if(open&&v.nextSlotPrice)num(L,"price",*v.nextSlotPrice);
        lua_newtable(L);int index=0;
        if(open)for(const auto& pet:v.pets) {
            lua_newtable(L);num(L,"petNumber",pet.petNumber);num(L,"entry",pet.creatureId);
            num(L,"level",pet.level);str(L,"name",pet.name);flag(L,"active",pet.active);
            lua_rawseti(L,-2,++index);
        }
        lua_setfield(L,-2,"pets");lua_setfield(L,-2,"stable");
    }
    flag(L,"banker",npc && npc->banker);flag(L,"bankOpen",phase_==DialoguePhase::Bank);
    flag(L,"innkeeper",npc && npc->innkeeper);
    flag(L,"petitioner",npc && npc->petitioner); // 4.962
    flag(L,"tabardDesigner",npc && npc->tabardDesigner); // 4.1071
    flag(L,"classTrainer",npc && npc->classTrainer);flag(L,"trainer",npc && (npc->professionTrainer || npc->classTrainer));flag(L,"tradeTrainer",npc && npc->professionTrainer && npc->trainerSkill!=762);flag(L,"trainerOpen",phase_==DialoguePhase::Trainer);
    num(L,"talentResetCost",game::localNextResetTalentsCost(*p,uint32_t(std::time(nullptr)))); // 4.1008
    num(L,"ridingSkill",p->ridingSkill);flag(L,"onTaxi",p->flight.active);
    flag(L,"flightMaster",npc && npc->flightMaster);
    flag(L,"taxiKnown",npc && std::find(p->knownTaxiNodes.begin(),p->knownTaxiNodes.end(),npc->taxiNodeId)!=p->knownTaxiNodes.end());
    lua_newtable(L);int flightIndex=0;
    if(npc && npc->flightMaster)for(auto id:realm->flightDestinations()){
        // a destination may lie several legs away: its price is the route's total (ceil(total x discount)).
        const auto* node=realm->travel().node(id);const auto legs=realm->travel().route(npc->taxiNodeId,id,p->knownTaxiNodes);
        uint32_t rawCost=0;for(const auto* leg:legs)rawCost+=leg->cost;
        if(node && !legs.empty()){lua_newtable(L);num(L,"id",id);num(L,"cost",realm->flightCost(npc_,rawCost));num(L,"hops",double(legs.size()));str(L,"name",node->name);lua_rawseti(L,-2,++flightIndex);}
    }lua_setfield(L,-2,"flights");
    num(L,"trainerSkill",npc?npc->trainerSkill:0);num(L,"craftSkill",craftSkill_);
    lua_newtable(L);
    // the bank's 28 slots (1-28) and its bags' cells (29 + bag * 36 + slot).
    for(uint32_t bankIndex=1;bankIndex<=game::kLocalBankCells;++bankIndex){
        const auto* cell=game::localBankCell(*p,bankIndex);if(!cell||!cell->itemId)continue;const auto& slot=*cell;
        const auto* def=c.item(slot.itemId);if(!def)continue;
        lua_newtable(L);num(L,"id",slot.itemId);num(L,"count",slot.count);num(L,"maxStack",def->stack);str(L,"name",def->name);str(L,"icon",itemIcon(def->displayId));
        flag(L,"bag",game::localBagItem(slot.itemId)!=nullptr);
        lua_rawseti(L,-2,int(bankIndex));
    }lua_setfield(L,-2,"bank");
    lua_newtable(L);for(uint8_t b=0;b<game::kLocalBankBagCount;++b)if(p->bankBags[b].itemId){const auto* item=c.item(p->bankBags[b].itemId);lua_newtable(L);
        num(L,"id",p->bankBags[b].itemId);num(L,"slots",game::localBankBagCells(*p,b));num(L,"family",game::localBankBagFamily(*p,b));
        str(L,"name",item?item->name:"Bag");str(L,"icon",itemIcon(item?item->displayId:0));flag(L,"empty",game::localBankBagEmpty(*p,b));
        lua_rawseti(L,-2,b+1);}lua_setfield(L,-2,"bankContainers");
    num(L,"bankBagSlots",p->bankBagSlots);num(L,"bankSlotCost",p->bankBagSlots<game::kLocalBankBagCount?game::kLocalBankBagSlotPrices[p->bankBagSlots]:0);
    lua_newtable(L);int professionIndex=0;
    for(const auto& skill:p->professions){const auto* line=game::localProfession(realm->skillLines(),skill.skillId);if(!line)continue;
        lua_newtable(L);num(L,"id",skill.skillId);str(L,"name",line->name);num(L,"rank",skill.current);num(L,"max",skill.max);
        flag(L,"primary",line->category==game::kLocalSkillCategoryProfession);lua_rawseti(L,-2,++professionIndex);
    }lua_setfield(L,-2,"professions");
    // the weapon skills of the known proficiencies, unarmed and defense (PLAYER_SKILL_INFO), value and level maximum.
    {lua_newtable(L);int combatIndex=0;std::vector<uint16_t> lines{game::kLocalSkillDefense,game::kLocalSkillUnarmed};
        for(const auto id:p->knownSpells)if(const auto* d=c.spell(id);d&&d->proficiencySkill&&game::localCombatSkillName(d->proficiencySkill)&&
            std::find(lines.begin(),lines.end(),d->proficiencySkill)==lines.end())lines.push_back(d->proficiencySkill);
        std::sort(lines.begin()+2,lines.end());
        for(const auto skill:lines){lua_newtable(L);num(L,"id",skill);str(L,"name",game::localCombatSkillName(skill));
            num(L,"rank",game::localCombatSkillValue(*p,skill));num(L,"max",game::localSkillMaxForLevel(*p));lua_rawseti(L,-2,++combatIndex);}
        lua_setfield(L,-2,"combatSkills");}
    lua_newtable(L);int recipeIndex=0;
    for(auto id:p->knownRecipes){const auto* recipe=c.recipe(id);if(!recipe || recipe->skillId!=craftSkill_)continue;
        const auto* product=c.item(recipe->createdItemId);lua_newtable(L);num(L,"id",id);str(L,"name",recipe->name);
        num(L,"itemId",recipe->createdItemId);num(L,"made",recipe->createdCount);str(L,"icon",itemIcon(product?product->displayId:0));
        flag(L,"enchant",recipe->enchantSpell!=0); // 4.983 cast at an item of the caster's
        {   // 4.1002 GetTradeSkillCooldown: the recipe's or its category's cooldown still running (real time).
            const uint32_t now=uint32_t(std::time(nullptr)),categoryKey=recipe->category?(recipe->category|0x80000000u):0u;uint32_t ready=0;
            for(const auto& cd:p->craftCooldowns)if(cd.readyAt>now&&(cd.key==recipe->spellId||(categoryKey&&cd.key==categoryKey)))ready=std::max(ready,cd.readyAt);
            num(L,"cooldown",ready?double(ready-now):0.0);
        }
        const auto learned=std::find_if(p->professions.begin(),p->professions.end(),[&](const auto& s){return s.skillId==craftSkill_;});
        num(L,"chance",learned!=p->professions.end()?game::localCraftSkillChance(*recipe,learned->current):0);
        str(L,"unavailable",!recipe->unsupportedReason.empty()?recipe->unsupportedReason:
            !game::localRecipeAllows(*recipe,*p)?"This recipe is not available to your race or class":"");
        lua_newtable(L);int toolIndex=0;
        for(auto tool:recipe->tools)if(tool){const auto* definition=c.item(tool);lua_newtable(L);
            str(L,"name",definition?definition->name:"Item #"+std::to_string(tool));
            flag(L,"have",std::any_of(p->inventory.begin(),p->inventory.end(),[&](const auto& stack){return stack.itemId==tool && stack.count;}));
            lua_rawseti(L,-2,++toolIndex);
        }lua_setfield(L,-2,"tools");
        lua_newtable(L);int reagentIndex=0;
        uint32_t available=game::localRecipeAllows(*recipe,*p) && game::localRecipeHasTools(*recipe,*p) &&
            learned!=p->professions.end() && learned->current>=recipe->requiredSkill?20:0;
        for(const auto& reagent:recipe->reagents){const auto* item=c.item(reagent.itemId);
            const uint32_t have=game::localRecipeReagentCount(*recipe,*p,reagent.itemId);
            available=std::min(available,have/reagent.count);lua_newtable(L);str(L,"name",item?item->name:"Item");
            str(L,"icon",itemIcon(item?item->displayId:0));num(L,"need",reagent.count);num(L,"have",have);num(L,"id",reagent.itemId);
            lua_rawseti(L,-2,++reagentIndex);
        }lua_setfield(L,-2,"reagents");num(L,"available",available);lua_rawseti(L,-2,++recipeIndex);
    }lua_setfield(L,-2,"recipes");
    lua_newtable(L);int serviceIndex=0;
    auto service=[&](const char* action,uint32_t id,const std::string& name,uint32_t cost,uint32_t level=0,
                     const std::string& skillName=std::string{},uint32_t skill=0,bool available=true,bool skillMet=true){
        lua_newtable(L);str(L,"action",action);num(L,"id",id);str(L,"name",name);num(L,"cost",cost);
        num(L,"level",level);str(L,"skillName",skillName);num(L,"skill",skill);flag(L,"available",available);flag(L,"skillMet",skillMet);
        lua_rawseti(L,-2,++serviceIndex);
    };
    // a weapon master (a profession-flagged trainer) offers its weapon skills here too.
    if(npc && (npc->classTrainer || npc->professionTrainer))for(const auto& offer:realm->trainerSpellOffers(npc_))if(const auto* spell=c.spell(offer.spellId)){
        // the offer's price and level: a reference trainer's
        // trainer_spell row (MoneyCost less the reputation discount, ReqLevel),
        // else the level the local gate uses and its local price.
        service("learn_spell",offer.spellId,spell->name,offer.cost,offer.level);
        if(serviceIndex>=256)break;
    }
    if(npc && npc->professionTrainer && npc->trainerSkill==762)for(const auto& rank:game::LocalRidingRanks){
        if(p->ridingSkill<rank.skill)service("train_riding",rank.skill,rank.name,rank.cost,rank.level,"Riding",rank.previous,
            p->ridingSkill==rank.previous && p->level>=rank.level,p->ridingSkill>=rank.previous);
        // Cold Weather Flying.
        if(!p->coldWeatherFlying)service("train_riding",game::kLocalColdWeatherFlyingSpell,"Cold Weather Flying",game::kLocalColdWeatherFlyingCost,
            game::kLocalColdWeatherFlyingLevel,"Riding",225,p->ridingSkill>=225&&p->level>=game::kLocalColdWeatherFlyingLevel,p->ridingSkill>=225);
    }
    if(npc && npc->professionTrainer){
        const auto* line=game::localProfession(realm->skillLines(),npc->trainerSkill);
        const auto known=std::find_if(p->professions.begin(),p->professions.end(),[&](const auto& s){return s.skillId==npc->trainerSkill;});
        // the trainer's own offers: a reference trainer's trainer_spell
        // rows (price less the reputation discount, level and skill), else the
        // local schedule.
        if(line && known==p->professions.end()){
            size_t primaryCount=0;for(const auto& other:p->professions){const auto* d=game::localProfession(realm->skillLines(),other.skillId);if(d && d->category==game::kLocalSkillCategoryProfession)++primaryCount;}
            if(const auto offer=realm->trainerRankOffer(npc_,line->id))
                service("learn_profession",line->id,line->name,offer->cost,offer->level,{},0,
                    offer->available && p->professions.size()<game::LocalGameplay::MaxProfessions &&
                    (line->category!=game::kLocalSkillCategoryProfession || primaryCount<realm->maxPrimaryProfessions())); // MaxPrimaryTradeSkill (Solo-Balance: 11)
        }
        if(known!=p->professions.end()){
            if(const auto offer=realm->trainerRankOffer(npc_,known->skillId)){
                const auto* rank=game::localNextProfessionRank(known->max);
                const bool skillMet=offer->reference?known->current>=offer->requiredSkill:known->current+25>=known->max;
                service("train_rank",known->skillId,rank?rank->name:"Rank",offer->cost,offer->level,
                    line?line->name:"Skill",offer->requiredSkill,offer->available,skillMet);
            }
            for(const auto& offer:realm->trainerRecipeOffers(npc_))if(const auto* recipe=c.recipe(offer.spellId)) {
                service("learn_recipe",recipe->spellId,recipe->name,offer.cost,0,line?line->name:"Skill",offer.requiredSkill,p->knownRecipes.size()<game::LocalGameplay::MaxRecipes);
                if(serviceIndex>=256)break;
            }
        }
    }lua_setfield(L,-2,"training");
    // 2.40: the creature's gossip page (its npc_text, the admitted options,
    // a script's offered quest) as the authority holds it for this player.
    {
        const auto& gossip=p->gossip;const bool here=npc&&gossip.open()&&gossip.npcGuid==npc->guid;
        std::string greeting;
        if(here&&!gossip.questMenu&&gossip.textId&&gossip.textId!=game::kLocalGossipDefaultText) {
            game::LocalGossipText text;
            if(realm->gossipText(gossip.textId,text))greeting=game::localGossipPageText(*p,text,gossip.revision);
        }
        if(greeting.empty()&&npc)greeting=game::localNpcGreeting(*p,*npc,c);
        str(L,"greeting",greeting);
        num(L,"gossipMenu",here?gossip.menuId:0);num(L,"gossipRevision",here?gossip.revision:0);num(L,"gossipOffered",here?gossip.offeredQuestId:0);
        lua_newtable(L);int optionIndex=0;
        if(here&&!gossip.questMenu)for(const auto& o:gossip.options){
            lua_newtable(L);num(L,"id",o.id);num(L,"icon",o.icon);num(L,"type",o.type);str(L,"text",o.text);str(L,"boxText",o.boxText);num(L,"boxMoney",o.boxMoney);
            lua_rawseti(L,-2,++optionIndex);
        }
        lua_setfield(L,-2,"gossipOptions");
    }
    if (npc && (npc->vendor || npc->repairer)) {
        lua_newtable(L);flag(L,"vendor",npc->vendor);flag(L,"repair",npc->repairer);
        {   // 4.976 GetRepairAllCost: Player::DurabilityRepairAll's price before the reputation discount.
            uint64_t cost=0;auto copy=*p;game::normalizeLocalInventory(copy);
            for(const auto& stack:copy.inventory)if(stack.instance.maxDurability&&stack.instance.curDurability<stack.instance.maxDurability)
                cost+=game::localDurabilityRepairCost(stack.itemId,stack.instance.curDurability,stack.instance.maxDurability,1.0f);
            num(L,"repairCost",double(std::min<uint64_t>(cost,2000000000u)));
        }
        {   // 4.997 CanGuildBankRepair / GetGuildBankWithdrawMoney: GR_RIGHT_WITHDRAW_REPAIR and today's allowance.
            const auto& g=realm->guildView();const bool may=g.id&&g.rank<g.ranks.size()&&(g.ranks[g.rank].rights&game::kLocalGuildRightWithdrawRepair)&&g.bankMoney;
            const uint64_t allowance=may?std::min<uint64_t>(g.bankMoney,g.remaining[game::kLocalGuildBankMaxTabs]):0;
            flag(L,"guildRepair",may&&allowance);num(L,"guildWithdraw",double(std::min<uint64_t>(allowance,2000000000u)));
        }
        flag(L,"open",phase_==DialoguePhase::Merchant);
        lua_newtable(L);int merchantIndex=0;
        if (phase_==DialoguePhase::Merchant) for (auto itemId : realm->vendorStock(npc_)) {
            const auto* source=c.item(itemId);if(!source)continue;
            // A subsequent catalog read may evict the source definition.
            const auto definition=*source;
            const auto bundle=game::localVendorBuyCount(itemId);
            // an ExtendedCost offer: its honor, arena points and turn-in items, and coin
            // only with ITEM_FLAG2_DONT_IGNORE_BUY_PRICE (SendListInventory's IsGoldRequired price).
            bool goldToo=true;const auto cost=realm->vendorExtendedCost(itemId,npc_,&goldToo);
            lua_newtable(L);num(L,"id",itemId);str(L,"name",definition.name);
            str(L,"icon",itemIcon(definition.displayId));num(L,"stack",definition.stack);
            num(L,"bundle",bundle);num(L,"price",goldToo?game::localVendorBuyPrice(definition,bundle):0);
            if(cost) {
                lua_newtable(L);num(L,"honor",cost->honorPoints);num(L,"arena",cost->arenaPoints);
                lua_newtable(L);int costIndex=0;
                for(size_t k=0;k<cost->items.size();++k) {
                    if(!cost->items[k])continue;
                    const auto* turnIn=c.item(cost->items[k]);
                    lua_newtable(L);num(L,"id",cost->items[k]);num(L,"count",cost->counts[k]);
                    str(L,"name",turnIn?turnIn->name:std::string());str(L,"icon",itemIcon(turnIn?turnIn->displayId:0));
                    lua_rawseti(L,-2,++costIndex);
                }
                lua_setfield(L,-2,"items");lua_setfield(L,-2,"cost");
            }
            num(L,"remaining",realm->vendorRemaining(itemId,npc_));lua_rawseti(L,-2,++merchantIndex);
        }
        lua_setfield(L,-2,"items");
        lua_newtable(L);int buybackIndex=0;
        const auto buyback=phase_==DialoguePhase::Merchant ? realm->vendorBuyback(npc_) : std::vector<game::LocalMerchantBuyback>{};
        // Retail's compact buyback button uses GetNumBuybackItems() as the
        // newest entry. The durable authority ledger itself is newest first.
        for(auto it=buyback.rbegin();it!=buyback.rend();++it) {
            const auto* source=c.item(it->itemId);if(!source)continue;const auto definition=*source;
            lua_newtable(L);num(L,"id",it->id);num(L,"itemId",it->itemId);num(L,"count",it->count);num(L,"price",it->price);
            str(L,"name",definition.name);str(L,"icon",itemIcon(definition.displayId));lua_rawseti(L,-2,++buybackIndex);
        }
        lua_setfield(L,-2,"buyback");lua_setfield(L,-2,"merchant");
    }
    lua_newtable(L);
    std::vector<game::LocalQuestDefinition> quests;
    for(const auto& progress:p->quests)if(const auto* q=c.quest(progress.id)) quests.push_back(*q);
    if(npc)for(const auto& q:realm->questsFor(*npc))
        if(game::localQuestOffered(*p,*npc,q) && std::none_of(quests.begin(),quests.end(),[&](const auto& a){return a.id==q.id;}))quests.push_back(q);
    const uint32_t scriptOffered=npc&&p->gossip.open()&&p->gossip.npcGuid==npc->guid?p->gossip.offeredQuestId:0;
    if(scriptOffered&&std::none_of(quests.begin(),quests.end(),[&](const auto& a){return a.id==scriptOffered;}))
        if(const auto* q=c.quest(scriptOffered))quests.push_back(*q);
    if(p->questShareId&&std::none_of(quests.begin(),quests.end(),[&](const auto& a){return a.id==p->questShareId;})) // 4.1005
        if(const auto* q=c.quest(p->questShareId))quests.push_back(*q);
    for(const auto& q:quests){
        lua_newtable(L);num(L,"id",q.id);str(L,"title",q.title);str(L,"description",q.description);
        num(L,"level",q.minLevel);num(L,"money",game::localQuestRewardMoney(q.id,p->level,q.money)+(p->level>=80?game::localQuestMaxLevelMoney(q.id,q.xp):0u));num(L,"xp",p->level<80?[&]{const float rate=realm->effectiveSoloBalance().active()&&realm->effectiveSoloBalance().reducedXp?game::kLocalSoloXpRate:1.f; // Rate.XP.Quest (Solo-Balance)
            const uint32_t xp=game::localQuestXpValue(q.id,p->level,q.xp);return rate==1.f?xp:uint32_t(float(xp)*rate);}():0u); // 4.1015
        const auto* progress=game::localQuestProgress(*p,q.id);
        flag(L,"active",progress);flag(L,"complete",progress && progress->status==game::LocalQuestStatus::Complete);flag(L,"failed",progress && progress->status==game::LocalQuestStatus::Failed); // 4.1025
        // the timed quest's seconds left, and the honor, talents and arena points the reward adds.
        for(const auto& [quest,end]:p->questTimers)if(quest==q.id){const auto now=uint32_t(std::time(nullptr));num(L,"timeLeft",end>now?end-now:0);}
        if(const auto* extra=game::localQuestExtraReward(q.id)){num(L,"rewardHonor",game::localQuestRewardHonor(*extra,p->level));num(L,"rewardTalents",extra->talents);num(L,"rewardArena",extra->arenaPoints);}
        flag(L,"offered",(npc && (game::localQuestOffered(*p,*npc,q) || (q.id==scriptOffered && !progress))) || (q.id==p->questShareId && !progress));
        flag(L,"sharable",game::localQuestSharable(q.id)); // 4.1005 GetQuestLogPushable
        lua_newtable(L);int i=0;
        for(const auto& o:q.objectives){lua_newtable(L);
            const auto* item=c.item(o.entry);const auto* mob=c.npc(o.entry);
            const bool pvp=o.type==game::LocalQuestObjective::Type::Pvp; // P15 "Players slain" (the client's "player" leaderboard type)
            const bool textual=pvp||o.type==game::LocalQuestObjective::Type::Script||o.type==game::LocalQuestObjective::Type::Event||o.type==game::LocalQuestObjective::Type::Object;
            str(L,"text",textual?o.text:o.type==game::LocalQuestObjective::Type::Collect?(item?item->name:"Item"):(mob?mob->name:"Target"));
            str(L,"type",pvp?"player":textual?"event":o.type==game::LocalQuestObjective::Type::Collect?"item":"monster");
            num(L,"count",o.count);num(L,"done",progress && size_t(i)<progress->progress.size()?progress->progress[i]:0);
            lua_rawseti(L,-2,++i);
        }lua_setfield(L,-2,"objectives");
        const auto rewardRow=[&](const game::LocalItemStack& reward){
            const auto* item=c.item(reward.itemId);lua_newtable(L);
            num(L,"id",reward.itemId);num(L,"count",reward.count);str(L,"name",item?item->name:"Item");
            str(L,"icon",itemIcon(item?item->displayId:0));
        };
        if(q.rewardItem){rewardRow({q.rewardItem,q.rewardCount});lua_setfield(L,-2,"reward");}
        lua_newtable(L);for(size_t index=0;index<game::localQuestRewardCount(q);++index){
            rewardRow(game::localQuestRewardAt(q,index));lua_rawseti(L,-2,int(index+1));
        }lua_setfield(L,-2,"rewards");
        lua_newtable(L);for(size_t index=0;index<q.rewardChoices.size();++index){
            rewardRow(q.rewardChoices[index]);lua_rawseti(L,-2,int(index+1));
        }lua_setfield(L,-2,"choices");
        lua_rawseti(L,-2,q.id);
    }lua_setfield(L,-2,"quests");
    lua_newtable(L);int formIndex=0;
    std::unordered_set<uint32_t> learnedForms(p->knownSpells.begin(),p->knownSpells.end());
    for(const auto& f:game::knownShapeshiftForms(p->classId,learnedForms)){
        const auto* d=c.spell(f.spellId);if(!d||!d->formId||!d->unsupportedReason.empty())continue;
        lua_newtable(L);num(L,"id",f.spellId);num(L,"form",f.formId);str(L,"name",d->name);str(L,"icon",d->iconPath);
        flag(L,"active",p->formSpellId==f.spellId);lua_rawseti(L,-2,++formIndex);
    }lua_setfield(L,-2,"forms");
    flag(L,"hasHome",p->hasHome);num(L,"hearthCooldown",p->hearthCooldown);flag(L,"inFlight",p->flight.active);
    lua_newtable(L);int i=0;for(const auto& q:p->quests){lua_pushnumber(L,q.id);lua_rawseti(L,-2,++i);}lua_setfield(L,-2,"log");
    const auto bagLayout=game::localInventoryLayout(*p);
    lua_newtable(L);i=0;for(const auto& s:p->inventory){const auto* item=c.item(s.itemId);lua_newtable(L);
        num(L,"id",s.itemId);num(L,"count",s.count);str(L,"name",item?item->name:"Item");num(L,"equip",item?item->inventoryType:0);flag(L,"restores",item && (item->heal || item->mana));flag(L,"readable",game::localItemPageStart(s.itemId)!=nullptr); // 4.1027
        // The artwork the bag draws. Every stack answered a question mark before
        // this, because the snapshot carried the display id nowhere.
        str(L,"icon",itemIcon(item?item->displayId:0));num(L,"maxStack",item?item->stack:1);
        flag(L,"bag",game::localBagItem(s.itemId)!=nullptr); // 4.1004 equips into a bag slot
        lua_rawseti(L,-2,bagLayout[i++]+1);}lua_setfield(L,-2,"bags");
    // the four bag slots: the bag, its cells and family (GetContainerNumSlots, GetBagName, the bag bar).
    lua_newtable(L);for(uint8_t b=0;b<game::kLocalBagCount;++b)if(p->bags[b].itemId){const auto* item=c.item(p->bags[b].itemId);lua_newtable(L);
        num(L,"id",p->bags[b].itemId);num(L,"slots",game::localBagCells(*p,b));num(L,"family",game::localBagFamily(*p,b));
        str(L,"name",item?item->name:"Bag");str(L,"icon",itemIcon(item?item->displayId:0));flag(L,"empty",game::localBagEmpty(*p,b));
        lua_rawseti(L,-2,b+1);}lua_setfield(L,-2,"containers");
    // the spellbook's tabs as the 3.3.5a client builds them from SkillLineAbility.dbc: General (tab 1,
    // always present) holds every known spell whose skill line is not a class line - racials, weapon and
    // armor skills, riding, professions' base spells - and each SkillLine category 7 (class) line the
    // character knows something in gets a tab of its own, named and pictured from SkillLine.dbc. The class
    // lines go in name order, which is the talent tree order for all ten classes (Arcane, Fire, Frost;
    // Arms, Fury, Protection; Blood, Frost, Unholy ...); spells within a tab by name. The spellbook slots
    // (GetSpellName(i, BOOKTYPE_SPELL)) follow this order. Before, one "Spells" tab held all of them.
    // highestRankOffset / highestRankNumSpells equal offset / numSpells, and that matches the original's
    // default view: the realm keeps a learned rank in place of the one it supersedes (supercededHere, as the
    // reference's Player::learnSpell makes the old rank inactive), so the known list is already the highest-rank
    // list and GetKnownSlotFromHighestRankSlot is the identity. Deviation: with ShowAllSpellRanks checked the
    // original also pages the inactive lower ranks; the realm does not keep them, so the same list shows.
    // Cooldowns, targets and resources change much more frequently than
    // the spell list. Reuse the sorted tabs only for the same owner and ids.
    bool rebuildBook=spellBookTabs_.empty() || spellEventOwner_!=p->guid ||
        spellEventKnown_.size()!=p->knownSpells.size();
    if (!rebuildBook) for (auto id : p->knownSpells)
        if (!std::binary_search(spellEventKnown_.begin(),spellEventKnown_.end(),id)) {
            rebuildBook=true; break;
        }
    if(rebuildBook) {
        spellBookTabs_.clear();
        if(handler_){handler_->loadSkillLineDbc();handler_->loadSkillLineAbilityDbc();handler_->loadTalentDbc();}
        SpellBookTabView general{"General","Interface\\Icons\\INV_Misc_Book_09",{}};
        std::map<std::string,SpellBookTabView> classLines;
        for(auto id:p->knownSpells){
            if(!c.spell(id))continue;
            uint32_t line=0;
            if(handler_){
                const auto& lines=handler_->spellToSkillLineRef();const auto& cats=handler_->skillLineCategoriesRef();
                if(const auto it=lines.find(id);it!=lines.end())
                    if(const auto ct=cats.find(it->second);ct!=cats.end()&&ct->second==7)line=it->second;
            }
            if(!line){general.spells.push_back(id);continue;}
            const auto& names=handler_->skillLineNamesRef();const auto nt=names.find(line);
            const std::string name=nt!=names.end()&&!nt->second.empty()?nt->second:"Spells";
            auto& tab=classLines[name];
            if(tab.name.empty()) {
                tab.name=name;tab.icon="Interface\\Icons\\INV_Misc_Book_09";
                const auto& icons=handler_->skillLineIconsRef();
                if(const auto ic=icons.find(line);ic!=icons.end())if(auto path=handler_->getIconPath(ic->second);!path.empty())tab.icon=path;
            }
            tab.spells.push_back(id);
        }
        const auto byName=[&](uint32_t a,uint32_t b){const auto* x=c.spell(a);const auto* y=c.spell(b);
            return x->name!=y->name?x->name<y->name:a<b;};
        std::sort(general.spells.begin(),general.spells.end(),byName);
        spellBookTabs_.push_back(std::move(general));
        for(auto& [name,tab]:classLines){std::sort(tab.spells.begin(),tab.spells.end(),byName);spellBookTabs_.push_back(std::move(tab));}
    }
    lua_newtable(L);for(size_t t=0;t<spellBookTabs_.size();++t){lua_newtable(L);
        str(L,"name",spellBookTabs_[t].name);str(L,"icon",spellBookTabs_[t].icon);num(L,"count",double(spellBookTabs_[t].spells.size()));
        lua_rawseti(L,-2,int(t+1));}lua_setfield(L,-2,"spellTabs");
    lua_createtable(L,int(p->knownSpells.size()),0);i=0;
    for(const auto& tab:spellBookTabs_)for(auto id:tab.spells){const auto* s=c.spell(id);if(!s)continue;lua_createtable(L,0,19);
        num(L,"id",id);str(L,"name",s->name);str(L,"icon",s->iconPath);flag(L,"heal",s->heal!=0);
        // the subtext SpellButton_UpdateButton draws under the name (GetSpellName's second return):
        // Spell.dbc's Rank column ("Rank 3", "Racial", "Passive"...), which was always empty here.
        if(handler_)str(L,"rank",handler_->getSpellRank(id));
        num(L,"mountDisplay",s->mountDisplayId);num(L,"mountCreature",s->mountCreatureId);
        if (s->companionEntry && !s->companionDurationMs) {
            num(L,"companionEntry",s->companionEntry);
            if (const auto* pet=c.npc(s->companionEntry)) num(L,"companionDisplay",pet->displayId);
        }
        const auto resourceCost=game::localSpellResourceCost(*p,c,*s);
        // a POWER_HEALTH cost wants the health above it (Spell::CheckPower).
        const bool healthCost=s->resourceType==game::kLocalHealthPower;
        const bool noResource=healthCost?p->health<=resourceCost:(s->formId&&p->classId==11?game::localAvailableMana(*p):p->mana)<resourceCost;
        const bool classReady=!s->allowableClasses||(p->classId&&p->classId<=32&&(s->allowableClasses&(1u<<(p->classId-1))));
        const bool resourceReady=s->formId|| (s->resourceType==5?p->classId==6:s->resourceType==255||healthCost||s->resourceType==uint8_t(p->resourceType));
        const bool runesReady=bool(game::selectLocalRunes(p->classId,p->runeCooldownMs,s->runeCost,p->runeTypes));
        const auto target=target_?target_():0;
        const bool comboReady=!s->comboFinisher||(p->comboPoints&&p->comboTarget==target);
        flag(L,"passive",s->passive);
        flag(L,"noResource",noResource);
        flag(L,"usable",s->unsupportedReason.empty()&&!s->passive&&!p->dead&&p->health&&!noResource&&classReady&&resourceReady&&runesReady&&comboReady&&game::localSpellFormReady(*p,*s)&&game::localFormEnvironmentReady(*p,*s)&&game::localSpellEquipmentReady(*p,c,*s));num(L,"cost",resourceCost);num(L,"cast",game::localSpellCastTime(*p,c,*s));
        flag(L,"comboFinisher",s->comboFinisher);num(L,"comboGain",s->comboGain);flag(L,"requiresBehind",s->requiresBehind);
        const uint32_t cooldown=std::max(p->globalCooldownMs,game::localSpellCooldownRemaining(*p,c,*s));
        num(L,"minRange",s->minRange);num(L,"maxRange",game::localSpellMaximumRange(*p,c,*s));
        num(L,"cooldown",cooldown/1000.0);lua_rawseti(L,-2,++i);}lua_setfield(L,-2,"spells");
    const auto& party=realm->partyView();lua_newtable(L);
    num(L,"id",party.partyId);num(L,"inviteId",party.inviteId);
    flag(L,"raid",party.raid); // 4.1002 the raid's own subgroups decide party1-4
    str(L,"leader",party.members.empty()?"":std::to_string(party.members.front().guid));
    str(L,"inviter",party.inviterName);str(L,"targetGuid",std::to_string(target_?target_():0));
    lua_newtable(L);int partyIndex=0;
    for(const auto& member:party.members){
        lua_newtable(L);str(L,"guid",std::to_string(member.guid));str(L,"name",member.name);
        char unitGuid[24];std::snprintf(unitGuid,sizeof(unitGuid),"0x%016llX",static_cast<unsigned long long>(member.guid));str(L,"unitGuid",unitGuid);
        const bool own=member.guid==p->guid;
        num(L,"health",own?p->health:member.health);num(L,"maxHealth",own?p->maxHealth:member.maxHealth);
        num(L,"power",own?p->mana:member.power);num(L,"maxPower",own?p->maxMana:member.maxPower);
        num(L,"level",member.level);num(L,"class",member.classId);num(L,"race",member.race);num(L,"powerType",member.powerType);
        num(L,"subgroup",member.subgroup);
        flag(L,"dead",own?p->dead:member.dead);
        bool memberGhost=own && p->ghost;
        if(!own)for(const auto& other:realm->players())if(other.guid==member.guid){memberGhost=other.ghost;break;}
        flag(L,"ghost",memberGhost);
        const bool same=member.mapId==p->mapId && member.instanceId==p->instanceId;
        const float dx=member.x-p->x,dy=member.y-p->y,dz=member.z-p->z;
        flag(L,"sameInstance",same);flag(L,"inRange",same && dx*dx+dy*dy+dz*dz<=1600.0f);
        lua_rawseti(L,-2,++partyIndex);
    }lua_setfield(L,-2,"members");lua_setfield(L,-2,"party");
    lua_newtable(L);
    lua_newtable(L);int ignored=0;for(const auto& name:realm->ignoredNames()){lua_pushlstring(L,name.data(),name.size());lua_rawseti(L,-2,++ignored);}lua_setfield(L,-2,"ignores");
    const auto& ready=realm->readyCheck();lua_newtable(L);num(L,"id",ready.id);num(L,"state",ready.state);num(L,"remaining",realm->readyTimeLeft());
    for(const auto& member:ready.members)if(member.guid==ready.initiator)str(L,"initiator",member.name);
    lua_newtable(L);int memberIndex=0;for(const auto& member:ready.members){lua_newtable(L);str(L,"guid",std::to_string(member.guid));str(L,"name",member.name);num(L,"answer",member.answer);lua_rawseti(L,-2,++memberIndex);}lua_setfield(L,-2,"members");lua_setfield(L,-2,"ready");
    const auto& trade=realm->tradeView();const auto own=trade.side(p->guid);lua_newtable(L);
    num(L,"id",trade.id);num(L,"revision",trade.revision);num(L,"state",trade.state);num(L,"side",own);
    if(own>=0){str(L,"peerName",trade.names[1-own]);
        for(unsigned side=0;side<2;++side){const auto source=side?1-own:own;
            num(L,side?"peerMoney":"ownMoney",trade.money[source]);flag(L,side?"peerAccepted":"ownAccepted",trade.accepted[source]);
            lua_newtable(L);for(unsigned slot=0;slot<7;++slot){const auto& item=trade.items[source][slot];lua_newtable(L);num(L,"id",item.item);num(L,"count",item.count);
                // the enchantment the other side's cast puts on this non-traded item.
                if(slot==6&&item.item)if(const auto* recipe=c.recipe(trade.enchant[1-source]))str(L,"enchant",recipe->name);
                if(const auto* def=c.item(item.item)){str(L,"name",def->name);str(L,"icon",itemIcon(def->displayId));}
                if(const auto* meta=game::localAuctionMetadata(item.item))num(L,"quality",meta->quality);
                lua_rawseti(L,-2,int(slot+1));}lua_setfield(L,-2,side?"peerItems":"ownItems");
        }
    }lua_setfield(L,-2,"trade");lua_setfield(L,-2,"social");
    lua_setglobal(L,"__WoWPSLocal");lua_settop(L,top);
}
bool LocalFrameXml::openAuctionHouse(uint64_t npc){
    auto* r=realm_();if(!r||!handler_)return false;
    // Build the real load-on-demand addon before the service event.
    // A harvested MPQ file is not a constructed AuctionFrame, and a
    // generic stub named AuctionFrame_LoadUI must not count as one.
    if (!engine_->widgets().findByName("AuctionFrame")) {
        const bool loaded = engine_->executeString(kLocalAuctionLoadLua);
        if (!loaded || !engine_->widgets().findByName("AuctionFrame")) {
            LOG_ERROR("[LOCAL_AUCTION] original UI load failed: ", engine_->lastError());
            engine_->fireEvent("UI_ERROR_MESSAGE", {"The auction interface could not be loaded."});
            return true; // preserve original UI ownership; no invisible native dialog
        }
    }
    npc_=npc;phase_=DialoguePhase::None;publish();if(greeting_)greeting_(npc);
    handler_->openAuctionHouse(npc);
    if (handler_->isAuctionHouseOpen()) {
        engine_->executeString(kLocalAuctionShowLua);
        LOG_INFO("[LOCAL_AUCTION] original auction window opened guid=", npc,
                 " listings=", r->auctions().size(), " walkingBots=", r->playerbotsEnabled());
    }
    return handler_->isAuctionHouseOpen();
}
bool LocalFrameXml::open(uint64_t npc){
    if(!ready())return false;
    auto* r=realm_();const auto* p=r->localPlayer();
    // 2.71: a quest-giver gameobject opens the same frames (dialogueTarget).
    game::LocalRealmNpc partner;
    if(r->dialogueTarget(npc,partner))for(const auto& n:std::vector<game::LocalRealmNpc>{partner})if(p && game::localNpcInTalkRange(*p,n)){
        focus_=0;navigationRoot_=0;
        if (n.auctioneer && handler_) return openAuctionHouse(npc);
        if (n.battlemaster && handler_ && handler_->openLocalBattlemaster(npc)) {
            npc_=npc;phase_=DialoguePhase::None;publish();if(greeting_)greeting_(npc);return true;
        }
        npc_=npc;selected_=0;phase_=DialoguePhase::Gossip;missingNpcSeconds_=0;pendingQuest_=0;
        // An admitted authored page can require confirmation/payment or run
        // SmartAI before opening a service. Preserve it instead of skipping it.
        const bool currentPage=p->gossip.open() && p->gossip.npcGuid==npc;
        const bool authoredPage=currentPage && !p->gossip.options.empty();
        if (currentPage && !authoredPage && n.banker && r->questsFor(n).empty()) {if(greeting_)greeting_(npc);return act("bank_open",0);}
        if (currentPage && !authoredPage && !n.innkeeper && (n.vendor || n.repairer) && r->questsFor(n).empty()) {
            if(greeting_)greeting_(npc);return act("merchant_open",0);
        }
        gossipRevision_=p->gossip.open()&&p->gossip.npcGuid==npc?p->gossip.revision:0;
        publish();if(greeting_)greeting_(npc);engine_->fireEvent("GOSSIP_SHOW");return true;}
    return false;
}
void LocalFrameXml::update(float dt){
    if(handler_)handler_->pumpLocalSocial();
    if (!ui::frameXmlActive()) { if (engine_) reset(); return; }
    if(!engine_ || !realm_ || !realm_())return;
    timer_-=dt;if(timer_>0)return;timer_=.2f;
    auto* r=realm_();const auto* p=r->localPlayer();if(!p){
        if(socialRevision_!=r->socialRevision()){socialRevision_=r->socialRevision();publish();engine_->executeString("if WoWPS_LocalSocialUpdate then WoWPS_LocalSocialUpdate() end");}return;}
    if (enabled_ && handler_) {
        // The standard LFG events drive the dialog. Reconcile a missed show
        // after FrameXML reload without resending the proposal or accepting it.
        if (auto* L=engine_->getState()) {
            const auto top=lua_gettop(L);
            lua_getglobal(L,"WoWPS_LocalFinderUpdate");
            if (lua_isfunction(L,-1)) {
                const auto offer=handler_->getLfgProposalId();
                lua_pushinteger(L,offer);
                lua_pushinteger(L,r->dungeonReturnSeconds());
                if (lua_pcall(L,2,0,0)!=0)
                    LOG_WARNING("[LOCAL_LFG] UI update: ",lua_tostring(L,-1));
            }
            lua_settop(L,top);
        }
    }
    if(handler_)handler_->refreshLocalAuctions();
    if(npc_){
        const game::LocalRealmNpc* talker=nullptr;
        for(const auto& n:r->npcs())if(n.guid==npc_){talker=&n;break;}
        game::LocalRealmNpc objectPartner;  // 2.71: a quest-giver gameobject
        if(!talker&&r->dialogueTarget(npc_,objectPartner))talker=&objectPartner;
        // A missing paged NPC snapshot is not a server instruction to close a
        // dialog. A present NPC outside talk range still closes immediately.
        // Summons use a complete, freshness-validated object deck: a missing
        // or now locked partner must not retain an actionable quest frame.
        const bool invalidSummon=!talker&&(npc_>>32)==(game::localTransientObjectGuid(0)>>32);
        missingNpcSeconds_=talker?0:missingNpcSeconds_+.2f;
        if(p->dead || invalidSummon || (talker && !game::localNpcInTalkRange(*p,*talker)) || missingNpcSeconds_>=2.0f){
            LOG_INFO("[LOCAL_QUEST_UI] closing invalid/out-of-range conversation");
            act("close",0);
        }
    }
    // 2.40: the page changed on the authority (a script's menu, a closed
    // gossip, an offered quest): redraw or close the frame.
    if(npc_&&phase_==DialoguePhase::Gossip){
        const auto& gossip=p->gossip;
        const uint32_t revision=gossip.open()&&gossip.npcGuid==npc_?gossip.revision:0;
        if(revision!=gossipRevision_){
            const bool wasOpen=gossipRevision_!=0;gossipRevision_=revision;
            if(!revision&&wasOpen){LOG_INFO("[LOCAL_GOSSIP_UI] page closed by the authority");act("close",0);}
            else if(revision){
                publish();
                if(gossip.offeredQuestId&&!game::localQuestProgress(*p,gossip.offeredQuestId))act("detail",gossip.offeredQuestId);
                else engine_->fireEvent("GOSSIP_SHOW");
            }
        }
    } else gossipRevision_=0;
    // SendQuestGiverQuestDetails of a quest a party member shares: QuestFrame's details with the sharer as the
    // giver; a share answered or withdrawn closes them.
    if(p->questShareId!=questShareShown_) {
        if(questShareShown_&&!npc_&&selected_==questShareShown_&&phase_==DialoguePhase::Detail){
            selected_=0;phase_=DialoguePhase::None;closing_=true;publish();engine_->fireEvent("QUEST_FINISHED");closing_=false;}
        questShareShown_=p->questShareId;
        // P20 LAN267 SendQuestConfirmAccept (a party member took a QUEST_FLAGS_PARTY_ACCEPT quest): the reference client's
        // SMSG_QUEST_CONFIRM_ACCEPT raises QUEST_ACCEPT_CONFIRM (who, the quest), uiparent's StaticPopup "QUEST_ACCEPT",
        // answered with ConfirmAcceptQuest (GameHandler::acceptSharedQuest) - not the shared quest's details.
        if(questShareShown_&&p->questShareConfirm) {
            if(const auto* q=r->content().quest(questShareShown_)) {
                std::string who;for(const auto& other:r->players())if(other.guid==p->questShareFrom){who=other.name;break;}
                engine_->fireEvent("QUEST_ACCEPT_CONFIRM",{who,q->title});
                LOG_INFO("[LOCAL_QUEST_UI] party accept quest=",questShareShown_," from=",p->questShareFrom);
            }
        } else if(questShareShown_&&!npc_&&phase_==DialoguePhase::None&&r->content().quest(questShareShown_)) {
            selected_=questShareShown_;pendingQuest_=0;focus_=0;navigationRoot_=0;phase_=DialoguePhase::Detail;
            publish();closing_=true;engine_->fireEvent("QUEST_DETAIL");closing_=false;
            LOG_INFO("[LOCAL_QUEST_UI] shared quest=",questShareShown_," from=",p->questShareFrom);
        }
    }
    if(pendingQuest_){
        pendingQuestSeconds_+=.2f;
        const bool confirmed=pendingTurnIn_
            ? std::binary_search(p->completedQuestIds.begin(),p->completedQuestIds.end(),pendingQuest_)
            : game::localQuestProgress(*p,pendingQuest_)!=nullptr;
        if(confirmed){
            LOG_INFO("[LOCAL_QUEST_UI] host confirmed quest=",pendingQuest_," reward=",pendingTurnIn_);
            pendingQuest_=0;npc_=0;selected_=0;phase_=DialoguePhase::None;closing_=true;
            publish();engine_->fireEvent("QUEST_FINISHED");closing_=false;
        } else if(pendingQuestSeconds_>=10.0f){
            LOG_WARNING("[LOCAL_QUEST_UI] quest not confirmed; dialog retained id=",pendingQuest_);
            pendingQuest_=0; // Host rejection/timeout must allow another action.
        }
    }
    const auto target=target_?target_():0;
    uint32_t hp=0,maxHp=0;
    for(const auto& n:r->npcs()) if(n.guid==target){hp=n.health;maxHp=n.maxHealth;break;}
    for(const auto& n:r->players()) if(n.guid==target){hp=n.health;maxHp=n.maxHealth;break;}
    const unsigned dirty=changes_.observe(*p,target,hp,maxHp);
    // SMSG_RESURRECT_REQUEST: a new offer raises UIParent's
    // RESURRECT_REQUEST with the caster's name; an answered or withdrawn one
    // takes its popup down.
    if(const uint64_t offer=p->dead?p->resurrectGuid:0;offer!=resurrectOffer_) {
        if(resurrectOffer_)engine_->executeString("if StaticPopup_Hide then StaticPopup_Hide('RESURRECT') StaticPopup_Hide('RESURRECT_NO_SICKNESS') StaticPopup_Hide('RESURRECT_NO_TIMER') end");
        resurrectOffer_=offer;
        if(offer) {
            std::string caster;
            for(const auto& other:r->players())if(other.guid==offer){caster=other.name;break;}
            publish();engine_->fireEvent("RESURRECT_REQUEST",{caster});
        }
    }
    // SMSG_SUMMON_REQUEST: a new Meeting Stone Summon raises UIParent's
    // CONFIRM_SUMMON (the summoner and the two-minute timeout); an answered or
    // expired one takes the popup down.
    if(const uint64_t summon=p->summonOfferGuid;summon!=summonOffer_) {
        if(summonOffer_)engine_->executeString("if StaticPopup_Hide then StaticPopup_Hide('CONFIRM_SUMMON') end");
        summonOffer_=summon;
        if(handler_){handler_->pendingSummonRequestRef()=summon!=0;handler_->summonerGuidRef()=summon;}
        if(summon) {
            std::string summoner;
            for(const auto& other:r->players())if(other.guid==summon){summoner=other.name;break;}
            if(handler_){handler_->summonerNameRef()=summoner;handler_->summonTimeoutSecRef()=120.f;}
            publish();engine_->fireEvent("CONFIRM_SUMMON",{});
        }
    }
    // the swing and the auto-repeat spell starting and stopping: SMSG_ATTACKSTART / SMSG_ATTACKSTOP raise
    // PLAYER_ENTER_COMBAT / PLAYER_LEAVE_COMBAT (ActionButton flashes an attack action between them) and
    // Spell::prepare / Unit::InterruptSpell of the CURRENT_AUTOREPEAT_SPELL slot START_AUTOREPEAT_SPELL /
    // STOP_AUTOREPEAT_SPELL (the Auto Shot / Shoot button's flash). The published autoAttack and autoRepeat flags
    // carried the state, but nothing told the buttons it changed. Not on the first update of a character.
    {
        const bool swinging=p->attackTarget!=0, repeating=p->rangedTarget!=0;
        if(combatEventOwner_==p->guid) {
            if(swinging!=combatSwinging_)engine_->fireEvent(swinging?"PLAYER_ENTER_COMBAT":"PLAYER_LEAVE_COMBAT");
            if(repeating!=combatRepeating_)engine_->fireEvent(repeating?"START_AUTOREPEAT_SPELL":"STOP_AUTOREPEAT_SPELL");
        }
        combatEventOwner_=p->guid;combatSwinging_=swinging;combatRepeating_=repeating;
    }
    merchantRefreshSeconds_+=.2f;
    const bool refreshMerchant=phase_==DialoguePhase::Merchant && merchantRefreshSeconds_>=1.0f;
    const bool partyChanged=partyRevision_!=r->partyRevision();
    const bool socialChanged=socialRevision_!=r->socialRevision();
    const bool stableChanged=stableUiRealm_!=r||stableRevision_!=r->stableOwnerRevision();
    const bool petChanged=collectionChanged(engine_->getState(),collectionFor(*r,*p));
    if(!dirty && !petChanged && revision_==r->actionStatusRevision() && !refreshMerchant && !partyChanged && !socialChanged && !stableChanged) return;
    if(refreshMerchant){merchantRefreshSeconds_=0;r->refreshMerchant(npc_);}
    revision_=r->actionStatusRevision();
    publish();
    if(stableChanged) {
        stableUiRealm_=r;stableRevision_=r->stableOwnerRevision();
        const auto& view=r->stableOwnerSnapshot();
        const bool open=phase_==DialoguePhase::Stable&&view.master==npc_&&view.owner==p->guid&&
            view.map==p->mapId&&view.instance==p->instanceId&&view.positionRevision==p->positionRevision&&
            game::validLocalStableOwnerView(view)&&view.master;
        const bool previousOpen=handler_&&handler_->isStableWindowOpen();
        if(handler_) {
            const bool wasOpen=handler_->isStableWindowOpen();
            std::vector<game::GameHandler::StabledPet> rows;
            if(open)for(const auto& pet:view.pets)rows.push_back({pet.petNumber,pet.creatureId,pet.level,pet.name,pet.active});
            handler_->stabledPetsRef()=std::move(rows);handler_->stableMasterGuidRef()=open?view.master:0;
            handler_->stableNumSlotsRef()=open?view.purchasedSlots:0;
            if(open) {
                handler_->stableWindowOpenRef()=true;
                if(!wasOpen)engine_->fireEvent("PET_STABLE_SHOW");
                engine_->fireEvent("PET_STABLE_UPDATE");
                engine_->executeString("if WoWPS_LocalStableGuard then WoWPS_LocalStableGuard() end");
            } else {closing_=true;handler_->closeStableWindow();closing_=false;}
        }
        if(phase_==DialoguePhase::Stable&&(previousOpen||view.requestId)&&!view.master) {
            phase_=DialoguePhase::None;npc_=0;publish();
        }
    }
    if(phase_==DialoguePhase::Stable&&handler_&&handler_->isStableWindowOpen())
        engine_->executeString("if WoWPS_LocalStableUpdate then WoWPS_LocalStableUpdate() end");
    if(socialChanged){socialRevision_=r->socialRevision();engine_->executeString("if WoWPS_LocalSocialUpdate then WoWPS_LocalSocialUpdate() end");}
    if(partyChanged) {
        partyRevision_=r->partyRevision();const auto& party=r->partyView();
        if(partyRosterRevision_!=r->partyRosterRevision()) {
            partyRosterRevision_=r->partyRosterRevision();
            engine_->fireEvent("PARTY_MEMBERS_CHANGED");engine_->fireEvent("PARTY_LEADER_CHANGED");
        }
        if(partyInvite_!=party.inviteId) {
            if(partyInvite_)engine_->executeString("if StaticPopup_Hide then StaticPopup_Hide('PARTY_INVITE') end");
            partyInvite_=party.inviteId;
            if(partyInvite_)engine_->fireEvent("PARTY_INVITE_REQUEST",{party.inviterName});
        }
        unsigned index=0;
        for(const auto& m:party.members)if(m.guid!=p->guid){
            const std::string unit="party"+std::to_string(++index);
            engine_->fireEvent("UNIT_NAME_UPDATE",{unit});engine_->fireEvent("UNIT_HEALTH",{unit});engine_->fireEvent("UNIT_MAXHEALTH",{unit});
            engine_->fireEvent("UNIT_DISPLAYPOWER",{unit});
            const char* event=m.powerType==1?"UNIT_RAGE":m.powerType==3?"UNIT_ENERGY":m.powerType==6?"UNIT_RUNIC_POWER":"UNIT_MANA";
            engine_->fireEvent(event,{unit});
            const char* maximum=m.powerType==1?"UNIT_MAXRAGE":m.powerType==3?"UNIT_MAXENERGY":m.powerType==6?"UNIT_MAXRUNIC_POWER":"UNIT_MAXMANA";
            engine_->fireEvent(maximum,{unit});
        }
    }
    if(lastTarget_!=target){lastTarget_=target;engine_->fireEvent("PLAYER_TARGET_CHANGED");}
    using Change=game::LocalUiChanges;
    if((dirty&Change::Travel) && phase_==DialoguePhase::Gossip){
        if(p->flight.active)act("close",0);
        else engine_->fireEvent("GOSSIP_SHOW");
    }
    if(dirty&Change::Life){engine_->fireEvent("UNIT_HEALTH",{"player"});engine_->fireEvent("UNIT_MAXHEALTH",{"player"});}
    if(dirty&Change::Power) {
        engine_->fireEvent("UNIT_DISPLAYPOWER", {"player"});
        const char* valueEvent = "UNIT_MANA";
        const char* maximumEvent = "UNIT_MAXMANA";
        switch(p->resourceType) {
            case game::LocalResourceType::Rage: valueEvent="UNIT_RAGE"; maximumEvent="UNIT_MAXRAGE"; break;
            case game::LocalResourceType::Energy: valueEvent="UNIT_ENERGY"; maximumEvent="UNIT_MAXENERGY"; break;
            case game::LocalResourceType::RunicPower: valueEvent="UNIT_RUNIC_POWER"; maximumEvent="UNIT_MAXRUNIC_POWER"; break;
            default: break;
        }
        engine_->fireEvent(valueEvent, {"player"});
        engine_->fireEvent(maximumEvent, {"player"});
    }
    if(dirty&Change::Target){engine_->fireEvent("UNIT_HEALTH",{"target"});engine_->fireEvent("UNIT_MAXHEALTH",{"target"});}
    if(dirty&Change::Combo){engine_->fireEvent("PLAYER_COMBO_POINTS");engine_->fireEvent("UNIT_COMBO_POINTS",{"player"});}
    if(dirty&(Change::Combo|Change::Target|Change::Power|Change::Bags|Change::Spells)){
        engine_->fireEvent("ACTIONBAR_UPDATE_USABLE");engine_->fireEvent("SPELL_UPDATE_USABLE");
    }
    if(dirty&Change::Experience) engine_->fireEvent("PLAYER_XP_UPDATE",{"player"});
    // a cooldown start or end raises all three the connected client raises for SMSG_SPELL_COOLDOWN /
    // SMSG_COOLDOWN_EVENT / SMSG_ITEM_COOLDOWN: the action buttons', the spellbook's (SpellBookFrame and
    // SpellButton_UpdateButton register SPELL_UPDATE_COOLDOWN) and the bags' (ContainerFrame's item
    // cooldown spirals register BAG_UPDATE_COOLDOWN). Only the first reached the local interface.
    if(dirty&Change::Cooldowns){engine_->fireEvent("ACTIONBAR_UPDATE_COOLDOWN");engine_->fireEvent("SPELL_UPDATE_COOLDOWN");
        engine_->fireEvent("BAG_UPDATE_COOLDOWN");}
    if(dirty&Change::Quests) {
        engine_->executeString("if WoWPS_RefreshLocalQuestTracking then WoWPS_RefreshLocalQuestTracking() end");
        engine_->fireEvent("QUEST_LOG_UPDATE");
        engine_->fireEvent("UNIT_QUEST_LOG_CHANGED", {"player"});
        // the 3.3.5a client's other two log events, from the same snapshot diff the connected
        // client gets packet by packet: QUEST_ACCEPTED (questIndex) for a quest new in the log
        // (SMSG_QUESTGIVER_QUEST_DETAILS accepted -> the quest's log slot filled; WatchFrame's
        // AutoQuestWatch_Insert reads it) and QUEST_WATCH_UPDATE (questIndex) for an objective count or
        // completion change (SMSG_QUESTUPDATE_ADD_KILL / _ADD_ITEM / _COMPLETE). The index is the 1-based
        // position in the published log, the order GetQuestLogTitle walks. Not on the first snapshot of a
        // character (a login fills the log without accepting anything).
        decltype(questEventLog_) now;
        now.reserve(p->quests.size());
        for(const auto& q:p->quests)now.emplace_back(q.id,uint8_t(q.status),q.progress);
        if(questEventOwner_==p->guid) {
            for(size_t i=0;i<now.size();++i) {
                const auto id=std::get<0>(now[i]);
                const auto old=std::find_if(questEventLog_.begin(),questEventLog_.end(),[&](const auto& e){return std::get<0>(e)==id;});
                const std::string index=std::to_string(i+1);
                if(old==questEventLog_.end())engine_->fireEvent("QUEST_ACCEPTED",{index});
                else if(std::get<1>(*old)!=std::get<1>(now[i])||std::get<2>(*old)!=std::get<2>(now[i]))
                    engine_->fireEvent("QUEST_WATCH_UPDATE",{index});
            }
        }
        questEventOwner_=p->guid;questEventLog_=std::move(now);
    }
    if(dirty&Change::Bags){for(int bag=0;bag<=4;++bag)engine_->fireEvent("BAG_UPDATE",{std::to_string(bag)}); // 4.1004 the bags too
        engine_->fireEvent("BAG_UPDATE",{"-2"}); // 4.1007 the keyring
        engine_->fireEvent("UNIT_INVENTORY_CHANGED",{"player"});}
    if(dirty&Change::Money) engine_->fireEvent("PLAYER_MONEY");
    if(phase_==DialoguePhase::Merchant) engine_->fireEvent("MERCHANT_UPDATE");
    if(dirty&Change::Bank){engine_->fireEvent("BAG_UPDATE",{"-1"});for(size_t slot=1;slot<=game::kLocalBankSlots;++slot)engine_->fireEvent("PLAYERBANKSLOTS_CHANGED",{std::to_string(slot)});
        for(int bag=5;bag<=11;++bag)engine_->fireEvent("BAG_UPDATE",{std::to_string(bag)});engine_->fireEvent("PLAYERBANKBAGSLOTS_CHANGED"); // 4.1006 the bank bags
    }
    if(dirty&Change::Professions){
        engine_->fireEvent("SKILL_LINES_CHANGED");
        // ChatFrame compares the second argument with zero, including on the
        // first world snapshot. A profession refresh grants no spendable
        // talent/skill points; match the connected spell handler's payload.
        engine_->fireEvent("CHARACTER_POINTS_CHANGED", {"0", "0"});
    }
    if((dirty&(Change::Bags|Change::Professions)) && craftSkill_)engine_->fireEvent("TRADE_SKILL_UPDATE");
    if(phase_==DialoguePhase::Trainer)engine_->fireEvent("TRAINER_UPDATE");
    if(dirty&Change::Spells){
        // SMSG_LEARNED_SPELL raises LEARNED_SPELL_IN_TAB (the 1-based tab the spell lands in;
        // SpellBookFrame flashes SpellBookSkillLineTab<n>) before SPELLS_CHANGED. Not on a character's first
        // snapshot, which teaches nothing.
        std::vector<uint32_t> known(p->knownSpells.begin(),p->knownSpells.end());std::sort(known.begin(),known.end());
        if (handler_ && (spellEventOwner_!=p->guid || spellEventKnown_!=known)) {
            unsigned trees=0;
            for (const auto& [id,tab] : handler_->getAllTalentTabs())
                if (p->classId>0 && p->classId<=32 && (tab.classMask & (1u<<(p->classId-1)))) ++trees;
            LOG_INFO("[LOCAL_BOOK] class=",unsigned(p->classId)," level=",unsigned(p->level),
                     " spells=",known.size()," tabs=",spellBookTabs_.size()," trees=",trees,
                     " unspent=",unsigned(handler_->getUnspentTalentPoints()));
            for(const auto& tab:spellBookTabs_) LOG_INFO("[LOCAL_BOOK] ",tab.name," entries=",tab.spells.size());
        }
        if(spellEventOwner_==p->guid) {
            std::vector<unsigned> flashed;
            for(auto id:known)if(!std::binary_search(spellEventKnown_.begin(),spellEventKnown_.end(),id))
                for(size_t t=0;t<spellBookTabs_.size();++t)
                    if(std::find(spellBookTabs_[t].spells.begin(),spellBookTabs_[t].spells.end(),id)!=spellBookTabs_[t].spells.end()) {
                        if(std::find(flashed.begin(),flashed.end(),unsigned(t+1))==flashed.end()){flashed.push_back(unsigned(t+1));
                            engine_->fireEvent("LEARNED_SPELL_IN_TAB",{std::to_string(t+1)});}
                        break;
                    }
        }
        spellEventOwner_=p->guid;spellEventKnown_=std::move(known);
        engine_->fireEvent("SPELLS_CHANGED");engine_->fireEvent("ACTIONBAR_SLOT_CHANGED",{"0"});}
    if (petChanged || (dirty & Change::Spells)) {
        engine_->executeString("WoWPS_LocalPetPanel()");
        engine_->fireEvent("COMPANION_UPDATE",{"CRITTER"});
    }
    if(dirty&(Change::Mounts|Change::Spells))engine_->fireEvent("COMPANION_UPDATE",{"MOUNT"});

}
int LocalFrameXml::socialCommand(lua_State* L) {
    auto* self=static_cast<LocalFrameXml*>(lua_touserdata(L,lua_upvalueindex(1)));
    const std::string op=luaL_checkstring(L,1);const char* name=luaL_optstring(L,2,"");
    uint32_t values[7]{};for(int i=0;i<7;++i){const double value=luaL_optnumber(L,i+3,0);
        if(!std::isfinite(value) || value<0 || value>UINT32_MAX || std::floor(value)!=value){lua_pushboolean(L,false);return 1;}values[i]=uint32_t(value);}
    bool ok=false;
    try {auto* r=self->realm_?self->realm_():nullptr;if(r && r->ready()){
        if(op=="ready_start")ok=r->startReadyCheck();
        else if(op=="ready_answer" && values[2]<=1){ok=r->answerReadyCheck(values[0],values[2]!=0);if(ok && self->handler_)self->handler_->dismissReadyCheck();}
        else if(op=="ignore_add" || op=="ignore_remove")ok=r->changeIgnore(name,op=="ignore_add");
        else if(op=="trade_request")ok=r->tradeAction(game::LocalAction::TradeRequest,0,0,r->partyPlayerByName(name));
        else {game::LocalAction action{};
            if(op=="trade_open")action=game::LocalAction::TradeOpen;
            else if(op=="trade_offer")action=game::LocalAction::TradeOffer;
            else if(op=="trade_money")action=game::LocalAction::TradeMoney;
            else if(op=="trade_accept")action=game::LocalAction::TradeAccept;
            else if(op=="trade_unaccept")action=game::LocalAction::TradeUnaccept;
            else if(op=="trade_cancel")action=game::LocalAction::TradeCancel;
            else if(op=="trade_enchant")action=game::LocalAction::TradeEnchant; // 4.1045
            if(((action>=game::LocalAction::TradeOpen && action<=game::LocalAction::TradeCancel)||action==game::LocalAction::TradeEnchant) && values[6]<=65535)
                ok=r->tradeAction(action,values[0],values[1],values[2],values[3],values[4],values[5],uint16_t(values[6]));
        }
        self->timer_=0;self->publish();
    }}catch(const std::exception& e){LOG_ERROR("[LOCAL_SOCIAL_UI] command failed: ",e.what());}
    lua_pushboolean(L,ok);return 1;
}
int LocalFrameXml::partyCommand(lua_State* L) {
    auto* self=static_cast<LocalFrameXml*>(lua_touserdata(L,lua_upvalueindex(1)));
    const char* action=luaL_checkstring(L,1);const char* name=luaL_optstring(L,2,"");
    const double token=luaL_optnumber(L,3,0);bool ok=false;
    try {
        auto* realm=self->realm_?self->realm_():nullptr;
        if(realm && realm->ready() && std::isfinite(token) && token>=0 && token<=UINT32_MAX && std::floor(token)==token) {
            const std::string operation=action;
            if(operation=="accept" || operation=="decline")
                ok=realm->partyCommand(operation=="accept"?game::LocalPartyAction::Accept:game::LocalPartyAction::Decline,0,uint32_t(token));
            else if(operation=="leave")ok=realm->partyCommand(game::LocalPartyAction::Leave);
            else {
                const uint64_t guid=realm->partyPlayerByName(name);
                if(operation=="invite")ok=realm->partyCommand(game::LocalPartyAction::Invite,guid);
                else if(operation=="remove")ok=realm->partyCommand(game::LocalPartyAction::Remove,guid);
                else if(operation=="promote")ok=realm->partyCommand(game::LocalPartyAction::Promote,guid);
                else if(operation=="target" && guid && self->handler_) {
                    const auto& party=realm->partyView();
                    if(std::any_of(party.members.begin(),party.members.end(),[&](const auto& m){return m.guid==guid;})){
                        self->handler_->setTarget(guid);ok=true;
                    }
                }
            }
            self->timer_=0;self->publish();
        }
    }catch(const std::exception& e){LOG_ERROR("[LOCAL_PARTY_UI] command failed: ",e.what());}
    lua_pushboolean(L,ok);return 1;
}
int LocalFrameXml::command(lua_State* L){
    auto* self=static_cast<LocalFrameXml*>(lua_touserdata(L,lua_upvalueindex(1)));
    const char* name=luaL_checkstring(L,1);const double id=luaL_optnumber(L,2,0);
    const double count=luaL_optnumber(L,3,0);
    bool ok=false;try{
        const std::string action=name;
        if(action=="bank_buy_slot"||action=="bank_bag_equip"||action=="bank_bag_unequip") { // 4.1006 at the banker
            auto* realm=self->realm_?self->realm_():nullptr;
            if(realm&&self->phase_==DialoguePhase::Bank&&self->npc_&&std::isfinite(id)&&std::isfinite(count)&&id>=0&&count>=0&&id<=255&&count<=255&&std::floor(id)==id&&std::floor(count)==count)
                ok=action=="bank_buy_slot"?realm->buyBankSlot(self->npc_):action=="bank_bag_equip"?realm->equipBankBag(uint32_t(id),uint32_t(count),self->npc_):realm->unequipBankBag(uint32_t(id),uint32_t(count),self->npc_);
            self->timer_=0;self->publish();
        } else if(action=="bag_equip"||action=="bag_unequip") { // 4.1004 cell and bag slot, or bag slot and cell (0: any)
            auto* realm=self->realm_?self->realm_():nullptr;
            if(realm&&std::isfinite(id)&&std::isfinite(count)&&id>=0&&count>=0&&id<=255&&count<=255&&std::floor(id)==id&&std::floor(count)==count)
                ok=action=="bag_equip"?realm->equipBag(uint32_t(id),uint32_t(count)):realm->unequipBag(uint32_t(id),uint32_t(count));
            self->timer_=0;self->publish();
        } else if(action=="bag_destroy") {
            // DeleteCursorItem of a backpack cell: cell, count, expected item and stack count.
            uint32_t args[4]{};bool valid=true;
            for(int i=0;i<4;++i){const double n=luaL_optnumber(L,i+2,0);
                if(!std::isfinite(n)||n<0||n>UINT32_MAX||std::floor(n)!=n){valid=false;break;}args[i]=uint32_t(n);}
            auto* realm=self->realm_?self->realm_():nullptr;
            if(valid && realm && args[1]>0 && args[1]<=65535 && args[3]>0 && args[3]<=65535)
                ok=realm->destroyBackpackItem(args[0],uint16_t(args[1]),{args[2],uint16_t(args[3])});
            self->timer_=0;self->publish();
        } else if(action=="bank_move" || action=="bank_deposit_slot" || action=="bank_deposit_from_slot" || action=="bank_withdraw" || action=="bag_move" || action=="bank_withdraw_slot") {
            // Every numeric field is bounded before narrowing. Values describe
            // the UI snapshot, not a silently substituted current slot occupant.
            uint32_t args[7]{};const int fields=(action=="bank_withdraw" || action=="bank_deposit_from_slot")?4:7;
            bool valid=true;
            for(int i=0;i<fields;++i){const double n=luaL_optnumber(L,i+2,0);
                if(!std::isfinite(n)||n<0||n>UINT32_MAX||std::floor(n)!=n){valid=false;break;}args[i]=uint32_t(n);}
            auto* realm=self->realm_?self->realm_():nullptr;
            if(valid && realm && (action=="bag_move" || (self->phase_==DialoguePhase::Bank && self->npc_)) && args[1]>0 && args[1]<=65535) {
                if(action=="bank_deposit_from_slot" && args[3]>0 && args[3]<=65535)ok=realm->depositBankFromSlot(args[0],uint16_t(args[1]),{args[2],uint16_t(args[3])},self->npc_);
                else if((action=="bag_move" || action=="bank_withdraw_slot") && args[5]>0 && args[5]<=65535 && args[6]<=65535)
                    ok=realm->moveBackpackItem(args[0],args[2],uint16_t(args[1]),{args[3],uint16_t(args[5])},{args[4],uint16_t(args[6])},self->npc_,action=="bank_withdraw_slot");
                else if(action=="bank_deposit_slot" && args[5]>0 && args[5]<=65535 && args[6]<=65535)
                    ok=realm->depositBankSlot(args[0],args[2],uint16_t(args[1]),
                        {args[3],uint16_t(args[5])},{args[4],uint16_t(args[6])},self->npc_);
                else if(action=="bank_move" && args[5]<=65535 && args[6]<=65535)
                    ok=realm->moveBankItem(args[0],args[2],uint16_t(args[1]),
                        {args[3],uint16_t(args[5])},{args[4],uint16_t(args[6])},self->npc_);
                else if(action=="bank_withdraw" && args[3]>0 && args[3]<=65535)
                    ok=realm->withdrawBankItem(args[0],uint16_t(args[1]),args[2],self->npc_,uint16_t(args[3]));
                self->timer_=0;self->publish();
            }
        } else if(std::isfinite(id) && id>=0 && id<=UINT32_MAX && std::floor(id)==id &&
                        std::isfinite(count) && count>=0 && count<=65535 && std::floor(count)==count)
        ok=self->act(name,static_cast<uint32_t>(id),static_cast<uint32_t>(count));}
    catch(const std::exception& e){LOG_ERROR("[LOCAL_FRAMEXML] command failed: ",e.what());}
    lua_pushboolean(L,ok);return 1;
}
bool LocalFrameXml::act(const std::string& name,uint32_t id,uint32_t quantity){
    auto* r=realm_?realm_():nullptr;const auto* p=r?r->localPlayer():nullptr;if(!p)return false;
    bool ok=false;
    if(name=="logout"){logout_();return true;}
    if(name=="talents_reset")return r->resetTalents();
    if(name=="read_item")return handler_&&handler_->readLocalItem(id); // 4.1027 CMSG_READ_ITEM
    if(name=="stable_open") {
        if(!handler_||phase_!=DialoguePhase::Gossip||!npc_||!engine_->widgets().findByName("PetStableFrame"))return false;
        if(!r->requestStableOwner(npc_))return false;
        phase_=DialoguePhase::Stable;stableRevision_=UINT64_MAX;closing_=true;
        engine_->fireEvent("GOSSIP_CLOSED");closing_=false;timer_=0;publish();return true;
    }
    if(name=="stable_close") {
        if(closing_||(phase_!=DialoguePhase::Stable&&(!handler_||!handler_->isStableWindowOpen())))return true;
        r->requestStableOwner(0);phase_=DialoguePhase::None;npc_=0;closing_=true;
        if(handler_)handler_->closeStableWindow();closing_=false;timer_=0;publish();return true;
    }
    if(name=="stable_pet"||name=="unstable_pet") { // 4.1037
        const auto& view=r->stableOwnerSnapshot();
        if(phase_!=DialoguePhase::Stable||view.owner!=p->guid||view.master!=npc_||!view.master)return false;
        return name=="stable_pet"?r->stablePet(view.master):(id&&r->unstablePet(view.master,uint32_t(id)));
    }
    if(name=="stable_buy") {
        const auto& view=r->stableOwnerSnapshot();
        if(phase_!=DialoguePhase::Stable||view.owner!=p->guid||view.master!=npc_||!view.master||
           view.map!=p->mapId||view.instance!=p->instanceId||view.positionRevision!=p->positionRevision||
           !view.nextSlotPrice||view.purchasedSlots>=4||p->money<*view.nextSlotPrice)return false;
        return r->buyStableSlot(view.master);
    }
    if(name=="mail_attach")return handler_ && handler_->isMailComposeOpen() && id>=1 && id<=192 && handler_->attachItemFromBackpack(int(id-1)); // 4.1004 a bag's cells too (4.1007 the keyring)
    if(name=="mail_open"){
        if(!handler_ || !r->mailAccess(npc_) || !engine_->widgets().findByName("MailFrame"))return false;
        closing_=true;phase_=DialoguePhase::Mail;publish();engine_->fireEvent("GOSSIP_CLOSED");engine_->fireEvent("QUEST_FINISHED");
        handler_->openMailbox(npc_);closing_=false;return handler_->isMailboxOpen();
    }
    if(name=="bank_open" || name=="trainer_open") {
        const bool bank=name=="bank_open";
        if(!npc_ || (bank?!r->nearbyBanker(npc_):std::none_of(r->npcs().begin(),r->npcs().end(),[&](const auto& n){return n.guid==npc_ && (n.professionTrainer || n.classTrainer) && game::localNpcInTalkRange(*p,n);})))return false;
        if(!bank && !engine_->widgets().findByName("ClassTrainerFrame"))
            if(!engine_->executeString("local ok,why=LoadAddOn('Blizzard_TrainerUI');if not ok then error(tostring(why)) end"))return false;
        if(!engine_->widgets().findByName(bank?"BankFrame":"ClassTrainerFrame"))return false;
        closing_=true;phase_=bank?DialoguePhase::Bank:DialoguePhase::Trainer;publish();
        if(bank)engine_->executeString("if ClearCursor then ClearCursor() end");
        engine_->fireEvent("GOSSIP_CLOSED");engine_->fireEvent("QUEST_FINISHED");
        engine_->fireEvent(bank?"BANKFRAME_OPENED":"TRAINER_SHOW");closing_=false;return true;
    }
    if(name=="bank_close" || name=="trainer_close") {
        if(closing_ || phase_!=(name=="bank_close"?DialoguePhase::Bank:DialoguePhase::Trainer))return true;
        return act("close",0);
    }
    if(name=="taxi_discover" || name=="taxi_fly"){
        if(phase_!=DialoguePhase::Gossip || !npc_)return false;
        const auto* master=r->nearbyFlightMaster();if(!master || master->guid!=npc_)return false;
        ok=name=="taxi_discover"?r->discoverTaxi(npc_):r->takeFlight(id);
        timer_=0;publish();return ok;
    }
    if(name=="craft_open") {
        if(std::none_of(p->professions.begin(),p->professions.end(),[&](const auto& s){return s.skillId==id;}))return false;
        if(!engine_->widgets().findByName("TradeSkillFrame"))
            if(!engine_->executeString("local ok,why=LoadAddOn('Blizzard_TradeSkillUI');if not ok then error(tostring(why)) end"))return false;
        if(!engine_->widgets().findByName("TradeSkillFrame"))return false;
        act("close",0);craftSkill_=id;publish();engine_->fireEvent("TRADE_SKILL_SHOW");return true;
    }
    if(name=="craft_close"){craftSkill_=0;publish();return true;}
    if(name=="craft_enchant"){ok=r->craftEnchant(id,quantity);timer_=0;publish();return ok;} // 4.983 the recipe at worn slot `quantity`
    if(name=="train_riding" || name=="bank_deposit" || name=="craft" || name=="unlearn_profession" || name=="learn_profession" || name=="train_rank" || name=="learn_recipe" || name=="learn_spell") {
        if(name=="bank_deposit") {
            if(phase_!=DialoguePhase::Bank || !npc_ || !quantity)return false;
            ok=r->depositBankItem(id,uint16_t(quantity),npc_);
        } else if(name=="craft")ok=r->craftRecipe(id,quantity);
        else if(name=="unlearn_profession")ok=r->unlearnProfession(id);
        else {
            if(phase_!=DialoguePhase::Trainer || !npc_)return false;
            if(name=="train_riding")ok=(id<=300||id==game::kLocalColdWeatherFlyingSpell) && r->trainRiding(uint16_t(id),npc_); // 4.373
            else if(name=="learn_spell")ok=r->learnSpell(id,npc_);
            else if(name=="learn_profession")ok=r->learnProfession(id,npc_);
            else if(name=="train_rank")ok=r->trainProfessionRank(id,npc_);
            else ok=r->learnRecipe(id,npc_);
        }
        timer_=0;publish();return ok;
    }
    if(name=="merchant_open") {
        if(!npc_ || (!r->nearbyVendor(npc_) && !r->nearbyRepairer(npc_)))return false;
        if(!engine_->widgets().findByName("MerchantFrame")) {
            engine_->fireEvent("UI_ERROR_MESSAGE",{"The merchant interface could not be loaded."});
            return false;
        }
        closing_=true;phase_=DialoguePhase::Merchant;merchantRefreshSeconds_=0;r->refreshMerchant(npc_);publish();
        engine_->fireEvent("GOSSIP_CLOSED");engine_->fireEvent("QUEST_FINISHED");
        engine_->fireEvent("MERCHANT_SHOW");closing_=false;
        LOG_INFO("[LOCAL_MERCHANT] original window opened npc=",npc_," offers=",r->vendorStock(npc_).size());
        return true;
    }
    if(name=="merchant_close") {
        if(closing_ || phase_!=DialoguePhase::Merchant)return true;
        return act("close",0);
    }
    if(name=="merchant_buy" || name=="merchant_sell" || name=="merchant_buyback" || name=="merchant_repair") {
        if(phase_!=DialoguePhase::Merchant || !npc_)return false;
        if(name=="merchant_repair")ok=r->repairEquipment(npc_,id); // 4.976 one item or all
        else if(name=="merchant_buyback")ok=r->buybackItem(id,npc_);
        else if(!quantity || quantity>65535)return false;
        else if(name=="merchant_buy")ok=r->buyFromVendor(id,uint16_t(quantity),npc_);
        else ok=r->sellToVendor(id,uint16_t(quantity),npc_);
        publish();timer_=0;engine_->fireEvent("MERCHANT_UPDATE");
        return ok;
    }
    if(name=="close_gossip" || name=="close_quest"){
        const bool gossip=name=="close_gossip";
        // A delayed GossipFrame OnHide after QUEST_DETAIL must not cancel the
        // new quest. Likewise Hide(); Show() rebuilds must not cancel themselves.
        if(closing_ || phase_==DialoguePhase::None ||
           (gossip && phase_!=DialoguePhase::Gossip) ||
           (!gossip && (phase_==DialoguePhase::Gossip || phase_==DialoguePhase::Merchant || phase_==DialoguePhase::Bank || phase_==DialoguePhase::Trainer || phase_==DialoguePhase::Mail || phase_==DialoguePhase::Stable)))return true;
        const auto* frame=engine_->widgets().findByName(gossip?"GossipFrame":"QuestFrame");
        if(frame && frame->shown)return true;
        return act("close",0);
    }
    if(name=="close"){
        if(closing_ || (!npc_ && !selected_))return true;
        if(!npc_&&p->questShareId&&selected_==p->questShareId){r->answerQuestShare(p->questShareId,false);questShareShown_=p->questShareId;} // 4.1005 DeclineQuest
        if(p->gossip.open() && p->gossip.npcGuid==npc_)r->closeGossip();
        r->refreshMerchant(0);
        closing_=true;
        if(phase_==DialoguePhase::Bank)engine_->executeString("if ClearCursor then ClearCursor() end");
        if(phase_==DialoguePhase::Mail && handler_)handler_->closeMailbox();
        if(phase_==DialoguePhase::Stable){r->requestStableOwner(0);if(handler_)handler_->closeStableWindow();}
        npc_=0;selected_=0;pendingQuest_=0;phase_=DialoguePhase::None;publish();
        engine_->fireEvent("GOSSIP_CLOSED");engine_->fireEvent("QUEST_FINISHED");engine_->fireEvent("MERCHANT_CLOSED");engine_->fireEvent("BANKFRAME_CLOSED");engine_->fireEvent("TRAINER_CLOSED");closing_=false;return true;
    }
    if(name=="set_home"){
        if(phase_!=DialoguePhase::Gossip||!npc_)return false;
        ok=r->setHome(npc_);timer_=0;publish();return ok;
    }
    if(name=="petition_open"){
        // GOSSIP_OPTION_PETITIONER: SendCloseGossip, then SendPetitionShowList (GUILD_REGISTRAR_SHOW or
        // PETITION_VENDOR_SHOW opens the registrar).
        if(phase_!=DialoguePhase::Gossip||!npc_||!handler_)return false;
        const auto guid=npc_;
        closing_=true;engine_->fireEvent("GOSSIP_CLOSED");closing_=false;
        handler_->requestPetitionShowlist(guid);return true;
    }
    if(name=="tabard_open"){
        // GOSSIP_OPTION_TABARDDESIGNER: SendCloseGossip, then SendTabardVendorActivate (OPEN_TABARD_FRAME).
        if(phase_!=DialoguePhase::Gossip||!npc_||!handler_)return false;
        const auto guid=npc_;
        closing_=true;engine_->fireEvent("GOSSIP_CLOSED");closing_=false;
        handler_->openTabardDesigner(guid);return true;
    }
    if(name=="auction_open"){
        if(phase_!=DialoguePhase::Gossip||!npc_)return false;
        const auto guid=npc_;closing_=true;engine_->fireEvent("GOSSIP_CLOSED");closing_=false;
        return openAuctionHouse(guid);
    }
    if(name=="gossip_select"){
        // 2.40: an option of the page; the authority answers with a new
        // page revision (update() redraws the frame) or closes it.
        if(phase_!=DialoguePhase::Gossip||!npc_||!p->gossip.open()||p->gossip.npcGuid!=npc_)return false;
        const uint32_t menu=p->gossip.menuId;
        if(!r->gossipSelect(npc_,menu,id))return false;
        // Player::OnGossipSelect's SendPointOfInterest: the option's map marker (SMSG_GOSSIP_POI).
        if(const auto* poi=game::localGossipPoi(menu,id);poi&&handler_)handler_->addLocalGossipPoi(poi->x,poi->y,poi->icon,poi->importance,poi->name);
        return true;
    }
    if(name=="gossip_confirm"){
        // The confirmation box of a priced option: GOSSIP_CONFIRM (index, text, money).
        for(size_t i=0;i<p->gossip.options.size();++i)if(p->gossip.options[i].id==id){
            const auto& o=p->gossip.options[i];
            engine_->fireEvent("GOSSIP_CONFIRM",{std::to_string(i+1),o.boxText,std::to_string(o.boxMoney)});return true;
        }
        return false;
    }
    if(name=="detail" || name=="progress" || name=="reward"){
        const uint32_t scriptOffered=p->gossip.open()&&p->gossip.npcGuid==npc_?p->gossip.offeredQuestId:0;
        if(name=="detail"&&scriptOffered&&scriptOffered==id&&!game::localQuestProgress(*p,id)&&r->content().quest(id)){
            selected_=id;pendingQuest_=0;focus_=0;navigationRoot_=0;phase_=DialoguePhase::Detail;
            publish();closing_=true;engine_->fireEvent("GOSSIP_CLOSED");engine_->fireEvent("QUEST_DETAIL");closing_=false;
            LOG_INFO("[LOCAL_QUEST_UI] opened script-offered quest=",id," npc=",npc_);return true;
        }
        game::LocalRealmNpc partner;
        if(r->dialogueTarget(npc_,partner))for(const auto& n:std::vector<game::LocalRealmNpc>{partner})for(const auto& q:r->questsFor(n))
            if(q.id==id && game::localQuestOffered(*p,n,q)){
                const auto* progress=game::localQuestProgress(*p,id);
                if(name=="reward" && (!progress || progress->status!=game::LocalQuestStatus::Complete))return false;
                selected_=id;pendingQuest_=0;
                // Progress and reward reuse QuestFrame. Re-select the newly
                // shown action even when the outer panel has not changed.
                focus_=0;navigationRoot_=0;
                phase_=name=="detail"?DialoguePhase::Detail:name=="reward"?DialoguePhase::Reward:DialoguePhase::Progress;
                publish();closing_=true;engine_->fireEvent("GOSSIP_CLOSED");
                engine_->fireEvent(name=="detail"?"QUEST_DETAIL":name=="reward"?"QUEST_COMPLETE":"QUEST_PROGRESS");closing_=false;
                LOG_INFO("[LOCAL_QUEST_UI] opened quest=",id," phase=",name," npc=",npc_);return true;
            }return false;
    }
    if((name=="accept" || name=="turnin") && pendingQuest_)return true;
    if(name=="accept"&&!npc_&&p->questShareId&&p->questShareId==id){ok=r->answerQuestShare(id,true);questShareShown_=0;} // 4.1005
    else if(name=="quest_push")ok=r->pushQuest(id); // 4.1005 QuestLogPushQuest
    else if(name=="accept")ok=r->acceptQuest(id,npc_);
    else if(name=="turnin")ok=r->turnInQuest(id,npc_,quantity);
    else if(name=="abandon")ok=r->abandonQuest(id);
    else if(name=="interact_or_attack"){
        if(p->ghost)return r->reclaimCorpse();
        if(p->dead)return false;
        const auto guid=target_?target_():0;
        for(const auto& n:r->npcs())if(n.guid==guid){
            if(n.dead)return r->openLoot(guid); // P20 LAN269 the loot window (CMSG_LOOT)
            if(!n.hostile){ok=r->interact(guid);if(ok)open(guid);return ok;}
            break;
        }
        ok=r->attack(guid);
    }
    else if(name=="attack")ok=r->attack(target_());
    else if(name=="stop")ok=r->stopAttack();
    else if(name=="cancelform")ok=r->cancelForm(id);
    else if(name=="returnhome")ok=r->returnHome();
    else if(name=="cast"){
        const auto* s=r->content().spell(id);
        if(s)ok=r->castSpell(id,localSpellCommandTarget(*s,*p,target_?target_():0,r->players()));
    }
    else if(name=="cancelcast")ok=r->cancelCast();
    else if(name=="use"&&r->itemEnchantsGear(id)){const auto slots=r->itemEnchantSlots(id);uint8_t slot=0;while(slot<31&&slots&&!(slots&(1u<<slot)))++slot;
        ok=r->useItemOnEquipment(id,slots?slot:uint8_t(255));} // 4.135 an item enchant: the first worn item it fits
    else if(name=="use"&&r->itemOpensLocks(id))ok=r->useItemOnItem(id,r->itemKeyTarget(id)); // 4.206 a skeleton key: the first locked item it opens
    else if(name=="use")ok=r->itemTargetsWeapon(id)?r->useItemOnWeapon(id,r->itemPrefersOffHand(id)):r->useItem(id,target_?target_():0); // 4.72 a poison: a worn weapon
    else if(name=="dismount")ok=r->dismount();
    else if(name=="equip")ok=r->equipItem(id);
    else if(name=="respawn")ok=r->respawn();
    else if(name=="reclaimcorpse")ok=r->reclaimCorpse();
    else if(name=="resurrect")ok=r->answerResurrect(id!=0); // 4.34 AcceptResurrect / DeclineResurrect
    else if(name=="save")ok=r->save();
    else if(name=="interact"){ok=r->interact(target_());if(ok)open(target_());}
    if(ok && (name=="accept" || name=="turnin")){
        // On a guest, true means queued, not committed. Leave the details and
        // their NPC identity alive until the host's progress snapshot confirms it.
        pendingQuest_=id;pendingTurnIn_=name=="turnin";pendingQuestSeconds_=0;
    }
    publish();timer_=0; // the dirty-state pass emits only the notifications this action changed
    return ok;
}
}
