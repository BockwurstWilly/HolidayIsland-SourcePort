#include "dateimenue.h"
#include "../data/files.h"
#include "../data/housedata.h"
#include "../audio/audio.h"
#include "../fixes/fixes.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace ui {

namespace {

enum { WIN_W = 202, WIN_H = 210 };                                // seg9:12d9: DS:1816 + 1, DS:1818 + 1
// DS:1812: Rechtecke (x1, y1, x2, y2), Raender eingeschlossen (seg7:1517). Gerade Eintraege 8..0x13 sind die
// Bildlagen der Knoepfe, der folgende Eintrag die gleiche Flaeche zum Treffen.
struct Rect { int x1, y1, x2, y2; };
const Rect kRects[0x16] = {
    { 0, 0, 201, 209 }, { 0, 0, 15, 15 }, { 16, 0, 201, 15 }, { 97, 46, 192, 146 },
    { 130, 25, 157, 41 }, { 130, 25, 157, 41 }, { 130, 159, 157, 175 }, { 130, 159, 157, 175 },
    { 8, 49, 85, 67 }, { 8, 49, 85, 67 }, { 8, 71, 85, 89 }, { 8, 71, 85, 89 }, { 8, 90, 88, 108 },
    { 8, 114, 85, 132 }, { 8, 114, 85, 132 }, { 8, 136, 85, 154 }, { 8, 136, 85, 154 },
    { 8, 186, 85, 204 }, { 8, 186, 85, 204 }, { 106, 186, 183, 204 }, { 106, 186, 183, 204 }, { 0, 0, 184, 84 },
};
enum { R_CLOSE = 1, R_TITLE = 2, R_LOAD = 9, R_SAVE = 0xb, R_NEW = 0xe, R_QUIT = 0x10, R_CANCEL = 0x12, R_OK = 0x14 };
const int kPressOrder[8] = { R_CLOSE, R_CANCEL, R_OK, R_QUIT, R_LOAD, R_SAVE, R_NEW, R_TITLE };   // seg9:073c
// Liste (seg25:0316 bei seg9:13f1): x 97, y 46, 96 x 108, Zeilenhoehe 15 (7 sichtbar), schwarz, gewaehlt weiss
enum { L_X = 97, L_Y = 46, L_W = 96, L_H = 108, L_ROW = 15, L_ROWS = L_H / L_ROW };
// Rollpfeile (seg25:083b): 28 x 17 bei (130,25) und (130,159)
enum { A_X = 130, A_UP_Y = 25, A_DOWN_Y = 159, A_W = 28, A_H = 17 };

void Blit(render::Framebuffer& fb, const data::Atlas& a, int sx, int sy, int w, int h, int dx, int dy) {
    for (int y = 0; y < h; y++) {
        const int ty = dy + y, ay = sy + y;
        if (ty < 0 || ty >= fb.h || ay < 0 || ay >= a.h) continue;
        for (int x = 0; x < w; x++) {
            const int tx = dx + x, ax = sx + x;
            if (tx < 0 || tx >= fb.w || ax < 0 || ax >= a.w) continue;
            fb.px[(size_t)ty * fb.w + tx] = a.pal[a.idx[(size_t)ay * a.w + ax]];
        }
    }
}
bool InRect(int k, int x, int y) { const Rect& r = kRects[k]; return x >= r.x1 && x <= r.x2 && y >= r.y1 && y <= r.y2; }   // seg9:02da (seg7:0000)
bool InBox(int x, int y, int bx, int by, int w, int h) { return x >= bx && y >= by && x <= bx + w && y <= by + h; }   // seg25:006b
std::string Upper(std::string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 0x20); return s; }

std::filesystem::path MapsDir() { return std::filesystem::path(data::MapsDir()); }

