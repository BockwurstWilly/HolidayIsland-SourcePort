// holiday_tool: Kommandozeilenwerkzeug ohne Fenster, fuer Tests und zum Nachsehen.
//   holiday_tool [--data <Ordner>] roundtrip <Datei>     lesen, schreiben, bytegleich?
//   holiday_tool [--data <Ordner>] edit-test <Datei>     Modell aendern, schreiben, wieder lesen
//   holiday_tool [--data <Ordner>] fields <Datei>        Feldliste mit Dateioffsets
//   holiday_tool [--data <Ordner>] build <Datei> <Gebaeude> <i> <j> [Ausgabe]
//                                    Bauen wie ein Klick des Spielers 1; Ausgabe = Spielstand (Pfad absolut)
//   holiday_tool [--data <Ordner>] sim <Datei> <Tage> [Ausgabe] [--seed <n>] [--stop <Tag> <Monat> <Zaehler>]
//                                    Takte laufen lassen, bis <Tage> Tageswechsel vorbei sind
// <Datei> ist relativ zum Datenordner (z. B. MAPS\tutorial.map).
#include "data/files.h"
#include "save/savegame.h"
#include "save/mapfile.h"
#include "data/gamedata.h"
#include "data/housedata.h"
#include <algorithm>
#include "game/build.h"
#include "game/sim.h"
#include "game/demolish.h"
#include "game/actions.h"
#include "game/sabotage.h"
#include "game/sprites.h"
#include "game/road.h"
#include "game/newisland.h"
#include "game/auction.h"
#include "render/sprite_draw.h"
#include "audio/audio.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>

using save::SaveGame;

static int Roundtrip(const std::string& rel) {
    save::Bytes file = data::ReadFile(rel);
    SaveGame g; g.Parse(file, rel);
    save::Bytes out = g.Serialize();
    bool same = out == file;
    // Liste 3 kehrt sich beim Laden um wie im Original (seg14:304f); Laden und Speichern dreht sie also. Fuer den
    // Byte-Vergleich mit der Datei wird sie dafuer zurueckgedreht.
    bool sameButList3 = false;
    if (!same) {
        SaveGame r = g;
        std::reverse(r.lists[3].begin(), r.lists[3].end());
        sameButList3 = r.Serialize() == file;
    }
    printf("%s: %zu Bytes, %d Spieler, Listen %zu/%zu/%zu/%zu -> %s\n", rel.c_str(), file.size(), g.PlayerCount(),
           g.lists[0].size(), g.lists[1].size(), g.lists[2].size(), g.lists[3].size(),
           same ? "BYTEGLEICH" : sameButList3 ? "BYTEGLEICH bis auf die Reihenfolge von Liste 3 (wie das Original)" : "ABWEICHUNG");
    return same || sameButList3 ? 0 : 1;
}

// Prueft, dass Zaehler aus dem Modell kommen: Listeneintrag anhaengen und entfernen, jeweils neu lesen.
static int EditTest(const std::string& rel) {
    save::Bytes file = data::ReadFile(rel);
    SaveGame g; g.Parse(file, rel);
    bool ok = true;
    for (int l = 0; l < SaveGame::NUM_LISTS; l++) {
        SaveGame h; h.Parse(file, rel);
        h.lists[l].push_back(save::Bytes(SaveGame::kListRecordSize[l], 0xAB));
        save::Bytes grown = h.Serialize();
        SaveGame back; back.Parse(grown, rel + " (erweitert)");
        bool a = grown.size() == file.size() + SaveGame::kListRecordSize[l] && back.lists[l].size() == g.lists[l].size() + 1
                 && back.lists[l].back() == h.lists[l].back();
        back.lists[l].pop_back();
        bool b = back.Serialize() == file;
        printf("  Liste %d: anhaengen %s, entfernen %s\n", l, a ? "ok" : "FEHLER", b ? "ok" : "FEHLER");
        ok = ok && a && b;
    }
    // Feld aendern darf nur dieses Feld aendern
    SaveGame h; h.Parse(file, rel);
    int fi = SaveGame::FindField(save::T_DS, 0x0096);
    h.fields[(size_t)fi][0] ^= 0x5A;
    save::Bytes changed = h.Serialize();
    size_t diff = 0; for (size_t i = 0; i < file.size(); i++) diff += changed[i] != file[i];
    bool c = changed.size() == file.size() && diff == 1;
    printf("  Feld DS:0096 aendern: %s (%zu Bytes verschieden)\n", c ? "ok" : "FEHLER", diff);
    return ok && c ? 0 : 1;
}

