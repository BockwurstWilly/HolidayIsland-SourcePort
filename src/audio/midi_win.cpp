#include "midi_out.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif

namespace audio {

struct MidiOut::Impl {
#ifdef _WIN32
    HMIDIOUT h = nullptr;
#endif
    std::thread th;
    std::mutex mu;
    std::condition_variable cv;
    bool stop = false, quit = false;
    std::atomic<bool> playing{ false };
    std::vector<MidiEvent> next;
    bool hasNext = false;
    std::atomic<float> volume{ 1.0f };
    float sentVolume = -1;
    uint8_t cc7[16];

    void Send(uint32_t msg) {
#ifdef _WIN32
        if (h) midiOutShortMsg(h, msg);
#else
        (void)msg;
#endif
    }
    void SendVolume(int ch) {
        const int v = (int)(cc7[ch] * volume.load() + 0.5f);
        Send(0xb0 | ch | 7u << 8 | (uint32_t)(v > 127 ? 127 : v) << 16);
    }
    void Silence() {
        for (int c = 0; c < 16; c++) {
            Send(0xb0 | c | 123u << 8);   // alle Noten aus
            Send(0xb0 | c | 120u << 8);   // aller Klang aus
            Send(0xb0 | c | 121u << 8);   // Controller zuruecksetzen
        }
    }
    void Run() {
        std::unique_lock<std::mutex> lk(mu);
        for (;;) {
            cv.wait(lk, [&] { return quit || hasNext; });
            if (quit) break;
            std::vector<MidiEvent> ev;
            ev.swap(next);
            hasNext = false;
            stop = false;
            lk.unlock();
            for (int c = 0; c < 16; c++) cc7[c] = 100;
            sentVolume = volume.load();
            for (int c = 0; c < 16; c++) SendVolume(c);
            const auto t0 = std::chrono::steady_clock::now();
            size_t i = 0;
            lk.lock();
            while (i < ev.size() && !stop && !quit && !hasNext) {
                if (volume.load() != sentVolume) {
                    sentVolume = volume.load();
                    for (int c = 0; c < 16; c++) SendVolume(c);
                }
                const auto due = t0 + std::chrono::microseconds(ev[i].us);
                if (std::chrono::steady_clock::now() < due) {
                    cv.wait_until(lk, due);
                    continue;
                }
                lk.unlock();
                for (; i < ev.size() && std::chrono::steady_clock::now() >= t0 + std::chrono::microseconds(ev[i].us); i++) {
                    const uint32_t m = ev[i].msg;
                    if ((m & 0xf0) == 0xb0 && ((m >> 8) & 0x7f) == 7) { cc7[m & 15] = (uint8_t)((m >> 16) & 0x7f); SendVolume(m & 15); }
                    else Send(m);
                }
                lk.lock();
            }
            lk.unlock();
            Silence();
            lk.lock();
            if (!hasNext) playing = false;
        }
    }
};

MidiOut::MidiOut() : m(new Impl) {
#ifdef _WIN32
    if (midiOutOpen(&m->h, MIDI_MAPPER, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) m->h = nullptr;
#endif
    m->th = std::thread([this] { m->Run(); });
}

MidiOut::~MidiOut() {
    { std::lock_guard<std::mutex> lk(m->mu); m->quit = true; }
    m->cv.notify_all();
    if (m->th.joinable()) m->th.join();
#ifdef _WIN32
    if (m->h) { midiOutReset(m->h); midiOutClose(m->h); }
#endif
}

bool MidiOut::Play(std::vector<MidiEvent> events) {
#ifdef _WIN32
    if (!m->h) return false;
#endif
    { std::lock_guard<std::mutex> lk(m->mu); m->next = std::move(events); m->hasNext = true; m->playing = true; }
    m->cv.notify_all();
    return true;
}

void MidiOut::Stop() {
    { std::lock_guard<std::mutex> lk(m->mu); m->stop = true; m->hasNext = false; m->next.clear(); }
    m->cv.notify_all();
    // Playing() wird false, sobald der Faden die Noten abgeschaltet hat
}

bool MidiOut::Playing() const { return m->playing.load(); }

void MidiOut::Volume(float v) {
    m->volume = v < 0 ? 0.0f : v > 1 ? 1.0f : v;
    m->cv.notify_all();
}

}
