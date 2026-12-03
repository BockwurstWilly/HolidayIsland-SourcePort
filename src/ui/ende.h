// Beenden-Rueckfrage (Formular TEndeform, seg5, im Original DS:6612). Aus dem Dateimenue ("Beenden", Taste Q).
// Bild EXITFORM.BMP 185 x 85, mittig; Titel und Hinweis aus SONSTIGE.TXT, Knoepfe OK und Abbruch (BILBUTPR gedrueckt).
// OK speichert MAPS\Last.map (seg10:2bae) und beendet (seg14:0f52); Abbruch, Schliessfeld, Esc, Leertaste schliessen.
// Rechtecke DS:18BA. Solange es offen ist, steht das Spiel (seg5:24a0) und die anderen Fenster sind gesperrt.
#pragma once
#include "font.h"
#include <string>

namespace ui {

struct EndeData {
    data::Atlas back, buttonPressed, closePressed;
    std::string title, label, ok, cancel;       // SONSTIGE.TXT Texte 1, 2, 3, 4 der _TXT-Liste
};

EndeData LoadEndeData();                        // wirft data::Error

struct Ende {
    bool visible = false;
    int left = 0, top = 0;
    int pressed = 0;                            // DS:661E: 1 Schliessfeld, 2 Titelleiste, 5 Abbruch, 7 OK
    int grabX = 0, grabY = 0;
};

void OpenEnde(Ende& e, int screenW, int screenH);   // seg5:3b5f

struct EndeEvents { bool mouseOver = false; bool closed = false; bool quit = false; };
// quit: Spielstand nach MAPS\Last.map schreiben und beenden (macht der Aufrufer)
EndeEvents UpdateEnde(Ende& e, int mx, int my, bool pressed, bool released, bool leftDown, int key, int vk,
                      int screenW, int screenH);
void DrawEnde(render::Framebuffer& fb, const Ende& e, const EndeData& d, const Font& font);

}
