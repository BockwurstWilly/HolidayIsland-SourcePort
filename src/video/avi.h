// AVI-Filme des Originals (FILMHI\, FILMLO\): RIFF/AVI mit einem Cinepak-Bildstrom und einem Tonstrom
// (MS-ADPCM oder PCM, mono 22050 Hz). Das Original spielte sie ueber MCI (MediaPlayer, avivideo) in einem Panel ab.
#pragma once
#include "cinepak.h"
#include "../audio/audio.h"
#include <string>
#include <vector>

namespace video {

class Movie {
public:
    // Ganze Datei laden (die Filme sind hoechstens rund 10 MB). false, wenn sie fehlt oder unbrauchbar ist.
    bool Open(const std::string& relPath);
    bool OpenMemory(std::vector<uint8_t> file);
    int Width() const { return w_; }
    int Height() const { return h_; }
    int Frames() const { return (int)video_.size(); }
    double FrameSeconds() const { return frameUs_ / 1e6; }
    double Duration() const { return Frames() * FrameSeconds(); }
    // Bild i (0..Frames-1) decodieren; rueckwaerts springen beginnt von vorn. Danach Pixels().
    bool Seek(int frame);
    int Current() const { return cur_; }
    const std::vector<uint32_t>& Pixels() const { return dec_.Pixels(); }
    // ganzer Ton des Films, 16 Bit mono (leer, wenn keiner da ist)
    const audio::Pcm& Sound() const { return sound_; }

private:
    struct Chunk { size_t ofs, len; };
    bool Parse();
    void DecodeSound();
    std::vector<uint8_t> f_;
    std::vector<Chunk> video_, audioChunks_;
    int w_ = 0, h_ = 0;
    uint32_t frameUs_ = 40000;
    int fmtTag_ = 0, channels_ = 1, rate_ = 22050, block_ = 0, bits_ = 8;
    std::vector<int16_t> coef_;
    audio::Pcm sound_;
    Cinepak dec_;
    int cur_ = -1;
};

// MS-ADPCM-Block (mono oder stereo, Stereo wird gemittelt) nach 16 Bit; haengt an out an
void DecodeMsAdpcm(const uint8_t* d, size_t n, int channels, const std::vector<int16_t>& coef, std::vector<int16_t>& out);

}
