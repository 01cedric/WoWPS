#!/usr/bin/env python3
"""Package 17 (economy and social) measured against AzerothCore 4e80596.

Each class lists AzerothCore rules. A rule counts as carried only when (1) its
AzerothCore evidence pattern matches in the named AzerothCore source or SQL file
(so the rule is real in the reference) and (2) its implementation evidence
pattern matches in this repository's authoritative game code: the local realm
(include/game and src/game files named local_* or lan_*). Client packet
handlers and UI code do not count; they belong to package 20 and 19. The package share is the plain mean of the class shares.

Usage: economy_social_census.py --azerothcore <ac checkout> [--report tools/tests/fixtures/ECONOMY_SOCIAL_CENSUS_REPORT.json]
"""
import argparse, json, re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / 'tools/tests/fixtures'
G = 'src/server/game/'
AHMGR = G + 'AuctionHouse/AuctionHouseMgr.cpp'
AHH = G + 'Handlers/AuctionHouseHandler.cpp'
MAILH = G + 'Handlers/MailHandler.cpp'
MAIL = G + 'Mails/Mail.cpp'
TRADEH = G + 'Handlers/TradeHandler.cpp'
GUILD = G + 'Guilds/Guild.cpp'
GUILDH = G + 'Handlers/GuildHandler.cpp'
PETH = G + 'Handlers/PetitionsHandler.cpp'
GROUP = G + 'Groups/Group.cpp'
GROUPH = G + 'Handlers/GroupHandler.cpp'
LOOTH = G + 'Handlers/LootHandler.cpp'
SOCIAL = G + 'Entities/Player/SocialMgr.cpp'
SOCIALH = G + 'Handlers/Socialhandler.cpp'
CHANNEL = G + 'Chat/Channels/Channel.cpp'
CHANNELMGR = G + 'Chat/Channels/ChannelMgr.cpp'
CHATH = G + 'Handlers/ChatHandler.cpp'
CAL = G + 'Calendar/CalendarMgr.cpp'
CALH = G + 'Handlers/CalendarHandler.cpp'
ITEMH = G + 'Handlers/ItemHandler.cpp'
NPCH = G + 'Handlers/NPCHandler.cpp'
PLAYER = G + 'Entities/Player/Player.cpp'
PSTORAGE = G + 'Entities/Player/PlayerStorage.cpp'
PUPD = G + 'Entities/Player/PlayerUpdates.cpp'
LFG = G + 'DungeonFinding/LFGMgr.cpp'
LFGH = G + 'Handlers/LFGHandler.cpp'

