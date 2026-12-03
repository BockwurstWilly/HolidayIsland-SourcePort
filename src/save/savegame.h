// Vollstaendiger Spielstand (.map / .HIS) als Modell: jedes Feld der Lade-Kette des Originals,
// in Dateireihenfolge. Lesen und Schreiben sind getrennte Wege; Zaehler (Listenlaengen) werden beim
// Schreiben aus dem Modell neu berechnet. So bleibt die Datei gueltig, wenn spaeter Inhalte geaendert werden.
//
// Die Felder sind noch nicht alle benannt. Zugriff ueber die Adresse der Zielvariablen im Datensegment
// des Originals (FieldDef::addr); benannte Zugriffe kommen dazu, sobald eine Unit nachgebaut wird.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace save {

enum TargetKind : uint8_t {
    T_DS,      // Variable im Datensegment, addr = DS-Offset
    T_PTR,     // Speicherblock, dessen Zeiger bei DS:addr steht
    T_OBJ      // Feld eines Objekts, Adresse noch nicht bestimmt
};
enum SectionKind : uint8_t {
    S_PLAIN,             // nur feste Felder
    S_LISTS,             // vier Listen: Word Anzahl + Datensaetze (868, 44, 27, 13 Bytes)
    S_WINDOWS_AFTER,     // feste Felder, danach 16 Fensterlagen zu je 10 Bytes
    S_AI_BEFORE_LAST3,   // feste Felder; vor den letzten drei: (Spielerzahl-1) x 1536 Bytes
    S_RAW4               // 4 Bytes (1+1+2) aus einer Unterroutine
};

struct FieldDef   { uint32_t size; TargetKind kind; uint16_t addr; uint8_t seg; uint16_t codeOfs; };
struct SectionDef { uint8_t seg; uint16_t codeOfs; uint16_t firstField; uint16_t fieldCount; SectionKind kind; };

typedef std::vector<uint8_t> Bytes;

struct SaveGame {
    enum { NUM_LISTS = 4, WINDOW_COUNT = 16, WINDOW_BYTES = 10, AI_BLOCK_BYTES = 1536 };
    static const uint32_t kListRecordSize[NUM_LISTS];        // 868, 44, 27, 13

