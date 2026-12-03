// SDL3-Ausgabe fuer audio.h (nur im Spielprogramm, nicht im Werkzeug)
#pragma once
#include <string>

namespace audio {

bool InitSdlAudio(std::string& error);   // setzt das Backend; false = ohne Ton weiter
void ShutdownSdlAudio();

}
