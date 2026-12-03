#include "vorspann.h"
#include "../audio/audio.h"
#include "../data/files.h"
#include <algorithm>

namespace video {

namespace {

enum { FILM_W = 432, FILM_H = 320 };   // FilmPanel (seg1 Tag 0x6E)

void BlitCentered(render::Framebuffer& fb, const data::Atlas& a) {
    if (a.w <= 0) return;
    const int ox = (fb.w - a.w) / 2, oy = (fb.h - a.h) / 2;
    for (int y = std::max(0, -oy); y < a.h && y + oy < fb.h; y++)
        for (int x = std::max(0, -ox); x < a.w && x + ox < fb.w; x++)
            fb.px[(size_t)(y + oy) * fb.w + (x + ox)] = a.pal[a.idx[(size_t)y * a.w + x]];
}

void DrawFilm(render::Framebuffer& fb, const Player& p) {
    // Film in Originalgroesse oben links im Panel; das Panel liegt mittig
    const int px = (fb.w - FILM_W) / 2, py = (fb.h - FILM_H) / 2;
    p.Draw(fb, px, py, px, py, FILM_W, FILM_H);
}

}  // namespace

void StartVorspann(Vorspann& v, int screenW, int screenH, bool full) {
    static const char* const kRes[5][3] = {          // seg1 Tag 0x1AE / 0x1C2
        { "1280", "TIT12X10.BMP", "BCK12X10.BMP" }, { "1152", "TIT11X87.BMP", "BCK11X87.BMP" },
        { "1024", "TIT10X76.BMP", "BCK10X76.BMP" }, { "800", "TIT80X60.BMP", "BCK80X60.BMP" },
        { "640", "TIT64X48.BMP", "BCK64X48.BMP" } };
    static const int kW[5] = { 1280, 1152, 1024, 800, 640 }, kH[5] = { 1024, 870, 768, 600, 480 };
    int k = 4;
    for (int i = 0; i < 5; i++) if (kW[i] <= screenW && kH[i] <= screenH) { k = i; break; }
    try { v.title = data::LoadBmp(kRes[k][1]); } catch (const data::Error&) { v.title = data::Atlas(); }
    try { v.back = data::LoadBmp(kRes[k][2]); } catch (const data::Error&) { v.back = data::Atlas(); }
    v.t = 0;
    if (!full) { v.phase = Vorspann::DONE; audio::IntroMusic(); return; }
    audio::MixerOff();                                            // Tag 0x64: seg21:2518
    if (v.film.Start("sunflow.avi", true, audio::FilmGain())) v.phase = Vorspann::FILM;
    else { v.phase = Vorspann::WAIT; audio::IntroMusic(); }
}

bool UpdateVorspann(Vorspann& v, double dt, bool skip) {
    switch (v.phase) {
    case Vorspann::FILM:
        if (skip) v.film.Stop();                                  // Tag 0x19A -> 0x1A4
        if (!v.film.Update(dt) || skip) {
            v.film.Stop();
            v.phase = Vorspann::WAIT; v.t = 0;
            audio::IntroMusic();                                  // Tag 0x1A6/0x1A8
        }
        return true;
    case Vorspann::WAIT:
        if ((v.t += dt) >= 1.0) { v.phase = Vorspann::TITLE; v.t = 0; }   // 1000 ms, dann Tag 0x1AE/0x1B8
        return true;
    case Vorspann::TITLE:
        if ((v.t += dt) >= 3.0) { v.phase = Vorspann::DONE; audio::MixerOn(); }   // 3000 ms, Tag 0x1C2/0x1F4
        return v.phase != Vorspann::DONE;
    default:
        return false;
    }
}

void DrawVorspann(render::Framebuffer& fb, const Vorspann& v) {
    std::fill(fb.px.begin(), fb.px.end(), 0u);
    if (v.phase == Vorspann::FILM) DrawFilm(fb, v.film);
    else if (v.phase == Vorspann::TITLE) BlitCentered(fb, v.title);
    else if (v.phase == Vorspann::DONE) BlitCentered(fb, v.back);
}

void DrawHintergrund(render::Framebuffer& fb, const Vorspann& v) {
    std::fill(fb.px.begin(), fb.px.end(), 0u);
    BlitCentered(fb, v.back);
}

void StartTitelfilm(Vorspann& v) {
    audio::MixerOff();                                            // Tag 0x457: seg21:2518
    v.phase = v.film.Start("titel.avi", true, audio::FilmGain()) ? Vorspann::FILM : Vorspann::DONE;
    if (v.phase == Vorspann::DONE) audio::MixerOn();
}

bool UpdateTitelfilm(Vorspann& v, double dt, bool skip) {
    if (v.phase != Vorspann::FILM) return false;
    if (!v.film.Update(dt) || skip) {                             // Tag 0x459 -> 0x460
        v.film.Stop();
        v.phase = Vorspann::DONE;
        audio::MixerOn();
        return false;
    }
    return true;
}

void DrawTitelfilm(render::Framebuffer& fb, const Vorspann& v) {
    DrawHintergrund(fb, v);
    if (v.phase == Vorspann::FILM) DrawFilm(fb, v.film);
}

}