    Bytes version;                               // Pascal-String "1.000"
    std::vector<Bytes> fields;                   // ein Eintrag je FieldDef, gleiche Reihenfolge
    std::vector<Bytes> lists[NUM_LISTS];         // Inhalt noch unbestimmt (Liste 0: 868 Bytes je Eintrag)
    Bytes windows;                               // 16 x (4 Word + 2 Byte)
    std::vector<Bytes> aiBlocks;                 // je 1536 Bytes fuer Spieler 2..n
    Bytes raw4;
    // Laufzeitzustand, nicht im Spielstand: Bilanzfenster wurde angezeigt (Hoehe > 0), dann frischt seg15:2617
    // nach jeder Buchung Saldo und Geldkonten auf. Das Original zeigt es von selbst am 1. Januar (DS:0064).
    bool balanceShown = false;
    // Oelpest laeuft (seg21, DS:0088): nicht im Spielstand. Schaden DS:7050, versichert DS:7054 und Ort DS:7056/7058
    // speichert seg21:240a dagegen mit (am Original geprueft).
    struct Disaster { bool oil = false; } disaster;
    // Laufzeit: Gebaeude, die eine Freigabe (seg21:0691, Ereignisart 6) ins Baumenue nimmt (seg4:23f8, dort auch die
    // Varianten). Die Oberflaeche holt sie ab und leert die Liste; das Baumenue selbst steht nicht im Spielstand.
    std::vector<uint8_t> unlocks;
    // Laufzeit: Zahl der Eintraege vorn in Liste 1 bzw. 2, die seit dem Laden fertiggestellt wurden. Die Unterlisten
    // der Inseln (+0x358 / +0x35C) entstehen beim Laden durch Voranstellen (also umgekehrt zur Liste), neue Eintraege
    // stellt seg14:1d55 ebenfalls voran: Unterliste = die neuen in Listenreihenfolge, dann die geladenen rueckwaerts.
    size_t newLodgingFront = 0, newBusinessFront = 0;
    // Laufzeit: Orte von Meldungen mit Text 0x15, deren Fenster seg10:12e9 Marken (Sprites 0x46) ueber das Gebaeude
    // legt; der Takt legt sie im selben Takt an (Simulation::Tick).
    std::vector<std::pair<int, int>> messageMarks;
    // Laufzeit: seg6:08ac (Offer) schaltet Timer2 des Versteigerungsfensters ein. Die Oberflaeche ruft dann
    // game::AuctionOfferPosted(st) fuer ihren AuctionState und setzt das Zeichen zurueck.
    bool offerPosted = false;
    // Laufzeit: seg2:0512 hat das Spielziel erreicht oder verloren; die Oberflaeche zeigt das Schlussbild
    // (seg14:1016, video/schluss.h) und setzt das Zeichen zurueck.
    bool gameEnded = false;
    // Runtime (not in the save game): seg2:0512 (1997 seg2:08e0) on a goal reached without cheats (DS:006F, DS:0070)
    // sets DS:006C = 1, the score DS:0068 (seg3:0faa) and enters name DS:0A02, date, score and the worth of player 1
    // (seg2:0c6e, as text seg7:11a0) into the high score list (seg9:1bdf / 1997 seg14:0495). The simulation keeps
    // the values here; the surface writes the entry (ui::EnterHighscore) and clears highscorePending.
    bool highscoreEntry = false;                 // DS:006C: end screen shows the high score button
    int32_t highscoreScore = 0;                  // DS:0068
    int32_t highscoreWorth = 0;
    std::string highscoreName;                   // DS:0A02 (characters of the Pascal string)
    bool highscorePending = false;
    // Laufzeit: seg10:12e9 hat in diesem Takt das Meldungsfenster geoeffnet (DS:0067 := 1). Simulation::Tick setzt
    // es zu Beginn zurueck; die Oberflaeche zeigt daraufhin das Fenster.
    bool messageOpened = false;
    // Laufzeit: Sprecherin im Meldungsfenster. seg10:1b3e laeuft im Takt (seg5:23e1, solange das Fenster sichtbar
    // ist) und zieht, waehrend die Sprache spielt (DS:667A = 1, DS:662D = 1, MediaPlayer2 nicht am Ende), Mund
    // Random(5) und Augen (Random(20) = 1: Random(3) + 1, sonst 0) aus dem Spielzufall. Die Oberflaeche (video/
    // fernseher.*) setzt tvSpeaking vor dem Takt; Simulation::Tick zieht und legt das Bild in tvMouth/tvEyes ab.
    bool tvSpeaking = false;
    int tvMouth = 0, tvEyes = 0;
    // Laufzeit DS:7000/6FFE: Liste der zu zeichnenden Sprites (Satz, Schluessel), sortiert; render::CollectSprites
    // (seg18:385d) baut sie, render::DrawSprites (seg18:38c4) zeichnet sie. Leer bis zum ersten Takt.
    std::vector<std::pair<int16_t, int16_t>> spriteDrawList;

    static int FieldCount();
    static const FieldDef& Def(int index);
    static int SectionCount();
    static const SectionDef& Section(int index);

    // Letztes Feld mit dieser Zieladresse (einige Variablen liest das Original zweimal; das spaetere gilt).
    // -1, wenn es keines gibt.
    static int FindField(TargetKind kind, uint16_t addr);
    // Feld ueber die Stelle im Original, an der es gelesen wird (fuer Objektfelder ohne DS-Adresse). -1 wenn unbekannt.
    static int FindFieldByCode(uint8_t seg, uint16_t codeOfs);

    const Bytes& Ds(uint16_t addr) const;        // wirft data::Error bei unbekannter Adresse
    Bytes& Ds(uint16_t addr);
    const Bytes& Ptr(uint16_t addr) const;
    Bytes& Ptr(uint16_t addr);
    uint8_t  U8(uint16_t dsAddr) const;
    uint16_t U16(uint16_t dsAddr) const;
    uint32_t U32(uint16_t dsAddr) const;
    int PlayerCount() const;                     // DS:1479

    void Parse(const Bytes& file, const std::string& nameForErrors);   // wirft data::Error
    Bytes Serialize() const;
};

void LoadSaveGame(const std::string& relPath, SaveGame& out);          // relativ zum Datenordner

}
