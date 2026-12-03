// SDL3-Backend fuer audio.h: ein kleiner Mischer (Geraeusche mit 8 Stimmen, Sprache, Filmton; Mono 16 Bit, 22050 Hz) und die MIDI-Ausgabe.
// Neben platform_sdl.cpp die einzige Stelle mit SDL-Aufrufen.
#include "audio_sdl.h"
#include "audio.h"
#include "midi.h"
#include "midi_out.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>

namespace audio {

namespace {

enum { OUT_RATE = 22050, EFFECT_VOICES = 8 };   // WaveMix mischt mehrere Kanaele (WMIX_USELRUCHANNEL)

struct Voice {
    std::shared_ptr<const Pcm> pcm;   // fester Klang
    std::deque<int16_t> stream;       // oder Strom (Filmton), schon auf OUT_RATE gebracht
    bool isStream = false;
    uint64_t pos = 0;                 // 32.32 Festkomma in pcm->s
    float gain = 1.0f;
};

class SdlBackend : public Backend {
public:
    SDL_AudioStream* st = nullptr;
    std::mutex mu;
    Voice v[CH_COUNT];
    Voice fx[EFFECT_VOICES];          // Geraeusche: freie Stimme, sonst die am laengsten laufende
    uint64_t fxAge[EFFECT_VOICES] = {};
    uint64_t fxClock = 0;
    float fxGain = 1.0f;
    MidiOut midi;
    // Diagnosis (env HOLIDAY_AUDIO_LOG=<file>): start of speech/film voices with gain and the peak each one put into
    // the device stream (after gain), to tell "not played" from "played too quietly"
    FILE* log = nullptr;
    int peak[CH_COUNT] = {};
    uint64_t mixed = 0;                // samples handed to the device

    static void SDLCALL Callback(void* user, SDL_AudioStream* s, int additional, int) {
        auto* self = (SdlBackend*)user;
        const int n = additional / 2;
        if (n <= 0) return;
        std::vector<int16_t> buf((size_t)n);
        self->Mix(buf.data(), n);
        SDL_PutAudioStreamData(s, buf.data(), n * 2);
    }

    void Mix(int16_t* out, int n) {
        std::vector<int> acc((size_t)n, 0);
        std::lock_guard<std::mutex> lk(mu);
        auto mixVoice = [&](Voice& vo, int ch) {
            const int g = (int)(vo.gain * 256 + 0.5f);
            if (vo.isStream) {
                for (int i = 0; i < n && !vo.stream.empty(); i++) { acc[(size_t)i] += vo.stream.front() * g >> 8; vo.stream.pop_front(); }
                return;
            }
            if (!vo.pcm) return;
            const auto& s = vo.pcm->s;
            const uint64_t step = ((uint64_t)vo.pcm->rate << 32) / OUT_RATE;
            for (int i = 0; i < n; i++) {
                const uint64_t k = vo.pos >> 32;
                if (k >= s.size()) {
                    vo.pcm.reset();
                    if (log && ch > 0) { fprintf(log, "%.2f s Kanal %d fertig, Spitze %d\n", (double)(mixed + (uint64_t)i) / OUT_RATE, ch, peak[ch]); fflush(log); }
                    break;
                }
                const int x = s[(size_t)k] * g >> 8;
                if (log && ch > 0 && (x > peak[ch] || -x > peak[ch])) peak[ch] = x < 0 ? -x : x;
                acc[(size_t)i] += x;
                vo.pos += step;
            }
        };
        for (int c = 0; c < CH_COUNT; c++) if (c != CH_EFFECT) mixVoice(v[c], c);
        for (Voice& vo : fx) { vo.gain = fxGain; mixVoice(vo, 0); }
        mixed += (uint64_t)n;
        for (int i = 0; i < n; i++) out[i] = (int16_t)(acc[(size_t)i] < -32768 ? -32768 : acc[(size_t)i] > 32767 ? 32767 : acc[(size_t)i]);
    }

