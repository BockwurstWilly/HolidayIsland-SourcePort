// Gelaende heben und senken (Werkzeuge im Hauptschirm). Nachbau von
//   seg6:3a68 / 3b7c  Mausklick mit dem Werkzeug Senken bzw. Heben: Zelle unter der Maus (seg4:3dad, Oberflaeche),
//                     nach Blickrichtung DS:007C auf die Hoehenecke umrechnen, seg23:1907 bzw. 069f, Hilfssprite 0
//                     loeschen, bei Erfolg Geld (seg16:01e7), Bilanz 0x6A (seg15:1419/2617), Geld-Sprite (seg18:0153)
//   seg23:1907 / 12c7 Senken einer Hoehenecke (rekursiv auf einer 41x41-Kopie um die Ecke)
//   seg23:069f / 03fa Heben einer Hoehenecke (dito, Pruefung seg23:0291, neue Landecken in einer Liste seg23:025b)
//   seg23:33bc        Hangform und Bodenart im geaenderten Rechteck neu bestimmen (Tabelle DS:1226, seg23:3199)
//   seg16:09f6 / 0d00 Inselkarte DS:5528 und Inselliste (Liste 0) fuer eine Ecke, die Land wird bzw. Wasser wird
//                     (seg14:2698 neue Insel, 27a5 Inseln vereinigen, 2a2b Insel loeschen, 2591 Insel suchen)
// Nach dem Code uebertragen; am Original noch nicht geprueft. Zieht keine Zufallszahlen.
#pragma once
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"

namespace game {

struct TerrainResult {
    int message = 0;     // Ergebnis von seg23:1907/069f, 0 = ausgefuehrt. 1 = Gebaeude im Weg (Hinweis seg7:235a an
                         // hintX/hintY), sonst Zeile in FEHLER.TXT (seg7:232d): 2 Strasse, 0x10 Fluss/Bruecke,
                         // 0x1C Sprite auf der Zelle (nur Heben), 0x0E kein Geld, 3 Senken ausserhalb/Hoehe 0,
                         // 4 zu hoch, 5..8 zu nah am Kartenrand, 0x0D Heben ausserhalb der Karte
    bool done = false;   // Gelaende geaendert und Betrag abgebucht
    long cost = 0;       // Kosten (Einheiten von 10 DM); nur bei done abgebucht
    int hintX = -1, hintY = -1;   // DS:64BA/64BC (nicht im Spielstand), bei message != 0: Zelle des Hindernisses
    int incomplete = 0;  // Zugriffe, bei denen das Original ausserhalb seiner Arrays liest oder schreibt (der Port
                         // laesst sie aus), Ueberlauf der Liste neuer Landecken, fehlende Inseldatensaetze
};

// seg6:3b7c -> seg23:069f(x, y, player, var cost): Ecke (x, y) heben. x, y sind schon nach der Blickrichtung
// umgerechnet (TerrainCellForView). cursorX/cursorY: Zelle unter der Maus fuer das Geld-Sprite (das Original nimmt die
// nicht umgerechnete Zelle); -1 = (x, y).
TerrainResult RaiseTerrain(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                           int player, int x, int y, int cursorX = -1, int cursorY = -1);
// seg6:3a68 -> seg23:1907(x, y, player, var cost): Ecke (x, y) senken
TerrainResult LowerTerrain(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                           int player, int x, int y, int cursorX = -1, int cursorY = -1);

// seg6:3a68/3b7c: Umrechnung der Zelle unter der Maus auf die Hoehenecke nach der Blickrichtung (DS:007C):
// 0: (x, y), 1: (x - 1, y), 2: (x - 1, y - 1), 3: (x, y - 1)
void TerrainCellForView(int view, int& x, int& y);

// Das ganze Werkzeug wie seg6:3b7c (raise) bzw. seg6:3a68: Blickrichtung aus dem Spielstand, Zelle unter der Maus
TerrainResult TerrainTool(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                          bool raise, int player, int cursorX, int cursorY);

// seg23:069f (raise) bzw. seg23:1907 allein, ohne Geld, Bilanz und Hilfssprite des Werkzeugs - so rufen sie die
// Computerspieler (seg23:2c83 / 2b9b aus seg22). Liefert das Ergebnis (0 = ausgefuehrt), cost die Kosten.
int TerrainStep(save::MapFile& map, const data::GameData& gd, bool raise, int player, int x, int y, long& cost);

// seg16:09f6(x, y): Ecke (x, y) ist Land geworden (Hoehe 0 -> 1) - Inselnummer setzen, ggf. neue Insel oder Inseln
// vereinigen, Eckenzahl der Insel (+0x352) erhoehen. Liefert die Zahl der fehlenden Inseldatensaetze.
int IslandCornerRaised(save::MapFile& map, int x, int y);
// seg16:0d00(x, y): Ecke (x, y) ist Wasser geworden - Eckenzahl senken, ggf. Insel loeschen
int IslandCornerLowered(save::MapFile& map, int x, int y);

}
