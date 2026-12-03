#include "auction.h"
#include "actions.h"
#include "ai.h"
#include "demolish.h"
#include "sprites.h"

namespace game {

namespace {

enum : uint16_t {
    DS_WAIT_OPTION = 0x0063,   // Byte: Auktion wartet auf "starten"
    DS_FIGURES = 0x0074,       // Bytes DS:0074..007B = DS:0073 + p: Figur des Spielers p (1..8)
    DS_BIDDER = 0x6548,        // Word
    DS_AMOUNT = 0x654a,        // Longint
    DS_TEXT = 0x656e,          // Word
    DS_FIGURE = 0x6596,        // Word
    DS_PRESSED = 0x6599,       // Byte
    DS_DOUBLE = 0x659a,        // Byte
    DS_SHOWN = 0x659c,         // Longint
    DS_PHASE = 0x65a0,         // Word
    DS_COUNTER = 0x65a2,       // Longint
    DS_COUNTER_REF = 0x65a6,   // Longint
    DS_ANIM_FLAG = 0x0061,     // Byte, Option "Geraeusche an"; seg21:09ea setzt es fuer den Massenabriss auf 0 (stumme Abriss-Wolken)
    DS_EVENTS = 0x6536, DS_GROUND = 0x5504, DS_OBJECT = 0x5508, DS_OWNER = 0x5514
};
constexpr int MAPN = 251;

int32_t L32(const save::Bytes& b, size_t o) { return (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24); }
void W16(save::SaveGame& g, uint16_t a, int v) { save::Bytes& b = g.Ds(a); b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); }
void W32(save::SaveGame& g, uint16_t a, int32_t v) { save::Bytes& b = g.Ds(a); for (int k = 0; k < 4; k++) b[(size_t)k] = (uint8_t)((uint32_t)v >> (8 * k)); }
int32_t Amount(const save::SaveGame& g) { return (int32_t)g.U32(DS_AMOUNT); }
int Phase(const save::SaveGame& g) { return (int16_t)g.U16(DS_PHASE); }
// seg34:14e1 (Longint-Division, Richtung 0)
int32_t Step(int32_t a) { return a / 20; }
bool Waiting(const save::SaveGame& g, const AuctionState& st) { return g.U8(DS_WAIT_OPTION) != 0 && !st.started; }
// DS:1358 als Menge (seg34:1899): Palme, Strandleben, leer
bool InSet1358(int o) { return o == 0x0c || o == 0x24 || o == 0xff; }

// seg6:0476: Fenster schliessen. Timer1.Tag = 1, Timer3 aus; der Rest ist Oberflaeche (Spiel weiter seg5:24b7,
// Formulare frei seg3:29cc). Timer1 laeuft weiter, ein erteilter Zuschlag wird also noch ausgefuehrt.
void Close(AuctionState& st, AuctionEvents& ev) {
    st.closed = true;
    st.timer3 = false;
    ev.closed = true;
}

// Knopf "starten" (seg6:2208 / seg6:272e): DS:65AE = 1, Anzeige Startgebot und "Mehr bieten"
void Begin(AuctionState& st, AuctionEvents& ev) {
    st.started = true;
    ev.started = true;
}

// seg6:0221: Animation im Hintergrundbild (nur Zufallszahlen und Bildzaehler sind Spielzustand)
void Animate(Random& rng, AuctionState& st, uint32_t nowMs, AuctionEvents& ev) {
    ev.animDrawn = true;
    // DS:65AA + 800 < GetTickCount (vorzeichenbehaftet verglichen) -> Ruhebild, sonst Random(7)
    if ((int32_t)(st.phaseTick + 800u) < (int32_t)nowMs) ev.animA = 0;
    else ev.animA = rng.Int(7);
    ev.animB = rng.Int(20) == 1 ? rng.Int(4) + 1 : 0;
    ev.animC = rng.Int(20) == 1 ? rng.Int(4) + 1 : 0;
    if (st.hammer) {                                   // Bild aus DS:168C[DS:65B4]
        st.hammerFrame++;
        if (st.hammerFrame == 5) ev.hammerSound = true;     // seg21:30b6(0x14)
        if (st.hammerFrame == 7) { st.hammerFrame = 0; st.hammer = false; }
    }
    if (st.crowd) {                                    // Bild aus DS:16A8[DS:65B6]
        st.crowdFrame++;
        if (st.crowdFrame == 4) { st.crowdFrame = 0; st.crowd = false; }
    }
}

}