// seg9:10e5: FindFirst/FindNext ueber MAPS\*.map, Name ohne die letzten vier Zeichen; seg9:0fff legt jeden Namen
// vorn in eine Kette (seg9:0fbd gibt sie frei, seg9:106f holt den n-ten Namen), die Liste zeigt die Dateien deshalb
// in umgekehrter Reihenfolge. Win16 liefert sie unter
// otvdm alphabetisch und in Grossbuchstaben (8.3-Namen); der Port bildet das nach. Hoechstens 100 Eintraege
// (Puffer 0x6400 Bytes zu 256).
std::vector<std::string> ReadDir() {
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(MapsDir(), ec)) {
        if (!e.is_regular_file(ec)) continue;
        std::string n = e.path().filename().string();
        if (n.size() < 4 || Upper(n.substr(n.size() - 4)) != ".MAP") continue;
        // Das Original (Win16, FindFirst) sieht nur 8.3-Namen: ein Spielstand mit laengerem Namen fehlt in seiner Liste
        // (am Original gemessen, 27.11.: ein Stand mit langem Namen erscheint weder im Dateimenue noch in der Ladeliste).
        // Der Port zeigt ihn (Schalter lange_dateinamen), in der Anzeige auf die Listenbreite gekuerzt.
        if (n.size() - 4 > 8 && !fixes::Enabled("lange_dateinamen")) continue;
        names.push_back(Upper(n.substr(0, n.size() - 4)));
    }
    std::sort(names.begin(), names.end());
    std::reverse(names.begin(), names.end());
    if (names.size() > 100) names.resize(100);
    return names;
}

// seg9:0d0f: 1..8 Zeichen, erstes ein Buchstabe, dann Buchstaben, Ziffern oder '_'
bool ValidName(const std::string& s) {
    if (s.empty() || s.size() > 8) return false;
    auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    if (!letter(s[0])) return false;
    for (size_t k = 1; k < s.size(); k++)
        if (!letter(s[k]) && !(s[k] >= '0' && s[k] <= '9') && s[k] != '_') return false;
    return true;
}

// FormHide seg9:1525: Eingabe leeren, Liste freigeben, Werkzeugleiste frei (seg3:29cc), Modus DS:6608 = 2, DS:6609/6610 = 0;
// im Port haengen Sperre und Spielhalt an visible, der Modus lebt in Dateimenue
void Close(Dateimenue& d, DateimenueEvents& ev) { d.visible = false; d.pressed = 0; d.arrow = 0; ev.closed = true; }

// seg9:0f27 Laden: nur mit gewaehlter Zeile; danach schliesst das Fenster (seg30:201c)
void Load(Dateimenue& d, DateimenueEvents& ev) {
    if (d.sel <= 0 || d.sel > (int)d.files.size()) return;
    ev.load = data::SaveGamePath(d.files[(size_t)d.sel - 1]);
    Close(d, ev);
}

// seg9:0e03 Speichern: das erste Mal nur das Eingabefeld aktivieren, sonst Namen pruefen und schreiben (seg10:2bae)
void Save(Dateimenue& d, const save::SaveGame& g, DateimenueEvents& ev) {
    if (!d.name.active) { d.name.active = true; return; }
    if (!ValidName(d.name.text)) { ev.message = "Dateiname ung\xfcltig"; return; }
    if (!WriteSaveGame(g, d.name.text)) ev.message = "Fehler!!";   // seg9:1066
    d.files = ReadDir();                                           // seg9:1175: neu einlesen, oberste Zeile 1
    d.first = 1;
}

}

std::vector<std::string> ListSaveGames() { return ReadDir(); }

bool WriteSaveGame(const save::SaveGame& g, const std::string& name) {
    const save::Bytes bytes = g.Serialize();
    const std::filesystem::path p = MapsDir() / (name + ".map");
    FILE* f = _wfopen(p.wstring().c_str(), L"wb");
    const bool ok = f && fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (f) fclose(f);
    return ok;
}

DateiData LoadDateiData() {
    DateiData d;
    d.back = data::LoadBmp("DATWIN1C.BMP");
    d.close = data::LoadBmp("CLOSE.BMP"); d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    d.buttonPressed = data::LoadBmp("DATB1PR.BMP");
    d.list = data::LoadBmp("DATLISTE.BMP");
    d.up = data::LoadBmp("DATUP.BMP"); d.upPressed = data::LoadBmp("DATUPPR.BMP");
    d.down = data::LoadBmp("DATDOW.BMP"); d.downPressed = data::LoadBmp("DATDOWPR.BMP");
    // SONSTIGE.TXT: Kopfzeile, Waehrungsfaktor, dann Paare aus Schluessel und Text (DS:734E, 256 Bytes je Text)
    const std::vector<std::string> s = data::ReadTextLines("TEXTE\\SONSTIGE.TXT");
    auto text = [&](size_t k) { const size_t i = 3 + 2 * k; return i < s.size() ? s[i] : std::string(); };
    d.ok = text(3); d.cancel = text(4); d.title = text(6);
    d.load = text(7); d.save = text(8); d.newGame = text(9); d.quit = text(10);
    return d;
}

