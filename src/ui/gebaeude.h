// Gebaeudeuebersicht (Formular Tumenuform, seg17). Geoeffnet aus dem Geldmenue (Knopf Gebaeudeuebersicht) und aus der
// Infobox (Knopf Uebersicht). Liste der eigenen Gebaeude (Besitzer 1) einer Bauart mit Auslastung, Zustand und Gewinn,
// Reiter fuer die Bauarten 0..11 ohne 7, Knoepfe Renovieren, Springe hin und Miete bzw. Preis -/+.
#pragma once
#include "font.h"
#include "hud.h"
#include "regler.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"
#include <string>

namespace ui {

struct GebaeudeData {
    data::Atlas back, scrollUp, scrollUpPressed, scrollDown, scrollDownPressed, left, leftPressed, right, rightPressed;
    data::Atlas thumb, track, button, buttonPressed, load, close, closePressed, tabs, tabsPressed;
    std::string texts[11];                  // UMENU.TXT Zeilen 1..11
    std::string priceLabels[11];            // INFOBOX.TXT "Kommerzsache To TagesPreisart" (fuer Betriebe)
};

GebaeudeData LoadGebaeude(const Hud& hud);  // wirft data::Error; Reiterbilder aus der Werkzeugleiste

struct Gebaeude {
    bool visible = false;
    int left = 0, top = 0;
    int kind = 0;                           // DS:6FB8: Bauart der Liste
    int selected = 0;                       // DS:6FBE: gewaehlte Zeile
    int scroll = 0;                         // Feld +0x766
    int pressed = -1;                       // 0 Schliessfeld, 1 Renovieren, 2 Springe hin, 3 <, 4 >
    Regler list;                            // Listenregler +0x73A (seg17:1962), senkrecht; Wert = scroll
    bool dragging = false; int grabX = 0, grabY = 0;   // Titelzeile ziehen (+0x72A), Fenster auf 16 Pixel
};

struct GebaeudeContext {
    const GebaeudeData& data;
    save::MapFile& map;
    const data::GameData& gd;
    const data::HouseTables& houses;
    const Font& font;
};

void OpenGebaeude(Gebaeude& g, int screenW, int screenH);    // seg17:0ea8: mittig im Bild
void CloseGebaeude(Gebaeude& g);

struct GebaeudeEvents { bool mouseOver = false; bool closed = false; bool jump = false; int jumpI = 0, jumpJ = 0; int message = 0; };
GebaeudeEvents UpdateGebaeude(Gebaeude& g, const GebaeudeContext& c, int mx, int my, bool pressed, bool released, int key,
                              int vk = 0, bool leftDown = false, int screenW = 0, int screenH = 0);
void DrawGebaeude(render::Framebuffer& fb, const Gebaeude& g, const GebaeudeContext& c);

}
