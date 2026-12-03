#include "actions.h"
#include "ai.h"
#include "build.h"
#include "sim.h"
#include "sprites.h"
#include <algorithm>

namespace game {

namespace {
constexpr int MAPN = 251;
enum { LIST_LODGING = 1, LIST_BUSINESS = 2, LIST_SITES = 3 };
int16_t S16(const save::Bytes& b, size_t o) { return (int16_t)(b[o] | b[o + 1] << 8); }
void W16(save::Bytes& b, size_t o, int v) { b[o] = (uint8_t)v; b[o + 1] = (uint8_t)(v >> 8); }
int32_t L32(const save::Bytes& b, size_t o) { return (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24); }
void P32(save::Bytes& b, size_t o, int32_t v) { for (int k = 0; k < 4; k++) b[o + (size_t)k] = (uint8_t)((uint32_t)v >> (8 * k)); }

save::Bytes* Find(save::SaveGame& g, int list, size_t ox, size_t oy, int x, int y) {
    for (save::Bytes& e : g.lists[list])
        if (e.size() > oy + 1 && S16(e, ox) == x && S16(e, oy) == y) return &e;
    return nullptr;
}

// DS:1418 als Menge gelesen (seg34:1899): Gebaeude 0x70, 0x75..0x78, 0x7B, 0x7C
bool InSet1418(int b) { return b == 0x70 || (b >= 0x75 && b <= 0x78) || b == 0x7b || b == 0x7c; }
}

bool BuildingAnchor(const save::MapFile& map, const data::GameData& gd, int x, int y, int& ax, int& ay) {
    if (!save::MapFile::InMap(x, y)) return false;
    const save::SaveGame& g = map.game;
    const size_t c = (size_t)x * MAPN + (size_t)y;
    const int o = g.Ptr(0x5508)[c];
    if (o == 0 || (size_t)o >= gd.hausNr.size()) return false;
    const auto& nr = gd.hausNr[(size_t)o];
    const int per = nr.size() > 5 ? nr[5] : 0, wide = nr.size() > 3 ? nr[3] : 0;
    ax = x; ay = y;
    if (per > 0 && wide > 0) { const int part = g.Ptr(0x5510)[c] % per; ax = x - part % wide; ay = y - part / wide; }
    return true;
}

ActionResult Renovate(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int player, int x, int y) {
    ActionResult r;
    int ax, ay;
    if (!BuildingAnchor(map, gd, x, y, ax, ay)) return r;
    save::SaveGame& g = map.game;
    save::Bytes* e = Find(g, LIST_LODGING, 3, 5, ax, ay);
    if (!e) e = Find(g, LIST_BUSINESS, 3, 5, ax, ay);
    if (!e || e->size() < 8 || (size_t)(*e)[0] >= h.prices.size()) return r;
    const int32_t cost = RenovationCost(g, h, (*e)[0], (*e)[7]);
    if (Money(map, player) < cost) { if (player == 1) r.message = 0xe; return r; }
    ChangeMoney(g, player, -cost);
    if (player == 1) {
        BookBalance(g, 0x6a, -cost);
        MoneySprite(map, cost, S16(*e, 3), S16(*e, 5));
    }
    (*e)[7] = 0x7f;
    r.done = true; r.cost = cost;
    return r;
}

ActionResult Bribe(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int player, int x, int y) {
    ActionResult r;
    save::SaveGame& g = map.game;
    int ax = x, ay = y;
    BuildingAnchor(map, gd, x, y, ax, ay);
    save::Bytes* e = Find(g, LIST_SITES, 1, 3, ax, ay);
    if (!e) e = Find(g, LIST_SITES, 1, 3, x, y);
    if (!e || e->size() < 8 || (size_t)(*e)[7] >= h.info.size()) return r;
    if (Money(map, player) < 5000) { if (player == 1) r.message = 0xe; return r; }
    // Restbauzeit := Min(Rest, Max(Rest - 10, Max((Rest - Bauzeit/4) / 2, 0) + Bauzeit/4)), seg7:0ee7/0f19/0f53;
    // Bauzeit = HAUSDATA Wort 0
    const int32_t rest = S16(*e, 5), q = (int16_t)h.info[(size_t)(*e)[7]][0] / 4;
    const int32_t v = std::min(rest, std::max(rest - 10, std::max<int32_t>((int16_t)(rest - q) / 2, 0) + q));
    W16(*e, 5, v);
    ChangeMoney(g, player, -5000);
    if (player == 1) {
        BookBalance(g, 0x6a, -5000);
        MoneySprite(map, 5000, S16(*e, 1), S16(*e, 3));
    }
    r.done = true; r.cost = 5000;
    return r;
}

int32_t RentUp(int32_t v) {
    if (v < 0x50) return v + 4;
    if (v < 0xc8) return v + 8;
    if (v < 0x190) return v + 0x14;
    if (v <= 0x618) return v + 0x28;
    return 0x640;
}

int32_t RentDown(int32_t v) {
    if (v > 0x190) return v - 0x28;
    if (v > 0xc8) return v - 0x14;
    if (v > 0x50) return v - 8;
    if (v >= 4) return v - 4;
    return 0;
}

int32_t PriceUp(const data::HouseTables& h, int b, int32_t v) {
    int32_t n;
    if (v < 0x280) n = v + 0x28;
    else if (v < 0xa00) n = v + 0xa0;
    else if (v < 0x2800) n = v + 0x280;
    else if (v < 0xa000) n = v + 0xa00;
    else if (v < 0x28000) n = v + 0x2800;
    else n = std::min<int32_t>(v + 0xa000, 1000000);
    if ((size_t)b >= h.prices.size() || (size_t)b >= h.info.size()) return n;
    // Obergrenze: Longint +8 des HAUSPREI-Datensatzes (DS:736E, 16 Bytes) = dritte Zahl der Zeile (income im Port)
    const int32_t top = (int32_t)h.prices[(size_t)b].income;
    const int kind = h.info[(size_t)b][5];
    if (kind == 9 || kind == 10 || kind == 11 || InSet1418(b)) return std::min(n, top);
    return std::min(n, top * 3);
}

int32_t PriceDown(int32_t v) {
    if (v > 0x28000) return v - 0xa000;
    if (v > 0xa000) return v - 0x2800;
    if (v > 0x2800) return v - 0xa00;
    if (v > 0xa00) return v - 0x280;
    if (v > 0x280) return v - 0xa0;
    return std::max<int32_t>(v - 0x28, 0);
}

ActionResult ChangePrice(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int x, int y, int dir) {
    ActionResult r;
    int ax, ay;
    if (dir == 0 || !BuildingAnchor(map, gd, x, y, ax, ay)) return r;
    save::SaveGame& g = map.game;
    if (save::Bytes* e = Find(g, LIST_LODGING, 3, 5, ax, ay); e && e->size() >= 0x16) {
        const int32_t v = L32(*e, 0x12);
        P32(*e, 0x12, dir > 0 ? RentUp(v) : RentDown(v));
        r.done = true;
    } else if (save::Bytes* e2 = Find(g, LIST_BUSINESS, 3, 5, ax, ay); e2 && e2->size() >= 0x1a) {
        const int32_t v = L32(*e2, 0x16);
        P32(*e2, 0x16, dir > 0 ? PriceUp(h, (*e2)[0], v) : PriceDown(v));
        r.done = true;
    }
    return r;
}

bool Sell(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int x, int y) {
    save::SaveGame& g = map.game;
    const save::Bytes& t = g.Ptr(0x6536);
    if (t.size() < 0x1e4 || L32(t, 0x1e0) != 0) return false;
    int ax, ay;
    if (!BuildingAnchor(map, gd, x, y, ax, ay)) return false;
    save::Bytes* e = Find(g, LIST_LODGING, 3, 5, ax, ay);
    if (!e) e = Find(g, LIST_BUSINESS, 3, 5, ax, ay);
    if (!e) return false;
    const int b = g.Ptr(0x5508)[(size_t)x * MAPN + (size_t)y];          // Objekt der angeklickten Zelle
    if ((size_t)b >= h.prices.size()) return false;
    const int32_t p = (int32_t)h.prices[(size_t)b].price;
    const int32_t w = p <= 10 ? (int32_t)((uint32_t)h.prices[(size_t)b].income * 2u) : p / 4;   // seg34:14a4 / 14e1
    SetEvent(map, 9, 1, w, (int32_t)((uint32_t)(uint16_t)S16(*e, 3) | (uint32_t)(uint16_t)S16(*e, 5) << 16));
    return true;
}

// seg21:03ca(player, x, y): Besitz ueber die Flaeche des Gebaeudes (bzw. der Baustelle 0x1F: des Gebaeudes im
// Bauauftrag) ab (x, y)
static void TransferBuilding(save::MapFile& map, const data::GameData& gd, int player, int x, int y) {
    save::SaveGame& g = map.game;
    if (!save::MapFile::InMap(x, y)) return;
    int b = g.Ptr(0x5508)[(size_t)x * MAPN + (size_t)y];
    if (b == 0x1f) {
        save::Bytes* s = Find(g, LIST_SITES, 1, 3, x, y);
        if (!s || s->size() < 8) return;                                  // Original: Nullzeiger
        b = (*s)[7];
    } else if (b == 0xff) return;
    const auto& nr = (size_t)b < gd.hausNr.size() ? gd.hausNr[(size_t)b] : gd.hausNr[0];
    const int w = nr.size() > 3 ? nr[3] : 1, hh = nr.size() > 4 ? nr[4] : 1;
    save::Bytes& owner = g.Ptr(0x5514);
    for (int a = x; (uint8_t)a <= (uint8_t)(x + w - 1); a++)
        for (int c = y; (uint8_t)c <= (uint8_t)(y + hh - 1); c++)
            if (save::MapFile::InMap(a, c)) owner[(size_t)a * MAPN + (size_t)c] = (uint8_t)player;
}

void AcceptOffer(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    save::SaveGame& g = map.game;
    const int player = (int16_t)g.U16(0x6548);
    const int32_t amount = (int32_t)g.U32(0x654a);
    ChangeMoney(g, player, -amount);
    if (player == 1) { BookBalance(g, 0x67, -amount); BalanceRefresh(g); }
    const int vx = (int16_t)g.U16(0x5530), vy = (int16_t)(g.Ds(0x5530)[2] | g.Ds(0x5530)[3] << 8);   // Ausschnitt
    // seg21:0691(b, player): Spieler 1 ins Baumenue (Oberflaeche ueber g.unlocks); Spieler 0: Baumenue und alle
    // Computergegner (seg22:0523), Spieler 2..7 nur dieser Computergegner (seg22:2cc1)
    auto unlock = [&](int b) {
        if (player == 0 || player == 1) g.unlocks.push_back((uint8_t)b);
        if (player == 0) AiUnlock(g, h, b);
        else if (player >= 2) AiOrder(g, b, player);
    };
    auto msg = [&](int text) { PostMessage(map, rng, 0, vx, vy, 0, 0, amount, 0, player, text); };
    switch ((int16_t)g.U16(0x656e)) {
    case 7:    msg(0x25); unlock(0x71); break;
    case 0x55: msg(0x56); unlock(0x79); break;
    case 0xa:  msg(0xb);  unlock(0x1e); break;
    case 1:    msg(2);    unlock(0x1d); break;
    case 6:    msg(0x27); break;
    case 8:    msg(0x28); unlock(0x6f); break;
    case 0xd:  msg(0xe);  unlock(0x3c); break;
    case 0x10: msg(0x11); unlock(0x23); break;
    case 0x15: {                                                           // Gebaeude kaufen (Ereignis 9)
        const save::Bytes& t = g.Ptr(0x6536);
        const int seller = t[0x200];
        const int x = (int16_t)(t[0x204] | t[0x205] << 8), y = (int16_t)(t[0x206] | t[0x207] << 8);
        PostMessage(map, rng, 1, x, y, 0, 0, amount, player, seller, 0x29);
        TransferBuilding(map, gd, player, x, y);
        ChangeMoney(g, seller, amount);                                    // ohne Bilanzbuchung
        break;
    }
    case 0x16: {                                                           // Firma uebernehmen (Ereignis 10)
        const int other = g.Ptr(0x6536)[0x234];
        PostMessage(map, rng, 0, vx, vy, 0, 0, amount, player, other, 0x2a);
        save::Bytes& owner = g.Ptr(0x5514);                                // seg21:0346
        for (size_t c = 0; c < owner.size(); c++) if (owner[c] == other) owner[c] = (uint8_t)player;
        break;
    }
    case 0x3c: msg(0x3d); unlock(0x6e); break;
    case 0x33: msg(0x34); unlock(0x6c); break;
    case 0x13: msg(0x14); unlock(0x25); break;
    case 0x39: msg(0x3a); unlock(0x7e); break;
    case 0x36: msg(0x37); unlock(0x7d); break;
    default: break;
    }
}

void SetEvent(save::MapFile& map, int k, int32_t a, int32_t b, int32_t c) {
    save::Bytes& t = map.game.Ptr(0x6536);
    if (k < 0 || (size_t)(k + 1) * 0x34 > t.size()) return;
    const size_t e = (size_t)k * 0x34;
    P32(t, e + 0x00, 0x3fffc);
    P32(t, e + 0x14, b);
    P32(t, e + 0x2c, a);
    P32(t, e + 0x30, c);
}

}
