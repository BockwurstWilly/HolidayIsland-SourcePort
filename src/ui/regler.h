// Schieberegler-Baustein aus seg25 (Konstruktor seg25:09eb, Zeichnen 0aec, Druck 0fe3/0e21, Ziehen 13b0,
// Loslassen 15f7/0f10). Benutzt von Optionen (4 Regler), Startdialog (5) und Gebaeudeuebersicht (Liste, senkrecht).
// Felder wie im Original: +0 y, +2 x, +4 Breite, +6 Hoehe, +0xB waagerecht (Breite >= Hoehe), +0x24 Minimum,
// +0x28 Maximum, +0x2C Wert, +0x30 kleiner Schritt (Pfeil, Vorgabe 1), +0x34 grosser Schritt (Band, Vorgabe 10),
// +0x38 gedrueckter Teil, +0x39/+0x3B Griffabstand in der Marke.
// Teile: 0 Pfeil links/oben, 1 Band vor der Marke, 2 Marke, 3 Band hinter der Marke, 4 Pfeil rechts/unten, 5 keiner.
// Ablauf im Original: Druck auf einen Pfeil zeigt ihn gedrueckt, der Schritt kommt erst beim Loslassen ueber demselben
// Pfeil; Druck aufs Band blaettert sofort um den grossen Schritt; die Marke folgt der Maus mit dem Griffabstand, aber
// nur solange die Maus im Regler steht. Loslassen ausserhalb des Reglers laesst den Teil gedrueckt (wie im Original).
#pragma once
#include "../data/bmp.h"
#include "../render/framebuffer.h"

namespace ui {

struct Regler {
    int x = 0, y = 0, w = 0, h = 0;          // Lage im Fenster
    int lo = 0, hi = 100, v = 1;             // seg25:09eb: Vorgaben 0 / 100 / 1
    int small = 1, page = 10;                // seg25:09eb: Vorgaben 1 / 10
    int part = 5;                            // +0x38
    int grab = 0;                            // +0x39 bzw. +0x3B nach dem Druck auf die Marke
    bool Horizontal() const { return w >= h; }
};

bool ReglerHit(const Regler& r, int px, int py);   // seg25:006b, Raender eingeschlossen
int ReglerThumb(const Regler& r);                   // Abstand der Marke vom Pfeil (seg34:14a4/14e1: (v-lo)*Spanne/(hi-lo))
// Rueckgabe jeweils: Wert oder Anzeige geaendert (+0x3D)
bool ReglerDown(Regler& r, int px, int py);          // seg25:0fe3 -> 0e21
bool ReglerMove(Regler& r, int px, int py);          // seg25:13b0
bool ReglerUp(Regler& r, int px, int py);            // seg25:15f7 -> 0f10

// seg25:0aec: Band, Pfeile (gedrueckt bei Teil 0 bzw. 4), Marke nur wenn hi != lo. ox/oy: Fensterursprung
void DrawRegler(render::Framebuffer& fb, const Regler& r, int ox, int oy, const data::Atlas& dec, const data::Atlas& decPressed,
                const data::Atlas& inc, const data::Atlas& incPressed, const data::Atlas& thumb, const data::Atlas& panel);

}
