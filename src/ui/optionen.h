// Optionen (Formular TOptionenform, seg13). Werkzeugknopf 2. Ein Bild (OPTIONEN.BMP, 342 x 377) mit Bausteinen
// aus seg25: Haekchen (OPTCH/OPTCHPR), Optionsfelder fuer das Musikstueck (OPTRA/OPTRAPR), Schieberegler
// (OPTLI/OPTRE Pfeile, OPTPANEL Farbband, OPTSCROL Marke), Knoepfe OK/TOP/INFO (OPTKN, OPTTOP). Lagen fest im Code
// (seg13:14f1), Beschriftungen aus OPTIONEN.TXT (seg13:0ed0), Werte aus dem Datensegment (seg13:0789).
#pragma once
#include "font.h"
#include "regler.h"
#include "../save/mapfile.h"
#include <string>

namespace ui {

struct OptionenData {
    data::Atlas back, check, checkPressed, radio, radioPressed, button, buttonPressed, small, smallPressed;
    data::Atlas left, leftPressed, right, rightPressed, thumb, panel, close, closePressed;
    std::string texts[26];                  // OPTIONEN.TXT Zeilen 1..26
};

OptionenData LoadOptionen();                // wirft data::Error

struct Optionen {
    bool visible = false;
    int left = 0, top = 0;
    int pressed = -1;                       // gedrueckter Knopf: 0 Schliessfeld, 1 OK, 2 TOP, 3 INFO
    Regler sliders[4];                      // Bauteile +0x1688, +0x17DE, +0x1934, +0x2232 (Zustand gedrueckter Teil/Griff)
    // Einstellungen, die nicht im Spielstand stehen (DS:6EF2..6EF8 Musikstuecke, DS:6EFA laufendes Stueck, DS:0062)
    uint8_t tracks[7] = { 1, 1, 1, 1, 1, 1, 1 };
    int track = 0;
    uint8_t speech = 1;
};

void OpenOptionen(Optionen& o, int screenW);                 // seg13:0789 (Fenster waagerecht mittig, oben)
void CloseOptionen(Optionen& o);                             // seg13:0e80

struct OptionenEvents { bool mouseOver = false; bool closed = false; bool top = false; bool info = false;
                        int animations = -1; };   // Haekchen Animationen (DS:0055) umgeschaltet: neuer Wert (seg13:05cb)   // top: Bestenliste (seg13:0175)
OptionenEvents UpdateOptionen(Optionen& o, const OptionenData& d, save::SaveGame& g, int mx, int my, bool pressed, bool released, int key,
                              bool leftDown = false, int vk = 0, bool alt = false, bool ctrl = false);
void DrawOptionen(render::Framebuffer& fb, const Optionen& o, const OptionenData& d, const save::SaveGame& g, const Font& font);

}
