// Bauen (Spielhandlung aus dem Baumenue). Nachbau von
//   seg7:04e3  Pruefung, ob Gebaeude b mit linker oberer Zelle (x,y) gebaut werden darf, und Preis
//   seg16:1d21 Bauen: Baustelle setzen (seg16:1b5e), Bauauftrag anlegen (seg16:15d9 -> seg14:1c7d),
//              Geld abziehen (seg16:01e7), einmalige Gebaeude aus dem Baumenue nehmen (seg4:26b9)
//   seg7:1d10 / 1ae9  Lagewert-Karte DS:5524 im Umkreis eines Gebaeudes aendern
// Alle Zustaende stehen im Spielstand; diese Unit kennt weder Fenster noch Darstellung.
#pragma once
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"

namespace game {

enum { BUILDING_SITE = 0x1f, PALM = 0x0c, NO_OBJECT = 0xff };

struct BuildResult {
    int error = 0;             // 0 = gebaut, sonst Zeilennummer in FEHLER.TXT
    int blockI = -1, blockJ = -1;   // bei Fehler 1: Zelle des Hindernisses (DS:64BA/64BC)
    long cost = 0;             // Preis einschliesslich Zuschlag fuer Hangzellen, in Einheiten von 10 DM
};

// seg7:04e3. player 1 = Mensch (nur dann wird das Geld geprueft).
BuildResult CheckBuild(const save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                       int player, int b, int x, int y);

// seg16:1d21 nach erfolgreicher Pruefung. Liefert true, wenn das Gebaeude danach aus dem Baumenue
// genommen werden muss (HAUSDATA Spalte 6 = 1, nur beim Menschen).
// Palmen (b = 12) setzt das Original ueber eine eigene Routine (seg3:1129), die noch fehlt: dann false
// und keine Aenderung.
bool PlaceBuilding(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                   int player, int b, int x, int y, long cost);

long Money(const save::MapFile& map, int player);   // seg16:0191, Einheiten von 10 DM

// Auch von der Simulation benutzt (Fertigstellung, sim.cpp):
// seg7:1d10: Wirkung von Gebaeudeart obj auf die Lagewert-Karte um die Zelle (i,j); remove nimmt sie zurueck
void BuildingEffect(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                    bool remove, int obj, int i, int j);
// seg7:185d: Lage-Wirkung mit Halbmesser r und Wert value (100 = keine) um die Zelle (x, y); remove nimmt sie zurueck
void LageEffect(save::MapFile& map, bool remove, long r, long value, int x, int y);
// seg7:1e62: Inselnummer der Zelle (x,y), 0 = keine Insel
int IslandAt(const save::MapFile& map, int x, int y);

}
