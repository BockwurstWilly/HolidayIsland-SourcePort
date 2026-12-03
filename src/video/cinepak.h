// Eigener kleiner Cinepak-Decoder (FourCC cvid) fuer die Filme des Originals (FILMHI/FILMLO, 24-Bit-Farbcodebuecher).
// Haelt Codebuecher je Streifen und das letzte Bild, weil Zwischenbilder nur geaenderte Bloecke enthalten.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace video {

class Cinepak {
public:
    void Reset(int w, int h);
    // Ein Bild decodieren; das Ergebnis steht in Pixels() (0x00RRGGBB, Zeilen von oben). Ein leeres Bild (0 Bytes)
    // laesst das alte stehen. false bei kaputten Daten (das bisher decodierte bleibt stehen).
    bool Decode(const uint8_t* d, size_t n);
    const std::vector<uint32_t>& Pixels() const { return px_; }
    int Width() const { return w_; }
    int Height() const { return h_; }

private:
    struct Entry { uint8_t y[4]; int8_t u, v; };
    struct Strip { Entry v1[256], v4[256]; };
    void Codebook(Entry* cb, int id, const uint8_t* d, const uint8_t* end);
    bool Vectors(const Strip& s, int id, int y1, int y2, const uint8_t* d, const uint8_t* end);
    void Put(int x, int y, const Entry& e, int k);
    void Put2(int x, int y, const Entry& e, int k);

    int w_ = 0, h_ = 0;
    std::vector<uint32_t> px_;
    std::vector<Strip> strips_;
};

}
