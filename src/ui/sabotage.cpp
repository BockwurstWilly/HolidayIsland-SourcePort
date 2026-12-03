#include "sabotage.h"
#include "../data/housedata.h"
#include "../data/files.h"
#include "../audio/audio.h"
#include <algorithm>
#include <cstdlib>

namespace ui {

namespace {

enum { WIN_W = 411, WIN_H = 217 };                                // seg6:34a2: DS:16BC x DS:16BE
struct Rect { int x1, y1, x2, y2; };
const Rect kRects[15] = {                                          // DS:16B8
    { 0, 0, 411, 217 }, { 16, 0, 411, 16 }, { 0, 0, 15, 15 }, { 115, 46, 240, 171 },
    { 244, 191, 320, 207 }, { 244, 191, 320, 207 }, { 325, 191, 401, 207 }, { 325, 191, 401, 207 },
    { 46, 26, 74, 42 }, { 46, 26, 74, 42 }, { 46, 190, 74, 206 }, { 46, 190, 74, 206 },
    { 11, 46, 110, 185 }, { 115, 172, 239, 186 }, { 245, 46, 399, 186 },
};
enum { R_TITLE = 1, R_CLOSEBOX = 2, R_PICTURE = 3, R_CLOSE = 4, R_SABOTAGE = 6, R_LIST = 12, R_NAME = 13, R_TEXT = 14 };
enum { ROW_H = 14 };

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
bool InRect(int k, int x, int y) { const Rect& r = kRects[k]; return x >= r.x1 && x <= r.x2 && y >= r.y1 && y <= r.y2; }
std::string Trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t a = 0; while (a < s.size() && s[a] == ' ') a++;
    return s.substr(a);
}

}

SabotageData LoadSabotageData() {
    SabotageData d;
    d.back = data::LoadBmp("SAMENU.BMP");
    d.buttonPressed = data::LoadBmp("SABUPR.BMP");
    d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    const std::vector<std::string> t = data::ReadTextLines("TEXTE\\SABOTEXT.TXT");   // seg10:3751: Schluessel, Wert
    if (t.size() > 5) { d.title = t[1]; d.close = t[3]; d.sabotage = t[5]; }
    const std::vector<std::string> s = data::ReadTextLines("TEXTE\\SABOTAGE.TXT");
    if (s.size() > 1) { d.appliesTo = s[0]; d.costLabel = s[1]; }
    for (size_t k = 0; k < 9 && 2 + k * 6 + 5 < s.size(); k++) {
        SabotageData::Kind kind;
        const size_t o = 2 + k * 6;
        kind.name = s[o]; kind.picture = Trim(s[o + 1]); kind.text = s[o + 2]; kind.target = s[o + 3];
        kind.cost = std::atol(s[o + 4].c_str());
        try { kind.image = data::LoadBmp(kind.picture); } catch (const data::Error&) {}
        d.kinds.push_back(std::move(kind));
    }
    return d;
}

void OpenSabotage(SabotageMenu& m, int screenW, int screenH, bool inside) {
    (void)screenH;
    m.visible = true;
    // Das Formular steht fest bei Left 300, Top 167 (TSabowin in HOLIDAY.EXE; FormShow seg6:34a2 setzt keine Lage). Mit
    // dem Hauptfenster am Schirmursprung liegt es genau dort und ragt bei 640 Pixeln Breite 71 Pixel ueber den rechten
    // Rand (Fensterlisten der Gleichschritt-Laeufe 34/35/37_60, G30); erst das Ziehen begrenzt auf den Schirm
    // (seg6:2ecc). Die fruehere Lage 220/106 war mit dem Hauptfenster bei 80/61 gemessen. In breiten Bildern nimmt der
    // Port waagerecht die gleiche Lage zur Mitte. inside (Schalter sabotage_im_bild): ganz ins Bild holen.
    m.left = (screenW - 640) / 2 + 300; m.top = 167;
    if (inside) { m.left = std::max(0, std::min(screenW - WIN_W, m.left)); m.top = std::max(0, std::min(screenH - WIN_H, m.top)); }
    m.pressed = 0;
    audio::Sound(audio::SND_AUF);                                  // FormShow seg6:35e5
}

void CloseSabotage(SabotageMenu& m) {
    if (m.visible) audio::Sound(audio::SND_ZU);                    // FormHide seg6:35f3
    m.visible = false; m.pressed = 0;
}

