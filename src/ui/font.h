// Schrift des Originals: FONT.BMP (Zeichenzellen 12 x 14, eine Zeile je Farbe),
// FONTDAT1.DAT (Zeichencode -> Zelle), FONTDAT2.DAT (Zeichencode -> Breite). Texte sind Windows-1252.
#pragma once
#include "../data/bmp.h"
#include "../render/framebuffer.h"
#include <string>

namespace ui {

// Zeile in FONT.BMP. Zeile 0 ist die Maske; 1..8 sind die acht Spielerfarben in der Reihenfolge der Farbwahl.
enum FontColor { FONT_YELLOW = 1, FONT_ORANGE = 2, FONT_RED = 3, FONT_PURPLE = 4, FONT_PINK = 5,
                 FONT_CYAN = 6, FONT_BLUE = 7, FONT_GREEN = 8, FONT_BLACK = 9, FONT_WHITE = 10,
                 FONT_MESSAGE = 11 };   // Zeile 11: Meldungen in der Infoleiste (seg7:22de)

struct Font {
    enum { CELL_W = 12, CELL_H = 14 };
    data::Atlas bmp;
    int cell[256] = {};
    int width[256] = {};
};

Font LoadFont();                                   // wirft data::Error
int TextWidth(const Font& f, const std::string& text);
// Text so weit gekuerzt, dass er in w Pixel passt. Das Original kennt nur 8.3-Namen, die immer in die Listen von
// Dateimenue und Ladeliste passen; der Port laesst lange Dateinamen zu und schneidet sie nur in der Anzeige ab.
std::string FitText(const Font& f, std::string text, int w);
// (x, y) = linke obere Ecke. Gezeichnet wird, wo die Maskenzeile (Zeile 0) Index 0 hat.
void DrawText(render::Framebuffer& fb, const Font& f, int x, int y, const std::string& text, FontColor color);

// Textausgabe des Originals (seg7:23d3): Zeilenumbruch an Leerzeichen innerhalb `width`, Zeilenhoehe 14,
// align 0 = links, 1 = mittig, 2 = rechts. Die Breitenrechnung ist bewusst die des Originals
// (z. B. zaehlt nach einem Umbruch das Leerzeichen zur Breite der neuen Zeile).
void DrawTextBox(render::Framebuffer& fb, const Font& f, int x, int y, int width, int align, const std::string& text, FontColor color);

}
