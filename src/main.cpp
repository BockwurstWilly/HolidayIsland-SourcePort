// Holiday Island (Sunflowers 1996) - Source Port. Hauptprogramm: verbindet die Module.
#include <SDL3/SDL_main.h>

#include "config.h"
#include "data/files.h"
#include "data/gamedata.h"
#include "game/build.h"
#include "game/clock.h"
#include "game/sim.h"
#include "platform/platform.h"
#include "render/maprender.h"
#include "render/sprite_draw.h"
#include "save/mapfile.h"
#include "ui/baumenue.h"
#include "ui/hud.h"
#include "ui/geldmenue.h"
#include "ui/gebaeude.h"
#include "ui/infobox.h"
#include "ui/startdialog.h"
#include "ui/dateimenue.h"
#include "ui/meldung.h"
#include "ui/ende.h"
#include "ui/laden.h"
#include "ui/sabotage.h"
#include "ui/bestenliste.h"
#include "ui/info.h"
#include "ui/auktion.h"
#include "game/auction.h"
#include "game/sabotage.h"
#include "fixes/fixes.h"
#include "game/newisland.h"
#include "game/road.h"
#include "game/demolish.h"
#include "game/terrain.h"
#include "game/sprites.h"
#include "ui/optionen.h"
#include "ui/uebersicht.h"
#include "ui/fensterlage.h"
#include "ui/kompass.h"
#include "ui/pause.h"
#include "ui/werkzeugmarken.h"
#include "audio/audio.h"
#include "audio/audio_sdl.h"
#include "video/vorspann.h"
#include "video/fernseher.h"
#include "video/schluss.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

struct View {                 // was gerade zu sehen ist
    render::Framebuffer fb;
    int scale = 1, winW = 0, winH = 0;
    double camX = 0, camY = 0;            // Welt-Pixel der linken oberen Ecke
    int rot = 0;                          // Blickrichtung 0..3

    // Karte drehen; die Kartenzelle in der Bildmitte bleibt in der Bildmitte
    void Rotate(int steps) {
        double cx = camX + fb.w / 2.0, cy = camY + fb.h / 2.0;
        int I = (int)std::lround((cx / render::HALF_W + cy / render::HALF_H) / 2);
        int J = (int)std::lround((cy / render::HALF_H - cx / render::HALF_W) / 2);
        int i, j; render::ViewToMap(rot, I, J, i, j);
        rot = (rot + steps) & 3;
        CenterOnMapCell(i, j);
    }
    // seg5:0787: Hauptansicht auf eine Zelle legen (Ursprung = Zelle - 10, dann seg5:074d/05a7)
    void CenterOnMapCell(int i, int j) { int I, J; render::MapToView(rot, i, j, I, J); CenterOn(I, J); }

    void SetScale(int s) {                // Bildmitte bleibt stehen
        s = std::max(1, std::min(8, s));
        double cx = camX + fb.w / 2.0, cy = camY + fb.h / 2.0;
        scale = s; fb.Resize(winW / s, winH / s);
        camX = cx - fb.w / 2.0; camY = cy - fb.h / 2.0;
    }
    void CenterOn(int i, int j) {
        camX = render::CellWorldX(i, j) - fb.w / 2.0; camY = render::CellWorldY(i, j) - fb.h / 2.0;
    }
    // Lage des Ausschnitts 0..1 innerhalb der Grenzen aus Clamp(), fuer die Rollbalken-Marken
    double ScrollX() const { const double n = save::MAPN; double lo = -n * render::HALF_W - 200, hi = n * render::HALF_W + 200 - fb.w; return hi > lo ? std::max(0.0, std::min(1.0, (camX - lo) / (hi - lo))) : 0.5; }
    double ScrollY() const { const double n = save::MAPN; double lo = -200, hi = 2 * n * render::HALF_H + 200 - fb.h; return hi > lo ? std::max(0.0, std::min(1.0, (camY - lo) / (hi - lo))) : 0.5; }
    void SetScrollX(double f) { const double n = save::MAPN; double lo = -n * render::HALF_W - 200, hi = n * render::HALF_W + 200 - fb.w; camX = lo + f * (hi - lo); }
    void SetScrollY(double f) { const double n = save::MAPN; double lo = -200, hi = 2 * n * render::HALF_H + 200 - fb.h; camY = lo + f * (hi - lo); }
    void Clamp() {
        const double n = save::MAPN;
        camX = std::max(-n * render::HALF_W - 200, std::min(n * render::HALF_W + 200 - fb.w, camX));
        camY = std::max(-200.0, std::min(2 * n * render::HALF_H + 200 - fb.h, camY));
    }
};

// Das Original fuehrt den Ausschnitt in Hauptschirm+0x408/+0x40A und leitet die Ursprungszelle DS:5530/5532 und die
// halbe Spalte DS:5534 daraus ab (seg5:05a7 -> 0697; nach einem Drehen, DS:133E = 1, seg5:06f1 mit je +1 im Zaehler - der Port dreht ueber View::Rotate). Umgekehrt (seg5:074d) gilt
// +0x408 = x0 + 250 - y0, +0x40A = x0 + y0; der Hin- und Rueckweg ist nicht verlustfrei (x0 wird um 1 kleiner).
void OriginFromMain(int m408, int m40a, int& x0, int& y0, int& half) {          // seg5:0697
    y0 = (m40a + 1000 - m408) / 2 + 0x7d - 0x1f4;
    x0 = (m408 + 1000 + m40a + 1) / 2 - 0x7e - 0x1f4;
    half = (m408 + 250 + m40a) % 2;
}
// Lage der linken oberen Ecke des Kartenausschnitts in der Uebersichtskarte (1002 x 502, Zelle (i,j) bei
// x = 2(i-j+250), y = i+j): Original 2 * Hauptschirm+0x408 - 1 und +0x40A (seg24:4079, Rahmen seg24:1349).
// Der Port rechnet aus der Kamera die Ursprungszelle (Umkehrung von PlaceStartView, Richtung 0) und daraus die
// Werte, die seg5:0697 auf diese Zelle fuehren: +0x408 = x0 - y0 + 251 - halb, +0x40A = x0 + y0 + 1.
// Die Richtungen 1..3 rechnen ueber dieselbe Ecke und sind nicht am Original geprueft.
void OverviewPos(const View& v, int& x, int& y) {
    const int b = (int)std::floor((v.camY + ui::HUD_HEIGHT - render::HALF_H) / 16.0);   // I + J
    const int a = (int)std::floor(v.camX / 32.0);                                         // I - J - halb
    const int half = (a - b) & 1, d = a + half;
    const int I = (b + d) / 2, J = (b - d) / 2;
    int i, j; render::ViewToMap(v.rot, I, J, i, j);
    const int m408 = i - j + 251 - half, m40a = i + j + 1;
    x = 2 * m408 - 1; y = m40a;
}

// Fensterlagen aus dem Spielstand (seg3:08d7) fuer die Fenster mit Gegenstueck im Port: Geldmenue und
// Uebersichtskarte. Schalter fenster_im_bild: ganz ins Bild holen (das Original begrenzt nur nach rechts/unten).
bool SavedWindow(const save::SaveGame& g, int form, int w, int h, int ww, int hh, int& l, int& t) {
    if (!ui::SavedWindowPos(g, form, w, h, l, t)) return false;
    if (fixes::Enabled("fenster_im_bild")) { l = std::max(0, std::min(l, w - ww)); t = std::max(0, std::min(t, h - hh)); }
    return true;
}
void ApplySavedGeld(const save::SaveGame& g, int w, int h, const ui::GeldmenueData& gd, ui::Geldmenue& money) {
    int l, t;
    if (SavedWindow(g, ui::FORM_GELDMENUE, w, h, gd.rects[0].x2 + 1, gd.rects[0].y2 + 1, l, t)) {
        money.left = l; money.top = t; money.placed = true;
    }
}
void ApplySavedUebersicht(const save::SaveGame& g, int w, int h, const ui::UebersichtData& ud, ui::Uebersicht& overview) {
    const ui::UebersichtData::Rect& r = ud.lage[overview.size][0];
    int l, t;
    if (SavedWindow(g, ui::FORM_UEBERSICHT, w, h, r.W(), r.H(), l, t)) { overview.left = l; overview.top = t; }
}

// Startansicht. Ohne Vorgabe: die im Spielstand gespeicherte Ansicht des Originals.
//   DS:007C Blickrichtung, DS:5530/5532 Ursprungszelle des Ausschnitts, DS:5534 halbe Spalte Versatz.
// Der Port legt den Ausschnitt des Originals (640 breit) in seine linke obere Bildecke.
// Geprueft ist nur Richtung 0 (und dort liegt das Original nach dem Laden eine Zelle daneben, siehe NOTES).
// Kamera so legen, dass die Ursprungszelle (x0,y0) mit halber Spalte (0 oder HALF_W) wie im Original sitzt
void SetViewOrigin(int rot, int x0, int y0, int half, double& camX, double& camY) {
    int I, J; render::MapToView(rot, x0, y0, I, J);
    int cx = render::CellWorldX(I, J), top = render::CellWorldY(I, J);
    // Lage der Ursprungszelle im Ausschnitt je Blickrichtung (seg18:30ba): Spalte*64, Zeile*16.
    //   Richtung 0: Spalte 0,  Zeile 0;  halbe Spalte verschiebt waagerecht um +32
    //   Richtung 1: Spalte 0,  Zeile 19; halbe Spalte verschiebt senkrecht (16 weniger)
    //   Richtung 2: Spalte 10, Zeile 26; halbe Spalte verschiebt waagerecht um -32
    //   Richtung 3: Spalte 13, Zeile 0;  halbe Spalte verschiebt senkrecht um +16
    // Die Kachel liegt 16 Pixel ueber der Zeilenlinie; der Kartenausschnitt beginnt unter den Leisten.
    int half16 = half / 2;
    switch (rot) {
        case 0:  camX = cx - half;            camY = top + render::HALF_H; break;
        case 1:  camX = cx;                   camY = top - 19 * 16 + half16; break;
        case 2:  camX = cx - 10 * 64 + half;  camY = top + render::HALF_H - 26 * 16; break;
        default: camX = cx - 13 * 64;         camY = top + render::HALF_H - half16; break;
    }
    camY -= ui::HUD_HEIGHT;
}
void SetViewOrigin(View& v, int x0, int y0, int half) { SetViewOrigin(v.rot, x0, y0, half, v.camX, v.camY); }

// Zelle unter dem Pufferpunkt (mx,my) wie seg4:39c2 (render::PickCellSeg4) aus dem gespeicherten Ausschnitt
// DS:5530/5532/5534. Liegt die Kamera zwischen den Rasterstellen des Originals (pixelweises Rollen, Port-Zugabe) oder
// ist der Ausschnitt noch nicht nachgefuehrt, wird der Unterschied zur Kamera dazugerechnet; bei anderer Blickrichtung
// als DS:007C gilt die alte Maskensuche render::PickCell.
bool PickAt(const View& v, const data::GameData& gd, const save::MapFile& map, int mx, int my, int& ci, int& cj) {
    if ((map.game.U8(0x007c) & 3) != (v.rot & 3))
        return render::PickCell(gd, map, (int)std::floor(v.camX), (int)std::floor(v.camY), v.rot, mx, my, ci, cj);
    const save::Bytes& o = map.game.Ds(0x5530);
    const int x0 = (int16_t)(o[0] | o[1] << 8), y0 = (int16_t)(o[2] | o[3] << 8);
    double gx = 0, gy = 0;
    SetViewOrigin(v.rot, x0, y0, map.game.U16(0x5534) ? render::HALF_W : 0, gx, gy);
    const int dx = (int)std::floor(v.camX) - (int)std::floor(gx), dy = (int)std::floor(v.camY) - (int)std::floor(gy);
    // Hauptbild (+0x184) liegt bei y = 59 = HUD_HEIGHT, unter der Knopfleiste (ButtonImage Top 34 + Hoehe 25); Breite 624
    // und Hoehe 404 wie in der Tabelle DS:1572. Gemessen an 38 Werkzeugmarken aus neun Gleichschritt-Laeufen: nur
    // Versatz (0, -59) trifft alle. (Bis 26.11. zeichnete der Port Leisten und Karte eine Zeile zu tief.)
    const int imgW = v.fb.w - ui::HUD_RIGHT, imgH = v.fb.h - ui::HUD_HEIGHT - ui::HUD_BOTTOM;
    return render::PickCellSeg4(gd, map, mx + dx, my - ui::HUD_HEIGHT + dy, imgW, imgH, ci, cj);
}

// Umkehrung von SetViewOrigin: Ursprungszelle und halbe Spalte zur Kamera. Das Original fuehrt sie bei jeder
// Aenderung des Ausschnitts nach (seg5:0697 -> DS:5530/5532/5534, Drehen schreibt DS:007C, seg3:2563); die Sprites
// lesen sie (Sichtpruefung seg11:245b, sichtbare Gebaeude seg19:2373). Richtungen 1..3 nicht am Original geprueft.
void ViewToSave(const View& v, save::SaveGame& g) {
    const int cx0 = (int)std::floor(v.camX), cy0 = (int)std::floor(v.camY) + ui::HUD_HEIGHT;
    auto fdiv = [](int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); };
    int x0 = 0, y0 = 0, flag = 0;
    for (int h : { 0, (int)render::HALF_W }) {
        int cx, top;
        switch (v.rot & 3) {
            case 0:  cx = cx0 + h;           top = cy0 - render::HALF_H; break;
            case 1:  cx = cx0;               top = cy0 + 19 * 16 - h / 2; break;
            case 2:  cx = cx0 + 10 * 64 - h; top = cy0 - render::HALF_H + 26 * 16; break;
            default: cx = cx0 + 13 * 64;     top = cy0 - render::HALF_H + h / 2; break;
        }
        const int a = fdiv(cx, render::HALF_W), bb = fdiv(top, render::HALF_H);
        if ((a + bb) & 1) continue;
        int i, j; render::ViewToMap(v.rot & 3, (a + bb) / 2, (bb - a) / 2, i, j);
        x0 = i; y0 = j; flag = h ? 1 : 0;
        break;
    }
    save::Bytes& o = g.Ds(0x5530);
    if (o.size() >= 4) { o[0] = (uint8_t)x0; o[1] = (uint8_t)(x0 >> 8); o[2] = (uint8_t)y0; o[3] = (uint8_t)(y0 >> 8); }
    save::Bytes& hf = g.Ds(0x5534);
    if (hf.size() >= 2) { hf[0] = (uint8_t)flag; hf[1] = 0; }
    save::Bytes& r = g.Ds(0x007c);
    if (!r.empty()) r[0] = (uint8_t)(v.rot & 3);
}

// Nach dem Laden (seg3:279c/28da -> seg5:074d -> seg5:0697) schreibt das Original den Ausschnitt neu nach
// DS:5530/5532/5534: x0 eine Spalte zurueck, halbe Spalte 0 (wie PlaceStartView rechnet). Sichtpruefung (seg11:245b) und
// Sprite-Lagen (seg18:30ba) lesen diese Werte; am Original gelesen (Gleichschritt 4_20: Datei 114/128/1, Original 113/128/0).
// Hauptschirm+0x408/+0x40A, wie das Original sie fuehrt (der Ursprung DS:5530..5534 wird daraus abgeleitet und ist
// nicht verlustfrei umkehrbar). Gueltig, solange die Kamera dort steht, wo sie beim letzten Setzen lag; die freie
// Kamera des Ports (Ziehen, Randrollen, Marke) faellt auf die Umkehrung von seg5:0697 zurueck (ScrollView).
// sbV/sbH: Lagen der Rollbalken (Hauptschirm+0x1C0 senkrecht, +0x1C6 waagerecht). seg5:05a7 setzt sie aus +0x408/+0x40A
// (nach Laden, Drehen, Sprung in der Uebersicht), seg5:07dc (Rechtsklick) laesst sie stehen; die Pfeile rechnen ihren
// Schritt aus ihnen (seg5:0cf7 / 147f).
struct MainPos { bool valid = false; int m408 = 0, m40a = 0; double camX = 0, camY = 0; int rot = 0; int sbV = 0, sbH = 0; bool sbValid = false;
                 bool rotated = false;   // DS:133E: nach dem Drehen (seg3:2571) bis seg11:0144 (in seg5:07dc) zuruecksetzt
                 bool forceView = false; };   // seg5:07dc lief: 6c8b und 7fb1 auch ohne Rollweg
MainPos gMain;
void NoteMain(const View& v, int m408, int m40a) {
    gMain.valid = true; gMain.m408 = m408; gMain.m40a = m40a; gMain.camX = v.camX; gMain.camY = v.camY; gMain.rot = v.rot;
}
void SyncBars(int rot) {                                 // seg5:05db ff. (Bereiche 0..0x1DC senkrecht, 0..0x1E1 waagerecht)
    const int a = gMain.m408, b = gMain.m40a;
    switch (rot & 3) {
        case 0:  gMain.sbV = b;         gMain.sbH = a;         break;
        case 1:  gMain.sbV = 0x1dc - a; gMain.sbH = b;         break;
        case 2:  gMain.sbV = 0x1dc - b; gMain.sbH = 0x1e1 - a; break;
        default: gMain.sbV = a;         gMain.sbH = 0x1e1 - b; break;
    }
    gMain.sbValid = true;
}
bool MainValid(const View& v) { return gMain.valid && gMain.camX == v.camX && gMain.camY == v.camY && gMain.rot == v.rot; }
// Lage der Hauptansicht fuer die Uebersichtskarte (seg24:4079 Ausschnitt beim Oeffnen, Rahmen): aus Hauptschirm+0x408/
// +0x40A, solange die Kamera dort steht; sonst (freie Kamera des Ports) aus der Kamera geschaetzt
void OverviewPosMain(const View& v, int& x, int& y) {
    if (MainValid(v)) { x = 2 * gMain.m408 - 1; y = gMain.m40a; } else OverviewPos(v, x, y);
}

