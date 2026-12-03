#include "optionen.h"
#include "../audio/audio.h"
#include "../data/files.h"
#include "../data/housedata.h"
#include <algorithm>
#include <cstdint>

namespace ui {

namespace {

enum { WIN_W = 0x156, WIN_H = 0x179 };                           // seg13:14f1: 342 x 377

// Zeichenrueckrufe der Bausteine mit Text (Zeiger im Datensegment je Baustein): Beschriftung seg3:152d, Haekchen und
// Optionsfelder seg3:1572 / seg3:16b5 (Bild seg25:05d6, Text ab x + Hoehe + 16), seg3:15ea mit eigener Schriftfarbe
// (+0x118) fuer das gewaehlte Feld; Text jeweils seg7:23d3.
// Haekchen und Optionsfelder (seg25:0559): Lage x, y (16 x 16, Text 122 breit), Byte im Datensegment, Textzeile
struct Box { int x, y; uint16_t ds; int text; int local; };     // local: 0 = DS, 1..7 Musikstueck, 8 Sprachausgabe
const Box kBoxes[] = {
    { 12, 24, 0x005b, 2, 0 },                                    // Musik
    { 12, 44, 0, -1, 1 }, { 12, 62, 0, -1, 2 }, { 12, 80, 0, -1, 3 }, { 12, 98, 0, -1, 4 },
    { 12, 116, 0, -1, 5 }, { 12, 134, 0, -1, 6 }, { 12, 152, 0, -1, 7 },   // Musikstuecke (DS:6EF2..6EF8)
    { 12, 215, 0x0061, 4, 0 },                                   // Geraeusche
    { 12, 275, 0x0066, 6, 0 },                                   // Sprachausgabe
    { 179, 42, 0x005c, 10, 0 }, { 179, 60, 0x005d, 11, 0 }, { 179, 78, 0x005e, 12, 0 }, { 179, 96, 0x005f, 13, 0 },
    { 179, 217, 0x0064, 19, 0 }, { 179, 235, 0x0063, 20, 0 }, { 179, 253, 0x0060, 21, 0 }, { 179, 271, 0x0055, 22, 0 },
    { 179, 295, 0x0065, 23, 0 },                                 // Katastrophen
};
// Musikstuecke: Namen fest im Code (seg13:14a1..14e2)
const char* const kTracks[7] = { "Anotrian", "Dub'o'What?", "Floatin'", "Samba do...", "Ukanchi", "Cuban Memories", "Holiday Island" };
// Gebaeudeumrandung (DS:0058 Besitzer, DS:0059 Auslastung, keines von beiden = Keine), y 139/157/175
const int kBorderY[3] = { 139, 157, 175 };
// Beschriftungen (seg25:02a2): x, y, Textzeile
struct Label { int x, y, text; };
const Label kLabels[] = { { 24, 172, 3 }, { 24, 233, 5 }, { 24, 293, 7 }, { 24, 335, 8 }, { 179, 23, 9 }, { 179, 120, 14 }, { 179, 198, 18 } };
// Schieberegler (seg25:09eb): x, y, 151 x 16
enum { SLIDER_W = 0x97, SLIDER_H = 0x10 };
const int kSliderY[4] = { 190, 251, 311, 353 };
// Knoepfe (seg25:083b): OK, TOP, INFO
struct Button { int x, y, w, h, text; };
const Button kButtons[3] = { { 179, 344, 150, 22, 24 }, { 179, 318, 70, 22, 25 }, { 259, 318, 70, 22, 26 } };

void Blit(render::Framebuffer& fb, const data::Atlas& a, int sx, int sy, int w, int h, int dx, int dy) {
    for (int y = 0; y < h; y++) {
        const int ty = dy + y, ay = sy + y;
        if (ty < 0 || ty >= fb.h || ay < 0 || ay >= a.h) continue;
        for (int x = 0; x < w; x++) {
            const int tx = dx + x, ax = sx + x;
            if (tx < 0 || tx >= fb.w || ax < 0 || ax >= a.w) continue;
            fb.px[(size_t)ty * fb.w + tx] = a.pal[a.idx[(size_t)ay * a.w + ax]];
        }
    }
}

int DsByte(const save::SaveGame& g, uint16_t a) {
    const int f = save::SaveGame::FindField(save::T_DS, a);
    return f >= 0 && !g.fields[(size_t)f].empty() ? g.fields[(size_t)f][0] : 0;
}
void SetDsByte(save::SaveGame& g, uint16_t a, int v) {
    const int f = save::SaveGame::FindField(save::T_DS, a);
    if (f >= 0 && !g.fields[(size_t)f].empty()) g.fields[(size_t)f][0] = (uint8_t)v;
}
int32_t DsLong(const save::SaveGame& g, uint16_t a) {
    const int f = save::SaveGame::FindField(save::T_DS, a);
    if (f < 0 || g.fields[(size_t)f].size() < 4) return 0;
    const save::Bytes& b = g.fields[(size_t)f];
    return (int32_t)(b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24);
}
void SetDsLong(save::SaveGame& g, uint16_t a, int32_t v) {
    const int f = save::SaveGame::FindField(save::T_DS, a);
    if (f < 0 || g.fields[(size_t)f].size() < 4) return;
    for (int k = 0; k < 4; k++) g.fields[(size_t)f][(size_t)k] = (uint8_t)((uint32_t)v >> (8 * k));
}

bool BoxValue(const Optionen& o, const save::SaveGame& g, const Box& b) {
    if (b.local >= 1 && b.local <= 7) return o.tracks[b.local - 1] != 0;
    return DsByte(g, b.ds) != 0;
}
// Schieberegler k: Minimum, Maximum, Wert (seg13:0789)
void Slider(const Optionen& o, const save::SaveGame& g, int k, int& lo, int& hi, int& v) {
    lo = 0; hi = 100;
    switch (k) {
    case 0: v = DsLong(g, 0x6330); break;                        // Lautstaerke Musik
    case 1: v = o.speech ? DsLong(g, 0x6334) : 0; break;         // Geraeusche (DS:0062 ? DS:6334 : 0)
    case 2: v = DsLong(g, 0x6338); break;                        // Sprachausgabe
    default: lo = 0x50; hi = 99; v = 100 - DsLong(g, 0x0096); break;   // Spielgeschwindigkeit
    }
}
void SetSlider(Optionen& o, save::SaveGame& g, int k, int v) {
    switch (k) {
    case 0: SetDsLong(g, 0x6330, v); break;
    case 1: if (o.speech) SetDsLong(g, 0x6334, v); break;
    case 2: SetDsLong(g, 0x6338, v); break;
    default: SetDsLong(g, 0x0096, 100 - v); break;
    }
}

bool In(int px, int py, int x, int y, int w, int h) { return px >= x && py >= y && px < x + w && py < y + h; }
// Regler k mit Lage (seg13:1d6b ff.: x 12, 151 x 16) und den Werten aus dem Datensegment
Regler& SyncSlider(Optionen& o, const save::SaveGame& g, int k) {
    Regler& r = o.sliders[k];
    r.x = 12; r.y = kSliderY[k]; r.w = SLIDER_W; r.h = SLIDER_H;
    Slider(o, g, k, r.lo, r.hi, r.v);
    return r;
}

}

OptionenData LoadOptionen() {
    OptionenData d;
    d.back = data::LoadBmp("OPTIONEN.BMP");
    d.check = data::LoadBmp("OPTCH.BMP"); d.checkPressed = data::LoadBmp("OPTCHPR.BMP");
    d.radio = data::LoadBmp("OPTRA.BMP"); d.radioPressed = data::LoadBmp("OPTRAPR.BMP");
    d.button = data::LoadBmp("OPTKN.BMP"); d.buttonPressed = data::LoadBmp("OPTKNPR.BMP");
    d.small = data::LoadBmp("OPTTOP.BMP"); d.smallPressed = data::LoadBmp("OPTTOPPR.BMP");
    d.left = data::LoadBmp("OPTLI.BMP"); d.leftPressed = data::LoadBmp("OPTLIPR.BMP");
    d.right = data::LoadBmp("OPTRE.BMP"); d.rightPressed = data::LoadBmp("OPTREPR.BMP");
    d.thumb = data::LoadBmp("OPTSCROL.BMP"); d.panel = data::LoadBmp("OPTPANEL.BMP");
    d.close = data::LoadBmp("CLOSE.BMP"); d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    std::vector<std::string> t = data::ReadTextLines("TEXTE\\OPTIONEN.TXT");
    for (size_t k = 0; k < 26; k++) d.texts[k] = k < t.size() ? t[k] : std::string();
    return d;
}

void OpenOptionen(Optionen& o, int screenW) {
    o.visible = true;
    o.pressed = -1;
    o.left = (screenW - WIN_W) / 2;                              // im Original waagerecht mittig, oben (gemessen)
    o.top = 0;
}

void CloseOptionen(Optionen& o) { o.visible = false; o.pressed = -1; }

OptionenEvents UpdateOptionen(Optionen& o, const OptionenData& d, save::SaveGame& g, int mx, int my, bool pressed, bool released, int key,
                              bool leftDown, int vk, bool alt, bool ctrl) {
    OptionenEvents ev;
    if (!o.visible) return ev;
    const int x = mx - o.left, y = my - o.top;
    ev.mouseOver = In(x, y, 0, 0, WIN_W, WIN_H);
    if (key == 27 || key == 13) { CloseOptionen(o); ev.closed = true; return ev; }
    // FormKeyDown seg13:2c72: jede Taste bedient ein Bauteil wie ein Klick (Haekchen seg25:07fa, Radio seg25:06c7,
    // Knoepfe ueber VMT+8). M/1..7 Musik und Stuecke, Num1..Num7 Stueck waehlen, G Geraeusche, S Sprache,
    // F1..F4 Rubriken, F5..F7 Gebaeudeumrandung, F9..F12 und K die Haekchen rechts, T TOP, Leertaste INFO,
    // Alt+F4 Schliessfeld; <-/-> Regler 1 (Bauteil +0x1688), -/+ (auch Num) Regler 4 (+0x2232). Die Tabelle gilt ohne
    // Umschalttaste oder nur mit Shift; Strg+<-/-> stellt Regler 2 (+0x17DE, seg13:3200), Alt+<-/-> Regler 3 (+0x1934,
    // seg13:32ce), jeweils um 1 und begrenzt (seg7:0f19/0f53). Andere Kombinationen tun nichts.
    if (vk) {
        auto click = [&](int cx, int cy) {
            UpdateOptionen(o, d, g, o.left + cx + 2, o.top + cy + 2, true, false, 0, true);
            if (o.visible) {
                const OptionenEvents r = UpdateOptionen(o, d, g, o.left + cx + 2, o.top + cy + 2, false, true, 0, false);
                ev.top = ev.top || r.top; ev.info = ev.info || r.info; ev.closed = ev.closed || r.closed;
                if (r.animations >= 0) ev.animations = r.animations;
            }
        };
        static const int kKeyBox[][3] = { { 'M', 12, 24 }, { '1', 12, 44 }, { '2', 12, 62 }, { '3', 12, 80 }, { '4', 12, 98 },
            { '5', 12, 116 }, { '6', 12, 134 }, { '7', 12, 152 }, { 'G', 12, 215 }, { 'S', 12, 275 },
            { 0x61, 146, 44 }, { 0x62, 146, 62 }, { 0x63, 146, 80 }, { 0x64, 146, 98 }, { 0x65, 146, 116 }, { 0x66, 146, 134 },
            { 0x67, 146, 152 }, { 0x70, 179, 42 }, { 0x71, 179, 60 }, { 0x72, 179, 78 }, { 0x73, 179, 96 },
            { 0x74, 179, 139 }, { 0x75, 179, 157 }, { 0x76, 179, 175 }, { 0x78, 179, 217 }, { 0x79, 179, 235 },
            { 0x7a, 179, 253 }, { 0x7b, 179, 271 }, { 'K', 179, 295 }, { 'T', 179, 318 }, { 0x20, 259, 318 } };
        if ((alt || ctrl) && (vk == 0x25 || vk == 0x27)) {
            if (alt && ctrl) return ev;
            const int k = ctrl ? 1 : 2;
            int lo, hi, v; Slider(o, g, k, lo, hi, v);
            SetSlider(o, g, k, vk == 0x25 ? std::max(lo, v - 1) : std::min(hi, v + 1));
            return ev;
        }
        if (alt) { if (vk == 0x73) { CloseOptionen(o); ev.closed = true; } return ev; }
        if (ctrl) return ev;
        for (const auto& k : kKeyBox) if (vk == k[0]) { click(k[1], k[2]); return ev; }
        int lo, hi, v;
        if (vk == 0x25 || vk == 0x27) { Slider(o, g, 0, lo, hi, v); SetSlider(o, g, 0, vk == 0x25 ? std::max(lo, v - 1) : std::min(hi, v + 1)); }
        if (vk == 0xbd || vk == 0x6d || vk == 0xbb || vk == 0x6b) {
            Slider(o, g, 3, lo, hi, v); SetSlider(o, g, 3, (vk == 0xbd || vk == 0x6d) ? std::max(lo, v - 1) : std::min(hi, v + 1));
        }
    }
    if (pressed && ev.mouseOver) {                               // bildMouseDown seg13:2404
        for (const Box& b : kBoxes)
            if (In(x, y, b.x, b.y, 122, 16)) {
                audio::Sound(audio::SND_BUTTON_MI);                  // Haekchen (seg25:0725 -> seg3:1715)
                if (b.local >= 1 && b.local <= 7) {
                    if (b.local - 1 != o.track) o.tracks[b.local - 1] ^= 1;   // seg13:01fa: gewaehltes Stueck bleibt an
                }
                else SetDsByte(g, b.ds, DsByte(g, b.ds) ? 0 : 1);
                if (b.ds == 0x0066) o.speech = (uint8_t)DsByte(g, b.ds);
                if (b.ds == 0x0065 && DsByte(g, b.ds) == 0) SetDsByte(g, 0x133c, 1);   // seg13:064d: DS:133C = 1 (Punktabzug)
                if (b.ds == 0x0055) ev.animations = DsByte(g, b.ds);   // seg13:05cb: Sprite-Merker (main)
            }
        for (int k = 0; k < 7; k++)                              // seg13:02b7: nur eingeschaltete Stuecke waehlbar
            if (In(x, y, 146, 44 + 18 * k, 16, 16)) { audio::Sound(audio::SND_BUTTON_MI); if (o.tracks[k]) o.track = k; }   // Optionsfeld seg3:15d2
        // Umrandung: Optionsfelder der Klasse mit Zeichnen seg3:15ea (eigene Schriftfarbe), Klick seg3:169d = seg25:0725 und
        // Ton 9 wie seg3:15d2; Zuordnung der drei Felder zur VMT-Gruppe DS:0AAB ff. vermutet
        for (int k = 0; k < 3; k++)
            if (In(x, y, 179, kBorderY[k], 122, 16)) { audio::Sound(audio::SND_BUTTON_MI); SetDsByte(g, 0x0058, k == 0); SetDsByte(g, 0x0059, k == 1); }
        for (int k = 0; k < 4; k++) {                            // seg13:26ed: Regler seg25:0fe3
            Regler& r = SyncSlider(o, g, k);
            const int before = r.v;
            if (ReglerDown(r, x, y)) {
                // Regler (seg3:17f0 drueckt 8, seg3:1808 loslassen 0x0A, seg3:1820 Wert 9; Zuordnung der VMT-Haken vermutet)
                audio::Sound(audio::SND_BUTTON_HI);
                if (r.v != before) audio::Sound(audio::SND_BUTTON_MI);
                SetSlider(o, g, k, r.v);
            }
        }
        if (In(x, y, 0, 0, 16, 16)) o.pressed = 0;
        for (int k = 0; k < 3; k++) if (In(x, y, kButtons[k].x, kButtons[k].y, kButtons[k].w, kButtons[k].h)) o.pressed = 1 + k;
        if (o.pressed >= 0) audio::Sound(audio::SND_BUTTON_HI);   // Knopf (seg25:0958 -> seg3:14c1)
    }
    for (int k = 0; k < 4; k++) {
        Regler& r = SyncSlider(o, g, k);
        if (ReglerMove(r, x, y)) SetSlider(o, g, k, r.v);         // bildMouseMove seg13:29f0 -> seg25:13b0
        if (released && ReglerUp(r, x, y)) { audio::Sound(audio::SND_BUTTON_LO); SetSlider(o, g, k, r.v); }   // bildMouseUp seg13:2b17 -> seg25:15f7
    }
    if (released && o.pressed >= 0) {                            // bildMouseUp seg13:2b17
        const int p = o.pressed;
        o.pressed = -1;
        audio::Sound(audio::SND_BUTTON_LO);                      // Knopf (seg25:0998 -> seg3:14f7)
        const bool hit = p == 0 ? In(x, y, 0, 0, 16, 16) : In(x, y, kButtons[p - 1].x, kButtons[p - 1].y, kButtons[p - 1].w, kButtons[p - 1].h);
        if (hit && (p == 0 || p == 1)) { CloseOptionen(o); ev.closed = true; }
        if (hit && p == 2) ev.top = true;
        if (hit && p == 3) ev.info = true;                       // INFO: Creditform, Optionen gesperrt (seg13:01ab)                        // TOP: Bestenliste, Optionen gesperrt (seg13:0175)
    }
    return ev;
}

void DrawOptionen(render::Framebuffer& fb, const Optionen& o, const OptionenData& d, const save::SaveGame& g, const Font& font) {
    if (!o.visible) return;
    const int ox = o.left, oy = o.top;
    Blit(fb, d.back, 0, 0, WIN_W, WIN_H, ox, oy);
    Blit(fb, o.pressed == 0 ? d.closePressed : d.close, 0, 0, 16, 16, ox, oy);
    DrawTextBox(fb, font, ox + 0x10, oy + 2, 0x146, 1, d.texts[0], FONT_YELLOW);   // Titel
    for (const Label& l : kLabels) DrawTextBox(fb, font, ox + l.x, oy + l.y + 2, 150, 0, d.texts[(size_t)l.text - 1], FONT_BLACK);
    for (const Box& b : kBoxes) {
        Blit(fb, BoxValue(o, g, b) ? d.checkPressed : d.check, 0, 0, 16, 16, ox + b.x, oy + b.y);
        const std::string text = b.local >= 1 && b.local <= 7 ? kTracks[b.local - 1] : d.texts[(size_t)b.text - 1];
        DrawTextBox(fb, font, ox + b.x + 32, oy + b.y + 2, 122, 0, text, FONT_BLACK);
    }
    for (int k = 0; k < 7; k++) Blit(fb, o.track == k ? d.radioPressed : d.radio, 0, 0, 16, 16, ox + 146, oy + 44 + 18 * k);
    const bool owner = DsByte(g, 0x0058) != 0, load = DsByte(g, 0x0059) != 0;
    const bool sel[3] = { owner, load, !owner && !load };
    for (int k = 0; k < 3; k++) {
        Blit(fb, sel[k] ? d.checkPressed : d.check, 0, 0, 16, 16, ox + 179, oy + kBorderY[k]);
        DrawTextBox(fb, font, ox + 179 + 32, oy + kBorderY[k] + 2, 122, 0, d.texts[(size_t)(15 + k) - 1], FONT_BLACK);
    }
    for (int k = 0; k < 4; k++) {                                 // seg25:0aec
        Regler r = o.sliders[k];
        r.x = 12; r.y = kSliderY[k]; r.w = SLIDER_W; r.h = SLIDER_H;
        Slider(o, g, k, r.lo, r.hi, r.v);
        DrawRegler(fb, r, ox, oy, d.left, d.leftPressed, d.right, d.rightPressed, d.thumb, d.panel);
    }
    for (int k = 0; k < 3; k++) {
        const Button& b = kButtons[k];
        const bool p = o.pressed == 1 + k;
        Blit(fb, k == 0 ? (p ? d.buttonPressed : d.button) : (p ? d.smallPressed : d.small), 0, 0, b.w, b.h, ox + b.x, oy + b.y);
        // seg3:1432: Text bei Top + (Hoehe - 14) div 2, gedrueckt je 1 Pixel nach rechts unten (am Fensterbild des
        // Originals gemessen, 27.11.: der Port lag mit + 5 ein Pixel zu tief)
        DrawTextBox(fb, font, ox + b.x + (p ? 1 : 0), oy + b.y + (b.h - 14) / 2 + (p ? 1 : 0), b.w, 1, d.texts[(size_t)b.text - 1], FONT_BLACK);
    }
}

}
