// 4.963 merchants with ItemExtendedCost (Player::BuyItemFromVendorSlot,
// WorldSession::SendListInventory): the production stock table and purchase
// authority with the client's own ItemExtendedCost.dbc rows (build 12340).
#include "game/local_gameplay.hpp"
#include "game/local_services.hpp"
#include "game/local_client_table_import.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>

using namespace wowee::game;
namespace {
LocalItemExtendedCost cost(uint32_t id, uint32_t honor, uint32_t arena, uint32_t slot, uint32_t item, uint32_t count, uint32_t rating) {
    LocalItemExtendedCost row; row.id = id; row.honorPoints = honor; row.arenaPoints = arena; row.arenaSlot = slot;
    row.items[0] = item; row.counts[0] = count; row.personalRating = rating; return row;
}
using Record=std::array<uint32_t,16>;
std::vector<uint8_t> table(const std::vector<Record>& rows,uint32_t fields=16) {
    std::vector<uint8_t> bytes={'W','D','B','C'};
    auto word=[&](uint32_t n){for(unsigned i=0;i<4;++i)bytes.push_back(uint8_t(n>>(8*i)));};
    word(uint32_t(rows.size()));word(fields);word(4*fields);word(1);
    for(const auto& row:rows)for(uint32_t i=0;i<fields;++i)word(row[i]);
    bytes.push_back(0);
    return bytes;
}
void checkImport(LocalGameplay& game) {
    std::vector<Record> rows(972);
    for(uint32_t i=0;i<rows.size();++i)rows[i]={10000+i,500};
    rows[0]={1,13,9,0,117,118,0,0,0,1,2,1,1,1};
    rows[1]={465,9000};
    rows[1][13]=1;
    rows[2]={55,0,0,0,0,0,0,0,101,0,0,0,0,25};
    rows[3]={56,0,1000,2};rows[3][14]=1850;
    wowee::pipeline::DBCFile dbc;
    assert(dbc.load(table(rows)));
    std::vector<uint32_t> bad;
    auto reject=[&](uint32_t id,const char*){bad.push_back(id);};
    assert(dbc.findRecordById(465)==1);
    auto saved=dbc;
    auto partial=table(rows);
    partial.resize(32);
    assert(!dbc.load(partial) && !dbc.isLoaded() && !dbc.getRecordCount());
    assert(dbc.findRecordById(465)==-1 && !dbc.getRecord(0));
    assert(saved.isLoaded() && saved.findRecordById(465)==1);
    assert(dbc.load(table(rows)));
    auto decoded=importClientVendorCosts(dbc,reject);
    std::string error;
    assert(bad.empty() && decoded.rows.size()==972 && decoded.ignoredCounts==4);
    assert(!game.setItemExtendedCosts({cost(1,13,9,0,0,1,0)},error));
    assert(game.setItemExtendedCosts(decoded.rows,error));
    const auto* first=game.content().itemExtendedCost(1);
    assert(first && first->counts[0]==1 && first->counts[1]==2 && !first->counts[2] && !first->counts[3] && !first->counts[4]);
    assert(game.content().itemExtendedCost(55)->counts[4]==25);
    assert(game.content().itemExtendedCost(56)->personalRating==1850);
    assert(game.content().itemExtendedCost(465)->honorPoints==9000);
    rows[4]={465,1};
    rows[5]={4,75001};
    rows[6]={5,0,0,0,123};
    rows[7]={6,0,0,0,11,11,0,0,0,4,1};
    rows[8]={0,1};rows[9]={10,0,0,0,0,0,0,0,0,1};
    rows[10]={11,0,1,7};
    rows[11]={12,0,0,0,22,0,0,0,0,10001};
    rows[12]={13,0,10001}; rows[13]={14,20};rows[13][14]=5001;
    for(auto fields:{16u,15u}) {
        bad.clear();
        assert(dbc.load(table(rows,fields)));
        auto mixed=importClientVendorCosts(dbc,reject);
        assert(bad.size()==10 && mixed.rows.size()==961);
        assert(game.setItemExtendedCosts(mixed.rows,error));
        assert(!game.content().itemExtendedCost(465) && game.content().itemExtendedCost(55));
        std::reverse(rows.begin(),rows.end());
    }
    assert(dbc.load(table(rows,14)));
    assert(importClientVendorCosts(dbc,reject).rows.empty());
    rows.resize(8193);assert(dbc.load(table(rows)));
    assert(importClientVendorCosts(dbc,reject).rows.empty());
    std::cout<<"PASS 972 vendor records, inactive slots, ambiguous IDs, token integrity and table limits\n";
}
bool listed(const std::vector<uint32_t>& stock, uint32_t item) { return std::find(stock.begin(), stock.end(), item) != stock.end(); }
}