static int Fields(const std::string& rel) {
    SaveGame g; g.Parse(data::ReadFile(rel), rel);
    size_t pos = g.version.size();
    static const char* kind[] = { "DS", "PTR", "OBJ" };
    for (int s = 0; s < SaveGame::SectionCount(); s++) {
        const save::SectionDef& sec = SaveGame::Section(s);
        printf("== seg%d:%04x ab %06zx\n", sec.seg, sec.codeOfs, pos);
        int end = sec.firstField + sec.fieldCount, split = sec.kind == save::S_AI_BEFORE_LAST3 ? end - 3 : end;
        auto fixed = [&](int a, int b) {
            for (int f = a; f < b; f++) {
                const save::FieldDef& d = SaveGame::Def(f);
                printf("%06zx %6u  %-3s %04X  (%d:%04x)\n", pos, d.size, kind[d.kind], d.addr, d.seg, d.codeOfs);
                pos += d.size;
            }
        };
        fixed(sec.firstField, split);
        if (sec.kind == save::S_LISTS)
            for (int l = 0; l < SaveGame::NUM_LISTS; l++) {
                size_t n = g.lists[l].size(), bytes = 2 + n * SaveGame::kListRecordSize[l];
                printf("%06zx %6zu  Liste %d: %zu x %u Bytes\n", pos, bytes, l, n, SaveGame::kListRecordSize[l]); pos += bytes;
            }
        if (sec.kind == save::S_WINDOWS_AFTER) { printf("%06zx %6zu  Fensterlagen\n", pos, g.windows.size()); pos += g.windows.size(); }
        if (sec.kind == save::S_AI_BEFORE_LAST3) {
            size_t bytes = g.aiBlocks.size() * SaveGame::AI_BLOCK_BYTES;
            printf("%06zx %6zu  KI-Tabellen: %zu x 1536 Bytes\n", pos, bytes, g.aiBlocks.size()); pos += bytes;
            fixed(split, end);
        }
        if (sec.kind == save::S_RAW4) { printf("%06zx %6zu  seg7-Unterroutine\n", pos, g.raw4.size()); pos += g.raw4.size(); }
    }
    printf("Ende bei %zu\n", pos);
    return 0;
}

static int Build(const std::string& rel, int b, int i, int j, const char* out) {
    data::GameData gd = data::LoadGameData();
    data::HouseTables h = data::LoadHouseTables();
    save::MapFile map; save::LoadMap(rel, map);
    long before = game::Money(map, 1);
    game::BuildResult r = game::CheckBuild(map, gd, h, 1, b, i, j);
    if (r.error) {
        printf("Fehler %d: %s", r.error, r.error >= 1 && r.error <= (int)h.errors.size() ? h.errors[(size_t)r.error - 1].c_str() : "?");
        if (r.error == 1) printf(" (Zelle %d,%d)", r.blockI, r.blockJ);
        printf("\n");
        return 3;
    }
    game::Random rng;
    if (const char* e = getenv("HOLIDAY_BUILD_SEED")) rng.seed = (uint32_t)strtoul(e, nullptr, 0);   // RandSeed vor dem Bau (Diagnose)
    bool unique = game::PlaceBuilding(map, gd, h, rng, 1, b, i, j, r.cost);
    if (getenv("HOLIDAY_BUILD_SEED")) printf("RandSeed danach %08x\n", rng.seed);
    printf("gebaut: %s bei %d,%d, Kosten %ld (x10 DM), Geld %ld -> %ld, Baustellen %zu%s\n", h.names[(size_t)b].c_str(), i, j,
           r.cost, before, game::Money(map, 1), map.game.lists[3].size(), unique ? ", einmalig" : "");
    if (out) {
        save::Bytes bytes = map.game.Serialize();
        FILE* f = fopen(out, "wb");
        if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", out); return 1; }
        fclose(f);
    }
    return 0;
}

