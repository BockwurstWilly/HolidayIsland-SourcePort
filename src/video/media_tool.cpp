// Pruefwerkzeug fuer Ton und Film ohne Fenster:
//   holiday_media avi <Datei relativ zum Datenordner> <Bild> <ausgabe.bmp>   Bild eines Films als BMP
//   holiday_media avi-info <Datei>                                           Groesse, Bilder, Dauer, Ton
//   holiday_media avi-wav <Datei> <ausgabe.wav>                              Filmton als WAV (16 Bit)
//   holiday_media avi-check <Datei>                                          alle Bilder decodieren, Pruefsummen
//   holiday_media midi <Datei>                                               Ereignisse und Dauer
//   holiday_media wav <Datei>                                                Proben und Rate
// Datenordner: --data <Ordner> vor dem Befehl, sonst HOLIDAY_DIR oder C:\HOLIDAY.
#include "../audio/audio.h"
#include "../audio/midi.h"
#include "../data/files.h"
#include "../render/framebuffer.h"
#include "avi.h"
#include "vorspann.h"
#include "fernseher.h"
#include "schluss.h"
#include "../ui/font.h"
#include "../audio/audio_sdl.h"
#include <chrono>
#include <thread>
#include "../save/mapfile.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static void WriteWav(const char* path, const audio::Pcm& p) {
    FILE* f = fopen(path, "wb");
    if (!f) return;
    const uint32_t data = (uint32_t)p.s.size() * 2, rate = (uint32_t)p.rate, br = rate * 2;
    auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); w32(36 + data); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(1); w16(1); w32(rate); w32(br); w16(2); w16(16);
    fwrite("data", 1, 4, f); w32(data); fwrite(p.s.data(), 2, p.s.size(), f);
    fclose(f);
}

// Backend ohne Ausgabe mit eigener Uhr: Klaenge "laufen" so lange, wie sie dauern (fuer den Ablauf im Meldungsfenster)
struct FakeBackend : audio::Backend {
    double now = 0, end[audio::CH_COUNT] = {};
    void Play(int ch, std::shared_ptr<const audio::Pcm> p, float) override { end[ch] = now + (double)p->s.size() / p->rate; printf("  %6.2f s Play Kanal %d (%.2f s)\n", now, ch, (double)p->s.size() / p->rate); }
    void Stop(int ch) override { if (end[ch] > now) printf("  %6.2f s Stop Kanal %d\n", now, ch); end[ch] = 0; }
    bool Playing(int ch) override { return end[ch] > now; }
    void SetGain(int, float) override {}
    void Queue(int, const int16_t*, size_t, int, float) override {}
    size_t Queued(int) override { return 0; }
    bool MusicPlay(const std::vector<uint8_t>&) override { return true; }
    void MusicStop() override {}
    bool MusicPlaying() override { return false; }
    void MusicVolume(float) override {}
};

