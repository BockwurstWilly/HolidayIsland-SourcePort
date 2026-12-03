#include "player.h"
#include "../audio/audio.h"
#include <algorithm>

namespace video {

bool Player::Start(const std::string& file, bool sound, float gain) {
    return StartPath(audio::GetDirs().film + "\\" + file, sound, gain);
}

bool Player::StartPath(const std::string& relPath, bool sound, float gain) {
    Stop();
    movie_.reset(new Movie);
    if (!movie_->Open(relPath)) { movie_.reset(); return false; }
    t_ = 0;
    playing_ = true;
    movie_->Seek(0);
    sound_ = sound && !movie_->Sound().s.empty();
    if (sound_ && audio::GetBackend())
        audio::GetBackend()->Play(audio::CH_FILM, std::make_shared<audio::Pcm>(movie_->Sound()), gain);
    return true;
}

void Player::Stop() {
    if (sound_ && audio::GetBackend()) audio::GetBackend()->Stop(audio::CH_FILM);
    sound_ = false;
    playing_ = false;
}

bool Player::Update(double dt) {
    if (!playing_ || !movie_) return false;
    t_ += dt;
    const int k = (int)(t_ / movie_->FrameSeconds());
    if (k >= movie_->Frames()) {
        movie_->Seek(movie_->Frames() - 1);
        Stop();                       // letztes Bild bleibt stehen
        return false;
    }
    movie_->Seek(k);
    return true;
}

void Player::Draw(render::Framebuffer& fb, int x, int y, int cx, int cy, int cw, int ch) const {
    if (!HasFrame()) return;
    if (cw <= 0) { cx = 0; cy = 0; cw = fb.w; ch = fb.h; }
    const int x0 = std::max({ x, cx, 0 }), y0 = std::max({ y, cy, 0 });
    const int x1 = std::min({ x + movie_->Width(), cx + cw, fb.w }), y1 = std::min({ y + movie_->Height(), cy + ch, fb.h });
    if (x1 <= x0) return;
    const auto& px = movie_->Pixels();
    for (int yy = y0; yy < y1; yy++)
        std::copy(px.begin() + (long)((yy - y) * movie_->Width() + (x0 - x)), px.begin() + (long)((yy - y) * movie_->Width() + (x1 - x)),
                  fb.px.begin() + (long)(yy * fb.w + x0));
}

}