// Mehrere Gebaeude nacheinander in einem Durchgang bauen (ohne zwischendurch zu speichern und zu laden:
// jedes Laden kehrt die Liste der Bauauftraege um, wie im Original).
static int BuildMany(const std::string& rel, const char* out, int argc, char** argv) {
    data::GameData gd = data::LoadGameData();
    data::HouseTables h = data::LoadHouseTables();
    save::MapFile map; save::LoadMap(rel, map);
    for (int k = 0; k + 2 < argc; k += 3) {
        int b = atoi(argv[k]), i = atoi(argv[k + 1]), j = atoi(argv[k + 2]);
        game::BuildResult r = game::CheckBuild(map, gd, h, 1, b, i, j);
        if (r.error) { printf("Gebaeude %d bei %d,%d: Fehler %d\n", b, i, j, r.error); return 3; }
        game::Random rng;                                   // wie bei einzelnen build-Aufrufen
        game::PlaceBuilding(map, gd, h, rng, 1, b, i, j, r.cost);
    }
    printf("gebaut: %d Gebaeude, Baustellen %zu\n", argc / 3, map.game.lists[3].size());
    save::Bytes bytes = map.game.Serialize();
    FILE* f = fopen(out, "wb");
    if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", out); return 1; }
    fclose(f);
    return 0;
}

// Karte laden: relativ zum Spielordner oder mit absolutem Pfad (z. B. ein mit build geschriebener Stand)
static bool LoadAny(const std::string& rel, save::MapFile& map) {
    if (rel.size() > 1 && rel[1] == ':') {
        FILE* f = fopen(rel.c_str(), "rb");
        if (!f) { fprintf(stderr, "nicht lesbar: %s\n", rel.c_str()); return false; }
        save::Bytes bytes; uint8_t buf[65536]; size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) bytes.insert(bytes.end(), buf, buf + n);
        fclose(f);
        map.game.Parse(bytes, rel); map.Bind();
    } else save::LoadMap(rel, map);
    return true;
}

// stop[0..2] = Tag, Monat, Monatszaehler DS:4A84: statt nach <days> Tagen anhalten, sobald alle drei erreicht sind
static int Sim(const std::string& rel, int days, const char* out, uint32_t seed, const int* stop, bool unpause) {
    data::GameData gd = data::LoadGameData();
    data::HouseTables h = data::LoadHouseTables();
    save::MapFile map;
    if (!LoadAny(rel, map)) return 1;
    game::Random rng; rng.seed = seed;
    game::Simulation sim;
    if (unpause) map.game.Ds(0x0067)[0] = 0;            // angehalten gespeicherte Staende weiterlaufen lassen
    long ticks = 0;
    if (stop) {
        for (;; ticks++) {
            game::Date d = game::GetDate(map.game);
            if (d.day == stop[0] && d.month == stop[1] && (stop[2] < 0 || (int32_t)map.game.U32(0x4a84) == stop[2])) break;
            if (ticks > 10000000) { fprintf(stderr, "Haltepunkt nicht erreicht\n"); return 1; }
            sim.Tick(map, gd, h, rng);
        }
    } else
        for (int d = 0; d < days; ticks++)
            if (sim.Tick(map, gd, h, rng)) d++;
    // Beide Zaehler beginnen bei 0, also laeuft seg2:5307 im selben Takt wie der Tageswechsel (danach).
    game::Date dt = game::GetDate(map.game);
    printf("%ld Takte, Datum %d.%d.%d, RandSeed %08x, Baustellen %zu\n", ticks, dt.day, dt.month, dt.year, rng.seed,
           map.game.lists[3].size());
    if (sim.openEffects) printf("  ACHTUNG: %ld Ereignisse/Aktionen, deren Wirkung noch nicht nachgebaut ist\n", sim.openEffects);
    if (sim.messages) printf("  %ld Meldungen (Fenster sofort geschlossen)\n", sim.messages);
    if (map.game.gameEnded) printf("  Spiel beendet: Ziel %s (DS:0071 = %d)\n", map.game.U8(0x0071) ? "erreicht" : "verfehlt", map.game.U8(0x0071));
    for (const save::Bytes& s : map.game.lists[3])
        printf("  Baustelle %d,%d Gebaeude %d Rest %d\n", s[1] | s[2] << 8, s[3] | s[4] << 8, s[7], (int16_t)(s[5] | s[6] << 8));
    if (out) {
        save::Bytes bytes = map.game.Serialize();
        FILE* f = fopen(out, "wb");
        if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", out); return 1; }
        fclose(f);
    }
    return 0;
}

