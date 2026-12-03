// Inselgenerator ("Start" im Startdialog, seg12). Nachbau in newisland.cpp, Aufrufkette dort beschrieben.
// Schnittstelle mit der Oberflaechen-Sitzung abgestimmt; die Einstellungen sind die Werte, die der Startdialog
// im Datensegment setzt.
#pragma once
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"
#include <string>
#include <vector>

namespace game {

struct NewIslandSettings {
    std::string name;       // DS:0102 (auch DS:0A02 = Name Spieler 1)
    int color = 1;          // DS:0074, Farbe Spieler 1 (1..8)
    int difficulty = 0;     // DS:008C, 0..2
    int computers = 0;      // DS:1478, 0..7
    int islandForm = 0;     // DS:008A, 0 Atoll, 1 Inselgruppe, 2 eine Insel
    int relief = 0;         // DS:008E, 0..4
    int land = 0;           // DS:0090, 0..4
    int rivers = 0;         // DS:0092, 0..10
    int scenario = 0;       // DS:006E, 0 Standardspiel, 1..6 Szenario aus SZENARIO.TXT (extended version: also 8..13)
};

// Neues Spiel: laedt MAPS\tutorial.map als Geruest, erzeugt die Insel (seg23:52d4) und setzt die Spielwerte
// wie die Startkette des Originals; Szenario 1..6: danach SZENARIO\<Name>.his und die Anpassungen aus seg1
// (Zustand 0x5DC). Einzelheiten und Luecken in newisland.cpp, am Ende map.Bind().
// rng.seed ist der RandSeed beim Druck auf "Start". Liefert false bei ungueltigem Szenario oder wenn Vorlage
// bzw. Datendateien fehlen; map ist dann unbestimmt.
bool NewIsland(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
               const NewIslandSettings& s, Random& rng);

// seg1:21a0 (Szenarien 1, 4, 6): Gebaeude, die das Original nach dem Laden des Szenarios aus dem Baumenue
// nimmt (seg4:23f8-Zustand, nicht im Spielstand). Die Oberflaeche wendet sie mit RemoveFromBauMenue an.
std::vector<int> ScenarioMenuRemovals(int scenario);

}
