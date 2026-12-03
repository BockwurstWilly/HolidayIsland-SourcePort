// Sprite-System des Originals (seg18/seg19), soweit nachgebaut: das Losschicken von Besucher-Sprites je Takt
// (seg16:0002 -> seg19:1a25 -> seg18:0324) und die Bewegung (seg19:5293), siehe docs/NOTES.md.
#pragma once
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"

namespace game {

// Sprite-Datensatz (40 Bytes, Block Ptr(0x6FD6), 1601 Stueck). Offsets wie im Original.
enum SpriteField {
    SPR_X = 0x00, SPR_Y = 0x02,         // Kartenzelle
    SPR_OFF_X = 0x04, SPR_OFF_Y = 0x06, // Versatz des Bildes
    SPR_DIR = 0x08,                     // Richtung bzw. Bahn (je Art)
    SPR_FRAME = 0x0a,                   // Bildnummer in ANIMDAT1
    SPR_FLAG_A = 0x14, SPR_FLAG_B = 0x15, SPR_FLAG_C = 0x16,
    SPR_KIND = 0x17,                    // Art, 0 = frei
    SPR_STATE = 0x18,                   // Zustand bzw. Fahrweg-Nummer
    SPR_COUNT = 0x1a,                   // Longint: Zaehler (Lebensdauer, Schritt auf dem Fahrweg)
    SPR_GOAL_X = 0x1e, SPR_GOAL_Y = 0x20, SPR_HOME_X = 0x22, SPR_HOME_Y = 0x24, SPR_EXTRA = 0x26
};

struct SpawnStats {
    int rolls = 0;        // Eintraege der Listen 1 und 2, die in dieser Phase dran waren (je eine Zufallszahl)
    int calls = 0;        // Aufrufe von seg19:1a25
    int created = 0;      // angelegte Sprites
    int incomplete = 0;   // angelegte Sprites, deren Datensatz der Port nicht vollstaendig fuellen konnte
};

// seg16:0002(phase): je Unterkunft mit (x + y) mod 30 = phase und je Betrieb mit (x * y) mod 30 = phase eine
// Zufallszahl; faellt sie unter die Belegung bzw. Auslastung, schickt seg19:1a25(x, y) ein Sprite los.
SpawnStats VisitorStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng, int phase);

// seg19:5293: alle Sprites einen Takt weiterbewegen (seg20:109f je Art, seg19:2ce5 Flugzeuge, Fahrzeuge 0x11..0x16).
// Nach dem Code uebertragen, am Original noch nicht geprueft. Zieht Zufallszahlen (Art 0x2E, Schiffe, Boote, Fahrzeuge,
// Explosionen im sichtbaren Ausschnitt).
// h: fuer den Absturz am sabotierten Flughafen (Abriss seg16:280b); ohne h zaehlt er als fehlende Wirkung
void MoveSprites(save::MapFile& map, const data::GameData& gd, Random& rng, SpawnStats& st, const data::HouseTables* h = nullptr);

// Monatsscheibe 0x78 (seg2:1bf7 -> seg2:15dd/16be): Autos und Boote der Betriebe 0x1A, 0x0A, 0x1B, 0x6D
void VehicleSlice(save::MapFile& map, const data::GameData& gd, Random& rng, SpawnStats& st);
// seg21:10c6: Boote eines Sondergebaeudes an (x, y) (fuenf Versuche, je Random(2) bei gefundener Wasserzelle)
void SpecialBoats(save::MapFile& map, const data::GameData& gd, Random& rng, int x, int y, SpawnStats& st);
// seg18:2df2 fuer alle Datensaetze 47..Grenze mit Art lo..hi (seg21:0026)
void FreeSpritesOfKind(save::MapFile& map, const data::GameData& gd, int lo, int hi);
// seg18:6bac(b, x, y): Bauarbeiter (Art 0x26) auf der Flaeche von Gebaeude b ab (x, y) freigeben (Datensaetze 0x2F..0x578)
void FreeWorkerSprites(save::MapFile& map, const data::GameData& gd, int b, int x, int y);

// seg18:6975(x, y): Sprites in der Zelle freigeben; steht dort ein Gebaeude (keine Palme), ueber seiner ganzen Flaeche
// Truemmer (Art 0x25, beim Anlegen Random(2) im Sichtbaren) anlegen und Flugzeuge am Boden entfernen
void ClearCellSprites(save::MapFile& map, const data::GameData& gd, Random& rng, int x, int y, SpawnStats& st);
// seg18:2d2a: alle Fahrzeuge mit Heimat (x, y) entfernen
void RemoveVehiclesOf(save::MapFile& map, const data::GameData& gd, Random& rng, int x, int y, SpawnStats& st);
// seg18:0153: aufsteigender Geldbetrag (Art 1, Datensaetze 36..46)
void MoneySprite(save::MapFile& map, int32_t amount, int x, int y);
// seg18:0324(y, x, kind): Sprite anlegen
void CreateSprite(save::MapFile& map, const data::GameData& gd, Random& rng, int kind, int x, int y);
// seg18:4b93: steht in der Zelle ein Sprite (Datensaetze 47..Grenze)?
bool AnySpriteAt(save::MapFile& map, int x, int y);
// Sturmflut (seg21:0b49): Sprites der Zelle freigeben, wenn sie in 551C/5520 belegt ist
void FreeSpritesAt(save::MapFile& map, const data::GameData& gd, int x, int y);
// seg21:0915: Oelflecken (Arten 0x2B..0x2D) freigeben
void FreeOilSprites(save::MapFile& map, const data::GameData& gd);
// seg18:6c5a: Hilfssprites 0..35 (Drahtgitter, Markierungen) loeschen
void ClearMarkerSprites(save::MapFile& map);
// seg18:7f4a (on) / seg18:7ee3 (off): Merker +0x16 aller Datensaetze 0x2F..DS:6FF4 setzen bzw. loeschen, ausser den
// Arten 1, 6, 0x19, 0x25, 0x2A..0x2D, 0x46 (Geldbetrag, Drahtgitter, Explosion, Truemmer, Marken, Oelflecken). Ruft
// seg13:05cb, wenn in den Optionen "Animationen" (DS:0055) umgeschaltet wird; beim Einschalten folgt seg18:7fb1.
void SetSpritesShown(save::MapFile& map, bool on);
// seg18:7a14 (erster Schritt von seg18:7fb1): alle Sprites auf die Blickrichtung DS:007C umstellen - nach dem Drehen
// der Ansicht (seg3:254d), nach einem Rollschritt (seg5:07dc) und beim Einschalten der Animationen (seg13:05cb).
// Stehende Sprites wandern auf die Zelle Anker + Versatz der Richtung, bewegte bekommen Bild und Versatz neu.
// Zieht keine Zufallszahlen.
void ReorientSprites(save::MapFile& map, const data::GameData& gd);

// seg19:2373: Wale, Haie und Sprites der Gebaeude im sichtbaren Ausschnitt (Tabelle DS:5536, Ursprung DS:5530).
// Nach dem Code, am Original noch nicht geprueft. Zieht je Takt mindestens vier Zufallszahlen.
void SpawnVisibleSprites(save::MapFile& map, const data::GameData& gd, Random& rng, SpawnStats& st);

// seg19:1a25(x, y): Sprite passend zum Gebaeude in Zelle (x, y) anlegen (zieht je nach Gebaeude Zufallszahlen)
void SpawnForBuilding(save::MapFile& map, const data::GameData& gd, Random& rng, int x, int y, SpawnStats& st);

}
