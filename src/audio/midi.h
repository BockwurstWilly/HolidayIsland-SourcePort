// Standard-MIDI-Datei (Format 0/1) in eine zeitlich sortierte Folge kurzer Nachrichten umrechnen.
// Die Musik des Originals (MUSIK\*.MID) spielte der MCI-Sequencer auf dem MIDI-Mapper; der Port schickt die
// Nachrichten an die MIDI-Ausgabe von Windows (midi_win.cpp).
#pragma once
#include <cstdint>
#include <vector>

namespace audio {

struct MidiEvent {
    uint64_t us;      // Zeit ab Anfang in Mikrosekunden
    uint32_t msg;     // Status | Daten1 << 8 | Daten2 << 16 (wie midiOutShortMsg)
};

// false bei kaputter Datei. Systemexklusive und Meta-Ereignisse fallen weg (Tempo wird eingerechnet).
bool ParseMidi(const std::vector<uint8_t>& smf, std::vector<MidiEvent>& out);

}
