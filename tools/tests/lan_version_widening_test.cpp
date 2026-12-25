// 4.1665 LAN256: the gameplay version outgrew the one-byte field. Discovery replies of a post-255 build carry
// WireVersionEscape in the old protocol byte and the 16-bit version in the reply's last two bytes; replies of
// older builds still parse with their byte version (and are listed as incompatible).
#include "game/lan_discovery.hpp"
#include <cassert>
#include <iostream>

using namespace wowee::game::lan;

int main() {
    static_assert(GameplayVersion > 255, "the widened version no longer fits the old byte");
    static_assert(WireVersionEscape == 0, "no build ever advertised version 0");

    Advertisement a; a.realmId = 7; a.players = 1; a.capacity = 8; a.name = "Kitchen";
    auto p = reply(42, a);
    assert(p[30] == WireVersionEscape);
    Realm r; assert(readReply(p.data(), p.size(), 42, r));
    assert(r.protocol == GameplayVersion && r.compatible() && r.name == "Kitchen");

    // An older build's reply: its version in byte 30, zero padding to the end.
    Advertisement old = a; old.protocol = 255;
    auto q = reply(42, old);
    assert(q[30] == 255 && q[ReplySize-2] == 0 && q[ReplySize-1] == 0);
    Realm o; assert(readReply(q.data(), q.size(), 42, o));
    assert(o.protocol == 255 && !o.compatible() && !o.joinable());

    // An escape byte with a version that fits a byte is malformed.
    auto bad = p; put(bad.data()+ReplySize-2, 200, 2);
    Realm b; assert(!readReply(bad.data(), bad.size(), 42, b));

    // Long names are cut to leave room for the wide version.
    Advertisement longName = a; longName.name = std::string(MaxName, 'x');
    auto l = reply(42, longName);
    Realm lr; assert(readReply(l.data(), l.size(), 42, lr));
    assert(lr.name.size() == MaxAdvertisedName && lr.protocol == GameplayVersion);

    std::cout << "PASS LAN" << GameplayVersion << " discovery: escape byte, 16-bit version, older replies incompatible\n";
}
