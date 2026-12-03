// Plattformschicht: Fenster, Eingabe, Zeit, Bildausgabe. Einzige Stelle mit SDL-Aufrufen;
// der Rest des Programms sieht nur diese Schnittstelle.
#pragma once
#include "../render/framebuffer.h"
#include <string>

namespace platform {

struct Input {
    bool quit = false;
    bool left = false, right = false, up = false, down = false, fast = false;   // gehalten
    int  scalePressed = 0;            // 1..8, wenn in diesem Frame gedrueckt
    bool screenshotPressed = false;
    bool toggleEdgeScroll = false;
    int  rotatePressed = 0;           // +1 / -1 Blickrichtung weiterdrehen (Tasten E / Q)
    bool hasFocus = false;
    bool mouseInside = false;
    int  mouseX = 0, mouseY = 0;      // Fensterpixel
    int  dragDX = 0, dragDY = 0;      // Mausweg bei gehaltener Taste, Fensterpixel in diesem Frame
    bool dragging = false;            // rechte oder mittlere Maustaste gehalten: Karte ziehen
    bool leftDown = false;            // linke Maustaste gehalten
    bool leftPressed = false, leftReleased = false;   // Wechsel in diesem Frame
    bool rightPressed = false;        // rechte Maustaste in diesem Frame gedrueckt (Ausschnitt zentrieren, seg5:1984)
    bool rightReleased = false;       // rechte Maustaste in diesem Frame losgelassen (HauptbildMouseUp seg5:1b31)
    bool leftDouble = false;          // der Druck in diesem Frame ist der zweite eines Doppelklicks
    int  key = 0;                     // in diesem Frame gedrueckt: 27 Esc, 13 Enter, 37 Pfeil links, 39 Pfeil rechts
    // Letzte in diesem Frame gedrueckte Taste als virtueller Tastencode von Windows (wie ihn das Original in
    // FormKeyDown bekommt; mit Tastenwiederholung): 'A'..'Z', '0'..'9', 0x60..0x69 Ziffernblock, 8 Ruecktaste,
    // 0x2E Entf, 0x24 Pos1, 0x23 Ende, 0x25..0x28 Pfeile, 0x20 Leertaste, 13 Enter, 27 Esc, 0xDE/0xC0/0xBA/0xDB
    // fuer ae/oe/ue/ss der deutschen Tastatur. vkShift: Umschalttaste dabei gehalten.
    bool vkAlt = false;                   // Alt dazu (Alt+F4 in den FormKeyDown-Routinen)
    bool vkCtrl = false;                  // Strg dazu (Rollen um 6 statt 2, seg5:30ad)
    int  vk = 0;
    bool vkShift = false;
};

// renderDriver: SDL-Rendernamen mit Komma getrennt, leer = Vorgabe von SDL
bool Init(const char* title, bool windowed, bool vsync, const char* renderDriver, std::string& error, bool hidden = false);
void Shutdown();
void WindowPixels(int& w, int& h);
void Poll(Input& in);
// Puffer ganzzahlig `scale`-fach und ungefiltert zentriert ausgeben
void Present(const render::Framebuffer& fb, int scale);
double Seconds();                     // monotone Zeit
void SetTitle(const char* title);
void Minimize();                      // Fenster verkleinern (Application.Minimize, seg5:049e)
void ErrorBox(const char* title, const char* text);
// Modal question with OK / Abbrechen (texts UTF-8); true = OK
bool ConfirmBox(const char* title, const char* text);

}
