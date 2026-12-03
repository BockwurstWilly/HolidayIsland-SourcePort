// Ladeliste beim Start (Formular TLadenForm, seg8:3b46). Aus dem Startdialog ("Altes Spiel fortsetzen"): Bild
// DATWIN2A.BMP 146 x 210, waagerecht mittig und unten am Bildrand; Liste der Spielstaende (seg25:0316 bei 24,46,
// 96 x 108, 7 Zeilen), Rollpfeile (28 x 17 bei 57,25 und 57,159, nur sichtbar, wenn sich rollen laesst), Knopf "Laden"
// (78 x 17 bei 34,186, SONSTIGE-Text 7) und Schliessfeld (zurueck zum Startdialog, seg8:3817).
#pragma once
#include "font.h"
#include <string>
#include <vector>

namespace ui {

struct LadenData {
    data::Atlas back, close, closePressed, button, buttonPressed, list, up, upPressed, down, downPressed;
    std::string load;                           // SONSTIGE.TXT Text 7 ("Laden")
};

LadenData LoadLadenData();                      // wirft data::Error

struct Laden {
    bool visible = false;
    int left = 0, top = 0;
    int pressed = 0;                            // 1 Schliessfeld, 2 Laden, 3 Pfeil oben, 4 Pfeil unten
    std::vector<std::string> files;
    int sel = 0, first = 1;                     // Liste +0x1B / +0x1F
};

void OpenLaden(Laden& l, int screenW, int screenH);     // seg8:3b46

struct LadenEvents { bool mouseOver = false; bool closed = false; std::string load; };   // load: MAPS\NAME.map
LadenEvents UpdateLaden(Laden& l, int mx, int my, bool pressed, bool released, bool doubleClick, int key);
void DrawLaden(render::Framebuffer& fb, const Laden& l, const LadenData& d, const Font& font);

}
