// Infobox (Formular TInfobox2, seg8:014b..2c04): Auskunft ueber die Zelle unter der Maus im Infomodus
// (Werkzeugknopf 22, DS:6056 = 0x16, Grundmodus des Spiels).
//   Linke Taste gedrueckt: Kurzansicht am Mauszeiger, verschwindet beim Loslassen (DS:64B8 = 0).
//   Doppelklick: bleibende Ansicht mit Knoepfen (DS:64B8 = 1), Schliessen mit OK, Abbruch, Enter, Esc.
// Aufbau, Zeilen und Knoepfe stehen in INFOBOX.DAT / INFOBOX.TXT; das Fenster wird jedes Mal aus
// INFOBOX.BMP zusammengesetzt und ist nur so gross wie sein Inhalt.
#pragma once
#include "font.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"
#include <string>

namespace ui {

struct InfoboxData {
    enum { ARTS = 15, ROWS = 17, BUTTON_ROWS = 8, BUTTONS = 9, IMAGES = 8 };
    // TIBArt: Hotel, Haus, Lokal, Shop, Sport, Attraktion, Natur, Verleih, Flughafen, Hafen, Energie,
    //         Strasse, Ground, Baustelle, Insel
    enum { ART_ROAD = 11, ART_GROUND = 12, ART_SITE = 13, ART_ISLAND = 14 };

    data::Atlas back;                   // INFOBOX.BMP (288 x 206), Fensterbild und Raender
    data::Atlas images[IMAGES];         // IBButton, IBButpre, IBBlnk, IBBlnkpr, IBBrts, IBBrtspr, IBButton, IBButpre
    bool rows[ARTS][ROWS] = {};         // WelcheZeilen
    // ZeilenLage: Hoehe, Text x1..x2, Wert x1..x2, Einheit x1..x2, (unbenutzt), Breite
    struct RowLayout { int height, textX1, textX2, valueX1, valueX2, unitX1, unitX2, unused, width; };
    RowLayout layout[ROWS] = {};
    int maxW = 0, maxH = 0;             // MaxBoxbreite, MaxBoxHoehe
    int align[ROWS][3] = {};            // Textzentriert: [Text, Einheit, Wert], 0 links, 1 mittig, 2 rechts
    struct ButtonRow { int width, height; bool withText; int textX, textW; bool withValue; int valueX, valueW; std::string text; };
    ButtonRow buttonRows[BUTTON_ROWS];  // IBButtonzeile: Renovieren, Miete, Bestechen(Preis), Unten, Verkaufen, Fertig, NurOK, (nur OK)
    struct Button { int x, w, h; std::string text; int image, imagePressed; };
    Button buttons[BUTTONS];            // IBButton: Renovieren, <, >, Bestechen, Verkaufen, Abbruch, OK, Insel-Info, Uebersicht
    bool buttonsInRow[BUTTON_ROWS][BUTTONS] = {};   // WelcheButton
    bool rowsOfArt[ARTS][BUTTON_ROWS] = {};         // WelcheButtonzeile
    std::string rowTexts[ROWS][2];      // ZeilenTexte: Beschriftung, Einheit
    std::string groundTexts[10];        // Beschreibungstexte: Ozean, Ufer, Grasland, Sand, Uebergang, Strasse (3), Bruecke, Fluss
    std::string priceLabels[11];        // "Kommerzsache To TagesPreisart" (DS:65F8), Index seg3:2493
};

InfoboxData LoadInfobox();              // wirft data::Error

struct Infobox {
    bool visible = false;
    bool persistent = false;            // DS:64B8: mit Knoepfen, bleibt nach dem Loslassen
    bool islandMode = false;            // Feld +0x180: Insel-Information statt Zelle
    int i = 0, j = 0;                   // Zelle (Feld +0x1E2 / +0x1E4)
    int left = 0, top = 0, w = 0, h = 0;
    render::Framebuffer image;          // Infoimage, maxW x maxH; sichtbar ist w x h
    struct ButtonState { bool shown = false, pressed = false; int y = 0; };
    ButtonState buttons[InfoboxData::BUTTONS];
};

// Was die Infobox fuer die Darstellung wissen muss (alles nur gelesen)
struct InfoboxContext {
    const InfoboxData& data;
    save::MapFile& map;                 // die Knoepfe Renovieren, Miete/Preis, Bestechen aendern den Spielstand
    const data::GameData& gd;
    const data::HouseTables& houses;
    const Font& font;
};

// seg8:1eac: Zelle (i,j) zeigen, Fenster neben dem Mauspunkt (mx,my) im Hauptbild der Groesse screenW x screenH
void OpenInfobox(Infobox& box, const InfoboxContext& c, int i, int j, int mx, int my, bool persistent, int screenW, int screenH);
void CloseInfobox(Infobox& box);        // seg8:1ee0
void ShowIslandInfo(Infobox& box, const InfoboxContext& c);   // Knopf Insel-Info (seg8:1e83): gleiche Lage

struct InfoboxEvents {
    bool mouseOver = false;             // Maus liegt auf dem Fenster
    int action = -1;                    // ausgeloester Knopf 0..8 (seg8:24d6), schon ausgefuehrt, soweit nachgebaut
    int message = 0;                    // Meldung n der Handlung (FEHLER.TXT, seg7:232d), 0 = keine
    bool overview = false;              // Knopf Uebersicht: Gebaeudeuebersicht oeffnen (seg17:0ea8)
};
InfoboxEvents UpdateInfobox(Infobox& box, const InfoboxContext& c, int mx, int my, bool pressed, bool released, int key);
void DrawInfobox(render::Framebuffer& fb, const Infobox& box);

}
