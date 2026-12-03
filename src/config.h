// Einstellungen aus holiday_port.ini, Umgebung und Kommandozeile (in dieser Reihenfolge, spaetere gewinnen).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct Config {
    std::string dataDir = "C:\\HOLIDAY";
    std::string map = "MAPS\\tutorial.map";   // relativ zu dataDir
    bool hasMap = false;                      // --map angegeben: ohne Startdialog direkt in die Karte
    // Gleichschritt-Test (tests/fuzz_test.py): Eingaben aus einer Datei statt von Maus und Tastatur, ein Takt je
    // Frame, nach jedem Schritt Bild, Spielstand und RandSeed nach fuzzOut (--fuzz <skript> --fuzz-out <ordner>)
    std::string fuzz, fuzzOut;
    std::string mapsDir;                      // --maps-dir: Ordner der Spielstaende (sonst <dataDir>\MAPS)
    int fuzzW = 640, fuzzH = 480;             // Bildgroesse im Gleichschritt-Modus (--fuzz-size, Test breite Aufloesung)
    bool fuzzLock = false;                    // --fuzz-sperre: gesperrte Fenster auch im Abspielmodus (sonst wie gepostete Nachrichten)
    bool fuzzActivate = false;                // --fuzz-aktiv: ein Mausdruck aktiviert das Fenster wie ein echter Klick
    bool hasSeed = false; uint32_t seed = 0;  // --seed <hex>: RandSeed statt Uhrzeit
    int countD = -1, countS = -1;             // --counters d s: Formularzaehler +1D8/+1D6 (wie holiday_tool ticks)
    int unpauseAt = -1;                       // --unpause k: angehalten beginnen, vor Takt k weiterlaufen
    int startDialog = -1;                     // Screenshot-Modus: Startdialog (0 Hauptansicht, 1 Szenarien)
    int scale = 0;                            // 0 = automatisch (rund 720 interne Zeilen)
    bool windowed = false;
    bool hidden = false;                       // --unsichtbar: Fenster versteckt anlegen (Abspielmodus neben anderer Arbeit)
    bool vsync = true;
    std::string renderDriver = "direct3d,vulkan,direct3d11";   // SDL-Renderer in Reihenfolge der Wahl, siehe docs/NOTES.md
    bool edgeScroll = true;
    bool original = false;                    // alle Korrekturen aus [fixes] abschalten
    bool sound = true;                        // Ton und Musik (aus: wie ohne Wave-Geraet, SETUP.DAT Zeile 5 = N)
    bool intro = true;                        // Vorspann sunflow.avi und Titelbild beim Start
    std::string screenshot;                   // nicht leer: ein Bild schreiben und beenden (ohne Fenster)
    int shotW = 3840, shotH = 2160;           // Bildgroesse im Screenshot-Modus
    bool hasCam = false; int camI = 0, camJ = 0;   // Startzelle (Kartenkoordinaten) in der Bildmitte
    bool hud = true;                          // Leisten des Hauptfensters zeichnen
    int testHover = -1, testPress = -1;       // Screenshot-Modus: Werkzeugknopf unter der Maus / gedrueckt
    int testTitleBox = 0;                     // Screenshot-Modus: Feld der Titelzeile gedrueckt (1 Schliessen, 2 Verkleinern)
    bool debugSprites = false;                // gespeicherte Sprites zeichnen (Analysehilfe)
    int menu = 0;                             // Screenshot-Modus: Baumenue dieser Rubrik (Werkzeugknopf 9..20) offen
    int menuRow = 0, menuTurn = 0, menuScroll = 0;   // ... gewaehlte Zeile, Drehstellung, Rollstellung der Liste
    int buildB = -1, buildI = 0, buildJ = 0;  // Screenshot-Modus: vor dem Bild Gebaeude buildB bei (i,j) bauen
    int cursorB = -1, cursorI = 0, cursorJ = 0;  // Screenshot-Modus: Bau-Drahtgitter fuer Gebaeude cursorB bei (i,j)
    int costTicks = 0;                        // Screenshot-Modus: so viele Takte nach dem Bau (--build)
    int geldPage = -1;                        // Screenshot-Modus: Geldmenue offen, Seite 0..5
    int ueberView = -1;                       // Screenshot-Modus: Uebersichtskarte offen, Darstellung 0..4, 5 Grundansicht,
                                              // 6 Grundansicht ohne Hoehenschattierung
    int ueberClickX = -1, ueberClickY = -1, ueberHoldMs = 0;   // Screenshot-Modus: Druck in die Uebersichtskarte, so lange gehalten
                                              // (Bildschirmkoordinaten, --ueber-klick x y ms; Taste bleibt gedrueckt)
    int geldClickX = -1, geldClickY = -1;    // Screenshot-Modus: Klick ins Geldmenue (Fensterkoordinaten, --geld-klick x y)
    int gebaeude = -1;                        // Screenshot-Modus: Gebaeudeuebersicht der Bauart 0..11 (--gebaeude k)
    bool optionen = false;                    // Screenshot-Modus: Optionenfenster offen (--optionen)
    int meldung = -1, meldungVariant = 0;    // Screenshot-Modus: Meldungsfenster mit Meldung (Text, Variante, --meldung t v)
    long meldungAmount = 0;                   // ... Betrag der Meldung (--meldung-betrag)
    int terrainTool = 0, terrainI = 0, terrainJ = 0;   // Screenshot-Modus: Gelaende heben (6) / senken (7) bei i,j
    std::string writeMap;                     // Screenshot-Modus: Spielstand danach nach MAPS\<Name>.map schreiben
    int roadPreview[4] = { -1, -1, -1, -1 };  // Screenshot-Modus: Strassenvorschau von (x1,y1) nach (x2,y2) (--road)
    int auktion = -1;                         // Screenshot-Modus: Auktionsfenster mit Angebotstext k (--auktion k)
    bool credits = false;                     // Screenshot-Modus: INFO (--info-fenster)
    int top = -1;                             // Screenshot-Modus: Bestenliste des Ziels k (--top k)
    int sabotage = -1;                        // Screenshot-Modus: Sabotagemenue mit Art k (--sabotage k)
    bool ende = false;                        // Screenshot-Modus: Beenden-Rueckfrage (--ende)
    bool pause = false;                       // Screenshot-Modus: Pausefenster (--pause)
    bool kompass = false;                     // Screenshot-Modus: Kompass offen (--kompass)
    int dateimenue = -1;                      // Screenshot-Modus: Dateimenue offen; k > 0: Zeile k gewaehlt, Eingabe aktiv
    int infoButton = -1;                      // Screenshot-Modus: danach Infobox-Knopf 0..8 druecken (--info-button)
    int infoX = -1, infoY = -1, infoMode = 0; // Screenshot-Modus: Infobox wie ein Klick im Infomodus bei (infoX,infoY);
                                              // Modus 0 Kurzansicht, 1 Doppelklick, 2 Doppelklick und Insel-Info
    int rot = -1;                             // Blickrichtung 0..3 beim Start, -1 = aus dem Spielstand
    std::vector<std::string> warnings;        // unbekannte Schluessel usw.
};

Config LoadConfig(int argc, char** argv);
