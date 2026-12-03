// Pause (Formular TPauseform, seg9:3a60 ff.). Werkzeugknopf 1 (Tasse) bzw. 2/P/Pause-Taste: PAUSE1.BMP auf 350 x 210
// gestreckt, mittig (Left = DS:54FC/2 - 175, Top = DS:54FE/2 - 105, seg9:3a7a), immer oben. Das Spiel steht, solange
// das Fenster offen ist; Knopf 1 bleibt eingerastet und die Werkzeugleiste ist gesperrt. Klick ins Bild
// (PausebildClick seg9:3bf4) oder eine Taste (FormKeyDown seg9:3c05) schliessen: seg9:3bac versteckt das Fenster,
// loest Knopf 1 (seg3:2ade), gibt die Werkzeugleiste frei (seg3:29cc) und zeichnet neu.
#pragma once
#include "font.h"
#include "../data/files.h"

namespace ui {

struct PauseData { data::Atlas picture; };
PauseData LoadPause();                         // wirft data::Error

struct Pause { bool visible = false; int left = 0, top = 0; };
void OpenPause(Pause& p, int screenW, int screenH);
// true: geschlossen (Klick ins Fenster oder Taste)
bool UpdatePause(Pause& p, int mx, int my, bool pressed, int vk);
void DrawPause(render::Framebuffer& fb, const Pause& p, const PauseData& d);

}
