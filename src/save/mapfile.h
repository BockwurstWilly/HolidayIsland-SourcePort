// Sicht der Darstellung auf einen Spielstand: die Kartenarrays und die Spielerfarben.
// Die Daten selbst gehoeren dem SaveGame (savegame.h).
#pragma once
#include "savegame.h"

namespace save {

enum { MAPN = 251 };                       // array[0..250, 0..250]

struct MapFile {
    MapFile() = default;
    MapFile(const MapFile&) = delete;      // die Zeiger unten zeigen in `game`
    MapFile& operator=(const MapFile&) = delete;

    SaveGame game;

    // Kartenarrays, Zelle (i,j) bei i*MAPN + j
    const uint8_t* height  = nullptr;      // Vertex-Hoehen 0..11          (Zeiger DS:5500)
    const uint8_t* ground  = nullptr;      // Bodentyp, >=10 Strasse, >=55 Fluss (DS:5504)
    const uint8_t* object  = nullptr;      // Index in HAUSNR.DAT, 255 = leer    (DS:5508)
    const uint8_t* shape   = nullptr;      // Hangform 0..18                     (DS:550C)
    const uint8_t* variant = nullptr;      // Boden- bzw. Objektvariante         (DS:5510)
    const uint8_t* owner   = nullptr;      // 0 = niemand, 1..8 = Spieler        (DS:5514)
    const uint8_t* occupancy = nullptr;    // Auslastung in Prozent, nur Gebaeude (DS:5518)

    static bool InMap(int i, int j) { return i >= 0 && j >= 0 && i < MAPN && j < MAPN; }
    // Hoehe der Nord-Ecke der Zelle: N=H[i-1][j-1], O=H[i][j-1], S=H[i][j], W=H[i-1][j]
    int NorthHeight(int i, int j) const {
        return (i > 0 && j > 0 && i <= MAPN && j <= MAPN) ? height[(i - 1) * MAPN + (j - 1)] : 0;
    }
    // Sprite-System (Segment 18): 1601 Datensaetze zu 40 Bytes, Zeiger DS:6FD6
    enum { SPRITE_COUNT = 1601, SPRITE_BYTES = 40 };
    struct Sprite {
        int i, j;          // Kartenzelle (Words 0, 1)
        int offX, offY;    // Versatz innerhalb der Zelle (Words 2, 3)
        int frame;         // Zeile in ANIMDAT1.DAT (Word 5)
        int type;          // Byte 23: 0 = frei, sonst Art (2 Wal, 3 Hai, 6 Drahtgitter, ...)
    };
    Sprite GetSprite(int index) const;

    int PlayerColor(int player) const;     // 1..8, 0 wenn unbekannt             (DS:0074)

    // Anzeige an Gebaeuden (seg11:196e, Schalter im Spielstand, gesetzt in seg13:065a ff.):
    // DS:0058 = Besitzer-V in Spielerfarbe, sonst DS:0059 = Auslastungs-V, sonst nichts.
    bool ShowOwner() const;
    bool ShowOccupancy() const;
    // Zeile der Tabellen gfxspielerzeigerpos (DS:66C6, [1..3, 1..8]) bzw. gfxAuslastungszeigerpos
    // (DS:66C2, [1..3, 0..10]) aus DARSTELL.DAT, im Spielstand mitgespeichert. Je Zeile 12 Integer im
    // HAUSPOS-Format (Hoehe, Breite, x, y, Maskex, Maskey, ytab, xtab, ...). false bei ungueltigem Index.
    bool OwnerMarker(int kind, int color, int out[8]) const;
    bool OccupancyMarker(int kind, int level, int out[8]) const;

    void Bind();                           // Zeiger nach Aenderungen an `game` neu setzen
};

// relPath relativ zum Datenordner. Wirft data::Error.
void LoadMap(const std::string& relPath, MapFile& out);

}
