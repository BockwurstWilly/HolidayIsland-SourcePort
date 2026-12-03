// Ton und Film des Meldungsfensters (TFernseher, seg10). Das Fenster selbst zeichnet ui/meldung.*; dieses Modul
// spielt Sprache (MediaPlayer2, dtWaveAudio) und Film (MediaPlayer1 in Panel1) und zeichnet Film und Sprecherin
// darueber.
//
// Ablauf im Original (nur fuer eine eben eingetroffene Meldung, DS:667D = 1; Blaettern oder Oeffnen von Hand spielt nichts):
//   seg10:0a54  neue Meldung gezeigt: Sprache nur mit DS:0066 und Eintrag in SOUNNAME.DAT != "kein":
//               SPRADEU<v+1>\<Name> oeffnen (v = Textvariante +0x10 mod 3), DS:662D = 1; Geraeusch 0x24.
//   seg10:1b3e  im Takt (100 ms), Zeit seit dem Oeffnen (GetTickCount, DS:6676):
//               ab 3 s Sprache spielen (seg21:2518 Mixer ab, seg21:24bc Wave-Lautstaerke = Sprache DS:6338);
//               waehrend sie laeuft, Sprecherin zufaellig (Mund Random(5), Augen Random(0x14) = 1 -> Random(3));
//               ist sie zu Ende (bzw. ohne Sprache nach 6 s): Film aus FILMNAME.DAT starten (seg10:01c5), nach
//               dessen Ende (bzw. ohne Film sofort) Film stoppen (034f) und Fenster schliessen (077a).
//   seg10:01c5  Film: Mixer ab, Panel1 bei (9,25) 332 x 256 (die Filme sind 335 x 257), unabhaengig von DS:0066.
//   seg10:034f  Film stoppen; war Sprache offen: schliessen, Mixer an, Wave-Lautstaerke = Geraeusche (seg21:2453).
//   Klick ins Fenster (15e6) oder auf die Titelleiste (1939) und Schliessen (077a): alles stoppen.
//   Tasten (26f6 -> 26b7): Film stoppen; die Sprache nur, wenn auch ein Film lief (Fehler des Originals, nachgebaut).
// Die Musik laeuft dabei weiter (kein Aufruf des MusikMediaPlayers in seg10).
//
// Sprecherin: die Zuege aus dem Spielzufall macht der Takt (Simulation::Tick, seg5:23e1 -> seg10:1b3e: Mund
// Random(5), Random(20) = 1 -> Augen Random(3) + 1), solange SaveGame::tvSpeaking gesetzt ist; das setzt
// FernseherSpeaking() vor jedem Takt. Gezeichnet wird aus SaveGame::tvMouth / tvEyes.
#pragma once
#include "player.h"
#include "../data/bmp.h"
#include "../save/savegame.h"
#include <memory>
#include <string>
#include <vector>

namespace video {

struct FernseherData {
    std::vector<std::string> films, speech;   // DATA\FILMNAME.DAT, DATA\SOUNNAME.DAT (je Meldungsart, 90 Zeilen)
    data::Atlas anim;                         // TVANIM.BMP: Mund 5 x (40 x 16) bei y 0, Augen 5 x (40 x 20) bei y 16
};
FernseherData LoadFernseherData();            // fehlende Dateien: leere Listen

struct Fernseher {
    bool active = false;          // DS:667D: Fenster von einer neuen Meldung geoeffnet
    bool speechOpen = false;      // DS:662D
    bool speechStarted = false;   // DS:667A
    int filmState = 0;            // DS:6672: 0 noch nicht, 1 gestartet, 2 gestoppt, 3 geblaettert
    bool filmRunning = false;     // DS:662C
    double t = 0;                 // Sekunden seit dem Oeffnen
    int variant = 0;
    std::string speechName, filmName;
    std::shared_ptr<const audio::Pcm> speech;
    Player film;
};

// seg10:0a54 nach dem Zeigen: Eintrag DS:6638 im Meldungsbuch (+0x10 Text * 3 + Variante, +0x12 Art)
void FernseherNewMessage(Fernseher& f, const FernseherData& d, const save::SaveGame& g);
// seg10:1b3e; true: Fenster jetzt schliessen (seg10:077a)
bool FernseherTick(Fernseher& f, double dt);
// DS:662D = 1, DS:667A = 1 und die Sprache noch nicht am Ende (Position != Laenge von MediaPlayer2)
bool FernseherSpeaking(const Fernseher& f);
// Klick ins Fenster/Titelleiste, Schliessen, Blaettern, Fenster verborgen: alles stoppen (seg10:15e6/1939/077a,
// FormHide seg10:29e2: laufenden Film stoppen, Mixer an, Geraeuschlautstaerke; main.cpp ruft es, sobald DS:0067 = 0)
void FernseherStop(Fernseher& f);
// Taste im Fenster (seg10:26b7)
void FernseherKey(Fernseher& f);
// Film (Panel1) und Sprecherin ueber das gezeichnete Fenster; left/top = linke obere Ecke des Formulars
void DrawFernseher(render::Framebuffer& fb, const Fernseher& f, const FernseherData& d, const save::SaveGame& g, int left, int top);

}