int main(int argc, char** argv) {
    int a = 1;
    if (const char* e = getenv("HOLIDAY_DIR")) data::SetDataDir(e);
    if (a + 1 < argc && !strcmp(argv[a], "--data")) { data::SetDataDir(argv[a + 1]); a += 2; }
    if (a + 1 >= argc) { fprintf(stderr, "Aufruf: holiday_media [--data D] avi|avi-info|avi-wav|midi|wav <Datei> ...\n"); return 2; }
    const std::string cmd = argv[a], file = argv[a + 1];
    if (cmd == "avi" || cmd == "avi-info" || cmd == "avi-wav" || cmd == "avi-check") {
        video::Movie m;
        if (!m.Open(file)) { fprintf(stderr, "Film nicht lesbar: %s\n", file.c_str()); return 1; }
        if (cmd == "avi-info") {
            printf("%d x %d, %d Bilder, %.3f s je Bild, %.2f s; Ton %zu Proben bei %d Hz (%.2f s)\n", m.Width(), m.Height(), m.Frames(),
                   m.FrameSeconds(), m.Duration(), m.Sound().s.size(), m.Sound().rate, m.Sound().rate ? (double)m.Sound().s.size() / m.Sound().rate : 0.0);
            return 0;
        }
        if (cmd == "avi-wav") { if (a + 2 >= argc) return 2; WriteWav(argv[a + 2], m.Sound()); return 0; }
        if (cmd == "avi-check") {                    // alle Bilder decodieren, Pruefsumme des Bildes in der Mitte und am Ende
            uint32_t mid = 0, last = 0;
            for (int k = 0; k < m.Frames(); k++) {
                m.Seek(k);
                if (k == m.Frames() / 2 || k == m.Frames() - 1) {
                    uint32_t h = 2166136261u;
                    for (uint32_t p : m.Pixels()) h = (h ^ p) * 16777619u;
                    (k == m.Frames() - 1 ? last : mid) = h;
                }
            }
            printf("%d %d %d %08x %08x %zu\n", m.Width(), m.Height(), m.Frames(), mid, last, m.Sound().s.size());
            return 0;
        }
        if (a + 3 >= argc) return 2;
        const int k = atoi(argv[a + 2]);
        if (!m.Seek(k)) { fprintf(stderr, "kein Bild %d\n", k); return 1; }
        render::Framebuffer fb; fb.Resize(m.Width(), m.Height()); fb.px = m.Pixels();
        return render::SaveBmp(fb, argv[a + 3], 1) ? 0 : 1;
    }
    if (cmd == "vorspann") {                         // vorspann <Sekunden> <ausgabe.bmp>: Bild des Vorspanns nach t s
        if (a + 2 >= argc) return 2;
        const double t = atof(argv[a + 1]);
        render::Framebuffer fb; fb.Resize(1280, 960);
        video::Vorspann v; video::StartVorspann(v, fb.w, fb.h);
        for (double s = 0; s < t; s += 0.02) video::UpdateVorspann(v, 0.02, false);
        video::DrawVorspann(fb, v);
        printf("Phase %d\n", (int)v.phase);
        return render::SaveBmp(fb, argv[a + 2], 1) ? 0 : 1;
    }
    if (cmd == "fernseher") {                        // fernseher <Spielstand> <Meldungsart> <Variante>: Ablauf seg10:1b3e
        if (a + 3 >= argc) return 2;
        save::MapFile map; save::LoadMap(file, map);
        const int art = atoi(argv[a + 2]), var = atoi(argv[a + 3]);
        save::Bytes& log = map.game.Ptr(0x663a);
        const int k = map.game.Ds(0x6638)[0] | map.game.Ds(0x6638)[1] << 8;
        const size_t o = (size_t)k * 0x11c;
        log[o + 0x10] = (uint8_t)(art * 3 + var); log[o + 0x11] = 0; log[o + 0x12] = (uint8_t)art; log[o + 0x13] = 0;
        map.game.Ds(0x0066)[0] = 1;
        FakeBackend fb; audio::SetBackend(&fb);
        audio::Apply(audio::ReadSettings(map.game));
        video::FernseherData d = video::LoadFernseherData();
        video::Fernseher f;
        video::FernseherNewMessage(f, d, map.game);
        printf("Sprache '%s' (offen %d), Film '%s'\n", f.speechName.c_str(), (int)f.speechOpen, f.filmName.c_str());
        int lastState = -1;
        for (int i = 0; i < 1200; i++) {
            fb.now = i * 0.1;
            const bool close = video::FernseherTick(f, 0.1);
            if (f.filmState != lastState) { printf("  %6.2f s Filmzustand %d\n", fb.now, f.filmState); lastState = f.filmState; }
            if (close) { printf("  %6.2f s Fenster schliesst\n", fb.now); break; }
        }
        audio::SetBackend(nullptr);
        return 0;
    }
    if (cmd == "schluss") {                          // schluss <Spielstand> <gewonnen 0/1> <Ziel> <Sekunden> <ausgabe.bmp>
        if (a + 5 >= argc) return 2;
        save::MapFile map; save::LoadMap(file, map);
        map.game.Ds(0x0071)[0] = (uint8_t)atoi(argv[a + 2]); map.game.Ds(0x006e)[0] = (uint8_t)atoi(argv[a + 3]);
        const double t = atof(argv[a + 4]);
        render::Framebuffer fb; fb.Resize(1280, 960);
        const ui::Font font = ui::LoadFont();
        const video::SchlussData d = video::LoadSchlussData();
        video::Schluss s; video::StartSpielende(s, map.game);
        for (double x = 0; x < t; x += 0.04) video::UpdateSchluss(s, map.game, 0.04, -1, -1, false, false, false, fb.w, fb.h);
        video::DrawSchluss(fb, s, d, font);
        printf("Modus %d\n", (int)s.mode);
        return render::SaveBmp(fb, argv[a + 5], 1) ? 0 : 1;
    }
    if (cmd == "play-check") {                       // play-check <wav>: echte Ausgabe (SDL + MIDI) oeffnen und messen
        std::string err;
        if (!audio::InitSdlAudio(err)) { printf("SDL-Audio: %s\n", err.c_str()); return 1; }
        auto p = audio::LoadWav(file);
        if (!p) { printf("WAV nicht lesbar\n"); return 1; }
        const auto t0 = std::chrono::steady_clock::now();
        audio::GetBackend()->Play(audio::CH_SPEECH, p, 0.0f);
        while (audio::GetBackend()->Playing(audio::CH_SPEECH)) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        printf("WAV %.2f s lang, gespielt in %.2f s\n", (double)p->s.size() / p->rate, took);
        audio::SetDirs(audio::DirsFromSetup());
        const bool ok = audio::PlayMusicFile("holiday.mid");
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        printf("MIDI gestartet %d, laeuft nach 1,5 s %d\n", (int)ok, (int)audio::GetBackend()->MusicPlaying());
        audio::GetBackend()->MusicStop();
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        printf("MIDI nach Stop %d\n", (int)audio::GetBackend()->MusicPlaying());
        audio::ShutdownSdlAudio();
        return 0;
    }
    if (cmd == "midi") {
        std::vector<audio::MidiEvent> ev;
        if (!audio::ParseMidi(data::ReadFile(file), ev)) { fprintf(stderr, "MIDI nicht lesbar\n"); return 1; }
        printf("%zu Ereignisse, %.2f s\n", ev.size(), ev.back().us / 1e6);
        return 0;
    }
    if (cmd == "wav") {
        auto p = audio::LoadWav(file);
        if (!p) { fprintf(stderr, "WAV nicht lesbar\n"); return 1; }
        printf("%zu Proben bei %d Hz (%.2f s)\n", p->s.size(), p->rate, (double)p->s.size() / p->rate);
        return 0;
    }
    return 2;
}
