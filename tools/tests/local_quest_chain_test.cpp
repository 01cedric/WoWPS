#include "game/local_gameplay.hpp"
#include "game/local_wintergrasp.hpp"
#include "game/local_reputation.hpp"
#include "game/local_faction_dbc.hpp"
#include "game/local_quest_chain_json.hpp"
#include "game/local_quest_eligibility.hpp"
#include "game/local_quest_dialogue.hpp"
#include "game/local_quest_marker.hpp"
#include "game/local_world_catalog.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_salvage.hpp"
#include "game/local_area_trigger_import.hpp"
#include "pipeline/dbc_loader.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cstdlib>
#include <optional>
#include <set>
using namespace wowee::game;
using Json=nlohmann::json;

int main(int argc,char** argv) {
    assert(argc>=2 && argc<=4);std::string error;LocalGameplay game;
    assert(game.loadContent(argv[1],error));
    LocalRealmPlayer base;base.guid=1;base.name="ChainTest";game.initializePlayer(base,true);
    game.tick(0,{&base});assert(game.npcs().size()==1);
    const auto npc=game.npcs()[0];
    const auto* quest=game.content().quest(10);assert(quest && quest->chainGate.defined && quest->prerequisite==999);
    const auto agrees=[&](LocalRealmPlayer player,uint32_t id,bool expected) {
        const auto* q=game.content().quest(id);assert(q);
        assert((!localQuestAcceptanceError(player,*q))==expected);
        assert(localQuestOffered(player,npc,*q)==expected);
        assert((localQuestMarkerStatus(player,npc,{*q})==QuestGiverStatus::AVAILABLE)==expected);
        assert(game.execute(player,{LocalAction::AcceptQuest,npc.guid,id},{&player},error)==expected);
    };
    agrees(base,10,false);
    auto p=base;p.completedQuestIds={1};agrees(p,10,true);
    p.completedQuestIds={2};agrees(p,10,false);
    p.completedQuestIds={2,3};agrees(p,10,true);
    p.completedQuestIds={999};agrees(p,10,false);
    p.completedQuestIds={1};p.level=21;agrees(p,10,false);
    p.level=20;agrees(p,10,true);
    std::cout<<"PASS original alternatives OR, negative-group AND, scalar replacement and maximum level agree in host/dialogue/marker\n";

    agrees(base,11,false);
    p=base;p.quests={{1,LocalQuestStatus::Active,{}}};agrees(p,11,true);
    p.quests[0].status=LocalQuestStatus::Complete;agrees(p,11,true);
    p.quests[0].status=LocalQuestStatus::Rewarded;agrees(p,11,true);
    p.quests.clear();p.completedQuestIds={1};agrees(p,11,true);
    p=base;agrees(p,12,true);
    p.quests={{2,LocalQuestStatus::Active,{}}};agrees(p,12,false);
    p.quests[0].status=LocalQuestStatus::Complete;agrees(p,12,false);
    p.quests.clear();p.completedQuestIds={2};agrees(p,12,false);
    p=base;p.quests={{3,LocalQuestStatus::Active,{}}};agrees(p,12,false);
    p.quests[0].status=LocalQuestStatus::Complete;agrees(p,12,false);
    p.quests.clear();p.completedQuestIds={3};agrees(p,12,true);
    agrees(base,13,false);agrees(base,14,false);
    std::cout<<"PASS active/complete/rewarded predecessor states, forward/reverse breadcrumb predicates and unsupported/missing metadata fail closed\n";

    auto legacy=*quest;legacy.chainGate={};legacy.prerequisite=1;
    assert(!localQuestChainSatisfied(base,legacy));p=base;p.completedQuestIds={1};assert(localQuestChainSatisfied(p,legacy));
    auto reputation=*quest;reputation.requiredMinRepFaction=72;reputation.requiredMinRepValue=100;
    assert(localQuestAcceptanceError(p,reputation));p.reputations={{72,100}};assert(!localQuestAcceptanceError(p,reputation));
    reputation.requiredMaxRepFaction=72;reputation.requiredMaxRepValue=100;
    assert(localQuestAcceptanceError(p,reputation));
    auto classGate=*quest;classGate.allowableClasses=2;assert(localQuestAcceptanceError(p,classGate));
    auto skill=*quest;skill.requiredSkill=164;assert(localQuestAcceptanceError(p,skill));
    // Existing accepted quests can still be handed in after gates become false.
    p=base;p.quests={{10,LocalQuestStatus::Complete,{2}}};assert(localQuestOffered(p,npc,*quest));
    assert(localQuestMarkerStatus(p,npc,{*quest})==QuestGiverStatus::REWARD);
    std::cout<<"PASS legacy compatibility, reputation/race-class/skill gates and already accepted hand-in visibility\n";

    const auto schema2=Json::parse(R"({"schemaVersion":2,"quests":[{"id":10,"alternatives":[[]],"orderedPrevious":[
        {"when":{"questId":1,"statusMask":8},"require":[{"questId":2,"statusMask":8}]},
        {"when":{"questId":3,"statusMask":8},"require":[]}]}]})");
    auto ordered=*quest;ordered.chainGate=parseLocalQuestChainCatalog(schema2).at(10);
    p=base;p.completedQuestIds={1,3};assert(!localQuestChainSatisfied(p,ordered));
    p.completedQuestIds={3};assert(localQuestChainSatisfied(p,ordered));
    p.completedQuestIds={1,2};assert(localQuestChainSatisfied(p,ordered));
    p.completedQuestIds.clear();assert(!localQuestChainSatisfied(p,ordered));
    std::cout<<"PASS ordered predecessor first-match rejection cannot be bypassed by a later rewarded alternative\n";

    auto playerRules=Json::parse(R"({"schemaVersion":2,"quests":[{"id":10,"alternatives":[[
        {"itemId":900,"count":3,"includeBank":true,"negated":false},
        {"factionId":72,"rankMask":16,"negated":false},
        {"spellId":54197,"negated":false}]]}]})");
    auto conditional=*quest;conditional.chainGate=parseLocalQuestChainCatalog(playerRules).at(10);
    p=base;p.inventory={{900,1}};p.bank={{900,2}};p.reputations={{72,3000}};p.knownSpells={54197};
    assert(!localQuestAcceptanceError(p,conditional));
    assert(localQuestOffered(p,npc,conditional));
    assert(localQuestMarkerStatus(p,npc,{conditional})==QuestGiverStatus::AVAILABLE);
    p.bank[0].count=1;assert(localQuestAcceptanceError(p,conditional));p.bank[0].count=2;
    p.reputations[0].standing=2999;assert(localQuestAcceptanceError(p,conditional));p.reputations[0].standing=3000;
    p.knownSpells.clear();assert(localQuestAcceptanceError(p,conditional));p.knownSpells={54197};
    for(size_t i=0;i<3;++i) {
        auto negated=playerRules;negated["quests"][0]["alternatives"][0][i]["negated"]=true;
        conditional.chainGate=parseLocalQuestChainCatalog(negated).at(10);
        assert(!localQuestChainSatisfied(p,conditional));
        auto missing=p;
        if(i==0)missing.bank.fill({});
        if(i==1)missing.reputations[0].standing=0;
        if(i==2)missing.knownSpells.clear();
        assert(localQuestChainSatisfied(missing,conditional));
    }
    std::cout<<"PASS inventory plus bank threshold, exact reputation-rank boundary, known spell and negation agree in admission/dialogue/marker\n";

    const auto rulesPath=std::filesystem::path(argv[1]).parent_path()/"quest_chain_rules.json";
    const auto original=Json::parse(std::ifstream(rulesPath));
    for(unsigned scenario=0;scenario<17;++scenario) {
        auto json=original;auto& row=json["quests"][0];
        switch(scenario) {
        case 0:json["schemaVersion"]=3;break;
        case 1:row["id"]=0;break;
        case 2:json["quests"].push_back(row);break;
        case 3:row["maxLevel"]=81;break;
        case 4:row["alternatives"][0][0]["statusMask"]=0;break;
        case 5:row["alternatives"][0][0]["statusMask"]=15;break;
        case 6:row["alternatives"][0][0]["questId"]=-1;break;
        case 7:row["alternatives"][0].push_back(row["alternatives"][0][0]);break;
        case 8:row["alternatives"]=Json::array();break;
        case 9:row["unsupportedReason"]="blocked";break;
        case 10:row["alternatives"].push_back(Json::array());break;
        case 11:row["alternatives"].push_back(row["alternatives"][0]);break;
        case 12:row["unknownRule"]=true;break;
        case 13:row["alternatives"][0][0]["extraRule"]=true;break;
        case 14:row["maxLevel"]=1.5;break;
        case 15:for(unsigned i=4;i<21;++i)row["alternatives"][0].push_back({{"questId",i},{"statusMask",8}});break;
        case 16:for(unsigned i=4;i<21;++i)row["alternatives"].push_back(Json::array({Json::array({{"questId",i},{"statusMask",8}})}));break;
        }
        bool rejected=false;try {parseLocalQuestChainCatalog(json);}catch(const std::exception&) {rejected=true;}
        assert(rejected);
    }
    std::cout<<"PASS 17 malformed companion schemas, duplicate/unknown fields, status masks and bounded expressions\n";
    for(unsigned scenario=0;scenario<12;++scenario) {
        auto json=schema2;auto& row=json["quests"][0];
        switch(scenario) {
        case 0:json["schemaVersion"]=1;break;
        case 1:row["orderedPrevious"]=Json::array();break;
        case 2:row["orderedPrevious"][0]["when"]["questId"]=0;break;
        case 3:row["orderedPrevious"][0]["when"]["statusMask"]=15;break;
        case 4:row["orderedPrevious"][0]["unknown"]=1;break;
        case 5:row["orderedPrevious"][0]["require"].push_back(row["orderedPrevious"][0]["when"]);break;
        case 6:row["orderedPrevious"].push_back(row["orderedPrevious"][0]);break;
        case 7:for(unsigned i=4;i<21;++i)row["orderedPrevious"].push_back({{"when",{{"questId",i},{"statusMask",8}}},{"require",Json::array()}});break;
        case 8:for(unsigned i=4;i<21;++i)row["orderedPrevious"][0]["require"].push_back({{"questId",i},{"statusMask",8}});break;
        case 9:json=playerRules;json["quests"][0]["alternatives"][0][0]["includeBank"]=1;break;
        case 10:json=playerRules;json["quests"][0]["alternatives"][0][1]["rankMask"]=256;break;
        case 11:json=playerRules;json["quests"][0]["alternatives"][0][2]["negated"]=1;break;
        }
        bool rejected=false;try {parseLocalQuestChainCatalog(json);}catch(const std::exception&) {rejected=true;}
        assert(rejected);
    }
    std::cout<<"PASS 12 malformed schema2 ordered/player predicates and size/type bounds\n";

    char directory[]="/tmp/wowps-quest-chain-XXXXXX";assert(mkdtemp(directory));
    const auto copiedWorld=std::filesystem::path(directory)/"world.json";
    const auto copiedRules=std::filesystem::path(directory)/"quest_chain_rules.json";
    std::filesystem::copy_file(argv[1],copiedWorld);
    LocalGameplay missing;assert(!missing.loadContent(copiedWorld.string(),error));
    std::filesystem::copy_file(rulesPath,copiedRules);
    LocalGameplay first;assert(first.loadContent(copiedWorld.string(),error));
    assert(first.content().fingerprint==game.content().fingerprint);
    auto changed=original;changed["quests"][0]["maxLevel"]=19;std::ofstream(copiedRules)<<changed.dump();
    LocalGameplay second;assert(second.loadContent(copiedWorld.string(),error));
    assert(second.content().fingerprint!=first.content().fingerprint);
    std::filesystem::remove_all(directory);
    std::cout<<"PASS required companion missing-file rejection and immutable rules included in LAN content fingerprint\n";

    {
        // 2.69 quest source item (Player::GiveQuestSourceItem / TakeQuestSourceItem)
        // and ItemDrop destruction with the reward (Player::RewardQuest).
        char sourceDir[]="/tmp/wowps-quest-source-XXXXXX";assert(mkdtemp(sourceDir));
        auto world=Json::parse(std::ifstream(argv[1]));
        world["items"]=Json::array({{{"id",700},{"name","Sealed letter"},{"stack",1}},{{"id",701},{"name","Crate key"},{"stack",20}}});
        world["quests"]=Json::array({{{"id",20},{"giverEntry",90},{"title","Synthetic source item"},{"objectives",Json::array({{{"type","talk"},{"entry",90},{"count",1}}})},
            {"startItem",{{"itemId",700},{"count",1}}},{"itemDrops",Json::array({{{"itemId",701},{"count",65535}}})}},
            {{"id",21},{"giverEntry",90},{"title","Synthetic kept source item"},{"objectives",Json::array({{{"type","collect"},{"entry",700},{"count",1}}})},
            {"startItem",{{"itemId",700},{"count",1},{"keep",true}}}}});
        std::ofstream(std::filesystem::path(sourceDir)/"world.json")<<world.dump();
        std::ofstream(std::filesystem::path(sourceDir)/"quest_chain_rules.json")<<R"({"schemaVersion":1,"quests":[{"id":20,"alternatives":[[]]},{"id":21,"alternatives":[[]]}]})";
        LocalGameplay sourceGame;assert(sourceGame.loadContent((std::filesystem::path(sourceDir)/"world.json").string(),error));
        LocalRealmPlayer s;s.guid=2;s.name="SourceTest";sourceGame.initializePlayer(s,true);sourceGame.tick(0,{&s});
        const auto giver=sourceGame.npcs()[0];
        const auto count=[&](const LocalRealmPlayer& pl,uint32_t id){uint32_t n=0;for(const auto& st:pl.inventory)if(st.itemId==id)n+=st.count;return n;};
        s.inventory.clear();
        assert(sourceGame.execute(s,{LocalAction::AcceptQuest,giver.guid,20},{&s},error));assert(count(s,700)==1);
        assert(sourceGame.execute(s,{LocalAction::AbandonQuest,0,20},{&s},error));assert(count(s,700)==0);
        assert(sourceGame.execute(s,{LocalAction::AcceptQuest,giver.guid,20},{&s},error));assert(count(s,700)==1);
        s.inventory.push_back({701,5});
        // An abandoned quest whose source item is also its required item keeps it.
        assert(sourceGame.execute(s,{LocalAction::AcceptQuest,giver.guid,21},{&s},error));assert(count(s,700)==1);
        assert(sourceGame.execute(s,{LocalAction::AbandonQuest,0,21},{&s},error));assert(count(s,700)==1);
        // A full inventory refuses the quest (CanAddQuest), leaving the log unchanged.
        auto full=s;full.inventory.clear();full.quests.clear();
        for(size_t i=0;i<LocalGameplay::MaxInventory;++i)full.inventory.push_back({701,20});
        assert(!sourceGame.execute(full,{LocalAction::AcceptQuest,giver.guid,20},{&full},error));assert(full.quests.empty());
        assert(sourceGame.execute(s,{LocalAction::Interact,giver.guid,0},{&s},error));
        assert(sourceGame.execute(s,{LocalAction::TurnInQuest,giver.guid,20},{&s},error));
        assert(count(s,701)==0&&count(s,700)==1);
        std::filesystem::remove_all(sourceDir);
        std::cout<<"PASS quest source item given at acceptance, taken on abandonment unless required, full bags refuse, item drops destroyed with the reward\n";
    }
    {
        // 2.70: a quest an item begins (item_template.StartQuest), a repeatable
        // quest and a money payment (negative RewardMoney).
        char itemDir[]="/tmp/wowps-quest-item-XXXXXX";assert(mkdtemp(itemDir));
        auto world=Json::parse(std::ifstream(argv[1]));
        world["items"]=Json::array({{{"id",702},{"name","Torn letter"},{"stack",1},{"startQuest",22}},{{"id",703},{"name","Wool"},{"stack",20}}});
        world["quests"]=Json::array({{{"id",22},{"giverEntry",0},{"turnInEntry",90},{"title","Synthetic item-started"},{"objectives",Json::array({{{"type","talk"},{"entry",90},{"count",1}}})},
            {"starterItem",{{"itemId",702}}}},
            {{"id",23},{"giverEntry",90},{"title","Synthetic repeatable donation"},{"repeatable",true},{"moneyCost",50},{"money",0},{"xp",100},
            {"objectives",Json::array({{{"type","collect"},{"entry",703},{"count",5}}})}},
            {{"id",24},{"giverEntry",90},{"title","Synthetic daily"},{"repeatable",true},{"reset","daily"},{"money",1},{"xp",10},
            {"objectives",Json::array({{{"type","collect"},{"entry",703},{"count",1}}})}},
            {{"id",25},{"giverEntry",90},{"title","Pooled daily A"},{"repeatable",true},{"reset","daily"},{"pool",{{"id",900},{"max",1},{"members",{25,26}}}},
            {"objectives",Json::array({{{"type","collect"},{"entry",703},{"count",1}}})}},
            {{"id",26},{"giverEntry",90},{"title","Pooled daily B"},{"repeatable",true},{"reset","daily"},{"pool",{{"id",900},{"max",1},{"members",{25,26}}}},
            {"objectives",Json::array({{{"type","collect"},{"entry",703},{"count",1}}})}},
            {{"id",27},{"giverEntry",90},{"title","Synthetic letter"},{"rewardMail",{{"template",84},{"delaySeconds",21600},{"subject",""},
                {"body","Thank you for visiting me, $N."},{"items",Json::array({{{"itemId",703},{"count",1}}})}}},
            {"objectives",Json::array({{{"type","collect"},{"entry",703},{"count",1}}})}}});
        std::ofstream(std::filesystem::path(itemDir)/"world.json")<<world.dump();
        std::ofstream(std::filesystem::path(itemDir)/"quest_chain_rules.json")<<R"({"schemaVersion":1,"quests":[{"id":22,"alternatives":[[]]},{"id":23,"alternatives":[[]]},{"id":24,"alternatives":[[]]},{"id":25,"alternatives":[[]]},{"id":26,"alternatives":[[]]},{"id":27,"alternatives":[[]]}]})";
        LocalGameplay itemGame;assert(itemGame.loadContent((std::filesystem::path(itemDir)/"world.json").string(),error));
        LocalRealmPlayer s;s.guid=3;s.name="ItemTest";itemGame.initializePlayer(s,true);itemGame.tick(0,{&s});
        const auto giver=itemGame.npcs()[0];
        const auto count=[&](const LocalRealmPlayer& pl,uint32_t id){uint32_t n=0;for(const auto& st:pl.inventory)if(st.itemId==id)n+=st.count;return n;};
        // No creature offers the item-started quest; using the item accepts it and consumes the item.
        assert(!itemGame.execute(s,{LocalAction::AcceptQuest,giver.guid,22},{&s},error));
        s.inventory={{702,1}};
        assert(itemGame.execute(s,{LocalAction::UseItem,0,702},{&s},error));
        assert(count(s,702)==0&&s.quests.size()==1&&s.quests[0].id==22);
        s.inventory={{702,1}};assert(!itemGame.execute(s,{LocalAction::UseItem,0,702},{&s},error));
        assert(itemGame.execute(s,{LocalAction::Interact,giver.guid,0},{&s},error));
        assert(itemGame.execute(s,{LocalAction::TurnInQuest,giver.guid,22},{&s},error));
        assert(std::binary_search(s.completedQuestIds.begin(),s.completedQuestIds.end(),22u));
        assert(!itemGame.execute(s,{LocalAction::UseItem,0,702},{&s},error));
        // The repeatable donation: paid with the reward, taken again afterwards.
        s.inventory={{703,10}};s.money=60;
        for(unsigned round=0;round<2;++round) {
            assert(itemGame.execute(s,{LocalAction::AcceptQuest,giver.guid,23},{&s},error));
            assert(itemGame.execute(s,{LocalAction::TurnInQuest,giver.guid,23},{&s},error)==(round==0));
            if(round==1)assert(error=="You don't have enough money");
        }
        assert(s.money==10&&count(s,703)==5&&!std::binary_search(s.completedQuestIds.begin(),s.completedQuestIds.end(),23u));
        std::cout<<"PASS item-started quest accepted by using its item, repeatable quest offered again, money payment required and taken\n";
        // 2.85: a daily quest once per reset period (SatisfyQuestDay); the
        // next period (06:00) drops the record.
        s.quests.erase(std::remove_if(s.quests.begin(),s.quests.end(),[](const auto& q){return q.id==23;}),s.quests.end());
        itemGame.setQuestResetPeriods(20000,2857);
        assert(itemGame.execute(s,{LocalAction::AcceptQuest,giver.guid,24},{&s},error));
        assert(itemGame.execute(s,{LocalAction::TurnInQuest,giver.guid,24},{&s},error));
        assert(s.timedQuestRewards.size()==1&&s.timedQuestRewards[0]==(LocalTimedQuestReward{24,1,20000}));
        assert(!std::binary_search(s.completedQuestIds.begin(),s.completedQuestIds.end(),24u));
        assert(!itemGame.execute(s,{LocalAction::AcceptQuest,giver.guid,24},{&s},error)&&error=="You have completed that quest today");
        itemGame.tick(0,{&s});assert(s.timedQuestRewards.size()==1);
        itemGame.setQuestResetPeriods(20001,2857);itemGame.tick(0,{&s});
        assert(s.timedQuestRewards.empty());
        assert(itemGame.execute(s,{LocalAction::AcceptQuest,giver.guid,24},{&s},error));
        std::filesystem::remove_all(itemDir);
        std::cout<<"PASS daily quest: rewarded once per day, offered again after the 06:00 reset\n";
        // 2.87: a daily pool offers max_limit (1) of its two quests each day.
        {
            const auto* a=itemGame.content().quest(25);const auto* b=itemGame.content().quest(26);
            itemGame.setQuestResetPeriods(0,0);
            assert(a&&b&&a->poolId==900&&localQuestAcceptanceError(s,*a)&&localQuestAcceptanceError(s,*b)); // no clock
            bool sawA=false,sawB=false;
            for(uint32_t day=30000;day<30032;++day) {
                itemGame.setQuestResetPeriods(day,day/7);
                const bool offerA=!localQuestAcceptanceError(s,*a),offerB=!localQuestAcceptanceError(s,*b);
                assert(offerA!=offerB);sawA=sawA||offerA;sawB=sawB||offerB;
                if(day==30000)assert(std::string(localQuestAcceptanceError(s,offerA?*b:*a))=="That quest is not offered today");
            }
            assert(sawA&&sawB);
        }
        std::cout<<"PASS daily quest pool: one of its two quests is offered each day, both in turn\n";
        // 2.87: the reward letter waits for the realm's mailbox.
        s.quests.clear();s.inventory={{703,1}};(void)itemGame.takePendingQuestMails();
        assert(itemGame.execute(s,{LocalAction::AcceptQuest,giver.guid,27},{&s},error));
        assert(itemGame.execute(s,{LocalAction::TurnInQuest,giver.guid,27},{&s},error));
        {const auto letters=itemGame.takePendingQuestMails();
         assert(letters.size()==1&&letters[0].recipient==s.guid&&letters[0].questId==27&&letters[0].subject=="Synthetic letter"&&
                letters[0].body=="Thank you for visiting me, $N."&&letters[0].items.size()==1&&letters[0].items[0].itemId==703);
         assert(itemGame.takePendingQuestMails().empty());}
        std::cout<<"PASS quest reward letter queued for the mailbox at the reward (template subject or the quest title)\n";
    }
    {
        // 2.74: a profession quest asks for the skill value (SatisfyQuestSkill),
        // and a reward spell this realm does not carry keeps the reward unclaimed.
        LocalQuestDefinition craft;craft.id=30;craft.giverEntry=90;craft.turnInEntry=90;craft.requiredSkill=164;craft.requiredSkillValue=100;
        LocalRealmPlayer smith;smith.guid=4;smith.race=1;smith.classId=1;smith.level=20;
        assert(localQuestAcceptanceError(smith,craft));
        smith.professions.push_back({164,99,150,0});assert(localQuestAcceptanceError(smith,craft));
        smith.professions[0].current=100;assert(!localQuestAcceptanceError(smith,craft));
        char learnDir[]="/tmp/wowps-quest-learn-XXXXXX";assert(mkdtemp(learnDir));
        auto world=Json::parse(std::ifstream(argv[1]));
        world["quests"]=Json::array({{{"id",24},{"giverEntry",90},{"title","Synthetic lesson"},{"rewardLearnSpells",Json::array({999999})},
            {"objectives",Json::array({{{"type","talk"},{"entry",90},{"count",1}}})}}});
        std::ofstream(std::filesystem::path(learnDir)/"world.json")<<world.dump();
        std::ofstream(std::filesystem::path(learnDir)/"quest_chain_rules.json")<<R"({"schemaVersion":1,"quests":[{"id":24,"alternatives":[[]]}]})";
        LocalGameplay learnGame;assert(learnGame.loadContent((std::filesystem::path(learnDir)/"world.json").string(),error));
        LocalRealmPlayer pupil;pupil.guid=5;pupil.name="Pupil";learnGame.initializePlayer(pupil,true);learnGame.tick(0,{&pupil});
        const auto teacher=learnGame.npcs()[0];
        assert(learnGame.execute(pupil,{LocalAction::AcceptQuest,teacher.guid,24},{&pupil},error));
        assert(learnGame.execute(pupil,{LocalAction::Interact,teacher.guid,0},{&pupil},error));
        assert(!learnGame.execute(pupil,{LocalAction::TurnInQuest,teacher.guid,24},{&pupil},error));
        assert(error.find("does not support")!=std::string::npos&&pupil.quests.size()==1);
        std::filesystem::remove_all(learnDir);
        std::cout<<"PASS profession quest needs the skill value; an unsupported reward spell keeps the reward unclaimed\n";
    }
    {
        // 3.31: the reward spell's effects at the hand-in (Spell::EffectQuestComplete,
        // EffectKillCreditPersonal, EffectQuestClear).
        char markDir[]="/tmp/wowps-quest-mark-XXXXXX";assert(mkdtemp(markDir));
        auto world=Json::parse(std::ifstream(argv[1]));
        const auto talk=Json::array({{{"type","talk"},{"entry",90},{"count",1}}});
        world["quests"]=Json::array({
            {{"id",40},{"giverEntry",90},{"title","Synthetic marker"},{"objectives",talk},
             {"rewardSpellEffects",Json::array({Json::array({2,41,0,0,0,0}),Json::array({2,42,0,0,0,0}),Json::array({2,43,0,4,0,0}),
                                                Json::array({3,90,0,0,0,0}),Json::array({4,45,0,0,0,0})})}},
            {{"id",41},{"giverEntry",90},{"title","Synthetic event"},{"objectives",Json::array({{{"type","event"},{"count",1},{"text","Marked"}}})}},
            {{"id",42},{"giverEntry",90},{"title","Synthetic flag"}},{{"id",43},{"giverEntry",90},{"title","Synthetic hunter flag"}},
            {{"id",44},{"giverEntry",90},{"title","Synthetic credit"},{"objectives",Json::array({{{"type","kill"},{"entry",90},{"count",2}}})}},
            {{"id",45},{"giverEntry",90},{"title","Synthetic cleared"},{"objectives",talk}}});
        std::ofstream(std::filesystem::path(markDir)/"world.json")<<world.dump();
        std::ofstream(std::filesystem::path(markDir)/"quest_chain_rules.json")<<R"({"schemaVersion":1,"quests":[{"id":40,"alternatives":[[]]},{"id":41,"alternatives":[[]]},)"
            R"({"id":42,"alternatives":[[]]},{"id":43,"alternatives":[[]]},{"id":44,"alternatives":[[]]},{"id":45,"alternatives":[[]]}]})";
        LocalGameplay markGame;assert(markGame.loadContent((std::filesystem::path(markDir)/"world.json").string(),error));
        assert(markGame.content().quest(40)->rewardSpellEffects.size()==5);
        LocalRealmPlayer marked;marked.guid=6;marked.name="Marked";markGame.initializePlayer(marked,true);markGame.tick(0,{&marked});
        assert(marked.classId!=3);
        const auto giver=markGame.npcs()[0];
        assert(markGame.execute(marked,{LocalAction::AcceptQuest,giver.guid,45},{&marked},error));
        assert(markGame.execute(marked,{LocalAction::Interact,giver.guid,0},{&marked},error));
        assert(markGame.execute(marked,{LocalAction::TurnInQuest,giver.guid,45},{&marked},error));
        auto has=[&](uint32_t id){return std::binary_search(marked.completedQuestIds.begin(),marked.completedQuestIds.end(),id);};
        assert(has(45));
        for(const uint32_t id:{41u,44u,40u})assert(markGame.execute(marked,{LocalAction::AcceptQuest,giver.guid,id},{&marked},error));
        assert(markGame.execute(marked,{LocalAction::Interact,giver.guid,0},{&marked},error));
        assert(markGame.execute(marked,{LocalAction::TurnInQuest,giver.guid,40},{&marked},error));
        auto logged=[&](uint32_t id){return std::find_if(marked.quests.begin(),marked.quests.end(),[&](const auto& q){return q.id==id;});};
        assert(logged(41)!=marked.quests.end()&&logged(41)->status==LocalQuestStatus::Complete&&!has(41)); // in the log: its event happens
        assert(has(42)&&!has(43)); // not taken: rewarded silently when the player could take it
        assert(logged(44)!=marked.quests.end()&&logged(44)->progress.size()==1&&logged(44)->progress[0]==1);
        assert(!has(45)&&has(40));
        std::filesystem::remove_all(markDir);
        std::cout<<"PASS reward spell effects at the hand-in: a quest in the log completes, another is marked rewarded (its class gate held), a kill credit, a cleared quest\n";
    }
    {
        // P15 kind 9: Spell::EffectQuestComplete of a catalog quest (Nether Gas In a Fel Fire Engine 10850 -> 10855) - in the log
        // AreaExploredOrEventHappens, else SetRewardedQuest only when the quest's own CanTakeQuest gate holds.
        char markDir[]="/tmp/wowps-quest-mark9-XXXXXX";assert(mkdtemp(markDir));
        auto world=Json::parse(std::ifstream(argv[1]));
        const auto talk=Json::array({{{"type","talk"},{"entry",90},{"count",1}}});
        world["quests"]=Json::array({
            {{"id",50},{"giverEntry",90},{"title","Synthetic fuel"},{"objectives",talk},
             {"rewardSpellEffects",Json::array({Json::array({9,51,0,0,0,0}),Json::array({9,52,0,0,0,0}),Json::array({9,53,0,0,0,0})})}},
            {{"id",51},{"giverEntry",90},{"title","Synthetic reaver"},{"objectives",Json::array({{{"type","event"},{"count",1},{"text","Reaver"}}})}},
            {{"id",52},{"giverEntry",90},{"title","Synthetic open"}},{{"id",53},{"giverEntry",90},{"title","Synthetic veteran"},{"minLevel",80}},
            {{"id",54},{"giverEntry",90},{"title","Synthetic second"},{"objectives",talk},
             {"rewardSpellEffects",Json::array({Json::array({9,52,0,0,0,0})})}}});
        std::ofstream(std::filesystem::path(markDir)/"world.json")<<world.dump();
        std::ofstream(std::filesystem::path(markDir)/"quest_chain_rules.json")<<R"({"schemaVersion":1,"quests":[{"id":50,"alternatives":[[]]},{"id":51,"alternatives":[[]]},)"
            R"({"id":52,"alternatives":[[]]},{"id":53,"alternatives":[[]]},{"id":54,"alternatives":[[]]}]})";
        LocalGameplay markGame;assert(markGame.loadContent((std::filesystem::path(markDir)/"world.json").string(),error));
        assert(markGame.content().quest(50)->rewardSpellEffects.size()==3&&markGame.content().quest(50)->rewardSpellEffects[0].kind==kLocalQuestRewardCompleteCatalog);
        LocalRealmPlayer marked;marked.guid=8;marked.name="Fueled";markGame.initializePlayer(marked,true);markGame.tick(0,{&marked});
        assert(marked.level<80);
        const auto giver=markGame.npcs()[0];
        for(const uint32_t id:{51u,50u})assert(markGame.execute(marked,{LocalAction::AcceptQuest,giver.guid,id},{&marked},error));
        assert(markGame.execute(marked,{LocalAction::Interact,giver.guid,0},{&marked},error));
        assert(markGame.execute(marked,{LocalAction::TurnInQuest,giver.guid,50},{&marked},error));
        auto has=[&](uint32_t id){return std::binary_search(marked.completedQuestIds.begin(),marked.completedQuestIds.end(),id);};
        const auto logged=std::find_if(marked.quests.begin(),marked.quests.end(),[](const auto& q){return q.id==51;});
        assert(logged!=marked.quests.end()&&logged->status==LocalQuestStatus::Complete&&!has(51)); // in the log: its event happens
        assert(has(52)&&!has(53)&&has(50)); // the open one is marked rewarded; the level-80 one's own gate keeps it
        assert(!markGame.execute(marked,{LocalAction::AcceptQuest,giver.guid,52},{&marked},error)); // and is no longer offered
        assert(markGame.execute(marked,{LocalAction::AcceptQuest,giver.guid,54},{&marked},error));
        assert(markGame.execute(marked,{LocalAction::Interact,giver.guid,0},{&marked},error));
        assert(markGame.execute(marked,{LocalAction::TurnInQuest,giver.guid,54},{&marked},error)&&has(54)); // already rewarded: nothing more
        std::filesystem::remove_all(markDir);
        std::cout<<"PASS catalog quest-complete reward: in the log its event happens, else marked rewarded only through its own acceptance gate\n";
    }
    {
        // 3.32 GameEventMgr::UpdateEventQuests: a game_event_creature_quest starter
        // offers only while its world event runs; the hand-in stays open after it.
        char eventDir[]="/tmp/wowps-quest-event-XXXXXX";assert(mkdtemp(eventDir));
        auto world=Json::parse(std::ifstream(argv[1]));
        world["quests"]=Json::array({{{"id",60},{"giverEntry",90},{"giverEvent",7},{"title","Synthetic festival"},
            {"objectives",Json::array({{{"type","talk"},{"entry",90},{"count",1}}})}}});
        std::ofstream(std::filesystem::path(eventDir)/"world.json")<<world.dump();
        std::ofstream(std::filesystem::path(eventDir)/"quest_chain_rules.json")<<R"({"schemaVersion":1,"quests":[{"id":60,"alternatives":[[]]}]})";
        LocalGameplay festival;assert(festival.loadContent((std::filesystem::path(eventDir)/"world.json").string(),error));
        assert(festival.content().quest(60)->giverEvent==7);
        LocalRealmPlayer reveller;reveller.guid=7;reveller.name="Reveller";festival.initializePlayer(reveller,true);festival.tick(0,{&reveller});
        const auto host=festival.npcs()[0];
        festival.setActiveWorldEvents({});
        assert(!festival.execute(reveller,{LocalAction::AcceptQuest,host.guid,60},{&reveller},error)&&error.find("does not offer")!=std::string::npos);
        festival.setActiveWorldEvents({0x70000007u});
        assert(festival.execute(reveller,{LocalAction::AcceptQuest,host.guid,60},{&reveller},error));
        festival.setActiveWorldEvents({});
        assert(festival.execute(reveller,{LocalAction::Interact,host.guid,0},{&reveller},error));
        assert(festival.execute(reveller,{LocalAction::TurnInQuest,host.guid,60},{&reveller},error));
        assert(std::binary_search(reveller.completedQuestIds.begin(),reveller.completedQuestIds.end(),60u));
        std::filesystem::remove_all(eventDir);
        std::cout<<"PASS event quest starter: offered only while its world event runs, handed in after it ends\n";
    }
    {
        // 3.35 Player::RewardReputation(Quest): the override / 100, Diplomacy's
        // +10 % for a human, the sister faction's spillover (rate out 0.5), and
        // none for a NO_REP_SPILLOVER quest.
        char repDir[]="/tmp/wowps-quest-rep-XXXXXX";assert(mkdtemp(repDir));
        auto world=Json::parse(std::ifstream(argv[1]));
        const auto talk=Json::array({{{"type","talk"},{"entry",90},{"count",1}}});
        const auto reward=Json::array({{{"factionId",5000},{"valueId",0},{"overrideValue",25000}}});
        world["quests"]=Json::array({
            {{"id",70},{"giverEntry",90},{"title","Synthetic favour"},{"objectives",talk},{"reputationRewards",reward}},
            {{"id",71},{"giverEntry",90},{"title","Synthetic private favour"},{"objectives",talk},{"reputationRewards",reward},{"noRepSpillover",true}}});
        std::ofstream(std::filesystem::path(repDir)/"world.json")<<world.dump();
        std::ofstream(std::filesystem::path(repDir)/"quest_chain_rules.json")<<R"({"schemaVersion":1,"quests":[{"id":70,"alternatives":[[]]},{"id":71,"alternatives":[[]]}]})";
        LocalGameplay favour;assert(favour.loadContent((std::filesystem::path(repDir)/"world.json").string(),error));
        assert(favour.content().quest(71)->noRepSpillover&&!favour.content().quest(70)->noRepSpillover);
        auto row=[](uint32_t id,uint32_t parent,float out){LocalFactionReputationBase r;r.factionId=id;r.parent=parent;r.spilloverRateIn=1.f;r.spilloverRateOut=out;r.spilloverMaxRankIn=7;r.raceMasks[0]=0x7ff;return r;};
        assert(favour.setFactionReputationBases({row(5000,4900,.5f),row(5001,4900,0.f)},error));
        LocalRealmPlayer envoy;envoy.guid=9;envoy.name="Envoy";envoy.race=1;envoy.classId=1;favour.initializePlayer(envoy,true);favour.tick(0,{&envoy});
        const auto patron=favour.npcs()[0];
        for(const uint32_t id:{70u,71u}) {
            assert(favour.execute(envoy,{LocalAction::AcceptQuest,patron.guid,id},{&envoy},error));
            assert(favour.execute(envoy,{LocalAction::Interact,patron.guid,0},{&envoy},error));
            assert(favour.execute(envoy,{LocalAction::TurnInQuest,patron.guid,id},{&envoy},error));
        }
        // 250 x 1.1 = 275 twice; the sister got 275 x 0.5 = 137 (the first rounding down) once.
        assert(localReputationStanding(envoy,5000)==550&&localReputationStanding(envoy,5001)==137);
        std::filesystem::remove_all(repDir);
        std::cout<<"PASS quest reputation: Diplomacy, a sister faction's spillover, none for NO_REP_SPILLOVER\n";
    }
    {
        // 3.36 Player::RewardReputation(Unit*): killing a Venture Co. Strip
        // Miner (674) gives Booty Bay (21) 5 and, by its spillover template,
        // half of it to Gadgetzan, Everlook and Ratchet (369, 470, 577); the
        // row's highest standing (honored) caps Booty Bay.
        char killDir[]="/tmp/wowps-kill-rep-XXXXXX";assert(mkdtemp(killDir));
        auto world=Json::parse(std::ifstream(argv[1]));
        world["npcs"].push_back({{"id",674},{"name","Venture Co. Strip Miner"},{"hostile",true},{"health",1}});
        world["spawns"].push_back({{"id",91},{"entry",674},{"mapId",0},{"x",2},{"y",0},{"z",0}});
        world["quests"]=Json::array();
        std::ofstream(std::filesystem::path(killDir)/"world.json")<<world.dump();
        std::ofstream(std::filesystem::path(killDir)/"quest_chain_rules.json")<<R"({"schemaVersion":1,"quests":[]})";
        LocalGameplay miners;assert(miners.loadContent((std::filesystem::path(killDir)/"world.json").string(),error));
        auto row=[](uint32_t id){LocalFactionReputationBase r;r.factionId=id;r.parent=169;r.spilloverRateIn=1.f;r.spilloverMaxRankIn=7;r.raceMasks[0]=0x7ff;return r;};
        assert(miners.setFactionReputationBases({row(21),row(369),row(470),row(577)},error));
        LocalRealmPlayer goblin;goblin.guid=10;goblin.name="Goblin";goblin.race=2;goblin.classId=1;miners.initializePlayer(goblin,true,80);miners.tick(0,{&goblin});
        auto miner=[&]{return std::find_if(miners.npcs().begin(),miners.npcs().end(),[](const auto& n){return n.entry==674;});};
        assert(miner()!=miners.npcs().end());
        // 4.1039 Creature::SelectLevel rolls the spawn's level 40 / 41 with its creature_classlevelstats health (1829 /
        // 1902) over the fixture's 1, and Creature::IsDamageEnoughForLootingAndReward wants the players to have dealt half
        // of it: the goblin fights the miner down.
        assert((miner()->level==40&&miner()->maxHealth==1829)||(miner()->level==41&&miner()->maxHealth==1902));
        assert(miners.execute(goblin,{LocalAction::Attack,miner()->guid},{&goblin},error));
        for(int step=0;step<1200&&!miner()->dead;++step)miners.tick(0.5f,{&goblin});
        assert(miner()->dead);
        assert(localReputationStanding(goblin,21)==5&&localReputationStanding(goblin,369)==2&&localReputationStanding(goblin,470)==2&&localReputationStanding(goblin,577)==2);
        // At the top of honored the kill adds nothing to Booty Bay; the spillover still flows.
        goblin.reputations={{21,20999}};
        assert(localRewardKillReputation(goblin,miners.factionReputationBases(),674)&&localReputationStanding(goblin,21)==20999&&localReputationStanding(goblin,369)==3);  // the second rounding is up
        std::filesystem::remove_all(killDir);
        std::cout<<"PASS kill reputation: the Strip Miner's Booty Bay 5, the cartel's spillover, the honored cap\n";
    }

    if(argc>=3) {
        LocalGameplay production;assert(production.loadContent(argv[2],error));
        const auto& content=production.content();assert(content.questChainCatalogRequired && content.catalog);
        size_t checked=0,lazy=0,blocked=0;
        for(const auto& entry:content.questChainGates) {
            const auto* q=content.quest(entry.first);assert(q && q->chainGate.defined);
            assert(q->chainGate.unsupportedReason==entry.second.unsupportedReason);
            assert(q->chainGate.alternatives.size()==entry.second.alternatives.size());
            ++checked;if(!q->chainGate.unsupportedReason.empty())++blocked;
            if(std::none_of(content.quests.begin(),content.quests.end(),[&](const auto& authored){return authored.id==q->id;}))++lazy;
        }
        // Re-measured at the pin (4,408 / 50 when last pinned): the shipped catalog's gates grow with every imported quest; 7,837 / 113; P15 7,966 / 115; P15 7,971 / 115; P15 7,979 / 104; P15 7,979 / 96; P15 7,979 / 4 (every catalog quest gated: import_quest_chains.py inputCatalogQuests 7979, compiledGates 7975 + blockedGates 4 - the repeatable predecessors since Save108 - CONDITION_SPAWNMASK 19, AREAID 23 and DAILY_QUEST_DONE 43 compile since P15).
        if(!(checked==8011 && lazy && blocked==0))std::cerr<<"FAIL chain gates: checked "<<checked<<" lazy "<<lazy<<" blocked "<<blocked<<"\n";
        assert(checked==8011 && lazy && blocked==0); // P15 7,995 / 0 (13110, 12243, 13190, 2962, 8955, 9019, 12227, 13233, 13234); P15 7,986 / 0 (4621, 12790, 13845, 14203, 24431); P15 7,981 / 0 (6027 and 13006 admitted; 2851 / 2852 / 8194 / 12604 compile); 3.06: + the quests of the creature types 0 and 10; 3.08: + the open-world object scripts' quests; 3.09: + the instance quest givers'; 3.31: + the reward spell quests (two behind a repeatable one); 3.32: + the event starters' and the serverside reward spells' quests; 3.33: + the quests of open lock alternatives and instance chests; 3.34: + the herb and ore node quests; 3.35: + the NO_REP_SPILLOVER quests (cloth donations); 3.37: + the quests of crafts a recipe item teaches; 3.40: + the QUEST_SPECIAL_FLAGS_CAST quests
        LocalGameplay fresh;assert(fresh.loadContent(argv[2],error));
        for(const auto& entry:content.questChainGates) {
            const auto* q=content.quest(entry.first);
            for(const auto& offered:fresh.content().questsForNpc(q->giverEntry))assert(offered.chainGate.defined);
        }
        std::cout<<"PASS production companion: "<<checked<<" quests, "<<lazy<<" lazy catalog rows, "<<blocked<<" blocked; direct and NPC-list reads attach gates\n";
        // 2.71: a catalog quest chest - Loose Soil (spawn 344) holds the Neru
        // fragment (2661) of Uncovering the Past (299) for whoever needs it.
        constexpr uint32_t soil=0x40000000u|344u;
        const auto* chest=content.gameObject(soil);
        assert(chest && chest->catalogObject && chest->kind==LocalGameObjectKind::Chest && chest->questLootOnly && chest->respawnMs==300000);
        const auto near=content.questObjectsNear(chest->mapId,chest->x+3,chest->y,10.f);
        assert(std::any_of(near.begin(),near.end(),[&](const auto* o){return o->id==soil;}));
        LocalRealmPlayer digger;digger.guid=7;digger.name="Digger";digger.race=1;digger.classId=1;production.initializePlayer(digger,true);
        digger.mapId=chest->mapId;digger.instanceId=0;digger.x=chest->x+1;digger.y=chest->y;digger.z=chest->z;digger.level=25;
        const LocalRealmCommand use{LocalAction::UseGameObject,localGameObjectGuid(soil),soil};
        auto idle=digger;assert(!production.execute(idle,use,{&idle},error));  // no quest: nothing to find
        digger.quests={{299,LocalQuestStatus::Active,{0,0,0,0}}};
        assert(production.nearbyGameObject(digger)&&production.nearbyGameObject(digger)->id==soil);
        assert(production.execute(digger,use,{&digger},error));
        assert(std::any_of(digger.inventory.begin(),digger.inventory.end(),[](const auto& s){return s.itemId==2661&&s.count==1;}));
        assert(production.questObjectDepleted(digger.guid,soil));
        digger.inventory.clear();assert(!production.execute(digger,use,{&digger},error)&&error=="Object is depleted");
        for(unsigned t=0;t<1204;++t)production.tick(.25f,{&digger});  // tick steps at most 250 ms
        assert(!production.questObjectDepleted(digger.guid,soil));
        {
            // 3.34: a herbalism-locked catalog node - Sungrass (spawn 211138,
            // Felwood) holds the Fel Creep of Salve via Gathering (4105).
            constexpr uint32_t sungrass=0x40000000u|211138u;
            const auto* node=content.gameObject(sungrass);
            assert(node&&node->catalogObject&&node->kind==LocalGameObjectKind::Resource&&node->requiredSkillId==182&&node->requiredSkill==230);
            LocalRealmPlayer herbalist;herbalist.guid=8;herbalist.name="Herbalist";herbalist.race=1;herbalist.classId=1;production.initializePlayer(herbalist,true);
            herbalist.mapId=node->mapId;herbalist.instanceId=0;herbalist.x=node->x+1;herbalist.y=node->y;herbalist.z=node->z;herbalist.level=50;
            const LocalRealmCommand gather{LocalAction::UseGameObject,localGameObjectGuid(sungrass),sungrass};
            auto unskilled=herbalist;assert(!production.execute(unskilled,gather,{&unskilled},error));  // no herbalism
            herbalist.professions.push_back({182,230,300,0});
            assert(production.execute(herbalist,gather,{&herbalist},error));
            assert(std::any_of(herbalist.inventory.begin(),herbalist.inventory.end(),[](const auto& s){return s.itemId==8838&&s.count>=1;}));
            std::cout<<"PASS catalog herb node: Sungrass needs herbalism 230 and yields its herbs\n";
        }
        std::cout<<"PASS catalog quest chest: found near its spawn, gated by the quest, looted once, depleted for 300 s per character\n";
        // 2.71: a quest-giver object - the Searing Gorge poster (spawn 6971,
        // entry 179827) starts JOB OPPORTUNITY: Culling the Competition (7729).
        constexpr uint32_t poster=0x40000000u|6971u;
        const auto* board=content.gameObject(poster);
        assert(board && board->kind==LocalGameObjectKind::QuestGiver && board->entry==179827 &&
               std::find(board->questStarts.begin(),board->questStarts.end(),7729u)!=board->questStarts.end());
        const auto* job=content.quest(7729);assert(job && job->giverObject==179827 && !job->giverEntry);
        {
            // P15 Hodir's Helm (spawn 270, entry 192080, size 100; its SmartGameObjectAI only plays the Helm Sparkle Bunnies' scene)
            // starts and ends Polishing the Helm (13006).
            const auto* helm=content.gameObject(0x40000000u|270u);
            assert(helm&&helm->kind==LocalGameObjectKind::QuestGiver&&helm->entry==192080&&std::abs(helm->scale-100.f)<0.01f&&
                   std::find(helm->questStarts.begin(),helm->questStarts.end(),13006u)!=helm->questStarts.end());
            const auto* polishing=content.quest(13006);assert(polishing&&polishing->giverObject==192080);
        }
        LocalRealmPlayer reader;reader.guid=8;reader.name="Reader";reader.race=1;reader.classId=1;production.initializePlayer(reader,true);
        reader.mapId=board->mapId;reader.instanceId=0;reader.x=board->x+2;reader.y=board->y;reader.z=board->z;reader.level=45;
        assert(!localQuestAcceptanceError(reader,*job));
        auto far=reader;far.x+=30;
        assert(!production.execute(far,{LocalAction::AcceptQuest,localGameObjectGuid(poster),7729},{&far},error));
        assert(!production.execute(reader,{LocalAction::UseGameObject,localGameObjectGuid(poster),poster},{&reader},error));
        assert(production.execute(reader,{LocalAction::AcceptQuest,localGameObjectGuid(poster),7729},{&reader},error));
        assert(reader.quests.size()==1&&reader.quests[0].id==7729);
        assert(!production.execute(reader,{LocalAction::TurnInQuest,localGameObjectGuid(poster),7729},{&reader},error));
        std::cout<<"PASS quest-giver object: the poster offers its quest within reach, accepts it by object guid, and is no ender\n";
        // 2.72 areatrigger_involvedrelation: The Fargodeep Mine (62) is explored
        // inside its 10 yd trigger sphere, not beside it.
        const auto* mine=content.quest(62);assert(mine && mine->exploreTriggers.size()==1 && mine->objectives.size()==1);
        const auto& trigger=mine->exploreTriggers[0];
        LocalRealmPlayer scout;scout.guid=9;scout.name="Scout";scout.race=1;scout.classId=1;production.initializePlayer(scout,true);
        scout.mapId=trigger.mapId;scout.instanceId=0;scout.x=trigger.x+trigger.radius+2;scout.y=trigger.y;scout.z=trigger.z;scout.level=4;
        scout.quests={{62,LocalQuestStatus::Active,{0}}};
        production.tick(.25f,{&scout});assert(scout.quests[0].status==LocalQuestStatus::Active);
        scout.x=trigger.x+trigger.radius-2;production.tick(.25f,{&scout});
        assert(scout.quests[0].status==LocalQuestStatus::Complete&&scout.quests[0].progress[0]==1);
        // P15 RequiredPlayerKills: No Mercy! (13233) / Make Them Pay! (13234) ask 15 player kills in Icecrown (210).
        for(const uint32_t pvpQuest:{13233u,13234u}){const auto* pvp=content.quest(pvpQuest);assert(pvp&&pvp->objectives.size()==1&&pvp->objectives[0].type==LocalQuestObjective::Type::Pvp&&pvp->objectives[0].entry==210&&pvp->objectives[0].count==15);}
        // 2.72 GOOBER objectives: Thwarting Kolkar Aggression (786) - using the
        // Valley of Trials attack plan (entry 3189) credits it (KillCreditGO).
        const auto* kolkar=content.quest(786);assert(kolkar && kolkar->objectives[0].type==LocalQuestObjective::Type::Object && kolkar->objectives[0].entry==3189);
        const auto plans=content.questObjectsNear(1,-1056.98f,-4596.39f,5.f);
        const LocalGameObject* plan=nullptr;for(const auto* o:plans)if(o->entry==3189)plan=o;
        assert(plan && plan->kind==LocalGameObjectKind::Goober && plan->respawnMs==30000);
        LocalRealmPlayer grunt;grunt.guid=10;grunt.name="Grunt";grunt.race=2;grunt.classId=1;production.initializePlayer(grunt,true);
        grunt.mapId=plan->mapId;grunt.instanceId=0;grunt.x=plan->x+1;grunt.y=plan->y;grunt.z=plan->z;grunt.level=5;
        grunt.quests={{786,LocalQuestStatus::Active,{0,0,0}}};
        const LocalRealmCommand usePlan{LocalAction::UseGameObject,localGameObjectGuid(plan->id),plan->id};
        assert(production.execute(grunt,usePlan,{&grunt},error));assert(grunt.quests[0].progress[0]==1);
        assert(!production.execute(grunt,usePlan,{&grunt},error)&&error=="Object is not ready yet");
        std::cout<<"PASS exploration trigger explores its quest inside the sphere; a goober objective is credited once per use and waits its auto-close time\n";
        {
            // P15 the Sturdy Vine (spawn 992, entry 190622) of Some Make Lemonade, Some Make Liquor (12634): its data10 51844 ->
            // spell_q12634_despawn_fruit_tosser's pick of the Banana Bunch / Orange / Papaya chests at the user, whose loot is
            // the quest's fruit.
            constexpr uint32_t vineId=0x40000000u|992u;
            const auto* vine=content.gameObject(vineId);
            assert(vine&&vine->kind==LocalGameObjectKind::Goober&&vine->entry==190622&&vine->questGate==12634&&
                   vine->useSpell.objectChoices==std::vector<uint32_t>({190625,190624,190623,190625}));
            const auto* lemonade=content.quest(12634);assert(lemonade&&lemonade->objectives.size()==3);
            LocalRealmPlayer picker;picker.guid=13;picker.name="Picker";picker.race=3;picker.classId=1;production.initializePlayer(picker,true);
            picker.mapId=vine->mapId;picker.instanceId=0;picker.x=vine->x+1;picker.y=vine->y;picker.z=vine->z;picker.level=76;
            const LocalRealmCommand shake{LocalAction::UseGameObject,localGameObjectGuid(vineId),vineId};
            auto idle=picker;assert(!production.execute(idle,shake,{&idle},error)); // without the quest the vine is not used
            picker.quests={{12634,LocalQuestStatus::Active,{0,0,0}}};
            std::set<uint32_t> seen;
            for(unsigned attempt=0;attempt<60&&picker.quests[0].status!=LocalQuestStatus::Complete;++attempt) {
                assert(production.execute(picker,shake,{&picker},error));
                const auto objects=production.transientObjects();
                const auto fruit=std::find_if(objects.begin(),objects.end(),[&](const auto& o){
                    return (o.entry==190623||o.entry==190624||o.entry==190625)&&std::abs(o.x-picker.x)<1.f&&std::abs(o.y-picker.y)<1.f;});
                assert(fruit!=objects.end());seen.insert(fruit->entry);
                std::string looted;
                (void)production.execute(picker,{LocalAction::UseGameObject,fruit->guid,0},{&picker},looted); // a fruit already gathered stays (QuestRequired loot)
                for(unsigned t=0;t<36;++t)production.tick(.25f,{&picker}); // the vine's 8 s wait
            }
            assert(picker.quests[0].status==LocalQuestStatus::Complete&&seen.size()==3);
            for(const uint32_t item:{38656u,38653u,38655u})
                assert(std::any_of(picker.inventory.begin(),picker.inventory.end(),[&](const auto& s){return s.itemId==item;}));
            std::cout<<"PASS Sturdy Vine: its use drops one of the three fruit chests at the user, whose loot completes Some Make Lemonade\n";
        }
        {
            // P15 Scratches (10556): npc_daranelle (21469, spawn at 2035.28 6834.91 173.778) credits [DND]Kaliri Aura Dispel 21511 to a
            // character under Lashh'an Channel (36904, the Fistful of Feathers 30530 at the Lashh'an Circle) with a Kaliri Totem 21468
            // within 10 yd; without the totem nothing happens.
            const auto* scratches=content.quest(10556);assert(scratches);
            const auto totemsOf=[&](uint64_t owner){std::vector<const LocalRealmNpc*> out;
                for(const auto& m:production.npcs())if(m.entry==21468&&m.npcSummoner==owner&&!m.npcUnsummoned&&!m.dead)out.push_back(&m);return out;};
            LocalRealmPlayer plain;plain.guid=31;plain.name="Plain";plain.race=4;plain.classId=1;production.initializePlayer(plain,true);
            plain.mapId=530;plain.instanceId=0;plain.x=2037.f;plain.y=6835.f;plain.z=173.8f;plain.level=67;
            plain.quests={{10556,LocalQuestStatus::Active,{0,0,0,0}}};plain.inventory.push_back({30530,1});
            for(unsigned t=0;t<12;++t)production.tick(.25f,{&plain});
            assert(std::any_of(production.npcs().begin(),production.npcs().end(),[](const auto& m){return m.entry==21469;}));
            assert(plain.quests[0].status==LocalQuestStatus::Active); // no channel, no totem: no analysis
            LocalRealmPlayer channeler=plain;channeler.guid=32;channeler.name="Channeler";
            channeler.x=1614.f;channeler.y=6934.5f;channeler.z=159.1f; // the Lashh'an Circle (spell focus 1430)
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&channeler});
            assert(production.execute(channeler,{LocalAction::UseItem,0,30530},{&channeler},error));
            for(unsigned t=0;t<20;++t)production.tick(.25f,{&channeler}); // the 4 s cast
            auto totems=totemsOf(channeler.guid);assert(totems.size()==1&&totems[0]->npcSummonSpellId==36904);
            const uint64_t totemGuid=totems[0]->guid;
            channeler.x=2037.f;channeler.y=6835.f;channeler.z=173.8f; // back at Daranelle; the totem brought along
            auto& totem=*std::find_if(const_cast<std::vector<LocalRealmNpc>&>(production.npcs()).begin(),
                                      const_cast<std::vector<LocalRealmNpc>&>(production.npcs()).end(),[&](const auto& m){return m.guid==totemGuid;});
            totem.x=channeler.x+2;totem.y=channeler.y;totem.z=channeler.z;
            for(unsigned t=0;t<8&&channeler.quests[0].status!=LocalQuestStatus::Complete;++t)production.tick(.25f,{&channeler});
            assert(channeler.quests[0].status==LocalQuestStatus::Complete);
            for(unsigned t=0;t<12;++t)production.tick(.25f,{&channeler}); // DespawnOrUnsummon(2s)
            assert(totemsOf(channeler.guid).empty());
            std::cout<<"PASS Scratches: Daranelle analyses the Lashh'an Channel with its Kaliri Totem near (credit 21511), not without it\n";
        }
        {
            // P15 Burning to Help (12683): Take Sputum Sample 52308 credits Colvin Norrington 28771 and removes Hydra Sputum 52307 only
            // while the user carries it (spell_q12683_take_sputum_sample); without it the use does nothing.
            const auto* burning=content.quest(12683);assert(burning);
            const auto* sample=content.item(39164);assert(sample&&sample->useEvent.userAuraRequired==52307);
            const auto sputum=[&](const LocalRealmPlayer& p){return std::count_if(p.statAuras.begin(),p.statAuras.end(),[](const auto& a){return a.spellId==52307&&a.remainingMs;});};
            LocalRealmPlayer sampler;sampler.guid=33;sampler.name="Sampler";sampler.race=1;sampler.classId=1;production.initializePlayer(sampler,true);
            sampler.mapId=571;sampler.instanceId=0;sampler.x=5800.f;sampler.y=-1600.f;sampler.z=240.f;sampler.level=77;
            sampler.quests={{12683,LocalQuestStatus::Active,{0,0,0,0}}};sampler.inventory.push_back({39164,1});
            const auto credited=[&](const LocalRealmPlayer& p){
                for(size_t i=0;i<burning->objectives.size();++i)if(burning->objectives[i].entry==28771)return uint32_t(p.quests[0].progress[i]);return 0u;};
            assert(production.execute(sampler,{LocalAction::UseItem,0,39164},{&sampler},error));
            assert(credited(sampler)==0); // no Hydra Sputum: nothing
            LocalStatAura held{};held.spellId=52307;held.remainingMs=20000;held.mapId=sampler.mapId;held.casterGuid=sampler.guid;
            sampler.statAuras.push_back(held);
            for(unsigned t=0;t<64;++t)production.tick(.25f,{&sampler}); // the item's 15 s cooldown
            sampler.statAuras.push_back(held);
            assert(production.execute(sampler,{LocalAction::UseItem,0,39164},{&sampler},error));
            assert(credited(sampler)==1&&sputum(sampler)==0);
            std::cout<<"PASS Burning to Help: the Sample Container credits 28771 and clears Hydra Sputum only under it\n";
        }
        {
            // P15 CONDITION_SPAWNMASK (19): the ICC weeklies offer themselves by the raid's size - Residue Rendezvous 10 (24873,
            // mask 5: 10 normal / heroic) and 25 (24878, mask 10).
            const auto* ten=content.quest(24873);const auto* twentyFive=content.quest(24878);
            assert(ten&&twentyFive&&ten->chainGate.unsupportedReason.empty()&&twentyFive->chainGate.unsupportedReason.empty());
            LocalRealmPlayer raider;raider.guid=34;raider.name="Raider";raider.race=1;raider.classId=1;production.initializePlayer(raider,true);
            raider.level=80;
            const std::string unmet="Quest chain requirements are not satisfied";
            const auto why=[&](const LocalQuestDefinition& q){const char* w=localQuestAcceptanceError(raider,q);return std::string(w?w:"");};
            raider.mapSpawnMode=0;assert(why(*ten)!=unmet&&why(*twentyFive)==unmet);
            raider.mapSpawnMode=1;assert(why(*ten)==unmet&&why(*twentyFive)!=unmet);
            raider.mapSpawnMode=2;assert(why(*ten)!=unmet&&why(*twentyFive)==unmet);
            std::cout<<"PASS CONDITION_SPAWNMASK: Residue Rendezvous 10 / 25 by the map's spawn mode\n";
            // P15 CONDITION_AREAID (23): Fire Brigade Practice 11360 only in Goldshire (area 87); CONDITION_DAILY_QUEST_DONE (43):
            // Return of the Lich Hunter 12692 only with today's Frenzyheart Champion 12582 rewarded.
            const auto* brigade=content.quest(11360);const auto* lichHunter=content.quest(12692);
            assert(brigade&&lichHunter&&brigade->chainGate.unsupportedReason.empty()&&lichHunter->chainGate.unsupportedReason.empty());
            raider.mapSpawnMode=0;raider.areaId=12;assert(why(*brigade)==unmet);
            raider.areaId=87;assert(why(*brigade)!=unmet);
            assert(why(*lichHunter)==unmet);
            raider.timedQuestRewards.push_back({12582,1,0});assert(why(*lichHunter)!=unmet);
            raider.timedQuestRewards.back().kind=2;assert(why(*lichHunter)==unmet); // a weekly record is no daily
            std::cout<<"PASS CONDITION_AREAID / CONDITION_DAILY_QUEST_DONE: Fire Brigade Practice in Goldshire, Return of the Lich Hunter after today's daily\n";
            {
                // P15 CONDITION_AURA (1): Congratulations! 12604 only while the character holds On Patrol 51573 (the Troll Patrol
                // dailies' SourceSpellID) and On Patrol Heartbeat Script 53707 (their RewardSpell) - both imported as inert markers.
                const auto* congratulations=content.quest(12604);const auto* patrol=content.quest(12501);
                assert(congratulations&&congratulations->chainGate.unsupportedReason.empty()&&patrol&&patrol->sourceSelfAura==51573u&&patrol->rewardCastSpell==53707u);
                // (the two markers' client import: local_item_chance_on_hit_test)
                const auto hold=[&](uint32_t spell){LocalStatAura a{};a.spellId=spell;a.remainingMs=60000;a.mapId=raider.mapId;a.instanceId=raider.instanceId;raider.statAuras.push_back(a);};
                raider.statAuras.clear();assert(why(*congratulations)==unmet);
                hold(51573);assert(why(*congratulations)==unmet);
                hold(53707);assert(why(*congratulations)!=unmet);
                raider.statAuras.front().remainingMs=0;assert(why(*congratulations)==unmet); // On Patrol ran out
                raider.statAuras.clear();
                // P15 CONDITION_WORLD_STATE (11): Apprentice Angler 8194 once the Fishing Extravaganza has its winner (world state 198,
                // set by Riggle Bassbait's Master Angler reward), and its money at the completion by level.
                const auto* apprentice=content.quest(8194);
                assert(apprentice&&apprentice->chainGate.unsupportedReason.empty());
                localSetWorldState(198,0);assert(!localQuestChainSatisfied(raider,*apprentice));
                localSetWorldState(198,1);assert(localQuestChainSatisfied(raider,*apprentice));
                localSetWorldState(198,0);
                assert(localApprenticeAnglerMoney(10)==85&&localApprenticeAnglerMoney(60)==2300&&localApprenticeAnglerMoney(70)==11200&&localApprenticeAnglerMoney(80)==19000);
                // P15 the Wild Leather Boots / Leggings (2851 / 2852): SatisfyQuestPreviousQuest walks 2847 first (libstdc++ order).
                const auto* boots=content.quest(2851);
                assert(boots&&boots->chainGate.unsupportedReason.empty()&&!boots->chainGate.orderedPrevious.empty()&&boots->chainGate.orderedPrevious.front().when.questId==2847);
                LocalRealmPlayer tanner;tanner.guid=37;tanner.name="Tanner";tanner.race=1;tanner.classId=1;production.initializePlayer(tanner,true);tanner.level=40;
                assert(!localQuestChainSatisfied(tanner,*boots));
                tanner.completedQuestIds={2847};assert(localQuestChainSatisfied(tanner,*boots));
                tanner.completedQuestIds={2849};assert(!localQuestChainSatisfied(tanner,*boots)); // 2849's group asks 2848 and 2850 too
                tanner.completedQuestIds={2848,2849,2850};assert(localQuestChainSatisfied(tanner,*boots));
                std::cout<<"PASS CONDITION_AURA / CONDITION_WORLD_STATE / libstdc++ predecessor order: Congratulations! under On Patrol and its heartbeat, "
                           "Apprentice Angler after the Master Angler's winner (and its completion money), the Wild Leather Boots after 2847\n";
            }
            {
                // P15 SatisfyQuestPreviousQuest with a repeatable previous quest: Return to Primal Torntusk 7847 after Recover the
                // Key! 7846 (repeatable) - IsQuestRewarded holds from its first reward on (rewardedRepeatableQuests), the
                // repeatable itself is offered again, and a daily / weekly reset (timedQuestRewards pruned) leaves it.
                const auto* key=content.quest(7846);const auto* torntusk=content.quest(7847);
                assert(key&&key->repeatable&&torntusk&&torntusk->chainGate.unsupportedReason.empty());
                LocalRealmPlayer hunter;hunter.guid=35;hunter.name="Hunter";hunter.race=2;hunter.classId=1;production.initializePlayer(hunter,true);
                hunter.mapId=0;hunter.instanceId=0;hunter.x=-529.3f;hunter.y=-3873.f;hunter.z=232.6f;hunter.level=60;
                const auto whyH=[&](const LocalQuestDefinition& q){const char* w=localQuestAcceptanceError(hunter,q);return std::string(w?w:"");};
                assert(whyH(*torntusk)==unmet&&hunter.rewardedRepeatableQuests.empty());
                for(unsigned t=0;t<8;++t)production.tick(.25f,{&hunter});
                const auto elder=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& m){return m.entry==14757;});
                assert(elder!=production.npcs().end());
                hunter.quests={{7846,LocalQuestStatus::Complete,{0,0,0,0}}};hunter.inventory.push_back({19064,1});
                assert(production.execute(hunter,{LocalAction::Interact,elder->guid,0},{&hunter},error));
                assert(production.execute(hunter,{LocalAction::TurnInQuest,elder->guid,7846},{&hunter},error));
                assert(hunter.rewardedRepeatableQuests==std::vector<uint32_t>({7846u})&&!std::binary_search(hunter.completedQuestIds.begin(),hunter.completedQuestIds.end(),7846u));
                assert(whyH(*torntusk)!=unmet);                 // offered after the first reward
                assert(whyH(*key)!="Quest reward already claimed"); // the repeatable stays repeatable
                hunter.timedQuestRewards.clear();assert(whyH(*torntusk)!=unmet); // a reset prunes the period records, not this
                // Player::SatisfyQuestExclusiveGroup with a weekly member (Shadow Vault: Fueling the Demolishers 236 beside Fueling
                // the Demolishers 13197): refused while 13197 is done this week, offered again after the weekly reset.
                const auto* fueling=content.quest(236);assert(fueling&&fueling->chainGate.unsupportedReason.empty());
                LocalRealmPlayer vault;vault.guid=36;vault.name="Vault";vault.race=2;vault.classId=1;production.initializePlayer(vault,true);vault.level=80;
                assert(localQuestChainSatisfied(vault,*fueling));                 // the admission gate itself
                vault.timedQuestRewards.push_back({13197,2,0});assert(!localQuestChainSatisfied(vault,*fueling));
                vault.timedQuestRewards.clear();assert(localQuestChainSatisfied(vault,*fueling));
                std::cout<<"PASS repeatable predecessors: Return to Primal Torntusk after the first Recover the Key! reward (kept over resets); "
                           "the Shadow Vault exclusive weekly by this week's record\n";
            }
        }
        {
            // P15 the Locked ball and chain (spawn 20785, entry 1721; Lock 36: the Dull Iron Key beside Pick Lock and a type-0
            // alternative) is The Rescue 498's goober objective, opened with the key.
            constexpr uint32_t chainId=0x40000000u|20785u;
            const auto* chain=content.gameObject(chainId);
            assert(chain&&chain->kind==LocalGameObjectKind::Goober&&chain->entry==1721);
            const auto* rescue=content.quest(498);
            assert(rescue&&rescue->objectives.size()==2&&rescue->objectives[0].type==LocalQuestObjective::Type::Object&&rescue->objectives[0].entry==1721);
            assert(chain->keyItemId==3467);
            LocalRealmPlayer rescuer;rescuer.guid=14;rescuer.name="Rescuer";rescuer.race=2;rescuer.classId=1;production.initializePlayer(rescuer,true);
            rescuer.mapId=chain->mapId;rescuer.instanceId=0;rescuer.x=chain->x+1;rescuer.y=chain->y;rescuer.z=chain->z;rescuer.level=30;
            rescuer.quests={{498,LocalQuestStatus::Active,{0,0}}};
            const LocalRealmCommand unlock{LocalAction::UseGameObject,localGameObjectGuid(chainId),chainId};
            assert(!production.execute(rescuer,unlock,{&rescuer},error)&&error=="Requires a key"); // without the Dull Iron Key
            rescuer.inventory.push_back({3467,1});
            assert(production.execute(rescuer,unlock,{&rescuer},error)&&rescuer.quests[0].progress[0]==1);
            // P15 the Nerubian Scourge Eggs (Azjol-Nerub, 193051): a plain instance quest goober the instance catalog makes usable.
            const auto* egg=content.gameObject(0x20000000u|67339u);
            assert(egg&&egg->instanceObject&&egg->kind==LocalGameObjectKind::Goober&&egg->playerUsable&&egg->questGate==13182);
            const auto* eggs=content.quest(13182);
            assert(eggs&&eggs->objectives.size()==1&&eggs->objectives[0].type==LocalQuestObjective::Type::Object&&eggs->objectives[0].entry==193051);
            // P15 the Gift of the Observer (Algalon's chest, 194821 / 194822): its loot holds Reply-Code Alpha.
            assert(localSalvageHasLoot(kLocalSalvageSummonedChest,27030)&&localSalvageHasLoot(kLocalSalvageSummonedChest,26974));
            const auto* reply=content.quest(13631);assert(reply&&reply->starterItemId==46052);
            // P15 Nether Gas In a Fel Fire Engine (10850): its serverside reward spell 38758 completes Fel Reavers, No Thanks! (10855).
            const auto* gas=content.quest(10850);
            assert(gas&&gas->rewardSpellEffects.size()==1&&gas->rewardSpellEffects[0].kind==kLocalQuestRewardCompleteCatalog&&gas->rewardSpellEffects[0].value==10855);
            std::cout<<"PASS P15 catalog paths: the ball and chain opened with its key, the Azjol-Nerub eggs, the Gift of the Observer's Reply-Code, Nether Gas\n";
            {
                // P15 the Serpent Statue (spawn 12609, entry 177673; lock 1299: the Gem of the Serpent 15766): its use summons Lord
                // Kragaru (12369) 3.5 s later through the Naga Beam - the Book of the Ancients' (6027) holder.
                constexpr uint32_t statueId=0x40000000u|12609u;
                const auto* statue=content.gameObject(statueId);
                assert(statue&&statue->entry==177673&&statue->kind==LocalGameObjectKind::Goober&&statue->keyItemId==15766);
                const auto* book=content.quest(6027);assert(book&&book->objectives.size()==2);
                LocalRealmPlayer seeker;seeker.guid=38;seeker.name="Seeker";seeker.race=1;seeker.classId=1;production.initializePlayer(seeker,true);
                seeker.mapId=statue->mapId;seeker.instanceId=0;seeker.x=statue->x+1;seeker.y=statue->y;seeker.z=statue->z;seeker.level=40;
                const LocalRealmCommand pray{LocalAction::UseGameObject,localGameObjectGuid(statueId),statueId};
                assert(!production.execute(seeker,pray,{&seeker},error)&&error=="Requires a key");
                seeker.inventory.push_back({15766,1});
                const auto kragaru=[&]{return std::count_if(production.npcs().begin(),production.npcs().end(),[](const auto& m){return m.entry==12369&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned;});};
                const auto before=kragaru();
                assert(production.execute(seeker,pray,{&seeker},error));
                for(unsigned t=0;t<12;++t)production.tick(.25f,{&seeker});assert(kragaru()==before); // 3 s: the beam still gathers
                for(unsigned t=0;t<4;++t)production.tick(.25f,{&seeker});assert(kragaru()==before+1);
                std::cout<<"PASS Serpent Statue: the Gem of the Serpent opens it, Lord Kragaru comes 3.5 s later\n";
            }
            {
                // P15 Learning to Leave and Return: the Magical Way (12790): the Teleport to Violet Stand Crystal (spawn 61747, entry
                // 191229, go_tele_to_violet_stand: the quest rewarded or incomplete) casts Teleport to Violet Stand 42953 - the
                // character stands at the Violet Stand and the Dalaran Teleport Crystal Flag (12845) is rewarded; the Teleport to Dalaran
                // Crystal (spawn 150001, 191230, go_tele_to_dalaran_crystal: the flag rewarded) casts 54620 back to Dalaran. Each use is
                // the objective's KillCreditGO.
                constexpr uint32_t violetId=0x40000000u|61747u,dalaranId=0x40000000u|150001u;
                const auto* violet=content.gameObject(violetId);const auto* back=content.gameObject(dalaranId);
                assert(violet&&violet->entry==191229&&violet->kind==LocalGameObjectKind::Goober&&violet->useSpell.spellId==42953&&violet->useSpell.teleport);
                assert(back&&back->entry==191230&&back->useSpell.spellId==54620&&back->useSpell.teleport);
                const auto* magical=content.quest(12790);assert(magical&&magical->objectives.size()==2);
                LocalRealmPlayer mage;mage.guid=39;mage.name="Leaver";mage.race=1;mage.classId=8;production.initializePlayer(mage,true);
                mage.mapId=violet->mapId;mage.instanceId=0;mage.x=violet->x+1;mage.y=violet->y;mage.z=violet->z;mage.level=74;
                const LocalRealmCommand toStand{LocalAction::UseGameObject,localGameObjectGuid(violetId),violetId};
                assert(!production.execute(mage,toStand,{&mage},error)); // neither taken nor rewarded: the script returns true
                mage.quests={{12790,LocalQuestStatus::Active,{0,0}}};
                assert(production.execute(mage,toStand,{&mage},error)&&mage.quests[0].progress[0]==1);
                assert(std::abs(mage.x-5732.47f)<1.f&&std::abs(mage.y-1016.42f)<1.f&&std::binary_search(mage.completedQuestIds.begin(),mage.completedQuestIds.end(),12845u));
                const LocalRealmCommand toDalaran{LocalAction::UseGameObject,localGameObjectGuid(dalaranId),dalaranId};
                LocalRealmPlayer stranger=mage;stranger.guid=40;stranger.completedQuestIds.clear();stranger.x=back->x+1;stranger.y=back->y;stranger.z=back->z;
                assert(!production.execute(stranger,toDalaran,{&stranger},error)&&error.find("cannot be used until")!=std::string::npos);
                mage.x=back->x+1;mage.y=back->y;mage.z=back->z;
                assert(production.execute(mage,toDalaran,{&mage},error)&&mage.quests[0].status==LocalQuestStatus::Complete);
                assert(std::abs(mage.x-5807.75f)<1.f&&std::abs(mage.y-588.063f)<1.f);
                std::cout<<"PASS P15 12790: the Violet Stand crystal (quest gate, teleport, the Dalaran Teleport Crystal Flag) and the Dalaran crystal (flag gate, teleport back)\n";
            }
            {
                // P15 the Bag of Fishing Treasures (46007, the Dalaran fishing dailies' reward): its references (10016-10018 always,
                // twice; the Stormjewels' 10019 at 1 %) roll as LootTemplate::Process does, and its conditioned rows reach only an
                // opener who meets them (LootItem::AllowedForPlayer): the Waterlogged Recipes (49667 starts 24431, 48679 starts 14203)
                // with cooking 300, 48679 only after 24431; reference 10016's Sealed Vial of Poison (46004, starts 13845) until 13845.
                const auto* bag=content.item(46007);
                assert(bag&&bag->contentRefs.size()==4&&!bag->contentConditions.empty());
                for(const uint32_t q:{13845u,14203u,24431u}){const auto* quest=content.quest(q);assert(quest&&quest->starterItemId);}
                LocalRealmPlayer angler;angler.guid=42;angler.name="Angler";angler.race=1;angler.classId=1;production.initializePlayer(angler,true);
                angler.mapId=571;angler.instanceId=0;angler.x=5800.f;angler.y=650.f;angler.z=610.f;angler.level=80;
                const auto openMany=[&](LocalRealmPlayer& who,unsigned times){std::map<uint32_t,unsigned> got;
                    for(unsigned i=0;i<times;++i){who.inventory.clear();who.inventory.push_back({46007,1});
                        assert(production.execute(who,{LocalAction::UseItem,0,46007},{&who},error));
                        for(const auto& st:who.inventory)if(st.itemId)got[st.itemId]+=st.count;}
                    return got;};
                auto plain=openMany(angler,600);
                assert(!plain.count(49667)&&!plain.count(48679)&&plain.count(46004)); // no cooking: no recipe; the vial until 13845
                angler.professions.push_back({185,300,450,0});
                auto cook=openMany(angler,600);assert(cook.count(49667)&&!cook.count(48679)); // 48679 waits for 24431
                angler.completedQuestIds.push_back(13845u);angler.completedQuestIds.push_back(24431u);
                std::sort(angler.completedQuestIds.begin(),angler.completedQuestIds.end());
                auto after=openMany(angler,600);assert(after.count(48679)&&!after.count(46004));
                std::cout<<"PASS P15 Bag of Fishing Treasures: references and conditions - the Waterlogged Recipes and the Sealed Vial of Poison\n";
            }
            {
                // P15 Scourge Tactics (13008): pool 7001 keeps one of its two Webbed Crusaders on one spot (PoolGroup<Creature>::
                // SpawnObject, equal chances) - 30268 (an ambusher) or 30273 (the Freed Crusader and the credit), rolled anew at
                // every respawn; the placed spawn 151826 carries both entries.
                assert(content.npc(30273)&&content.npc(30268));
                const auto* tactics=content.quest(13008);assert(tactics&&tactics->objectives.size()==1&&tactics->objectives[0].entry==30274);
                std::cout<<"PASS P15 13008: the Webbed Crusader pools' two entries carried on their spot\n";
            }
        }
        // 2.73 holiday spawns: the Stormwind Master Fire Eater (spawn 90512)
        // stands there only while the Midsummer Fire Festival (event 1) runs.
        assert(content.catalog->spawnEvent(90512)==1 && content.catalog->spawnEvent(344)==0);
        LocalRealmPlayer visitor;visitor.guid=11;visitor.name="Visitor";visitor.race=1;visitor.classId=1;production.initializePlayer(visitor,true);
        visitor.mapId=0;visitor.instanceId=0;visitor.x=-8830.f;visitor.y=851.8f;visitor.z=99.1f;visitor.level=20;
        const auto present=[&]{return std::any_of(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.spawnId==90512;});};
        production.setActiveWorldEvents({});
        for(unsigned t=0;t<16;++t)production.tick(.25f,{&visitor});
        assert(!present());
        production.setActiveWorldEvents({0x70000001u});  // the realm's id for game_event 1
        for(unsigned t=0;t<16&&!present();++t)production.tick(.25f,{&visitor});
        assert(present());
        production.setActiveWorldEvents({});
        for(unsigned t=0;t<16&&present();++t)production.tick(.25f,{&visitor});
        assert(!present());
        std::cout<<"PASS holiday spawn: the Master Fire Eater appears with Midsummer and leaves when it ends\n";
        // 2.73 holiday objects: the Goldshire Candy Bucket (spawn 81108) stands
        // only during Hallow's End (event 12); its quest (12286) is taken and
        // handed in at the bucket, complete at once (no objective).
        constexpr uint32_t bucket=0x40000000u|81108u;
        const auto* candy=content.gameObject(bucket);
        assert(candy && candy->kind==LocalGameObjectKind::QuestGiver && candy->eventId==12);
        LocalRealmPlayer child;child.guid=12;child.name="Child";child.race=1;child.classId=1;production.initializePlayer(child,true);
        child.mapId=0;child.instanceId=0;child.x=candy->x+1;child.y=candy->y;child.z=candy->z;child.level=10;
        production.setActiveWorldEvents({});
        assert(!production.questObjectPresent(*candy));
        assert(!production.execute(child,{LocalAction::AcceptQuest,localGameObjectGuid(bucket),12286},{&child},error));
        production.setActiveWorldEvents({0x7000000Cu});
        assert(production.questObjectPresent(*candy));
        assert(production.execute(child,{LocalAction::AcceptQuest,localGameObjectGuid(bucket),12286},{&child},error));
        assert(child.quests.size()==1&&child.quests[0].status==LocalQuestStatus::Complete);
        assert(production.execute(child,{LocalAction::TurnInQuest,localGameObjectGuid(bucket),12286},{&child},error));
        assert(std::binary_search(child.completedQuestIds.begin(),child.completedQuestIds.end(),12286u));
        assert(std::any_of(child.inventory.begin(),child.inventory.end(),[](const auto& s){return s.itemId==37586;}));
        production.setActiveWorldEvents({});
        std::cout<<"PASS holiday object: the Candy Bucket stands only in Hallow's End, its quest is taken and handed in at once\n";
        // 2.78 spell_area phases; 4.953 with the Wintergrasp rule of
        // SpellArea::IsFitToRequirements: in area 4538 (the Sunken Ring) the
        // factory phase of the team holding its workshop - 56618 (phase 16)
        // under a Horde defence - and in the zone the defenders' control phase
        // 55773 (phase 65), so the phase there is 81; elsewhere it is 1.
        // Spawn 88310 (creature 31841, phasemask 16) is seen only there.
        assert(content.catalog&&content.catalog->spawnPhaseMask(88310)==16&&content.catalog->spawnPhaseMask(1)==1);
        LocalRealmPlayer rider;rider.guid=13;rider.name="Rider";rider.race=1;rider.classId=1;production.initializePlayer(rider,true);
        rider.mapId=571;rider.instanceId=0;rider.x=4318.f;rider.y=2400.f;rider.z=392.7f;rider.level=70;
        production.setupWintergrasp(LocalWgTeam::Horde,3600000);
        production.setPlayerArea(rider.guid,4197,4538);
        for(unsigned t=0;t<4;++t)production.tick(.25f,{&rider});
        assert(rider.phaseMask==81&&production.playerPhaseSpells(rider.guid)==(std::vector<uint32_t>{55773u,56618u}));
        // 2.84: a world event's own phase bit (from bit 16 up, LocalRealm's
        // reconcileWorldEventPhases) survives the spell_area update.
        {
            assert(!content.worldEvents.empty());
            uint32_t eventBits=0;for(const auto& event:content.worldEvents)eventBits|=event.activePhaseMask|event.inactivePhaseMask;
            assert(eventBits&&!(eventBits&0xffffu));
            const uint32_t bit=content.worldEvents[0].activePhaseMask;
            rider.phaseMask|=bit;
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&rider});
            assert(rider.phaseMask==(81u|bit));
            rider.phaseMask&=~bit;
        }
        const auto sentinel=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.spawnId==88310;});
        assert(sentinel!=production.npcs().end()&&sentinel->requiredPhaseMask==16&&production.npcVisibleTo(rider,*sentinel));
        production.setPlayerArea(rider.guid,210,4500);
        for(unsigned t=0;t<4;++t)production.tick(.25f,{&rider});
        assert(rider.phaseMask==1&&production.playerPhaseSpells(rider.guid).empty());
        const auto again=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.spawnId==88310;});
        assert(again==production.npcs().end()||!production.npcVisibleTo(rider,*again));
        std::cout<<"PASS spell_area phases: phase 81 in area 4538 under a Horde defence (55773, 56618), the phase-16 spawn seen only there; phase 1 elsewhere\n";
        // A quest-gated row: area 4421 gives 54635 (phase 2) once quest 12821
        // is rewarded (quest_start_status 64 = 1 << QUEST_STATUS_REWARDED).
        production.setPlayerArea(rider.guid,67,4421);
        for(unsigned t=0;t<4;++t)production.tick(.25f,{&rider});
        assert(rider.phaseMask==1);
        rider.completedQuestIds.push_back(12821);std::sort(rider.completedQuestIds.begin(),rider.completedQuestIds.end());
        for(unsigned t=0;t<4;++t)production.tick(.25f,{&rider});
        assert(rider.phaseMask==2&&production.playerPhaseSpells(rider.guid)==(std::vector<uint32_t>{54635u}));
        std::cout<<"PASS quest-gated phase: area 4421 phases the player to 2 only after quest 12821 is rewarded\n";
        // 2.82 vehicles boarded by spell click: the Horde Siege Tank (25334,
        // Vehicle.dbc 26, four seats, the driver in seat 0) at spawn 76299
        // takes a clicker with quest 11652 in progress (CONDITION_QUESTTAKEN).
        {
            const auto* boarding=content.catalog->vehicleBoarding(25334);
            assert(boarding&&boarding->vehicleId==26&&boarding->seats==4&&boarding->controller==0&&boarding->usable==0xF&&boarding->spell==46598);
            assert(boarding->conditions.size()==1&&boarding->conditions[0].type==9&&boarding->conditions[0].value1==11652);
            LocalRealmPlayer driver;driver.guid=14;driver.name="Driver";driver.race=2;driver.classId=1;production.initializePlayer(driver,true);
            driver.mapId=571;driver.instanceId=0;driver.x=2794.f;driver.y=6738.6f;driver.z=7.8f;driver.level=70;
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&driver});
            const auto tank=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.spawnId==76299;});
            assert(tank!=production.npcs().end()&&tank->vehicleId==26&&tank->vehicleSeatCount==4&&tank->vehicleControllerSeat==0);
            const uint64_t tankGuid=tank->guid;const float startX=tank->x;
            std::string why;
            assert(!production.execute(driver,{LocalAction::EnterVehicle,tankGuid,0},{&driver},why)&&why=="You cannot ride that now");
            driver.quests.push_back({11652,LocalQuestStatus::Active,{0,0,0}});
            assert(production.execute(driver,{LocalAction::EnterVehicle,tankGuid,0},{&driver},why));
            assert(driver.vehicleGuid==tankGuid&&driver.vehicleControl&&driver.vehicleSeat==0);
            assert(production.moveVehicle(driver,571,startX+0.8f,tank->y,tank->z,tank->orientation,0));
            const auto moved=std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){return n.guid==tankGuid;});
            assert(moved!=production.npcs().end()&&std::fabs(moved->x-(startX+0.8f))<0.01f);
            assert(production.execute(driver,{LocalAction::ExitVehicle,0,0},{&driver},why)&&!driver.vehicleGuid);
            std::cout<<"PASS spell-click vehicle: the Horde Siege Tank takes a driver with quest 11652, who moves it and leaves\n";
        }
        // 2.83 a vehicle action bar from creature_template_spell: the
        // Valkyrion Harpoon Gun (30066, Vehicle.dbc 213) fires Flaming Harpoon
        // (55812), a TRIGGER_MISSILE at TARGET_DEST_TRAJ, as an aimed shot.
        {
            const auto* kit=content.vehicleKit(213);
            assert(kit&&kit->abilities[0].spellId==55812&&kit->abilities[0].projectileSpeed==35.f&&kit->abilities[0].damage==750&&
                   kit->abilities[0].areaRadius==7.f&&kit->abilities[0].seatMask==1&&kit->abilities[0].powerType==LocalVehiclePowerType::None);
            LocalRealmPlayer gunner;gunner.guid=15;gunner.name="Gunner";gunner.race=1;gunner.classId=1;production.initializePlayer(gunner,true);
            gunner.mapId=571;gunner.instanceId=0;gunner.x=7355.f;gunner.y=-84.8f;gunner.z=777.6f;gunner.level=78;
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&gunner});
            const auto gun=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.spawnId==86667;});
            assert(gun!=production.npcs().end()&&gun->vehicleId==213);
            const uint64_t gunGuid=gun->guid;std::string why;
            assert(production.execute(gunner,{LocalAction::EnterVehicle,gunGuid,0},{&gunner},why)&&gunner.vehicleControl);
            LocalRealmCommand fire{LocalAction::VehicleAbility,0,0};fire.serviceNpcGuid=gunGuid;
            if(!production.execute(gunner,fire,{&gunner},why))std::cerr<<"harpoon: "<<why<<"\n";
            assert(why=="Vehicle projectile launched");
            assert(!production.execute(gunner,fire,{&gunner},why)&&why=="Vehicle ability is not ready");
            assert(production.execute(gunner,{LocalAction::ExitVehicle,0,0},{&gunner},why));
            std::cout<<"PASS vehicle action bar: the Valkyrion Harpoon Gun fires Flaming Harpoon as an aimed shot, then waits its cooldown\n";
        }
        // 2.84 creature_template KillCredit: a Bonechewer Mutant (16876,
        // KillCredit1 21161) counts for Fel Orc Scavengers (10482).
        {
            const auto* mutant=content.npc(16876);
            assert(mutant&&mutant->killCredit[0]==21161);
            const auto* scavengers=content.quest(10482);
            assert(scavengers&&scavengers->objectives.size()==1&&scavengers->objectives[0].type==LocalQuestObjective::Type::Kill&&
                   scavengers->objectives[0].entry==21161&&scavengers->objectives[0].count==20);
            LocalRealmPlayer hunter;hunter.guid=16;hunter.name="Hunter";hunter.race=1;hunter.classId=1;production.initializePlayer(hunter,true);
            hunter.mapId=530;hunter.instanceId=0;hunter.x=-600.f;hunter.y=2500.f;hunter.z=40.f;hunter.level=60;
            hunter.quests={{10482,LocalQuestStatus::Active,{0,0,0,0}}};
            assert(production.restorePendingScriptKills({{hunter.guid,16876,0,2}}));
            production.tick(.25f,{&hunter});
            assert(production.pendingScriptKills().empty());
            assert(hunter.quests[0].progress[0]==2&&hunter.quests[0].status==LocalQuestStatus::Active);
            std::cout<<"PASS KillCredit: a Bonechewer Mutant kill counts for Fel Orc Scavengers' credit entry\n";
        }
        // 2.85 an on-use CREATE_ITEM at a spell focus: the Crystal Phial (5185)
        // becomes the Filled Crystal Phial (5184) of Crown of the Earth (921)
        // only at the Teldrassil moonwell (focus radius 13 yd).
        {
            const auto* phial=content.item(5185);
            assert(phial&&phial->useCreate.spellId==4976&&phial->useCreate.itemId==5184&&phial->useCreate.consume&&
                   phial->useCreate.focus.size()==1&&phial->useCreate.focus[0].radius==13.f);
            LocalRealmPlayer druid;druid.guid=17;druid.name="Druid";druid.race=4;druid.classId=11;production.initializePlayer(druid,true);
            druid.mapId=1;druid.instanceId=0;druid.x=10709.6f+40.f;druid.y=762.342f;druid.z=1320.24f;druid.level=10;
            druid.quests={{921,LocalQuestStatus::Active,{0}}};druid.inventory={{5185,1}};
            std::string why;
            assert(!production.execute(druid,{LocalAction::UseItem,0,5185},{&druid},why)&&why=="Requires a nearby object");
            druid.x=10709.6f+5.f;
            assert(production.execute(druid,{LocalAction::UseItem,0,5185},{&druid},why)&&why=="Created Filled Crystal Phial");
            const auto held=[&](uint32_t id){uint32_t n=0;for(const auto& st:druid.inventory)if(st.itemId==id)n+=st.count;return n;};
            assert(held(5185)==0&&held(5184)==1&&druid.quests[0].status==LocalQuestStatus::Complete);
            std::cout<<"PASS item use creates an item: the Crystal Phial fills only at the moonwell, and completes Crown of the Earth\n";
        }
        // 2.88 a container that opens: the Gnarlpine Necklace (8049) holds
        // Tallonkai's Jewel (8050) for Ferocitas the Dream Eater (2459).
        {
            const auto* necklace=content.item(8049);
            assert(necklace&&necklace->contents.size()==1&&necklace->contents[0].itemId==8050);
            LocalRealmPlayer elf;elf.guid=19;elf.name="Elf";elf.race=4;elf.classId=1;production.initializePlayer(elf,true);
            elf.mapId=1;elf.instanceId=0;elf.x=10000.f;elf.y=1000.f;elf.z=1300.f;elf.level=10;elf.inventory={{8049,1}};
            const auto* ferocitas=content.quest(2459);assert(ferocitas);
            {LocalQuestProgress q;q.id=2459;q.progress.assign(ferocitas->objectives.size(),0);elf.quests={q};}  // the jewel is quest loot
            std::string why;assert(production.execute(elf,{LocalAction::UseItem,0,8049},{&elf},why)&&why=="Opened Gnarlpine Necklace");
            const auto held=[&](uint32_t id){uint32_t n=0;for(const auto& st:elf.inventory)if(st.itemId==id)n+=st.count;return n;};
            assert(held(8049)==0&&held(8050)==1);
            assert(!production.execute(elf,{LocalAction::UseItem,0,8049},{&elf},why));
            std::cout<<"PASS container: the Gnarlpine Necklace opens into Tallonkai's Jewel and is used up\n";
        }
        // 3.37 Player::CastItemUseSpell's learning case: Recipe: Westfall Stew
        // (728) casts Learning (483, 3 s, InterruptFlags 15) and teaches
        // Westfall Stew (2543) to a cook of skill 50 (item RequiredSkill 185 /
        // RequiredSkillRank 50); a known recipe stays in the bags; moving
        // interrupts the cast and keeps the item.
        {
            const auto* book=content.item(728);
            assert(book&&book->teachRecipe.spellId==2543&&book->teachRecipe.learningSpellId==483&&book->teachRecipe.castTimeMs==3000&&
                   book->teachRecipe.interruptFlags==15&&book->teachRecipe.requiredSkill==185&&book->teachRecipe.requiredSkillRank==50&&
                   !book->teachRecipe.allowableRaces&&!book->teachRecipe.team);
            LocalGameplay kitchen;assert(kitchen.loadContent(argv[2],error));
            LocalRecipe stew;stew.spellId=2543;stew.skillId=185;stew.requiredSkill=50;stew.createdItemId=733;stew.name="Westfall Stew";
            stew.reagents={{729,1},{730,1},{731,1}};
            assert(kitchen.setRecipes({stew},error));
            LocalRealmPlayer cook;cook.guid=21;cook.name="Cook";cook.race=1;cook.classId=1;kitchen.initializePlayer(cook,true);
            cook.mapId=0;cook.instanceId=0;cook.x=-9460.f;cook.y=40.f;cook.z=57.f;cook.level=15;cook.inventory={{728,2}};
            const auto held=[&](const LocalRealmPlayer& who,uint32_t id){uint32_t n=0;for(const auto& st:who.inventory)if(st.itemId==id)n+=st.count;return n;};
            std::string why;
            assert(!kitchen.execute(cook,{LocalAction::UseItem,0,728},{&cook},why)&&why=="You do not have the required proficiency for that item");
            cook.professions={{185,40,75,0}};
            assert(!kitchen.execute(cook,{LocalAction::UseItem,0,728},{&cook},why)&&why=="You aren't skilled enough to use that item");
            cook.professions={{185,50,75,0}};
            auto mover=cook;
            assert(kitchen.execute(cook,{LocalAction::UseItem,0,728},{&cook},why)&&why=="Learning Westfall Stew");
            assert(cook.castingSpellId==483&&cook.castTotalMs==3000&&cook.castItemId==728&&cook.knownRecipes.empty());
            for(int i=0;i<11;++i)kitchen.tick(.25f,{&cook}); // a tick advances at most 250 ms
            assert(cook.castingSpellId==483&&cook.castRemainingMs==250&&cook.knownRecipes.empty()&&held(cook,728)==2);
            kitchen.tick(.25f,{&cook});
            assert(!cook.castingSpellId&&cook.castStatus==LocalCastStatus::Finished&&cook.knownRecipes==std::vector<uint32_t>{2543}&&held(cook,728)==1);
            assert(!kitchen.execute(cook,{LocalAction::UseItem,0,728},{&cook},why)&&why=="You already know that"&&held(cook,728)==2-1);
            // A step away ends the cast (SPELL_INTERRUPT_FLAG_MOVEMENT); the recipe stays.
            mover.guid=22;mover.name="Mover";
            assert(kitchen.execute(mover,{LocalAction::UseItem,0,728},{&mover},why));
            mover.x+=2.f;kitchen.tick(.5f,{&mover});
            assert(!mover.castingSpellId&&mover.castStatus==LocalCastStatus::Interrupted&&mover.knownRecipes.empty()&&held(mover,728)==2);
            std::cout<<"PASS recipe item: Recipe: Westfall Stew casts Learning for 3 s and teaches a cook of 50; known stays, moving interrupts\n";
        }
        // 2.94 a collected item another quest rewards: Thunderbrew Lager (117)
        // gives the Keg of Thunderbrew Lager (1262) that Dry Times (116)
        // collects; the objective counts the keg already in the bags.
        {
            const auto* lager=content.quest(117);const auto* dry=content.quest(116);
            assert(lager&&lager->rewardItem==1262&&dry&&dry->objectives.size()==4&&dry->objectives[0].entry==1262);
            LocalRealmPlayer human;human.guid=20;human.name="Human";human.race=1;human.classId=1;production.initializePlayer(human,true);
            human.mapId=0;human.instanceId=0;human.x=-11272.6f+2.f;human.y=1455.03f;human.z=89.63f;human.level=20;
            {LocalQuestProgress q;q.id=117;q.status=LocalQuestStatus::Complete;q.progress={5};human.quests={q};}
            human.inventory={{1274,5}};
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&human});
            const auto near=[&](uint32_t entry){const auto it=std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){return n.entry==entry;});
                assert(it!=production.npcs().end());return it->guid;};
            std::string why;
            assert(production.execute(human,{LocalAction::Interact,near(239),0},{&human},why));
            assert(production.execute(human,{LocalAction::TurnInQuest,near(239),117},{&human},why));
            const auto held=[&](uint32_t id){uint32_t n=0;for(const auto& st:human.inventory)if(st.itemId==id)n+=st.count;return n;};
            assert(held(1262)==1&&held(1274)==0);
            human.x=-9211.5f+2.f;human.y=-2145.7f;human.z=64.44f;
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&human});
            assert(production.execute(human,{LocalAction::Interact,near(346),0},{&human},why));
            assert(production.execute(human,{LocalAction::AcceptQuest,near(346),116},{&human},why));
            const auto dryLog=std::find_if(human.quests.begin(),human.quests.end(),[](const auto& q){return q.id==116;});
            assert(dryLog!=human.quests.end()&&dryLog->progress.size()==4&&dryLog->progress[0]==1&&dryLog->progress[1]==0&&
                   dryLog->status==LocalQuestStatus::Active);
            std::cout<<"PASS quest reward as a source: the Thunderbrew Lager keg counts for Dry Times at acceptance\n";
        }
        // 2.94 an event quest an installed SmartAI row credits: Lorax's Tale
        // (5126) completes when the player picks Lorax's (10918) gossip option
        // (GOSSIP_SELECT 21326/0 -> CALL_AREAEXPLOREDOREVENTHAPPENS).
        {
            const auto* tale=content.quest(5126);
            assert(tale&&tale->objectives.size()==1&&tale->objectives[0].type==LocalQuestObjective::Type::Event);
            LocalRealmPlayer smith;smith.guid=21;smith.name="Smith";smith.race=1;smith.classId=1;production.initializePlayer(smith,true);
            smith.mapId=1;smith.instanceId=0;smith.x=5042.13f+2.f;smith.y=-4845.89f;smith.z=869.82f;smith.level=60;
            {LocalQuestProgress q;q.id=5126;q.progress={0};smith.quests={q};}
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&smith});
            const auto lorax=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.entry==10918;});
            assert(lorax!=production.npcs().end());
            std::string why;
            assert(production.execute(smith,{LocalAction::Interact,lorax->guid,0},{&smith},why));
            // The talk runs 3049 -> 21322 -> ... -> 21326; the first option
            // of each page leads on, the last one credits the quest.
            for(unsigned page=0;page<8&&smith.gossip.menuId!=21326;++page) {
                LocalRealmCommand next{LocalAction::GossipSelect,lorax->guid,0};next.bid=smith.gossip.menuId;
                assert(smith.gossip.menuId&&production.execute(smith,next,{&smith},why));
            }
            assert(smith.gossip.menuId==21326&&smith.quests[0].progress[0]==0);
            LocalRealmCommand pick{LocalAction::GossipSelect,lorax->guid,0};pick.bid=21326;
            assert(production.execute(smith,pick,{&smith},why));
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&smith});
            assert(smith.quests[0].progress[0]==1&&smith.quests[0].status==LocalQuestStatus::Complete);
            std::cout<<"PASS SmartAI event credit: Lorax's gossip option completes Lorax's Tale\n";
        }
        // 2.86 an item used on a creature: Gordawg's Boulder (24501, spell
        // 32001) at a Shattered Rumbler (17157, spawn 60525) reaches its
        // SmartAI SPELLHIT, whose timed list summons three Crushers (18181)
        // and ends the Rumbler (Shattering the Veil, 9849).
        if(argc==4) {
            // The client's creature spells, as the application installs them,
            // so the Rumbler's SmartAI rows are usable.
            const std::filesystem::path dir=argv[3];
            const auto bytes=[](const std::filesystem::path& path){std::ifstream in(path,std::ios::binary);return std::vector<uint8_t>{std::istreambuf_iterator<char>(in),{}};};
            {
                // 3.35 the client's Faction.dbc as the application installs it:
                // 105 reputation factions, the Aldor's gain spills -1.1 to the
                // Scryers and 0.5 to the Sha'tar (rate out 1.0 under Shattrath
                // City); Lower City takes no spillover (rate in 0).
                static wowee::pipeline::DBCFile factionDbc;assert(factionDbc.load(bytes(dir/"Faction.dbc")));
                const auto bases=localFactionReputationBasesFromDbc(factionDbc);
                assert(bases.size()==105&&production.setFactionReputationBases(bases,error));
                LocalRealmPlayer rival;rival.guid=19;rival.race=2;rival.classId=1;
                localSetReputation(rival,production.factionReputationBases(),932,250.f,true,false);
                assert(localReputationStanding(rival,932)==250&&localReputationStanding(rival,934)==-275&&
                       localReputationStanding(rival,935)==125&&localReputationStanding(rival,1011)==0);
                std::cout<<"PASS client Faction.dbc reputation rows: the Aldor's gain, the Scryers' loss, the Sha'tar's share\n";
                {
                    // P15 Avast Ye, Admiral! (4621): Baron Revilgaz (2496) and Fleet Master Seahorn (2487), Booty Bay's faction template 120,
                    // are its kill objectives - Booty Bay below 1 (RequiredMaxRepFaction 21) and at war with it (ReputationMgr::SetAtWar),
                    // the reaction is hostile and the quest giver may be attacked (Unit::GetFactionReactionTo, _IsValidAttackTarget).
                    const auto* avast=content.quest(4621);
                    assert(avast&&avast->objectives.size()==2&&avast->objectives[0].entry==2496&&avast->objectives[1].entry==2487);
                    // A realm of its own with the client's faction templates and race factions (application_local_realm.cpp).
                    LocalGameplay bay;assert(bay.loadContent(argv[2],error)&&bay.setFactionReputationBases(bases,error));
                    static wowee::pipeline::DBCFile templateDbc,raceDbc;
                    assert(templateDbc.load(bytes(dir/"FactionTemplate.dbc"))&&raceDbc.load(bytes(dir/"ChrRaces.dbc")));
                    std::vector<LocalFactionTemplate> templates;
                    for(uint32_t row=0;row<templateDbc.getRecordCount();++row) {
                        LocalFactionTemplate v;v.id=templateDbc.getUInt32(row,0);v.faction=templateDbc.getUInt32(row,1);v.flags=templateDbc.getUInt32(row,2);
                        v.factionGroup=templateDbc.getUInt32(row,3);v.friendGroup=templateDbc.getUInt32(row,4);v.enemyGroup=templateDbc.getUInt32(row,5);
                        for(uint32_t i=0;i<4;++i){v.enemies[i]=templateDbc.getUInt32(row,6+i);v.friends[i]=templateDbc.getUInt32(row,10+i);}
                        templates.push_back(v);
                    }
                    std::array<uint32_t,12> races{};
                    for(uint32_t row=0;row<raceDbc.getRecordCount();++row){const auto race=raceDbc.getUInt32(row,0);if(race<races.size())races[race]=raceDbc.getUInt32(row,2);}
                    assert(bay.setFactionTemplates(templates,races,error));
                    LocalRealmPlayer pirate;pirate.guid=41;pirate.name="Pirate";pirate.race=1;pirate.classId=1;bay.initializePlayer(pirate,true);
                    pirate.mapId=0;pirate.instanceId=0;pirate.x=-14441.f;pirate.y=485.f;pirate.z=28.9f;pirate.level=60;
                    const auto peaceful=pirate;
                    const LocalRealmCommand war{LocalAction::SetFactionFlag,0,21,kLocalFactionFlagAtWar,1};
                    if(!bay.execute(pirate,war,{&pirate},error)){std::cerr<<"war refused: "<<error<<"\n";assert(false);}
                    for(unsigned t=0;t<8;++t)bay.tick(.25f,{&pirate}); // the creatures around stream in
                    const auto* baron=[&]()->const LocalRealmNpc*{for(const auto& m:bay.npcs())if(m.entry==2496&&!m.dead)return &m;return nullptr;}();
                    assert(baron&&!bay.canAttack(peaceful,*baron)); // Booty Bay neutral, not at war
                    assert(bay.canAttack(pirate,*baron));
                    std::cout<<"PASS P15 4621: Baron Revilgaz attackable once the character is at war with Booty Bay\n";
                }
            }
            static wowee::pipeline::DBCFile spellDbc,rangeDbc,castDbc,durationDbc,radiusDbc,summonDbc;
            assert(spellDbc.load(bytes(dir/"Spell.dbc"))&&rangeDbc.load(bytes(dir/"SpellRange.dbc"))&&castDbc.load(bytes(dir/"SpellCastTimes.dbc"))&&
                   durationDbc.load(bytes(dir/"SpellDuration.dbc"))&&radiusDbc.load(bytes(dir/"SpellRadius.dbc"))&&summonDbc.load(bytes(dir/"SummonProperties.dbc")));
            detail::ClientSpellTables t;t.spells=&spellDbc;t.ranges=&rangeDbc;t.casts=&castDbc;t.durations=&durationDbc;t.radii=&radiusDbc;t.summons=&summonDbc;t.ready=true;
            t.buildIndex(&spellDbc,t.spellIndex);t.buildIndex(&rangeDbc,t.rangeIndex);t.buildIndex(&castDbc,t.castIndex);t.buildIndex(&durationDbc,t.durationIndex);
            t.buildIndex(&radiusDbc,t.radiusIndex);t.buildIndex(&summonDbc,t.summonIndex);
            std::vector<LocalSpellDefinition> spells;importLocalNpcSpells(t,spells);
            assert(production.setStarterSpells(spells,"quest chain test",error));
            const auto* boulder=content.item(24501);
            assert(boulder&&boulder->useTarget.spellId==32001&&boulder->useTarget.rules.size()==1&&boulder->useTarget.rules[0].entry==17157);
            LocalRealmPlayer shaman;shaman.guid=18;shaman.name="Shaman";shaman.race=11;shaman.classId=7;production.initializePlayer(shaman,true);
            shaman.mapId=530;shaman.instanceId=0;shaman.x=-3150.64f+20.f;shaman.y=7122.35f;shaman.z=-32.83f;shaman.level=66;
            shaman.quests={{9849,LocalQuestStatus::Active,{0,0}}};shaman.inventory={{24501,1}};
            for(unsigned t=0;t<4;++t)production.tick(.25f,{&shaman});
            const auto rumbler=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.spawnId==60525;});
            assert(rumbler!=production.npcs().end()&&!rumbler->dead);
            const uint64_t rumblerGuid=rumbler->guid;std::string why;
            assert(!production.execute(shaman,{LocalAction::UseItem,0,24501},{&shaman},why)&&why=="Invalid target");
            const auto other=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.entry!=17157&&!n.dead&&n.mapId==530;});
            if(other!=production.npcs().end())assert(!production.execute(shaman,{LocalAction::UseItem,other->guid,24501},{&shaman},why));
            // Gordawg's Boulder 32001 has a 2 s cast (SpellCastTimes 5): the use starts the cast, the hit lands when it finishes
            assert(production.execute(shaman,{LocalAction::UseItem,rumblerGuid,24501},{&shaman},why)&&why=="Casting");
            for(unsigned t=0;t<9;++t)production.tick(.25f,{&shaman});
            assert(!production.execute(shaman,{LocalAction::UseItem,rumblerGuid,24501},{&shaman},why)&&why=="Item is not ready yet");
            for(unsigned t=0;t<8;++t)production.tick(.25f,{&shaman});
            const auto crushers=std::count_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.entry==18181&&!n.dead;});
            const auto ended=std::find_if(production.npcs().begin(),production.npcs().end(),[&](const auto& n){return n.guid==rumblerGuid;});
            assert(crushers>=3&&(ended==production.npcs().end()||ended->dead));
            std::cout<<"PASS item used on a creature: Gordawg's Boulder breaks a Shattered Rumbler into three Crushers through its SPELLHIT script\n";
            {
                // P15 the hidden instance quest givers a script respawns, and the Shattered Halls' Horde swaps. The client's
                // area trigger volumes, as the application installs them.
                static wowee::pipeline::DBCFile triggerDbc;assert(triggerDbc.load(bytes(dir/"AreaTrigger.dbc")));
                std::vector<LocalAreaTriggerVolume> volumes;
                for(uint32_t row=0;row<triggerDbc.getRecordCount();++row) {
                    LocalAreaTriggerVolume v;v.id=triggerDbc.getUInt32(row,0);v.mapId=triggerDbc.getUInt32(row,1);
                    v.x=triggerDbc.getFloat(row,2);v.y=triggerDbc.getFloat(row,3);v.z=triggerDbc.getFloat(row,4);v.radius=triggerDbc.getFloat(row,5);
                    v.boxLength=triggerDbc.getFloat(row,6);v.boxWidth=triggerDbc.getFloat(row,7);v.boxHeight=triggerDbc.getFloat(row,8);v.boxYaw=triggerDbc.getFloat(row,9);
                    volumes.push_back(v);
                }
                volumes=importClientAreaTriggers(volumes,[](const auto&,const std::string&){});
                assert(production.setAreaTriggers(volumes,error));
                const auto volume=[&](uint32_t id){const auto v=std::find_if(volumes.begin(),volumes.end(),[&](const auto& x){return x.id==id;});assert(v!=volumes.end());return *v;};
                const auto placed=[&](uint32_t entry,uint32_t instanceId){
                    const auto objects=production.transientObjects();
                    const auto o=std::find_if(objects.begin(),objects.end(),[&](const auto& x){return x.entry==entry&&x.instanceId==instanceId;});
                    return o==objects.end()?std::optional<LocalTransientObjectView>{}:std::optional<LocalTransientObjectView>{*o};};
                std::vector<LocalInstanceState> instances;
                {LocalInstanceState s;s.id=9101;s.mapId=36;s.groupId=31;instances.push_back(s);}
                {LocalInstanceState s;s.id=9102;s.mapId=230;s.groupId=32;instances.push_back(s);}
                {LocalInstanceState s;s.id=9103;s.mapId=540;s.groupId=33;s.difficulty=1;instances.push_back(s);}
                {LocalInstanceState s;s.id=9104;s.mapId=540;s.groupId=34;s.difficulty=1;instances.push_back(s);}
                assert(production.restoreInstances(instances,error));
                // Area Trigger 3746's SmartTrigger (smart_scripts source_type 2): RESPAWN_TARGET of the hidden Mysterious Deadmines
                // Chest (spawn 5639, 180024) for 7200 s - the ender of Your Fortune Awaits You... (7938, Sayge's Fortune #24 19424).
                const auto* fortune=content.quest(7938);
                assert(fortune&&fortune->turnInObject==180024&&fortune->starterItemId==19424);
                LocalRealmPlayer seeker;seeker.guid=31;seeker.name="Seeker";seeker.race=1;seeker.classId=1;production.initializePlayer(seeker,true);
                const auto trigger=volume(3746);
                assert(trigger.mapId==36);
                seeker.level=20;seeker.mapId=36;seeker.instanceId=9101;seeker.x=trigger.x+60.f;seeker.y=trigger.y;seeker.z=trigger.z;
                for(unsigned t=0;t<4;++t)production.tick(.25f,{&seeker});
                // the row's condition (CONDITION_QUEST_COMPLETE 7938): entering without the quest complete shows nothing
                seeker.x=trigger.x;seeker.y=trigger.y;seeker.z=trigger.z;
                for(unsigned t=0;t<4;++t)production.tick(.25f,{&seeker});
                assert(!placed(180024,9101));
                seeker.x=trigger.x+60.f;
                for(unsigned t=0;t<4;++t)production.tick(.25f,{&seeker});
                seeker.inventory={{19424,1}};seeker.quests={{7938,LocalQuestStatus::Complete,{1}}};
                seeker.x=trigger.x;
                for(unsigned t=0;t<4;++t)production.tick(.25f,{&seeker});
                const auto chest=placed(180024,9101);
                assert(chest&&std::abs(chest->x+32.1232f)<0.01f&&std::abs(chest->y+374.64f)<0.01f);
                seeker.x=chest->x+1.f;seeker.y=chest->y;seeker.z=chest->z;
                std::string why;
                if(!production.execute(seeker,{LocalAction::TurnInQuest,chest->guid,7938},{&seeker},why)){std::cerr<<"FAIL chest turn-in: "<<why<<"\n";assert(false);}
                assert(seeker.quests[0].status==LocalQuestStatus::Rewarded||localQuestChainStatus(seeker,7938)==LocalQuestChainRewarded);
                std::cout<<"PASS Area Trigger 3746 shows the hidden Mysterious Deadmines Chest, which takes Your Fortune Awaits You...\n";
                // boss_gloomrel's chalice menu (1945 option 1 -> 1953 option 0, a miner of 230 without The Spectral Chalice 4083):
                // DoRespawnGameObject(DATA_GO_CHALICE, 5 min) shows the Spectral Chalice (spawn 67871, 164869) - 4083's giver.
                const auto* chalice=content.quest(4083);assert(chalice&&chalice->giverObject==164869&&chalice->turnInObject==164869);
                LocalRealmPlayer miner;miner.guid=32;miner.name="Miner";miner.race=3;miner.classId=1;production.initializePlayer(miner,true);
                miner.level=55;miner.professions={{186,230,300,0}};miner.mapId=230;miner.instanceId=9102;miner.x=1226.69f+2.f;miner.y=-246.124f;miner.z=-85.59f;
                for(unsigned t=0;t<4;++t)production.tick(.25f,{&miner});
                const auto gloomrel=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.entry==9037&&n.instanceId==9102;});
                assert(gloomrel!=production.npcs().end());const uint64_t gloomrelGuid=gloomrel->guid;
                assert(!placed(164869,9102));
                assert(production.execute(miner,{LocalAction::Interact,gloomrelGuid,0},{&miner},why)&&miner.gossip.menuId==1945);
                {LocalRealmCommand pick{LocalAction::GossipSelect,gloomrelGuid,1};pick.bid=1945;assert(production.execute(miner,pick,{&miner},why)&&miner.gossip.menuId==1953);}
                {LocalRealmCommand pick{LocalAction::GossipSelect,gloomrelGuid,0};pick.bid=1953;assert(production.execute(miner,pick,{&miner},why));}
                const auto cup=placed(164869,9102);
                assert(cup&&std::abs(cup->x-1225.07f)<0.01f&&std::abs(cup->y+244.98f)<0.01f);
                assert(production.execute(miner,{LocalAction::AcceptQuest,cup->guid,4083},{&miner},why));
                assert(std::any_of(miner.quests.begin(),miner.quests.end(),[](const auto& q){return q.id==4083;}));
                std::cout<<"PASS Gloom'rel's chalice menu shows the Spectral Chalice for 300 s, which offers The Spectral Chalice\n";
                // instance_shattered_halls OnCreatureCreate: a Horde instance's Randy Whizzlesprocket / Captain Alina are Drisella /
                // Captain Boneshatter (Imprisoned in the Citadel, Horde 9525); an Alliance instance keeps them (9524).
                const auto* horde=content.quest(9525);assert(horde&&horde->giverEntry==17294&&horde->turnInEntry==17296);
                const auto count=[&](uint32_t entry,uint32_t instanceId){return std::count_if(production.npcs().begin(),production.npcs().end(),
                    [&](const auto& n){return n.entry==entry&&n.instanceId==instanceId&&!n.npcUnsummoned;});};
                LocalRealmPlayer orc;orc.guid=33;orc.name="Orc";orc.race=2;orc.classId=1;production.initializePlayer(orc,true);
                orc.level=70;orc.mapId=540;orc.instanceId=9103;orc.x=120.88f+3.f;orc.y=252.78f;orc.z=-14.57f;
                for(unsigned t=0;t<8;++t)production.tick(.25f,{&orc});
                if(!(count(17294,9103)==1&&count(17288,9103)==0))std::cerr<<"FAIL Drisella "<<count(17294,9103)<<" Randy "<<count(17288,9103)<<"\n";
                assert(count(17294,9103)==1&&count(17288,9103)==0);
                const auto drisella=std::find_if(production.npcs().begin(),production.npcs().end(),[](const auto& n){return n.entry==17294&&n.instanceId==9103;});
                if(!production.execute(orc,{LocalAction::AcceptQuest,drisella->guid,9525},{&orc},why)){std::cerr<<"FAIL Drisella accept: "<<why<<"\n";assert(false);}
                orc.x=141.558f+3.f;orc.y=-82.6996f;orc.z=1.9076f; // Captain Alina's spawn, loaded later: swapped as it is created
                for(unsigned t=0;t<8;++t)production.tick(.25f,{&orc});
                if(!(count(17296,9103)==1&&count(17290,9103)==0))std::cerr<<"FAIL Boneshatter "<<count(17296,9103)<<" Alina "<<count(17290,9103)<<"\n";
                assert(count(17296,9103)==1&&count(17290,9103)==0);
                LocalRealmPlayer human;human.guid=34;human.name="Human";human.race=1;human.classId=1;production.initializePlayer(human,true);
                human.level=70;human.mapId=540;human.instanceId=9104;human.x=120.88f+3.f;human.y=252.78f;human.z=-14.57f;
                for(unsigned t=0;t<8;++t)production.tick(.25f,{&human});
                assert(count(17288,9104)==1&&count(17294,9104)==0);
                std::cout<<"PASS Shattered Halls: a Horde instance's prisoners are Drisella and Captain Boneshatter, who offer and take Imprisoned in the Citadel\n";
            }
        }
    }
}
