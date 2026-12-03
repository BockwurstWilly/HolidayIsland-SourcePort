// Eingabefeld (Baustein seg25:1930, Zeichnen seg3:172f; seg25:19c0 reicht nur an die Grundklasse seg25:0116 weiter). Ein Text mit Hoechstlaenge; aktiv zeigt es eine
// Schreibmarke '|' und nimmt Tasten an (seg25:19d7). Text mittig, Hoehe 12 senkrecht mittig im Feld.
#pragma once
#include "font.h"
#include <string>

namespace ui {

struct TextInput {
    int x = 0, y = 0, w = 0, h = 0;        // Lage im Fenster
    std::string text;                      // Windows-1252
    int cursor = 0;                        // +0x111: Schreibmarke vor Zeichen `cursor` (0 = vor dem ersten)
    int maxLen = 8;                        // +0x112
    bool active = false;                   // +0x0F
    FontColor color = FONT_BLACK;          // +0x0B: Farbe inaktiv
    FontColor activeColor = FONT_MESSAGE;  // +0x0D: Farbe aktiv
};

enum class InputKey { None, Changed, Enter };
// seg25:19d7: nur wenn aktiv. vk = virtueller Tastencode (platform::Input::vk). Enter deaktiviert das Feld.
InputKey TextInputKey(TextInput& t, int vk, bool shift);
// seg25:1c1b: Klick ins Feld aktiviert es; ein Klick ausserhalb deaktiviert ein aktives Feld. true = geaendert.
bool TextInputClick(TextInput& t, int mx, int my);
void DrawTextInput(render::Framebuffer& fb, const Font& font, const TextInput& t, int ox, int oy);

}
