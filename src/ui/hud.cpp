#include "hud.h"
#include "../audio/audio.h"
#include "../data/files.h"
#include "../data/housedata.h"
#include <algorithm>

namespace ui {

// Lage der Leisten im Formular THauptschirm (y, Hoehe) nach DS:1572: Titel 0/16, Statuszeile 16/18, Werkzeugleiste 34/25
enum { TITLE_Y = 0, STATUS_Y = 16, BUTTONS_Y = 34, TEXT_Y = STATUS_Y + 1, ORIGINAL_W = 640, BUTTON_W = 25, WOOD_X = 570, WOOD_W = 1 };
// untere Leiste (DS:1572): Infofeld 0/463 219 breit (Bild 232 breit, vom Rollbalken ueberdeckt), Rollbalken ab x = 219,
// 16 hoch; darunter bleibt eine Zeile frei (BAR_H Pixel ueber der Unterkante HUD_BOTTOM)
enum { INFO_W = 219, BAR_H = 16 };

struct Rect { int x, y, w, h; bool Has(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; } };

// Werkzeugknoepfe: Gruppen zu je 25 Pixel, getrennt durch 13 Pixel breite Holzstege (in BUTTON.BMP Magenta)
static Rect ButtonRect(int n) {
    static const int groupStart[] = { 0, 88, 176, 264, 577, 615 }, groupCount[] = { 3, 3, 3, 12, 1, 1 };
    for (int g = 0; g < 6; g++) {
        if (n < groupCount[g]) return { groupStart[g] + n * BUTTON_W, BUTTONS_Y, BUTTON_W, HUD_HEIGHT - BUTTONS_Y };
        n -= groupCount[g];
    }
    return { 0, 0, 0, 0 };
}
static Rect ArrowRect(int a, int W, int H) {
    switch (a) {
        case 0: return { W - 16, HUD_HEIGHT, 16, 16 };            // Nord
        case 1: return { W - 16, H - HUD_BOTTOM - 16, 16, 16 };   // Sued
        case 2: return { INFO_W, H - HUD_BOTTOM, 16, 16 };        // West
        default: return { W - 32, H - HUD_BOTTOM, 16, 16 };       // Ost
    }
}
static Rect CornerRect(int W, int H) { return { W - 16, H - HUD_BOTTOM, 16, 16 }; }
// Marke eines Rollbalkens (seg5:0b38 senkrecht, seg5:12c0 waagerecht): Lage im Balken = (max * 16 + Wert * (B - 16)) / max
// mit B = Laenge des Balkens - 16 - 19. Ohne Balkenlage (freie Kamera des Ports) aus dem Anteil 0..1.
static int ThumbPos(int value, int max, int length, double part) {
    const int b = length - 0x10 - 0x13;
    if (value < 0) return 16 + (int)(std::max(0, b - 16) * part);
    return (max * 16 + std::max(0, std::min(max, value)) * (b - 16)) / max;
}
static int ThumbV(const HudState& st, int H) { return HUD_HEIGHT + ThumbPos(st.sbV, 0x1dc, H - HUD_BOTTOM - HUD_HEIGHT, st.scrollY); }
static int ThumbH(const HudState& st, int W) { return INFO_W + ThumbPos(st.sbH, 0x1e1, W - HUD_RIGHT - INFO_W, st.scrollX); }

static void BlitOpaque(render::Framebuffer& fb, const data::Atlas& a, int sx, int sy, int w, int h, int dx, int dy) {
    w = std::min(w, a.w - sx); h = std::min(h, a.h - sy);
    for (int y = 0; y < h; y++) {
        int ty = dy + y; if (ty < 0 || ty >= fb.h) continue;
        for (int x = 0; x < w; x++) {
            int tx = dx + x; if (tx < 0 || tx >= fb.w) continue;
            fb.px[(size_t)ty * fb.w + tx] = a.pal[a.idx[(size_t)(sy + y) * a.w + sx + x]];
        }
    }
}
// wie BlitOpaque, aber nur wo die Maske (eigenes Rechteck im selben Bild) Index 0 hat
static void BlitMasked(render::Framebuffer& fb, const data::Atlas& a, int sx, int sy, int w, int h, int mx, int my, int dx, int dy) {
    for (int y = 0; y < h; y++) {
        int ty = dy + y; if (ty < 0 || ty >= fb.h) continue;
        for (int x = 0; x < w; x++) {
            int tx = dx + x; if (tx < 0 || tx >= fb.w) continue;
            if (a.idx[(size_t)(my + y) * a.w + mx + x] != 0) continue;
            fb.px[(size_t)ty * fb.w + tx] = a.pal[a.idx[(size_t)(sy + y) * a.w + sx + x]];
        }
    }
}
// Leiste ueber die ganze Bildbreite: das Bild wird ab x0 wiederholt
static void TileRow(render::Framebuffer& fb, const data::Atlas& a, int x0, int y, int h) {
    for (int x = x0; x < fb.w; x += a.w) BlitOpaque(fb, a, 0, 0, a.w, h, x, y);
}

// Hilfsroutinen des Hauptschirms (seg5), im Port in UpdateHud/DrawHud enthalten:
//   seg5:0b38 Lage der Marke senkrecht, seg5:12c0 waagerecht; seg5:0bf4 / seg5:137c Marke zeichnen;
//   seg5:0c8b / seg5:1413 Marke loeschen (Draw ganz); seg5:0cf7 Rollschritt senkrecht, seg5:147f waagerecht.
Hud LoadHud() {                                                  // Hauptschirm FormShow seg5:2866: Bilder und Bauteile
    Hud h;
    h.title = data::LoadBmp("MENULEI3.BMP"); h.status = data::LoadBmp("STATUSLE.BMP");
    h.buttons = data::LoadBmp("BUTTOFF.BMP");        // Ruhezustand
    h.buttonsPressed = data::LoadBmp("BUTTON.BMP");  // gedrueckte Knoepfe, Magenta zwischen den Gruppen
    h.closeBox = data::LoadBmp("CLOSE.BMP"); h.minimizeBox = data::LoadBmp("MINIMIZE.BMP");
    h.closePressed = data::LoadBmp("CLOSEPRE.BMP"); h.minimizePressed = data::LoadBmp("MINIMIZP.BMP");   // seg5:2738/2763
    h.scrollH = data::LoadBmp("SCROWEOS.BMP"); h.scrollV = data::LoadBmp("SCRONOSU.BMP");
    h.arrowN = data::LoadBmp("SCRBUTNO.BMP"); h.arrowS = data::LoadBmp("SCRBUTSU.BMP");
    h.arrowW = data::LoadBmp("SCRBUTWE.BMP"); h.arrowE = data::LoadBmp("SCRBUTOS.BMP");
    h.thumbs = data::LoadBmp("SCROLL1.BMP"); h.infoBar = data::LoadBmp("INFOLEI.BMP");
    h.corner = data::LoadBmp("KOMPKN.BMP"); h.cornerPressed = data::LoadBmp("KOMPKNPR.BMP");
    h.helpBox = data::LoadBmp("HELP.BMP");
    h.font = LoadFont();
    for (const std::string& l : data::ReadTextLines("TEXTE\\MONATE.TXT")) if (!l.empty()) h.months.push_back(l);
    std::vector<std::string> other = data::ReadTextLines(data::OtherTextsPath());
    for (size_t i = 0; i < other.size(); i++)
        if (other[i].find("ButtontoTextHilfetexte") != std::string::npos) {
            for (size_t k = 1; k <= TOOL_BUTTONS && i + k < other.size(); k++) h.buttonHelp.push_back(other[i + k]);
            break;
        }
    for (size_t i = 0; i < other.size(); i++)
        if (other[i].find("___Buttonhilfe") != std::string::npos) {
            for (size_t k = 1; k <= 11 && i + k < other.size(); k++) h.panelHelp.push_back(other[i + k]);
            break;
        }
    return h;
}

std::string FormatMoney(long long v) {
    bool neg = v < 0; unsigned long long u = neg ? (unsigned long long)(-v) : (unsigned long long)v;
    std::string digits = std::to_string(u), out;
    for (size_t i = 0; i < digits.size(); i++) {
        if (i && (digits.size() - i) % 3 == 0) out.push_back('.');
        out.push_back(digits[i]);
    }
    return (neg ? "-" : "") + out + " DM";
}

HudEvents UpdateHud(HudState& st, int W, int H, int mx, int my, bool down, bool pressed, bool released, double dt) {
    HudEvents ev;
    ev.mouseOverFrame = my < HUD_HEIGHT || my >= H - HUD_BOTTOM || mx >= W - HUD_RIGHT;
    st.hoverButton = -1;
    for (int n = 0; n < TOOL_BUTTONS; n++) if (ButtonRect(n).Has(mx, my)) st.hoverButton = n;
    if (st.hoverButton == st.lockedButton) st.hoverButton = -1;      // 1997 seg4:363c: 0x17 = no button (no click, no help)
    int arrow = -1;
    for (int a = 0; a < 4; a++) if (ArrowRect(a, W, H).Has(mx, my)) arrow = a;
    bool onCorner = CornerRect(W, H).Has(mx, my);

    // Titelzeile: CloseBild links, Kleinbild rechts, je 16 x 16 (Knopfkomponente seg25:083b mit Ton 8 beim Druck,
    // 0x0A beim Loslassen ueber dem Feld, seg3:14c1/14f7; Aktion ueber VMT+8: seg5:0480 / seg5:049e).
    // Ereignisse: CloseBildMouseDown seg5:324c, CloseBildMouseUp seg5:3286, KleinbildMouseDown seg5:32c0,
    // KleinbildMouseUp seg5:32fa; Eckknopf eckimageMouseDown seg5:3214 (Umschalter seg25:0797, Aktion seg5:0456).
    // Werkzeugknoepfe: ButtonImageClick seg5:1946 -> seg3:2c20; ButtonImageMouseMove seg5:1952 merkt die Maus
    // (DS:7044/7046) und zeigt den Hilfetext (seg4:399a) - im Port hoverButton/buttonHelp.
    const int box = my >= TITLE_Y && my < TITLE_Y + 16 ? (mx >= 0 && mx < 16 ? 1 : mx >= W - 16 && mx < W ? 2 : 0) : 0;
    if (pressed) {
        st.pressedButton = st.hoverButton; st.pressedArrow = arrow; st.cornerPressed = onCorner; st.titleBox = box;
        if (box) audio::Sound(audio::SND_BUTTON_HI);
        if (onCorner) { ev.cornerClicked = true; audio::Sound(audio::SND_BUTTON_MI); }   // Umschalter: beim Druck, Ton 9 (seg3:1715)
    }
    if (released) {
        if (st.pressedButton >= 0 && st.pressedButton == st.hoverButton) ev.buttonClicked = st.pressedButton;
        if (st.titleBox && st.titleBox == box) {
            audio::Sound(audio::SND_BUTTON_LO);
            if (box == 1) ev.closeClicked = true; else ev.minimizeClicked = true;
        }
        st.pressedButton = -1; st.pressedArrow = -1; st.cornerPressed = false; st.titleBox = 0;
    }
    if (!down && !released) { st.pressedButton = -1; st.pressedArrow = -1; st.cornerPressed = false; st.titleBox = 0; }
    // Rollbalken des Hauptschirms: NSScrollbildMouseDown seg5:0d92, Move seg5:0fa2, Up seg5:10b6 (Pfeilbild zurueck,
    // Zeitgeber aus); WOScrollbildMouseDown seg5:151a, Move seg5:172a, Up seg5:181f. Pfeil = 1 Schritt (Haupt+0x40A bzw. +0x408, seg5:0cf7 -> seg5:07dc), Bahn vor/hinter der
    // Marke = 16 Schritte, wiederholt im AnimationsTimer (100 ms, Tag Haupt+0x190 = Art); Druck auf die Marke zieht sie.
    // Ein Schritt ist im Bild 16 Pixel senkrecht bzw. 32 Pixel waagerecht. Marke senkrecht 16 x 20, waagerecht 20 x 16.
    const int vTop = HUD_HEIGHT + 16, vBot = H - HUD_BOTTOM - 16, hLeft = INFO_W + 16, hRight = W - 32;
    const int trackV = vBot - vTop - 20, trackH = hRight - hLeft - 20;
    const int tV = ThumbV(st, H), tH = ThumbH(st, W);
    auto stepOf = [](int mode, int& sx, int& sy) {
        static const int d[9][2] = { { 0, 0 }, { 0, -1 }, { 0, -16 }, { 0, 16 }, { 0, 1 }, { -1, 0 }, { -16, 0 }, { 16, 0 }, { 1, 0 } };
        sx += d[mode][0]; sy += d[mode][1];
    };
    if (pressed) {
        int mode = 0;
        if (arrow == 0) mode = 1; else if (arrow == 1) mode = 4; else if (arrow == 2) mode = 5; else if (arrow == 3) mode = 8;
        else if (mx >= W - 16 && mx < W && my >= vTop && my < vBot) {
            if (my < tV) mode = 2; else if (my > tV + 15) mode = 3; else { st.dragThumb = 1; st.grab = my - tV; }
        } else if (my >= H - HUD_BOTTOM && my < H - HUD_BOTTOM + BAR_H && mx >= hLeft && mx < hRight) {
            if (mx < tH) mode = 6; else if (mx > tH + 15) mode = 7; else { st.dragThumb = 2; st.grab = mx - tH; }
        }
        if (mode) { st.scrollMode = mode; st.scrollTime = 0; stepOf(mode, ev.scrollDX, ev.scrollDY); }
    }
    if (down && st.scrollMode) {
        st.scrollTime += dt;
        while (st.scrollTime >= 0.1) { st.scrollTime -= 0.1; stepOf(st.scrollMode, ev.scrollDX, ev.scrollDY); }
    }
    if (down && st.dragThumb == 1 && trackV > 0) ev.thumbY = std::max(0.0, std::min(1.0, (my - st.grab - vTop) / (double)trackV));
    if (down && st.dragThumb == 2 && trackH > 0) ev.thumbX = std::max(0.0, std::min(1.0, (mx - st.grab - hLeft) / (double)trackH));
    if (!down) { st.scrollMode = 0; st.dragThumb = 0; }
    return ev;
}

void DrawHud(render::Framebuffer& fb, const Hud& hud, const HudState& st, const save::SaveGame& game) {
    const int W = fb.w, H = fb.h;
    // Titelzeile: Schliessfeld, gekachelte Leiste, Verkleinern-Feld
    TileRow(fb, hud.title, 16, TITLE_Y, 16);
    BlitOpaque(fb, st.titleBox == 1 ? hud.closePressed : hud.closeBox, 0, 0, 16, 16, 0, TITLE_Y);
    BlitOpaque(fb, st.titleBox == 2 ? hud.minimizePressed : hud.minimizeBox, 0, 0, 16, 16, W - 16, TITLE_Y);
    for (int x = 0; x < W; x++) fb.px[(size_t)16 * W + x] = 0;               // Trennzeile zwischen Titel und Status
    const std::string caption = "HOLIDAY ISLAND";
    DrawText(fb, hud.font, (W - TextWidth(hud.font, caption)) / 2, TITLE_Y + 1, caption, FONT_YELLOW);
    TileRow(fb, hud.status, 0, STATUS_Y, 18);
    // Knopfleiste: im Original ein 640 breites Bild (ButtonImage, seg11:0074 blittet BUTTOFF.BMP einmal); das
    // Hauptfenster ist dort immer 640 x 480. Bei breiterer Ansicht des Ports fuellt der Holzsteg zwischen den
    // Gruppen den Rest: seine Mittelspalte (BUTTOFF x 570) wird in die Breite gezogen.
    BlitOpaque(fb, hud.buttons, 0, 0, std::min((int)ORIGINAL_W, hud.buttons.w), HUD_HEIGHT - BUTTONS_Y, 0, BUTTONS_Y);
    for (int x = ORIGINAL_W; x < W; x += WOOD_W)
        BlitOpaque(fb, hud.buttons, WOOD_X, 0, std::min((int)WOOD_W, W - x), HUD_HEIGHT - BUTTONS_Y, x, BUTTONS_Y);
    // seg3:2b3b: ganze Leiste neu (seg11:0074 mit 0x17), dann seg3:2af5: eingerastete Knoepfe aus dem gedrueckten Bild
    // (seg11:0002: 25 x 25 bei x = DS:12C0[n], y 0)
    for (int n : { st.activeButton, st.windowButton, st.windowButton2, st.pressedButton == st.hoverButton ? st.pressedButton : -1 }) {
        if (n < 0) continue;
        Rect r = ButtonRect(n);
        BlitOpaque(fb, hud.buttonsPressed, r.x, 0, r.w, r.h, r.x, r.y);
    }

    // Geld: DS:6F30 = acht Longints, Kontostand je Spieler in Einheiten von 10 DM. Angezeigt wird Spieler 1.
    const save::Bytes& money = game.Ds(0x6f30);
    if (money.size() >= 4) {
        int32_t tens = (int32_t)(money[0] | money[1] << 8 | money[2] << 16 | (uint32_t)money[3] << 24);
        std::string t = FormatMoney((long long)tens * 10);
        // seg7:2211 (aus seg16:01e7): Streifen x 0..0x98 aus DS:600E zurueck (seg7:213f), Text rechtsbuendig in 0x78
        // Pixeln ab x 4; beginnt er mit '-', Schriftzeile 0x0B statt 0x0A
        DrawText(fb, hud.font, 124 - TextWidth(hud.font, t), TEXT_Y, t, !t.empty() && t[0] == '-' ? FONT_MESSAGE : FONT_WHITE);
    }
    if (game.raw4.size() == 4) {                                            // Tag, Monat, Jahr (Word)
        int day = game.raw4[0], month = game.raw4[1], year = game.raw4[2] | game.raw4[3] << 8;
        std::string m = (month >= 1 && (size_t)month <= hud.months.size()) ? hud.months[(size_t)month - 1] : "?";
        std::string t = std::to_string(day) + ". " + m + " " + std::to_string(year);
        DrawText(fb, hud.font, std::max((int)ORIGINAL_W, W) - 8 - TextWidth(hud.font, t), TEXT_Y, t, FONT_WHITE);
    }

    // Anordnung: seg5:1ce9 legt den Hauptschirm (DS:1578 x DS:157A) mittig auf den Bildschirm und setzt jedes Teil aus
    // der Tabelle DS:1572 (Lage, Groesse, sichtbar; seg5:1c79); die Rollbalken bekommen dabei Lage und Bild aus DS:601A
    // bzw. DS:601E (seg5:0a55 / seg5:11dd). Der Port ordnet die Teile hier nach der Bildgroesse.
    // Marken der Rollbalken nach Szenariostart (seg3:26ea -> seg5:067c: seg5:0c8b, seg5:1413) wie nach jedem Rollen.
    // senkrechter Rollbalken: Pfeile aus den Bildenden, Mittelstueck wiederholt
    // SCRONOSU.BMP ist 16 x 405, SCROWEOS.BMP 408 x 16; das Original zeigt davon 404 Zeilen bzw. 405 Spalten (DS:1572),
    // die letzte Zeile bzw. die letzten drei Spalten (schwarz) bleiben abgeschnitten
    const data::Atlas& v = hud.scrollV; int vTop = HUD_HEIGHT, vBottom = H - HUD_BOTTOM;
    const int vh = v.h - 1;
    for (int y = vTop + 16; y < vBottom - 16; y += vh - 32) BlitOpaque(fb, v, 0, 16, 16, std::min(vh - 32, vBottom - 16 - y), W - 16, y);
    BlitOpaque(fb, v, 0, 0, 16, 16, W - 16, vTop);
    BlitOpaque(fb, v, 0, vh - 16, 16, 16, W - 16, vBottom - 16);
    // untere Leiste: Infofeld, waagerechter Rollbalken, Eckknopf; die Zeile darunter gehoert nicht zum Formular
    const int barY = H - HUD_BOTTOM;
    for (int y = barY + BAR_H; y < H; y++) std::fill(fb.px.begin() + (size_t)y * W, fb.px.begin() + (size_t)(y + 1) * W, 0u);
    int hLeft = INFO_W, hRight = W - 16;
    for (int x = 0; x < hLeft; x += hud.infoBar.w) BlitOpaque(fb, hud.infoBar, 0, 0, std::min(hud.infoBar.w, hLeft - x), 16, x, barY);
    const data::Atlas& hz = hud.scrollH;
    const int hw = hz.w - 3;
    for (int x = hLeft + 16; x < hRight - 16; x += hw - 32) BlitOpaque(fb, hz, 16, 0, std::min(hw - 32, hRight - 16 - x), 16, x, barY);
    BlitOpaque(fb, hz, 0, 0, 16, 16, hLeft, barY);
    BlitOpaque(fb, hz, hw - 16, 0, 16, 16, hRight - 16, barY);
    BlitOpaque(fb, st.cornerOn ? hud.cornerPressed : hud.corner, 0, 0, 16, 16, W - 16, barY);
    // gedrueckte Pfeile
    const data::Atlas* arrows[4] = { &hud.arrowN, &hud.arrowS, &hud.arrowW, &hud.arrowE };
    if (st.pressedArrow >= 0) { Rect r = ArrowRect(st.pressedArrow, W, H); BlitOpaque(fb, *arrows[st.pressedArrow], 0, 0, 16, 16, r.x, r.y); }
    // Marken: SCROLL1.BMP enthaelt die waagerechte (20 x 16) und die senkrechte (16 x 20) Marke samt Maske
    BlitMasked(fb, hud.thumbs, 16, 16, 16, 20, 0, 16, W - 16, ThumbV(st, H));
    BlitMasked(fb, hud.thumbs, 20, 0, 20, 16, 0, 0, ThumbH(st, W), barY);

    // Meldung (seg7:22de): INFOLEI.BMP neu (seg7:21a8: Spalten x..x+w aus DS:6012 ins Bild Hauptschirm+0x198),
    // Text mittig in 200 Pixeln ab x=2, Schriftzeile 11
    if (!st.message.empty()) {
        BlitOpaque(fb, hud.infoBar, 0, 0, std::min(hud.infoBar.w, (int)INFO_W), 16, 0, barY);
        DrawTextBox(fb, hud.font, 2, barY, 200, 1, st.message, FONT_MESSAGE);
    }
}

// THelpform (seg9:3d02): 150 x 16, Grundbild HELP.BMP; zeigen seg9:3dc7: Text mittig in 150 Pixeln bei y 1, Schriftzeile 9,
// Left = min(x, Bildschirmbreite - 150), Top = min(y, Bildschirmhoehe - 16), Hoehe 16, nach vorn; verbergen seg9:3ead
// (Hoehe 0). Gerufen aus dem Takt seg5:1e9b, nur bei "Buttonhilfe" (DS:0060).
int ToolButtonLeft(int n) { return ButtonRect(n).x; }

int ToolButtonAtX(int x) {
    for (int n = 0; n < TOOL_BUTTONS; n++) { const Rect r = ButtonRect(n); if (x >= r.x && x < r.x + r.w) return n; }
    return -1;
}

HelpBox HelpRect(const render::Framebuffer& fb, const HudState& st) {
    const int x = std::max(0, std::min(st.helpX, fb.w - 0x96)), y = std::max(0, std::min(st.helpY, fb.h - 0x10));
    return { x, y, 0x96, 16 };
}

void DrawHelp(render::Framebuffer& fb, const Hud& hud, const HudState& st) {
    if (st.help.empty()) return;
    const int x = std::max(0, std::min(st.helpX, fb.w - 0x96)), y = std::max(0, std::min(st.helpY, fb.h - 0x10));
    BlitOpaque(fb, hud.helpBox, 0, 0, std::min(hud.helpBox.w, 0x96), 16, x, y);
    DrawTextBox(fb, hud.font, x, y + 1, 0x96, 1, st.help, FONT_BLACK);
}

}
