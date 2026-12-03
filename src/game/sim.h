// Simulation im Takt des Originals: THauptschirm.AnimationsTimerTimer (seg5:1e9b, Timer 100 ms).
// Ein Aufruf von Tick() entspricht einem Timer-Ereignis. Nachgebaut sind bisher nur die Teile, die
// den Spielstand fuer die Fertigstellung von Baustellen brauchen; die uebrigen Teilschritte sind als
// Kommentar mit ihrer Adresse an der Stelle vermerkt, an der das Original sie ruft (docs/NOTES.md, Takt).
#pragma once
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"

namespace game {

struct Simulation {
    // Zaehler im Formular THauptschirm (+1D6, +1D8). Sie stehen nicht im Spielstand; der Port setzt sie
    // beim Laden auf 0.
    uint16_t subTicks = 0;      // +1D6: bis 1 x Geschwindigkeit, dann seg2:5307
    uint16_t dayTicks = 0;      // +1D8: 1..5 Teilschritte, bei 6 x Geschwindigkeit Tageswechsel
    // Zahl der Ereignisse und Aktionen, deren Wirkung der Port noch nicht nachbaut (Meldungen, Angebote,
    // Katastrophen, Freigaben). Solange sie 0 bleibt, weicht der Spielstand hier nicht vom Original ab.
    long openEffects = 0;
    long spritesCreated = 0;    // von seg16:0002 angelegte Sprites (nur Zaehlung)
    // Meldungen (seg10:0a54) halten das Spiel an, bis der Spieler das Fenster schliesst. Ohne Fenster (Werkzeug,
    // Oberflaeche ohne Meldungsfenster) schliesst der Port sie am Ende des Takts sofort wieder (closeMessages).
    bool closeMessages = true;
    long messages = 0;          // Takte, in denen eine Meldung das Spiel angehalten hat
    // Meldungsfenster nicht sichtbar, obwohl DS:0067 gesetzt ist (angehalten gespeicherter Stand ohne Schalter
    // meldung_nach_laden). 1996 steht das Spiel dann fuer immer; 1997 (seg5:21f1, erweiterter Modus) laeuft es
    // weiter, bis eine neue Meldung das Fenster oeffnet.
    bool messageHidden = false;
    // Schalter tutorial_ende_1996: Ziel 7 (Tutorial) mit Daten von 1996 endet wie 1997 mit Schlussbild ohne Eintrag.
    // Aus (Original, Werkzeug, Abspieltests): Schutzverletzung in seg9:1bdf, kein Schlussbild, Rest des Takts entfaellt.
    bool tutorialEndFix = false;

