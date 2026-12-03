#include "meldung.h"
#include "../data/files.h"
#include "../audio/audio.h"
#include <algorithm>

namespace ui {

namespace {

enum { WIN_W = 0x160, TITLE_H = 0x10, IMG_H = 0x13f };          // seg10:12e9: Formular 352 x 335, Bild ab y 16
enum : uint16_t { DS_PAUSE = 0x0067, DS_INDEX = 0x6638, DS_LAST = 0x6664, DS_SHOW_PLACE = 0x662e,
                  DS_LOG = 0x663a, DS_NAMES = 0x0902 };
enum { REC = 0x11c };
// DS:1A52: Rechtecke (x1, y1, x2, y2) im Bild (1..4) bzw. in der Titelleiste (5, 6)
struct Rect { int x1, y1, x2, y2; };
const Rect kRects[7] = { { 0, 0, 352, 319 }, { 107, 278, 139, 310 }, { 143, 278, 175, 310 }, { 179, 278, 211, 310 },
                         { 215, 278, 247, 310 }, { 0, 0, 16, 16 }, { 16, 0, 352, 16 } };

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
bool InRect(int k, int x, int y) { const Rect& r = kRects[k]; return x >= r.x1 && x <= r.x2 && y >= r.y1 && y <= r.y2; }   // seg7:1517, Rechtecke DS:1A52 (seg10:1599)

int16_t I16(const save::Bytes& b, size_t o) { return o + 1 < b.size() ? (int16_t)(b[o] | b[o + 1] << 8) : 0; }
int32_t I32(const save::Bytes& b, size_t o) {
    return o + 3 < b.size() ? (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24) : 0;
}
void W16(save::Bytes& b, size_t o, int v) { if (o + 1 < b.size()) { b[o] = (uint8_t)v; b[o + 1] = (uint8_t)(v >> 8); } }

int Index(const save::SaveGame& g) { return std::max(0, std::min(0x19, (int)I16(g.Ds(DS_INDEX), 0))); }

std::string Name(const save::SaveGame& g, int player) {                // Pascal-String DS:0902 + Spieler * 256
    const save::Bytes& n = g.Ds(DS_NAMES);
    const size_t o = (size_t)player * 256;
    if (player < 0 || o >= n.size()) return std::string();
    const size_t len = std::min<size_t>(n[o], n.size() - o - 1);
    return std::string(n.begin() + (long)o + 1, n.begin() + (long)(o + 1 + len));
}

// DATA\FILENAME.DAT: 8.3-Namen mit Leerzeichen bis zum Punkt ("Geld    .bmp"). Win16 kuerzt sie wie DOS; unter
// otvdm schlaegt das Laden fehl, das Fenster erscheint nie und das Spiel bleibt angehalten. Der Port kuerzt wie DOS.
std::string PictureFile(std::string s) {
    s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
    return s;
}

void Close(save::SaveGame& g, Meldung& m, MeldungEvents& ev) {         // seg10:077a
    g.Ds(DS_PAUSE)[0] = 0;
    m.pressed = 0;
    ev.closed = true;
}

void Step(save::SaveGame& g, int dir) {                                // Knoepfe 2/3, Pfeiltasten (seg10:1794/26f6)
    const int last = I16(g.Ds(DS_LAST), 0);
    int k = I16(g.Ds(DS_INDEX), 0) + dir;
    k = dir < 0 ? std::max(0, k) : std::min(last, k);
    W16(g.Ds(DS_INDEX), 0, k);
}

void TogglePlace(save::SaveGame& g, MeldungEvents& ev) {               // Knopf 1, Enter: Ort der Meldung / zurueck
    save::Bytes& flag = g.Ds(DS_SHOW_PLACE);
    const save::Bytes& log = g.Ptr(DS_LOG);
    const size_t o = (size_t)Index(g) * REC;
    if (flag[0] == 1) { flag[0] = 0; ev.jumpBack = true; }             // seg1:0787 mit +0x118/+0x11A (Ausschnitt DS:5530)
    else { flag[0] = 1; ev.jump = true; ev.jumpI = I16(log, o + 0x114); ev.jumpJ = I16(log, o + 0x116); }
}

}

MeldungData LoadMeldungData() {
    MeldungData d;
    d.back = data::LoadBmp("TVBILD.BMP"); d.title = data::LoadBmp("TVLEIS.BMP");
    d.buttons = data::LoadBmp("TVKNOPF.BMP"); d.anim = data::LoadBmp("TVANIM.BMP");
    d.close = data::LoadBmp("CLOSE.BMP"); d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    const std::vector<std::string> t = data::ReadTextLines("TEXTE\\NACHRICH.TXT");   // seg10:1ffd
    if (!t.empty()) d.caption = t[0].substr(0, 30);
    for (size_t k = 1; k < t.size() && d.texts.size() < 90 * 3; k++) d.texts.push_back(t[k]);
    for (const std::string& s : data::ReadTextLines("DATA\\FILENAME.DAT")) d.pictures.push_back(s.substr(0, 12));
    return d;
}

bool MeldungOpen(const save::SaveGame& g) { return g.U8(DS_PAUSE) == 1; }

std::string MeldungText(const MeldungData& d, const save::SaveGame& g, const data::HouseTables& h, int k) {
    const save::Bytes& log = g.Ptr(DS_LOG);
    const size_t o = (size_t)k * REC;
    const int line = I16(log, o + 0x10);                              // Meldung * 3 + Variante
    if (line < 0 || line >= (int)d.texts.size()) return std::string();
    const std::string s = " " + d.texts[(size_t)line];                // Pascal: Zeichen ab Index 1
    auto at = [&](size_t i) { return i < s.size() ? s[i] : '*'; };
    const std::string currency = h.otherTexts.size() > 5 ? h.otherTexts[5] : std::string("DM");   // DS:7352
    std::string out;
    size_t i = 1;
    do {
        const char c = at(i);
        if (c == '&' || c == '}') {                                    // Name bzw. Betrag; das Zeichen danach faellt weg
            i++;
            const char n = at(i);
            if (n == '1' || n == '2') {
                if (c == '&') out += Name(g, I16(log, o + (n == '1' ? 4 : 6)));
                else out += data::FormatPrice(h, I32(log, o + (n == '1' ? 8 : 0xc)));
                i++;
            }
            out += ' ';
        } else if (c == '$') {
            i++;
            out += currency + " ";
        } else {
            out += c;
        }
        i++;
    } while (at(i) != '*');
    return out;
}

MeldungEvents UpdateMeldung(Meldung& m, save::SaveGame& g, int mx, int my, bool pressed, bool released, bool leftDown,
                            int key, int vk, int screenW, int screenH) {
    MeldungEvents ev;
    if (!MeldungOpen(g)) { m.pressed = 0; return ev; }
    const int x = mx - m.left, y = my - m.top;                         // Titelleiste: y 0..15, Bild ab y 16
    ev.mouseOver = (x >= 0 && y >= 0 && x < WIN_W && y < TITLE_H + IMG_H) || m.pressed != 0;

    if (key == 27 || vk == 0x20) { Close(g, m, ev); return ev; }      // seg10:26f6
    if (key == 37) { Step(g, -1); audio::Sound(audio::SND_BUTTON_MI); }   // seg10:2754
    if (key == 39) { Step(g, +1); audio::Sound(audio::SND_BUTTON_MI); }   // seg10:278f
    if (key == 13) { TogglePlace(g, ev); audio::Sound(audio::SND_BUTTON_MI); }   // seg10:27f5/2847

    if (pressed) {
        if (InRect(5, x, y)) m.pressed = 5;                            // seg10:1939
        else if (InRect(6, x, y)) { m.pressed = 6; m.grabX = x; m.grabY = y; }   // tvleiimageMouseDown seg10:288f: Hoehe 16
        else for (int k = 1; k <= 4; k++) if (InRect(k, x, y - TITLE_H)) { m.pressed = k; audio::Sound(audio::SND_BUTTON_HI); }   // seg10:15e6, Ton seg10:16ac/1700/1732/1786
    }
    if (leftDown && m.pressed == 6) {                                  // tvleiimageMouseMove seg10:2955 (Loslassen seg10:2922)
        m.left = std::max(0, std::min(screenW - WIN_W, mx - m.grabX));
        m.top = std::max(0, std::min(screenH - TITLE_H, my - m.grabY));
    }
    if (released && m.pressed) {
        const int k = m.pressed;
        m.pressed = 0;
        if (k == 5 && InRect(5, x, y)) { Close(g, m, ev); return ev; }   // seg10:1a4b
        if (k >= 1 && k <= 4 && InRect(k, x, y - TITLE_H)) {           // seg10:1794
            audio::Sound(audio::SND_BUTTON_LO);                        // seg10:17db/1827/189d/18e8/1911, nur auf dem Knopf
            if (k == 2) Step(g, -1);
            if (k == 3) Step(g, +1);
            if (k == 1) TogglePlace(g, ev);
            if (k == 4) { Close(g, m, ev); return ev; }
        }
    }
    return ev;
}

void DrawMeldung(render::Framebuffer& fb, Meldung& m, const MeldungData& d, const save::SaveGame& g,
                 const data::HouseTables& h, const Font& font, int screenW, int screenH) {
    if (!MeldungOpen(g)) return;
    if (m.left < 0) { m.left = (screenW - WIN_W) / 2; m.top = (screenH - 0x14e) / 2; }   // seg10:1ffd: (Breite - 352) / 2
    const int k = Index(g);
    const save::Bytes& log = g.Ptr(DS_LOG);
    const size_t o = (size_t)k * REC;
    const int text = I16(log, o + 0x12);
    if (m.pictureFor != text) {                                        // seg10:087f: Bild nach FILENAME.DAT
        m.pictureFor = text;
        m.picture = data::Atlas();
        if (text >= 0 && text < (int)d.pictures.size()) {
            try { m.picture = data::LoadBmp(PictureFile(d.pictures[(size_t)text])); } catch (const data::Error&) {}
        }
    }
    const int ox = m.left, oy = m.top, iy = oy + TITLE_H;
    // Titelleiste (seg10:12e9 / 1a4b): TVLEIS, "Nachrichten" weiss mittig ueber 336 Pixel, Schliessfeld gedrueckt
    Blit(fb, d.title, 0, 0, WIN_W, TITLE_H, ox, oy);
    if (m.pressed == 5) Blit(fb, d.closePressed, 0, 0, 16, 16, ox, oy);
    DrawTextBox(fb, font, ox, oy, 336, 1, d.caption, FONT_WHITE);
    if (m.pressed == 6) return;                                        // beim Ziehen nur die Titelleiste (seg10:28f7)
    // Bild (seg10:087f)
    Blit(fb, d.back, 0, 0, WIN_W, IMG_H, ox, iy);
    if (m.picture.w > 0) Blit(fb, m.picture, 0, 0, 125, 125, ox + 0x36, iy + 0x48);
    if (g.U8(DS_SHOW_PLACE) == 1) Blit(fb, d.buttons, 0, 0, 32, 32, ox + kRects[1].x1, iy + kRects[1].y1);
    // Sprecherin (seg10:1b3e ohne Ton: Bild 0 fuer Mund und Augen)
    Blit(fb, d.anim, 0, 0, 40, 16, ox + 0xf2, iy + 0x75);
    Blit(fb, d.anim, 0, 16, 40, 20, ox + 0xf3, iy + 0x5b);
    if (m.pressed >= 2 && m.pressed <= 4)                              // seg10:15e6: TVKNOPF ab x 36 je Knopf
        Blit(fb, d.buttons, 36 * (m.pressed - 1), 0, 32, 32, ox + kRects[m.pressed].x1, iy + kRects[m.pressed].y1);
    // Datum (+0x14) schwarz und Text weiss, beide mittig
    std::string date;
    if (o + 0x14 < log.size()) {
        const size_t len = std::min<size_t>(log[o + 0x14], log.size() - o - 0x15);
        date.assign(log.begin() + (long)(o + 0x15), log.begin() + (long)(o + 0x15 + len));
    }
    DrawTextBox(fb, font, ox + 0xc0, iy + 0x26, 0x87, 1, date, FONT_BLACK);
    DrawTextBox(fb, font, ox + 0x18, iy + 0xd6, 0x131, 1, MeldungText(d, g, h, k), FONT_WHITE);
}

}
