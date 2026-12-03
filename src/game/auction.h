// Auktion ("Angebot", Formular TAuktionsform, Objektzeiger DS:6544) - Spiellogik von seg6:08ac .. seg6:28fd.
// Nach dem Code uebertragen, am Original noch nicht geprueft. Das Fenster (Bilder, Texte AUKTION.TXT, Leiste,
// Animationen) baut die Oberflaeche; hier stehen nur Zustandswechsel, Zufallszahlen und Geld/Besitz.
//
// Zeitgeber des Formulars (Felder des Objekts):
//   +0x180 Timer1 (3000 ms) seg6:190d  Zuschlag ausfuehren: Fenster zu (seg6:0476, wenn noch offen), seg6:08e7
//   +0x184 Timer2           seg6:1940  von seg6:08ac (Offer) eingeschaltet; wartet, bis kein Meldungsfenster mehr
//                                      laeuft (DS:662D = 0), dann seg6:0dde (Fenster auf)
//   +0x188 Timer3 (100 ms)  seg6:1973  Bietrunde: "zum ersten/zweiten/dritten", Gebote der Computerspieler,
//                                      danach Animation seg6:0221
// Timer1.Tag (+0x0C) = 1 heisst "Fenster schon geschlossen" (seg6:0476 setzt es, seg6:0dde loescht es).
//
// Felder (S = im Spielstand):
//   DS:6548 S  Hoechstbietender (0 = noch keiner)     DS:654A S  aktuelles Gebot (Longint)
//   DS:654E..656C  Hoechstgebote der Spieler 1..8 (DS:654A + 4 * p, seg22:0373), nicht im Spielstand -> bids
//   DS:656E S  Angebotstext                            DS:659C S  Gebot (Kopie fuer die Anzeige)
//   DS:6596 S  Figur des Bietenden (DS:0073 + p)       DS:6599 S  gedrueckter Bereich (3 Knopf, 4 verlassen,
//   DS:659A S  Doppelklick auf der Titelleiste                    5 Titelleiste, 6 Schliessfeld; 0 keiner)
//   DS:65A0 S  Stufe: 0xFF noch kein Gebot, 0 geboten, 1..3 zum ersten/zweiten/dritten (danach weiter hoch)
//   DS:65A2 S  Taktzaehler (Longint)                   DS:65A6 S  Bezug des Zaehlers (Longint, immer 0)
//   DS:65AA    GetTickCount beim letzten Stufenwechsel (Animation)  DS:65AE  Auktion laeuft (Knopf "starten")
//   DS:65B4/65B6, DS:65B8/65B9  Animationen Hammer / Zuschauer (seg6:0221)
//   DS:0063 S  Option "Auktion wartet" (Knopf "starten" statt sofortigem Beginn)
// Schrittweite eines Gebots: DS:654A / 20 (seg34:14e1), fuer Mensch und Computer gleich.
#pragma once
#include <cstdint>
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"

