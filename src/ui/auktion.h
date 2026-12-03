// Auktionsfenster (Formular TAuktionsform, seg6:0dde/05a3/0221/15ef). Die Spiellogik (Gebote, Stufen, Zuschlag,
// Zufallszahlen) steht in game/auction.h; hier nur Fenster, Bilder, Texte und die Animation des Bietenden.
// Aufbau (seg6:0dde): Titelleiste AUKTLEIS 340 x 16 ("AUKTION" weiss), Bild AUKTBILD 340 x 235 ab y 16 mit dem Bild
// der Meldung (125 x 125 bei 54,42), Hammer, Zuschauer und Kleinbildern aus AUKTANIM, Leiste AUKTFENS 340 x 65 bei
// y 251 mit Gebot, Bieter, Stufe und den Knoepfen "Mehr bieten" (197,7) und "Auktion verlassen" (197,35).
// Texte TEXTE\AUKTION.TXT (DS:65B0, 31 Bytes je Zeile).
#pragma once
#include "font.h"
#include "../data/housedata.h"
#include "../game/auction.h"
#include "../save/savegame.h"
#include <string>
#include <vector>

namespace ui {

struct AuktionData {
    data::Atlas back, title, bar, anim, hand, close, closePressed;
    data::Atlas button;                      // AUKTKNOP.BMP: gedrueckter Knopf (seg6:1e23)
    std::vector<std::string> texts;          // AUKTION.TXT
    std::vector<std::string> pictures;       // DATA\FILENAME.DAT (Bild je Meldungstext)
};

AuktionData LoadAuktionData();               // wirft data::Error

struct Auktion {
    bool visible = false;
    int left = 0, top = 0;
    int pressed = 0;                         // gedrueckter Bereich (game::AuctionRegion), 0 keiner
    bool titleBar = false;                   // Druck auf der Titelleiste (sonst Leiste unten)
    int grabX = 0, grabY = 0;
    // Animation des Bietenden (seg6:15ef): Hand faehrt von x 0xEB nach 0xA7 und zurueck, Schritte 4, je 25 ms
    bool raising = false; int raiseStep = 0; double raiseTime = 0; int raiseRow = 0;
    // Animation seg6:0221 (Bildnummern aus game::AuctionEvents, Hammer/Zuschauer aus game::AuctionState)
    int animA = 0, animB = 0, animC = 0;
    data::Atlas picture; int pictureFor = -1;
};

void OpenAuktion(Auktion& a, int screenW, int screenH);     // seg6:0dde (Lage)
void CloseAuktion(Auktion& a);

// Bereich unter der Maus nach seg6:01d4 (Fensterkoordinaten); titleBar: Treffer auf der Titelleiste
int AuktionRegion(const Auktion& a, int mx, int my, bool& titleBar);

void DrawAuktion(render::Framebuffer& fb, Auktion& a, const AuktionData& d, const save::SaveGame& g,
                 const data::HouseTables& h, const game::AuctionState& st, const Font& font);

}
