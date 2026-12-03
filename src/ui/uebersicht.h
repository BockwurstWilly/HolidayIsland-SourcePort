// Uebersichtskarte (Formular TUebersichtsmap2, seg24). Werkzeugknopf 5.
// Die ganze Karte als Raute in einem 1002 x 502 Pixel grossen Bild (Zelle (i,j) bei x = 2(i-j+250), y = i+j),
// davon ist ein Ausschnitt sichtbar. Jede Zelle wird als 2x2-Block aus der Farbtabelle (rechter Teil von
// UEBERMA2.BMP) gezeichnet, Wasser bleibt Meereskachel (linker Teil). Fuenf Darstellungsarten (Besitzer,
// Gebaeudearten, Lagequalitaet, Natur, Auslastung) und die Grundansicht, die mit dem Umschaltknopf zwischen
// Hoehenschattierung und Bodenform wechselt. Zwei Fenstergroessen; Lagen aus UEBERMAP.DAT.
#pragma once
#include "font.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"
#include <string>

namespace ui {

struct UebersichtData {
    struct Rect { int x1, y1, x2, y2; bool Has(int x, int y) const { return x >= x1 && x <= x2 && y >= y1 && y <= y2; }
                  int W() const { return x2 - x1 + 1; } int H() const { return y2 - y1 + 1; } };
    enum { RECTS = 22 };
    Rect pressed[6] = {};                   // PressedLage: Quellen in UEMENPRE.BMP fuer die Knoepfe 16..21
    Rect lage[2][RECTS] = {};               // Lage[Groesse][Ding]
    data::Atlas colors, frame;              // UEBERMA2 (Meereskachel 48x38 und Farbtabelle), UERECHT (Ansichtsrahmen)
    data::Atlas title[2], sizePressed[2], toggle[2], togglePressed[2], menu[2], menuPressed, scrollNS[2];
    data::Atlas scrollThumbs;               // SCROLL1.BMP (DS:6016)
    data::Atlas closePressed;               // CLOSEPRE.BMP (DS:54BC, Schliessfeld gedrueckt)
    data::Atlas arrowN, arrowS, arrowW, arrowE;   // gedrueckte Pfeile SCRBUTNO/SU/WE/OS (DS:6022/6026/602A/602E)
    std::string caption;                    // UEBERMAP.TXT "UEBERSICHTSKARTE"
};

UebersichtData LoadUebersicht();            // wirft data::Error

struct Uebersicht {
    bool visible = false;
    int size = 0;                           // +0x213: 0 gross, 1 klein
    int mode = 10;                          // +0x198: 10 keine Auswahl, 16..20 Darstellungsknopf
    int view = 5;                           // +0x199: 0..4 Darstellungsart, 5 Grundansicht
    bool shade = true;                      // +0x19F: Grundansicht mit Hoehenschattierung (1) oder Bodenform (0)
    int scrollX = 0, scrollY = 0;           // +0x1B0 / +0x1B2: Lage des Ausschnitts im 1002 x 502-Bild
    int left = 0, top = 0;
    int pressedButton = -1;                 // gedrueckter Knopf (Rechteck 21 Schliessen, 2 Schliessfeld)
    // Rollbalken (seg24:222b N/S, seg24:29a2 W/O): gedrueckter Pfeil, Zeitgeber-Art 1..4 (Tag), Ziehen der Marke
    int arrowNS = 0, arrowWO = 0;           // +0x1A6/+0x1A7 bzw. +0x19A: 1 oben/links, 2 unten/rechts
    int timerNS = 0, timerWO = 0;           // NSScrolltimer/WOScrolltimer (25 ms): 1 Pfeil -5, 2 Seite -30, 3 Seite +30, 4 Pfeil +5
    double timerTime = 0;
    bool dragNS = false, dragWO = false;    // +0x1A5 bzw. +0x19A = 0x0D
    int grabNS = 0, grabWO = 0;             // +0x1BE / +0x1BC
    bool mapDrag = false;                   // Taste in der Karte gedrueckt: Ziehen setzt die Hauptansicht mit (seg24:39b1)
    bool dragging = false; int grabX = 0, grabY = 0;   // Ziehen an der Titelleiste (+0x19A = 1), Fenster auf 16 Pixel
};

struct UebersichtContext {
    const UebersichtData& data;
    const save::MapFile& map;
    const data::HouseTables& houses;
    const Font& font;
};

// seg24:4079: oeffnen, Ausschnitt um die Hauptansicht. viewX/viewY = Lage der linken oberen Ecke der Hauptansicht im
// 1002 x 502-Bild (Original: 2 * Hauptschirm+0x408 - 1 und +0x40A), rot = Blickrichtung (DS:007C).
// screenW/screenH: Bildgroesse; breiter als 640 x 480 waechst der Rahmen der Hauptansicht mit (Port-Zugabe, FrameGrow).
void OpenUebersicht(Uebersicht& u, const UebersichtContext& c, int viewX, int viewY, int screenW = 640, int screenH = 480);
void CloseUebersicht(Uebersicht& u);                        // seg24:3f7f
void LoadUebersichtState(Uebersicht& u, const save::SaveGame& g);   // Darstellung, Schattierung, Groesse aus dem Spielstand

struct UebersichtEvents { bool mouseOver = false; bool keyUsed = false; bool closed = false; bool jump = false; int jumpI = 0, jumpJ = 0;
                          int m408 = 0, m40a = 0; };   // jump: neue Werte Hauptschirm+0x408/+0x40A
// leftDown: linke Taste gehalten (Ziehen der Marken), dt: Sekunden seit dem letzten Aufruf (Rollzeitgeber)
UebersichtEvents UpdateUebersicht(Uebersicht& u, const UebersichtContext& c, int mx, int my, bool pressed, bool released, int key,
                                  bool leftDown = false, double dt = 0, int screenW = 0, int screenH = 0, int vk = 0, int rot = 0,
                                  bool rightPressed = false, int curX = 0, int curY = 0);   // rechte Taste, Zeigerstelle (GetCursorPos)
void DrawUebersicht(render::Framebuffer& fb, const Uebersicht& u, const UebersichtContext& c, int viewX, int viewY, int rot);
// Hinweis zum Darstellungsknopf unter der Maus (Takt seg5:1e9b, Rechtecke 0x10..0x14 der Menueleiste, seg24:02e9):
// k = 0..4 und linke obere Ecke des Hinweisfensters; false = keiner, beim Ziehen nie
bool UebersichtHelp(const Uebersicht& u, const UebersichtData& d, int mx, int my, int& k, int& x, int& y);

}
