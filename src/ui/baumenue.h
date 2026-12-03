// Baumenue (Formular TBaumenue, Code in seg4). Das ganze Fenster ist ein einziges Bild, in das der Code
// Teile aus BAUWIN1.BMP bzw. BAUWIN2.BMP und Texte zeichnet. Alle Lagen stammen aus BAUMENU.DAT
// ("Lage der Dinge": je Fenstergroesse 32 Rechtecke x1, y1, x2, y2, einschliesslich).
// Ablauf und Rechteck-Nummern siehe docs/NOTES.md, Abschnitt Baumenue.
#pragma once
#include "font.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/savegame.h"
#include <string>
#include <vector>

namespace ui {

struct BauMenueData {
    enum { FIRST_CAT = 9, CATS = 12, ROWS = 20, RECTS = 32 };
    data::Atlas win[2];                     // BAUWIN1 (kleines Fenster), BAUWIN2 (gross: Hotels, Attraktionen, Flughaefen)
    data::Atlas backGrass, backSand;        // Hintergrund der Vorschau
    data::Atlas buttonPressed, rotate, rotatePressed, upPressed, downPressed, closePressed;
    std::vector<std::string> headings;      // BAUMENU.TXT, 12 Rubriken
    std::vector<std::string> labels;        // BAUMENU.TXT: Preis:, Bauzeit:, Unterhalt:, DM/M, Kapazitaet:, Url./M, Miete:, Umsatz:, Schliessen, Bauen
    int entries[CATS][ROWS][4];             // BAUMENU.DAT: Gebaeude je Zeile, Spalten = Varianten zum Drehen (-1 = keine)
    int count[CATS];                        // belegte Zeilen je Rubrik
    // Has: seg4:015f (Rechteck n der Lage +0x1EC aus Tabelle +0x1FA, Treffertest seg7:0000)
    struct Rect { int x1, y1, x2, y2; bool Has(int x, int y) const { return x >= x1 && x <= x2 && y >= y1 && y <= y2; } };
    Rect rects[2][RECTS];
    data::HouseTables houses;
};

BauMenueData LoadBauMenue();                // wirft data::Error

// Extended version (1997 EXE), scenario 10 "B & B only" (DS:006E = 10): tool button / category 10 (hotels) cannot be
// reached - seg4:363c (tool button under the mouse, click and help text) returns 0x17, FormKeyDown seg5:2f3f ignores F2,
// arrow keys in the build menu (seg4:32a5) skip category 10 (DS:14DB / DS:14CF = next / previous of category 10).
bool HotelsLocked(int scenario);
enum { HOTEL_CAT = 10 };

// Zustand des Fensters (Felder des Formulars ab +0x180). Bleibt ueber Schliessen und Oeffnen erhalten.
struct BauMenue {
    bool visible = false;
    int cat = 0;                            // Rubrik 9..20 = Nummer des Werkzeugknopfs (DS:6056)
    int layout = 0;                         // 0 = BAUWIN1, 1 = BAUWIN2
    int left = -1, top = -1;                // Fensterlage; -1 = noch nicht gesetzt (FormCreate)
    int selRow[21] = {}, variant[21] = {}, scroll[21] = {};
    int pressed = 0;                        // Feld +0x1EB: woran die Maus gedrueckt wurde (Rechteck-Nummer)
    bool mouseInside = false;               // Maus liegt beim Loslassen noch im gedrueckten Rechteck
    int dragX = 0, dragY = 0;               // Ziehen an der Titelleiste
    int building = 0;                       // gewaehltes Gebaeude (DS:6058)
    bool armed = false;                     // "Bauen" gewaehlt: Fenster zu, Knopf bleibt gedrueckt
    bool noHotels = false;                  // extended version, scenario 10 "B & B only": category 10 (hotels) locked (main sets it, HotelsLocked)
    // Das Formular ist kein fsStayOnTop-Fenster: bekommt der Hauptschirm per Code den Fokus (seg30:201c auf DS:6532,
    // z. B. seg8:1ee0 beim Oeffnen des Geldmenues seg15:2b3a, Schliessen des Geldmenues seg15:2bd1, der Uebersicht
    // seg24:3f9c), liegt das Baumenue hinter ihm: offen (+0x1FE, Baumodus gilt weiter), aber unsichtbar und ohne Maus
    // und Tasten. Erst seg4:2b01 (Oeffnen, seg30:201c auf das Baumenue) holt es wieder nach vorn.
    bool behind = false;
    int opens = 0, closes = 0;              // Zaehler fuer main (Oeffnen holt nach vorn, Schliessen gibt dem Hauptschirm den Fokus)
    // Inhalt der Rubriken (Kopie aus BAUMENU.DAT beim ersten Oeffnen, danach veraenderlich)
    bool entriesLoaded = false;
    int entries[12][20][4] = {};
    int count[12] = {};