void AuctionRaise(save::MapFile& map, AuctionState& st, int p, AuctionEvents& ev) {
    (void)st;
    save::SaveGame& g = map.game;
    // Timer3 ist waehrend der Laufanimation aus (seg28:123d), danach wieder an: am Zustand aendert das nichts
    W16(g, DS_FIGURE, p >= 1 && p <= 8 ? g.Ds(DS_FIGURES)[(size_t)(p - 1)] : 0);
    W16(g, DS_PHASE, 0);
    const int32_t a = (int32_t)((uint32_t)Step(Amount(g)) + (uint32_t)Amount(g));
    W32(g, DS_AMOUNT, a);
    W32(g, DS_SHOWN, a);
    W16(g, DS_BIDDER, p);
    ev.raisedBy = p;
}

bool AutoAuction(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                 const int32_t bids[9]) {
    save::SaveGame& g = map.game;
    int32_t top = bids[8];                             // seg7:0f19 (Max) ueber DS:6552..656C
    for (int p = 7; p >= 2; p--) if (bids[p] > top) top = bids[p];
    const int32_t amount = Amount(g);
    if (top > amount) {
        for (int k = 0; k < 100; k++) {
            const uint16_t r = rng.Int(0x14);
            const int32_t price = (int32_t)((uint32_t)Step(amount) * r + (uint32_t)amount);   // seg34:14e1, 14a4
            const int cand = rng.Int(7) + 2;
            if (bids[cand] > price) {
                W16(g, DS_BIDDER, cand);
                W32(g, DS_AMOUNT, price);
                AcceptOffer(map, gd, h, rng);          // seg6:08e7
                return true;
            }
        }
        return false;
    }
    if ((int16_t)g.U16(DS_TEXT) == 0x16)                // Firma uebernehmen: niemand will sie
        DissolveCompany(map, gd, h, rng, g.Ptr(DS_EVENTS)[0x234]);
    return false;
}

void DissolveCompany(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng, int p) {
    save::SaveGame& g = map.game;
    const uint8_t keep = g.U8(DS_ANIM_FLAG);
    g.Ds(DS_ANIM_FLAG)[0] = 0;
    for (int x = 0; x <= 0xfa; x++)
        for (int y = 0; y <= 0xfa; y++) {
            const size_t c = (size_t)x * MAPN + (size_t)y;
            if (InSet1358(g.Ptr(DS_OBJECT)[c])) {
                const int gr = g.Ptr(DS_GROUND)[c];
                if (gr < 0x0a || gr > 0x3a) continue;  // leere Zelle ohne Strasse
            }
            if (g.Ptr(DS_OWNER)[c] != (uint8_t)p) continue;
            Demolish(map, gd, h, rng, 0, x, y);        // seg16:280b, Spieler 0
            FreeSpritesAt(map, gd, x, y);              // Datensaetze 0x2F..DS:6FF4 in der Zelle (seg18:2df2)
        }
    g.Ds(DS_ANIM_FLAG)[0] = keep;
}

void AuctionStart(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                  AuctionState& st, AuctionEvents& ev) {
    save::SaveGame& g = map.game;
    const int32_t amount = Amount(g);
    const int text = (int16_t)g.U16(DS_TEXT);
    AiBids(map, rng, amount, st.bids);                 // seg22:0373
    if (text == 0x15 && L32(g.Ptr(DS_EVENTS), 0x200) == 1) {   // eigenes Gebaeude verkauft: ohne Fenster
        ev.accepted = AutoAuction(map, gd, h, rng, st.bids);
        ev.noWindow = true;
        return;
    }
    st.closed = false;                                 // Timer1.Tag = 0
    st.started = g.U8(DS_WAIT_OPTION) == 0;            // DS:65AE
    W16(g, DS_FIGURE, 1);
    W16(g, DS_BIDDER, 0);
    W16(g, DS_PHASE, 0xff);
    g.Ds(DS_PRESSED)[0] = 0;
    st.timer3 = true;
    W32(g, DS_COUNTER_REF, 0);
    W32(g, DS_COUNTER, 0);
    st.phaseTick = 0;
    ev.opened = true;
}

void AuctionTimer2(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                   AuctionState& st, bool messageBusy, AuctionEvents& ev) {
    if (!st.timer2 || messageBusy) return;
    st.timer2 = false;
    AuctionStart(map, gd, h, rng, st, ev);
}