void OriginAfterLoad(save::SaveGame& g, int* m408 = nullptr, int* m40a = nullptr) {
    save::Bytes& o = g.Ds(0x5530);
    save::Bytes& hf = g.Ds(0x5534);
    if (o.size() < 4 || hf.size() < 2) return;
    int x0 = (int16_t)(o[0] | o[1] << 8), y0 = (int16_t)(o[2] | o[3] << 8), h = 0;
    if (m408) *m408 = x0 + 250 - y0;                     // seg5:074d
    if (m40a) *m40a = x0 + y0;
    OriginFromMain(x0 + 250 - y0, x0 + y0, x0, y0, h);
    o[0] = (uint8_t)x0; o[1] = (uint8_t)(x0 >> 8); o[2] = (uint8_t)y0; o[3] = (uint8_t)(y0 >> 8);
    hf[0] = (uint8_t)h; hf[1] = 0;
}

// Drehen wie seg3:254d: seg5:074d bildet aus dem Ursprung DS:5530/5532 +0x408 = x0 + 250 - y0, +0x40A = x0 + y0,
// DS:133E = 1 und seg5:05a7 -> 06f1 rechnet zurueck: dieselbe Ursprungszelle, halbe Spalte 0, gelegt in der neuen
// Richtung (die Bildmitte bleibt also nicht stehen). Danach seg18:7fb1 ueber den Ausschnittwechsel in der Hauptschleife.
void RotateView(View& v, save::SaveGame& g, int steps) {
    ViewToSave(v, g);                                    // Ursprung der aktuellen Kamera
    const save::Bytes& o = g.Ds(0x5530);
    const int x0 = (int16_t)(o[0] | o[1] << 8), y0 = (int16_t)(o[2] | o[3] << 8);
    v.rot = (v.rot + steps) & 3;
    SetViewOrigin(v, x0, y0, 0);
    v.Clamp();
    NoteMain(v, x0 + 250 - y0, x0 + y0);                 // seg5:074d; seg5:06f1 fuehrt darauf auf (x0, y0, 0)
    SyncBars(v.rot);                                     // seg5:05a7
    gMain.rotated = true;                                // seg3:2571
}

// Rollen wie seg5:07dc(a, b): Hauptschirm+0x408/+0x40A (Umkehrung von seg5:0697 aus DS:5530/5532/5534, eindeutig ueber
// die Paritaet der halben Spalte) je Blickrichtung verschieben - 0: +a/+b, 1: -b/+a, 2: -a/-b, 3: +b/-a -, auf die Bereiche
// der Rollbalken begrenzen (seg5:2566: waagerecht 0..0x1E1, senkrecht 0..0x1DC; bei Richtung 1/3 vertauscht) und ueber
// seg5:0697 den Ursprung neu ableiten. Rechtsklick (seg5:1a08) und Rollpfeile (seg5:0cf7 / 147f) gehen hierueber.
void ScrollView(View& v, save::SaveGame& g, int a, int b) {
    ViewToSave(v, g);
    const save::Bytes& o = g.Ds(0x5530);
    const int x0 = (int16_t)(o[0] | o[1] << 8), y0 = (int16_t)(o[2] | o[3] << 8), half = g.U16(0x5534) & 1;
    const int s = 2 * x0 + 251 + (half ? 0 : 1);         // 408 + 40A (seg5:0697: x0 = (s + 1001) div 2 - 626, halb = s mod 2)
    const int d = 2 * y0 - 250 + (s & 1);                // 40A - 408 (y0 = (d + 1000) div 2 - 375, gleiche Paritaet wie s)
    int m408 = (s - d) / 2, m40a = (s + d) / 2;
    if (MainValid(v)) { m408 = gMain.m408; m40a = gMain.m40a; }
    const int r = v.rot & 3;
    static const int da[4][2] = { { 1, 0 }, { 0, -1 }, { -1, 0 }, { 0, 1 } }, db[4][2] = { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 } };
    m408 += da[r][0] * a + da[r][1] * b;
    m40a += db[r][0] * a + db[r][1] * b;
    const int max408 = (r & 1) ? 0x1dc : 0x1e1, max40a = (r & 1) ? 0x1e1 : 0x1dc;
    m408 = std::max(0, std::min(max408, m408)); m40a = std::max(0, std::min(max40a, m40a));
    int nx = 0, ny = 0, nh = 0;
    OriginFromMain(m408, m40a, nx, ny, nh);
    SetViewOrigin(v, nx, ny, nh ? render::HALF_W : 0);
    NoteMain(v, m408, m40a);
    gMain.rotated = false;                               // seg11:0144 setzt DS:133E zurueck
    gMain.forceView = true;                              // seg5:07dc: seg18:6c8b ... seg18:7fb1 immer, auch bei 0/0
}

void PlaceStartView(const Config& cfg, const save::MapFile& map, View& v) {
    if (cfg.hasCam || cfg.rot >= 0) {
        v.rot = cfg.rot < 0 ? 0 : cfg.rot & 3;
        int i = save::MAPN / 2, j = save::MAPN / 2;
        if (cfg.hasCam) { i = cfg.camI; j = cfg.camJ; }
        v.CenterOnMapCell(i, j);
        return;
    }
    const save::Bytes& origin = map.game.Ds(0x5530);
    int x0 = (int16_t)(origin[0] | origin[1] << 8), y0 = (int16_t)(origin[2] | origin[3] << 8);
    int half = map.game.U16(0x5534) ? render::HALF_W : 0;
    {   // Nach dem Laden (seg3:279c/28da): +0x408/+0x40A aus dem Ursprung (seg5:074d), dann zurueck (seg5:05a7 ->
        // 0697, DS:133E ist nach dem Laden 0): die Ursprungszelle wandert eine Spalte zurueck, halbe Spalte 0.
        int h = 0; OriginFromMain(x0 + 250 - y0, x0 + y0, x0, y0, h); half = h ? render::HALF_W : 0;
    }
    v.rot = map.game.U8(0x007c) & 3;
    SetViewOrigin(v, x0, y0, half);
}

// Sprites ueber dem Kartenbild wie seg18:38c4 (render/sprite_draw.*), nur wenn der Takt zeichnet (DS:0054 != 0 und
// DS:0056 = 1, seg5:2404). Die Lagen (+0x0C/+0x0E) beziehen sich auf das Kartenbild des Originals, das an der
// Ursprungszelle DS:5530/5532/5534 beginnt (Lage wie SetViewOrigin) und unter den Leisten liegt; der Port rollt
// pixelweise, der Rest zur Kamera wird verschoben. Art 1 ist der aufsteigende Geldbetrag (seg18:4a7d: "<Betrag> DM",
// gelb, 100 breit, links buendig ueber seg7:23d3).
void DrawGameSprites(render::Framebuffer& fb, const data::GameData& gd, const save::MapFile& map, const data::HouseTables& h,
                     const ui::Font& font, int camX, int camY, int rot, const ui::ToolMarks* marks = nullptr) {
    if (map.game.U8(0x0054) == 0 || map.game.U8(0x0056) != 1 || (map.game.U8(0x007c) & 3) != (rot & 3)) return;
    const save::Bytes& o = map.game.Ds(0x5530);
    double gx = 0, gy = 0;
    SetViewOrigin(rot & 3, (int16_t)(o[0] | o[1] << 8), (int16_t)(o[2] | o[3] << 8), map.game.U16(0x5534) ? render::HALF_W : 0, gx, gy);
    // Zeile 0 der Lagen +0x0E liegt bei HUD_HEIGHT, der ersten Zeile des Hauptbilds; die Kacheln des Ports sind darauf
    // abgestimmt. Am Original gemessen (Gleichschritt 3_20, Tennisplatz Art 04 auf ebenem Boden, Schritte 8/12/16):
    // Versatz (0, 0) gegenueber den Kacheln, (0, -1) passt nicht.
    const int ox = (int)std::floor(gx) - camX, oy = (int)std::floor(gy) - camY + ui::HUD_HEIGHT;
    auto draw = [&]() {
        render::DrawSprites(fb, gd, map, ox, oy, [&](int x, int y, int32_t amount) {
            const std::string text = data::FormatPrice(h, amount) + " " + (h.otherTexts.size() > 5 ? h.otherTexts[5] : std::string());
            ui::DrawTextBox(fb, font, x, y, 100, 0, text, ui::FONT_YELLOW);
        });
    };
    // seg19:155b: Marken und Werkzeugcursor (Saetze 0..DS:6FCE) nach den Sprites, ueber allem im Kartenbild
    auto drawMarks = [&]() { if (marks) render::DrawToolSprites(fb, gd, map, marks->tool, marks->count, ox, oy); };
    if (fb.w <= 640 && fb.h <= 480) { draw(); drawMarks(); return; }
    // Breite Ansicht (Port-Zugabe): Der Takt sammelt nur den Ausschnitt des Originals (seg11:245b, etwa 640 x 470 Pixel ab
    // dem Ursprung) - rechts und unten fehlten sonst alle Sprites, auch die Kostenzahl nach dem Bauen (Spieltest
    // 24.11.). Zum Zeichnen ueber das ganze Bild sammeln, auf Zeit: Satzbytes 0x0C..0x14 und Liste danach zurueck, damit
    // Takt und Gleichschritt unveraendert bleiben.
    save::MapFile& mm = const_cast<save::MapFile&>(map);
    const save::Bytes keepSpr = mm.game.Ptr(0x6fd6);
    const std::vector<std::pair<int16_t, int16_t>> keepList = mm.game.spriteDrawList;
    render::CollectSprites(mm, gd, std::max(1, (fb.w - ox) / 64 + 2), std::max(1, (fb.h - oy) / 16 + 2));
    draw();
    mm.game.Ptr(0x6fd6) = keepSpr;
    mm.game.spriteDrawList = keepList;
    drawMarks();                                         // Saetze 0..0x23 fasst das Sammeln nicht an
}

// Testbild: n Takte der Geldbetraege (Art 1) wie in game::MoveSprites (+0x06 um 1 kleiner, bei 0 frei), ohne die
// uebrigen Sprites zu bewegen
void AgeMoneySprites(save::MapFile& map, int n) {
    save::Bytes& spr = map.game.Ptr(0x6fd6);
    for (int k = 0x24; k <= 0x2e && (size_t)(k + 1) * 40 <= spr.size(); k++)
        for (int t = 0; t < n && spr[(size_t)k * 40 + 0x17] == 1; t++) {
            uint8_t* r = &spr[(size_t)k * 40];
            const int y = (int16_t)(r[6] | r[7] << 8) - 1;
            r[6] = (uint8_t)y; r[7] = (uint8_t)(y >> 8);
            if (y == 0) r[0x17] = 0;
        }
}

// Klick auf die Karte im Baumodus (seg6:3cb1): pruefen, bauen oder Meldung zeigen
void BuildAt(save::MapFile& map, const data::GameData& gd, ui::BauMenue& menu, const ui::BauMenueData& bd,
             game::Random& rng, ui::HudState& hud, int i, int j) {
    const data::HouseTables& h = bd.houses;
    game::BuildResult r = game::CheckBuild(map, gd, h, 1, menu.building, i, j);
    if (r.error == 0) {
        audio::Sound(audio::SND_KLONGA);                 // seg6:3ce2
        bool unique = game::PlaceBuilding(map, gd, h, rng, 1, menu.building, i, j, r.cost);
        if (unique) {
            // einmaliges Gebaeude: aus dem Menue nehmen und den Knopf loesen (seg16:1dcc)
            ui::RemoveFromBauMenue(menu, bd, menu.building);
            ui::CloseBauMenue(menu); menu.armed = false;
        }
        return;
    }
    // seg7:232d / 235a: Meldung n = Zeile n in FEHLER.TXT; bei 1 der Kurzname des Hindernisses + "im Weg!"
    std::string text;
    if (r.error == 1) {
        int o = map.object[r.blockI * save::MAPN + r.blockJ];
        if (o == game::PALM) return;
        text = o < 0x7f ? h.shortNames[(size_t)o] + " " + h.errors[29] : h.errors[0];
    } else if (r.error >= 1 && r.error <= (int)h.errors.size()) text = h.errors[(size_t)r.error - 1];
    hud.message = text; hud.messageTime = 2.0;
}

// Strassenwerkzeug (DS:6056 = 0x10): Loslassen legt die Strasse von der Startzelle zur Zelle unter der Maus
// (seg16:2396) und zeigt die Meldung wie seg7:232d / 235a
void RoadAt(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, game::Random& rng,
            ui::HudState& hud, int x1, int y1, int x2, int y2) {
    const game::RoadResult r = game::BuildRoad(map, gd, h, rng, 1, x1, y1, x2, y2);
    std::string text;
    if (r.message == 0x1e && r.hintObject >= 0 && r.hintObject < 0x7f && (size_t)r.hintObject < h.shortNames.size())
        text = h.shortNames[(size_t)r.hintObject] + " " + h.errors[0x1e - 1];
    else if (r.message == 0x1e) text = h.errors[0];
    else if (r.message >= 1 && r.message <= (int)h.errors.size()) text = h.errors[(size_t)r.message - 1];
    if (!text.empty()) { hud.message = text; hud.messageTime = 2.0; }
}

// Strassenvorschau beim Ziehen (seg19:0018): entlang der Hauptrichtung von der Startzelle bis zur Zelle unter der
// Maus, bis zur ersten Zelle, auf der keine Strasse (seg17:2831) bzw. bei Wasser als Start keine Bruecke (seg17:2a82)
// liegen darf; an Land nur freie Zellen oder Palmen. Das Original legt dafuer Sprites an (Tabelle DS:6FD6, Bild
// DS:120B + Hangform); der Port zeichnet sie als Kachel wie das Drahtgitter beim Bauen und aendert den Stand nicht.
std::vector<render::CellOverlay> RoadPreview(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                                             int rot, int x1, int y1, int x2, int y2) {
    std::vector<render::CellOverlay> out;
    const int ground = map.game.U8(0x704e);
    const bool water = ground == 2 || ground == 3;
    const bool alongX = std::abs(y2 - y1) < std::abs(x2 - x1);
    const int from = alongX ? x1 : y1, to = alongX ? x2 : y2, step = to >= from ? 1 : -1;
    for (int k = from;; k += step) {
        const int i = alongX ? k : x1, j = alongX ? y1 : k;
        if (step > 0 ? k > to : k < to) break;
        if (!save::MapFile::InMap(i, j)) break;
        const bool ok = water ? game::BridgeCellAllowed(map, gd, h, i, j) : game::RoadCellAllowed(map, gd, h, i, j);
        if (!ok) break;
        const int o = map.object[i * save::MAPN + j];
        if (water || o == 0xff || o == game::PALM) {
            int shape = map.shape[i * save::MAPN + j];
            if (shape < data::GameData::SHAPES) shape = gd.viewShape[(size_t)(rot & 3) * data::GameData::SHAPES + shape];
            out.push_back({ i, j, 76 + shape });                    // DS:120B + Hangform
        }
    }
    return out;
}

// Drahtgitter unter der Maus im Baumodus (seg19:0dd2): je Zelle des Gebaeudes eine Kachel in der Hangform
// der Zelle (Blickrichtung beruecksichtigt), ANIMDAT1-Bild 76 + Form wenn baubar (DS:120B), sonst 380 + Form
std::vector<render::CellOverlay> BuildCursor(const save::MapFile& map, const data::GameData& gd, const ui::BauMenue& menu,
                                            const ui::BauMenueData& bd, int rot, int ci, int cj) {
    std::vector<render::CellOverlay> out;
    int b = menu.building;
    if (b < 0 || (size_t)b >= gd.hausNr.size()) return out;
    ci = std::max(0, std::min(250, ci)); cj = std::max(0, std::min(250, cj));
    bool ok = game::CheckBuild(map, gd, bd.houses, 1, b, ci, cj).error == 0;
    for (int dx = 0; dx < gd.hausNr[(size_t)b][3]; dx++)
        for (int dy = 0; dy < gd.hausNr[(size_t)b][4]; dy++) {
            int i = ci + dx, j = cj + dy;
            if (!save::MapFile::InMap(i, j)) continue;
            int shape = map.shape[i * save::MAPN + j];
            if (shape < data::GameData::SHAPES) shape = gd.viewShape[(size_t)(rot & 3) * data::GameData::SHAPES + shape];
            out.push_back({ i, j, (ok ? 76 : 380) + shape });
        }
    return out;
}

void Log(const std::string& s) {
    fprintf(stderr, "%s\n", s.c_str());
    if (FILE* f = fopen("holiday_port.log", "a")) { fprintf(f, "%s\n", s.c_str()); fclose(f); }
}


// Gleichschritt-Test (tests/fuzz_test.py): Eingaben aus einer Textdatei statt von Maus und Tastatur.
// Datei: je Schritt eine Zeile "STEP <Takte>", darunter die Ereignisse "move|down|up|rdown|rup x y" (Spielpixel
// 640 x 480) bzw. "key vk". Je Ereignis ein Frame ohne Takt, danach <Takte> Frames mit genau einem Takt; nach dem
// Schritt <out>/<k>.bmp (Hauptbild 640 x 480), <out>/<k>.map und eine Zeile "k RandSeed Phase Pause" in log.txt.
struct FuzzPlayer {
    struct Ev { int kind, x, y; };                       // 0 move, 1 down, 2 up, 3 rdown, 4 rup, 5 key (x = vk), 6 fokus (x = 0/1), 7 cursor
    struct Step { std::vector<Ev> ev; int ticks = 0; };
    std::vector<Step> steps;
    size_t step = 0, ev = 0; int ticksDone = 0;
    bool left = false, right = false; int x = 320, y = 240;
    int cx = 320, cy = 240;                              // Zeigerstelle fuer die Kartenwerkzeuge (letzte Mausstelle des Schritts)
    long tickCount = 0;
    bool focus = true;                                   // "fokus 0/1": das Programmfenster verliert bzw. bekommt den Fokus (Test)
    std::string out;
    bool Load(const std::string& path) {
        FILE* f = fopen(path.c_str(), "r");
        if (!f) return false;
        char w[32]; int a = 0, b = 0;
        while (fscanf(f, "%31s", w) == 1) {
            const std::string k = w;
            if (k == "STEP") { if (fscanf(f, "%d", &a) != 1) break; steps.push_back({}); steps.back().ticks = a; continue; }
            if (steps.empty()) steps.push_back({});
            if (k == "key") { if (fscanf(f, "%d", &a) != 1) break; steps.back().ev.push_back({ 5, a, 0 }); continue; }
            if (k == "fokus") { if (fscanf(f, "%d", &a) != 1) break; steps.back().ev.push_back({ 6, a, 0 }); continue; }
            if (fscanf(f, "%d %d", &a, &b) != 2) break;
            if (k == "cursor") { steps.back().ev.push_back({ 7, a, b }); continue; }   // nur die Zeigerstelle (GetCursorPos)
            const int kind = k == "move" ? 0 : k == "down" ? 1 : k == "up" ? 2 : k == "rdown" ? 3 : 4;
            steps.back().ev.push_back({ kind, a, b });
        }
        fclose(f);
        return true;
    }
};

