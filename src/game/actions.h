// Handlungen an einem Gebaeude oder einer Baustelle (Knoepfe der Infobox, seg8:24d6). Nachbau von
//   seg3:1931  Renovieren (Zustand 0x7F, Kosten seg2:0660)
//   seg3:19f1  Bauarbeiter bestechen (5000, Restbauzeit kuerzen)
//   seg3:1d62 / seg3:1e05  Miete einer Unterkunft hoeher / niedriger (Longint +0x12 des Eintrags in Liste 1)
//   seg3:1ae2 / seg3:1c86  Preis eines Betriebs hoeher / niedriger (Longint +0x16 des Eintrags in Liste 2)
//   seg3:3006  Eintrag k der Ereignistabelle belegen (ruft die Infobox beim Verkaufen)
// Zelle (x, y) darf jede Zelle des Gebaeudes sein; die Ankerzelle sucht die Funktion selbst (seg7:154c).
// Nach dem Code uebertragen, am Original noch nicht geprueft.
#pragma once
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"
#include "random.h"

namespace game {

struct ActionResult {
    int message = 0;      // 0 = ausgefuehrt bzw. nichts zu tun; sonst Meldung des Originals (seg7:232d), 0x0E kein Geld
    bool done = false;    // etwas wurde geaendert
    long cost = 0;        // abgebuchter Betrag (Einheiten von 10 DM)
};

// Ankerzelle (linke obere Zelle) des Gebaeudes an (x, y); false, wenn dort kein Gebaeude steht
bool BuildingAnchor(const save::MapFile& map, const data::GameData& gd, int x, int y, int& ax, int& ay);

// seg3:1931(player, Eintrag): Gebaeude aus Liste 1 oder 2 renovieren
ActionResult Renovate(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int player, int x, int y);
// seg3:19f1(player, Bauauftrag): Baustelle beschleunigen, ab 5000 auf dem Konto
ActionResult Bribe(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int player, int x, int y);
// dir > 0 hoeher, dir < 0 niedriger: Unterkunft (Liste 1) seg3:1d62 / seg3:1e05, Betrieb (Liste 2) seg3:1ae2 / seg3:1c86
ActionResult ChangePrice(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int x, int y, int dir);

// Die Stufenfunktionen einzeln (Werte in Einheiten von 10 DM)
int32_t RentUp(int32_t v);                                         // seg3:1d62
int32_t RentDown(int32_t v);                                       // seg3:1e05
int32_t PriceUp(const data::HouseTables& h, int b, int32_t v);     // seg3:1ae2
int32_t PriceDown(int32_t v);                                      // seg3:1c86

// seg3:3006(k, a, -, b, -, c): Ereignis k: Chance 0x3FFFC (loest sicher aus), +0x14 (Betrag) := b, +0x2C := a,
// +0x30 (Ort) := c. Die zweite und vierte Longint-Angabe liest das Original nicht.
void SetEvent(save::MapFile& map, int k, int32_t a, int32_t b, int32_t c);

// Verkaufen (Infobox seg8:24d6, Fall 4): nur wenn Ereignis 9 nicht laeuft (Longint +0x0C = 0). Wert W = Preis / 4
// (HAUSPREI +0), bei Preis <= 10 dagegen HAUSPREI +8 * 2; dann SetEvent(9, 1, W, x | y << 16) mit der Ankerzelle.
// Das Ereignis loest am naechsten Tag aus (Angebot). Liefert false, wenn nichts geschah.
bool Sell(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int x, int y);

// seg6:08e7 Angebot annehmen (Knopf im Angebotsfenster): Spieler DS:6548 zahlt DS:654A (Spieler 1: Bilanz 0x67),
// dann je Angebotstext DS:656E Meldung und Folge: Gebaeude freigeben (seg21:0691), Gebaeude kaufen (Text 0x15,
// Ereignis 9: Besitz seg21:03ca, Preis an den Verkaeufer) oder Firma uebernehmen (Text 0x16, Ereignis 10:
// seg21:0346). Das Ablehnen aendert am Spielstand nichts.
void AcceptOffer(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);

}
