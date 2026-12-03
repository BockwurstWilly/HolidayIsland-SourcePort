// Sprites im Spiel zeichnen wie das Original (seg18:385d, seg18:3496, seg18:3727, seg18:38c4 mit seg18:3a19 Modus 2).
//
// Ablauf im Original je Takt des AnimationsTimer (seg5:2404, bei DS:0054 != 0 und DS:0056 = 1) und am Ende von
// seg18:7fb1 (Drehen, Rollschritt, Animationen ein):
//   1. seg18:385d sammelt die Saetze 0x24..0x640 mit Art (+0x17) != 0, +0x16 = 1 und sichtbarer Zelle (seg11:245b).
//      Je Satz rechnet seg18:3496 die Lage im Kartenbild (seg18:30ba), schreibt +0x0C/+0x0E (Lage), +0x10/+0x12
//      (Breite, Hoehe des Bildes) und +0x14 = 0 in den Datensatz, rettet den Hintergrund und haengt (Satz, Schluessel)
//      an die Liste DS:7000 (Zahl DS:6FFE). Schluessel = Bildschirm-y, Arten 7/8/9/0x2E +2000, 0x0A..0x0C/0x2F +1000.
//   2. seg18:3727 sortiert die Liste stabil aufsteigend nach dem Schluessel (Bubblesort).
//   3. seg18:38c4 zeichnet in dieser Folge ueber das fertige Kartenbild: Satz mit +0x16 != 0 ueber seg18:3a19 Modus 2
//      (Bild +0x0A aus ANIMDAT1 mit Maske, SRCAND + SRCINVERT). Ist +0x15 = 0, zeichnet 3a19 danach die Gebaeude der
//      Nachbarzellen davor (Tabelle DS:37A2, 30 Eintraege je Blickrichtung) und bei geneigtem Boden das Fundament
//      erneut, beschnitten auf das Rechteck des Sprites (Verdeckung). Art 1 ist der aufsteigende Geldbetrag (seg18:4a7d).
// Das Sammeln ist Spielzustand (es schreibt die Bytes 0x0C..0x14), das Zeichnen nur Darstellung.
#pragma once
#include "framebuffer.h"
#include "../data/gamedata.h"
#include "../save/mapfile.h"
#include <cstdint>
#include <functional>

namespace render {

// seg18:385d mit seg18:3496 und seg18:3727: Liste map.game.spriteDrawList neu aufbauen und die Bytes 0x0C..0x14 der
// gesammelten Datensaetze schreiben. Wird vom Takt (Simulation::Tick) und nach seg18:7fb1 gerufen.
// wideCols/wideRows > 0 (nur zum Zeichnen breiter Ansichten des Ports, nie im Takt): statt der Sichtpruefung des
// Originals (seg11:245b, Ausschnitt 0x13 Spalten x 0x2A Zeilen) alle Zellen bis Spalte wideCols / Zeile wideRows.
void CollectSprites(save::MapFile& map, const data::GameData& gd, int wideCols = 0, int wideRows = 0);

// seg18:38c4: die gesammelten Sprites in fb zeichnen. (ox, oy) = Lage der linken oberen Ecke des Kartenbilds des
// Originals (Ursprung DS:5530/5532/5534) im Puffer. money(x, y, Betrag) zeichnet den Text des Geldbetrags (Art 1,
// seg18:4a7d -> seg7:23d3: "<Betrag> DM", gelb, 100 breit, links buendig).
void DrawSprites(Framebuffer& fb, const data::GameData& gd, const save::MapFile& map, int ox, int oy,
                 const std::function<void(int x, int y, int32_t amount)>& money);

// seg18:3496 fuer einen einzelnen Satz: Lage im Kartenbild (+0x0C/+0x0E), Bildgroesse (+0x10/+0x12), +0x14 = 0. Die
// Hilfssprites 0..0x23 (Werkzeugcursor Satz 0, Marken 1..DS:6FCE) sammelt seg18:385d nicht; seg19:124f und seg19:0014
// rufen seg18:3496 je Satz, in die Liste DS:7000 kommen sie nicht (seg18:3717: nur Saetze ueber 0x23).
void PlaceSprite(save::MapFile& map, const data::GameData& gd, int k);

// seg19:155b, im Takt nach seg18:38c4: bei Werkzeug (DS:6056) 8..0x15 die Marken 1..count (DS:6FCE) und fuer Abriss
// (8) und Sabotage (0x15) danach der Werkzeugcursor Satz 0, bei 6/7 (Gelaende) nur Satz 0 - an der Lage +0x0C/+0x0E
// mit Maske (seg18:3a19, SRCAND + SRCINVERT) ueber das fertige Kartenbild samt Sprites, ohne Verdeckung durch
// Gebaeude ([bp+0xC] = 0). (ox, oy) wie DrawSprites.
void DrawToolSprites(Framebuffer& fb, const data::GameData& gd, const save::MapFile& map, int tool, int count, int ox, int oy);
}
