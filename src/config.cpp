#include "config.h"
#include "fixes/fixes.h"
#include <cstdio>
#include <cstdlib>

static std::string Trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n' || s.back() == '\t')) s.pop_back();
    size_t a = 0; while (a < s.size() && (s[a] == ' ' || s[a] == '\t')) a++;
    return s.substr(a);
}
static bool Truthy(const std::string& v) { return v == "1" || v == "true" || v == "ja" || v == "yes" || v == "on"; }

static void ReadIni(Config& c, const char* path) {
    FILE* f = fopen(path, "r");
    if (!f) return;
    char buf[1024]; std::string section;
    std::vector<std::pair<std::string, std::string>> fixLines;
    while (fgets(buf, sizeof buf, f)) {
        std::string line = Trim(buf);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') { section = Trim(line.substr(1, line.find(']') - 1)); continue; }
        size_t eq = line.find('=');
        if (eq == std::string::npos) { c.warnings.push_back("holiday_port.ini: Zeile ohne '=': " + line); continue; }
        std::string k = Trim(line.substr(0, eq)), v = Trim(line.substr(eq + 1));
        if (section == "fixes") { fixLines.push_back({ k, v }); continue; }
        if (section == "launcher") continue;                // Einstellungen des Starters (Sprache), nicht des Spiels
        if (k == "data_dir") c.dataDir = v;
        else if (k == "map") c.map = v;
        else if (k == "scale") c.scale = atoi(v.c_str());
        else if (k == "windowed") c.windowed = Truthy(v);
        else if (k == "vsync") c.vsync = Truthy(v);
        else if (k == "render_driver") c.renderDriver = v;
        else if (k == "edge_scroll") c.edgeScroll = Truthy(v);
        else if (k == "original") c.original = Truthy(v);
        else if (k == "sound") c.sound = Truthy(v);
        else if (k == "intro") c.intro = Truthy(v);
        else c.warnings.push_back("holiday_port.ini: unbekannter Schluessel " + k);
    }
    fclose(f);
    for (auto& kv : fixLines)
        if (!fixes::Set(kv.first, Truthy(kv.second))) c.warnings.push_back("holiday_port.ini: unbekannte Korrektur " + kv.first);
}

Config LoadConfig(int argc, char** argv) {
    Config c;
    ReadIni(c, "holiday_port.ini");
    if (const char* e = getenv("HOLIDAY_DIR")) c.dataDir = e;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--data") c.dataDir = next();
        else if (a == "--fuzz") c.fuzz = next();
        else if (a == "--fuzz-out") c.fuzzOut = next();
        else if (a == "--fuzz-size") { c.fuzzW = atoi(next().c_str()); c.fuzzH = atoi(next().c_str()); }
        else if (a == "--fuzz-sperre") c.fuzzLock = true;
        else if (a == "--fuzz-aktiv") c.fuzzActivate = true;
        else if (a == "--no-sound") c.sound = false;
        else if (a == "--seed") { c.seed = (uint32_t)strtoul(next().c_str(), nullptr, 16); c.hasSeed = true; }
        else if (a == "--counters") { c.countD = atoi(next().c_str()); c.countS = atoi(next().c_str()); }
        else if (a == "--unpause") c.unpauseAt = atoi(next().c_str());
        else if (a == "--map") { c.map = next(); c.hasMap = true; }
        else if (a == "--maps-dir") c.mapsDir = next();
        else if (a == "--startdialog") c.startDialog = atoi(next().c_str());
        else if (a == "--scale") c.scale = atoi(next().c_str());
        else if (a == "--window") c.windowed = true;
        else if (a == "--unsichtbar") { c.hidden = true; c.windowed = true; }
        else if (a == "--original") c.original = true;
        else if (a == "--screenshot") c.screenshot = next();
        else if (a == "--size") { c.shotW = atoi(next().c_str()); c.shotH = atoi(next().c_str()); }
        else if (a == "--sprites") c.debugSprites = true;
        else if (a == "--no-hud") c.hud = false;
        else if (a == "--hover") c.testHover = atoi(next().c_str());
        else if (a == "--press") c.testPress = atoi(next().c_str());
        else if (a == "--titelfeld") c.testTitleBox = atoi(next().c_str());
        else if (a == "--rot") c.rot = atoi(next().c_str());
        else if (a == "--menu") c.menu = atoi(next().c_str());
        else if (a == "--ticks") c.costTicks = atoi(next().c_str());
        else if (a == "--geld") c.geldPage = atoi(next().c_str());
        else if (a == "--optionen") c.optionen = true;
        else if (a == "--meldung") { c.meldung = atoi(next().c_str()); c.meldungVariant = atoi(next().c_str()); }
        else if (a == "--meldung-betrag") c.meldungAmount = atol(next().c_str());
        else if (a == "--ende") c.ende = true;
        else if (a == "--kompass") c.kompass = true;
        else if (a == "--pause") c.pause = true;
        else if (a == "--road") { for (int k = 0; k < 4; k++) c.roadPreview[k] = atoi(next().c_str()); }
        else if (a == "--auktion") c.auktion = atoi(next().c_str());
        else if (a == "--info-fenster") c.credits = true;
        else if (a == "--top") c.top = atoi(next().c_str());
        else if (a == "--sabotage") c.sabotage = atoi(next().c_str());
        else if (a == "--terrain") { c.terrainTool = atoi(next().c_str()); c.terrainI = atoi(next().c_str()); c.terrainJ = atoi(next().c_str()); }
        else if (a == "--write-map") c.writeMap = next();
        else if (a == "--dateimenue") c.dateimenue = atoi(next().c_str());
        else if (a == "--gebaeude") c.gebaeude = atoi(next().c_str());
        else if (a == "--geld-klick") { c.geldClickX = atoi(next().c_str()); c.geldClickY = atoi(next().c_str()); }
        else if (a == "--info-button") c.infoButton = atoi(next().c_str());
        else if (a == "--ueber") c.ueberView = atoi(next().c_str());
        else if (a == "--ueber-klick") { c.ueberClickX = atoi(next().c_str()); c.ueberClickY = atoi(next().c_str()); c.ueberHoldMs = atoi(next().c_str()); }
        else if (a == "--info") { c.infoX = atoi(next().c_str()); c.infoY = atoi(next().c_str()); c.infoMode = atoi(next().c_str()); }
        else if (a == "--cursor") { c.cursorB = atoi(next().c_str()); c.cursorI = atoi(next().c_str()); c.cursorJ = atoi(next().c_str()); }
        else if (a == "--build") { c.buildB = atoi(next().c_str()); c.buildI = atoi(next().c_str()); c.buildJ = atoi(next().c_str()); }
        else if (a == "--menu-row") c.menuRow = atoi(next().c_str());
        else if (a == "--menu-turn") c.menuTurn = atoi(next().c_str());
        else if (a == "--menu-scroll") c.menuScroll = atoi(next().c_str());
        else if (a == "--cam") { c.hasCam = true; c.camI = atoi(next().c_str()); c.camJ = atoi(next().c_str()); }
        else c.warnings.push_back("Unbekanntes Argument: " + a);
    }
    if (c.scale < 0 || c.scale > 8) c.scale = 0;
    fixes::SetOriginalMode(c.original);
    return c;
}
