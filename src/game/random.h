// Zufallsgenerator des Originals (Borland-Pascal-Laufzeit, HOLIDAY.EXE seg34:1d8c / 1de9).
//   RandSeed := RandSeed * $08088405 + 1      (32 Bit, Variable bei DS:4A06)
//   Random(n) := (RandSeed * n) shr 32        (n ist ein 16-Bit-Wert)
// Der Startwert steht nicht im Spielstand; das Original setzt ihn einmal beim Start aus der Uhrzeit.
#pragma once
#include <cstdint>

namespace game {

struct Random {
    uint32_t seed = 0;

    uint32_t Next() { seed = seed * 0x08088405u + 1u; return seed; }
    // Ganzzahl in 0..range-1, wie Random(range) im Original
    uint16_t Int(uint16_t range) { return (uint16_t)(((uint64_t)Next() * range) >> 32); }
};

}