    // Baumodus: ein Klick auf die Karte baut m.building (im Original, solange DS:6056 eine Rubrik ist,
    // also auch bei offenem Fenster)
    bool Building() const { return visible || armed; }
};

struct BauMenueEvents {
    bool mouseOver = false;                 // Maus liegt auf dem Fenster (Karte und Rahmen bekommen den Klick nicht)
    bool closed = false;                    // geschlossen ueber Schliessfeld, "Schliessen" oder Esc (Knopf loesen)
    int switchTo = 0;                       // Pfeiltaste: andere Rubrik oeffnen
};

// Werkzeugknopf n wurde losgelassen (seg3:2c8b). Liefert true, wenn n ein Baumenue-Knopf ist.
bool BauMenueButton(BauMenue& m, const BauMenueData& d, int n, int screenW, int screenH);
void OpenBauMenue(BauMenue& m, const BauMenueData& d, int cat, int screenW, int screenH);   // seg4:2b01
void CloseBauMenue(BauMenue& m);                                                            // seg4:2c71
void RemoveFromBauMenue(BauMenue& m, const BauMenueData& d, int b);                         // seg4:26b9
// seg4:23f8: Gebaeude b (Freigabe, map.game.unlocks) als neue Zeile seiner Rubrik anhaengen (hoechstens 20 Zeilen);
// Spalten 1..3 = Drehvarianten: bei 0x58/0x5C/0x60/0x64/0x68/0x71/0x75 b+1..b+3, sonst HAUSNR Wort +2 (gleich b: keine)
void AddToBauMenue(BauMenue& m, const BauMenueData& d, const data::GameData& gd, int b);

// Abschnitt Baumenue im Spielstand (Laden seg4:34a0, Speichern seg4:3350): +0x184 Inhalt der Rubriken (12 x 20 x 4 Woerter,
// -1 = leer), +0x1AE gewaehlte Zeile je Rubrik (Wort, seg4:16c8 liest +0x19C + 2 * Rubrik), +0x1C6 Zeilenzahl je Rubrik,
// +0x1DE Drehstellung je Rubrik (Byte), +0x1ED Rollstellung je Rubrik (Wort). FormCreate (seg4:2fa2) setzt Zeile,
// Drehung und Rollstellung 0 und den Inhalt aus BAUMENU.DAT; ein geladener Spielstand bringt seine eigenen Werte mit.
void LoadBauMenueState(BauMenue& m, const BauMenueData& d, const save::SaveGame& g);
void StoreBauMenueState(const BauMenue& m, const BauMenueData& d, save::SaveGame& g);
// Maus in Pufferkoordinaten, Tasten: key 0 = keine, sonst 27 Esc, 13 Enter, 37 links, 39 rechts
// curX/curY: Zeigerstelle (GetCursorPos) fuer das Ziehen an der Titelleiste (seg4:041e/047a); im Spiel gleich mx/my,
// im Gleichschritt-Test die letzte Mausstelle des Schritts. screenW/H begrenzen die Lage (DS:54FC/54FE); 0 = ohne.
BauMenueEvents UpdateBauMenue(BauMenue& m, const BauMenueData& d, int mx, int my, bool pressed, bool released,
                              bool doubleClick, int key, int curX, int curY, int screenW = 0, int screenH = 0);
void DrawBauMenue(render::Framebuffer& fb, const BauMenue& m, const BauMenueData& d, const data::GameData& gd,
                  const Font& font, int view);

}
