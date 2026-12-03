// Isometrische Kartendarstellung. Kennt weder Fenster noch Eingabe.
#pragma once
#include "framebuffer.h"
#include "../data/gamedata.h"
#include "../save/mapfile.h"
#include <vector>

namespace render {

// Zellraster des Originals: 32 x 16 Pixel je halber Zelle (seg18:33ac rechnet Spalte*64 und Zeile*16).
// Die Kachelbilder sind nur 62 breit; die 2 Pixel Luecke decken die Nachbarzeilen ab.
enum { TILE_W = 62, HALF_W = 32, HALF_H = 16, LEVEL_H = 9 };

// Bildzelle (I,J): Position im gedrehten Raster, so wie sie auf dem Schirm liegt.
// Weltkoordinate (Pixel) der Nord-Ecke einer flachen Bildzelle auf Hoehe 0: x = (I-J)*32, y = (I+J)*16
inline int CellWorldX(int I, int J) { return (I - J) * HALF_W; }
inline int CellWorldY(int I, int J) { return (I + J) * HALF_H; }

// Blickrichtung 0..3. Eine Stufe dreht die Karte um 90 Grad gegen den Uhrzeigersinn:
// die Nord-Ecke der Karte wandert nach Westen (so wie AnsichtFormkorrektur die Hangformen umrechnet).
void ViewToMap(int rot, int I, int J, int& i, int& j);     // Bildzelle -> Kartenzelle
void MapToView(int rot, int i, int j, int& I, int& J);     // Kartenzelle -> Bildzelle

// camX/camY: Weltkoordinate der linken oberen Bildecke.
// sprites: gespeicherte Sprite-Datensaetze mitzeichnen. Nur zur Analyse - das Original zeigt sie so nicht
// (docs/NOTES.md, Abschnitt Animation), deshalb in der Vorgabe aus.
// Kartenzelle unter dem Pufferpunkt (px,py) bei Kamera camX/camY: die vorderste Bodenkachel, deren Maske
// den Punkt deckt (wie seg4:39c2 im Original, das ebenfalls die Kachelmaske abfragt). false = keine.
bool PickCell(const data::GameData& gd, const save::MapFile& map, int camX, int camY, int rot, int px, int py, int& i, int& j);

// Zelle unter dem Punkt (px,py) des Kartenbilds wie seg4:39c2: Spalte px div 32 von oben abgehen ueber die Tabellen im
// Spielstand (Ptr DS:6692/6696/669A/669E Startzelle, DS:668A/668E Schritt) ab dem Ursprung DS:5530/5532/5534 bei
// Blickrichtung DS:007C, bis eine Kachel (Eckhoehe seg11:075e * 9 + DS:00AC[Hangform]) unter py beginnt; dann
// entscheidet ein Pixel von GFXGROUN.BMP an der GFXPOS-Stelle der Hangform (schwarz: die Zelle davor). px/py werden
// vorher auf 0..imgW bzw. 0..imgH begrenzt (seg7:0f19/0f53). Liefert false, wenn die Zelle ausserhalb 0..250 liegt.
bool PickCellSeg4(const data::GameData& gd, const save::MapFile& map, int px, int py, int imgW, int imgH, int& i, int& j);

// Zusaetzliches Bild aus ANIMDAT1 auf einer Kartenzelle, mit dem Boden gezeichnet (z. B. das Drahtgitter
// unter der Maus im Baumodus, seg19:0dd2)
// offX/offY wie Sprite-Felder +4/+6. top: nach allen Objekten zeichnen (Werkzeugcursor Sprite 0, im Original ueber Palmen
// und Gebaeuden, ohne Verdeckung); sonst auf dem Boden wie das Drahtgitter
struct CellOverlay { int i, j, frame; int offX = 0, offY = 0; bool top = false; };

void DrawMap(Framebuffer& fb, const data::GameData& gd, const save::MapFile& map, int camX, int camY, int rot = 0,
             bool sprites = false, const std::vector<CellOverlay>* overlays = nullptr, int imageBottom = -1);
// imageBottom: DS:66B6 im Bildpuffer (Hauptbild: Oberkante 59 + DS:12BE = 405; -1 = fb.h), Nachlauf bei Sturmflut

}
