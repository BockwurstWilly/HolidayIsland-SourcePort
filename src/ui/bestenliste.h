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
    // Extended version (1997 EXE, seg14): UPGRADE\HIGHSCO2.BMP as background, 13 small option fields
    // (UPGRADE\STRAKN2.BMP / STRAKN2P.BMP), names of the scenarios 8..13 from UPGRADE\HIGHSCO2.TXT
    bool extended = false;
    data::Atlas radio2, radio2Pressed;
    std::vector<std::string> extNames;
};

BestenData LoadBestenData();                     // wirft data::Error

struct Bestenliste {
    bool visible = false;
    int left = 0, top = 0;
    int goal = 0;                                // DS:6EE8: 0 Standardspiel, 1..6 Szenario (1997 DS:7710: also 8..13)
    int pressed = 0;                             // 1 Schliessfeld, 2 Schliessen, 3 Loeschen
    std::vector<uint8_t> table;                  // DS:6EE4, Inhalt von HIGHSCOR.WAV
    // Extended version: UPGRADE\HIGHSCO2.WAV, same layout; slot k = goal 7 + k (8..13), slot 0 unused (seg14:1c83)
    std::vector<uint8_t> table2;
};

// seg9:2579 / 2bf0: Tabelle lesen, Ziel = DS:006E (Spielziel des laufenden Spiels)
void OpenBestenliste(Bestenliste& b, int goal, int screenW, int screenH);

struct BestenEvents { bool mouseOver = false; bool closed = false; };
BestenEvents UpdateBestenliste(Bestenliste& b, int mx, int my, bool pressed, bool released, int key);
// seg9:1bdf (1997 seg14:0495) after a goal is reached (seg2:0512): name, date, points and money text replace rank 10 of
// the goal, seg9:1853 / seg14:0109 sorts all goals and the table(s) are written. Reads the files first (the original
// keeps them in memory since program start).
void EnterHighscore(Bestenliste& b, int goal, const std::string& name, const std::string& date, int32_t score,
                    const std::string& money);
// Delphi 1 DateToStr(Date) with the short date format of WIN.INI [intl] (seg33:1142 / seg33:1808)
std::string HighscoreDate();
void DrawBestenliste(render::Framebuffer& fb, const Bestenliste& b, const BestenData& d, const Font& font);

}
