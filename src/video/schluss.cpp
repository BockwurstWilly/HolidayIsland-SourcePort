#include "schluss.h"
#include "../audio/audio.h"
#include "../data/files.h"
#include "../data/housedata.h"
#include <algorithm>

namespace video {

namespace {

enum { FRAME_W = 442, FRAME_H = 330, PANEL_X = 5, PANEL_Y = 5, PIC_W = 432, PIC_H = 320 };
enum { BTN_Y = 294, BTN_W = 90, BTN_H = 22 };
const int kBtnX[4] = { 15, 119, 223, 327 };      // Weiterspielen, High-Score, Beenden, Neues Spiel (SCHLUSS.TXT 29..32)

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

bool ButtonVisible(const Schluss& s, int k) { return k != 1 || (s.won && s.highscore); }

void CloseMusic(Schluss& s) {                     // seg14:1593: MusikPlayer Stop, Close
    if (s.musicRunning && audio::GetBackend()) audio::GetBackend()->MusicStop();
    s.musicRunning = false;
    audio::SetSpecialMusic(false);
}

}  // namespace

SchlussData LoadSchlussData() {
    SchlussData d;
    try { d.frame = data::LoadBmp("SCHLRAHM.BMP"); } catch (const data::Error&) {}
    try { d.picture = data::LoadBmp("SCHLUSS.BMP"); } catch (const data::Error&) {}
    try { d.button = data::LoadBmp("SCHLKN.BMP"); d.buttonPressed = data::LoadBmp("SCHLKNPR.BMP"); } catch (const data::Error&) {}
    // seg14:0288 (Zeilen ueberspringen seg14:023a); the 1997 EXE (seg15:0294) reads UPGRADE\SCHLUSS.TXT, which has
    // 6 more lines in each goal block (won / lost) for the scenarios 8..13
    d.extended = data::Extended();
    try { d.texts = data::ReadTextLines(d.extended ? "UPGRADE\\SCHLUSS.TXT" : "TEXTE\\SCHLUSS.TXT"); } catch (const data::Error&) {}
    return d;
}

void StartSpielende(Schluss& s, save::SaveGame& g) {
    s = Schluss();
    s.musicWasOn = g.U8(0x005b) != 0;                                // +F8A
    audio::MusicStopAll();                                           // seg4:38c5
    g.Ds(0x005b)[0] = 0;
    s.won = g.U8(0x0071) != 0 && g.U8(0x006f) == 0;
    s.cheated = g.U8(0x006f) != 0;
    s.highscore = false;   // DS:006C (Eintrag in die Bestenliste) steht nicht im Spielstand; der Port setzt ihn noch nicht
    s.goal = g.U8(0x006e);
    static const char* const kFilms[7] = { "ABrente.avi", "ABgeld.avi", "ABleute.avi", "ABking.avi", "ABluxus.avi",
                                           "ABsurfer.avi", "ABoeko.avi" };
    // Extended version (1997 EXE seg15:14cc, table cs:0x1269): films of the scenarios 8..13
    static const char* const kExtFilms[6] = { "ABFries.avi", "ABCamper.avi", "ABBBonly.avi", "ABPRWund.avi", "ABHurry.avi",
                                              "ABChalle.avi" };
    const char* won = s.goal >= 0 && s.goal < 7 ? kFilms[s.goal]
                    : s.goal >= 8 && s.goal <= 13 && data::Extended() ? kExtFilms[s.goal - 8] : nullptr;
    const char* film = s.won ? won : "ABPleite.avi";
    audio::MixerOff();                                               // seg21:2518
    audio::SetSpecialMusic(true);
    s.musicRunning = audio::PlayMusicFile(s.won ? "gewonn.mid" : "pleite.mid");
    s.mode = Schluss::END_FILM;
    if (!film || !s.film.Start(film, true, audio::FilmGain())) { s.mode = Schluss::PICTURE; audio::MixerOn(); }
}

void StartAbschluss(Schluss& s) {
    s.film.Stop();
    s.mode = Schluss::QUIT_FILM;
    audio::MixerOff();
    if (!s.film.Start("ABEnde.avi", true, audio::FilmGain())) s.mode = Schluss::NONE;
}

SchlussEvents UpdateSchluss(Schluss& s, save::SaveGame& g, double dt, int mx, int my, bool pressed, bool released,
                            bool anyKey, int screenW, int screenH) {
    SchlussEvents ev;
    if (s.mode == Schluss::NONE) { ev.quit = true; return ev; }
    s.timer += dt;
    if (s.timer >= 1.0) {                                            // seg14:187f
        s.timer = 0;
        if (s.musicRunning && audio::GetBackend() && !audio::GetBackend()->MusicPlaying()) {
            s.loopMusic = true;
            s.musicRunning = audio::PlayMusicFile("endeloop.mid");   // und wieder, solange die Form offen ist
        }
    }
    if (s.mode == Schluss::END_FILM || s.mode == Schluss::QUIT_FILM) {
        const bool running = s.film.Update(dt);
        if (!running || anyKey || pressed) {                         // seg14:17ad (Timer, Taste, Klick ins Panel)
            s.film.Stop();
            audio::MixerOn();
            if (s.mode == Schluss::QUIT_FILM) { s.mode = Schluss::NONE; ev.quit = true; return ev; }   // Halt(0)
            s.mode = Schluss::PICTURE;                               // seg14:1340
        }
        return ev;
    }
    // Schlussbild: Knoepfe (seg25:083b; BildMouseDown seg14:1613 drueckt, BildMouseUp seg14:16e0 loest ueber dem
    // Knopf aus)
    const int ox = (screenW - PIC_W) / 2, oy = (screenH - PIC_H) / 2;
    const int x = mx - ox, y = my - oy;
    auto hit = [&](int k) { return ButtonVisible(s, k) && x >= kBtnX[k] && x < kBtnX[k] + BTN_W && y >= BTN_Y && y < BTN_Y + BTN_H; };
    if (pressed) for (int k = 0; k < 4; k++) if (hit(k)) { s.pressed = k; audio::Sound(audio::SND_BUTTON_HI); }
    if (released && s.pressed >= 0) {
        const int k = s.pressed;
        s.pressed = -1;
        audio::Sound(audio::SND_BUTTON_LO);
        if (!hit(k)) return ev;
        if (k == 0) {                                                // seg14:0180 Weiterspielen
            CloseMusic(s);
            s.mode = Schluss::NONE;
            if (s.musicWasOn) { g.Ds(0x005b)[0] = 1; audio::MusicStart(); }   // seg4:3850
            ev.continueGame = true;
        } else if (k == 1) {
            ev.highscore = true;                                     // seg14:01b3
        } else if (k == 2) {                                         // seg14:01df / 0218: ABEnde und Programmende
            CloseMusic(s);
            StartAbschluss(s);
        } else {                                                     // seg14:0201: Neues Spiel (seg3:25dc)
            CloseMusic(s);
            s.mode = Schluss::NONE;
            ev.newGame = true;
        }
    }
    return ev;
}

void DrawSchluss(render::Framebuffer& fb, const Schluss& s, const SchlussData& d, const ui::Font& font) {
    if (s.mode == Schluss::NONE) return;
    if (s.mode == Schluss::END_FILM || s.mode == Schluss::QUIT_FILM) {
        const int ox = (fb.w - FRAME_W) / 2, oy = (fb.h - FRAME_H) / 2;
        Blit(fb, d.frame, 0, 0, FRAME_W, FRAME_H, ox, oy);           // Image1 (SCHLRAHM.BMP)
        s.film.Draw(fb, ox + PANEL_X, oy + PANEL_Y, ox + PANEL_X, oy + PANEL_Y, PIC_W, PIC_H);
        return;
    }
    const int ox = (fb.w - PIC_W) / 2, oy = (fb.h - PIC_H) / 2;
    Blit(fb, d.picture, 0, 0, PIC_W, PIC_H, ox, oy);
    auto line = [&](size_t n) { return n >= 1 && n <= d.texts.size() ? d.texts[n - 1] : std::string(); };
    ui::DrawTextBox(fb, font, ox + 16, oy + 2, 416, 1, line(1), ui::FONT_YELLOW);
    ui::DrawTextBox(fb, font, ox + 32, oy + 32 + 2, 400, 1, line(2), ui::FONT_BLACK);
    ui::DrawTextBox(fb, font, ox + 32, oy + 74 + 2, 400, 1, line(s.cheated ? 5 : s.won ? 3 : 4), ui::FONT_BLACK);
    // Ab Zeile 6 zwei Bloecke Zieltexte, gewonnen und verloren. 1996: je 8 Zeilen (Ziel 0, Tutorial 7, Ziele 1..6);
    // 1997 (seg15:0412, Sprungtabelle cs:0x276): je 14 Zeilen, Ziele 8..13 angehaengt (Zeile im Block = Ziel).
    const size_t block = d.extended ? 14 : 8, after = 6 + 2 * block;   // erste Zeile nach den Bloecken (1996: 22, 1997: 34)
    const int maxGoal = d.extended ? 13 : 7;
    if (!s.cheated && s.goal >= 0 && s.goal <= maxGoal) {
        const size_t k = s.goal == 0 ? 0 : s.goal == 7 ? 1 : s.goal <= 6 ? (size_t)s.goal + 1 : (size_t)s.goal;
        ui::DrawTextBox(fb, font, ox + 32, oy + 116 + 2, 400, 1, line(6 + (s.won ? 0 : block) + k), ui::FONT_BLACK);
    }
    if (s.won && s.highscore) ui::DrawTextBox(fb, font, ox + 16, oy + 268 + 2, 400, 1, line(after + 6), ui::FONT_BLACK);
    for (int k = 0; k < 4; k++) {
        if (!ButtonVisible(s, k)) continue;
        const bool p = s.pressed == k;
        Blit(fb, p ? d.buttonPressed : d.button, 0, 0, BTN_W, BTN_H, ox + kBtnX[k], oy + BTN_Y);
        ui::DrawTextBox(fb, font, ox + kBtnX[k] + (p ? 1 : 0), oy + BTN_Y + 5 + (p ? 1 : 0), BTN_W, 1, line(after + 7 + (size_t)k), ui::FONT_BLACK);
    }
}

}
