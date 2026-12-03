#include "avi.h"
#include "../data/files.h"
#include <cstring>

namespace video {

namespace {
uint16_t L16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t L32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
bool Is(const uint8_t* p, const char* id) { return !memcmp(p, id, 4); }

const int kAdapt[16] = { 230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230 };
const int16_t kStdCoef[14] = { 256, 0, 512, -256, 0, 0, 192, 64, 240, 0, 460, -208, 392, -232 };
}

void DecodeMsAdpcm(const uint8_t* d, size_t n, int channels, const std::vector<int16_t>& coefIn, std::vector<int16_t>& out) {
    const std::vector<int16_t> stdc(kStdCoef, kStdCoef + 14);
    const std::vector<int16_t>& coef = coefIn.size() >= 2 ? coefIn : stdc;
    const int nc = (int)coef.size() / 2;
    const int ch = channels == 2 ? 2 : 1;
    if (n < (size_t)7 * ch) return;
    int c1[2], c2[2], delta[2], s1[2], s2[2];
    const uint8_t* p = d;
    for (int c = 0; c < ch; c++) { int k = *p++; if (k >= nc) k = 0; c1[c] = coef[(size_t)k * 2]; c2[c] = coef[(size_t)k * 2 + 1]; }
    for (int c = 0; c < ch; c++) { delta[c] = (int16_t)L16(p); p += 2; }
    for (int c = 0; c < ch; c++) { s1[c] = (int16_t)L16(p); p += 2; }
    for (int c = 0; c < ch; c++) { s2[c] = (int16_t)L16(p); p += 2; }
    auto emit = [&](int l, int r) { out.push_back((int16_t)(ch == 2 ? (l + r) / 2 : l)); };
    emit(s2[0], s2[ch - 1]);
    emit(s1[0], s1[ch - 1]);
    auto nib = [&](int c, int u) {
        const int sn = u & 8 ? u - 16 : u;
        int pred = (s1[c] * c1[c] + s2[c] * c2[c]) / 256 + sn * delta[c];
        pred = pred < -32768 ? -32768 : pred > 32767 ? 32767 : pred;
        s2[c] = s1[c]; s1[c] = pred;
        delta[c] = delta[c] * kAdapt[u] / 256;
        if (delta[c] < 16) delta[c] = 16;
        return pred;
    };
    const uint8_t* end = d + n;
    if (ch == 1) {
        for (; p < end; p++) { emit(nib(0, *p >> 4), 0); emit(nib(0, *p & 15), 0); }
    } else {
        for (; p < end; p++) { const int l = nib(0, *p >> 4), r = nib(1, *p & 15); emit(l, r); }
    }
}

bool Movie::Open(const std::string& relPath) {
    try {
        return OpenMemory(data::ReadFile(relPath));
    } catch (const data::Error&) {
        return false;
    }
}

bool Movie::OpenMemory(std::vector<uint8_t> file) {
    f_ = std::move(file);
    video_.clear(); audioChunks_.clear(); sound_ = audio::Pcm(); cur_ = -1; w_ = h_ = 0;
    if (!Parse() || w_ <= 0 || h_ <= 0 || video_.empty()) return false;
    dec_.Reset(w_, h_);
    DecodeSound();
    return true;
}

bool Movie::Parse() {
    const size_t n = f_.size();
    if (n < 12 || !Is(&f_[0], "RIFF") || !Is(&f_[8], "AVI ")) return false;
    int streamNo = -1, vidStream = -1, audStream = -1;
    char curType[4] = {};
    // Rekursiv durch LIST-Bloecke laufen
    struct Range { size_t a, b; };
    std::vector<Range> stack{ { 12, n } };
    while (!stack.empty()) {
        Range& r = stack.back();
        if (r.a + 8 > r.b) { stack.pop_back(); continue; }
        const uint8_t* c = &f_[r.a];
        const uint32_t len = L32(c + 4);
        const size_t body = r.a + 8;
        size_t next = body + len + (len & 1);
        if (body + len > r.b) next = r.b;
        r.a = next;
        if (Is(c, "LIST") || Is(c, "RIFF")) {
            if (body + 4 <= f_.size()) stack.push_back({ body + 4, body + len > n ? n : body + len });
            continue;
        }
        const size_t avail = body + len > n ? n - body : len;
        if (Is(c, "avih") && avail >= 40) {
            frameUs_ = L32(&f_[body]);
            if (!w_) { w_ = (int)L32(&f_[body + 32]); h_ = (int)L32(&f_[body + 36]); }
        } else if (Is(c, "strh") && avail >= 36) {
            streamNo++;
            memcpy(curType, &f_[body], 4);
            const uint32_t scale = L32(&f_[body + 20]), rate = L32(&f_[body + 24]);
            if (!memcmp(curType, "vids", 4) && vidStream < 0) {
                vidStream = streamNo;
                if (scale && rate) frameUs_ = (uint32_t)((uint64_t)scale * 1000000 / rate);
            }
            if (!memcmp(curType, "auds", 4) && audStream < 0) audStream = streamNo;
        } else if (Is(c, "strf") && avail >= 16) {
            if (!memcmp(curType, "vids", 4) && streamNo == vidStream) {
                w_ = (int)L32(&f_[body + 4]); h_ = (int)(int32_t)L32(&f_[body + 8]);
                if (h_ < 0) h_ = -h_;
            } else if (!memcmp(curType, "auds", 4) && streamNo == audStream) {
                fmtTag_ = L16(&f_[body]); channels_ = L16(&f_[body + 2]); rate_ = (int)L32(&f_[body + 4]);
                block_ = L16(&f_[body + 12]); bits_ = L16(&f_[body + 14]);
                coef_.clear();
                if (fmtTag_ == 2 && avail >= 22) {
                    const int nc = L16(&f_[body + 20]);
                    for (int k = 0; k < nc * 2 && body + 22 + 2 * (size_t)k + 2 <= body + avail; k++) coef_.push_back((int16_t)L16(&f_[body + 22 + 2 * (size_t)k]));
                }
            }
        } else if (c[0] >= '0' && c[0] <= '9' && c[1] >= '0' && c[1] <= '9') {
            const int s = (c[0] - '0') * 10 + (c[1] - '0');
            if (s == vidStream && (c[2] == 'd')) video_.push_back({ body, avail });
            else if (s == audStream && c[2] == 'w' && c[3] == 'b') audioChunks_.push_back({ body, avail });
        }
    }
    return true;
}

void Movie::DecodeSound() {
    sound_.rate = rate_;
    sound_.s.clear();
    if (fmtTag_ == 1) {
        std::vector<uint8_t> riff;
        for (const Chunk& c : audioChunks_) {
            const uint8_t* p = &f_[c.ofs];
            if (bits_ == 8) for (size_t i = 0; i + (size_t)channels_ <= c.len; i += (size_t)channels_) {
                int a = 0; for (int k = 0; k < channels_; k++) a += ((int)p[i + (size_t)k] - 128) << 8;
                sound_.s.push_back((int16_t)(a / channels_));
            } else for (size_t i = 0; i + 2 * (size_t)channels_ <= c.len; i += 2 * (size_t)channels_) {
                int a = 0; for (int k = 0; k < channels_; k++) a += (int16_t)L16(p + i + 2 * (size_t)k);
                sound_.s.push_back((int16_t)(a / channels_));
            }
        }
    } else if (fmtTag_ == 2 && block_ > 0) {
        // Bloecke koennen ueber Chunkgrenzen laufen: erst zusammensetzen
        std::vector<uint8_t> all;
        for (const Chunk& c : audioChunks_) all.insert(all.end(), f_.begin() + (long)c.ofs, f_.begin() + (long)(c.ofs + c.len));
        for (size_t p = 0; p < all.size(); p += (size_t)block_) {
            const size_t len = all.size() - p < (size_t)block_ ? all.size() - p : (size_t)block_;
            DecodeMsAdpcm(&all[p], len, channels_, coef_, sound_.s);
        }
    }
}

bool Movie::Seek(int frame) {
    if (frame < 0 || frame >= Frames()) return false;
    if (frame < cur_) { dec_.Reset(w_, h_); cur_ = -1; }
    while (cur_ < frame) {
        cur_++;
        const Chunk& c = video_[(size_t)cur_];
        dec_.Decode(c.len ? &f_[c.ofs] : nullptr, c.len);
    }
    return true;
}

}
