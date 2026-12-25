#pragma once
#include "game/local_gameplay.hpp"
namespace wowee::game {
// Input to the local FrameXML bridge. Avoid synthetic BAG/QUEST notifications
// on every polling tick: those handlers rebuild entire retail panels.
struct LocalUiChanges {
    enum : unsigned { Life=1, Power=2, Experience=4, Money=8, Bags=16, Quests=32, Spells=64, Cooldowns=128, Target=256, Mounts=512, Bank=1024, Professions=2048, Travel=4096, Combo=8192 };
    bool initialized=false;
    uint32_t health=0,maxHealth=0,power=0,maxPower=0,xp=0,xpMax=0,money=0;
    uint8_t level=0,resource=0;
    bool dead=false,ghost=false,corpseValid=false,reclaimable=false;
    uint64_t target=0;
    uint64_t comboTarget=0;uint8_t comboPoints=0;
    uint32_t targetHealth=0,targetMaxHealth=0,gcd=0,mountSpell=0;
    size_t rewarded=0;
    std::vector<LocalItemStack> bags;
    std::array<LocalItemStack,kLocalBankSlots> bank{};
    std::array<LocalItemStack,4> containers{}; // 4.1004
    std::array<LocalItemStack,7> bankBags{};std::array<LocalItemStack,7*36> bankBagItems{};uint8_t bankBagSlots=0; // 4.1006
    std::vector<LocalProfessionSkill> professions;
    std::vector<uint32_t> recipes;
    uint16_t ridingSkill=0;
    bool onTaxi=false;
    std::vector<uint32_t> taxiNodes;
    std::array<uint32_t,kLocalEquipmentSlotCount> equipment{};
    std::vector<LocalQuestProgress> quests;
    std::vector<uint32_t> spells;
    std::vector<LocalCooldown> cooldowns;
    std::vector<LocalCategoryCooldown> categoryCooldowns;
    unsigned observe(const LocalRealmPlayer& p,uint64_t t,uint32_t hp,uint32_t maxHp) {
        unsigned out=initialized?0u:16383u;
        if(comboTarget!=p.comboTarget||comboPoints!=p.comboPoints)out|=Combo;
        const bool canReclaim=localCanReclaimCorpse(p);
        if(health!=p.health || maxHealth!=p.maxHealth || dead!=p.dead || ghost!=p.ghost ||
           corpseValid!=p.corpseValid || reclaimable!=canReclaim) out|=Life;
        if(power!=p.mana || maxPower!=p.maxMana || resource!=uint8_t(p.resourceType)) out|=Power;
        if(xp!=p.xp || xpMax!=p.xpToLevel || level!=p.level) out|=Experience;
        if(money!=p.money) out|=Money;
        bool same=bags.size()==p.inventory.size() && equipment==p.equipment && containers==p.bags; // 4.1004 the bag slots
        for(size_t i=0;same && i<bags.size();++i) same=bags[i].itemId==p.inventory[i].itemId && bags[i].count==p.inventory[i].count && bags[i].bagSlot==p.inventory[i].bagSlot;
        if(!same) out|=Bags;
        if(bank!=p.bank || bankBags!=p.bankBags || bankBagItems!=p.bankBagItems || bankBagSlots!=p.bankBagSlots) out|=Bank; // 4.1006
        same=professions.size()==p.professions.size() && recipes==p.knownRecipes && ridingSkill==p.ridingSkill;
        for(size_t i=0;same && i<professions.size();++i) same=professions[i].skillId==p.professions[i].skillId && professions[i].current==p.professions[i].current && professions[i].max==p.professions[i].max && professions[i].progress==p.professions[i].progress;
        if(!same) out|=Professions;
        if(taxiNodes!=p.knownTaxiNodes || onTaxi!=p.flight.active)out|=Travel;
        same=quests.size()==p.quests.size() && rewarded==p.completedQuestIds.size();
        for(size_t i=0;same && i<quests.size();++i) same=quests[i].id==p.quests[i].id && quests[i].status==p.quests[i].status && quests[i].progress==p.quests[i].progress;
        if(!same) out|=Quests;
        if(spells!=p.knownSpells) out|=Spells;
        if(mountSpell!=p.mountSpellId)out|=Mounts;
        same=gcd==p.globalCooldownMs && cooldowns.size()==p.cooldowns.size();
        for(size_t i=0;same && i<cooldowns.size();++i) same=cooldowns[i].spellId==p.cooldowns[i].spellId && cooldowns[i].remainingMs==p.cooldowns[i].remainingMs;
        if(same)same=categoryCooldowns.size()==p.categoryCooldowns.size();
        for(size_t i=0;same&&i<categoryCooldowns.size();++i)same=categoryCooldowns[i].category==p.categoryCooldowns[i].category&&categoryCooldowns[i].family==p.categoryCooldowns[i].family&&categoryCooldowns[i].remainingMs==p.categoryCooldowns[i].remainingMs;
        if(!same) out|=Cooldowns;
        if(target!=t || targetHealth!=hp || targetMaxHealth!=maxHp) out|=Target;
        initialized=true;
        comboTarget=p.comboTarget;comboPoints=p.comboPoints;
        health=p.health;maxHealth=p.maxHealth;dead=p.dead;ghost=p.ghost;
        corpseValid=p.corpseValid;reclaimable=canReclaim;
        power=p.mana;maxPower=p.maxMana;resource=uint8_t(p.resourceType);
        xp=p.xp;xpMax=p.xpToLevel;level=p.level;money=p.money;
        if(out&Bags){bags=p.inventory;equipment=p.equipment;containers=p.bags;}
        if(out&Bank){bank=p.bank;bankBags=p.bankBags;bankBagItems=p.bankBagItems;bankBagSlots=p.bankBagSlots;}
        if(out&Professions){professions=p.professions;recipes=p.knownRecipes;ridingSkill=p.ridingSkill;}
        if(out&Travel){taxiNodes=p.knownTaxiNodes;onTaxi=p.flight.active;}
        if(out&Quests){quests=p.quests;rewarded=p.completedQuestIds.size();}
        if(out&Spells)spells=p.knownSpells;
        if(out&Cooldowns){cooldowns=p.cooldowns;categoryCooldowns=p.categoryCooldowns;gcd=p.globalCooldownMs;}
        mountSpell=p.mountSpellId;
        target=t;targetHealth=hp;targetMaxHealth=maxHp;
        return out;
    }
};
}
