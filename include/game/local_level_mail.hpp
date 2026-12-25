#pragma once
// mail_level_reward with MailTemplate.dbc's texts (Player::GiveLevel), from generate_level_mail.py.
#include <cstdint>
namespace wowee::game {
// itemId / itemCount: the template's mail_loot_template item (0: none).
struct LocalLevelMail { uint32_t level, raceMask, sender; const char* subject; const char* body; uint32_t itemId, itemCount; };
inline constexpr LocalLevelMail kLocalLevelMails[] = {
#include "game/local_level_mail_generated.inc"
};
}
