// Sabotagemenue (Formular TSabowin, seg6:2d67..35ee). Werkzeugknopf 21. Bild SAMENU.BMP 411 x 217; links die neun
// Arten aus TEXTE\SABOTAGE.TXT, in der Mitte Bild (125 x 125) und Name der gewaehlten Art, rechts Beschreibung,
// "Anwendbar auf:", Ziel, "Kosten:" und Betrag; Knoepfe "Schliessen" und "Sabotieren" (TEXTE\SABOTEXT.TXT).
// "Sabotieren" schliesst das Fenster und schaltet den Zielmodus (DS:6056 = 0x15) ein: ein Klick auf die Karte
// beginnt die Sabotage der gewaehlten Art (DS:65BA) an der Zelle (seg6:3d93 -> seg21:1f65). Rechtecke DS:16B8.
#pragma once
#include "font.h"
#include "../data/housedata.h"
#include <string>
#include <vector>

namespace ui {

struct SabotageData {
    data::Atlas back, buttonPressed, closePressed;
    std::string title, close, sabotage;          // SABOTEXT.TXT
    std::string appliesTo, costLabel;            // SABOTAGE.TXT Kopfzeilen (DS:65D2)
    struct Kind { std::string name, picture, text, target; long cost = 0; data::Atlas image; };
    std::vector<Kind> kinds;                     // DS:65BC, 0x232 Bytes je Art
};

SabotageData LoadSabotageData();                 // wirft data::Error

struct SabotageMenu {
    bool visible = false;
    int left = 0, top = 0;
    int kind = 0;                                // DS:65BA
    int pressed = 0;                             // DS:65D0: 1 Titelleiste, 2 Schliessfeld, 4 Schliessen, 6 Sabotieren
    int grabX = 0, grabY = 0;
};

// inside: ganz ins Bild holen (das Original zeigt das Formular fest bei 300/167, bei 640 Pixeln Breite ragt es hinaus)
void OpenSabotage(SabotageMenu& m, int screenW, int screenH, bool inside);     // seg6:34a2
void CloseSabotage(SabotageMenu& m);                              // seg31:56ce -> FormHide seg6:35f3

struct SabotageEvents {
    bool mouseOver = false;
    bool closed = false;                         // Werkzeug zurueck auf Infomodus (DS:6056 = 0x16)
    bool target = false;                         // Zielmodus (DS:6056 = 0x15) mit Art m.kind
};
SabotageEvents UpdateSabotage(SabotageMenu& m, int mx, int my, bool pressed, bool released, bool leftDown, int key,
                              int screenW, int screenH);
void DrawSabotage(render::Framebuffer& fb, const SabotageMenu& m, const SabotageData& d, const data::HouseTables& h,
                  const Font& font);

}
