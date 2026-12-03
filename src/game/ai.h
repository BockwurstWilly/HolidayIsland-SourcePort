// Computerspieler (seg22 des Originals). Nachbau Routine fuer Routine nach dem Code (docs/NOTES.md, Abschnitt
// "Computerspieler"); jede Routine zieht ihre Zufallszahlen in der Reihenfolge des Originals.
//   seg22:302e  Einstieg aus der Monatsrechnung (seg2:1bf7, alle Zaehlerstaende ohne eigene Scheibe, wenn DS:0057):
//               je Aufruf ist ein Computerspieler dran (DS:70C2 mod DS:1478 + 2) -> seg22:2d5a
//   seg22:2d5a  Oberzustand DS:70CA: 0/1 Planen (2463), 2 Finanzen (2a60), 4 Warten, 5 Abreissen/Verkaufen (2ade)
//   seg22:2463  Planungszustand DS:70C6: Klasse (0987), Gebaeude (078a), Platz (13f6/1454), Bauen (163b),
//               Einebnen (173b), Strasse (1b0a), Strassenpunkt (1f44), Inselwechsel (21de), Startinsel (207b)
//   seg22:0523  Gebaeudefreigabe fuer die Computerspieler (Tabelle DS:70EA), seg22:2cc1 Bauauftrag aus einem Angebot
//   seg22:0373  Gebote aller Spieler auf ein Angebot (DS:654A + 4 * Spieler)
// Die Daten stehen alle im Spielstand (Abschnitt seg22:32ec und DS:6512).
#pragma once
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"

namespace game {

// seg22:302e. Der Aufrufer prueft DS:0057 (seg2:4f54).
void AiStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);

// seg21:0691(b, player), Computeranteil. player 0 (AiUnlock): seg22:0523 - Gebaeude b in die Tabellen DS:70EA
// (0x60/0x64/0x68 mit den drei folgenden, 0x2C/0x2E/0x30/0x32 mit dem folgenden). player 2..7 (AiOrder): seg22:2cc1 -
// dieser Computerspieler baut b als Naechstes. player 1 betrifft nur das Baumenue.
void AiUnlock(save::SaveGame& g, const data::HouseTables& h, int b);
void AiOrder(save::SaveGame& g, int b, int player);

// seg16:15d9 nach seg14:1c7d: Bauauftrag (vorderster Eintrag der Liste 3) bekommt die Klasse cls in Byte 8; gehoert
// die Zelle einem Computerspieler, steigt DS:6512[Besitzer][cls] um die Kapazitaet (HAUSDATA Spalte 3).
void AiSiteStarted(save::MapFile& map, const data::HouseTables& h, int cls);
// seg16:203d: Baustelle fertig - DS:6512[Besitzer][site[8]] sinkt um die Kapazitaet. owner = Besitzer der Ankerzelle.
void AiSiteFinished(save::SaveGame& g, const data::HouseTables& h, int owner, const save::Bytes& site);

// seg22:0373(base): Gebote der Spieler 1..8 (im Original DS:654A + 4 * Spieler, nicht im Spielstand; seg6:0dde ruft
// das vor dem Angebotsfenster). bids[1..8]; je Computerspieler, der bietet, eine Zufallszahl Random(1000).
void AiBids(save::MapFile& map, Random& rng, int32_t base, int32_t bids[9]);

}
