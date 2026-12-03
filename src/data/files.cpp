#include "files.h"
#include <cstdio>

namespace data {

static std::string g_dir = "C:\\HOLIDAY";

void SetDataDir(const std::string& dir) { g_dir = dir; }
const std::string& DataDir() { return g_dir; }

static std::string g_maps;
void SetMapsDir(const std::string& dir) { g_maps = dir; }
std::string MapsDir() { return g_maps.empty() ? g_dir + "\\MAPS" : g_maps; }
std::string SaveGamePath(const std::string& name) { return (g_maps.empty() ? std::string("MAPS") : g_maps) + "\\" + name + ".map"; }

std::vector<uint8_t> ReadFile(const std::string& relPath) {
    // absolute Pfade (Laufwerk oder Wurzel) unveraendert, z. B. Ausgangsstaende des Gleichschritt-Tests
    const bool abs = relPath.size() > 2 && (relPath[1] == ':' || relPath[0] == '\\' ||relPath[0] == '/');
    std::string p = abs ? relPath : g_dir + "\\" + relPath;
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) throw Error("Datei nicht gefunden:\n" + p +
                        "\n\nDen Ordner der Originalinstallation in holiday_port.ini (data_dir=...), "
                        "per Umgebungsvariable HOLIDAY_DIR oder mit --data <Ordner> angeben.");
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> d((size_t)n);
    size_t got = n ? fread(d.data(), 1, (size_t)n, f) : 0;
    fclose(f);
    if (got != (size_t)n) throw Error("Lesefehler: " + p);
    return d;
}

}
