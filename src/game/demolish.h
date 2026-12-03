// Abriss (seg16:280b) und was dazugehoert: Bodenart nach dem Abriss (seg23:3199), Strassenstuecke neu bestimmen
// (seg17:232a/22be, Nachbarn seg17:302a). Wird vom Spieler (Abrisswerkzeug, player 1) und von Katastrophen und
// Computerspielern (player 0 = ohne Geld, ohne Besitzerpruefung) gerufen.
// Nach dem Code uebertragen (docs/NOTES.md, Abschnitt Abriss); am Original noch nicht geprueft.
#pragma once
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"

namespace game {

struct DemolishResult {
    int message = 0;     // 0 = abgerissen bzw. nichts zu tun, sonst Meldung des Originals (seg7:232d): 0x0E kein Geld,
                         // 0x17 fremder Besitz, 0x18 nichts abzureissen, 0x1D nicht abreissbar
    bool done = false;   // etwas wurde abgerissen
    long cost = 0;       // abgebuchter Betrag (Einheiten von 10 DM; bei Baustellen negativ = Erstattung)
    int incomplete = 0;  // Teile, die der Port noch nicht nachbaut
};

// seg16:280b(player, x, y)
DemolishResult Demolish(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                        int player, int x, int y);

// Katastrophen (seg21), gerufen vom Ereignisschritt (seg3:3084) und vom Takt:
// Sturmflut (Text 0x2B, seg21:0b49): alle Gebaeude und Strassen auf Zellen mit tiefster Ecke < 2 abreissen
void StormFlood(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);
// Erdbeben (Text 6, seg21:0d09): Beginn; je Takt mit +1D6 = 1 seg21:0d1c: 100 Zufallszellen abreissen
void QuakeStart(save::MapFile& map);
void QuakeHits(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);
// Oelpest (Text 5, seg21:074d): Ort im Meer vor einem Strand suchen, Oelflecken (Sprites 0x2B..0x2D), Lage-Wirkung
void OilSpill(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng, int& x, int& y);
// Ende (seg21:0cce/0ddc/0915): versicherter Schaden zurueck an Spieler 1 (Bilanz 0x6A); Oelpest: Lage und Flecken weg
void DisasterEnd(save::MapFile& map, const data::GameData& gd, Random& rng, int text);

// seg23:3199: Bodenart einer leeren Zelle aus ihrer Hoehenlage (Wasser, Sand, Gras, Uebergang)
void ResetGround(save::MapFile& map, const data::GameData& gd, int x, int y);
// seg17:302a: die vier Nachbarstrassen von (x, y) neu ausrichten
void FixRoadNeighbours(save::MapFile& map, const data::GameData& gd, int x, int y);

}