SabotageEvents UpdateSabotage(SabotageMenu& m, int mx, int my, bool pressed, bool released, bool leftDown, int key,
                              int screenW, int screenH) {
    SabotageEvents ev;
    if (!m.visible) return ev;
    const int x = mx - m.left, y = my - m.top;
    ev.mouseOver = InRect(0, x, y) || m.pressed != 0;
    if (key == 27) { m.visible = false; audio::Sound(audio::SND_ZU); ev.closed = true; return ev; }   // FormHide seg6:35f3
    if (pressed) {                                                 // seg6:2d67
        m.pressed = 0;
        if (InRect(R_CLOSEBOX, x, y)) { m.pressed = R_CLOSEBOX; audio::Sound(audio::SND_BUTTON_HI); }   // seg6:2da9
        else if (InRect(R_CLOSE, x, y)) { m.pressed = R_CLOSE; audio::Sound(audio::SND_BUTTON_HI); }   // seg6:2de2
        else if (InRect(R_SABOTAGE, x, y)) { m.pressed = R_SABOTAGE; audio::Sound(audio::SND_BUTTON_HI); }   // seg6:2e1b
        else if (InRect(R_TITLE, x, y)) { m.pressed = R_TITLE; m.grabX = x; m.grabY = y; }
        else if (InRect(R_LIST, x, y)) {
            const int row = (y - kRects[R_LIST].y1) / ROW_H;
            if (row < 9) m.kind = row;                             // DS:173A[row]
            audio::Sound(audio::SND_BUTTON_MI);                    // seg6:2ec3
        }
    }
    if (leftDown && m.pressed == R_TITLE) {                        // seg6:2ecc
        m.left = std::max(0, std::min(screenW - WIN_W, mx - m.grabX));
        m.top = std::max(0, std::min(screenH - WIN_H, my - m.grabY));
    }
    if (released && m.pressed) {                                   // seg6:2f4e
        const int k = m.pressed;
        m.pressed = 0;
        if (k != R_TITLE) audio::Sound(audio::SND_BUTTON_LO);      // seg6:2f7e/2fd8/3031
        if ((k == R_CLOSEBOX || k == R_CLOSE) && InRect(k, x, y)) { m.visible = false; audio::Sound(audio::SND_ZU); ev.closed = true; }
        if (k == R_SABOTAGE) { ev.target = true; if (InRect(k, x, y)) { m.visible = false; audio::Sound(audio::SND_ZU); } }   // DS:6056 = 0x15
    }
    return ev;
}

void DrawSabotage(render::Framebuffer& fb, const SabotageMenu& m, const SabotageData& d, const data::HouseTables& h,
                  const Font& font) {
    if (!m.visible) return;
    const int ox = m.left, oy = m.top;
    Blit(fb, d.back, 0, 0, WIN_W, WIN_H, ox, oy);
    if (m.pressed == R_CLOSEBOX) Blit(fb, d.closePressed, 0, 0, 16, 16, ox, oy);
    auto text = [&](int k, int dy, const std::string& s, int align, FontColor c) {
        const Rect& r = kRects[k];
        DrawTextBox(fb, font, ox + r.x1, oy + r.y1 + dy, r.x2 - r.x1, align, s, c);
    };
    text(R_TITLE, 0, d.title, 1, FONT_YELLOW);                     // seg6:3079
    for (int b : { R_CLOSE, R_SABOTAGE }) {                        // seg6:2b9f / 2c62
        const Rect& r = kRects[b];
        const std::string& s = b == R_CLOSE ? d.close : d.sabotage;
        if (m.pressed == b) {
            Blit(fb, d.buttonPressed, 0, 0, r.x2 - r.x1, r.y2 - r.y1, ox + r.x1, oy + r.y1);
            DrawTextBox(fb, font, ox + r.x1 + 3, oy + r.y1 + 2, r.x2 - r.x1, 1, s, FONT_BLACK);   // seg6:2b24
        } else {   // Malbuttonunpressed seg6:2c18: Rechteck aus DS:65C4 zurueck (seg6:33d0), Text seg6:2b9f
            DrawTextBox(fb, font, ox + r.x1 + 2, oy + r.y1 + 1, r.x2 - r.x1, 1, s, FONT_BLACK);
        }
    }
    const Rect& l = kRects[R_LIST];                                // Arten, gewaehlte rot
    for (size_t k = 0; k < d.kinds.size(); k++)
        DrawTextBox(fb, font, ox + l.x1, oy + l.y1 + (int)k * ROW_H, l.x2 - l.x1, 0, d.kinds[k].name,
                    (int)k == m.kind ? FONT_MESSAGE : FONT_BLACK);
    if (m.kind < 0 || m.kind >= (int)d.kinds.size()) return;
    const SabotageData::Kind& k = d.kinds[(size_t)m.kind];
    text(R_NAME, 0, k.name, 1, FONT_BLACK);
    const Rect& r = kRects[R_TEXT];
    text(R_TEXT, 0, k.text, 1, FONT_BLACK);
    const int bottom = r.y2;
    auto line = [&](int dy, const std::string& s) { DrawTextBox(fb, font, ox + r.x1, oy + bottom - dy, r.x2 - r.x1, 1, s, FONT_BLACK); };
    line(0x38, d.appliesTo);
    line(0x2a, k.target);
    line(0x1c, d.costLabel);
    const std::string currency = h.otherTexts.size() > 5 ? h.otherTexts[5] : std::string("DM");
    line(0x0e, data::FormatPrice(h, k.cost) + " " + currency);
    const Rect& p = kRects[R_PICTURE];
    if (k.image.w > 0) Blit(fb, k.image, 0, 0, p.x2 - p.x1, p.y2 - p.y1, ox + p.x1, oy + p.y1);
}

}
