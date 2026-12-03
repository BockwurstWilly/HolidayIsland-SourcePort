#include "startdialog.h"
#include "../data/files.h"
#include "../data/housedata.h"
#include <algorithm>

namespace ui {

namespace {

enum { WIN_W = 500, WIN_H = 0x14e };                             // seg12:27e6: 500 x 334
// Schieberegler (seg25:09eb): x 322, 96 x 16; y je Wert
enum { SL_X = 0x142, SL_W = 0x60, SL_H = 0x10 };
enum { S_DIFF, S_COMP, S_RELIEF, S_LAND, S_RIVERS };
const int kSliderY[5] = { 0xc2, 0xdc, 0xf0, 0x104, 0x118 };
const int kSliderMax[5] = { 2, 7, 4, 4, 10 };
// Knoepfe (seg25:083b) 144 x 22 bei y 306: Szenarien x 18, Altes Spiel x 178, Start x 338; Abbruch (Szenarioansicht)
struct Btn { int x, y, w, h; };
const Btn kButtons[4] = { { 0, 0, 16, 16 }, { 18, 306, 144, 22 }, { 178, 306, 144, 22 }, { 338, 306, 144, 22 } };
// Beschriftungen (seg25:02a2): x, y, Breite, Ausrichtung, Textzeile in START.TXT (1-basiert), Farbe
struct Label { int x, y, w, align, line; FontColor color; };
const Label kLabels[] = {
    { 18, 85, 140, 0, 2, FONT_WHITE },                           // Ein Spiel von:
    { 4, 194, 65, 2, 4, FONT_BLACK },                            // Farbe:
    { 170, 220, 180, 0, 5, FONT_BLACK },                         // Computergegner:
    { 18, 220, 118, 0, 6, FONT_BLACK },                          // Inselform:
    { 170, 240, 85, 0, 10, FONT_BLACK }, { 260, 240, 52, 2, 11, FONT_BLACK }, { 428, 240, 60, 0, 12, FONT_BLACK },   // Relief
    { 170, 260, 85, 0, 13, FONT_BLACK }, { 260, 260, 52, 2, 14, FONT_BLACK }, { 428, 260, 60, 0, 15, FONT_BLACK },   // Landmenge
    { 170, 280, 85, 0, 16, FONT_BLACK }, { 260, 280, 52, 2, 17, FONT_BLACK }, { 428, 280, 60, 0, 18, FONT_BLACK },   // Fluesse
    { 4, 174, 65, 2, 19, FONT_BLACK },                           // Name:
    { 300, 174, 140, 1, 25, FONT_BLACK },                        // Schwierigkeitsgrad:
    { 260, 194, 52, 2, 26, FONT_BLACK }, { 428, 194, 60, 0, 27, FONT_BLACK },                                         // leicht / schwer
};
const int kFormY[3] = { 240, 260, 280 };                         // Atoll, Inselgruppe, Eine Insel (x 18)
const int kScenarioX[6] = { 18, 18, 179, 179, 339, 339 }, kScenarioY[6] = { 220, 240, 220, 240, 220, 240 };
// Extended version (1997 FormCreate seg12:378f, fields seg26:072c): 12 scenario fields 13 high in four columns
// (x 5/119/251/374, widths 111/129/120/120) and three rows (y 219/236/253); field k is scenario 1..6, 8..13
// (callbacks seg12:1613..1d3e and 1ead..25d8 set DS:006E; 7 is not selectable)
const int kExtX[4] = { 5, 119, 251, 374 }, kExtW[4] = { 111, 129, 120, 120 }, kExtY[3] = { 219, 236, 253 };
enum { EXT_FIELDS = 12, EXT_H = 13 };
int ExtScenario(int k) { return k < 6 ? k + 1 : k + 2; }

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
bool In(int px, int py, int x, int y, int w, int h) { return px >= x && py >= y && px < x + w && py < y + h; }
// OnChange der Regler im Original: seg12:015e (Landmenge DS:0090), seg12:01f8 (Fluesse DS:0092), seg12:0209
// (Schwierigkeit DS:008C) schreiben den Wert +0x2C sofort ins Datensegment; der Port haelt ihn in StartSettings.
int& SliderValue(StartSettings& s, int k) {
    switch (k) { case S_DIFF: return s.difficulty; case S_COMP: return s.computers; case S_RELIEF: return s.relief;
                 case S_LAND: return s.land; default: return s.rivers; }
}
// Regler k: Lage x 322, 96 x 16, Minimum 0, Maximum und Wert aus den Einstellungen (seg12:3a33 ff.)
Regler& SyncSlider(StartDialog& d, int k) {
    Regler& r = d.sliders[k];
    r.x = SL_X; r.y = kSliderY[k]; r.w = SL_W; r.h = SL_H; r.lo = 0; r.hi = kSliderMax[k]; r.v = SliderValue(d.s, k);
    return r;
}

}

StartData LoadStartData() {                                       // seg12:1ed0 (aus FormCreate seg12:27e6): START.TXT, SZENARIO.TXT
    StartData d;
    d.back = data::LoadBmp("START1.BMP"); d.scenarioBack = data::LoadBmp("STARTSZE.BMP");
    d.left = data::LoadBmp("SCRLI.BMP"); d.leftPressed = data::LoadBmp("SCRLIPR.BMP");
    d.right = data::LoadBmp("SCRRE.BMP"); d.rightPressed = data::LoadBmp("SCRREPR.BMP");
    d.thumb = data::LoadBmp("SCROLLI.BMP"); d.panel = data::LoadBmp("SCRPANEL.BMP");
    d.button = data::LoadBmp("STKN.BMP"); d.buttonPressed = data::LoadBmp("STKNPR.BMP");
    d.radio = data::LoadBmp("STRAKN.BMP"); d.radioPressed = data::LoadBmp("STRAKNPR.BMP");
    static const char* const kColors[8] = { "STGELB", "STORAN", "STROT", "STLILA", "STROSA", "STCYAN", "STBLAU", "STGRUE" };
    for (int k = 0; k < 8; k++) {
        d.colors[k] = data::LoadBmp(std::string(kColors[k]) + ".BMP");
        d.colorsPressed[k] = data::LoadBmp(std::string(kColors[k]) + "PR.BMP");
    }
    d.close = data::LoadBmp("CLOSE.BMP"); d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    std::vector<std::string> t = data::ReadTextLines("TEXTE\\START.TXT");
    for (size_t k = 0; k < 27; k++) d.texts[k] = k < t.size() ? t[k] : std::string();
    if (data::Extended()) {
        // 1997 EXE, seg12:2c38: only UPGRADE\SZENARIO.TXT is read (TEXTE\SZENARIO.TXT no longer): 6 pairs, line 13
        // "Standardspiel", 6 more pairs (scenarios 8..13); bitmaps seg12:05cf (STARTSZ1) and seg12:3cbb/3ce6 (STRAKN2/2P)
        d.extended = true;
        d.scenarioBack = data::LoadBmpFile("UPGRADE\\STARTSZ1.BMP");
        d.radio2 = data::LoadBmpFile("UPGRADE\\STRAKN2.BMP"); d.radio2Pressed = data::LoadBmpFile("UPGRADE\\STRAKN2P.BMP");
        std::vector<std::string> z = data::ReadTextLines("UPGRADE\\SZENARIO.TXT");
        auto line = [&](size_t i) { return i < z.size() ? z[i] : std::string(); };
        for (size_t k = 0; k < 7; k++)
            for (size_t j = 0; j < 2; j++) d.scenarios[k][j] = k < 6 ? line(2 * k + j) : (j == 0 ? line(12) : std::string());
        for (size_t k = 0; k < 6; k++)
            for (size_t j = 0; j < 2; j++) d.extScenarios[k][j] = line(13 + 2 * k + j);
        return d;
    }
    std::vector<std::string> z = data::ReadTextLines("TEXTE\\SZENARIO.TXT");
    for (size_t k = 0; k < 7; k++)
        for (size_t j = 0; j < 2; j++) d.scenarios[k][j] = 2 * k + j < z.size() ? z[2 * k + j] : std::string();
    return d;
}

// seg12:1a30 (aus dem Starttimer seg1:2466 und Neues Spiel seg3:25dc): Fenster mittig, Grundbild, alle Bausteine zeichnen
void OpenStartDialog(StartDialog& d, int screenW, int screenH) {
    d.visible = true;
    d.left = (screenW - WIN_W) / 2; d.top = (screenH - WIN_H) / 2;   // seg12:27e6: (DS:54FC - Breite) / 2
    d.pressed = -1;
    d.name = TextInput();                                          // seg12:3610: Text DS:0A02 (Name Spieler 1)
    d.name.x = 0x4a; d.name.y = 0xae; d.name.w = 0x9c; d.name.h = 0x10; d.name.maxLen = 0xc;
    d.name.color = FONT_BLACK; d.name.activeColor = FONT_MESSAGE;
    d.name.text = d.s.name; d.name.cursor = (int)d.name.text.size();
}

StartEvents UpdateStartDialog(StartDialog& d, const StartData& data, int mx, int my, bool pressed, bool released, int key,
                              int vk, bool shift, bool leftDown) {
    (void)data;
    StartEvents ev;
    if (!d.visible) return ev;
    const int x = mx - d.left, y = my - d.top;
    ev.mouseOver = In(x, y, 0, 0, WIN_W, WIN_H);
    // seg12:4381: Tasten zuerst ans aktive Namensfeld (seg25:19d7); Enter dort schliesst nur das Feld
    if (TextInputKey(d.name, vk, shift) != InputKey::None) { d.s.name = d.name.text; return ev; }
    if (released && TextInputClick(d.name, x, y)) d.s.name = d.name.text;   // seg12:4113 (BildMouseUp)
    // Regler (seg25:09eb): ziehen BildMouseMove seg12:412f -> seg25:13b0, loslassen BildMouseUp seg12:41fb -> seg25:15f7
    for (int k = 0; k < (d.scenarioView ? 1 : 5); k++) {
        Regler& r = SyncSlider(d, k);
        if (ReglerMove(r, x, y)) SliderValue(d.s, k) = r.v;
        if (released && ReglerUp(r, x, y)) SliderValue(d.s, k) = r.v;
    }
    if (key == 27) { if (d.scenarioView) d.scenarioView = false; else ev.quit = true; return ev; }
    if (key == 13) { ev.start = true; return ev; }
    StartSettings& s = d.s;
    if (pressed && ev.mouseOver) {                                 // BildMouseDown seg12:3cfd
        for (int k = 0; k < (d.scenarioView ? 1 : 5); k++) {   // in der Szenarioansicht nur der Schwierigkeitsgrad
            Regler& r = SyncSlider(d, k);                          // seg12:3d22: seg25:0fe3
            if (ReglerDown(r, x, y)) SliderValue(s, k) = r.v;
        }
        // Farbfelder: Rueckrufe seg12:0ded/0ec4/0f9b/1072/1149/1220/12f7/13ce -> seg12:0db1(1..8), dann die acht Felder neu
        for (int k = 0; k < 8; k++) if (In(x, y, 0x4a + 20 * k, 0xc2, 16, 16)) s.color = k + 1;   // seg12:0db1
        if (!d.scenarioView) {
            for (int k = 0; k < 3; k++) if (In(x, y, 18, kFormY[k], 118, 16)) s.islandForm = k;  // seg12:0cdd/0d23/0d6a
        } else {
            // Szenariofelder: Rueckrufe seg12:14a5/1584/1663/1742/1821/1900 setzen DS:006E = 1..6, zeichnen die Felder
            // (seg25:06fe) und die Beschreibung (DS:69CE ff.) neu
            if (data.extended) {
                for (int k = 0; k < EXT_FIELDS; k++)
                    if (In(x, y, kExtX[k / 3], kExtY[k % 3], kExtW[k / 3], EXT_H)) s.scenario = ExtScenario(k);
            } else {
                for (int k = 0; k < 6; k++) if (In(x, y, kScenarioX[k], kScenarioY[k], 130, 16)) s.scenario = k + 1;   // DS:006E
            }
        }
        for (int b = 0; b < 4; b++)
            if (In(x, y, kButtons[b].x, kButtons[b].y, kButtons[b].w, kButtons[b].h)) d.pressed = b;
    }
    if (released && d.pressed >= 0) {
        const int b = d.pressed;
        d.pressed = -1;
        if (!In(x, y, kButtons[b].x, kButtons[b].y, kButtons[b].w, kButtons[b].h)) return ev;
        switch (b) {
        case 0: ev.quit = true; break;
        case 1:                                                  // Szenarien bzw. zurueck zum Standardspiel
            d.scenarioView = !d.scenarioView;
            s.scenario = d.scenarioView ? std::max(1, s.scenario) : 0;
            break;
        case 2: ev.loadOld = true; break;                        // seg12:0c7d: Startform aus, TLadenForm (DS:6ED0) zeigen
        case 3: ev.start = true; break;
        }
    }
    return ev;
}

void DrawStartDialog(render::Framebuffer& fb, const StartDialog& d, const StartData& data, const Font& font) {
    if (!d.visible) return;
    const int ox = d.left, oy = d.top;
    const StartSettings& s = d.s;
    Blit(fb, d.scenarioView ? data.scenarioBack : data.back, 0, 0, WIN_W, WIN_H, ox, oy);
    Blit(fb, d.pressed == 0 ? data.closePressed : data.close, 0, 0, 16, 16, ox, oy);
    auto label = [&](int x, int y, int w, int align, const std::string& t, FontColor c) { DrawTextBox(fb, font, ox + x, oy + y + 2, w, align, t, c); };
    auto button = [&](int b, const std::string& t) {
        const Btn& k = kButtons[b];
        const bool p = d.pressed == b;
        Blit(fb, p ? data.buttonPressed : data.button, 0, 0, k.w, k.h, ox + k.x, oy + k.y);
        // seg3:1432: Text bei Top + (Hoehe - 14) div 2 (am Fensterbild des Originals gemessen, 27.11.: + 5 lag 1 Pixel zu tief)
        DrawTextBox(fb, font, ox + k.x + (p ? 1 : 0), oy + k.y + (k.h - 14) / 2 + (p ? 1 : 0), k.w, 1, t, FONT_BLACK);
    };
    // oberer Teil in beiden Ansichten: Ein Spiel von, Name, Farbe, Schwierigkeitsgrad
    for (const Label& l : kLabels)
        if (!d.scenarioView || l.y < 220) label(l.x, l.y, l.w, l.align, data.texts[(size_t)l.line - 1], l.color);
    DrawTextInput(fb, font, d.name, ox, oy);                       // Namensfeld (seg3:172f)
    for (int k = 0; k < 8; k++)
        Blit(fb, s.color == k + 1 ? data.colorsPressed[k] : data.colors[k], 0, 0, 16, 16, ox + 0x4a + 20 * k, oy + 0xc2);
    for (int k = 0; k < (d.scenarioView ? 1 : 5); k++) {           // seg25:0aec
        Regler r = d.sliders[k];
        r.x = SL_X; r.y = kSliderY[k]; r.w = SL_W; r.h = SL_H; r.lo = 0; r.hi = kSliderMax[k];
        r.v = SliderValue(const_cast<StartSettings&>(s), k);
        DrawRegler(fb, r, ox, oy, data.left, data.leftPressed, data.right, data.rightPressed, data.thumb, data.panel);
    }
    if (!d.scenarioView) {
        for (int k = 0; k < 3; k++) {
            Blit(fb, s.islandForm == k ? data.radioPressed : data.radio, 0, 0, 16, 16, ox + 18, oy + kFormY[k]);
            // seg3:15ea: das gewaehlte Feld in der eigenen Schriftfarbe (+0x118) - im Startdialog weiss (am Fensterbild des
            // Originals gemessen, 27.11.: "Inselgruppe" weiss, die beiden anderen schwarz)
            label(18 + 32, kFormY[k], 118, 0, data.texts[(size_t)(7 + k) - 1], s.islandForm == k ? FONT_WHITE : FONT_BLACK);
        }
        label(304, 220, 16, 1, std::to_string(s.computers), FONT_BLACK);   // Zahl der Computergegner
        button(1, data.texts[23]);                                  // Szenarien
    } else if (data.extended) {
        for (int k = 0; k < EXT_FIELDS; k++) {                      // 1997: seg26:072c, drawn by seg3:2523
            const int fx = kExtX[k / 3], fy = kExtY[k % 3], fw = kExtW[k / 3], v = ExtScenario(k);
            const bool sel = s.scenario == v;
            Blit(fb, sel ? data.radio2Pressed : data.radio2, 0, 0, EXT_H, EXT_H, ox + fx, oy + fy);
            // seg3:2523: text at x + h + 5, y + (h - 12) / 2, width w - h - 3; selected in colour +0x118 (white)
            const std::string& name = v <= 6 ? data.scenarios[v - 1][0] : data.extScenarios[v - 8][0];
            DrawTextBox(fb, font, ox + fx + EXT_H + 5, oy + fy + (EXT_H - 12) / 2, fw - EXT_H - 3, 0, name,
                        sel ? FONT_WHITE : FONT_BLACK);
        }
        // description label (seg26:02a2): x 16, y 269, 468 x 30, centred, white (1996: y 260, 468 x 37)
        if (s.scenario >= 1 && s.scenario <= 6) label(16, 269, 468, 1, data.scenarios[s.scenario - 1][1], FONT_WHITE);
        else if (s.scenario >= 8 && s.scenario <= 13) label(16, 269, 468, 1, data.extScenarios[s.scenario - 8][1], FONT_WHITE);
        button(1, data.scenarios[6][0]);                            // Standardspiel (UPGRADE\SZENARIO.TXT line 13)
    } else {
        for (int k = 0; k < 6; k++) {                               // seg25:072c, Text bei x+32
            Blit(fb, s.scenario == k + 1 ? data.radioPressed : data.radio, 0, 0, 16, 16, ox + kScenarioX[k], oy + kScenarioY[k]);
            // gewaehltes Szenario weiss wie die Inselform (am Fensterbild des Originals gemessen, 02.12.: "Money-Maker"
            // bzw. nach Klick "Monopolus" weiss, die uebrigen schwarz)
            label(kScenarioX[k] + 32, kScenarioY[k], 130, 0, data.scenarios[k][0], s.scenario == k + 1 ? FONT_WHITE : FONT_BLACK);
        }
        if (s.scenario >= 1 && s.scenario <= 6)                    // Beschreibung (468 breit, y 260, x 16, weiss, mittig)
            label(16, 260, 468, 1, data.scenarios[s.scenario - 1][1], FONT_WHITE);
        button(1, data.scenarios[6][0]);                            // Standardspiel
    }
    button(2, data.texts[21]);                                      // Altes Spiel fortsetzen
    button(3, data.texts[2]);                                       // Start
}

}