int main(int argc, char** argv) {
    int i = 1;
    if (const char* e = getenv("HOLIDAY_DIR")) data::SetDataDir(e);
    if (i + 1 < argc && !strcmp(argv[i], "--data")) { data::SetDataDir(argv[i + 1]); i += 2; }
    if (i + 1 >= argc) { fprintf(stderr, "Aufruf: holiday_tool [--data <Ordner>] roundtrip|edit-test|fields <Datei>  |  build <Datei> <Gebaeude> <i> <j> [Ausgabe]  |  buildmany <Datei> <Ausgabe> <Gebaeude> <i> <j> ...\n"); return 2; }
    std::string cmd = argv[i], file = argv[i + 1];
    try {
        if (cmd == "roundtrip") return Roundtrip(file);
        if (cmd == "edit-test") return EditTest(file);
        if (cmd == "fields") return Fields(file);
        if (cmd == "build" && i + 4 < argc)
            return Build(file, atoi(argv[i + 2]), atoi(argv[i + 3]), atoi(argv[i + 4]), i + 5 < argc ? argv[i + 5] : nullptr);
        if (cmd == "buildmany" && i + 5 < argc) return BuildMany(file, argv[i + 2], argc - (i + 3), argv + i + 3);
        if ((cmd == "palmstep" || cmd == "beachstep") && i + 3 < argc) {   // ein Teilschritt (seg3:129e / seg2:1b4b) mit gegebenem RandSeed
            data::GameData gd = data::LoadGameData();
            data::HouseTables h = data::LoadHouseTables();
            save::MapFile map;
            if (!LoadAny(file, map)) return 1;
            game::Random rng; rng.seed = (uint32_t)strtoul(argv[i + 2], nullptr, 0);
            if (cmd == "palmstep") game::PalmStep(map, gd, h, rng); else game::BeachStep(map, gd, rng);
            printf("RandSeed %08x\n", rng.seed);
            save::Bytes bytes = map.game.Serialize();
            FILE* f = fopen(argv[i + 3], "wb");
            if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", argv[i + 3]); return 1; }
            fclose(f);
            return 0;
        }
        if (cmd == "ticks" && i + 4 < argc) {       // <Takte> <RandSeed> <Ausgabe>: n Takte, je Takt Phase DS:009E und RandSeed danach
            data::GameData gd = data::LoadGameData();
            data::HouseTables h = data::LoadHouseTables();
            save::MapFile map;
            if (!LoadAny(file, map)) return 1;
            game::Random rng; rng.seed = (uint32_t)strtoul(argv[i + 3], nullptr, 0);
            game::Simulation sim;
            const int n = atoi(argv[i + 2]);
            // --sprites: je Takt zusaetzlich die geaenderten Sprite-Datensaetze ("S <Nummer> <80 Hexziffern>")
            // und die geaenderten Zellen der Sprite-Karte DS:551C ("M <Zelle> <Wert>")
            // --counters d s: Formularzaehler +1D8/+1D6 vorgeben (stehen nicht im Spielstand)
            // --unpause k: Spiel angehalten laden und nach k Takten weiterlaufen lassen (DS:0067 = 0)
            sim.closeMessages = false;                      // Vergleich mit dem Original: Pause bleibt stehen
            bool dump = false; int unpauseAt = -1; std::vector<int> resume;
            // --snd <168 Hexziffern>: Sperrzaehler der Geraeusche DS:723E.. (id 1..42, Worte) vorgeben; je Takt dann
            // zusaetzlich "C <168 Hexziffern>" (Vergleich, welche Geraeusche im selben Takt spielen, seg21:30b6)
            bool snd = false;
            std::vector<int> closeAt;                       // --close k,...: nach Takt k Pause aufheben (Fenster schliesst im Takt, seg10:1b3e)
            std::vector<std::pair<int, int>> tvRanges;     // --tv a-b,c-d: in diesen Takten (ab 0) spricht die Sprecherin
            int auctionMode = -1;                          // --auction 0|1: Timer2 der Versteigerung vor bzw. nach der Ausgabe
            int auctionDelay = 0, auctionWait = -1;        // --auction-delay N: Timer2 erst N Takte nach dem Angebot
            game::AuctionState auction;
            for (int k = i + 5; k < argc; k++) {
                if (!strcmp(argv[k], "--sprites")) dump = true;
                else if (!strcmp(argv[k], "--counters") && k + 2 < argc) {
                    sim.dayTicks = (uint16_t)atoi(argv[k + 1]); sim.subTicks = (uint16_t)atoi(argv[k + 2]); k += 2;
                } else if (!strcmp(argv[k], "--unpause") && k + 1 < argc) unpauseAt = atoi(argv[++k]);
                else if (!strcmp(argv[k], "--auction") && k + 1 < argc) auctionMode = atoi(argv[++k]);
                else if (!strcmp(argv[k], "--auction-delay") && k + 1 < argc) auctionDelay = atoi(argv[++k]);
                else if (!strcmp(argv[k], "--resume") && k + 1 < argc)        // vor diesen Takten Pause aufheben
                    for (const char* q = argv[++k]; *q; ) { resume.push_back(atoi(q)); while (*q && *q != ',') q++; if (*q) q++; }
                else if (!strcmp(argv[k], "--snd") && k + 1 < argc) {
                    const char* q = argv[++k]; int16_t cd[audio::SND_COUNT] = {};
                    for (int c = 0; c < audio::SND_COUNT && q[c * 4] && q[c * 4 + 3]; c++) {
                        unsigned lo = 0, hi = 0; sscanf(q + c * 4, "%2x%2x", &lo, &hi); cd[c] = (int16_t)(lo | hi << 8);
                    }
                    audio::SetCooldowns(cd); snd = true;
                }
                else if (!strcmp(argv[k], "--close") && k + 1 < argc)
                    for (const char* q = argv[++k]; *q; ) { closeAt.push_back(atoi(q)); while (*q && *q != ',') q++; if (*q) q++; }
                else if (!strcmp(argv[k], "--tv") && k + 1 < argc)
                    for (const char* q = argv[++k]; *q; ) {
                        const int a = atoi(q); while (*q && *q != '-' && *q != ',') q++;
                        int b = a; if (*q == '-') { q++; b = atoi(q); while (*q && *q != ',') q++; }
                        tvRanges.push_back({ a, b }); if (*q) q++;
                    }
            }
            audio::SetGame(&map.game);                     // Sound() liest DS:0061 (Geraeusche an) aus dem Spielstand
            if (unpauseAt >= 0) map.game.Ds(0x0067)[0] = 1;
            for (int t = 0; t < n; t++) {
                if (t == unpauseAt) map.game.Ds(0x0067)[0] = 0;
                for (int r : resume) if (r == t) map.game.Ds(0x0067)[0] = 0;
                map.game.tvSpeaking = false;
                for (const auto& r : tvRanges) if (t >= r.first && t <= r.second) map.game.tvSpeaking = true;
                const save::Bytes spr = dump ? map.game.Ptr(0x6fd6) : save::Bytes();
                const save::Bytes cells = dump ? map.game.Ptr(0x551c) : save::Bytes();
                sim.Tick(map, gd, h, rng);
                for (int c : closeAt) if (c == t) map.game.Ds(0x0067)[0] = 0;
                // Versteigerung wie die Oberflaeche: nach einem Angebot Timer2 (seg6:1940), ohne Meldungsfenster
                auto runAuction = [&]() {
                    if (!map.game.offerPosted) return;
                    if (auctionWait < 0) auctionWait = auctionDelay;       // Wartezeit von Timer2 in Takten
                    if (auctionWait-- > 0) return;
                    auctionWait = -1;
                    map.game.offerPosted = false;
                    game::AuctionOfferPosted(auction);
                    game::AuctionEvents ev;
                    game::AuctionTimer2(map, gd, h, rng, auction, false, ev);
                    fprintf(stderr, "Versteigerung nach Takt %d: Fenster %d, ohne Fenster %d, Gebote 2..8:", t + 1, ev.opened ? 1 : 0, ev.noWindow ? 1 : 0);
                    for (int p = 2; p <= 8; p++) fprintf(stderr, " %d", auction.bids[p]);   // DS:6552.. (seg22:0373)
                    fputc('\n', stderr);
                };
                if (auctionMode == 0) runAuction();
                printf("%u %08x %u %u\n", map.game.U16(0x009e), rng.seed, map.game.U16(0x6ff4), map.game.U8(0x0067));
                if (auctionMode == 1) runAuction();
                if (snd) {
                    int16_t cd[audio::SND_COUNT]; audio::GetCooldowns(cd);
                    printf("C ");
                    for (int c = 0; c < audio::SND_COUNT; c++) printf("%02x%02x", cd[c] & 0xff, (cd[c] >> 8) & 0xff);
                    putchar('\n');
                }
                if (!dump) continue;
                const save::Bytes& now = map.game.Ptr(0x6fd6);
                for (size_t s = 0; s + 40 <= now.size(); s += 40)
                    if (memcmp(&now[s], &spr[s], 40)) {
                        printf("S %zu ", s / 40);
                        for (size_t k = 0; k < 40; k++) printf("%02x", now[s + k]);
                        printf("\n");
                    }
                const save::Bytes& cn = map.game.Ptr(0x551c);
                for (size_t c = 0; c < cn.size(); c++) if (cn[c] != cells[c]) printf("M %zu %u\n", c, cn[c]);
            }
            fprintf(stderr, "%ld Sprites angelegt, %ld offene Wirkungen\n", sim.spritesCreated, sim.openEffects);
            save::Bytes bytes = map.game.Serialize();
            FILE* f = fopen(argv[i + 4], "wb");
            if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", argv[i + 4]); return 1; }
            fclose(f);
            return 0;
        }
        if (cmd == "fullhouse" && i + 2 < argc) {   // <Ausgabe>: Teststand, alle Unterkuenfte voll belegt, alle Betriebe zu 100 % ausgelastet
            data::HouseTables h = data::LoadHouseTables();
            save::MapFile map;
            if (!LoadAny(file, map)) return 1;
            for (save::Bytes& e : map.game.lists[1]) {
                const int cap = (size_t)e[0] < h.info.size() ? h.info[(size_t)e[0]][3] : 0;
                e[0x10] = (uint8_t)cap; e[0x11] = (uint8_t)(cap >> 8);
            }
            for (save::Bytes& e : map.game.lists[2]) e[0x15] = 100;
            save::Bytes bytes = map.game.Serialize();
            FILE* f = fopen(argv[i + 2], "wb");
            if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", argv[i + 2]); return 1; }
            fclose(f);
            return 0;
        }
        if (cmd == "newisland" && i + 6 < argc) {    // <Ausgabe> <Form> <Relief> <Land> <Fluesse> <RandSeed> [Gegner]
            data::GameData gd = data::LoadGameData();
            data::HouseTables h = data::LoadHouseTables();
            game::NewIslandSettings ns;
            ns.name = "Test"; ns.islandForm = atoi(argv[i + 2]); ns.relief = atoi(argv[i + 3]);
            ns.land = atoi(argv[i + 4]); ns.rivers = atoi(argv[i + 5]);
            ns.computers = i + 7 < argc ? atoi(argv[i + 7]) : 0;
            ns.scenario = i + 8 < argc ? atoi(argv[i + 8]) : 0;             // [Gegner] [Szenario] [Schwierigkeit]
            ns.difficulty = i + 9 < argc ? atoi(argv[i + 9]) : 0;
            game::Random rng; rng.seed = (uint32_t)strtoul(argv[i + 6], nullptr, 0);
            save::MapFile map;
            if (!game::NewIsland(map, gd, h, ns, rng)) { fprintf(stderr, "NewIsland fehlgeschlagen\n"); return 1; }
            printf("Inseln %zu, RandSeed danach %08x\n", map.game.lists[0].size(), rng.seed);
            save::Bytes bytes = map.game.Serialize();
            FILE* f = fopen(file.c_str(), "wb");
            if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", file.c_str()); return 1; }
            fclose(f);
            return 0;
        }
        if (cmd == "road" && i + 7 < argc) {         // <Spieler> <x1> <y1> <x2> <y2> <Ausgabe>: seg17:3195 + seg16:2396
            data::GameData gd = data::LoadGameData();
            data::HouseTables h = data::LoadHouseTables();
            save::MapFile map;
            if (!LoadAny(file, map)) return 1;
            game::Random rng;
            const int x1 = atoi(argv[i + 3]), y1 = atoi(argv[i + 4]);
            game::RoadMouseDown(map, x1, y1);
            const game::RoadResult r = game::BuildRoad(map, gd, h, rng, atoi(argv[i + 2]), x1, y1, atoi(argv[i + 5]), atoi(argv[i + 6]));
            printf("gebaut %d, Zellen %ld, Kosten %ld, Ende %d,%d, Meldung %d\n", r.built ? 1 : 0, r.cells, r.cost, r.endX, r.endY, r.message);
            save::Bytes bytes = map.game.Serialize();
            FILE* f = fopen(argv[i + 7], "wb");
            if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", argv[i + 7]); return 1; }
            fclose(f);
            return 0;
        }
        if (cmd == "sabotage" && i + 7 < argc) {     // <Spieler> <Art> <x> <y> <RandSeed> <Ausgabe> [Tage]: seg21:1f65
            data::GameData gd = data::LoadGameData();
            data::HouseTables h = data::LoadHouseTables();
            const std::vector<game::SabotageKind> kinds = game::LoadSabotageKinds();
            save::MapFile map;
            if (!LoadAny(file, map)) return 1;
            game::Random rng; rng.seed = (uint32_t)strtoul(argv[i + 6], nullptr, 0);
            const int msg = game::StartSabotage(map, gd, h, kinds, rng, atoi(argv[i + 2]), atoi(argv[i + 3]), atoi(argv[i + 4]), atoi(argv[i + 5]));
            const save::Bytes& t = map.game.Ptr(0x705a);
            printf("Meldung %d, RandSeed %08x\n", msg, rng.seed);
            const int days = i + 8 < argc ? atoi(argv[i + 8]) : 0;
            for (int d = 0; d < days; d++) game::ActionStep(map, gd, h, rng);
            for (size_t e = 0; e + 10 <= t.size(); e += 10)
                if (t[e + 9]) printf("  Eintrag %zu: Spieler %d, Besitzer %d, Art %d, Ort %d,%d, Resttage %d\n", e / 10, t[e], t[e + 1], t[e + 2],
                                     (int16_t)(t[e + 3] | t[e + 4] << 8), (int16_t)(t[e + 5] | t[e + 6] << 8), t[e + 7] | t[e + 8] << 8);
            save::Bytes bytes = map.game.Serialize();
            FILE* f = fopen(argv[i + 7], "wb");
            if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", argv[i + 7]); return 1; }
            fclose(f);
            return 0;
        }
        if (cmd == "action" && i + 5 < argc) {       // renovate|bribe|up|down <x> <y> <Ausgabe>: Infobox-Knoepfe (Spieler 1)
            data::GameData gd = data::LoadGameData();
            data::HouseTables h = data::LoadHouseTables();
            save::MapFile map;
            if (!LoadAny(file, map)) return 1;
            const std::string what = argv[i + 2];
            const int x = atoi(argv[i + 3]), y = atoi(argv[i + 4]);
            game::ActionResult r;
            if (what == "renovate") r = game::Renovate(map, gd, h, 1, x, y);
            else if (what == "bribe") r = game::Bribe(map, gd, h, 1, x, y);
            else if (what == "up" || what == "down") r = game::ChangePrice(map, gd, h, x, y, what == "up" ? 1 : -1);
            else { fprintf(stderr, "unbekannte Handlung: %s\n", what.c_str()); return 2; }
            printf("ausgefuehrt %d, Meldung %d, Kosten %ld\n", r.done ? 1 : 0, r.message, r.cost);
            save::Bytes bytes = map.game.Serialize();
            FILE* f = fopen(argv[i + 5], "wb");
            if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", argv[i + 5]); return 1; }
            fclose(f);
            return 0;
        }
        if (cmd == "reorient" && i + 3 < argc) {     // <Blick 0..3 | -1> <Ausgabe>: DS:007C setzen (-1: lassen), seg18:7a14
            data::GameData gd = data::LoadGameData();
            save::MapFile map;
            if (!LoadAny(file, map)) return 1;
            const int view = atoi(argv[i + 2]);
            if (view >= 0) map.game.Ds(0x007c)[0] = (uint8_t)view;
            const save::Bytes before = map.game.Ptr(0x6fd6);
            game::ReorientSprites(map, gd);
            // seg18:7fb1 danach: bei DS:0054 != 0 und DS:0056 = 1 seg19:2373 (hier nicht) und seg18:385d (Bytes 0x0C..0x14)
            if (map.game.U8(0x0054) != 0 && map.game.U8(0x0056) == 1) render::CollectSprites(map, gd);
            const save::Bytes& now = map.game.Ptr(0x6fd6);
            int changed = 0;
            for (size_t s = 0; s + 40 <= now.size(); s += 40)
                if (memcmp(&now[s], &before[s], 40)) { changed++; printf("S %zu Art %02x: %d,%d Bild %d -> %d,%d Bild %d\n", s / 40, now[s + 0x17],
                    (int16_t)(before[s] | before[s + 1] << 8), (int16_t)(before[s + 2] | before[s + 3] << 8), before[s + 10] | before[s + 11] << 8,
                    (int16_t)(now[s] | now[s + 1] << 8), (int16_t)(now[s + 2] | now[s + 3] << 8), now[s + 10] | now[s + 11] << 8); }
            printf("%d Datensaetze geaendert\n", changed);
            save::Bytes bytes = map.game.Serialize();
            FILE* f = fopen(argv[i + 3], "wb");
            if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", argv[i + 3]); return 1; }
            fclose(f);
            return 0;
        }
        if (cmd == "demolish" && i + 5 < argc) {     // <Spieler> <x> <y> <Ausgabe>: seg16:280b
            data::GameData gd = data::LoadGameData();
            data::HouseTables h = data::LoadHouseTables();
            save::MapFile map;
            if (!LoadAny(file, map)) return 1;
            game::Random rng;
            const game::DemolishResult r = game::Demolish(map, gd, h, rng, atoi(argv[i + 2]), atoi(argv[i + 3]), atoi(argv[i + 4]));
            printf("abgerissen %d, Meldung %d, Kosten %ld, offen %d\n", r.done ? 1 : 0, r.message, r.cost, r.incomplete);
            save::Bytes bytes = map.game.Serialize();
            FILE* f = fopen(argv[i + 5], "wb");
            if (!f || fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) { if (f) fclose(f); fprintf(stderr, "nicht schreibbar: %s\n", argv[i + 5]); return 1; }
            fclose(f);
            return 0;
        }
        if (cmd == "beachspot" && i + 3 < argc) {              // Strandplatz zu einem Gebaeude (seg2:1848)
            data::GameData gd = data::LoadGameData();
            save::MapFile map;
            if (!LoadAny(file, map)) return 1;
            int X, Y;
            if (game::FindBeachSpot(map, gd, atoi(argv[i + 2]), atoi(argv[i + 3]), X, Y)) printf("%d %d\n", X, Y);
            else printf("keiner\n");
            return 0;
        }
        if (cmd == "sim" && i + 2 < argc) {
            uint32_t seed = 0; const char* out = nullptr; int stop[3]; bool hasStop = false, unpause = false;
            for (int k = i + 3; k < argc; k++)
                if (!strcmp(argv[k], "--unpause")) unpause = true;
                else if (!strcmp(argv[k], "--seed") && k + 1 < argc) seed = (uint32_t)strtoul(argv[++k], nullptr, 0);
                else if (!strcmp(argv[k], "--stop") && k + 3 < argc) {
                    for (int q = 0; q < 3; q++) stop[q] = atoi(argv[k + 1 + q]);
                    k += 3; hasStop = true;
                } else out = argv[k];
            return Sim(file, atoi(argv[i + 2]), out, seed, hasStop ? stop : nullptr, unpause);
        }
        fprintf(stderr, "Unbekannter Befehl: %s\n", cmd.c_str()); return 2;
    } catch (const std::exception& e) {
        fprintf(stderr, "Fehler: %s\n", e.what()); return 1;
    }
}
