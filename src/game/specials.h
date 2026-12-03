// Sondergebaeude 0x6F..0x7C und ihre Sonderereignisse (Tabelle Ptr DS:705E, 3 Eintraege zu 8 Bytes:
// Byte 0 Art 0..2, Word 1/3 Ort x/y, Word 5 Resttage, Byte 7 aktiv). Nachbau von
//   seg21:02ad  beim Fertigstellen (seg16:2103): freien Eintrag belegen; Gebaeude 0x6F -> Art 0 (60 Tage),
//               0x71..0x74 -> Art 1 (60 Tage), 0x79/0x7A -> Art 2 (30 Tage); andere: Eintrag aktiv, Art unveraendert
//   seg21:0026  Gebaeude auf seiner ganzen Flaeche wechseln (Ruhe <-> aktiv), Listeneintrag nachfuehren
//   seg21:144b  Tagesschritt (Teil von seg21:117e): je Art und Resttag Wechsel, Lage, Ruf, Meldung, Boote
// Ruhezustand = Menge DS:1438 {0x6F, 0x71..0x74, 0x79, 0x7A}, aktiv = Menge DS:1418 {0x70, 0x75..0x78, 0x7B, 0x7C}.
// Nach dem Code uebertragen, am Original noch nicht geprueft.
#pragma once
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"

namespace game {

// seg21:02ad(b, x, y)
void CreateSpecial(save::MapFile& map, int b, int x, int y);
// seg21:0026(b, x, y)
void ChangeSpecial(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int b, int x, int y);
// seg21:144b: ein Tag fuer die Tabelle DS:705E. Liefert die Zahl fehlender Wirkungen (0).
int SpecialDay(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);

}