    // Ein Timer-Ereignis. Liefert true, wenn in diesem Takt ein neuer Tag begonnen hat.
    bool Tick(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);
};

// Datum im Spielstand (Abschnitt seg7:2bc5): Tag, Monat (1 Byte), Jahr (Word)
struct Date { int day, month, year; };
Date GetDate(const save::SaveGame& g);

// DS:1341: Buchungsklasse je Bauart (HAUSDATA Spalte 5): 0 Unterkunft, 1/2 Betriebe, 3 sonst
int BookingClass(int kind);
// seg3:2493: Spalte der Summentabellen fuer Gebaeude b (10 = keine eigene Spalte)
int BookingColumn(const data::HouseTables& h, int b);
// seg10:0a54: Meldung ins Meldungsbuch (Ptr DS:663A); Fenster je Rubrik setzt DS:0067 = 1. Parameter in der Reihenfolge
// des Ports (siehe sim.cpp): flag (Ansicht zentrieren), Ort x/y, +0x0C/+0x0E, Betrag, +6, +4, Textnummer.
// Liefert 1, wenn eine Wirkung fehlt.
int PostMessage(save::MapFile& map, Random& rng, int flag, int x, int y, int p4, int p5, int32_t amount, int p8, int p9, int text);
// seg16:05c6 Geld leihen: nur wenn Kreditgrenze DS:64CE - amount >= Kredit (DS:6F4C + 4p); dann Geld + amount und
// seg16:04ce (Kredit + amount, Zinsen DS:6F6C + 4p neu). Sonst DS:6F27 + p := 1 (Kredit verweigert), false.
bool Borrow(save::SaveGame& g, int player, int32_t amount);
// seg16:061b Kredit tilgen: nur wenn Geld >= amount und Kredit > 0; Geld - amount, Kredit - amount (nicht unter 0),
// DS:6F27 + p := 0
bool Repay(save::SaveGame& g, int player, int32_t amount);
// seg3:0faa: Punktzahl fuer die Bestenliste, wenn das Spielziel erreicht ist (DS:0068)
int32_t GoalScore(save::MapFile& map, const data::HouseTables& h);
// seg2:0660: Kosten der Renovierung von Gebaeude b im Zustand state (Byte 7 des Listeneintrags; 0x7F = neu)
int32_t RenovationCost(const save::SaveGame& g, const data::HouseTables& h, int b, int state);

// seg7:00eb: Datum um einen Tag weiter (Monatslaengen DS:174B, Schaltjahr bei Jahr mod 4 = 0)
void NextDay(save::SaveGame& g);

// seg3:3084: Ereignistabelle des Szenarios (einmal je Tag). Tageszaehler DS:653A + 1; je freiem Eintrag im
// Zeitfenster eine Zufallszahl (seg1:3d9e). Liefert die Zahl der ausgeloesten Wirkungen, die noch fehlen.
int EventStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);

// seg21:117e: laufende Aktionen (DS:705A) und Sonderereignisse (DS:705E) herunterzaehlen (einmal je Tag).
// Liefert die Zahl der aktiven Eintraege, deren Wirkung noch fehlt.
int ActionStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);

// seg3:129e: Palmen pflanzen, wachsen und sterben lassen (zweimal je Tag, 30 Zufallszellen je Aufruf)
void PalmStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);

// seg2:1b4b: Strandleben an den Unterkuenften der Belegung nachstellen (einmal je Tag)
void BeachStep(save::MapFile& map, const data::GameData& gd, Random& rng);
// seg2:1848: freier Strandplatz in den Ringen 1..6 um das Gebaeude bei (x, y)
bool FindBeachSpot(const save::MapFile& map, const data::GameData& gd, int x, int y, int& outX, int& outY);

// seg2:1bf7: eine Scheibe der Monatsrechnung (step = DS:4A84). Nachgebaut: 0x38 bis 0x52.
int MonthStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng, int32_t step);

// seg15:1419 / 13f1: Bilanzkonto k (0x52..0x6E) von Spieler 1 buchen bzw. lesen (Spielstandfeld seg15:3c28)
void BookBalance(save::SaveGame& g, int k, int32_t amount);
int32_t BalanceAccount(save::SaveGame& g, int k);
// seg15:2617/1452: Saldo und Geldkonten der Bilanz neu berechnen (nach jedem Buchungsblock)
void BalanceRefresh(save::SaveGame& g);

// seg16:124e (ueber 1684): Gebaeude b mit Anker (x, y) austragen - Gegenstueck zu seg16:0eda: Inselflaechen und
// -summen, Eintrag der Liste 1 bzw. 2 (seg14:1e6d/1fe0), Zaehler der Bauarten 9/10, Lage-Wirkung zurueck (seg7:1d10)
void UnregisterBuilding(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int b, int x, int y);
// seg2:0b0b: Wert aller Gebaeude und Baustellen eines Spielers
int32_t PlayerAssetValue(const save::MapFile& map, const data::HouseTables& h, int player);
// seg16:01e7: Geld eines Spielers aendern (Spieler 0 oder unbekannt: nichts)
void ChangeMoney(save::SaveGame& g, int player, int32_t amount);

// seg2:5212: Restbauzeit aller Baustellen um 1 senken, fertige Baustellen werden Gebaeude (seg16:203d)
void CountDownSites(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);

}
