#pragma once
// spell_lich_king_vo_blocker / spell_lich_king_whisper (zone_the_scarlet_enclave.cpp): the sixteen
// whispers 58208-58223 the VO Blocker (58207) casts - EFFECT_0 SCRIPT_EFFECT the broadcast_text the Lich King
// whispers (his MaleText), EFFECT_1 DUMMY the SoundEntries id PlayDistanceSound plays to the player.
// Values from Spell.dbc (build 12340) and AzerothCore 4e80596cdaa21fa31830522f6f2d7ed8750bfffd broadcast_text.
#include <cstdint>
namespace wowee::game {
struct LocalLichKingWhisper { uint32_t spell, broadcastText, sound; const char* text; };
inline constexpr uint32_t kLocalLichKingVoBlocker = 58207;
inline constexpr LocalLichKingWhisper kLocalLichKingWhispers[] = {
    {58208u,28771u,14771u,"No mercy."},
    {58209u,28772u,14772u,"Kill them all."},
    {58210u,28773u,14773u,"Mercy is for the weak."},
    {58211u,28774u,14774u,"End it."},
    {58212u,28775u,14775u,"Finish it."},
    {58213u,28776u,14776u,"No survivors."},
    {58214u,28777u,14777u,"Kill or be killed, $n."},
    {58215u,28778u,14778u,"Do not hesitate."},
    {58216u,28779u,14779u,"Harness your rage and focus!"},
    {58217u,28780u,14780u,"Strike it down!"},
    {58218u,28781u,14781u,"Suffering to the conquered!"},
    {58219u,28782u,14782u,"Show it the meaning of terror."},
    {58220u,28783u,14783u,"End its miserable life."},
    {58221u,28784u,14784u,"Give in to the darkness, death knight."},
    {58222u,28785u,14785u,"Do you think it would hesitate to kill you? A monster like you?"},
    {58223u,28786u,14786u,"Living or dead, you will serve me."},
};
}
