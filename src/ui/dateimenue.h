// Dateimenue (Formular TDateimenue, seg9). Werkzeugknopf 0. Bild DATWIN1C.BMP (202 x 210 sichtbar), Knoepfe Laden,
// Speichern, Neues Spiel, Beenden, Abbruch, OK; Liste der Spielstaende (*.map im Ordner MAPS, seg25:0316) mit
// Rollpfeilen und Eingabefeld fuer den Namen beim Speichern (seg25:1930). Lagen aus der Tabelle DS:1812
// (x1, y1, x2, y2 je Eintrag) und aus FormShow (seg9:12be). Das Original haelt das Spiel an, solange es offen ist.
#pragma once
#include "eingabe.h"
#include "../save/savegame.h"
#include <string>
#include <vector>

namespace ui {

struct DateiData {
    data::Atlas back, close, closePressed, buttonPressed, list, up, upPressed, down, downPressed;
    std::string title, load, save, newGame, quit, ok, cancel;   // SONSTIGE.TXT (Texte 6, 7, 8, 9, 10, 3, 4 der _TXT-Liste)
    std::string del;                                            // extended version: text 24 "Loeschen"
};

DateiData LoadDateiData();                  // wirft data::Error

struct Dateimenue {
    bool visible = false;
    int left = 0, top = 0;
    int pressed = 0;                        // DS:6609: gedrueckter Eintrag der Tabelle (1 Schliessfeld, 2 Titelleiste, 9 Laden,
                                            // 0xB Speichern, 0xE Neues Spiel, 0x10 Beenden, 0x12 Abbruch, 0x14 OK), 0 keiner
    int grabX = 0, grabY = 0;               // Ziehen an der Titelleiste: Mauspunkt im Fenster
    int arrow = 0;                          // gedrueckter Rollpfeil: 1 oben, 2 unten
    std::vector<std::string> files;         // Namen ohne ".map", in der Reihenfolge des Originals
    int sel = 0;                            // Liste +0x1B: gewaehlte Zeile 1..n, 0 keine
    int first = 1;                          // Liste +0x1F: oberste sichtbare Zeile
    TextInput name;                         // Formular +0x180
    int mode = 2;                           // DS:6608: 0 nach Laden, 1 nach Speichern
};

// seg9:12be (FormShow): Liste neu einlesen, leeres Eingabefeld. Lage: siehe NOTES (Abschnitt Dateimenue).
void OpenDateimenue(Dateimenue& d, int screenW, int screenH);

struct DateimenueEvents {
    bool mouseOver = false;
    bool closed = false;
    std::string load;                       // Laden: Pfad relativ zum Datenordner (MAPS\NAME.map)
    bool newGame = false;                   // Neues Spiel (seg3:25dc)
    bool quit = false;                      // Beenden (das Original fragt im Formular DS:6612 nach)
    std::string message;                    // Meldung (das Original zeigt ein Meldungsfenster)
    std::string askDelete;                  // extended version: delete this save game after confirmation (seg9:110c)
};
// vk/shift: virtueller Tastencode dieses Frames (platform::Input::vk). Speichern schreibt `g` nach MAPS\NAME.map.
DateimenueEvents UpdateDateimenue(Dateimenue& d, const save::SaveGame& g, int mx, int my, bool pressed, bool released,
                                  bool leftDown, bool doubleClick, int vk, bool shift, int screenW, int screenH);
void DrawDateimenue(render::Framebuffer& fb, const Dateimenue& d, const DateiData& data, const Font& font);
// seg10:2bae: Spielstand nach MAPS\<name>.map schreiben. false, wenn die Datei nicht schreibbar ist.
bool WriteSaveGame(const save::SaveGame& g, const std::string& name);
// seg9:10e5 / seg8:3983: Namen der Spielstaende in MAPS (ohne .map) in der Reihenfolge des Originals
std::vector<std::string> ListSaveGames();
// 1997 seg9:11a5: delete MAPS\<name>.map (after "Wirklich loeschen?" was confirmed) and read the list again
void DeleteSaveGame(Dateimenue& d, const std::string& name);

}
