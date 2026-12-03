// Startdialog (Formular TStartform, seg12). Vor dem Spiel: Name, Farbe, Schwierigkeitsgrad, Computergegner,
// Inselform, Relief, Landmenge, Fluesse; Knoepfe Szenarien (zweite Ansicht STARTSZE.BMP mit sechs Szenarien),
// Altes Spiel fortsetzen und Start. Bild 500 x 334 (START1.BMP), mittig. Lagen fest im Code (seg12:27e6).
#pragma once
#include "font.h"
#include "regler.h"
#include "eingabe.h"
#include <string>

namespace ui {

struct StartData {
    data::Atlas back, scenarioBack, left, leftPressed, right, rightPressed, thumb, panel, button, buttonPressed;
    data::Atlas radio, radioPressed, colors[8], colorsPressed[8], close, closePressed;
    std::string texts[27];                  // START.TXT
    std::string scenarios[7][2];            // SZENARIO.TXT: Name, Beschreibung (6 Szenarien und Standardspiel)
    // Extended version (data::Extended(), 1997 EXE): UPGRADE\SZENARIO.TXT lines 14..25 = name/description of
    // scenarios 8..13 (DS:006E), 12 smaller fields with UPGRADE\STRAKN2.BMP / STRAKN2P.BMP, view UPGRADE\STARTSZ1.BMP
    bool extended = false;
    std::string extScenarios[6][2];
    data::Atlas radio2, radio2Pressed;
};

StartData LoadStartData();                  // wirft data::Error

// Einstellungen (Werte im Datensegment des Originals, seg12)
struct StartSettings {
    std::string name = "Spieler1";          // DS:0102 / DS:0A02
    int color = 1;                          // DS:0074, 1..8
    int difficulty = 0;                     // DS:008C, 0..2
    int computers = 7;                      // DS:1478, 0..7
    int islandForm = 1;                     // DS:008A: 0 Atoll, 1 Inselgruppe, 2 Eine Insel
    int relief = 2, land = 2, rivers = 5;   // DS:008E (0..4), DS:0090 (0..4), DS:0092 (0..10); Grundwerte am Original gemessen
    int scenario = 0;                       // DS:006E: 0 Standardspiel, 1..6 (extended version also 8..13)
};

struct StartDialog {
    bool visible = false;
    bool scenarioView = false;
    int left = 0, top = 0;
    int pressed = -1;                       // 0 Schliessfeld, 1 Szenarien bzw. Standardspiel, 2 Altes Spiel, 3 Start
    StartSettings s;
    TextInput name;                         // seg12:3610: Eingabefeld (seg25:1930) bei 74,174, 156 x 16, 12 Zeichen
    Regler sliders[5];                      // Regler +0x1E8.. (seg12:2fcf ff.): Zustand gedrueckter Teil/Griff
};

void OpenStartDialog(StartDialog& d, int screenW, int screenH);

struct StartEvents {
    bool mouseOver = false;
    bool start = false;                     // Start gedrueckt (Einstellungen in d.s)
    bool loadOld = false;                   // Altes Spiel fortsetzen
    bool quit = false;                      // Schliessfeld bzw. Esc
};
// vk/shift: virtueller Tastencode (platform::Input::vk) fuer das Namensfeld
StartEvents UpdateStartDialog(StartDialog& d, const StartData& data, int mx, int my, bool pressed, bool released, int key,
                              int vk = 0, bool shift = false, bool leftDown = false);
void DrawStartDialog(render::Framebuffer& fb, const StartDialog& d, const StartData& data, const Font& font);

}
