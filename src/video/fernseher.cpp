#include "fernseher.h"
#include "../audio/audio.h"
#include "../data/files.h"
#include <algorithm>
#include <cctype>

namespace video {

namespace {

enum { PANEL_X = 9, PANEL_Y = 25, PANEL_W = 332, PANEL_H = 256 };   // seg10:01c5
enum { TITLE_H = 16 };                                               // Bild des Fensters ab y 16 (TVBILD)

std::vector<std::string> ReadNames(const char* path) {               // seg10:1ffd: Zeilen 0..0x59, je 12 Zeichen
    std::vector<std::string> out;
    try {
        std::string cur;
        for (uint8_t c : data::ReadFile(path)) {
            if (c == 10) { out.push_back(cur.substr(0, 12)); cur.clear(); }
            else if (c != 13) cur += (char)c;
        }
        if (!cur.empty()) out.push_back(cur.substr(0, 12));
    } catch (const data::Error&) {
    }
    if (out.size() > 90) out.resize(90);
    return out;
}

bool None(const std::string& s) {                                    // "kein" (seg10:0a45 / 1b39)
    std::string t;
    for (char c : s) if (c != ' ') t += (char)tolower((unsigned char)c);
    return t.empty() || t == "kein";
}

int I16(const save::Bytes& b, size_t o) { return o + 1 < b.size() ? (int16_t)(b[o] | b[o + 1] << 8) : 0; }

void StopFilm(Fernseher& f) {                                        // seg10:034f
    f.filmState = 2;
    f.film.Stop();
    f.filmRunning = false;
    if (f.speechOpen) {
        audio::StopSpeech();
        f.speechOpen = false;
        audio::MixerOn();                                            // seg21:254f
        audio::SetFilmGainSpeech(false);                             // seg21:2453(DS:6334)
    }
}

void StartFilm(Fernseher& f) {                                       // seg10:01c5
    audio::MixerOff();
    f.filmState = 1;
    f.filmRunning = true;
    if (!f.film.Start(f.filmName, true, audio::FilmGain())) f.film.Stop();   // fehlt er: gleich "zu Ende"
}

}  // namespace

FernseherData LoadFernseherData() {
    FernseherData d;
    d.films = ReadNames("DATA\\FILMNAME.DAT");
    d.speech = ReadNames("DATA\\SOUNNAME.DAT");
    try { d.anim = data::LoadBmp("TVANIM.BMP"); } catch (const data::Error&) {}
    return d;
}

void FernseherNewMessage(Fernseher& f, const FernseherData& d, const save::SaveGame& g) {
    FernseherStop(f);
    const save::Bytes& log = g.Ptr(0x663a);
    const size_t o = (size_t)std::max(0, std::min(0x19, I16(g.Ds(0x6638), 0))) * 0x11c;
    const int line = I16(log, o + 0x10), art = I16(log, o + 0x12);
    f = Fernseher();
    f.active = true;                                                 // seg10:12e9 / DS:667D = 1
    f.variant = ((line % 3) + 3) % 3;
    f.speechName = art >= 0 && art < (int)d.speech.size() ? d.speech[(size_t)art] : "kein";
    f.filmName = art >= 0 && art < (int)d.films.size() ? d.films[(size_t)art] : "kein";
    std::string name = f.speechName;
    name.erase(std::remove(name.begin(), name.end(), ' '), name.end());
    if (audio::Current().speech && !None(name) && audio::GetBackend()) {   // DS:0066, MediaPlayer2.Open
        f.speech = audio::LoadWav("SPRADEU" + std::to_string(f.variant + 1) + "\\" + name);
        f.speechOpen = (bool)f.speech;
    }
    std::string film = f.filmName;
    film.erase(std::remove(film.begin(), film.end(), ' '), film.end());
    f.filmName = film;
    audio::Sound(audio::SND_AUF);                                    // seg10:157b (Fenster auf)
    audio::Sound(audio::SND_NEWS);                                   // seg10:0e8d ff.
}

bool FernseherTick(Fernseher& f, double dt) {
    if (!f.active) return false;
    f.t += dt;
    if (f.filmRunning) f.film.Update(dt);
    const bool hasSpeech = !None(f.speechName);
    if (f.t >= 3.0 && !f.speechStarted && hasSpeech) {               // seg10:1b3e: Sprache nach 3 s
        if (f.speechOpen && audio::GetBackend()) {
            audio::MixerOff();                                       // seg21:2518
            audio::SetFilmGainSpeech(true);                          // seg21:24bc
            audio::GetBackend()->Play(audio::CH_SPEECH, f.speech, audio::Current().speechVol / 100.0f);
        }
        f.speechStarted = true;
    }
    auto filmLogic = [&]() {
        if (!None(f.filmName)) {
            if (f.filmState == 0) StartFilm(f);
            else if (f.filmState != 2 && f.filmState != 3 && f.filmRunning && f.film.Done()) {
                StopFilm(f);
                return true;
            }
            return false;
        }
        return true;
    };
    bool close = false;
    if (f.speechOpen) { if (f.speechStarted && !audio::SpeechPlaying()) close = filmLogic(); }
    else if (f.t >= 6.0) close = filmLogic();
    if (close) FernseherStop(f);
    return close;
}

void FernseherStop(Fernseher& f) {
    if (f.filmRunning) StopFilm(f);
    if (f.speechOpen) {
        audio::StopSpeech();
        f.speechOpen = false;
    }
    if (f.active || f.filmState) { audio::MixerOn(); audio::SetFilmGainSpeech(false); }
    f.active = false;
}

bool FernseherSpeaking(const Fernseher& f) {
    return f.active && f.speechOpen && f.speechStarted && audio::SpeechPlaying();
}

void FernseherKey(Fernseher& f) {
    if (f.filmRunning) StopFilm(f);                                  // schliesst die Sprache mit (nur dann, seg10:26b7)
}

void DrawFernseher(render::Framebuffer& fb, const Fernseher& f, const FernseherData& d, const save::SaveGame& g, int left, int top) {
    if (f.filmRunning && f.film.HasFrame())
        f.film.Draw(fb, left + PANEL_X, top + PANEL_Y, left + PANEL_X, top + PANEL_Y, PANEL_W, PANEL_H);
    if (FernseherSpeaking(f) && d.anim.w > 0) {
        auto blit = [&](int sx, int sy, int w, int h, int dx, int dy) {
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                const int tx = dx + x, ty = dy + y;
                if (tx < 0 || ty < 0 || tx >= fb.w || ty >= fb.h || sx + x >= d.anim.w || sy + y >= d.anim.h) continue;
                fb.px[(size_t)ty * fb.w + tx] = d.anim.pal[d.anim.idx[(size_t)(sy + y) * d.anim.w + sx + x]];
            }
        };
        blit(g.tvMouth * 40, 0, 40, 16, left + 0xf2, top + TITLE_H + 0x75);   // seg10:1c41 (Mund, 0..4)
        blit(g.tvEyes * 40, 16, 40, 20, left + 0xf3, top + TITLE_H + 0x5b);   // seg10:1c69/1c94 (Augen, 0 oder 1..3)
    }
}

}