int main() {
    // npc_vendor rows as the importer keeps them.
    const auto* marshal = localVendorOffer(12785, 16437);   // Marshal's Silk Footwraps: mage-only, Alliance.
    assert(marshal && marshal->extendedCost == 465 && marshal->classMask == 128 && marshal->flags == kLocalVendorOfferAlliance);
    const auto* coin = localVendorOffer(15864, 21537);      // Festival Dumplings for a Coin of Ancestry.
    assert(coin && coin->extendedCost == 2580 && !coin->classMask && !coin->flags);
    const auto* rated = localVendorOffer(18898, 33006);     // Arena points and 1800 personal rating.
    assert(rated && rated->extendedCost == 2377);
    const auto* potion = localVendorOffer(12781, 18839);    // DONT_IGNORE_BUY_PRICE: honor and coin.
    assert(potion && potion->extendedCost == 2354 && (potion->flags & kLocalVendorOfferGoldToo));

    auto content = std::make_shared<LocalWorldContent>();
    for (uint32_t id : {16437u, 21537u, 21100u, 33006u, 18839u, 46725u, 46057u}) {
        LocalItemDefinition item; item.id = id; item.name = "Fixture item"; item.stack = 20;
        // item_template Flags: ITEM_FLAG_ITEM_PURCHASE_RECORD on the honor cloth and the arena gear.
        if (id == 16437 || id == 33006) { item.stack = 1; item.sourceItemFlags = 0x9000; }
        if (const auto* price = localVendorPrice(id)) item.value = price->sellPrice;
        content->items.push_back(item);
    }
    for (uint32_t id : {12785u, 15864u, 18898u, 12781u, 29478u, 32294u}) {
        LocalNpcDefinition npc; npc.id = id; npc.name = "Fixture merchant"; npc.npcFlags = kLocalNpcFlagVendor;
        content->npcs.push_back(npc);
    }
    std::sort(content->items.begin(), content->items.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    std::sort(content->npcs.begin(), content->npcs.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    LocalGameplay game; game.useContent(content);
    checkImport(game);
    LocalRealmNpc npc; npc.guid = 10; npc.entry = 12785; npc.x = 1; npc.vendor = true; npc.vendorCategories = 1;
    game.setRemoteNpcs({npc});
    LocalRealmPlayer mage; mage.guid = 1; mage.name = "Mage"; mage.race = 1; mage.classId = 8; mage.money = 100000; mage.x = mage.y = mage.z = 0;
    std::vector<LocalRealmPlayer*> players{&mage}; std::string result;

    // Without the client's ItemExtendedCost.dbc the honor offer stays off the list (IsVendorItemValid).
    assert(!listed(game.vendorStock(mage, 10), 16437));
    std::string error;
    assert(game.setItemExtendedCosts({cost(465, 9000, 0, 0, 0, 0, 0), cost(2580, 0, 0, 0, 21100, 1, 0),
                                      cost(2377, 0, 3000, 0, 0, 0, 1800), cost(2354, 1, 0, 0, 0, 0, 0),
                                      cost(2579, 0, 0, 0, 43589, 40, 0)}, error));
    assert(!game.setItemExtendedCosts({cost(1, 0, 0, 7, 0, 0, 0)}, error)); // Arena slot past 5v5.
    assert(listed(game.vendorStock(mage, 10), 16437) && game.vendorRemaining(mage, 16437, 10) == -1);
    auto warrior = mage; warrior.classId = 1;                  // Bind-on-pickup cloth for mages only.
    assert(!listed(game.vendorStock(warrior, 10), 16437) && game.vendorRemaining(warrior, 16437, 10) == 0);
    auto orc = mage; orc.race = 2;                              // ITEM_FLAG2_FACTION_ALLIANCE.
    assert(!listed(game.vendorStock(orc, 10), 16437));
    assert(game.vendorExtendedCost(mage, 16437, 10) && game.vendorExtendedCost(mage, 16437, 10)->honorPoints == 9000);

    auto reject = [&](LocalRealmPlayer& p, LocalRealmCommand cmd, const char* why) {
        const auto before = p;
        assert(!game.execute(p, cmd, players, result));
        assert(result.find(why) != std::string::npos);
        assert(p.money == before.money && p.honorPoints == before.honorPoints && p.arenaPoints == before.arenaPoints &&
               p.inventory.size() == before.inventory.size());
    };
    LocalRealmCommand buy{LocalAction::BuyFromVendor, 1, 16437}; buy.serviceNpcGuid = 10;
    mage.honorPoints = 8999; reject(mage, buy, "honor");
    mage.honorPoints = 9000;
    assert(game.execute(mage, buy, players, result));
    assert(mage.honorPoints == 0 && mage.money == 100000 && mage.inventory.size() == 1 && mage.inventory[0].itemId == 16437);
    warrior.honorPoints = 9000; reject(warrior, buy, "carry");

    // 4.965 Player::RefundItem: the purchase record returns the honor within two hours of
    // the buyer's played time; afterwards (or traded) the item sells for its value.
    const auto& bought = mage.inventory[0].instance;
    assert(bought.refundRecipient == 1 && bought.refundExtendedCost == 465 && bought.refundMoney == 0);
    LocalRealmCommand sell{LocalAction::SellToVendor, 1, 16437}; sell.serviceNpcGuid = 10;
    mage.playedTotal = 7200;
    assert(game.execute(mage, sell, players, result) && result.find("Refunded") == 0);
    assert(mage.honorPoints == 9000 && mage.inventory.empty() && mage.buyback.empty());
    assert(game.execute(mage, buy, players, result) && mage.inventory[0].instance.refundPlayedAt == 7200);
    mage.playedTotal = 7200 + 7201;
    assert(game.execute(mage, sell, players, result) && result.find("Refunded") == std::string::npos);
    assert(mage.honorPoints == 0 && mage.inventory.empty() && mage.buyback.size() == 1);
    mage.honorPoints = 9000; assert(game.execute(mage, buy, players, result));
    mage.inventory[0].instance.refundRecipient = 2;          // traded away and back
    assert(game.execute(mage, sell, players, result) && result.find("Refunded") == std::string::npos && mage.honorPoints == 0);

    // Turn-in items: a Coin of Ancestry per dumpling, destroyed with the purchase.
    npc.entry = 15864; game.setRemoteNpcs({npc});
    LocalRealmCommand dumpling{LocalAction::BuyFromVendor, 1, 21537}; dumpling.serviceNpcGuid = 10;
    mage.inventory.clear(); reject(mage, dumpling, "required items");
    mage.inventory = {{21100, 1}};
    assert(game.execute(mage, dumpling, players, result));
    assert(mage.inventory.size() == 1 && mage.inventory[0].itemId == 21537 && mage.money == 100000);

    // Personal arena rating: max(min(personal, team)) from the requested slot up.
    npc.entry = 18898; game.setRemoteNpcs({npc});
    LocalRealmCommand gear{LocalAction::BuyFromVendor, 1, 33006}; gear.serviceNpcGuid = 10;
    uint32_t rating = 1799; uint32_t askedSlot = 99;
    game.setPersonalArenaRatingProvider([&](uint64_t guid, uint32_t slot) { assert(guid == 1); askedSlot = slot; return rating; });
    mage.inventory.clear(); mage.arenaPoints = 3000; reject(mage, gear, "rating");
    assert(askedSlot == 0);
    rating = 1800; mage.arenaPoints = 2999; reject(mage, gear, "arena points");
    mage.arenaPoints = 3000;
    assert(game.execute(mage, gear, players, result) && mage.arenaPoints == 0 && mage.inventory[0].itemId == 33006);
    LocalRealmCommand returnGear{LocalAction::SellToVendor, 1, 33006}; returnGear.serviceNpcGuid = 10;
    assert(game.execute(mage, returnGear, players, result) && mage.arenaPoints == 3000 && mage.inventory.empty());

    // ITEM_FLAG2_DONT_IGNORE_BUY_PRICE: the honor and the coin.
    npc.entry = 12781; game.setRemoteNpcs({npc});
    LocalRealmCommand heal{LocalAction::BuyFromVendor, 1, 18839}; heal.serviceNpcGuid = 10;
    mage.inventory.clear(); mage.honorPoints = 1;
    const auto price = localVendorBuyPrice(*content->item(18839), 1);
    assert(price > 0);
    assert(game.execute(mage, heal, players, result) && mage.honorPoints == 0 && mage.money == 100000 - price);
    reject(mage, heal, "honor");
    // 4.964 npc_vendor conditions (CONDITION_SOURCE_TYPE_NPC_VENDOR): an offer of a
    // holiday only while its game event runs; else groups OR, rows within a group AND.
    npc.entry = 29478; game.setRemoteNpcs({npc});
    assert(localVendorConditions(29478, 46725).size() == 1 && localVendorConditions(29478, 46725)[0].type == 12);
    assert(!listed(game.vendorStock(mage, 10), 46725) && game.vendorRemaining(mage, 46725, 10) == 0);
    LocalRealmCommand gift{LocalAction::BuyFromVendor, 1, 46725}; gift.serviceNpcGuid = 10;
    reject(mage, gift, "carry");
    game.setActiveWorldEvents({2});
    assert(listed(game.vendorStock(mage, 10), 46725));
    mage.inventory.clear(); assert(game.execute(mage, gift, players, result) && mage.inventory[0].itemId == 46725);
    npc.entry = 32294; game.setRemoteNpcs({npc});
    auto paladin = mage; paladin.classId = 2; paladin.inventory.clear();
    assert(localVendorConditions(32294, 46057).size() == 3);
    assert(!listed(game.vendorStock(paladin, 10), 46057));    // events 58/59/60 inactive
    game.setActiveWorldEvents({59});
    assert(listed(game.vendorStock(paladin, 10), 46057));     // any one else group suffices
    assert(!listed(game.vendorStock(mage, 10), 46057));       // bind-on-pickup paladin item
    std::cout << "PASS vendor extended cost: DBC-gated listing, class/team filters, honor, arena points, turn-in items, personal rating slot, coin only with DONT_IGNORE_BUY_PRICE, npc_vendor conditions (game events, else groups), two-hour purchase refunds\n";
}