int Run(const Config& cfg) {
    data::SetDataDir(cfg.dataDir);
    if (!cfg.mapsDir.empty()) data::SetMapsDir(cfg.mapsDir);
    data::GameData gd = data::LoadGameData();
    save::MapFile map; save::LoadMap(cfg.map, map);
    ui::Hud hud = ui::LoadHud();
    ui::BauMenueData buildData = ui::LoadBauMenue();
    ui::BauMenue buildMenu;
    ui::InfoboxData infoData = ui::LoadInfobox();
    ui::GeldmenueData geldData = ui::LoadGeldmenue();
    ui::UebersichtData ueberData = ui::LoadUebersicht();
    ui::OptionenData optData = ui::LoadOptionen();
    ui::GebaeudeData gebData = ui::LoadGebaeude(hud);
    View v;
    ui::StartData startData = ui::LoadStartData();
    ui::DateiData fileData = ui::LoadDateiData();
    ui::MeldungData newsData = ui::LoadMeldungData();
    const video::FernseherData tvData = video::LoadFernseherData();   // Sprache und Film des Meldungsfensters
    const video::SchlussData schlussData = video::LoadSchlussData();  // Spielende/Programmende (TSchlussform)
    ui::EndeData endData = ui::LoadEndeData();
    ui::LadenData loadData = ui::LoadLadenData();
    ui::SabotageData saboData = ui::LoadSabotageData();
    ui::BestenData topData = ui::LoadBestenData();
    ui::InfoData infoWinData = ui::LoadInfoData();
    ui::KompassData compassData = ui::LoadKompass();
    ui::PauseData pauseData = ui::LoadPause();
    ui::AuktionData auctionData = ui::LoadAuktionData();
    const std::vector<game::SabotageKind> saboKinds = game::LoadSabotageKinds();
    if (!cfg.screenshot.empty() && cfg.startDialog >= 0) {          // Testbild: Startdialog vor schwarzem Grund
        v.winW = cfg.shotW; v.winH = cfg.shotH; v.scale = cfg.scale ? cfg.scale : 1;
        v.fb.Resize(v.winW / v.scale, v.winH / v.scale);
        ui::StartDialog sd; ui::OpenStartDialog(sd, v.fb.w, v.fb.h); sd.scenarioView = cfg.startDialog == 1;
        if (sd.scenarioView) sd.s.scenario = 1;
        if (cfg.startDialog == 2) {                     // Ladeliste (Altes Spiel fortsetzen), Zeile 2 gewaehlt
            ui::Laden ld; ui::OpenLaden(ld, v.fb.w, v.fb.h); ld.sel = 2;
            ui::DrawLaden(v.fb, ld, loadData, hud.font);
        } else ui::DrawStartDialog(v.fb, sd, startData, hud.font);
        return render::SaveBmp(v.fb, cfg.screenshot.c_str(), v.scale) ? 0 : 1;
    }
    if (!cfg.screenshot.empty()) {                       // ein Bild ohne Fenster, fuer Tests
        v.winW = cfg.shotW; v.winH = cfg.shotH;
        v.scale = cfg.scale ? cfg.scale : std::max(1, v.winH / 720);
        v.fb.Resize(v.winW / v.scale, v.winH / v.scale);
        PlaceStartView(cfg, map, v); v.Clamp();
        ui::HudState st;
        if (cfg.buildB >= 0) {                           // Testbild: ein Bau wie ein Klick des Spielers
            game::Random rng; buildMenu.building = cfg.buildB;
            BuildAt(map, gd, buildMenu, buildData, rng, st, cfg.buildI, cfg.buildJ);
        }
        if (cfg.terrainTool == 6 || cfg.terrainTool == 7) {   // Testbild: Gelaende heben/senken wie ein Klick auf Zelle i,j
            game::Random rng;
            const game::TerrainResult r = game::TerrainTool(map, gd, buildData.houses, rng, cfg.terrainTool == 6, 1,
                                                            cfg.terrainI, cfg.terrainJ);
            printf("Gelaende: Meldung %d, ausgefuehrt %d, Kosten %ld\n", r.message, r.done ? 1 : 0, r.cost);
        }
        if (!cfg.writeMap.empty()) ui::WriteSaveGame(map.game, cfg.writeMap);   // Testhilfe: Stand nach MAPS\<Name>.map
        // Testbilder mit Drahtgitter, Werkzeugcursor oder Strassenvorschau: laufen die Sprites (DS:0054, DS:0056), wie im
        // Takt als Hilfssprites (seg19:124f) und nach den Sprites gezeichnet (seg19:155b), sonst als Ueberlagerung
        const bool shotLive = map.game.U8(0x0054) != 0 && map.game.U8(0x0056) == 1;
        std::vector<render::CellOverlay> cursor;
        ui::ToolMarkInput shotIn; ui::ToolMarks shotMarks;
        if (cfg.cursorB >= 0) {
            buildMenu.building = cfg.cursorB;
            if (!shotLive) cursor = BuildCursor(map, gd, buildMenu, buildData, v.rot, cfg.cursorI, cfg.cursorJ);
            shotIn.tool = 9; shotIn.building = cfg.cursorB; shotIn.cellX = cfg.cursorI; shotIn.cellY = cfg.cursorJ;   // eine Baurubrik
        }
        if (cfg.terrainTool == 6 || cfg.terrainTool == 7) {   // Werkzeugcursor an der Zelle (seg19:155b, DS:6FD4 = 0)
            if (!shotLive) cursor.push_back({ cfg.terrainI, cfg.terrainJ, cfg.terrainTool == 6 ? 0x10 : 8, 0x19, 6, true });
            shotIn.tool = cfg.terrainTool; shotIn.cellX = cfg.terrainI; shotIn.cellY = cfg.terrainJ; shotMarks.anim = 7;
        }
        if (cfg.roadPreview[0] >= 0) {                   // Testbild: Strassenvorschau beim Ziehen
            const int* r = cfg.roadPreview;
            game::RoadMouseDown(map, r[0], r[1]);
            const std::vector<render::CellOverlay> pre = RoadPreview(map, gd, buildData.houses, v.rot, r[0], r[1], r[2], r[3]);
            if (!shotLive) cursor = pre;
            shotIn.tool = 0x10; shotIn.roadDrag = true;
            for (const render::CellOverlay& o : pre) shotIn.roadCells.push_back({ o.i, o.j });
        }
        render::DrawMap(v.fb, gd, map, (int)v.camX, (int)v.camY, v.rot, cfg.debugSprites, &cursor,
                        cfg.hud ? v.fb.h - ui::HUD_BOTTOM + 1 : v.fb.h);
        // Testbild: Sprites des Spielstands so gesammelt wie im naechsten Takt (seg5:2404), aber ohne Bewegung und Anlegen
        // (im Original zeichnet erst der erste Takt nach dem Laden); Lagen und Auswahl sind die des Originals
        if (shotLive) {
            AgeMoneySprites(map, cfg.costTicks);
            if (!cfg.hasCam && cfg.rot < 0) {                             // Ausschnitt wie nach dem Laden (seg5:0697)
                int m408 = 0, m40a = 0; OriginAfterLoad(map.game, &m408, &m40a); NoteMain(v, m408, m40a); SyncBars(v.rot);
            }
            else ViewToSave(v, map.game);                                 // vorgegebene Kamera: Ausschnitt dazu
            render::CollectSprites(map, gd);                              // seg18:385d
            ui::UpdateToolMarks(map, gd, buildData.houses, saboKinds, v.rot, shotMarks, shotIn);   // seg19:124f
        }
        DrawGameSprites(v.fb, gd, map, buildData.houses, hud.font, (int)v.camX, (int)v.camY, v.rot, &shotMarks);
        if (cfg.hud) {
            st.hoverButton = cfg.testPress >= 0 ? cfg.testPress : cfg.testHover; st.pressedButton = cfg.testPress; st.titleBox = cfg.testTitleBox; st.cornerOn = cfg.kompass;
            st.scrollX = v.ScrollX(); st.scrollY = v.ScrollY();
            if (MainValid(v) && gMain.sbValid) { st.sbV = gMain.sbV; st.sbH = gMain.sbH; }   // Marken wie seg5:0c8b / 1413
            if (cfg.menu) {
                int c = cfg.menu >= 0 && cfg.menu <= 20 ? cfg.menu : 0;
                buildMenu.selRow[c] = cfg.menuRow; buildMenu.variant[c] = cfg.menuTurn & 3; buildMenu.scroll[c] = cfg.menuScroll;
                ui::BauMenueButton(buildMenu, buildData, cfg.menu, v.fb.w, v.fb.h);
                if (buildMenu.visible) st.activeButton = buildMenu.cat;
            }
            ui::Geldmenue money;
            const ui::GeldmenueContext gctx{ geldData, map, buildData.houses, hud.font };
            ApplySavedGeld(map.game, v.fb.w, v.fb.h, geldData, money);
            if (cfg.geldPage >= 0) {                     // Geldmenue (Werkzeugknopf 4) auf Seite geldPage
                ui::OpenGeldmenue(money, gctx, v.fb.w);
                money.page = std::min(5, cfg.geldPage);
                if (cfg.geldClickX >= 0) {
                    const int gx = money.left + cfg.geldClickX, gy = money.top + cfg.geldClickY;
                    ui::UpdateGeldmenue(money, gctx, gx, gy, true, false, 0);
                    ui::UpdateGeldmenue(money, gctx, gx, gy, false, true, 0);
                }
                st.windowButton = 4;
            }
            ui::Uebersicht overview;
            const ui::UebersichtContext uctx{ ueberData, map, buildData.houses, hud.font };
            int ovx, ovy; OverviewPos(v, ovx, ovy);
            if (cfg.ueberView >= 0) {                    // Uebersichtskarte (Werkzeugknopf 5)
                ui::LoadUebersichtState(overview, map.game);
                ApplySavedUebersicht(map.game, v.fb.w, v.fb.h, ueberData, overview);
                ui::OpenUebersicht(overview, uctx, ovx, ovy, v.fb.w, v.fb.h);
                if (cfg.ueberView < 7) {                 // 7 = Zustand aus dem Spielstand
                    overview.view = std::min(5, cfg.ueberView);
                    overview.mode = overview.view < 5 ? 16 + overview.view : 10;
                    overview.shade = cfg.ueberView != 6;
                }
                if (cfg.ueberClickX >= 0) {              // Druck auf Pfeil/Bahn/Marke, Taste bleibt gehalten
                    ui::UpdateUebersicht(overview, uctx, cfg.ueberClickX, cfg.ueberClickY, true, false, 0, true, 0);
                    for (int t = 25; t <= cfg.ueberHoldMs; t += 25)
                        ui::UpdateUebersicht(overview, uctx, cfg.ueberClickX, cfg.ueberClickY, false, false, 0, true, 0.025);
                }
                st.windowButton2 = 5;
            }
            ui::DrawHud(v.fb, hud, st, map.game);
            ui::DrawBauMenue(v.fb, buildMenu, buildData, gd, hud.font, v.rot);
            ui::DrawGeldmenue(v.fb, money, gctx);
            ui::DrawUebersicht(v.fb, overview, uctx, ovx, ovy, v.rot);
            if (cfg.sabotage >= 0) { ui::SabotageMenu sm; ui::OpenSabotage(sm, v.fb.w, v.fb.h, fixes::Enabled("sabotage_im_bild")); sm.kind = cfg.sabotage;
                                     ui::DrawSabotage(v.fb, sm, saboData, buildData.houses, hud.font); }
            if (cfg.auktion >= 0) {                      // Testbild: Auktion mit Text k ueber AuctionStart
                game::Random r; game::AuctionState as; game::AuctionEvents ae;
                map.game.Ds(0x656e)[0] = (uint8_t)cfg.auktion; map.game.Ds(0x656e)[1] = 0;
                { save::Bytes& b = map.game.Ds(0x654a); const int32_t v0 = 100000; for (int k = 0; k < 4; k++) b[(size_t)k] = (uint8_t)(v0 >> (8 * k)); }
                game::AuctionStart(map, gd, buildData.houses, r, as, ae);
                if (ae.opened) { ui::Auktion aw; ui::OpenAuktion(aw, v.fb.w, v.fb.h);
                                 ui::DrawAuktion(v.fb, aw, auctionData, map.game, buildData.houses, as, hud.font); }
            }
            if (cfg.credits) { ui::Credits cr; ui::OpenCredits(cr, v.fb.w, v.fb.h); ui::DrawCredits(v.fb, cr, infoWinData); }
            if (cfg.top >= 0) { ui::Bestenliste bl; ui::OpenBestenliste(bl, cfg.top, v.fb.w, v.fb.h); ui::DrawBestenliste(v.fb, bl, topData, hud.font); }
            if (cfg.ende) { ui::Ende e; ui::OpenEnde(e, v.fb.w, v.fb.h); ui::DrawEnde(v.fb, e, endData, hud.font); }
            if (cfg.pause) { ui::Pause pz; ui::OpenPause(pz, v.fb.w, v.fb.h); ui::DrawPause(v.fb, pz, pauseData); st.windowButton = 1; }
            if (cfg.kompass) { ui::Kompass k; ui::OpenKompass(k, v.fb.w); ui::DrawKompass(v.fb, k, compassData, v.rot); }
            if (cfg.meldung >= 0) {                      // Meldungsfenster mit Meldung (Text, Variante) im Buch
                game::Random r;
                game::PostMessage(map, r, 0, 0, 0, 0, 0, cfg.meldungAmount, 0, 1, cfg.meldung);
                save::Bytes& log = map.game.Ptr(0x663a);
                const size_t o = (size_t)map.game.U16(0x6638) * 0x11c + 0x10;
                const int line = cfg.meldung * 3 + cfg.meldungVariant;
                log[o] = (uint8_t)line; log[o + 1] = (uint8_t)(line >> 8);
                map.game.Ds(0x0067)[0] = 1;
                ui::Meldung tv; ui::DrawMeldung(v.fb, tv, newsData, map.game, buildData.houses, hud.font, v.fb.w, v.fb.h);
            }
            if (cfg.dateimenue >= 0) {                   // Dateimenue; k > 0: Zeile k gewaehlt und Eingabefeld aktiv
                ui::Dateimenue dm; ui::OpenDateimenue(dm, v.fb.w, v.fb.h);
                if (cfg.dateimenue > 0 && cfg.dateimenue <= (int)dm.files.size()) {
                    dm.sel = cfg.dateimenue; dm.name.text = dm.files[(size_t)dm.sel - 1]; dm.name.active = true;
                }
                ui::DrawDateimenue(v.fb, dm, fileData, hud.font);
            }
            if (cfg.optionen) { ui::Optionen opt; ui::OpenOptionen(opt, v.fb.w); ui::DrawOptionen(v.fb, opt, optData, map.game, hud.font); }
            if (cfg.gebaeude >= 0) {
                ui::Gebaeude geb; geb.kind = cfg.gebaeude; ui::OpenGebaeude(geb, v.fb.w, v.fb.h);
                const ui::GebaeudeContext bctx{ gebData, map, gd, buildData.houses, hud.font };
                ui::DrawGebaeude(v.fb, geb, bctx);
            }
            if (cfg.infoX >= 0) {                        // Infobox wie ein Klick (Modus 0) bzw. Doppelklick im Infomodus
                ui::Infobox box;
                ui::InfoboxContext ictx{ infoData, map, gd, buildData.houses, hud.font };
                int ci = -1, cj = -1;
                render::PickCell(gd, map, (int)v.camX, (int)v.camY, v.rot, cfg.infoX, cfg.infoY, ci, cj);
                ui::OpenInfobox(box, ictx, ci, cj, cfg.infoX, cfg.infoY, cfg.infoMode >= 1, v.fb.w, v.fb.h);
                if (cfg.infoMode == 2) ui::ShowIslandInfo(box, ictx);
                if (cfg.infoButton >= 0 && cfg.infoButton < ui::InfoboxData::BUTTONS && box.buttons[cfg.infoButton].shown) {
                    const int bx = box.left + infoData.buttons[cfg.infoButton].x + 2, by = box.top + box.buttons[cfg.infoButton].y + 2;
                    ui::UpdateInfobox(box, ictx, bx, by, true, false, 0);
                    ui::InfoboxEvents e = ui::UpdateInfobox(box, ictx, bx, by, false, true, 0);
                    if (e.message >= 1 && e.message <= (int)buildData.houses.errors.size()) {
                        st.message = buildData.houses.errors[(size_t)e.message - 1]; st.messageTime = 2.0;
                        ui::DrawHud(v.fb, hud, st, map.game);
                    }
                }
                ui::DrawInfobox(v.fb, box);
            }
            if (st.hoverButton >= 0 && (size_t)st.hoverButton < hud.buttonHelp.size() && map.game.U8(0x0060)) {   // Hinweisfenster (seg9:3dc7)
                st.help = hud.buttonHelp[(size_t)st.hoverButton]; st.helpX = ui::ToolButtonLeft(st.hoverButton); st.helpY = 0x3b;
                ui::DrawHelp(v.fb, hud, st);
            }
        }
        if (!render::SaveBmp(v.fb, cfg.screenshot.c_str(), v.scale)) { Log("Screenshot nicht schreibbar: " + cfg.screenshot); return 1; }
        return 0;
    }

    std::string err;
    if (!platform::Init("Holiday Island Port", cfg.windowed, cfg.vsync, cfg.renderDriver.c_str(), err, cfg.hidden)) throw data::Error("Fenster: " + err);
    if (cfg.sound) { std::string aerr; if (!audio::InitSdlAudio(aerr)) Log("Ton: " + aerr); }   // ohne Tongeraet weiter (DS:0062 = 0)
    { audio::Dirs ad = audio::DirsFromSetup(); if (!cfg.sound) ad.device = false; audio::SetDirs(ad); }   // seg1:17bc: SETUP.DAT
    audio::SetGame(&map.game);                           // Sound() liest DS:0061 live
    platform::WindowPixels(v.winW, v.winH);
    v.scale = cfg.scale ? cfg.scale : std::max(1, v.winH / 720);    // auf 4K: Faktor 3, intern 1280x720
    v.fb.Resize(v.winW / v.scale, v.winH / v.scale);
    bool startDialog = cfg.hud && !cfg.hasMap;
    video::Vorspann intro;                               // THintergrund (seg1): Vorspann, Hintergrund, titel.avi
    // Abspielen eines Films bzw. des Vorspanns mit eigener Schleife; Taste oder Klick bricht ab (seg1:3938/39b7)
    auto playLoop = [&](auto update, auto draw) {
        platform::Input pin; double t0 = platform::Seconds();
        for (;;) {
            platform::Poll(pin);
            if (pin.quit) return false;
            const double t1 = platform::Seconds(), pdt = std::min(0.1, t1 - t0); t0 = t1;
            if (!update(pdt, pin.leftPressed || pin.key != 0 || pin.vk != 0)) return true;
            draw();
            platform::Present(v.fb, v.scale);
        }
    };
    if (startDialog) {                                   // seg1 Timer1 Tag 0x64..0x1F4
        video::StartVorspann(intro, v.fb.w, v.fb.h, cfg.intro);
        if (!playLoop([&](double d, bool k) { return video::UpdateVorspann(intro, d, k); },
                      [&] { video::DrawVorspann(v.fb, intro); })) { platform::Shutdown(); return 0; }
    }
session:                                                 // Laden und Neues Spiel im Dateimenue beginnen hier neu
    if (startDialog) {                                   // Startdialog (seg12) vor dem Spiel
        ui::StartDialog sd; ui::OpenStartDialog(sd, v.fb.w, v.fb.h);
        ui::Laden ld;                                    // Ladeliste (TLadenForm, seg8), ersetzt den Startdialog
        platform::Input sin;
        for (;;) {
            platform::Poll(sin);
            if (sin.quit) { platform::Shutdown(); return 0; }
            const int mx = (sin.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, my = (sin.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            if (ld.visible) {
                ui::LadenEvents le = ui::UpdateLaden(ld, mx, my, sin.leftPressed, sin.leftReleased, sin.leftDouble, sin.key);
                if (!le.load.empty()) { save::LoadMap(le.load, map); break; }
                video::DrawHintergrund(v.fb, intro);
                if (ld.visible) ui::DrawLaden(v.fb, ld, loadData, hud.font);
                else ui::DrawStartDialog(v.fb, sd, startData, hud.font);   // geschlossen: zurueck (seg8:3817)
                platform::Present(v.fb, v.scale);
                continue;
            }
            ui::StartEvents se = ui::UpdateStartDialog(sd, startData, mx, my, sin.leftPressed, sin.leftReleased, sin.key,
                                                     sin.vk, sin.vkShift, sin.leftDown);
            if (se.quit) { platform::Shutdown(); return 0; }
            // VORLAEUFIG: Solange der Inselgenerator (game::NewIsland) false liefert, laedt Start tutorial.map.
            if (se.start) {
                const ui::StartSettings& s = sd.s;
                const game::NewIslandSettings ns{ s.name, s.color, s.difficulty, s.computers, s.islandForm,
                                                  s.relief, s.land, s.rivers, s.scenario };
                game::Random r; r.seed = (uint32_t)(platform::Seconds() * 1000.0);
                // Neues Spiel bzw. Szenario (seg1:359e/3786); Rueckfall nur, falls der Generator scheitert
                if (!game::NewIsland(map, gd, buildData.houses, ns, r)) save::LoadMap("MAPS\\tutorial.map", map);
                map.game.Ds(0x005b)[0] = 1; map.game.Ds(0x0066)[0] = 1;   // seg1 Tag 0x5DC: Musik und Sprache an
                buildMenu = ui::BauMenue();                      // Baumenue wie nach FormCreate (seg4:2fa2)
                for (int b : game::ScenarioMenuRemovals(s.scenario)) ui::RemoveFromBauMenue(buildMenu, buildData, b);   // seg1:21a0
                ui::StoreBauMenueState(buildMenu, buildData, map.game);   // Abschnitt seg4:34a0 im Stand nachfuehren
                break;
            }
            if (se.loadOld) ui::OpenLaden(ld, v.fb.w, v.fb.h);   // Altes Spiel fortsetzen: Ladeliste (seg8:3b46)
            video::DrawHintergrund(v.fb, intro);
            ui::DrawStartDialog(v.fb, sd, startData, hud.font);
            platform::Present(v.fb, v.scale);
        }
        video::StartTitelfilm(intro);                    // seg1 Tag 0x457: titel.avi nach Start bzw. Laden
        if (!playLoop([&](double d, bool k) { return video::UpdateTitelfilm(intro, d, k); },
                      [&] { video::DrawTitelfilm(v.fb, intro); })) { platform::Shutdown(); return 0; }
    }
    PlaceStartView(cfg, map, v);
    ui::LoadBauMenueState(buildMenu, buildData, map.game);   // seg4:34a0: Inhalt, Zeilenwahl, Drehung, Rollstellung (G1)
    audio::OnGameStart(audio::ReadSettings(map.game));   // seg3:2820: Lautstaerken, Musik aus bei DS:005B = 0

    game::Clock clock;
    game::Simulation sim;
    sim.closeMessages = !cfg.hud;                       // mit Oberflaeche schliesst das Meldungsfenster (seg10:077a)
    ui::Meldung tv;
    video::Fernseher tvMedia;                           // Sprache und Film der eben eingetroffenen Meldung
    video::Schluss schluss;                             // TSchlussform (seg14): Spielende-Film, Schlussbild, ABEnde
    // Meldungsfenster nur, wenn eine Meldung in dieser Sitzung das Spiel angehalten hat; ein angehalten gespeicherter
    // Stand bleibt im Original ohne Fenster stehen (Schalter meldung_nach_laden)
    bool tvAllowed = fixes::Enabled("meldung_nach_laden");
    struct { bool saved = false; double x = 0, y = 0; int rot = 0; } tvView;
    game::Random rng; rng.seed = (uint32_t)(platform::Seconds() * 1000.0);   // das Original: Randomize aus der Uhrzeit
    platform::Input in;
    ui::HudState hudState;
    std::vector<render::CellOverlay> cursor;
    ui::Infobox infobox;
    const ui::InfoboxContext ictx{ infoData, map, gd, buildData.houses, hud.font };
    ui::Geldmenue money;
    const ui::GeldmenueContext gctx{ geldData, map, buildData.houses, hud.font };
    ui::Uebersicht overview;
    ui::LoadUebersichtState(overview, map.game);
    // Fenster ueber dem Hauptschirm. Baumenue, Geldmenue und Uebersichtskarte sind keine fsStayOnTop-Fenster: Oeffnen holt
    // das Fenster nach vorn (seg30:201c in seg4:2b01, seg15:2b71, seg24:414b); bekommt der Hauptschirm den Fokus (Schliessen
    // seg4:2c90 / seg15:2bd1 / seg24:3f9c, Geldmenue oeffnen ueber seg8:1ee0, Infobox zu seg8:1ee0; Drehen nicht), liegen alle
    // dahinter. Ein verdecktes Fenster bleibt offen (Knopf gedrueckt, Baumodus), wird aber nicht gezeichnet und bekommt
    // weder Maus noch Tasten (Z-Reihenfolge laut orig.json.steps_windows.json, 9_100, 14_100, 18_100).
    // Auch das Sabotagemenue ist ein normales Fenster (TSabowin ohne fsStayOnTop; 34_60, 35_60). Den Hauptschirm holen
    // ausserdem nach vorn: jeder neu gedrueckte Werkzeugknopf 6..22 (seg3:2dac -> 2be1 -> seg4:2c71, das Baumenue ist
    // immer Visible, geschlossen nur 0 hoch; G26), Pause und Optionen beim Schliessen (SetFocus seg9:3bd4, seg13:0ea8;
    // G31), das Loslassen einer Maustaste ueber dem Kartenbild im Infomodus (seg5:1b31 -> 050b -> seg8:1ee0, auch die
    // rechte Taste), die Leertaste in Baumenue, Geldmenue und Uebersicht (seg4:3341, seg15:39f3, seg24:4de9), die
    // Versteigerung (seg6:13e8). zTop: die normalen Fenster vor dem Hauptschirm, das oberste zuletzt; Maus und Tasten
    // gehen an das oberste Fenster unter dem Zeiger bzw. das oberste offene (tools/zorder_check.py vergleicht die Folge).
    // Ebenso die Gebaeudeuebersicht (Tumenuform, aus Geldmenue oder Infobox): beim Oeffnen liegt sie zuoberst (75_60:
    // Kompass, Gebaeudeuebersicht, Geldmenue, Hauptschirm), kommt der Hauptschirm nach vorn, liegt sie mit dahinter (G42).
    enum { Z_BAU, Z_GELD, Z_UEBER, Z_SABO, Z_GEB, Z_COUNT };
    std::vector<int> zTop;
    const auto zAbove = [&zTop](int w) { return std::find(zTop.begin(), zTop.end(), w) != zTop.end(); };
    const auto zFront = [&zTop](int w) { zTop.erase(std::remove(zTop.begin(), zTop.end(), w), zTop.end()); zTop.push_back(w); };
    bool focusMain = false, meldungSeen = false, pauseSeen = false, optSeen = false, infoSeen = false, auctionSeen = false;
    bool filesSeen = false, quitSeen = false;
    // Tastaturfokus (GetFocus des Originals), soweit das Spiel ihn selbst setzt: seg30:201c und SetFocus geben ihn dem
    // Hauptschirm bzw. dem geoeffneten Fenster; ein mit Show gezeigtes Fenster (Dateimenue, Rueckfrage, Meldung, Auktion)
    // nimmt ihn und gibt ihn beim Verstecken an das Fenster davor zurueck. Gebraucht fuer die Hinweisfenster: seg5:1e9b
    // zeigt sie nur, wenn das Fenster unter dem Zeiger den Fokus hat (seg30:6258), z. B. keinen Knopfhinweis, solange
    // Baumenue, Geldmenue oder Uebersicht den Fokus haben (belegt an den Fensterlisten der Laeufe 29..64).
    enum { F_MAIN = -1, F_OTHER = -2 };
    int focusWin = F_MAIN, focusBack = F_MAIN;
    int mainMouseX = 0;                                 // DS:7044: letzte Mausstelle, die Knopfleiste oder Kartenbild gemeldet bekamen
    bool hadFocus = true;                               // das Programmfenster hatte im letzten Durchlauf den Fokus
    bool infoSticky = false;                            // DS:64B8: letzter Linksdruck im Infomodus war ein Doppelklick
    bool mapCapture = false;                            // Maustaste ueber dem Kartenbild gedrueckt (das Hauptbild bekommt das Loslassen)
    if (!startDialog) {                                  // nach dem Laden (seg3:08d7)
        ApplySavedGeld(map.game, v.fb.w, v.fb.h, geldData, money);
        ApplySavedUebersicht(map.game, v.fb.w, v.fb.h, ueberData, overview);
    }
    ui::Optionen options;
    ui::Gebaeude buildings;
    const ui::GebaeudeContext bctx{ gebData, map, gd, buildData.houses, hud.font };
    const ui::UebersichtContext uctx{ ueberData, map, buildData.houses, hud.font };
    ui::Dateimenue files;
    ui::Ende quitBox;
    ui::Kompass compass;                                // Kompass (Eckknopf unten rechts, DS:6620)
    ui::Pause pause;                                    // Pause (Werkzeugknopf 1, TPauseform)
    bool demolishTool = false;                          // Abrisswerkzeug (DS:6056 = 8)
    int terrainTool = 0;
    int toolAnim = 0;                                    // DS:6FD4: Bild des Werkzeugcursors 0..7, je Takt weiter (seg19:12b5/13f1)
    ui::ToolMarks toolMarks; int markX = 0, markY = 0, markTX = 0, markTY = 0;   // seg19:124f: Werkzeugmarken als Sprites
    ui::Auktion auctionWin;                             // Auktionsfenster (TAuktionsform), Spiellogik game/auction.h
    game::AuctionState auction;
    double auctionTick = 0, auctionSold = 0;
    ui::Credits credits;                                // INFO (TCreditform), aus den Optionen
    ui::Bestenliste topList;                            // Bestenliste (Thighscoreform), aus den Optionen
    ui::SabotageMenu sabo;                              // Sabotagemenue (TSabowin), Werkzeugknopf 21
    bool saboTarget = false;                            // Zielmodus der Sabotage (DS:6056 = 0x15)                                // Gelaende heben (DS:6056 = 6) bzw. senken (7), sonst 0
    bool roadTool = false, roadDrag = false; int roadX = 0, roadY = 0, roadEndX = 0, roadEndY = 0;
    std::string loadPath; bool newGame = false, quitGame = false;
    bool edgeScroll = cfg.edgeScroll;
    FuzzPlayer fuzz; const bool fuzzOn = !cfg.fuzz.empty();
    if (fuzzOn) {                                        // Gleichschritt-Test: fester Seed, feste Phase, 640 x 480
        if (!fuzz.Load(cfg.fuzz)) throw data::Error("Eingabeskript nicht lesbar: " + cfg.fuzz);
        fuzz.out = cfg.fuzzOut.empty() ? std::string(".") : cfg.fuzzOut;
        if (cfg.hasSeed) rng.seed = cfg.seed;
        if (cfg.countD >= 0) { sim.dayTicks = (uint16_t)cfg.countD; sim.subTicks = (uint16_t)cfg.countS; }
        if (cfg.unpauseAt >= 0) map.game.Ds(0x0067)[0] = 1;
        edgeScroll = false;
        v.fb.Resize(cfg.fuzzW, cfg.fuzzH); PlaceStartView(cfg, map, v); v.Clamp();   // Ausschnitt fuer 640 x 480 (--fuzz-size) neu
        if (!startDialog) {                              // Fensterlagen erneut, jetzt an 640 x 480 gekappt statt an der
            ApplySavedGeld(map.game, v.fb.w, v.fb.h, geldData, money);           // Fenstergroesse beim Start (ai3: Geld-
            ApplySavedUebersicht(map.game, v.fb.w, v.fb.h, ueberData, overview); // menue 360 statt 199; G25)
        }
        FILE* lf = fopen((fuzz.out + "/log.txt").c_str(), "w"); if (lf) fclose(lf);
    }
    if (!cfg.hasCam && cfg.rot < 0) {                   // seg5:074d -> 0697 (nach der letzten PlaceStartView)
        int m408 = 0, m40a = 0; OriginAfterLoad(map.game, &m408, &m40a); NoteMain(v, m408, m40a); SyncBars(v.rot);
    }
    bool fuzzTick = false, fuzzDump = false;
    double last = platform::Seconds(), fpsTime = 0; int frames = 0;
    bool viewSeen = false; int viewCX = 0, viewCY = 0, viewRot = 0;   // Ausschnitt des letzten Bilds (seg18:6c8b)
    bool overviewJump = false;                          // der Ausschnitt kam in diesem Durchlauf aus der Uebersichtskarte
    for (;;) {
        if (fuzzOn) {
            if (fuzz.step >= fuzz.steps.size()) break;
            platform::Input pin; platform::Poll(pin);        // Fenster am Leben halten; Eingaben verworfen
            if (pin.quit) break;
            const FuzzPlayer::Step& fs = fuzz.steps[fuzz.step];
            in.dragDX = in.dragDY = 0; in.leftPressed = in.leftReleased = in.leftDouble = in.rightPressed = in.rightReleased = false; in.key = 0; in.vk = 0;
            in.vkShift = in.vkAlt = in.vkCtrl = false; in.hasFocus = true; in.mouseInside = true;
            fuzzTick = false;
            if (fuzz.ev < fs.ev.size()) {
                // Der Aufzeichner setzt fuer alle Eingaben eines Schritts SetCursorPos, bevor das Original sie verarbeitet;
                // die Kartenwerkzeuge fragen GetCursorPos ab (seg4:3d8d/3dad) und sehen daher die letzte Mausstelle
                if (fuzz.ev == 0)
                    for (size_t q = fs.ev.size(); q-- > 0;) if (fs.ev[q].kind < 5) { fuzz.cx = fs.ev[q].x; fuzz.cy = fs.ev[q].y; break; }
                const FuzzPlayer::Ev& e = fs.ev[fuzz.ev++];
                if (e.kind == 5) { in.vk = e.x; if (e.x == 27 || e.x == 13 || e.x == 37 || e.x == 39) in.key = e.x; }
                else if (e.kind == 6) fuzz.focus = e.x != 0;
                // "cursor x y": der Aufzeichner hat den Zeiger schon gesetzt (SetCursorPos), die Nachrichten des Schritts
                // kommen aber erst einen oder mehr Takte spaeter an ('shift'): bis dahin sehen nur die Stellen, die
                // GetCursorPos abfragen (Werkzeugmarken seg19:124f, Hinweise), die neue Lage (G45: 88_60, 89_60)
                else if (e.kind == 7) { fuzz.cx = e.x; fuzz.cy = e.y; }
                else {
                    if (fuzz.right) { in.dragDX = (e.x - fuzz.x) * v.scale; in.dragDY = (e.y - fuzz.y) * v.scale; }
                    fuzz.x = e.x; fuzz.y = e.y;
                    if (e.kind == 1) { fuzz.left = true; in.leftPressed = true; }
                    if (e.kind == 2) { fuzz.left = false; in.leftReleased = true; }
                    if (e.kind == 3) { fuzz.right = true; in.rightPressed = true; }
                    if (e.kind == 4) { fuzz.right = false; in.rightReleased = true; }
                }
            } else if (fuzz.ticksDone < fs.ticks) { fuzz.ticksDone++; fuzzTick = true; }
            in.leftDown = fuzz.left; in.dragging = fuzz.right; in.hasFocus = fuzz.focus;
            in.mouseX = (v.winW - v.fb.w * v.scale) / 2 + fuzz.x * v.scale + v.scale / 2;
            in.mouseY = (v.winH - v.fb.h * v.scale) / 2 + fuzz.y * v.scale + v.scale / 2;
            fuzzDump = fuzz.ev >= fs.ev.size() && fuzz.ticksDone >= fs.ticks;
        } else platform::Poll(in);
        if (in.quit) break;
        // Zeigerstelle dieses Durchlaufs (GetCursorPos des Originals) fuer die Werkzeugmarken: modale Fenster leeren
        // "in" weiter unten, seg18:7fb1 (spritesAfterView) braucht die Stelle aber auch danach
        // Im Abspielmodus ist das die vom Aufzeichner gesetzte Stelle (fuzz.cx/cy): am Ende der Eingaben eines Schritts
        // gleich der letzten Mausstelle, nach "cursor" schon vorher die des naechsten Schritts.
        const int ptrX = fuzzOn ? (v.winW - v.fb.w * v.scale) / 2 + fuzz.cx * v.scale + v.scale / 2 : in.mouseX;
        const int ptrY = fuzzOn ? (v.winH - v.fb.h * v.scale) / 2 + fuzz.cy * v.scale + v.scale / 2 : in.mouseY;
        double now = platform::Seconds(), dt = std::min(0.1, now - last); last = now;
        if (fuzzOn) dt = fuzzTick ? 0.1 : 0.0;
        const double msgTimeBefore = hudState.messageTime;

        int ww, wh; platform::WindowPixels(ww, wh);
        if (!fuzzOn && (ww != v.winW || wh != v.winH)) { v.winW = ww; v.winH = wh; v.SetScale(v.scale); }
        if (in.scalePressed) v.SetScale(in.scalePressed);
        // Port-Tasten M (Randrollen) und E (Drehen) gehoeren dem Hauptschirm: weiter unten bei dessen Tasten, damit
        // modale Fenster (Dateimenue mit Namensfeld, Rueckfrage, Pause, Meldung, ...) sie wie im Original sperren
        if (!cfg.hud) {
            if (in.toggleEdgeScroll) edgeScroll = !edgeScroll;
            if (in.rotatePressed) RotateView(v, map.game, in.rotatePressed);   // seg3:254d
        }

        // Logik im festen Takt: je Takt ein Timer-Ereignis des Originals (seg5:1e9b)
        const int ticks = (files.visible || quitBox.visible || pause.visible || auctionWin.visible || schluss.mode != video::Schluss::NONE) ? 0 : fuzzOn ? (fuzzTick ? 1 : 0) : clock.Advance(dt);
        if (fuzzOn && fuzzTick) {                          // Gleichschritt-Test: Takte zaehlen, Pause wie holiday_tool --unpause
            if (fuzz.tickCount == cfg.unpauseAt) map.game.Ds(0x0067)[0] = 0;
            fuzz.tickCount++;
        }   // das Dateimenue haelt das Spiel an (seg9:12c2)
        // seg19:124f: Werkzeugmarken als Hilfssprites (je Takt seg5:2425 und am Ende von seg18:7fb1)
        auto updateMarks = [&]() {
            ui::ToolMarkInput mi;
            mi.tool = (buildMenu.visible || buildMenu.armed) ? buildMenu.cat : roadTool ? 0x10 : demolishTool ? 8
                    : terrainTool ? terrainTool : (saboTarget || sabo.visible) ? 0x15 : 0x16;   // 0x15 schon mit dem Knopf (seg3:2f8e, G28)
            mi.building = buildMenu.building; mi.sabotageKind = sabo.kind;
            // seg4:39c2: Mauslage auf das Kartenbild begrenzt (x 0..Breite, y 0..Hoehe des Hauptbilds +0x184)
            const int rawX = (ptrX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, rawY = (ptrY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            const int px = rawX, py = rawY, pyT = rawY - 16;   // seg4:3dad: 16 Pixel hoeher; begrenzt wird in PickCellSeg4
            int ci, cj;                                   // GetCursorPos zur Taktzeit: seg4:3d8d bzw. 16 Pixel hoeher seg4:3dad
            // seg4:39c2 liefert die Zelle auch ausserhalb der Karte (z. B. 251/123, 32_80); erst seg19:0014 begrenzt auf
            // 0..250. PickCellSeg4 setzt die Zelle ebenso und meldet nur zusaetzlich, ob sie in der Karte liegt.
            const bool seg4 = (map.game.U8(0x007c) & 3) == (v.rot & 3);
            ci = markX; cj = markY;
            if (PickAt(v, gd, map, px, py, ci, cj) || seg4) { markX = ci; markY = cj; }
            ci = markTX; cj = markTY;
            if (PickAt(v, gd, map, px, pyT, ci, cj) || seg4) { markTX = ci; markTY = cj; }
            mi.cellX = terrainTool ? markTX : markX; mi.cellY = terrainTool ? markTY : markY;
            mi.roadDrag = roadDrag && roadTool;
            if (mi.roadDrag)
                for (const render::CellOverlay& o : RoadPreview(map, gd, buildData.houses, v.rot, roadX, roadY, roadEndX, roadEndY))
                    mi.roadCells.push_back({ o.i, o.j });
            ui::UpdateToolMarks(map, gd, buildData.houses, saboKinds, v.rot, toolMarks, mi);
            toolAnim = toolMarks.anim;
        };
        // seg18:7fb1 (nach dem Drehen seg3:254d, jedem Rollschritt seg5:07dc und beim Einschalten der Animationen):
        // Sprites auf die Blickrichtung (seg18:7a14), bei laufenden Sprites sichtbare Gebaeude (seg19:2373) und Marken
        auto spritesAfterView = [&]() {
            game::ReorientSprites(map, gd);
            if (map.game.U8(0x0054) != 0 && map.game.U8(0x0056) == 1) {
                game::SpawnStats ms; game::SpawnVisibleSprites(map, gd, rng, ms);
                render::CollectSprites(map, gd);                     // seg18:385d
                updateMarks();
            }
        };
        // Hinweisfenster (THelpform) im Takt des Hauptschirms, seg5:1ec0..21e5, nur mit Buttonhilfe (DS:0060): je Block
        // muss das Fenster den Fokus haben und freigegeben sein (+0x2A); Geldmenue-Seiten (seg15:0294), Darstellungen der
        // Uebersicht (seg24:02e9), Werkzeugknopf unter dem Zeiger (seg4:394e) - der letzte Treffer gilt, sonst verbergen
        // (seg9:3ead). Die Zeigerstelle kommt aus GetCursorPos.
        auto updateHint = [&]() {
            if (!cfg.hud || !map.game.U8(0x0060)) return;                // seg5:1ec0: ohne Buttonhilfe bleibt alles, wie es ist
            const int hx = fuzzOn ? fuzz.cx : (in.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale;
            const int hy = fuzzOn ? fuzz.cy : (in.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            // seg3:2970 sperrt alle anderen Fenster, solange Optionen, bleibende Infobox, Dateimenue, Pause, Rueckfrage,
            // Auktion oder Schlussbild offen sind
            const bool locked = options.visible || (infobox.visible && infobox.persistent) || files.visible || pause.visible ||
                                quitBox.visible || auctionWin.visible || schluss.mode != video::Schluss::NONE;
            int k = 0, x = 0, y = 0;
            hudState.help.clear();
            if (locked) return;
            if (focusWin == Z_GELD && ui::GeldmenueHelp(money, geldData, hx, hy, k, x, y) && (size_t)(5 + k) < hud.panelHelp.size()) {
                hudState.help = hud.panelHelp[(size_t)(5 + k)]; hudState.helpX = x; hudState.helpY = y;
            }
            if (focusWin == Z_UEBER && ui::UebersichtHelp(overview, ueberData, hx, hy, k, x, y) && (size_t)k < hud.panelHelp.size()) {
                hudState.help = hud.panelHelp[(size_t)k]; hudState.helpX = x; hudState.helpY = y;
            }
            // seg5:2157: Zeiger (GetCursorPos) in Hoehe der Knopfleiste (Top + 0x22 .. Top + 0x3B) und im Fenster; den Knopf
            // bestimmt seg4:394e aber aus DS:7044, der letzten Mausstelle, die der Hauptschirm selbst gemeldet bekam -
            // liegt der Kompass ueber dem Knopf, gilt die Stelle davor (35_60: Hinweis zu Knopf 2 statt 21)
            int n = (hy >= 0x22 && hy <= 0x3b && hx >= 0 && hx <= v.fb.w) ? ui::ToolButtonAtX(mainMouseX) : -1;
            if (n == hudState.lockedButton) n = -1;                       // 1997 seg4:363c: no help text for the locked button
            if (focusWin == F_MAIN && n >= 0 && (size_t)n < hud.buttonHelp.size()) {
                hudState.help = hud.buttonHelp[(size_t)n]; hudState.helpX = ui::ToolButtonLeft(n); hudState.helpY = 0x3b;
            }
        };
        for (int t = 0; t < ticks; t++) {
            updateHint();
            sim.messageHidden = !tvAllowed;                 // 1997: Spiel laeuft trotz DS:0067, solange kein Fenster da ist
            sim.tutorialEndFix = !fuzzOn && fixes::Enabled("tutorial_ende_1996");
            map.game.tvSpeaking = video::FernseherSpeaking(tvMedia);   // seg10:1b3e: Zuege der Sprecherin im Takt
            const bool newDay = sim.Tick(map, gd, buildData.houses, rng);
            if (map.game.U8(0x0054) != 0 && map.game.U8(0x0056) == 1) updateMarks();   // seg5:2425: Werkzeugmarken (seg19:124f)
            if (map.game.gameEnded && cfg.hud) {            // seg2:0512 -> seg14:1016: Spielende, Spiel steht (seg5:24a0)
                map.game.gameEnded = false;
                if (map.game.highscorePending) {            // seg2:058d -> seg9:1bdf (1997 seg14:0495): Bestenliste
                    map.game.highscorePending = false;      // (Abspieltests schreiben nicht in den Spielordner)
                    if (cfg.fuzz.empty())
                        ui::EnterHighscore(topList, map.game.U8(0x006e), map.game.highscoreName, ui::HighscoreDate(),
                                           map.game.highscoreScore, data::FormatPrice(buildData.houses, map.game.highscoreWorth));
                }
                video::FernseherStop(tvMedia); map.game.Ds(0x0067)[0] = 0;   // Meldungsfenster zu (seg10:077a)
                video::StartSpielende(schluss, map.game);
            }
            if (newDay) audio::MusicStep();                 // seg5:2285: beim Tageswechsel Stueck zu Ende? naechstes
            for (uint8_t b : map.game.unlocks) ui::AddToBauMenue(buildMenu, buildData, gd, b);   // seg4:23f8 (Freigaben)
            map.game.unlocks.clear();
            if (map.game.offerPosted) { map.game.offerPosted = false; game::AuctionOfferPosted(auction); }   // seg6:08ac
            if (map.game.messageOpened) {                     // seg10:12e9: Meldung hat angehalten
                tvAllowed = true;
                if (cfg.hud) video::FernseherNewMessage(tvMedia, tvData, map.game);   // seg10:0a54: Sprache, Film
            }
        }
        if ((terrainTool || demolishTool || saboTarget || sabo.visible) && !(map.game.U8(0x0054) != 0 && map.game.U8(0x0056) == 1)) toolAnim = (toolAnim + ticks) % 8;   // sonst DS:6FD4 aus den Werkzeugmarken
        audio::Apply(audio::ReadSettings(map.game));        // Optionen: Musik/Geraeusche/Sprache an, Lautstaerken
        if (!ui::MeldungOpen(map.game) && (tvMedia.active || tvMedia.filmRunning)) video::FernseherStop(tvMedia);

        if (cfg.hud && files.visible) {                 // Dateimenue: alle anderen Fenster gesperrt (seg3:2970)
            int mx = (in.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, my = (in.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            ui::DateimenueEvents fev = ui::UpdateDateimenue(files, map.game, mx, my, in.leftPressed, in.leftReleased, in.leftDown,
                                                            in.leftDouble, in.vk, in.vkShift, v.fb.w, v.fb.h);
            if (!fev.message.empty()) { hudState.message = fev.message; hudState.messageTime = 2.0; }
            loadPath = fev.load; newGame = fev.newGame;
            if (fev.quit) ui::OpenEnde(quitBox, v.fb.w, v.fb.h);   // Beenden: Rueckfrage (DS:6612)
            if (!fev.askDelete.empty()) {                // extended version, seg9:110c: MessageDlg (mtConfirmation, OK/Cancel)
                // the replay (Gleichschritt test) answers OK without a window
                if (fuzzOn || platform::ConfirmBox("Best\xc3\xa4tigen", "Wirklich loeschen?")) ui::DeleteSaveGame(files, fev.askDelete);
            }
            const bool focus = in.hasFocus;
            in = platform::Input(); in.hasFocus = focus; in.mouseX = in.mouseY = -100000;
        }
        if (cfg.hud && tvAllowed && ui::MeldungOpen(map.game)) {   // Meldungsfenster: Spiel steht, andere Fenster gesperrt
            int mx = (in.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, my = (in.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            if (in.key || in.vk) video::FernseherKey(tvMedia);   // seg10:26b7
            ui::MeldungEvents tev = ui::UpdateMeldung(tv, map.game, mx, my, in.leftPressed, in.leftReleased, in.leftDown,
                                                      in.key, in.vk, v.fb.w, v.fb.h);
            if (in.leftPressed && tev.mouseOver) video::FernseherStop(tvMedia);   // seg10:15e6 / 1939
            if (tev.closed) { video::FernseherStop(tvMedia); audio::Sound(audio::SND_ZU); }   // seg10:077a
            else if (video::FernseherTick(tvMedia, dt)) {   // seg10:1b3e: nach Sprache und Film schliesst es sich
                map.game.Ds(0x0067)[0] = 0; tvView.saved = false; audio::Sound(audio::SND_ZU);
            }
            if (tev.jump) {                             // Ort zeigen; der Port merkt sich die Ansicht fuer "zurueck"
                if (!tvView.saved) { tvView.saved = true; tvView.x = v.camX; tvView.y = v.camY; tvView.rot = v.rot; }
                v.CenterOnMapCell(tev.jumpI, tev.jumpJ);
            }
            if (tev.jumpBack && tvView.saved && tvView.rot == v.rot) { v.camX = tvView.x; v.camY = tvView.y; v.Clamp(); }
            if (tev.jumpBack || tev.closed) tvView.saved = false;
            const bool focus = in.hasFocus;
            in = platform::Input(); in.hasFocus = focus; in.mouseX = in.mouseY = -100000;
        }
        if (cfg.hud) {                                  // Auktion (seg6): Timer2/3/1, Maus, Tasten nach game/auction.h
            game::AuctionEvents aev;
            const data::HouseTables& hh = buildData.houses;
            auto handle = [&](game::AuctionEvents& e) {
                if (e.opened) { ui::OpenAuktion(auctionWin, v.fb.w, v.fb.h); auctionTick = 0; }
                if (e.closed) ui::CloseAuktion(auctionWin);
                if (e.raisedBy) { auctionWin.raising = true; auctionWin.raiseStep = 0; auctionWin.raiseTime = 0;
                                  auctionWin.raiseRow = map.game.U16(0x6596); }
                if (e.animDrawn) { auctionWin.animA = e.animA; auctionWin.animB = e.animB; auctionWin.animC = e.animC; }
                if (e.sold) auctionSold = 0;
                if (e.hammerSound) audio::Sound(audio::SND_AUKHA);                         // seg6:03b5
                if (e.phaseChanged >= 1 && e.phaseChanged <= 3) audio::Sound(audio::SND_ZUM1 + e.phaseChanged - 1);   // seg6:19e0 ff.
                if (e.message >= 1 && e.message <= (int)hh.errors.size()) { hudState.message = hh.errors[(size_t)e.message - 1]; hudState.messageTime = 2.0; }
                e = game::AuctionEvents();
            };
            if (auction.timer2) { game::AuctionTimer2(map, gd, hh, rng, auction, tvAllowed && ui::MeldungOpen(map.game), aev); handle(aev); }
            if (auctionWin.raising) {                       // seg6:15ef: 22 Schritte zu 25 ms, Timer3 steht solange
                auctionWin.raiseTime += dt;
                while (auctionWin.raiseTime >= 0.025 && auctionWin.raising) {
                    auctionWin.raiseTime -= 0.025;
                    if (++auctionWin.raiseStep > 22) auctionWin.raising = false;
                }
            }
            if (auction.timer3 && !auctionWin.raising) {    // seg6:1973 alle 100 ms
                auctionTick += dt;
                while (auctionTick >= 0.1 && auction.timer3 && !auctionWin.raising) {
                    auctionTick -= 0.1;
                    game::AuctionTimer3(map, gd, hh, rng, auction, (uint32_t)(platform::Seconds() * 1000.0) + 1000u,
                                        auctionWin.visible, aev);
                    handle(aev);
                }
            }
            if (auction.timer1) {                           // seg6:190d nach 3000 ms: Zuschlag
                auctionSold += dt;
                if (auctionSold >= 3.0) { game::AuctionTimer1(map, gd, hh, rng, auction, aev); handle(aev); }
            }
            if (auctionWin.visible) {                       // Fenster: alle anderen gesperrt
                int mx = (in.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, my = (in.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
                bool titleBar = false;
                const int region = ui::AuktionRegion(auctionWin, mx, my, titleBar);
                if (in.leftPressed && region) {
                    auctionWin.pressed = region; auctionWin.titleBar = titleBar;
                    auctionWin.grabX = mx - auctionWin.left; auctionWin.grabY = my - auctionWin.top;
                    game::AuctionMouseDown(map, gd, hh, rng, auction, titleBar, region, in.leftDouble, aev); handle(aev);
                }
                if (in.leftDown && auctionWin.pressed == game::AUCTION_TITLE) {   // seg6:1c4d: ziehen
                    auctionWin.left = std::max(0, std::min(v.fb.w - 0x154, mx - auctionWin.grabX));
                    auctionWin.top = std::max(0, std::min(v.fb.h - 0x10, my - auctionWin.grabY));
                }
                if (in.leftReleased && auctionWin.pressed) {
                    const bool tb = auctionWin.titleBar;
                    auctionWin.pressed = 0;
                    game::AuctionMouseUp(map, gd, hh, rng, auction, tb, region, aev); handle(aev);
                }
                if (in.vk) { game::AuctionKey(map, gd, hh, rng, auction, in.vk, in.vkShift ? 1 : 0, aev); handle(aev); }
                const bool focus = in.hasFocus;
                in = platform::Input(); in.hasFocus = focus; in.mouseX = in.mouseY = -100000;
            }
        }
        if (cfg.hud && credits.visible) {               // INFO: alles darunter gesperrt
            int mx = (in.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, my = (in.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            ui::UpdateCredits(credits, mx, my, in.leftPressed, in.leftReleased, in.key);
            const bool focus = in.hasFocus;
            in = platform::Input(); in.hasFocus = focus; in.mouseX = in.mouseY = -100000;
        }
        if (cfg.hud && topList.visible) {               // Bestenliste: Optionen und Rahmen gesperrt (seg13:0175)
            int mx = (in.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, my = (in.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            ui::UpdateBestenliste(topList, mx, my, in.leftPressed, in.leftReleased, in.key);
            const bool focus = in.hasFocus;
            in = platform::Input(); in.hasFocus = focus; in.mouseX = in.mouseY = -100000;
        }
        const bool quitWasOpen = quitBox.visible;          // Esc/Q nicht im selben Durchlauf wieder oeffnen
        if (cfg.hud && pause.visible) {                 // Pause: Spiel steht, Klick ins Bild oder Taste schliesst (seg9:3bac)
            int mx = (in.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, my = (in.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            ui::UpdatePause(pause, mx, my, in.leftPressed, in.vk);
            const bool focus = in.hasFocus;
            in = platform::Input(); in.hasFocus = focus; in.mouseX = in.mouseY = -100000;
        }
        if (cfg.hud && quitBox.visible) {               // Beenden-Rueckfrage: Spiel steht, andere Fenster gesperrt
            int mx = (in.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, my = (in.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            ui::EndeEvents eev = ui::UpdateEnde(quitBox, mx, my, in.leftPressed, in.leftReleased, in.leftDown, in.key, in.vk, v.fb.w, v.fb.h);
            if (eev.quit) { ui::WriteSaveGame(map.game, "Last"); quitGame = true; }   // seg5:395f: Last.map, Ende
            const bool focus = in.hasFocus;
            in = platform::Input(); in.hasFocus = focus; in.mouseX = in.mouseY = -100000;
        }
        if (cfg.hud && schluss.mode != video::Schluss::NONE) {   // Schlussform: Spiel steht, andere Fenster gesperrt
            int mx = (in.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, my = (in.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            video::SchlussEvents sev = video::UpdateSchluss(schluss, map.game, dt, mx, my, in.leftPressed, in.leftReleased,
                                                            in.key != 0 || in.vk != 0, v.fb.w, v.fb.h);
            if (sev.newGame) newGame = true;                       // seg14:0201 -> seg3:25dc
            if (sev.highscore) ui::OpenBestenliste(topList, map.game.U8(0x006e), v.fb.w, v.fb.h);   // seg14:01b3
            if (sev.quit) { platform::Shutdown(); return 0; }      // nach ABEnde.avi: Halt(0)
            const bool focus = in.hasFocus;
            in = platform::Input(); in.hasFocus = focus; in.mouseX = in.mouseY = -100000;
        }
        if (!loadPath.empty() || newGame || quitGame) break;

        // Rahmen: Maus in Pufferkoordinaten (der Puffer liegt ganzzahlig skaliert in der Fenstermitte)
        ui::HudEvents ev;
        bool mainKeys = true;                           // die Taste dieses Durchlaufs geht an den Hauptschirm
        if (cfg.hud) {
            int mx = (in.mouseX - (v.winW - v.fb.w * v.scale) / 2) / v.scale, my = (in.mouseY - (v.winH - v.fb.h * v.scale) / 2) / v.scale;
            // Baumenue und Infobox liegen ueber dem Rahmen und bekommen Maus und Tasten zuerst
            // Kompass liegt immer oben (fsStayOnTop) und bekommt die Maus zuerst
            // seg3:2970: das Optionsfenster (Index 10, seg13:078e) und die bleibende Infobox (Index 7, seg8:1ec1) sperren
            // alle anderen Formulare der Tabelle DS:646C (SetEnabled seg30:1cb8), auch Hauptschirm, Kompass, Baumenue,
            // Geldmenue, Uebersicht und Sabotagemenue; seg3:29cc gibt sie beim Schliessen wieder frei. Ein gesperrtes Fenster
            // bekommt von Windows keine Maus. Aus dem Code, am Original nicht gemessen. Gepostete Nachrichten erreichen
            // gesperrte Fenster trotzdem - der Gleichschritt-Test (Aufzeichner mit PostMessage) laeuft deshalb ohne Sperre.
            const bool locked = (!fuzzOn || cfg.fuzzLock) && (options.visible || (infobox.visible && infobox.persistent));
            // Aktivierung durch den Mausdruck: Windows aktiviert das Fenster unter dem Zeiger (WM_MOUSEACTIVATE liefert im
            // Original MA_ACTIVATE, alle Formulare gehoeren dem Anwendungsfenster), es kommt vor die anderen normalen
            // Fenster und bekommt den Fokus. Am Original gemessen: Hauptschirm aktiviert -> er liegt vor Baumenue bzw.
            // Geldmenue, die offen bleiben und nicht zurueckkommen; Baumenue aktiviert -> es liegt vor dem Hauptschirm.
            // Gepostete Nachrichten aktivieren nichts, daher nicht im Gleichschritt-Test; Schalter fenster_vorn_halten.
            enum { CW_NONE = -1, CW_MAIN = 100, CW_TOP = 101 };
            const bool activate = (!fuzzOn || cfg.fuzzActivate) && !fixes::Enabled("fenster_vorn_halten");
            int clickWin = CW_NONE;
            // Die Anwendung wird wieder aktiv (Application-Ereignis, in Hintergrund.FormCreate seg1:3a4d gesetzt, und
            // Hintergrund.FormActivate -> seg1:2241; nur bei laufendem Spiel, DS:00A0 = 1 aus seg5:283e): seg3:2a5a gibt
            // allen Formularen der Tabelle DS:646C der Reihe nach den Fokus (seg30:201c) und zuletzt dem Hauptschirm - er
            // liegt danach vor Uebersicht, Sabotagemenue, Geldmenue und Baumenue, die offen bleiben. Nicht bei bleibender
            // Infobox und Schlussbild (seg3:2a5e / 2a6a). Am Original gemessen (27.11., Hintergrund aktiviert): mit offenem
            // Geldmenue liegt der Hauptschirm danach davor; auch bei offenem Optionsfenster kommt der (gesperrte)
            // Hauptschirm vor die Uebersicht. In den Gleichschritt-Aufnahmen zu sehen, wenn ein fremdes Fenster den
            // Vordergrund nahm und zurueckgab (G37, G38). Gegenstueck im Port: das Programmfenster bekommt den Fokus
            // zurueck (auch nach dem Verkleinern).
            if (activate && in.hasFocus && !hadFocus && !(infobox.visible && infobox.persistent) &&
                schluss.mode == video::Schluss::NONE) focusMain = true;
            hadFocus = in.hasFocus;
            const auto pressNow = [&]() { return in.leftPressed || in.rightPressed; };
            const bool pressRaw = pressNow();
            const ui::KompassEvents kev = ui::UpdateKompass(compass, v.rot, mx, my, in.leftPressed && !locked, in.leftReleased, in.leftDown,
                                                            v.fb.w, v.fb.h);
            if (kev.rotate >= 0) RotateView(v, map.game, (kev.rotate - v.rot) & 3);   // seg8:29e3 ff. -> seg3:254d
            if (kev.mouseOver && pressRaw && !locked) clickWin = CW_TOP;   // Klick auf den Kompass
            if (kev.mouseOver) in.leftPressed = in.rightPressed = false;
            // Das Hinweisfenster liegt ueber allem (fsStayOnTop) und ist gesperrt (Enabled = False): ein Klick darauf geht
            // verloren (51_60: Rechtsklick 135/71 auf den Hinweis zu Knopf 1, das Original rollt nicht)
            const bool overHelp = !hudState.help.empty() && ui::HelpRect(v.fb, hudState).Has(mx, my);
            if (overHelp) in.leftPressed = in.rightPressed = false;
            const bool wasGeld = money.visible, wasUeber = overview.visible, wasSabo = sabo.visible;
            bool gebShown = false;                           // Gebaeudeuebersicht in diesem Durchlauf gezeigt (Show)
            const int bauOpens = buildMenu.opens, bauCloses = buildMenu.closes;
            buildMenu.behind = buildMenu.visible && !zAbove(Z_BAU);
            // Tasten gehen an das oberste offene Fenster: Optionen und Infobox (immer oben), sonst das oberste normale
            // Fenster vor dem Hauptschirm (auch die Gebaeudeuebersicht), sonst der Hauptschirm (der Aufzeichner des
            // Gleichschritt-Tests schickt Tasten ebenso an das oberste Fenster, tools/original.py post_batch)
            enum { K_MAIN = -1, K_OPT = 100, K_INFO };
            const int keyWin = options.visible ? K_OPT : infobox.visible ? K_INFO
                             : !zTop.empty() ? zTop.back() : K_MAIN;
            const auto keyOf = [&](int w) { return keyWin == w ? in.key : 0; };
            const auto vkOf = [&](int w) { return keyWin == w ? in.vk : 0; };
            ui::InfoboxEvents iev = ui::UpdateInfobox(infobox, ictx, mx, my, in.leftPressed, in.leftReleased, keyOf(K_INFO));
            if (iev.message >= 1 && iev.message <= (int)buildData.houses.errors.size()) {   // seg7:232d
                hudState.message = buildData.houses.errors[(size_t)iev.message - 1]; hudState.messageTime = 2.0;
            }
            options.track = audio::Music().track;            // DS:6EFA steht im Tonmodul (laeuft auch ohne Fenster weiter)
            ui::OptionenEvents oev = ui::UpdateOptionen(options, optData, map.game, mx, my,
                in.leftPressed && !iev.mouseOver, in.leftReleased, keyOf(K_OPT), in.leftDown, vkOf(K_OPT), in.vkAlt, in.vkCtrl);
            for (int k = 0; k < 7; k++) audio::Music().tracks[k] = options.tracks[k] != 0;   // DS:6EF2..6EF8
            if (options.track != audio::Music().track) audio::SelectTrack(options.track);    // seg13:0394
            if (oev.info) ui::OpenCredits(credits, v.fb.w, v.fb.h);
            if (oev.top) ui::OpenBestenliste(topList, map.game.U8(0x006e), v.fb.w, v.fb.h);   // Ziel DS:006E
            if (oev.animations >= 0) {                     // seg13:05cb: Animationen (DS:0055) umgeschaltet
                game::SetSpritesShown(map, oev.animations != 0);   // an seg18:7f4a, aus seg18:7ee3
                if (oev.animations) spritesAfterView();       // seg18:7fb1
            }
            if (pressNow() && clickWin == CW_NONE && (iev.mouseOver || oev.mouseOver)) clickWin = CW_TOP;
            if (locked) in.leftPressed = in.rightPressed = false;   // alles ausser Infobox und Optionen ist gesperrt
            // Normale Fenster von oben nach unten: der Druck geht an das oberste unter dem Zeiger. Ein Fenster hinter dem
            // Hauptschirm bleibt offen, bekommt aber weder Maus noch Tasten.
            buildMenu.noHotels = ui::HotelsLocked(map.game.U8(0x006e));          // extended version, B & B only
            hudState.lockedButton = buildMenu.noHotels ? (int)ui::HOTEL_CAT : -1;
            ui::BauMenueEvents mev; ui::GeldmenueEvents gev; ui::UebersichtEvents uev; ui::SabotageEvents sev; ui::GebaeudeEvents bev;
            bool over = iev.mouseOver || oev.mouseOver;
            int zOrder[Z_COUNT], zN = 0;
            for (size_t k = zTop.size(); k-- > 0;) zOrder[zN++] = zTop[k];
            for (int w = 0; w < Z_COUNT; w++) if (!zAbove(w)) zOrder[zN++] = w;
            for (int k = 0; k < Z_COUNT; k++) {
                const int w = zOrder[k];
                const bool press = in.leftPressed && !over;
                if (w == Z_BAU) {
                    mev = ui::UpdateBauMenue(buildMenu, buildData, mx, my, press, in.leftReleased, in.leftDouble, keyOf(Z_BAU),
                                             fuzzOn ? fuzz.cx : mx, fuzzOn ? fuzz.cy : my, v.fb.w, v.fb.h);   // Ziehen ueber GetCursorPos
                    if (mev.switchTo) ui::BauMenueButton(buildMenu, buildData, mev.switchTo, v.fb.w, v.fb.h);
                    if (pressNow() && clickWin == CW_NONE && !over && mev.mouseOver) clickWin = w;
                    over = over || mev.mouseOver;
                } else if (w == Z_GELD) {
                    const bool hidden = money.visible && !zAbove(Z_GELD);
                    if (hidden) money.visible = false;   // verdeckt: keine Maus, keine Tasten
                    gev = ui::UpdateGeldmenue(money, gctx, mx, my, press, in.leftReleased, keyOf(Z_GELD), in.leftDown, v.fb.w, v.fb.h,
                                              vkOf(Z_GELD), in.vkAlt);
                    if (hidden) money.visible = true;
                    if (pressNow() && clickWin == CW_NONE && !over && gev.mouseOver) clickWin = w;
                    over = over || gev.mouseOver;
                } else if (w == Z_UEBER) {
                    const bool hidden = overview.visible && !zAbove(Z_UEBER);
                    if (hidden) overview.visible = false;
                    uev = ui::UpdateUebersicht(overview, uctx, mx, my, press, in.leftReleased, keyOf(Z_UEBER), in.leftDown, dt,
                                               v.fb.w, v.fb.h, vkOf(Z_UEBER), v.rot, in.rightPressed && !over,
                                               fuzzOn ? fuzz.cx : mx, fuzzOn ? fuzz.cy : my);
                    if (hidden) overview.visible = true;
                    if (pressNow() && clickWin == CW_NONE && !over && uev.mouseOver) clickWin = w;
                    over = over || uev.mouseOver;
                } else if (w == Z_GEB) {
                    const bool hidden = buildings.visible && !zAbove(Z_GEB);
                    if (hidden) buildings.visible = false;
                    bev = ui::UpdateGebaeude(buildings, bctx, mx, my, press, in.leftReleased, keyOf(Z_GEB), vkOf(Z_GEB), in.leftDown,
                                             v.fb.w, v.fb.h);
                    if (hidden) buildings.visible = true;
                    if (pressNow() && clickWin == CW_NONE && !over && bev.mouseOver) clickWin = w;
                    over = over || bev.mouseOver;
                } else {
                    const bool hidden = sabo.visible && !zAbove(Z_SABO);
                    if (hidden) sabo.visible = false;
                    sev = ui::UpdateSabotage(sabo, mx, my, press, in.leftReleased, in.leftDown, keyOf(Z_SABO), v.fb.w, v.fb.h);
                    if (hidden) sabo.visible = true;
                    if (pressNow() && clickWin == CW_NONE && !over && sev.mouseOver) clickWin = w;
                    over = over || sev.mouseOver;
                }
            }
            // Leertaste in Baumenue, Geldmenue oder Uebersicht: Hauptschirm nach vorn, das Fenster bleibt offen dahinter
            // (seg4:3341, seg15:39f3, seg24:4de9 -> seg30:201c)
            if (in.vk == 0x20 && !in.vkAlt && (keyWin == Z_BAU || keyWin == Z_GELD || keyWin == Z_UEBER)) focusMain = true;
            if (uev.jump) {                          // MapBildMouseDown seg24:37f5 / MouseMove seg24:39b1: Haupt+0x408/+0x40A,
                int x0, y0, h;                         // dann seg5:05a7 -> 0697 (Ursprung) und neu zeichnen
                OriginFromMain(uev.m408, uev.m40a, x0, y0, h);
                if (gMain.rotated) {                   // seg5:05a7 -> 06f1 (DS:133E = 1): je +1 im Zaehler
                    y0 = (uev.m40a + 1000 - uev.m408 + 1) / 2 + 0x7d - 0x1f4;
                    x0 = (uev.m408 + 1000 + uev.m40a + 2) / 2 - 0x7e - 0x1f4;
                }
                SetViewOrigin(v, x0, y0, h ? render::HALF_W : 0); v.Clamp();
                NoteMain(v, uev.m408, uev.m40a); SyncBars(v.rot);
                overviewJump = true;
            }
            if (iev.overview || gev.overview) { ui::OpenGebaeude(buildings, v.fb.w, v.fb.h); gebShown = true; }
            if (bev.jump) v.CenterOnMapCell(bev.jumpI, bev.jumpJ);   // Springe hin (seg17:017f)
            if (bev.message >= 1 && bev.message <= (int)buildData.houses.errors.size()) {
                hudState.message = buildData.houses.errors[(size_t)bev.message - 1]; hudState.messageTime = 2.0;
            }
            if (sev.target) saboTarget = true;                                   // seg6:2f4e: DS:6056 = 0x15
            bool free = !over;
            if (pressNow() && clickWin == CW_NONE && free) clickWin = CW_MAIN;
            if (activate && clickWin == CW_MAIN) focusMain = true;
            // DS:7044: ButtonImageMouseMove (seg5:1952) und HauptbildMouseDown/Move (seg5:1984/1ae6) merken die Mausstelle,
            // wenn kein anderes Fenster ueber der Stelle liegt
            if (free && !kev.mouseOver && !overHelp && mx >= 0 &&
                ((my >= 0x22 && my < ui::HUD_HEIGHT && mx < v.fb.w) ||                                   // Knopfleiste
                 (my >= ui::HUD_HEIGHT && my < v.fb.h - ui::HUD_BOTTOM && mx < v.fb.w - ui::HUD_RIGHT)))       // Kartenbild ab y = 59
                mainMouseX = mx;
            ev = ui::UpdateHud(hudState, v.fb.w, v.fb.h, mx, my, in.leftDown && (free || hudState.scrollMode || hudState.dragThumb),
                               in.leftPressed && free, in.leftReleased, dt);
            // Tasten des Hauptschirms (FormKeyDown seg5:2e09; auch aus dem Kompass, seg8:3557), solange kein anderes
            // Fenster sie nimmt: Werkzeugknoepfe ueber seg5:2daa -> seg3:2c8b, Rollen seg5:2d4c (Haupt+0x408/+0x40A um
            // 2, mit Strg um 6), Drehen seg5:2d31 (Einfg/Num0: DS:7E[r] = r+1, Entf/Num-Komma: DS:82[r] = r-1),
            // Esc/Q und Alt+F4 die Beenden-Rueckfrage (seg5:2e2c / 315e).
            // Die Uebersichtskarte reicht nicht genutzte Tasten an den Hauptschirm weiter (seg24:4e0b), der Kompass alle (seg8:3557)
            mainKeys = keyWin == K_MAIN || (keyWin == K_INFO && !infobox.persistent) || (keyWin == Z_GELD && !gev.keyUsed) ||
                       (keyWin == Z_UEBER && !uev.keyUsed);
            const bool menuOpenKeys = !mainKeys;
            if (!menuOpenKeys && !quitWasOpen && !quitBox.visible && !files.visible) {
                if (in.toggleEdgeScroll) edgeScroll = !edgeScroll;
                if (in.rotatePressed) RotateView(v, map.game, in.rotatePressed);   // seg3:254d
            }
            // Baumenue FormKeyDown (seg4:3290, 1997 seg4:32a5) reicht F1-F12, 1-9 und Pause an seg5:2e09 weiter
            const bool bauForward = keyWin == Z_BAU && ((in.vk >= 0x70 && in.vk <= 0x7b) || (in.vk >= '1' && in.vk <= '9') ||
                                                        in.vk == 0x13);
            if ((!menuOpenKeys || bauForward) && !quitWasOpen && !quitBox.visible && !files.visible && in.vk) {
                const int k = in.vk;
                if (!in.vkCtrl && !in.vkAlt) {
                    static const int kBtn[][3] = { { '1', 'D', 0 }, { '2', 'P', 1 }, { 0x13, 0x13, 1 }, { '3', 'O', 2 },
                        { '4', 'N', 3 }, { '5', 'G', 4 }, { '6', 'U', 5 }, { 0xba, 0xba, 5 }, { '7', 'H', 6 }, { '8', 'S', 7 },
                        { '9', 'A', 8 }, { '0', 'Y', 0x15 }, { 0xdb, 'I', 0x16 } };
                    for (const auto& b : kBtn) if (k == b[0] || k == b[1]) ev.buttonClicked = b[2];
                    if (k >= 0x70 && k <= 0x7b) ev.buttonClicked = 9 + (k - 0x70);   // F1..F12 -> Knopf 9..20
                    if (ev.buttonClicked >= 0 && ev.buttonClicked == hudState.lockedButton) ev.buttonClicked = -1;   // 1997 seg5:2f3f: F2
                    if (k == 'Q') ui::OpenEnde(quitBox, v.fb.w, v.fb.h);
                    if (k == 0x2d || k == 0x60) RotateView(v, map.game, 1);   // seg5:2d31 -> seg3:254d (Ursprungszelle bleibt)
                    if (k == 0x2e || k == 0x6e) RotateView(v, map.game, 3);
                }
                if (!in.vkAlt) {
                    static const int kNav[][4] = { { 0x23, 0x61, -1, 1 }, { 0x28, 0x62, 0, 1 }, { 0x22, 0x63, 1, 1 }, { 0x25, 0x64, -1, 0 },
                        { 0x27, 0x66, 1, 0 }, { 0x24, 0x67, -1, -1 }, { 0x26, 0x68, 0, -1 }, { 0x21, 0x69, 1, -1 } };
                    const int f = in.vkCtrl ? 6 : 2;
                    for (const auto& n : kNav) if (k == n[0] || k == n[1]) { v.camX += n[2] * f * 32.0; v.camY += n[3] * f * 16.0; v.Clamp(); }
                }
                if (in.vkAlt && k == 0x73) ui::OpenEnde(quitBox, v.fb.w, v.fb.h);
            }
            if (ev.buttonClicked >= 0) audio::Sound(audio::SND_BUTTON_MI);   // seg3:2c8b Werkzeugknopf
            // seg3:2dac: ein noch nicht gedrueckter Knopf 6..22 (DS:651A[n] = 0) loest den alten (2be1) und ruft dabei immer
            // seg4:2c71 (das Baumenue ist Visible, auch geschlossen): Geraeusch "zu", Hauptschirm nach vorn (G26)
            const bool toolSwitch = ev.buttonClicked >= 6 && ev.buttonClicked <= 22 && ev.buttonClicked != hudState.activeButton;
            if (toolSwitch) {
                focusMain = true;
                if (hudState.activeButton == 21) ui::CloseSabotage(sabo);    // seg3:2bfb: altes Werkzeug Sabotage -> Menue verstecken
                if (!buildMenu.visible) audio::Sound(audio::SND_ZU);         // offen: CloseBauMenue spielt es
            }
            if (ev.buttonClicked == 1) ui::OpenPause(pause, v.fb.w, v.fb.h);   // Tasse: TPauseform (seg9:3a60)
            if (ev.cornerClicked) {                 // Umschalter Haupt+0x40C (seg5:0456): Kompass oeffnen/schliessen
                if (compass.visible) ui::CloseKompass(compass); else ui::OpenKompass(compass, v.fb.w);
            }
            hudState.cornerOn = compass.visible;
            if (ev.closeClicked && !quitBox.visible) ui::OpenEnde(quitBox, v.fb.w, v.fb.h);   // seg5:0480: Rueckfrage DS:6612
            if (ev.minimizeClicked) platform::Minimize();                                     // seg5:049e
            if (ev.buttonClicked == 3) {            // Nachrichten (seg3:2c8b): offen -> seg10:077a, sonst seg10:12e9(DS:6638)
                if (ui::MeldungOpen(map.game) && tvAllowed) {
                    map.game.Ds(0x0067)[0] = 0; tv.pressed = 0; video::FernseherStop(tvMedia); tvView.saved = false;
                } else if (map.game.U8(0x667c) == 0) {   // letzte Meldung zeigen, Spiel steht (DS:662E = 0, DS:0067 = 1);
                                                         // seg10:12ed: noch keine Meldung (DS:667C = 1) -> nur Knopf loesen (seg3:2ade)
                    map.game.Ds(0x662e)[0] = 0; map.game.Ds(0x0067)[0] = 1; tvAllowed = true;
                }
            }
            if (ev.buttonClicked == 2) {            // Optionen (seg13:0789) bzw. schliessen
                if (options.visible) ui::CloseOptionen(options); else ui::OpenOptionen(options, v.fb.w);
            }
            if (ev.buttonClicked == 5) {            // Uebersichtskarte (seg24:4079) bzw. schliessen (seg24:3f7f)
                if (overview.visible) ui::CloseUebersicht(overview);   // seg24:3f9c: Hauptschirm vorn
                else {                                 // seg24:4079: Ausschnitt aus Hauptschirm+0x408/+0x40A, (408 + 10) * 2 - W/2
                    int ox, oy; OverviewPosMain(v, ox, oy);
                    ui::OpenUebersicht(overview, uctx, ox, oy, v.fb.w, v.fb.h);
                }
            }
            if (ev.buttonClicked == 0) ui::OpenDateimenue(files, v.fb.w, v.fb.h);   // Dateimenue (seg9:12be)
            else if (ev.buttonClicked == 4) {       // Finanzen: oeffnen (seg15:2b11, schliesst die Infobox) bzw. schliessen
                if (money.visible) ui::CloseGeldmenue(money);
                else { ui::CloseInfobox(infobox); ui::OpenGeldmenue(money, gctx, v.fb.w); }
            } else if (ev.buttonClicked >= 0) ui::BauMenueButton(buildMenu, buildData, ev.buttonClicked, v.fb.w, v.fb.h);
            if (ev.buttonClicked == 16) roadTool = !roadTool;                  // Strassenwerkzeug (DS:6056 = 0x10)
            else if (ev.buttonClicked >= 6 && ev.buttonClicked <= 22) roadTool = false;
            if (ev.buttonClicked == 21) {           // Sabotage: gedrueckt (DS:651A[21]) -> Menue verstecken und Infomodus
                                                    // (seg3:2d8a -> 2b60), sonst DS:6056 = 0x15 und Menue zeigen (seg3:2f8e)
                // Im Gleichschritt-Test liegt das Menue wie im Original bei 300/167, auch wenn es ueber den Rand ragt
                if (hudState.activeButton == 21) ui::CloseSabotage(sabo);
                else ui::OpenSabotage(sabo, v.fb.w, v.fb.h, !fuzzOn && fixes::Enabled("sabotage_im_bild"));
                saboTarget = false;
            }
            else if (ev.buttonClicked >= 6 && ev.buttonClicked <= 22) saboTarget = false;
            // Gleichschritt-Test: die Kartenwerkzeuge und der Rechtsklick nehmen die Zeigerstelle (GetCursorPos), nicht die der Nachricht
            if (fuzzOn) { mx = fuzz.cx; my = fuzz.cy; }
            if (saboTarget && free && !ev.mouseOverFrame && in.leftPressed) {   // seg6:3d93 -> seg21:1f65
                int si, sj;
                if (PickAt(v, gd, map, mx, my, si, sj)) {
                    const int msg = game::StartSabotage(map, gd, buildData.houses, saboKinds, rng, 1, sabo.kind, si, sj);
                    const auto& err = buildData.houses.errors;
                    if (msg >= 1 && msg <= (int)err.size()) { hudState.message = err[(size_t)msg - 1]; hudState.messageTime = 2.0; }
                }
            }
            if (ev.buttonClicked == 6 || ev.buttonClicked == 7)                // Gelaende heben / senken
                terrainTool = terrainTool == ev.buttonClicked ? 0 : ev.buttonClicked;
            else if (ev.buttonClicked >= 8 && ev.buttonClicked <= 22) terrainTool = 0;
            if (terrainTool && free && !ev.mouseOverFrame && in.leftPressed) {  // seg6:3dd0 -> 3b7c (6) / 3a68 (7)
                int tx = 0, ty = 0;                                            // seg4:3dad: Zelle 16 Pixel ueber der Maus
                // seg4:39c2 liefert die Zelle auch ausserhalb der Karte, das Werkzeug laeuft trotzdem (seg6:3b7c/3a68 ->
                // Ergebnis 0x0D, Hindernismarke Art 0x2A an der Zelle; G46: 77_60, Klick auf die Zelle -5/65)
                const bool seg4 = (map.game.U8(0x007c) & 3) == (v.rot & 3);
                if (PickAt(v, gd, map, mx, my - 16, tx, ty) || seg4) {
                    int cx = tx, cy = ty;
                    game::TerrainCellForView(v.rot, cx, cy);                  // nach der angezeigten Blickrichtung
                    const data::HouseTables& h = buildData.houses;
                    const game::TerrainResult r = terrainTool == 6
                        ? game::RaiseTerrain(map, gd, h, rng, 1, cx, cy, tx, ty)
                        : game::LowerTerrain(map, gd, h, rng, 1, cx, cy, tx, ty);
                    std::string text;                                          // seg7:232d / 235a
                    if (r.message == 1 && r.hintX >= 0) {
                        const int o = map.object[r.hintX * save::MAPN + r.hintY];
                        text = o < 0x7f && (size_t)o < h.shortNames.size() ? h.shortNames[(size_t)o] + " " + h.errors[29] : h.errors[0];
                    } else if (r.message >= 1 && r.message <= (int)h.errors.size()) text = h.errors[(size_t)r.message - 1];
                    if (!text.empty()) { hudState.message = text; hudState.messageTime = 2.0; }
                }
            }
            if (ev.buttonClicked == 8) demolishTool = !demolishTool;           // Abrisswerkzeug (DS:6056 = 8)
            else if (ev.buttonClicked >= 6 && ev.buttonClicked <= 22) demolishTool = false;
            if (demolishTool && free && !ev.mouseOverFrame && in.leftPressed) {   // seg6:3dd0 -> seg6:3c90 (Zelle unter der Maus seg4:3d8d) -> seg16:280b
                int di, dj;
                if (PickAt(v, gd, map, mx, my, di, dj)) {
                    const game::DemolishResult r = game::Demolish(map, gd, buildData.houses, rng, 1, di, dj);
                    const auto& err = buildData.houses.errors;
                    if (r.message >= 1 && r.message <= (int)err.size()) { hudState.message = err[(size_t)r.message - 1]; hudState.messageTime = 2.0; }
                }
            }
            if (roadTool && free && !ev.mouseOverFrame && in.leftPressed &&   // seg17:3195
                PickAt(v, gd, map, mx, my, roadX, roadY)) {
                game::RoadMouseDown(map, roadX, roadY);
                roadDrag = true; roadEndX = roadX; roadEndY = roadY;
            }
            if (roadDrag) {
                int ri, rj;
                if (PickAt(v, gd, map, mx, my, ri, rj)) {
                    roadEndX = ri; roadEndY = rj;
                    save::Bytes& e = map.game.Ds(0x6348);                // seg19:0018: Endzelle der Vorschau (DS:6348/634A)
                    e[0] = (uint8_t)ri; e[1] = (uint8_t)(ri >> 8); e[2] = (uint8_t)rj; e[3] = (uint8_t)(rj >> 8);
                }
                if (in.leftReleased) {
                    roadDrag = false;
                    if (roadTool) RoadAt(map, gd, buildData.houses, rng, hudState, roadX, roadY, roadEndX, roadEndY);
                }
            }
            hudState.windowButton = pause.visible ? 1 : money.visible ? 4 : (tvAllowed && ui::MeldungOpen(map.game)) ? 3 : -1;   // 3: seg10:12e9 rastet Knopf 3 ein
            hudState.windowButton2 = overview.visible ? 5 : options.visible ? 2 : -1;
            // Baumodus: Linksklick auf den Kartenausschnitt baut (HauptbildMouseDown seg5:1984 -> seg6:3dd0); die Maus
            // ueber dem Bild fuehrt Cursor und Drahtgitter nach (HauptbildMouseMove seg5:1ae6: DS:7044/7046 -> seg4:399a)
            // Laufen die Sprites (DS:0054 != 0, DS:0056 = 1), legt seg19:124f Marken und Werkzeugcursor je Takt als Hilfssprites
            // an die Zelle unter der (auf das Kartenbild begrenzten) Zeigerstelle und seg19:155b zeichnet sie nach den
            // Sprites (DrawGameSprites): sie stehen auch, wenn der Zeiger ueber dem Rahmen oder einem Fenster liegt, beim
            // Strassenwerkzeug schon ohne Ziehen, bei Abriss und Sabotage ueber der Flaeche des Gebaeudes. Am Bild des
            // Originals belegt (tools/origbild.py: 56_60 weisser Rahmen des Strassenwerkzeugs, 58_60 rotes Drahtgitter am
            // unteren Rand bei Zeiger auf dem Eckknopf, 9001_4 Abrissrahmen ueber dem Gebaeude, 9002_4 Gelaendepfeil ueber
            // der Kostenzahl; Saetze 0..35 samt Lage bytegleich). Die Option "Animationen" (DS:0055) aendert daran nichts
            // (am Original gemessen: Rahmen und Cursor bleiben). Nur bei DS:0054 = 0 oder DS:0056 != 1 (Felder des
            // Spielstands) ruft der Takt des Originals weder seg19:124f noch 155b (seg5:23e6) und zeigt nach dem Code
            // keine Marke; der Port zeichnet dann wie bisher Drahtgitter und Cursor an der Mausstelle (Port-Zugabe).
            const bool marksLive = map.game.U8(0x0054) != 0 && map.game.U8(0x0056) == 1 &&
                                   (map.game.U8(0x007c) & 3) == (v.rot & 3);
            cursor.clear();
            if (!marksLive && roadDrag && roadTool) cursor = RoadPreview(map, gd, buildData.houses, v.rot, roadX, roadY, roadEndX, roadEndY);
            int ci, cj;
            if (buildMenu.Building() && free && !ev.mouseOverFrame &&
                PickAt(v, gd, map, mx, my, ci, cj)) {
                if (in.leftPressed) BuildAt(map, gd, buildMenu, buildData, rng, hudState, ci, cj);
                if (!marksLive) cursor = BuildCursor(map, gd, buildMenu, buildData, v.rot, ci, cj);
            }
            // Werkzeugcursor: Sprite 0 an der Zelle unter der Maus (seg19:124f/155b). Gelaende: ANIMDAT1-Bild 0x10 + DS:6FD4
            // (Heben) bzw. 8 + DS:6FD4 (Senken), Versatz 0x19/6; Abriss: 0x3C + DS:6FD4, Versatz 0x10/0 (seg19:13a3)
            // Sabotage (DS:6056 = 0x15, schon bei offenem Menue): Bild 0x44 + DS:6FD4, Versatz 0x16/0 (seg19:147e; im Bild
            // des Originals in 34_60 neben dem offenen Menue zu sehen)
            const bool saboTool = saboTarget || sabo.visible;
            if (!marksLive && (terrainTool || demolishTool || saboTool) && free && !ev.mouseOverFrame &&
                PickAt(v, gd, map, mx, terrainTool ? my - 16 : my, ci, cj)) {
                if (terrainTool) cursor.push_back({ ci, cj, (terrainTool == 6 ? 0x10 : 8) + toolAnim, 0x19, 6, true });
                else if (demolishTool) cursor.push_back({ ci, cj, 0x3c + toolAnim, 0x10, 0, true });
                else cursor.push_back({ ci, cj, 0x44 + toolAnim, 0x16, 0, true });
            }
            // Rechte Taste allein im Kartenbild (HauptbildMouseDown seg5:1984, Shift = ssRight): Ausschnitt auf die Stelle
            // zentrieren, seg5:07dc((x - Bildmitte) div 32, (y - Bildmitte) div 18); das Ziehen mit gehaltener Taste ist Port-Zugabe
            if (in.rightPressed && !in.leftDown && free && !ev.mouseOverFrame) {
                const int imgW = v.fb.w - ui::HUD_RIGHT, imgH = v.fb.h - ui::HUD_HEIGHT - ui::HUD_BOTTOM;
                const int sx = (mx - imgW / 2) / 32, sy = (my - ui::HUD_HEIGHT - imgH / 2) / 18;   // Hauptbild ab y = 59
                ScrollView(v, map.game, sx, sy);                             // seg5:07dc
                SyncBars(v.rot);                                             // seg5:1aca -> 05a7: Rollbalken neu
            }
            // Infomodus (DS:6056 = 0x16, solange keine Baurubrik gilt): Druck zeigt die Infobox, Loslassen schliesst
            // sie; der zweite Druck eines Doppelklicks oeffnet sie bleibend (HauptbildMouseDown/Up seg5:1984/1b31, Zelle unter der Maus seg5:04bc -> seg4:3d8d)
            const bool infoMode = !buildMenu.visible && !buildMenu.armed && !roadTool && !demolishTool && !terrainTool && !saboTarget && !sabo.visible;
            if (infoMode && free && !ev.mouseOverFrame && in.leftPressed) {
                ci = cj = -1;
                PickAt(v, gd, map, mx, my, ci, cj);
                ui::OpenInfobox(infobox, ictx, ci, cj, mx, my, in.leftDouble, v.fb.w, v.fb.h);
                infoSticky = in.leftDouble;                                      // DS:64B8 (seg5:19cd / 19ed)
            }
            // HauptbildMouseUp seg5:1b31: das Kartenbild bekommt das Loslassen jeder Taste, die ueber ihm gedrueckt wurde
            // (Mauserfassung). Im Infomodus mit DS:64B8 = 0 folgt seg5:050b -> seg8:1ee0: Infobox zu, Hauptschirm nach vorn -
            // auch nach einem Rechtsklick und auch, wenn keine Box offen war.
            if ((in.leftPressed || in.rightPressed) && free && !ev.mouseOverFrame) mapCapture = true;
            if ((in.leftReleased || in.rightReleased) && mapCapture) {
                mapCapture = in.leftDown || in.dragging;
                if (infoMode && !infoSticky) { ui::CloseInfobox(infobox); focusMain = true; }
            }
            hudState.activeButton = (buildMenu.visible || buildMenu.armed) ? buildMenu.cat : roadTool ? 16 : demolishTool ? 8 : terrainTool ? terrainTool : (sabo.visible || saboTarget) ? 21 : 22;   // sonst Infomodus
            {   // Fenster ueber dem Hauptschirm nachfuehren: erst Schliessen und Hauptschirm-Fokus, dann Oeffnen
                struct Edge { bool opened, closed; };
                const auto edge = [](bool now, bool& seen) { const Edge e{ now && !seen, !now && seen }; seen = now; return e; };
                const Edge eMeld = edge(ui::MeldungOpen(map.game), meldungSeen), ePause = edge(pause.visible, pauseSeen),
                           eOpt = edge(options.visible, optSeen), eInfo = edge(infobox.visible, infoSeen),
                           eAuk = edge(auctionWin.visible, auctionSeen), eDatei = edge(files.visible, filesSeen),
                           eEnde = edge(quitBox.visible, quitSeen);
                // Hauptschirm nach vorn: Meldung zeigen (seg10:1556 -> seg8:1ee0), Pause und Optionen zu (SetFocus seg9:3bd4,
                // seg13:0ea8; G31), Infobox zu - auch die bleibende (seg8:270a ff. -> 1ee0), Versteigerung beginnt (seg6:13e8)
                if (eMeld.opened || ePause.closed || eOpt.closed || eInfo.closed || eAuk.opened) focusMain = true;
                const bool geldOpened = money.visible && !wasGeld, ueberOpened = overview.visible && !wasUeber;
                const bool saboOpened = sabo.visible && !wasSabo;
                // Baumenue oeffnen (seg4:2b01 -> seg30:201c am Baumenue): es gehoert zum Hauptschirm und holt ihn mit nach
                // vorn, Geldmenue und Uebersicht liegen danach dahinter (7 von 7 Faellen in den Gleichschritt-Aufnahmen)
                if (buildMenu.closes != bauCloses || buildMenu.opens != bauOpens || (wasGeld && !money.visible) || (wasUeber && !overview.visible) || geldOpened)
                    focusMain = true;
                if (focusMain) { zTop.clear(); focusWin = F_MAIN; }
                // ein geschlossenes Fenster liegt nicht mehr vorn (das Sabotagemenue wird versteckt, seg31:56ce)
                zTop.erase(std::remove_if(zTop.begin(), zTop.end(), [&](int w) {
                    return w == Z_BAU ? !buildMenu.visible : w == Z_GELD ? !money.visible : w == Z_UEBER ? !overview.visible
                         : w == Z_GEB ? !buildings.visible : !sabo.visible; }), zTop.end());
                // Gebaeudeuebersicht zu (Form.Close seg31:56ce, kein SetFocus am Hauptschirm): der Fokus geht an das Fenster
                // darunter (Windows-Verhalten, nicht gemessen)
                if (focusWin == Z_GEB && !buildings.visible) focusWin = zTop.empty() ? (int)F_MAIN : zTop.back();
                if (focusWin == Z_SABO && !sabo.visible) focusWin = F_MAIN;   // vor dem Zeigen kam der Hauptschirm nach vorn (seg3:2be1)
                if (activate && clickWin >= 0 && clickWin < Z_COUNT && zAbove(clickWin)) { zFront(clickWin); focusWin = clickWin; }
                if (activate && clickWin == CW_TOP && focusWin != F_OTHER) { focusBack = focusWin; focusWin = F_OTHER; }
                if (buildMenu.opens != bauOpens && buildMenu.visible) { zFront(Z_BAU); focusWin = Z_BAU; }
                if (geldOpened) { zFront(Z_GELD); focusWin = Z_GELD; }
                if (ueberOpened) { zFront(Z_UEBER); focusWin = Z_UEBER; }
                if (saboOpened) { zFront(Z_SABO); focusWin = Z_SABO; }  // seg31:56e1 (Show)
                if (gebShown && buildings.visible) { zFront(Z_GEB); focusWin = Z_GEB; }   // Tumenuform gezeigt: zuoberst (G42)
                // Fenster, die den Fokus nehmen: Infobox (seg8:1e6b) und die mit Show gezeigten; Dateimenue, Rueckfrage,
                // Meldung und Auktion geben ihn beim Verstecken an das Fenster davor zurueck
                if (eMeld.opened || ePause.opened || eOpt.opened || eInfo.opened || eAuk.opened || eDatei.opened || eEnde.opened) {
                    if (focusWin != F_OTHER) focusBack = focusWin;
                    focusWin = F_OTHER;
                }
                if ((eMeld.closed || eAuk.closed || eDatei.closed || eEnde.closed) && focusWin == F_OTHER) focusWin = focusBack;
                focusMain = false;
                buildMenu.behind = buildMenu.visible && !zAbove(Z_BAU);
            }
            if (hudState.messageTime > 0 && (hudState.messageTime -= dt) <= 0) hudState.message.clear();
        }
        if (in.key == 27 && mainKeys && !quitWasOpen && !files.visible) ui::OpenEnde(quitBox, v.fb.w, v.fb.h);   // seg5:2e2c: Esc -> Rueckfrage
        if (buildMenu.visible && !buildMenu.behind) in.left = in.right = false;   // Pfeiltasten gehoeren dem Baumenue

        // Kamera ist reine Darstellung und darf mit der Bildrate laufen
        double step = 600.0 * dt * (in.fast ? 3 : 1), dx = 0, dy = 0;
        if (ev.scrollDX || ev.scrollDY) {               // Rollbalken: Schritte (seg5:0cf7 / 147f -> 07dc)
            if (!MainValid(v) || !gMain.sbValid) { ViewToSave(v, map.game); const save::Bytes& o = map.game.Ds(0x5530);
                const int x0 = (int16_t)(o[0] | o[1] << 8), y0 = (int16_t)(o[2] | o[3] << 8);
                NoteMain(v, x0 + 250 - y0, x0 + y0); SyncBars(v.rot); }   // freie Kamera des Ports: neu ansetzen
            if (ev.scrollDY) {
                const int n = std::max(0, std::min(0x1dc, gMain.sbV + ev.scrollDY)), d = n - gMain.sbV;
                gMain.sbV = n; ScrollView(v, map.game, 0, d);
            }
            if (ev.scrollDX) {
                const int n = std::max(0, std::min(0x1e1, gMain.sbH + ev.scrollDX)), d = n - gMain.sbH;
                gMain.sbH = n; ScrollView(v, map.game, d, 0);
            }
        }
        if (in.dragging) { v.camX -= in.dragDX / (double)v.scale; v.camY -= in.dragDY / (double)v.scale; }
        else if (edgeScroll && in.hasFocus && in.mouseInside) {
            const int edge = 6;
            if (in.mouseX < edge) dx -= step; if (in.mouseX >= v.winW - edge) dx += step;
            if (in.mouseY < edge) dy -= step; if (in.mouseY >= v.winH - edge) dy += step;
        }
        v.camX += dx; v.camY += dy; v.Clamp();
        if (ev.thumbX >= 0) v.SetScrollX(ev.thumbX);            // Marke gezogen (seg5:0fa2 / 172a)
        if (ev.thumbY >= 0) v.SetScrollY(ev.thumbY);
        {   // seg18:6c8b: Drehen (seg3:254d) und jeder Rollschritt (seg5:07dc) loeschen die Hilfssprites 0..35 (Art +0x17 = 0,
            // z. B. die Marke von game::CreateMarker); DS:6FCE/6FF2 fuehrt der Port nicht. Der Port rollt frei, daher hier
            // bei jedem Wechsel der Zelle (32 x 16) oder der Blickrichtung.
            const int cx = (int)std::floor(v.camX / 32.0), cy = (int)std::floor(v.camY / 16.0);
            if (viewSeen && (cx != viewCX || cy != viewCY || v.rot != viewRot || gMain.forceView)) {
                // Ein Klick in die Uebersichtskarte (seg24:37f5 / 39b1) setzt nur den Ursprung und zeichnet neu (seg5:05a7,
                // seg5:04b0): weder seg18:6c8b noch seg18:7fb1 - die Hilfssprites bleiben, es entstehen keine Sprites (G29)
                if (!overviewJump || gMain.forceView || v.rot != viewRot) game::ClearMarkerSprites(map);   // seg18:6c8b
                ViewToSave(v, map.game);                             // seg5:0697 bzw. DS:007C (seg3:2563)
                if (!overviewJump || gMain.forceView || v.rot != viewRot) spritesAfterView();               // seg18:7fb1
            }
            viewSeen = true; viewCX = cx; viewCY = cy; viewRot = v.rot; gMain.forceView = false; overviewJump = false;
        }

        render::DrawMap(v.fb, gd, map, (int)std::floor(v.camX), (int)std::floor(v.camY), v.rot, cfg.debugSprites,
                        cursor.empty() ? nullptr : &cursor, cfg.hud ? v.fb.h - ui::HUD_BOTTOM + 1 : v.fb.h);
        DrawGameSprites(v.fb, gd, map, buildData.houses, hud.font, (int)std::floor(v.camX), (int)std::floor(v.camY), v.rot, &toolMarks);   // seg18:38c4, seg19:155b
        if (cfg.hud) {
            hudState.scrollX = v.ScrollX(); hudState.scrollY = v.ScrollY();
            // Marken der Rollbalken aus den Balkenlagen des Hauptschirms (seg5:0c8b / 1413), solange die Kamera dort steht
            const bool sbOk = MainValid(v) && gMain.sbValid;
            hudState.sbV = sbOk ? gMain.sbV : -1; hudState.sbH = sbOk ? gMain.sbH : -1;
            ui::DrawHud(v.fb, hud, hudState, map.game);
            for (int w : zTop) {                             // normale Fenster von unten nach oben; verdeckte nicht zeichnen
                if (w == Z_BAU) ui::DrawBauMenue(v.fb, buildMenu, buildData, gd, hud.font, v.rot);
                else if (w == Z_GELD) ui::DrawGeldmenue(v.fb, money, gctx);
                else if (w == Z_UEBER) { int ox, oy; OverviewPosMain(v, ox, oy); ui::DrawUebersicht(v.fb, overview, uctx, ox, oy, v.rot); }
                else if (w == Z_GEB) ui::DrawGebaeude(v.fb, buildings, bctx);
                else ui::DrawSabotage(v.fb, sabo, saboData, buildData.houses, hud.font);
            }
            ui::DrawOptionen(v.fb, options, optData, map.game, hud.font);
            ui::DrawInfobox(v.fb, infobox);
            ui::DrawDateimenue(v.fb, files, fileData, hud.font);
            ui::DrawBestenliste(v.fb, topList, topData, hud.font);
            ui::DrawCredits(v.fb, credits, infoWinData);
            ui::DrawAuktion(v.fb, auctionWin, auctionData, map.game, buildData.houses, auction, hud.font);
            ui::DrawEnde(v.fb, quitBox, endData, hud.font);
            ui::DrawKompass(v.fb, compass, compassData, v.rot);
            ui::DrawPause(v.fb, pause, pauseData);
            video::DrawSchluss(v.fb, schluss, schlussData, hud.font);
            if (tvAllowed) ui::DrawMeldung(v.fb, tv, newsData, map.game, buildData.houses, hud.font, v.fb.w, v.fb.h);
            if (tvAllowed && ui::MeldungOpen(map.game) && tv.pressed != 6) video::DrawFernseher(v.fb, tvMedia, tvData, map.game, tv.left, tv.top);
            if (!map.game.U8(0x0060)) hudState.help.clear();   // Buttonhilfe aus (Optionen): kein Hinweis
            ui::DrawHelp(v.fb, hud, hudState);                 // Hinweisfenster, Stand des letzten Takts (updateHint)
        }
        if (hudState.messageTime > msgTimeBefore) audio::Sound(audio::SND_DUCK);   // seg7:232d / 235a: Meldung in der Statuszeile
        if (in.screenshotPressed) render::SaveBmp(v.fb, "screenshot.bmp", v.scale);
        if (fuzzOn && fuzzDump) {                          // Gleichschritt-Test: Stand nach dem Schritt
            const std::string base = fuzz.out + "\\" + std::to_string(fuzz.step);
            render::SaveBmp(v.fb, (base + ".bmp").c_str(), 1);
            ui::StoreBauMenueState(buildMenu, buildData, map.game);   // wie seg4:3350 beim Speichern
            const save::Bytes bytes = map.game.Serialize();
            if (FILE* f = fopen((base + ".map").c_str(), "wb")) { fwrite(bytes.data(), 1, bytes.size(), f); fclose(f); }
            if (FILE* f = fopen((fuzz.out + "/log.txt").c_str(), "a")) {
                // 5. Spalte: Baumenue, Geldmenue, Uebersicht, Sabotagemenue, Gebaeudeuebersicht (T) je offen (1/0) und vor (v) bzw. hinter (h) dem
                // Hauptschirm, 6. Spalte die Fenster davor von oben nach unten, 7. Spalte Hinweisfenster sichtbar - zum
                // Vergleich mit der Fensterliste des Originals (tools/zorder_check.py)
                std::string zs;
                for (size_t k = zTop.size(); k-- > 0;) zs += "BGUST"[zTop[k]];
                fprintf(f, "%zu %08x %u %u B%d%c,G%d%c,U%d%c,S%d%c,T%d%c z=%s H%d\n", fuzz.step, rng.seed, map.game.U16(0x009e), map.game.U8(0x0067),
                        buildMenu.visible ? 1 : 0, zAbove(Z_BAU) ? 'v' : 'h', money.visible ? 1 : 0, zAbove(Z_GELD) ? 'v' : 'h',
                        overview.visible ? 1 : 0, zAbove(Z_UEBER) ? 'v' : 'h', sabo.visible ? 1 : 0, zAbove(Z_SABO) ? 'v' : 'h',
                        buildings.visible ? 1 : 0, zAbove(Z_GEB) ? 'v' : 'h', zs.c_str(), hudState.help.empty() ? 0 : 1);
                fclose(f);
            }
            fuzz.step++; fuzz.ev = 0; fuzz.ticksDone = 0;
        }
        platform::Present(v.fb, v.scale);

        frames++; fpsTime += dt;
        if (fpsTime >= 1.0) {
            char t[160]; snprintf(t, sizeof t, "Holiday Island Port - %dx%d x%d - %d fps", v.fb.w, v.fb.h, v.scale, frames);
            platform::SetTitle(t);
            frames = 0; fpsTime = 0;
        }
    }
    // Dateimenue: Laden (seg9:0f27) bzw. Neues Spiel (seg3:25dc) beginnen neu. Beenden nach der Rueckfrage hat
    // Last.map schon geschrieben; das Schlussbild (seg14:0f52) fehlt noch.
    if (!loadPath.empty()) { save::LoadMap(loadPath, map); audio::OnLoaded(audio::ReadSettings(map.game)); startDialog = false; goto session; }   // seg3:26fa
    if (newGame) { audio::OnNewGame(); startDialog = true; goto session; }   // seg3:25dc: holiday.mid
    if (quitGame && cfg.hud) {                          // seg14:0f52 -> 0e68: ABEnde.avi im Rahmen, danach Programmende
        video::StartAbschluss(schluss);
        playLoop([&](double d, bool k) {
                     return !video::UpdateSchluss(schluss, map.game, d, -1, -1, false, false, k, v.fb.w, v.fb.h).quit; },
                 [&] { video::DrawSchluss(v.fb, schluss, schlussData, hud.font); });
    }
    platform::Shutdown();
    return 0;
}

}

int main(int argc, char** argv) {
    Config cfg = LoadConfig(argc, argv);
    for (const std::string& w : cfg.warnings) Log(w);
    try {
        return Run(cfg);
    } catch (const std::exception& e) {
        Log(std::string("Fehler: ") + e.what());
        // im Testmodus nie ein Fenster oeffnen, das auf einen Klick wartet (auch nicht im Abspielmodus: 26_300 blieb
        // so am Fehlerfenster stehen, fuzz_test wartete endlos)
        if (cfg.screenshot.empty() && cfg.fuzz.empty()) platform::ErrorBox("Holiday Island Port", e.what());
        return 1;
    }
}
