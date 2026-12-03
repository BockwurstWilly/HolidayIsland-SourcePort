#include "savegame.h"
#include "../data/files.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace save {

#include "layout_gen.inc"

// Lade- und Speicherkette des Originals (seg10:2a19 Laden, seg10:2bc4 ff. Speichern): je Unit ein Paar aus Lade- und
// Speicherroutine, die dieselben Variablen in derselben Reihenfolge mit BlockRead (seg34:0cb7) bzw. BlockWrite
// (seg34:0cbe) uebertragen. Der Port liest und schreibt alle ueber die Feldliste layout_gen.inc (aus der BlockRead-
// Kette erzeugt, tools/gen_layout.py); acht Dateien des Originals laufen bytegleich durch (tests/save_test.py).
// In Dateireihenfolge, Laden / Speichern:
//   seg1:0c6a / seg1:032e     seg14:32b5 / seg14:32df   seg3:0d4c / seg3:0b02     seg2:539f / seg2:54c0
//   seg18:8a07 / seg18:8950   seg6:2506 / seg6:25f4     seg4:34a0 / seg4:3350     seg6:3e41 / seg6:3e3a (leer)
//   seg3:2fea / seg3:2fce     seg22:32ec / seg22:3080   seg11:313a / seg11:2eaa   seg9:1564 / seg9:156b (leer)
//   seg3:3e8a / seg3:3ee7     seg15:3bf8 / seg15:3b27   seg7:2bc5 / seg7:2bae     seg4:3e46 / seg4:3dd6
//   seg4:38fd / seg4:38f6 (leer)   seg10:25ea / seg10:2524   seg1:3b06 / seg1:3aff (leer)   seg5:2b1d / seg5:2909
//   seg21:314c / seg21:3145 (leer) seg16:34ad / seg16:33e5   seg17:3c6d / seg17:3c3c   seg5:3f4e / seg5:3f47 (leer)
//   seg24:50de / seg24:4e34   seg21:23c9 / seg21:232f
// Hilfsroutinen: seg14:2e05 liest eine Liste (Word Anzahl, Datensaetze; haengt jeden Eintrag vorn an, daher die
// Umkehr beim Laden, siehe unten), seg7:0eab / seg7:0e6f lesen bzw. schreiben einen Satz aus drei 256-Byte-Listen
// (KI-Bloecke, seg7:0c62 / seg7:0c42 je Liste).
// Weitere Teile der Kette: seg7:0413 / seg7:03c1 lesen bzw. schreiben das Datum (Byte Tag, Byte Monat, Word Jahr; im
// Port raw4); seg3:0799 schreibt die 16 Fensterlagen (im Port windows); seg14:313e liest die Inselliste (Word Anzahl
// DS:552C, Saetze zu 868 Bytes), seg14:2ebc die Liste 2, seg14:2f73 / seg14:2fe1 / seg14:30d0 / seg14:3244
// schreiben die Listen 1, 2, 3 und die Inselliste; seg14:2d49 baut nach dem Laden die Unterlisten der Inseln neu auf
// (jeder Eintrag vorn an die Unterliste seiner Insel: im Port die umgekehrte Reihenfolge, SaveGame::newLodgingFront).

static const int kFieldCount = (int)(sizeof kFields / sizeof kFields[0]);
static const int kSectionCount = (int)(sizeof kSections / sizeof kSections[0]);
static const uint16_t DS_PLAYER_COUNT = 0x1479;

const uint32_t SaveGame::kListRecordSize[NUM_LISTS] = { 868, 44, 27, 13 };

int SaveGame::FieldCount() { return kFieldCount; }
const FieldDef& SaveGame::Def(int i) { return kFields[i]; }
int SaveGame::SectionCount() { return kSectionCount; }
const SectionDef& SaveGame::Section(int i) { return kSections[i]; }

int SaveGame::FindField(TargetKind kind, uint16_t addr) {
    for (int i = kFieldCount - 1; i >= 0; i--)
        if (kFields[i].kind == kind && kFields[i].addr == addr) return i;
    return -1;
}

int SaveGame::FindFieldByCode(uint8_t seg, uint16_t codeOfs) {
    for (int i = 0; i < kFieldCount; i++)
        if (kFields[i].seg == seg && kFields[i].codeOfs == codeOfs) return i;
    return -1;
}

static std::string Hex(unsigned v) { char b[16]; snprintf(b, sizeof b, "%04X", v); return b; }

const Bytes& SaveGame::Ds(uint16_t addr) const {
    int i = FindField(T_DS, addr);
    if (i < 0) throw data::Error("Spielstand: kein Feld fuer DS:" + Hex(addr));
    return fields[(size_t)i];
}
const Bytes& SaveGame::Ptr(uint16_t addr) const {
    int i = FindField(T_PTR, addr);
    if (i < 0) throw data::Error("Spielstand: kein Speicherblock fuer Zeiger DS:" + Hex(addr));
    return fields[(size_t)i];
}
Bytes& SaveGame::Ds(uint16_t addr) { return const_cast<Bytes&>(static_cast<const SaveGame*>(this)->Ds(addr)); }
Bytes& SaveGame::Ptr(uint16_t addr) { return const_cast<Bytes&>(static_cast<const SaveGame*>(this)->Ptr(addr)); }