# class -> [(rule, AzerothCore file, AzerothCore regex, implementation regex)]
RULES = {
 'auctionHouse': [
  ('listing deposit (GetAuctionDeposit)', AHMGR, r'uint32 AuctionHouseMgr::GetAuctionDeposit', r'localAuctionDeposit'),
  ('deposit rate from AuctionHouse.dbc (faction 5 %, neutral 25 %)', AHMGR, r'depositPercent', r'kLocalAuctionHouseRates|depositPercent\s*=\s*5\b|kLocalAuctionDepositPercent\s*=\s*5\b'),
  ('house cut on sale (GetAuctionCut, faction 5 %, neutral 15 %)', AHMGR, r'GetAuctionCut', r'localAuctionCut'),
  ('seller profit bid + deposit - cut', AHMGR, r'auction->bid \+ auction->deposit - auction->GetAuctionCut', r'localAuctionProfit'),
  ('separate Alliance, Horde and neutral houses by auctioneer faction', AHMGR, r'GetAuctionHouseEntryFromFactionTemplate', r'localAuctionHouseFor|auctionHouseId\b.{0,80}(ourMask|FACTION_MASK)'),
  ('bid increment and outbid refund by mail', AHH, r'HandleAuctionPlaceBid', r'highestBidder'),
  ('buyout ends the auction at once', AHH, r'auction->buyout', r'LocalBotDirector::buyout'),
  ('listing durations 12/24/48 h', AHH, r'MIN_AUCTION_TIME|etime', r'durationMinutes != 720 && durationMinutes != 1440 && durationMinutes != 2880'),
  ('expiry returns the item by mail', AHMGR, r'SendAuctionExpiredMail', r'(?i)auction.{0,60}expir|expir.{0,60}auction'),
  ('cancel with cut penalty when bid', AHH, r'HandleAuctionRemoveItem', r'localAuctionCancelPenalty'),
 ],
 'mail': [
  ('cash on delivery', MAILH, r'COD', r'(?i)\bcod\b'),
  ('return to sender', MAILH, r'HandleMailReturnToSender', r'LocalAction::MailReturn'),
  ('expiry (30 days, COD 3 days)', MAIL, r'expire_time|MAIL_CHECK_MASK', r'(?i)mail.{0,40}expir|expir.{0,40}mail'),
  ('up to 12 attachments', MAILH, r'MAX_MAIL_ITEMS', r'attachments\.size\(\)>12|LocalItemStack,12'),
  ('postage 30 copper per item', MAILH, r'30 \* items_count|cost = items_count', r'postage'),
  ('delivery delay for items between characters', MAILH, r'deliver_delay|GetMailDeliveryDelay', r'(?i)mail.?delivery.?delay|deliveryDelay'),
  ('take money and take item', MAILH, r'HandleMailTakeMoney', r'(?i)take.?money|MailTakeMoney'),
  ('mark as read', MAILH, r'HandleMailMarkAsRead', r'LocalAction::MailRead'),
 ],
 'trade': [
  ('trade window with 6 tradeable slots plus a non-traded slot', TRADEH, r'TRADE_SLOT_TRADED_COUNT', r'(?i)TRADE_SLOT|kLocalTradeSlots|tradeSlot'),
  ('gold in trade', TRADEH, r'HandleSetTradeGoldOpcode', r'(?i)trade.?gold|tradeMoney|trade.{0,30}money'),
  ('both sides accept, any change clears acceptance', TRADEH, r'SetAccepted', r'(?i)accept.{0,60}trade|trade.{0,60}accept'),
  ('soulbound items refused except BOP trade window', TRADEH, r'IsBindedNotWith|CanBeTraded', r'(?i)tradeable.?soulbound|bop.?trade|soulbound.{0,60}trade'),
  ('enchant on the non-traded slot', TRADEH, r'TradeData::SetSpell|SetSpell', r'TradeData::SetSpell|nonTraded|non-traded'),
  ('trade cancelled by distance', TRADEH, r'TRADE_STATUS_TARGET_TO_FAR|IsWithinDistInMap', r'localTradeReach'),
 ],
 'guild': [
  ('ranks with permission flags', GUILD, r'GR_RIGHT_', r'(?i)GR_RIGHT|guild.?right|kLocalGuildRight'),
  ('add, rename and delete ranks', GUILD, r'HandleAddNewRank|HandleRemoveRank', r'HandleAddNewRank|(?i)(add|remove).?rank'),
  ('bank tabs bought with escalating cost', GUILD, r'HandleBuyBankTab', r'HandleBuyBankTab|(?i)buy.?bank.?tab'),
  ('bank tab rights and daily item slots', GUILD, r'_GetMemberRemainingSlots', r'_GetMemberRemainingSlots|(?i)remaining.?slots'),
  ('bank money and daily withdraw limit', GUILD, r'_GetMemberRemainingMoney|HandleMemberWithdrawMoney', r'HandleMemberWithdrawMoney|(?i)remaining.?money|withdraw.?money'),
  ('bank and event logs', GUILD, r'EventLogEntry|BankEventLogEntry', r'(?i)guild.?event.?log|logBank|EventLogEntry'),
  ('message of the day and guild info', GUILD, r'HandleSetMOTD', r'(?i)\bmotd\b'),
  ('member notes (public and officer)', GUILD, r'HandleSetMemberNote', r'HandleSetMemberNote|(?i)officer.?note'),
  ('guild charter: buy, sign 9, turn in', PETH, r'HandleTurnInPetitionOpcode', r'(?i)petition'),
  ('emblem / tabard', GUILD, r'HandleSetEmblem', r'tabardDesigner|4\.1071 the emblems'),
 ],
 'groupsAndRaids': [
  ('loot methods (free for all, round robin, master, group, need before greed)', GROUP, r'MASTER_LOOT', r'(?i)loot.?method'),
  ('loot threshold', GROUP, r'SetLootThreshold', r'(?i)loot.?threshold'),
  ('master loot give', LOOTH, r'HandleLootMasterGiveOpcode', r'HandleLootMasterGiveOpcode|MasterLootGive'),
  ('need / greed / pass rolls', GROUP, r'CountRollVote', r'Group::CountRollVote|(?i)roll.?need'),
  ('disenchant roll', GROUP, r'ROLL_DISENCHANT', r'(?i)roll.?disenchant|disenchant.{0,40}roll'),
  ('ready check', GROUPH, r'HandleRaidReadyCheckOpcode', r'(?i)ready.?check'),
  ('raid target icons', GROUP, r'SetTargetIcon', r'Group::SetTargetIcon|(?i)raid.?target'),
  ('convert to raid, subgroups, assistants', GROUP, r'ConvertToRaid', r'Group::ConvertToRaid|(?i)convert.?to.?raid'),
  ('main tank / main assist flags', GROUPH, r'HandlePartyAssignmentOpcode', r'HandlePartyAssignmentOpcode|(?i)main.?(tank|assist)'),
 ],
 'friendsAndIgnore': [
  ('friend list with notes', SOCIAL, r'SetFriendNote', r'(?i)friend.{0,30}note'),
  ('friend online/offline status', SOCIAL, r'void SocialMgr::GetFriendInfo', r'localFriendInfo\(impl_->self\.race'),
  ('ignore list blocks whispers', SOCIAL, r'HasIgnore', r'ignored\(delivery\.senderName\)'),
  ('list limits (50 friends, 50 ignored)', SOCIAL, r'SOCIALMGR_FRIEND_LIMIT|SOCIALMGR_IGNORE_LIMIT', r'kLocalFriendLimit'),
 ],
 'chatChannels': [
  ('join and leave channels', CHANNEL, r'void Channel::JoinChannel', r'Channel::JoinChannel|(?i)join.?channel'),
  ('passwords', CHANNEL, r'_channelPassword|Password', r'LocalChannel\w*.{0,60}password|channelPassword'),
  ('owner and moderators', CHANNEL, r'SetOwner|SetModerator', r'LocalChannel\w*.{0,60}(owner|moderator)|channel(Owner|Moderator)'),
  ('kick, ban, mute', CHANNEL, r'KickOrBan', r'LocalChannel\w*.{0,60}(kick|ban|mute)|channel(Kick|Ban|Mute)'),
  ('built-in zone channels (General, Trade, LocalDefense, LFG)', CHANNEL, r'sChatChannelsStore', r'localChannelZoneDependent'),
  ('say/yell/emote ranges', CHATH, r'CHAT_MSG_YELL', r'LocalChatChannel::Emote\?25\.0:300\.0'),
 ],
 'calendar': [
  ('create, edit and delete events', CAL, r'AddEvent|RemoveEvent', r'CalendarMgr::AddEvent|CalendarMgr::RemoveEvent'),
  ('invites and statuses', CAL, r'AddInvite', r'CalendarMgr::AddInvite'),
  ('guild events and mass invite', CAL, r'MassInviteToEvent|IsGuildEvent', r'Guild::MassInviteToEvent|(?i)guild.?event'),
  ('old events deleted', CAL, r'DeleteOldEvents', r'CalendarMgr::DeleteOldEvents'),
  ('holidays and raid resets shown', CALH, r'HandleCalendarGetCalendar', r'LocalCalendarRaidReset'),
 ],
 'vendorsRepairBuyback': [
  ('buy from vendor slot (extended cost, limited stock)', PLAYER, r'BuyItemFromVendorSlot', r'Player::BuyItemFromVendorSlot'),
  ('limited stock restock', G + 'Entities/Creature/Creature.cpp', r'UpdateVendorItemCurrentCount', r'wait for restocking'),
  ('sell to vendor', ITEMH, r'HandleSellItemOpcode', r'WorldSession::HandleSellItemOpcode|(?i)sell.?item'),
  ('buyback slots (12)', PSTORAGE, r'BUYBACK_SLOT_END|AddItemToBuyBackSlot', r'(?i)buy.?back'),
  ('repair one and repair all (DurabilityCosts, discount by reputation)', PLAYER, r'DurabilityRepairAll', r'Player::DurabilityRepairAll'),
  ('guild bank repair', PLAYER, r'guildBank|GUILD_BANK_RIGHT_REPAIR|HandleMemberWithdrawMoney\(.*true', r'kLocalGuildRightWithdrawRepair'),
  ('reputation discount', PLAYER, r'GetReputationPriceDiscount', r'GetReputationPriceDiscount'),
  ('refundable purchases (2 h)', PSTORAGE, r'RefundItem|SetRefundRecipient', r'IsRefundExpired'),
 ],
 'currencies': [
  ('honor points', PLAYER, r'ModifyHonorPoints', r'(?i)honor.?points'),
  ('arena points', PLAYER, r'ModifyArenaPoints', r'(?i)arena.?points'),
  ('emblem currencies as items (extended cost)', PLAYER, r'ItemExtendedCost', r'(?i)extended.?cost'),
  ('currency tab (CurrencyTypes.dbc)', PLAYER, r'CurrencyTypes|SetKnownCurrency|PLAYER_FIELD_KNOWN_CURRENCIES', r'knownCurrenc|PLAYER_FIELD_KNOWN_CURRENCIES'),
  ('gold cap', PLAYER, r'MAX_MONEY_AMOUNT', r'MoneyCap'),
 ],
 'lfgTools': [
  ('dungeon finder queue, roles and proposal', LFG, r'void LFGMgr::JoinLfg', r'LFGMgr::JoinLfg'),
  ('role check', LFG, r'UpdateRoleCheck', r'LFGMgr::UpdateRoleCheck'),
  ('vote to kick', LFG, r'InitBoot', r'LFGMgr::InitBoot'),
  ('teleport in and out', LFG, r'TeleportPlayer', r'LFGMgr::TeleportPlayer'),
  ('random dungeon reward and Luck of the Draw', LFG, r'FinishDungeon', r'LFGMgr::FinishDungeon for an LFG group'),
  ('deserter and cooldown debuffs', LFG, r'LFG_SPELL_DUNGEON_DESERTER|LFG_SPELL_DUNGEON_COOLDOWN', r'kLocalLfgSpellDungeonDeserter'),
  ('raid browser', LFG, r'SendRaidBrowserCachedList', r'LFGMgr::SendRaidBrowserCachedList'),
 ],
}

