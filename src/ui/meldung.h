// Meldungsfenster "Island News" (Formular TFernseher, seg10). Oeffnet, wenn eine Meldung das Spiel anhaelt: die
// Simulation (seg10:0a54, game::PostMessage) schreibt den Eintrag ins Meldungsbuch (Ptr DS:663A, Index DS:6638) und
// setzt DS:0067 = 1; einziger anderer Schreiber von DS:0067 ist dieses Fenster, das beim Schliessen 0 setzt
// (seg10:077a). Die Oberflaeche zeigt es also, solange DS:0067 = 1 ist.
// Aufbau (seg10:12e9/087f): Titelleiste TVLEIS.BMP 352 x 16 mit "Nachrichten", darunter TVBILD.BMP 352 x 319 mit
// dem Bild der Meldung (DATA\FILENAME.DAT, 125 x 125 bei 54,72), Datum, Text (NACHRICH.TXT, drei Varianten je
// Meldung) und vier Knoepfen (Ort zeigen, zurueck, vor, aus; TVKNOPF.BMP). Rechtecke DS:1A52.
#pragma once
#include "font.h"
#include "../data/housedata.h"
#include "../save/savegame.h"
#include <string>
#include <vector>

namespace ui {

struct MeldungData {
    data::Atlas back, title, buttons, anim, close, closePressed;
    std::string caption;                        // NACHRICH.TXT Zeile 1 ("Nachrichten", DS:6634)
    std::vector<std::string> texts;             // NACHRICH.TXT: je Meldung drei Varianten (Index Meldung * 3 + Variante)
    std::vector<std::string> pictures;          // DATA\FILENAME.DAT (Bild je Meldung, DS:6630)
};

MeldungData LoadMeldungData();                  // wirft data::Error

struct Meldung {
    int left = -1, top = -1;                    // -1: beim ersten Oeffnen mittig (seg10:1ffd)
    int pressed = 0;                            // DS:664E: 1..4 Knopf, 5 Schliessfeld, 6 Titelleiste
    int grabX = 0, grabY = 0;
    int pictureFor = -1;                        // Meldungsnummer, deren Bild geladen ist
    data::Atlas picture;                        // Bild der angezeigten Meldung (leer, wenn es fehlt)
};

// Fenster sichtbar? (DS:0067 = 1)
bool MeldungOpen(const save::SaveGame& g);

struct MeldungEvents {
    bool mouseOver = false;
    bool closed = false;
    bool jump = false; int jumpI = 0, jumpJ = 0;    // Knopf "Ort" (DS:662E = 1): Hauptansicht auf den Ort der Meldung
    bool jumpBack = false;                          // Knopf "Ort" erneut (DS:662E = 0): Ansicht wie vor der Meldung
};
// seg10:15e6/1794/1939/1a4b (Maus), seg10:26f6 (Tasten: Esc/Leertaste schliessen, Pfeile blaettern, Enter Ort).
// key: 27, 13, 37, 39 wie platform::Input::key; vk: Leertaste als 0x20.
MeldungEvents UpdateMeldung(Meldung& m, save::SaveGame& g, int mx, int my, bool pressed, bool released, bool leftDown,
                            int key, int vk, int screenW, int screenH);
void DrawMeldung(render::Framebuffer& fb, Meldung& m, const MeldungData& d, const save::SaveGame& g,
                 const data::HouseTables& h, const Font& font, int screenW, int screenH);
// seg10:03c5: Text der Meldung k mit eingesetzten Namen (&1/&2), Betraegen (}1/}2) und Waehrung ($)
std::string MeldungText(const MeldungData& d, const save::SaveGame& g, const data::HouseTables& h, int k);

}