void AuctionTimer3(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                   AuctionState& st, uint32_t nowMs, bool animVisible, AuctionEvents& ev) {
    (void)gd; (void)h;
    if (!st.timer3) return;
    save::SaveGame& g = map.game;
    if (!st.started) return;
    const int32_t counter = (int32_t)((uint32_t)L32(g.Ds(DS_COUNTER), 0) + 1u);
    W32(g, DS_COUNTER, counter);
    if (Phase(g) != 0xff && (int32_t)((uint32_t)L32(g.Ds(DS_COUNTER_REF), 0) + 10u) < counter) {
        if (rng.Int(0x14) == 1) {
            const int phase = Phase(g) + 1;
            W16(g, DS_PHASE, phase);
            st.phaseTick = nowMs;                      // GetTickCount
            ev.phaseChanged = phase;                   // 1..3: seg21:30b6(0x1A..0x1C); Anzeige seg6:05a3
            st.hammer = true;                          // DS:65B8
            W32(g, DS_COUNTER_REF, 0);
            W32(g, DS_COUNTER, 0);
            if (phase == 3) {                          // Zuschlag: Text zeigen, Timer1 an
                ev.sold = true;
                st.timer1 = true;
            }
        }
        if (rng.Int(0xf) == 1 && !st.hammer) st.crowd = true;
    }
    if (!st.timer1) {                                  // Gebote der Computerspieler
        const int cand = rng.Int(7) + 2;
        if ((int16_t)g.U16(DS_BIDDER) != cand && g.U8(DS_PRESSED) == 0 && rng.Int(0x1e) == 1 &&
            st.bids[cand] > Amount(g))
            AuctionRaise(map, st, cand, ev);
    }
    if (animVisible) Animate(rng, st, nowMs, ev);
}

void AuctionTimer1(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                   AuctionState& st, AuctionEvents& ev) {
    if (!st.timer1) return;
    st.timer1 = false;
    if (!st.closed) Close(st, ev);
    AcceptOffer(map, gd, h, rng);                      // seg6:08e7
    ev.accepted = true;
}

void AuctionMouseDown(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                      AuctionState& st, bool titleBar, int region, bool doubleClick, AuctionEvents& ev) {
    save::SaveGame& g = map.game;
    if (titleBar) {                                    // seg6:1b77 - ohne Pruefung auf den Zuschlag
        if (region == AUCTION_CLOSE) {
            g.Ds(DS_PRESSED)[0] = 6;
            if (AutoAuction(map, gd, h, rng, st.bids)) ev.accepted = true;
        }
        if (region == AUCTION_TITLE) {
            g.Ds(DS_PRESSED)[0] = 5;
            g.Ds(DS_DOUBLE)[0] = doubleClick ? 1 : 0;
        }
        return;
    }
    if (st.timer1) return;                             // seg6:1e23: nach dem Zuschlag nichts mehr
    if (Waiting(g, st)) {
        if (region == AUCTION_BUTTON) g.Ds(DS_PRESSED)[0] = 3;          // "starten" gedrueckt
    } else if (region == AUCTION_BUTTON) {
        const int32_t a = Amount(g);
        if ((int32_t)((uint32_t)Step(a) + (uint32_t)a) <= st.bids[1]) g.Ds(DS_PRESSED)[0] = 3;   // "Mehr bieten"
        else ev.message = 0x0e;                        // seg7:232d: kein Geld
    }
    if (region == AUCTION_LEAVE) {
        g.Ds(DS_PRESSED)[0] = 4;
        if (AutoAuction(map, gd, h, rng, st.bids)) ev.accepted = true;
    }
}

void AuctionMouseUp(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                    AuctionState& st, bool titleBar, int region, AuctionEvents& ev) {
    (void)gd; (void)h; (void)rng;
    save::SaveGame& g = map.game;
    const int pressed = g.U8(DS_PRESSED);
    if (titleBar) {                                    // seg6:1ce0 (Ende des Verschiebens ist Oberflaeche)
        if (region == AUCTION_CLOSE && pressed == 6 && !st.closed) Close(st, ev);
    } else {                                           // seg6:2208
        if (Waiting(g, st)) {
            if (region == AUCTION_BUTTON && pressed == 3) Begin(st, ev);
        } else if (region == AUCTION_BUTTON && pressed == 3) {
            AuctionRaise(map, st, 1, ev);
        }
        if (region == AUCTION_LEAVE && pressed == 4 && !st.closed) Close(st, ev);
    }
    g.Ds(DS_PRESSED)[0] = 0;
}

void AuctionKey(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                AuctionState& st, int key, int shift, AuctionEvents& ev) {
    save::SaveGame& g = map.game;
    if (shift == 0 || shift == 1) {
        if (key == 0x1b || key == 0x20) {              // Esc, Leertaste
            Close(st, ev);
            if (AutoAuction(map, gd, h, rng, st.bids)) ev.accepted = true;
        } else if (key == 0x0d) {                      // Enter
            if (Waiting(g, st)) Begin(st, ev);
            else AuctionRaise(map, st, 1, ev);
        }
    } else if (shift == 2 && key == 0x73) {            // Alt+F4
        Close(st, ev);
        if (AutoAuction(map, gd, h, rng, st.bids)) ev.accepted = true;
    }
}

}
