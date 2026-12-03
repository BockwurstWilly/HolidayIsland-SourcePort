// Spielende und Programmende (TSchlussform, seg14).
//   seg14:1016  Spielende (seg2:0512, Ziel erreicht oder verloren): Hintergrundmusik aus (seg4:38c5, DS:005B = 0,
//               gemerkt in +F8A), Meldungsfenster zu, Rahmen SCHLRAHM.BMP (442 x 330, mittig) mit Panel1 bei (5,5)
//               432 x 320. Gewonnen (DS:0071 und nicht DS:006F geschummelt): MUSIK\gewonn.mid und der Film des Ziels
//               DS:006E (0 ABrente, 1 ABgeld, 2 ABleute, 3 ABking, 4 ABluxus, 5 ABsurfer, 6 ABoeko); sonst pleite.mid und
//               ABPleite.avi. Musik und Film starten zugleich (Mixer ab).
//   seg14:187f  Timer 1000 ms: Film zu Ende -> 17ad; Musik zu Ende -> endeloop.mid (wieder und wieder).
//   seg14:17ad  Film zu Ende, Taste oder Klick: Schlussbild SCHLUSS.BMP (432 x 320) mit Texten und Knoepfen
//               (seg14:1340); die Musik laeuft weiter. Mixer an.
//   seg14:0180  Weiterspielen: Schlussform zu (Musik aus), Hintergrundmusik wieder an, wenn sie an war (seg4:3850).
//   seg14:0201  Neues Spiel (seg3:25dc). seg14:01df/0218 Beenden: ABEnde.avi und Programmende. seg14:01b3 Bestenliste.
//   seg14:0f52 -> 0e68  Beenden-Rueckfrage OK: ABEnde.avi im Rahmen, Hintergrundmusik laeuft weiter; nach dem Film
//               (oder Taste/Klick) Programmende (Halt).
// Lagen aus seg14:09a5: Knoepfe 90 x 22 bei x 15/119/223/327, y 294 (SCHLKN/SCHLKNPR); Texte (seg25:02a2) bei y 0
// (gelb, mittig ueber 416 ab x 16), 32, 74, 116, 158, 200 (je 400 breit ab x 32), 242 und 268 (ab x 16).
// Vorlaeufig: welche Zeile aus SCHLUSS.TXT in welches Textfeld kommt (seg14:1340), ist aus der Reihenfolge der Datei
// abgeleitet; Vermoegen, Urlauber und Punkte (Zeilen 22..28) zeigt der Port noch nicht. Nicht am Original verglichen.
#pragma once
#include "player.h"
#include "../data/bmp.h"
#include "../save/savegame.h"
#include "../ui/font.h"
#include <string>
#include <vector>

namespace video {

struct SchlussData {
    data::Atlas frame, picture, button, buttonPressed;
    std::vector<std::string> texts;   // TEXTE\SCHLUSS.TXT (extended version: UPGRADE\SCHLUSS.TXT)
    bool extended = false;            // data::Extended(): 14 instead of 8 lines per goal block
};
SchlussData LoadSchlussData();         // fehlende Dateien: leer

struct Schluss {
    enum Mode { NONE, END_FILM, PICTURE, QUIT_FILM } mode = NONE;
    Player film;
    bool musicWasOn = false;           // +F8A
    bool won = false, cheated = false, highscore = false;
    int goal = 0;
    double timer = 0;
    bool musicRunning = false;         // +F8D
    bool loopMusic = false;            // endeloop.mid laeuft
    int pressed = -1;                  // gedrueckter Knopf 0..3
};

// seg14:1016; setzt DS:005B = 0 (Hintergrundmusik aus)
void StartSpielende(Schluss& s, save::SaveGame& g);
// seg14:0e68 (Beenden)
void StartAbschluss(Schluss& s);

struct SchlussEvents { bool continueGame = false, newGame = false, quit = false, highscore = false; };
// mx/my: Bildpuffer; screenW/H fuer die Lage (mittig). quit: Programm beenden (nach ABEnde).
SchlussEvents UpdateSchluss(Schluss& s, save::SaveGame& g, double dt, int mx, int my, bool pressed, bool released,
                            bool anyKey, int screenW, int screenH);
void DrawSchluss(render::Framebuffer& fb, const Schluss& s, const SchlussData& d, const ui::Font& font);

}
