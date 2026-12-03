// Filmabspieler fuer die Fenster (Vorspann, Meldungsfenster, Schlussbild): Bild nach der verstrichenen Zeit,
// Ton auf dem Filmkanal des Mischers. Ersetzt den MediaPlayer (MCI avivideo) des Originals.
#pragma once
#include "avi.h"
#include "../render/framebuffer.h"
#include <memory>
#include <string>

namespace video {

class Player {
public:
    // Film im Filmverzeichnis (audio::GetDirs().film) oeffnen und abspielen. sound: Filmton mitspielen.
    // false, wenn die Datei fehlt (dann ist der Spieler sofort fertig).
    bool Start(const std::string& file, bool sound, float gain);
    bool StartPath(const std::string& relPath, bool sound, float gain);
    void Stop();                       // Bild bleibt stehen, Ton aus (MediaPlayer.Stop/Close)
    // Zeit weiterzaehlen; true, solange der Film laeuft
    bool Update(double dt);
    bool Playing() const { return playing_; }
    bool Done() const { return !playing_; }
    bool HasFrame() const { return movie_ && movie_->Current() >= 0; }
    int Width() const { return movie_ ? movie_->Width() : 0; }
    int Height() const { return movie_ ? movie_->Height() : 0; }
    // aktuelles Bild bei (x, y) in den Puffer; mit Beschnitt auf (clipX, clipY, clipW, clipH), wenn clipW > 0
    void Draw(render::Framebuffer& fb, int x, int y, int clipX = 0, int clipY = 0, int clipW = 0, int clipH = 0) const;

private:
    std::unique_ptr<Movie> movie_;
    double t_ = 0;
    bool playing_ = false, sound_ = false;
};

}
