// MIDI-Ausgabe: spielt eine Folge aus ParseMidi auf einem eigenen Faden ueber die MIDI-Ausgabe des Systems
// (Windows: MIDI-Mapper / Microsoft GS Wavetable Synth, wie der MCI-Sequencer des Originals).
// Lautstaerke: das Original setzt midiOutSetVolume (seg4:35f0). Weil das unter heutigem Windows die Lautstaerke des
// ganzen Programms mitzieht, skaliert der Port stattdessen die Kanal-Lautstaerke (Controller 7) jedes Kanals.
#pragma once
#include "midi.h"
#include <memory>

namespace audio {

class MidiOut {
public:
    MidiOut();
    ~MidiOut();
    bool Play(std::vector<MidiEvent> events);   // ersetzt das laufende Stueck
    void Stop();
    bool Playing() const;
    void Volume(float v);                       // 0..1
private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

}
