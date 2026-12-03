// Fester Logik-Takt, unabhaengig von der Bildrate. Simulation und Animation zaehlen in Ticks,
// nie in Echtzeit - nur so laesst sich ein Spielverlauf spaeter mit dem Original vergleichen.
#pragma once
#include <cstdint>

namespace game {

struct Clock {
    // Das Original haengt an THauptschirm.AnimationsTimer mit Interval=100 ms (seg5:1e9b).
    // Je Tick zaehlen zwei Zaehler hoch; ein Spieltag dauert 6 x Geschwindigkeit Ticks.
    static constexpr double TICK_SECONDS = 0.100;
    static constexpr int MAX_TICKS_PER_FRAME = 5;      // nach einem Haenger nicht endlos nachholen

    uint64_t tick = 0;      // Anzahl bisher gelaufener Logik-Ticks
    double pending = 0;     // noch nicht verbrauchte Echtzeit

    // Echtzeit zufuehren; Rueckgabe: Anzahl Ticks, die jetzt auszufuehren sind.
    int Advance(double realSeconds) {
        pending += realSeconds;
        int n = 0;
        while (pending >= TICK_SECONDS && n < MAX_TICKS_PER_FRAME) { pending -= TICK_SECONDS; n++; }
        if (pending > TICK_SECONDS) pending = 0;
        tick += (uint64_t)n;
        return n;
    }
};

}