void OpenDateimenue(Dateimenue& d, int screenW, int screenH) {
    (void)screenH;
    d.visible = true;
    // Das Formular steht in HOLIDAY.EXE fest bei Left 305, Top 139; mit dem Hauptfenster am Schirmursprung zeigt das
    // Original es genau dort (Fensterlisten der Gleichschritt-Laeufe 45-47_60, G30). Die fruehere Lage 225/78 war mit dem
    // Hauptfenster bei 80/61 gemessen. In breiten Bildern nimmt der Port waagerecht die gleiche Lage zur Mitte.
    d.left = (screenW - 640) / 2 + 305; d.top = 139;
    d.pressed = 0; d.arrow = 0;
    d.files = ReadDir();                                           // seg9:1175
    d.sel = 0; d.first = 1;                                        // seg25:0316
    d.name = TextInput();                                          // seg9:148f: x 8, y 90, 79 x 19, 8 Zeichen, leer
    d.name.x = 8; d.name.y = 0x5a; d.name.w = 0x4f; d.name.h = 0x13; d.name.maxLen = 8;
    d.name.color = FONT_BLACK; d.name.activeColor = FONT_MESSAGE;
}

DateimenueEvents UpdateDateimenue(Dateimenue& d, const save::SaveGame& g, int mx, int my, bool pressed, bool released,
                                  bool leftDown, bool doubleClick, int vk, bool shift, int screenW, int screenH) {
    DateimenueEvents ev;
    if (!d.visible) return ev;
    const int x = mx - d.left, y = my - d.top;
    ev.mouseOver = InRect(0, x, y) || d.pressed != 0;
    const int n = (int)d.files.size();

    // Tasten (seg9:1572): zuerst das aktive Eingabefeld (Enter dort = Speichern, seg9:02c8)
    if (vk) {
        const InputKey k = TextInputKey(d.name, vk, shift);
        if (k == InputKey::Enter) { d.name.active = true; Save(d, g, ev); d.name.active = false; }
        else if (k == InputKey::None) {
            if (vk == 27 || vk == ' ') { Close(d, ev); return ev; }
            if (vk == 13) d.name.active = true;
            else if (vk == 'L') { Load(d, ev); if (!d.visible) return ev; }
            else if (vk == 'S') Save(d, g, ev);
            else if (vk == 'Q') { Close(d, ev); ev.quit = true; return ev; }
            else if (vk == 'N') { Close(d, ev); ev.newGame = true; return ev; }
            else if (vk == 0x26 && d.sel > 1) { d.sel--; if (d.sel < d.first) d.first--; }
            else if (vk == 0x28 && d.sel < n) { d.sel++; if (d.first + L_ROWS <= d.sel) d.first++; }
        }
    }

    if (pressed) {                                                 // seg9:073c
        for (int k : kPressOrder)
            if (InRect(k, x, y)) {
                d.pressed = k;
                if (k == R_TITLE) { d.grabX = x; d.grabY = y; }
                else audio::Sound(audio::SND_BUTTON_HI);           // seg9:0779..08cf
                break;
            }
        // Liste (seg9:0192 -> seg25:0431), sonst Eingabefeld (seg25:1c1b), sonst Rollpfeile (seg25:0958)
        bool handled = false;
        if (InBox(x, y, L_X, L_Y, L_W, L_H)) {
            const int row = (y - L_Y) / L_ROW + d.first;
            if (doubleClick) {
                if (row == d.sel) { Load(d, ev); if (!d.visible) return ev; }
            } else {
                const int s = row > n ? 0 : row;
                if (s != d.sel) {
                    d.sel = s; handled = true;
                    if (s > 0) d.name.text = d.files[(size_t)s - 1];   // Name ins Eingabefeld, Marke bleibt
                }
            }
        }
        if (!handled) handled = TextInputClick(d.name, x, y);
        if (!handled) {
            if (InBox(x, y, A_X, A_DOWN_Y, A_W, A_H)) d.arrow = 2;
            else if (InBox(x, y, A_X, A_UP_Y, A_W, A_H)) d.arrow = 1;
        }
    }
    if (leftDown && d.pressed == R_TITLE) {                        // seg9:09ca: Fenster ziehen, im Bild halten
        d.left = std::max(0, std::min(screenW - WIN_W, mx - d.grabX));
        d.top = std::max(0, std::min(screenH - WIN_H, my - d.grabY));
    }
    if (released) {                                                // seg9:0a4c
        const int k = d.pressed;
        d.pressed = 0;
        if (k != 0 && k != R_TITLE) audio::Sound(audio::SND_BUTTON_LO);   // seg9:0a7c..0c41
        if (k != 0 && k != R_TITLE && InRect(k, x, y)) {
            switch (k) {
            case R_CLOSE: case R_CANCEL: case R_OK: Close(d, ev); return ev;
            case R_QUIT: Close(d, ev); ev.quit = true; return ev;
            case R_LOAD: d.mode = 0; Load(d, ev); if (!d.visible) return ev; break;
            case R_SAVE: d.mode = 1; Save(d, g, ev); break;
            case R_NEW: Close(d, ev); ev.newGame = true; return ev;
            }
        }
        const int a = d.arrow;
        d.arrow = 0;
        if (a == 2 && InBox(x, y, A_X, A_DOWN_Y, A_W, A_H) && n - L_ROWS >= d.first) d.first++;   // seg9:0286
        if (a == 1 && InBox(x, y, A_X, A_UP_Y, A_W, A_H) && d.first > 1) d.first--;              // seg9:0244
    }
    return ev;
}

