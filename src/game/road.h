// Strassenbau (Strassenwerkzeug). Nachbau von
//   seg17:3195  Maustaste gedrueckt: Startzelle merken (DS:6344..634C), Boden und Hangform der Startzelle in
//               DS:704E / DS:704F (beide im Spielstand)
//   seg16:2396  Maustaste losgelassen (auch Computerspieler, seg22:1b76): Geld pruefen, seg17:3216 bauen,
//               seg16:2178 Insel und Strassenanschluss der Gebaeude nachfuehren, Geld abbuchen
//   seg17:3216  eine gerade Linie in der Hauptrichtung legen: Strasse (seg17:2831/2b0c) oder, wenn die Startzelle
//               Wasser ist (DS:704E = 2/3), Meeresbruecke (seg17:2a82/2e6a)
// Nach dem Code uebertragen (docs/NOTES.md, Abschnitt Strassenbau); am Original noch nicht geprueft.
// Zieht keine Zufallszahlen.
#pragma once
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"

namespace game {

struct RoadResult {
    int message = 0;      // Meldung des Originals (seg7:232d): 0x0E kein Geld, 0x1F Startzelle ist Bruecke/Strasse
                          // ueber Wasser, 1 bzw. 0x1E Hinweis von seg7:235a (Startzelle belegt, siehe hintObject)
    int hintObject = -1;  // bei message 0x1E: Gebaeude der Startzelle (Text = Kurzname + FEHLER.TXT Zeile 0x1E)
    bool built = false;   // seg17:3216 hat mindestens eine Zelle gelegt
    long cost = 0;        // abgebuchter Betrag (DS:64EE * cells, Einheiten von 10 DM)
    long cells = 0;       // neu belegte Zellen ohne Besitzer (nur die kosten Geld)
    int endX = 0, endY = 0;   // letzte bearbeitete Zelle der Linie (im Original *out; ohne Linie = Startzelle)
    int incomplete = 0;   // Stellen, an denen das Original ueber die Kartenarrays hinaus schreibt oder einen
                          // Nullzeiger benutzt; der Port laesst sie aus
};

// seg17:3195: Maustaste mit dem Strassenwerkzeug in Zelle (x, y) gedrueckt. Setzt DS:6344/6348 = x,
// DS:6346/634A = y, DS:634C = 1, DS:704E = Boden(x, y) (seg1:3e0d), DS:704F = Hangform(x, y) (seg1:3e8d).
// Nur wenn (x, y) in der Karte liegt (seg7:1fc2). Die Vorschau beim Ziehen (seg19:0018) setzt DS:6348/634A auf
// die Zelle unter der Maus; das ist Oberflaeche und fehlt hier.
void RoadMouseDown(save::MapFile& map, int x, int y);

// seg16:2396(player, out, x2, y2, x1, y1): Strasse von (x1, y1) nach (x2, y2). Benutzt DS:704E aus dem Spielstand,
// so wie das Original (fuer Computerspieler also den Wert des letzten Mausklicks des Menschen).
RoadResult BuildRoad(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                     int player, int x1, int y1, int x2, int y2);

// DS:64EE: Kosten je Strassenzelle ("Strassenbaukosten" aus DATA\MODATYP.DAT, seg3:024e). Nicht im Spielstand;
// beim ersten Aufruf gelesen.
long RoadBuildCost();

// Fuer die Vorschau beim Ziehen (seg19:0018, Oberflaeche): die Pruefungen je Zelle mit Startzelle DS:6344/6346 und
// DS:704E aus dem Spielstand (wie nach RoadMouseDown). Aendern nichts.
bool RoadCellAllowed(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int x, int y);    // seg17:2831
bool BridgeCellAllowed(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int x, int y);  // seg17:2a82
bool RoadHereAllowed(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int x, int y);    // seg17:29d8 (ohne Startzelle)

}
