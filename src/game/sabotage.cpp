#include "sabotage.h"
#include "../data/files.h"
#include "actions.h"
#include "build.h"
#include "demolish.h"
#include "sim.h"
#include "sprites.h"
#include <algorithm>
#include <sstream>

namespace game {

namespace {
constexpr int MAPN = 251;
constexpr int SLOTS = 5, SLOT = 10;
enum { S_PLAYER = 0, S_OWNER = 1, S_KIND = 2, S_X = 3, S_Y = 5, S_REST = 7, S_ACTIVE = 9 };

int16_t R16(const save::Bytes& b, size_t o) { return (int16_t)(b[o] | b[o + 1] << 8); }
void W16(save::Bytes& b, size_t o, int v) { b[o] = (uint8_t)v; b[o + 1] = (uint8_t)(v >> 8); }
size_t C(int x, int y) { return (size_t)x * MAPN + (size_t)y; }
// DS:1358 als Menge: Palme, Strandleben, leer
bool Untouched(int o) { return o == 0x0c || o == 0x24 || o == 0xff; }

int Owner(const save::SaveGame& g, int x, int y) { return g.Ptr(0x5514)[C(x, y)]; }
int Object(const save::SaveGame& g, int x, int y) { return g.Ptr(0x5508)[C(x, y)]; }

// Ruf des Spielers p: DS:6F24 + 0x2F + p, auf 0..100 begrenzt (seg7:0f19 / seg7:0f53)
void LowerReputation(save::SaveGame& g, int p, int by) {
    save::Bytes& t = g.Ptr(0x6f24);
    const size_t o = 0x2f + (size_t)p;
    if (o < t.size()) t[o] = (uint8_t)std::max(t[o] - by, 0);
}

void Msg(save::MapFile& map, Random& rng, int text, int player, int other, int x, int y) {
    PostMessage(map, rng, 0, x, y, 0, 0, 0, other, player, text);
}

// seg21:1000: Gebaeude oder Strasse sprengen. Die Sprites der Art 0xDB, die das Original danach ueber die Flaeche
// legen will (seg18:0324), legt seg18:0324 nicht an (Art ausserhalb seiner Tabellen).
void Blast(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng, int x, int y) {
    SpawnStats st;
    ClearCellSprites(map, gd, rng, x, y, st);      // seg18:6975
    Demolish(map, gd, h, rng, 0, x, y);            // seg16:280b, Spieler 0
    ClearMarkerSprites(map);                       // seg18:6c5a
}

// seg21:19d2: Sofortwirkung
void Immediate(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
               int player, int kind, int x, int y) {
    const int other = Owner(map.game, x, y);
    switch (kind) {
    case 0: Msg(map, rng, 0x21, player, other, x, y); break;
    case 1: case 8: Blast(map, gd, h, rng, x, y); break;
    case 2: Msg(map, rng, 0x2f, player, other, x, y); break;
    case 3: CreateSprite(map, gd, rng, 3, x, y); break;      // Hai vor der Kueste
    case 4: Msg(map, rng, 0x30, player, other, x, y); break;
    case 6: Msg(map, rng, 0x18, player, other, x, y); break;
    case 7: Msg(map, rng, 0x19, player, other, x, y); break;
    default: break;                                          // 5 Schmierseife: erst beim Absturz
    }
}

// seg21:1b31: erwischt
void Caught(save::MapFile& map, Random& rng, int player, int kind, int x, int y) {
    static const int kText[9] = { 0x1b, 0x1d, 0x3e, 0x20, 0x3f, 0x40, 0x1e, 0x1f, 0x41 };
    LowerReputation(map.game, player, 0x32);
    if (kind >= 0 && kind <= 8) Msg(map, rng, kText[kind], player, Owner(map.game, x, y), x, y);
}

// seg21:1d5e(rest, x, y, kind, player)
void Begin(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, const std::vector<SabotageKind>& kinds,
           Random& rng, int rest, int x, int y, int kind, int player) {
    save::SaveGame& g = map.game;
    const int32_t cost = (int32_t)kinds[(size_t)kind].cost;
    ChangeMoney(g, player, -cost);
    if (player == 1) {
        BookBalance(g, 0x6a, -cost);
        BalanceRefresh(g);
        MoneySprite(map, cost, x, y);
    }
    if (rng.Int(100) < 30) {
        if (rng.Int(100) < 50) Msg(map, rng, 0x1c, player, Owner(g, x, y), x, y);
        else Caught(map, rng, player, kind, x, y);
        return;
    }
    save::Bytes& t = g.Ptr(0x705a);
    for (int k = 0; k < SLOTS && (size_t)(k + 1) * SLOT <= t.size(); k++) {
        const size_t o = (size_t)k * SLOT;
        if (t[o + S_ACTIVE] != 0) continue;
        t[o + S_PLAYER] = (uint8_t)player;
        t[o + S_OWNER] = (uint8_t)Owner(g, x, y);
        t[o + S_KIND] = (uint8_t)kind;
        W16(t, o + S_X, x); W16(t, o + S_Y, y);
        W16(t, o + S_REST, rest);
        t[o + S_ACTIVE] = 1;
        Immediate(map, gd, h, rng, player, kind, x, y);
        return;
    }
    Msg(map, rng, 0x1c, player, Owner(g, x, y), x, y);       // Tabelle voll
}
}

std::vector<SabotageKind> LoadSabotageKinds() {
    const std::vector<std::string> lines = data::ReadTextLines("TEXTE\\SABOTAGE.TXT");
    std::vector<SabotageKind> out;
    for (size_t k = 0; k < 9; k++) {
        const size_t b = 2 + k * 6;
        if (b + 5 >= lines.size()) throw data::Error("SABOTAGE.TXT: Art " + std::to_string(k) + " fehlt");
        SabotageKind s;
        s.cost = std::stol(lines[b + 4]);
        std::istringstream in(lines[b + 5]);
        for (int& v : s.targets) if (!(in >> v)) v = 255;
        out.push_back(s);
    }
    return out;
}

int StartSabotage(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                  const std::vector<SabotageKind>& kinds, Random& rng, int player, int kind, int x, int y) {
    if (!save::MapFile::InMap(x, y)) return 0x16;                             // seg7:1fc2
    save::SaveGame& g = map.game;
    if (Owner(g, x, y) == player) return 0x19;
    if (kind < 0 || kind > 8 || (size_t)kind >= kinds.size()) return 0;
    if (player == 1 && kinds[(size_t)kind].cost > Money(map, player)) return 0xe;
    const int o = Object(g, x, y);
    auto anchored = [&](int rest) {
        int ax = x, ay = y;
        BuildingAnchor(map, gd, x, y, ax, ay);
        Begin(map, gd, h, kinds, rng, rest, ax, ay, kind, player);
    };
    switch (kind) {
    case 0:                                                                   // Piranhas: nur die erlaubten Gebaeude
        if (Untouched(o)) return 0x1a;
        for (int t : kinds[0].targets)
            if (t == o) { anchored(0x78); break; }
        return 0;                                    // anderes Gebaeude: das Original meldet nichts (Schleife endet bei 6)
    case 3: {                                                                 // Haitaucher: Meer
        const bool sea = g.Ptr(0x550c)[C(x, y)] == 0x10 && g.Ptr(0x5504)[C(x, y)] == 2;
        if (!sea) return 0x1a;
        Begin(map, gd, h, kinds, rng, 0x78, x, y, kind, player);
        return 0;
    }
    case 1: if (Untouched(o)) return 0x1a; anchored(0xa); return 0;
    case 2: case 4: if (Untouched(o)) return 0x1a; anchored(0x5a); return 0;
    case 5:                                                                   // Schmierseife: Flughafen (Bauart 9)
        if (Untouched(o) || (size_t)o >= h.info.size() || h.info[(size_t)o][5] != 9) return 0x1a;
        anchored(0x5a);
        return 0;
    case 6: if (o != 0x1f) return 0x1a; Begin(map, gd, h, kinds, rng, 0xa, x, y, kind, player); return 0;
    case 7: if (Untouched(o)) return 0x1a; Begin(map, gd, h, kinds, rng, 0xa, x, y, kind, player); return 0;
    case 8: {
        const int gr = g.Ptr(0x5504)[C(x, y)];
        if (gr < 0xa || gr > 0x3a) return 0x1a;
        Begin(map, gd, h, kinds, rng, 0xa, x, y, kind, player);
        return 0;
    }
    }
    return 0;
}

int SabotageDay(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    save::SaveGame& g = map.game;
    int open = 0;
    for (int k = 0; k < SLOTS; k++) {
        save::Bytes& t = g.Ptr(0x705a);
        const size_t o = (size_t)k * SLOT;
        if (o + SLOT > t.size() || t[o + S_ACTIVE] == 0) continue;
        const int x = R16(t, o + S_X), y = R16(t, o + S_Y), rest = (uint16_t)R16(t, o + S_REST);
        const int player = t[o + S_PLAYER], other = t[o + S_OWNER];
        switch (t[o + S_KIND]) {
        case 0: case 2: case 4: {                                    // Piranhas, Stinkbombe, Ratten: Lage
            const int start = t[o + S_KIND] == 0 ? 0x78 : 0x5a;
            if (rest == start) LageEffect(map, false, 1, 0x3c, x, y);
            else if (rest == 0) LageEffect(map, true, 1, 0x3c, x, y);
            break;
        }
        case 1: if (rest == 9) Msg(map, rng, 0x17, player, other, x, y); break;
        case 3:                                                      // Haitaucher
            if (rest == 0x77) Msg(map, rng, 4, player, 0, x, y);
            else if (rest == 0x76) LageEffect(map, false, 0xa, 0x3c, x, y);
            else if (rest == 0) LageEffect(map, true, 0xa, 0x3c, x, y);
            break;
        case 5:                                                      // Schmierseife
            if (rest == 2) W16(t, o + S_REST, 1);
            else if (rest == 1) Msg(map, rng, 0x42, player, 0, x, y);
            break;
        case 6:                                                      // Bauzeit: Baustelle um die Bauzeit verlaengern
            if (rest == 0xa) {
                bool found = false;
                if (Object(g, x, y) == 0x1f)
                    for (save::Bytes& s : g.lists[3]) {
                        if (s.size() < 8 || R16(s, 1) != x || R16(s, 3) != y) continue;
                        if ((size_t)s[7] < h.info.size()) W16(s, 5, R16(s, 5) + (int16_t)h.info[(size_t)s[7]][0]);
                        found = true;
                        break;
                    }
                if (!found) W16(g.Ptr(0x705a), o + S_REST, 0);
            }
            break;
        case 7: if (rest == 0xa) LowerReputation(g, other, 0x32); break;   // Rufmord
        default: break;
        }
        save::Bytes& t2 = g.Ptr(0x705a);
        const int r2 = (uint16_t)R16(t2, o + S_REST);
        if (r2 == 0) t2[o + S_ACTIVE] = 0;
        else W16(t2, o + S_REST, r2 - 1);
    }
    (void)gd;
    return open;
}

void SabotagePlaneCrashed(save::MapFile& map, const data::GameData& gd, int x, int y) {
    int ax = x, ay = y;
    if (!Untouched(Object(map.game, x, y))) BuildingAnchor(map, gd, x, y, ax, ay);
    save::Bytes& t = map.game.Ptr(0x705a);
    for (int k = 0; k < SLOTS && (size_t)(k + 1) * SLOT <= t.size(); k++) {
        const size_t o = (size_t)k * SLOT;
        if (R16(t, o + S_X) == ax && R16(t, o + S_Y) == ay && t[o + S_KIND] == 5) { W16(t, o + S_REST, 1); return; }
    }
}

}