void DrawDateimenue(render::Framebuffer& fb, const Dateimenue& d, const DateiData& data, const Font& font) {
    if (!d.visible) return;
    const int ox = d.left, oy = d.top;
    Blit(fb, data.back, 0, 0, WIN_W, WIN_H, ox, oy);
    if (d.pressed == R_CLOSE) Blit(fb, data.closePressed, 0, 0, 16, 16, ox, oy);
    const Rect& t = kRects[R_TITLE];                               // seg9:11f2: Titel gelb, mittig
    DrawTextBox(fb, font, ox + t.x1, oy + t.y1 + 1, t.x2 - t.x1, 1, data.title, FONT_YELLOW);
    struct B { int img; const std::string* text; };
    const B buttons[6] = { { 8, &data.load }, { 10, &data.save }, { 13, &data.newGame }, { 15, &data.quit },
                           { 0x13, &data.ok }, { 0x11, &data.cancel } };
    for (const B& b : buttons) {
        const Rect& r = kRects[b.img];
        if (d.pressed == b.img + 1) {                              // seg9:05a4: DATB1PR, Text um (1,1) versetzt
            Blit(fb, data.buttonPressed, 0, 0, r.x2 - r.x1 + 1, r.y2 - r.y1 + 1, ox + r.x1, oy + r.y1);
            DrawTextBox(fb, font, ox + r.x1 + 3, oy + r.y1 + 2, r.x2 - r.x1, 1, *b.text, FONT_BLACK);   // seg9:03e5
        } else {   // seg9:04d9: Rechteck n aus DS:6604 zurueck (seg9:0327), Text des Knopfs (seg9:0460)
            DrawTextBox(fb, font, ox + r.x1 + 2, oy + r.y1 + 1, r.x2 - r.x1, 1, *b.text, FONT_BLACK);
        }
    }
    // Liste (seg3:1838): Grundbild (seg25:04ed), dann die sichtbaren Zeilen mittig
    Blit(fb, data.list, 0, 0, L_W, L_H, ox + L_X, oy + L_Y);
    const int last = std::min((int)d.files.size(), d.first + L_ROWS - 1);
    for (int r = d.first; r <= last; r++)
        DrawTextBox(fb, font, ox + L_X, oy + L_Y + (r - d.first) * L_ROW, L_W, 1, FitText(font, d.files[(size_t)r - 1], L_W),
                    r == d.sel ? FONT_WHITE : FONT_BLACK);
    Blit(fb, d.arrow == 1 ? data.upPressed : data.up, 0, 0, A_W, A_H, ox + A_X, oy + A_UP_Y);
    Blit(fb, d.arrow == 2 ? data.downPressed : data.down, 0, 0, A_W, A_H, ox + A_X, oy + A_DOWN_Y);
    DrawTextInput(fb, font, d.name, ox, oy);
}

}