uint8_t SaveGame::U8(uint16_t a) const { return Ds(a).at(0); }
uint16_t SaveGame::U16(uint16_t a) const { const Bytes& b = Ds(a); return (uint16_t)(b.at(0) | b.at(1) << 8); }
uint32_t SaveGame::U32(uint16_t a) const { const Bytes& b = Ds(a); return b.at(0) | b.at(1) << 8 | b.at(2) << 16 | (uint32_t)b.at(3) << 24; }
int SaveGame::PlayerCount() const { return U8(DS_PLAYER_COUNT); }

namespace {
struct Reader {
    const Bytes& d; size_t pos = 0; const std::string& name;
    Reader(const Bytes& data, const std::string& n) : d(data), name(n) {}
    Bytes Take(size_t n, const char* what) {
        if (pos + n > d.size())
            throw data::Error(name + ": Datei endet in \"" + what + "\" (Position " + std::to_string(pos) + ", gebraucht " + std::to_string(n) + " Bytes)");
        Bytes b(d.begin() + (ptrdiff_t)pos, d.begin() + (ptrdiff_t)(pos + n)); pos += n; return b;
    }
    uint16_t Word(const char* what) { Bytes b = Take(2, what); return (uint16_t)(b[0] | b[1] << 8); }
};
void Put(Bytes& out, const Bytes& b) { out.insert(out.end(), b.begin(), b.end()); }
}

void SaveGame::Parse(const Bytes& file, const std::string& name) {
    Reader r(file, name);
    version = r.Take(6, "Versionsstring");
    // 1996 EXE writes "1.000", the 1997 EXE (extended version) "1.100"; the layout is the same
    if (memcmp(version.data(), "\x05" "1.000", 6) != 0 && memcmp(version.data(), "\x05" "1.100", 6) != 0)
        throw data::Error(name + ": unerwartetes Format (erwartet Version 1.000 oder 1.100)");
    fields.assign((size_t)kFieldCount, Bytes());
    for (auto& l : lists) l.clear();
    newLodgingFront = newBusinessFront = 0;
    aiBlocks.clear(); windows.clear(); raw4.clear();

    for (int s = 0; s < kSectionCount; s++) {
        const SectionDef& sec = kSections[s];
        int first = sec.firstField, end = first + sec.fieldCount;
        int split = sec.kind == S_AI_BEFORE_LAST3 ? end - 3 : end;      // Felder vor dem variablen Teil
        for (int f = first; f < split; f++) fields[(size_t)f] = r.Take(kFields[f].size, "festes Feld");
        switch (sec.kind) {
        case S_LISTS:
            for (int l = 0; l < NUM_LISTS; l++) {
                int n = r.Word("Listenlaenge");
                for (int k = 0; k < n; k++) lists[l].push_back(r.Take(kListRecordSize[l], "Listeneintrag"));
            }
            // Das Original haengt beim Laden jeden Bauauftrag vorn an (seg14:304f), schreibt aber ab Kopf:
            // Liste 3 steht nach dem Laden in umgekehrter Reihenfolge. Eintrag 0 ist hier immer der Kopf.
            // Am Original bestaetigt: Auftraege, die am selben Tag fertig werden, laufen in dieser Reihenfolge.
            std::reverse(lists[3].begin(), lists[3].end());
            break;
        case S_WINDOWS_AFTER:
            windows = r.Take(WINDOW_COUNT * WINDOW_BYTES, "Fensterlagen");
            break;
        case S_AI_BEFORE_LAST3: {
            // Schleife im Original: for Spieler := 2 to Spielerzahl (DS:1479, in einem frueheren Abschnitt gelesen)
            int n = PlayerCount() - 1;
            for (int k = 0; k < n; k++) aiBlocks.push_back(r.Take(AI_BLOCK_BYTES, "KI-Tabellen"));
            for (int f = split; f < end; f++) fields[(size_t)f] = r.Take(kFields[f].size, "festes Feld");
            break;
        }
        case S_RAW4: raw4 = r.Take(4, "Abschnitt seg7"); break;
        case S_PLAIN: break;
        }
    }
    if (r.pos != file.size())
        throw data::Error(name + ": " + std::to_string(file.size() - r.pos) + " Bytes hinter dem letzten Feld");
}

Bytes SaveGame::Serialize() const {
    Bytes out;
    Put(out, version);
    for (int s = 0; s < kSectionCount; s++) {
        const SectionDef& sec = kSections[s];
        int first = sec.firstField, end = first + sec.fieldCount;
        int split = sec.kind == S_AI_BEFORE_LAST3 ? end - 3 : end;
        for (int f = first; f < split; f++) Put(out, fields[(size_t)f]);
        switch (sec.kind) {
        case S_LISTS:
            for (int l = 0; l < NUM_LISTS; l++) {
                size_t n = lists[l].size();                       // Zaehler aus dem Modell, nicht aus der alten Datei
                out.push_back((uint8_t)(n & 255)); out.push_back((uint8_t)(n >> 8));
                for (const Bytes& rec : lists[l]) Put(out, rec);
            }
            break;
        case S_WINDOWS_AFTER: Put(out, windows); break;
        case S_AI_BEFORE_LAST3:
            for (const Bytes& b : aiBlocks) Put(out, b);
            for (int f = split; f < end; f++) Put(out, fields[(size_t)f]);
            break;
        case S_RAW4: Put(out, raw4); break;
        case S_PLAIN: break;
        }
    }
    return out;
}

void LoadSaveGame(const std::string& relPath, SaveGame& out) {
    out.Parse(data::ReadFile(relPath), relPath);
}

}
