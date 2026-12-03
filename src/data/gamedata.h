// Alle unveraenderlichen Originaldaten, die der Port derzeit braucht (Atlanten und Lagetabellen).
#pragma once
#include "bmp.h"
#include "dattable.h"

namespace data {

struct GameData {
    Atlas ground, palm, haus1, haus5, haus6, haus9, flug;
    Atlas groundAnim, buildingAnim, vehicles;      // GROUNDAN, GRANIM2, AUTO: Bilder des Sprite-Systems
    // Spalten siehe docs/NOTES.md, Abschnitt Tile-Rendering
    std::vector<Row> groundPos, groundNr, strasPos, flussPos, hausPos, hausNr;
    std::vector<Row> gfxPos;                       // GFXPOS.DAT (Ptr DS:54DE, seg10:3172): Kachel je Block*19 + Hangform
    // DARSTELL.DAT: Umrechnung je Blickrichtung 0..3, Index = Richtung*Anzahl + Wert
    enum { SHAPES = 19, ROADS = 45, RIVERS = 40 };
    std::vector<int> viewShape, viewRoad, viewRiver;

    // ANIMDAT1.DAT: ein Sprite-Bild je Zeile. Spalten: Hoehe, Breite, x, y, Maskex, Maskey, vier Versatzwerte, Grafikseite
    std::vector<Row> animFrames;
    const Atlas* SpritePage(int page) const;       // Grafikseite aus ANIMDAT1 -> Atlas
    // ANIMDAT4.DAT (Ptr DS:6FC6): 8 Schienen zu 16 Punkten, je Punkt x, y, Richtung 0..7
    std::vector<Row> animRails;

    // HAUSNR.DAT Spalte "WoistGrafik" -> Atlas
    const Atlas* HouseAtlas(int woIstGrafik) const;
};

GameData LoadGameData();   // wirft data::Error

}