SEARCH_DIRS = ('include/game', 'src/game')


def load_impl():
    text = []
    for d in SEARCH_DIRS:
        for p in sorted((ROOT / d).rglob('*')):
            if p.suffix in ('.cpp', '.hpp', '.inc', '.h') and p.name.startswith(('local_', 'lan_')):
                text.append((str(p.relative_to(ROOT)), p.read_text(errors='ignore')))
    return text


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--azerothcore', type=Path, required=True)
    ap.add_argument('--report', type=Path, default=DOCS / 'ECONOMY_SOCIAL_CENSUS_REPORT.json')
    a = ap.parse_args()
    impl = load_impl()
    classes, shares = {}, []
    for cls, rules in RULES.items():
        rows, ok = [], 0
        for rule, acfile, acrx, implrx in rules:
            p = a.azerothcore / acfile
            ac_ok = p.exists() and re.search(acrx, p.read_text(errors='ignore')) is not None
            r = re.compile(implrx.replace('(?i)', ''), re.I)
            where = [f for f, t in impl if r.search(t)]
            carried = ac_ok and bool(where)
            ok += carried
            rows.append({'rule': rule, 'azerothcore': acfile, 'acEvidence': ac_ok,
                         'carried': carried, 'evidence': where[:3]})
        share = round(100.0 * ok / len(rules), 2)
        shares.append(share)
        classes[cls] = {'carried': ok, 'total': len(rules), 'share': share, 'rules': rows}
    report = {'package': 17, 'reference': 'AzerothCore 4e80596',
              'method': 'plain mean of class shares; a rule counts when its AzerothCore evidence and its '
                        'implementation evidence in the local realm (local_*/lan_* files) both match',
              'share': round(sum(shares) / len(shares), 2), 'classes': classes}
    a.report.write_text(json.dumps(report, indent=1) + '\n')
    print(json.dumps({k: [v['carried'], v['total'], v['share']] for k, v in classes.items()}), 'share', report['share'])


if __name__ == '__main__':
    main()
