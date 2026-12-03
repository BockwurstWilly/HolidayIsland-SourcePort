// Rahmen des Hauptfensters (Formular THauptschirm): Titel, Statuszeile mit Geld und Datum,
// Werkzeugleiste, Rollbalken, untere Leiste. Lage wie im Original bei 640 x 480; bei groesserem Bild
// werden Leisten und Rollbalken verlaengert (wie das Original das bei 800 x 600 und mehr tut, ist ungeprueft).
#pragma once
#include "font.h"
#include "../save/savegame.h"
#include <vector>

namespace ui {

// Lage der Teile wie die Tabelle DS:1572 in HOLIDAY.EXE (seg5:1c79, je Teil sichtbar/Left/Top/Width/Height): Formular
// 640 x 479, Titel 0..15, Statuszeile 16..33, Knopfleiste 34..58, Hauptbild 0/59 624 x 404, senkrechter Rollbalken
// 624/59 16 x 404, Infofeld 0/463 219 x 16, waagerechter Rollbalken 219/463 405 x 16, Eckknopf 624/463. Die 480. Zeile
// gehoert nicht mehr zum Formular (schwarz). Am Vollbild-Foto des Originals nachgemessen (tools/origbild.py).
enum { HUD_HEIGHT = 59,        // darunter beginnt der Kartenausschnitt (Hauptbild)
       HUD_RIGHT = 16,         // Breite des senkrechten Rollbalkens
       HUD_BOTTOM = 17,        // untere Leiste (16) und die Zeile darunter, die nicht mehr zum Formular gehoert
       TOOL_BUTTONS = 23 };

struct Hud {
    data::Atlas title, status, buttons, buttonsPressed, closeBox, minimizeBox, closePressed, minimizePressed;
    data::Atlas scrollH, scrollV, arrowN, arrowS, arrowW, arrowE, thumbs, infoBar, corner, cornerPressed, helpBox;
    Font font;
    std::vector<std::string> months;       // MONATE.TXT, Windows-1252
    std::vector<std::string> buttonHelp;   // SONSTIGE.TXT, Abschnitt ButtontoTextHilfetexte
    std::vector<std::string> panelHelp;    // SONSTIGE.TXT, Abschnitt Buttonhilfe: 0..4 Darstellungen der Uebersicht, 5..10 Geldseiten
};

// Was die Maus gerade im Rahmen tut. Vom Hauptprogramm je Frame gefuellt.
struct HudState {
    int hoverButton = -1;      // Werkzeugknopf unter der Maus
    int pressedButton = -1;    // gedrueckt gehaltener Werkzeugknopf
    int lockedButton = -1;     // tool button that does not react (extended version, B & B only: 10, seg4:363c)
    int activeButton = 22;     // eingerasteter Knopf (DS:651A): offene Baumenue-Rubrik, sonst 22 = Infomodus (DS:6056 = 0x16)
    // Das Original fuehrt DS:651A[0..22] und zeichnet bei jeder Aenderung die Leiste neu: einrasten seg3:2ac7, loesen
    // seg3:2ade, beide -> seg3:2af5 (alle 23 Knoepfe: gedrueckt seg11:0002, sonst seg11:0074); seg3:2bc4 loest Knopf n und
    // rastet 0x16 ein (Infomodus, DS:6056 = 0x16; Baumenue schliessen). Der Port leitet die Knoepfe je Frame aus dem
    // Zustand ab (main: hudState.activeButton ...) und zeichnet sie in DrawHud.
    int windowButton = -1;     // zusaetzlich eingerastet: Knopf eines offenen Fensters (4 Finanzen)
    int windowButton2 = -1;    // ebenso (5 Uebersichtskarte)
    int pressedArrow = -1;     // 0 Nord, 1 Sued, 2 West, 3 Ost
    bool cornerPressed = false;
    bool cornerOn = false;     // Eckknopf eingerastet (Kompass offen, Umschalter Haupt+0x40C)
    int scrollMode = 0;        // Rollbalken (Haupt+0x190 Tag): 1/4 Pfeil N/S, 2/3 Bahn; 5/8 Pfeil W/O, 6/7 Bahn
    double scrollTime = 0;     // Wiederholung im Takt des AnimationsTimer (100 ms)
    int dragThumb = 0, grab = 0;   // Marke ziehen: 1 senkrecht (+0x1CD), 2 waagerecht; Griff
    int titleBox = 0;          // gedruecktes Feld der Titelzeile: 1 Schliessen (links), 2 Verkleinern (rechts)
    double scrollX = 0.5, scrollY = 0.5;   // Lage des Ausschnitts 0..1 fuer die Rollbalken-Marken
    int sbV = -1, sbH = -1;                // Lagen der Rollbalken wie Hauptschirm+0x1C0 (0..0x1DC) / +0x1C6 (0..0x1E1), -1 = aus scrollX/Y
    std::string message;       // Meldung in der Infoleiste unten links (seg7:22de), leer = keine
    double messageTime = 0;    // Restdauer in Sekunden (DS:009A: 20 Takte zu 100 ms)
    std::string help;          // Hinweisfenster (THelpform, seg9:3dc7): Text, leer = verborgen (seg9:3ead)
    int helpX = 0, helpY = 0;  // gewuenschte linke obere Ecke, DrawHelp begrenzt auf den Bildschirm
};

// Ergebnis eines Frames: was wurde ausgeloest?
struct HudEvents {
    int buttonClicked = -1;    // Werkzeugknopf losgelassen
    int scrollDX = 0, scrollDY = 0;   // Rollschritte jetzt (seg5:0cf7 / WO-Gegenstueck): Spalten bzw. Zeilen
    double thumbX = -1, thumbY = -1;  // Marke gezogen: neue Lage 0..1, sonst -1
    bool cornerClicked = false;       // Eckknopf gedrueckt (schaltet beim Druck um, seg25:0797)
    bool closeClicked = false;        // Schliessfeld links oben (CloseBild, seg5:0480: Beenden-Rueckfrage DS:6612)
    bool minimizeClicked = false;     // Feld rechts oben (Kleinbild, seg5:049e: Application.Minimize)
    bool mouseOverFrame = false;      // Maus liegt auf dem Rahmen, nicht auf der Karte
};

Hud LoadHud();                                                         // wirft data::Error
std::string FormatMoney(long long value);                              // "9.981.870 DM"
// Mausposition in Pufferkoordinaten
HudEvents UpdateHud(HudState& st, int fbW, int fbH, int mouseX, int mouseY, bool down, bool pressed, bool released, double dt = 0);
void DrawHud(render::Framebuffer& fb, const Hud& hud, const HudState& st, const save::SaveGame& game);
// Hinweisfenster ueber allen Fenstern (THelpform, eigenes Fenster im Original): zuletzt zeichnen
void DrawHelp(render::Framebuffer& fb, const Hud& hud, const HudState& st);
int ToolButtonLeft(int n);                     // linke Kante von Werkzeugknopf n (DS:12C0[n])
int ToolButtonAtX(int x);                      // Werkzeugknopf, in dessen Spalten x liegt (seg4:394e ueber DS:12C0), -1 = keiner
// Rechteck des Hinweisfensters (150 x 16, auf den Bildschirm begrenzt wie DrawHelp)
struct HelpBox { int x, y, w, h; bool Has(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; } };
HelpBox HelpRect(const render::Framebuffer& fb, const HudState& st);

}