namespace game {

// Bereiche des Fensters (seg6:01d4, Rechtecke): 3 Knopf "Mehr bieten"/"starten", 4 "verlassen" (Leiste +0x190),
// 5 Titelleiste zum Verschieben, 6 Schliessfeld (Titelleiste +0x18C)
enum AuctionRegion { AUCTION_NONE = 0, AUCTION_BUTTON = 3, AUCTION_LEAVE = 4, AUCTION_TITLE = 5, AUCTION_CLOSE = 6 };

// Was das Original ausserhalb des Spielstands haelt (Formularzustand und DS-Felder ohne Speicherplatz)
struct AuctionState {
    bool timer1 = false;      // +0x180 an: Zuschlag erteilt, nach 3000 ms AuctionTimer1
    bool timer2 = false;      // +0x184 an: Angebot wartet auf das Fenster (AuctionTimer2)
    bool timer3 = false;      // +0x188 an: Fenster offen, Bietrunde laeuft (AuctionTimer3)
    bool closed = false;      // Timer1.Tag: Fenster bereits zu (seg6:0476)
    bool started = false;     // DS:65AE
    int32_t bids[9] = {};     // DS:654A + 4 * p, p = 1..8 (seg22:0373); bids[0] unbenutzt
    uint32_t phaseTick = 0;   // DS:65AA
    bool hammer = false;      // DS:65B8: Hammeranimation laeuft (Bild DS:65B4, 0..6)
    bool crowd = false;       // DS:65B9: Zuschauer winken (Bild DS:65B6, 0..3)
    int hammerFrame = 0;      // DS:65B4
    int crowdFrame = 0;       // DS:65B6
};

// Rueckmeldungen an die Oberflaeche (alles nur Darstellung; der Spielstand ist schon geaendert)
struct AuctionEvents {
    bool noWindow = false;    // seg6:0dde ohne Fenster erledigt (Verkauf eines eigenen Gebaeudes, seg6:0c82)
    bool opened = false;      // Fenster aufbauen (seg6:0dde), Spiel anhalten (seg5:24a0), Formulare sperren
    bool started = false;     // Knopf "starten" gedrueckt: Startgebot, "Mehr bieten" zeichnen
    int raisedBy = 0;         // seg6:15ef: Spieler hat erhoeht (Figur DS:6596 laeuft, Anzeige seg6:05a3)
    int phaseChanged = 0;     // neue Stufe DS:65A0 (1..3: Geraeusch 0x1A..0x1C, seg21:30b6)
    bool sold = false;        // Stufe 3: "<Name> erhielt den Zuschlag" (Name DS:0902 + 0x100 * DS:6548)
    bool hammerSound = false; // seg6:0221: Hammerbild 5 erreicht, Geraeusch 0x14
    bool closed = false;      // seg6:0476: Fenster zu, Spiel weiter (seg5:24b7, seg3:29cc)
    bool accepted = false;    // seg6:08e7 (AcceptOffer) lief
    int message = 0;          // seg7:232d (0x0E kein Geld)
    // Animation seg6:0221 (nur wenn das Hintergrundbild sichtbar ist), Bildnummern; 0 = Ruhebild.
    // animA: Random(7) in den 800 ms nach einem Stufenwechsel (Quelle x = 0x14 * animA), animB/animC: Random(4) + 1
    // mit Wahrscheinlichkeit 1/20 (Quelle x = 0x18 * animB bzw. 0x20 * animC). Hammer/Zuschauer: AuctionState.
    bool animDrawn = false;
    int animA = 0, animB = 0, animC = 0;
};

// seg6:08ac kommt aus sim.cpp (Offer); danach: Timer2 ein
inline void AuctionOfferPosted(AuctionState& st) { st.timer2 = true; }

// seg6:1940 (Timer2): solange messageBusy (DS:662D, Meldungsfenster seg10) nichts; sonst Timer2 aus und
// AuctionStart mit DS:654A und DS:656E.
void AuctionTimer2(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                   AuctionState& st, bool messageBusy, AuctionEvents& ev);

// seg6:0dde(amount, text): Gebote seg22:0373 (AiBids); bei Text 0x15 und Verkaeufer Spieler 1 (Ereignis 9, Longint
// +0x200 = 1) Versteigerung ohne Fenster (seg6:0c82), sonst Fenster auf: DS:6596 = 1, DS:6548 = 0, DS:65A0 = 0xFF,
// DS:6599 = 0, Timer3 an, DS:65A2/65A6/65AA = 0, DS:65AE = (DS:0063 == 0).
void AuctionStart(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                  AuctionState& st, AuctionEvents& ev);

// seg6:1973 (Timer3, 100 ms). nowMs = GetTickCount (fuer die 800 ms nach einem Stufenwechsel);
// animVisible: Hintergrundbild sichtbar (+0x17C, Byte +0x29), dann seg6:0221 mit seinen Zufallszahlen.
void AuctionTimer3(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                   AuctionState& st, uint32_t nowMs, bool animVisible, AuctionEvents& ev);

// seg6:190d (Timer1): Timer1 aus; ist das Fenster noch offen (Tag = 0), seg6:0476; dann seg6:08e7 (AcceptOffer).
void AuctionTimer1(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                   AuctionState& st, AuctionEvents& ev);

// Maus auf dem Fenster. titleBar: Titelleiste (+0x18C, seg6:1b77 / seg6:1ce0), sonst Leiste (+0x190, seg6:1e23 /
// seg6:2208). region = Treffer nach seg6:01d4. doubleClick: Shift-Zustand Bit 0x40 (DS:659A, nur Titelleiste).
void AuctionMouseDown(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                      AuctionState& st, bool titleBar, int region, bool doubleClick, AuctionEvents& ev);
void AuctionMouseUp(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                    AuctionState& st, bool titleBar, int region, AuctionEvents& ev);

// seg6:26e4 (FormKeyDown). key = virtueller Tastencode, shift = Delphi-TShiftState-Byte (1 Shift, 2 Alt, 4 Strg).
// Esc/Leertaste (shift 0 oder 1): seg6:0476, dann seg6:0c82. Enter: "starten" bzw. seg6:15ef(1) - ohne Geldpruefung
// und auch nach dem Zuschlag (wie im Original). Alt+F4: seg6:0476, seg6:0c82.
void AuctionKey(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                AuctionState& st, int key, int shift, AuctionEvents& ev);

// seg6:15ef(p): Spieler p erhoeht um DS:654A / 20 und wird Hoechstbietender; DS:65A0 = 0 (der Taktzaehler bleibt).
void AuctionRaise(save::MapFile& map, AuctionState& st, int p, AuctionEvents& ev);

// seg6:0c82: Versteigerung ohne Fenster unter den Computerspielern 2..8 (Gebote bids). Liegt das hoechste Gebot
// ueber DS:654A, bis zu 100 Versuche: Betrag = DS:654A / 20 * Random(20) + DS:654A, Bieter = Random(7) + 2; bietet
// der mehr, bekommt er den Zuschlag (DS:6548, DS:654A) und seg6:08e7 laeuft. Sonst bei Text 0x16 seg21:09ea.
// Liefert true, wenn AcceptOffer lief.
bool AutoAuction(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                 const int32_t bids[9]);

// seg21:09ea(p): Firma p ohne Kaeufer - alle Zellen von p abreissen (seg16:280b, Spieler 0), deren Objekt nicht in
// DS:1358 liegt oder auf Strasse steht (Boden 10..0x3A), und ihre Sprites freigeben. DS:0061 bleibt erhalten.
void DissolveCompany(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng, int p);

}
