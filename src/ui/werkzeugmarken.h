// Werkzeugmarken als Hilfssprites (seg19:124f mit seg19:0014). Das Original schreibt sie in jedem Takt des
// AnimationsTimer (seg5:2425), wenn Sprites laufen (DS:0054 != 0) und gezeichnet werden (DS:0056 = 1) und das Werkzeug
// DS:6056 in 6..0x15 liegt; ebenso beim Einschalten der Animationen (seg18:7fb1). Die Datensaetze liegen in der
// Spritetabelle DS:6FD6 und damit im Spielstand:
//   Satz 0      Werkzeugcursor: Heben (6) Art 0x0E, Bild 0x10 + DS:6FD4, Versatz 0x19/6; Senken (7) Art 0x0F, Bild
//               8 + DS:6FD4; Abriss (8) Art 0x0D, Bild 0x3C + DS:6FD4, Versatz 0x10/0; Sabotage (0x15) Art 0x10, Bild
//               0x44 + DS:6FD4, Versatz 0x16/0. DS:6FD4 zaehlt je Aufruf 0..7. Sonst Art 0.
//   Saetze 1..N Art 6 je Zelle: Drahtgitter des Gebaeudes im Baumodus, Flaeche des Gebaeudes unter der Maus bei Abriss
//               und Sabotage, eine Zelle beim Strassenwerkzeug, beim Ziehen die Strassenvorschau. Bild DS:120B (76) +
//               Hangform, wenn erlaubt, sonst 0x17C + Hangform.
// Je Satz rechnet seg18:3496 die Lage im Kartenbild (+0x0C/+0x0E, Bildgroesse +0x10/+0x12, +0x14 = 0); gezeichnet
// werden die Saetze im Takt nach den Sprites von seg19:155b (render::DrawToolSprites).
#pragma once
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../game/sabotage.h"
#include "../save/mapfile.h"
#include <utility>
#include <vector>

namespace ui {

struct ToolMarks {
    int anim = 0;                                   // DS:6FD4
    // Stand des letzten Aufrufs (seg19:124f) zum Zeichnen wie seg19:155b: Werkzeug DS:6056 und Zahl der Marken
    // DS:6FCE. Das Original zeichnet Marken und Werkzeugcursor in jedem Takt aus den Saetzen 0..DS:6FCE, also dort,
    // wo seg19:124f sie zuletzt hinlegte - auch wenn der Zeiger ueber dem Rahmen oder einem Fenster steht.
    int tool = 0x16, count = 0;
};

struct ToolMarkInput {
    int tool = 0x16;                                // DS:6056
    int building = 0;                               // DS:6058
    int sabotageKind = 0;                           // DS:65BA
    int cellX = 0, cellY = 0;                       // Zelle unter der Maus (seg4:3d8d) bzw. 16 Pixel hoeher (seg4:3dad)
    bool roadDrag = false;                          // DS:634C = 1
    std::vector<std::pair<int, int>> roadCells;     // Vorschau beim Ziehen (seg19:0018), in Reihenfolge
};

// seg19:124f. rot: Blickrichtung (Hangform je Ansicht wie seg18:4bfa)
void UpdateToolMarks(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                     const std::vector<game::SabotageKind>& kinds, int rot, ToolMarks& st, const ToolMarkInput& in);

}
