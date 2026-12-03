// Geldmenue (Formular TGeldmenuform, seg15; zugleich das Bilanzfenster DS:6F04). Werkzeugknopf 4 "Finanzen".
// Sechs Seiten: 0 Finanzen, 1 Bilanz, 2..5 Verlaufskurven Guthaben, Gesamtvermoegen, Urlauber, Ruf.
// Alle Lagen stehen in GELDMENU.DAT (118 Rechtecke), die Beschriftungen in GELDMENU.TXT.
#pragma once
#include "font.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"
#include <string>

namespace ui {

struct GeldmenueData {
    enum { RECTS = 118 };
    struct Rect { int x1, y1, x2, y2; bool Has(int x, int y) const { return x >= x1 && x <= x2 && y >= y1 && y <= y2; } };
    Rect rects[RECTS] = {};
    data::Atlas title, menu, pages[3], players;                 // GELDUEB, GELDMENU, GELDFIN/GELDBIL/GELDSTAT, SPIELER
    data::Atlas closePressed, menuPressed, overview, overviewPressed, check, checkPressed;   // CLOSEPRE, GELDMEPR, GELDB5(PR), GELDCH(PR)
    data::Atlas buttonPressed, plusPressed, minusPressed, closeButtonPressed;                // GELDB1PR, GELDB7PR, GELDB2PR, GELDB3PR
    std::string texts[25];                                       // GELDMENU.TXT Zeilen 2..26, Text k gehoert zu Rechteck 28 + k
    std::string closeText;                                       // GELDMENU.TXT Zeile 27 "Schliessen"
    std::string advertising[8], renovation[6];                   // MODATYP.TXT
    std::string curveTitles[6];                                  // SONSTIGE.TXT (DS:737A, Index DS:328E[Seite])
};

GeldmenueData LoadGeldmenue();                                   // wirft data::Error

struct Geldmenue {
    bool visible = false;
    int page = 0;                                                // Feld +0x188
    int left = 0, top = 0;
    bool placed = false;                                         // Lage gesetzt (FormCreate oder Spielstand)
    bool dragging = false; int grabX = 0, grabY = 0;             // Ziehen an der Titelleiste (+0x205 = 6), Fenster auf 16 Pixel
    int pressed = 0;                                             // Feld +0x205: 0x0F Schliessen-Knopf gedrueckt, 5 Schliessfeld
};

struct GeldmenueContext {
    const GeldmenueData& data;
    save::MapFile& map;                                          // Oeffnen rechnet die Bilanz neu (seg15:1452)
    const data::HouseTables& houses;
    const Font& font;
};

// seg15:2b11(0): Fenster mit der Seite Finanzen zeigen. Lage aus FormCreate (seg15:2e6c): rechts oben.
void OpenGeldmenue(Geldmenue& m, const GeldmenueContext& c, int screenW);
void CloseGeldmenue(Geldmenue& m);                               // seg15:2bb4

struct GeldmenueEvents { bool mouseOver = false; bool keyUsed = false; bool closed = false; bool overview = false; };   // overview: Gebaeudeuebersicht oeffnen
GeldmenueEvents UpdateGeldmenue(Geldmenue& m, const GeldmenueContext& c, int mx, int my, bool pressed, bool released, int key,
                                bool leftDown = false, int screenW = 0, int screenH = 0,
                                int vk = 0, bool alt = false);
void DrawGeldmenue(render::Framebuffer& fb, const Geldmenue& m, const GeldmenueContext& c);
// Hinweis zum Seitenknopf unter der Maus (Takt seg5:1e9b, Rechtecke 9..14 der Menueleiste, seg15:0294): k = 0..5 und
// linke obere Ecke des Hinweisfensters (Rechteck x1 / y2 + Lage der Leiste + Fensterlage); false = keiner, beim Ziehen nie
bool GeldmenueHelp(const Geldmenue& m, const GeldmenueData& d, int mx, int my, int& k, int& x, int& y);

}
