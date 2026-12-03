// Ton: Geraeusche, Sprache, Musik und Filmton. Kern ohne SDL; das Abspielen uebernimmt ein Backend
// (audio_sdl.cpp fuer WAV/Filmton, midi_win.cpp fuer MIDI), das nur das Hauptprogramm setzt. Ohne Backend
// (Werkzeug, Tests) sind alle Aufrufe wirkungslos und der Spielablauf bleibt unberuehrt: kein Aufruf hier zieht
// Spielzufall oder aendert den Spielstand.
//
// Original: Geraeusche ueber WAVEMIX.DLL (seg21:2f5e laedt 42 WAVs in Kanal 0, seg21:30b6 spielt), Musik ueber den
// MediaPlayer `MusikMediaPlayer` (MCI-Sequencer, seg4:367e/3850/38c5), Sprache und Filme ueber die MediaPlayer des
// Meldungsfensters (TFernseher) und des Hintergrunds/Schlussbilds. Lautstaerken (0..100, DS:6330 Musik, DS:6334
// Geraeusche, DS:6338 Sprache) setzt das Original als waveOut-/midiOut-Lautstaerke `v * 0x28F` je Seite.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace save { struct SaveGame; }

namespace audio {

// Mono-PCM, 16 Bit
struct Pcm {
    int rate = 22050;
    std::vector<int16_t> s;
};

// Kanaele des Mischers. Sprache und Filmton spielen je einen Klang, ein neuer ersetzt den alten (MediaPlayer: Open
// schliesst den alten). Geraeusche: WaveMixPlay mit dwFlags 2 (WMIX_USELRUCHANNEL, Kanaele mit WMIX_OPENALL
// geoeffnet) mischt mehrere Klaenge; der Port nimmt eine freie von 8 Stimmen, sonst die am laengsten laufende.
enum Channel { CH_EFFECT = 0, CH_SPEECH = 1, CH_FILM = 2, CH_COUNT = 3 };

class Backend {
public:
    virtual ~Backend() {}
    virtual void Play(int ch, std::shared_ptr<const Pcm> pcm, float gain) = 0;
    virtual void Stop(int ch) = 0;
    virtual bool Playing(int ch) = 0;
    virtual void SetGain(int ch, float gain) = 0;
    // Strom (Filmton): Proben anhaengen; Queued = noch nicht gespielte Proben
    virtual void Queue(int ch, const int16_t* s, size_t n, int rate, float gain) = 0;
    virtual size_t Queued(int ch) = 0;
    // Musik: Standard-MIDI-Datei ganz abspielen (kein Wiederholen; das macht MusicStep)
    virtual bool MusicPlay(const std::vector<uint8_t>& smf) = 0;
    virtual void MusicStop() = 0;
    virtual bool MusicPlaying() = 0;
    virtual void MusicVolume(float v) = 0;   // 0..1
};

void SetBackend(Backend* b);   // nullptr = stumm
Backend* GetBackend();

// Einstellungen aus dem Spielstand (Optionen): DS:005B Musik, DS:0061 Geraeusche, DS:0066 Sprachausgabe,
// Lautstaerken DS:6330/6334/6338. Jeden Frame aufrufen; startet/stoppt die Musik beim Umschalten (seg13:01ea ruft
// seg4:3850 / seg4:38c5) und setzt die Lautstaerken (seg4:35f0, seg21:2453/24bc).
struct Settings {
    bool music = true, sounds = true, speech = true;
    int musicVol = 100, soundVol = 100, speechVol = 100;
};
Settings ReadSettings(const save::SaveGame& g);
void Apply(const Settings& s);
const Settings& Current();

// Verzeichnisse wie im Original (seg1:17bc liest SETUP.DAT): Zeile 4 'L' -> FILMLO\ sonst FILMHI\; Zeile 5 'N' ->
// kein Wave-Geraet (DS:0062 = 0: keine Geraeusche), 'L' -> SOUNDLO\ (DS:51E0, DS:54DC = 1) sonst SOUND\. Sprache
// SPRADEU1..3\ nach der Textvariante der Meldung (DS:5304 + v * 0x91).
struct Dirs { std::string sound = "SOUND", film = "FILMHI", music = "MUSIK"; bool device = true; };
void SetDirs(const Dirs& d);
const Dirs& GetDirs();
Dirs DirsFromSetup();          // SETUP.DAT im Datenordner; fehlt sie, die Vorgaben

// --- Geraeusche (WAVEMIX) -------------------------------------------------------------------------------
// Nummern 1..42 wie seg21:2824 (Dateinamen seg21:25e9 ff.). 0x2B spielt 3, 0x2C spielt 2 (seg21:30cb).
enum SoundId {
    SND_WAAL = 1, SND_CHIKLI, SND_HUPE, SND_HUPE3, SND_ABRISS, SND_ELEKTRIZ, SND_LOEWE, SND_BUTTON_HI, SND_BUTTON_MI,
    SND_BUTTON_LO, SND_CLICLA, SND_DUCK, SND_AUF, SND_ZU, SND_BIKE, SND_BRANDUNG, SND_STRASSE, SND_BREMS, SND_HAMMER,
    SND_AUKHA, SND_CRASH, SND_EXPLO1, SND_EXPLO2, SND_FLIEGST, SND_ELEFANT, SND_ZUM1, SND_ZUM2, SND_ZUM3, SND_HUBLOP,
    SND_KLAER, SND_KLONGA, SND_KRAN, SND_KREISSE, SND_MOEWE, SND_NEBEL, SND_NEWS, SND_PAYEDIT, SND_PRESSL, SND_SAEGE,
    SND_PUTT, SND_HOLE_IN, SND_DISCO, SND_COUNT = 42
};
const char* SoundFile(int id);   // "waal.wav" ...; nullptr ausserhalb 1..42
// seg21:30b6: nur mit Geraeuschen an; nur wenn der Sperrzaehler des Klangs abgelaufen ist (DS:723C[id], danach
// = DS:3DCE[id]). Nummer 11 (clicla8b) ruft das Original nie.
void Sound(int id);
// seg19:5293: alle Sperrzaehler um 1 herunter. Ruft der Spielcode selbst (game::MoveAll, Anfang von seg19:5293),
// also je Takt und nur bei DS:0054 != 0 wie im Original.
void TickCooldowns();
// Sperrzaehler DS:723C[1..42] lesen/setzen (Vergleich mit dem Original: der Mitschnitt liest dieselben 42 Worte)
void GetCooldowns(int16_t out[SND_COUNT]);
void SetCooldowns(const int16_t in[SND_COUNT]);
// Laufender Spielstand: Sound() liest DS:0061 live daraus (nullptr: aus Apply)
void SetGame(const save::SaveGame* g);
// seg21:2518 / 254f: WaveMix fuer Sprache und Filme abgeben (laufende Geraeusche aus, neue stumm) bzw. zurueckholen
void MixerOff();
void MixerOn();
// Lautstaerke des Wave-Geraets fuer Filme: das Original setzt fuer Filme keine eigene, sie laufen mit dem zuletzt
// gesetzten waveOut-Wert (Geraeusche DS:6334, nach einer Sprachausgabe DS:6338 bis zum Zuruecksetzen)
float FilmGain();
void SetFilmGainSpeech(bool speech);   // seg21:24bc (true) bzw. seg21:2453(DS:6334) (false)
void ResetCooldowns();

// --- Sprache und Filmton (MediaPlayer, waveOut) --------------------------------------------------------
bool PlaySpeech(const std::string& file, int variant);   // SPRADEU<variant+1>ile; false, wenn sie fehlt
void StopSpeech();
bool SpeechPlaying();

// WAV (RIFF, PCM 8/16 Bit mono/stereo) nach 16 Bit mono
bool DecodeWav(const std::vector<uint8_t>& d, Pcm& out);
std::shared_ptr<const Pcm> LoadWav(const std::string& relPath);   // nullptr, wenn sie fehlt oder kaputt ist

// --- Musik (MusikMediaPlayer, MCI-Sequencer) -----------------------------------------------------------
// Stuecke DS:31D6 (je 13 Byte): anotrian, dub, floatin', samba, ukanchi, cuban, holiday (.mid)
extern const char* const kTrackFiles[7];
struct MusicState {
    bool tracks[7] = { true, true, true, true, true, true, true };   // DS:6EF2..6EF8
    int track = 0;                                                  // DS:6EFA
};
MusicState& Music();
void MusicStart();                          // seg4:3850: laufendes Stueck DS:6EFA von vorn, DS:005B = 1
void MusicStopAll();                        // seg4:38c5
void SelectTrack(int k);                    // seg13:0394: Optionsfeld Musikstueck k (0..6) sofort spielen
// seg4:367e (vom Takt): ist das Stueck zu Ende, das naechste eingeschaltete Stueck spielen
void MusicStep();
bool PlayMusicFile(const std::string& name);   // Datei im Musikverzeichnis (Schlussbild, Vorspann)
// Musik an festen Stellen des Programmablaufs:
void IntroMusic();                          // seg1 Tag 0x1A6/0x1A8 nach sunflow.avi: holiday.mid, ohne DS:005B-Abfrage
void OnGameStart(const Settings& s);        // seg3:2820 Spielbeginn: Lautstaerken; Musik aus, wenn DS:005B = 0
void OnLoaded(const Settings& s);           // seg3:26fa Laden im Dateimenue: Musik nur geoeffnet, der Takt wechselt
void OnNewGame();                           // seg3:25dc Neues Spiel / zurueck zum Startdialog: Stuecke zurueck, holiday.mid
void SetSpecialMusic(bool on);              // Schlussbild: eigene Stuecke, keine Stueckfolge (seg14)

}