    void Play(int ch, std::shared_ptr<const Pcm> pcm, float gain) override {
        if (ch < 0 || ch >= CH_COUNT) return;
        std::lock_guard<std::mutex> lk(mu);
        if (ch == CH_EFFECT) {
            int k = 0;
            for (int i = 0; i < EFFECT_VOICES; i++) {
                if (!fx[i].pcm) { k = i; break; }
                if (fxAge[i] < fxAge[k]) k = i;
            }
            fx[k].pcm = std::move(pcm); fx[k].pos = 0; fxAge[k] = ++fxClock; fxGain = gain;
            return;
        }
        if (log) {
            fprintf(log, "%.2f s Kanal %d Start, %.2f s lang, Lautstaerke %.2f\n", (double)mixed / OUT_RATE, ch,
                    pcm ? (double)pcm->s.size() / pcm->rate : 0.0, gain);
            fflush(log);
            peak[ch] = 0;
        }
        v[ch].isStream = false; v[ch].stream.clear();
        v[ch].pcm = std::move(pcm); v[ch].pos = 0; v[ch].gain = gain;
    }
    void Stop(int ch) override {
        if (ch < 0 || ch >= CH_COUNT) return;
        std::lock_guard<std::mutex> lk(mu);
        if (ch == CH_EFFECT) { for (Voice& vo : fx) vo.pcm.reset(); return; }
        v[ch].pcm.reset(); v[ch].stream.clear(); v[ch].isStream = false;
    }
    bool Playing(int ch) override {
        if (ch < 0 || ch >= CH_COUNT) return false;
        std::lock_guard<std::mutex> lk(mu);
        if (ch == CH_EFFECT) { for (Voice& vo : fx) if (vo.pcm) return true; return false; }
        return v[ch].isStream ? !v[ch].stream.empty() : (bool)v[ch].pcm;
    }
    void SetGain(int ch, float gain) override {
        if (ch < 0 || ch >= CH_COUNT) return;
        std::lock_guard<std::mutex> lk(mu);
        if (ch == CH_EFFECT) fxGain = gain;
        v[ch].gain = gain;
    }
    void Queue(int ch, const int16_t* s, size_t n, int rate, float gain) override {
        if (ch < 0 || ch >= CH_COUNT || rate <= 0) return;
        std::lock_guard<std::mutex> lk(mu);
        Voice& vo = v[ch];
        if (!vo.isStream) { vo.pcm.reset(); vo.isStream = true; vo.stream.clear(); }
        vo.gain = gain;
        if (rate == OUT_RATE) { vo.stream.insert(vo.stream.end(), s, s + n); return; }
        const uint64_t step = ((uint64_t)rate << 32) / OUT_RATE;
        for (uint64_t p = 0; (p >> 32) < n; p += step) vo.stream.push_back(s[(size_t)(p >> 32)]);
    }
    size_t Queued(int ch) override {
        if (ch < 0 || ch >= CH_COUNT) return 0;
        std::lock_guard<std::mutex> lk(mu);
        return v[ch].stream.size();
    }
    bool MusicPlay(const std::vector<uint8_t>& smf) override {
        std::vector<MidiEvent> ev;
        if (!ParseMidi(smf, ev)) return false;
        return midi.Play(std::move(ev));
    }
    void MusicStop() override { midi.Stop(); }
    bool MusicPlaying() override { return midi.Playing(); }
    void MusicVolume(float vol) override { midi.Volume(vol); }
};

SdlBackend* g_sdl = nullptr;

}  // namespace

bool InitSdlAudio(std::string& error) {
    if (g_sdl) return true;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { error = SDL_GetError(); return false; }
    auto* b = new SdlBackend;
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_S16; spec.channels = 1; spec.freq = OUT_RATE;
    b->st = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &SdlBackend::Callback, b);
    if (!b->st) { error = SDL_GetError(); delete b; return false; }
    if (const char* f = getenv("HOLIDAY_AUDIO_LOG")) b->log = fopen(f, "w");
    SDL_ResumeAudioStreamDevice(b->st);
    g_sdl = b;
    SetBackend(b);
    return true;
}

void ShutdownSdlAudio() {
    if (!g_sdl) return;
    SetBackend(nullptr);
    SDL_DestroyAudioStream(g_sdl->st);
    if (g_sdl->log) fclose(g_sdl->log);
    delete g_sdl;
    g_sdl = nullptr;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

}
