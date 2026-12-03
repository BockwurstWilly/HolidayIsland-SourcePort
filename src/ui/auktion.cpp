#include "auktion.h"
#include "../data/files.h"
#include <algorithm>

namespace ui {

namespace {

enum { WIN_W = 0x154, TITLE_H = 0x10, BACK_H = 0xeb, BAR_Y = 0xfb, BAR_H = 0x41 };   // seg6:0dde
struct Rect { int x1, y1, x2, y2; };
const Rect kRects[7] = { { 0, 0, 340, 335 }, { 0, 0, 340, 235 }, { 0, 0, 340, 65 }, { 197, 7, 300, 33 },
                         { 197, 35, 300, 61 }, { 16, 0, 340, 16 }, { 0, 0, 16, 16 } };   // DS:1654
// seg6:0221: Hammerbilder (DS:168C, x/y in AUKTANIM) und Zuschauer (DS:16A8)
const int kHammer[7][2] = { { 0, 41 }, { 54, 41 }, { 108, 41 }, { 0, 75 }, { 54, 75 }, { 108, 75 }, { 0, 109 } };
const int kCrowd[4][2] = { { 54, 109 }, { 106, 109 }, { 0, 143 }, { 52, 143 } };

void Blit(render::Framebuffer& fb, const data::Atlas& a, int sx, int sy, int w, int h, int dx, int dy, bool keyed = false) {
    for (int y = 0; y < h; y++) {
        const int ty = dy + y, ay = sy + y;
        if (ty < 0 || ty >= fb.h || ay < 0 || ay >= a.h) continue;
        for (int x = 0; x < w; x++) {
            const int tx = dx + x, ax = sx + x;
            if (tx < 0 || tx >= fb.w || ax < 0 || ax >= a.w) continue;
            const uint8_t i = a.idx[(size_t)ay * a.w + ax];
            if (keyed && i == 0) continue;                          // Maske (seg6:15ef: SRCAND/SRCINVERT)
            fb.px[(size_t)ty * fb.w + tx] = a.pal[i];
        }
    }
}
bool In(int k, int x, int y) { const Rect& r = kRects[k]; return x >= r.x1 && y >= r.y1 && x <= r.x2 && y <= r.y2; }
std::string Line(const AuktionData& d, size_t k) { return k < d.texts.size() ? d.texts[k] : std::string(); }
std::string Name(const save::SaveGame& g, int p) {
    const save::Bytes& n = g.Ds(0x0902);
    const size_t o = (size_t)p * 256;
    if (p <= 0 || o >= n.size()) return std::string();
    return std::string(n.begin() + (long)o + 1, n.begin() + (long)(o + 1 + std::min<size_t>(n[o], n.size() - o - 1)));
}
int32_t L32(const save::Bytes& b) { return b.size() >= 4 ? (int32_t)(b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24) : 0; }

}

AuktionData LoadAuktionData() {
    AuktionData d;
    d.back = data::LoadBmp("AUKTBILD.BMP"); d.title = data::LoadBmp("AUKTLEIS.BMP");
    d.bar = data::LoadBmp("AUKTFENS.BMP"); d.anim = data::LoadBmp("AUKTANIM.BMP"); d.hand = data::LoadBmp("AUKTHAND.BMP");
    d.close = data::LoadBmp("CLOSE.BMP"); d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    d.button = data::LoadBmp("AUKTKNOP.BMP");                      // seg6:1e8c (das Original laedt sie bei jedem Druck)
    d.texts = data::ReadTextLines("TEXTE\\AUKTION.TXT");           // seg6:2449
    for (const std::string& s : data::ReadTextLines("DATA\\FILENAME.DAT")) {
        std::string t = s.substr(0, 12);
        t.erase(std::remove(t.begin(), t.end(), ' '), t.end());   // 8.3 mit Leerzeichen wie DOS kuerzen
        d.pictures.push_back(t);
    }
    return d;
}

void OpenAuktion(Auktion& a, int screenW, int screenH) {
    a.visible = true;
    a.left = (screenW - WIN_W) / 2; a.top = (screenH - BACK_H) / 2;   // seg6:0dde: (DS:54FC - 0x154) / 2, (DS:54FE - 0xEB) / 2
    a.pressed = 0; a.raising = false; a.pictureFor = -1;
    a.animA = a.animB = a.animC = 0;
}

void CloseAuktion(Auktion& a) { a.visible = false; a.pressed = 0; a.raising = false; }

int AuktionRegion(const Auktion& a, int mx, int my, bool& titleBar) {
    const int x = mx - a.left, y = my - a.top;
    titleBar = false;
    if (y >= 0 && y < TITLE_H) {                                   // Titelleiste (+0x18C)
        titleBar = true;
        if (In(6, x, y)) return game::AUCTION_CLOSE;
        if (In(5, x, y)) return game::AUCTION_TITLE;
        return game::AUCTION_NONE;
    }
    const int by = y - BAR_Y;                                      // Leiste (+0x190)
    if (by >= 0 && by < BAR_H) {
        if (In(3, x, by)) return game::AUCTION_BUTTON;
        if (In(4, x, by)) return game::AUCTION_LEAVE;
    }
    return game::AUCTION_NONE;
}

void DrawAuktion(render::Framebuffer& fb, Auktion& a, const AuktionData& d, const save::SaveGame& g,
                 const data::HouseTables& h, const game::AuctionState& st, const Font& font) {
    if (!a.visible) return;
    const int ox = a.left, oy = a.top, by = oy + TITLE_H, bar = oy + BAR_Y;
    // Titelleiste und Schliessfeld
    Blit(fb, d.title, 0, 0, WIN_W, TITLE_H, ox, oy);
    if (a.pressed == game::AUCTION_CLOSE) Blit(fb, d.closePressed, 0, 0, 16, 16, ox, oy);
    DrawTextBox(fb, font, ox, oy + 1, kRects[5].x2 - kRects[5].x1, 1, Line(d, 10), FONT_WHITE);
    // Bild mit dem Gegenstand (FILENAME.DAT[Text], 125 x 125 bei 54,42)
    Blit(fb, d.back, 0, 0, WIN_W, BACK_H, ox, by);
    const int text = g.U16(0x656e);
    if (a.pictureFor != text) {
        a.pictureFor = text; a.picture = data::Atlas();
        if (text >= 0 && text < (int)d.pictures.size()) { try { a.picture = data::LoadBmp(d.pictures[(size_t)text]); } catch (const data::Error&) {} }
    }
    if (a.picture.w > 0) Blit(fb, a.picture, 0, 0, 0x7d, 0x7d, ox + 0x36, by + 0x2a);
    // seg6:0221: Kleinbilder, Hammer, Zuschauer
    Blit(fb, d.anim, a.animA * 0x14, 0, 0x14, 0x12, ox + 0xf0, by + 0x4d);
    Blit(fb, d.anim, a.animB * 0x18, 0x12, 0x18, 8, ox + 0xed, by + 0x35);
    Blit(fb, d.anim, a.animC * 0x20, 0x1a, 0x20, 0xf, ox + 0xea, by + 0x25);
    const int hf = std::max(0, std::min(6, st.hammer ? st.hammerFrame : 0));
    Blit(fb, d.anim, kHammer[hf][0], kHammer[hf][1], 0x36, 0x22, ox + 0xc2, by + 0x7c);
    const int cf = std::max(0, std::min(3, st.crowd ? st.crowdFrame : 0));
    Blit(fb, d.anim, kCrowd[cf][0], kCrowd[cf][1], 0x34, 0x1e, ox + 0x11a, by + 0x95);
    // seg6:15ef: Hand des Bietenden (Zeile DS:6596), faehrt von 0xEB nach 0xA7 und zurueck
    if (a.raising) {
        const int x = a.raiseStep <= 11 ? 0xeb - 4 * a.raiseStep : 0xa7 + 4 * (a.raiseStep - 11);
        Blit(fb, d.hand, 0, a.raiseRow * 0x18, 0x44, 0x18, ox + x, by + a.raiseRow * 0x28 - 0x14, true);
    }
    // Leiste unten
    Blit(fb, d.bar, 0, 0, WIN_W, BAR_H, ox, bar);
    auto txt = [&](int x, int y, int w, const std::string& s) { DrawTextBox(fb, font, ox + x, bar + y, w, 1, s, FONT_WHITE); };
    const std::string currency = h.otherTexts.size() > 5 ? h.otherTexts[5] : std::string("DM");
    const int32_t amount = L32(g.Ds(0x654a));
    const int bidder = g.U16(0x6548);
    const int phase = g.U16(0x65a0) & 0xff;
    if (st.timer1) {                                               // Zuschlag (seg6:1973, Stufe 3)
        // seg6:1a81: seg7:23d3(Leiste, Farbe 0x0A, x 0x2E, y 0x0A, Breite 0x80, neu zeichnen, mittig) - bis 02.12. standen
        // x und y vertauscht (Text unter der Leiste); am Original gemessen 02.12.: Feld gleich
        txt(0x2e, 0x0a, 0x80, Name(g, bidder) + " " + Line(d, 9));
        return;
    }
    const bool waiting = g.U8(0x0063) != 0 && !st.started;         // Option "Auktion wartet": Knopf "starten"
    // knopfimageMouseDown seg6:1e23: der gedrueckte Knopf (DS:6599 = 3 bzw. 4) bekommt AUKTKNOP.BMP (102 x 26 an der
    // Ecke seines Rechtecks DS:166C bzw. DS:1674), die Schrift steht 1 Pixel weiter rechts, beim oberen Knopf die zweite
    // Zeile 1 Pixel tiefer; knopfimageMouseUp seg6:2208 zeichnet wieder die Grundform.
    const int pressedButton = g.U8(0x6599);
    if (pressedButton == 3) Blit(fb, d.button, 0, 0, 0x66, 0x1a, ox + kRects[3].x1, bar + kRects[3].y1);
    if (pressedButton == 4) Blit(fb, d.button, 0, 0, 0x66, 0x1a, ox + kRects[4].x1, bar + kRects[4].y1);
    const int bx = pressedButton == 3 ? 0xc9 : 200, by2 = pressedButton == 3 ? 0x12 : 0x11;
    if (waiting) {
        txt(bx, 6, 100, Line(d, 0));
        txt(bx, by2, 100, Line(d, 11));
    } else {
        txt(bx, 6, 100, data::FormatPrice(h, amount / 20) + " " + currency);   // seg6:05a3: Schrittweite
        txt(bx, by2, 100, Line(d, 2));
    }
    const int lx = pressedButton == 4 ? 0xc9 : 200;
    txt(lx, 0x23, 100, Line(d, 0));                                // "Auktion verlassen"
    txt(lx, 0x2e, 100, Line(d, 1));
    if (phase == 0xff || waiting) {                                // seg6:0dde: Startgebot
        txt(0x2e, 8, 0x80, Line(d, 8));
        txt(0x2e, 0x16, 0x80, data::FormatPrice(h, amount) + " " + currency);
    } else {                                                       // seg6:05a3: aktuelles Gebot, Bieter, Stufe
        txt(0x2e, 8, 0x80, Line(d, 3));
        txt(0x2e, 0x14, 0x80, data::FormatPrice(h, amount) + " " + currency);
        txt(0x2e, 0x20, 0x80, Line(d, 4) + " " + Name(g, bidder));
        if (phase >= 1 && phase <= 3) txt(0x2e, 0x2c, 0x80, Line(d, (size_t)(4 + phase)));
    }
}

}
