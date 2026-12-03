#include "audio.h"
#include "../data/files.h"
#include "../save/savegame.h"
#include <cctype>
#include <cstring>
#include <map>

namespace audio {

namespace {

Backend* g_backend = nullptr;
Settings g_set;
bool g_setValid = false;
Dirs g_dirs;
MusicState g_music;
bool g_musicOn = false;          // DS:005B, wie zuletzt angewandt
bool g_specialMusic = false;
bool g_mixerOff = false;
const save::SaveGame* g_game = nullptr;   // laufender Spielstand (DS:0061 live), sonst g_set.sounds        // seg21:2518 hat WaveMix abgegeben
bool g_waveSpeech = false;      // waveOut steht auf der Sprachlautstaerke (seg21:24bc)     // ein Einzelstueck (Vorspann, Schlussbild) laeuft, keine Stueckfolge

// seg21:25e9 ff., Reihenfolge = Nummer 1..42 (seg21:2824)
const char* const kSoundFiles[SND_COUNT] = {
    "waal.wav", "chikli8b.wav", "hupe.wav", "hupe3.wav", "abris18b.wav", "elektriz.wav", "loewe8b.wav",
    "butthi8b.wav", "buttmi8b.wav", "buttlo8b.wav", "clicla8b.wav", "duck8b.wav", "auf8b.wav", "zu8b.wav",
    "bike38b.wav", "brandung.wav", "strasb8b.wav", "brems8b.wav", "hammer.wav", "aukha8b.wav", "crashku1.wav",
    "exploku1.wav", "exploku2.wav", "fliegst2.wav", "elefant.wav", "zum1.wav", "zum2.wav", "zum3.wav",
    "hublop8b.wav", "klaerku.wav", "klonga8b.wav", "kranku.wav", "kreisse.wav", "moew2.wav", "nebel48b.wav",
    "newskurz.wav", "payedit2.wav", "pressl.wav", "saege.wav", "putt.wav", "hole-in.wav", "disco.wav",
};
// DS:3DCE: Sperrzeit je Klang in Takten (Index 1..42)
const int16_t kCooldown[SND_COUNT + 1] = {
    13, 50, 50, 50, 50, 0, 50, 50, 0, 0, 0, 0, 0, 0, 0, 50, 50, 0, 50, 25, 0, 0, 0, 0, 50, 50,
    0, 0, 0, 50, 50, 0, 25, 50, 50, 0, 0, 50, 25, 25, 25, 25, 25,
};
int16_t g_cool[SND_COUNT + 1] = {};      // DS:723C
std::shared_ptr<const Pcm> g_sounds[SND_COUNT + 1];
bool g_soundTried[SND_COUNT + 1] = {};

int DsByte(const save::SaveGame& g, uint16_t a, int def) {
    const int f = save::SaveGame::FindField(save::T_DS, a);
    return f >= 0 && !g.fields[(size_t)f].empty() ? g.fields[(size_t)f][0] : def;
}
int DsLong(const save::SaveGame& g, uint16_t a, int def) {
    const int f = save::SaveGame::FindField(save::T_DS, a);
    if (f < 0 || g.fields[(size_t)f].size() < 4) return def;
    const auto& b = g.fields[(size_t)f];
    return (int32_t)(b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24);
}
int Clamp100(int v) { return v < 0 ? 0 : v > 100 ? 100 : v; }

uint16_t U16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t U32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

}  // namespace

void SetBackend(Backend* b) { g_backend = b; }
Backend* GetBackend() { return g_backend; }

Settings ReadSettings(const save::SaveGame& g) {
    Settings s;
    s.music = DsByte(g, 0x005b, 1) != 0;
    s.sounds = DsByte(g, 0x0061, 1) != 0;
    s.speech = DsByte(g, 0x0066, 1) != 0;
    s.musicVol = Clamp100(DsLong(g, 0x6330, 100));
    s.soundVol = Clamp100(DsLong(g, 0x6334, 100));
    s.speechVol = Clamp100(DsLong(g, 0x6338, 100));
    return s;
}

void Apply(const Settings& s) {
    const Settings old = g_set;
    g_set = s;
    if (!g_backend) { g_setValid = true; g_musicOn = s.music; return; }
    if (!g_setValid || old.musicVol != s.musicVol) g_backend->MusicVolume(s.musicVol / 100.0f);   // seg4:35f0
    if (!g_setValid || old.soundVol != s.soundVol) {                                             // seg21:2453 (sofort)
        g_backend->SetGain(CH_EFFECT, s.soundVol / 100.0f);
        g_backend->SetGain(CH_FILM, FilmGain());
    }
    // Sprachlautstaerke (seg13:0534) wirkt erst bei der naechsten Sprachausgabe; die Schalter Geraeusche und
    // Sprachausgabe (seg13:04f9/0522) setzen nur ihr Byte, Laufendes klingt aus.
    if (g_setValid && s.music != g_musicOn) {                    // Optionen: seg13:01ea
        if (s.music) MusicStart(); else MusicStopAll();
    }
    g_musicOn = s.music;
    g_setValid = true;
}

const Settings& Current() { return g_set; }

void SetDirs(const Dirs& d) { g_dirs = d; }

Dirs DirsFromSetup() {
    Dirs d;
    try {
        const std::vector<uint8_t> f = data::ReadFile("SETUP.DAT");
        std::vector<std::string> lines(1);
        for (uint8_t c : f) {
            if (c == 10) lines.emplace_back();
            else if (c != 13) lines.back() += (char)c;
        }
        auto first = [&](size_t k) { return k < lines.size() && !lines[k].empty() ? (char)toupper((unsigned char)lines[k][0]) : 0; };
        if (first(3) == 'L') d.film = "FILMLO";
        d.device = first(4) != 'N';
        if (d.device && first(4) == 'L') d.sound = "SOUNDLO";
    } catch (const data::Error&) {
    }
    return d;
}
const Dirs& GetDirs() { return g_dirs; }

const char* SoundFile(int id) { return id >= 1 && id <= SND_COUNT ? kSoundFiles[id - 1] : nullptr; }

bool DecodeWav(const std::vector<uint8_t>& d, Pcm& out) {
    if (d.size() < 12 || memcmp(d.data(), "RIFF", 4) || memcmp(d.data() + 8, "WAVE", 4)) return false;
    int fmtTag = 0, ch = 0, rate = 0, bits = 0;
    const uint8_t* data = nullptr; size_t dataLen = 0;
    for (size_t p = 12; p + 8 <= d.size();) {
        const uint32_t len = U32(&d[p + 4]);
        const size_t body = p + 8, avail = d.size() - body < len ? d.size() - body : len;
        if (!memcmp(&d[p], "fmt ", 4) && avail >= 16) {
            fmtTag = U16(&d[body]); ch = U16(&d[body + 2]); rate = (int)U32(&d[body + 4]); bits = U16(&d[body + 14]);
        } else if (!memcmp(&d[p], "data", 4)) {
            data = &d[body]; dataLen = avail;
        }
        p = body + len + (len & 1);
    }
    if (fmtTag != 1 || !data || ch < 1 || ch > 2 || rate <= 0 || (bits != 8 && bits != 16)) return false;
    const size_t frame = (size_t)ch * (bits / 8), n = dataLen / frame;
    out.rate = rate;
    out.s.resize(n);
    for (size_t i = 0; i < n; i++) {
        int acc = 0;
        for (int c = 0; c < ch; c++) {
            const uint8_t* q = data + i * frame + (size_t)c * (bits / 8);
            acc += bits == 8 ? ((int)q[0] - 128) << 8 : (int16_t)U16(q);
        }
        out.s[i] = (int16_t)(acc / ch);
    }
    return true;
}

std::shared_ptr<const Pcm> LoadWav(const std::string& relPath) {
    try {
        auto p = std::make_shared<Pcm>();
        if (!DecodeWav(data::ReadFile(relPath), *p)) return nullptr;
        return p;
    } catch (const data::Error&) {
        return nullptr;
    }
}

void Sound(int id) {
    // seg21:30b6: nur DS:0062 (Wave-Geraet) und DS:0061 (Geraeusche an, live: seg21:09ea schaltet es mitten im Takt
    // ab); die Sperrzeit gilt auch ohne Ausgabe (Werkzeug) und waehrend WaveMix abgegeben ist (WaveMixPlay scheitert
    // dann nur)
    if (!g_dirs.device) return;
    if (g_game ? DsByte(*g_game, 0x0061, 1) == 0 : !g_set.sounds) return;
    if (id == 0x2b) id = 3;
    if (id == 0x2c) id = 2;
    if (id < 1 || id > SND_COUNT || g_cool[id] != 0) return;
    g_cool[id] = kCooldown[id];
    if (!g_backend || g_mixerOff) return;
    if (!g_soundTried[id]) {                                      // seg21:2f5e laedt alle beim Start; hier bei Bedarf
        g_soundTried[id] = true;
        g_sounds[id] = LoadWav(g_dirs.sound + "\\" + kSoundFiles[id - 1]);
    }
    if (g_sounds[id]) g_backend->Play(CH_EFFECT, g_sounds[id], g_set.soundVol / 100.0f);
}

void SetGame(const save::SaveGame* g) { g_game = g; }
void GetCooldowns(int16_t out[SND_COUNT]) { for (int i = 1; i <= SND_COUNT; i++) out[i - 1] = g_cool[i]; }
void SetCooldowns(const int16_t in[SND_COUNT]) { for (int i = 1; i <= SND_COUNT; i++) g_cool[i] = in[i - 1]; }

void TickCooldowns() {
    for (int i = 1; i <= SND_COUNT; i++) if (g_cool[i] > 0) g_cool[i]--;
}

void MixerOff() {
    if (!g_dirs.device) return;
    g_mixerOff = true;
    if (g_backend) g_backend->Stop(CH_EFFECT);                   // WaveMixFlushChannel(WMIX_ALL), Activate(FALSE)
}
void MixerOn() { g_mixerOff = false; }

float FilmGain() {
    if (!g_dirs.device) return 0.0f;
    return (g_waveSpeech ? g_set.speechVol : g_set.soundVol) / 100.0f;
}
void SetFilmGainSpeech(bool speech) { g_waveSpeech = speech; }

void ResetCooldowns() { for (auto& c : g_cool) c = 0; }

bool PlaySpeech(const std::string& file, int variant) {
    if (!g_backend) return false;
    auto p = LoadWav("SPRADEU" + std::to_string(variant < 0 || variant > 2 ? 1 : variant + 1) + "\\" + file);
    if (!p) return false;
    g_backend->Play(CH_SPEECH, p, g_set.speechVol / 100.0f);
    return true;
}
void StopSpeech() { if (g_backend) g_backend->Stop(CH_SPEECH); }
bool SpeechPlaying() { return g_backend && g_backend->Playing(CH_SPEECH); }

// --- Musik ---------------------------------------------------------------------------------------------

const char* const kTrackFiles[7] = { "anotrian.mid", "dub.mid", "floatin'.mid", "samba.mid", "ukanchi.mid", "cuban.mid", "holiday.mid" };

MusicState& Music() { return g_music; }

bool PlayMusicFile(const std::string& name) {
    if (!g_backend) return false;
    try {
        return g_backend->MusicPlay(data::ReadFile(g_dirs.music + "\\" + name));
    } catch (const data::Error&) {
        return false;
    }
}

void MusicStart() {
    g_specialMusic = false;
    g_musicOn = true;
    if (!g_backend) return;
    int t = g_music.track;
    if (t < 0 || t > 6) t = g_music.track = 0;
    PlayMusicFile(kTrackFiles[t]);
}

void SelectTrack(int k) {
    if (k < 0 || k > 6) return;
    g_specialMusic = false;
    if (g_set.music && g_backend) g_backend->MusicStop();       // seg13:03a4: Stop, Close
    g_music.track = k;                                           // DS:6EFA
    if (g_set.music) PlayMusicFile(kTrackFiles[k]);              // seg13:041b: Open, Play
}

void IntroMusic() {
    g_specialMusic = false;
    PlayMusicFile("holiday.mid");
}

void OnGameStart(const Settings& s) {
    g_setValid = false;                                           // Lautstaerken neu setzen (seg4:35f0, seg21:2453)
    Apply(s);
    g_musicOn = s.music;
    if (!s.music && g_backend) g_backend->MusicStop();
}

void OnLoaded(const Settings& s) {
    g_specialMusic = false;
    if (g_backend) g_backend->MusicStop();                        // Open ohne Play: der naechste Datumsschritt wechselt
    g_setValid = false;
    Apply(s);
    g_musicOn = s.music;
}

void OnNewGame() {
    if (g_backend) g_backend->MusicStop();                        // seg7:3974 -> seg4:3814
    g_music = MusicState();                                       // seg7:38a3 -> seg4:37de
    ResetCooldowns();
    IntroMusic();                                                 // holiday.mid unbedingt
}

void SetSpecialMusic(bool on) { g_specialMusic = on; }

void MusicStopAll() {
    g_specialMusic = false;
    g_musicOn = false;
    if (g_backend) g_backend->MusicStop();
}

void MusicStep() {
    if (!g_backend || !g_set.music || g_specialMusic) return;
    if (g_backend->MusicPlaying()) return;
    // seg4:36ae: weiter zum naechsten eingeschalteten Stueck; ist keines an, bleibt es beim alten
    const int start = g_music.track;
    int t = start;
    do {
        t = t >= 6 ? 0 : t + 1;
    } while (!g_music.tracks[t] && t != start);
    g_music.track = t;
    PlayMusicFile(kTrackFiles[t]);
}

}
