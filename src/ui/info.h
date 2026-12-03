// INFO aus den Optionen (Formular TCreditform, seg7:3c41..3ec4, geoeffnet seg13:01ab). Bild CREDITS.BMP 640 x 480,
// mittig; sichtbar ist nur das Schliessfeld (der Knopf "Schliessen" bei 248,452 wird angelegt, aber nie gezeigt).
// Solange es offen ist, sind die Optionen gesperrt.
#pragma once
#include "font.h"

namespace ui {

struct InfoData { data::Atlas back, close, closePressed; };
InfoData LoadInfoData();                         // wirft data::Error

struct Credits { bool visible = false; int left = 0, top = 0; bool pressed = false; };
void OpenCredits(Credits& c, int screenW, int screenH);

struct CreditsEvents { bool mouseOver = false; bool closed = false; };
CreditsEvents UpdateCredits(Credits& c, int mx, int my, bool pressed, bool released, int key);
void DrawCredits(render::Framebuffer& fb, const Credits& c, const InfoData& d);

}
