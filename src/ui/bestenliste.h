// Bestenliste (Formular Thighscoreform, seg9:1853..3183). Aus den Optionen ueber TOP (seg13:0175). Bild HIGHSCOR.BMP
// 640 x 300, mittig; Titel und Spalten aus TEXTE\HIGHSCOR.TXT, zehn Zeilen je Spielziel (Standardspiel und sechs
// Szenarien, Optionsfelder unten), Knoepfe "Loeschen" und "Schliessen". Die Eintraege stehen in SOUND\HIGHSCOR.WAV
// (0x1252 Bytes: Platz r, Ziel s bei r * 0x1D5 + s * 0x43: Name 21, Datum 21, Punkte Longint +0x2A, Geld 20 Bytes).
#pragma once
#include "font.h"
#include <string>
#include <vector>

namespace ui {

struct BestenData {
    data::Atlas back, button, buttonPressed, radio, radioPressed, close, closePressed;
    std::vector<std::string> texts;              // HIGHSCOR.TXT (0 Titel, 1 Schliessen, 2 Loeschen, 3 Spielziele, 4..10
                                                 // Szenarien und Standardspiel, 11..15 Spaltenkoepfe)
};

BestenData LoadBestenData();                     // wirft data::Error

struct Bestenliste {
    bool visible = false;
    int left = 0, top = 0;
    int goal = 0;                                // DS:6EE8: 0 Standardspiel, 1..6 Szenario
    int pressed = 0;                             // 1 Schliessfeld, 2 Schliessen, 3 Loeschen
    std::vector<uint8_t> table;                  // DS:6EE4, Inhalt von HIGHSCOR.WAV
};

// seg9:2579 / 2bf0: Tabelle lesen, Ziel = DS:006E (Spielziel des laufenden Spiels)
void OpenBestenliste(Bestenliste& b, int goal, int screenW, int screenH);

struct BestenEvents { bool mouseOver = false; bool closed = false; };
BestenEvents UpdateBestenliste(Bestenliste& b, int mx, int my, bool pressed, bool released, int key);
void DrawBestenliste(render::Framebuffer& fb, const Bestenliste& b, const BestenData& d, const Font& font);

}
