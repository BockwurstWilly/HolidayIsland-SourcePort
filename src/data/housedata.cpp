#include "housedata.h"
#include "files.h"
#include <cstdlib>

namespace data {

std::vector<std::string> ReadTextLines(const std::string& relPath) {
    std::vector<uint8_t> d = ReadFile(relPath);
    std::vector<std::string> out; std::string line;
    for (uint8_t c : d) {
        if (c == '\n') { out.push_back(line); line.clear(); }
        else if (c != '\r') line.push_back((char)c);
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

// Pascal-Read von n Ganzzahlen am Zeilenanfang (Leerraum einschliesslich Tab trennt), Rest der Zeile wie ReadLn ignoriert
static bool ReadInts(const std::string& line, int n, std::vector<long>& out) {
    out.clear();
    const char* p = line.c_str();
    while ((int)out.size() < n) {
        while (*p == ' ' || *p == '\t') p++;
        char* end; long v = strtol(p, &end, 10);
        if (end == p) return false;
        out.push_back(v); p = end;
    }
    return true;
}

HouseTables LoadHouseTables() {
    HouseTables t;
    std::vector<long> v;
    // 1997 EXE (seg10:341c): UPGRADE\HAUSPREI.DAT replaces DATA\HAUSPREI.DAT in every game (pyramid 30000)
    std::vector<std::string> lines = ReadTextLines(Extended() ? "UPGRADE\\HAUSPREI.DAT" : "DATA\\HAUSPREI.DAT");
    for (int i = 0; i < HouseTables::COUNT; i++) {
        if ((size_t)i >= lines.size() || !ReadInts(lines[(size_t)i], 3, v)) throw Error("HAUSPREI.DAT: Zeile " + std::to_string(i + 1) + " unlesbar");
        t.prices.push_back({ v[0], v[1], v[2] });
    }
    lines = ReadTextLines("DATA\\HAUSDATA.DAT");
    for (int i = 0; i < HouseTables::COUNT; i++) {
        if ((size_t)i >= lines.size() || !ReadInts(lines[(size_t)i], 10, v)) throw Error("HAUSDATA.DAT: Zeile " + std::to_string(i + 1) + " unlesbar");
        t.info.push_back(std::vector<int>(v.begin(), v.end()));
    }
    // HAUSNAME.TXT: erster Abschnitt bis zur Sternchenzeile, dann die langen Namen bis zur naechsten
    lines = ReadTextLines("TEXTE\\HAUSNAME.TXT");
    auto stars = [](const std::string& s) { return s.size() >= 3 && s[0] == '*' && s[1] == '*' && s[2] == '*'; };
    size_t k = 0;
    for (; k < lines.size() && !stars(lines[k]); k++) if (t.shortNames.size() < HouseTables::COUNT) t.shortNames.push_back(lines[k]);
    for (k++; k < lines.size() && !stars(lines[k]) && t.names.size() < HouseTables::COUNT; k++) t.names.push_back(lines[k]);
    t.names.resize(HouseTables::COUNT);
    // AUSWAHL.TXT: Kopfzeile, dann acht Zeiteinheiten
    lines = ReadTextLines("TEXTE\\AUSWAHL.TXT");
    for (size_t i = 1; i <= 8 && i < lines.size(); i++) t.timeUnits.push_back(lines[i]);
    t.timeUnits.resize(8);
    // SONSTIGE.TXT: Kopfzeile, Waehrungsfaktor, dann 24 Paare aus Schluessel und Text
    lines = ReadTextLines(data::OtherTextsPath());
    if (lines.size() < 2 || !ReadInts(lines[1], 1, v)) throw Error("SONSTIGE.TXT: Waehrungsfaktor fehlt");
    t.currencyFactor = v[0];
    for (size_t i = 0; i < 24; i++) t.otherTexts.push_back(3 + 2 * i < lines.size() ? lines[3 + 2 * i] : std::string());
    // FEHLER.TXT (seg10:387e): 31 Zeilen, jeweils die ersten drei Zeichen (Nummer) entfernt
    lines = ReadTextLines("TEXTE\\FEHLER.TXT");
    for (size_t i = 0; i < 31; i++) t.errors.push_back(i < lines.size() && lines[i].size() > 3 ? lines[i].substr(3) : std::string());
    // MODATYP.DAT: Kopfzeile, dann der Laenderbuchstabe (seg3:0000)
    lines = ReadTextLines("DATA\\MODATYP.DAT");
    char land = lines.size() > 1 && !lines[1].empty() ? lines[1][0] : 'D';
    t.thousandsSep = land == 'F' ? '_' : (land == 'E' || land == 'A') ? ',' : '.';
    return t;
}

std::string FormatPrice(const HouseTables& t, long value) {
    // seg7:11a0, Normalfall (Wert * Faktor passt in ein Longint); die Zweige fuer groessere Betraege fehlen noch
    long long v = (long long)value * t.currencyFactor;
    bool neg = v < 0; if (neg) v = -v;
    std::string s = std::to_string(v);
    // seg7:0fdd: ab Position Laenge-2 rueckwaerts alle drei Stellen einen Trenner einfuegen
    for (int pos = (int)s.size() - 2; 2 <= pos; pos -= 3) s.insert((size_t)pos - 1, 1, t.thousandsSep);
    return (neg ? "-" : "") + s;
}

}
