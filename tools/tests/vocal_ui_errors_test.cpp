// 4.1645 the error-text to VocalUIEnum mapping behind the spoken error voices.
#include "audio/vocal_ui_errors.hpp"
#include <cstdio>
#include <cstdlib>

using wowee::audio::vocalErrorForText;

static void require(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "FAIL %s\n", what); std::exit(1); }
}

int main() {
    require(vocalErrorForText("Inventory is full.") == 0, "inventory full -> 0");
    require(vocalErrorForText("Not enough mana") == 15, "no mana -> 15");
    require(vocalErrorForText("NOT ENOUGH RAGE.") == 63, "case and stop ignored -> 63");
    require(vocalErrorForText("Not enough energy") == 64, "no energy -> 64");
    require(vocalErrorForText("Spell is not ready yet.") == 12, "spell cooldown -> 12");
    require(vocalErrorForText("Item is not ready yet.") == 5, "item cooldown -> 5");
    require(vocalErrorForText("Out of range.") == 46, "out of range -> 46");
    require(vocalErrorForText("Thrall is already in a group.") == 20, "already in group -> 20");
    require(!vocalErrorForText("You are dead."), "unmapped text is silent");
    require(!vocalErrorForText(" is already in a group."), "the suffix alone names nobody");
    std::puts("PASS vocal UI error mapping");
    return 0;
}
