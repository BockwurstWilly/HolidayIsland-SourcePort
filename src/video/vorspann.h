// Vorspann und Hintergrund (Formular THintergrund, seg1; Ablauf ueber Timer1.Tag in Timer1Timer seg1:2466).
//   Tag 0x190  sunflow.avi im FilmPanel 432 x 320, mittig auf Schwarz (Abbruch: Taste oder Klick, Tag 0x19A)
//   Tag 0x1A6  holiday.mid (ohne Abfrage von DS:005B), nach 1 s
//   Tag 0x1AE  Titelbild tit<Aufloesung>.BMP, 3 s lang
//   Tag 0x1C2  Hintergrund bck<Aufloesung>.BMP, dann der Startdialog
//   Tag 0x457  nach Start bzw. Laden im Startdialog: titel.avi im FilmPanel ueber dem Hintergrund, die Musik laeuft
//              weiter (Abbruch: Taste oder Klick, Tag 0x459)
// Aufloesung: das Original waehlt das Bild nach der Fenstergroesse (640x480, 800x600, 1024x768, 1152x870,
// 1280x1024, je +-20 Pixel); der Port nimmt das groesste Bild, das in den Bildpuffer passt, mittig.
#pragma once
#include "player.h"
#include "../data/bmp.h"

namespace video {

struct Vorspann {
    enum Phase { FILM, WAIT, TITLE, DONE } phase = DONE;
    Player film;
    data::Atlas title, back;
    double t = 0;
};

// Bilder laden und sunflow.avi starten (seg1 Tag 0x64..0x190). Fehlt der Film, beginnt es mit der Musik.
// full = false (Einstellung intro=0): ohne Film und Titelbild gleich zum Hintergrund, holiday.mid startet trotzdem.
void StartVorspann(Vorspann& v, int screenW, int screenH, bool full = true);
// skip: Taste oder Klick (seg1:3938 / 39b7) - wirkt nur waehrend des Films. true, solange der Vorspann laeuft.
bool UpdateVorspann(Vorspann& v, double dt, bool skip);
void DrawVorspann(render::Framebuffer& fb, const Vorspann& v);

// Hintergrund bck*.BMP mittig (hinter dem Startdialog); schwarz, wenn keiner geladen ist
void DrawHintergrund(render::Framebuffer& fb, const Vorspann& v);

// titel.avi (seg1 Tag 0x457..0x460) ueber dem Hintergrund; Mixer ab/an (seg21:2518/254f)
void StartTitelfilm(Vorspann& v);
bool UpdateTitelfilm(Vorspann& v, double dt, bool skip);
void DrawTitelfilm(render::Framebuffer& fb, const Vorspann& v);

}
